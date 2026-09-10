#include "native_gs_test.h"

#include <algorithm>
#include <cstring>

extern "C" int GS_NativeDecodeGsTest( unsigned long long value,
	GS_NATIVE_GS_TEST *result )
{
	if( result == nullptr ) return 0;
	std::memset( result, 0, sizeof( *result ) );
	result->enabled = static_cast<unsigned int>( value & 1u );
	result->function = static_cast<unsigned int>( ( value >> 1 ) & 7u );
	result->reference = static_cast<unsigned int>( ( value >> 4 ) & 0xffu );
	result->fail_action = static_cast<unsigned int>( ( value >> 12 ) & 3u );
	result->destination_alpha_enabled = static_cast<unsigned int>(
		( value >> 14 ) & 1u );
	result->destination_alpha_mode = static_cast<unsigned int>(
		( value >> 15 ) & 1u );
	result->depth_enabled = static_cast<unsigned int>( ( value >> 16 ) & 1u );
	result->depth_function = static_cast<unsigned int>( ( value >> 17 ) & 3u );
	return 1;
}

extern "C" int GS_NativeGsTestPasses( GS_NATIVE_GS_TEST const *test,
	unsigned int alpha )
{
	if( test == nullptr ) return 0;
	if( test->enabled == 0 ) return 1;
	alpha = std::min( alpha, 255u );
	switch( test->function ){
	case GS_NATIVE_ALPHA_TEST_NEVER: return 0;
	case GS_NATIVE_ALPHA_TEST_ALWAYS: return 1;
	case GS_NATIVE_ALPHA_TEST_LESS: return alpha < test->reference;
	case GS_NATIVE_ALPHA_TEST_LEQUAL: return alpha <= test->reference;
	case GS_NATIVE_ALPHA_TEST_EQUAL: return alpha == test->reference;
	case GS_NATIVE_ALPHA_TEST_GEQUAL: return alpha >= test->reference;
	case GS_NATIVE_ALPHA_TEST_GREATER: return alpha > test->reference;
	case GS_NATIVE_ALPHA_TEST_NOTEQUAL: return alpha != test->reference;
	default: return 0;
	}
}

extern "C" unsigned int GS_NativeBuildGsTestColorPasses(
	GS_NATIVE_GS_TEST const *test,
	GS_NATIVE_GS_TEST_COLOR_PASS passes[ 2 ] )
{
	if( test == nullptr || passes == nullptr ) return 0;
	std::memset( passes, 0, sizeof( *passes ) * 2 );
	if( test->enabled == 0 || test->function == GS_NATIVE_ALPHA_TEST_ALWAYS ){
		passes[ 0 ] = { GS_NATIVE_ALPHA_TEST_ALL, 1, 1, 1 };
		return 1;
	}
	if( test->function == GS_NATIVE_ALPHA_TEST_NEVER ){
		if( test->fail_action == GS_NATIVE_ALPHA_FAIL_FRAMEBUFFER ){
			passes[ 0 ] = { GS_NATIVE_ALPHA_TEST_ALL, 1, 1, 0 };
			return 1;
		}
		if( test->fail_action == GS_NATIVE_ALPHA_FAIL_DEPTH ){
			passes[ 0 ] = { GS_NATIVE_ALPHA_TEST_ALL, 0, 0, 1 };
			return 1;
		}
		if( test->fail_action == GS_NATIVE_ALPHA_FAIL_RGB ){
			passes[ 0 ] = { GS_NATIVE_ALPHA_TEST_ALL, 1, 0, 0 };
			return 1;
		}
		return 0;
	}
	passes[ 0 ] = { GS_NATIVE_ALPHA_TEST_PASS, 1, 1, 1 };
	if( test->fail_action == GS_NATIVE_ALPHA_FAIL_FRAMEBUFFER ){
		passes[ 1 ] = passes[ 0 ];
		passes[ 0 ] = { GS_NATIVE_ALPHA_TEST_FAIL, 1, 1, 0 };
		return 2;
	}
	if( test->fail_action == GS_NATIVE_ALPHA_FAIL_DEPTH ){
		passes[ 1 ] = passes[ 0 ];
		passes[ 0 ] = { GS_NATIVE_ALPHA_TEST_FAIL, 0, 0, 1 };
		return 2;
	}
	if( test->fail_action == GS_NATIVE_ALPHA_FAIL_RGB ){
		passes[ 1 ] = passes[ 0 ];
		passes[ 0 ] = { GS_NATIVE_ALPHA_TEST_FAIL, 1, 0, 0 };
		return 2;
	}
	return 1;
}

extern "C" int GS_NativeGsScanMaskPasses( unsigned int scan_mask,
	unsigned int scanline )
{

	return ( ( scan_mask & 3u ) & ( 1u << ( scanline & 1u ) ) ) == 0u;
}

extern "C" unsigned int GS_NativeGsDepthFunction(
	GS_NATIVE_GS_TEST const *test )
{
	if( test == nullptr || test->depth_enabled == 0u ){
		return GS_NATIVE_DEPTH_TEST_ALWAYS;
	}
	return test->depth_function & 3u;
}

extern "C" int GS_NativeGsDepthWrites( unsigned long long zbuf,
	unsigned int requested_write )
{

	return requested_write != 0u && ( ( zbuf >> 32u ) & 1u ) == 0u;
}
