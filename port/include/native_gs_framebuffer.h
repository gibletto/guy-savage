#ifndef GUY_SAVAGE_NATIVE_GS_FRAMEBUFFER_H
#define GUY_SAVAGE_NATIVE_GS_FRAMEBUFFER_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum GS_NATIVE_FRAMEBUFFER_SURFACE {
	GS_NATIVE_FRAMEBUFFER_NONE = 0,
	GS_NATIVE_FRAMEBUFFER_MAIN_0,
	GS_NATIVE_FRAMEBUFFER_MAIN_1,
	GS_NATIVE_FRAMEBUFFER_TEMP_COLOR,
	GS_NATIVE_FRAMEBUFFER_FRAME_FEEDBACK,
	GS_NATIVE_FRAMEBUFFER_FILTER_0,
	GS_NATIVE_FRAMEBUFFER_FILTER_1,
	GS_NATIVE_FRAMEBUFFER_SPRITE_WORK,
	GS_NATIVE_FRAMEBUFFER_CONVERSION,
	GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH,
	GS_NATIVE_FRAMEBUFFER_TEMP_DEPTH,
	GS_NATIVE_FRAMEBUFFER_FILTER_DEPTH,
	GS_NATIVE_FRAMEBUFFER_SURFACE_COUNT
} GS_NATIVE_FRAMEBUFFER_SURFACE;

typedef enum GS_NATIVE_TEXTURE_ALPHA {
	GS_NATIVE_TEXTURE_ALPHA_NONE = 0,
	GS_NATIVE_TEXTURE_ALPHA_RAW,
	GS_NATIVE_TEXTURE_ALPHA_RENDER_TARGET
} GS_NATIVE_TEXTURE_ALPHA;

GS_NATIVE_TEXTURE_ALPHA GS_NativeFramebufferTextureAlpha(
	GS_NATIVE_FRAMEBUFFER_SURFACE surface, unsigned int texture_alpha );

typedef struct GS_NATIVE_FRAMEBUFFER_TARGET {
	GS_NATIVE_FRAMEBUFFER_SURFACE color;
	GS_NATIVE_FRAMEBUFFER_SURFACE depth;
	unsigned int logical_width;
	unsigned int logical_height;
} GS_NATIVE_FRAMEBUFFER_TARGET;

typedef struct GS_NATIVE_FRAMEBUFFER_SAMPLE {
	GS_NATIVE_FRAMEBUFFER_SURFACE surface;
	unsigned int logical_width;
	unsigned int logical_height;
	unsigned int texel_offset_x;
	unsigned int texel_offset_y;
} GS_NATIVE_FRAMEBUFFER_SAMPLE;

int GS_NativeFramebufferTargetFromGs( unsigned long long frame,
	unsigned long long zbuf, GS_NATIVE_FRAMEBUFFER_TARGET *target );

int GS_NativeFramebufferTargetFromRenderBuffer( int page,
	unsigned int current_main, GS_NATIVE_FRAMEBUFFER_TARGET *target );

int GS_NativeFramebufferSampleFromFrameTexture( int page,
	unsigned int current_main, GS_NATIVE_FRAMEBUFFER_SAMPLE *sample );

int GS_NativeFramebufferSampleFromTex0( unsigned long long tex0,
	GS_NATIVE_FRAMEBUFFER_SAMPLE *sample );

#ifdef __cplusplus
}
#endif

#endif
