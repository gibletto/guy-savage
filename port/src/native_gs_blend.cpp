#include "pc_runtime.h"
#include "native_gs_blend.h"

#include <algorithm>
#include <cstring>
#include <cstdio>
#include <cstdlib>

namespace
{
	constexpr unsigned int MakeAbcd( unsigned int a, unsigned int b,
		unsigned int c, unsigned int d )
	{
		return a | ( b << 2 ) | ( c << 4 ) | ( d << 6 );
	}

	void SetPass( GS_NATIVE_GS_BLEND_PASS &pass, bool enabled,
		GS_NATIVE_BLEND_FACTOR colorSource,
		GS_NATIVE_BLEND_FACTOR colorDestination,
		GS_NATIVE_BLEND_OP colorOperation,
		GS_NATIVE_BLEND_FACTOR alphaSource = GS_NATIVE_BLEND_ONE,
		GS_NATIVE_BLEND_FACTOR alphaDestination = GS_NATIVE_BLEND_ZERO,
		GS_NATIVE_BLEND_OP alphaOperation = GS_NATIVE_BLEND_ADD,
		bool forceRgbWhite = false )
	{
		pass.enabled = enabled ? 1 : 0;
		pass.force_rgb_white = forceRgbWhite ? 1 : 0;
		pass.color_source = static_cast<unsigned char>( colorSource );
		pass.color_destination = static_cast<unsigned char>( colorDestination );
		pass.alpha_source = static_cast<unsigned char>( alphaSource );
		pass.alpha_destination = static_cast<unsigned char>( alphaDestination );
		pass.color_operation = static_cast<unsigned char>( colorOperation );
		pass.alpha_operation = static_cast<unsigned char>( alphaOperation );
	}
}

extern "C" unsigned int GS_NativeGsSourceContributionMode( unsigned long long alpha )
{
	unsigned int const abcd = static_cast<unsigned int>( alpha & 0xffu );
	if( abcd == MakeAbcd( 0, 2, 0, 1 ) ) return GS_NATIVE_SOURCE_CONTRIBUTION_ADD;
	if( abcd == MakeAbcd( 2, 0, 0, 1 ) ) return GS_NATIVE_SOURCE_CONTRIBUTION_SUBTRACT;

	unsigned int const fixedMode = 4u | static_cast<unsigned int>( ( alpha >> 24 ) & 0xff00u );
	if( abcd == MakeAbcd( 0, 2, 2, 1 ) || abcd == MakeAbcd( 0, 2, 2, 2 ) )
		return fixedMode | GS_NATIVE_SOURCE_CONTRIBUTION_ADD;
	if( abcd == MakeAbcd( 2, 0, 2, 1 ) )
		return fixedMode | GS_NATIVE_SOURCE_CONTRIBUTION_SUBTRACT;
	return GS_NATIVE_SOURCE_CONTRIBUTION_NONE;
}

extern "C" int GS_NativeDecodeGsBlend( unsigned long long alpha,
	GS_NATIVE_GS_BLEND *result )
{
	if( result == nullptr ) return 0;
	std::memset( result, 0, sizeof( *result ) );
	result->pass_count = 1;
	unsigned int const abcd = static_cast<unsigned int>( alpha & 0xffu );
	unsigned int const fix = static_cast<unsigned int>( ( alpha >> 32 ) & 0xffu );
	static bool const trace = []{
#if defined( _MSC_VER )
		std::size_t length = 0;
		return getenv_s( &length, nullptr, 0, "GS_TRACE_GS_BLEND" ) == 0 && length != 0;
#else
		return GS_Environment( "GS_TRACE_GS_BLEND" ) != nullptr;
#endif
	}();
	if( trace ){
		static unsigned char seen[ 65536 ]{};
		unsigned int const key = abcd | ( fix << 8 );
		if( seen[ key ] == 0u ){
			seen[ key ] = 1u;
			std::fprintf( stderr, "[gs-blend] alpha=%016llx abcd=%02x fix=%u source=%u\n",
				alpha, abcd, fix, GS_NativeGsSourceContributionMode( alpha ) );
		}
	}
	result->fixed_factor = static_cast<float>( fix ) / 128.0F;
	auto &pass = result->passes[ 0 ];

	switch( abcd ){
	case MakeAbcd( 0, 0, 0, 0 ):
	case MakeAbcd( 2, 2, 0, 0 ):
	case MakeAbcd( 2, 2, 2, 0 ):
		SetPass( pass, false, GS_NATIVE_BLEND_ONE, GS_NATIVE_BLEND_ZERO,
			GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 0, 0, 2, 1 ):
	case MakeAbcd( 2, 2, 0, 1 ):
	case MakeAbcd( 2, 2, 2, 1 ):
		SetPass( pass, true, GS_NATIVE_BLEND_ZERO, GS_NATIVE_BLEND_ONE,
			GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 0, 1, 0, 1 ):
		SetPass( pass, true, GS_NATIVE_BLEND_SRC_ALPHA,
			GS_NATIVE_BLEND_INV_SRC_ALPHA, GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 0, 1, 0, 2 ):
		SetPass( pass, true, GS_NATIVE_BLEND_SRC_ALPHA,
			GS_NATIVE_BLEND_SRC_ALPHA, GS_NATIVE_BLEND_SUBTRACT );
		break;
	case MakeAbcd( 0, 1, 1, 1 ):
		SetPass( pass, true, GS_NATIVE_BLEND_DST_ALPHA,
			GS_NATIVE_BLEND_INV_DST_ALPHA, GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 0, 1, 2, 1 ):
		SetPass( pass, true, GS_NATIVE_BLEND_FIXED_ALPHA,
			GS_NATIVE_BLEND_INV_FIXED_ALPHA, GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 0, 1, 2, 2 ):
		SetPass( pass, true, GS_NATIVE_BLEND_FIXED_ALPHA,
			GS_NATIVE_BLEND_FIXED_ALPHA, GS_NATIVE_BLEND_SUBTRACT );
		break;
	case MakeAbcd( 0, 2, 0, 1 ):
		SetPass( pass, true, GS_NATIVE_BLEND_SRC_ALPHA,
			GS_NATIVE_BLEND_ONE, GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 0, 2, 0, 2 ):
		SetPass( pass, true, GS_NATIVE_BLEND_SRC_ALPHA,
			GS_NATIVE_BLEND_ZERO, GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 0, 2, 1, 1 ):
		SetPass( pass, true, GS_NATIVE_BLEND_DST_ALPHA,
			GS_NATIVE_BLEND_ONE, GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 0, 2, 2, 1 ):
		SetPass( pass, true, GS_NATIVE_BLEND_FIXED_ALPHA,
			GS_NATIVE_BLEND_ONE, GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 1, 0, 0, 0 ):
		SetPass( pass, true, GS_NATIVE_BLEND_INV_SRC_ALPHA,
			GS_NATIVE_BLEND_SRC_ALPHA, GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 1, 0, 0, 1 ):
		SetPass( pass, true, GS_NATIVE_BLEND_DST_COLOR,
			GS_NATIVE_BLEND_SRC_ALPHA, GS_NATIVE_BLEND_ADD,
			GS_NATIVE_BLEND_ONE, GS_NATIVE_BLEND_ZERO,
			GS_NATIVE_BLEND_ADD, true );
		SetPass( result->passes[ 1 ], true, GS_NATIVE_BLEND_SRC_ALPHA,
			GS_NATIVE_BLEND_ONE, GS_NATIVE_BLEND_REVERSE_SUBTRACT );
		result->pass_count = 2;
		break;
	case MakeAbcd( 1, 0, 0, 2 ):
		SetPass( pass, true, GS_NATIVE_BLEND_SRC_ALPHA,
			GS_NATIVE_BLEND_SRC_ALPHA, GS_NATIVE_BLEND_REVERSE_SUBTRACT );
		break;
	case MakeAbcd( 1, 0, 2, 1 ):
		if( fix != 0 ){
			SetPass( pass, true, GS_NATIVE_BLEND_ZERO, GS_NATIVE_BLEND_ONE,
				GS_NATIVE_BLEND_ADD );
		}else{
			SetPass( pass, true, GS_NATIVE_BLEND_ZERO, GS_NATIVE_BLEND_ONE,
				GS_NATIVE_BLEND_ADD, GS_NATIVE_BLEND_ZERO,
				GS_NATIVE_BLEND_ONE );
		}
		break;
	case MakeAbcd( 1, 1, 2, 1 ):
		SetPass( pass, true, GS_NATIVE_BLEND_ZERO, GS_NATIVE_BLEND_ONE,
			GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 1, 2, 0, 1 ):
		SetPass( pass, true, GS_NATIVE_BLEND_DST_COLOR,
			GS_NATIVE_BLEND_SRC_ALPHA, GS_NATIVE_BLEND_ADD,
			GS_NATIVE_BLEND_ONE, GS_NATIVE_BLEND_ZERO,
			GS_NATIVE_BLEND_ADD, true );
		break;
	case MakeAbcd( 1, 2, 0, 2 ):
		SetPass( pass, true, GS_NATIVE_BLEND_ZERO,
			GS_NATIVE_BLEND_SRC_ALPHA, GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 2, 0, 0, 0 ):
		SetPass( pass, true, GS_NATIVE_BLEND_INV_SRC_ALPHA,
			GS_NATIVE_BLEND_ZERO, GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 2, 0, 0, 1 ):
		SetPass( pass, true, GS_NATIVE_BLEND_SRC_ALPHA,
			GS_NATIVE_BLEND_ONE, GS_NATIVE_BLEND_REVERSE_SUBTRACT );
		break;
	case MakeAbcd( 2, 0, 1, 1 ):
		SetPass( pass, true, GS_NATIVE_BLEND_DST_ALPHA,
			GS_NATIVE_BLEND_ONE, GS_NATIVE_BLEND_REVERSE_SUBTRACT );
		break;
	case MakeAbcd( 2, 0, 2, 1 ):
		SetPass( pass, true, GS_NATIVE_BLEND_FIXED_ALPHA,
			GS_NATIVE_BLEND_ONE, GS_NATIVE_BLEND_REVERSE_SUBTRACT );
		break;
	case MakeAbcd( 2, 1, 0, 1 ):
		SetPass( pass, true, GS_NATIVE_BLEND_ZERO,
			GS_NATIVE_BLEND_INV_SRC_ALPHA, GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 2, 2, 2, 2 ):
		SetPass( pass, true, GS_NATIVE_BLEND_ZERO, GS_NATIVE_BLEND_ZERO,
			GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 1, 2, 2, 2 ):
		SetPass( pass, true, GS_NATIVE_BLEND_ZERO,
			GS_NATIVE_BLEND_FIXED_ALPHA, GS_NATIVE_BLEND_ADD );
		break;
	case MakeAbcd( 0, 2, 2, 2 ):
		SetPass( pass, true, GS_NATIVE_BLEND_FIXED_ALPHA,
			GS_NATIVE_BLEND_ZERO, GS_NATIVE_BLEND_ADD );
		break;
	default:
		return 0;
	}
	return 1;
}
