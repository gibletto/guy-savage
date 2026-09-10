#include <math.h>
#include "mgs_type.h"
#include "libmt.h"

static void vec3_normalize( FVECTOR *out, FVECTOR *in ) ;

static __attribute__(( noinline, noclone, noipa )) float MT_SafeSqrt( float value )
{
	value = sqrtf( value ) ;
	return value ;
}

static __attribute__(( noinline, noclone, noipa )) float MT_SafeInvSqrt( float value )
{
	return 1.0f / sqrtf( value ) ;
}

void MT_GetMatrixTranslation( FVECTOR *out, FMATRIX *matrix )
{
	out->vx = matrix->m[ 3 ][ 0 ] ;
	out->vy = matrix->m[ 3 ][ 1 ] ;
	out->vz = matrix->m[ 3 ][ 2 ] ;
	out->vw = matrix->m[ 3 ][ 3 ] ;
}

void MT_SetMatrixTranslation( FMATRIX *matrix, FVECTOR *translation )
{
	matrix->m[ 3 ][ 0 ] = translation->vx ;
	matrix->m[ 3 ][ 1 ] = translation->vy ;
	matrix->m[ 3 ][ 2 ] = translation->vz ;
}

int MT_PackedVec3Length( SVECTOR *packedVec )
{
	float	x, y, z;

	x = ( float )packedVec->vx;
	y = ( float )packedVec->vy;
	z = ( float )packedVec->vz;

	return ( int )sqrtf( x * x + y * y + z * z );
}

float MT_Vec3Length( FVECTOR *v )
{
	return MT_SafeSqrt( v->vx * v->vx + v->vy * v->vy + v->vz * v->vz );
}

float MT_VecSubToLength( FVECTOR *a, FVECTOR *b )
{
	FVECTOR	diff;

	diff.vx = a->vx - b->vx;
	diff.vy = a->vy - b->vy;
	diff.vz = a->vz - b->vz;
	diff.vw = a->vw - b->vw;

	return MT_Vec3Length( &diff );
}

void MT_VecNormalizeScale( float scale, FVECTOR *in, FVECTOR *out )
{
	float		lensq;
	float		rlen;
	FVECTOR		tmp;

	lensq = in->vx * in->vx + in->vy * in->vy + in->vz * in->vz ;
	if( MT_LENSQ_EPSILON < lensq ){
		rlen = MT_SafeInvSqrt( lensq ) ;
		tmp.vx = in->vx * rlen ;
		tmp.vy = in->vy * rlen ;
		tmp.vz = in->vz * rlen ;
		tmp.vw = in->vw * rlen ;
	}
	out->vx = tmp.vx * scale ;
	out->vy = tmp.vy * scale ;
	out->vz = tmp.vz * scale ;
	out->vw = tmp.vw * scale ;
}

void MT_PointsToDir( FVECTOR *a, FVECTOR *b, FVECTOR *out, float scale )
{
	out->vx = b->vx - a->vx;
	out->vy = b->vy - a->vy;
	out->vz = b->vz - a->vz;
	out->vw = b->vw - a->vw;

	MT_VecNormalizeScale( scale, out, out );
}

void MT_PointAlongLine( FVECTOR *a, FVECTOR *b, FVECTOR *out, float scale )
{
	MT_PointsToDir( a, b, out, scale ) ;
	out->vx += a->vx ;
	out->vy += a->vy ;
	out->vz += a->vz ;
	out->vw += a->vw ;
}

static void vec3_normalize( FVECTOR *out, FVECTOR *in )
{
	float	lensq;
	float	rlen;

	lensq = in->vx * in->vx + in->vy * in->vy + in->vz * in->vz;
	if( MT_LENSQ_EPSILON < lensq ){
		rlen = MT_SafeInvSqrt( lensq );
		out->vx = in->vx * rlen;
		out->vy = in->vy * rlen;
		out->vz = in->vz * rlen;
		out->vw = in->vw * rlen;
	}
}

float MT_VecCosAngle( FVECTOR *a, FVECTOR *b )
{
	FVECTOR		na, nb;

	if( ( a->vx * a->vx + a->vy * a->vy + a->vz * a->vz ) < MT_COS_ANGLE_EPSILON ) return 0.0f;
	if( ( b->vx * b->vx + b->vy * b->vy + b->vz * b->vz ) < MT_COS_ANGLE_EPSILON ) return 0.0f;

	vec3_normalize( &na, a );
	vec3_normalize( &nb, b );

	return na.vx * nb.vx + na.vy * nb.vy + na.vz * nb.vz;
}

void AN_VecLerp( float t, FVECTOR *out, FVECTOR *a, FVECTOR *b )
{
	float	invT;

	invT = 1.0f - t;

	out->vx = a->vx * t + b->vx * invT;
	out->vy = a->vy * t + b->vy * invT;
	out->vz = a->vz * t + b->vz * invT;
	out->vw = a->vw * t + b->vw * invT;
}
