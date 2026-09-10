#include "area.h"
#include "stage_math.h"
#include "frame_feedback_effects.h"
#include "../../include/mgs_type.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libhzx/libhzx.h"

#include <string.h>
#include "libsnd.h"

#define MGS00_OVERLAY_TRACE_ANGLE	0.785398185F
#define MGS00_OVERLAY_TRACE_RADIUS	500.0F
#define MGS00_OVERLAY_TRACE_LIFE	8
#define MGS00_OVERLAY_TRACE_MODE	1
#define MGS00_OVERLAY_TRACE_SUB_ID	1
#define MGS00_OVERLAY_TRACE_FLAGS	0
#define MGS00_OVERLAY_TRACE_MASK	0
#define MGS00_OVERLAY_IMPACT_DROP	1000.0F
#define MGS00_OVERLAY_IMPACT_RADIUS_MIN	300.0F
#define MGS00_OVERLAY_IMPACT_RADIUS_RANGE	200.0F
#define MGS00_OVERLAY_IMPACT_LIFE	30
#define MGS00_OVERLAY_IMPACT_MODE	0

static u_int overlay_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static u_int overlay_blood_texture( void )
{
	return STR_Strcode( ( u_char const * )"blood_03_alp" ) ;
}

void MGS00_SpawnBloodDecalTrace( void *unused,
	FVECTOR *position, FVECTOR *direction )

{
	FVECTOR rotated ;
	FVECTOR line[ 3 ] ;
	FVECTOR hit ;
	COL_POLY *polygon ;

	( void )unused ;
	MGS00_RandomRotateVector( MGS00_OVERLAY_TRACE_ANGLE,
		&rotated, direction ) ;
	line[ 0 ] = *position ;
	line[ 1 ].vx = line[ 0 ].vx + rotated.vx ;
	line[ 1 ].vy = line[ 0 ].vy + rotated.vy ;
	line[ 1 ].vz = line[ 0 ].vz + rotated.vz ;
	line[ 1 ].vw = line[ 0 ].vw + rotated.vw ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	polygon = COL_LineCheck( line, &hit,
		MGS00_OVERLAY_TRACE_MASK ) ;
	if( polygon != NULL ){
		MGS00_NewBloodDecal( MGS00_OVERLAY_TRACE_RADIUS, &hit,
			direction, polygon, MGS00_OVERLAY_TRACE_LIFE,
			MGS00_OVERLAY_TRACE_MODE, MGS00_OVERLAY_TRACE_SUB_ID,
			MGS00_OVERLAY_TRACE_FLAGS, overlay_blood_texture() ) ;
	}
}

void MGS00_SpawnBloodDecalTraceAlt( void *unused,
	FVECTOR *position, FVECTOR *direction )

{
	FVECTOR rotated ;
	FVECTOR line[ 3 ] ;
	FVECTOR hit ;
	COL_POLY *polygon ;

	( void )unused ;
	MGS00_RandomRotateVector( MGS00_OVERLAY_TRACE_ANGLE,
		&rotated, direction ) ;
	line[ 0 ] = *position ;
	line[ 1 ].vx = line[ 0 ].vx + rotated.vx ;
	line[ 1 ].vy = line[ 0 ].vy + rotated.vy ;
	line[ 1 ].vz = line[ 0 ].vz + rotated.vz ;
	line[ 1 ].vw = line[ 0 ].vw + rotated.vw ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	polygon = COL_LineCheck( line, &hit,
		MGS00_OVERLAY_TRACE_MASK ) ;
	if( polygon != NULL ){
		MGS00_NewBloodDecal( MGS00_OVERLAY_TRACE_RADIUS, &hit,
			direction, polygon, MGS00_OVERLAY_TRACE_LIFE,
			MGS00_OVERLAY_TRACE_MODE, MGS00_OVERLAY_TRACE_SUB_ID,
			MGS00_OVERLAY_TRACE_FLAGS, overlay_blood_texture() ) ;
	}
}

void MGS00_SpawnBloodImpactDrop( void *unused,
	FVECTOR const *position )

{
	FVECTOR line[ 3 ] ;
	FVECTOR hit ;
	COL_POLY *polygon ;
	union {
		u_int bits ;
		float value ;
	} random ;
	float radius ;

	( void )unused ;
	line[ 0 ] = *position ;
	line[ 1 ] = *position ;
	line[ 1 ].vy -= MGS00_OVERLAY_IMPACT_DROP ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	polygon = COL_LineCheck( line, &hit,
		MGS00_OVERLAY_TRACE_MASK ) ;
	if( polygon != NULL ){
		random.bits = ( overlay_random() & MGS00_RANDOM_MANTISSA ) |
			MGS00_RANDOM_ONE ;
		radius = ( random.value - 1.0F ) *
			MGS00_OVERLAY_IMPACT_RADIUS_RANGE +
			MGS00_OVERLAY_IMPACT_RADIUS_MIN ;
		MGS00_NewBloodImpact( radius, &hit, polygon,
			MGS00_OVERLAY_IMPACT_LIFE, MGS00_OVERLAY_IMPACT_MODE,
			overlay_blood_texture() ) ;
	}
}

void *MGS00_AreaGetResource( MGS00_AREA_LOAD_WORK *work,
	int resourceId, u_long64 areaId )

{
	MGS00_AREA_DESCRIPTOR *area ;
	MGS00_AREA_DESCRIPTOR *scan ;
	int areaIndex ;
	int resourceIndex ;

	if( work == NULL || work->layout == NULL || ( work->onMemoryAreas & areaId ) == 0 ){
		DBG_Printf( "area %016lx not found on memory\n" ) ;
		return NULL ;
	}
	area = NULL ;
	scan = work->layout->areas ;
	for( areaIndex = 0 ; areaIndex < work->layout->areaCount ;
		areaIndex++, scan++ ){
		if( scan->id == areaId ){
			area = scan ;
			break ;
		}
	}
	if( area == NULL ) return NULL ;
	for( resourceIndex = 0 ; resourceIndex < area->resourceCount ;
		resourceIndex++ ){
		if( area->resourceIds[ resourceIndex ] == ( u_int )resourceId ){
			return area->resources[ resourceIndex ] ;
		}
	}
	return NULL ;
}
