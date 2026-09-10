/* The skinned-model (EVM) consumer: the joint palette, pass planning, GPU
   meshes, the raw VIF-stream fallback, and the character-skin hook consulted at
   the head of each run. */

#include "pc_renderer_internal.hpp"

namespace gs::render
{
	EvmGpuMesh *Renderer::FindEvmGpuMesh( unsigned long long key,
		gs::ModelMesh const &mesh )
	{
		auto const found = evm.evmGpuMeshCache.find( key );
		if( found != evm.evmGpuMeshCache.end() ) return &found->second;
		if( mesh.vertices.empty() || mesh.indices.empty() ||
			mesh.vertices.size() > std::numeric_limits<unsigned int>::max() ||
			mesh.indices.size() > std::numeric_limits<unsigned int>::max() ){
			return nullptr;
		}
		EvmGpuMesh resource{};
		std::vector<EvmGpuVertex> vertices( mesh.vertices.size() );
		for( std::size_t index = 0; index < mesh.vertices.size(); index++ ){
			gs::ModelVertex const &source = mesh.vertices[ index ];
			EvmGpuVertex &destination = vertices[ index ];
			destination.position[ 0 ] = source.x;
			destination.position[ 1 ] = source.y;
			destination.position[ 2 ] = source.z;
			destination.normal[ 0 ] = source.nx;
			destination.normal[ 1 ] = source.ny;
			destination.normal[ 2 ] = source.nz;
			destination.uv[ 0 ] = source.u;
			destination.uv[ 1 ] = source.v;
			float totalWeight = 0.0F;
			for( unsigned int influence = 0; influence < 4u; influence++ ){
				if( source.joints[ influence ] >= EvmJointCapacity ) return nullptr;
				destination.joints[ influence ] = source.joints[ influence ];
				destination.weights[ influence ] = source.weights[ influence ];
				totalWeight += source.weights[ influence ];
				if( source.weights[ influence ] != 0.0F ){
					resource.highestJointIndex = std::max(
						resource.highestJointIndex, source.joints[ influence ] );
				}
			}
			if( !std::isfinite( totalWeight ) || totalWeight <= 0.0F ) return nullptr;
		}
		for( std::uint32_t index : mesh.indices ){
			if( index >= vertices.size() ) return nullptr;
		}
		D3D11_BUFFER_DESC vertexDescription{};
		vertexDescription.ByteWidth = static_cast<UINT>(
			vertices.size() * sizeof( EvmGpuVertex ) );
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
		resource.vertexHash = HashEvmBytes( vertices.data(),
			vertices.size() * sizeof( EvmGpuVertex ) );
		resource.indexHash = HashEvmBytes( mesh.indices.data(),
			mesh.indices.size() * sizeof( mesh.indices[ 0 ] ) );
		auto const inserted = evm.evmGpuMeshCache.emplace( key, resource );
		return &inserted.first->second;
	}

	EvmGpuMesh *Renderer::FindEvmGpuRangeMesh( unsigned int modelHandle,
		unsigned int unitIndex )
	{
		unsigned long long const key =
			( static_cast<unsigned long long>( modelHandle ) << 32u ) |
			static_cast<unsigned long long>( unitIndex );
		auto const found = evm.evmGpuRangeMeshCache.find( key );
		if( found != evm.evmGpuRangeMeshCache.end() ) return &found->second;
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
		std::vector<EvmGpuVertex> vertices;
		std::vector<std::uint32_t> indices;
		EvmGpuMesh resource{};
		for( gs::ModelMesh const *packet : packets ){
			if( packet->vertices.empty() || packet->indices.empty() ||
				packet->vertices.size() > std::numeric_limits<unsigned int>::max() ||
				packet->indices.size() > std::numeric_limits<unsigned int>::max() ||
				vertices.size() > std::numeric_limits<unsigned int>::max() -
					packet->vertices.size() ||
				indices.size() > std::numeric_limits<unsigned int>::max() -
					packet->indices.size() ) return nullptr;
			EvmGpuMesh::Range range{};
			range.packetIndex = packet->packet_index;
			range.firstIndex = static_cast<unsigned int>( indices.size() );
			range.indexCount = static_cast<unsigned int>( packet->indices.size() );
			unsigned int const vertexBase = static_cast<unsigned int>( vertices.size() );
			for( gs::ModelVertex const &source : packet->vertices ){
				EvmGpuVertex destination{};
				destination.position[ 0 ] = source.x;
				destination.position[ 1 ] = source.y;
				destination.position[ 2 ] = source.z;
				destination.normal[ 0 ] = source.nx;
				destination.normal[ 1 ] = source.ny;
				destination.normal[ 2 ] = source.nz;
				destination.uv[ 0 ] = source.u;
				destination.uv[ 1 ] = source.v;
				float totalWeight = 0.0F;
				for( unsigned int influence = 0; influence < 4u; influence++ ){
					if( source.joints[ influence ] >= EvmJointCapacity ) return nullptr;
					destination.joints[ influence ] = source.joints[ influence ];
					destination.weights[ influence ] = source.weights[ influence ];
					totalWeight += source.weights[ influence ];
					if( source.weights[ influence ] != 0.0F ){
						resource.highestJointIndex = std::max(
							resource.highestJointIndex, source.joints[ influence ] );
					}
				}
				if( !std::isfinite( totalWeight ) || totalWeight <= 0.0F ) return nullptr;
				vertices.push_back( destination );
			}
			for( std::uint32_t index : packet->indices ){
				if( index >= packet->vertices.size() ) return nullptr;
				indices.push_back( vertexBase + index );
			}
			range.vertexHash = HashEvmBytes( vertices.data() + vertexBase,
				packet->vertices.size() * sizeof( EvmGpuVertex ) );
			range.indexHash = HashEvmBytes( packet->indices.data(),
				packet->indices.size() * sizeof( packet->indices[ 0 ] ) );
			resource.ranges.push_back( range );
		}
		D3D11_BUFFER_DESC vertexDescription{};
		vertexDescription.ByteWidth = static_cast<UINT>(
			vertices.size() * sizeof( EvmGpuVertex ) );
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
		auto const inserted = evm.evmGpuRangeMeshCache.emplace( key, std::move( resource ) );
		return &inserted.first->second;
	}

	bool Renderer::FindEvmGpuRange( unsigned int modelHandle,
		unsigned int unitIndex, unsigned int firstPacket,
		unsigned int packetCount, EvmGpuMesh **meshOutput,
		unsigned int *firstIndexOutput, unsigned int *indexCountOutput )
	{
		if( meshOutput == nullptr || firstIndexOutput == nullptr ||
			indexCountOutput == nullptr || packetCount < 2u ) return false;
		EvmGpuMesh *mesh = FindEvmGpuRangeMesh( modelHandle, unitIndex );
		if( mesh == nullptr ) return false;
		auto range = std::find_if( mesh->ranges.begin(), mesh->ranges.end(),
			[firstPacket]( EvmGpuMesh::Range const &value ){
				return value.packetIndex == firstPacket;
			} );
		if( range == mesh->ranges.end() ) return false;
		unsigned int firstIndex = range->firstIndex;
		unsigned int indexCount = 0u;
		unsigned int expectedPacket = firstPacket;
		unsigned int expectedIndex = firstIndex;
		for( unsigned int count = 0; count < packetCount; count++ ){
			if( range == mesh->ranges.end() || range->packetIndex != expectedPacket ||
				range->firstIndex != expectedIndex || range->indexCount == 0u ||
				indexCount > std::numeric_limits<unsigned int>::max() - range->indexCount ){
				return false;
			}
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

	bool Renderer::DrawEvmGpuMesh( unsigned long long meshKey,
		gs::ModelMesh const &sourceMesh,
		GS_NATIVE_MDB_TEXTURE const &passTexture,
		unsigned long long passTex0, bool texturesEnabled,
		bool generatedShadeUv, bool opaqueSmap, unsigned int drawMode,
		bool cullCounterClockwise, float const fogParameters[ 4 ],
		unsigned int fogColor, unsigned int scanMask, EvmGpuMesh *rangeMesh,
		unsigned int rangeFirstIndex, unsigned int rangeIndexCount )
	{
		EvmGpuMesh *mesh = rangeMesh != nullptr ? rangeMesh :
			FindEvmGpuMesh( meshKey, sourceMesh );
		unsigned int const drawIndexCount = rangeIndexCount != 0u ?
			rangeIndexCount : ( mesh != nullptr ? mesh->indexCount : 0u );
		if( mesh == nullptr || mesh->indexCount == 0 ||
			rangeFirstIndex > mesh->indexCount ||
			drawIndexCount > mesh->indexCount - rangeFirstIndex ||
			mesh->highestJointIndex >= evm.boundJointCount ||
			evm.evmVertexShader == nullptr || evm.evmInputLayout == nullptr ||
			evm.evmPixelShader == nullptr ||
			evm.evmJointConstants == nullptr || evm.evmInitConstants == nullptr ||
			evm.evmLocalConstants == nullptr || evm.evmDrawConstants == nullptr ) return false;
		bool const profileEvmGpu = diag.traceCommandTimingEnabled;
		auto const evmGpuStarted = profileEvmGpu ?
			std::chrono::steady_clock::now() :
			std::chrono::steady_clock::time_point{};
		GS_NATIVE_TEXTURE_INFO textureInfo{};
		DirectTextureResource *texture = nullptr;
		ID3D11SamplerState *sampler = nullptr;
		int samplerIndex = -1;
		if( texturesEnabled ){
			if( GS_NativeTextureCopyInfo( passTexture.texture_handle,
				&textureInfo ) == 0 || textureInfo.texel_width == 0u ||
				textureInfo.texel_height == 0u ) return false;
			texture = GetDirectTexture( passTexture.texture_handle );
			samplerIndex = DirectSamplerIndex( passTexture.state.wrap.value,
				passTexture.state.sampling.value );
			sampler = samplerIndex >= 0 ? GetDirectSampler( samplerIndex ) : nullptr;
			if( texture == nullptr || sampler == nullptr ) return false;
		}
		GS_NATIVE_GS_TEST test{};
		if( GS_NativeDecodeGsTest( gsState.gsRegisters[ GS_NATIVE_GS_TEST_1 ], &test ) == 0 ) return false;
		GS_NATIVE_GS_TEST_COLOR_PASS testPasses[ 2 ]{};
		unsigned int const testPassCount = GS_NativeBuildGsTestColorPasses(
			&test, testPasses );
		GS_NATIVE_GS_BLEND blend{};
		unsigned long long const alphaRegister = gsState.gsRegisters[ GS_NATIVE_GS_ALPHA_1 ];
		if( GS_NativeDecodeGsBlend( alphaRegister, &blend ) == 0 ) return false;
		if( evm.evmMatrices.size() > EvmJointCapacity ) return false;
		EvmDrawShaderConstants drawConstants{};
		if( generatedShadeUv ){
			float shadeScale[ 4 ]{};
			float shadeOffset[ 4 ]{};
			std::memcpy( shadeScale, passTexture.state.shade_scale,
				sizeof( shadeScale ) );
			std::memcpy( shadeOffset, passTexture.state.shade_offset,
				sizeof( shadeOffset ) );
			drawConstants.uvTransform[ 0 ] = shadeOffset[ 0 ];
			drawConstants.uvTransform[ 1 ] = shadeOffset[ 1 ];
			drawConstants.uvTransform[ 2 ] = shadeScale[ 0 ];
			drawConstants.uvTransform[ 3 ] = shadeScale[ 1 ];
		}else{
			drawConstants.uvTransform[ 0 ] = passTexture.u_offset;
			drawConstants.uvTransform[ 1 ] = passTexture.v_offset;
			drawConstants.uvTransform[ 2 ] = passTexture.u_scale;
			drawConstants.uvTransform[ 3 ] = passTexture.v_scale;
		}
		drawConstants.texelOrigin[ 0 ] = texturesEnabled ?
			static_cast<float>( textureInfo.texel_offset_x ) : 0.0F;
		drawConstants.texelOrigin[ 1 ] = texturesEnabled ?
			static_cast<float>( textureInfo.texel_offset_y ) : 0.0F;
		drawConstants.texelOrigin[ 2 ] = static_cast<float>( 1u <<
			static_cast<unsigned int>( ( passTex0 >> 26u ) & 0x0fu ) );
		drawConstants.texelOrigin[ 3 ] = static_cast<float>( 1u <<
			static_cast<unsigned int>( ( passTex0 >> 30u ) & 0x0fu ) );
		drawConstants.texelSize[ 0 ] = texturesEnabled ?
			static_cast<float>( textureInfo.texel_width ) : 1.0F;
		drawConstants.texelSize[ 1 ] = texturesEnabled ?
			static_cast<float>( textureInfo.texel_height ) : 1.0F;
		drawConstants.texelSize[ 2 ] = 1.0F;
		drawConstants.texelSize[ 3 ] = 1.0F;

		drawConstants.polyAlpha[ 0 ] = generatedShadeUv ? std::clamp(
			static_cast<float>( evm.evmLocalState.poly_alpha ) / 128.0F,
			0.0F, 1.0F ) : 1.0F;
		drawConstants.polyAlpha[ 1 ] = generatedShadeUv ? 1.0F : 0.0F;
		drawConstants.polyAlpha[ 2 ] = opaqueSmap ? 1.0F : 0.0F;
		drawConstants.polyAlpha[ 3 ] = diag.evmUvDiagnostic ? 2.0F :
			( diag.rawEvmTextureDiagnostic ? 1.0F : 0.0F );
		drawConstants.shadeParam[ 1 ] = static_cast<float>(
			GS_NativeEvmShadeLightColumn( drawMode ) );
		drawConstants.shadeParam[ 0 ] = drawConstants.shadeParam[ 1 ] != 0.0F ? 1.0F -
			static_cast<float>( evm.evmLocalState.fade ) * 0.0078125F : 0.0F;
		FramebufferResource const *activeColor = ColorFramebuffer(
			targets.activeFramebuffer.color );
		unsigned int const physicalHeight = activeColor != nullptr ?
			activeColor->physicalHeight :
			std::max( 1u, static_cast<unsigned int>( targets.logicalHeight ) );
		bool const diagnosticDisableDepth = diag.disableDepthDiagnostic;
		bool const diagnosticDisableCull = diag.disableCullDiagnostic;
		bool const diagnosticDisableAlpha = diag.disableAlphaDiagnostic;
		bool const diagnosticDisableTexture = diag.disableTextureDiagnostic;
		ID3D11ShaderResourceView *textureView = texture != nullptr ? texture->view : nullptr;
		bool const zbufWritesDepth = GS_NativeGsDepthWrites(
			gsState.gsRegisters[ GS_NATIVE_GS_ZBUF_1 ], 1u ) != 0;
		ID3D11DepthStencilState *depthState = diagnosticDisableDepth ?
			GsAlwaysDepthState() : GsDepthState( test, zbufWritesDepth );
		ID3D11RasterizerState *rasterizerState =
			cullCounterClockwise && !diagnosticDisableCull ?
			gsState.mdbCullRasterizer : gsState.directRasterizer;

		bool const cacheEnabled = evm.activeEvmGpuStateRun &&
			diag.enableEvmGpuStateCache && !diag.disableEvmGpuStateCache;
		bool const constantsUnchanged = evm.evmGpuStateCacheValid &&
			std::memcmp( &evm.cachedEvmDrawConstants, &drawConstants, sizeof( drawConstants ) ) == 0;
		auto const evmGpuMaterialFinished = profileEvmGpu ?
			std::chrono::steady_clock::now() :
			std::chrono::steady_clock::time_point{};
		if( !cacheEnabled || !constantsUnchanged ){
			dev.context->UpdateSubresource( evm.evmDrawConstants, 0, nullptr, &drawConstants, 0, 0 );
			counters.evmDrawConstantsUploadCount++;
		}else{
			counters.evmDrawConstantsReuseCount++;
		}
		auto const evmGpuUpdateFinished = profileEvmGpu ?
			std::chrono::steady_clock::now() :
			std::chrono::steady_clock::time_point{};
		UINT const stride = sizeof( EvmGpuVertex );
		UINT const offset = 0u;
		dev.context->IASetInputLayout( evm.evmInputLayout );
		dev.context->IASetVertexBuffers( 0, 1, &mesh->vertices, &stride, &offset );
		dev.context->IASetIndexBuffer( mesh->indices, DXGI_FORMAT_R32_UINT, 0u );
		dev.context->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
		bool const pipelineUnchanged = evm.evmGpuStateCacheValid &&
			evm.cachedEvmTextureView == textureView && evm.cachedEvmSampler == sampler &&
			evm.cachedEvmDepthState == depthState &&
			evm.cachedEvmRasterizer == rasterizerState;
		if( !cacheEnabled || !pipelineUnchanged ){
			dev.context->VSSetShader( evm.evmVertexShader, nullptr, 0 );
			dev.context->VSSetConstantBuffers( 0, 1, &gsState.directConstants );
			dev.context->VSSetConstantBuffers( 1, 1, &evm.evmJointConstants );
			dev.context->VSSetConstantBuffers( 2, 1, &evm.evmInitConstants );
			dev.context->VSSetConstantBuffers( 3, 1, &evm.evmLocalConstants );
			dev.context->VSSetConstantBuffers( 4, 1, &evm.evmDrawConstants );
			dev.context->PSSetShader( evm.evmPixelShader, nullptr, 0 );
			dev.context->PSSetConstantBuffers( 0, 1, &gsState.directConstants );
			dev.context->PSSetConstantBuffers( 4, 1, &evm.evmDrawConstants );
			dev.context->PSSetShaderResources( 0, 1, &textureView );
			dev.context->PSSetSamplers( 0, 1, &sampler );
			dev.context->OMSetDepthStencilState( depthState, 0u );
			dev.context->RSSetState( rasterizerState );
			counters.evmPipelineBindCount++;
		}else{
			counters.evmPipelineReuseCount++;
		}
		if( cacheEnabled ){
			evm.cachedEvmDrawConstants = drawConstants;
			evm.cachedEvmTextureView = textureView;
			evm.cachedEvmSampler = sampler;
			evm.cachedEvmDepthState = depthState;
			evm.cachedEvmRasterizer = rasterizerState;
			evm.evmGpuStateCacheValid = true;
		}
		auto const evmGpuBindFinished = profileEvmGpu ?
			std::chrono::steady_clock::now() :
			std::chrono::steady_clock::time_point{};
		float const fogRed = static_cast<float>( fogColor & 0xffu ) / 255.0F;
		float const fogGreen = static_cast<float>( ( fogColor >> 8u ) & 0xffu ) /
			255.0F;
		float const fogBlue = static_cast<float>( ( fogColor >> 16u ) & 0xffu ) /
			255.0F;
		for( unsigned int testPassIndex = 0; testPassIndex < testPassCount;
			testPassIndex++ ){
			GS_NATIVE_GS_TEST_COLOR_PASS const &testPass = testPasses[ testPassIndex ];
			dev.context->OMSetDepthStencilState(
				testPass.write_depth != 0 && zbufWritesDepth ?
				depthState : ( diagnosticDisableDepth ? GsAlwaysDepthState() :
					GsDepthState( test, false ) ), 0u );
			for( unsigned int passIndex = 0; passIndex < blend.pass_count; passIndex++ ){
				GS_NATIVE_GS_BLEND_PASS const &blendPass = blend.passes[ passIndex ];
				DirectShaderConstants const constants = {
					.logicalSize = { targets.logicalWidth, targets.logicalHeight },
					.forceRgbWhite = blendPass.force_rgb_white != 0 ? 1.0F : 0.0F,
					.useTexture = texturesEnabled &&
						!diagnosticDisableTexture ? 1.0F : 0.0F,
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
					.useFog = 1u,
					.scanMask = scanMask,
					.physicalHeight = physicalHeight,
					.glowBoost = diag.glowBoost,
					.evmLightMode = diag.evmLightMode
				};
				SetDirectConstants( constants );
				if( !SetDirectBlend( blendPass, alphaRegister, passIndex,
					blend.fixed_factor, testPass.write_color != 0,
					testPass.write_alpha != 0 ) ) return false;
				if( GS_Environment( "GS_TRACE_EVM_BLEND" ) != nullptr &&
					( diag.traceEvmFrame == nullptr || ACT_FrameCount ==
						static_cast<unsigned int>( std::strtoul(
							diag.traceEvmFrame, nullptr, 0 ) ) ) ){
					std::fprintf( stderr,
						"[evm-pass] frame=%u pass=%u/%u tfx=%u talpha=%u en=%u cs=%u cd=%u cop=%u white=%u alpha=%016llx verts=%u\n",
						ACT_FrameCount, passIndex, blend.pass_count,
						static_cast<unsigned int>( ( passTex0 >> 35u ) & 3u ),
						static_cast<unsigned int>( ( passTex0 >> 34u ) & 1u ),
						blendPass.enabled, blendPass.color_source,
						blendPass.color_destination, blendPass.color_operation,
						blendPass.force_rgb_white,
						static_cast<unsigned long long>( alphaRegister ), drawIndexCount );
				}
				dev.context->DrawIndexed( drawIndexCount, rangeFirstIndex, 0 );
			}
		}
		if( profileEvmGpu ){
			auto const evmGpuFinished = std::chrono::steady_clock::now();
			counters.evmGpuMaterialTimeNs += static_cast<unsigned long long>(
				std::chrono::duration_cast<std::chrono::nanoseconds>(
					evmGpuMaterialFinished - evmGpuStarted ).count() );
			counters.evmGpuUpdateTimeNs += static_cast<unsigned long long>(
				std::chrono::duration_cast<std::chrono::nanoseconds>(
					evmGpuUpdateFinished - evmGpuMaterialFinished ).count() );
			counters.evmGpuBindTimeNs += static_cast<unsigned long long>(
				std::chrono::duration_cast<std::chrono::nanoseconds>(
					evmGpuBindFinished - evmGpuUpdateFinished ).count() );
			counters.evmGpuDrawTimeNs += static_cast<unsigned long long>(
				std::chrono::duration_cast<std::chrono::nanoseconds>(
					evmGpuFinished - evmGpuBindFinished ).count() );
			counters.evmGpuProfileCount++;
		}
		return true;
	}

	void Renderer::EvmInit( GS_NATIVE_EVM_INIT_PACKET const *packet )
	{
		if( packet == nullptr ) return;
		std::memcpy( &evm.evmInitState, packet, sizeof( evm.evmInitState ) );

		GS_NativeEvmTextureStateReset( &evm.evmTextureState );

		gsState.gsRegisters[ GS_NATIVE_GS_TEST_1 ] = gsState.frameTestValue;
		EvmInitShaderConstants constants{};
		std::memcpy( constants.eyePerspective, evm.evmInitState.eye_pers,
			sizeof( constants.eyePerspective ) );
		dev.context->UpdateSubresource( evm.evmInitConstants, 0, nullptr,
			&constants, 0, 0 );
		evm.evmInitStateValid = true;
		counters.evmInitCount++;
	}

	void Renderer::EvmLocal( GS_NATIVE_EVM_LOCAL_PARAM const *packet )
	{
		if( packet == nullptr || packet->matrix_count == 0u ||
			packet->matrix_count > 512u ||
			packet->matrix_data_size != packet->matrix_count * 64u ){
			counters.evmLocalRejectCount++;
			return;
		}
		std::memcpy( &evm.evmLocalState, packet, sizeof( evm.evmLocalState ) );
		auto const *source = reinterpret_cast<float const *>( packet + 1 );
		evm.evmMatrices.resize( packet->matrix_count );
		std::memcpy( evm.evmMatrices.data(), source, packet->matrix_data_size );
		if( diag.traceEvmFrame != nullptr && ACT_FrameCount ==
			static_cast<unsigned int>( std::strtoul(
				diag.traceEvmFrame, nullptr, 0 ) ) ){
			auto const &root = evm.evmMatrices[ 0 ];
			std::fprintf( stderr,
				"[evm-frame-local] frame=%u model=%u matrices=%u "
				"create=%08x flags=%08x fade=%u alpha=%d "
				"root=(%.7g,%.7g,%.7g,%.7g)\n",
				ACT_FrameCount, packet->model_handle, packet->matrix_count,
				packet->create_flags, packet->model_flags, packet->fade,
				packet->poly_alpha, root[ 12 ], root[ 13 ], root[ 14 ], root[ 15 ] );
		}
		if( packet->matrix_count <= EvmJointCapacity ){

			D3D11_MAPPED_SUBRESOURCE mapped{};
			if( FAILED( dev.context->Map( evm.evmJointConstants, 0,
				D3D11_MAP_WRITE_DISCARD, 0, &mapped ) ) ){
				counters.evmLocalRejectCount++;
				return;
			}
			std::memcpy( mapped.pData, evm.evmMatrices.data(),
				evm.evmMatrices.size() * sizeof( evm.evmMatrices[ 0 ] ) );
			dev.context->Unmap( evm.evmJointConstants, 0 );
			EvmLocalShaderConstants local{};
			std::memcpy( local.lightDirection, evm.evmLocalState.light_dir,
				sizeof( local.lightDirection ) );
			std::memcpy( local.lightColor, evm.evmLocalState.light_col,
				sizeof( local.lightColor ) );
			if( GS_Environment( "GS_TRACE_EVM_LIGHTCOL" ) != nullptr ){
				float const ( *lc )[ 4 ] = evm.evmLocalState.light_col;
				std::fprintf( stderr,
					"[evm-lightcol] frame=%u model=%u colour=(%.1f,%.1f,%.1f) "
					"row1=(%.1f,%.1f,%.1f) row2=(%.1f,%.1f,%.1f) ambient=(%.1f,%.1f,%.1f)\n",
					ACT_FrameCount, packet->model_handle,
					lc[ 0 ][ 0 ], lc[ 0 ][ 1 ], lc[ 0 ][ 2 ],
					lc[ 1 ][ 0 ], lc[ 1 ][ 1 ], lc[ 1 ][ 2 ],
					lc[ 2 ][ 0 ], lc[ 2 ][ 1 ], lc[ 2 ][ 2 ],
					lc[ 3 ][ 0 ], lc[ 3 ][ 1 ], lc[ 3 ][ 2 ] );
			}
			dev.context->UpdateSubresource( evm.evmLocalConstants, 0, nullptr,
				&local, 0, 0 );
		}
		if( diag.traceEvmEnabled ){
			static unsigned int nonfiniteTraceCount = 0;
			for( unsigned int matrixIndex = 0;
				matrixIndex < packet->matrix_count && nonfiniteTraceCount < 24u;
				matrixIndex++ ){
				auto const &matrix = evm.evmMatrices[ matrixIndex ];
				bool finite = true;
				for( float lane : matrix ) finite = finite && std::isfinite( lane );
				if( finite ) continue;
				nonfiniteTraceCount++;
				std::fprintf( stderr,
					"[evm-local-nonfinite] local=%llu matrix=%u/%u "
					"create=%08x flags=%08x values="
					"%.9g,%.9g,%.9g,%.9g;%.9g,%.9g,%.9g,%.9g;"
					"%.9g,%.9g,%.9g,%.9g;%.9g,%.9g,%.9g,%.9g\n",
					counters.evmLocalCount + 1u, matrixIndex, packet->matrix_count,
					packet->create_flags, packet->model_flags,
					matrix[ 0 ], matrix[ 1 ], matrix[ 2 ], matrix[ 3 ],
					matrix[ 4 ], matrix[ 5 ], matrix[ 6 ], matrix[ 7 ],
					matrix[ 8 ], matrix[ 9 ], matrix[ 10 ], matrix[ 11 ],
					matrix[ 12 ], matrix[ 13 ], matrix[ 14 ], matrix[ 15 ] );
			}
		}
		evm.boundJointCount = evm.evmMatrices.size();
		evm.evmLocalStateValid = true;
		evm.evmLocalGeneration++;
		counters.evmLocalCount++;
	}

	/* Counts a refused EVM packet, and says why when the frame is traced. */
	bool Renderer::RejectEvm( GS_NATIVE_EVM_RENDER const *packet,
		unsigned int reason )
	{
		if( reason < counters.evmRenderRejectCount.size() ){
			counters.evmRenderRejectCount[ reason ]++;
		}
		if( packet != nullptr && diag.traceEvmCompare && diag.traceEvmFrame != nullptr &&
			ACT_FrameCount == std::strtoul( diag.traceEvmFrame, nullptr, 0 ) ){
			std::fprintf( stderr,
				"[evm-frame-reject] frame=%u reason=%u model=%u unit=%u "
				"packet=%u kind=%u flags=%08x/%08x texture=%x streams=%u/%u/%u\n",
				ACT_FrameCount, reason, packet->model_handle, packet->unit_index,
				packet->packet_index, packet->packet_kind, packet->draw_flags,
				packet->effective_draw_flags, packet->texture_mask,
				packet->stream_size[ 0 ], packet->stream_size[ 1 ],
				packet->stream_size[ 2 ] );
		}
		return false;
	}

	bool Renderer::EvmRenderImmediate( GS_NATIVE_EVM_RENDER const *packet )
	{
		if( packet == nullptr || !evm.evmInitStateValid || !evm.evmLocalStateValid ||
			packet->packet_kind > 1u ||
			( packet->draw_mode != 0u && packet->draw_mode != 2u ) ||
			packet->vertex_count < 3u || packet->vertex_count > 65535u ||
			packet->stream_width == 0u || packet->stream_width > 32u ||
			packet->uv_slot > 7u ||
			packet->unit_palette_count > 8u ){
			if( counters.evmRenderCount == 1u && diag.traceEvmEnabled ){
				std::fprintf( stderr,
					"[evm-reject] init=%u local=%u kind=%u mode=%u "
					"unit=%u packet=%u verts=%u widths=%u/%u dest=%u "
					"uv=%u palette=%u flags=%08x/%08x mscal=%d\n",
					evm.evmInitStateValid ? 1u : 0u,
					evm.evmLocalStateValid ? 1u : 0u,
					packet != nullptr ? packet->packet_kind : ~0u,
					packet != nullptr ? packet->draw_mode : ~0u,
					packet != nullptr ? packet->unit_index : ~0u,
					packet != nullptr ? packet->packet_index : ~0u,
					packet != nullptr ? packet->vertex_count : 0u,
					packet != nullptr ? packet->stream_width : 0u,
					packet != nullptr ? packet->unit_stream_width : 0u,
					packet != nullptr ? packet->stream_dest : 0u,
					packet != nullptr ? packet->uv_slot : ~0u,
					packet != nullptr ? packet->unit_palette_count : ~0u,
					packet != nullptr ? packet->draw_flags : 0u,
					packet != nullptr ? packet->effective_draw_flags : 0u,
					packet != nullptr ? packet->mscal_code : 0 );
			}
			return RejectEvm( packet, 0 );
		}
		if( diag.traceEvmFrame != nullptr && ACT_FrameCount ==
			static_cast<unsigned int>( std::strtoul(
				diag.traceEvmFrame, nullptr, 0 ) ) ){
			std::fprintf( stderr,
				"[evm-frame-draw] frame=%u local=%u model=%u "
				"unit=%u packet=%u kind=%u verts=%u flags=%08x/%08x\n",
				ACT_FrameCount, evm.evmLocalState.model_handle, packet->model_handle,
				packet->unit_index, packet->packet_index, packet->packet_kind,
				packet->vertex_count, packet->draw_flags,
				packet->effective_draw_flags );
		}
		if( diag.traceEvmEnabled &&
			evm.evmLocalState.model_handle != packet->model_handle ){
			std::fprintf( stderr,
				"[evm-model-pair] frame=%u local=%u draw=%u "
				"unit=%u packet=%u matrices=%u\n",
				ACT_FrameCount, evm.evmLocalState.model_handle,
				packet->model_handle, packet->unit_index,
				packet->packet_index, evm.evmLocalState.matrix_count );
		}
		if( diag.traceEvmEnabled ){
			static std::vector<unsigned int> tracedModelHandles;
			if( std::find( tracedModelHandles.begin(), tracedModelHandles.end(),
				packet->model_handle ) == tracedModelHandles.end() ){
				tracedModelHandles.push_back( packet->model_handle );
				gs::DecodedModel model;
				if( gs::CopyDecodedModel( packet->model_handle, model ) ){
					std::fprintf( stderr,
						"[evm-model] frame=%u handle=%u id=%08x "
						"magic=%08x matrices=%d parts=%d units=%d meshes=%zu\n",
						ACT_FrameCount, packet->model_handle,
						model.descriptor.id, model.descriptor.magic,
						model.descriptor.matrix_count,
						model.descriptor.part_count,
						model.descriptor.unit_count, model.meshes.size() );
				}
			}
		}
		if( ( packet->texture_mask & ~7u ) != 0u ) return RejectEvm( packet, 1 );
		if( diag.traceEvmTrianglePointEnabled ){
			static unsigned int triangleTracePacketCount = 0u;
			if( triangleTracePacketCount++ < 96u ){
				std::fprintf( stderr,
					"[evm-triangle-subject] frame=%u model=%u unit=%u packet=%u verts=%u\\n",
					ACT_FrameCount, packet->model_handle, packet->unit_index,
					packet->packet_index, packet->vertex_count );
			}
		}
		unsigned int const textureMaskBefore =
			GS_NativeEvmTextureStateApply( &evm.evmTextureState, packet );
		unsigned int const activeTextureMask =
			GS_NativeEvmActiveTextureMask( packet->effective_draw_flags );
		int const multiTextureType = GS_NativeEvmClassifyMultiTexture(
			&evm.evmTextureState, activeTextureMask,
				packet->effective_draw_flags );
		bool const diagnosticColorEvmUnits = diag.colorEvmUnitsModel != nullptr &&
			packet->model_handle == std::strtoul(
				diag.colorEvmUnitsModel, nullptr, 0 );

		if( diag.skipEvmModel != nullptr && packet->model_handle ==
			std::strtoul( diag.skipEvmModel, nullptr, 0 ) ){
			if( ( diag.skipEvmUnit == nullptr || packet->unit_index ==
				std::strtoul( diag.skipEvmUnit, nullptr, 0 ) ) &&
				( diag.skipEvmPacket == nullptr || packet->packet_index ==
					std::strtoul( diag.skipEvmPacket, nullptr, 0 ) ) ) return true;
		}
		for( unsigned int index = 0; index < 3u; index++ ){
			if( ( packet->texture_mask & ( 1u << index ) ) != 0u ){
				counters.evmTextureCount++;
			}
		}
		if( diag.traceEvmEnabled ){
			static unsigned int textureTraceCount = 0;
			char const *traceTextureModel = GS_Environment(
				"GS_TRACE_EVM_MODEL" );
			char const *traceTextureUnit = GS_Environment(
				"GS_TRACE_EVM_UNIT" );
			bool const traceTextureSelected =
				( diag.traceEvmFrame == nullptr || ACT_FrameCount == std::strtoul(
					diag.traceEvmFrame, nullptr, 0 ) ) &&
				( traceTextureModel == nullptr || packet->model_handle ==
					std::strtoul( traceTextureModel, nullptr, 0 ) ) &&
				( traceTextureUnit == nullptr || packet->unit_index ==
					std::strtoul( traceTextureUnit, nullptr, 0 ) );
			bool const traceAllTextures = GS_Environment(
				"GS_TRACE_EVM_ALL_PACKETS" ) != nullptr;
			if( traceTextureSelected &&
				( traceAllTextures || textureTraceCount < 48u ) &&
				( packet->texture_mask != 1u || activeTextureMask != 1u ) ){
				float texture2Scale[ 4 ]{};
				float texture2Offset[ 4 ]{};
				std::memcpy( texture2Scale,
					evm.evmTextureState.texture[ 2 ].state.shade_scale,
					sizeof( texture2Scale ) );
				std::memcpy( texture2Offset,
					evm.evmTextureState.texture[ 2 ].state.shade_offset,
					sizeof( texture2Offset ) );
				unsigned long long const baseTex0 = evm.evmTextureState.texture[ 0 ].state.image.value;
				unsigned long long const baseAlpha = evm.evmTextureState.texture[ 0 ].state.blend.value;
				unsigned long long const texture2Tex0 = evm.evmTextureState.texture[ 2 ].state.image.value;
				unsigned long long const texture2Alpha = evm.evmTextureState.texture[ 2 ].state.blend.value;
				GS_NATIVE_TEXTURE_INFO baseInfo{};
				GS_NativeTextureCopyInfo(
					evm.evmTextureState.texture[ 0 ].texture_handle, &baseInfo );
				GS_NATIVE_TEXTURE_INFO texture2Info{};
				GS_NativeTextureCopyInfo(
					evm.evmTextureState.texture[ 2 ].texture_handle, &texture2Info );
				textureTraceCount++;
				std::fprintf( stderr,
					"[evm-texture] unit=%u packet=%u kind=%u "
					"flags=%08x/%08x uv=%u mscal=%d update=%x state=%x->%x "
					"active=%x type=%d ir=%u streams=%u/%u/%u c=%u@%u handles=%u/%u/%u texflags=%08x/%08x/%08x "
					"base=%08x/%08x tex0=%016llx alpha=%016llx "
					"baseRect=%d,%d %ux%u image=%ux%u "
					"tex2=%08x/%08x state=%016llx/%016llx "
					"tex2Rect=%d,%d %ux%u image=%ux%u "
					"tex2scale=%.6g/%.6g/%.6g/%.6g "
					"tex2offset=%.6g/%.6g/%.6g/%.6g\n",
					packet->unit_index, packet->packet_index, packet->packet_kind,
					packet->draw_flags, packet->effective_draw_flags,
					packet->uv_slot, packet->mscal_code, packet->texture_mask,
					textureMaskBefore, evm.evmTextureState.valid_mask,
					activeTextureMask, multiTextureType,
					evm.evmLocalState.is_ir_mode,
					packet->stream_size[ 0 ], packet->stream_size[ 1 ],
					packet->stream_size[ 2 ], packet->unit_stream_width,
					packet->stream_dest,
					evm.evmTextureState.texture[ 0 ].texture_handle,
					evm.evmTextureState.texture[ 1 ].texture_handle,
					evm.evmTextureState.texture[ 2 ].texture_handle,
					evm.evmTextureState.texture[ 0 ].flags,
					evm.evmTextureState.texture[ 1 ].flags,
					evm.evmTextureState.texture[ 2 ].flags,
					baseInfo.tri_id, baseInfo.texture_id,
					baseTex0, baseAlpha,
					baseInfo.texel_offset_x, baseInfo.texel_offset_y,
					baseInfo.texel_width, baseInfo.texel_height,
					baseInfo.width, baseInfo.height,
					texture2Info.tri_id, texture2Info.texture_id,
					texture2Tex0, texture2Alpha,
					texture2Info.texel_offset_x, texture2Info.texel_offset_y,
					texture2Info.texel_width, texture2Info.texel_height,
					texture2Info.width, texture2Info.height,
					texture2Scale[ 0 ], texture2Scale[ 1 ], texture2Scale[ 2 ],
					texture2Scale[ 3 ], texture2Offset[ 0 ], texture2Offset[ 1 ],
					texture2Offset[ 2 ], texture2Offset[ 3 ] );
			}
		}
		bool const smapMaterial =
			multiTextureType == GS_NATIVE_EVM_MULTI_SMAP;

		unsigned int const evmScanMask =
			( packet->create_flags & 0x20u ) != 0u ? 2u : 0u;

		unsigned int const evmPassMask = GS_NativeEvmPassMask(
			multiTextureType, activeTextureMask );
		bool const wantsBasePass = !diag.disableEvmBaseDiagnostic &&
			( evmPassMask & GS_NATIVE_EVM_PASS_BASE ) != 0u;
		bool const wantsTex1Pass =
			( evmPassMask & GS_NATIVE_EVM_PASS_TEX1 ) != 0u;
		bool const wantsShadePass = !diagnosticColorEvmUnits &&
			!diag.disableEvmShadeDiagnostic &&
			( evmPassMask & GS_NATIVE_EVM_PASS_SHADE ) != 0u;
		unsigned int evmPasses[ 3 ]{};
		unsigned int const evmPassCount = GS_NativeEvmBuildPassSequence(
			multiTextureType, activeTextureMask, packet->draw_mode, evmPasses );

		bool const tex1Subset = wantsTex1Pass &&
			packet->packet_kind == 1u && packet->stream_width == 6u &&
			packet->stream_size[ 2 ] == 0u && activeTextureMask == 3u &&
			( multiTextureType == GS_NATIVE_EVM_MULTI_NORMAL2 ||
				multiTextureType == GS_NATIVE_EVM_MULTI_NORMAL3 );
		if( ( activeTextureMask & 2u ) != 0u && !tex1Subset ){
			return RejectEvm( packet, 5 );
		}
		EvmSmapOwnerTrace *smapOwner = TraceEvmSmapOwner( packet,
			smapMaterial, wantsBasePass, wantsShadePass );

		bool const evmTexturesEnabled = evm.evmLocalState.is_ir_mode == 0u &&
			!diagnosticColorEvmUnits;

		float evmFogParameters[ 4 ];
		ConvertPs2FogParameters( evm.evmInitState.fog_param,
			evmFogParameters );

		gs::ModelMesh const *cookedMeshPtr = packet->model_handle != 0u ?
			FindDecodedMesh( packet->model_handle, packet->unit_index,
				packet->packet_index ) : nullptr;
		if( packet->model_handle != 0u &&
			cookedMeshPtr != nullptr &&

			packet->stream_size[ 2 ] == 0u &&

			packet->stream_size[ 1 ] == 0u &&
			!tex1Subset && multiTextureType >= 0 &&
			( wantsBasePass || wantsShadePass ) &&
			( !wantsBasePass || !evmTexturesEnabled ||
				evm.evmTextureState.texture[ 0 ].texture_handle != 0u ) &&
			( !wantsShadePass || !evmTexturesEnabled ||
				evm.evmTextureState.texture[ 2 ].texture_handle != 0u ) ){
			gs::ModelMesh const &cookedMesh = *cookedMeshPtr;
			GS_NATIVE_MDB_TEXTURE const &texture = evm.evmTextureState.texture[ 0 ];
			GS_NATIVE_MDB_TEXTURE const &shadeTexture = evm.evmTextureState.texture[ 2 ];
			unsigned long long const tex0 = texture.state.image.value;
			unsigned long long const shadeTex0 = shadeTexture.state.image.value;
			bool const gpuEvm = !diag.disableEvmGpu && !diag.traceEvmCompare;
			if( gpuEvm ){
				bool const cullCounterClockwise =
					( packet->effective_draw_flags & ( 0x0002u | 0x0004u ) ) != 0u;
				unsigned long long const meshKey =
					( static_cast<unsigned long long>( packet->model_handle ) << 32u ) |
					( static_cast<unsigned long long>( packet->unit_index & 0xffffu ) << 16u ) |
					static_cast<unsigned long long>( packet->packet_index & 0xffffu );
				EvmGpuMesh *rangeMesh = evm.activeEvmGpuRangeMesh;
				unsigned int const rangeFirstIndex = evm.activeEvmGpuRangeFirstIndex;
				unsigned int const rangeIndexCount = evm.activeEvmGpuRangeIndexCount;
				bool gpuSubmitted = false;
				auto drawGpuPass = [&]( GS_NATIVE_MDB_TEXTURE const &passTexture,
					unsigned long long passTex0, bool generatedShadeUv ){
					gsState.gsRegisters[ GS_NATIVE_GS_PRIM ] = GS_NATIVE_PRIM_TYPE_TRIANGLE | GS_NATIVE_PRIM_GOURAUD |
						GS_NATIVE_PRIM_FOG | GS_NATIVE_PRIM_UV_COORDINATES |
						( evmTexturesEnabled ? GS_NATIVE_PRIM_TEXTURED |
							GS_NATIVE_PRIM_BLEND : 0u );
					gsState.gsRegisters[ GS_NATIVE_GS_TEX0_1 ] = passTex0;
					gsState.gsRegisters[ GS_NATIVE_GS_TEX1_1 ] = passTexture.state.sampling.value;
					gsState.gsRegisters[ GS_NATIVE_GS_CLAMP_1 ] = passTexture.state.wrap.value;
					gsState.gsRegisters[ GS_NATIVE_GS_ALPHA_1 ] = passTexture.state.blend.value;
					gsState.gsRegisters[ GS_NATIVE_GS_TEST_1 ] = gsState.frameTestValue;
					bool const accepted = DrawEvmGpuMesh( meshKey, cookedMesh,
						passTexture, passTex0, evmTexturesEnabled, generatedShadeUv,
						false, packet->draw_mode,
						cullCounterClockwise, evmFogParameters, gsState.frameFogColor,
						evmScanMask,
						rangeMesh, rangeFirstIndex, rangeIndexCount );
					gpuSubmitted = gpuSubmitted || accepted;
					return accepted;
				};
				bool gpuAccepted = true;
				for( unsigned int passIndex = 0; passIndex < evmPassCount &&
					gpuAccepted; passIndex++ ){
					if( evmPasses[ passIndex ] == GS_NATIVE_EVM_PASS_BASE && wantsBasePass ){
						gpuAccepted = drawGpuPass( texture, tex0, false );
						if( gpuAccepted ){
							counters.evmFirstPassCount++;
							if( smapOwner != nullptr ) smapOwner->baseAcceptedCount++;
						}
					}
					if( evmPasses[ passIndex ] == GS_NATIVE_EVM_PASS_SHADE && wantsShadePass ){
						gpuAccepted = drawGpuPass( shadeTexture, shadeTex0, true );
						if( gpuAccepted ){
							counters.evmShadePassCount++;
							if( smapOwner != nullptr ) smapOwner->shadeAcceptedCount++;
						}
					}
				}
				if( gpuAccepted && gpuSubmitted ){
					evm.activeEvmGpuRangeSubmitted = rangeMesh != nullptr;
					counters.evmVertexCount += rangeMesh != nullptr ?
						0u : static_cast<unsigned long long>( cookedMesh.vertices.size() );
					counters.evmTriangleCount += rangeMesh != nullptr ?
						static_cast<unsigned long long>( rangeIndexCount / 3u ) :
						static_cast<unsigned long long>( cookedMesh.indices.size() / 3u );
					counters.evmRenderAcceptedCount++;
					return true;
				}

				if( gpuSubmitted ) return RejectEvm( packet, 7 );
			}

			evm.evmGpuStateCacheValid = false;
			float const fullWidth = static_cast<float>( 1u <<
				static_cast<unsigned int>( ( tex0 >> 26 ) & 0x0fu ) );
			float const fullHeight = static_cast<float>( 1u <<
				static_cast<unsigned int>( ( tex0 >> 30 ) & 0x0fu ) );
			float const shadeFullWidth = static_cast<float>( 1u <<
				static_cast<unsigned int>( ( shadeTex0 >> 26 ) & 0x0fu ) );
			float const shadeFullHeight = static_cast<float>( 1u <<
				static_cast<unsigned int>( ( shadeTex0 >> 30 ) & 0x0fu ) );
			direct.transformedVertexScratch.resize( cookedMesh.vertices.size() );
			std::vector<DirectVertex> &cookedVertices = direct.transformedVertexScratch;
			if( wantsShadePass ){
				evm.transformedShadeScratch.resize( cookedMesh.vertices.size() );
			}else{
				evm.transformedShadeScratch.clear();
			}
			std::vector<DirectVertex> &cookedShadeVertices =
				evm.transformedShadeScratch;
			bool cookedValid = !cookedMesh.vertices.empty() &&
				!cookedMesh.indices.empty();

			GS_NATIVE_MODEL_MESH_INFO compareStream{};
			bool const compareRequested = diag.traceEvmCompare;
			bool const compareAvailable = compareRequested &&
				packet->stream_handle[ 0 ] != 0u && packet->stream_size[ 0 ] != 0u &&
				GS_NativeModelMeshGet( packet->stream_handle[ 0 ], &compareStream ) &&
				compareStream.data != nullptr &&
				compareStream.data_size == packet->stream_size[ 0 ];
			unsigned int compareDecoded = 0u;
			unsigned int compareFailed = 0u;
			unsigned int compareJointMismatch = 0u;
			unsigned int compareWeightMismatch = 0u;
			float comparePositionMax = 0.0F;
			float compareNormalMax = 0.0F;
			float compareUvMax = 0.0F;
			float compareMappedUvMax = 0.0F;
			float sourceMin[ 3 ] = {
				std::numeric_limits<float>::infinity(),
				std::numeric_limits<float>::infinity(),
				std::numeric_limits<float>::infinity()
			};
			float sourceMax[ 3 ] = {
				-std::numeric_limits<float>::infinity(),
				-std::numeric_limits<float>::infinity(),
				-std::numeric_limits<float>::infinity()
			};
			float worldMin[ 3 ] = {
				std::numeric_limits<float>::infinity(),
				std::numeric_limits<float>::infinity(),
				std::numeric_limits<float>::infinity()
			};
			float worldMax[ 3 ] = {
				-std::numeric_limits<float>::infinity(),
				-std::numeric_limits<float>::infinity(),
				-std::numeric_limits<float>::infinity()
			};
			float ndcMin[ 3 ] = {
				std::numeric_limits<float>::infinity(),
				std::numeric_limits<float>::infinity(),
				std::numeric_limits<float>::infinity()
			};
			float ndcMax[ 3 ] = {
				-std::numeric_limits<float>::infinity(),
				-std::numeric_limits<float>::infinity(),
				-std::numeric_limits<float>::infinity()
			};
			float weightMin = std::numeric_limits<float>::infinity();
			float weightMax = -std::numeric_limits<float>::infinity();
			float influenceWeightMin[ 4 ] = {
				std::numeric_limits<float>::infinity(),
				std::numeric_limits<float>::infinity(),
				std::numeric_limits<float>::infinity(),
				std::numeric_limits<float>::infinity()
			};
			float influenceWeightMax[ 4 ] = {
				-std::numeric_limits<float>::infinity(),
				-std::numeric_limits<float>::infinity(),
				-std::numeric_limits<float>::infinity(),
				-std::numeric_limits<float>::infinity()
			};
			float clipWMin = std::numeric_limits<float>::infinity();
			float clipWMax = -std::numeric_limits<float>::infinity();
			float normalMin[ 3 ] = {
				std::numeric_limits<float>::infinity(),
				std::numeric_limits<float>::infinity(),
				std::numeric_limits<float>::infinity()
			};
			float normalMax[ 3 ] = {
				-std::numeric_limits<float>::infinity(),
				-std::numeric_limits<float>::infinity(),
				-std::numeric_limits<float>::infinity()
			};
			float lightWeightMin[ 3 ] = {
				std::numeric_limits<float>::infinity(),
				std::numeric_limits<float>::infinity(),
				std::numeric_limits<float>::infinity()
			};
			float lightWeightMax[ 3 ] = {
				-std::numeric_limits<float>::infinity(),
				-std::numeric_limits<float>::infinity(),
				-std::numeric_limits<float>::infinity()
			};
			float litColorMin[ 3 ] = {
				std::numeric_limits<float>::infinity(),
				std::numeric_limits<float>::infinity(),
				std::numeric_limits<float>::infinity()
			};
			float litColorMax[ 3 ] = {
				-std::numeric_limits<float>::infinity(),
				-std::numeric_limits<float>::infinity(),
				-std::numeric_limits<float>::infinity()
			};
			float shadeDotMin = std::numeric_limits<float>::infinity();
			float shadeDotMax = -std::numeric_limits<float>::infinity();
			unsigned int jointMin = std::numeric_limits<unsigned int>::max();
			unsigned int jointMax = 0u;
			unsigned int verticesInFrustum = 0u;
			for( std::size_t vertexIndex = 0;
				vertexIndex < cookedMesh.vertices.size() && cookedValid;
				vertexIndex++ ){
				gs::ModelVertex const &source = cookedMesh.vertices[ vertexIndex ];
				if( compareAvailable && vertexIndex < packet->vertex_count ){
					GS_NATIVE_EVM_VERTEX live{};
					bool const decodedLive = packet->packet_kind == 0u ?
						GS_NativeDecodeEvmOrdinaryVertex( compareStream.data,
							compareStream.data_size,
							static_cast<std::uint32_t>( vertexIndex ),
							packet->vertex_count, packet->stream_width,
							packet->model_magic, packet->blend_enabled != 0u,
							packet->unit_palette_count,
							packet->unit_palette_index, &live ) :
						GS_NativeDecodeEvmBlendedVertex( compareStream.data,
							compareStream.data_size,
							static_cast<std::uint32_t>( vertexIndex ),
							packet->vertex_count, packet->stream_width,
							packet->model_magic, packet->packet_param,
							packet->record_palette_index, &live );
					if( !decodedLive ){
						compareFailed++;
					}else{
						compareDecoded++;
						comparePositionMax = std::max( comparePositionMax,
							std::max( std::fabs( source.x - live.position[ 0 ] ),
								std::max( std::fabs( source.y - live.position[ 1 ] ),
									std::fabs( source.z - live.position[ 2 ] ) ) ) );
						compareNormalMax = std::max( compareNormalMax,
							std::max( std::fabs( source.nx - live.normal[ 0 ] ),
								std::max( std::fabs( source.ny - live.normal[ 1 ] ),
									std::fabs( source.nz - live.normal[ 2 ] ) ) ) );
						compareUvMax = std::max( compareUvMax,
							std::max( std::fabs( source.u - live.uv[ 0 ] ),
								std::fabs( source.v - live.uv[ 1 ] ) ) );

						float const mappedU = texture.u_offset +
							source.u * texture.u_scale;
						float const mappedV = texture.v_offset +
							source.v * texture.v_scale;
						compareMappedUvMax = std::max( compareMappedUvMax,
							std::max( std::fabs( mappedU - live.uv[ 0 ] ),
								std::fabs( mappedV - live.uv[ 1 ] ) ) );
						unsigned int const influenceCount = packet->packet_kind == 1u ?
							packet->packet_param : ( packet->blend_enabled != 0u ? 2u : 1u );
						for( unsigned int influence = 0;
							influence < influenceCount && influence < 4u; influence++ ){
							if( source.joints[ influence ] !=
								live.matrix_index[ influence ] ) compareJointMismatch++;
							if( std::fabs( source.weights[ influence ] -
								live.weight[ influence ] ) > 0.00001F ) compareWeightMismatch++;
						}
					}
				}
				float local[ 4 ] = { source.x, source.y, source.z, 1.0F };
				for( unsigned int lane = 0; lane < 3u; lane++ ){
					sourceMin[ lane ] = std::min( sourceMin[ lane ], local[ lane ] );
					sourceMax[ lane ] = std::max( sourceMax[ lane ], local[ lane ] );
				}
				float world[ 4 ]{};
				float worldNormal[ 3 ]{};
				float totalWeight = 0.0F;
				unsigned int influenceCount = packet->packet_kind == 1u ? 4u :
					( packet->blend_enabled != 0u ? 2u : 1u );
				for( unsigned int influence = 0; influence < influenceCount; influence++ ){
					float const weight = source.weights[ influence ];
					influenceWeightMin[ influence ] = std::min(
						influenceWeightMin[ influence ], weight );
					influenceWeightMax[ influence ] = std::max(
						influenceWeightMax[ influence ], weight );
					if( weight == 0.0F ) continue;
					unsigned int const matrixIndex = source.joints[ influence ];
					if( matrixIndex >= evm.evmMatrices.size() ){
						cookedValid = false;
						break;
					}
					jointMin = std::min( jointMin, matrixIndex );
					jointMax = std::max( jointMax, matrixIndex );
					auto const *matrix = reinterpret_cast<float const ( * )[ 4 ]>(
						evm.evmMatrices[ matrixIndex ].data() );
					float transformed[ 4 ];
					TransformMdbPoint( matrix, local, transformed );
					for( unsigned int lane = 0; lane < 4u; lane++ ){
						world[ lane ] += transformed[ lane ] * weight;
					}
					for( unsigned int lane = 0; lane < 3u; lane++ ){
						worldNormal[ lane ] += ( matrix[ 0 ][ lane ] * source.nx +
							matrix[ 1 ][ lane ] * source.ny +
							matrix[ 2 ][ lane ] * source.nz ) * weight;
					}
					totalWeight += weight;
				}
				if( !cookedValid || totalWeight <= 0.0F ){
					cookedValid = false;
					break;
				}

				world[ 3 ] = 1.0F;
				weightMin = std::min( weightMin, totalWeight );
				weightMax = std::max( weightMax, totalWeight );
				for( unsigned int lane = 0; lane < 3u; lane++ ){
					worldMin[ lane ] = std::min( worldMin[ lane ], world[ lane ] );
					worldMax[ lane ] = std::max( worldMax[ lane ], world[ lane ] );
				}
				float const normalLength = std::sqrt(
					worldNormal[ 0 ] * worldNormal[ 0 ] +
					worldNormal[ 1 ] * worldNormal[ 1 ] +
					worldNormal[ 2 ] * worldNormal[ 2 ] );
				if( normalLength <= 0.0F || !std::isfinite( normalLength ) ){
					cookedValid = false;
					break;
				}
				for( float &lane : worldNormal ) lane /= normalLength;
				for( unsigned int lane = 0; lane < 3u; lane++ ){
					normalMin[ lane ] = std::min( normalMin[ lane ], worldNormal[ lane ] );
					normalMax[ lane ] = std::max( normalMax[ lane ], worldNormal[ lane ] );
				}
				float clip[ 4 ];
				TransformMdbPoint( evm.evmInitState.eye_pers, world, clip );
				DirectVertex &output = cookedVertices[ vertexIndex ];
				output.position[ 0 ] = clip[ 0 ];
				output.position[ 1 ] = -clip[ 1 ];
				output.position[ 2 ] = 0.5F * ( clip[ 2 ] + clip[ 3 ] );
				output.position[ 3 ] = clip[ 3 ];
				clipWMin = std::min( clipWMin, clip[ 3 ] );
				clipWMax = std::max( clipWMax, clip[ 3 ] );
				if( clip[ 3 ] != 0.0F && std::isfinite( clip[ 3 ] ) ){
					float const ndc[ 3 ] = {
						output.position[ 0 ] / clip[ 3 ],
						output.position[ 1 ] / clip[ 3 ],
						output.position[ 2 ] / clip[ 3 ]
					};
					for( unsigned int lane = 0; lane < 3u; lane++ ){
						ndcMin[ lane ] = std::min( ndcMin[ lane ], ndc[ lane ] );
						ndcMax[ lane ] = std::max( ndcMax[ lane ], ndc[ lane ] );
					}
					if( ndc[ 0 ] >= -1.0F && ndc[ 0 ] <= 1.0F &&
						ndc[ 1 ] >= -1.0F && ndc[ 1 ] <= 1.0F &&
						ndc[ 2 ] >= 0.0F && ndc[ 2 ] <= 1.0F ){
						verticesInFrustum++;
					}
				}
				output.uv[ 0 ] =
					( texture.u_offset + source.u * texture.u_scale ) * fullWidth;
				output.uv[ 1 ] =
					( texture.v_offset + source.v * texture.v_scale ) * fullHeight;
				float normalInput[ 4 ] = {
					worldNormal[ 0 ], worldNormal[ 1 ], worldNormal[ 2 ], 0.0F
				};
				float colorWeights[ 4 ];
				TransformMdbPoint( evm.evmLocalState.light_dir, normalInput, colorWeights );
				colorWeights[ 0 ] = std::max( 0.0F, colorWeights[ 0 ] );
				colorWeights[ 1 ] = std::max( 0.0F, colorWeights[ 1 ] );
				colorWeights[ 2 ] = std::max( 0.0F, colorWeights[ 2 ] );
				for( unsigned int lane = 0; lane < 3u; lane++ ){
					lightWeightMin[ lane ] = std::min( lightWeightMin[ lane ],
						colorWeights[ lane ] );
					lightWeightMax[ lane ] = std::max( lightWeightMax[ lane ],
						colorWeights[ lane ] );
				}
				colorWeights[ 3 ] = 1.0F;
				float litColor[ 4 ];
				TransformMdbPoint( evm.evmLocalState.light_col, colorWeights, litColor );
				for( unsigned int lane = 0; lane < 3u; lane++ ){
					litColorMin[ lane ] = std::min( litColorMin[ lane ], litColor[ lane ] );
					litColorMax[ lane ] = std::max( litColorMax[ lane ], litColor[ lane ] );
				}

				output.color[ 0 ] = std::min( litColor[ 0 ], 255.0F ) / 256.0F;
				output.color[ 1 ] = std::min( litColor[ 1 ], 255.0F ) / 256.0F;
				output.color[ 2 ] = std::min( litColor[ 2 ], 255.0F ) / 256.0F;
				output.color[ 3 ] = 1.0F;
				if( wantsShadePass ){
					DirectVertex &shade = cookedShadeVertices[ vertexIndex ];
					shade = output;

					shade.color[ 3 ] = std::clamp(
						static_cast<float>( evm.evmLocalState.poly_alpha ) / 256.0F,
						0.0F, 0.5F );
					float shadeUv[ 2 ];
					if( !GS_NativeEvmBuildShadeUv( evm.evmLocalState.light_dir,
						worldNormal, 1.0F -
							static_cast<float>( evm.evmLocalState.fade ) * 0.0078125F,
						packet->draw_mode, &shadeTexture, shadeUv ) ){
						cookedValid = false;
						break;
					}
					float shadeScale[ 4 ]{};
					float shadeOffset[ 4 ]{};
					std::memcpy( shadeScale, shadeTexture.state.shade_scale,
						sizeof( shadeScale ) );
					std::memcpy( shadeOffset, shadeTexture.state.shade_offset,
						sizeof( shadeOffset ) );
					if( shadeScale[ 0 ] != 0.0F ){
						float const shadeDot = ( shadeUv[ 0 ] - shadeOffset[ 0 ] ) /
							shadeScale[ 0 ];
						shadeDotMin = std::min( shadeDotMin, shadeDot );
						shadeDotMax = std::max( shadeDotMax, shadeDot );
					}
					shade.uv[ 0 ] = shadeUv[ 0 ] * shadeFullWidth;
					shade.uv[ 1 ] = shadeUv[ 1 ] * shadeFullHeight;
				}
			}
			if( GS_Environment( "GS_TRACE_EVM_LIGHTING" ) != nullptr ){
				char const *traceModelText = GS_Environment( "GS_TRACE_EVM_MODEL" );
				char const *traceUnitText = GS_Environment( "GS_TRACE_EVM_UNIT" );
				bool const selected =
					( diag.traceEvmFrame == nullptr || ACT_FrameCount == std::strtoul(
						diag.traceEvmFrame, nullptr, 0 ) ) &&
					( traceModelText == nullptr || packet->model_handle == std::strtoul(
						traceModelText, nullptr, 0 ) ) &&
					( traceUnitText == nullptr || packet->unit_index == std::strtoul(
						traceUnitText, nullptr, 0 ) );
				if( selected ){
					std::fprintf( stderr,
						"[evm-lighting] frame=%u model=%u unit=%u packet=%u "
						"normal=(%.5g,%.5g,%.5g)-(%.5g,%.5g,%.5g) "
						"weight=(%.5g,%.5g,%.5g)-(%.5g,%.5g,%.5g) "
						"lit=(%.5g,%.5g,%.5g)-(%.5g,%.5g,%.5g) shade=%.5g..%.5g\n",
						ACT_FrameCount, packet->model_handle, packet->unit_index,
						packet->packet_index,
						normalMin[ 0 ], normalMin[ 1 ], normalMin[ 2 ],
						normalMax[ 0 ], normalMax[ 1 ], normalMax[ 2 ],
						lightWeightMin[ 0 ], lightWeightMin[ 1 ], lightWeightMin[ 2 ],
						lightWeightMax[ 0 ], lightWeightMax[ 1 ], lightWeightMax[ 2 ],
						litColorMin[ 0 ], litColorMin[ 1 ], litColorMin[ 2 ],
						litColorMax[ 0 ], litColorMax[ 1 ], litColorMax[ 2 ],
						shadeDotMin, shadeDotMax );
				}
			}
			if( cookedValid ){
				direct.directVertices.clear();
				evm.shadeTriangleScratch.clear();
				std::vector<DirectVertex> &shadeTriangles = evm.shadeTriangleScratch;
				unsigned int trianglesInViewport = 0u;
				direct.directVertices.reserve( cookedMesh.indices.size() );
				if( wantsShadePass ) shadeTriangles.reserve( cookedMesh.indices.size() );
				for( std::uint32_t index : cookedMesh.indices ){
					if( index >= cookedVertices.size() ||
						direct.directVertices.size() >= DirectVertexCapacity ){
						cookedValid = false;
						break;
					}
					direct.directVertices.push_back( cookedVertices[ index ] );
					if( wantsShadePass ){
						shadeTriangles.push_back( cookedShadeVertices[ index ] );
					}
				}
				for( std::size_t triangle = 0;
					triangle + 2u < cookedMesh.indices.size(); triangle += 3u ){
					float triangleMin[ 3 ] = {
						std::numeric_limits<float>::infinity(),
						std::numeric_limits<float>::infinity(),
						std::numeric_limits<float>::infinity()
					};
					float triangleMax[ 3 ] = {
						-std::numeric_limits<float>::infinity(),
						-std::numeric_limits<float>::infinity(),
						-std::numeric_limits<float>::infinity()
					};
					bool finiteTriangle = true;
					for( unsigned int corner = 0; corner < 3u; corner++ ){
						DirectVertex const &vertex = cookedVertices[
							cookedMesh.indices[ triangle + corner ] ];
						if( vertex.position[ 3 ] == 0.0F ||
							!std::isfinite( vertex.position[ 3 ] ) ){
							finiteTriangle = false;
							break;
						}
						for( unsigned int lane = 0; lane < 3u; lane++ ){
							float const value = vertex.position[ lane ] /
								vertex.position[ 3 ];
							triangleMin[ lane ] = std::min( triangleMin[ lane ], value );
							triangleMax[ lane ] = std::max( triangleMax[ lane ], value );
						}
					}
					if( finiteTriangle && triangleMax[ 0 ] >= -1.0F &&
						triangleMin[ 0 ] <= 1.0F && triangleMax[ 1 ] >= -1.0F &&
						triangleMin[ 1 ] <= 1.0F && triangleMax[ 2 ] >= 0.0F &&
						triangleMin[ 2 ] <= 1.0F ){
						trianglesInViewport++;
					}

					char const *triangleTrace = GS_Environment(
						"GS_TRACE_EVM_TRIANGLE_POINT" );

					char const *triangleTraceUnit = GS_Environment(
						"GS_TRACE_EVM_TRIANGLE_UNIT" );
					unsigned int const selectedTriangleUnit = triangleTraceUnit != nullptr ?
						static_cast<unsigned int>( std::strtoul( triangleTraceUnit,
							nullptr, 0 ) ) : 3u;
					if( triangleTrace != nullptr &&
						packet->model_handle == 3u &&
						packet->unit_index == selectedTriangleUnit && finiteTriangle ){
						float const px = 0.0F;
						float const py = 0.22222222F;
						float xy[ 3 ][ 2 ];
						for( unsigned int corner = 0; corner < 3u; corner++ ){
							DirectVertex const &vertex = cookedVertices[
								cookedMesh.indices[ triangle + corner ] ];
							xy[ corner ][ 0 ] = vertex.position[ 0 ] / vertex.position[ 3 ];
							xy[ corner ][ 1 ] = vertex.position[ 1 ] / vertex.position[ 3 ];
						}
						auto const edge = []( float ax, float ay, float bx, float by,
							float x, float y ){
							return ( x - ax ) * ( by - ay ) - ( y - ay ) * ( bx - ax );
						};
						float const e0 = edge( xy[ 0 ][ 0 ], xy[ 0 ][ 1 ], xy[ 1 ][ 0 ],
							xy[ 1 ][ 1 ], px, py );
						float const e1 = edge( xy[ 1 ][ 0 ], xy[ 1 ][ 1 ], xy[ 2 ][ 0 ],
							xy[ 2 ][ 1 ], px, py );
						float const e2 = edge( xy[ 2 ][ 0 ], xy[ 2 ][ 1 ], xy[ 0 ][ 0 ],
							xy[ 0 ][ 1 ], px, py );
						if( ( e0 >= 0.0F && e1 >= 0.0F && e2 >= 0.0F ) ||
							( e0 <= 0.0F && e1 <= 0.0F && e2 <= 0.0F ) ){
							static unsigned int triangleTraceCount = 0u;
							if( triangleTraceCount++ < 32u ){
								std::fprintf( stderr,
									"[evm-triangle-point] packet=%u triangle=%zu index=%u/%u/%u "
									"ndc=(%.5f,%.5f)/(%.5f,%.5f)/(%.5f,%.5f) "
									"source=(%.1f,%.1f,%.1f)/(%.1f,%.1f,%.1f)/(%.1f,%.1f,%.1f) "
									"joints=%u,%u/%u,%u/%u,%u\n",
									packet->packet_index, triangle / 3u,
									cookedMesh.indices[ triangle ], cookedMesh.indices[ triangle + 1u ],
									cookedMesh.indices[ triangle + 2u ],
									xy[ 0 ][ 0 ], xy[ 0 ][ 1 ], xy[ 1 ][ 0 ], xy[ 1 ][ 1 ],
									xy[ 2 ][ 0 ], xy[ 2 ][ 1 ],
									cookedMesh.vertices[ cookedMesh.indices[ triangle ] ].x,
									cookedMesh.vertices[ cookedMesh.indices[ triangle ] ].y,
									cookedMesh.vertices[ cookedMesh.indices[ triangle ] ].z,
									cookedMesh.vertices[ cookedMesh.indices[ triangle + 1u ] ].x,
									cookedMesh.vertices[ cookedMesh.indices[ triangle + 1u ] ].y,
									cookedMesh.vertices[ cookedMesh.indices[ triangle + 1u ] ].z,
									cookedMesh.vertices[ cookedMesh.indices[ triangle + 2u ] ].x,
									cookedMesh.vertices[ cookedMesh.indices[ triangle + 2u ] ].y,
									cookedMesh.vertices[ cookedMesh.indices[ triangle + 2u ] ].z,
									cookedMesh.vertices[ cookedMesh.indices[ triangle ] ].joints[ 0 ],
									cookedMesh.vertices[ cookedMesh.indices[ triangle ] ].joints[ 1 ],
									cookedMesh.vertices[ cookedMesh.indices[ triangle + 1u ] ].joints[ 0 ],
									cookedMesh.vertices[ cookedMesh.indices[ triangle + 1u ] ].joints[ 1 ],
									cookedMesh.vertices[ cookedMesh.indices[ triangle + 2u ] ].joints[ 0 ],
									cookedMesh.vertices[ cookedMesh.indices[ triangle + 2u ] ].joints[ 1 ] );
							}
						}
					}
				}
				if( cookedValid && !direct.directVertices.empty() ){
					auto drawCookedPass = [&]( GS_NATIVE_MDB_TEXTURE const &passTexture,
						unsigned long long passTex0, bool shadePass ){
						gsState.gsRegisters[ GS_NATIVE_GS_PRIM ] = GS_NATIVE_PRIM_TYPE_TRIANGLE | GS_NATIVE_PRIM_GOURAUD |
							GS_NATIVE_PRIM_FOG | GS_NATIVE_PRIM_UV_COORDINATES |
							( evmTexturesEnabled ? GS_NATIVE_PRIM_TEXTURED |
								GS_NATIVE_PRIM_BLEND : 0u );
						gsState.gsRegisters[ GS_NATIVE_GS_TEX0_1 ] = passTex0;
						gsState.gsRegisters[ GS_NATIVE_GS_TEX1_1 ] = passTexture.state.sampling.value;
						gsState.gsRegisters[ GS_NATIVE_GS_CLAMP_1 ] = passTexture.state.wrap.value;
						gsState.gsRegisters[ GS_NATIVE_GS_ALPHA_1 ] = passTexture.state.blend.value;
						gsState.gsRegisters[ GS_NATIVE_GS_TEST_1 ] = gsState.frameTestValue;
						bool const cullCounterClockwise =
							( packet->effective_draw_flags &
								( 0x0002u | 0x0004u ) ) != 0u;
						return DrawDirectVertices( true,
							evmTexturesEnabled ? passTexture.texture_handle : 0u,
							true, true, true,
							cullCounterClockwise, true, evmFogParameters,
							gsState.frameFogColor, evmScanMask );
					};
					for( unsigned int passIndex = 0; passIndex < evmPassCount;
						passIndex++ ){
						if( evmPasses[ passIndex ] == GS_NATIVE_EVM_PASS_BASE && wantsBasePass ){
							if( !drawCookedPass( texture, tex0, false ) ) return RejectEvm( packet, 7 );
							counters.evmFirstPassCount++;
							if( smapOwner != nullptr ) smapOwner->baseAcceptedCount++;
						}
						if( evmPasses[ passIndex ] == GS_NATIVE_EVM_PASS_SHADE && wantsShadePass ){
							direct.directVertices.swap( shadeTriangles );
							if( !drawCookedPass( shadeTexture, shadeTex0, true ) ){
								return RejectEvm( packet, 7 );
							}
							counters.evmShadePassCount++;
							if( smapOwner != nullptr ) smapOwner->shadeAcceptedCount++;
							direct.directVertices.swap( shadeTriangles );
						}
					}
					counters.evmVertexCount += cookedMesh.vertices.size();
					counters.evmTriangleCount += cookedMesh.indices.size() / 3u;
					counters.evmRenderAcceptedCount++;
					char const *traceModelText = GS_Environment(
						"GS_TRACE_EVM_MODEL" );
					char const *traceUnitText = GS_Environment(
						"GS_TRACE_EVM_UNIT" );
					bool const tracePacketSelected =
						( traceModelText == nullptr || packet->model_handle ==
							std::strtoul( traceModelText, nullptr, 0 ) ) &&
						( traceUnitText == nullptr || packet->unit_index ==
							std::strtoul( traceUnitText, nullptr, 0 ) );
					bool const tracePacketFrame = diag.traceEvmFrame == nullptr ||
						ACT_FrameCount == std::strtoul( diag.traceEvmFrame, nullptr, 0 );
					if( GS_Environment( "GS_TRACE_EVM" ) != nullptr &&
						tracePacketSelected && tracePacketFrame ){
						static unsigned int cookedTraceCount = 0;
						bool const traceAllPackets = GS_Environment(
							"GS_TRACE_EVM_ALL_PACKETS" ) != nullptr;
						if( traceAllPackets || cookedTraceCount++ < 24u ){
							std::fprintf( stderr,
								"[evm-cooked] model=%u unit=%u packet=%u "
								"vertices=%zu triangles=%zu matrices=%zu "
								"source=(%.6g,%.6g,%.6g)-(%.6g,%.6g,%.6g) "
								"world=(%.6g,%.6g,%.6g)-(%.6g,%.6g,%.6g) "
								"ndc=(%.6g,%.6g,%.6g)-(%.6g,%.6g,%.6g) "
								"clipw=%.6g..%.6g weights=%.6g..%.6g "
								"w0=%.6g..%.6g w1=%.6g..%.6g joints=%u..%u "
								"visible=%u/%zu triangles=%u/%zu\n",
								packet->model_handle, packet->unit_index,
								packet->packet_index, cookedMesh.vertices.size(),
								cookedMesh.indices.size() / 3u, evm.evmMatrices.size(),
								sourceMin[ 0 ], sourceMin[ 1 ], sourceMin[ 2 ],
								sourceMax[ 0 ], sourceMax[ 1 ], sourceMax[ 2 ],
								worldMin[ 0 ], worldMin[ 1 ], worldMin[ 2 ],
								worldMax[ 0 ], worldMax[ 1 ], worldMax[ 2 ],
								ndcMin[ 0 ], ndcMin[ 1 ], ndcMin[ 2 ],
								ndcMax[ 0 ], ndcMax[ 1 ], ndcMax[ 2 ],
								clipWMin, clipWMax, weightMin, weightMax,
								influenceWeightMin[ 0 ], influenceWeightMax[ 0 ],
								influenceWeightMin[ 1 ], influenceWeightMax[ 1 ],
								jointMin, jointMax, verticesInFrustum,
								cookedMesh.vertices.size(), trianglesInViewport,
								cookedMesh.indices.size() / 3u );
						}
					}
					if( compareRequested && tracePacketFrame ){
						static unsigned int compareTraceCount = 0u;
						if( tracePacketSelected && compareTraceCount++ < 24u ){
							std::fprintf( stderr,
								"[evm-compare] model=%u unit=%u packet=%u kind=%u "
								"vertices=%zu/%u stream=%u available=%u decoded=%u failed=%u "
								"maxpos=%.9g maxnormal=%.9g maxuv=%.9g mappeduv=%.9g "
								"joint_mismatch=%u flags=%08x/%08x update=%x active=%x uv=%u "
								"texmap=%.9g/%.9g/%.9g/%.9g "
								"weight_mismatch=%u\n",
								packet->model_handle, packet->unit_index,
								packet->packet_index, packet->packet_kind,
								cookedMesh.vertices.size(), packet->vertex_count,
								packet->stream_size[ 0 ], compareAvailable ? 1u : 0u,
								compareDecoded, compareFailed, comparePositionMax,
								compareNormalMax, compareUvMax, compareMappedUvMax,
								compareJointMismatch, packet->draw_flags,
								packet->effective_draw_flags, packet->texture_mask,
								activeTextureMask, packet->uv_slot,
								texture.u_offset, texture.v_offset,
								texture.u_scale, texture.v_scale,
								compareWeightMismatch );
						}
					}
					return true;
				}
			}
		}
		EvmRenderPlan const plan{
			.activeTextureMask = activeTextureMask,
			.multiTextureType = multiTextureType,
			.diagnosticColorEvmUnits = diagnosticColorEvmUnits,
			.smapMaterial = smapMaterial,
			.evmScanMask = evmScanMask,
			.wantsBasePass = wantsBasePass,
			.wantsTex1Pass = wantsTex1Pass,
			.wantsShadePass = wantsShadePass,
			.evmPasses = { evmPasses[ 0 ], evmPasses[ 1 ], evmPasses[ 2 ] },
			.evmPassCount = evmPassCount,
			.smapOwner = smapOwner,
			.evmTexturesEnabled = evmTexturesEnabled,
			.evmFogParameters = { evmFogParameters[ 0 ], evmFogParameters[ 1 ],
				evmFogParameters[ 2 ], evmFogParameters[ 3 ] },
			.cookedMeshPtr = cookedMeshPtr };
		return EvmRenderStream( packet, plan );
	}

	bool Renderer::SameEvmSourceRun( GS_NATIVE_EVM_RENDER const &first,
		GS_NATIVE_EVM_RENDER const &next, unsigned int expectedPacket )
	{

		if( first.packet_count != 1u || next.packet_count != 1u ||

			first.stream_size[ 1 ] != 0u || next.stream_size[ 1 ] != 0u ||
			first.stream_size[ 2 ] != 0u || next.stream_size[ 2 ] != 0u ||
			first.model_handle != next.model_handle ||
			first.unit_index != next.unit_index ||
			next.packet_index != expectedPacket ||
			first.draw_flags != next.draw_flags ||
			first.packet_kind != next.packet_kind ||
			first.draw_mode != next.draw_mode ||
			first.effective_draw_flags != next.effective_draw_flags ||
			first.blend_enabled != next.blend_enabled ||
			first.packet_param != next.packet_param ||
			first.uv_slot != next.uv_slot || first.mscal_code != next.mscal_code ||
			first.unit_palette_count != next.unit_palette_count ||
			std::memcmp( first.unit_palette_index, next.unit_palette_index,
				sizeof( first.unit_palette_index ) ) != 0 ||
			std::memcmp( first.record_palette_index, next.record_palette_index,
				sizeof( first.record_palette_index ) ) != 0 ||
			first.texture_source_identity[ 0 ] != next.texture_source_identity[ 0 ] ||
			first.texture_source_identity[ 1 ] != next.texture_source_identity[ 1 ] ||
			first.texture_source_identity[ 2 ] != next.texture_source_identity[ 2 ] ||
			std::memcmp( first.textures, next.textures,
				sizeof( first.textures ) ) != 0 ) return false;

		gs::ModelMesh const *left = FindDecodedMesh( first.model_handle,
			first.unit_index, first.packet_index );
		gs::ModelMesh const *right = FindDecodedMesh( next.model_handle,
			next.unit_index, next.packet_index );
		if( left == nullptr || right == nullptr || left->flags != right->flags ||
			left->part_index != right->part_index ||
			std::memcmp( left->texture_ids, right->texture_ids,
				sizeof( left->texture_ids ) ) != 0 ) return false;
		return true;
	}

	bool Renderer::EvmRender( GS_NATIVE_EVM_RENDER const *packet )
	{
		if( packet == nullptr ) return false;
		counters.evmRenderCount++;
		evm.pendingEvmRenders.push_back( *packet );
		return true;
	}

	bool Renderer::IsEvmRangeProbe( GS_NATIVE_EVM_RENDER const &packet,
		std::size_t packetCount )
	{
		if( diag.evmRangeProbeModel == nullptr || diag.evmRangeProbeUnit == nullptr ||
			diag.evmRangeProbePacket == nullptr || diag.evmRangeProbeFrame == nullptr ){
			return false;
		}
		return packet.model_handle == std::strtoul( diag.evmRangeProbeModel, nullptr, 0 ) &&
			packet.unit_index == std::strtoul( diag.evmRangeProbeUnit, nullptr, 0 ) &&
			packet.packet_index == std::strtoul( diag.evmRangeProbePacket, nullptr, 0 ) &&
			ACT_FrameCount == std::strtoul( diag.evmRangeProbeFrame, nullptr, 0 ) &&
			packetCount == ( diag.evmRangeProbeCount != nullptr ?
				std::strtoul( diag.evmRangeProbeCount, nullptr, 0 ) : 2u );
	}

	/* --- gs::render::CharacterSkinTarget --------------------------- */
	std::vector<std::array<float, 16>> const &Renderer::SkinSkeleton() const
	{
		return evm.evmMatrices;
	}

	bool Renderer::SkinUploadJoints( std::array<float, 16> const *matrices,
		std::size_t count )
	{
		if( matrices == nullptr || count > EvmJointCapacity ) return false;
		D3D11_MAPPED_SUBRESOURCE mapped{};
		if( FAILED( dev.context->Map( evm.evmJointConstants, 0,
			D3D11_MAP_WRITE_DISCARD, 0, &mapped ) ) ) return false;
		std::memcpy( mapped.pData, matrices,
			count * sizeof( matrices[ 0 ] ) );
		dev.context->Unmap( evm.evmJointConstants, 0 );
		evm.boundJointCount = count;
		evm.evmGpuStateCacheValid = false;
		return true;
	}

	bool Renderer::SkinRestoreJoints()
	{
		return SkinUploadJoints( evm.evmMatrices.data(), evm.evmMatrices.size() );
	}

	bool Renderer::SkinDrawMesh( unsigned long long key,
		gs::ModelMesh const &mesh, GS_NATIVE_MDB_TEXTURE const &texture )
	{
		auto const savedAlpha = gsState.gsRegisters[ GS_NATIVE_GS_ALPHA_1 ];
		auto const savedTest = gsState.gsRegisters[ GS_NATIVE_GS_TEST_1 ];
		auto const savedZbuf = gsState.gsRegisters[ GS_NATIVE_GS_ZBUF_1 ];
		gsState.gsRegisters[ GS_NATIVE_GS_ALPHA_1 ] = texture.state.blend.value;
		gsState.gsRegisters[ GS_NATIVE_GS_TEST_1 ] = CutoutAlphaTest( gsState.frameTestValue );
		gsState.gsRegisters[ GS_NATIVE_GS_ZBUF_1 ] = savedZbuf & ~GsZbufNoWriteBit;
		float fog[ 4 ];
		ConvertPs2FogParameters( evm.evmInitState.fog_param, fog );
		bool const drawn = DrawEvmGpuMesh( key, mesh, texture,
			texture.state.image.value, true, false, false, 0, false, fog,
			gsState.frameFogColor, 0 );
		gsState.gsRegisters[ GS_NATIVE_GS_ALPHA_1 ] = savedAlpha;
		gsState.gsRegisters[ GS_NATIVE_GS_TEST_1 ] = savedTest;
		gsState.gsRegisters[ GS_NATIVE_GS_ZBUF_1 ] = savedZbuf;
		return drawn;
	}

	void Renderer::FlushPendingEvmRenders()
	{
		bool const traceTiming = diag.traceCommandTimingEnabled;
		auto const started = traceTiming ? std::chrono::steady_clock::now() :
			std::chrono::steady_clock::time_point{};
		for( std::size_t first = 0; first < evm.pendingEvmRenders.size(); ){
			if( evm.evmLocalStateValid && evm.evmInitStateValid &&
				characterSkin.Consume( evm.pendingEvmRenders[ first ], *this,
					evm.evmLocalGeneration ) !=
				gs::render::CharacterSkinDraw::Verdict::NotHandled ){
				first++;
				continue;
			}
			std::size_t end = first + 1u;
			unsigned int expectedPacket = evm.pendingEvmRenders[ first ].packet_index + 1u;
			while( end < evm.pendingEvmRenders.size() &&
				SameEvmSourceRun( evm.pendingEvmRenders[ first ],
					evm.pendingEvmRenders[ end ], expectedPacket ) ){
				end++;
				expectedPacket++;
			}
			std::size_t const packetCount = end - first;
			bool const rangeProbe = IsEvmRangeProbe(
				evm.pendingEvmRenders[ first ], packetCount );
			bool const rangeProbeConfigured = diag.evmRangeProbeModel != nullptr;
			if( packetCount > 1u &&
				diag.traceEvmRange ){
				std::fprintf( stderr,
					"[evm-range] frame=%u model=%u unit=%u packet=%u count=%zu "
					"flag=%08x tex=%llx/%llx/%llx\n", ACT_FrameCount,
					evm.pendingEvmRenders[ first ].model_handle,
					evm.pendingEvmRenders[ first ].unit_index,
					evm.pendingEvmRenders[ first ].packet_index, packetCount,
					evm.pendingEvmRenders[ first ].draw_flags,
					evm.pendingEvmRenders[ first ].texture_source_identity[ 0 ],
					evm.pendingEvmRenders[ first ].texture_source_identity[ 1 ],
					evm.pendingEvmRenders[ first ].texture_source_identity[ 2 ] );
			}
			bool rangeReady = false;

			if( packetCount > 1u &&
				( !rangeProbeConfigured || rangeProbe ) &&
				!diag.disableEvmGpu && !diag.disableEvmRangeGpu && !diag.traceEvmCompare ){
				rangeReady = FindEvmGpuRange(
					evm.pendingEvmRenders[ first ].model_handle,
					evm.pendingEvmRenders[ first ].unit_index,
					evm.pendingEvmRenders[ first ].packet_index,
					static_cast<unsigned int>( packetCount ),
					&evm.activeEvmGpuRangeMesh, &evm.activeEvmGpuRangeFirstIndex,
					&evm.activeEvmGpuRangeIndexCount );
			}
			if( rangeProbe && rangeReady ){
				for( std::size_t index = first; index < end; index++ ){
					GS_NATIVE_EVM_RENDER const &candidate = evm.pendingEvmRenders[ index ];
					gs::ModelMesh const *source = FindDecodedMesh(
						candidate.model_handle, candidate.unit_index,
						candidate.packet_index );
					unsigned long long const key =
						( static_cast<unsigned long long>( candidate.model_handle ) << 32u ) |
						( static_cast<unsigned long long>( candidate.unit_index & 0xffffu ) << 16u ) |
						static_cast<unsigned long long>( candidate.packet_index & 0xffffu );
					EvmGpuMesh *individual = source != nullptr ?
						FindEvmGpuMesh( key, *source ) : nullptr;
					auto const aggregate = std::find_if(
						evm.activeEvmGpuRangeMesh->ranges.begin(),
						evm.activeEvmGpuRangeMesh->ranges.end(),
						[&candidate]( EvmGpuMesh::Range const &range ){
							return range.packetIndex == candidate.packet_index;
						} );
					if( individual != nullptr && aggregate !=
						evm.activeEvmGpuRangeMesh->ranges.end() ){
						std::fprintf( stderr,
							"[evm-range-bytes] frame=%u model=%u unit=%u packet=%u "
							"v=%u i=%u first=%u vhash=%llx/%llx ihash=%llx/%llx\n",
							ACT_FrameCount, candidate.model_handle, candidate.unit_index,
							candidate.packet_index,
							static_cast<unsigned int>( source->vertices.size() ),
							aggregate->indexCount, aggregate->firstIndex,
							individual->vertexHash, aggregate->vertexHash,
							individual->indexHash, aggregate->indexHash );
					}
				}
				std::fprintf( stderr,
					"[evm-range-state] frame=%u first=%u indices=%u matrices=%zu "
					"flags=%08x/%08x kind=%u blend=%u shade=0\n", ACT_FrameCount,
					evm.activeEvmGpuRangeFirstIndex, evm.activeEvmGpuRangeIndexCount,
					evm.evmMatrices.size(), evm.pendingEvmRenders[ first ].draw_flags,
					evm.pendingEvmRenders[ first ].effective_draw_flags,
					evm.pendingEvmRenders[ first ].packet_kind,
					evm.pendingEvmRenders[ first ].blend_enabled );
			}
			if( rangeProbe && diag.dumpEvmRange ){
				DumpColorSurface( "evm-range-before",
					ColorFramebuffer( targets.activeFramebuffer.color ) );
			}

			evm.activeEvmGpuStateRun = packetCount > 1u;
			evm.evmGpuStateCacheValid = false;
			evm.activeEvmGpuRangeSubmitted = false;
			bool const firstConsumed = EvmRenderImmediate( &evm.pendingEvmRenders[ first ] );
			bool const grouped = rangeReady && evm.activeEvmGpuRangeSubmitted;
			evm.activeEvmGpuRangeMesh = nullptr;
			evm.activeEvmGpuRangeFirstIndex = 0u;
			evm.activeEvmGpuRangeIndexCount = 0u;
			evm.activeEvmGpuRangeSubmitted = false;
			if( grouped ){

				counters.evmRenderAcceptedCount += packetCount - 1u;
				for( std::size_t index = first + 1u; index < end; index++ ){
					counters.evmTextureCount += static_cast<unsigned long long>(
					( evm.pendingEvmRenders[ index ].texture_mask & 1u ? 1u : 0u ) +
					( evm.pendingEvmRenders[ index ].texture_mask & 2u ? 1u : 0u ) +
					( evm.pendingEvmRenders[ index ].texture_mask & 4u ? 1u : 0u ) );
				}
			}else{

				for( std::size_t index = first + 1u; index < end; index++ ){
					( void )EvmRenderImmediate( &evm.pendingEvmRenders[ index ] );
				}
			}
			if( rangeProbe && diag.dumpEvmRange ){
				DumpColorSurface( "evm-range-after",
					ColorFramebuffer( targets.activeFramebuffer.color ) );
			}
			evm.activeEvmGpuStateRun = false;
			evm.evmGpuStateCacheValid = false;
			( void )firstConsumed;
			first = end;
		}
		evm.pendingEvmRenders.clear();
		if( traceTiming ){
			counters.evmFlushTimeNs += static_cast<unsigned long long>(
				std::chrono::duration_cast<std::chrono::nanoseconds>(
					std::chrono::steady_clock::now() - started ).count() );
			counters.evmFlushTimedCount++;
		}
	}
}
