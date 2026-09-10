#include <math.h>

#include "mgs_type.h"
#include "libhzx.h"

#define HZD_LENSQ_EPSILON	1e-12f

static void	transform_point( FVECTOR *out, FVECTOR *in, FMATRIX *matrix ) ;
static void	transform_normal( FVECTOR *out, FVECTOR *in, FMATRIX *matrix ) ;
static void	transform_vec4( FVECTOR *out, FVECTOR *in, FMATRIX *matrix ) ;
static void	normalize_edge( FVECTOR *v ) ;
static void	swap_points( FVECTOR *a, FVECTOR *b ) ;

static __attribute__(( noinline, noclone, noipa )) float hzd_geom_rsqrt( float value )
{
	return 1.0f / sqrtf( value ) ;
}

static void transform_point( FVECTOR *out, FVECTOR *in, FMATRIX *matrix )
{
	float	x, y, z;

	x = in->vx;
	y = in->vy;
	z = in->vz;

	out->vx = x * matrix->m[0][0] + y * matrix->m[1][0] + z * matrix->m[2][0] + matrix->m[3][0];
	out->vy = x * matrix->m[0][1] + y * matrix->m[1][1] + z * matrix->m[2][1] + matrix->m[3][1];
	out->vz = x * matrix->m[0][2] + y * matrix->m[1][2] + z * matrix->m[2][2] + matrix->m[3][2];
	out->vw = matrix->m[3][3];
}

static void transform_normal( FVECTOR *out, FVECTOR *in, FMATRIX *matrix )
{
	float	x, y, z;

	x = in->vx;
	y = in->vy;
	z = in->vz;

	out->vx = x * matrix->m[0][0] + y * matrix->m[1][0] + z * matrix->m[2][0];
	out->vy = x * matrix->m[0][1] + y * matrix->m[1][1] + z * matrix->m[2][1];
	out->vz = x * matrix->m[0][2] + y * matrix->m[1][2] + z * matrix->m[2][2];
	out->vw = matrix->m[0][3];
}

static void transform_vec4( FVECTOR *out, FVECTOR *in, FMATRIX *matrix )
{
	float	x, y, z, w;

	x = in->vx;
	y = in->vy;
	z = in->vz;
	w = in->vw;

	out->vx = x * matrix->m[0][0] + y * matrix->m[1][0] + z * matrix->m[2][0] + w * matrix->m[3][0];
	out->vy = x * matrix->m[0][1] + y * matrix->m[1][1] + z * matrix->m[2][1] + w * matrix->m[3][1];
	out->vz = x * matrix->m[0][2] + y * matrix->m[1][2] + z * matrix->m[2][2] + w * matrix->m[3][2];
	out->vw = x * matrix->m[0][3] + y * matrix->m[1][3] + z * matrix->m[2][3] + w * matrix->m[3][3];
}

static void normalize_edge( FVECTOR *v )
{
	float	lensq;
	float	rlen;

	lensq = v->vx * v->vx + v->vy * v->vy + v->vz * v->vz;
	if( HZD_LENSQ_EPSILON < lensq ){
		rlen = hzd_geom_rsqrt( lensq );
		v->vx *= rlen;
		v->vy *= rlen;
		v->vz *= rlen;
	}
}

static void swap_points( FVECTOR *a, FVECTOR *b )
{
	FVECTOR	tmp;

	tmp = *a;
	*a = *b;
	*b = tmp;
}

void HZD_ComputePlaneCentroid( COL_POLY *pPlane, FVECTOR *centroid )
{
	float	scale;

	centroid->vx = pPlane->vertices[ 0 ].vx + pPlane->vertices[ 1 ].vx + pPlane->vertices[ 2 ].vx;
	centroid->vy = pPlane->vertices[ 0 ].vy + pPlane->vertices[ 1 ].vy + pPlane->vertices[ 2 ].vy;
	centroid->vz = pPlane->vertices[ 0 ].vz + pPlane->vertices[ 1 ].vz + pPlane->vertices[ 2 ].vz;
	centroid->vw = pPlane->vertices[ 0 ].vw;

	if( pPlane->flags & HZD_PLANE_TRIANGLE ){
		scale = 0x1.555556p-2f;
	} else {
		centroid->vx += pPlane->vertices[ 3 ].vx;
		centroid->vy += pPlane->vertices[ 3 ].vy;
		centroid->vz += pPlane->vertices[ 3 ].vz;
		scale = 1.0f / 4.0f;
	}

	centroid->vx *= scale;
	centroid->vy *= scale;
	centroid->vz *= scale;
}

void HZD_TranslatePlanePoints( COL_POLY *pPlane, FVECTOR *offset )
{
	pPlane->vertices[ 0 ].vx += offset->vx;
	pPlane->vertices[ 0 ].vy += offset->vy;
	pPlane->vertices[ 0 ].vz += offset->vz;
	pPlane->vertices[ 1 ].vx += offset->vx;
	pPlane->vertices[ 1 ].vy += offset->vy;
	pPlane->vertices[ 1 ].vz += offset->vz;
	pPlane->vertices[ 2 ].vx += offset->vx;
	pPlane->vertices[ 2 ].vy += offset->vy;
	pPlane->vertices[ 2 ].vz += offset->vz;

	if( !( pPlane->flags & HZD_PLANE_TRIANGLE ) ){
		pPlane->vertices[ 3 ].vx += offset->vx;
		pPlane->vertices[ 3 ].vy += offset->vy;
		pPlane->vertices[ 3 ].vz += offset->vz;
	}
}

void HZD_OffsetPlanePointsFrom( COL_POLY *pDstPlane, FVECTOR *offset, COL_POLY *pSrcPlane )
{
	pDstPlane->vertices[ 0 ].vx = offset->vx + pSrcPlane->vertices[ 0 ].vx;
	pDstPlane->vertices[ 0 ].vy = offset->vy + pSrcPlane->vertices[ 0 ].vy;
	pDstPlane->vertices[ 0 ].vz = offset->vz + pSrcPlane->vertices[ 0 ].vz;
	pDstPlane->vertices[ 1 ].vx = offset->vx + pSrcPlane->vertices[ 1 ].vx;
	pDstPlane->vertices[ 1 ].vy = offset->vy + pSrcPlane->vertices[ 1 ].vy;
	pDstPlane->vertices[ 1 ].vz = offset->vz + pSrcPlane->vertices[ 1 ].vz;
	pDstPlane->vertices[ 2 ].vx = offset->vx + pSrcPlane->vertices[ 2 ].vx;
	pDstPlane->vertices[ 2 ].vy = offset->vy + pSrcPlane->vertices[ 2 ].vy;
	pDstPlane->vertices[ 2 ].vz = offset->vz + pSrcPlane->vertices[ 2 ].vz;

	if( !( pDstPlane->flags & HZD_PLANE_TRIANGLE ) ){
		pDstPlane->vertices[ 3 ].vx = offset->vx + pSrcPlane->vertices[ 3 ].vx;
		pDstPlane->vertices[ 3 ].vy = offset->vy + pSrcPlane->vertices[ 3 ].vy;
		pDstPlane->vertices[ 3 ].vz = offset->vz + pSrcPlane->vertices[ 3 ].vz;
	}
}

void HZD_TransformPlanePoints( COL_POLY *pPlane, FMATRIX *matrix )
{
	transform_point( &pPlane->vertices[ 0 ], &pPlane->vertices[ 0 ], matrix );
	transform_point( &pPlane->vertices[ 1 ], &pPlane->vertices[ 1 ], matrix );
	transform_point( &pPlane->vertices[ 2 ], &pPlane->vertices[ 2 ], matrix );

	if( !( pPlane->flags & HZD_PLANE_TRIANGLE ) ){
		transform_point( &pPlane->vertices[ 3 ], &pPlane->vertices[ 3 ], matrix );
	}

	transform_normal( &pPlane->normal, &pPlane->normal, matrix );

	HZD_ComputePlaneNormalAndAxis( pPlane );
}

void HZD_TransformPlanePointsFrom( COL_POLY *pDstPlane, FMATRIX *matrix, COL_POLY *pSrcPlane )
{
	transform_point( &pDstPlane->vertices[ 0 ], &pSrcPlane->vertices[ 0 ], matrix );
	transform_point( &pDstPlane->vertices[ 1 ], &pSrcPlane->vertices[ 1 ], matrix );
	transform_point( &pDstPlane->vertices[ 2 ], &pSrcPlane->vertices[ 2 ], matrix );

	if( !( pDstPlane->flags & HZD_PLANE_TRIANGLE ) ){
		transform_point( &pDstPlane->vertices[ 3 ], &pSrcPlane->vertices[ 3 ], matrix );
	}

	transform_normal( &pDstPlane->normal, &pSrcPlane->normal, matrix );

	HZD_ComputePlaneNormalAndAxis( pDstPlane );
}

void HZD_TransformPlanePointsAboutPivot( COL_POLY *pPlane, FMATRIX *matrix, FVECTOR *pivot )
{
	FVECTOR	centroid;
	FVECTOR	local;

	if( pivot == NULL ){
		HZD_ComputePlaneCentroid( pPlane, &centroid );
		pivot = &centroid;
	}

	local.vx = pPlane->vertices[ 0 ].vx - pivot->vx;
	local.vy = pPlane->vertices[ 0 ].vy - pivot->vy;
	local.vz = pPlane->vertices[ 0 ].vz - pivot->vz;
	transform_point( &pPlane->vertices[ 0 ], &local, matrix );
	pPlane->vertices[ 0 ].vx += pivot->vx;
	pPlane->vertices[ 0 ].vy += pivot->vy;
	pPlane->vertices[ 0 ].vz += pivot->vz;

	local.vx = pPlane->vertices[ 1 ].vx - pivot->vx;
	local.vy = pPlane->vertices[ 1 ].vy - pivot->vy;
	local.vz = pPlane->vertices[ 1 ].vz - pivot->vz;
	transform_point( &pPlane->vertices[ 1 ], &local, matrix );
	pPlane->vertices[ 1 ].vx += pivot->vx;
	pPlane->vertices[ 1 ].vy += pivot->vy;
	pPlane->vertices[ 1 ].vz += pivot->vz;

	local.vx = pPlane->vertices[ 2 ].vx - pivot->vx;
	local.vy = pPlane->vertices[ 2 ].vy - pivot->vy;
	local.vz = pPlane->vertices[ 2 ].vz - pivot->vz;
	transform_point( &pPlane->vertices[ 2 ], &local, matrix );
	pPlane->vertices[ 2 ].vx += pivot->vx;
	pPlane->vertices[ 2 ].vy += pivot->vy;
	pPlane->vertices[ 2 ].vz += pivot->vz;

	if( !( pPlane->flags & HZD_PLANE_TRIANGLE ) ){
		local.vx = pPlane->vertices[ 3 ].vx - pivot->vx;
		local.vy = pPlane->vertices[ 3 ].vy - pivot->vy;
		local.vz = pPlane->vertices[ 3 ].vz - pivot->vz;
		transform_point( &pPlane->vertices[ 3 ], &local, matrix );
		pPlane->vertices[ 3 ].vx += pivot->vx;
		pPlane->vertices[ 3 ].vy += pivot->vy;
		pPlane->vertices[ 3 ].vz += pivot->vz;
	}

	transform_vec4( &pPlane->normal, &pPlane->normal, matrix );

	HZD_ComputePlaneNormalAndAxis( pPlane );
}

u_int HZD_ComputePlaneAxisMask( FVECTOR *points, u_int count )
{
	u_int	i;
	u_int	minXIdx, maxXIdx, minYIdx, maxYIdx, minZIdx, maxZIdx;
	float	minX, maxX, minY, maxY, minZ, maxZ;

	minXIdx = maxXIdx = minYIdx = maxYIdx = minZIdx = maxZIdx = 0;
	minX = maxX = points[0].vx;
	minY = maxY = points[0].vy;
	minZ = maxZ = points[0].vz;

	for( i = 1; i < count; i++ ){
		if( points[i].vx < minX ){ minX = points[i].vx; minXIdx = i; }
		if( points[i].vy < minY ){ minY = points[i].vy; minYIdx = i; }
		if( points[i].vz < minZ ){ minZ = points[i].vz; minZIdx = i; }
		if( maxX < points[i].vx ){ maxX = points[i].vx; maxXIdx = i; }
		if( maxY < points[i].vy ){ maxY = points[i].vy; maxYIdx = i; }
		if( maxZ < points[i].vz ){ maxZ = points[i].vz; maxZIdx = i; }
	}

	return ( minXIdx << 20 ) | ( maxXIdx << 22 ) | ( minYIdx << 24 ) | ( maxYIdx << 26 ) |
	       ( minZIdx << 28 ) | ( maxZIdx << 30 );
}

void HZD_ComputePlaneNormalAndAxis( COL_POLY *pPlane )
{
	FVECTOR	edge1, edge2, cross;
	float	absX, absY, absZ, maxAbs, dominant;
	u_int	axisFlag, mode, axisMask;

	edge1.vx = pPlane->vertices[ 1 ].vx - pPlane->vertices[ 0 ].vx;
	edge1.vy = pPlane->vertices[ 1 ].vy - pPlane->vertices[ 0 ].vy;
	edge1.vz = pPlane->vertices[ 1 ].vz - pPlane->vertices[ 0 ].vz;
	normalize_edge( &edge1 );

	edge2.vx = pPlane->vertices[ 2 ].vx - pPlane->vertices[ 1 ].vx;
	edge2.vy = pPlane->vertices[ 2 ].vy - pPlane->vertices[ 1 ].vy;
	edge2.vz = pPlane->vertices[ 2 ].vz - pPlane->vertices[ 1 ].vz;
	normalize_edge( &edge2 );

	cross.vx = edge1.vy * edge2.vz - edge1.vz * edge2.vy;
	cross.vy = edge1.vz * edge2.vx - edge1.vx * edge2.vz;
	cross.vz = edge1.vx * edge2.vy - edge1.vy * edge2.vx;
	normalize_edge( &cross );

	pPlane->normal.vw = 0.0f;

	absX = fabsf( cross.vx );
	absY = fabsf( cross.vy );
	absZ = fabsf( cross.vz );

	axisFlag = HZD_PLANE_AXIS_X;
	dominant = cross.vx;
	maxAbs = absX;
	if( maxAbs < absY ){
		axisFlag = HZD_PLANE_AXIS_Y;
		dominant = cross.vy;
		maxAbs = absY;
	}
	if( maxAbs < absZ ){
		axisFlag = HZD_PLANE_AXIS_Z;
		dominant = cross.vz;
	}

	pPlane->flags = ( pPlane->flags & ~HZD_PLANE_AXIS_MASK ) | axisFlag;

	if( dominant < pPlane->normal.vw ){
		if( pPlane->flags & HZD_PLANE_TRIANGLE ){
			swap_points( &pPlane->vertices[ 1 ], &pPlane->vertices[ 2 ] );
		} else {
			swap_points( &pPlane->vertices[ 1 ], &pPlane->vertices[ 3 ] );
		}
	}

	pPlane->flags &= ~HZD_PLANE_VERTMASK;
	mode = ( pPlane->flags & HZD_PLANE_TRIANGLE ) ? COL_PLANE_TRIANGLE : COL_PLANE_QUAD;

	axisMask = HZD_ComputePlaneAxisMask( &pPlane->vertices[ 0 ], mode );
	pPlane->flags |= axisMask;
}

void HZD_BuildPlaneFromPoints( COL_POLY *pPlane, FVECTOR *p0, FVECTOR *p1, FVECTOR *p2, FVECTOR *p3 )
{
	FVECTOR	edge1, edge2, cross;
	float	absX, absY, absZ, maxAbs, dominant;
	u_int	axisFlag, shapeBits, mode, axisMask;

	edge1.vx = p1->vx - p0->vx;
	edge1.vy = p1->vy - p0->vy;
	edge1.vz = p1->vz - p0->vz;
	normalize_edge( &edge1 );

	edge2.vx = p2->vx - p1->vx;
	edge2.vy = p2->vy - p1->vy;
	edge2.vz = p2->vz - p1->vz;
	normalize_edge( &edge2 );

	cross.vx = edge1.vy * edge2.vz - edge1.vz * edge2.vy;
	cross.vy = edge1.vz * edge2.vx - edge1.vx * edge2.vz;
	cross.vz = edge1.vx * edge2.vy - edge1.vy * edge2.vx;
	normalize_edge( &cross );

	pPlane->normal.vx = cross.vx;
	pPlane->normal.vy = cross.vy;
	pPlane->normal.vz = cross.vz;
	pPlane->normal.vw = 0.0f;

	absX = fabsf( cross.vx );
	absY = fabsf( cross.vy );
	absZ = fabsf( cross.vz );

	axisFlag = HZD_PLANE_AXIS_X;
	dominant = cross.vx;
	maxAbs = absX;
	if( maxAbs < absY ){
		axisFlag = HZD_PLANE_AXIS_Y;
		dominant = cross.vy;
		maxAbs = absY;
	}
	if( maxAbs < absZ ){
		axisFlag = HZD_PLANE_AXIS_Z;
		dominant = cross.vz;
	}

	if( p3 == NULL ){
		if( 0.0f <= dominant ){
			pPlane->vertices[ 0 ] = *p0;
			pPlane->vertices[ 1 ] = *p1;
			pPlane->vertices[ 2 ] = *p2;
		} else {
			pPlane->vertices[ 0 ] = *p0;
			pPlane->vertices[ 1 ] = *p2;
			pPlane->vertices[ 2 ] = *p1;
		}
		shapeBits = axisFlag | HZD_PLANE_TRIANGLE;
		mode = COL_PLANE_TRIANGLE;
	} else {
		if( 0.0f <= dominant ){
			pPlane->vertices[ 0 ] = *p0;
			pPlane->vertices[ 1 ] = *p1;
			pPlane->vertices[ 2 ] = *p2;
			pPlane->vertices[ 3 ] = *p3;
		} else {
			pPlane->vertices[ 0 ] = *p0;
			pPlane->vertices[ 1 ] = *p3;
			pPlane->vertices[ 2 ] = *p2;
			pPlane->vertices[ 3 ] = *p1;
		}
		shapeBits = axisFlag;
		mode = COL_PLANE_QUAD;
	}

	axisMask = HZD_ComputePlaneAxisMask( &pPlane->vertices[ 0 ], mode );
	pPlane->flags = ( pPlane->flags & ~HZD_PLANE_SHAPE_MASK ) | shapeBits | axisMask;
}
