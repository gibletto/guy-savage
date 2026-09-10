/* The immediate GS primitive submitter every other path draws through: the
   vertex ring buffer, the texture cache, topology expansion and prepared-draw
   execution. */

#include "pc_renderer_internal.hpp"

namespace gs::render
{
	bool Renderer::UploadDirectVertices( DirectVertex const *vertices,
		unsigned int count, unsigned int *baseVertex )
	{
		if( vertices == nullptr || count == 0 || baseVertex == nullptr ||
			count > DirectVertexUploadCapacity ) return false;
		D3D11_MAP mapMode = D3D11_MAP_WRITE_NO_OVERWRITE;
		if( direct.directVertexUploadCursor == 0 ||
			direct.directVertexUploadCursor + count > DirectVertexUploadCapacity ){
			direct.directVertexUploadCursor = 0;
			mapMode = D3D11_MAP_WRITE_DISCARD;
		}
		D3D11_MAPPED_SUBRESOURCE mapped{};
		if( FAILED( dev.context->Map( direct.directVertexBuffer, 0, mapMode, 0,
			&mapped ) ) ) return false;
		if( counters.directVertexUploadCensus &&
			frame.activeRenderCommandId < counters.directVertexUploadMapCount.size() ){
			counters.directVertexUploadMapCount[ frame.activeRenderCommandId ]++;
			counters.directVertexUploadVertexCount[ frame.activeRenderCommandId ] += count;
		}
		std::memcpy( static_cast<DirectVertex *>( mapped.pData ) +
			direct.directVertexUploadCursor, vertices,
			static_cast<std::size_t>( count ) * sizeof( DirectVertex ) );
		dev.context->Unmap( direct.directVertexBuffer, 0 );
		*baseVertex = direct.directVertexUploadCursor;
		direct.directVertexUploadCursor += count;
		return true;
	}

	DirectVertex Renderer::MakeDirectVertex( unsigned long long position,
		bool suppressKick ) const
	{
		DirectVertex vertex{};
		unsigned long long const xyOffset = gsState.gsRegisters[ GS_NATIVE_GS_XYOFFSET_1 ];
		int const x = static_cast<int>( position & 0xffffu ) -
			static_cast<int>( xyOffset & 0xffffu );
		int const y = static_cast<int>( ( position >> 16 ) & 0xffffu ) -
			static_cast<int>( ( xyOffset >> 32 ) & 0xffffu );
		vertex.position[ 0 ] = static_cast<float>( x ) / 16.0F;
		vertex.position[ 1 ] = static_cast<float>( y ) / 16.0F;
		vertex.position[ 2 ] = static_cast<float>(
			( position >> 32 ) & 0xffffffu ) / 16777215.0F;
		vertex.position[ 3 ] = 1.0F;
		unsigned long long const uv = gsState.gsRegisters[ GS_NATIVE_GS_UV ];
		vertex.uv[ 0 ] = static_cast<float>( uv & 0x3fffu ) / 16.0F;
		vertex.uv[ 1 ] = static_cast<float>( ( uv >> 16 ) & 0x3fffu ) /
			16.0F;
		unsigned long long const rgba = gsState.gsRegisters[ GS_NATIVE_GS_RGBAQ ];
		for( unsigned int channel = 0; channel < 4; channel++ ){
			vertex.color[ channel ] = static_cast<float>(
				( rgba >> ( channel * 8 ) ) & 0xffu ) / 255.0F;
		}
		vertex.suppressKick = suppressKick ? 1u : 0u;
		return vertex;
	}

	DirectTextureResource *Renderer::GetDirectTexture( unsigned int handle )
	{
		auto found = std::find_if( direct.directTextures.begin(),
			direct.directTextures.end(), [handle]( DirectTextureResource const &texture ){
				return texture.handle == handle;
			} );
		GS_NATIVE_TEXTURE_INFO currentInfo{};
		if( !GS_NativeTextureCopyInfo( handle, &currentInfo ) ||
			currentInfo.width == 0 || currentInfo.height == 0 ) return nullptr;
		if( found != direct.directTextures.end() && found->view != nullptr &&
			found->info.generation == currentInfo.generation ) return &*found;
		if( currentInfo.width > std::numeric_limits<std::size_t>::max() /
			currentInfo.height / 4u ){
			return nullptr;
		}
		std::size_t const pixelBytes = static_cast<std::size_t>(
			currentInfo.width ) * currentInfo.height * 4u;
		std::vector<unsigned char> pixels( pixelBytes );
		if( !GS_NativeTextureCopyPixels( handle, pixels.data(), pixels.size() ) ){
			return nullptr;
		}
		D3D11_TEXTURE2D_DESC description{};
		description.Width = currentInfo.width;
		description.Height = currentInfo.height;
		description.MipLevels = 1;
		description.ArraySize = 1;
		description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
		description.SampleDesc.Count = 1;
		description.Usage = D3D11_USAGE_IMMUTABLE;
		description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		D3D11_SUBRESOURCE_DATA initial{};
		initial.pSysMem = pixels.data();
		initial.SysMemPitch = currentInfo.width * 4u;
		ID3D11Texture2D *texture = nullptr;
		ID3D11ShaderResourceView *view = nullptr;
		HRESULT result = dev.device->CreateTexture2D( &description, &initial,
			&texture );
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateShaderResourceView( texture, nullptr,
				&view );
		}
		if( texture != nullptr ) texture->Release();
		if( FAILED( result ) ) return nullptr;
		if( found != direct.directTextures.end() ){
			if( found->view != nullptr ) found->view->Release();
			found->info = currentInfo;
			found->view = view;
			return &*found;
		}
		DirectTextureResource resource;
		resource.handle = handle;
		resource.info = currentInfo;
		resource.view = view;
		direct.directTextures.push_back( resource );
		return &direct.directTextures.back();
	}

	bool Renderer::ExecutePreparedDirectDraw( PreparedDirectDraw const &draw,
		unsigned int baseVertex )
	{
		if( draw.vertexCount == 0u ) return true;
		UINT const stride = sizeof( DirectVertex );
		UINT const offset = 0;
		dev.context->IASetInputLayout( direct.directInputLayout );
		dev.context->IASetVertexBuffers( 0, 1, &direct.directVertexBuffer, &stride,
			&offset );
		dev.context->IASetPrimitiveTopology( draw.topology );
		dev.context->VSSetShader( direct.directVertexShader, nullptr, 0 );
		dev.context->VSSetConstantBuffers( 0, 1, &gsState.directConstants );
		dev.context->PSSetShader( direct.directPixelShader, nullptr, 0 );
		dev.context->PSSetConstantBuffers( 0, 1, &gsState.directConstants );
		dev.context->PSSetShaderResources( 0, 1, &draw.textureView );
		ID3D11ShaderResourceView *filterDepthView = draw.filterDepthTest ?
			ColorFramebuffer( GS_NATIVE_FRAMEBUFFER_FILTER_0 )->shaderView : nullptr;
		dev.context->PSSetShaderResources( 1, 1, &filterDepthView );
		dev.context->PSSetSamplers( 0, 1, &draw.sampler );
		dev.context->OMSetDepthStencilState( draw.depthState, 0 );
		dev.context->RSSetState( draw.rasterizerState );
		for( unsigned int testPassIndex = 0;
			testPassIndex < draw.testPassCount; testPassIndex++ ){
			auto const &testPass = draw.testPasses[ testPassIndex ];
			dev.context->OMSetDepthStencilState( testPass.write_depth != 0 ?
				draw.depthState : draw.depthStateNoWrite, 0 );
			for( unsigned int passIndex = 0;
				passIndex < draw.blend.pass_count; passIndex++ ){
				auto const &blendPass = draw.blend.passes[ passIndex ];
				DirectShaderConstants const constants = {
					.logicalSize = { draw.logicalWidth, draw.logicalHeight },
					.forceRgbWhite = blendPass.force_rgb_white != 0 ? 1.0F : 0.0F,
					.useTexture = draw.textured &&
						!draw.diagnosticDisableTexture ? 1.0F : 0.0F,
					.alphaReference =
						static_cast<float>( draw.test.reference ) / 255.0F,
					.alphaFunction = draw.test.function,
					.alphaSelection =
						draw.diagnosticDisableAlpha ? 0u : testPass.selection,
					.textureFunction = draw.textureFunction,
					.textureAlpha = draw.textureColorComponent,
					.positionMode = draw.clipPosition ? 1u : 0u,
					.screenFilterMode = draw.screenFilterMode,
					.sourceContribution = draw.sourceContribution,
					.fogColor = { draw.fogColor[ 0 ], draw.fogColor[ 1 ],
						draw.fogColor[ 2 ], 0.0F },
					.fogParameters = { draw.fogParameters[ 0 ],
						draw.fogParameters[ 1 ], draw.fogParameters[ 2 ],
						draw.fogParameters[ 3 ] },
					.useFog = draw.fogEnabled ? 1u : 0u,
					.precomputedFog = draw.precomputedFog ? 1u : 0u,
					.scanMask = draw.scanMask,
					.physicalHeight = draw.physicalHeight,
					.filterDepthTest = draw.filterDepthTest ? 1u : 0u,
					.filterDepthFunction = draw.test.depth_function
				};
				SetDirectConstants( constants );
				if( !SetDirectBlend( blendPass, draw.alphaRegister, passIndex,
					draw.blend.fixed_factor, testPass.write_color != 0,
					testPass.write_alpha != 0 &&
						!draw.screenFilterDepthCapture, draw.sourceContribution != 0u ) ){
					direct.directDrawFailureReason = 4;
					return false;
				}
				dev.context->Draw( draw.vertexCount, baseVertex );
			}
		}
		return true;
	}

	bool Renderer::FlushPendingPrimDraws()
	{
		if( direct.pendingPrimDraws.empty() ) return true;
		bool okay = true;
		unsigned int const priorCommand = frame.activeRenderCommandId;
		frame.activeRenderCommandId = GS_RCMD_PRIM_RENDER_PACKET;
		for( std::size_t first = 0; first < direct.pendingPrimDraws.size(); ){
			std::size_t end = first;
			unsigned int pageVertexCount = 0u;
			while( end < direct.pendingPrimDraws.size() ){
				unsigned int const expectedOffset =
					direct.pendingPrimDraws[ first ].vertexOffset + pageVertexCount;
				if( direct.pendingPrimDraws[ end ].vertexOffset != expectedOffset ) break;
				std::size_t const count = direct.pendingPrimDraws[ end ].vertexCount;
				if( count > DirectVertexUploadCapacity ||
					pageVertexCount > DirectVertexUploadCapacity - count ) break;
				pageVertexCount += static_cast<unsigned int>( count );
				end++;
			}
			if( end == first || pageVertexCount == 0u ){
				okay = false;
				break;
			}
			unsigned int const pageVertexOffset =
				direct.pendingPrimDraws[ first ].vertexOffset;
			if( pageVertexOffset > direct.pendingPrimVertices.size() ||
				pageVertexCount > direct.pendingPrimVertices.size() - pageVertexOffset ){
				okay = false;
				break;
			}
			unsigned int pageBaseVertex = 0u;
			if( !UploadDirectVertices( direct.pendingPrimVertices.data() +
				pageVertexOffset, pageVertexCount,
				&pageBaseVertex ) ){
				okay = false;
				break;
			}
			unsigned int drawBaseVertex = pageBaseVertex;
			for( std::size_t index = first; index < end; index++ ){
				PreparedDirectDraw const &draw = direct.pendingPrimDraws[ index ];
				if( !ExecutePreparedDirectDraw( draw, drawBaseVertex ) ){
					okay = false;
				}
				drawBaseVertex += draw.vertexCount;
			}
			first = end;
		}
		if( !okay ) counters.primRejectCount[ 5 ]++;
		direct.pendingPrimDraws.clear();
		direct.pendingPrimVertices.clear();
		frame.activeRenderCommandId = priorCommand;
		return okay;
	}

	bool Renderer::DrawDirectVertices( bool executeDraw,
		unsigned int forcedTextureHandle, bool modelDepth, bool depthWrite,
		bool clipPosition, bool cullCounterClockwise, bool useFog,
		float const *fogParameters, unsigned int fogColor,
		unsigned int scanMask, unsigned int maximumVertexCount,
		bool precomputedFog )
	{

		bool const diagnosticDisableAlpha = diag.disableAlphaDiagnostic;
		bool const diagnosticDisableDepth = diag.disableDepthDiagnostic;
		bool const diagnosticDisableTexture = diag.disableTextureDiagnostic;
		bool const diagnosticDisableCull = diag.disableCullDiagnostic;
		direct.directDrawFailureReason = 0;
		if( direct.directVertices.empty() ) return true;
		unsigned long long const primitive = gsState.gsRegisters[ GS_NATIVE_GS_PRIM ];
		unsigned int const primitiveType = static_cast<unsigned int>(
			primitive & GS_NATIVE_PRIM_TYPE_MASK );
		unsigned int const gsContext = static_cast<unsigned int>(
			( primitive >> 9 ) & 1u ); /* PRIM CTXT */
		bool const textured = ( primitive & GS_NATIVE_PRIM_TEXTURED ) != 0;
		bool const blended = ( primitive & GS_NATIVE_PRIM_BLEND ) != 0;
		unsigned int textureColorComponent = 0;
		unsigned int textureFunction = 0;
		direct.directOutputScratch.clear();
		std::vector<DirectVertex> &output = direct.directOutputScratch;
		D3D11_PRIMITIVE_TOPOLOGY topology =
			D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
		bool supported = true;
		GS_NATIVE_TEXTURE_INFO textureInfo{};
		unsigned int textureHandle = 0;
		AutoImageResource *dynamicImage = nullptr;
		FramebufferSampleResource framebufferSample{};
		bool staticTexture = false;
		int samplerIndex = -1;
		unsigned long long const tex0 = textured ?
			gsState.gsRegisters[ GS_NATIVE_GS_TEX0_1 + gsContext ] : 0u;
		unsigned long long const tex1 = textured ?
			gsState.gsRegisters[ GS_NATIVE_GS_TEX1_1 + gsContext ] : 0u;
		unsigned long long const clamp = textured ?
			gsState.gsRegisters[ GS_NATIVE_GS_CLAMP_1 + gsContext ] : 0u;
		unsigned long long const alphaRegister =
			gsState.gsRegisters[ GS_NATIVE_GS_ALPHA_1 + gsContext ];
		unsigned long long const testValue = gsState.gsRegisters[ GS_NATIVE_GS_TEST_1 + gsContext ];
		bool const canCachePrimMaterial = !direct.activePrimOwnerKey.empty() &&
			frame.activeRenderCommandId == GS_RCMD_PRIM_RENDER_PACKET &&
			!diag.disablePrimMaterialCache;
		PrimMaterialCache *primMaterialCache = nullptr;
		if( canCachePrimMaterial ){
			auto const found = direct.primMaterialCaches.find( direct.activePrimOwnerKey );
			if( found != direct.primMaterialCaches.end() ){
				primMaterialCache = &found->second;
			}
		}
		bool const materialCacheHit = primMaterialCache != nullptr &&
			primMaterialCache->valid &&
			primMaterialCache->ownerKey == direct.activePrimOwnerKey &&
			primMaterialCache->primitive == primitive &&
			primMaterialCache->tex0 == tex0 && primMaterialCache->tex1 == tex1 &&
			primMaterialCache->clamp == clamp &&
			primMaterialCache->alpha == alphaRegister &&
			primMaterialCache->testValue == testValue &&
			primMaterialCache->forcedTextureHandle == forcedTextureHandle &&
			primMaterialCache->textured == textured;
		if( canCachePrimMaterial ){
			if( materialCacheHit ) counters.primMaterialCacheHitCount++;
			else counters.primMaterialCacheMissCount++;
		}
		ID3D11ShaderResourceView *cachedTextureView = nullptr;
		ID3D11SamplerState *cachedSampler = nullptr;
		if( materialCacheHit ){
			textureColorComponent = primMaterialCache->textureColorComponent;
			textureFunction = primMaterialCache->textureFunction;
			textureInfo = primMaterialCache->textureInfo;
			staticTexture = primMaterialCache->staticTexture;
			cachedTextureView = primMaterialCache->textureView;
			cachedSampler = primMaterialCache->sampler;
		}else if( textured ){
			textureColorComponent = static_cast<unsigned int>(
				( tex0 >> 34 ) & 1u );
			textureFunction = static_cast<unsigned int>(
				( tex0 >> 35 ) & 3u );
			supported = ( primitive & GS_NATIVE_PRIM_UV_COORDINATES ) != 0;
			float u = 0.0F;
			float v = 0.0F;
			for( DirectVertex const &vertex : direct.directVertices ){
				u += vertex.uv[ 0 ];
				v += vertex.uv[ 1 ];
			}
			u /= static_cast<float>( direct.directVertices.size() );
			v /= static_cast<float>( direct.directVertices.size() );
			samplerIndex = DirectSamplerIndex( clamp, tex1 );

			if( forcedTextureHandle == 0 ){
				ResolveFramebufferSample( tex0, -1, &framebufferSample );
			}
			textureColorComponent = GS_NativeFramebufferTextureAlpha(
				framebufferSample.view != nullptr ? framebufferSample.mapping.surface :
					GS_NATIVE_FRAMEBUFFER_NONE, textureColorComponent );
			if( framebufferSample.view == nullptr ){
				textureHandle = forcedTextureHandle != 0 ? forcedTextureHandle :
					GS_NativeTextureFindByTex0Uv( tex0, u, v );
				staticTexture = textureHandle != 0 &&
					GS_NativeTextureCopyInfo( textureHandle, &textureInfo ) != 0 &&
					textureInfo.texel_width > 0 && textureInfo.texel_height > 0;
			}
			if( framebufferSample.view == nullptr && !staticTexture ){
				dynamicImage = FindGsImage( tex0, u, v );
				if( dynamicImage != nullptr &&
					( dynamicImage->width == 0 || dynamicImage->height == 0 ||
						!EnsureAutoImageView( *dynamicImage, tex0 ) ) ){
					dynamicImage = nullptr;
				}
			}
			supported = supported && samplerIndex >= 0 &&
				( staticTexture || dynamicImage != nullptr ||
					framebufferSample.view != nullptr );
		}

		unsigned int const tex0Format = textured ? static_cast<unsigned int>(
			( gsState.gsRegisters[ GS_NATIVE_GS_TEX0_1 + gsContext ] >> 20u ) & 0x3fu ) : 0u;
		unsigned int const frameFormat = static_cast<unsigned int>(
			( gsState.gsRegisters[ GS_NATIVE_GS_FRAME_1 ] >> 24u ) & 0x3fu );
		bool const screenFilterDepthCapture = textured &&
			framebufferSample.mapping.surface ==
				GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH &&
			targets.activeFramebuffer.color == GS_NATIVE_FRAMEBUFFER_FILTER_0 &&
			tex0Format == GS_NATIVE_PSMZ24 && frameFormat == GS_NATIVE_PSMZ24 &&
			targets.logicalWidth == 256.0F && targets.logicalHeight == 224.0F;
		bool const screenFilterSceneAdd = textured &&

			( gsState.gsRegisters[ GS_NATIVE_GS_TEX0_1 + gsContext ] == 0x0000000664020000ULL ||
				gsState.gsRegisters[ GS_NATIVE_GS_TEX0_1 + gsContext ] == 0x0000000664021000ULL ) &&
			targets.activeFramebuffer.color == GS_NATIVE_FRAMEBUFFER_FILTER_1 &&
			tex0Format == GS_NATIVE_PSMCT32 && frameFormat == GS_NATIVE_PSMCT32 &&
			targets.logicalWidth == 256.0F && targets.logicalHeight == 224.0F;
		bool const screenFilterFinalAdd = textured &&
			framebufferSample.mapping.surface ==
				GS_NATIVE_FRAMEBUFFER_FILTER_1 &&
			( targets.activeFramebuffer.color == GS_NATIVE_FRAMEBUFFER_MAIN_0 ||
				targets.activeFramebuffer.color == GS_NATIVE_FRAMEBUFFER_MAIN_1 ) &&
			tex0Format == GS_NATIVE_PSMCT32 && frameFormat == GS_NATIVE_PSMCT32 &&
			targets.logicalWidth == 512.0F && targets.logicalHeight == 448.0F;
		unsigned int const screenFilterMode = screenFilterDepthCapture ? 1u :
			screenFilterSceneAdd ? 2u : screenFilterFinalAdd ? 3u : 0u;
		if( screenFilterMode != 0u ) direct.screenFilterModeExecuted = screenFilterMode;
		GS_NATIVE_GS_BLEND blend{};
		GS_NATIVE_GS_TEST test{};
		GS_NATIVE_GS_TEST_COLOR_PASS testPasses[ 2 ]{};
		unsigned int testPassCount = 0u;
		if( materialCacheHit ){
			blend = primMaterialCache->blend;
			test = primMaterialCache->test;
			std::memcpy( testPasses, primMaterialCache->testPasses,
				sizeof( testPasses ) );
			testPassCount = primMaterialCache->testPassCount;
		}else if( blended ){
			supported = supported &&
				GS_NativeDecodeGsBlend( alphaRegister, &blend ) != 0;
		}else{
			blend.pass_count = 1;
			blend.passes[ 0 ].enabled = 0;
		}
		if( !materialCacheHit ){
			supported = supported &&
				GS_NativeDecodeGsTest( testValue, &test ) != 0;
			testPassCount = GS_NativeBuildGsTestColorPasses( &test,
				testPasses );
		}
		if( primitiveType == 1u && ( direct.directVertices.size() & 1u ) == 0 ){
			topology = D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
			output.reserve( direct.directVertices.size() );
			for( std::size_t index = 0; index < direct.directVertices.size(); index += 2u ){
				if( direct.directVertices[ index + 1u ].suppressKick != 0u ) continue;
				output.push_back( direct.directVertices[ index ] );
				output.push_back( direct.directVertices[ index + 1u ] );
			}
		}else if( primitiveType == 6u && ( direct.directVertices.size() & 1u ) == 0 ){
			topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
			output.reserve( direct.directVertices.size() * 3 );
			for( std::size_t index = 0; index < direct.directVertices.size();
				index += 2 ){
				DirectVertex const &upperLeft = direct.directVertices[ index ];
				DirectVertex const &bottomRight = direct.directVertices[ index + 1 ];
				if( bottomRight.suppressKick != 0u ) continue;
				auto corner = [&]( bool right, bool bottom ){
					DirectVertex result = upperLeft;
					if( right ){
						result.position[ 0 ] = bottomRight.position[ 0 ];
						result.uv[ 0 ] = bottomRight.uv[ 0 ];
					}
					if( bottom ){
						result.position[ 1 ] = bottomRight.position[ 1 ];
						result.uv[ 1 ] = bottomRight.uv[ 1 ];
					}
					return result;
				};
				output.push_back( corner( false, false ) );
				output.push_back( corner( true, false ) );
				output.push_back( corner( true, true ) );
				output.push_back( corner( false, false ) );
				output.push_back( corner( true, true ) );
				output.push_back( corner( false, true ) );
			}
		}else if( primitiveType == 3u &&
			( direct.directVertices.size() % 3u ) == 0 ){
			topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
			output.reserve( direct.directVertices.size() );
			for( std::size_t index = 0; index < direct.directVertices.size(); index += 3u ){
				if( direct.directVertices[ index + 2u ].suppressKick != 0u ) continue;
				output.push_back( direct.directVertices[ index ] );
				output.push_back( direct.directVertices[ index + 1u ] );
				output.push_back( direct.directVertices[ index + 2u ] );
			}
		}else if( primitiveType == 4u ){

			topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
			if( direct.directVertices.size() >= 3u ){
				output.reserve( ( direct.directVertices.size() - 2u ) * 3u );
			}
			for( std::size_t index = 2u; index < direct.directVertices.size(); index++ ){
				if( direct.directVertices[ index ].suppressKick != 0u ) continue;
				if( ( index & 1u ) == 0u ){
					output.push_back( direct.directVertices[ index - 2u ] );
					output.push_back( direct.directVertices[ index - 1u ] );
				}else{
					output.push_back( direct.directVertices[ index - 1u ] );
					output.push_back( direct.directVertices[ index - 2u ] );
				}
				output.push_back( direct.directVertices[ index ] );
			}
		}else{
			supported = false;
		}
		direct.directVertices.clear();
		if( supported && output.empty() ) return true;
		if( !supported ||
			output.size() > maximumVertexCount ||
			maximumVertexCount > DirectVertexUploadCapacity ){
			direct.directDrawFailureReason = 1;
			return false;
		}
		if( textured && staticTexture ){
			for( DirectVertex &vertex : output ){
				vertex.uv[ 0 ] = ( vertex.uv[ 0 ] -
					static_cast<float>( textureInfo.texel_offset_x ) ) /
					textureInfo.texel_width;
				vertex.uv[ 1 ] = ( vertex.uv[ 1 ] -
					static_cast<float>( textureInfo.texel_offset_y ) ) /
					textureInfo.texel_height;
			}
		}else if( textured && dynamicImage != nullptr ){
			for( DirectVertex &vertex : output ){
				vertex.uv[ 0 ] = ( vertex.uv[ 0 ] - dynamicImage->originX ) /
					static_cast<float>( dynamicImage->width );
				vertex.uv[ 1 ] = ( vertex.uv[ 1 ] - dynamicImage->originY ) /
					static_cast<float>( dynamicImage->height );
			}
		}else if( textured ){
			for( DirectVertex &vertex : output ){
				vertex.uv[ 0 ] = ( vertex.uv[ 0 ] -
					framebufferSample.mapping.texel_offset_x ) /
					static_cast<float>( framebufferSample.mapping.logical_width );
				vertex.uv[ 1 ] = ( vertex.uv[ 1 ] -
					framebufferSample.mapping.texel_offset_y ) /
					static_cast<float>( framebufferSample.mapping.logical_height );
			}
		}
		if( !executeDraw ) return true;
		DirectTextureResource *texture = !materialCacheHit && textured &&
			staticTexture ? GetDirectTexture( textureHandle ) : nullptr;
		ID3D11SamplerState *sampler = materialCacheHit ? cachedSampler :
			( textured ? GetDirectSampler( samplerIndex ) : nullptr );
		ID3D11ShaderResourceView *textureView = materialCacheHit ?
			cachedTextureView : ( texture != nullptr ? texture->view :
				( dynamicImage != nullptr ? dynamicImage->view :
					framebufferSample.view ) );
		if( textured && ( textureView == nullptr || sampler == nullptr ) ){
			direct.directDrawFailureReason = 2;
			return false;
		}
		if( !materialCacheHit && canCachePrimMaterial &&
			( !textured || ( staticTexture && forcedTextureHandle != 0u ) ) ){
			PrimMaterialCache &cache = direct.primMaterialCaches[ direct.activePrimOwnerKey ];
			cache = {};
			cache.valid = true;
			cache.ownerKey = direct.activePrimOwnerKey;
			cache.primitive = primitive;
			cache.tex0 = tex0;
			cache.tex1 = tex1;
			cache.clamp = clamp;
			cache.alpha = alphaRegister;
			cache.testValue = testValue;
			cache.forcedTextureHandle = forcedTextureHandle;
			cache.textureColorComponent = textureColorComponent;
			cache.textureFunction = textureFunction;
			cache.textureInfo = textureInfo;
			cache.textureView = textureView;
			cache.sampler = sampler;
			cache.test = test;
			std::memcpy( cache.testPasses, testPasses,
				sizeof( testPasses ) );
			cache.testPassCount = testPassCount;
			cache.blend = blend;
			cache.textured = textured;
			cache.staticTexture = staticTexture;
		}
		PreparedDirectDraw draw{};
		draw.vertexCount = static_cast<unsigned int>( output.size() );
		draw.topology = topology;
		draw.textureView = textureView;
		draw.sampler = sampler;
		bool const writesDepth = modelDepth && depthWrite &&
			GS_NativeGsDepthWrites( gsState.gsRegisters[ GS_NATIVE_GS_ZBUF_1 + gsContext ], 1u ) != 0;
		draw.depthState = diagnosticDisableDepth ? GsAlwaysDepthState() :
			GsDepthState( test, writesDepth );
		draw.depthStateNoWrite = diagnosticDisableDepth ? GsAlwaysDepthState() :
			GsDepthState( test, false );
		draw.rasterizerState = cullCounterClockwise && !diagnosticDisableCull ?
			gsState.mdbCullRasterizer : gsState.directRasterizer;
		draw.test = test;
		std::memcpy( draw.testPasses, testPasses, sizeof( testPasses ) );
		draw.testPassCount = testPassCount;
		draw.blend = blend;
		draw.alphaRegister = alphaRegister;
		draw.logicalWidth = targets.logicalWidth;
		draw.logicalHeight = targets.logicalHeight;
		draw.textureFunction = textureFunction;
		draw.textureColorComponent = textureColorComponent;
		draw.screenFilterMode = screenFilterMode;
		draw.sourceContribution = blended && !screenFilterDepthCapture ?
			GS_NativeGsSourceContributionMode( alphaRegister ) : 0u;
		draw.textured = textured;
		draw.clipPosition = clipPosition;
		draw.diagnosticDisableAlpha = diagnosticDisableAlpha;
		draw.diagnosticDisableTexture = diagnosticDisableTexture;
		draw.screenFilterDepthCapture = screenFilterDepthCapture;
		draw.filterDepthTest = !diag.disableDepthDiagnostic && test.depth_enabled != 0u &&
			targets.activeFramebuffer.depth == GS_NATIVE_FRAMEBUFFER_FILTER_DEPTH &&
			targets.activeFramebuffer.color == GS_NATIVE_FRAMEBUFFER_FILTER_1;
		draw.fogEnabled = useFog && fogParameters != nullptr;
		draw.precomputedFog = precomputedFog;
		draw.scanMask = scanMask & 3u;
		FramebufferResource const *activeColor = ColorFramebuffer(
			targets.activeFramebuffer.color );
		draw.physicalHeight = activeColor != nullptr ?
			activeColor->physicalHeight :
			std::max( 1u, static_cast<unsigned int>( targets.logicalHeight ) );
		draw.fogColor[ 0 ] = static_cast<float>( fogColor & 0xffu ) / 255.0F;
		draw.fogColor[ 1 ] = static_cast<float>(
			( fogColor >> 8u ) & 0xffu ) / 255.0F;
		draw.fogColor[ 2 ] = static_cast<float>(
			( fogColor >> 16u ) & 0xffu ) / 255.0F;
		if( draw.fogEnabled ){
			std::memcpy( draw.fogParameters, fogParameters,
				sizeof( draw.fogParameters ) );
		}

		if( frame.activeRenderCommandId == GS_RCMD_PRIM_RENDER_PACKET &&
			!diag.disablePrimBatch ){
			if( direct.pendingPrimVertices.size() >
				std::numeric_limits<unsigned int>::max() - output.size() ){
				direct.directDrawFailureReason = 3;
				return false;
			}
			draw.vertexOffset = static_cast<unsigned int>(
				direct.pendingPrimVertices.size() );
			direct.pendingPrimVertices.insert( direct.pendingPrimVertices.end(), output.begin(),
				output.end() );
			direct.pendingPrimDraws.push_back( std::move( draw ) );
			return true;
		}
		unsigned int baseVertex = 0;
		if( !UploadDirectVertices( output.data(),
			static_cast<unsigned int>( output.size() ), &baseVertex ) ){
			direct.directDrawFailureReason = 3;
			return false;
		}
		return ExecutePreparedDirectDraw( draw, baseVertex );
	}
}
