#ifndef GUY_SAVAGE_NATIVE_GS_BLEND_H
#define GUY_SAVAGE_NATIVE_GS_BLEND_H

#ifdef __cplusplus
extern "C" {
#endif

enum GS_NATIVE_BLEND_FACTOR
{
	GS_NATIVE_BLEND_ZERO = 0,
	GS_NATIVE_BLEND_ONE,
	GS_NATIVE_BLEND_SRC_ALPHA,
	GS_NATIVE_BLEND_INV_SRC_ALPHA,
	GS_NATIVE_BLEND_DST_ALPHA,
	GS_NATIVE_BLEND_INV_DST_ALPHA,
	GS_NATIVE_BLEND_DST_COLOR,
	GS_NATIVE_BLEND_FIXED_ALPHA,
	GS_NATIVE_BLEND_INV_FIXED_ALPHA
};

enum GS_NATIVE_BLEND_OP
{
	GS_NATIVE_BLEND_ADD = 0,
	GS_NATIVE_BLEND_SUBTRACT,
	GS_NATIVE_BLEND_REVERSE_SUBTRACT
};

typedef struct GS_NATIVE_GS_BLEND_PASS
{
	unsigned char enabled;
	unsigned char force_rgb_white;
	unsigned char color_source;
	unsigned char color_destination;
	unsigned char alpha_source;
	unsigned char alpha_destination;
	unsigned char color_operation;
	unsigned char alpha_operation;
} GS_NATIVE_GS_BLEND_PASS;

typedef struct GS_NATIVE_GS_BLEND
{
	GS_NATIVE_GS_BLEND_PASS passes[ 2 ];
	unsigned int pass_count;
	float fixed_factor;
} GS_NATIVE_GS_BLEND;

int GS_NativeDecodeGsBlend( unsigned long long alpha,
	GS_NATIVE_GS_BLEND *result );

enum GS_NATIVE_SOURCE_CONTRIBUTION {
	GS_NATIVE_SOURCE_CONTRIBUTION_NONE = 0,
	GS_NATIVE_SOURCE_CONTRIBUTION_ADD,
	GS_NATIVE_SOURCE_CONTRIBUTION_SUBTRACT
};

unsigned int GS_NativeGsSourceContributionMode( unsigned long long alpha );

#ifdef __cplusplus
}
#endif

#endif
