#include <math.h>

#include "mgs_type.h"
#include "libhzx.h"

#define COL_CONTACT_EPSILON		1e-5f
#define COL_CONTACT_HPT_WINDOW	120.0f

#define COL_CONTACT_WEIGHT_MIN	0x1.99999ap-3f
#define COL_CONTACT_WEIGHT_MAX	0x1.99999ap-1f

static inline __attribute__(( always_inline )) void transform_local_point( FMATRIX *xform,
	FVECTOR *local, FVECTOR *out ) ;

static __attribute__(( noinline, noclone, noipa )) float col_contact_sqrt( float value )
{
	value = sqrtf( value ) ;
	return value ;
}


static int col_contact_ee_zero( float value )
{
	union {
		float	value ;
		u_int	word ;
	} bits ;

	bits.value = value ;
	return ( bits.word & 0x7f800000U ) == 0 ;
}

static inline __attribute__(( always_inline )) float col_contact_lensq( float x, float y, float z )
{
	return x * x + y * y + z * z ;
}

static inline __attribute__(( always_inline )) void col_contact_vu_sub( FVECTOR *out,
	FVECTOR const *lhs, FVECTOR const *rhs )
{
	FVECTOR	value ;

	value.vx = lhs->vx - rhs->vx ;
	value.vy = lhs->vy - rhs->vy ;
	value.vz = lhs->vz - rhs->vz ;
	value.vw = lhs->vw - rhs->vw ;
	*out = value ;
}

static inline __attribute__(( always_inline )) void col_contact_vu_scale( FVECTOR *out,
	FVECTOR const *in, float scale )
{
	FVECTOR	value ;

	value.vx = in->vx * scale ;
	value.vy = in->vy * scale ;
	value.vz = in->vz * scale ;
	value.vw = in->vw * scale ;
	*out = value ;
}

static inline __attribute__(( always_inline )) void col_contact_vu_add_xyz( FVECTOR *out,
	FVECTOR const *lhs, FVECTOR const *rhs )
{
	out->vx = lhs->vx + rhs->vx ;
	out->vy = lhs->vy + rhs->vy ;
	out->vz = lhs->vz + rhs->vz ;
}

static inline __attribute__(( always_inline )) void col_contact_vu_add( FVECTOR *out,
	FVECTOR const *lhs, FVECTOR const *rhs )
{
	FVECTOR	value ;

	value.vx = lhs->vx + rhs->vx ;
	value.vy = lhs->vy + rhs->vy ;
	value.vz = lhs->vz + rhs->vz ;
	value.vw = lhs->vw + rhs->vw ;
	*out = value ;
}

static inline __attribute__(( always_inline )) void col_contact_vu_blend( FVECTOR *pos,
	FVECTOR const *base, float weight )
{
	pos->vx += weight * ( base->vx - pos->vx ) ;
	pos->vy += weight * ( base->vy - pos->vy ) ;
	pos->vz += weight * ( base->vz - pos->vz ) ;
	pos->vw += weight * ( base->vw - pos->vw ) ;
}

static inline __attribute__(( always_inline )) void col_contact_vu_sub_xyz( FVECTOR *out,
	FVECTOR const *lhs, FVECTOR const *rhs )
{
	out->vx = lhs->vx - rhs->vx ;
	out->vy = lhs->vy - rhs->vy ;
	out->vz = lhs->vz - rhs->vz ;
}

void COL_ContactPointSphereSeg( float rA, float rB, float sumR, FVECTOR *out, FVECTOR *point, FVECTOR *segA, FVECTOR *segB, long flag )
{
	FVECTOR	nearest ;
	FVECTOR	diff ;
	float	threshold ;
	float	distSq ;
	float	len ;
	float	scale ;

	out->vx = 0.0f ;
	out->vy = 0.0f ;
	out->vz = 0.0f ;
	out->vw = 0.0f ;

	threshold = ( rA + rB ) - sumR ;
	COL_NearestPointOnSegment( segA, segB, point, &nearest ) ;

	diff.vx = point->vx - nearest.vx ;
	diff.vy = point->vy - nearest.vy ;
	diff.vz = point->vz - nearest.vz ;
	distSq = col_contact_lensq( diff.vx, diff.vy, diff.vz ) ;

	if( distSq < threshold * threshold ){
		col_contact_vu_sub( &diff, point, &nearest ) ;
		distSq = col_contact_lensq( diff.vx, diff.vy, diff.vz ) ;
		len = col_contact_sqrt( distSq ) ;
		if( !col_contact_ee_zero( len ) )
		{
			scale = threshold / len ;

			col_contact_vu_scale( out, &diff, scale ) ;
			col_contact_vu_add( out, &nearest, out ) ;
			col_contact_vu_sub( out, out, point ) ;
		}
	}

	if( flag != 0 ){
		out->vy = 0.0f ;
	}
	out->vw = 0.0f ;
}

void COL_ContactPointSegSeg( float rA, float rB, float sumR, FVECTOR *out, FVECTOR *segA0, FVECTOR *segA1, FVECTOR *segB0, FVECTOR *segB1, long flag )
{
	FVECTOR	nearestA ;
	FVECTOR	nearestB ;
	FVECTOR	mid ;
	FVECTOR	normal ;
	FVECTOR	diff ;
	float	threshold ;
	float	distSq ;
	float	len ;
	float	scale ;

	out->vx = 0.0f ;
	out->vy = 0.0f ;
	out->vz = 0.0f ;
	out->vw = 0.0f ;

	threshold = ( rA + rB ) - sumR ;
	COL_ClosestPtSegmentSegment( COL_CONTACT_EPSILON, segA0, segA1, segB0, segB1, 0, &nearestA, &nearestB, &mid, &normal ) ;

	diff.vx = nearestA.vx - nearestB.vx ;
	diff.vy = nearestA.vy - nearestB.vy ;
	diff.vz = nearestA.vz - nearestB.vz ;
	distSq = col_contact_lensq( diff.vx, diff.vy, diff.vz ) ;

	if( distSq < threshold * threshold ){
		col_contact_vu_sub( &diff, &nearestA, &nearestB ) ;
		distSq = col_contact_lensq( diff.vx, diff.vy, diff.vz ) ;
		len = col_contact_sqrt( distSq ) ;
		if( !col_contact_ee_zero( len ) )
		{
			scale = threshold / len ;

			col_contact_vu_scale( out, &diff, scale ) ;
			col_contact_vu_add( out, &nearestB, out ) ;
			col_contact_vu_sub( out, out, &nearestA ) ;
		}
	}

	if( flag != 0 ){
		out->vy = 0.0f ;
	}
	out->vw = 0.0f ;
}

static inline __attribute__(( always_inline )) void transform_local_point( FMATRIX *xform,
	FVECTOR *local, FVECTOR *out )
{
	out->vx = xform->m[ 0 ][ 0 ] * local->vx + xform->m[ 1 ][ 0 ] * local->vy + xform->m[ 2 ][ 0 ] * local->vz + xform->m[ 3 ][ 0 ] * local->vw ;
	out->vy = xform->m[ 0 ][ 1 ] * local->vx + xform->m[ 1 ][ 1 ] * local->vy + xform->m[ 2 ][ 1 ] * local->vz + xform->m[ 3 ][ 1 ] * local->vw ;
	out->vz = xform->m[ 0 ][ 2 ] * local->vx + xform->m[ 1 ][ 2 ] * local->vy + xform->m[ 2 ][ 2 ] * local->vz + xform->m[ 3 ][ 2 ] * local->vw ;
	out->vw = 1.0f ;
}

void COL_ResolveShapePair( float sumR, COL_OBJ *actorA, FVECTOR *outNormal, COL_OBJ *actorB, long flag )
{
	FVECTOR	basePos ;
	FVECTOR	pos ;
	FVECTOR	posB ;
	FVECTOR	delta ;
	FVECTOR	aP0, aP1 ;
	FVECTOR	bP0, bP1 ;
	u_char	shapeA, shapeB ;
	float	hptA, hptB, hptDiff ;
	float	weight ;

	outNormal->vx = 0.0f ;
	outNormal->vy = 0.0f ;
	outNormal->vz = 0.0f ;
	outNormal->vw = 0.0f ;

	if( actorB == NULL ) return ;
	if( actorB->kind != 1 ) return ;

	basePos = *(FVECTOR const *)&actorA->xform.m[ 3 ][ 0 ] ;
	pos = basePos ;

	posB = *(FVECTOR const *)&actorB->xform.m[ 3 ][ 0 ] ;

	shapeA = actorA->shape ;
	shapeB = actorB->shape ;

	if( shapeA == COL_SHAPE_CAPSULE_BONE ){
		transform_local_point( &actorA->xform, &actorA->capsule_p0, &aP0 ) ;
		transform_local_point( &actorA->xform, &actorA->capsule_p1, &aP1 ) ;

		if( shapeB == COL_SHAPE_CAPSULE_BONE ){
			transform_local_point( &actorB->xform, &actorB->capsule_p0, &bP0 ) ;
			transform_local_point( &actorB->xform, &actorB->capsule_p1, &bP1 ) ;
			COL_ContactPointSegSeg( actorA->radius, actorB->radius, sumR, &delta, &aP0, &aP1, &bP0, &bP1, flag ) ;
			col_contact_vu_add( &pos, &pos, &delta ) ;
		}else if( shapeB == COL_SHAPE_SPHERE ){
			COL_ContactPointSphereSeg( actorB->radius, actorA->radius, sumR, &delta, &posB, &aP0, &aP1, flag ) ;
			col_contact_vu_sub( &pos, &pos, &delta ) ;
		}else if( shapeB == COL_SHAPE_SEGMENT ){
			COL_ContactPointSegSeg( actorA->radius, actorB->radius, sumR, &delta, &aP0, &aP1, &posB, &actorB->capsule_p0, flag ) ;
			col_contact_vu_add( &pos, &pos, &delta ) ;
		}
	}else if( shapeA == COL_SHAPE_SPHERE ){
		if( shapeB == COL_SHAPE_CAPSULE_BONE ){
			transform_local_point( &actorB->xform, &actorB->capsule_p0, &bP0 ) ;
			transform_local_point( &actorB->xform, &actorB->capsule_p1, &bP1 ) ;
			COL_ContactPointSphereSeg( actorA->radius, actorB->radius, sumR, &delta, &pos, &bP0, &bP1, flag ) ;
			col_contact_vu_add( &pos, &pos, &delta ) ;
		}else if( shapeB == COL_SHAPE_SPHERE ){
			float	threshold ;
			float	dx, dy, dz, distSq ;

			threshold = ( actorA->radius + actorB->radius ) - sumR ;
			dx = pos.vx - posB.vx ;
			dy = pos.vy - posB.vy ;
			dz = pos.vz - posB.vz ;

			if( fabsf( dx ) <= threshold && fabsf( dy ) <= threshold && fabsf( dz ) <= threshold ){
				distSq = col_contact_lensq( dx, dy, dz ) ;
				if( distSq < threshold * threshold ){
					float	len, scale, oldY ;

					col_contact_vu_sub( &delta, &pos, &posB ) ;
					distSq = col_contact_lensq( delta.vx, delta.vy, delta.vz ) ;
					len = col_contact_sqrt( distSq ) ;
					if( !col_contact_ee_zero( len ) )
				{
					scale = threshold / len ;
					oldY = pos.vy ;

					col_contact_vu_scale( &delta, &delta, scale ) ;
					col_contact_vu_add_xyz( &pos, &posB, &delta ) ;

					if( flag != 0 ){
						pos.vy = oldY ;
					}
					}
				}
			}
		}else if( shapeB == COL_SHAPE_SEGMENT ){
			COL_ContactPointSphereSeg( actorA->radius, actorB->radius, sumR, &delta, &pos, &posB, &actorB->capsule_p0, flag ) ;
			col_contact_vu_add( &pos, &pos, &delta ) ;
		}
	}else if( shapeA == COL_SHAPE_SEGMENT ){
		if( shapeB == COL_SHAPE_CAPSULE_BONE ){
			transform_local_point( &actorB->xform, &actorB->capsule_p0, &bP0 ) ;
			transform_local_point( &actorB->xform, &actorB->capsule_p1, &bP1 ) ;
			COL_ContactPointSegSeg( actorA->radius, actorB->radius, sumR, &delta, &basePos, &actorA->capsule_p0, &bP0, &bP1, flag ) ;
			col_contact_vu_add( &pos, &pos, &delta ) ;
		}else if( shapeB == COL_SHAPE_SPHERE ){
			COL_ContactPointSphereSeg( actorB->radius, actorA->radius, sumR, &delta, &posB, &basePos, &actorA->capsule_p0, flag ) ;
			col_contact_vu_sub( &pos, &pos, &delta ) ;
		}else if( shapeB == COL_SHAPE_SEGMENT ){
			COL_ContactPointSegSeg( actorA->radius, actorB->radius, sumR, &delta, &basePos, &actorA->capsule_p0, &posB, &actorB->capsule_p0, flag ) ;
			col_contact_vu_add( &pos, &pos, &delta ) ;
		}
	}

	hptA = actorA->hit_priority_time ;
	hptB = actorB->hit_priority_time ;

	if( hptA == hptB ){
		weight = 0.5f ;
	}else if( hptA < hptB && ( hptB - hptA ) > COL_CONTACT_HPT_WINDOW ){
		weight = 0.5f ;
	}else{
		hptDiff = hptA - hptB ;
		weight = ( hptDiff / COL_CONTACT_HPT_WINDOW ) * 0.5f + 0.5f ;
		if( weight > COL_CONTACT_WEIGHT_MAX ) weight = COL_CONTACT_WEIGHT_MAX ;
		if( weight < COL_CONTACT_WEIGHT_MIN ) weight = COL_CONTACT_WEIGHT_MIN ;

		if( fabsf( hptDiff ) > COL_CONTACT_HPT_WINDOW ){
			if( ( actorB->frame_flags & COL_FRAME_HPT_OVERRIDE ) != 0 ){
				weight = 0.5f ;
			}else{
				pos = basePos ;
			}
		}
	}

	col_contact_vu_blend( &pos, &basePos, weight ) ;
	col_contact_vu_sub_xyz( outNormal, &pos, &basePos ) ;
	if( flag != 0 ){
		outNormal->vy = 0.0f ;
	}
}
