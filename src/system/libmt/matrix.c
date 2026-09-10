#include <math.h>

#include "mgs_mathf.h"

#include "mgs_type.h"
#include "libmt.h"


static void		mt_normalize_or_leave( FVECTOR *v ) ;
static float	atan2_poly( float a, float b ) ;

static inline __attribute__(( always_inline )) float MT_MatrixSafeDiv( float numerator, float denominator )
{
	return numerator / denominator ;
}

static void mt_normalize_or_leave( FVECTOR *v )
{
	float	lenSq ;
	float	scale ;

	lenSq = v->vx * v->vx + v->vy * v->vy + v->vz * v->vz ;
	if( MT_LENSQ_EPSILON < lenSq ){
		scale = MT_MatrixSafeDiv( 1.0f, ( float )sqrt( lenSq ) ) ;
		v->vx *= scale ;
		v->vy *= scale ;
		v->vz *= scale ;
	}
}

float MT_PointLineDist( FVECTOR *pos, FVECTOR *lineA, FVECTOR *lineB )
{
	FVECTOR	diff ;
	FVECTOR	dir ;
	FVECTOR	cross1 ;
	FVECTOR	cross2 ;

	diff.vx = pos->vx - lineA->vx ;
	diff.vy = pos->vy - lineA->vy ;
	diff.vz = pos->vz - lineA->vz ;

	if( ( lineA->vx == lineB->vx ) && ( lineA->vy == lineB->vy ) && ( lineA->vz == lineB->vz ) ){
		return MT_Vec3Length( &diff ) ;
	}

	dir.vx = lineB->vx - lineA->vx ;
	dir.vy = lineB->vy - lineA->vy ;
	dir.vz = lineB->vz - lineA->vz ;
	mt_normalize_or_leave( &dir ) ;

	cross1.vx = dir.vy * diff.vz - diff.vy * dir.vz ;
	cross1.vy = dir.vz * diff.vx - diff.vz * dir.vx ;
	cross1.vz = dir.vx * diff.vy - diff.vx * dir.vy ;

	cross2.vx = dir.vy * cross1.vz - cross1.vy * dir.vz ;
	cross2.vy = dir.vz * cross1.vx - cross1.vz * dir.vx ;
	cross2.vz = dir.vx * cross1.vy - cross1.vx * dir.vy ;

	return MT_Vec3Length( &cross2 ) ;
}

static float atan2_poly( float a, float b )
{
	int		negA, negB, swap ;
	float	num, den, r, r2, p ;

	negA = ( a < 0.0f ) ;
	if( negA ) a = -a ;

	negB = ( b < 0.0f ) ;
	if( negB ) b = -b ;

	if( b < a ){
		swap = TRUE ;
		num = b - a ;
	}else{
		swap = FALSE ;
		num = a - b ;
	}
	den = a + b ;
	r = MT_MatrixSafeDiv( num, den ) ;
	r2 = r * r ;

	p = MT_Atan2Coeffs[7] ;
	p = p * r2 + MT_Atan2Coeffs[6] ;
	p = p * r2 + MT_Atan2Coeffs[5] ;
	p = p * r2 + MT_Atan2Coeffs[4] ;
	p = p * r2 + MT_Atan2Coeffs[3] ;
	p = p * r2 + MT_Atan2Coeffs[2] ;
	p = p * r2 + MT_Atan2Coeffs[1] ;
	p = p * r2 + MT_Atan2Coeffs[0] ;

	p = p * r + MT_Atan2Bias ;

	if( swap ) p = MT_HalfPi - p ;
	if( negB )  p = MT_Pi - p ;
	if( negA )  p = -p ;

	return p ;
}

void MT_BuildRotFromDir( FMATRIX *outMat, FVECTOR *dir )
{
	float	horizLen ;
	float	pitch ;
	float	yaw ;

	horizLen = ( float )sqrt( dir->vx * dir->vx + dir->vz * dir->vz ) ;
	pitch = atan2_poly( dir->vy, horizLen ) ;
	yaw   = atan2_poly( dir->vx, dir->vz ) ;

	outMat->m[0][0] = 1.0f ;	outMat->m[0][1] = 0.0f ;	outMat->m[0][2] = 0.0f ;	outMat->m[0][3] = 0.0f ;
	outMat->m[1][0] = 0.0f ;	outMat->m[1][1] = 1.0f ;	outMat->m[1][2] = 0.0f ;	outMat->m[1][3] = 0.0f ;
	outMat->m[2][0] = 0.0f ;	outMat->m[2][1] = 0.0f ;	outMat->m[2][2] = 1.0f ;	outMat->m[2][3] = 0.0f ;
	outMat->m[3][0] = 0.0f ;	outMat->m[3][1] = 0.0f ;	outMat->m[3][2] = 0.0f ;	outMat->m[3][3] = 1.0f ;

	MT_RotMatrixX( outMat, outMat, -pitch ) ;
	MT_RotMatrixY( outMat, outMat, yaw ) ;
}

void MT_BuildProjection( float x, float y, float z, float w, float unused,
			float zNear, float zFar, float param8, float param9,
			FMATRIX *outMatrix )
{
	FMATRIX	mtxA ;
	FMATRIX	mtxB ;
	float	zScale ;
	float	zOffset ;

	zScale  = MT_MatrixSafeDiv( param9 * param8 * ( zFar - zNear ), param9 - param8 ) ;
	zOffset = MT_MatrixSafeDiv( zNear * param9 - zFar * param8, param9 - param8 ) ;

	mtxA.m[0][0] = x ;		mtxA.m[0][1] = 0.0f ;	mtxA.m[0][2] = 0.0f ;	mtxA.m[0][3] = 0.0f ;
	mtxA.m[1][0] = 0.0f ;	mtxA.m[1][1] = x ;		mtxA.m[1][2] = 0.0f ;	mtxA.m[1][3] = 0.0f ;
	mtxA.m[2][0] = 0.0f ;	mtxA.m[2][1] = 0.0f ;	mtxA.m[2][2] = 0.0f ;	mtxA.m[2][3] = 1.0f ;
	mtxA.m[3][0] = 0.0f ;	mtxA.m[3][1] = 0.0f ;	mtxA.m[3][2] = 1.0f ;	mtxA.m[3][3] = 0.0f ;

	mtxB.m[0][0] = y ;		mtxB.m[0][1] = 0.0f ;	mtxB.m[0][2] = 0.0f ;	mtxB.m[0][3] = 0.0f ;
	mtxB.m[1][0] = 0.0f ;	mtxB.m[1][1] = z ;		mtxB.m[1][2] = 0.0f ;	mtxB.m[1][3] = 0.0f ;
	mtxB.m[2][0] = 0.0f ;	mtxB.m[2][1] = 0.0f ;	mtxB.m[2][2] = zScale ;	mtxB.m[2][3] = 0.0f ;
	mtxB.m[3][0] = w ;		mtxB.m[3][1] = unused ;	mtxB.m[3][2] = zOffset ;	mtxB.m[3][3] = 1.0f ;

	outMatrix->m[0][0] = mtxA.m[0][0]*mtxB.m[0][0] + mtxA.m[0][1]*mtxB.m[1][0] + mtxA.m[0][2]*mtxB.m[2][0] + mtxA.m[0][3]*mtxB.m[3][0] ;
	outMatrix->m[0][1] = mtxA.m[0][0]*mtxB.m[0][1] + mtxA.m[0][1]*mtxB.m[1][1] + mtxA.m[0][2]*mtxB.m[2][1] + mtxA.m[0][3]*mtxB.m[3][1] ;
	outMatrix->m[0][2] = mtxA.m[0][0]*mtxB.m[0][2] + mtxA.m[0][1]*mtxB.m[1][2] + mtxA.m[0][2]*mtxB.m[2][2] + mtxA.m[0][3]*mtxB.m[3][2] ;
	outMatrix->m[0][3] = mtxA.m[0][0]*mtxB.m[0][3] + mtxA.m[0][1]*mtxB.m[1][3] + mtxA.m[0][2]*mtxB.m[2][3] + mtxA.m[0][3]*mtxB.m[3][3] ;

	outMatrix->m[1][0] = mtxA.m[1][0]*mtxB.m[0][0] + mtxA.m[1][1]*mtxB.m[1][0] + mtxA.m[1][2]*mtxB.m[2][0] + mtxA.m[1][3]*mtxB.m[3][0] ;
	outMatrix->m[1][1] = mtxA.m[1][0]*mtxB.m[0][1] + mtxA.m[1][1]*mtxB.m[1][1] + mtxA.m[1][2]*mtxB.m[2][1] + mtxA.m[1][3]*mtxB.m[3][1] ;
	outMatrix->m[1][2] = mtxA.m[1][0]*mtxB.m[0][2] + mtxA.m[1][1]*mtxB.m[1][2] + mtxA.m[1][2]*mtxB.m[2][2] + mtxA.m[1][3]*mtxB.m[3][2] ;
	outMatrix->m[1][3] = mtxA.m[1][0]*mtxB.m[0][3] + mtxA.m[1][1]*mtxB.m[1][3] + mtxA.m[1][2]*mtxB.m[2][3] + mtxA.m[1][3]*mtxB.m[3][3] ;

	outMatrix->m[2][0] = mtxA.m[2][0]*mtxB.m[0][0] + mtxA.m[2][1]*mtxB.m[1][0] + mtxA.m[2][2]*mtxB.m[2][0] + mtxA.m[2][3]*mtxB.m[3][0] ;
	outMatrix->m[2][1] = mtxA.m[2][0]*mtxB.m[0][1] + mtxA.m[2][1]*mtxB.m[1][1] + mtxA.m[2][2]*mtxB.m[2][1] + mtxA.m[2][3]*mtxB.m[3][1] ;
	outMatrix->m[2][2] = mtxA.m[2][0]*mtxB.m[0][2] + mtxA.m[2][1]*mtxB.m[1][2] + mtxA.m[2][2]*mtxB.m[2][2] + mtxA.m[2][3]*mtxB.m[3][2] ;
	outMatrix->m[2][3] = mtxA.m[2][0]*mtxB.m[0][3] + mtxA.m[2][1]*mtxB.m[1][3] + mtxA.m[2][2]*mtxB.m[2][3] + mtxA.m[2][3]*mtxB.m[3][3] ;

	outMatrix->m[3][0] = mtxA.m[3][0]*mtxB.m[0][0] + mtxA.m[3][1]*mtxB.m[1][0] + mtxA.m[3][2]*mtxB.m[2][0] + mtxA.m[3][3]*mtxB.m[3][0] ;
	outMatrix->m[3][1] = mtxA.m[3][0]*mtxB.m[0][1] + mtxA.m[3][1]*mtxB.m[1][1] + mtxA.m[3][2]*mtxB.m[2][1] + mtxA.m[3][3]*mtxB.m[3][1] ;
	outMatrix->m[3][2] = mtxA.m[3][0]*mtxB.m[0][2] + mtxA.m[3][1]*mtxB.m[1][2] + mtxA.m[3][2]*mtxB.m[2][2] + mtxA.m[3][3]*mtxB.m[3][2] ;
	outMatrix->m[3][3] = mtxA.m[3][0]*mtxB.m[0][3] + mtxA.m[3][1]*mtxB.m[1][3] + mtxA.m[3][2]*mtxB.m[2][3] + mtxA.m[3][3]*mtxB.m[3][3] ;
}

void GTE_MakeRotateAxis( FMATRIX *res, FVECTOR *axis, float angle )
{

	FVECTOR axisCopy ;
	float c, s, ic, tmp ;

	axisCopy = *axis ;
	c = GS_Cosf( angle ) ;
	s = -GS_Sinf( angle ) ;
	ic = 1.0f - c ;
	tmp = ic * axisCopy.vx ;
	res->m[0][0] = tmp * axisCopy.vx + c ;
	res->m[0][1] = tmp * axisCopy.vy - axisCopy.vz * s ;
	res->m[0][2] = tmp * axisCopy.vz + axisCopy.vy * s ;
	res->m[0][3] = 0.0f ;
	tmp = ic * axisCopy.vy ;
	res->m[1][0] = tmp * axisCopy.vx + axisCopy.vz * s ;
	res->m[1][1] = tmp * axisCopy.vy + c ;
	res->m[1][2] = tmp * axisCopy.vz - axisCopy.vx * s ;
	res->m[1][3] = 0.0f ;
	tmp = ic * axisCopy.vz ;
	res->m[2][0] = tmp * axisCopy.vx - axisCopy.vy * s ;
	res->m[2][1] = tmp * axisCopy.vy + axisCopy.vx * s ;
	res->m[2][2] = tmp * axisCopy.vz + c ;
	res->m[2][3] = 0.0f ;
	res->m[3][0] = 0.0f ;
	res->m[3][1] = 0.0f ;
	res->m[3][2] = 0.0f ;
	res->m[3][3] = 1.0f ;
}

void MT_BuildLookAtMatrix( FMATRIX *out, FVECTOR const *from,
			FVECTOR const *to, FVECTOR const *up )
{
	FVECTOR basisUp, forward, right, correctedUp ;
	float lenSq, invLength ;

	basisUp.vx = 0.0f ;
	basisUp.vy = 1.0f ;
	basisUp.vz = 0.0f ;
	basisUp.vw = 0.0f ;
	if( up != NULL ) basisUp = *up ;
	forward.vx = to->vx - from->vx ;
	forward.vy = to->vy - from->vy ;
	forward.vz = to->vz - from->vz ;
	forward.vw = 0.0f ;
	if( forward.vx == 0.0f && forward.vy == 0.0f && forward.vz == 0.0f ) goto native_degenerate ;
	lenSq = forward.vx * forward.vx + forward.vy * forward.vy + forward.vz * forward.vz ;
	if( MT_LENSQ_EPSILON < lenSq ){
		invLength = 1.0f / sqrtf( lenSq ) ;
		forward.vx *= invLength ;
		forward.vy *= invLength ;
		forward.vz *= invLength ;
	}
	right.vx = basisUp.vy * forward.vz - basisUp.vz * forward.vy ;
	right.vy = basisUp.vz * forward.vx - basisUp.vx * forward.vz ;
	right.vz = basisUp.vx * forward.vy - basisUp.vy * forward.vx ;
	right.vw = basisUp.vw ;
	if( right.vx == 0.0f && right.vy == 0.0f && right.vz == 0.0f ) goto native_degenerate ;
	lenSq = right.vx * right.vx + right.vy * right.vy + right.vz * right.vz ;
	if( MT_LENSQ_EPSILON < lenSq ){
		invLength = 1.0f / sqrtf( lenSq ) ;
		right.vx *= invLength ;
		right.vy *= invLength ;
		right.vz *= invLength ;
	}
	correctedUp.vx = forward.vy * right.vz - forward.vz * right.vy ;
	correctedUp.vy = forward.vz * right.vx - forward.vx * right.vz ;
	correctedUp.vz = forward.vx * right.vy - forward.vy * right.vx ;
	correctedUp.vw = forward.vw ;
	if( correctedUp.vx == 0.0f && correctedUp.vy == 0.0f && correctedUp.vz == 0.0f ) goto native_degenerate ;
	lenSq = correctedUp.vx * correctedUp.vx + correctedUp.vy * correctedUp.vy + correctedUp.vz * correctedUp.vz ;
	if( MT_LENSQ_EPSILON < lenSq ){
		invLength = 1.0f / sqrtf( lenSq ) ;
		correctedUp.vx *= invLength ;
		correctedUp.vy *= invLength ;
		correctedUp.vz *= invLength ;
	}
	*(FVECTOR *)out->m[0] = right ;
	*(FVECTOR *)out->m[1] = correctedUp ;
	*(FVECTOR *)out->m[2] = forward ;
	out->m[3][0] = from->vx ;
	out->m[3][1] = from->vy ;
	out->m[3][2] = from->vz ;
	out->m[3][3] = 1.0f ;
	return ;

native_degenerate:
	out->m[0][0] = 1.0f ; out->m[0][1] = 0.0f ; out->m[0][2] = 0.0f ; out->m[0][3] = 0.0f ;
	out->m[1][0] = 0.0f ; out->m[1][1] = 1.0f ; out->m[1][2] = 0.0f ; out->m[1][3] = 0.0f ;
	out->m[2][0] = 0.0f ; out->m[2][1] = 0.0f ; out->m[2][2] = 1.0f ; out->m[2][3] = 0.0f ;
	out->m[3][0] = 0.0f ; out->m[3][1] = 0.0f ; out->m[3][2] = 0.0f ; out->m[3][3] = 1.0f ;
}

void MT_BuildInverseBasis( FMATRIX *dst, FVECTOR *pos, FVECTOR *dirA, FVECTOR *dirB )
{
	FMATRIX	basis ;
	FVECTOR	cross ;
	FVECTOR	dirANorm ;

	MT_UnitMatrix( &basis ) ;
	MT_OuterProduct( &cross, dirB, dirA ) ;
	MT_Normalize( ( FVECTOR * )basis.m[0], &cross ) ;

	MT_Normalize( &dirANorm, dirA ) ;
	MT_OuterProduct( ( FVECTOR * )basis.m[1], &dirANorm, ( FVECTOR * )basis.m[0] ) ;

	MT_TransMatrix( &basis, &basis, pos ) ;
	MT_InversMatrix( dst, &basis ) ;
}

void MT_BuildBasis( FMATRIX *dst, FVECTOR *up, FVECTOR *dirA, FVECTOR *dirB )
{
	FVECTOR	neg ;

	MT_ScaleVector( &neg, -1.0f, up ) ;
	MT_Normalize( ( FVECTOR * )dst->m[0], &neg ) ;

	MT_ScaleVector( &neg, -1.0f, dirA ) ;
	MT_Normalize( ( FVECTOR * )dst->m[1], &neg ) ;

	MT_ScaleVector( &neg, -1.0f, dirB ) ;
	MT_Normalize( ( FVECTOR * )dst->m[2], &neg ) ;

	dst->m[3][0] = 0.0f ;
	dst->m[3][1] = 0.0f ;
	dst->m[3][2] = 0.0f ;
	dst->m[3][3] = 1.0f ;

	MT_TransposeMatrix( dst, dst ) ;
}
