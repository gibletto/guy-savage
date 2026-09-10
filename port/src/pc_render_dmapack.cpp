/* DMA packets: the automatic dmapack opcode stream, direct VIF/GIF packets, GS
   local-memory images and dynamic textures. */

#include "pc_renderer_internal.hpp"

namespace gs::render
{
	AutoImageResource *Renderer::FindGsImage( unsigned long long tex0,
		float u, float v )
	{
		unsigned int const base = static_cast<unsigned int>( tex0 & 0x3fffu );
		unsigned int const format = static_cast<unsigned int>(
			( tex0 >> 20 ) & 0x3fu );
		AutoImageResource *match = nullptr;
		for( AutoImageResource &image : dmapack.autoImages ){
			if( image.vramAddress64 != base || image.format != format ||
				u < static_cast<float>( image.originX ) ||
				u > static_cast<float>( image.originX + image.width ) ||
				v < static_cast<float>( image.originY ) ||
				v > static_cast<float>( image.originY + image.height ) ) continue;
			if( match == nullptr || image.serial > match->serial ) match = &image;
		}
		return match;
	}

	AutoImageResource *Renderer::FindGsPalette( unsigned long long tex0 )
	{
		unsigned int const base = static_cast<unsigned int>(
			( tex0 >> 37 ) & 0x3fffu );
		unsigned int const format = static_cast<unsigned int>(
			( tex0 >> 51 ) & 0x0fu );
		unsigned int const csa = static_cast<unsigned int>(
			( tex0 >> 56 ) & 0x1fu );
		unsigned int const x = ( csa & 1u ) != 0 ? 8u : 0u;
		unsigned int const y = csa & ~1u;
		AutoImageResource *match = nullptr;
		for( AutoImageResource &image : dmapack.autoImages ){
			if( image.vramAddress64 != base || image.format != format ||
				x < image.originX || x >= image.originX + image.width ||
				y < image.originY || y >= image.originY + image.height ) continue;
			if( match == nullptr || image.serial > match->serial ) match = &image;
		}
		return match;
	}

	bool Renderer::CreateAutoImageView( AutoImageResource &image,
		unsigned long long tex0 )
	{
		if( image.width == 0 || image.height == 0 || image.raw.empty() ||
			image.width > std::numeric_limits<std::size_t>::max() /
			image.height / 4u ) return false;
		GS_NATIVE_GS_IMAGE_SOURCE const texels = {
			image.width, image.height, image.format, image.raw.data(),
			image.raw.size()
		};
		GS_NATIVE_GS_IMAGE_SOURCE paletteSource{};
		GS_NATIVE_GS_IMAGE_SOURCE const *palette = nullptr;
		if( IsIndexedAutoFormat( image.format ) ){
			AutoImageResource *found = FindGsPalette( tex0 );
			if( found == nullptr || found->raw.empty() ) return false;
			paletteSource = { found->width, found->height, found->format,
				found->raw.data(), found->raw.size() };
			palette = &paletteSource;
		}
		std::size_t const pixelCount = static_cast<std::size_t>( image.width ) *
			image.height;
		std::vector<unsigned char> rgba( pixelCount * 4u );
		if( !GS_NativeDecodeGsImageRgba( &texels, palette, tex0,
			rgba.data(), rgba.size() ) ) return false;

		D3D11_TEXTURE2D_DESC description{};
		description.Width = image.width;
		description.Height = image.height;
		description.MipLevels = 1;
		description.ArraySize = 1;
		description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		description.SampleDesc.Count = 1;
		description.Usage = D3D11_USAGE_IMMUTABLE;
		description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		D3D11_SUBRESOURCE_DATA initial{};
		initial.pSysMem = rgba.data();
		initial.SysMemPitch = image.width * 4u;
		ID3D11Texture2D *texture = nullptr;
		ID3D11ShaderResourceView *view = nullptr;
		HRESULT result = dev.device->CreateTexture2D( &description, &initial,
			&texture );
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateShaderResourceView( texture, nullptr, &view );
		}
		if( texture != nullptr ) texture->Release();
		if( FAILED( result ) ) return false;
		if( image.view != nullptr ) image.view->Release();
		image.view = view;
		image.decodedTex0 = tex0;
		return true;
	}

	bool Renderer::EnsureAutoImageView( AutoImageResource &image,
		unsigned long long tex0 )
	{
		if( image.view != nullptr && ( !IsIndexedAutoFormat( image.format ) ||
			image.decodedTex0 == tex0 ) ) return true;
		return CreateAutoImageView( image, tex0 );
	}

	bool Renderer::ApplyDynamicTexture( void const *payload,
		unsigned int qwords )
	{
		if( payload == nullptr || qwords <
			sizeof( GS_NATIVE_UPDATE_DYNAMIC_TEXTURE ) / 16u ) return false;
		auto const *command = static_cast<GS_NATIVE_UPDATE_DYNAMIC_TEXTURE const *>(
			payload );
		std::size_t const payloadSize = static_cast<std::size_t>( qwords ) * 16u;
		std::size_t const dataSize = static_cast<std::size_t>(
			command->texel_data_size ) + command->palette_data_size;
		if( dataSize > payloadSize - sizeof( *command ) ) return false;
		if( command->operation == GS_NATIVE_DYNAMIC_TEXTURE_MOVE ){
			GS_NATIVE_TEXTURE_INFO sourceInfo{};
			GS_NATIVE_TEXTURE_INFO destinationInfo{};
			if( command->source_handle == 0 || command->destination_handle == 0 ||
				!GS_NativeTextureCopyInfo( command->source_handle, &sourceInfo ) ||
				!GS_NativeTextureCopyInfo( command->destination_handle,
					&destinationInfo ) || sourceInfo.width != destinationInfo.width ||
				sourceInfo.height != destinationInfo.height ) return false;
			if( sourceInfo.width > std::numeric_limits<std::size_t>::max() /
				sourceInfo.height / 4u ) return false;
			std::size_t const bytes = static_cast<std::size_t>( sourceInfo.width ) *
				sourceInfo.height * 4u;
			std::vector<unsigned char> pixels( bytes );
			return GS_NativeTextureCopyPixels( command->source_handle,
				pixels.data(), pixels.size() ) != 0 &&
				GS_NativeTextureUpdatePixels( command->destination_handle,
					pixels.data(), pixels.size() ) != 0;
		}
		if( command->operation != GS_NATIVE_DYNAMIC_TEXTURE_LOAD ||
			command->destination_handle == 0 || command->texel_width == 0 ||
			command->texel_height == 0 || command->texel_width >
			std::numeric_limits<std::size_t>::max() / command->texel_height / 4u ){
			return false;
		}
		GS_NATIVE_TEXTURE_INFO destinationInfo{};
		if( !GS_NativeTextureCopyInfo( command->destination_handle,
			&destinationInfo ) || destinationInfo.width != command->texel_width ||
			destinationInfo.height != command->texel_height ) return false;
		auto const *bytes = static_cast<unsigned char const *>( payload ) +
			sizeof( *command );
		GS_NATIVE_GS_IMAGE_SOURCE const texels = {
			command->texel_width, command->texel_height, command->texel_format,
			bytes, command->texel_data_size
		};
		GS_NATIVE_GS_IMAGE_SOURCE palette{};
		GS_NATIVE_GS_IMAGE_SOURCE const *paletteSource = nullptr;
		if( command->palette_data_size != 0 ){
			palette = { command->palette_width, command->palette_height,
				command->palette_format, bytes + command->texel_data_size,
				command->palette_data_size };
			paletteSource = &palette;
		}
		std::size_t const pixelBytes = static_cast<std::size_t>(
			command->texel_width ) * command->texel_height * 4u;
		std::vector<unsigned char> bgra( pixelBytes );
		if( !GS_NativeDecodeGsImageRgba( &texels, paletteSource,
			command->tex0, bgra.data(), bgra.size() ) ) return false;
		for( std::size_t offset = 0; offset < bgra.size(); offset += 4u ){
			std::swap( bgra[ offset ], bgra[ offset + 2u ] );
		}
		return GS_NativeTextureUpdatePixels( command->destination_handle,
			bgra.data(), bgra.size() ) != 0;
	}

	bool Renderer::StoreGsImage( GS_NATIVE_GS_TRANSFER const &transfer,
		void const *data, unsigned int qwords )
	{
		if( transfer.transfer_direction != 0u || data == nullptr ||
			qwords != GS_NativeGsTransferExpectedQwords( &transfer ) ) return false;
		std::size_t const dataSize = static_cast<std::size_t>( qwords ) * 16u;
		for( AutoImageResource &resource : dmapack.autoImages ){
			if( IsIndexedAutoFormat( resource.format ) && resource.view != nullptr ){
				resource.view->Release();
				resource.view = nullptr;
				resource.decodedTex0 = 0;
			}
		}
		auto found = std::find_if( dmapack.autoImages.begin(), dmapack.autoImages.end(),
			[&transfer]( AutoImageResource const &resource ){
				return resource.vramAddress64 == transfer.destination_base_64 &&
					resource.format == transfer.destination_format &&
					resource.originX == transfer.destination_x &&
					resource.originY == transfer.destination_y &&
					resource.width == transfer.width &&
					resource.height == transfer.height;
			} );
		if( found == dmapack.autoImages.end() ){
			dmapack.autoImages.emplace_back();
			found = dmapack.autoImages.end() - 1;
		}
		if( found->view != nullptr ) found->view->Release();
		found->view = nullptr;
		found->decodedTex0 = 0;
		found->vramAddress64 = transfer.destination_base_64;
		found->vramWidth64 = transfer.destination_width_64;
		found->width = transfer.width;
		found->height = transfer.height;
		found->format = transfer.destination_format;
		found->originX = transfer.destination_x;
		found->originY = transfer.destination_y;
		dmapack.gsImageSerial++;
		if( dmapack.gsImageSerial == 0 ) dmapack.gsImageSerial = 1;
		found->serial = dmapack.gsImageSerial;
		auto const *source = static_cast<unsigned char const *>( data );
		found->raw.assign( source, source + dataSize );
		if( found->format == 0u || found->format == 2u ||
			found->format == 10u ) return CreateAutoImageView( *found, 0 );
		return true;
	}

	bool Renderer::DrawAutoBatch( GS_NATIVE_AUTO_DRAW_BATCH const *batch )
	{
		if( batch == nullptr || batch->vertices == nullptr ||
			batch->vertex_count == 0 ||
			batch->vertex_count > DirectVertexCapacity ) return false;
		std::vector<DirectVertex> output;
		output.reserve( batch->vertex_count );
		for( unsigned int index = 0; index < batch->vertex_count; index++ ){
			auto const &source = batch->vertices[ index ];
			DirectVertex vertex{};
			vertex.position[ 0 ] = source.x;
			vertex.position[ 1 ] = source.y;
			vertex.position[ 2 ] = source.z;
			vertex.position[ 3 ] = 1.0F;
			vertex.uv[ 0 ] = source.u;
			vertex.uv[ 1 ] = source.v;
			std::copy( std::begin( source.color ), std::end( source.color ),
				std::begin( vertex.color ) );
			output.push_back( vertex );
		}

		unsigned int textureHandle = batch->texture_handle;
		GS_NATIVE_TEXTURE_INFO textureInfo{};
		AutoImageResource *dynamicImage = nullptr;
		FramebufferSampleResource framebufferSample{};
		bool staticTexture = false;
		int samplerIndex = -1;
		if( batch->textured != 0 ){
			if( batch->frame_texture_page >= 0 ){
				if( !ResolveFramebufferSample( batch->tex0,
					batch->frame_texture_page, &framebufferSample ) ) return false;
			}else if( textureHandle == 0 ){
				float u = 0.0F;
				float v = 0.0F;
				for( DirectVertex const &vertex : output ){
					u += vertex.uv[ 0 ];
					v += vertex.uv[ 1 ];
				}
				u /= static_cast<float>( output.size() );
				v /= static_cast<float>( output.size() );
				textureHandle = GS_NativeTextureFindByTex0Uv(
					batch->tex0, u, v );
			}
			staticTexture = batch->frame_texture_page < 0 &&
				textureHandle != 0 && GS_NativeTextureCopyInfo(
				textureHandle, &textureInfo ) && textureInfo.texel_width != 0 &&
				textureInfo.texel_height != 0;
			if( staticTexture ){
				for( DirectVertex &vertex : output ){
					vertex.uv[ 0 ] = ( vertex.uv[ 0 ] -
						static_cast<float>( textureInfo.texel_offset_x ) ) /
						textureInfo.texel_width;
					vertex.uv[ 1 ] = ( vertex.uv[ 1 ] -
						static_cast<float>( textureInfo.texel_offset_y ) ) /
						textureInfo.texel_height;
				}
			}else if( framebufferSample.view == nullptr ){
				dynamicImage = FindGsImage( batch->tex0,
					output.front().uv[ 0 ], output.front().uv[ 1 ] );
				if( dynamicImage != nullptr && dynamicImage->width != 0 &&
					dynamicImage->height != 0 &&
					EnsureAutoImageView( *dynamicImage, batch->tex0 ) ){
					textureHandle = 0;
					for( DirectVertex &vertex : output ){
						vertex.uv[ 0 ] = ( vertex.uv[ 0 ] - dynamicImage->originX ) /
							static_cast<float>( dynamicImage->width );
						vertex.uv[ 1 ] = ( vertex.uv[ 1 ] - dynamicImage->originY ) /
							static_cast<float>( dynamicImage->height );
					}
				}else{
					dynamicImage = nullptr;
					if( !ResolveFramebufferSample( batch->tex0, -1,
						&framebufferSample ) ) return false;
				}
			}
			if( framebufferSample.view != nullptr ){
				for( DirectVertex &vertex : output ){
					vertex.uv[ 0 ] = ( vertex.uv[ 0 ] -
						framebufferSample.mapping.texel_offset_x ) /
						static_cast<float>(
							framebufferSample.mapping.logical_width );
					vertex.uv[ 1 ] = ( vertex.uv[ 1 ] -
						framebufferSample.mapping.texel_offset_y ) /
						static_cast<float>(
							framebufferSample.mapping.logical_height );
				}
			}
			unsigned long long const tex1 = batch->filter_linear != 0 ?
				( 1ULL << 5 ) | ( 1ULL << 6 ) : 0;
			samplerIndex = DirectSamplerIndex( batch->clamp, tex1 );
			if( samplerIndex < 0 ) return false;
		}

		GS_NATIVE_GS_BLEND blend{};
		if( !GS_NativeDecodeGsBlend( batch->alpha, &blend ) ) return false;
		unsigned int const sourceContribution = blend.passes[ 0 ].enabled != 0 ?
			GS_NativeGsSourceContributionMode( batch->alpha ) : 0u;
		GS_NATIVE_GS_TEST test{};
		if( !GS_NativeDecodeGsTest( batch->test, &test ) ) return false;
		GS_NATIVE_GS_TEST_COLOR_PASS testPasses[ 2 ]{};
		unsigned int const testPassCount =
			GS_NativeBuildGsTestColorPasses( &test, testPasses );
		DirectTextureResource *texture = batch->textured != 0 &&
			staticTexture ? GetDirectTexture( textureHandle ) : nullptr;
		ID3D11SamplerState *sampler = batch->textured != 0 ?
			GetDirectSampler( samplerIndex ) : nullptr;
		if( batch->textured != 0 &&
			( ( texture == nullptr && dynamicImage == nullptr &&
				framebufferSample.view == nullptr ) || sampler == nullptr ) ){
			return false;
		}
		unsigned int baseVertex = 0;
		if( !UploadDirectVertices( output.data(),
			static_cast<unsigned int>( output.size() ), &baseVertex ) ) return false;
		UINT const stride = sizeof( DirectVertex );
		UINT const offset = 0;
		dev.context->IASetInputLayout( direct.directInputLayout );
		dev.context->IASetVertexBuffers( 0, 1, &direct.directVertexBuffer, &stride,
			&offset );
		dev.context->IASetPrimitiveTopology(
			D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
		dev.context->VSSetShader( direct.directVertexShader, nullptr, 0 );
		dev.context->VSSetConstantBuffers( 0, 1, &gsState.directConstants );
		dev.context->PSSetShader( direct.directPixelShader, nullptr, 0 );
		ID3D11ShaderResourceView *textureView = texture != nullptr ?
			texture->view : ( dynamicImage != nullptr ? dynamicImage->view :
				framebufferSample.view );
		dev.context->PSSetShaderResources( 0, 1, &textureView );
		dev.context->PSSetSamplers( 0, 1, &sampler );

		dev.context->OMSetDepthStencilState( GsDepthState( test, false ), 0 );
		dev.context->RSSetState( gsState.directRasterizer );
		for( unsigned int testPassIndex = 0; testPassIndex < testPassCount;
			testPassIndex++ ){
			auto const &testPass = testPasses[ testPassIndex ];
			for( unsigned int passIndex = 0; passIndex < blend.pass_count;
				passIndex++ ){
				auto const &blendPass = blend.passes[ passIndex ];
				DirectShaderConstants const constants = {
					.logicalSize = {
						static_cast<float>( targets.activeFramebuffer.logical_width ),
						static_cast<float>( targets.activeFramebuffer.logical_height ) },
					.forceRgbWhite = blendPass.force_rgb_white != 0 ? 1.0F : 0.0F,
					.useTexture = batch->textured != 0 ? 1.0F : 0.0F,
					.alphaReference = static_cast<float>( test.reference ) / 255.0F,
					.alphaFunction = test.function,
					.alphaSelection = testPass.selection,
					.textureFunction =
						static_cast<unsigned int>( ( batch->tex0 >> 35 ) & 3u ),
					.textureAlpha =
						static_cast<unsigned int>( GS_NativeFramebufferTextureAlpha(
						framebufferSample.view != nullptr ?
						framebufferSample.mapping.surface : GS_NATIVE_FRAMEBUFFER_NONE,
						static_cast<unsigned int>( ( batch->tex0 >> 34 ) & 1u ) ) ),
					.sourceContribution = sourceContribution
				};
				SetDirectConstants( constants );
				if( !SetDirectBlend( blendPass, batch->alpha, passIndex,
					blend.fixed_factor, testPass.write_color != 0,
					testPass.write_alpha != 0, sourceContribution != 0u ) ) return false;
				dev.context->Draw( static_cast<UINT>( output.size() ), baseVertex );
			}
		}
		return true;
	}

	bool Renderer::UploadAutoImage( GS_NATIVE_AUTO_DRAW_IMAGE const *image )
	{
		if( image == nullptr || image->data == nullptr || image->width == 0 ||
			image->height == 0 || ( image->data_size & 15u ) != 0 ) return false;
		GS_NATIVE_GS_TRANSFER transfer{};
		transfer.destination_base_64 = image->vram_address_64;
		transfer.destination_width_64 = image->vram_width_64;
		transfer.destination_format = static_cast<unsigned char>( image->format );
		transfer.width = image->width;
		transfer.height = image->height;
		transfer.transfer_direction = 0;
		return StoreGsImage( transfer, image->data, image->data_size / 16u );
	}

	void Renderer::AutoDraw( void *user, GS_NATIVE_AUTO_DRAW_BATCH const *batch )
	{
		auto *execute = static_cast<AutoExecuteContext *>( user );
		if( execute == nullptr || !execute->host->DrawAutoBatch( batch ) ){
			if( execute != nullptr ) execute->drawFailed = true;
		}
	}

	void Renderer::AutoViewport( void *user, int x, int y, int width,
		int height )
	{
		auto *execute = static_cast<AutoExecuteContext *>( user );
		if( execute != nullptr ){
			execute->host->SetAutoViewport( x, y, width, height );
		}
	}

	void Renderer::AutoImage( void *user,
		GS_NATIVE_AUTO_DRAW_IMAGE const *image )
	{
		auto *execute = static_cast<AutoExecuteContext *>( user );
		if( execute == nullptr || !execute->host->UploadAutoImage( image ) ){
			if( execute != nullptr ) execute->drawFailed = true;
		}
	}

	void Renderer::AutoRenderBuffer( void *user, int page )
	{
		auto *execute = static_cast<AutoExecuteContext *>( user );
		if( execute == nullptr ) return;
		GS_NATIVE_FRAMEBUFFER_TARGET target{};
		if( !GS_NativeFramebufferTargetFromRenderBuffer( page,
			execute->host->targets.currentMainFramebuffer, &target ) ||
			!execute->host->BindFramebufferTarget( target ) ){
			execute->drawFailed = true;
			return;
		}
		FramebufferResource *surface = execute->host->ColorFramebuffer(
			target.color );
		if( surface != nullptr ){
			execute->host->dmapack.autoDrawState.surface_width =
				static_cast<float>( surface->physicalWidth );
			execute->host->dmapack.autoDrawState.surface_height =
				static_cast<float>( surface->physicalHeight );
			execute->host->dmapack.autoDrawState.viewport_width =
				execute->host->dmapack.autoDrawState.surface_width;
			execute->host->dmapack.autoDrawState.viewport_height =
				execute->host->dmapack.autoDrawState.surface_height;
		}
	}

	bool Renderer::DecodeAutoPacket( GS_NATIVE_RENDER_DMAPACK const *packet,
		GS_NATIVE_AUTO_DRAW_STATS *stats )
	{
		if( packet == nullptr || packet->data == nullptr ||
			packet->data_size <= 0 ) return false;
		FramebufferResource *surface = ColorFramebuffer(
			targets.activeFramebuffer.color );
		if( surface == nullptr ) return false;
		dmapack.autoDrawState.surface_width = static_cast<float>(
			surface->physicalWidth );
		dmapack.autoDrawState.surface_height = static_cast<float>(
			surface->physicalHeight );
		dmapack.autoDrawState.viewport_width = dmapack.autoDrawState.surface_width;
		dmapack.autoDrawState.viewport_height = dmapack.autoDrawState.surface_height;
		AutoExecuteContext execute{ this, false };
		GS_NATIVE_AUTO_DRAW_CALLBACKS const callbacks = {
			AutoDraw, AutoViewport, AutoImage, AutoRenderBuffer
		};
		return GS_NativeExecuteAutoDraw( packet->data, packet->data_size,
			&dmapack.autoDrawState, &callbacks, &execute, stats ) != 0 &&
			!execute.drawFailed;
	}

	bool Renderer::FlushDirect( DirectDecodeContext *decode )
	{
		if( decode == nullptr || decode->host == nullptr ) return false;
		unsigned int const vertexCount = static_cast<unsigned int>(
			decode->host->direct.directVertices.size() );
		unsigned long long const primitive = decode->host->gsState.gsRegisters[ GS_NATIVE_GS_PRIM ];
		unsigned int const gsContext = static_cast<unsigned int>(
			( primitive >> 9 ) & 1u ); /* PRIM CTXT */
		unsigned long long const tex0 = decode->host->gsState.gsRegisters[ GS_NATIVE_GS_TEX0_1 + gsContext ];
		unsigned long long const tex1 = decode->host->gsState.gsRegisters[ GS_NATIVE_GS_TEX1_1 + gsContext ];
		unsigned long long const clamp = decode->host->gsState.gsRegisters[ GS_NATIVE_GS_CLAMP_1 + gsContext ];
		unsigned long long const alpha = decode->host->gsState.gsRegisters[ GS_NATIVE_GS_ALPHA_1 + gsContext ];
		unsigned long long const test = decode->host->gsState.gsRegisters[ GS_NATIVE_GS_TEST_1 + gsContext ];
		float u = 0.0F;
		float v = 0.0F;
		for( DirectVertex const &vertex : decode->host->direct.directVertices ){
			u += vertex.uv[ 0 ];
			v += vertex.uv[ 1 ];
		}
		if( vertexCount != 0u ){
			u /= static_cast<float>( vertexCount );
			v /= static_cast<float>( vertexCount );
		}
		if( decode->host->DrawDirectVertices( decode->executeDraw ) ){
			if( decode->traceFrameFeedback && vertexCount != 0u ){
				char label[ 64 ];
				std::snprintf( label, sizeof( label ),
					"frame-feedback-stage-%02u", ++decode->frameFeedbackDraw );
				decode->host->TraceColorSurface( label,
					decode->host->ColorFramebuffer(
						decode->host->targets.activeFramebuffer.color ) );
				decode->host->DumpColorSurface( label,
					decode->host->ColorFramebuffer(
						decode->host->targets.activeFramebuffer.color ) );
			}
			return true;
		}
		if( decode->failureReason == 0u ){
			decode->failureReason = decode->host->direct.directDrawFailureReason;
			decode->failureVertexCount = vertexCount;
			decode->failurePrimitive = primitive;
			decode->failureTex0 = tex0;
			decode->failureTex1 = tex1;
			decode->failureClamp = clamp;
			decode->failureAlpha = alpha;
			decode->failureTest = test;
			decode->failureU = u;
			decode->failureV = v;
		}
		return false;
	}

	bool Renderer::IsVertexRegister( unsigned int descriptor )
	{
		return descriptor == 4u || descriptor == 5u ||
			descriptor == 12u || descriptor == 13u;
	}

	void Renderer::DirectGifBegin( void *user, GS_NATIVE_GIF_TAG const *tag )
	{
		auto *decode = static_cast<DirectDecodeContext *>( user );
		if( decode == nullptr || tag == nullptr ) return;
		if( !FlushDirect( decode ) ){
			decode->drawFailed = true;
		}
		if( tag->pre != 0 ) decode->host->gsState.gsRegisters[ GS_NATIVE_GS_PRIM ] = tag->prim;
	}

	void Renderer::StoreDirectRegister( DirectDecodeContext *decode,
		unsigned int target, unsigned long long value, bool packedAdc )
	{
		if( decode == nullptr ) return;

		if( target == 0x7fu ) return;
		if( target == 0u && !FlushDirect( decode ) ){
			decode->drawFailed = true;
		}
		if( IsVertexRegister( target ) ){
			decode->sawVertices = true;

			bool const suppressKick = target == 12u || target == 13u || packedAdc;
			decode->host->direct.directVertices.push_back(
				decode->host->MakeDirectVertex( value, suppressKick ) );
		}else if( target != 1u && target != 2u && target != 3u &&
			target != 10u &&
			!decode->host->direct.directVertices.empty() &&
			!FlushDirect( decode ) ){
			decode->drawFailed = true;
		}
		if( target < decode->host->gsState.gsRegisters.size() ){
			decode->host->gsState.gsRegisters[ target ] = value;
		}

		if( target >= GS_NATIVE_GS_FRAME_1 && target <= GS_NATIVE_GS_ZBUF_2 ){
			unsigned int const gsContext =
				( target == GS_NATIVE_GS_FRAME_2 ||
					target == GS_NATIVE_GS_ZBUF_2 ) ? 1u : 0u;
			GS_NATIVE_FRAMEBUFFER_TARGET framebuffer{};
			if( GS_NativeFramebufferTargetFromGs(
				decode->host->gsState.gsRegisters[ GS_NATIVE_GS_FRAME_1 + gsContext ],
				decode->host->gsState.gsRegisters[ GS_NATIVE_GS_ZBUF_1 + gsContext ], &framebuffer ) ){
				if( !decode->host->BindFramebufferTarget( framebuffer ) ){
					decode->drawFailed = true;
				}
			}
		}
	}

	void Renderer::DirectPackedRegister( void *user, unsigned int descriptor,
		unsigned long long const value[ 2 ] )
	{
		auto *decode = static_cast<DirectDecodeContext *>( user );
		if( decode == nullptr || value == nullptr ) return;
		unsigned int target = descriptor;
		unsigned long long normalized = value[ 0 ];
		bool packedAdc = false;
		auto const lane = [&]( unsigned int index ){
			return static_cast<unsigned int>( value[ index >> 1u ] >>
				( ( index & 1u ) * 32u ) );
		};
		switch( descriptor ){
		case 1u:
			normalized =
				static_cast<unsigned long long>( lane( 0u ) & 0xffu ) |
				( static_cast<unsigned long long>( lane( 1u ) & 0xffu ) << 8u ) |
				( static_cast<unsigned long long>( lane( 2u ) & 0xffu ) << 16u ) |
				( static_cast<unsigned long long>( lane( 3u ) & 0xffu ) << 24u ) |
				( decode->host->gsState.gsRegisters[ GS_NATIVE_GS_RGBAQ ] & 0xffffffff00000000ULL );
			break;
		case 3u:
			normalized =
				static_cast<unsigned long long>( lane( 0u ) & 0x3fffu ) |
				( static_cast<unsigned long long>( lane( 1u ) & 0x3fffu ) << 16u );
			break;
		case 4u:
		case 5u:
		case 12u:
		case 13u:
			normalized =
				static_cast<unsigned long long>( lane( 0u ) & 0xffffu ) |
				( static_cast<unsigned long long>( lane( 1u ) & 0xffffu ) << 16u ) |
				( static_cast<unsigned long long>( lane( 2u ) & 0xffffffu ) << 32u );
			if( descriptor == 4u || descriptor == 12u ){
				normalized |= static_cast<unsigned long long>(
					( lane( 3u ) >> 4u ) & 0xffu ) << 56u;
			}
			packedAdc = ( lane( 3u ) & 0x8000u ) != 0u;
			break;
		case 10u:
			normalized = static_cast<unsigned long long>( lane( 3u ) & 0xffu ) << 56u;
			break;
		case 14u:
			target = static_cast<unsigned int>( value[ 1 ] & 0x7fu );
			break;
		default:
			break;
		}
		StoreDirectRegister( decode, target, normalized, packedAdc );
	}

	void Renderer::DirectRegisterList( void *user, unsigned int descriptor,
		unsigned long long value )
	{
		auto *decode = static_cast<DirectDecodeContext *>( user );
		if( decode == nullptr ) return;
		StoreDirectRegister( decode, descriptor, value );
	}

	void Renderer::DirectDynamicTexture( void *user, void const *data,
		unsigned int qwords )
	{
		auto *decode = static_cast<DirectDecodeContext *>( user );
		if( decode == nullptr || !decode->executeDraw ) return;
		if( !FlushDirect( decode ) ||
			!decode->host->ApplyDynamicTexture( data, qwords ) ){
			decode->drawFailed = true;
		}
	}

	void Renderer::DirectImage( void *user, void const *data,
		unsigned int qwords )
	{
		auto *decode = static_cast<DirectDecodeContext *>( user );
		if( decode == nullptr || !decode->executeDraw ) return;
		GS_NATIVE_GS_TRANSFER transfer{};
		if( !FlushDirect( decode ) ||
			!GS_NativeDecodeGsTransfer( decode->host->gsState.gsRegisters[ GS_NATIVE_GS_BITBLTBUF ],
				decode->host->gsState.gsRegisters[ GS_NATIVE_GS_TRXPOS ],
				decode->host->gsState.gsRegisters[ GS_NATIVE_GS_TRXREG ],
				decode->host->gsState.gsRegisters[ GS_NATIVE_GS_TRXDIR ], &transfer ) ||
			!decode->host->StoreGsImage( transfer, data, qwords ) ){
			decode->drawFailed = true;
		}
	}

	bool Renderer::DecodeDirectPacket(
		GS_NATIVE_RENDER_DMAPACK const *packet,
		GS_NATIVE_DIRECT_STATS *stats, bool executeDraw, bool *sawVertices,
		bool *drawComplete )
	{
		auto const *task = reinterpret_cast<GS_NATIVE_DMA_TASK_COMMAND const *>(
			packet != nullptr ? packet->dmapack : nullptr );
		if( task == nullptr || task->dma_ptr == nullptr || task->dma_size < 0 ){
			return false;
		}
		direct.directVertices.clear();
		direct.screenFilterModeExecuted = 0u;
		char const *feedbackFrameText = GS_Environment( "GS_DUMP_FRAME" );
		bool const traceFrameFeedback = executeDraw &&
			task->producer_id == GS_NATIVE_DMA_PRODUCER_DMAPACK_LAST &&
			task->dma_size == 6240 && GS_Environment(
				"GS_DUMP_FRAME_FEEDBACK_STAGES" ) != nullptr &&
			feedbackFrameText != nullptr && ACT_FrameCount ==
				static_cast<unsigned int>( std::strtoul(
					feedbackFrameText, nullptr, 0 ) );
		DirectDecodeContext decode{ this, false, false, executeDraw,
			0, 0, 0, 0, 0, 0, 0, 0, 0.0F, 0.0F,
			traceFrameFeedback, 0u };
		GS_NATIVE_DIRECT_CALLBACKS const callbacks = {
			DirectGifBegin, DirectPackedRegister, DirectRegisterList, DirectImage,
			DirectDynamicTexture
		};
		int const result = GS_NativeDecodeDirectDma( task->dma_ptr,
			task->dma_size, &callbacks, &decode, stats );
		if( !FlushDirect( &decode ) ) decode.drawFailed = true;
		char const *screenFilterDumpFrame = GS_Environment(
			"GS_DUMP_FRAME" );
		bool const dumpScreenFilter = GS_Environment(
			"GS_DUMP_SCREEN_FILTER" ) != nullptr &&
			( screenFilterDumpFrame == nullptr || ACT_FrameCount ==
				static_cast<unsigned int>( std::strtoul( screenFilterDumpFrame,
					nullptr, 0 ) ) );
		if( dumpScreenFilter ){
			GS_NATIVE_FRAMEBUFFER_SURFACE surface = GS_NATIVE_FRAMEBUFFER_NONE;
			char const *label = nullptr;
			switch( direct.screenFilterModeExecuted ){
			case 1u: surface = GS_NATIVE_FRAMEBUFFER_FILTER_0;
				label = "screen-filter-after-depth"; break;
			case 2u: surface = GS_NATIVE_FRAMEBUFFER_FILTER_1;
				label = "screen-filter-after-scene"; break;
			case 3u: surface = targets.currentMainFramebuffer == 0u ?
				GS_NATIVE_FRAMEBUFFER_MAIN_0 : GS_NATIVE_FRAMEBUFFER_MAIN_1;
				label = "screen-filter-after-final"; break;
			default: break;
			}
			if( label != nullptr ) DumpColorSurface( label,
				ColorFramebuffer( surface ) );
		}
		if( executeDraw && decode.drawFailed &&
			GS_Environment( "GS_TRACE_DMA" ) != nullptr ){
			static unsigned int rejectionTraceCount = 0;
			if( rejectionTraceCount < 64u ){
				rejectionTraceCount++;
				unsigned int const textureHandle =
					GS_NativeTextureFindByTex0Uv( decode.failureTex0,
						decode.failureU, decode.failureV );
				GS_NATIVE_TEXTURE_INFO textureInfo{};
				int const textureValid = textureHandle != 0u &&
					GS_NativeTextureCopyInfo( textureHandle, &textureInfo );
				AutoImageResource *dynamicImage = FindGsImage(
					decode.failureTex0, decode.failureU, decode.failureV );
				GS_NATIVE_GS_BLEND blend{};
				GS_NATIVE_GS_TEST test{};
				std::fprintf( stderr,
					"[direct-reject] producer=%d reason=%u verts=%u "
					"prim=%016llx tex0=%016llx tex1=%016llx clamp=%016llx "
					"alpha=%016llx test=%016llx uv=%.3f/%.3f handle=%u "
					"texvalid=%d dynamic=%d sampler=%d blend=%d testok=%d\n",
					task->producer_id, decode.failureReason,
					decode.failureVertexCount, decode.failurePrimitive,
					decode.failureTex0, decode.failureTex1,
					decode.failureClamp, decode.failureAlpha,
					decode.failureTest, decode.failureU, decode.failureV,
					textureHandle, textureValid, dynamicImage != nullptr ? 1 : 0,
					DirectSamplerIndex( decode.failureClamp, decode.failureTex1 ),
					( decode.failurePrimitive & 0x40u ) == 0u ||
						GS_NativeDecodeGsBlend( decode.failureAlpha, &blend ),
					GS_NativeDecodeGsTest( decode.failureTest, &test ) );
			}
		}
		if( sawVertices != nullptr ) *sawVertices = decode.sawVertices;
		if( drawComplete != nullptr ) *drawComplete = !decode.drawFailed;
		return result != 0;
	}
}
