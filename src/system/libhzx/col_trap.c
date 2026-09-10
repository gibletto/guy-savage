#include <math.h>
#include <stdint.h>
#include <string.h>
#include "mgs_type.h"
#include "libhzx.h"
#include "trap_data.h"
#include "../libgv/libgv.h"

static float	FastSin( float rad ) ;
static void		EvalAimPosition( COL_TRAP_FRAME *basis, FVECTOR *outPoint, float *phase ) ;
static void		COL_OrthonormalizeAimFrame( COL_TRAP_FRAME *frame ) ;

static __attribute__(( noinline, noclone, noipa )) float col_trap_sqrt( float value )
{
	value = sqrtf( value ) ;
	return value ;
}

static __attribute__(( noinline, noclone, noipa )) float col_trap_rsqrt( float value )
{
	return 1.0f / sqrtf( value ) ;
}

#define TRAP_LENSQ_EPSILON		1e-12f

#define TRAP_ATAN2_BIAS			0x1.921fb6p-1f
#define TRAP_PI					0x1.921fb6p+1f
#define TRAP_HALF_PI			0x1.921fb6p+0f

#define TRAP_OSC_SPEED			0x1.3a92a4p-12f
#define TRAP_INV_TWO_PI			0.15915494f
#define TRAP_TWO_PI				6.2831855f

#define TRAP_UNIT_SCALE			1.0f

static const float	SinCoeffs[ 5 ] = {
	1.0f, -0x1.555548p-3f, 0x1.110e7cp-7f, -0x1.9f643ep-13f, 2.601886990305502e-06f
} ;

static const float	Atan2Coeffs[ 8 ] = {
	0.9999993443489075f, -0.33329856395721436f, 0.19946447014808655f, -0.1390853375196457f,
	0x1.8aefbep-4f, -0.055909886956214905f, 0.021861229091882706f, -0x1.09afcep-8f
} ;

static const FMATRIX	IdentityMatrix = {{
	{ 1.0F, 0.0F, 0.0F, 0.0F },
	{ 0.0F, 1.0F, 0.0F, 0.0F },
	{ 0.0F, 0.0F, 1.0F, 0.0F },
	{ 0.0F, 0.0F, 0.0F, 1.0F },
}} ;

static COL_TRAP		DefaultTrap ;

COL_TRAP			*COL_CurrentTrap ;

void MT_BuildLocalOffsetFrame( FMATRIX *srcMatrix, FMATRIX *dstMatrix, FVECTOR *target )
{
	FVECTOR	delta ;

	*dstMatrix = *srcMatrix ;

	delta.vx = target->vx - srcMatrix->m[ 3 ][ 0 ] ;
	delta.vy = target->vy - srcMatrix->m[ 3 ][ 1 ] ;
	delta.vz = target->vz - srcMatrix->m[ 3 ][ 2 ] ;

	dstMatrix->m[ 3 ][ 0 ] = delta.vx * srcMatrix->m[ 0 ][ 0 ] + delta.vy * srcMatrix->m[ 0 ][ 1 ] + delta.vz * srcMatrix->m[ 0 ][ 2 ] ;
	dstMatrix->m[ 3 ][ 1 ] = delta.vx * srcMatrix->m[ 1 ][ 0 ] + delta.vy * srcMatrix->m[ 1 ][ 1 ] + delta.vz * srcMatrix->m[ 1 ][ 2 ] ;
	dstMatrix->m[ 3 ][ 2 ] = delta.vx * srcMatrix->m[ 2 ][ 0 ] + delta.vy * srcMatrix->m[ 2 ][ 1 ] + delta.vz * srcMatrix->m[ 2 ][ 2 ] ;
	dstMatrix->m[ 3 ][ 3 ] = 1.0f ;
}

void MT_OrthonormalizeBasis( FMATRIX *matrix )
{
	float	lenSq, invLen ;

	lenSq = matrix->m[ 1 ][ 0 ] * matrix->m[ 1 ][ 0 ] + matrix->m[ 1 ][ 1 ] * matrix->m[ 1 ][ 1 ] + matrix->m[ 1 ][ 2 ] * matrix->m[ 1 ][ 2 ] ;
	if( lenSq > TRAP_LENSQ_EPSILON ){
		invLen = col_trap_rsqrt( lenSq ) ;
		matrix->m[ 1 ][ 0 ] *= invLen ;
		matrix->m[ 1 ][ 1 ] *= invLen ;
		matrix->m[ 1 ][ 2 ] *= invLen ;
		matrix->m[ 1 ][ 3 ] *= invLen ;
	}

	matrix->m[ 0 ][ 3 ] = matrix->m[ 1 ][ 3 ] ;

	matrix->m[ 0 ][ 0 ] = matrix->m[ 1 ][ 1 ] * matrix->m[ 2 ][ 2 ] - matrix->m[ 1 ][ 2 ] * matrix->m[ 2 ][ 1 ] ;
	matrix->m[ 0 ][ 1 ] = matrix->m[ 1 ][ 2 ] * matrix->m[ 2 ][ 0 ] - matrix->m[ 1 ][ 0 ] * matrix->m[ 2 ][ 2 ] ;
	matrix->m[ 0 ][ 2 ] = matrix->m[ 1 ][ 0 ] * matrix->m[ 2 ][ 1 ] - matrix->m[ 1 ][ 1 ] * matrix->m[ 2 ][ 0 ] ;

	lenSq = matrix->m[ 0 ][ 0 ] * matrix->m[ 0 ][ 0 ] + matrix->m[ 0 ][ 1 ] * matrix->m[ 0 ][ 1 ] + matrix->m[ 0 ][ 2 ] * matrix->m[ 0 ][ 2 ] ;
	if( lenSq > TRAP_LENSQ_EPSILON ){
		invLen = col_trap_rsqrt( lenSq ) ;
		matrix->m[ 0 ][ 0 ] *= invLen ;
		matrix->m[ 0 ][ 1 ] *= invLen ;
		matrix->m[ 0 ][ 2 ] *= invLen ;
		matrix->m[ 0 ][ 3 ] *= invLen ;
	}

	matrix->m[ 2 ][ 3 ] = matrix->m[ 0 ][ 3 ] ;

	matrix->m[ 2 ][ 0 ] = matrix->m[ 0 ][ 1 ] * matrix->m[ 1 ][ 2 ] - matrix->m[ 0 ][ 2 ] * matrix->m[ 1 ][ 1 ] ;
	matrix->m[ 2 ][ 1 ] = matrix->m[ 0 ][ 2 ] * matrix->m[ 1 ][ 0 ] - matrix->m[ 0 ][ 0 ] * matrix->m[ 1 ][ 2 ] ;
	matrix->m[ 2 ][ 2 ] = matrix->m[ 0 ][ 0 ] * matrix->m[ 1 ][ 1 ] - matrix->m[ 0 ][ 1 ] * matrix->m[ 1 ][ 0 ] ;

	lenSq = matrix->m[ 2 ][ 0 ] * matrix->m[ 2 ][ 0 ] + matrix->m[ 2 ][ 1 ] * matrix->m[ 2 ][ 1 ] + matrix->m[ 2 ][ 2 ] * matrix->m[ 2 ][ 2 ] ;
	if( lenSq > TRAP_LENSQ_EPSILON ){
		invLen = col_trap_rsqrt( lenSq ) ;
		matrix->m[ 2 ][ 0 ] *= invLen ;
		matrix->m[ 2 ][ 1 ] *= invLen ;
		matrix->m[ 2 ][ 2 ] *= invLen ;
		matrix->m[ 2 ][ 3 ] *= invLen ;
	}
}

void COL_BuildTrapAimFrame( COL_TRAP_FRAME *frame, FMATRIX *out, FVECTOR *target )
{
	FVECTOR	delta ;
	float	proj, len, invLen ;
	float	x, z, ratio, ratio2, ratio3, ratio4, ratio5, ratio11, angle ;
	int		flags ;

	delta.vx = target->vx - frame->matrix.m[ 3 ][ 0 ] ;
	delta.vy = target->vy - frame->matrix.m[ 3 ][ 1 ] ;
	delta.vz = target->vz - frame->matrix.m[ 3 ][ 2 ] ;
	delta.vw = target->vw - frame->matrix.m[ 3 ][ 3 ] ;

	proj = delta.vx * frame->matrix.m[ 0 ][ 0 ] + delta.vy * frame->matrix.m[ 0 ][ 1 ] + delta.vz * frame->matrix.m[ 0 ][ 2 ] ;
	out->m[ 3 ][ 0 ] = proj ;

	delta.vx -= frame->matrix.m[ 0 ][ 0 ] * proj ;
	delta.vy -= frame->matrix.m[ 0 ][ 1 ] * proj ;
	delta.vz -= frame->matrix.m[ 0 ][ 2 ] * proj ;

	len = col_trap_sqrt( delta.vx * delta.vx + delta.vy * delta.vy + delta.vz * delta.vz ) ;
	invLen = 1.0f / len ;
	delta.vx *= invLen ;
	delta.vy *= invLen ;
	delta.vz *= invLen ;

	out->m[ 0 ][ 0 ] = frame->matrix.m[ 0 ][ 0 ] ;
	out->m[ 0 ][ 1 ] = frame->matrix.m[ 0 ][ 1 ] ;
	out->m[ 0 ][ 2 ] = frame->matrix.m[ 0 ][ 2 ] ;
	out->m[ 0 ][ 3 ] = frame->matrix.m[ 0 ][ 3 ] ;

	out->m[ 1 ][ 0 ] = -delta.vx ;
	out->m[ 1 ][ 1 ] = -delta.vy ;
	out->m[ 1 ][ 2 ] = -delta.vz ;
	out->m[ 1 ][ 3 ] = delta.vw ;

	out->m[ 2 ][ 0 ] = out->m[ 0 ][ 1 ] * out->m[ 1 ][ 2 ] - out->m[ 0 ][ 2 ] * out->m[ 1 ][ 1 ] ;
	out->m[ 2 ][ 1 ] = out->m[ 0 ][ 2 ] * out->m[ 1 ][ 0 ] - out->m[ 0 ][ 0 ] * out->m[ 1 ][ 2 ] ;
	out->m[ 2 ][ 2 ] = out->m[ 0 ][ 0 ] * out->m[ 1 ][ 1 ] - out->m[ 0 ][ 1 ] * out->m[ 1 ][ 0 ] ;
	out->m[ 2 ][ 3 ] = out->m[ 0 ][ 3 ] ;

	out->m[ 3 ][ 1 ] = frame->extent - len ;

	x =  ( frame->matrix.m[ 2 ][ 0 ] * delta.vx + frame->matrix.m[ 2 ][ 1 ] * delta.vy + frame->matrix.m[ 2 ][ 2 ] * delta.vz ) ;
	z = -( frame->matrix.m[ 1 ][ 0 ] * delta.vx + frame->matrix.m[ 1 ][ 1 ] * delta.vy + frame->matrix.m[ 1 ][ 2 ] * delta.vz ) ;

	flags = 0 ;
	if( x < 0.0f ){
		x = -x ;
		flags |= 1 ;
	}
	if( z < 0.0f ){
		z = -z ;
		flags |= 2 ;
	}
	if( z < x ){
		ratio = ( z - x ) / ( x + z ) ;
		flags |= 4 ;
	}else{
		ratio = ( x - z ) / ( x + z ) ;
	}

	ratio2  = ratio * ratio ;
	ratio3  = ratio * ratio2 ;
	ratio4  = ratio3 * ratio ;
	ratio5  = ratio2 * ratio3 ;
	ratio11 = ratio2 * ratio5 * ratio4 ;

	angle = TRAP_ATAN2_BIAS
		+ ratio            * Atan2Coeffs[ 0 ]
		+ ratio3           * Atan2Coeffs[ 1 ]
		+ ratio5           * Atan2Coeffs[ 2 ]
		+ ratio5 * ratio2  * Atan2Coeffs[ 3 ]
		+ ratio5 * ratio4  * Atan2Coeffs[ 4 ]
		+ ratio11          * Atan2Coeffs[ 5 ]
		+ ratio11 * ratio2 * Atan2Coeffs[ 6 ]
		+ ratio11 * ratio4 * Atan2Coeffs[ 7 ] ;

	if( flags & 4 )	angle = TRAP_HALF_PI - angle ;
	if( flags & 2 )	angle = TRAP_PI - angle ;
	if( flags & 1 )	angle = -angle ;

	out->m[ 3 ][ 2 ] = angle * frame->extent ;
}

static float FastSin( float rad )
{
	float	r, r2, r5, r7 ;

	r = rad ;
	if( ( rad < 0.0f ? -rad : rad ) > TRAP_HALF_PI ){
		r = ( rad < 0.0f ) ? ( -rad - TRAP_PI ) : ( TRAP_PI - rad ) ;
	}

	r2 = r * r ;
	r5 = r * r2 * r2 ;
	r7 = r5 * r2 ;

	return	r7 * r2 * SinCoeffs[ 4 ] + r7 * SinCoeffs[ 3 ] + r5 * SinCoeffs[ 2 ] + r * r2 * SinCoeffs[ 1 ] + r * SinCoeffs[ 0 ] ;
}

static void COL_OrthonormalizeAimFrame( COL_TRAP_FRAME *frame )
{
	FVECTOR	translation ;
	float	lenSq, invLen ;

	translation.vx = frame->matrix.m[ 3 ][ 0 ] ;
	translation.vy = frame->matrix.m[ 3 ][ 1 ] ;
	translation.vz = frame->matrix.m[ 3 ][ 2 ] ;
	translation.vw = frame->matrix.m[ 3 ][ 3 ] ;

	frame->matrix.m[ 1 ][ 0 ] = translation.vx ;
	frame->matrix.m[ 1 ][ 1 ] = translation.vy ;
	frame->matrix.m[ 1 ][ 2 ] = translation.vz ;
	frame->matrix.m[ 1 ][ 3 ] = translation.vw ;

	if( frame->matrix.m[ 1 ][ 0 ] == 0.0f && frame->matrix.m[ 1 ][ 1 ] == 0.0f && frame->matrix.m[ 1 ][ 2 ] == 0.0f ){
		frame->matrix.m[ 1 ][ 1 ] = 1.0f ;
	}

	frame->matrix.m[ 2 ][ 3 ] = frame->matrix.m[ 0 ][ 3 ] ;
	frame->matrix.m[ 2 ][ 0 ] = frame->matrix.m[ 0 ][ 1 ] * frame->matrix.m[ 1 ][ 2 ] - frame->matrix.m[ 0 ][ 2 ] * frame->matrix.m[ 1 ][ 1 ] ;
	frame->matrix.m[ 2 ][ 1 ] = frame->matrix.m[ 0 ][ 2 ] * frame->matrix.m[ 1 ][ 0 ] - frame->matrix.m[ 0 ][ 0 ] * frame->matrix.m[ 1 ][ 2 ] ;
	frame->matrix.m[ 2 ][ 2 ] = frame->matrix.m[ 0 ][ 0 ] * frame->matrix.m[ 1 ][ 1 ] - frame->matrix.m[ 0 ][ 1 ] * frame->matrix.m[ 1 ][ 0 ] ;

	lenSq = frame->matrix.m[ 2 ][ 0 ] * frame->matrix.m[ 2 ][ 0 ] + frame->matrix.m[ 2 ][ 1 ] * frame->matrix.m[ 2 ][ 1 ] + frame->matrix.m[ 2 ][ 2 ] * frame->matrix.m[ 2 ][ 2 ] ;
	if( lenSq > TRAP_LENSQ_EPSILON ){
		invLen = col_trap_rsqrt( lenSq ) ;
		frame->matrix.m[ 2 ][ 0 ] *= invLen ;
		frame->matrix.m[ 2 ][ 1 ] *= invLen ;
		frame->matrix.m[ 2 ][ 2 ] *= invLen ;
		frame->matrix.m[ 2 ][ 3 ] *= invLen ;
	}

	frame->matrix.m[ 1 ][ 3 ] = frame->matrix.m[ 2 ][ 3 ] ;
	frame->matrix.m[ 1 ][ 0 ] = frame->matrix.m[ 2 ][ 1 ] * frame->matrix.m[ 0 ][ 2 ] - frame->matrix.m[ 2 ][ 2 ] * frame->matrix.m[ 0 ][ 1 ] ;
	frame->matrix.m[ 1 ][ 1 ] = frame->matrix.m[ 2 ][ 2 ] * frame->matrix.m[ 0 ][ 0 ] - frame->matrix.m[ 2 ][ 0 ] * frame->matrix.m[ 0 ][ 2 ] ;
	frame->matrix.m[ 1 ][ 2 ] = frame->matrix.m[ 2 ][ 0 ] * frame->matrix.m[ 0 ][ 1 ] - frame->matrix.m[ 2 ][ 1 ] * frame->matrix.m[ 0 ][ 0 ] ;

	lenSq = frame->matrix.m[ 1 ][ 0 ] * frame->matrix.m[ 1 ][ 0 ] + frame->matrix.m[ 1 ][ 1 ] * frame->matrix.m[ 1 ][ 1 ] + frame->matrix.m[ 1 ][ 2 ] * frame->matrix.m[ 1 ][ 2 ] ;
	if( lenSq > TRAP_LENSQ_EPSILON ){
		invLen = col_trap_rsqrt( lenSq ) ;
		frame->matrix.m[ 1 ][ 0 ] *= invLen ;
		frame->matrix.m[ 1 ][ 1 ] *= invLen ;
		frame->matrix.m[ 1 ][ 2 ] *= invLen ;
		frame->matrix.m[ 1 ][ 3 ] *= invLen ;
	}

	frame->extent = translation.vx * frame->matrix.m[ 1 ][ 0 ] + translation.vy * frame->matrix.m[ 1 ][ 1 ] + translation.vz * frame->matrix.m[ 1 ][ 2 ] ;
}

void COL_BuildOscillationFrame( COL_TRAP_FRAME *frame, FMATRIX *outMatrix, float *phase )
{
	float	angle, sinA, cosA ;

	( void )frame ;
	angle = ( phase[ 0 ] + phase[ 2 ] ) * TRAP_OSC_SPEED ;
	angle = angle - ( float )( int )( ( angle + TRAP_PI ) * TRAP_INV_TWO_PI ) * TRAP_TWO_PI ;

	sinA = FastSin( angle ) ;
	cosA = FastSin( TRAP_HALF_PI - angle ) ;

	outMatrix->m[ 0 ][ 0 ] = cosA ;
	outMatrix->m[ 0 ][ 1 ] = sinA ;
	outMatrix->m[ 0 ][ 2 ] = 0.0f ;
	outMatrix->m[ 0 ][ 3 ] = 0.0f ;

	outMatrix->m[ 1 ][ 0 ] = -sinA ;
	outMatrix->m[ 1 ][ 1 ] = cosA ;
	outMatrix->m[ 1 ][ 2 ] = 0.0f ;
	outMatrix->m[ 1 ][ 3 ] = 0.0f ;

	outMatrix->m[ 2 ][ 0 ] = 0.0f ;
	outMatrix->m[ 2 ][ 1 ] = 0.0f ;
	outMatrix->m[ 2 ][ 2 ] = 1.0f ;
	outMatrix->m[ 2 ][ 3 ] = 0.0f ;

	outMatrix->m[ 3 ][ 0 ] = phase[ 0 ] ;
	outMatrix->m[ 3 ][ 1 ] = phase[ 1 ] ;
	outMatrix->m[ 3 ][ 2 ] = phase[ 2 ] ;
	outMatrix->m[ 3 ][ 3 ] = 1.0f ;
}

void MT_OrthonormalizeFrame( COL_TRAP_FRAME *frame )
{
	FVECTOR	translation ;
	float	lenSq, invLen ;

	translation.vx = frame->matrix.m[ 3 ][ 0 ] ;
	translation.vy = frame->matrix.m[ 3 ][ 1 ] ;
	translation.vz = frame->matrix.m[ 3 ][ 2 ] ;
	translation.vw = frame->matrix.m[ 3 ][ 3 ] ;

	frame->matrix.m[ 1 ][ 0 ] = translation.vx ;
	frame->matrix.m[ 1 ][ 1 ] = translation.vy ;
	frame->matrix.m[ 1 ][ 2 ] = translation.vz ;
	frame->matrix.m[ 1 ][ 3 ] = translation.vw ;

	if( frame->matrix.m[ 1 ][ 0 ] == 0.0f && frame->matrix.m[ 1 ][ 1 ] == 0.0f && frame->matrix.m[ 1 ][ 2 ] == 0.0f ){
		frame->matrix.m[ 1 ][ 1 ] = 1.0f ;
	}

	frame->matrix.m[ 2 ][ 3 ] = frame->matrix.m[ 0 ][ 3 ] ;

	frame->matrix.m[ 2 ][ 0 ] = frame->matrix.m[ 0 ][ 1 ] * frame->matrix.m[ 1 ][ 2 ] - frame->matrix.m[ 0 ][ 2 ] * frame->matrix.m[ 1 ][ 1 ] ;
	frame->matrix.m[ 2 ][ 1 ] = frame->matrix.m[ 0 ][ 2 ] * frame->matrix.m[ 1 ][ 0 ] - frame->matrix.m[ 0 ][ 0 ] * frame->matrix.m[ 1 ][ 2 ] ;
	frame->matrix.m[ 2 ][ 2 ] = frame->matrix.m[ 0 ][ 0 ] * frame->matrix.m[ 1 ][ 1 ] - frame->matrix.m[ 0 ][ 1 ] * frame->matrix.m[ 1 ][ 0 ] ;

	lenSq = frame->matrix.m[ 2 ][ 0 ] * frame->matrix.m[ 2 ][ 0 ] + frame->matrix.m[ 2 ][ 1 ] * frame->matrix.m[ 2 ][ 1 ] + frame->matrix.m[ 2 ][ 2 ] * frame->matrix.m[ 2 ][ 2 ] ;
	if( lenSq > TRAP_LENSQ_EPSILON ){
		invLen = col_trap_rsqrt( lenSq ) ;
		frame->matrix.m[ 2 ][ 0 ] *= invLen ;
		frame->matrix.m[ 2 ][ 1 ] *= invLen ;
		frame->matrix.m[ 2 ][ 2 ] *= invLen ;
		frame->matrix.m[ 2 ][ 3 ] *= invLen ;
	}

	frame->matrix.m[ 1 ][ 3 ] = frame->matrix.m[ 2 ][ 3 ] ;

	frame->matrix.m[ 1 ][ 0 ] = frame->matrix.m[ 2 ][ 1 ] * frame->matrix.m[ 0 ][ 2 ] - frame->matrix.m[ 2 ][ 2 ] * frame->matrix.m[ 0 ][ 1 ] ;
	frame->matrix.m[ 1 ][ 1 ] = frame->matrix.m[ 2 ][ 2 ] * frame->matrix.m[ 0 ][ 0 ] - frame->matrix.m[ 2 ][ 0 ] * frame->matrix.m[ 0 ][ 2 ] ;
	frame->matrix.m[ 1 ][ 2 ] = frame->matrix.m[ 2 ][ 0 ] * frame->matrix.m[ 0 ][ 1 ] - frame->matrix.m[ 2 ][ 1 ] * frame->matrix.m[ 0 ][ 0 ] ;

	lenSq = frame->matrix.m[ 1 ][ 0 ] * frame->matrix.m[ 1 ][ 0 ] + frame->matrix.m[ 1 ][ 1 ] * frame->matrix.m[ 1 ][ 1 ] + frame->matrix.m[ 1 ][ 2 ] * frame->matrix.m[ 1 ][ 2 ] ;
	if( lenSq > TRAP_LENSQ_EPSILON ){
		invLen = col_trap_rsqrt( lenSq ) ;
		frame->matrix.m[ 1 ][ 0 ] *= invLen ;
		frame->matrix.m[ 1 ][ 1 ] *= invLen ;
		frame->matrix.m[ 1 ][ 2 ] *= invLen ;
		frame->matrix.m[ 1 ][ 3 ] *= invLen ;
	}

	frame->extent = translation.vx * frame->matrix.m[ 1 ][ 0 ] + translation.vy * frame->matrix.m[ 1 ][ 1 ] + translation.vz * frame->matrix.m[ 1 ][ 2 ] ;
}

void COL_UpdateTrapMatrix( COL_TRAP *trap, FMATRIX *outMatrix, float *phase )
{
	switch( trap->type ){
	case COL_TRAP_TYPE_BASIS:
		MT_BuildLocalOffsetFrame( &trap->local, outMatrix, ( FVECTOR * )phase ) ;
		break ;
	case COL_TRAP_TYPE_AIM:
		COL_BuildTrapAimFrame( &trap->basis, outMatrix, ( FVECTOR * )phase ) ;
		break ;
	case COL_TRAP_TYPE_SWING:
		COL_BuildOscillationFrame( &trap->frame, outMatrix, phase ) ;
		break ;
	}

	outMatrix->m[ 0 ][ 3 ] = 0.0f ;
	outMatrix->m[ 1 ][ 3 ] = 0.0f ;
	outMatrix->m[ 2 ][ 3 ] = 0.0f ;
	outMatrix->m[ 3 ][ 3 ] = 1.0f ;
}

static void EvalAimPosition( COL_TRAP_FRAME *basis, FVECTOR *outPoint, float *phase )
{
	float	t, sinT, cosT, radius ;

	t = phase[ 2 ] / basis->extent ;
	sinT = FastSin( t ) ;
	cosT = FastSin( TRAP_HALF_PI - t ) ;

	radius = basis->extent - phase[ 1 ] ;

	outPoint->vx = ( basis->matrix.m[ 2 ][ 0 ] * sinT - basis->matrix.m[ 1 ][ 0 ] * cosT ) * radius + basis->matrix.m[ 0 ][ 0 ] * phase[ 0 ] + basis->matrix.m[ 3 ][ 0 ] ;
	outPoint->vy = ( basis->matrix.m[ 2 ][ 1 ] * sinT - basis->matrix.m[ 1 ][ 1 ] * cosT ) * radius + basis->matrix.m[ 0 ][ 1 ] * phase[ 0 ] + basis->matrix.m[ 3 ][ 1 ] ;
	outPoint->vz = ( basis->matrix.m[ 2 ][ 2 ] * sinT - basis->matrix.m[ 1 ][ 2 ] * cosT ) * radius + basis->matrix.m[ 0 ][ 2 ] * phase[ 0 ] + basis->matrix.m[ 3 ][ 2 ] ;
	outPoint->vw = 1.0f ;
}

void COL_EvalTrapPosition( COL_TRAP *trap, FVECTOR *outPoint, float *phase )
{
	switch( trap->type ){
	case COL_TRAP_TYPE_AIM:
		EvalAimPosition( &trap->basis, outPoint, phase ) ;
		break ;
	case COL_TRAP_TYPE_BASIS:
	case COL_TRAP_TYPE_SWING:
		*outPoint = *( FVECTOR * )phase ;
		break ;
	}
}

void COL_SetTrapFrame( COL_TRAP *trap, u_char type, FMATRIX *matrix )
{
	trap->type = type ;

	switch( type ){
	case COL_TRAP_TYPE_BASIS:
		trap->local = *matrix ;
		MT_OrthonormalizeBasis( &trap->local ) ;
		break ;
	case COL_TRAP_TYPE_AIM:
		trap->basis.matrix = *matrix ;
		COL_OrthonormalizeAimFrame( &trap->basis ) ;
		break ;
	case COL_TRAP_TYPE_SWING:
		trap->frame.matrix = *matrix ;
		MT_OrthonormalizeFrame( &trap->frame ) ;
		break ;
	}
}

void COL_ResetTrapFrame( void )
{
	COL_CurrentTrap->type = COL_TRAP_TYPE_BASIS ;
	COL_CurrentTrap->local = IdentityMatrix ;
	MT_OrthonormalizeBasis( &COL_CurrentTrap->local ) ;
}

void COL_SelectDefaultTrap( void )
{
	COL_CurrentTrap = &DefaultTrap ;
	COL_ResetTrapFrame() ;
}

void COL_SetDefaultTrapIdentity( void )
{
	FMATRIX	identity ;

	identity = IdentityMatrix ;
	COL_SetTrapFrame( COL_CurrentTrap, COL_TRAP_TYPE_SWING, &identity ) ;
}

static int TrapDataRangeValid(u_int offset, u_int count, size_t stride, u_int size)
{
	if (count == 0) return 1;
	return offset >= sizeof(HZD_TRAP_HEADER_DISK) && offset <= size &&
		(offset & 15) == 0 && count <= (size - offset) / stride;
}

static u_int TrapWord(HZD_TRAP_U32_DISK field)
{
	const u_char *data=field.bytes;
	return data[0] | ((u_int)data[1] << 8) | ((u_int)data[2] << 16) | ((u_int)data[3] << 24);
}

static u_short TrapHalf(HZD_TRAP_U16_DISK field)
{
	const u_char *data=field.bytes;
	return (u_short)(data[0] | ((u_int)data[1] << 8));
}

static void TrapVector(FVECTOR *vector, const HZD_TRAP_VECTOR_DISK *data)
{
	u_int index, bits;
	for(index=0;index<4;++index){
		bits=TrapWord(data->component[index]);
		memcpy(&vector->component[index],&bits,sizeof(bits));
	}
}

HZD_TRAP_RESOURCE *HZD_ImportTrapDefs(const void *source,u_int size)
{
	const u_char *data=source;
	u_int pointOffset,trapOffset,index;
	u_short pointCount,trapCount;
	size_t offset,total;
	HZD_TRAP_RESOURCE *resource;
	DEF_TRP_POINT *points;
	HZD_TRAP_GEOMETRY *geometry;
	HZD_HAZARD_VOL *volumes;
	HZD_TRAP_HEADER_DISK header;
	if(data==NULL || ((uintptr_t)data&15)!=0 || size<sizeof(header))return NULL;
	memcpy(&header,data,sizeof(header));
	if(TrapHalf(header.version)!=1)return NULL;
	trapCount=TrapHalf(header.trapCount);pointCount=TrapHalf(header.pointCount);
	pointOffset=TrapWord(header.pointsOffset);trapOffset=TrapWord(header.trapsOffset);
	if(!TrapDataRangeValid(pointOffset,pointCount,sizeof(HZD_TRAP_POINT_DISK),size) ||
		!TrapDataRangeValid(trapOffset,trapCount,sizeof(HZD_TRAP_ENTRY_DISK),size))return NULL;
	if(pointCount && trapCount && pointOffset<trapOffset+(size_t)trapCount*sizeof(HZD_TRAP_ENTRY_DISK) &&
		trapOffset<pointOffset+(size_t)pointCount*sizeof(HZD_TRAP_POINT_DISK))return NULL;
	offset=(sizeof(*resource)+15)&~(size_t)15;
	total=offset+(size_t)pointCount*sizeof(*points)+(size_t)trapCount*(sizeof(*geometry)+sizeof(*volumes));
	if(total>UINT32_MAX)return NULL;
	resource=MEM_Alloc((u_int)total,2,16);
	if(resource==NULL)return NULL;
	memset(resource,0,total);
	points=(DEF_TRP_POINT*)((u_char*)resource+offset);
	geometry=(HZD_TRAP_GEOMETRY*)(points+pointCount);
	volumes=(HZD_HAZARD_VOL*)(geometry+trapCount);
	resource->references=1;resource->source=source;resource->sourceSize=size;
	resource->reservedHeader=TrapHalf(header.reserved);
	resource->registry.n_trap=trapCount;resource->registry.n_point=pointCount;
	resource->registry.point=pointCount?points:NULL;
	resource->registry.trap=trapCount?volumes:NULL;
	for(index=0;index<pointCount;++index){
		HZD_TRAP_POINT_DISK point;
		memcpy(&point,data+pointOffset+(size_t)index*sizeof(point),sizeof(point));
		TrapVector(&points[index].pos,&point.position);
		TrapVector(&points[index].reserved10,&point.opaque);
		points[index].pos.vx*=TRAP_UNIT_SCALE;points[index].pos.vy*=TRAP_UNIT_SCALE;points[index].pos.vz*=TRAP_UNIT_SCALE;
	}
	for(index=0;index<trapCount;++index){
		HZD_TRAP_ENTRY_DISK entry;
		memcpy(&entry,data+trapOffset+(size_t)index*sizeof(entry),sizeof(entry));
		TrapVector(&geometry[index].bmin,&entry.bmin);TrapVector(&geometry[index].bmax,&entry.bmax);
		geometry[index].bmin.vx*=TRAP_UNIT_SCALE;geometry[index].bmin.vy*=TRAP_UNIT_SCALE;geometry[index].bmin.vz*=TRAP_UNIT_SCALE;
		geometry[index].bmax.vx*=TRAP_UNIT_SCALE;geometry[index].bmax.vy*=TRAP_UNIT_SCALE;geometry[index].bmax.vz*=TRAP_UNIT_SCALE;
		{u_int bits=TrapWord(entry.nameHash);memcpy(&geometry[index].name_hash,&bits,sizeof(bits));}
		geometry[index].flags=TrapWord(entry.flags);
		geometry[index].opaque[0]=TrapWord(entry.opaque[0]);geometry[index].opaque[1]=TrapWord(entry.opaque[1]);
		volumes[index].geometry=&geometry[index];volumes[index].flags=geometry[index].flags;
	}
	MEM_LockBlock(resource);
	return resource;
}

void HZD_RetainTrapResource(HZD_TRAP_RESOURCE *resource)
{
	if(resource!=NULL)++resource->references;
}

void HZD_ReleaseTrapResource(HZD_TRAP_RESOURCE *resource)
{
	if(resource!=NULL && --resource->references==0){MEM_UnlockBlock(resource);MEM_Free(resource);}
}

const HZD_HAZARD_REG *HZD_TrapRegistry(const HZD_TRAP_RESOURCE *resource)
{
	return resource?&resource->registry:NULL;
}

static void TrapRetain(void *owner){HZD_RetainTrapResource(owner);}
static void TrapRelease(void *owner){HZD_ReleaseTrapResource(owner);}

HZD_TRAP_RESOURCE *HZD_GetTrapResource(u_int key)
{
	return FS_GetResourceAttachment((key&0x00ffffffU)|0x1a000000U);
}

int HZD_LoadTrapResource(const void *data,u_int id,int mode,u_int size,FS_RESOURCE_OWNER *owner)
{
	HZD_TRAP_RESOURCE *resource=HZD_GetTrapResource(id);
	(void)mode;
	if(resource!=NULL && resource->source==data && resource->sourceSize==size)HZD_RetainTrapResource(resource);
	else resource=HZD_ImportTrapDefs(data,size);
	if(resource==NULL)return -1;
	*owner=(FS_RESOURCE_OWNER){resource,TrapRetain,TrapRelease};
	return 1;
}
