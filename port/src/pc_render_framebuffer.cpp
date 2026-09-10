/* The render-target set: the eight GS colour surfaces, the two depth surfaces,
   physical scaling, target binding, viewport and clear. */

#include "pc_renderer_internal.hpp"

namespace gs::render
{
	unsigned int Renderer::ScaleFramebufferDimension( unsigned int output,
		unsigned int logical, unsigned int logicalBase )
	{
		return std::max( 1u, static_cast<unsigned int>(
			( static_cast<unsigned long long>( output ) * logical +
				logicalBase - 1u ) / logicalBase ) );
	}

	void Renderer::ReleaseFramebufferResources()
	{
		for( FramebufferResource &resource : targets.framebuffers ){
			if( resource.shaderView != nullptr ) resource.shaderView->Release();
			if( resource.renderView != nullptr ) resource.renderView->Release();
			if( resource.texture != nullptr ) resource.texture->Release();
			resource = {};
		}
		if( targets.tempDepthShaderView != nullptr ) targets.tempDepthShaderView->Release();
		if( targets.tempDepthView != nullptr ) targets.tempDepthView->Release();
		if( targets.tempDepthTexture != nullptr ) targets.tempDepthTexture->Release();
		targets.tempDepthShaderView = nullptr;
		targets.tempDepthView = nullptr;
		targets.tempDepthTexture = nullptr;
	}

	bool Renderer::CreateColorFramebuffer(
		GS_NATIVE_FRAMEBUFFER_SURFACE surface, unsigned int width,
		unsigned int height )
	{
		if( surface <= GS_NATIVE_FRAMEBUFFER_NONE ||
			surface >= GS_NATIVE_FRAMEBUFFER_SURFACE_COUNT ) return false;
		FramebufferResource &resource = targets.framebuffers[ surface ];
		resource.logicalWidth = width;
		resource.logicalHeight = height;
		resource.physicalWidth = ScaleFramebufferDimension(
			dev.backWidth, width, 512 );
		resource.physicalHeight = ScaleFramebufferDimension(
			dev.backHeight, height, 448 );
		/* Diagnostic: GS_FILTER_NATIVE_RES keeps the screen filter's two
		   bloom surfaces at 256x224 instead of scaling with the window. */
		if( GS_Environment( "GS_FILTER_NATIVE_RES" ) != nullptr &&
			( surface == GS_NATIVE_FRAMEBUFFER_FILTER_0 ||
			  surface == GS_NATIVE_FRAMEBUFFER_FILTER_1 ) ){
			resource.physicalWidth = width;
			resource.physicalHeight = height;
		}
		D3D11_TEXTURE2D_DESC description{};
		description.Width = resource.physicalWidth;
		description.Height = resource.physicalHeight;
		description.MipLevels = 1;
		description.ArraySize = 1;
		description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		description.SampleDesc.Count = 1;
		description.Usage = D3D11_USAGE_DEFAULT;
		description.BindFlags = D3D11_BIND_RENDER_TARGET |
			D3D11_BIND_SHADER_RESOURCE;
		HRESULT result = dev.device->CreateTexture2D( &description, nullptr,
			&resource.texture );
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateRenderTargetView( resource.texture, nullptr,
				&resource.renderView );
		}
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateShaderResourceView( resource.texture, nullptr,
				&resource.shaderView );
		}
		return SUCCEEDED( result );
	}

	bool Renderer::CreateDepthFramebuffer( ID3D11Texture2D **texture,
		ID3D11DepthStencilView **depth, ID3D11ShaderResourceView **shader )
	{
		D3D11_TEXTURE2D_DESC description{};
		description.Width = dev.backWidth;
		description.Height = dev.backHeight;
		description.MipLevels = 1;
		description.ArraySize = 1;
		description.Format = DXGI_FORMAT_R24G8_TYPELESS;
		description.SampleDesc.Count = 1;
		description.Usage = D3D11_USAGE_DEFAULT;
		description.BindFlags = D3D11_BIND_DEPTH_STENCIL |
			D3D11_BIND_SHADER_RESOURCE;
		HRESULT result = dev.device->CreateTexture2D( &description, nullptr,
			texture );
		D3D11_DEPTH_STENCIL_VIEW_DESC depthDescription{};
		depthDescription.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
		depthDescription.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateDepthStencilView( *texture,
				&depthDescription, depth );
		}
		D3D11_SHADER_RESOURCE_VIEW_DESC shaderDescription{};
		shaderDescription.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
		shaderDescription.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
		shaderDescription.Texture2D.MipLevels = 1;
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateShaderResourceView( *texture,
				&shaderDescription, shader );
		}
		return SUCCEEDED( result );
	}

	bool Renderer::CreateFramebufferResources()
	{
		bool okay =
			CreateColorFramebuffer( GS_NATIVE_FRAMEBUFFER_MAIN_0, 512, 448 ) &&
			CreateColorFramebuffer( GS_NATIVE_FRAMEBUFFER_MAIN_1, 512, 448 ) &&
			CreateColorFramebuffer( GS_NATIVE_FRAMEBUFFER_TEMP_COLOR, 512, 448 ) &&
			CreateColorFramebuffer( GS_NATIVE_FRAMEBUFFER_FRAME_FEEDBACK, 512, 448 ) &&
			CreateColorFramebuffer( GS_NATIVE_FRAMEBUFFER_FILTER_0, 256, 224 ) &&
			CreateColorFramebuffer( GS_NATIVE_FRAMEBUFFER_FILTER_1, 256, 224 ) &&
			CreateColorFramebuffer( GS_NATIVE_FRAMEBUFFER_SPRITE_WORK, 256, 256 ) &&
			CreateColorFramebuffer( GS_NATIVE_FRAMEBUFFER_CONVERSION, 256, 256 ) &&
			CreateDepthFramebuffer( &targets.tempDepthTexture, &targets.tempDepthView,
				&targets.tempDepthShaderView );
		if( !okay ) return false;
		float const black[ 4 ] = {};
		for( FramebufferResource const &resource : targets.framebuffers ){
			if( resource.renderView != nullptr ){
				dev.context->ClearRenderTargetView( resource.renderView, black );
			}
		}
		dev.context->ClearDepthStencilView( targets.tempDepthView,
			D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 0.0F, 0 );
		return true;
	}

	FramebufferResource *Renderer::ColorFramebuffer(
		GS_NATIVE_FRAMEBUFFER_SURFACE surface )
	{
		if( surface <= GS_NATIVE_FRAMEBUFFER_NONE ||
			surface >= GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH ) return nullptr;
		FramebufferResource &resource = targets.framebuffers[ surface ];
		return resource.renderView != nullptr ? &resource : nullptr;
	}

	ID3D11ShaderResourceView *Renderer::FramebufferShaderView(
		GS_NATIVE_FRAMEBUFFER_SURFACE surface )
	{
		if( surface == GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH ){
			return targets.depthShaderView;
		}
		if( surface == GS_NATIVE_FRAMEBUFFER_TEMP_DEPTH ){
			return targets.tempDepthShaderView;
		}
		FramebufferResource *resource = ColorFramebuffer( surface );
		return resource != nullptr ? resource->shaderView : nullptr;
	}

	bool Renderer::ResolveFramebufferSample( unsigned long long tex0,
		int frameTexturePage, FramebufferSampleResource *resolved )
	{
		if( resolved == nullptr ) return false;
		*resolved = {};
		int mapped = frameTexturePage >= 0 ?
			GS_NativeFramebufferSampleFromFrameTexture( frameTexturePage,
				targets.currentMainFramebuffer, &resolved->mapping ) :
			GS_NativeFramebufferSampleFromTex0( tex0, &resolved->mapping );
		if( !mapped ){
			counters.framebufferSampleRejectCount++;
			return false;
		}
		resolved->view = FramebufferShaderView( resolved->mapping.surface );
		bool const valid = resolved->view != nullptr &&
			resolved->mapping.logical_width != 0 &&
			resolved->mapping.logical_height != 0;
		auto const surfaceIndex = static_cast<std::size_t>( resolved->mapping.surface );
		if( valid && surfaceIndex < counters.framebufferSampleCount.size() ){
			counters.framebufferSampleCount[ surfaceIndex ]++;
		}else if( !valid ){
			counters.framebufferSampleRejectCount++;
		}
		return valid;
	}

	bool Renderer::BindFramebufferTarget(
		GS_NATIVE_FRAMEBUFFER_TARGET const &target )
	{
		FramebufferResource *color = ColorFramebuffer( target.color );
		if( color == nullptr ) return false;
		ID3D11ShaderResourceView *empty[ 2 ] = {};
		dev.context->PSSetShaderResources( 0, 2, empty );
		ID3D11DepthStencilView *depth = nullptr;
		if( target.logical_width == 512 && target.logical_height == 448 ){
			if( target.depth == GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH ){
				depth = targets.depthView;
			}else if( target.depth == GS_NATIVE_FRAMEBUFFER_TEMP_DEPTH ){
				depth = targets.tempDepthView;
			}
		}
		dev.context->OMSetRenderTargets( 1, &color->renderView, depth );
		targets.activeFramebuffer = target;
		auto const colorIndex = static_cast<std::size_t>( target.color );
		if( colorIndex < counters.framebufferBindCount.size() ){
			counters.framebufferBindCount[ colorIndex ]++;
		}
		targets.logicalWidth = static_cast<float>( target.logical_width );
		targets.logicalHeight = static_cast<float>( target.logical_height );
		D3D11_VIEWPORT viewport{};
		viewport.Width = static_cast<float>( color->physicalWidth );
		viewport.Height = static_cast<float>( color->physicalHeight );
		viewport.MinDepth = 0.0F;
		viewport.MaxDepth = 1.0F;
		dev.context->RSSetViewports( 1, &viewport );
		return true;
	}

	void Renderer::SetViewport( GS_NATIVE_SET_VIEWPORT const *packet )
	{
		FramebufferResource *surface = ColorFramebuffer(
			targets.activeFramebuffer.color );
		if( packet == nullptr || surface == nullptr ) return;
		float const horizontalScale = static_cast<float>(
			surface->physicalWidth ) / std::max( 1u,
				targets.activeFramebuffer.logical_width );
		float const verticalScale = static_cast<float>(
			surface->physicalHeight ) / std::max( 1u,
				targets.activeFramebuffer.logical_height );
		D3D11_VIEWPORT viewport{};
		viewport.TopLeftX = static_cast<float>( packet->x ) * horizontalScale;
		viewport.TopLeftY = static_cast<float>( packet->y ) * verticalScale;
		viewport.Width = std::max( 1.0F,
			static_cast<float>( packet->width ) * horizontalScale );
		viewport.Height = std::max( 1.0F,
			static_cast<float>( packet->height ) * verticalScale );
		viewport.MinDepth = 0.0F;
		viewport.MaxDepth = 1.0F;
		dev.context->RSSetViewports( 1, &viewport );
		targets.logicalWidth = static_cast<float>( std::max( 1, packet->width ) );
		targets.logicalHeight = static_cast<float>( std::max( 1, packet->height ) );
	}

	void Renderer::ClearViewport( GS_NATIVE_CLEAR_VIEWPORT const *packet )
	{
		if( packet == nullptr ) return;

		bool const depthOnly =
			packet->clear_flags == GS_NATIVE_VIEWPORT_CLEAR_FRAME;
		bool const colorAndDepth = packet->clear_flags != 0 && !depthOnly;
		FramebufferResource *surface = ColorFramebuffer(
			targets.activeFramebuffer.color );
		if( colorAndDepth && surface != nullptr ){
			float const color[ 4 ] = {
				static_cast<float>( packet->clear_color & 0xffu ) / 255.0F,
				static_cast<float>( ( packet->clear_color >> 8 ) & 0xffu ) / 255.0F,
				static_cast<float>( ( packet->clear_color >> 16 ) & 0xffu ) / 255.0F,
				static_cast<float>( ( packet->clear_color >> 24 ) & 0xffu ) / 255.0F
			};
			dev.context->ClearRenderTargetView( surface->renderView, color );
		}
		ID3D11DepthStencilView *activeDepth = nullptr;
		if( targets.activeFramebuffer.logical_width == 512u &&
			targets.activeFramebuffer.logical_height == 448u ){
			if( targets.activeFramebuffer.depth == GS_NATIVE_FRAMEBUFFER_TEMP_DEPTH ){
				activeDepth = targets.tempDepthView;
			}else if( targets.activeFramebuffer.depth ==
				GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH ){
				activeDepth = targets.depthView;
			}
		}
		if( ( depthOnly || colorAndDepth ) && activeDepth != nullptr ){
			dev.context->ClearDepthStencilView( activeDepth,
				D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 0.0F, 0 );
		}
	}

	void Renderer::SetAutoViewport( int x, int y, int width, int height )
	{
		FramebufferResource *surface = ColorFramebuffer(
			targets.activeFramebuffer.color );
		if( surface == nullptr ) return;
		D3D11_VIEWPORT viewport{};
		viewport.TopLeftX = static_cast<float>( x ) * surface->physicalWidth /
			std::max( 1u, targets.activeFramebuffer.logical_width );
		viewport.TopLeftY = static_cast<float>( y ) * surface->physicalHeight /
			std::max( 1u, targets.activeFramebuffer.logical_height );
		viewport.Width = std::max( 1.0F,
			static_cast<float>( width ) * surface->physicalWidth /
				std::max( 1u, targets.activeFramebuffer.logical_width ) );
		viewport.Height = std::max( 1.0F,
			static_cast<float>( height ) * surface->physicalHeight /
				std::max( 1u, targets.activeFramebuffer.logical_height ) );
		viewport.MinDepth = 0.0F;
		viewport.MaxDepth = 1.0F;
		dev.context->RSSetViewports( 1, &viewport );
	}
}
