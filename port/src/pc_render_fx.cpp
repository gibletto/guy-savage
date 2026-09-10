/* Post effects: the mono pass and the palette it samples. */

#include "pc_renderer_internal.hpp"

namespace gs::render
{
	bool Renderer::InitializeMonoPipeline()
	{

		ID3DBlob *pixelCode = nullptr;
		if( !gs::render::CompileShader( gs::render::ShaderProgram::Mono,
			"PSMono", "ps_4_0", &pixelCode ) ) return false;
		HRESULT result = S_OK;
		result = dev.device->CreatePixelShader( pixelCode->GetBufferPointer(),
			pixelCode->GetBufferSize(), nullptr, &postFx.monoPixelShader );
		pixelCode->Release();

		D3D11_BUFFER_DESC buffer{};
		buffer.ByteWidth = sizeof( MonoShaderConstants );
		buffer.Usage = D3D11_USAGE_DEFAULT;
		buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateBuffer( &buffer, nullptr, &postFx.monoConstants );
		}

		D3D11_TEXTURE2D_DESC texture{};
		texture.Width = 256;
		texture.Height = 1;
		texture.MipLevels = 1;
		texture.ArraySize = 1;
		texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		texture.SampleDesc.Count = 1;
		texture.Usage = D3D11_USAGE_DEFAULT;
		texture.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateTexture2D( &texture, nullptr,
				&postFx.monoPaletteTexture );
		}
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateShaderResourceView( postFx.monoPaletteTexture,
				nullptr, &postFx.monoPaletteView );
		}

		D3D11_SAMPLER_DESC sampler{};
		sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
		sampler.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
		sampler.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
		sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
		sampler.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
		sampler.MaxLOD = D3D11_FLOAT32_MAX;
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateSamplerState( &sampler,
				&postFx.monoSourceSampler );
		}

		sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateSamplerState( &sampler,
				&postFx.monoPaletteSampler );
		}
		return SUCCEEDED( result );
	}

	bool Renderer::PostFxMono( GS_NATIVE_POSTFX_MONO const *packet )
	{
		counters.monoCommandCount++;
		if( packet == nullptr || packet->mono_type != GS_NATIVE_MONO_SCENE ||
			postFx.monoPixelShader == nullptr || postFx.monoPaletteTexture == nullptr ){
			counters.monoRejectedCount++;
			return false;
		}
		GS_NATIVE_FRAMEBUFFER_TARGET const originalMapping = targets.activeFramebuffer;
		GS_NATIVE_FRAMEBUFFER_TARGET destinationMapping{};
		if( !GS_NativeFramebufferTargetFromRenderBuffer( 0,
			targets.currentMainFramebuffer, &destinationMapping ) ){
			counters.monoRejectedCount++;
			return false;
		}
		FramebufferResource *destination = ColorFramebuffer(
			destinationMapping.color );
		FramebufferResource *source = ColorFramebuffer(
			GS_NATIVE_FRAMEBUFFER_TEMP_COLOR );
		if( destination == nullptr || source == nullptr ||
			destination == source || destination->texture == nullptr ||
			source->texture == nullptr ||
			destination->physicalWidth != source->physicalWidth ||
			destination->physicalHeight != source->physicalHeight ){
			counters.monoRejectedCount++;
			return false;
		}
		unsigned int const traceSurfaceInterval = static_cast<unsigned int>(
			std::strtoul( GS_Environment( "GS_TRACE_SURFACE_INTERVAL" ) != nullptr ?
				GS_Environment( "GS_TRACE_SURFACE_INTERVAL" ) : "60", nullptr, 0 ) );
		bool const traceSurface =
			GS_Environment( "GS_TRACE_SURFACE" ) != nullptr &&
			traceSurfaceInterval != 0u &&
			( ACT_FrameCount % traceSurfaceInterval ) == 0 &&
			ACT_FrameCount != counters.monoSurfaceTraceFrame;
		char const *dumpFrameText = GS_Environment( "GS_DUMP_FRAME" );
		bool const dumpSurface = dumpFrameText != nullptr &&
			!counters.monoSurfaceDumped &&
			ACT_FrameCount >= static_cast<unsigned int>(
				std::strtoul( dumpFrameText, nullptr, 0 ) );
		if( traceSurface ) TraceColorSurface( "pre-mono", destination );
		if( dumpSurface ) DumpColorSurface( "pre-mono", destination );

		ID3D11ShaderResourceView *emptyViews[ 2 ] = {};
		dev.context->PSSetShaderResources( 0, 2, emptyViews );
		dev.context->OMSetRenderTargets( 0, nullptr, nullptr );
		dev.context->CopyResource( source->texture, destination->texture );
		if( !BindFramebufferTarget( destinationMapping ) ){
			counters.monoRejectedCount++;
			return false;
		}

		std::array<unsigned char, 256 * 4> palette{};
		for( unsigned int index = 0; index < 256; index++ ){
			unsigned int const color = packet->palette[ index ];
			palette[ index * 4u + 0u ] = static_cast<unsigned char>( color );
			palette[ index * 4u + 1u ] = static_cast<unsigned char>( color >> 8 );
			palette[ index * 4u + 2u ] = static_cast<unsigned char>( color >> 16 );
			palette[ index * 4u + 3u ] = static_cast<unsigned char>( color >> 24 );
		}
		dev.context->UpdateSubresource( postFx.monoPaletteTexture, 0, nullptr,
			palette.data(), 256u * 4u, 0 );

		DirectVertex const vertices[ 6 ] = {
			{ { -1.0F,  1.0F, 0.0F, 1.0F }, { 0.0F, 0.0F }, { 1, 1, 1, 1 } },
			{ {  1.0F,  1.0F, 0.0F, 1.0F }, { 1.0F, 0.0F }, { 1, 1, 1, 1 } },
			{ {  1.0F, -1.0F, 0.0F, 1.0F }, { 1.0F, 1.0F }, { 1, 1, 1, 1 } },
			{ { -1.0F,  1.0F, 0.0F, 1.0F }, { 0.0F, 0.0F }, { 1, 1, 1, 1 } },
			{ {  1.0F, -1.0F, 0.0F, 1.0F }, { 1.0F, 1.0F }, { 1, 1, 1, 1 } },
			{ { -1.0F, -1.0F, 0.0F, 1.0F }, { 0.0F, 1.0F }, { 1, 1, 1, 1 } }
		};
		unsigned int baseVertex = 0;
		if( !UploadDirectVertices( vertices,
			static_cast<unsigned int>( std::size( vertices ) ), &baseVertex ) ){
			counters.monoRejectedCount++;
			return false;
		}

		DirectShaderConstants const vertexConstants = {
			.logicalSize = { targets.logicalWidth, targets.logicalHeight },
			.positionMode = 1u
		};
		MonoShaderConstants mono{};
		std::memcpy( mono.colorWeighting, packet->color_weighting,
			sizeof( mono.colorWeighting ) );
		SetDirectConstants( vertexConstants );
		dev.context->UpdateSubresource( postFx.monoConstants, 0, nullptr, &mono, 0, 0 );

		UINT const stride = sizeof( DirectVertex );
		UINT const offset = 0;
		dev.context->IASetInputLayout( direct.directInputLayout );
		dev.context->IASetVertexBuffers( 0, 1, &direct.directVertexBuffer, &stride,
			&offset );
		dev.context->IASetPrimitiveTopology(
			D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
		dev.context->VSSetShader( direct.directVertexShader, nullptr, 0 );
		dev.context->VSSetConstantBuffers( 0, 1, &gsState.directConstants );
		dev.context->PSSetShader( postFx.monoPixelShader, nullptr, 0 );
		dev.context->PSSetConstantBuffers( 1, 1, &postFx.monoConstants );
		ID3D11ShaderResourceView *views[ 2 ] = {
			source->shaderView, postFx.monoPaletteView
		};
		ID3D11SamplerState *samplers[ 2 ] = {
			postFx.monoSourceSampler, postFx.monoPaletteSampler
		};
		dev.context->PSSetShaderResources( 0, 2, views );
		dev.context->PSSetSamplers( 0, 2, samplers );
		BindDirectBlend( nullptr, 0.0F );
		dev.context->OMSetDepthStencilState( GsAlwaysDepthState(), 0 );
		dev.context->RSSetState( gsState.directRasterizer );
		dev.context->Draw( 6, baseVertex );
		dev.context->PSSetShaderResources( 0, 2, emptyViews );
		if( traceSurface ){
			TraceColorSurface( "post-mono", destination );
			counters.monoSurfaceTraceFrame = ACT_FrameCount;
		}
		if( dumpSurface ){
			DumpColorSurface( "post-mono", destination );
			counters.monoSurfaceDumped = true;
		}

		return BindFramebufferTarget( originalMapping );
	}
}
