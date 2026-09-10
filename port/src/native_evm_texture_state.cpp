#include "native_evm_texture_state.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
	constexpr int TextureInfoMapMask = 0x000f0000;
	constexpr int TextureInfoEnvironmentMap = 0x00010000;
	constexpr int TextureInfoBumpMap = 0x00020000;
	constexpr int TextureInfoShadeMap = 0x00030000;
	constexpr unsigned int PackTexture0 = 0x0008u;
	constexpr unsigned int PackTexture1 = 0x0010u;
	constexpr unsigned int PackTexture2 = 0x0020u;
	constexpr unsigned int PackEnvironmentMap = 0x0200u;
	constexpr unsigned int PackShadeMap = 0x0400u;
	constexpr unsigned int PackBumpMap = 0x0800u;
	constexpr unsigned int AdditiveOverlayAlpha = 0x42u;
	constexpr unsigned int AlternateDrawMode = 2u;

}

void GS_NativeEvmTextureStateReset( GS_NATIVE_EVM_TEXTURE_STATE *state )
{
	if( state == nullptr ) return;
	std::memset( state, 0, sizeof( *state ) );
}

unsigned int GS_NativeEvmTextureStateApply(
	GS_NATIVE_EVM_TEXTURE_STATE *state, GS_NATIVE_EVM_RENDER const *packet )
{
	if( state == nullptr || packet == nullptr ) return 0;
	unsigned int const previous = state->valid_mask;
	for( unsigned int index = 0; index < 3u; index++ ){
		unsigned int const bit = 1u << index;
		if( ( packet->texture_mask & bit ) == 0u ) continue;
		std::memcpy( &state->texture[ index ], &packet->textures[ index ],
			sizeof( state->texture[ index ] ) );

		if( packet->texture_source_identity[ index ] != 0u ){
			state->valid_mask |= bit;
		}else{
			state->valid_mask &= ~bit;
		}
	}
	return previous;
}

unsigned int GS_NativeEvmActiveTextureMask( unsigned int effective_draw_flags )
{
	unsigned int mask = 0;
	if( ( effective_draw_flags & PackTexture0 ) != 0u ) mask |= 1u;
	if( ( effective_draw_flags & PackTexture1 ) != 0u ) mask |= 2u;
	if( ( effective_draw_flags & PackTexture2 ) != 0u ) mask |= 4u;
	return mask;
}

int GS_NativeEvmClassifyMultiTexture(
	GS_NATIVE_EVM_TEXTURE_STATE const *state, unsigned int active_mask,
	unsigned int effective_draw_flags )
{
	if( state == nullptr || ( active_mask & ~state->valid_mask ) != 0u ){
		return GS_NATIVE_EVM_MULTI_INVALID;
	}
	bool const hasTexture0 = ( active_mask & 1u ) != 0u;
	bool const hasTexture1 = ( active_mask & 2u ) != 0u;
	bool const hasTexture2 = ( active_mask & 4u ) != 0u;
	if( ( effective_draw_flags & PackShadeMap ) != 0u ){
		return hasTexture2 ? GS_NATIVE_EVM_MULTI_SMAP :
			GS_NATIVE_EVM_MULTI_INVALID;
	}
	if( ( effective_draw_flags & PackBumpMap ) != 0u ){
		return hasTexture0 && hasTexture1 ? GS_NATIVE_EVM_MULTI_BMAP :
			GS_NATIVE_EVM_MULTI_INVALID;
	}
	if( !hasTexture0 ) return GS_NATIVE_EVM_MULTI_INVALID;
	if( !hasTexture1 && !hasTexture2 ) return GS_NATIVE_EVM_MULTI_NORMAL;

	if( hasTexture2 && ( effective_draw_flags & PackEnvironmentMap ) != 0u &&
		( state->texture[ 2 ].flags & TextureInfoMapMask ) ==
			TextureInfoEnvironmentMap ){
		unsigned int const alpha = static_cast<unsigned int>(
			state->texture[ 0 ].state.blend.value & 0xffu );
		if( hasTexture1 ){
			return alpha == AdditiveOverlayAlpha ?
				GS_NATIVE_EVM_MULTI_EMAP3 : GS_NATIVE_EVM_MULTI_EMAP;
		}
		return alpha == AdditiveOverlayAlpha ?
			GS_NATIVE_EVM_MULTI_EMAP2 : GS_NATIVE_EVM_MULTI_EMAP4;
	}

	return GS_NATIVE_EVM_MULTI_NORMAL3;
}

unsigned int GS_NativeEvmPassMask( int multi_texture_type,
	unsigned int active_texture_mask )
{
	if( multi_texture_type < 0 ) return 0u;

	if( multi_texture_type == GS_NATIVE_EVM_MULTI_SMAP ){
		unsigned int passes = ( active_texture_mask & 1u ) != 0u ?
			static_cast<unsigned int>( GS_NATIVE_EVM_PASS_BASE ) : 0u;
		if( ( active_texture_mask & 4u ) != 0u ){
			passes |= GS_NATIVE_EVM_PASS_SHADE;
		}
		return passes;
	}
	unsigned int passes = ( active_texture_mask & 1u ) != 0u ?
		static_cast<unsigned int>( GS_NATIVE_EVM_PASS_BASE ) : 0u;

	if( ( multi_texture_type == GS_NATIVE_EVM_MULTI_NORMAL2 ||
		multi_texture_type == GS_NATIVE_EVM_MULTI_NORMAL3 ) &&
		active_texture_mask == 3u ){
		passes |= GS_NATIVE_EVM_PASS_TEX1;
	}
	return passes;
}

unsigned int GS_NativeEvmBuildPassSequence( int multi_texture_type,
	unsigned int active_texture_mask, unsigned int draw_mode,
	unsigned int output_passes[ 3 ] )
{
	if( output_passes == nullptr ) return 0u;
	unsigned int const mask = GS_NativeEvmPassMask( multi_texture_type,
		active_texture_mask );
	unsigned int count = 0u;
	bool const shadeFirst = draw_mode == AlternateDrawMode;
	if( shadeFirst && ( mask & GS_NATIVE_EVM_PASS_SHADE ) != 0u ){
		output_passes[ count++ ] = GS_NATIVE_EVM_PASS_SHADE;
	}
	if( ( mask & GS_NATIVE_EVM_PASS_BASE ) != 0u ){
		output_passes[ count++ ] = GS_NATIVE_EVM_PASS_BASE;
	}
	if( ( mask & GS_NATIVE_EVM_PASS_TEX1 ) != 0u ){
		output_passes[ count++ ] = GS_NATIVE_EVM_PASS_TEX1;
	}
	if( !shadeFirst && ( mask & GS_NATIVE_EVM_PASS_SHADE ) != 0u ){
		output_passes[ count++ ] = GS_NATIVE_EVM_PASS_SHADE;
	}
	return count;
}

unsigned int GS_NativeEvmShadeLightColumn( unsigned int draw_mode )
{
	return draw_mode == AlternateDrawMode ? 3u : 0u;
}

int GS_NativeEvmBuildShadeUv( float const light_dir[ 4 ][ 4 ],
	float const normal[ 3 ], float shade_v, unsigned int draw_mode,
	GS_NATIVE_MDB_TEXTURE const *texture,
	float output_uv[ 2 ] )
{
	if( light_dir == nullptr || normal == nullptr || texture == nullptr ||
		output_uv == nullptr ) return 0;

	unsigned int const column = GS_NativeEvmShadeLightColumn( draw_mode );
	float shadeLight[ 3 ] = {
		light_dir[ 0 ][ column ], light_dir[ 1 ][ column ], light_dir[ 2 ][ column ]
	};
	float const lightLength = std::sqrt(
		shadeLight[ 0 ] * shadeLight[ 0 ] +
		shadeLight[ 1 ] * shadeLight[ 1 ] +
		shadeLight[ 2 ] * shadeLight[ 2 ] );
	if( !std::isfinite( lightLength ) || lightLength <= 0.0F ) return 0;
	for( float &lane : shadeLight ) lane /= lightLength;
	float const shade = normal[ 0 ] * shadeLight[ 0 ] +
		normal[ 1 ] * shadeLight[ 1 ] +
		normal[ 2 ] * shadeLight[ 2 ];
	if( !std::isfinite( shade ) ) return 0;
	float scale[ 4 ]{};
	float offset[ 4 ]{};
	std::memcpy( scale, texture->state.shade_scale, sizeof( scale ) );
	std::memcpy( offset, texture->state.shade_offset, sizeof( offset ) );
	output_uv[ 0 ] = shade * scale[ 0 ] + offset[ 0 ];
	output_uv[ 1 ] = offset[ 1 ] + ( draw_mode == AlternateDrawMode ?
		shade_v * scale[ 1 ] : 0.0F );
	return std::isfinite( output_uv[ 0 ] ) && std::isfinite( output_uv[ 1 ] );
}
