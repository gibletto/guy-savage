#include "native_prim_texture_state.h"

#include <cstring>

namespace
{
	constexpr unsigned int RecordBytes = 16u;

	unsigned long long ReadU64( unsigned char const *source )
	{
		unsigned long long value = 0;
		std::memcpy( &value, source, sizeof( value ) );
		return value;
	}

	bool IsSupportedContext1Register( unsigned long long registerId )
	{
		switch( registerId ){
		case GS_NATIVE_PRIM_GS_TEX0_1:
		case GS_NATIVE_PRIM_GS_CLAMP_1:
		case GS_NATIVE_PRIM_GS_TEX1_1:
		case GS_NATIVE_PRIM_GS_TEX2_1:
		case GS_NATIVE_PRIM_GS_ALPHA_1:
		case GS_NATIVE_PRIM_GS_TEST_1:
		case GS_NATIVE_PRIM_GS_NOP:
			return true;
		default:
			return false;
		}
	}

	bool Validate( unsigned char const *state )
	{
		if( state == nullptr ) return false;
		for( unsigned int index = 0;
			index < GS_NATIVE_PRIM_TEXTURE_RECORD_COUNT; index++ ){
			unsigned int const offset = GS_NATIVE_PRIM_TEXTURE_RECORD_FIRST +
				index * RecordBytes;
			if( !IsSupportedContext1Register( ReadU64( state + offset + 8u ) ) ){
				return false;
			}
		}
		return true;
	}
}

extern "C" int GS_NativePrimTextureStateApply( unsigned char const state[
	GS_NATIVE_PRIM_TEXTURE_STATE_BYTES ], unsigned long long *registers,
	unsigned int register_count )
{
	if( !Validate( state ) || registers == nullptr ) return 0;
	for( unsigned int index = 0;
		index < GS_NATIVE_PRIM_TEXTURE_RECORD_COUNT; index++ ){
		unsigned int const offset = GS_NATIVE_PRIM_TEXTURE_RECORD_FIRST +
		index * RecordBytes;
		unsigned long long const registerId = ReadU64( state + offset + 8u );
		if( registerId != GS_NATIVE_PRIM_GS_NOP && registerId >= register_count ){
			return 0;
		}
	}
	for( unsigned int index = 0;
		index < GS_NATIVE_PRIM_TEXTURE_RECORD_COUNT; index++ ){
		unsigned int const offset = GS_NATIVE_PRIM_TEXTURE_RECORD_FIRST +
		index * RecordBytes;
		unsigned long long const registerId = ReadU64( state + offset + 8u );
		if( registerId != GS_NATIVE_PRIM_GS_NOP ){
			registers[ registerId ] = ReadU64( state + offset );
		}
	}
	return 1;
}

extern "C" int GS_NativePrimTextureStateFind( unsigned char const state[
	GS_NATIVE_PRIM_TEXTURE_STATE_BYTES ], unsigned int register_id,
	unsigned long long *value )
{
	if( !Validate( state ) || value == nullptr ||
		!IsSupportedContext1Register( register_id ) ||
		register_id == GS_NATIVE_PRIM_GS_NOP ) return 0;
	for( unsigned int index = 0;
		index < GS_NATIVE_PRIM_TEXTURE_RECORD_COUNT; index++ ){
		unsigned int const offset = GS_NATIVE_PRIM_TEXTURE_RECORD_FIRST +
		index * RecordBytes;
		if( ReadU64( state + offset + 8u ) == register_id ){
			*value = ReadU64( state + offset );
			return 1;
		}
	}
	return 0;
}
