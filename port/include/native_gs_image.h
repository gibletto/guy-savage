#ifndef GUY_SAVAGE_NATIVE_GS_IMAGE_H
#define GUY_SAVAGE_NATIVE_GS_IMAGE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct GS_NATIVE_GS_IMAGE_SOURCE {
	unsigned int width;
	unsigned int height;
	unsigned int format;
	void const *data;
	size_t data_size;
} GS_NATIVE_GS_IMAGE_SOURCE;

int GS_NativeDecodeGsImageRgba( GS_NATIVE_GS_IMAGE_SOURCE const *texels,
	GS_NATIVE_GS_IMAGE_SOURCE const *palette, unsigned long long tex0,
	void *destination, size_t capacity );

#ifdef __cplusplus
}
#endif

#endif
