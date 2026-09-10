#include "mgs_type.h"
#include "libhzx.h"

#include <math.h>
#include "libmt.h"
#include "libgv.h"

#define COL_ZONE_OCTANTS			8
#define COL_ZONE_LENSQ_EPSILON		1e-12f
#define COL_ZONE_COMPONENT_EPSILON	1e-6f
#define COL_ZONE_RADIUS_STEP			500.0f

static int const ZoneIds[ 3 ][ 2 ] = {
	{ 0, 7 }, { 8, 15 }, { 16, 23 }
} ;

static int const CornerZoneIds[ 2 ][ 3 ][ 2 ] = {
	{ { 6, 5 }, { 14, 13 }, { 22, 21 } },
	{ { 1, 2 }, { 9, 10 }, { 17, 18 } }
} ;

static int const InnerZoneIds[ 3 ][ 2 ] = {
	{ 3, 4 }, { 11, 12 }, { 19, 20 }
} ;

static __attribute__(( noinline, noclone, noipa )) float col_zone_rsqrt( float numerator, float value )
{
	return numerator / sqrtf( value ) ;
}

static __attribute__(( noinline, noclone, noipa )) float col_zone_sqrt( float value )
{
	value = sqrtf( value ) ;
	return value ;
}

static inline __attribute__(( always_inline )) float col_zone_lensq( FVECTOR const *value )
{
	return value->vx * value->vx + value->vy * value->vy + value->vz * value->vz ;
}

static inline __attribute__(( always_inline )) void col_zone_vu_sub( FVECTOR *out,
	FVECTOR const *lhs, FVECTOR const *rhs )
{
	FVECTOR	value ;

	value.vx = lhs->vx - rhs->vx ;
	value.vy = lhs->vy - rhs->vy ;
	value.vz = lhs->vz - rhs->vz ;
	value.vw = lhs->vw - rhs->vw ;
	*out = value ;
}

static inline __attribute__(( always_inline )) void col_zone_vu_scale( FVECTOR *out,
	FVECTOR const *in, float scale )
{
	FVECTOR	value ;

	value.vx = in->vx * scale ;
	value.vy = in->vy * scale ;
	value.vz = in->vz * scale ;
	value.vw = in->vw * scale ;
	*out = value ;
}

static inline __attribute__(( always_inline )) void col_zone_vu_add_xyz( FVECTOR *out,
	FVECTOR const *lhs, FVECTOR const *rhs )
{
	out->vx = lhs->vx + rhs->vx ;
	out->vy = lhs->vy + rhs->vy ;
	out->vz = lhs->vz + rhs->vz ;
}

int COL_LookupZoneId( COL_ZONE_OBJ const *obj, u_long row, u_long col )
{
	( void )obj ;
	if( col > 2 ){
		col = 0 ;
	}
	if( row > 1 ){
		row = 0 ;
	}

	return ZoneIds[ col ][ row ] ;
}

int COL_LookupCornerZoneId( COL_ZONE_OBJ const *obj, u_long row, u_long side, u_long col )
{
	( void )obj ;
	if( side > 1 ){
		side = 0 ;
	}
	if( col > 2 ){
		col = 0 ;
	}
	if( row > 1 ){
		row = 0 ;
	}

	return CornerZoneIds[ side ][ col ][ row ] ;
}

int COL_LookupInnerZoneId( COL_ZONE_OBJ const *obj, u_long row, u_long col )
{
	( void )obj ;
	if( col > 2 ){
		col = 0 ;
	}
	if( row > 1 ){
		row = 0 ;
	}

	return InnerZoneIds[ col ][ row ] ;
}

int COL_ClassifyZone( float maxDist, COL_ZONE_OBJ const *obj, FVECTOR const *point,
	COL_ZONE_RESULT *result, u_long side )
{
	COL_ZONE_SIDE const	*sideBlock ;
	FVECTOR			diff ;
	FVECTOR			cross ;
	float			dist ;
	float			distSq ;
	float			invDist ;
	float			dot ;
	int				row ;
	int				octant ;
	int				zoneId ;

	if( fabsf( point->vy - obj->root.row[ 3 ].vy ) > maxDist ){
		return -1 ;
	}
	if( side > 1 ){
		side = 0 ;
	}

	diff.vx = obj->root.row[ 3 ].vx - point->vx ;
	diff.vy = 0.0f ;
	diff.vz = obj->root.row[ 3 ].vz - point->vz ;

	dist = col_zone_sqrt( diff.vx * diff.vx + diff.vz * diff.vz ) ;

	if( dist == 0.0f ){
		zoneId = COL_LookupZoneId( obj, 0, 0 ) ;
		result->octant = zoneId ;
		result->row = 0 ;
		result->classification = 1 ;
		return 0 ;
	}
	if( dist > obj->radius[ 2 ] ){
		return -1 ;
	}

	for( row = 0 ; row < 3 ; row++ ){
		if( dist < obj->radius[ row ] ){
			break ;
		}
	}
	if( row == 3 ){
		row = 0 ;
	}

	distSq = diff.vx * diff.vx + diff.vz * diff.vz ;
	if( distSq > 1e-12f ){
		invDist = col_zone_rsqrt( 1.0f, distSq ) ;
		diff.vx *= invDist ;
		diff.vz *= invDist ;
	}

	sideBlock = &obj->side[ side ] ;
	dot = sideBlock->directions[ 0 ].vx * diff.vx + sideBlock->directions[ 0 ].vy * diff.vy + sideBlock->directions[ 0 ].vz * diff.vz ;

	cross.vy = sideBlock->directions[ 0 ].vz * diff.vx - sideBlock->directions[ 0 ].vx * diff.vz ;

	if( dot < -0x1.6a09eep-1f ){
		octant = 0 ;
	}else if( dot < 0.0f ){
		octant = 1 ;
	}else if( dot < 0x1.6a09eep-1f ){
		octant = 2 ;
	}else{
		octant = 3 ;
	}
	if( cross.vy >= 0.0f ){
		octant = 7 - octant ;
	}

	result->octant = octant ;
	result->row = row ;
	zoneId = COL_ValidateZoneId( obj, octant + row * 8 ) ;
	result->classification = zoneId ;

	return zoneId ;
}

int COL_ValidateZoneId( COL_ZONE_OBJ const *obj, int zoneId )
{
	int	index ;
	int	i ;

	( void )obj ;
	index = zoneId % 8 ;

	for( i = 0 ; i < 2 ; i++ ){
		if( ZoneIds[ 0 ][ i ] == index ){
			return 1 ;
		}
	}

	for( i = 0 ; i < 2 ; i++ ){
		if( CornerZoneIds[ 0 ][ 0 ][ i ] == index ){
			return 4 ;
		}
		if( CornerZoneIds[ 1 ][ 0 ][ i ] == index ){
			return 2 ;
		}
	}

	for( i = 0 ; i < 2 ; i++ ){
		if( InnerZoneIds[ 0 ][ i ] == index ){
			return 8 ;
		}
	}

	DBG_Printf( "error zone %d", index ) ;
	return -1 ;
}

int COL_ZoneResolveDirection( COL_ZONE_OBJ const *obj, FMATRIX const *matrix, FVECTOR *out,
	COL_ZONE_RESULT *zone, u_long side, int targetZone, float nearDistSq, float directScale,
	float resultScale, float maxDist )
{
	COL_ZONE_SIDE const	*sideBlock ;
	FMATRIX			basis ;
	FVECTOR			axis ;
	FVECTOR			cross ;
	FVECTOR			orthogonal ;
	FVECTOR			point ;
	FVECTOR			delta ;
	FVECTOR			tangent ;
	FVECTOR const	*currentNode ;
	FVECTOR const	*nextNode ;
	FVECTOR const	*targetNode ;
	float			lenSq ;
	float			invLen ;
	float			pointRadius ;
	float			targetRadius ;
	int				targetRow ;
	int				targetOctant ;
	int				currentOctant ;
	int				step ;
	int				neighbor ;
	int				result ;

	if( side > 1 ){
		side = 0 ;
	}
	sideBlock = &obj->side[ side ] ;

	out->vx = 0.0f ;
	out->vy = 0.0f ;
	out->vz = 0.0f ;
	out->vw = 1.0f ;

	basis = *matrix ;
	basis.m[ 3 ][ 1 ] = obj->root.row[ 3 ].vy ;

	axis.vx = matrix->m[ 2 ][ 0 ] ;
	axis.vy = 0.0f ;
	axis.vz = matrix->m[ 2 ][ 2 ] ;
	axis.vw = 0.0f ;

	cross.vx = matrix->m[ 1 ][ 1 ] * axis.vz - matrix->m[ 1 ][ 2 ] * axis.vy ;
	cross.vy = matrix->m[ 1 ][ 2 ] * axis.vx - matrix->m[ 1 ][ 0 ] * axis.vz ;
	cross.vz = matrix->m[ 1 ][ 0 ] * axis.vy - matrix->m[ 1 ][ 1 ] * axis.vx ;
	cross.vw = 0.0f ;

	orthogonal.vx = axis.vy * cross.vz - axis.vz * cross.vy ;
	orthogonal.vy = axis.vz * cross.vx - axis.vx * cross.vz ;
	orthogonal.vz = axis.vx * cross.vy - axis.vy * cross.vx ;
	orthogonal.vw = 0.0f ;

	if( cross.vx != 0.0f || cross.vy != 0.0f || cross.vz != 0.0f ){
		lenSq = cross.vx * cross.vx + cross.vy * cross.vy + cross.vz * cross.vz ;
		invLen = col_zone_rsqrt( 1.0f, lenSq ) ;
		cross.vx *= invLen ;
		cross.vy *= invLen ;
		cross.vz *= invLen ;

		lenSq = orthogonal.vx * orthogonal.vx + orthogonal.vy * orthogonal.vy + orthogonal.vz * orthogonal.vz ;
		invLen = col_zone_rsqrt( 1.0f, lenSq ) ;
		orthogonal.vx *= invLen ;
		orthogonal.vy *= invLen ;
		orthogonal.vz *= invLen ;

		basis.m[ 0 ][ 0 ] = cross.vx ;
		basis.m[ 0 ][ 1 ] = cross.vy ;
		basis.m[ 0 ][ 2 ] = cross.vz ;
		basis.m[ 0 ][ 3 ] = 0.0f ;
		basis.m[ 1 ][ 0 ] = orthogonal.vx ;
		basis.m[ 1 ][ 1 ] = orthogonal.vy ;
		basis.m[ 1 ][ 2 ] = orthogonal.vz ;
		basis.m[ 1 ][ 3 ] = 0.0f ;
		basis.m[ 2 ][ 0 ] = axis.vx ;
		basis.m[ 2 ][ 1 ] = axis.vy ;
		basis.m[ 2 ][ 2 ] = axis.vz ;
		basis.m[ 2 ][ 3 ] = axis.vw ;
	}

	point.vx = basis.m[ 3 ][ 0 ] ;
	point.vy = basis.m[ 3 ][ 1 ] ;
	point.vz = basis.m[ 3 ][ 2 ] ;
	point.vw = 1.0f ;

	targetRow = targetZone / COL_ZONE_OCTANTS ;
	targetOctant = targetZone % COL_ZONE_OCTANTS ;
	result = COL_ClassifyZone( maxDist, obj, &point, zone, side ) ;
	if( result < 0 ){
		return 2 ;
	}

	targetNode = &sideBlock->points[ targetRow ][ targetOctant ] ;
	if( zone->octant == targetOctant && zone->row == targetRow ){
		delta.vx = targetNode->vx - point.vx ;
		delta.vy = targetNode->vy - point.vy ;
		delta.vz = targetNode->vz - point.vz ;
		delta.vw = 0.0f ;
		lenSq = col_zone_lensq( &delta ) ;
		pointRadius = col_zone_sqrt( lenSq ) ;
		if( pointRadius > 0.0f ){
			lenSq = col_zone_lensq( &delta ) ;
			invLen = col_zone_rsqrt( directScale, lenSq ) ;
			col_zone_vu_scale( out, &delta, invLen ) ;
		}
		out->vy = 0.0f ;
		out->vw = 1.0f ;

		return pointRadius < nearDistSq ;
	}

	col_zone_vu_sub( &delta, &point, &obj->root.row[ 3 ] ) ;
	lenSq = col_zone_lensq( &delta ) ;
	pointRadius = col_zone_sqrt( lenSq ) ;

	tangent.vx = targetNode->vx - obj->root.row[ 3 ].vx ;
	tangent.vy = targetNode->vy - obj->root.row[ 3 ].vy ;
	tangent.vz = targetNode->vz - obj->root.row[ 3 ].vz ;
	targetRadius = col_zone_sqrt( col_zone_lensq( &tangent ) ) ;

	if( fabsf( targetRadius - pointRadius ) > COL_ZONE_RADIUS_STEP ){
		if( !( fabsf( delta.vx ) < COL_ZONE_COMPONENT_EPSILON &&
		       fabsf( delta.vy ) < COL_ZONE_COMPONENT_EPSILON &&
		       fabsf( delta.vz ) < COL_ZONE_COMPONENT_EPSILON ) ){
			lenSq = col_zone_lensq( &delta ) ;
			if( lenSq > COL_ZONE_LENSQ_EPSILON ){
				invLen = col_zone_rsqrt( 1.0f, lenSq ) ;
				col_zone_vu_scale( out, &delta, invLen ) ;
			}
		}
		if( targetRadius < pointRadius ){
			col_zone_vu_scale( out, out, -1.0f ) ;
		}
	}

	currentOctant = zone->octant ;
	if( currentOctant != targetOctant ){
		step = ( targetOctant - currentOctant + COL_ZONE_OCTANTS ) % COL_ZONE_OCTANTS ;
		if( step < COL_ZONE_OCTANTS - step ){
			neighbor = ( currentOctant + 1 ) % COL_ZONE_OCTANTS ;
		}else{
			neighbor = ( currentOctant + COL_ZONE_OCTANTS - 1 ) % COL_ZONE_OCTANTS ;
		}

		currentNode = &sideBlock->points[ zone->row ][ currentOctant ] ;
		nextNode = &sideBlock->points[ zone->row ][ neighbor ] ;
		col_zone_vu_sub( &tangent, nextNode, currentNode ) ;
		lenSq = col_zone_lensq( &tangent ) ;
		if( lenSq > COL_ZONE_LENSQ_EPSILON ){
			invLen = col_zone_rsqrt( 1.0f, lenSq ) ;
			col_zone_vu_scale( &tangent, &tangent, invLen ) ;
		}
		col_zone_vu_add_xyz( out, &tangent, out ) ;
	}

	lenSq = col_zone_lensq( out ) ;
	invLen = col_zone_rsqrt( resultScale, lenSq ) ;
	col_zone_vu_scale( out, out, invLen ) ;
	out->vy = 0.0f ;
	out->vw = 1.0f ;
	return 0 ;
}

#define COL_ZONE_PI_8			0.39269909262657166f
#define COL_ZONE_PI_4			0x1.921fb6p-1f

static __attribute__(( noinline, noclone, noipa )) float ZoneInvSqrt( float value )
{
	return 1.0f / sqrtf( value ) ;
}

static inline __attribute__(( always_inline )) float ZoneSafeDiv( float numerator, float denominator )
{
	return numerator / denominator ;
}

static void ZoneIdentity( FMATRIX *m )
{
	m->m[ 0 ][ 0 ] = 1.0f ; m->m[ 0 ][ 1 ] = 0.0f ; m->m[ 0 ][ 2 ] = 0.0f ; m->m[ 0 ][ 3 ] = 0.0f ;
	m->m[ 1 ][ 0 ] = 0.0f ; m->m[ 1 ][ 1 ] = 1.0f ; m->m[ 1 ][ 2 ] = 0.0f ; m->m[ 1 ][ 3 ] = 0.0f ;
	m->m[ 2 ][ 0 ] = 0.0f ; m->m[ 2 ][ 1 ] = 0.0f ; m->m[ 2 ][ 2 ] = 1.0f ; m->m[ 2 ][ 3 ] = 0.0f ;
	m->m[ 3 ][ 0 ] = 0.0f ; m->m[ 3 ][ 1 ] = 0.0f ; m->m[ 3 ][ 2 ] = 0.0f ; m->m[ 3 ][ 3 ] = 1.0f ;
}

static inline __attribute__(( always_inline )) void ZoneBuildHorizontalBasis(
	FMATRIX *basis, FVECTOR const *axis )
{
	FVECTOR	cross, orthogonal ;
	float	lenSq, invLen ;

	ZoneIdentity( basis ) ;

	cross.vx = axis->vz ;
	cross.vy = 0.0f ;
	cross.vz = -axis->vx ;
	cross.vw = 0.0f ;

	if( cross.vx != 0.0f || cross.vy != 0.0f || cross.vz != 0.0f ){
		orthogonal.vx = axis->vy * cross.vz - axis->vz * cross.vy ;
		orthogonal.vy = axis->vz * cross.vx - axis->vx * cross.vz ;
		orthogonal.vz = axis->vx * cross.vy - axis->vy * cross.vx ;
		orthogonal.vw = 0.0f ;

		lenSq = cross.vx * cross.vx + cross.vy * cross.vy + cross.vz * cross.vz ;
		invLen = ZoneInvSqrt( lenSq ) ;
		cross.vx *= invLen ;
		cross.vy *= invLen ;
		cross.vz *= invLen ;

		lenSq = orthogonal.vx * orthogonal.vx +
			orthogonal.vy * orthogonal.vy + orthogonal.vz * orthogonal.vz ;
		invLen = ZoneInvSqrt( lenSq ) ;
		orthogonal.vx *= invLen ;
		orthogonal.vy *= invLen ;
		orthogonal.vz *= invLen ;

		basis->m[ 0 ][ 0 ] = cross.vx ;
		basis->m[ 0 ][ 1 ] = cross.vy ;
		basis->m[ 0 ][ 2 ] = cross.vz ;
		basis->m[ 0 ][ 3 ] = 0.0f ;
		basis->m[ 1 ][ 0 ] = orthogonal.vx ;
		basis->m[ 1 ][ 1 ] = orthogonal.vy ;
		basis->m[ 1 ][ 2 ] = orthogonal.vz ;
		basis->m[ 1 ][ 3 ] = 0.0f ;
		basis->m[ 2 ][ 0 ] = axis->vx ;
		basis->m[ 2 ][ 1 ] = axis->vy ;
		basis->m[ 2 ][ 2 ] = axis->vz ;
		basis->m[ 2 ][ 3 ] = 0.0f ;
	}
}

static inline __attribute__(( always_inline )) void ZoneTransformPoint( FVECTOR *dst,
	FMATRIX const *m, FVECTOR const *p )
{
	dst->vx = m->m[ 0 ][ 0 ] * p->vx + m->m[ 1 ][ 0 ] * p->vy + m->m[ 2 ][ 0 ] * p->vz + m->m[ 3 ][ 0 ] * p->vw ;
	dst->vy = m->m[ 0 ][ 1 ] * p->vx + m->m[ 1 ][ 1 ] * p->vy + m->m[ 2 ][ 1 ] * p->vz + m->m[ 3 ][ 1 ] * p->vw ;
	dst->vz = m->m[ 0 ][ 2 ] * p->vx + m->m[ 1 ][ 2 ] * p->vy + m->m[ 2 ][ 2 ] * p->vz + m->m[ 3 ][ 2 ] * p->vw ;
	dst->vw = m->m[ 0 ][ 3 ] * p->vx + m->m[ 1 ][ 3 ] * p->vy + m->m[ 2 ][ 3 ] * p->vz + m->m[ 3 ][ 3 ] * p->vw ;
}

static inline __attribute__(( always_inline )) float ZoneLengthSq( FVECTOR const *value )
{
	return value->vx * value->vx + value->vy * value->vy + value->vz * value->vz ;
}

static inline __attribute__(( always_inline )) void ZoneScaleVector( FVECTOR *dst,
	FVECTOR const *src, float scale )
{
	FVECTOR	value ;

	value.vx = src->vx * scale ;
	value.vy = src->vy * scale ;
	value.vz = src->vz * scale ;
	value.vw = src->vw * scale ;
	*dst = value ;
}

void COL_ZoneInit( COL_ZONE_OBJ *zone )
{
	int side, node, group ;
	COL_ZONE_SIDE *data ;

	ZoneIdentity( &zone->root ) ;
	zone->radius[ 0 ] = zone->radius[ 1 ] = zone->radius[ 2 ] = 1.0f ;
	zone->pointRadius[ 0 ] = zone->pointRadius[ 1 ] = zone->pointRadius[ 2 ] = 1.0f ;
	zone->reserved40 = 0 ;

	for( side = 0 ; side < 2 ; side++ ){
		data = &zone->side[ side ] ;
		for( node = 0 ; node < 8 ; node++ ){
			data->directions[ node ].vx = 1.0f ;
			data->directions[ node ].vy = 0.0f ;
			data->directions[ node ].vz = 0.0f ;
			data->directions[ node ].vw = 1.0f ;
			data->sectorDirections[ node ] = data->directions[ node ] ;
			for( group = 0 ; group < 3 ; group++ ){
				data->points[ group ][ node ] = data->directions[ node ] ;
			}
		}
	}
	COL_ZoneClearFrame( zone, 0 ) ;
	COL_ZoneClearFrame( zone, 1 ) ;
}

void COL_ZoneClearFrame( COL_ZONE_OBJ *zone, int parity )
{
	int group, node ;
	COL_ZONE_CELL *side0, *side1 ;

	for( group = 0 ; group < 3 ; group++ ){
		for( node = 0 ; node < 8 ; node++ ){
			side0 = &zone->side[ 0 ].cells[ parity ][ group ][ node ] ;
			side1 = &zone->side[ 1 ].cells[ parity ][ group ][ node ] ;
			side0->occupancyCount = 0 ;
			side0->flags = 0 ;
			side1->occupancyCount = 0 ;
			side1->flags = 0 ;
		}
	}
}

void COL_ZoneClearPreviousFrame( COL_ZONE_OBJ *zone )
{
	COL_ZoneClearFrame( zone, 1 - COL_HitFrameParity ) ;
}

void COL_ZoneIncrementCell( COL_ZONE_OBJ *zone, COL_ZONE_RESULT const *cell, int side )
{
	COL_ZONE_CELL *entry ;

	side &= 1 ;
	entry = &zone->side[ side ].cells[ COL_HitFrameParity ][ cell->row ][ cell->octant ] ;
	entry->occupancyCount = entry->occupancyCount + 1 ;
}

void COL_ZoneConfigure( float t, COL_ZONE_OBJ *zone, FMATRIX const *matrix,
	int reserved40, float const *radius )
{
	COL_ZoneInit( zone ) ;
	zone->root = *matrix ;
	zone->reserved40 = reserved40 ;
	zone->flags = 0 ;
	COL_ZoneSetRadius( t, zone, radius ) ;
}

void COL_ZoneSetRadius( float t, COL_ZONE_OBJ *zone, float const *values )
{
	float	tt ;
	int		i ;

	for( i = 0 ; i < 3 ; i++ ){
		zone->radius[ i ] = values[ i ] ;
	}

	tt = t * 0.5f + 0.5f ;
	if( tt < 0.5f ) tt = 0.5f ;
	if( tt > 1.0f ) tt = 1.0f ;

	zone->pointRadius[ 0 ] = zone->radius[ 0 ] * tt ;
	for( i = 1 ; i < 3 ; i++ ){
		zone->pointRadius[ i ] = zone->radius[ i - 1 ] + ( zone->radius[ i ] - zone->radius[ i - 1 ] ) * 0.5f ;
	}
}

static const int	ZoneCornerAxis[ 4 ] = { 0, 2, 4, 6 } ;
static const int	ZoneCornerFlagA[ 4 ] = { 0, 1, 3, 5 } ;
static const int	ZoneCornerFlagB[ 4 ] = { 7, 2, 4, 6 } ;

static void ZoneTestCollision( FVECTOR const *origin, COL_ZONE_SIDE *side, float const *extents )
{
	float	radiusSq[ 3 ] ;
	FVECTOR	point, line[ 3 ], hitResult ;
	float	dx, dy, dz, distSq ;
	int		corner, group ;

	radiusSq[ 0 ] = extents[ 0 ] * extents[ 0 ] ;
	radiusSq[ 1 ] = extents[ 1 ] * extents[ 1 ] ;
	radiusSq[ 2 ] = extents[ 2 ] * extents[ 2 ] ;

	for( corner = 0 ; corner < 4 ; corner++ ){
		point.vx = side->directions[ ZoneCornerAxis[ corner ] ].vx * extents[ 2 ] + origin->vx ;
		point.vy = side->directions[ ZoneCornerAxis[ corner ] ].vy * extents[ 2 ] + origin->vy ;
		point.vz = side->directions[ ZoneCornerAxis[ corner ] ].vz * extents[ 2 ] + origin->vz ;
		point.vw = side->directions[ ZoneCornerAxis[ corner ] ].vw * extents[ 2 ] + origin->vw ;

		line[ 0 ] = *origin ;
		line[ 1 ] = point ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;

		if( COL_LineCheck( line, &hitResult, 0 ) == NULL ){
			continue ;
		}

		dx = origin->vx - hitResult.vx ;
		dy = origin->vy - hitResult.vy ;
		dz = origin->vz - hitResult.vz ;
		distSq = dz * dz + dy * dy + dx * dx ;

		for( group = 0 ; group < 3 ; group++ ){
			if( distSq < radiusSq[ group ] ){
				break ;
			}
		}
		for( ; group < 3 ; group++ ){
			side->cells[ COL_HitFrameParity ][ group ][ ZoneCornerFlagA[ corner ] ].flags |= 1 ;
			side->cells[ COL_HitFrameParity ][ group ][ ZoneCornerFlagB[ corner ] ].flags |= 1 ;
		}
	}
}

static void ZoneBuildFan( COL_ZONE_SIDE *side, FMATRIX *basisA, FMATRIX *basisB, FVECTOR *seed )
{
	int		i ;
	FVECTOR	dir ;
	float	lenSq, invLen ;

	for( i = 0 ; i < 4 ; i++ ){
		ZoneTransformPoint( &dir, basisA, seed ) ;
		lenSq = ZoneLengthSq( &dir ) ;
		if( lenSq > 1e-12f ){
			invLen = ZoneInvSqrt( lenSq ) ;
			ZoneScaleVector( &dir, &dir, invLen ) ;
		}
		side->directions[ i ] = dir ;
		ZoneScaleVector( &side->directions[ i + 4 ], &dir, -1.0f ) ;

		ZoneTransformPoint( &dir, basisB, seed ) ;
		lenSq = ZoneLengthSq( &dir ) ;
		if( lenSq > 1e-12f ){
			invLen = ZoneInvSqrt( lenSq ) ;
			ZoneScaleVector( &dir, &dir, invLen ) ;
		}
		side->sectorDirections[ i ] = dir ;
		ZoneScaleVector( &side->sectorDirections[ i + 4 ], &dir, -1.0f ) ;

		MT_RotMatrixY( basisA, basisA, COL_ZONE_PI_4 ) ;
		MT_RotMatrixY( basisB, basisB, COL_ZONE_PI_4 ) ;
	}
}

static void ZoneUpdatePoints( COL_ZONE_OBJ const *zone, COL_ZONE_SIDE *side )
{
	FVECTOR *points ;
	FVECTOR const *pivot ;
	int group, node ;

	pivot = &zone->root.row[ 3 ] ;
	for( group = 0 ; group < 3 ; group++ ){
		points = side->points[ group ] ;
		for( node = 0 ; node < 8 ; node++ ){
			points[ node ].vx = side->sectorDirections[ node ].vx * zone->pointRadius[ group ] + pivot->vx ;
			points[ node ].vy = side->sectorDirections[ node ].vy * zone->pointRadius[ group ] + pivot->vy ;
			points[ node ].vz = side->sectorDirections[ node ].vz * zone->pointRadius[ group ] + pivot->vz ;
		}
	}
}

void COL_ZoneUpdate( float t, COL_ZONE_OBJ *zone, FMATRIX const *srcMatrix, float const *radius )
{
	COL_ZONE_SIDE *side0, *side1 ;
	FMATRIX			basisA, basisB ;
	FVECTOR			seed, axis ;

	zone->root = *srcMatrix ;

	if( radius != NULL ){
		COL_ZoneSetRadius( t, zone, radius ) ;
	}

	side0 = &zone->side[ 0 ] ;
	side1 = &zone->side[ 1 ] ;

	if( zone->flags & 1 ){

		ZoneUpdatePoints( zone, side0 ) ;
		ZoneTestCollision( &zone->root.row[ 3 ], side0, zone->radius ) ;
	}else{

		zone->flags |= 1 ;

		seed.vx = 0.0f ; seed.vy = 0.0f ; seed.vz = zone->radius[ 2 ] ; seed.vw = 1.0f ;
		ZoneIdentity( &basisA ) ;
		ZoneIdentity( &basisB ) ;
		MT_RotMatrixY( &basisB, &basisB, COL_ZONE_PI_8 ) ;
		ZoneBuildFan( side0, &basisA, &basisB, &seed ) ;

		ZoneUpdatePoints( zone, side0 ) ;
	}

	axis.vx = srcMatrix->m[ 2 ][ 0 ] ;
	axis.vy = 0.0f ;
	axis.vz = srcMatrix->m[ 2 ][ 2 ] ;
	axis.vw = 1.0f ;

	ZoneBuildHorizontalBasis( &basisA, &axis ) ;

	basisB = basisA ;
	MT_RotMatrixY( &basisB, &basisB, COL_ZONE_PI_8 ) ;
	seed.vx = 0.0f ; seed.vy = 0.0f ; seed.vz = zone->radius[ 2 ] ; seed.vw = 1.0f ;
	ZoneBuildFan( side1, &basisA, &basisB, &seed ) ;

	ZoneUpdatePoints( zone, side1 ) ;
	ZoneTestCollision( &zone->root.row[ 3 ], side1, zone->radius ) ;
}
