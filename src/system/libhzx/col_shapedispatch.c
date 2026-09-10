#include <math.h>

#include "mgs_type.h"
#include "libhzx.h"
#include "libmt.h"

typedef union __attribute__(( may_alias )) _COL_ALIAS_VECTOR {
	FVECTOR	value ;
} COL_ALIAS_VECTOR ;
typedef union __attribute__(( may_alias )) _COL_VECTOR_FLOAT_VIEW {
	FVECTOR	vector ;
	float	lane[ 4 ] ;
} COL_VECTOR_FLOAT_VIEW ;

#define COL_VECTOR_FLOATS( ptr )	( ( COL_VECTOR_FLOAT_VIEW * )( ptr ) )->lane

static void	col_transform_capsule_point( FVECTOR *out, COL_OBJ *shape, FVECTOR *local ) ;
static void	col_capsule_world_points( FVECTOR *outP0, FVECTOR *outP1, COL_OBJ *capsule ) ;
static FVECTOR	*col_shape_pos( COL_OBJ *shape ) ;

static void	transpose3x3( FMATRIX *dst, FMATRIX *src ) ;
static void	rotate_by_basis( FVECTOR *out, FMATRIX *basis, FVECTOR *v ) ;
static void	box_corner_offset( FVECTOR *out, FVECTOR *halfExtent, u_int index ) ;

static inline __attribute__(( always_inline )) float col_shapedispatch_div( float numerator, float denominator )
{
	return numerator / denominator ;
}

static void col_transform_capsule_point( FVECTOR *out, COL_OBJ *shape, FVECTOR *local )
{
	float	x, y, z, w;

	x = local->vx;	y = local->vy;	z = local->vz;	w = local->vw;

	out->vx = x * shape->xform.m[0][0] + y * shape->xform.m[1][0] + z * shape->xform.m[2][0] + w * shape->xform.m[3][0];
	out->vy = x * shape->xform.m[0][1] + y * shape->xform.m[1][1] + z * shape->xform.m[2][1] + w * shape->xform.m[3][1];
	out->vz = x * shape->xform.m[0][2] + y * shape->xform.m[1][2] + z * shape->xform.m[2][2] + w * shape->xform.m[3][2];
	out->vw = x * shape->xform.m[0][3] + y * shape->xform.m[1][3] + z * shape->xform.m[2][3] + w * shape->xform.m[3][3];
}

static void col_capsule_world_points( FVECTOR *outP0, FVECTOR *outP1, COL_OBJ *capsule )
{
	col_transform_capsule_point( outP0, capsule, &capsule->capsule_p0 );
	col_transform_capsule_point( outP1, capsule, &capsule->capsule_p1 );
}

static FVECTOR *col_shape_pos( COL_OBJ *shape )
{
	return &( ( COL_ALIAS_VECTOR * )&shape->xform.m[ 3 ][ 0 ] )->value;
}

int COL_TestShapePair( COL_OBJ *shapeA, COL_OBJ *shapeB )
{
	FVECTOR	p0, p1;
	FVECTOR	top, bottom;

	switch( shapeA->shape ){
	case COL_SHAPE_SPHERE:
		switch( shapeB->shape ){
		case COL_SHAPE_SPHERE:
			return COL_TestSphereSphere( shapeA, shapeB );
		case COL_SHAPE_CAPSULE_LOCAL:
			col_capsule_world_points( &p0, &p1, shapeB );
			return COL_TestSphereSegment( shapeA, shapeB, &p0, &p1 );
		case COL_SHAPE_SWEPT:
			return COL_TestSphereSegment( shapeA, shapeB, col_shape_pos( shapeB ), &shapeB->prev_pos );
		case COL_SHAPE_BOX:
			return COL_TestSphereBox( shapeA, shapeB );
		case COL_SHAPE_CAPSULE_BONE:
			return COL_TestCapsuleSphere( shapeB, shapeA );
		case COL_SHAPE_SEGMENT:
			return COL_TestSegmentSphere( shapeB, shapeA );
		}
		break;

	case COL_SHAPE_CAPSULE_LOCAL:
		switch( shapeB->shape ){
		case COL_SHAPE_SPHERE:
			col_capsule_world_points( &p0, &p1, shapeA );
			return COL_TestSphereSegment( shapeB, shapeA, &p0, &p1 );
		case COL_SHAPE_BOX:
			col_capsule_world_points( &p0, &p1, shapeA );
			return COL_TestSegmentBox( shapeA, shapeB, &p0, &p1 );
		case COL_SHAPE_CAPSULE_BONE:
			col_capsule_world_points( &p0, &p1, shapeA );
			return COL_TestCapsuleSegment( shapeB, shapeA, &p0, &p1, col_shape_pos( shapeA ) );
		case COL_SHAPE_SEGMENT:
			col_capsule_world_points( &p0, &p1, shapeA );
			return COL_TestSegmentSegment( shapeB, shapeA, &p0, &p1, col_shape_pos( shapeA ) );
		}
		break;

	case COL_SHAPE_SWEPT:
		switch( shapeB->shape ){
		case COL_SHAPE_SPHERE:
			return COL_TestSphereSegment( shapeB, shapeA, col_shape_pos( shapeA ), &shapeA->prev_pos );
		case COL_SHAPE_BOX:
			return COL_TestSegmentBox( shapeA, shapeB, col_shape_pos( shapeA ), &shapeA->prev_pos );
		case COL_SHAPE_CAPSULE_BONE:
			return COL_TestCapsuleSegment( shapeB, shapeA, col_shape_pos( shapeA ), &shapeA->prev_pos, NULL );
		case COL_SHAPE_SEGMENT:
			return COL_TestSegmentSegment( shapeB, shapeA, col_shape_pos( shapeA ), &shapeA->prev_pos, NULL );
		}
		break;

	case COL_SHAPE_BOX:
		switch( shapeB->shape ){
		case COL_SHAPE_SPHERE:
			return COL_TestSphereBox( shapeB, shapeA );
		case COL_SHAPE_CAPSULE_LOCAL:
			col_capsule_world_points( &p0, &p1, shapeB );
			return COL_TestSegmentBox( shapeB, shapeA, &p0, &p1 );
		case COL_SHAPE_SWEPT:
			return COL_TestSegmentBox( shapeB, shapeA, col_shape_pos( shapeB ), &shapeB->prev_pos );
		case COL_SHAPE_BOX:
			return COL_TestBoxBox( shapeA, shapeB );
		case COL_SHAPE_CAPSULE_BONE:
			COL_GetCapsuleTopWorld( shapeB, &top );
			COL_GetCapsuleBottomWorld( shapeB, &bottom );
			return COL_TestSegmentBox( shapeB, shapeA, &top, &bottom );
		case COL_SHAPE_SEGMENT:
			return COL_TestSegmentBox( shapeB, shapeA, col_shape_pos( shapeB ), &shapeB->capsule_p0 );
		}
		break;

	case COL_SHAPE_CAPSULE_BONE:
		switch( shapeB->shape ){
		case COL_SHAPE_SPHERE:
			return COL_TestCapsuleSphere( shapeA, shapeB );
		case COL_SHAPE_CAPSULE_LOCAL:
			col_capsule_world_points( &p0, &p1, shapeB );
			return COL_TestCapsuleSegment( shapeA, shapeB, &p0, &p1, col_shape_pos( shapeB ) );
		case COL_SHAPE_SWEPT:
			return COL_TestCapsuleSegment( shapeA, shapeB, col_shape_pos( shapeB ), &shapeB->prev_pos, NULL );
		case COL_SHAPE_BOX:
			COL_GetCapsuleTopWorld( shapeA, &top );
			COL_GetCapsuleBottomWorld( shapeA, &bottom );
			return COL_TestSegmentBox( shapeA, shapeB, &top, &bottom );
		case COL_SHAPE_CAPSULE_BONE:
			return COL_TestCapsuleCapsule( shapeA, shapeB );
		case COL_SHAPE_SEGMENT:
			return COL_TestHitOriented( shapeA, shapeB );
		}
		break;

	case COL_SHAPE_SEGMENT:
		switch( shapeB->shape ){
		case COL_SHAPE_SPHERE:
			return COL_TestSegmentSphere( shapeA, shapeB );
		case COL_SHAPE_CAPSULE_LOCAL:
			col_capsule_world_points( &p0, &p1, shapeB );
			return COL_TestSegmentSegment( shapeA, shapeB, &p0, &p1, col_shape_pos( shapeB ) );
		case COL_SHAPE_SWEPT:
			return COL_TestSegmentSegment( shapeA, shapeB, col_shape_pos( shapeB ), &shapeB->prev_pos, NULL );
		case COL_SHAPE_BOX:
			return COL_TestSegmentBox( shapeA, shapeB, col_shape_pos( shapeA ), &shapeA->capsule_p0 );
		case COL_SHAPE_CAPSULE_BONE:
			return COL_TestHitOriented( shapeB, shapeA );
		case COL_SHAPE_SEGMENT:
			return COL_TestHitSegments( shapeA, shapeB );
		}
		break;
	}

	return 0;
}

int	COL_SegmentIntersectsAABB( float *p1, float *p2, float *boxCenter, float *boxHalfExtent )
{
	float	x0, x1, dx;
	float	y0, y1, dy;
	float	z0, z1, dz;
	float	cx, cy, cz;
	float	hx, hy, hz;
	float	bound, t;
	int		clampToStart;

	x0 = p1[ 0 ];	x1 = p2[ 0 ];	dx = x1 - x0;
	cx = boxCenter[ 0 ];	cy = boxCenter[ 1 ];	cz = boxCenter[ 2 ];
	hx = boxHalfExtent[ 0 ];	hy = boxHalfExtent[ 1 ];	hz = boxHalfExtent[ 2 ];

	if( dx == 0.0f ){
		y0 = p1[ 1 ];	y1 = p2[ 1 ];
		z0 = p1[ 2 ];	z1 = p2[ 2 ];
	} else {
		if( cx < x0 ){
			bound = cx + hx;
			clampToStart = ( x0 < bound );
		} else {
			bound = cx - hx;
			clampToStart = ( bound < x0 );
		}
		if( clampToStart ) bound = x0;

		y0 = p1[ 1 ];	y1 = p2[ 1 ];
		z0 = p1[ 2 ];	z1 = p2[ 2 ];

		t = y0 + col_shapedispatch_div( ( y1 - y0 ) * ( bound - x0 ), dx );
		if( ( cy - hy <= t ) && ( t <= cy + hy ) ){
			t = z0 + col_shapedispatch_div( ( z1 - z0 ) * ( bound - x0 ), dx );
			if( ( cz - hz <= t ) && ( t <= cz + hz ) ) return 1;
		}
	}

	dy = y1 - y0;
	if( dy != 0.0f ){
		if( cy < y0 ){
			bound = cy + hy;
			clampToStart = ( y0 < bound );
		} else {
			bound = cy - hy;
			clampToStart = ( bound < y0 );
		}
		if( clampToStart ) bound = y0;

		t = z0 + col_shapedispatch_div( ( z1 - z0 ) * ( bound - y0 ), dy );
		if( ( cz - hz <= t ) && ( t <= cz + hz ) ){
			t = x0 + col_shapedispatch_div( ( x1 - x0 ) * ( bound - y0 ), dy );
			if( ( cx - hx <= t ) && ( t <= cx + hx ) ) return 1;
		}
	}

	dz = z1 - z0;
	if( dz != 0.0f ){
		if( cz < z0 ){
			bound = cz + hz;
			clampToStart = ( z0 < bound );
		} else {
			bound = cz - hz;
			clampToStart = ( bound < z0 );
		}
		if( clampToStart ) bound = z0;

		t = x0 + col_shapedispatch_div( ( x1 - x0 ) * ( bound - z0 ), dz );
		if( t < cx - hx ) return 0;
		if( cx + hx < t ) return 0;

		t = y0 + col_shapedispatch_div( ( y1 - y0 ) * ( bound - z0 ), dz );
		if( t < cy - hy ) return 0;
		if( t <= cy + hy ) return 1;
	}

	return 0;
}

static void transpose3x3( FMATRIX *dst, FMATRIX *src )
{
	dst->m[0][0] = src->m[0][0];	dst->m[0][1] = src->m[1][0];	dst->m[0][2] = src->m[2][0];
	dst->m[1][0] = src->m[0][1];	dst->m[1][1] = src->m[1][1];	dst->m[1][2] = src->m[2][1];
	dst->m[2][0] = src->m[0][2];	dst->m[2][1] = src->m[1][2];	dst->m[2][2] = src->m[2][2];
}

static void rotate_by_basis( FVECTOR *out, FMATRIX *basis, FVECTOR *v )
{
	float	x, y, z;

	x = v->vx;	y = v->vy;	z = v->vz;

	out->vx = x * basis->m[0][0] + y * basis->m[1][0] + z * basis->m[2][0];
	out->vy = x * basis->m[0][1] + y * basis->m[1][1] + z * basis->m[2][1];
	out->vz = x * basis->m[0][2] + y * basis->m[1][2] + z * basis->m[2][2];
	out->vw = 1.0f;
}

static void box_corner_offset( FVECTOR *out, FVECTOR *halfExtent, u_int index )
{
	out->vx = ( index & 1 ) ? halfExtent->vx : -halfExtent->vx;
	out->vy = ( index & 2 ) ? halfExtent->vy : -halfExtent->vy;
	out->vz = ( index & 4 ) ? halfExtent->vz : -halfExtent->vz;
	out->vw = 1.0f;
}

int	COL_BoxEdgeIndex[ 24 ] =
{
	0, 1,	1, 3,	3, 2,	2, 0,
	4, 5,	5, 7,	7, 6,	6, 4,
	0, 4,	1, 5,	3, 7,	2, 6,
} ;

int COL_TestBoxBoxSAT( FMATRIX *basisA, float *halfExtentA, FMATRIX *basisB, float *halfExtentB )
{
	FMATRIX	basisBInv, basisAInv;
	FVECTOR	extentA, extentB, negExtentB;
	FVECTOR	cornersA[ 8 ], cornersB[ 8 ];
	FVECTOR	offset, world, rel, center;
	int		i;

	extentA.vx = halfExtentA[0];	extentA.vy = halfExtentA[1];	extentA.vz = halfExtentA[2];	extentA.vw = 1.0f;
	extentB.vx = halfExtentB[0];	extentB.vy = halfExtentB[1];	extentB.vz = halfExtentB[2];	extentB.vw = 1.0f;
	negExtentB.vx = -extentB.vx;	negExtentB.vy = -extentB.vy;	negExtentB.vz = -extentB.vz;	negExtentB.vw = -extentB.vw;

	transpose3x3( &basisBInv, basisB );
	for( i = 0; i < 8; i++ ){
		box_corner_offset( &offset, &extentA, i );
		rotate_by_basis( &offset, basisA, &offset );
		world.vx = basisA->m[3][0] + offset.vx;
		world.vy = basisA->m[3][1] + offset.vy;
		world.vz = basisA->m[3][2] + offset.vz;
		rel.vx = world.vx - basisB->m[3][0];
		rel.vy = world.vy - basisB->m[3][1];
		rel.vz = world.vz - basisB->m[3][2];
		rotate_by_basis( &cornersA[i], &basisBInv, &rel );
		if( COL_PointInBounds( &cornersA[i], &negExtentB, &extentB ) ) return 1;
	}

	transpose3x3( &basisAInv, basisA );
	for( i = 0; i < 8; i++ ){
		box_corner_offset( &offset, &extentB, i );
		rotate_by_basis( &offset, basisB, &offset );
		world.vx = basisB->m[3][0] + offset.vx;
		world.vy = basisB->m[3][1] + offset.vy;
		world.vz = basisB->m[3][2] + offset.vz;
		rel.vx = world.vx - basisA->m[3][0];
		rel.vy = world.vy - basisA->m[3][1];
		rel.vz = world.vz - basisA->m[3][2];
		rotate_by_basis( &cornersB[i], &basisAInv, &rel );
		if( COL_PointInBounds( &cornersB[i], &negExtentB, &extentB ) ) return 1;
	}

	center.vx = 0.0f;	center.vy = 0.0f;	center.vz = 0.0f;	center.vw = 1.0f;

	for( i = 0; i < 24; i += 2 ){
		FVECTOR	*p0 = &cornersA[ COL_BoxEdgeIndex[i] ];
		FVECTOR	*p1 = &cornersA[ COL_BoxEdgeIndex[i + 1] ];
		FVECTOR	mid, halfDelta;

		mid.vx = ( p0->vx + p1->vx ) * 0.5f;
		mid.vy = ( p0->vy + p1->vy ) * 0.5f;
		mid.vz = ( p0->vz + p1->vz ) * 0.5f;
		halfDelta.vx = fabsf( ( p0->vx - p1->vx ) * 0.5f );
		halfDelta.vy = fabsf( ( p0->vy - p1->vy ) * 0.5f );
		halfDelta.vz = fabsf( ( p0->vz - p1->vz ) * 0.5f );

		if( ( -( extentA.vx + halfDelta.vx ) <= mid.vx ) && ( mid.vx <= extentA.vx + halfDelta.vx ) ){
			if( ( -( extentA.vy + halfDelta.vy ) <= mid.vy ) && ( mid.vy <= extentA.vy + halfDelta.vy ) ){
				if( ( -( extentA.vz + halfDelta.vz ) <= mid.vz ) && ( mid.vz <= extentA.vz + halfDelta.vz ) ){
					if( COL_SegmentIntersectsAABB( COL_VECTOR_FLOATS( p0 ), COL_VECTOR_FLOATS( p1 ), COL_VECTOR_FLOATS( &center ), halfExtentA ) ) return 1;
				}
			}
		}
	}

	for( i = 0; i < 24; i += 2 ){
		FVECTOR	*p0 = &cornersB[ COL_BoxEdgeIndex[i] ];
		FVECTOR	*p1 = &cornersB[ COL_BoxEdgeIndex[i + 1] ];
		FVECTOR	mid, halfDelta;

		mid.vx = ( p0->vx + p1->vx ) * 0.5f;
		mid.vy = ( p0->vy + p1->vy ) * 0.5f;
		mid.vz = ( p0->vz + p1->vz ) * 0.5f;
		halfDelta.vx = fabsf( ( p0->vx - p1->vx ) * 0.5f );
		halfDelta.vy = fabsf( ( p0->vy - p1->vy ) * 0.5f );
		halfDelta.vz = fabsf( ( p0->vz - p1->vz ) * 0.5f );

		if( ( -( extentB.vx + halfDelta.vx ) <= mid.vx ) && ( mid.vx <= extentB.vx + halfDelta.vx ) ){
			if( ( -( extentB.vy + halfDelta.vy ) <= mid.vy ) && ( mid.vy <= extentB.vy + halfDelta.vy ) ){
				if( ( -( extentB.vz + halfDelta.vz ) <= mid.vz ) && ( mid.vz <= extentB.vz + halfDelta.vz ) ){
					if( COL_SegmentIntersectsAABB( COL_VECTOR_FLOATS( p0 ), COL_VECTOR_FLOATS( p1 ), COL_VECTOR_FLOATS( &center ), halfExtentB ) ) return 1;
				}
			}
		}
	}

	return 0;
}
