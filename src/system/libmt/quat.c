#include "mgs_type.h"
#include "libmt.h"

#include <math.h>

#define DELTA		1e-6f

static __attribute__(( noinline, noclone, noipa )) float MT_QuatSafeSqrt( float value )
{

	value = sqrtf( fabsf( value ) ) ;
	return value ;
}

static inline __attribute__(( always_inline )) float MT_QuatSafeDiv( float numerator, float denominator )
{
	return numerator / denominator ;
}

void MT_QuatToMatrix( FMATRIX *outMatrix, FVECTOR *quat )
{

	float wx, wy, wz, xx, yy, yz, xy, xz, zz, x2, y2, z2 ;

	x2 = quat->vx + quat->vx ;
	y2 = quat->vy + quat->vy ;
	z2 = quat->vz + quat->vz ;
	xx = quat->vx * x2 ;
	xy = quat->vx * y2 ;
	xz = quat->vx * z2 ;
	yy = quat->vy * y2 ;
	yz = quat->vy * z2 ;
	zz = quat->vz * z2 ;
	wx = quat->vw * x2 ;
	wy = quat->vw * y2 ;
	wz = quat->vw * z2 ;

	outMatrix->m[0][0] = 1.0F - ( yy + zz ) ;
	outMatrix->m[1][0] = xy - wz ;
	outMatrix->m[2][0] = xz + wy ;
	outMatrix->m[3][0] = 0.0F ;
	outMatrix->m[0][1] = xy + wz ;
	outMatrix->m[1][1] = 1.0F - ( xx + zz ) ;
	outMatrix->m[2][1] = yz - wx ;
	outMatrix->m[3][1] = 0.0F ;
	outMatrix->m[0][2] = xz - wy ;
	outMatrix->m[1][2] = yz + wx ;
	outMatrix->m[2][2] = 1.0F - ( xx + yy ) ;
	outMatrix->m[3][2] = 0.0F ;
	outMatrix->m[0][3] = 0.0F ;
	outMatrix->m[1][3] = 0.0F ;
	outMatrix->m[2][3] = 0.0F ;
	outMatrix->m[3][3] = 1.0F ;
}

void MT_EulerToQuaternion( FVECTOR *quatOut, float eulerXYZ[ 3 ] )
{
	float	cr, cp, cy, sr, sp, sy, cpcy, spsy ;
	FVECTOR	func_res, param ;

	param.vx = eulerXYZ[0] / 2 ;
	param.vy = eulerXYZ[1] / 2 ;
	param.vz = eulerXYZ[2] / 2 ;
	MT_Cos4( &func_res, &param ) ;
	cr = func_res.vx ;
	cp = func_res.vy ;
	cy = func_res.vz ;
	MT_Sin4( &func_res, &param ) ;
	sr = func_res.vx ;
	sp = func_res.vy ;
	sy = func_res.vz ;

	cpcy = cp * cy ;
	spsy = sp * sy ;

	quatOut->vx = sr * cpcy - cr * spsy ;
	quatOut->vy = cr * sp * cy + sr * cp * sy ;
	quatOut->vz = cr * cp * sy - sr * sp * cy ;
	quatOut->vw = cr * cpcy + sr * spsy ;
}

void MT_MatrixToQuat( FVECTOR *quatOut, FMATRIX *mtx )
{
	float	tr, s ;
	float	q[ 4 ] ;
	int		i, j, k ;
	int		nxt[ 3 ] = { 1, 2, 0 } ;

	tr = mtx->m[0][0] + mtx->m[1][1] + mtx->m[2][2] ;

	if( tr > 0.0F ){
		s = MT_QuatSafeSqrt( tr + 1.0F ) ;

		quatOut->vw = s / 2.0F ;

		s = MT_QuatSafeDiv( 0.5F, s ) ;

		quatOut->vx = ( mtx->m[1][2] - mtx->m[2][1] ) * s ;
		quatOut->vy = ( mtx->m[2][0] - mtx->m[0][2] ) * s ;
		quatOut->vz = ( mtx->m[0][1] - mtx->m[1][0] ) * s ;
	} else {
		i = 0 ;
		if( mtx->m[1][1] > mtx->m[0][0] ) i = 1 ;
		if( mtx->m[2][2] > mtx->m[i][i] ) i = 2 ;
		j = nxt[i] ;
		k = nxt[j] ;

		s = MT_QuatSafeSqrt( ( mtx->m[i][i] - ( mtx->m[j][j] + mtx->m[k][k] ) ) + 1.0F ) ;

		q[i] = s * 0.5F ;

		if( s != 0.0F ) s = MT_QuatSafeDiv( 0.5F, s ) ;

		q[3] = ( mtx->m[j][k] - mtx->m[k][j] ) * s ;
		q[j] = ( mtx->m[i][j] + mtx->m[j][i] ) * s ;
		q[k] = ( mtx->m[i][k] + mtx->m[k][i] ) * s ;

		quatOut->vx = q[0] ;
		quatOut->vy = q[1] ;
		quatOut->vz = q[2] ;
		quatOut->vw = q[3] ;
	}
}

void MT_QuatSlerp( float t, FVECTOR *quatOut, FVECTOR *qa, FVECTOR *qb )
{
	float	vx, vy, vz, vw ;
	float	omega, cosom, sinom ;
	FVECTOR	func_res, param_x, param_y ;
	FVECTOR	scale_vec, to_vec ;

	vx = qb->vx ;
	vy = qb->vy ;
	vz = qb->vz ;
	vw = qb->vw ;
	cosom = qa->vx * vx + qa->vy * vy + qa->vz * vz + qa->vw * vw ;

	if( cosom < 0.0F ){
		cosom = -cosom ;
		vx = -vx ;
		vy = -vy ;
		vz = -vz ;
		vw = -vw ;
	}
	to_vec.vx = vx ;
	to_vec.vy = vy ;
	to_vec.vz = vz ;
	to_vec.vw = vw ;

	if( ( 1.0F - cosom ) > DELTA ){
		sinom = MT_QuatSafeSqrt( 1.0F - cosom * cosom ) ;
		param_x.vx = sinom ;
		param_y.vx = cosom ;
		MT_Atan2_4( &func_res, &param_y, &param_x ) ;
		omega = func_res.vx ;
		param_x.vx = ( 1.0F - t ) * omega ;
		param_x.vy = t * omega ;
		MT_Sin4( &func_res, &param_x ) ;
		scale_vec.vx = MT_QuatSafeDiv( func_res.vx, sinom ) ;
		scale_vec.vy = MT_QuatSafeDiv( func_res.vy, sinom ) ;
	} else {
		scale_vec.vx = 1.0F - t ;
		scale_vec.vy = t ;
	}


	quatOut->vx = qa->vx * scale_vec.vx + to_vec.vx * scale_vec.vy ;
	quatOut->vy = qa->vy * scale_vec.vx + to_vec.vy * scale_vec.vy ;
	quatOut->vz = qa->vz * scale_vec.vx + to_vec.vz * scale_vec.vy ;
	quatOut->vw = qa->vw * scale_vec.vx + to_vec.vw * scale_vec.vy ;
}

void MT_QuatNormalize( FVECTOR *out, FVECTOR *in )
{

	float dist, square ;

	square = in->vx * in->vx + in->vy * in->vy +
		in->vz * in->vz + in->vw * in->vw ;
	if( square > 0.0F ){
		dist = 1.0F / sqrtf( square ) ;
		out->vx = in->vx * dist ;
		out->vy = in->vy * dist ;
		out->vz = in->vz * dist ;
		out->vw = in->vw * dist ;
	}else{
		*out = *in ;
	}
}

void MT_QuatFromVectors( FVECTOR *quatOut, FVECTOR *va, FVECTOR *vb )
{

	FVECTOR result ;

	result.vx = va->vw * vb->vx + va->vx * vb->vw +
		va->vy * vb->vz - va->vz * vb->vy ;
	result.vy = va->vw * vb->vy + va->vy * vb->vw +
		va->vz * vb->vx - va->vx * vb->vz ;
	result.vz = va->vw * vb->vz + va->vz * vb->vw +
		va->vx * vb->vy - va->vy * vb->vx ;
	result.vw = va->vw * vb->vw - va->vx * vb->vx -
		va->vy * vb->vy - va->vz * vb->vz ;
	*quatOut = result ;

	MT_QuatNormalize( quatOut, quatOut ) ;
}
