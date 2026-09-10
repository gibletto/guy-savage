#ifndef GUY_SAVAGE_NATIVE_GS_TEST_H
#define GUY_SAVAGE_NATIVE_GS_TEST_H

#ifdef __cplusplus
extern "C" {
#endif

enum GS_NATIVE_ALPHA_TEST_FUNCTION {
	GS_NATIVE_ALPHA_TEST_NEVER = 0,
	GS_NATIVE_ALPHA_TEST_ALWAYS = 1,
	GS_NATIVE_ALPHA_TEST_LESS = 2,
	GS_NATIVE_ALPHA_TEST_LEQUAL = 3,
	GS_NATIVE_ALPHA_TEST_EQUAL = 4,
	GS_NATIVE_ALPHA_TEST_GEQUAL = 5,
	GS_NATIVE_ALPHA_TEST_GREATER = 6,
	GS_NATIVE_ALPHA_TEST_NOTEQUAL = 7
};

enum GS_NATIVE_ALPHA_FAIL_ACTION {
	GS_NATIVE_ALPHA_FAIL_KEEP = 0,
	GS_NATIVE_ALPHA_FAIL_FRAMEBUFFER = 1,
	GS_NATIVE_ALPHA_FAIL_DEPTH = 2,
	GS_NATIVE_ALPHA_FAIL_RGB = 3
};

enum GS_NATIVE_ALPHA_TEST_SELECTION {
	GS_NATIVE_ALPHA_TEST_ALL = 0,
	GS_NATIVE_ALPHA_TEST_PASS = 1,
	GS_NATIVE_ALPHA_TEST_FAIL = 2
};

enum GS_NATIVE_DEPTH_TEST_FUNCTION {
	GS_NATIVE_DEPTH_TEST_NEVER = 0,
	GS_NATIVE_DEPTH_TEST_ALWAYS = 1,
	GS_NATIVE_DEPTH_TEST_GEQUAL = 2,
	GS_NATIVE_DEPTH_TEST_GREATER = 3
};

typedef struct GS_NATIVE_GS_TEST {
	unsigned int enabled;
	unsigned int function;
	unsigned int reference;
	unsigned int fail_action;
	unsigned int destination_alpha_enabled;
	unsigned int destination_alpha_mode;
	unsigned int depth_enabled;
	unsigned int depth_function;
} GS_NATIVE_GS_TEST;

typedef struct GS_NATIVE_GS_TEST_COLOR_PASS {
	unsigned int selection;
	unsigned int write_color;
	unsigned int write_alpha;
	unsigned int write_depth;
} GS_NATIVE_GS_TEST_COLOR_PASS;

int GS_NativeDecodeGsTest( unsigned long long test,
	GS_NATIVE_GS_TEST *result );
int GS_NativeGsTestPasses( GS_NATIVE_GS_TEST const *test,
	unsigned int alpha );
unsigned int GS_NativeBuildGsTestColorPasses(
	GS_NATIVE_GS_TEST const *test,
	GS_NATIVE_GS_TEST_COLOR_PASS passes[ 2 ] );
int GS_NativeGsScanMaskPasses( unsigned int scan_mask,
	unsigned int scanline );
unsigned int GS_NativeGsDepthFunction( GS_NATIVE_GS_TEST const *test );
int GS_NativeGsDepthWrites( unsigned long long zbuf,
	unsigned int requested_write );

#ifdef __cplusplus
}
#endif

#endif
