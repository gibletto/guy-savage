/* The fixed-model (MDB) consumer: GPU meshes, the CPU fallbacks and run
   coalescing. */

#include "pc_renderer_internal.hpp"

namespace gs::render
{
	MdbGpuMesh *Renderer::FindMdbGpuMesh( unsigned long long key,
		gs::ModelMesh const &mesh )
	{
		auto const found = mdb.mdbGpuMeshCache.find( key );
		if( found != mdb.mdbGpuMeshCache.end() ) return &found->second;
		if( mesh.vertices.empty() || mesh.indices.empty() ||
			mesh.vertices.size() > std::numeric_limits<unsigned int>::max() ||
			mesh.indices.size() > std::numeric_limits<unsigned int>::max() ){
			return nullptr;
		}
		std::vector<MdbGpuVertex> vertices( mesh.vertices.size() );
		for( std::size_t index = 0; index < mesh.vertices.size(); index++ ){
			gs::ModelVertex const &source = mesh.vertices[ index ];
			MdbGpuVertex &destination = vertices[ index ];
			destination.position[ 0 ] = source.x;
			destination.position[ 1 ] = source.y;
			destination.position[ 2 ] = source.z;
			destination.normal[ 0 ] = source.nx;
			destination.normal[ 1 ] = source.ny;
			destination.normal[ 2 ] = source.nz;
			destination.uv[ 0 ] = source.u;
			destination.uv[ 1 ] = source.v;
		}
		for( std::uint32_t index : mesh.indices ){
			if( index >= vertices.size() ) return nullptr;
		}
		MdbGpuMesh resource{};
		D3D11_BUFFER_DESC vertexDescription{};
		vertexDescription.ByteWidth = static_cast<UINT>(
			vertices.size() * sizeof( MdbGpuVertex ) );
		vertexDescription.Usage = D3D11_USAGE_IMMUTABLE;
		vertexDescription.BindFlags = D3D11_BIND_VERTEX_BUFFER;
		D3D11_SUBRESOURCE_DATA vertexData{};
		vertexData.pSysMem = vertices.data();
		D3D11_BUFFER_DESC indexDescription{};
		indexDescription.ByteWidth = static_cast<UINT>(
			mesh.indices.size() * sizeof( std::uint32_t ) );
		indexDescription.Usage = D3D11_USAGE_IMMUTABLE;
		indexDescription.BindFlags = D3D11_BIND_INDEX_BUFFER;
		D3D11_SUBRESOURCE_DATA indexData{};
		indexData.pSysMem = mesh.indices.data();
		if( FAILED( dev.device->CreateBuffer( &vertexDescription, &vertexData,
			&resource.vertices ) ) || FAILED( dev.device->CreateBuffer(
			&indexDescription, &indexData, &resource.indices ) ) ){
			resource.Release();
			return nullptr;
		}
		resource.indexCount = static_cast<unsigned int>( mesh.indices.size() );
		auto const inserted = mdb.mdbGpuMeshCache.emplace( key, resource );
		return &inserted.first->second;
	}

	MdbGpuMesh *Renderer::FindMdbGpuRangeMesh( unsigned int modelHandle,
		unsigned int unitIndex )
	{
		unsigned long long const key =
			( static_cast<unsigned long long>( modelHandle ) << 32u ) |
			static_cast<unsigned long long>( unitIndex );
		auto const found = mdb.mdbGpuRangeMeshCache.find( key );
		if( found != mdb.mdbGpuRangeMeshCache.end() ) return &found->second;
		gs::DecodedModel model;
		if( modelHandle == 0u || !gs::CopyDecodedModel( modelHandle, model ) ){
			return nullptr;
		}
		std::vector<gs::ModelMesh const *> packets;
		for( gs::ModelMesh const &mesh : model.meshes ){
			if( mesh.unit_index == unitIndex ) packets.push_back( &mesh );
		}
		std::sort( packets.begin(), packets.end(),
			[]( gs::ModelMesh const *left, gs::ModelMesh const *right ){
				return left->packet_index < right->packet_index;
			} );
		if( packets.empty() ) return nullptr;

		std::vector<MdbGpuVertex> vertices;
		std::vector<std::uint32_t> indices;
		MdbGpuMesh resource{};
		for( gs::ModelMesh const *packet : packets ){
			if( packet->vertices.empty() || packet->indices.empty() ||
				packet->vertices.size() > std::numeric_limits<unsigned int>::max() ||
				packet->indices.size() > std::numeric_limits<unsigned int>::max() ||
				vertices.size() > std::numeric_limits<unsigned int>::max() -
					packet->vertices.size() ||
				indices.size() > std::numeric_limits<unsigned int>::max() -
					packet->indices.size() ) return nullptr;
			MdbGpuMesh::Range range{};
			range.packetIndex = packet->packet_index;
			range.firstIndex = static_cast<unsigned int>( indices.size() );
			range.indexCount = static_cast<unsigned int>( packet->indices.size() );
			unsigned int const vertexBase = static_cast<unsigned int>( vertices.size() );
			for( gs::ModelVertex const &source : packet->vertices ){
				MdbGpuVertex destination{};
				destination.position[ 0 ] = source.x;
				destination.position[ 1 ] = source.y;
				destination.position[ 2 ] = source.z;
				destination.normal[ 0 ] = source.nx;
				destination.normal[ 1 ] = source.ny;
				destination.normal[ 2 ] = source.nz;
				destination.uv[ 0 ] = source.u;
				destination.uv[ 1 ] = source.v;
				vertices.push_back( destination );
			}
			for( std::uint32_t index : packet->indices ){
				if( index >= packet->vertices.size() ) return nullptr;
				indices.push_back( vertexBase + index );
			}
			resource.ranges.push_back( range );
		}
		if( vertices.empty() || indices.empty() ) return nullptr;

		D3D11_BUFFER_DESC vertexDescription{};
		vertexDescription.ByteWidth = static_cast<UINT>(
			vertices.size() * sizeof( MdbGpuVertex ) );
		vertexDescription.Usage = D3D11_USAGE_IMMUTABLE;
		vertexDescription.BindFlags = D3D11_BIND_VERTEX_BUFFER;
		D3D11_SUBRESOURCE_DATA vertexData{};
		vertexData.pSysMem = vertices.data();
		D3D11_BUFFER_DESC indexDescription{};
		indexDescription.ByteWidth = static_cast<UINT>(
			indices.size() * sizeof( std::uint32_t ) );
		indexDescription.Usage = D3D11_USAGE_IMMUTABLE;
		indexDescription.BindFlags = D3D11_BIND_INDEX_BUFFER;
		D3D11_SUBRESOURCE_DATA indexData{};
		indexData.pSysMem = indices.data();
		if( FAILED( dev.device->CreateBuffer( &vertexDescription, &vertexData,
			&resource.vertices ) ) || FAILED( dev.device->CreateBuffer(
			&indexDescription, &indexData, &resource.indices ) ) ){
			resource.Release();
			return nullptr;
		}
		resource.indexCount = static_cast<unsigned int>( indices.size() );
		auto const inserted = mdb.mdbGpuRangeMeshCache.emplace( key,
			std::move( resource ) );
		return &inserted.first->second;
	}

	bool Renderer::FindMdbGpuRange( unsigned int modelHandle,
		unsigned int unitIndex, unsigned int firstPacket,
		unsigned int packetCount, MdbGpuMesh **meshOutput,
		unsigned int *firstIndexOutput, unsigned int *indexCountOutput )
	{
		if( meshOutput == nullptr || firstIndexOutput == nullptr ||
			indexCountOutput == nullptr || packetCount < 2u ) return false;
		MdbGpuMesh *mesh = FindMdbGpuRangeMesh( modelHandle, unitIndex );
		if( mesh == nullptr ) return false;
		auto range = std::find_if( mesh->ranges.begin(), mesh->ranges.end(),
			[firstPacket]( MdbGpuMesh::Range const &value ){
				return value.packetIndex == firstPacket;
			} );
		if( range == mesh->ranges.end() ) return false;
		unsigned int const firstIndex = range->firstIndex;
		unsigned int indexCount = 0u;
		unsigned int expectedPacket = firstPacket;
		unsigned int expectedIndex = firstIndex;
		for( unsigned int count = 0; count < packetCount; count++ ){
			if( range == mesh->ranges.end() || range->packetIndex != expectedPacket ||
				range->firstIndex != expectedIndex || range->indexCount == 0u ||
				indexCount > std::numeric_limits<unsigned int>::max() -
					range->indexCount ) return false;
			indexCount += range->indexCount;
			expectedIndex += range->indexCount;
			expectedPacket++;
			range++;
		}
		*meshOutput = mesh;
		*firstIndexOutput = firstIndex;
		*indexCountOutput = indexCount;
		return true;
	}

	bool Renderer::DrawMdbGpuMesh( unsigned long long meshKey,
		gs::ModelMesh const &sourceMesh,
		GS_NATIVE_MDB_TEXTURE const &passTexture,
		unsigned long long passTex0, bool cullCounterClockwise,
		bool fogEnabled, float const fogParameters[ 4 ],
		unsigned int fogColor, MdbGpuMesh *rangeMesh,
		unsigned int rangeFirstIndex, unsigned int rangeIndexCount )
	{
		MdbGpuMesh *mesh = rangeMesh != nullptr ? rangeMesh :
			FindMdbGpuMesh( meshKey, sourceMesh );
		unsigned int const drawIndexCount = rangeIndexCount != 0u ?
			rangeIndexCount : ( mesh != nullptr ? mesh->indexCount : 0u );
		if( mesh == nullptr || mesh->indexCount == 0 ||
			rangeFirstIndex > mesh->indexCount ||
			drawIndexCount > mesh->indexCount - rangeFirstIndex ||
			mdb.mdbVertexShader == nullptr || mdb.mdbInputLayout == nullptr ||
			mdb.mdbConstants == nullptr ) return false;
		GS_NATIVE_TEXTURE_INFO textureInfo{};
		if( passTexture.texture_handle == 0u ||
			GS_NativeTextureCopyInfo( passTexture.texture_handle, &textureInfo ) == 0 ||
			textureInfo.texel_width == 0u || textureInfo.texel_height == 0u ) return false;
		DirectTextureResource *texture = GetDirectTexture(
			passTexture.texture_handle );
		int const samplerIndex = DirectSamplerIndex(
			passTexture.state.wrap.value,
			passTexture.state.sampling.value );
		ID3D11SamplerState *sampler = samplerIndex >= 0 ?
			GetDirectSampler( samplerIndex ) : nullptr;
		if( texture == nullptr || sampler == nullptr ) return false;
		GS_NATIVE_GS_TEST test{};
		if( GS_NativeDecodeGsTest( gsState.gsRegisters[ GS_NATIVE_GS_TEST_1 ], &test ) == 0 ) return false;
		GS_NATIVE_GS_TEST_COLOR_PASS testPasses[ 2 ]{};
		unsigned int const testPassCount = GS_NativeBuildGsTestColorPasses(
			&test, testPasses );
		GS_NATIVE_GS_BLEND blend{};
		unsigned long long const alphaRegister = gsState.gsRegisters[ GS_NATIVE_GS_ALPHA_1 ];
		if( GS_NativeDecodeGsBlend( alphaRegister, &blend ) == 0 ) return false;
		MdbShaderConstants constants{};
		std::memcpy( constants.model, mdb.mdbLocalState.model, sizeof( constants.model ) );
		std::memcpy( constants.world, mdb.mdbLocalState.world, sizeof( constants.world ) );
		std::memcpy( constants.perspective, mdb.mdbLocalState.perspective,
			sizeof( constants.perspective ) );
		std::memcpy( constants.lightDirection, mdb.mdbLocalState.light_dir,
			sizeof( constants.lightDirection ) );
		std::memcpy( constants.lightColor, mdb.mdbLocalState.light_col,
			sizeof( constants.lightColor ) );
		if( GS_Environment( "GS_TRACE_EVM_LIGHTCOL" ) != nullptr ){
			float const ( *lc )[ 4 ] = mdb.mdbLocalState.light_col;
			std::fprintf( stderr,
				"[mdb-lightcol] frame=%u colour=(%.1f,%.1f,%.1f) "
				"row1=(%.1f,%.1f,%.1f) row2=(%.1f,%.1f,%.1f) ambient=(%.1f,%.1f,%.1f)\n",
				ACT_FrameCount,
				lc[ 0 ][ 0 ], lc[ 0 ][ 1 ], lc[ 0 ][ 2 ],
				lc[ 1 ][ 0 ], lc[ 1 ][ 1 ], lc[ 1 ][ 2 ],
				lc[ 2 ][ 0 ], lc[ 2 ][ 1 ], lc[ 2 ][ 2 ],
				lc[ 3 ][ 0 ], lc[ 3 ][ 1 ], lc[ 3 ][ 2 ] );
		}
		constants.uvTransform[ 0 ] = passTexture.u_offset;
		constants.uvTransform[ 1 ] = passTexture.v_offset;
		constants.uvTransform[ 2 ] = passTexture.u_scale;
		constants.uvTransform[ 3 ] = passTexture.v_scale;
		constants.textureExtent[ 0 ] = static_cast<float>( 1u <<
			static_cast<unsigned int>( ( passTex0 >> 26u ) & 0x0fu ) );
		constants.textureExtent[ 1 ] = static_cast<float>( 1u <<
			static_cast<unsigned int>( ( passTex0 >> 30u ) & 0x0fu ) );
		constants.texelOrigin[ 0 ] = static_cast<float>( textureInfo.texel_offset_x );
		constants.texelOrigin[ 1 ] = static_cast<float>( textureInfo.texel_offset_y );
		constants.texelSize[ 0 ] = static_cast<float>( textureInfo.texel_width );
		constants.texelSize[ 1 ] = static_cast<float>( textureInfo.texel_height );
		constants.polyAlpha[ 0 ] = std::clamp(
			static_cast<float>( mdb.mdbLocalState.poly_alpha ) / 256.0F,
			0.0F, 0.5F );
		dev.context->UpdateSubresource( mdb.mdbConstants, 0, nullptr, &constants, 0, 0 );
		UINT const stride = sizeof( MdbGpuVertex );
		UINT const offset = 0u;
		dev.context->IASetInputLayout( mdb.mdbInputLayout );
		dev.context->IASetVertexBuffers( 0, 1, &mesh->vertices, &stride, &offset );
		dev.context->IASetIndexBuffer( mesh->indices, DXGI_FORMAT_R32_UINT, 0u );
		dev.context->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
		dev.context->VSSetShader( mdb.mdbVertexShader, nullptr, 0 );
		dev.context->VSSetConstantBuffers( 0, 1, &gsState.directConstants );
		dev.context->VSSetConstantBuffers( 5, 1, &mdb.mdbConstants );
		dev.context->PSSetShader( direct.directPixelShader, nullptr, 0 );
		dev.context->PSSetConstantBuffers( 0, 1, &gsState.directConstants );
		ID3D11ShaderResourceView *textureView = texture->view;
		dev.context->PSSetShaderResources( 0, 1, &textureView );
		dev.context->PSSetSamplers( 0, 1, &sampler );
		bool const diagnosticDisableDepth =
			GS_Environment( "GS_DIAG_DISABLE_DEPTH" ) != nullptr;
		bool const diagnosticDisableCull =
			GS_Environment( "GS_DIAG_DISABLE_CULL" ) != nullptr;
		bool const diagnosticDisableAlpha =
			GS_Environment( "GS_DIAG_DISABLE_ALPHA" ) != nullptr;
		bool const diagnosticDisableTexture =
			GS_Environment( "GS_DIAG_DISABLE_TEXTURE" ) != nullptr;
		bool const zbufWritesDepth = GS_NativeGsDepthWrites(
			gsState.gsRegisters[ GS_NATIVE_GS_ZBUF_1 ], 1u ) != 0;
		ID3D11DepthStencilState *depthState = diagnosticDisableDepth ?
			GsAlwaysDepthState() : GsDepthState( test, zbufWritesDepth );
		dev.context->OMSetDepthStencilState( depthState, 0u );
		dev.context->RSSetState( cullCounterClockwise && !diagnosticDisableCull ?
			gsState.mdbCullRasterizer : gsState.directRasterizer );
		float const fogRed = static_cast<float>( fogColor & 0xffu ) / 255.0F;
		float const fogGreen = static_cast<float>( ( fogColor >> 8u ) & 0xffu ) /
			255.0F;
		float const fogBlue = static_cast<float>( ( fogColor >> 16u ) & 0xffu ) /
			255.0F;
		for( unsigned int testPassIndex = 0; testPassIndex < testPassCount;
			testPassIndex++ ){
			GS_NATIVE_GS_TEST_COLOR_PASS const &testPass =
				testPasses[ testPassIndex ];
			dev.context->OMSetDepthStencilState(
				testPass.write_depth != 0 && zbufWritesDepth ?
				depthState : ( diagnosticDisableDepth ? GsAlwaysDepthState() :
					GsDepthState( test, false ) ), 0u );
			for( unsigned int passIndex = 0; passIndex < blend.pass_count;
				passIndex++ ){
				GS_NATIVE_GS_BLEND_PASS const &blendPass = blend.passes[ passIndex ];
				DirectShaderConstants const constants = {
					.logicalSize = { targets.logicalWidth, targets.logicalHeight },
					.forceRgbWhite = blendPass.force_rgb_white != 0 ? 1.0F : 0.0F,
					.useTexture = diagnosticDisableTexture ? 0.0F : 1.0F,
					.alphaReference = static_cast<float>( test.reference ) / 255.0F,
					.alphaFunction = test.function,
					.alphaSelection =
						diagnosticDisableAlpha ? 0u : testPass.selection,
					.textureFunction =
						static_cast<unsigned int>( ( passTex0 >> 35u ) & 3u ),
					.textureAlpha =
						static_cast<unsigned int>( ( passTex0 >> 34u ) & 1u ),
					.positionMode = 1u,
					.fogColor = { fogRed, fogGreen, fogBlue, 0.0F },
					.fogParameters = { fogParameters[ 0 ], fogParameters[ 1 ],
						fogParameters[ 2 ], fogParameters[ 3 ] },
					.useFog = fogEnabled ? 1u : 0u
				};
				SetDirectConstants( constants );
				if( !SetDirectBlend( blendPass, alphaRegister, passIndex,
					blend.fixed_factor, testPass.write_color != 0,
					testPass.write_alpha != 0 ) ) return false;
				dev.context->DrawIndexed( drawIndexCount, rangeFirstIndex, 0 );
			}
		}
		return true;
	}

	void Renderer::MdbLocal( GS_NATIVE_MDB_LOCAL_PARAM const *packet )
	{
		if( packet == nullptr ) return;
		std::memcpy( &mdb.mdbLocalState, packet, sizeof( mdb.mdbLocalState ) );
		mdb.mdbLocalStateValid = true;
		counters.mdbLocalCount++;
	}

	void Renderer::MdbWrap( GS_NATIVE_MDB_WRAP_PACKET const *packet )
	{
		if( packet == nullptr ) return;
		std::memcpy( &mdb.mdbWrapState, packet, sizeof( mdb.mdbWrapState ) );
		mdb.mdbWrapStateValid = true;
		counters.mdbWrapCount++;
		static bool const traceMdbWrap =
			GS_Environment( "GS_TRACE_MDB_WRAP" ) != nullptr;
		static char const * const traceFrameText =
			GS_Environment( "GS_TRACE_MDB_WRAP_FRAME" );
		static unsigned int const traceFrame = static_cast<unsigned int>(
			std::strtoul( traceFrameText != nullptr ? traceFrameText : "0",
				nullptr, 0 ) );
		static unsigned int traceCount = 0u;
		if( traceMdbWrap && ACT_FrameCount >= traceFrame && traceCount++ < 64u ){
			std::fprintf( stderr,
				"[mdb-wrap] frame=%u ordinal=%u "
				"q0=%08x,%08x,%08x,%08x q1=%08x,%08x,%08x,%08x "
				"q2=%08x,%08x,%08x,%08x q3=%08x,%08x,%08x,%08x "
				"q4=%08x,%08x,%08x,%08x q5=%08x,%08x,%08x,%08x "
				"q6=%08x,%08x,%08x,%08x q7=%08x,%08x,%08x,%08x\n",
				ACT_FrameCount, traceCount - 1u,
				packet->qwords[ 0 ][ 0 ], packet->qwords[ 0 ][ 1 ],
				packet->qwords[ 0 ][ 2 ], packet->qwords[ 0 ][ 3 ],
				packet->qwords[ 1 ][ 0 ], packet->qwords[ 1 ][ 1 ],
				packet->qwords[ 1 ][ 2 ], packet->qwords[ 1 ][ 3 ],
				packet->qwords[ 2 ][ 0 ], packet->qwords[ 2 ][ 1 ],
				packet->qwords[ 2 ][ 2 ], packet->qwords[ 2 ][ 3 ],
				packet->qwords[ 3 ][ 0 ], packet->qwords[ 3 ][ 1 ],
				packet->qwords[ 3 ][ 2 ], packet->qwords[ 3 ][ 3 ],
				packet->qwords[ 4 ][ 0 ], packet->qwords[ 4 ][ 1 ],
				packet->qwords[ 4 ][ 2 ], packet->qwords[ 4 ][ 3 ],
				packet->qwords[ 5 ][ 0 ], packet->qwords[ 5 ][ 1 ],
				packet->qwords[ 5 ][ 2 ], packet->qwords[ 5 ][ 3 ],
				packet->qwords[ 6 ][ 0 ], packet->qwords[ 6 ][ 1 ],
				packet->qwords[ 6 ][ 2 ], packet->qwords[ 6 ][ 3 ],
				packet->qwords[ 7 ][ 0 ], packet->qwords[ 7 ][ 1 ],
				packet->qwords[ 7 ][ 2 ], packet->qwords[ 7 ][ 3 ] );
		}
	}

	void Renderer::TransformMdbPoint( float const matrix[ 4 ][ 4 ],
		float const input[ 4 ], float output[ 4 ] )
	{
		for( unsigned int lane = 0; lane < 4; lane++ ){
			output[ lane ] = matrix[ 0 ][ lane ] * input[ 0 ] +
				matrix[ 1 ][ lane ] * input[ 1 ] +
				matrix[ 2 ][ lane ] * input[ 2 ] +
				matrix[ 3 ][ lane ] * input[ 3 ];
		}
	}

	std::int16_t Renderer::ReadMdbShort( unsigned char const *source )
	{
		std::int16_t value;
		std::memcpy( &value, source, sizeof( value ) );
		return value;
	}

	bool Renderer::MdbRenderImmediate( GS_NATIVE_MDB_RENDER const *packet,
		MdbGpuMesh *rangeMesh, unsigned int rangeFirstIndex,
		unsigned int rangeIndexCount, bool *rangeSubmitted )
	{
		if( rangeSubmitted != nullptr ) *rangeSubmitted = false;
		counters.mdbRenderCount++;
		auto noSubmit = [&]( unsigned int reason ){
			if( diag.traceNoSubmissionEnabled && reason < counters.mdbNoSubmitCount.size() ){
				counters.mdbNoSubmitCount[ reason ]++;
			}
		};
		static unsigned int packetTraceCount = 0;
		static char const * const packetTraceFrameText =
			GS_Environment( "GS_TRACE_MDB_PACKET_FRAME" );
		static unsigned int const packetTraceFrame = static_cast<unsigned int>(
			std::strtoul( packetTraceFrameText != nullptr ?
				packetTraceFrameText : "60", nullptr, 0 ) );
		static bool const traceMdbPackets =
			GS_Environment( "GS_TRACE_MDB_PACKETS" ) != nullptr;
		static bool const traceMdbFallbacks =
			GS_Environment( "GS_TRACE_MDB_FALLBACKS" ) != nullptr;
		bool const tracePacket =
			traceMdbPackets &&
			ACT_FrameCount >= packetTraceFrame && packetTraceCount < 64u;
		float clipMinimum[ 4 ] = {
			std::numeric_limits<float>::max(),
			std::numeric_limits<float>::max(),
			std::numeric_limits<float>::max(),
			std::numeric_limits<float>::max()
		};
		float clipMaximum[ 4 ] = {
			-std::numeric_limits<float>::max(),
			-std::numeric_limits<float>::max(),
			-std::numeric_limits<float>::max(),
			-std::numeric_limits<float>::max()
		};
		unsigned int positiveW = 0;
		unsigned int negativeW = 0;
		unsigned int d3dInside = 0;
		auto reject = [&]( unsigned int reason ){
			if( reason < counters.mdbRejectCount.size() ) counters.mdbRejectCount[ reason ]++;
			return false;
		};
		if( packet == nullptr || !mdb.mdbLocalStateValid ||
			packet->vertex_count < 3 || packet->vertex_count > 65535 ||
			packet->stride_qwords < 3 || packet->stride_qwords > 32 ){
			return reject( 0 );
		}
		std::size_t const stride = static_cast<std::size_t>(
			packet->stride_qwords ) * 8u;
		if( packet->vertex_count > std::numeric_limits<std::size_t>::max() /
			stride || packet->vertex_data_size != packet->vertex_count * stride ){
			return reject( 1 );
		}
		GS_NATIVE_MDB_TEXTURE const &texture = packet->textures[ 0 ];
		float const neutralAlpha = std::clamp(
			static_cast<float>( mdb.mdbLocalState.poly_alpha ) / 256.0F,
			0.0F, 0.5F );
		auto const *liveColors = reinterpret_cast<unsigned char const *>( packet + 1 ) +
			( packet->mesh_handle == 0u ? packet->vertex_data_size : 0u );
		if( packet->color_data_size != 0u &&
			packet->color_data_size != packet->vertex_count * 4u ) return reject( 6 );

		gs::ModelMesh const *cookedMeshPtr = packet->model_handle != 0u ?
			FindDecodedMesh( packet->model_handle, packet->unit_index,
				packet->packet_index ) : nullptr;
		if( traceMdbFallbacks &&
			packet->model_handle != 0u && cookedMeshPtr == nullptr &&
			ACT_FrameCount >= packetTraceFrame ){
			static unsigned int missingCookedTraceCount = 0;
			if( missingCookedTraceCount++ < 128u ){
				std::fprintf( stderr,
					"[mdb-cooked-missing] model=%u unit=%u packet=%u\n",
					packet->model_handle, packet->unit_index, packet->packet_index );
			}
		}
		if( packet->model_handle != 0u &&
			cookedMeshPtr != nullptr &&
			( *cookedMeshPtr ).vertices.size() != 0u &&
			( *cookedMeshPtr ).indices.size() != 0u ){
			gs::ModelMesh const &cookedMesh = *cookedMeshPtr;
			unsigned long long const tex0 = texture.state.image.value;
			if( packet->color_data_size != 0u &&
				cookedMesh.vertices.size() != packet->vertex_count ) return reject( 6 );

			bool const cullCounterClockwise =
				( packet->packet_flags & ( 0x0002u | 0x0004u ) ) != 0u;
			unsigned int const textureHandle = packet->texture_handles[ 0 ];
			gsState.gsRegisters[ GS_NATIVE_GS_PRIM ] = GS_NATIVE_PRIM_TYPE_TRIANGLE | GS_NATIVE_PRIM_GOURAUD |
				GS_NATIVE_PRIM_FOG | GS_NATIVE_PRIM_BLEND |
				GS_NATIVE_PRIM_UV_COORDINATES |
				( textureHandle != 0 ? GS_NATIVE_PRIM_TEXTURED : 0u );
			gsState.gsRegisters[ GS_NATIVE_GS_TEX0_1 ] = tex0;
			gsState.gsRegisters[ GS_NATIVE_GS_TEX1_1 ] = texture.state.sampling.value;
			gsState.gsRegisters[ GS_NATIVE_GS_CLAMP_1 ] = texture.state.wrap.value;
			gsState.gsRegisters[ GS_NATIVE_GS_ALPHA_1 ] = texture.state.blend.value;
			gsState.gsRegisters[ GS_NATIVE_GS_TEST_1 ] = gsState.frameTestValue;
			bool const fogEnabled =
				( mdb.mdbLocalState.model_flags & ModelFlagNoFog ) == 0u;
			float fogParameters[ 4 ];
			ConvertPs2FogParameters( gsState.objectState.fog_param, fogParameters );
			unsigned long long const meshKey =
				( static_cast<unsigned long long>( packet->model_handle ) << 32u ) |
				( static_cast<unsigned long long>( packet->unit_index & 0xffffu ) << 16u ) |
				static_cast<unsigned long long>( packet->packet_index & 0xffffu );
			bool gpuSubmitted = false;
			bool rangeGpuSubmitted = false;
			if( packet->color_data_size == 0u &&
				GS_Environment( "GS_DISABLE_MDB_GPU" ) == nullptr ){
				rangeGpuSubmitted = DrawMdbGpuMesh( meshKey, cookedMesh, texture, tex0,
					cullCounterClockwise, fogEnabled, fogParameters, gsState.frameFogColor,
					rangeMesh, rangeFirstIndex, rangeIndexCount );
				gpuSubmitted = rangeGpuSubmitted;

				if( !gpuSubmitted && rangeMesh != nullptr ){
					gpuSubmitted = DrawMdbGpuMesh( meshKey, cookedMesh, texture, tex0,
						cullCounterClockwise, fogEnabled, fogParameters,
						gsState.frameFogColor );
				}
			}
			if( gpuSubmitted ){
				bool const grouped = rangeGpuSubmitted && rangeMesh != nullptr &&
					rangeIndexCount != 0u;
				counters.mdbTriangleCount += grouped ? rangeIndexCount / 3u :
					cookedMesh.indices.size() / 3u;
				counters.mdbVertexCount += cookedMesh.vertices.size();
				counters.mdbSubmittedCount++;
				if( grouped && rangeSubmitted != nullptr ) *rangeSubmitted = true;
				return true;
			}
			float const fullWidth = static_cast<float>( 1u <<
				static_cast<unsigned int>( ( tex0 >> 26 ) & 0x0fu ) );
			float const fullHeight = static_cast<float>( 1u <<
				static_cast<unsigned int>( ( tex0 >> 30 ) & 0x0fu ) );
			direct.transformedVertexScratch.resize( cookedMesh.vertices.size() );
			std::vector<DirectVertex> &cookedVertices = direct.transformedVertexScratch;

			bool cookedValid = cookedMesh.indices.size() <=
				DirectVertexUploadCapacity;
			bool const cookedCapacityRejected = !cookedValid;
			for( std::size_t vertexIndex = 0;
				vertexIndex < cookedMesh.vertices.size() && cookedValid;
				vertexIndex++ ){
				gs::ModelVertex const &sourceVertex =
					cookedMesh.vertices[ vertexIndex ];
				float local[ 4 ] = {
					sourceVertex.x, sourceVertex.y, sourceVertex.z, 1.0F
				};
				float model[ 4 ], world[ 4 ], clip[ 4 ];
				TransformMdbPoint( mdb.mdbLocalState.model, local, model );
				TransformMdbPoint( mdb.mdbLocalState.world, model, world );
				TransformMdbPoint( mdb.mdbLocalState.perspective, world, clip );
				if( !std::isfinite( clip[ 0 ] ) || !std::isfinite( clip[ 1 ] ) ||
					!std::isfinite( clip[ 2 ] ) || !std::isfinite( clip[ 3 ] ) ){
					cookedValid = false;
					break;
				}
				DirectVertex &output = cookedVertices[ vertexIndex ];
				output.position[ 0 ] = clip[ 0 ];
				output.position[ 1 ] = -clip[ 1 ];
				output.position[ 2 ] = 0.5F * ( clip[ 2 ] + clip[ 3 ] );
				output.position[ 3 ] = clip[ 3 ];
				output.uv[ 0 ] = ( texture.u_offset +
					sourceVertex.u * texture.u_scale ) * fullWidth;
				output.uv[ 1 ] = ( texture.v_offset +
					sourceVertex.v * texture.v_scale ) * fullHeight;

				float normalInput[ 4 ] = {
					sourceVertex.nx, sourceVertex.ny, sourceVertex.nz, 0.0F
				};
				float colorWeights[ 4 ], litColor[ 4 ];
				TransformMdbPoint( mdb.mdbLocalState.light_dir, normalInput,
					colorWeights );
				colorWeights[ 0 ] = std::max( 0.0F, colorWeights[ 0 ] );
				colorWeights[ 1 ] = std::max( 0.0F, colorWeights[ 1 ] );
				colorWeights[ 2 ] = std::max( 0.0F, colorWeights[ 2 ] );
				colorWeights[ 3 ] = 1.0F;
				TransformMdbPoint( mdb.mdbLocalState.light_col, colorWeights,
					litColor );
				output.color[ 0 ] = litColor[ 0 ] / 256.0F;
				output.color[ 1 ] = litColor[ 1 ] / 256.0F;
				output.color[ 2 ] = litColor[ 2 ] / 256.0F;
				output.color[ 3 ] = neutralAlpha;
				if( packet->color_data_size != 0u ){

					for( unsigned int lane = 0; lane < 3u; lane++ ){
						output.color[ lane ] = liveColors[ vertexIndex * 4u + lane ] / 256.0F;
					}
				}
				counters.mdbVertexCount++;
				if( std::fabs( clip[ 3 ] ) > 0.000001F ){
					float const inverseW = 1.0F / clip[ 3 ];
					float const screenX =
						( clip[ 0 ] * inverseW * 0.5F + 0.5F ) * targets.logicalWidth;
					float const screenY =
						( clip[ 1 ] * inverseW * 0.5F + 0.5F ) * targets.logicalHeight;
					counters.mdbMinX = std::min( counters.mdbMinX, screenX );
					counters.mdbMinY = std::min( counters.mdbMinY, screenY );
					counters.mdbMaxX = std::max( counters.mdbMaxX, screenX );
					counters.mdbMaxY = std::max( counters.mdbMaxY, screenY );
					if( screenX >= 0.0F && screenX <= targets.logicalWidth &&
						screenY >= 0.0F && screenY <= targets.logicalHeight ){
						counters.mdbViewportVertexCount++;
					}
				}
			}
			if( cookedValid ){
				direct.directVertices.clear();
				direct.directVertices.reserve( cookedMesh.indices.size() );
				for( std::uint32_t index : cookedMesh.indices ){
					if( index >= cookedVertices.size() ){
						cookedValid = false;
						break;
					}
					direct.directVertices.push_back( cookedVertices[ index ] );
				}
			}
			if( cookedValid && !direct.directVertices.empty() ){

				unsigned int const cookedTriangleCount = static_cast<unsigned int>(
					direct.directVertices.size() / 3u );
				bool const submitted = DrawDirectVertices( true, textureHandle,
					true, true, true, cullCounterClockwise, fogEnabled,
					fogParameters, gsState.frameFogColor, 0u,
					DirectVertexUploadCapacity );
				counters.mdbTriangleCount += cookedTriangleCount;
				if( submitted ) counters.mdbSubmittedCount++;
				else counters.mdbRejectCount[ 3 ]++;
				if( tracePacket ){
					GS_NATIVE_TEXTURE_INFO traceTextureInfo{};
					int const traceTextureInfoValid = textureHandle != 0u &&
						GS_NativeTextureCopyInfo( textureHandle, &traceTextureInfo );
						std::fprintf( stderr,
							"[mdb-cooked] model=%u unit=%u packet=%u "
							"flags=%08x/%08x tex=%06x/%u tri=%06x map=%d,%d+%ux%u "
							"tex0=%016llx alpha=%016llx vertices=%zu triangles=%zu submitted=%d\n",
							packet->model_handle, packet->unit_index,
							packet->packet_index, packet->packet_flags, cookedMesh.flags,
							packet->texture_ids[ 0 ], textureHandle,
							traceTextureInfoValid ? traceTextureInfo.tri_id & 0x00ffffffu : 0u,
							traceTextureInfoValid ? traceTextureInfo.texel_offset_x : 0,
							traceTextureInfoValid ? traceTextureInfo.texel_offset_y : 0,
							traceTextureInfoValid ? traceTextureInfo.texel_width : 0u,
							traceTextureInfoValid ? traceTextureInfo.texel_height : 0u,
							texture.state.image.value,
							texture.state.blend.value,
							cookedMesh.vertices.size(),
							cookedMesh.indices.size() / 3u, submitted ? 1 : 0 );
						packetTraceCount++;
				}
				return submitted;
			}
			if( traceMdbFallbacks &&
				ACT_FrameCount >= packetTraceFrame ){
				static unsigned int cookedFallbackTraceCount = 0;
				if( cookedFallbackTraceCount++ < 128u ){
				std::fprintf( stderr,
					"[mdb-cooked-fallback] model=%u unit=%u packet=%u "
					"vertices=%zu indices=%zu capacity=%d\n",
					packet->model_handle, packet->unit_index, packet->packet_index,
					cookedMesh.vertices.size(), cookedMesh.indices.size(),
					cookedCapacityRejected ? 1 : 0 );
				}
			}
		}
		GS_NATIVE_MODEL_MESH_INFO mesh{};
		auto const *source = reinterpret_cast<unsigned char const *>( packet + 1 );
		if( packet->mesh_handle != 0 ){
			if( !GS_NativeModelMeshGet( packet->mesh_handle, &mesh ) ||
				mesh.data == nullptr || mesh.data_size != packet->vertex_data_size ){
				return reject( 4 );
			}
			source = static_cast<unsigned char const *>( mesh.data );
		}
		struct MdbDecodedVertex {
			DirectVertex vertex;
			float world[ 3 ];
			unsigned short control;
			bool valid;
		};
		std::vector<MdbDecodedVertex> decoded( packet->vertex_count );
		for( unsigned int index = 0; index < packet->vertex_count; index++ ){
			auto const *input = source + static_cast<std::size_t>( index ) * stride;
			float local[ 4 ] = {
				static_cast<float>( ReadMdbShort( input + 0 ) ),
				static_cast<float>( ReadMdbShort( input + 2 ) ),
				static_cast<float>( ReadMdbShort( input + 4 ) ), 1.0F
			};
			float part[ 4 ], world[ 4 ], clip[ 4 ];
			TransformMdbPoint( packet->part_matrix, local, part );
			TransformMdbPoint( mdb.mdbLocalState.world, part, world );
			TransformMdbPoint( mdb.mdbLocalState.perspective, world, clip );
			if( tracePacket ){
				for( unsigned int lane = 0; lane < 4u; lane++ ){
					clipMinimum[ lane ] = std::min( clipMinimum[ lane ], clip[ lane ] );
					clipMaximum[ lane ] = std::max( clipMaximum[ lane ], clip[ lane ] );
				}
				if( clip[ 3 ] > 0.0F ) positiveW++;
				if( clip[ 3 ] < 0.0F ) negativeW++;
				float const depth = 0.5F * ( clip[ 2 ] + clip[ 3 ] );
				if( clip[ 3 ] > 0.0F && std::fabs( clip[ 0 ] ) <= clip[ 3 ] &&
					std::fabs( clip[ 1 ] ) <= clip[ 3 ] && depth >= 0.0F &&
					depth <= clip[ 3 ] ) d3dInside++;
			}
			MdbDecodedVertex &output = decoded[ index ];
			output.world[ 0 ] = world[ 0 ];
			output.world[ 1 ] = world[ 1 ];
			output.world[ 2 ] = world[ 2 ];

			output.control = static_cast<unsigned short>(
				ReadMdbShort( input + 0x0e ) );
			output.valid = std::isfinite( clip[ 0 ] ) &&
				std::isfinite( clip[ 1 ] ) && std::isfinite( clip[ 2 ] ) &&
				std::isfinite( clip[ 3 ] );
			if( !output.valid ) continue;

			output.vertex.position[ 0 ] = clip[ 0 ];
			output.vertex.position[ 1 ] = -clip[ 1 ];
			output.vertex.position[ 2 ] = 0.5F * ( clip[ 2 ] + clip[ 3 ] );
			output.vertex.position[ 3 ] = clip[ 3 ];
			counters.mdbVertexCount++;
			if( std::fabs( clip[ 3 ] ) > 0.000001F ){
				float const inverseW = 1.0F / clip[ 3 ];
				float const screenX =
					( clip[ 0 ] * inverseW * 0.5F + 0.5F ) * targets.logicalWidth;
				float const screenY =
					( clip[ 1 ] * inverseW * 0.5F + 0.5F ) * targets.logicalHeight;
				counters.mdbMinX = std::min( counters.mdbMinX, screenX );
				counters.mdbMinY = std::min( counters.mdbMinY, screenY );
				counters.mdbMaxX = std::max( counters.mdbMaxX, screenX );
				counters.mdbMaxY = std::max( counters.mdbMaxY, screenY );
				if( screenX >= 0.0F && screenX <= targets.logicalWidth &&
					screenY >= 0.0F && screenY <= targets.logicalHeight ){
					counters.mdbViewportVertexCount++;
				}
			}
			float const u = static_cast<float>( ReadMdbShort( input + 0x10 ) ) /
				4096.0F;
			float const v = static_cast<float>( ReadMdbShort( input + 0x12 ) ) /
				4096.0F;
			unsigned long long const tex0 = texture.state.image.value;
			float const fullWidth = static_cast<float>( 1u <<
				static_cast<unsigned int>( ( tex0 >> 26 ) & 0x0fu ) );
			float const fullHeight = static_cast<float>( 1u <<
				static_cast<unsigned int>( ( tex0 >> 30 ) & 0x0fu ) );
			output.vertex.uv[ 0 ] =
				( texture.u_offset + u * texture.u_scale ) * fullWidth;
			output.vertex.uv[ 1 ] =
				( texture.v_offset + v * texture.v_scale ) * fullHeight;
			output.vertex.color[ 0 ] = 0.5F;
			output.vertex.color[ 1 ] = 0.5F;
			output.vertex.color[ 2 ] = 0.5F;
			output.vertex.color[ 3 ] = neutralAlpha;
			if( packet->color_data_size != 0u ){

				for( unsigned int lane = 0; lane < 3u; lane++ ){
					output.vertex.color[ lane ] = liveColors[ index * 4u + lane ] / 256.0F;
				}
			}
		}
		if( tracePacket ){
			GS_NATIVE_TEXTURE_INFO textureInfo{};
			int const textureInfoValid = packet->texture_handles[ 0 ] != 0u &&
				GS_NativeTextureCopyInfo( packet->texture_handles[ 0 ],
					&textureInfo );
			std::fprintf( stderr,
				"[mdb-packet] frame=%u packet=%u verts=%u stride=%u "
				"flags=%08x unit=%08x draw=%08x tex=%u/%08x "
				"texinfo=%d tri=%08x image=%ux%u region=%d,%d+%ux%u "
				"partT=(%.5g,%.5g,%.5g,%.5g) worldT=(%.5g,%.5g,%.5g,%.5g) "
				"clipX=(%.5g,%.5g) clipY=(%.5g,%.5g) "
				"clipZ=(%.5g,%.5g) W=(%.5g,%.5g) wsign=%u/%u inside=%u\n",
				ACT_FrameCount, packetTraceCount, packet->vertex_count,
				packet->stride_qwords, packet->packet_flags,
				packet->unit_flags, packet->draw_flags,
				packet->texture_ids[ 0 ], packet->texture_handles[ 0 ],
				textureInfoValid, textureInfo.tri_id, textureInfo.width,
				textureInfo.height, textureInfo.texel_offset_x,
				textureInfo.texel_offset_y, textureInfo.texel_width,
				textureInfo.texel_height,
				packet->part_matrix[ 3 ][ 0 ], packet->part_matrix[ 3 ][ 1 ],
				packet->part_matrix[ 3 ][ 2 ], packet->part_matrix[ 3 ][ 3 ],
				mdb.mdbLocalState.world[ 3 ][ 0 ], mdb.mdbLocalState.world[ 3 ][ 1 ],
				mdb.mdbLocalState.world[ 3 ][ 2 ], mdb.mdbLocalState.world[ 3 ][ 3 ],
				clipMinimum[ 0 ], clipMaximum[ 0 ], clipMinimum[ 1 ],
				clipMaximum[ 1 ], clipMinimum[ 2 ], clipMaximum[ 2 ],
				clipMinimum[ 3 ], clipMaximum[ 3 ], positiveW, negativeW,
				d3dInside );
			packetTraceCount++;
		}
		bool const cullCounterClockwise =
			( packet->packet_flags & ( 0x0002u | 0x0004u ) ) != 0u;
		std::vector<std::uint16_t> control( packet->vertex_count );
		for( unsigned int index = 0; index < packet->vertex_count; index++ ){
			control[ index ] = decoded[ index ].control;
		}
		std::vector<std::uint32_t> stripIndices;
		GS_NativeBuildMdbTriangleList( control.data(), packet->vertex_count,
			cullCounterClockwise, &stripIndices );
		direct.directVertices.clear();
		unsigned int invalidGeometrySkipped = 0u;
		unsigned int degenerateGeometrySkipped = 0u;
		for( std::size_t stripIndex = 0u; stripIndex + 2u < stripIndices.size();
			stripIndex += 3u ){
			unsigned int const first = stripIndices[ stripIndex ];
			unsigned int const second = stripIndices[ stripIndex + 1u ];
			unsigned int const index = stripIndices[ stripIndex + 2u ];
			auto const same = [&]( unsigned int a, unsigned int b ){
				return decoded[ a ].world[ 0 ] == decoded[ b ].world[ 0 ] &&
					decoded[ a ].world[ 1 ] == decoded[ b ].world[ 1 ] &&
					decoded[ a ].world[ 2 ] == decoded[ b ].world[ 2 ];
			};
			if( !decoded[ first ].valid || !decoded[ second ].valid ||
				!decoded[ index ].valid ){
				if( diag.traceNoSubmissionEnabled ) invalidGeometrySkipped++;
				continue;
			}
			if( same( first, second ) || same( first, index ) ||
				same( second, index ) ){
				if( diag.traceNoSubmissionEnabled ) degenerateGeometrySkipped++;
				continue;
			}
			direct.directVertices.push_back( decoded[ first ].vertex );
			direct.directVertices.push_back( decoded[ second ].vertex );
			direct.directVertices.push_back( decoded[ index ].vertex );
		}
		if( direct.directVertices.empty() ){
			counters.mdbRejectCount[ 2 ]++;

			if( diag.traceNoSubmissionEnabled ){
				unsigned int const candidateCount = static_cast<unsigned int>(
					stripIndices.size() / 3u );
				if( candidateCount != 0u && invalidGeometrySkipped == candidateCount ){
					noSubmit( 0u );
				}else if( candidateCount == 0u ){
					noSubmit( 1u );
				}else if( degenerateGeometrySkipped == candidateCount ){
					noSubmit( 2u );
				}else{
					noSubmit( 3u );
				}
			}
			return true;
		}
		counters.mdbTriangleCount += direct.directVertices.size() / 3u;
		unsigned int const textureHandle = packet->texture_handles[ 0 ];
		gsState.gsRegisters[ GS_NATIVE_GS_PRIM ] = GS_NATIVE_PRIM_TYPE_TRIANGLE | GS_NATIVE_PRIM_GOURAUD |
			GS_NATIVE_PRIM_FOG | GS_NATIVE_PRIM_BLEND |
			GS_NATIVE_PRIM_UV_COORDINATES |
			( textureHandle != 0 ? GS_NATIVE_PRIM_TEXTURED : 0u );
		gsState.gsRegisters[ GS_NATIVE_GS_TEX0_1 ] = texture.state.image.value;
		gsState.gsRegisters[ GS_NATIVE_GS_TEX1_1 ] = texture.state.sampling.value;
		gsState.gsRegisters[ GS_NATIVE_GS_CLAMP_1 ] = texture.state.wrap.value;
		gsState.gsRegisters[ GS_NATIVE_GS_ALPHA_1 ] = texture.state.blend.value;
		gsState.gsRegisters[ GS_NATIVE_GS_TEST_1 ] = gsState.frameTestValue;
		bool const fogEnabled =
			( mdb.mdbLocalState.model_flags & ModelFlagNoFog ) == 0u;
		float fogParameters[ 4 ];
		ConvertPs2FogParameters( gsState.objectState.fog_param, fogParameters );
		bool const submitted = DrawDirectVertices( true, textureHandle, true,
			true, true, cullCounterClockwise, fogEnabled,
			fogParameters, gsState.frameFogColor );
		if( submitted ) counters.mdbSubmittedCount++;
		else{
			counters.mdbRejectCount[ 3 ]++;
			unsigned int const reason = 3u + direct.directDrawFailureReason;
			if( reason < counters.mdbRejectCount.size() ) counters.mdbRejectCount[ reason ]++;
		}
		return submitted;
	}

	bool Renderer::SameMdbSourceRun( GS_NATIVE_MDB_RENDER const &first,
		GS_NATIVE_MDB_RENDER const &next, unsigned int expectedPacket )
	{

		if( first.model_handle == 0u ||
			first.model_handle != next.model_handle ||
			first.unit_index != next.unit_index ||
			next.packet_index != expectedPacket ||
			( ( first.packet_flags ^ next.packet_flags ) & ~1u ) != 0u ||
			first.draw_flags != next.draw_flags ||
			first.unit_flags != next.unit_flags ||
			std::memcmp( first.texture_ids, next.texture_ids,
				sizeof( first.texture_ids ) ) != 0 ||
			std::memcmp( first.texture_handles, next.texture_handles,
				sizeof( first.texture_handles ) ) != 0 ||
			std::memcmp( first.textures, next.textures,
				sizeof( first.textures ) ) != 0 ||
			std::memcmp( first.normal_scale, next.normal_scale,
				sizeof( first.normal_scale ) ) != 0 ||
			std::memcmp( first.part_matrix, next.part_matrix,
				sizeof( first.part_matrix ) ) != 0 ) return false;

		gs::ModelMesh const *left = FindDecodedMesh( first.model_handle,
			first.unit_index, first.packet_index );
		gs::ModelMesh const *right = FindDecodedMesh( next.model_handle,
			next.unit_index, next.packet_index );
		if( left == nullptr || right == nullptr ||
			left->part_index != right->part_index ||
			( ( left->flags ^ right->flags ) & ~1u ) != 0u ||
			std::memcmp( left->texture_ids, right->texture_ids,
				sizeof( left->texture_ids ) ) != 0 ) return false;
		return true;
	}

	bool Renderer::MdbRender( GS_NATIVE_MDB_RENDER const *packet )
	{
		if( packet == nullptr ) return false;
		if( packet->color_data_size != 0u || packet->mesh_handle == 0u ){

			FlushPendingMdbRenders();
			return MdbRenderImmediate( packet );
		}
		mdb.pendingMdbRenders.push_back( *packet );
		return true;
	}

	void Renderer::FlushPendingMdbRenders()
	{
		bool const traceTiming = diag.traceCommandTimingEnabled;
		auto const started = traceTiming ? std::chrono::steady_clock::now() :
			std::chrono::steady_clock::time_point{};
		for( std::size_t first = 0; first < mdb.pendingMdbRenders.size(); ){
			std::size_t end = first + 1u;
			unsigned int expectedPacket =
				mdb.pendingMdbRenders[ first ].packet_index + 1u;
			while( end < mdb.pendingMdbRenders.size() &&
				SameMdbSourceRun( mdb.pendingMdbRenders[ first ],
					mdb.pendingMdbRenders[ end ], expectedPacket ) ){
				end++;
				expectedPacket++;
			}
			std::size_t const packetCount = end - first;
			MdbGpuMesh *rangeMesh = nullptr;
			unsigned int rangeFirstIndex = 0u;
			unsigned int rangeIndexCount = 0u;
			bool const rangeReady = packetCount > 1u &&
				GS_Environment( "GS_DISABLE_MDB_GPU" ) == nullptr &&
				GS_Environment( "GS_DISABLE_MDB_RANGE_GPU" ) == nullptr &&
				FindMdbGpuRange( mdb.pendingMdbRenders[ first ].model_handle,
					mdb.pendingMdbRenders[ first ].unit_index,
					mdb.pendingMdbRenders[ first ].packet_index,
					static_cast<unsigned int>( packetCount ), &rangeMesh,
					&rangeFirstIndex, &rangeIndexCount );
			bool rangeSubmitted = false;
			( void )MdbRenderImmediate( &mdb.pendingMdbRenders[ first ],
				rangeReady ? rangeMesh : nullptr, rangeFirstIndex,
				rangeIndexCount, &rangeSubmitted );
			if( rangeSubmitted ){
				counters.mdbRenderCount += packetCount - 1u;
				counters.mdbRangeDrawCount++;
				counters.mdbRangePacketCount += packetCount;
				for( std::size_t index = first + 1u; index < end; index++ ){
					gs::ModelMesh const *mesh = FindDecodedMesh(
						mdb.pendingMdbRenders[ index ].model_handle,
						mdb.pendingMdbRenders[ index ].unit_index,
						mdb.pendingMdbRenders[ index ].packet_index );
					if( mesh != nullptr ) counters.mdbVertexCount += mesh->vertices.size();
				}
			}else{
				for( std::size_t index = first + 1u; index < end; index++ ){
					( void )MdbRenderImmediate( &mdb.pendingMdbRenders[ index ] );
				}
			}
			if( packetCount > 1u &&
				GS_Environment( "GS_TRACE_MDB_RANGE" ) != nullptr ){
				std::fprintf( stderr,
					"[mdb-range] frame=%u model=%u unit=%u packet=%u "
					"count=%zu indices=%u ready=%u submitted=%u\n",
					ACT_FrameCount, mdb.pendingMdbRenders[ first ].model_handle,
					mdb.pendingMdbRenders[ first ].unit_index,
					mdb.pendingMdbRenders[ first ].packet_index, packetCount,
					rangeIndexCount, rangeReady ? 1u : 0u,
					rangeSubmitted ? 1u : 0u );
			}
			first = end;
		}
		mdb.pendingMdbRenders.clear();
		if( traceTiming ){
			counters.mdbFlushTimeNs += static_cast<unsigned long long>(
				std::chrono::duration_cast<std::chrono::nanoseconds>(
					std::chrono::steady_clock::now() - started ).count() );
			counters.mdbFlushTimedCount++;
		}
	}
}
