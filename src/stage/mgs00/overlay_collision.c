#include "pc_runtime.h"
#include "overlay_collision.h"
#include "collision_workspace.h"
#include "../../system/libhzx/libhzx.h"

#include <math.h>
#include <string.h>

#include <stdio.h>
#include <stdlib.h>
#include "libgv.h"

#define MGS00_COLLISION_HIT_COUNT	32
#define MGS00_COLLISION_CELL_COUNT	256

#define MGS00_COLLISION_QUERY_MASK	0x08000000
#define MGS00_COLLISION_DOUBLE_SIDED	0x04000000
#define MGS00_COLLISION_PLANE_EPSILON	0.001F
#define MGS00_COLLISION_VECTOR_EPSILON	0.010000001F
#define MGS00_COLLISION_LENGTH_EPSILON	1.0e-12F
#define MGS00_COLLISION_VERTEX_RANGE_SQ	100.0F
#define MGS00_COLLISION_DISTANCE_MAX	0x1.fffffcp+127F

#define MGS00_COLLISION_HIT_PLANE	0x10
#define MGS00_COLLISION_HIT_EDGE		0x20
#define MGS00_COLLISION_HIT_VERTEX	0x40
#define MGS00_COLLISION_HIT_OUTSIDE_EDGE 0x2000

#define MGS00_COLLISION_RESULT_RANGE	0x01
#define MGS00_COLLISION_RESULT_LINE	0x02

#define MGS00_COLLISION_LIMIT_X		0x09
#define MGS00_COLLISION_LIMIT_Y		0x12
#define MGS00_COLLISION_LIMIT_Z		0x24
#define MGS00_COLLISION_LIMIT_X_MIN	0x08
#define MGS00_COLLISION_LIMIT_X_MAX	0x01
#define MGS00_COLLISION_LIMIT_Y_MIN	0x10
#define MGS00_COLLISION_LIMIT_Y_MAX	0x02
#define MGS00_COLLISION_LIMIT_Z_MIN	0x20
#define MGS00_COLLISION_LIMIT_Z_MAX	0x04
#define MGS00_COLLISION_LIMIT_MARGIN	8.0F

typedef union _MGS00_COLLISION_FLOAT_BITS {
	float	value ;
	u_int	bits ;
} MGS00_COLLISION_FLOAT_BITS ;

MGS00_COLLISION_WORKSPACE MGS00_CollisionWorkspace ;

void MGS00_CollisionPublishResults( int mode )
{
	COL_SURFACE_HIT_VIEW view ;

	view.hits = MGS00_CollisionWorkspace.hits ;
	view.count = &MGS00_CollisionWorkspace.state.count ;
	COL_PublishSurfaceHits( view, mode ) ;
}

static int collision_project_direct( COL_POLY const *poly,
	FVECTOR const *point ) ;

static u_int collision_float_bits( float value )
{
	MGS00_COLLISION_FLOAT_BITS bits ;

	bits.value = value ;
	return bits.bits ;
}

static int collision_distance_is_valid( float value )
{
	u_int bits ;

	bits = collision_float_bits( value ) ;
	return ( bits & 0x7f800000U ) != 0x7f800000U &&
		value < MGS00_COLLISION_DISTANCE_MAX ;
}

static int collision_trace_bad_hit( void )
{
	static int enabled = -1 ;

	if( enabled < 0 ){
		enabled = GS_Environment( "GS_TRACE_COLLISION_BAD_HIT" ) != NULL ;
	}
	return enabled ;
}

static float collision_dot( FVECTOR const *a, FVECTOR const *b )
{
	return a->vx * b->vx + a->vy * b->vy + a->vz * b->vz ;
}

static float collision_length_sq( FVECTOR const *vector )
{
	return collision_dot( vector, vector ) ;
}

static void collision_add( FVECTOR *out, FVECTOR const *a,
	FVECTOR const *b )
{
	out->vx = a->vx + b->vx ;
	out->vy = a->vy + b->vy ;
	out->vz = a->vz + b->vz ;
	out->vw = a->vw + b->vw ;
}

static void collision_subtract( FVECTOR *out, FVECTOR const *a,
	FVECTOR const *b )
{
	out->vx = a->vx - b->vx ;
	out->vy = a->vy - b->vy ;
	out->vz = a->vz - b->vz ;
	out->vw = a->vw - b->vw ;
}

static void collision_scale( FVECTOR *out, FVECTOR const *vector,
	float scale )
{
	out->vx = vector->vx * scale ;
	out->vy = vector->vy * scale ;
	out->vz = vector->vz * scale ;
	out->vw = vector->vw * scale ;
}

static void collision_zero( FVECTOR *out )
{
	out->vx = 0.0F ;
	out->vy = 0.0F ;
	out->vz = 0.0F ;
	out->vw = 1.0F ;
}

static void collision_normalize( FVECTOR *vector )
{
	float lengthSq ;

	lengthSq = collision_length_sq( vector ) ;
	if( lengthSq > MGS00_COLLISION_LENGTH_EPSILON ){
		collision_scale( vector, vector, 1.0F / sqrtf( lengthSq ) ) ;
	}
}

static void collision_transform_point( FVECTOR *out, FVECTOR const *point,
	COL_MOVER const *mover )
{
	float x, y, z ;

	x = point->vx ;
	y = point->vy ;
	z = point->vz ;
	out->vx = x * mover->world.row[ 0 ].vx + y * mover->world.row[ 1 ].vx +
		z * mover->world.row[ 2 ].vx + mover->world.row[ 3 ].vx ;
	out->vy = x * mover->world.row[ 0 ].vy + y * mover->world.row[ 1 ].vy +
		z * mover->world.row[ 2 ].vy + mover->world.row[ 3 ].vy ;
	out->vz = x * mover->world.row[ 0 ].vz + y * mover->world.row[ 1 ].vz +
		z * mover->world.row[ 2 ].vz + mover->world.row[ 3 ].vz ;
	out->vw = mover->world.row[ 3 ].vw ;
}

static void collision_transform_vector( FVECTOR *out,
	FVECTOR const *vector, COL_MOVER const *mover )
{
	float x, y, z ;

	x = vector->vx ;
	y = vector->vy ;
	z = vector->vz ;
	out->vx = x * mover->world.row[ 0 ].vx + y * mover->world.row[ 1 ].vx +
		z * mover->world.row[ 2 ].vx ;
	out->vy = x * mover->world.row[ 0 ].vy + y * mover->world.row[ 1 ].vy +
		z * mover->world.row[ 2 ].vy ;
	out->vz = x * mover->world.row[ 0 ].vz + y * mover->world.row[ 1 ].vz +
		z * mover->world.row[ 2 ].vz ;
	out->vw = mover->world.row[ 0 ].vw ;
}

void MGS00_CollisionQueryBBox( MGS00_COLLISION_BBOX *bbox,
	MGS00_COLLISION_QUERY const *query )
{
	float radius ;

	radius = query->radius ;
	bbox->min.vx = query->position.vx - radius ;
	bbox->min.vy = query->position.vy - radius ;
	bbox->min.vz = query->position.vz - radius ;
	bbox->min.vw = query->position.vw - radius ;
	bbox->max.vx = query->position.vx + radius ;
	bbox->max.vy = query->position.vy + radius ;
	bbox->max.vz = query->position.vz + radius ;
	bbox->max.vw = query->position.vw + radius ;
}

static int collision_bbox_overlaps( MGS00_COLLISION_BBOX const *bbox,
	FVECTOR const *min, FVECTOR const *max )
{
	return min->vy <= bbox->max.vy && bbox->min.vy <= max->vy &&
		min->vx <= bbox->max.vx && bbox->min.vx <= max->vx &&
		min->vz <= bbox->max.vz && bbox->min.vz <= max->vz ;
}

static int collision_packed_bbox_overlaps(
	MGS00_COLLISION_BBOX const *bbox, float const *min, float const *max )
{
	return min[ 1 ] <= bbox->max.vy && bbox->min.vy <= max[ 1 ] &&
		min[ 0 ] <= bbox->max.vx && bbox->min.vx <= max[ 0 ] &&
		min[ 2 ] <= bbox->max.vz && bbox->min.vz <= max[ 2 ] ;
}

float MGS00_CollisionVectorCosine( FVECTOR const *a,
	FVECTOR const *b )
{
	float aLengthSq, bLengthSq ;

	aLengthSq = collision_length_sq( a ) ;
	bLengthSq = collision_length_sq( b ) ;
	if( ( aLengthSq < bLengthSq ? aLengthSq : bLengthSq ) >=
	    MGS00_COLLISION_VECTOR_EPSILON ){
		return collision_dot( a, b ) / sqrtf( aLengthSq * bLengthSq ) ;
	}
	return 1.0F ;
}

int MGS00_CollisionPolygonsTouch( COL_POLY const *a,
	COL_POLY const *b )
{
	FVECTOR const *aVertex, *bVertex ;
	FVECTOR delta ;
	int aCount, bCount, i, j ;

	if( 1.0F - MGS00_CollisionVectorCosine( &a->normal,
	    &b->normal ) >= MGS00_COLLISION_PLANE_EPSILON ){
		return 0 ;
	}
	aCount = ( a->flags & COL_POLY_TRIANGLE ) ? 3 : 4 ;
	bCount = ( b->flags & COL_POLY_TRIANGLE ) ? 3 : 4 ;
	aVertex = &a->vertices[ 0 ] ;
	for( i = 0 ; i < aCount ; i++, aVertex++ ){
		bVertex = &b->vertices[ 0 ] ;
		for( j = 0 ; j < bCount ; j++, bVertex++ ){
			collision_subtract( &delta, aVertex, bVertex ) ;
			if( collision_length_sq( &delta ) <
			    MGS00_COLLISION_VERTEX_RANGE_SQ ){
				return 1 ;
			}
		}
	}
	return 0 ;
}

static FVECTOR const *collision_poly_vertex( COL_POLY const *poly,
	int index )
{
	return &poly->vertices[ 0 ] + index ;
}

static int collision_poly_vertex_count( COL_POLY const *poly )
{
	return ( poly->flags & COL_POLY_TRIANGLE ) ? 3 : 4 ;
}

void MGS00_CollisionFinishHit( MGS00_COLLISION_QUERY const *query,
	MGS00_COLLISION_HIT *hit )
{
	MGS00_COLLISION_STATE *state ;
	COL_POLY *poly ;
	FVECTOR delta ;
	float distance ;
	u_int moverType ;

	state = &MGS00_CollisionWorkspace.state ;
	distance = hit->distance ;
	if( distance > MGS00_COLLISION_PLANE_EPSILON ){
		collision_subtract( &delta, &hit->point, &query->position ) ;
		collision_scale( &hit->push, &delta,
			1.0F - query->radius / distance ) ;
		hit->push.vw = 1.0F ;
	}else{
		collision_zero( &hit->push ) ;
	}
	poly = ( COL_POLY * )hit->polygon ;
	hit->normal = poly->normal ;
	if( state->mover == NULL ) return ;
	moverType = state->mover->transformFlags & COL_MOVER_TYPE_MASK ;
	if( moverType == COL_MOVER_TYPE_MATRIX ){
		collision_transform_vector( &hit->push, &hit->push,
			state->mover ) ;
		collision_transform_vector( &hit->normal, &poly->normal,
			state->mover ) ;
	}else if( moverType != COL_MOVER_TYPE_TRANSLATE ){
		return ;
	}
	collision_transform_point( &hit->point, &hit->point, state->mover ) ;
}

int MGS00_CollisionProjectInside( COL_POLY const *poly,
	FVECTOR const *point )
{
	FVECTOR const *vertices ;
	float pointA, pointB, edgeA, edgeB, cross ;
	int axisA, axisB, count, i, next ;

	vertices = MGS00_CollisionWorkspace.polygonVertices ;
	switch( poly->flags & COL_POLY_TYPE_MASK ){
	case 0x00040000:
		axisA = 1 ;
		axisB = 2 ;
		break ;
	case 0x00080000:
		axisA = 2 ;
		axisB = 0 ;
		break ;
	case 0x000c0000:
		axisA = 0 ;
		axisB = 1 ;
		break ;
	default:
		DBG_Printf( "Invalid Hazard Data(PROJ 0x%08x)\n",
			poly->flags & COL_POLY_TYPE_MASK ) ;
		DBG_Printf( " | FLAG = %08x\n", poly->mask ) ;
		DBG_Printf( " | pPlane = %p\n", ( void const * )poly ) ;
		return 0 ;
	}
	pointA = ( ( float const * )point )[ axisA ] ;
	pointB = ( ( float const * )point )[ axisB ] ;
	count = collision_poly_vertex_count( poly ) ;
	for( i = 0 ; i < count ; i++ ){
		next = i + 1 ;
		if( next == count ) next = 0 ;
		edgeA = ( ( float const * )&vertices[ i ] )[ axisA ] -
			( ( float const * )&vertices[ next ] )[ axisA ] ;
		edgeB = ( ( float const * )&vertices[ i ] )[ axisB ] -
			( ( float const * )&vertices[ next ] )[ axisB ] ;
		cross = edgeB * ( ( ( float const * )&vertices[ i ] )[ axisA ] -
			pointA ) - edgeA *
			( ( ( float const * )&vertices[ i ] )[ axisB ] - pointB ) ;
		if( cross > 0.0F ) return -i ;
	}
	return 1 ;
}

int MGS00_CollisionMakeHit( COL_POLY *poly,
	MGS00_COLLISION_QUERY *query, MGS00_COLLISION_HIT *hit,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	FVECTOR *vertices ;
	FVECTOR delta, edge ;
	FVECTOR const *start, *end ;
	float planeDistance, distance, along, lengthSq ;
	int count, side, edgeIndex, nextIndex, followingIndex ;

	state = &MGS00_CollisionWorkspace.state ;
	if( ( ( mask | poly->mask ) & MGS00_COLLISION_DOUBLE_SIDED ) == 0 ){
		state->planeFlags &= ~MGS00_COLLISION_DOUBLE_SIDED ;
		collision_subtract( &delta, &query->position,
			&poly->vertices[ 0 ] ) ;
		if( collision_dot( &delta, &poly->normal ) < 0.0F ){
			return 0 ;
		}
	}else{
		state->planeFlags |= MGS00_COLLISION_DOUBLE_SIDED ;
	}

	collision_subtract( &delta, &poly->vertices[ 0 ], &query->position ) ;
	planeDistance = collision_dot( &poly->normal, &delta ) ;
	collision_scale( &hit->point, &poly->normal, planeDistance ) ;
	collision_add( &hit->point, &hit->point, &query->position ) ;
	hit->point.vw = 1.0F ;
	distance = fabsf( planeDistance ) ;
	if( query->radius < distance ) return 0 ;
	hit->planeDistance = distance ;
	hit->distance = distance ;
	hit->contactDistance = distance ;
	hit->polygon = poly ;
	hit->owner = state->mover ;

	vertices = MGS00_CollisionWorkspace.polygonVertices ;
	vertices[ 0 ] = poly->vertices[ 0 ] ;
	vertices[ 1 ] = poly->vertices[ 1 ] ;
	vertices[ 2 ] = poly->vertices[ 2 ] ;
	vertices[ 3 ] = poly->vertices[ 3 ] ;
	side = MGS00_CollisionProjectInside( poly, &hit->point ) ;
	if( side > 0 ){
		MGS00_CollisionFinishHit( query, hit ) ;
		hit->type = MGS00_COLLISION_HIT_PLANE ;
		if( distance <= MGS00_COLLISION_PLANE_EPSILON ){
			collision_scale( &hit->push, &poly->normal,
				query->radius ) ;
			hit->push.vw = poly->normal.vw ;
		}
		return 1 ;
	}

	count = collision_poly_vertex_count( poly ) ;
	edgeIndex = -side ;
	nextIndex = edgeIndex + 1 ;
	if( nextIndex >= count ) nextIndex = 0 ;
	start = &vertices[ edgeIndex ] ;
	end = &vertices[ nextIndex ] ;
	collision_subtract( &delta, &query->position, start ) ;
	collision_subtract( &edge, end, start ) ;
	lengthSq = collision_length_sq( &edge ) ;
	along = collision_dot( &delta, &edge ) / lengthSq ;
	collision_scale( &hit->point, &edge, along ) ;
	collision_add( &hit->point, &hit->point, start ) ;
	collision_subtract( &delta, &hit->point, &query->position ) ;
	distance = sqrtf( collision_length_sq( &delta ) ) ;
	hit->distance = distance ;
	if( query->radius <= distance ) return 0 ;

	if( along < 0.0F ){
		collision_subtract( &delta, &query->position, start ) ;
		distance = sqrtf( collision_length_sq( &delta ) ) ;
		hit->distance = distance ;
		if( query->radius < distance ){
			if( edgeIndex != 0 ) return 0 ;
			start = &vertices[ count - 1 ] ;
			end = &vertices[ 0 ] ;
			collision_subtract( &delta, &query->position, start ) ;
			collision_subtract( &edge, end, start ) ;
			along = collision_dot( &delta, &edge ) /
				collision_length_sq( &edge ) ;
			collision_scale( &hit->point, &edge, along ) ;
			collision_add( &hit->point, &hit->point, start ) ;
			collision_subtract( &delta, &hit->point,
				&query->position ) ;
			distance = sqrtf( collision_length_sq( &delta ) ) ;
			hit->distance = distance ;
			if( query->radius <= distance || along > 1.0F ) return 0 ;
			MGS00_CollisionFinishHit( query, hit ) ;
			hit->type = MGS00_COLLISION_HIT_EDGE ;
			collision_subtract( &hit->edge, end, start ) ;
			hit->edge.vw = end->vw ;
			collision_normalize( &hit->edge ) ;
			return 1 ;
		}
		hit->point = *start ;
		MGS00_CollisionFinishHit( query, hit ) ;
		hit->type = MGS00_COLLISION_HIT_VERTEX ;
		return 1 ;
	}

	if( along <= 1.0F ){
		MGS00_CollisionFinishHit( query, hit ) ;
		hit->type = MGS00_COLLISION_HIT_EDGE ;
		collision_subtract( &hit->edge, end, start ) ;
		hit->edge.vw = end->vw ;
		collision_normalize( &hit->edge ) ;
		return 1 ;
	}

	collision_subtract( &delta, &query->position, end ) ;
	distance = sqrtf( collision_length_sq( &delta ) ) ;
	hit->distance = distance ;
	if( distance <= query->radius ){
		hit->point = *end ;
		MGS00_CollisionFinishHit( query, hit ) ;
		hit->type = MGS00_COLLISION_HIT_VERTEX ;
		return 1 ;
	}
	if( edgeIndex == count - 1 ) return 0 ;
	followingIndex = nextIndex + 1 ;
	if( followingIndex >= count ) followingIndex = 0 ;
	start = &vertices[ nextIndex ] ;
	end = &vertices[ followingIndex ] ;
	collision_subtract( &delta, &query->position, start ) ;
	collision_subtract( &edge, end, start ) ;
	along = collision_dot( &delta, &edge ) / collision_length_sq( &edge ) ;
	collision_scale( &hit->point, &edge, along ) ;
	collision_add( &hit->point, &hit->point, start ) ;
	collision_subtract( &delta, &hit->point, &query->position ) ;
	distance = sqrtf( collision_length_sq( &delta ) ) ;
	hit->distance = distance ;
	if( query->radius < distance || along < 0.0F ) return 0 ;
	MGS00_CollisionFinishHit( query, hit ) ;
	hit->type = MGS00_COLLISION_HIT_EDGE ;
	collision_subtract( &hit->edge, end, start ) ;
	hit->edge.vw = end->vw ;
	collision_normalize( &hit->edge ) ;
	return 1 ;
}

MGS00_COLLISION_HIT *MGS00_CollisionTestSinglePoly(
	MGS00_COLLISION_QUERY *query, COL_POLY *poly,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_HIT *hit ;

	if( poly == NULL ) return NULL ;
	mask |= MGS00_COLLISION_QUERY_MASK ;
	if( poly->flags & mask ) return NULL ;
	state = &MGS00_CollisionWorkspace.state ;
	hit = &MGS00_CollisionWorkspace.singleHit ;
	state->count = 0 ;
	state->mask = mask ;
	state->query = query ;
	state->segmentQuery = NULL ;
	state->baseQuery = query ;
	state->secondaryQuery = NULL ;
	if( !MGS00_CollisionMakeHit( poly, query, hit, mask ) ) return NULL ;
	return hit ;
}

MGS00_COLLISION_HIT *MGS00_CollisionTestSinglePolyAt(
	float radius, COL_POLY *poly, FVECTOR const *position,
	u_int mask )
{
	MGS00_COLLISION_QUERY *query ;

	query = &MGS00_CollisionWorkspace.singleQuery.sphere ;
	query->radius = radius ;
	query->position = *position ;
	return MGS00_CollisionTestSinglePoly( query, poly, mask ) ;
}

static void collision_remove_hit( MGS00_COLLISION_HIT *hits,
	int count, int index )
{
	if( index + 1 < count ){
		memmove( &hits[ index ], &hits[ index + 1 ],
			( count - index - 1 ) * sizeof( hits[ 0 ] ) ) ;
	}
}

void MGS00_CollisionAddPoly( COL_POLY *poly,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_HIT *candidate, *hits, *hit, *furthest ;
	float cosine, candidateLengthSq, hitLengthSq ;
	int i ;

	state = &MGS00_CollisionWorkspace.state ;
	candidate = &MGS00_CollisionWorkspace.candidate ;
	hits = MGS00_CollisionWorkspace.hits ;
	if( !MGS00_CollisionMakeHit( poly, state->query, candidate, mask ) ) return ;
	if( !collision_distance_is_valid( candidate->distance ) ){

		if( collision_trace_bad_hit() ){
			fprintf( stderr, "[collision-bad-hit] count=%d distance=%08x query=%p mover=%p oct=%p poly=%p flags=%08x mask=%08x\n",
				state->count, collision_float_bits( candidate->distance ), state->query,
				state->mover, state->octPoly, poly, poly->flags, poly->mask ) ;
			fprintf( stderr, "[collision-bad-hit] query=(%g,%g,%g,%g) point=(%g,%g,%g,%g) plane=(%g,%g,%g,%g)\n",
				state->query->position.vx, state->query->position.vy,
				state->query->position.vz, state->query->position.vw,
				candidate->point.vx, candidate->point.vy,
				candidate->point.vz, candidate->point.vw,
				poly->normal.vx, poly->normal.vy,
				poly->normal.vz, poly->normal.vw ) ;
		}
		return ;
	}

	for( ;; ){
		for( i = 0 ; i < state->count ; i++ ){
			hit = &hits[ i ] ;
			cosine = MGS00_CollisionVectorCosine( &candidate->push,
				&hit->push ) ;
			if( 1.0F - cosine < MGS00_COLLISION_PLANE_EPSILON ){
				candidateLengthSq = collision_length_sq(
					&candidate->push ) ;
				hitLengthSq = collision_length_sq( &hit->push ) ;
				if( candidateLengthSq <= hitLengthSq ) return ;
				collision_remove_hit( hits,
					state->count < MGS00_COLLISION_HIT_COUNT ?
					state->count : MGS00_COLLISION_HIT_COUNT, i ) ;
				state->count-- ;
				break ;
			}
			if( MGS00_CollisionPolygonsTouch( candidate->polygon,
			    hit->polygon ) ){
				if( hit->distance <= candidate->distance ) return ;
				collision_remove_hit( hits,
					state->count < MGS00_COLLISION_HIT_COUNT ?
					state->count : MGS00_COLLISION_HIT_COUNT, i ) ;
				state->count-- ;
				break ;
			}
		}
		if( i >= state->count ) break ;
	}

	for( i = 0 ; i < state->count ; i++ ){
		hit = &hits[ i ] ;
		cosine = MGS00_CollisionVectorCosine( &candidate->push, &hit->push ) ;
		if( cosine + 1.0F < MGS00_COLLISION_PLANE_EPSILON ){
			collision_add( &hit->push, &hit->push, &candidate->push ) ;
			return ;
		}
	}
	if( state->count < MGS00_COLLISION_HIT_COUNT ){
		hits[ state->count++ ] = *candidate ;
		return ;
	}
	furthest = &hits[ 0 ] ;
	for( i = 1 ; i < MGS00_COLLISION_HIT_COUNT ; i++ ){
		if( hits[ i ].distance > furthest->distance ) furthest = &hits[ i ] ;
	}
	if( candidate->distance < furthest->distance ) *furthest = *candidate ;
}

int MGS00_CollisionPolyBBoxOverlaps( COL_POLY const *poly,
	MGS00_COLLISION_BBOX const *bbox )
{
	u_int flags ;
	FVECTOR const *vertices ;
	int minX, maxX, minY, maxY, minZ, maxZ ;

	flags = poly->flags ;
	vertices = &poly->vertices[ 0 ] ;
	minX = ( flags >> 20 ) & 3 ;
	maxX = ( flags >> 22 ) & 3 ;
	minY = ( flags >> 24 ) & 3 ;
	maxY = ( flags >> 26 ) & 3 ;
	minZ = ( flags >> 28 ) & 3 ;
	maxZ = flags >> 30 ;
	return vertices[ minX ].vx < bbox->max.vx &&
		bbox->min.vx < vertices[ maxX ].vx &&
		vertices[ minY ].vy < bbox->max.vy &&
		bbox->min.vy < vertices[ maxY ].vy &&
		vertices[ minZ ].vz < bbox->max.vz &&
		bbox->min.vz < vertices[ maxZ ].vz ;
}

void MGS00_CollisionTestPolyList( COL_HAZNODE *node,
	u_int mask )
{
	MGS00_COLLISION_BBOX *bbox ;
	COL_POLY *poly ;
	u_int count ;

	bbox = &MGS00_CollisionWorkspace.bbox ;
	count = node->n_ptree ;
	poly = node->ptree ;
	while( count != 0 ){
		if( MGS00_CollisionPolyBBoxOverlaps( poly, bbox ) ){
			MGS00_CollisionAddPoly( poly, mask ) ;
		}
		count-- ;
		poly++ ;
	}
}

void MGS00_CollisionTestNode( COL_HAZNODE *node,
	u_int mask )
{
	MGS00_COLLISION_BBOX *bbox ;
	COL_HAZNODE *child ;

	if( node->child_b != NULL ) MGS00_CollisionTestNode( node->child_b, mask ) ;
	if( node->flags2 & COL_NODE_DISABLED ) return ;
	bbox = &MGS00_CollisionWorkspace.bbox ;
	if( !collision_bbox_overlaps( bbox, &node->bbox_min,
	    &node->bbox_max ) ) return ;
	child = node->child_a ;
	if( node->ptree != NULL ){
		if( node->mask & mask ) return ;
		MGS00_CollisionTestPolyList( node, mask ) ;
	}
	if( child != NULL ) MGS00_CollisionTestNode( child, mask ) ;
}

void MGS00_CollisionTestOctree( HZD_DEFAULT_NODE *root,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_BBOX *bbox ;
	COL_PLANE_MGR *node ;
	COL_OCTPOLY *poly ;

	state = &MGS00_CollisionWorkspace.state ;
	bbox = &MGS00_CollisionWorkspace.bbox ;
	for( node = root->head ; node != NULL ; node = node->active_next ){
		if( node->state & COL_OCTNODE_EMPTY ) continue ;
		if( !collision_packed_bbox_overlaps( bbox, node->bmin,
		    node->bmax ) ) continue ;
		for( poly = node->head ; poly != NULL ; poly = poly->next ){
			if( poly->local.mask & mask ) continue ;
			state->octPoly = poly ;
			MGS00_CollisionAddPoly( &poly->local, mask ) ;
		}
	}
}

static int collision_grid_index( float value, float minimum,
	float inverseSize )
{
	return ( int )( ( value - minimum ) * inverseSize ) ;
}

void MGS00_CollisionTestGrid( MGS00_COLLISION_BBOX const *bbox,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_HIT *hits ;
	HZD_HDR *grid ;
	COL_HAZNODE *node ;
	COL_POLY *poly ;
	u_short const **cells ;
	u_char *visited ;
	u_short const *indices ;
	u_short header ;
	int gridIndex, cellCount, volume ;
	int minX, minY, minZ, maxX, maxY, maxZ ;
	int x, y, z, i, j, count, moverCount, moverIndex ;
	int duplicate ;

	state = &MGS00_CollisionWorkspace.state ;
	hits = MGS00_CollisionWorkspace.hits ;
	cells = MGS00_CollisionWorkspace.cells ;
	visited = MGS00_CollisionWorkspace.visited ;
	for( gridIndex = HZD_CurrentHdrCache->count - 1 ;
	     gridIndex >= 0 ; gridIndex-- ){
		grid = HZD_CurrentHdrCache->headers[ gridIndex ] ;
		memset( visited, 0, MGS00_COLLISION_VISITED_SIZE ) ;
		cellCount = 0 ;
		if( collision_packed_bbox_overlaps( bbox, grid->bounds_min,
		    grid->bounds_max ) ){
			minX = collision_grid_index( bbox->min.vx,
				grid->bounds_min[ 0 ], grid->cell_size_x ) ;
			maxX = collision_grid_index( bbox->max.vx,
				grid->bounds_min[ 0 ], grid->cell_size_x ) ;
			minY = collision_grid_index( bbox->min.vy,
				grid->bounds_min[ 1 ], grid->cell_size_y ) ;
			maxY = collision_grid_index( bbox->max.vy,
				grid->bounds_min[ 1 ], grid->cell_size_y ) ;
			minZ = collision_grid_index( bbox->min.vz,
				grid->bounds_min[ 2 ], grid->cell_size_z ) ;
			maxZ = collision_grid_index( bbox->max.vz,
				grid->bounds_min[ 2 ], grid->cell_size_z ) ;
			if( minX < 0 ) minX = 0 ;
			if( maxX >= grid->grid_dim_x ) maxX = grid->grid_dim_x - 1 ;
			if( minY < 0 ) minY = 0 ;
			if( maxY >= grid->grid_dim_y ) maxY = grid->grid_dim_y - 1 ;
			if( minZ < 0 ) minZ = 0 ;
			if( maxZ >= grid->grid_dim_z ) maxZ = grid->grid_dim_z - 1 ;
			volume = ( maxX - minX + 1 ) * ( maxY - minY + 1 ) *
				( maxZ - minZ + 1 ) ;
			for( z = minZ ; z <= maxZ &&
			     cellCount < MGS00_COLLISION_CELL_COUNT ; z++ ){
				for( y = minY ; y <= maxY &&
				     cellCount < MGS00_COLLISION_CELL_COUNT ; y++ ){
					for( x = minX ; x <= maxX &&
					     cellCount < MGS00_COLLISION_CELL_COUNT ; x++ ){
						cells[ cellCount++ ] = HZD_GridCell( grid, x, y, z ) ;
					}
				}
			}
			cellCount = volume < MGS00_COLLISION_CELL_COUNT ?
				volume : MGS00_COLLISION_CELL_COUNT ;
		}
		for( i = 0 ; i < cellCount ; i++ ){
			indices = cells[ i ] ;
			if( indices == NULL ) continue ;
			header = *indices++ ;
			count = header & 0x7fff ;
			for( j = 0 ; j < count ; j++, indices++ ){
				poly = grid->index_a + ( short )*indices ;
				if( poly->mask & mask ) continue ;
				duplicate = 0 ;
				for( x = 0 ; x < state->count ; x++ ){
					if( hits[ x ].polygon == poly ){
						duplicate = 1 ;
						break ;
					}
				}
				if( !duplicate ) MGS00_CollisionAddPoly( poly, mask ) ;
			}
			if( ( header & 0x8000 ) == 0 ) continue ;
			moverCount = ( short )*indices ;
			while( moverCount > 0 ){
				indices++ ;
				moverIndex = ( short )*indices ;
				node = grid->planes + moverIndex ;
				if( ( node->flags2 & COL_NODE_DISABLED ) == 0 &&
				    visited[ moverIndex ] == 0 ){
					visited[ moverIndex ] = 1 ;
					poly = node->ptree ;
					for( count = node->n_ptree ; count > 0 ;
					     count--, poly++ ){
						if( ( poly->mask & mask ) == 0 ){
							MGS00_CollisionAddPoly( poly, mask ) ;
						}
					}
				}
				moverCount-- ;
			}
		}
	}
}

static void collision_transform_query( MGS00_COLLISION_QUERY *out,
	MGS00_COLLISION_QUERY const *query, COL_MOVER const *mover )
{
	float x, y, z ;

	x = query->position.vx ;
	y = query->position.vy ;
	z = query->position.vz ;
	out->position.vx = x * mover->inverse.row[ 0 ].vx + y * mover->inverse.row[ 1 ].vx +
		z * mover->inverse.row[ 2 ].vx +
		mover->inverse.row[ 3 ].vx * query->position.vw ;
	out->position.vy = x * mover->inverse.row[ 0 ].vy + y * mover->inverse.row[ 1 ].vy +
		z * mover->inverse.row[ 2 ].vy +
		mover->inverse.row[ 3 ].vy * query->position.vw ;
	out->position.vz = x * mover->inverse.row[ 0 ].vz + y * mover->inverse.row[ 1 ].vz +
		z * mover->inverse.row[ 2 ].vz +
		mover->inverse.row[ 3 ].vz * query->position.vw ;
	out->position.vw = mover->inverse.row[ 3 ].vw ;
}

int MGS00_TestModelCollisionPrepared( MGS00_COLLISION_QUERY *query,
	u_int mask )
{
	MGS00_COLLISION_QUERY *localQuery ;
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_BBOX bbox, *scratchBBox ;
	HZD_TRAP_POOL *manager ;
	COL_MOVER *mover ;
	u_int moverType ;
	int i ;

	state = &MGS00_CollisionWorkspace.state ;
	scratchBBox = &MGS00_CollisionWorkspace.bbox ;
	memset( MGS00_CollisionWorkspace.cache, 0,
		MGS00_COLLISION_HIT_COUNT * sizeof( void * ) ) ;
	mask |= MGS00_COLLISION_QUERY_MASK ;
	state->count = 0 ;
	state->mask = mask ;
	state->resultFlags = 0 ;
	state->query = query ;
	state->segmentQuery = NULL ;
	state->baseQuery = query ;
	state->secondaryQuery = NULL ;
	state->mover = NULL ;
	state->octPoly = NULL ;
	state->segmentPushMode = 0 ;
	MGS00_CollisionQueryBBox( &bbox, query ) ;
	*scratchBBox = bbox ;
	MGS00_CollisionPublishResults( 2 ) ;
	MGS00_CollisionTestGrid( &bbox, mask ) ;
	MGS00_CollisionTestOctree( HZD_CurrentListNode, mask ) ;

	manager = HZD_CurrentTrapManager ;
	if( manager->instanceCount != 0 ){
		localQuery = &MGS00_CollisionWorkspace.transformedSphere ;
		localQuery->radius = query->radius ;
		for( i = manager->instanceCount - 1 ; i >= 0 ; i-- ){
			mover = manager->index[ i ] ;
			if( mover->transformFlags & COL_MOVER_DISABLED ) continue ;
			moverType = mover->transformFlags & COL_MOVER_TYPE_MASK ;
			if( moverType == COL_MOVER_TYPE_TRANSLATE ){
				collision_add( &localQuery->position, &mover->inverse.row[ 3 ],
					&query->position ) ;
				localQuery->position.vw = mover->inverse.row[ 3 ].vw ;
				state->query = localQuery ;
			}else if( moverType < 3 ){
				if( moverType == COL_MOVER_TYPE_IDENTITY ){
					state->query = query ;
				}
			}else if( moverType == COL_MOVER_TYPE_MATRIX ){
				collision_transform_query( localQuery, query, mover ) ;
				state->query = localQuery ;
			}
			state->mover = mover ;
			MGS00_CollisionQueryBBox( &bbox, state->query ) ;
			*scratchBBox = bbox ;
			MGS00_CollisionTestNode( mover->root, mask ) ;
		}
		state->query = query ;
		if( state->count < 0 ) state->count = 0 ;
	}
	return state->count ;
}

static void collision_combine_vectors( FVECTOR *out, FVECTOR const *a,
	FVECTOR const *b )
{
	FVECTOR difference ;
	float aLengthSq, bLengthSq, product ;
	float aLength, bLength, cosine, sine, projectedLength, scale ;

	aLengthSq = collision_length_sq( a ) ;
	bLengthSq = collision_length_sq( b ) ;
	product = collision_dot( a, b ) ;

	if( product > 0.0F && aLengthSq > MGS00_COLLISION_LENGTH_EPSILON &&
		bLengthSq > MGS00_COLLISION_LENGTH_EPSILON ){
		cosine = product / sqrtf( aLengthSq * bLengthSq ) ;
		if( 1.0F - cosine < MGS00_COLLISION_PLANE_EPSILON ){
			*out = aLengthSq >= bLengthSq ? *a : *b ;
			out->vw = 0.0F ;
			return ;
		}
	}
	if( bLengthSq < product ){
		*out = *a ;
	}else if( aLengthSq < product ){
		*out = *b ;
	}else{
		aLength = sqrtf( aLengthSq ) ;
		bLength = sqrtf( bLengthSq ) ;
		cosine = product / ( aLength * bLength ) ;
		if( fabsf( cosine ) < MGS00_COLLISION_PLANE_EPSILON ){
			collision_add( out, a, b ) ;
			out->vw = 0.0F ;
		}else{

		sine = sqrtf( fabsf( 1.0F - cosine * cosine ) ) ;
		projectedLength = aLength / cosine ;
		collision_scale( &difference, b,
			projectedLength / bLength ) ;
		collision_subtract( &difference, &difference, a ) ;

		if( sine == 0.0F && difference.vx == 0.0F &&
			difference.vy == 0.0F && difference.vz == 0.0F &&
			difference.vw == 0.0F ){
			*out = *a ;
			out->vw = 0.0F ;
			return ;
		}
		scale = 1.0F - ( projectedLength - bLength ) /
			( sine * projectedLength * sine ) ;
			collision_scale( &difference, &difference, scale ) ;
			collision_add( out, a, &difference ) ;
			out->vw = 0.0F ;
		}
	}
}

static void collision_constrain_plane( FVECTOR *push,
	FVECTOR const *movedPoint, float radius,
	MGS00_COLLISION_HIT const *hit )
{
	COL_POLY const *poly ;
	FVECTOR planePoint, delta, correction ;
	float projection ;

	if( ( hit->type & MGS00_COLLISION_HIT_PLANE ) == 0 ) return ;
	poly = ( COL_POLY const * )hit->polygon ;
	collision_scale( &planePoint, &poly->normal, radius ) ;
	collision_add( &planePoint, &planePoint, &poly->vertices[ 0 ] ) ;
	collision_subtract( &delta, movedPoint, &planePoint ) ;
	projection = collision_dot( &delta, &poly->normal ) ;
	if( projection < 0.0F ){
		collision_scale( &correction, &poly->normal, -projection ) ;
		push->vx += correction.vx ;
		push->vy += correction.vy ;
		push->vz += correction.vz ;
	}
}

static void collision_combine_pair( FVECTOR *out,
	MGS00_COLLISION_HIT *const *pair )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_QUERY const *query ;
	MGS00_COLLISION_HIT *copyA, *copyB ;
	FVECTOR movedPoint ;

	state = &MGS00_CollisionWorkspace.state ;
	copyA = &MGS00_CollisionWorkspace.reductionPair[ 0 ] ;
	copyB = &MGS00_CollisionWorkspace.reductionPair[ 1 ] ;
	collision_combine_vectors( out, &pair[ 0 ]->push, &pair[ 1 ]->push ) ;
	query = state->query ;
	if( state->segmentQuery != NULL ){
		query = &state->segmentQuery->sphere ;
	}
	if( query == NULL ) return ;
	collision_add( &movedPoint, out, &query->position ) ;
	collision_constrain_plane( out, &movedPoint, query->radius, copyA ) ;
	collision_constrain_plane( out, &movedPoint, query->radius, copyB ) ;
}

static void collision_reduce_hits( FVECTOR *out,
	MGS00_COLLISION_HIT **hits, int count )
{
	MGS00_COLLISION_HIT *copyA, *copyB ;

	if( count == 0 ){
		collision_zero( out ) ;
		return ;
	}
	if( count == 1 ){
		*out = hits[ 0 ]->push ;
		return ;
	}
	if( count == 2 ){
		copyA = &MGS00_CollisionWorkspace.reductionPair[ 0 ] ;
		copyB = &MGS00_CollisionWorkspace.reductionPair[ 1 ] ;
		*copyA = *hits[ 0 ] ;
		*copyB = *hits[ 1 ] ;
		collision_combine_vectors( out, &hits[ 0 ]->push,
			&hits[ 1 ]->push ) ;
		return ;
	}
	collision_reduce_hits( &hits[ 1 ]->push, hits + 1, count - 1 ) ;
	collision_combine_pair( out, hits ) ;
}

void MGS00_CollisionSelectNearest( MGS00_COLLISION_HIT **selected,
	MGS00_COLLISION_HIT *hits, int selectedCount,
	int hitCount )
{
	MGS00_COLLISION_HIT *candidate, *best ;
	float bestDistance ;
	int i, j, duplicate ;

	for( i = 0 ; i < selectedCount ; i++ ){
		best = NULL ;
		bestDistance = MGS00_COLLISION_DISTANCE_MAX ;
		for( j = 0 ; j < hitCount ; j++ ){
			candidate = &hits[ j ] ;
			duplicate = 0 ;
			if( i > 0 ){
				while( duplicate < i &&
				       selected[ duplicate ] != candidate ){
					duplicate++ ;
				}
			}
			if( duplicate == i && candidate->distance < bestDistance ){
				best = candidate ;
				bestDistance = candidate->distance ;
			}
		}
		selected[ i ] = best ;
	}
}

static void collision_limit_push( FVECTOR *push )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_SEGMENT_QUERY *segment ;
	FVECTOR *segmentDelta ;
	FVECTOR line[ 3 ], hit ;
	float length ;

	state = &MGS00_CollisionWorkspace.state ;
	segmentDelta = &MGS00_CollisionWorkspace.segmentDelta ;
	length = sqrtf( collision_length_sq( push ) ) ;
	segment = state->secondaryQuery ;
	if( segment == NULL ){
		if( state->baseQuery->radius + state->baseQuery->radius < length ){
			state->resultFlags |= MGS00_COLLISION_RESULT_RANGE ;
			collision_zero( push ) ;
		}
	}else if( sqrtf( collision_length_sq( segmentDelta ) ) +
	          segment->radius + segment->radius < length ){
		state->resultFlags |= MGS00_COLLISION_RESULT_RANGE ;
		push->vx = -segmentDelta->vx ;
		push->vy = -segmentDelta->vy ;
		push->vz = -segmentDelta->vz ;
	}

	if( segment == NULL ){
		if( state->baseQuery == NULL ) return ;
		line[ 0 ] = state->baseQuery->position ;
		line[ 1 ] = line[ 0 ] ;
		line[ 1 ].vx += push->vx ;
		line[ 1 ].vy += push->vy ;
		line[ 1 ].vz += push->vz ;
		collision_subtract( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
		if( COL_LineCheck( line, &hit, state->mask ) != 0 ){
			state->resultFlags |= MGS00_COLLISION_RESULT_LINE ;
			collision_zero( push ) ;
		}
	}else{
		line[ 0 ] = segment->end ;
		line[ 1 ] = segment->start ;
		line[ 1 ].vx += push->vx ;
		line[ 1 ].vy += push->vy ;
		line[ 1 ].vz += push->vz ;
		collision_subtract( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
		if( COL_LineCheck( line, &hit, state->mask ) != 0 ){
			state->resultFlags |= MGS00_COLLISION_RESULT_LINE ;
			push->vx = -segmentDelta->vx ;
			push->vy = -segmentDelta->vy ;
			push->vz = -segmentDelta->vz ;
		}
	}
}

void MGS00_CollisionGetCombinedPush( FVECTOR *push )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_HIT *hits ;
	MGS00_COLLISION_HIT *selected[ MGS00_COLLISION_HIT_COUNT ] ;
	int count ;
	int index ;

	state = &MGS00_CollisionWorkspace.state ;
	hits = MGS00_CollisionWorkspace.hits ;
	count = state->count ;
	if( count > MGS00_COLLISION_HIT_COUNT ) count = MGS00_COLLISION_HIT_COUNT ;
	MGS00_CollisionSelectNearest( selected, hits, count, count ) ;
	for( index = 0 ; index < count ; index++ ){
		if( selected[ index ] == NULL ){
			if( collision_trace_bad_hit() ){
				fprintf( stderr, "[collision-bad-select] index=%d count=%d state=%d first-distance=%08x first-poly=%p\n",
					index, count, state->count,
					collision_float_bits( hits[ 0 ].distance ),
					hits[ 0 ].polygon ) ;
			}
			collision_zero( push ) ;
			return ;
		}
	}
	if( count == 0 ){
		collision_zero( push ) ;
	}else if( count == 1 ){
		*push = selected[ 0 ]->push ;
	}else if( count == 2 ){
		collision_combine_vectors( push, &selected[ 0 ]->push,
			&selected[ 1 ]->push ) ;
	}else{
		collision_reduce_hits( push, selected, count ) ;
	}
	if( count != 0 && collision_trace_bad_hit() &&
		( !isfinite( push->vx ) || !isfinite( push->vy ) ||
		  !isfinite( push->vz ) || !isfinite( push->vw ) ) ){
		fprintf( stderr, "[collision-bad-push] phase=combined count=%d push=(%08x,%08x,%08x,%08x)\n",
			count, collision_float_bits( push->vx ),
			collision_float_bits( push->vy ), collision_float_bits( push->vz ),
			collision_float_bits( push->vw ) ) ;
		for( index = 0 ; index < count ; index++ ){
			fprintf( stderr, "[collision-bad-push-hit] index=%d distance=%08x point=(%g,%g,%g,%g) push=(%g,%g,%g,%g) normal=(%g,%g,%g,%g) poly=%p\n",
				index, collision_float_bits( selected[ index ]->distance ),
				selected[ index ]->point.vx, selected[ index ]->point.vy,
				selected[ index ]->point.vz, selected[ index ]->point.vw,
				selected[ index ]->push.vx, selected[ index ]->push.vy,
				selected[ index ]->push.vz, selected[ index ]->push.vw,
				selected[ index ]->normal.vx, selected[ index ]->normal.vy,
				selected[ index ]->normal.vz, selected[ index ]->normal.vw,
				selected[ index ]->polygon ) ;
		}
	}
	if( count != 0 ) collision_limit_push( push ) ;
	if( count != 0 && collision_trace_bad_hit() &&
		( !isfinite( push->vx ) || !isfinite( push->vy ) ||
		  !isfinite( push->vz ) || !isfinite( push->vw ) ) ){
		fprintf( stderr, "[collision-bad-push] phase=limited count=%d push=(%08x,%08x,%08x,%08x)\n",
			count, collision_float_bits( push->vx ),
			collision_float_bits( push->vy ), collision_float_bits( push->vz ),
			collision_float_bits( push->vw ) ) ;
	}
}

int MGS00_CollisionCollectHitOwners( COL_MOVER **owners )
{
	MGS00_COLLISION_STATE	*state ;
	MGS00_COLLISION_HIT	*hits ;
	MGS00_COLLISION_HIT	*selected[ MGS00_COLLISION_HIT_COUNT ] ;
	int			count ;
	int			index ;

	memset( owners, 0, MGS00_COLLISION_HIT_COUNT * sizeof( *owners ) ) ;
	state = &MGS00_CollisionWorkspace.state ;
	hits = MGS00_CollisionWorkspace.hits ;
	count = state->count ;
	if( count > MGS00_COLLISION_HIT_COUNT ) count = MGS00_COLLISION_HIT_COUNT ;
	MGS00_CollisionSelectNearest( selected, hits, count, count ) ;
	for( index = 0 ; index < count ; index++ ){
		owners[ index ] = selected[ index ]->owner ;
	}
	return count ;
}

void MGS00_CollisionGetAuxPush( FVECTOR *push )
{
	MGS00_CollisionGetCombinedPush( push ) ;
}

void MGS00_CollisionSortHits( MGS00_COLLISION_HIT **sorted,
	MGS00_COLLISION_HIT *hits, int sortedCount,
	int hitCount )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_SEGMENT_QUERY *segment ;
	MGS00_COLLISION_HIT *candidate ;
	FVECTOR *segmentDelta ;
	FVECTOR direction, delta ;
	float length, projection, bestDistance ;
	int i, j, duplicate ;

	state = &MGS00_CollisionWorkspace.state ;
	segment = state->segmentQuery ;
	if( segment != NULL ){
		segmentDelta = &MGS00_CollisionWorkspace.segmentDelta ;
		segmentDelta->vx = segment->start.vx - segment->end.vx ;
		segmentDelta->vy = segment->start.vy - segment->end.vy ;
		segmentDelta->vz = segment->start.vz - segment->end.vz ;
		direction = *segmentDelta ;
		length = sqrtf( collision_length_sq( &direction ) ) ;
		if( length >= 1.0e-6F ){
			collision_normalize( &direction ) ;
			if( sortedCount < 1 ) return ;
			for( i = 0 ; i < sortedCount ; i++ ){
				collision_subtract( &delta, &hits[ i ].point,
					&segment->end ) ;
				projection = collision_dot( &delta, &direction ) ;
				hits[ i ].distance = projection -
					fabsf( collision_dot( &direction,
					&hits[ i ].normal ) ) ;
			}
		}
	}
	for( i = 0 ; i < sortedCount ; i++ ){
		bestDistance = MGS00_COLLISION_DISTANCE_MAX ;
		for( j = 0 ; j < hitCount ; j++ ){
			candidate = &hits[ j ] ;
			duplicate = 0 ;
			if( i > 0 ){
				while( duplicate < i && sorted[ duplicate ] != candidate ){
					duplicate++ ;
				}
			}
			if( duplicate == i && candidate->distance < bestDistance ){
				sorted[ i ] = candidate ;
				bestDistance = candidate->distance ;
			}
		}
	}
}

static int collision_segment_within_radius(
	MGS00_COLLISION_QUERY const *query, FVECTOR const *start,
	FVECTOR const *end )
{
	FVECTOR segment, offset, nearest ;
	float projection, lengthSquared, distanceSquared ;

	collision_subtract( &segment, end, start ) ;
	collision_subtract( &offset, &query->position, start ) ;
	projection = collision_dot( &segment, &offset ) ;
	if( projection <= 0.0F ){
		distanceSquared = collision_length_sq( &offset ) ;
	}else{
		lengthSquared = collision_length_sq( &segment ) ;
		if( lengthSquared < projection ){
			collision_subtract( &offset, &query->position, end ) ;
			distanceSquared = collision_length_sq( &offset ) ;
		}else{
			collision_scale( &nearest, &segment,
				projection / lengthSquared ) ;
			collision_subtract( &nearest, &nearest, &offset ) ;
			distanceSquared = collision_length_sq( &nearest ) ;
		}
	}
	return distanceSquared < query->radius * query->radius ;
}

static void collision_mover_point_to_world( FVECTOR *point,
	COL_MOVER const *mover )
{
	FVECTOR source ;
	u_int type ;

	type = mover->transformFlags & COL_MOVER_TYPE_MASK ;
	if( type == COL_MOVER_TYPE_TRANSLATE ){
		point->vx += mover->inverse.row[ 3 ].vx ;
		point->vy += mover->inverse.row[ 3 ].vy ;
		point->vz += mover->inverse.row[ 3 ].vz ;
		return ;
	}
	if( type != COL_MOVER_TYPE_MATRIX ) return ;
	source = *point ;
	point->vx = source.vx * mover->inverse.row[ 0 ].vx +
		source.vy * mover->inverse.row[ 1 ].vx +
		source.vz * mover->inverse.row[ 2 ].vx + mover->inverse.row[ 3 ].vx ;
	point->vy = source.vx * mover->inverse.row[ 0 ].vy +
		source.vy * mover->inverse.row[ 1 ].vy +
		source.vz * mover->inverse.row[ 2 ].vy + mover->inverse.row[ 3 ].vy ;
	point->vz = source.vx * mover->inverse.row[ 0 ].vz +
		source.vy * mover->inverse.row[ 1 ].vz +
		source.vz * mover->inverse.row[ 2 ].vz + mover->inverse.row[ 3 ].vz ;
	point->vw = mover->inverse.row[ 3 ].vw ;
}

static int collision_hit_near_polygon_edge( float radius,
	MGS00_COLLISION_HIT const *hit,
	FVECTOR const *position )
{
	MGS00_COLLISION_QUERY query ;
	COL_MOVER const *mover ;
	COL_POLY const *poly ;
	FVECTOR delta ;
	FVECTOR const *start, *end ;
	float planeDistance ;
	int count, side, i, next ;

	query.radius = radius ;
	query.position = *position ;
	mover = ( COL_MOVER const * )hit->owner ;
	if( mover != NULL ) collision_mover_point_to_world( &query.position, mover ) ;
	poly = ( COL_POLY const * )hit->polygon ;
	collision_subtract( &delta, &poly->vertices[ 0 ], &query.position ) ;
	planeDistance = collision_dot( &poly->normal, &delta ) ;
	collision_scale( &delta, &poly->normal, planeDistance ) ;
	collision_add( &query.position, &query.position, &delta ) ;
	query.position.vw = 1.0F ;
	if( radius <= fabsf( planeDistance ) ) return 0 ;
	side = collision_project_direct( poly, &query.position ) ;
	if( side > 0 ) return 0 ;
	count = collision_poly_vertex_count( poly ) ;
	for( i = 0 ; i < count ; i++ ){
		next = ( i + 1 ) % count ;
		start = collision_poly_vertex( poly, i ) ;
		end = collision_poly_vertex( poly, next ) ;
		if( collision_segment_within_radius( &query, start, end ) ){
			return 1 ;
		}
	}
	return 0 ;
}

static void collision_build_segment_push( float maximum,
	FVECTOR *push, MGS00_COLLISION_HIT *hit )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_SEGMENT_QUERY *segment ;
	FVECTOR *segmentDelta ;
	FVECTOR *negate ;
	FVECTOR relative, projection, perpendicular, movedPoint ;
	FVECTOR startRelative, endRelative ;
	float along, perpendicularLength, perpendicularSquared, root, advance ;
	float startPlane, endPlane, divisor, correction ;

	state = &MGS00_CollisionWorkspace.state ;
	segment = state->segmentQuery ;
	segmentDelta = &MGS00_CollisionWorkspace.segmentDelta ;
	negate = &MGS00_CollisionWorkspace.negate ;
	collision_subtract( &relative, &hit->point, &segment->end ) ;
	if( sqrtf( collision_length_sq( &relative ) ) < 1.0e-6F ){
		collision_zero( push ) ;
		return ;
	}
	along = collision_dot( &relative, segmentDelta ) ;
	collision_scale( &projection, segmentDelta, along ) ;
	collision_subtract( &perpendicular, &relative, &projection ) ;
	perpendicularLength = sqrtf( collision_length_sq( &perpendicular ) ) ;
	perpendicularSquared = perpendicularLength * perpendicularLength ;
	root = 0.0F ;
	if( perpendicularSquared <= segment->radius * segment->radius ){
		root = sqrtf( segment->radius * segment->radius -
			perpendicularSquared ) ;
	}
	advance = root + maximum - along ;
	if( maximum < advance ) advance = maximum ;
	push->vx = segmentDelta->vx * advance ;
	push->vy = segmentDelta->vy * advance ;
	push->vz = segmentDelta->vz * advance ;
	push->vx = negate->vx - push->vx ;
	push->vy = negate->vy - push->vy ;
	push->vz = negate->vz - push->vz ;
	collision_add( &movedPoint, &segment->start, push ) ;
	if( collision_hit_near_polygon_edge( segment->radius, hit,
		&movedPoint ) == 0 ){
		hit->type |= MGS00_COLLISION_HIT_OUTSIDE_EDGE ;
		return ;
	}

	collision_subtract( &startRelative, &segment->start, &hit->point ) ;
	collision_subtract( &endRelative, &segment->end, &hit->point ) ;
	startPlane = collision_dot( &startRelative, &hit->normal ) ;
	endPlane = collision_dot( &endRelative, &hit->normal ) ;
	if( !( startPlane * endPlane < 0.0F ) ){
		if( startPlane < 0.0F || !( startPlane <= segment->radius ) ){
			collision_zero( push ) ;
			return ;
		}
	}
	divisor = -collision_dot( segmentDelta, &hit->normal ) ;
	if( divisor <= 0.0F ) return ;
	correction = ( segment->radius - startPlane ) / divisor ;
	if( maximum < correction ) correction = maximum ;
	push->vx = segmentDelta->vx * -correction ;
	push->vy = segmentDelta->vy * -correction ;
	push->vz = segmentDelta->vz * -correction ;
}

MGS00_COLLISION_HIT *MGS00_CollisionSelectSegmentHit(
	FVECTOR *push )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_SEGMENT_QUERY *segment ;
	MGS00_COLLISION_HIT **cache ;
	MGS00_COLLISION_HIT *hits ;
	MGS00_COLLISION_HIT *candidates[ MGS00_COLLISION_HIT_COUNT ] ;
	short indices[ MGS00_COLLISION_HIT_COUNT ] ;
	FVECTOR *segmentDelta ;
	FVECTOR *candidatePush ;
	FVECTOR *negate ;
	float bestLength, candidateLength ;
	int *selectedIndex ;
	int count, candidateCount, best, i ;

	state = &MGS00_CollisionWorkspace.state ;
	segment = state->segmentQuery ;
	selectedIndex = &MGS00_CollisionWorkspace.selectedIndex ;
	count = state->count ;
	if( count > MGS00_COLLISION_HIT_COUNT ) count = MGS00_COLLISION_HIT_COUNT ;
	if( count <= 0 ){
		collision_zero( push ) ;
		*selectedIndex = -1 ;
		return NULL ;
	}
	cache = MGS00_CollisionWorkspace.cache ;
	hits = MGS00_CollisionWorkspace.hits ;
	MGS00_CollisionSortHits( cache, hits, count, count ) ;
	segmentDelta = &MGS00_CollisionWorkspace.segmentDelta ;
	negate = &MGS00_CollisionWorkspace.negate ;
	candidatePush = &MGS00_CollisionWorkspace.candidatePush ;
	collision_zero( negate ) ;
	segmentDelta->vx = segment->start.vx - segment->end.vx ;
	segmentDelta->vy = segment->start.vy - segment->end.vy ;
	segmentDelta->vz = segment->start.vz - segment->end.vz ;
	collision_normalize( segmentDelta ) ;
	memset( candidates, 0, sizeof( candidates ) ) ;
	memset( indices, 0, sizeof( indices ) ) ;
	candidateCount = 0 ;
	for( i = 0 ; i < count ; i++ ){
		if( !( 0.0F <= collision_dot( segmentDelta,
			&cache[ i ]->normal ) ) ){
			candidates[ candidateCount ] = cache[ i ] ;
			indices[ candidateCount ] = ( short )i ;
			candidateCount++ ;
		}
	}
	if( candidateCount <= 0 ){
		*selectedIndex = -1 ;
		collision_zero( push ) ;
		return NULL ;
	}

	best = 0 ;
	*selectedIndex = indices[ 0 ] ;
	collision_build_segment_push( segment->radius, candidatePush,
		candidates[ 0 ] ) ;
	*push = *candidatePush ;
	bestLength = collision_length_sq( candidatePush ) ;
	for( i = 1 ; i < candidateCount ; i++ ){
		collision_build_segment_push( segment->radius, candidatePush,
			candidates[ i ] ) ;
		candidateLength = collision_length_sq( candidatePush ) ;
		if( bestLength < candidateLength ){
			best = i ;
			bestLength = candidateLength ;
			*push = *candidatePush ;
		}
	}
	*selectedIndex = indices[ best ] ;
	return candidates[ best ] ;
}

MGS00_COLLISION_HIT *MGS00_CollisionSelectNearestHit(
	FVECTOR *push )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_HIT **cache ;
	MGS00_COLLISION_HIT *hits ;
	int *selectedIndex ;
	int count ;

	state = &MGS00_CollisionWorkspace.state ;
	selectedIndex = &MGS00_CollisionWorkspace.selectedIndex ;
	count = state->count ;
	if( count > MGS00_COLLISION_HIT_COUNT ) count = MGS00_COLLISION_HIT_COUNT ;
	if( count <= 0 ){
		collision_zero( push ) ;
		*selectedIndex = -1 ;
		return NULL ;
	}
	cache = MGS00_CollisionWorkspace.cache ;
	hits = MGS00_CollisionWorkspace.hits ;
	MGS00_CollisionSortHits( cache, hits, count, count ) ;
	*selectedIndex = 0 ;
	collision_zero( push ) ;
	return cache[ 0 ] ;
}

MGS00_COLLISION_HIT *MGS00_CollisionFinalize( FVECTOR *fallback,
	MGS00_COLLISION_HIT *copyOut )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_HIT *hit ;

	state = &MGS00_CollisionWorkspace.state ;
	if( state->count <= 0 ) return NULL ;
	if( state->segmentQuery != NULL ){
		hit = MGS00_CollisionSelectSegmentHit( fallback ) ;
	}else if( state->query != NULL ){
		hit = MGS00_CollisionSelectNearestHit( fallback ) ;
	}else{
		collision_zero( fallback ) ;
		return NULL ;
	}
	if( hit != NULL && copyOut != NULL ) *copyOut = *hit ;
	return hit ;
}

MGS00_COLLISION_HIT *MGS00_CollisionFinalizeCurrent( FVECTOR *fallback,
	MGS00_COLLISION_HIT *copyOut )
{
	return MGS00_CollisionFinalize( fallback, copyOut ) ;
}

static int collision_project_direct( COL_POLY const *poly,
	FVECTOR const *point )
{
	FVECTOR const *vertices ;
	float pointA, pointB, edgeA, edgeB, vertexA, vertexB, cross ;
	int count, i, next ;

	vertices = &poly->vertices[ 0 ] ;
	switch( poly->flags & COL_POLY_TYPE_MASK ){
	case 0x00040000:
		pointA = point->vy ;
		pointB = point->vz ;
		break ;
	case 0x00080000:
		pointA = point->vz ;
		pointB = point->vx ;
		break ;
	case 0x000c0000:
		pointA = point->vx ;
		pointB = point->vy ;
		break ;
	default:
		DBG_Printf( "Invalid Hazard Data(PROJ 0x%08x)\n",
			poly->flags & COL_POLY_TYPE_MASK ) ;
		DBG_Printf( "FLAG = %08x\n", poly->mask ) ;
		DBG_Printf( "pPlane = %p\n", ( void const * )poly ) ;
		return 0 ;
	}
	count = collision_poly_vertex_count( poly ) ;
	for( i = 0 ; i < count ; i++ ){
		next = ( i + 1 ) % count ;
		switch( poly->flags & COL_POLY_TYPE_MASK ){
		case 0x00040000:
			vertexA = vertices[ i ].vy ;
			vertexB = vertices[ i ].vz ;
			edgeA = vertexA - vertices[ next ].vy ;
			edgeB = vertexB - vertices[ next ].vz ;
			break ;
		case 0x00080000:
			vertexA = vertices[ i ].vz ;
			vertexB = vertices[ i ].vx ;
			edgeA = vertexA - vertices[ next ].vz ;
			edgeB = vertexB - vertices[ next ].vx ;
			break ;
		default:
			vertexA = vertices[ i ].vx ;
			vertexB = vertices[ i ].vy ;
			edgeA = vertexA - vertices[ next ].vx ;
			edgeB = vertexB - vertices[ next ].vy ;
			break ;
		}
		cross = edgeB * ( vertexA - pointA ) -
			edgeA * ( vertexB - pointB ) ;
		if( cross > 0.0F ) return -i ;
	}
	return 1 ;
}

void MGS00_CollisionBegin( void )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_HIT **cache ;
	MGS00_COLLISION_HIT *hits ;

	state = &MGS00_CollisionWorkspace.state ;
	cache = MGS00_CollisionWorkspace.cache ;
	hits = MGS00_CollisionWorkspace.hits ;
	MGS00_CollisionSortHits( cache, hits, state->count, state->count ) ;
}
