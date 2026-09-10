#ifndef __MGS00_PLAYER_EFFECT_MATH_H__
#define __MGS00_PLAYER_EFFECT_MATH_H__

#include "character_common.h"
#include "stage_math.h"
#include "../../system/libsnd/libsnd.h"

#include <math.h>
#include "mgs_mathf.h"

/* The vector, buffer and random helpers every one of the player's cosmetic
   actors uses - trail, blade, chain ribbon, fog, shadow, blood.  They were
   private to player.c under a "trail_" prefix that only ever named the first
   caller.  They stay static in the header rather than becoming one extern
   definition: on 32-bit x86 that keeps them inlinable exactly as before, and
   the gameplay comparator sees the last bit of every float they touch.
   MGS00_PlayerFxRandom steps the shared stage seed, so the draw order across
   these actors is the one sequence it has always been. */

#define MGS00_PLAYER_FOG_PI		3.1415927F
#define MGS00_PLAYER_FOG_HALF_PI	1.5707964F
#define MGS00_PLAYER_FX_EPSILON		1.0e-6F
#define MGS00_PLAYER_FX_EPSILON_SQ	1.0e-12F

static int MGS00_PlayerFxBufferIndex( GS_MESH_PART *part )
{
	return part->bufferClock ;
}

static void MGS00_PlayerFxSetBufferIndex( GS_MESH_PART *part, int index )
{
	part->bufferClock = index ;
}

static float MGS00_PlayerFxDot( FVECTOR const *left, FVECTOR const *right )
{
	return left->vx * right->vx + left->vy * right->vy +
		left->vz * right->vz ;
}

static void MGS00_PlayerFxScale( FVECTOR *dst, FVECTOR const *src, float scale )
{
	dst->vx = src->vx * scale ;
	dst->vy = src->vy * scale ;
	dst->vz = src->vz * scale ;
	dst->vw = src->vw * scale ;
}

static void MGS00_PlayerFxAdd( FVECTOR *dst, FVECTOR const *left,
	FVECTOR const *right )
{
	dst->vx = left->vx + right->vx ;
	dst->vy = left->vy + right->vy ;
	dst->vz = left->vz + right->vz ;
	dst->vw = left->vw + right->vw ;
}

static void MGS00_PlayerFxSubtract( FVECTOR *dst, FVECTOR const *left,
	FVECTOR const *right )
{
	dst->vx = left->vx - right->vx ;
	dst->vy = left->vy - right->vy ;
	dst->vz = left->vz - right->vz ;
	dst->vw = left->vw - right->vw ;
}

static void MGS00_PlayerFxCross( FVECTOR *dst, FVECTOR const *left,
	FVECTOR const *right )
{
	dst->vx = left->vy * right->vz - left->vz * right->vy ;
	dst->vy = left->vz * right->vx - left->vx * right->vz ;
	dst->vz = left->vx * right->vy - left->vy * right->vx ;
	dst->vw = left->vw ;
}

static void MGS00_PlayerFxNormalize( FVECTOR *vector )
{
	float	lengthSquared ;
	float	inverseLength ;

	if( fabsf( vector->vx ) < MGS00_PLAYER_FX_EPSILON &&
	    fabsf( vector->vy ) < MGS00_PLAYER_FX_EPSILON &&
	    fabsf( vector->vz ) < MGS00_PLAYER_FX_EPSILON ) return ;

	lengthSquared = MGS00_PlayerFxDot( vector, vector ) ;
	if( lengthSquared > MGS00_PLAYER_FX_EPSILON_SQ ){
		inverseLength = 1.0F / sqrtf( lengthSquared ) ;
		MGS00_PlayerFxScale( vector, vector, inverseLength ) ;
	}
}


static void MGS00_PlayerFxTransformDirection( FVECTOR *dst, FMATRIX const *matrix,
	FVECTOR const *src )
{
	dst->vx = matrix->m[ 0 ][ 0 ] * src->vx +
		matrix->m[ 1 ][ 0 ] * src->vy + matrix->m[ 2 ][ 0 ] * src->vz ;
	dst->vy = matrix->m[ 0 ][ 1 ] * src->vx +
		matrix->m[ 1 ][ 1 ] * src->vy + matrix->m[ 2 ][ 1 ] * src->vz ;
	dst->vz = matrix->m[ 0 ][ 2 ] * src->vx +
		matrix->m[ 1 ][ 2 ] * src->vy + matrix->m[ 2 ][ 2 ] * src->vz ;
	dst->vw = 1.0F ;
}

static void MGS00_PlayerFxTransformPoint( FVECTOR *dst, FMATRIX const *matrix,
	FVECTOR const *src )
{
	MGS00_PlayerFxTransformDirection( dst, matrix, src ) ;
	dst->vx += matrix->m[ 3 ][ 0 ] ;
	dst->vy += matrix->m[ 3 ][ 1 ] ;
	dst->vz += matrix->m[ 3 ][ 2 ] ;
	dst->vw = 1.0F ;
}

static u_int MGS00_PlayerFxRandom( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float MGS00_PlayerFxRandomUnit( void )
{
	union {
		u_int bits ;
		float value ;
	} random ;

	random.bits = ( MGS00_PlayerFxRandom() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float MGS00_PlayerFxRandomSigned( void )
{
	union {
		u_int bits ;
		float value ;
	} random ;

	random.bits = ( MGS00_PlayerFxRandom() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static float MGS00_PlayerFxSine( float value )
{
	float	value2, value3, value5, value7, value9 ;

	value2 = value * value ;
	value3 = value * value2 ;
	value5 = value3 * value2 ;
	value7 = value5 * value2 ;
	value9 = value7 * value2 ;
	return value + value3 * -0.16666657F +
		value5 * 0.0083330255F + value7 * -0.00019807414F +
		value9 * 2.601887E-06F ;
}

static int MGS00_PlayerFxFloatToInt( float value )
{
	return ( int )lrintf( value ) ;
}

static float MGS00_PlayerFxSineAngle( float angle )
{
	union {
		float	value ;
		u_int	bits ;
	} input ;
	float	value ;

	input.value = angle ;
	value = angle ;
	if( ( input.bits & 0x7fffffffU ) > 0x3fc90fdbU ){
		if( input.bits & 0x80000000U ){
			input.bits &= 0x7fffffffU ;
			value = input.value - MGS00_PLAYER_FOG_PI ;
		}else{
			value = MGS00_PLAYER_FOG_PI - angle ;
		}
	}
	return MGS00_PlayerFxSine( value ) ;
}

static float MGS00_PlayerFxCosineAngle( float angle )
{
	union {
		float	value ;
		u_int	bits ;
	} input ;

	input.value = angle ;
	if( input.bits & 0x80000000U ){
		return MGS00_PlayerFxSine(
			MGS00_PLAYER_FOG_HALF_PI + angle ) ;
	}
	return MGS00_PlayerFxSine(
		MGS00_PLAYER_FOG_HALF_PI - angle ) ;
}

static int MGS00_PlayerFxVectorIsZero( FVECTOR const *vector )
{
	return fabsf( vector->vx ) < MGS00_PLAYER_FX_EPSILON &&
		fabsf( vector->vy ) < MGS00_PLAYER_FX_EPSILON &&
		fabsf( vector->vz ) < MGS00_PLAYER_FX_EPSILON ;
}

#endif
