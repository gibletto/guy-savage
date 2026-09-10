#include "mgs_type.h"
#include "libhzx.h"

#include <math.h>
#include "libmt.h"

typedef union __attribute__(( may_alias )) _COL_ALIAS_VECTOR {
	FVECTOR	value ;
} COL_ALIAS_VECTOR ;

#define COL_SHAPE_POS( obj )	( &( ( COL_ALIAS_VECTOR * )( obj )->xform.m[ 3 ] )->value )

#define COL_SHAPETEST_ZERO_EPSILON		1e-06f
#define COL_SHAPETEST_LENSQ_EPSILON		1e-12f
#define COL_SHAPETEST_SEGSEG_EPSILON	1e-05f

static void	transform_point( FVECTOR *out, FVECTOR *in, FMATRIX *matrix ) ;
static int	is_identity_basis( FMATRIX *m ) ;
static void	sphere_surface_point( FVECTOR *out, FVECTOR *center, FVECTOR *toward, float radius ) ;

static __attribute__(( noinline, noclone, noipa )) float col_shapetest_rsqrt( float value )
{
	return 1.0f / sqrtf( value ) ;
}

static __attribute__(( noinline, noclone, noipa )) float col_shapetest_sqrt( float value )
{
	value = sqrtf( value ) ;
	return value ;
}

static void transform_point( FVECTOR *out, FVECTOR *in, FMATRIX *matrix )
{
	float	x, y, z ;

	x = in->vx ;
	y = in->vy ;
	z = in->vz ;

	out->vx = x * matrix->m[ 0 ][ 0 ] + y * matrix->m[ 1 ][ 0 ] + z * matrix->m[ 2 ][ 0 ] + matrix->m[ 3 ][ 0 ] ;
	out->vy = x * matrix->m[ 0 ][ 1 ] + y * matrix->m[ 1 ][ 1 ] + z * matrix->m[ 2 ][ 1 ] + matrix->m[ 3 ][ 1 ] ;
	out->vz = x * matrix->m[ 0 ][ 2 ] + y * matrix->m[ 1 ][ 2 ] + z * matrix->m[ 2 ][ 2 ] + matrix->m[ 3 ][ 2 ] ;
	out->vw = matrix->m[ 3 ][ 3 ] ;
}

static int is_identity_basis( FMATRIX *m )
{
	if( m->m[ 0 ][ 0 ] != 1.0f || m->m[ 0 ][ 1 ] != 0.0f || m->m[ 0 ][ 2 ] != 0.0f ) return FALSE ;
	if( m->m[ 1 ][ 0 ] != 0.0f || m->m[ 1 ][ 1 ] != 1.0f || m->m[ 1 ][ 2 ] != 0.0f ) return FALSE ;
	if( m->m[ 2 ][ 0 ] != 0.0f || m->m[ 2 ][ 1 ] != 0.0f || m->m[ 2 ][ 2 ] != 1.0f ) return FALSE ;
	return TRUE ;
}

static void sphere_surface_point( FVECTOR *out, FVECTOR *center, FVECTOR *toward, float radius )
{
	float	dx, dy, dz, lenSq, invLen ;

	dx = toward->vx - center->vx ;
	dy = toward->vy - center->vy ;
	dz = toward->vz - center->vz ;

	if( fabsf( dx ) < COL_SHAPETEST_ZERO_EPSILON && fabsf( dy ) < COL_SHAPETEST_ZERO_EPSILON &&
		fabsf( dz ) < COL_SHAPETEST_ZERO_EPSILON ){
		*out = *toward ;
		return ;
	}

	lenSq = dx*dx + dy*dy + dz*dz ;
	if( lenSq > COL_SHAPETEST_LENSQ_EPSILON ){
		invLen = col_shapetest_rsqrt( lenSq ) ;
		dx *= invLen ;
		dy *= invLen ;
		dz *= invLen ;
	}

	out->vx = center->vx + dx * radius ;
	out->vy = center->vy + dy * radius ;
	out->vz = center->vz + dz * radius ;
}

int COL_TestSphereSphere( COL_OBJ *sphereA, COL_OBJ *sphereB )
{
	FVECTOR	*posA, *posB ;
	float	sumR, dx, dy, dz ;
	int		hit ;

	posA = COL_SHAPE_POS( sphereA ) ;
	posB = COL_SHAPE_POS( sphereB ) ;
	sumR = sphereA->radius + sphereB->radius ;

	dx = posA->vx - posB->vx ;
	dy = posA->vy - posB->vy ;
	dz = posA->vz - posB->vz ;
	hit = FALSE ;

	if( dx*dx + dy*dy + dz*dz <= sumR*sumR ){
		if( sphereA->flags & COL_FLAG_WANT_CONTACT ){
			sphere_surface_point( &sphereA->contact_point, posA, posB, sphereA->radius ) ;
		}
		hit = TRUE ;
		if( sphereB->flags & COL_FLAG_WANT_CONTACT ){
			sphere_surface_point( &sphereB->contact_point, posB, posA, sphereB->radius ) ;
		}
	}
	return hit ;
}

int COL_TestSphereSegment( COL_OBJ *sphere, COL_OBJ *other, FVECTOR *segP1, FVECTOR *segP2 )
{
	FVECTOR	*pos, nearest ;
	float	dx, dy, dz ;
	int		hit ;

	pos = COL_SHAPE_POS( sphere ) ;
	COL_NearestPointOnSegment( segP1, segP2, pos, &nearest ) ;

	dx = pos->vx - nearest.vx ;
	dy = pos->vy - nearest.vy ;
	dz = pos->vz - nearest.vz ;
	hit = FALSE ;

	if( dx*dx + dy*dy + dz*dz <= sphere->radius * sphere->radius ){
		if( other->flags & COL_FLAG_WANT_CONTACT ) other->contact_point = nearest ;
		if( sphere->flags & COL_FLAG_WANT_CONTACT ) sphere->contact_point = nearest ;
		hit = TRUE ;
	}
	return hit ;
}

int COL_TestSphereBox( COL_OBJ *sphere, COL_OBJ *box )
{
	FMATRIX	invBasis ;
	FVECTOR	local ;
	float	sumR, ex, ey, ez, cx, cy, cz ;
	int		axisX, axisY, axisZ ;

	sumR = sphere->radius + box->radius ;
	if( fabsf( COL_SHAPE_POS( sphere )->vx - COL_SHAPE_POS( box )->vx ) > sumR ) return FALSE ;
	if( fabsf( COL_SHAPE_POS( sphere )->vy - COL_SHAPE_POS( box )->vy ) > sumR ) return FALSE ;
	if( fabsf( COL_SHAPE_POS( sphere )->vz - COL_SHAPE_POS( box )->vz ) > sumR ) return FALSE ;

	MT_InversMatrix( &invBasis, &box->xform ) ;
	transform_point( &local, COL_SHAPE_POS( sphere ), &invBasis ) ;

	ex = box->prev_pos.vx ;
	ey = box->prev_pos.vy ;
	ez = box->prev_pos.vz ;

	if( fabsf( local.vx ) >= ex + sphere->radius ) return FALSE ;
	if( fabsf( local.vy ) >= ey + sphere->radius ) return FALSE ;
	if( fabsf( local.vz ) >= ez + sphere->radius ) return FALSE ;

	axisX = 0 ; cx = -ex ;
	if( local.vx >= -ex ){
		if( local.vx > ex ){ cx = ex ; axisX = 2 ; }
		else { cx = local.vx ; axisX = 1 ; }
	}
	axisY = 0 ; cy = -ey ;
	if( local.vy >= -ey ){
		if( local.vy > ey ){ cy = ey ; axisY = 2 ; }
		else { cy = local.vy ; axisY = 1 ; }
	}
	axisZ = 0 ; cz = -ez ;
	if( local.vz >= -ez ){
		if( local.vz > ez ){ cz = ez ; axisZ = 2 ; }
		else { cz = local.vz ; axisZ = 1 ; }
	}

	if( !( axisX == 1 && axisY == 1 ) && !( axisY == 1 && axisZ == 1 ) && !( axisZ == 1 && axisX == 1 ) ){
		if( ( local.vx-cx )*( local.vx-cx ) + ( local.vy-cy )*( local.vy-cy ) + ( local.vz-cz )*( local.vz-cz ) >=
			sphere->radius * sphere->radius )
			return FALSE ;
	}

	if( sphere->flags & COL_FLAG_WANT_CONTACT ) sphere->contact_point = *COL_SHAPE_POS( box ) ;
	if( box->flags & COL_FLAG_WANT_CONTACT ) box->contact_point = *COL_SHAPE_POS( sphere ) ;
	return TRUE ;
}

int COL_TestSegmentBox( COL_OBJ *other, COL_OBJ *box, FVECTOR *segP1, FVECTOR *segP2 )
{
	FVECTOR	mid, half, localP1, localP2, nearest ;
	float	ex, ey, ez, dx, dy, dz ;

	if( segP1 == segP2 || ( segP1->vx == segP2->vx && segP1->vy == segP2->vy && segP1->vz == segP2->vz ) )
		return FALSE ;

	ex = box->prev_pos.vx ;
	ey = box->prev_pos.vy ;
	ez = box->prev_pos.vz ;

	if( is_identity_basis( &box->xform ) ){
		mid.vx = ( segP1->vx + segP2->vx ) * 0.5f ;
		mid.vy = ( segP1->vy + segP2->vy ) * 0.5f ;
		mid.vz = ( segP1->vz + segP2->vz ) * 0.5f ;
		half.vx = fabsf( ( segP1->vx - segP2->vx ) * 0.5f ) ;
		half.vy = fabsf( ( segP1->vy - segP2->vy ) * 0.5f ) ;
		half.vz = fabsf( ( segP1->vz - segP2->vz ) * 0.5f ) ;

		if( fabsf( COL_SHAPE_POS( box )->vx - mid.vx ) > ex + half.vx ) return FALSE ;
		if( fabsf( COL_SHAPE_POS( box )->vy - mid.vy ) > ey + half.vy ) return FALSE ;
		if( fabsf( COL_SHAPE_POS( box )->vz - mid.vz ) > ez + half.vz ) return FALSE ;

		if( !COL_SegmentIntersectsAABB( &segP1->vx, &segP2->vx, &COL_SHAPE_POS( box )->vx, &box->prev_pos.vx ) )
			return FALSE ;
	}else{
		FVECTOR	zero ;

		zero.vx = 0.0f ; zero.vy = 0.0f ; zero.vz = 0.0f ;

		dx = segP1->vx - COL_SHAPE_POS( box )->vx ;
		dy = segP1->vy - COL_SHAPE_POS( box )->vy ;
		dz = segP1->vz - COL_SHAPE_POS( box )->vz ;
		localP1.vx = dx*box->xform.m[ 0 ][ 0 ] + dy*box->xform.m[ 1 ][ 0 ] + dz*box->xform.m[ 2 ][ 0 ] ;
		localP1.vy = dx*box->xform.m[ 0 ][ 1 ] + dy*box->xform.m[ 1 ][ 1 ] + dz*box->xform.m[ 2 ][ 1 ] ;
		localP1.vz = dx*box->xform.m[ 0 ][ 2 ] + dy*box->xform.m[ 1 ][ 2 ] + dz*box->xform.m[ 2 ][ 2 ] ;

		dx = segP2->vx - COL_SHAPE_POS( box )->vx ;
		dy = segP2->vy - COL_SHAPE_POS( box )->vy ;
		dz = segP2->vz - COL_SHAPE_POS( box )->vz ;
		localP2.vx = dx*box->xform.m[ 0 ][ 0 ] + dy*box->xform.m[ 1 ][ 0 ] + dz*box->xform.m[ 2 ][ 0 ] ;
		localP2.vy = dx*box->xform.m[ 0 ][ 1 ] + dy*box->xform.m[ 1 ][ 1 ] + dz*box->xform.m[ 2 ][ 1 ] ;
		localP2.vz = dx*box->xform.m[ 0 ][ 2 ] + dy*box->xform.m[ 1 ][ 2 ] + dz*box->xform.m[ 2 ][ 2 ] ;

		mid.vx = ( localP1.vx + localP2.vx ) * 0.5f ;
		mid.vy = ( localP1.vy + localP2.vy ) * 0.5f ;
		mid.vz = ( localP1.vz + localP2.vz ) * 0.5f ;
		half.vx = fabsf( ( localP1.vx - localP2.vx ) * 0.5f ) ;
		half.vy = fabsf( ( localP1.vy - localP2.vy ) * 0.5f ) ;
		half.vz = fabsf( ( localP1.vz - localP2.vz ) * 0.5f ) ;

		if( fabsf( mid.vx ) > ex + half.vx ) return FALSE ;
		if( fabsf( mid.vy ) > ey + half.vy ) return FALSE ;
		if( fabsf( mid.vz ) > ez + half.vz ) return FALSE ;

		if( !COL_SegmentIntersectsAABB( &localP1.vx, &localP2.vx, &zero.vx, &box->prev_pos.vx ) )
			return FALSE ;
	}

	if( ( other->flags & COL_FLAG_WANT_CONTACT ) || ( box->flags & COL_FLAG_WANT_CONTACT ) ){
		COL_NearestPointOnSegment( segP1, segP2, COL_SHAPE_POS( box ), &nearest ) ;
		if( other->flags & COL_FLAG_WANT_CONTACT ) other->contact_point = nearest ;
		if( box->flags & COL_FLAG_WANT_CONTACT ) box->contact_point = nearest ;
	}
	return TRUE ;
}

int COL_TestBoxBox( COL_OBJ *boxA, COL_OBJ *boxB )
{
	float	sumR ;

	sumR = boxA->radius + boxB->radius ;
	if( fabsf( COL_SHAPE_POS( boxA )->vx - COL_SHAPE_POS( boxB )->vx ) > sumR ) return FALSE ;
	if( fabsf( COL_SHAPE_POS( boxA )->vy - COL_SHAPE_POS( boxB )->vy ) > sumR ) return FALSE ;
	if( fabsf( COL_SHAPE_POS( boxA )->vz - COL_SHAPE_POS( boxB )->vz ) > sumR ) return FALSE ;

	if( is_identity_basis( &boxA->xform ) && is_identity_basis( &boxB->xform ) ){
		if( fabsf( COL_SHAPE_POS( boxA )->vx - COL_SHAPE_POS( boxB )->vx ) > boxA->prev_pos.vx + boxB->prev_pos.vx )
			return FALSE ;
		if( fabsf( COL_SHAPE_POS( boxA )->vy - COL_SHAPE_POS( boxB )->vy ) > boxA->prev_pos.vy + boxB->prev_pos.vy )
			return FALSE ;
		if( fabsf( COL_SHAPE_POS( boxA )->vz - COL_SHAPE_POS( boxB )->vz ) > boxA->prev_pos.vz + boxB->prev_pos.vz )
			return FALSE ;
	}else{
		if( !COL_TestBoxBoxSAT( &boxA->xform, &boxA->prev_pos.vx, &boxB->xform, &boxB->prev_pos.vx ) )
			return FALSE ;
	}

	if( boxA->flags & COL_FLAG_WANT_CONTACT ) boxA->contact_point = *COL_SHAPE_POS( boxB ) ;
	if( boxB->flags & COL_FLAG_WANT_CONTACT ) boxB->contact_point = *COL_SHAPE_POS( boxA ) ;
	return TRUE ;
}

int COL_TestCapsuleSphere( COL_OBJ *capsule, COL_OBJ *sphere )
{
	FVECTOR	top, bottom, nearest, contact ;
	FVECTOR	*spherePos ;
	float	sumR, dx, dy, dz ;
	int		hit ;

	transform_point( &top, &capsule->capsule_p0, &capsule->xform ) ;
	transform_point( &bottom, &capsule->capsule_p1, &capsule->xform ) ;

	spherePos = COL_SHAPE_POS( sphere ) ;
	COL_NearestPointOnSegment( &top, &bottom, spherePos, &nearest ) ;

	sumR = capsule->radius + sphere->radius ;
	dx = spherePos->vx - nearest.vx ;
	dy = spherePos->vy - nearest.vy ;
	dz = spherePos->vz - nearest.vz ;
	hit = FALSE ;

	if( dx*dx + dy*dy + dz*dz <= sumR*sumR ){
		if( ( capsule->flags & COL_FLAG_WANT_CONTACT ) || ( sphere->flags & COL_FLAG_WANT_CONTACT ) ){
			AN_VecLerp( 0.5f, &contact, spherePos, &nearest ) ;
			if( capsule->flags & COL_FLAG_WANT_CONTACT ) capsule->contact_point = contact ;
			if( sphere->flags & COL_FLAG_WANT_CONTACT ) sphere->contact_point = contact ;
		}
		hit = TRUE ;
	}
	return hit ;
}

int COL_TestCapsuleSegment( COL_OBJ *capsule, COL_OBJ *other, FVECTOR *segP1, FVECTOR *segP2, FVECTOR *point )
{
	FVECTOR	top, bottom, closeA, closeB, mid, normal, segMid ;
	FVECTOR	*capsulePos ;
	float	threshold, dx, dy, dz ;
	int		hit ;

	capsulePos = COL_SHAPE_POS( capsule ) ;
	threshold = COL_GetShapeRadius( other ) * 0.5f + capsule->prev_pos.vz ;

	if( point == NULL ){
		AN_VecLerp( 0.5f, &segMid, segP2, segP1 ) ;
		dx = segMid.vx - capsulePos->vx ;
		dy = segMid.vy - capsulePos->vy ;
		dz = segMid.vz - capsulePos->vz ;
	}else{
		dx = point->vx - capsulePos->vx ;
		dy = point->vy - capsulePos->vy ;
		dz = point->vz - capsulePos->vz ;
	}
	if( threshold*threshold < dx*dx + dy*dy + dz*dz ) return FALSE ;

	transform_point( &top, &capsule->capsule_p0, &capsule->xform ) ;
	transform_point( &bottom, &capsule->capsule_p1, &capsule->xform ) ;

	COL_ClosestPtSegmentSegment( COL_SHAPETEST_SEGSEG_EPSILON, &top, &bottom, segP1, segP2, 0,
		&closeA, &closeB, &mid, &normal ) ;

	hit = FALSE ;
	if( normal.vx*normal.vx + normal.vy*normal.vy + normal.vz*normal.vz < capsule->radius * capsule->radius ){
		if( capsule->flags & COL_FLAG_WANT_CONTACT ) capsule->contact_point = mid ;
		if( other->flags & COL_FLAG_WANT_CONTACT ) other->contact_point = mid ;
		hit = TRUE ;
	}
	return hit ;
}

int COL_TestCapsuleCapsule( COL_OBJ *capsuleA, COL_OBJ *capsuleB )
{
	FVECTOR	topA, bottomA, topB, bottomB, closeA, closeB, mid, normal ;
	float	sumR, dx, dy, dz ;
	int		hit ;

	sumR = capsuleA->prev_pos.vz + capsuleB->prev_pos.vz ;
	dx = COL_SHAPE_POS( capsuleA )->vx - COL_SHAPE_POS( capsuleB )->vx ;
	dy = COL_SHAPE_POS( capsuleA )->vy - COL_SHAPE_POS( capsuleB )->vy ;
	dz = COL_SHAPE_POS( capsuleA )->vz - COL_SHAPE_POS( capsuleB )->vz ;
	hit = FALSE ;

	if( dx*dx + dy*dy + dz*dz <= sumR*sumR ){
		transform_point( &topA, &capsuleA->capsule_p0, &capsuleA->xform ) ;
		transform_point( &bottomA, &capsuleA->capsule_p1, &capsuleA->xform ) ;
		transform_point( &topB, &capsuleB->capsule_p0, &capsuleB->xform ) ;
		transform_point( &bottomB, &capsuleB->capsule_p1, &capsuleB->xform ) ;

		COL_ClosestPtSegmentSegment( COL_SHAPETEST_SEGSEG_EPSILON, &topA, &bottomA, &topB, &bottomB, 0,
			&closeA, &closeB, &mid, &normal ) ;

		sumR = capsuleA->radius + capsuleB->radius ;
		if( normal.vx*normal.vx + normal.vy*normal.vy + normal.vz*normal.vz < sumR*sumR ){
			if( capsuleA->flags & COL_FLAG_WANT_CONTACT ) capsuleA->contact_point = mid ;
			if( capsuleB->flags & COL_FLAG_WANT_CONTACT ) capsuleB->contact_point = mid ;
			hit = TRUE ;
		}
	}
	return hit ;
}

int COL_TestSegmentSphere( COL_OBJ *segmentShape, COL_OBJ *sphere )
{
	FVECTOR	nearest, contact ;
	FVECTOR	*spherePos ;
	float	sumR, dx, dy, dz ;
	int		hit ;

	spherePos = COL_SHAPE_POS( sphere ) ;
	COL_NearestPointOnSegment( COL_SHAPE_POS( segmentShape ), &segmentShape->capsule_p0, spherePos, &nearest ) ;

	sumR = segmentShape->radius + sphere->radius ;
	dx = spherePos->vx - nearest.vx ;
	dy = spherePos->vy - nearest.vy ;
	dz = spherePos->vz - nearest.vz ;
	hit = FALSE ;

	if( dx*dx + dy*dy + dz*dz <= sumR*sumR ){
		if( ( segmentShape->flags & COL_FLAG_WANT_CONTACT ) || ( sphere->flags & COL_FLAG_WANT_CONTACT ) ){
			AN_VecLerp( 0.5f, &contact, spherePos, &nearest ) ;
			if( segmentShape->flags & COL_FLAG_WANT_CONTACT ) segmentShape->contact_point = contact ;
			if( sphere->flags & COL_FLAG_WANT_CONTACT ) segmentShape->contact_point = contact ;
		}
		hit = TRUE ;
	}
	return hit ;
}

int COL_TestSegmentSegment( COL_OBJ *shapeA, COL_OBJ *other, FVECTOR *segP1, FVECTOR *segP2, FVECTOR *point )
{
	FVECTOR	segAMid, otherMid, closeA, closeB, mid, normal ;
	float	threshold, dx, dy, dz ;
	int		hit ;

	dx = COL_SHAPE_POS( shapeA )->vx - shapeA->capsule_p0.vx ;
	dy = COL_SHAPE_POS( shapeA )->vy - shapeA->capsule_p0.vy ;
	dz = COL_SHAPE_POS( shapeA )->vz - shapeA->capsule_p0.vz ;
	threshold = COL_GetShapeRadius( other ) * 0.5f + col_shapetest_sqrt( dx*dx + dy*dy + dz*dz ) * 0.5f + shapeA->radius ;

	AN_VecLerp( 0.5f, &segAMid, COL_SHAPE_POS( shapeA ), &shapeA->capsule_p0 ) ;

	if( point == NULL ){
		AN_VecLerp( 0.5f, &otherMid, segP2, segP1 ) ;
		dx = otherMid.vx - segAMid.vx ;
		dy = otherMid.vy - segAMid.vy ;
		dz = otherMid.vz - segAMid.vz ;
	}else{
		dx = point->vx - segAMid.vx ;
		dy = point->vy - segAMid.vy ;
		dz = point->vz - segAMid.vz ;
	}
	if( threshold*threshold < dx*dx + dy*dy + dz*dz ) return FALSE ;

	COL_ClosestPtSegmentSegment( COL_SHAPETEST_SEGSEG_EPSILON, COL_SHAPE_POS( shapeA ), &shapeA->capsule_p0,
		segP1, segP2, 0, &closeA, &closeB, &mid, &normal ) ;

	hit = FALSE ;
	if( normal.vx*normal.vx + normal.vy*normal.vy + normal.vz*normal.vz < shapeA->radius * shapeA->radius ){
		if( shapeA->flags & COL_FLAG_WANT_CONTACT ) shapeA->contact_point = mid ;
		if( other->flags & COL_FLAG_WANT_CONTACT ) other->contact_point = mid ;
		hit = TRUE ;
	}
	return hit ;
}

int COL_TestHitOriented( COL_OBJ *actorA, COL_OBJ *actorB )
{
	FVECTOR	top, bottom, otherMid, closeA, closeB, mid, normal ;
	float	threshold, sumR, dx, dy, dz ;
	int		hit ;

	dx = COL_SHAPE_POS( actorB )->vx - actorB->capsule_p0.vx ;
	dy = COL_SHAPE_POS( actorB )->vy - actorB->capsule_p0.vy ;
	dz = COL_SHAPE_POS( actorB )->vz - actorB->capsule_p0.vz ;
	threshold = actorA->prev_pos.vz + col_shapetest_sqrt( dx*dx + dy*dy + dz*dz ) * 0.5f + actorB->radius ;

	AN_VecLerp( 0.5f, &otherMid, COL_SHAPE_POS( actorB ), &actorB->capsule_p0 ) ;
	dx = COL_SHAPE_POS( actorA )->vx - otherMid.vx ;
	dy = COL_SHAPE_POS( actorA )->vy - otherMid.vy ;
	dz = COL_SHAPE_POS( actorA )->vz - otherMid.vz ;

	hit = FALSE ;
	if( dx*dx + dy*dy + dz*dz <= threshold*threshold ){
		transform_point( &top, &actorA->capsule_p0, &actorA->xform ) ;
		transform_point( &bottom, &actorA->capsule_p1, &actorA->xform ) ;

		COL_ClosestPtSegmentSegment( COL_SHAPETEST_SEGSEG_EPSILON, &top, &bottom,
			COL_SHAPE_POS( actorB ), &actorB->capsule_p0, 0, &closeA, &closeB, &mid, &normal ) ;

		sumR = actorA->radius + actorB->radius ;
		if( normal.vx*normal.vx + normal.vy*normal.vy + normal.vz*normal.vz < sumR*sumR ){
			if( actorA->flags & COL_FLAG_WANT_CONTACT ) actorA->contact_point = mid ;
			if( actorB->flags & COL_FLAG_WANT_CONTACT ) actorB->contact_point = mid ;
			hit = TRUE ;
		}
	}
	return hit ;
}

int COL_TestHitSegments( COL_OBJ *actorA, COL_OBJ *actorB )
{
	FVECTOR	midA, midB, closeA, closeB, mid, normal ;
	float	sumR, dxA, dyA, dzA, dxB, dyB, dzB, dx, dy, dz ;
	int		hit ;

	dxA = COL_SHAPE_POS( actorA )->vx - actorA->capsule_p0.vx ;
	dyA = COL_SHAPE_POS( actorA )->vy - actorA->capsule_p0.vy ;
	dzA = COL_SHAPE_POS( actorA )->vz - actorA->capsule_p0.vz ;
	dxB = COL_SHAPE_POS( actorB )->vx - actorB->capsule_p0.vx ;
	dyB = COL_SHAPE_POS( actorB )->vy - actorB->capsule_p0.vy ;
	dzB = COL_SHAPE_POS( actorB )->vz - actorB->capsule_p0.vz ;

	sumR = col_shapetest_sqrt( dxA*dxA + dyA*dyA + dzA*dzA ) * 0.5f + actorA->radius +
		col_shapetest_sqrt( dxB*dxB + dyB*dyB + dzB*dzB ) * 0.5f + actorB->radius ;

	AN_VecLerp( 0.5f, &midA, COL_SHAPE_POS( actorA ), &actorA->capsule_p0 ) ;
	AN_VecLerp( 0.5f, &midB, COL_SHAPE_POS( actorB ), &actorB->capsule_p0 ) ;

	dx = midA.vx - midB.vx ;
	dy = midA.vy - midB.vy ;
	dz = midA.vz - midB.vz ;

	hit = FALSE ;
	if( dx*dx + dy*dy + dz*dz <= sumR*sumR ){
		COL_ClosestPtSegmentSegment( COL_SHAPETEST_SEGSEG_EPSILON, COL_SHAPE_POS( actorA ), &actorA->capsule_p0,
			COL_SHAPE_POS( actorB ), &actorB->capsule_p0, 0, &closeA, &closeB, &mid, &normal ) ;

		sumR = actorA->radius + actorB->radius ;
		if( normal.vx*normal.vx + normal.vy*normal.vy + normal.vz*normal.vz < sumR*sumR ){
			if( actorA->flags & COL_FLAG_WANT_CONTACT ) actorA->contact_point = mid ;
			if( actorB->flags & COL_FLAG_WANT_CONTACT ) actorB->contact_point = mid ;
			hit = TRUE ;
		}
	}
	return hit ;
}
