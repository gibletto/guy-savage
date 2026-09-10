#include "mgs_type.h"
#include "libmt.h"

#include <math.h>

#include "mgs_mathf.h"

#ifdef M_PI
#undef M_PI
#endif
#define M_PI	0x1.921fb6p+1f


const float MT_Atan2Coeffs[ 8 ] = {
	 0x1.ffffeap-1f,
	-0x1.554c38p-2f,
	 0x1.9880d4p-3f,
	-0x1.1cd8c6p-3f,
	 0x1.8aefbep-4f,
	-0x1.ca0388p-5f,
	 0x1.662ca4p-6f,
	-0x1.09afcep-8f
} ;

const float MT_Pi = 0x1.921fb6p+1f ;
const float MT_HalfPi = 0x1.921fb6p+0f ;
const float MT_Atan2Bias = 0x1.921fb6p-1f ;

static __attribute__(( noinline, noclone, noipa )) float MT_AngleSafeSqrt( float value )
{
	value = sqrtf( value ) ;
	return value ;
}

static inline __attribute__(( always_inline )) float MT_AngleSafeDiv( float numerator, float denominator )
{
	return numerator / denominator ;
}

#define MT_RADIAN_TO_BAM	10430.0f

void MT_BamVecToRadianVec( FVECTOR *out, SVECTOR *packedAngles )
{
	out->vx = (float)packedAngles->vx * ( MT_Pi / MT_BAM_HALF_TURN ) ;
	out->vy = (float)packedAngles->vy * ( MT_Pi / MT_BAM_HALF_TURN ) ;
	out->vz = (float)packedAngles->vz * ( MT_Pi / MT_BAM_HALF_TURN ) ;
	out->vw = (float)packedAngles->pad * ( MT_Pi / MT_BAM_HALF_TURN ) ;
}

void MT_RadianVecToBamVec( SVECTOR *out, FVECTOR *radians )
{
	out->vx  = (short)(int)( radians->vx * MT_RADIAN_TO_BAM ) ;
	out->vy  = (short)(int)( radians->vy * MT_RADIAN_TO_BAM ) ;
	out->vz  = (short)(int)( radians->vz * MT_RADIAN_TO_BAM ) ;
	out->pad = (short)(int)( radians->vw * MT_RADIAN_TO_BAM ) ;
}

short MT_Atan2BAM( FVECTOR *v )
{
	float		x, z ;
	float		ratio, ratio2, ratio3, ratio4, ratio5, ratio11 ;
	float		result ;
	int			flags ;

	x = v->vx ;
	z = v->vz ;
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
		ratio = MT_AngleSafeDiv( z - x, x + z ) ;
		flags |= 4 ;
	}else{
		ratio = MT_AngleSafeDiv( x - z, x + z ) ;
	}

	ratio2  = ratio * ratio ;
	ratio3  = ratio * ratio2 ;
	ratio4  = ratio3 * ratio ;
	ratio5  = ratio2 * ratio3 ;
	ratio11 = ratio2 * ratio5 * ratio4 ;

	result = MT_Atan2Bias
		+ ratio            * MT_Atan2Coeffs[ 0 ]
		+ ratio3           * MT_Atan2Coeffs[ 1 ]
		+ ratio5           * MT_Atan2Coeffs[ 2 ]
		+ ratio5 * ratio2  * MT_Atan2Coeffs[ 3 ]
		+ ratio5 * ratio4  * MT_Atan2Coeffs[ 4 ]
		+ ratio11          * MT_Atan2Coeffs[ 5 ]
		+ ratio11 * ratio2 * MT_Atan2Coeffs[ 6 ]
		+ ratio11 * ratio4 * MT_Atan2Coeffs[ 7 ] ;

	if( flags & 4 )	result = MT_HalfPi - result ;
	if( flags & 2 )	result = MT_Pi - result ;
	if( flags & 1 )	result = -result ;

	return (short)(int)MT_AngleSafeDiv( result * MT_BAM_HALF_TURN, MT_Pi ) ;
}

short MT_VecToPitchBAM( FVECTOR *v )
{
	FVECTOR		tmp ;

	tmp.vx = v->vy ;
	tmp.vz = MT_AngleSafeSqrt( v->vx * v->vx + v->vz * v->vz ) ;

	return -MT_Atan2BAM( &tmp ) ;
}

short MT_VecSubToYawBAM( FVECTOR *a, FVECTOR *b )
{
	FVECTOR		dir ;

	dir.vx = b->vx - a->vx ;
	dir.vy = b->vy - a->vy ;
	dir.vz = b->vz - a->vz ;
	dir.vw = b->vw - a->vw ;

	return MT_Atan2BAM( &dir ) ;
}

void MT_VecToEulerBAM( FVECTOR *v, SVECTOR *outAngles3 )
{
	outAngles3->vy = MT_Atan2BAM( v ) ;
	outAngles3->vx = MT_VecToPitchBAM( v ) ;
	outAngles3->vz = 0 ;
}

short MT_Atan2BAM_Dup( FVECTOR *v )
{
	float		x, z ;
	float		ratio, ratio2, ratio3, ratio4, ratio5, ratio11 ;
	float		result ;
	int			flags ;

	x = v->vx ;
	z = v->vz ;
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
		ratio = MT_AngleSafeDiv( z - x, x + z ) ;
		flags |= 4 ;
	}else{
		ratio = MT_AngleSafeDiv( x - z, x + z ) ;
	}

	ratio2  = ratio * ratio ;
	ratio3  = ratio * ratio2 ;
	ratio4  = ratio3 * ratio ;
	ratio5  = ratio2 * ratio3 ;
	ratio11 = ratio2 * ratio5 * ratio4 ;

	result = MT_Atan2Bias
		+ ratio            * MT_Atan2Coeffs[ 0 ]
		+ ratio3           * MT_Atan2Coeffs[ 1 ]
		+ ratio5           * MT_Atan2Coeffs[ 2 ]
		+ ratio5 * ratio2  * MT_Atan2Coeffs[ 3 ]
		+ ratio5 * ratio4  * MT_Atan2Coeffs[ 4 ]
		+ ratio11          * MT_Atan2Coeffs[ 5 ]
		+ ratio11 * ratio2 * MT_Atan2Coeffs[ 6 ]
		+ ratio11 * ratio4 * MT_Atan2Coeffs[ 7 ] ;

	if( flags & 4 )	result = MT_HalfPi - result ;
	if( flags & 2 )	result = MT_Pi - result ;
	if( flags & 1 )	result = -result ;

	return (short)(int)MT_AngleSafeDiv( result * MT_BAM_HALF_TURN, MT_Pi ) ;
}

short MT_VecToPitchBAM_Dup( FVECTOR *v )
{
	return MT_VecToPitchBAM( v ) ;
}

void MT_AngleToDirScaled( FVECTOR *out, float scale, SVECTOR *angleSrc )
{
	FMATRIX		mtx ;
	FVECTOR		radians ;

	MT_BamVecToRadianVec( &radians, angleSrc ) ;

	mtx.m[0][0] = 1.0f ;	mtx.m[0][1] = 0.0f ;	mtx.m[0][2] = 0.0f ;	mtx.m[0][3] = 0.0f ;
	mtx.m[1][0] = 0.0f ;	mtx.m[1][1] = 1.0f ;	mtx.m[1][2] = 0.0f ;	mtx.m[1][3] = 0.0f ;
	mtx.m[2][0] = 0.0f ;	mtx.m[2][1] = 0.0f ;	mtx.m[2][2] = 1.0f ;	mtx.m[2][3] = 0.0f ;
	mtx.m[3][0] = 0.0f ;	mtx.m[3][1] = 0.0f ;	mtx.m[3][2] = 0.0f ;	mtx.m[3][3] = 1.0f ;

	MT_RotMatrixX( &mtx, &mtx, radians.vx ) ;
	MT_RotMatrixY( &mtx, &mtx, radians.vy ) ;

	out->vx = scale * mtx.m[2][0] ;
	out->vy = scale * mtx.m[2][1] ;
	out->vz = scale * mtx.m[2][2] ;
}

void MT_BamToXZDirScaled( FVECTOR *out, short angle, float scale )
{
	float radian ;

	radian = (float)angle * (float)M_PI * ( 1.0f / MT_BAM_HALF_TURN ) ;
	out->vx = scale * GS_Sinf( radian ) ;
	out->vy = 0.0f ;
	out->vz = scale * GS_Cosf( radian ) ;
}

void MT_BamToYZDirScaled( FVECTOR *out, short angle, float scale )
{
	float radian ;

	radian = (float)angle * (float)M_PI * ( 1.0f / MT_BAM_HALF_TURN ) ;
	out->vx = 0.0f ;
	out->vy = scale * GS_Cosf( radian ) ;
	out->vz = scale * GS_Sinf( radian ) ;
}

void MT_PointsToEulerBAM( SVECTOR *outAngles3, FVECTOR *a, FVECTOR *b )
{
	FVECTOR		dir ;

	dir.vx = b->vx - a->vx ;
	dir.vy = b->vy - a->vy ;
	dir.vz = b->vz - a->vz ;
	dir.vw = b->vw - a->vw ;

	MT_VecToEulerBAM( &dir, outAngles3 ) ;
}

short MT_VecSubToYawBAM_Dup( FVECTOR *a, FVECTOR *b )
{
	FVECTOR		dir ;

	dir.vx = b->vx - a->vx ;
	dir.vy = b->vy - a->vy ;
	dir.vz = b->vz - a->vz ;
	dir.vw = b->vw - a->vw ;

	return MT_Atan2BAM_Dup( &dir ) ;
}

void MT_AngleToDirScaledInt( SVECTOR *angleSrc, int scale, FVECTOR *out )
{
	FMATRIX		mtx ;
	FVECTOR		radians ;
	float		fscale ;

	MT_BamVecToRadianVec( &radians, angleSrc ) ;

	mtx.m[0][0] = 1.0f ;	mtx.m[0][1] = 0.0f ;	mtx.m[0][2] = 0.0f ;	mtx.m[0][3] = 0.0f ;
	mtx.m[1][0] = 0.0f ;	mtx.m[1][1] = 1.0f ;	mtx.m[1][2] = 0.0f ;	mtx.m[1][3] = 0.0f ;
	mtx.m[2][0] = 0.0f ;	mtx.m[2][1] = 0.0f ;	mtx.m[2][2] = 1.0f ;	mtx.m[2][3] = 0.0f ;
	mtx.m[3][0] = 0.0f ;	mtx.m[3][1] = 0.0f ;	mtx.m[3][2] = 0.0f ;	mtx.m[3][3] = 1.0f ;

	MT_RotMatrixX( &mtx, &mtx, radians.vx ) ;
	MT_RotMatrixY( &mtx, &mtx, radians.vy ) ;

	fscale = (float)scale ;
	out->vx = fscale * mtx.m[2][0] ;
	out->vy = fscale * mtx.m[2][1] ;
	out->vz = fscale * mtx.m[2][2] ;
}

void MT_SetVec3( FVECTOR *out, float x, float y, float z )
{
	out->vz = z ;
	out->vx = x ;
	out->vy = y ;
}

short MT_ExtractYawBAM( FMATRIX *mat )
{
	float		opA, opB ;
	float		ratio, ratio2, ratio3, ratio4, ratio5, ratio11 ;
	float		result ;
	int			flags ;

	if( fabsf( mat->m[2][1] ) < fabsf( mat->m[0][1] ) ){
		opA = mat->m[2][2] ;
		opB = mat->m[2][0] ;
	}else{
		opA = mat->m[0][0] ;
		opB = -mat->m[0][2] ;
	}

	flags = 0 ;
	if( opB < 0.0f ){
		opB = -opB ;
		flags |= 4 ;
	}
	if( opA < 0.0f ){
		opA = -opA ;
		flags |= 2 ;
	}
	if( opB < opA ){
		ratio = MT_AngleSafeDiv( opB - opA, opA + opB ) ;
	}else{
		ratio = MT_AngleSafeDiv( opA - opB, opA + opB ) ;
		flags |= 1 ;
	}

	ratio2  = ratio * ratio ;
	ratio3  = ratio * ratio2 ;
	ratio4  = ratio3 * ratio ;
	ratio5  = ratio2 * ratio3 ;
	ratio11 = ratio2 * ratio5 * ratio4 ;

	result = MT_Atan2Bias
		+ ratio            * MT_Atan2Coeffs[ 0 ]
		+ ratio3           * MT_Atan2Coeffs[ 1 ]
		+ ratio5           * MT_Atan2Coeffs[ 2 ]
		+ ratio5 * ratio2  * MT_Atan2Coeffs[ 3 ]
		+ ratio5 * ratio4  * MT_Atan2Coeffs[ 4 ]
		+ ratio11          * MT_Atan2Coeffs[ 5 ]
		+ ratio11 * ratio2 * MT_Atan2Coeffs[ 6 ]
		+ ratio11 * ratio4 * MT_Atan2Coeffs[ 7 ] ;

	if( flags & 1 )	result = MT_HalfPi - result ;
	if( flags & 2 )	result = MT_Pi - result ;
	if( flags & 4 )	result = -result ;

	return (short)(int)MT_AngleSafeDiv( result * MT_BAM_HALF_TURN, MT_Pi ) ;
}

short MT_ExtractPitchBAM( FMATRIX *mat )
{
	float		opA, opB ;
	float		ratio, ratio2, ratio3, ratio4, ratio5, ratio11 ;
	float		result ;
	int			flags ;

	opA = mat->m[1][1] ;
	opB = -mat->m[2][1] ;

	flags = 0 ;
	if( opB < 0.0f ){
		opB = -opB ;
		flags |= 4 ;
	}
	if( opA < 0.0f ){
		opA = -opA ;
		flags |= 2 ;
	}
	if( opB < opA ){
		ratio = MT_AngleSafeDiv( opB - opA, opA + opB ) ;
	}else{
		ratio = MT_AngleSafeDiv( opA - opB, opA + opB ) ;
		flags |= 1 ;
	}

	ratio2  = ratio * ratio ;
	ratio3  = ratio * ratio2 ;
	ratio4  = ratio3 * ratio ;
	ratio5  = ratio2 * ratio3 ;
	ratio11 = ratio2 * ratio5 * ratio4 ;

	result = MT_Atan2Bias
		+ ratio            * MT_Atan2Coeffs[ 0 ]
		+ ratio3           * MT_Atan2Coeffs[ 1 ]
		+ ratio5           * MT_Atan2Coeffs[ 2 ]
		+ ratio5 * ratio2  * MT_Atan2Coeffs[ 3 ]
		+ ratio5 * ratio4  * MT_Atan2Coeffs[ 4 ]
		+ ratio11          * MT_Atan2Coeffs[ 5 ]
		+ ratio11 * ratio2 * MT_Atan2Coeffs[ 6 ]
		+ ratio11 * ratio4 * MT_Atan2Coeffs[ 7 ] ;

	if( flags & 1 )	result = MT_HalfPi - result ;
	if( flags & 2 )	result = MT_Pi - result ;
	if( flags & 4 )	result = -result ;

	return (short)(int)MT_AngleSafeDiv( result * MT_BAM_HALF_TURN, MT_Pi ) ;
}

void MT_ToEulerBAM( SVECTOR *outAngles3, FMATRIX *mat )
{
	outAngles3->vx = MT_ExtractPitchBAM( mat ) ;
	outAngles3->vy = MT_ExtractYawBAM( mat ) ;
	outAngles3->vz = 0 ;
}
