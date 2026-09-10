/* GS register state translated into D3D11 state: the depth-stencil table, the
   blend-state and sampler caches, and the constant buffer they share.  No
   geometry. */

#include "pc_renderer_internal.hpp"

namespace gs::render
{
	void Renderer::SetDirectConstants( DirectShaderConstants const &constants )
	{
		if( gsState.cachedDirectConstantsValid &&
			std::memcmp( &gsState.cachedDirectConstants, &constants,
				sizeof( constants ) ) == 0 ) return;
		dev.context->UpdateSubresource( gsState.directConstants, 0, nullptr,
			&constants, 0, 0 );
		gsState.cachedDirectConstants = constants;
		gsState.cachedDirectConstantsValid = true;
	}

	void Renderer::BindDirectBlend( ID3D11BlendState *state, float fixedFactor )
	{
		if( gsState.cachedBlendStateValid && gsState.cachedBlendState == state &&
			gsState.cachedBlendFactor == fixedFactor ) return;
		float const factor[ 4 ] = {
			fixedFactor, fixedFactor, fixedFactor, fixedFactor
		};
		dev.context->OMSetBlendState( state, factor, 0xffffffffu );
		gsState.cachedBlendState = state;
		gsState.cachedBlendFactor = fixedFactor;
		gsState.cachedBlendStateValid = true;
	}

	ID3D11DepthStencilState *Renderer::GsDepthState(
		GS_NATIVE_GS_TEST const &test, bool writeDepth ) const
	{
		unsigned int const function = GS_NativeGsDepthFunction( &test );
		return gsState.gsDepthStates[ function ][ writeDepth ? 1u : 0u ];
	}

	ID3D11DepthStencilState *Renderer::GsAlwaysDepthState( bool writeDepth ) const
	{
		return gsState.gsDepthStates[ GS_NATIVE_DEPTH_TEST_ALWAYS ][
			writeDepth ? 1u : 0u ];
	}

	void Renderer::FrameInit( GS_NATIVE_FRAME_INIT_PACKET const *packet )
	{
		if( packet == nullptr ) return;
		gsState.frameTestValue = packet->test_value;
		gsState.frameTex1Value = packet->tex1_value;
		gsState.frameFogColor = packet->fog_color;

		gsState.gsRegisters[ GS_NATIVE_PRIM_GS_TEST_1 ] = gsState.frameTestValue;
		gsState.gsRegisters[ GS_NATIVE_PRIM_GS_TEX1_1 ] = gsState.frameTex1Value;
		gsState.gsRegisters[ GS_NATIVE_GS_ZBUF_1 ] = packet->zbuf_value;
		dmapack.autoDrawState.test = packet->test_value;
	}

	void Renderer::ObjectInit( GS_NATIVE_OBJ_INIT_PACKET const *packet )
	{
		if( packet == nullptr ) return;
		std::memcpy( &gsState.objectState, packet, sizeof( gsState.objectState ) );
		gsState.objectStateValid = true;
	}

	D3D11_BLEND Renderer::DirectBlendFactor( unsigned char factor )
	{
		switch( factor ){
		case GS_NATIVE_BLEND_ZERO: return D3D11_BLEND_ZERO;
		case GS_NATIVE_BLEND_ONE: return D3D11_BLEND_ONE;
		/* Source alpha comes from the shader's second output (alpha/128,
		   clamped); the first output keeps the raw byte for the target. */
		case GS_NATIVE_BLEND_SRC_ALPHA: return D3D11_BLEND_SRC1_ALPHA;
		case GS_NATIVE_BLEND_INV_SRC_ALPHA:
			return D3D11_BLEND_INV_SRC1_ALPHA;
		case GS_NATIVE_BLEND_DST_ALPHA: return D3D11_BLEND_DEST_ALPHA;
		case GS_NATIVE_BLEND_INV_DST_ALPHA:
			return D3D11_BLEND_INV_DEST_ALPHA;
		case GS_NATIVE_BLEND_DST_COLOR: return D3D11_BLEND_DEST_COLOR;
		case GS_NATIVE_BLEND_FIXED_ALPHA: return D3D11_BLEND_BLEND_FACTOR;
		case GS_NATIVE_BLEND_INV_FIXED_ALPHA:
			return D3D11_BLEND_INV_BLEND_FACTOR;
		default: return D3D11_BLEND_ZERO;
		}
	}

	D3D11_BLEND_OP Renderer::DirectBlendOperation( unsigned char operation )
	{
		switch( operation ){
		case GS_NATIVE_BLEND_SUBTRACT: return D3D11_BLEND_OP_SUBTRACT;
		case GS_NATIVE_BLEND_REVERSE_SUBTRACT:
			return D3D11_BLEND_OP_REV_SUBTRACT;
		default: return D3D11_BLEND_OP_ADD;
		}
	}

	int Renderer::DirectSamplerIndex( unsigned long long clamp,
		unsigned long long tex1 )
	{
		unsigned int const wrapU = static_cast<unsigned int>( clamp & 3u );
		unsigned int const wrapV = static_cast<unsigned int>(
			( clamp >> 2 ) & 3u );
		unsigned int const magLinear = static_cast<unsigned int>(
			( tex1 >> 5 ) & 1u );
		unsigned int const minFilter = static_cast<unsigned int>(
			( tex1 >> 6 ) & 7u );
		if( minFilter > 5u ) return -1;
		unsigned int const minLinear = minFilter == 1u || minFilter >= 4u;
		unsigned int const mipLinear = minFilter == 3u || minFilter == 5u;
		unsigned int const addressU = wrapU == 0u || wrapU == 3u ? 0u : 1u;
		unsigned int const addressV = wrapV == 0u || wrapV == 3u ? 0u : 1u;
		return static_cast<int>( addressU | ( addressV << 2 ) |
			( minLinear << 4 ) | ( magLinear << 5 ) | ( mipLinear << 6 ) );
	}

	ID3D11SamplerState *Renderer::GetDirectSampler( int index )
	{
		if( index < 0 || static_cast<std::size_t>( index ) >=
			gsState.directSamplers.size() ) return nullptr;
		ID3D11SamplerState *&sampler = gsState.directSamplers[
			static_cast<std::size_t>( index ) ];
		if( sampler != nullptr ) return sampler;
		unsigned int const key = static_cast<unsigned int>( index );
		bool const minLinear = ( key & 0x10u ) != 0;
		bool const magLinear = ( key & 0x20u ) != 0;
		bool const mipLinear = ( key & 0x40u ) != 0;
		D3D11_SAMPLER_DESC description{};
		if( minLinear && magLinear ){
			description.Filter = mipLinear ? D3D11_FILTER_MIN_MAG_MIP_LINEAR :
				D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
		}else if( minLinear ){
			description.Filter = mipLinear ?
				D3D11_FILTER_MIN_LINEAR_MAG_POINT_MIP_LINEAR :
				D3D11_FILTER_MIN_LINEAR_MAG_MIP_POINT;
		}else if( magLinear ){
			description.Filter = mipLinear ?
				D3D11_FILTER_MIN_POINT_MAG_MIP_LINEAR :
				D3D11_FILTER_MIN_POINT_MAG_LINEAR_MIP_POINT;
		}else{
			description.Filter = mipLinear ?
				D3D11_FILTER_MIN_MAG_POINT_MIP_LINEAR :
				D3D11_FILTER_MIN_MAG_MIP_POINT;
		}
		description.AddressU = ( key & 3u ) == 0u ?
			D3D11_TEXTURE_ADDRESS_WRAP : D3D11_TEXTURE_ADDRESS_CLAMP;
		description.AddressV = ( ( key >> 2 ) & 3u ) == 0u ?
			D3D11_TEXTURE_ADDRESS_WRAP : D3D11_TEXTURE_ADDRESS_CLAMP;
		description.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
		description.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
		description.MaxLOD = D3D11_FLOAT32_MAX;
		if( FAILED( dev.device->CreateSamplerState( &description, &sampler ) ) ){
			return nullptr;
		}
		return sampler;
	}

	bool Renderer::SetDirectBlend( GS_NATIVE_GS_BLEND_PASS const &pass,
		unsigned long long alpha, unsigned int passIndex, float fixedFactor,
		bool writeColor, bool writeAlpha, bool premultiplySource )
	{
		if( pass.enabled == 0 && writeColor && writeAlpha ){
			BindDirectBlend( nullptr, 0.0F );
			return true;
		}
		unsigned int const abcd = static_cast<unsigned int>( alpha & 0xffu );
		unsigned int const fixVariant = ( ( alpha >> 32 ) & 0xffu ) != 0 ?
			2u : 0u;
		unsigned int const cacheIndex = abcd * 4u + fixVariant + passIndex +
			( writeAlpha ? 0u : 1024u ) + ( writeColor ? 0u : 2048u ) +
			( premultiplySource ? 4096u : 0u );
		ID3D11BlendState *&state = gsState.directBlendStates[ cacheIndex ];
		if( state == nullptr ){
			D3D11_BLEND_DESC description{};
			auto &target = description.RenderTarget[ 0 ];
			target.BlendEnable = pass.enabled != 0;
			if( pass.enabled != 0 ){
				target.SrcBlend = premultiplySource ? D3D11_BLEND_ONE :
					DirectBlendFactor( pass.color_source );
				target.DestBlend = DirectBlendFactor( pass.color_destination );
				target.BlendOp = DirectBlendOperation( pass.color_operation );
				target.SrcBlendAlpha = DirectBlendFactor( pass.alpha_source );
				target.DestBlendAlpha = DirectBlendFactor(
					pass.alpha_destination );
				target.BlendOpAlpha = DirectBlendOperation( pass.alpha_operation );
			}
			target.RenderTargetWriteMask = ( writeColor ?
				D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN |
				D3D11_COLOR_WRITE_ENABLE_BLUE : 0 ) |
				( writeAlpha ? D3D11_COLOR_WRITE_ENABLE_ALPHA : 0 );
			if( FAILED( dev.device->CreateBlendState( &description, &state ) ) ){
				return false;
			}
		}
		BindDirectBlend( state, fixedFactor );
		return true;
	}
}
