#ifndef GUY_SAVAGE_NATIVE_EVM_TEXTURE_STATE_H
#define GUY_SAVAGE_NATIVE_EVM_TEXTURE_STATE_H

#include "native_render_buffer.h"

#ifdef __cplusplus
extern "C" {
#endif

enum GS_NATIVE_EVM_MULTI_TEX_TYPE {
	GS_NATIVE_EVM_MULTI_INVALID = -1,
	GS_NATIVE_EVM_MULTI_NORMAL = 0,
	GS_NATIVE_EVM_MULTI_NORMAL2 = 1,
	GS_NATIVE_EVM_MULTI_NORMAL3 = 2,
	GS_NATIVE_EVM_MULTI_EMAP = 3,
	GS_NATIVE_EVM_MULTI_SMAP = 4,
	GS_NATIVE_EVM_MULTI_BMAP = 5,
	GS_NATIVE_EVM_MULTI_EMAP2 = 6,
	GS_NATIVE_EVM_MULTI_EMAP3 = 7,
	GS_NATIVE_EVM_MULTI_EMAP4 = 8
};

enum GS_NATIVE_EVM_PASS {
	GS_NATIVE_EVM_PASS_BASE = 1,
	GS_NATIVE_EVM_PASS_SHADE = 2,

	GS_NATIVE_EVM_PASS_TEX1 = 4
};

typedef struct GS_NATIVE_EVM_TEXTURE_STATE {
	GS_NATIVE_MDB_TEXTURE texture[ 3 ];
	unsigned int valid_mask;
} GS_NATIVE_EVM_TEXTURE_STATE;

void GS_NativeEvmTextureStateReset( GS_NATIVE_EVM_TEXTURE_STATE *state );
unsigned int GS_NativeEvmTextureStateApply(
	GS_NATIVE_EVM_TEXTURE_STATE *state, GS_NATIVE_EVM_RENDER const *packet );
unsigned int GS_NativeEvmActiveTextureMask( unsigned int effective_draw_flags );
int GS_NativeEvmClassifyMultiTexture(
	GS_NATIVE_EVM_TEXTURE_STATE const *state, unsigned int active_mask,
	unsigned int effective_draw_flags );
unsigned int GS_NativeEvmPassMask( int multi_texture_type,
	unsigned int active_texture_mask );
unsigned int GS_NativeEvmBuildPassSequence( int multi_texture_type,
	unsigned int active_texture_mask, unsigned int draw_mode,
	unsigned int output_passes[ 3 ] );
unsigned int GS_NativeEvmShadeLightColumn( unsigned int draw_mode );
int GS_NativeEvmBuildShadeUv( float const light_dir[ 4 ][ 4 ],
	float const normal[ 3 ], float shade_v, unsigned int draw_mode,
	GS_NATIVE_MDB_TEXTURE const *texture,
	float output_uv[ 2 ] );

#ifdef __cplusplus
}
#endif

#endif
