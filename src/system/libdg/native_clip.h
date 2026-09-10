#ifndef __GS_NATIVE_CLIP_H__
#define __GS_NATIVE_CLIP_H__

#include "../../include/mgs_type.h"
#include <math.h>

typedef struct _GS_NATIVE_CLIP_FLAGS {
	u_int andFlags ;
	u_int orFlags ;
} GS_NATIVE_CLIP_FLAGS ;

#define GS_NATIVE_CLIP_RAW_MASK		0x0fc0u
#define GS_NATIVE_CLIP_GUARD_MASK		0x003fu
#define GS_NATIVE_EVM_BOUND_INSIDE	0u
#define GS_NATIVE_EVM_BOUND_MIXED		1u
#define GS_NATIVE_EVM_BOUND_OUTSIDE	2u
#define GS_NATIVE_EVM_BOUND_NEUTRAL	3u

static inline void GS_NativeMulMatrix( FMATRIX *out, FMATRIX const *left,
	FMATRIX const *right )
{
	FMATRIX result ;
	int row, lane ;

	for( row = 0 ; row < 4 ; row++ ){
		for( lane = 0 ; lane < 4 ; lane++ ){
			result.m[ row ][ lane ] =
				left->m[ 0 ][ lane ] * right->m[ row ][ 0 ] +
				left->m[ 1 ][ lane ] * right->m[ row ][ 1 ] +
				left->m[ 2 ][ lane ] * right->m[ row ][ 2 ] +
				left->m[ 3 ][ lane ] * right->m[ row ][ 3 ] ;
		}
	}
	*out = result ;
}

static inline FVECTOR GS_NativeTransformPoint( FMATRIX const *matrix,
	FVECTOR const *point )
{
	FVECTOR result ;
	float const *value ;
	int lane ;

	value = &point->vx ;
	for( lane = 0 ; lane < 4 ; lane++ ){
		( &result.vx )[ lane ] =
			matrix->m[ 0 ][ lane ] * value[ 0 ] +
			matrix->m[ 1 ][ lane ] * value[ 1 ] +
			matrix->m[ 2 ][ lane ] * value[ 2 ] +
			matrix->m[ 3 ][ lane ] * value[ 3 ] ;
	}
	return result ;
}

static inline GS_NATIVE_CLIP_FLAGS GS_NativeClassifyAabb(
	FMATRIX const *matrix, FVECTOR const *aabbMin, FVECTOR const *aabbMax,
	FVECTOR const *scale )
{
	FVECTOR corners[ 8 ] ;
	FVECTOR scaled ;
	GS_NATIVE_CLIP_FLAGS result ;
	float positiveW, negativeW ;
	u_int flags ;
	int i ;

	result.andFlags = 0x00000fff ;
	result.orFlags = 0 ;
	for( i = 0 ; i < 8 ; i++ ){
		corners[ i ].vx = ( i & 1 ) ? aabbMax->vx : aabbMin->vx ;
		corners[ i ].vy = ( i & 2 ) ? aabbMax->vy : aabbMin->vy ;
		corners[ i ].vz = ( i & 4 ) ? aabbMax->vz : aabbMin->vz ;
		corners[ i ].vw = 1.0f ;
		corners[ i ] = GS_NativeTransformPoint( matrix, &corners[ i ] ) ;

		positiveW = fabsf( corners[ i ].vw ) ;
		negativeW = -positiveW ;
		flags = 0 ;
		if( corners[ i ].vx > positiveW ) flags |= 64 ;
		if( corners[ i ].vy > positiveW ) flags |= 256 ;
		if( corners[ i ].vz > positiveW ) flags |= 1024 ;
		if( corners[ i ].vx < negativeW ) flags |= 128 ;
		if( corners[ i ].vy < negativeW ) flags |= 512 ;
		if( corners[ i ].vz < negativeW ) flags |= 2048 ;

		scaled.vx = corners[ i ].vx * scale->vx ;
		scaled.vy = corners[ i ].vy * scale->vy ;
		scaled.vz = corners[ i ].vz * scale->vz ;
		scaled.vw = corners[ i ].vw * scale->vw ;
		positiveW = fabsf( scaled.vw ) ;
		negativeW = -positiveW ;
		if( scaled.vx > positiveW ) flags |= 1 ;
		if( scaled.vy > positiveW ) flags |= 4 ;
		if( scaled.vz > positiveW ) flags |= 16 ;
		if( scaled.vx < negativeW ) flags |= 2 ;
		if( scaled.vy < negativeW ) flags |= 8 ;
		if( scaled.vz < negativeW ) flags |= 32 ;

		result.andFlags &= flags ;
		result.orFlags |= flags ;
	}
	return result ;
}

static inline GS_NATIVE_CLIP_FLAGS GS_NativeClassifyAabbScaleBias(
	FMATRIX const *matrix, FVECTOR const *aabbMin, FVECTOR const *aabbMax,
	FVECTOR const *scale, FVECTOR const *bias )
{
	FVECTOR corner, scaled ;
	GS_NATIVE_CLIP_FLAGS result ;
	float positiveW, negativeW ;
	u_int flags ;
	int i ;

	result.andFlags = 0x00000fff ;
	result.orFlags = 0 ;
	for( i = 0 ; i < 8 ; i++ ){
		corner.vx = ( i & 1 ) ? aabbMax->vx : aabbMin->vx ;
		corner.vy = ( i & 2 ) ? aabbMax->vy : aabbMin->vy ;
		corner.vz = ( i & 4 ) ? aabbMax->vz : aabbMin->vz ;
		corner.vw = 1.0f ;
		corner = GS_NativeTransformPoint( matrix, &corner ) ;

		positiveW = fabsf( corner.vw ) ;
		negativeW = -positiveW ;
		flags = 0 ;
		if( corner.vx > positiveW ) flags |= 64 ;
		if( corner.vy > positiveW ) flags |= 256 ;
		if( corner.vz > positiveW ) flags |= 1024 ;
		if( corner.vx < negativeW ) flags |= 128 ;
		if( corner.vy < negativeW ) flags |= 512 ;
		if( corner.vz < negativeW ) flags |= 2048 ;

		scaled.vx = corner.vx * scale->vx + bias->vx ;
		scaled.vy = corner.vy * scale->vy + bias->vy ;
		scaled.vz = corner.vz * scale->vz + bias->vz ;
		scaled.vw = corner.vw * scale->vw + bias->vw ;
		positiveW = fabsf( scaled.vw ) ;
		negativeW = -positiveW ;
		if( scaled.vx > positiveW ) flags |= 1 ;
		if( scaled.vy > positiveW ) flags |= 4 ;
		if( scaled.vz > positiveW ) flags |= 16 ;
		if( scaled.vx < negativeW ) flags |= 2 ;
		if( scaled.vy < negativeW ) flags |= 8 ;
		if( scaled.vz < negativeW ) flags |= 32 ;

		result.andFlags &= flags ;
		result.orFlags |= flags ;
	}
	return result ;
}

static inline u_int GS_NativeMakeEvmBoundMode( GS_NATIVE_CLIP_FLAGS flags )
{
	if( flags.andFlags & GS_NATIVE_CLIP_RAW_MASK ){
		return ( flags.orFlags & GS_NATIVE_CLIP_GUARD_MASK ) ?
			GS_NATIVE_EVM_BOUND_OUTSIDE : GS_NATIVE_EVM_BOUND_NEUTRAL ;
	}
	return ( flags.orFlags & GS_NATIVE_CLIP_GUARD_MASK ) ?
		GS_NATIVE_EVM_BOUND_MIXED : GS_NATIVE_EVM_BOUND_INSIDE ;
}

static inline u_int GS_NativeMakeCullCode( GS_NATIVE_CLIP_FLAGS flags )
{
	u_int result ;

	result = 0 ;
	if( flags.andFlags & 0x03c0 ) result = 0x04 ;
	if( flags.andFlags & 0x0c0f ) result |= 0x08 ;
	if( flags.orFlags & 0x0c0f ){
		result |= 0x10 ;
	}else if( flags.orFlags & 0x03c0 ){
		result |= 0x02 ;
	}else{
		result |= 0x03 ;
	}
	return result & 0xff ;
}

#endif
