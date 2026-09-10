#ifndef GUY_SAVAGE_NATIVE_PRIM_TEXTURE_STATE_H
#define GUY_SAVAGE_NATIVE_PRIM_TEXTURE_STATE_H

#include <stdint.h>

#include "native_gs_register.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The GS_NATIVE_PRIM_GS_* names are the subset of the GS register file a
   texture-state record can carry; they alias native_gs_register.h. */
enum {
	GS_NATIVE_PRIM_TEXTURE_STATE_BYTES = 0x80,
	GS_NATIVE_PRIM_TEXTURE_RECORD_FIRST = 0x10,
	GS_NATIVE_PRIM_TEXTURE_RECORD_COUNT = 5,
	GS_NATIVE_PRIM_GS_TEX0_1 = GS_NATIVE_GS_TEX0_1,
	GS_NATIVE_PRIM_GS_CLAMP_1 = GS_NATIVE_GS_CLAMP_1,
	GS_NATIVE_PRIM_GS_TEX1_1 = GS_NATIVE_GS_TEX1_1,
	GS_NATIVE_PRIM_GS_TEX2_1 = GS_NATIVE_GS_TEX2_1,
	GS_NATIVE_PRIM_GS_ALPHA_1 = GS_NATIVE_GS_ALPHA_1,
	GS_NATIVE_PRIM_GS_TEST_1 = GS_NATIVE_GS_TEST_1,
	GS_NATIVE_PRIM_GS_NOP = GS_NATIVE_GS_NOP
};

int GS_NativePrimTextureStateApply( unsigned char const state[
	GS_NATIVE_PRIM_TEXTURE_STATE_BYTES ], unsigned long long *registers,
	unsigned int register_count );

int GS_NativePrimTextureStateFind( unsigned char const state[
	GS_NATIVE_PRIM_TEXTURE_STATE_BYTES ], unsigned int register_id,
	unsigned long long *value );

#ifdef __cplusplus
}
#endif

#endif
