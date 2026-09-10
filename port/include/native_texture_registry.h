#ifndef GUY_SAVAGE_NATIVE_TEXTURE_REGISTRY_H
#define GUY_SAVAGE_NATIVE_TEXTURE_REGISTRY_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct GS_NATIVE_TEXTURE_INFO {
	unsigned int handle;
	unsigned int tri_id;
	unsigned int texture_id;
	unsigned int width;
	unsigned int height;
	unsigned int texel_width;
	unsigned int texel_height;
	unsigned int generation;
	int texel_offset_x;
	int texel_offset_y;
	unsigned long long tex0;
	float u_offset;
	float v_offset;
	float u_scale;
	float v_scale;
} GS_NATIVE_TEXTURE_INFO;

void GS_NativeTextureSetCookedRoot( wchar_t const *root );
void GS_NativeTextureReset( void );
unsigned int GS_NativeTextureRegisterPixels( unsigned int width, unsigned int height,
	void const *bgra, size_t size );
int GS_NativeTextureRegisterTri( void *texture_list );
void GS_NativeTextureUnregisterTri( void *texture_list );
int GS_NativeTextureCopyInfo( unsigned int handle,
	GS_NATIVE_TEXTURE_INFO *destination );
int GS_NativeTextureCopyPixels( unsigned int handle, void *destination,
	size_t capacity );
int GS_NativeTextureUpdatePixels( unsigned int handle, void const *source,
	size_t size );
unsigned int GS_NativeTextureFindByTex0Uv( unsigned long long tex0,
	float u, float v );
unsigned int GS_NativeTextureFindByGsRegion( unsigned int base_64,
	unsigned int format, int x, int y, unsigned int width,
	unsigned int height );

#ifdef __cplusplus
}
#endif

#endif
