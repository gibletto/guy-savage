#ifndef GUY_SAVAGE_NATIVE_TEXTURE_STATE_H
#define GUY_SAVAGE_NATIVE_TEXTURE_STATE_H

#include <stddef.h>

#pragma pack( push, 4 )
typedef struct GS_NATIVE_TEXTURE_REGISTER {
	unsigned long long value;
	unsigned long long address;
} GS_NATIVE_TEXTURE_REGISTER;

typedef struct GS_NATIVE_TEXTURE_STATE {
	unsigned long long giftag[ 2 ];
	GS_NATIVE_TEXTURE_REGISTER sampling;
	GS_NATIVE_TEXTURE_REGISTER palette;
	GS_NATIVE_TEXTURE_REGISTER image;
	GS_NATIVE_TEXTURE_REGISTER blend;
	GS_NATIVE_TEXTURE_REGISTER wrap;
	float shade_scale[ 4 ];
	float shade_offset[ 4 ];
} GS_NATIVE_TEXTURE_STATE;

typedef struct GS_NATIVE_MDB_TEXTURE {
	float u_offset;
	float v_offset;
	float u_scale;
	float v_scale;
	unsigned int texture_id;
	unsigned int tri_id;
	int flags;
	unsigned int texture_handle;
	GS_NATIVE_TEXTURE_STATE state;
} GS_NATIVE_MDB_TEXTURE;
#pragma pack( pop )

typedef char GS_NATIVE_TEXTURE_REGISTER_size_check[
	sizeof( GS_NATIVE_TEXTURE_REGISTER ) == 16 ? 1 : -1 ];
typedef char GS_NATIVE_TEXTURE_STATE_size_check[
	sizeof( GS_NATIVE_TEXTURE_STATE ) == 128 ? 1 : -1 ];
typedef char GS_NATIVE_MDB_TEXTURE_size_check[
	sizeof( GS_NATIVE_MDB_TEXTURE ) == 160 ? 1 : -1 ];
typedef char GS_NATIVE_TEXTURE_STATE_image_check[
	offsetof( GS_NATIVE_TEXTURE_STATE, image ) == 48 ? 1 : -1 ];
typedef char GS_NATIVE_TEXTURE_STATE_wrap_check[
	offsetof( GS_NATIVE_TEXTURE_STATE, wrap ) == 80 ? 1 : -1 ];
typedef char GS_NATIVE_TEXTURE_STATE_shade_check[
	offsetof( GS_NATIVE_TEXTURE_STATE, shade_scale ) == 96 ? 1 : -1 ];

#endif
