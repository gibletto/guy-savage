#include "stage_math.h"
#include "frame_feedback.h"
#include "../../system/libmt/libmt.h"
#include <math.h>

#include "mgs_mathf.h"

#define MGS00_HALF_PI	1.5707964F
#define MGS00_PI		3.1415927F
#define MGS00_NORMAL_EPSILON	1.0e-12F

void MGS00_ApplyMatrix( FVECTOR *out, FMATRIX const *matrix,
	FVECTOR const *vector )
{
	FVECTOR result ;

	result.vx = matrix->m[ 0 ][ 0 ] * vector->vx +
		matrix->m[ 1 ][ 0 ] * vector->vy +
		matrix->m[ 2 ][ 0 ] * vector->vz +
		matrix->m[ 3 ][ 0 ] * vector->vw ;
	result.vy = matrix->m[ 0 ][ 1 ] * vector->vx +
		matrix->m[ 1 ][ 1 ] * vector->vy +
		matrix->m[ 2 ][ 1 ] * vector->vz +
		matrix->m[ 3 ][ 1 ] * vector->vw ;
	result.vz = matrix->m[ 0 ][ 2 ] * vector->vx +
		matrix->m[ 1 ][ 2 ] * vector->vy +
		matrix->m[ 2 ][ 2 ] * vector->vz +
		matrix->m[ 3 ][ 2 ] * vector->vw ;
	result.vw = matrix->m[ 0 ][ 3 ] * vector->vx +
		matrix->m[ 1 ][ 3 ] * vector->vy +
		matrix->m[ 2 ][ 3 ] * vector->vz +
		matrix->m[ 3 ][ 3 ] * vector->vw ;
	*out = result ;
}

void MGS00_MakeDirectionMatrix( FMATRIX *matrix,
	FVECTOR const *direction )
{
	static FVECTOR const forward = { 0.0F, 0.0F, 1.0F, 1.0F } ;
	FVECTOR quaternion ;

	MGS00_QuatBetween( &quaternion, &forward, direction ) ;
	MT_QuatToMatrix( matrix, &quaternion ) ;
}

void MGS00_QuatScaleAngle( float scale, FVECTOR *quat )
{
	FVECTOR axisAngle ;

	MGS00_QuatToAxisAngle( &axisAngle, quat ) ;
	axisAngle.vw *= scale ;
	MGS00_QuatSetValue( quat, &axisAngle ) ;
}

void MGS00_QuatAddNormalized( FVECTOR *out, FVECTOR const *left,
	FVECTOR const *right )
{
	out->vx = left->vx + right->vx ;
	out->vy = left->vy + right->vy ;
	out->vz = left->vz + right->vz ;
	out->vw = left->vw + right->vw ;
	MT_QuatNormalize( out, out ) ;
}

void MGS00_QuatSubtractNormalized( FVECTOR *out, FVECTOR const *left,
	FVECTOR const *right )
{
	out->vx = left->vx - right->vx ;
	out->vy = left->vy - right->vy ;
	out->vz = left->vz - right->vz ;
	out->vw = left->vw - right->vw ;
	MT_QuatNormalize( out, out ) ;
}

void MGS00_QuatNormalizedConjugate( FVECTOR *out,
	FVECTOR const *quat )
{
	*out = *quat ;
	MT_QuatNormalize( out, out ) ;
	out->vx = -out->vx ;
	out->vy = -out->vy ;
	out->vz = -out->vz ;
}

static float cosine( float angle )
{
	float x ;
	float x2 ;
	float x3 ;
	float x5 ;
	float x7 ;
	float x9 ;
	float result ;
	union {
		float value ;
		u_int bits ;
	} sign ;

	sign.value = angle ;
	if( ( int )sign.bits < 0 ){
		x = MGS00_HALF_PI + angle ;
	}else{
		x = MGS00_HALF_PI - angle ;
	}

	x2 = x * x ;
	x3 = x * x2 ;
	x5 = x3 * x2 ;
	x7 = x5 * x2 ;
	x9 = x7 * x2 ;
	result = x + x3 * -0.16666657F ;
	result += x5 * 0.0083330255F ;
	result += x7 * -0.00019807414F ;
	result += x9 * 2.601887E-06F ;
	return result ;
}

static float sine( float angle )
{
	float x ;
	float x2 ;
	float x3 ;
	float x5 ;
	float x7 ;
	float x9 ;
	float result ;
	union {
		float value ;
		u_int bits ;
	} sign ;

	sign.value = angle ;
	x = angle ;
	if( fabsf( angle ) > MGS00_HALF_PI ){
		if( ( int )sign.bits < 0 ){
			x = fabsf( angle ) - MGS00_PI ;
		}else{
			x = MGS00_PI - angle ;
		}
	}

	x2 = x * x ;
	x3 = x * x2 ;
	x5 = x3 * x2 ;
	x7 = x5 * x2 ;
	x9 = x7 * x2 ;
	result = x + x3 * -0.16666657F ;
	result += x5 * 0.0083330255F ;
	result += x7 * -0.00019807414F ;
	result += x9 * 2.601887E-06F ;
	return result ;
}

void MGS00_QuatDiv( FVECTOR *res, FVECTOR *q1,
	FVECTOR *q2 )
{
	FVECTOR	q ;
	FVECTOR	product ;
	FVECTOR	square ;
	float	scale ;

	q = *q2 ;
	q.vx = -q.vx ;
	q.vy = -q.vy ;
	q.vz = -q.vz ;
	MT_QuatFromVectors( &product, q1, &q ) ;
	MT_QuatFromVectors( &square, &q, &q ) ;
	scale = 1.0F / square.vw ;
	res->vx = product.vx * scale ;
	res->vy = product.vy * scale ;
	res->vz = product.vz * scale ;
	res->vw = product.vw * scale ;
}

void MGS00_QuatSetValue( FVECTOR *quat,
	FVECTOR const *axisAngle )
{
	float lengthSq ;
	float scale ;

	lengthSq = axisAngle->vx * axisAngle->vx +
		axisAngle->vy * axisAngle->vy +
		axisAngle->vz * axisAngle->vz ;
	quat->vw = cosine( axisAngle->vw * 0.5F ) ;

	if( lengthSq == 0.0F ){
		scale = 1.0F ;
	}else{
		scale = sqrtf( fabsf(
			( 1.0F - quat->vw * quat->vw ) / lengthSq ) ) ;
	}
	if( axisAngle->vw < 0.0F ) scale = -scale ;
	quat->vx = axisAngle->vx * scale ;
	quat->vy = axisAngle->vy * scale ;
	quat->vz = axisAngle->vz * scale ;
}

void MGS00_QuatExp( FVECTOR *res, FVECTOR *quat )
{
	float length ;
	float scale ;

	length = sqrtf( quat->vx * quat->vx + quat->vy * quat->vy +
		quat->vz * quat->vz ) ;
	if( length > 0.0F ){
		scale = sine( length ) / length ;
	}else{
		scale = 1.0F ;
	}

	res->vx = quat->vx * scale ;
	res->vy = quat->vy * scale ;
	res->vz = quat->vz * scale ;
	res->vw = cosine( length ) ;
}

void MGS00_QuatLnDif( FVECTOR *res, FVECTOR *q1,
	FVECTOR *q2 )
{
	FVECTOR inverse ;
	FVECTOR difference ;
	float length ;
	float scale ;

	MGS00_QuatInverse( &inverse, q1 ) ;
	MT_QuatFromVectors( &difference, &inverse, q2 ) ;
	length = sqrtf( difference.vx * difference.vx +
		difference.vy * difference.vy + difference.vz * difference.vz ) ;
	if( difference.vw != 0.0F ){
		scale = GS_Atanf( length / difference.vw ) ;
	}else{
		scale = MGS00_HALF_PI ;
	}
	if( length != 0.0F ) scale /= length ;

	res->vw = 0.0F ;
	res->vx = difference.vx * scale ;
	res->vy = difference.vy * scale ;
	res->vz = difference.vz * scale ;
}

void MGS00_QuatSquad( float time, FVECTOR *out, FVECTOR *from,
	FVECTOR *fromControl, FVECTOR *toControl,
	FVECTOR *to )
{
	FVECTOR	direct ;
	FVECTOR	control ;
	float	blend ;

	MT_QuatSlerp( time, &direct, from, to ) ;
	MT_QuatSlerp( time, &control, fromControl, toControl ) ;
	blend = 2.0F * time * ( 1.0F - time ) ;
	MT_QuatSlerp( blend, out, &direct, &control ) ;
}

void MGS00_QuatQCompA( FVECTOR *res, FVECTOR *qPrev,
	FVECTOR *q, FVECTOR *qNext )
{
	FVECTOR before ;
	FVECTOR after ;

	MGS00_QuatLnDif( &before, q, qPrev ) ;
	MGS00_QuatLnDif( &after, q, qNext ) ;
	before.vx += after.vx ;
	before.vy += after.vy ;
	before.vz += after.vz ;
	before.vw += after.vw ;
	after.vx = -before.vx * 0.25F ;
	after.vy = -before.vy * 0.25F ;
	after.vz = -before.vz * 0.25F ;
	after.vw = -before.vw * 0.25F ;
	MGS00_QuatExp( &before, &after ) ;
	MT_QuatNormalize( &before, &before ) ;
	MT_QuatFromVectors( res, q, &before ) ;
}

void MGS00_MakeAxisRotation( FMATRIX *matrix, FVECTOR const *axis,
	float angle )
{
	FVECTOR rotation ;
	float lengthSquared ;
	float scale ;

	rotation = *axis ;
	lengthSquared = rotation.vx * rotation.vx +
		rotation.vy * rotation.vy + rotation.vz * rotation.vz ;
	if( MGS00_NORMAL_EPSILON < lengthSquared ){
		scale = 1.0F / sqrtf( lengthSquared ) ;
		rotation.vx *= scale ;
		rotation.vy *= scale ;
		rotation.vz *= scale ;
		rotation.vw *= scale ;
	}
	rotation.vw = angle ;
	MGS00_QuatSetValue( &rotation, &rotation ) ;
	MT_QuatNormalize( &rotation, &rotation ) ;
	MT_QuatToMatrix( matrix, &rotation ) ;
}

void MGS00_MakeBasis( FMATRIX *matrix, FVECTOR const *axis2,
	FVECTOR const *axis1, FVECTOR const *translation )
{
	FMATRIX result ;
	FVECTOR row0 ;
	FVECTOR row1 ;
	FVECTOR row2 ;
	FVECTOR row3 ;
	float lengthSquared ;
	float scale ;

	row2 = *axis2 ;
	row1 = *axis1 ;
	row3 = *translation ;
	row0.vx = row1.vy * row2.vz - row2.vy * row1.vz ;
	row0.vy = row1.vz * row2.vx - row2.vz * row1.vx ;
	row0.vz = row1.vx * row2.vy - row2.vx * row1.vy ;
	row0.vw = row1.vw ;
	lengthSquared = row0.vx * row0.vx + row0.vy * row0.vy +
		row0.vz * row0.vz ;
	if( MGS00_NORMAL_EPSILON < lengthSquared ){
		scale = 1.0F / sqrtf( lengthSquared ) ;
		row0.vx *= scale ;
		row0.vy *= scale ;
		row0.vz *= scale ;
		row0.vw *= scale ;
	}
	result.m[ 0 ][ 0 ] = row0.vx ;
	result.m[ 0 ][ 1 ] = row0.vy ;
	result.m[ 0 ][ 2 ] = row0.vz ;
	result.m[ 0 ][ 3 ] = row0.vw ;
	result.m[ 1 ][ 0 ] = row1.vx ;
	result.m[ 1 ][ 1 ] = row1.vy ;
	result.m[ 1 ][ 2 ] = row1.vz ;
	result.m[ 1 ][ 3 ] = row1.vw ;
	result.m[ 2 ][ 0 ] = row2.vx ;
	result.m[ 2 ][ 1 ] = row2.vy ;
	result.m[ 2 ][ 2 ] = row2.vz ;
	result.m[ 2 ][ 3 ] = row2.vw ;
	result.m[ 3 ][ 0 ] = row3.vx ;
	result.m[ 3 ][ 1 ] = row3.vy ;
	result.m[ 3 ][ 2 ] = row3.vz ;
	result.m[ 3 ][ 3 ] = row3.vw ;
	*matrix = result ;
}

void MGS00_QuatSeparate( FVECTOR *source, FVECTOR *rotation,
	FVECTOR *normal )
{
	FVECTOR	inverse ;
	float	projection ;
	float	length ;
	float	scale ;

	projection = source->vx * normal->vx + source->vy * normal->vy +
		source->vz * normal->vz ;
	length = sqrtf( projection * projection + source->vw * source->vw ) ;
	scale = 1.0F / length ;
	normal->vx *= projection * scale ;
	normal->vy *= projection * scale ;
	normal->vz *= projection * scale ;
	normal->vw = source->vw * scale ;
	MT_QuatNormalize( normal, normal ) ;
	MGS00_QuatInverse( &inverse, normal ) ;
	MT_QuatFromVectors( rotation, source, &inverse ) ;
}

void MGS00_QuatSeparate2( FVECTOR *source, FVECTOR *normal,
	FVECTOR *rotation )
{
	FVECTOR	inverse ;
	float	projection ;
	float	length ;
	float	scale ;

	projection = source->vx * normal->vx + source->vy * normal->vy +
		source->vz * normal->vz ;
	length = sqrtf( projection * projection + source->vw * source->vw ) ;
	scale = 1.0F / length ;
	normal->vx *= projection * scale ;
	normal->vy *= projection * scale ;
	normal->vz *= projection * scale ;
	normal->vw = source->vw * scale ;
	MT_QuatNormalize( normal, normal ) ;
	MGS00_QuatInverse( &inverse, normal ) ;
	MT_QuatFromVectors( rotation, &inverse, source ) ;
}

void MGS00_QuatSlerp( float time, FVECTOR *out, FVECTOR *from,
	FVECTOR *to )
{
	FVECTOR	angles ;
	FVECTOR	scale ;
	FVECTOR	target ;
	FVECTOR	trigonometry ;
	float	cosine ;
	float	sine ;

	target = *to ;
	cosine = from->vx * target.vx + from->vy * target.vy +
		from->vz * target.vz + from->vw * target.vw ;
	if( cosine < 0.0F ){
		cosine = -cosine ;
		target.vx = -target.vx ;
		target.vy = -target.vy ;
		target.vz = -target.vz ;
		target.vw = -target.vw ;
	}
	if( 0.1F < 1.0F - cosine ){
		sine = sqrtf( 1.0F - cosine * cosine ) ;
		angles.vx = sine ;
		trigonometry.vx = cosine ;
		MT_Atan2_4( &trigonometry, &trigonometry, &angles ) ;
		angles.vx = ( 1.0F - time ) * trigonometry.vx ;
		angles.vy = time * trigonometry.vx ;
		MT_Sin4( &trigonometry, &angles ) ;
		scale.vx = trigonometry.vx / sine ;
		scale.vy = trigonometry.vy / sine ;
	}else{
		scale.vx = 1.0F - time ;
		scale.vy = time ;
	}
	out->vx = from->vx * scale.vx + target.vx * scale.vy ;
	out->vy = from->vy * scale.vx + target.vy * scale.vy ;
	out->vz = from->vz * scale.vx + target.vz * scale.vy ;
	out->vw = from->vw * scale.vx + target.vw * scale.vy ;
}

void MGS00_EulerToQuatZYX( FVECTOR *quat,
	FVECTOR const *euler )
{
	FVECTOR	cosine ;
	FVECTOR	halfEuler ;
	FVECTOR	sine ;
	float	cpcy ;
	float	spsy ;

	halfEuler.vx = euler->vx * 0.5F ;
	halfEuler.vy = euler->vy * 0.5F ;
	halfEuler.vz = euler->vz * 0.5F ;
	MT_Cos4( &cosine, &halfEuler ) ;
	MT_Sin4( &sine, &halfEuler ) ;
	cpcy = cosine.vy * cosine.vz ;
	spsy = sine.vy * sine.vz ;
	quat->vx = sine.vx * cpcy - cosine.vx * spsy ;
	quat->vy = cosine.vx * sine.vy * cosine.vz +
		sine.vx * cosine.vy * sine.vz ;
	quat->vz = cosine.vx * cosine.vy * sine.vz -
		sine.vx * sine.vy * cosine.vz ;
	quat->vw = cosine.vx * cpcy + sine.vx * spsy ;
}

void MGS00_QuatToEulerZYX( FVECTOR *euler,
	FVECTOR *quat )
{
	FMATRIX	matrix ;
	FVECTOR	cosine ;
	FVECTOR	sine ;
	float	inverse ;

	MT_QuatToMatrix( &matrix, quat ) ;
	sine.vy = -matrix.m[ 2 ][ 0 ] ;
	cosine.vy = sqrtf( fabsf( 1.0F - sine.vy * sine.vy ) ) ;
	if( sine.vy != 1.0F && sine.vy != -1.0F ){
		inverse = 1.0F / cosine.vy ;
		cosine.vx = matrix.m[ 2 ][ 2 ] * inverse ;
		sine.vx = matrix.m[ 2 ][ 1 ] * inverse ;
		cosine.vz = matrix.m[ 0 ][ 0 ] * inverse ;
		sine.vz = matrix.m[ 1 ][ 0 ] * inverse ;
	}else{
		cosine.vx = matrix.m[ 1 ][ 1 ] ;
		sine.vx = -matrix.m[ 1 ][ 2 ] ;
		cosine.vz = 1.0F ;
		sine.vz = 0.0F ;
	}
	MT_Atan2_4( euler, &sine, &cosine ) ;
}

void MGS00_QuatToEulerYZX( FVECTOR *euler,
	FVECTOR *quat )
{
	FMATRIX	matrix ;
	FVECTOR	cosine ;
	FVECTOR	sine ;
	float	inverse ;

	MT_QuatToMatrix( &matrix, quat ) ;
	sine.vz = matrix.m[ 0 ][ 1 ] ;
	cosine.vz = sqrtf( fabsf( 1.0F - sine.vz * sine.vz ) ) ;
	if( sine.vz != 1.0F && sine.vz != -1.0F ){
		inverse = 1.0F / cosine.vz ;
		sine.vx = -matrix.m[ 2 ][ 1 ] * inverse ;
		cosine.vx = matrix.m[ 1 ][ 1 ] * inverse ;
		sine.vy = -matrix.m[ 0 ][ 2 ] * inverse ;
		cosine.vy = matrix.m[ 0 ][ 0 ] * inverse ;
	}else{
		cosine.vx = matrix.m[ 2 ][ 1 ] / sine.vz ;
		sine.vx = -matrix.m[ 2 ][ 2 ] / sine.vz ;
		cosine.vy = 1.0F ;
		sine.vy = 0.0F ;
	}
	MT_Atan2_4( euler, &sine, &cosine ) ;
}

void MGS00_EulerToQuatYZX( FVECTOR *quat,
	FVECTOR const *euler )
{
	FVECTOR	cosine ;
	FVECTOR	halfEuler ;
	FVECTOR	sine ;

	halfEuler.vx = euler->vx * 0.5F ;
	halfEuler.vy = euler->vy * 0.5F ;
	halfEuler.vz = euler->vz * 0.5F ;
	MT_Cos4( &cosine, &halfEuler ) ;
	MT_Sin4( &sine, &halfEuler ) ;
	quat->vx = sine.vx * cosine.vy * cosine.vz +
		cosine.vx * sine.vy * sine.vz ;
	quat->vy = sine.vx * cosine.vy * sine.vz +
		cosine.vx * sine.vy * cosine.vz ;
	quat->vz = cosine.vx * cosine.vy * sine.vz -
		sine.vx * sine.vy * cosine.vz ;
	quat->vw = cosine.vx * cosine.vy * cosine.vz -
		sine.vx * sine.vy * sine.vz ;
}
