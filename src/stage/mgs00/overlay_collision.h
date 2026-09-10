#ifndef __MGS00_OVERLAY_COLLISION_H__
#define __MGS00_OVERLAY_COLLISION_H__

#include "../../include/mgs_type.h"
#include "../../system/libhzx/libhzx.h"

/* COL_OBJ.frame_flags bits the stage adds on top of libhzx's COL_FRAME_*.
   RETIRED is set by a character on its own damage object once a hit has
   finished it off, next to a hit-suppression time it will never run down. */
#define MGS00_COL_FRAME_TARGET_RETIRED	0x00004000U
/* Nothing in this build sets 0x10; it is kept because the test does. */
#define MGS00_COL_FRAME_TARGET_REJECT	( COL_FRAME_RESERVED1 | 	COL_FRAME_DISABLED | 0x00000010U )

typedef struct _MGS00_COLLISION_BBOX {
	FVECTOR	min ;
	FVECTOR	max ;
} MGS00_COLLISION_BBOX ;

typedef struct _MGS00_COLLISION_QUERY {
	float		radius ;
	FVECTOR	position ;
} MGS00_COLLISION_QUERY ;

typedef struct _MGS00_COLLISION_SEGMENT_QUERY {
	union {
		MGS00_COLLISION_QUERY sphere ;
		struct {
			float radius ;
			FVECTOR start ;
		} ;
	} ;
	FVECTOR end ;
} MGS00_COLLISION_SEGMENT_QUERY ;

typedef COL_SURFACE_HIT MGS00_COLLISION_HIT ;

int MGS00_CollisionTestOffset( MGS00_COLLISION_QUERY *query, u_int mask ) ;
int MGS00_CollisionTestRadius( MGS00_COLLISION_QUERY *query, u_int mask ) ;
int MGS00_CollisionTestSegment( MGS00_COLLISION_SEGMENT_QUERY *query,
	u_int mask ) ;
int MGS00_CollisionPrepare( MGS00_COLLISION_SEGMENT_QUERY *query,
	u_int mask ) ;
int MGS00_CollisionCollect( COL_POLY **contacts ) ;
void MGS00_CollisionGetPush( FVECTOR *push ) ;
MGS00_COLLISION_HIT *MGS00_CollisionGetContact( u_int index ) ;
int MGS00_TestModelCollisionPrepared( MGS00_COLLISION_QUERY *query, u_int mask ) ;
void MGS00_CollisionQueryBBox( MGS00_COLLISION_BBOX *bbox,
	MGS00_COLLISION_QUERY const *query ) ;
void MGS00_CollisionFinishHit( MGS00_COLLISION_QUERY const *query,
	MGS00_COLLISION_HIT *hit ) ;
int MGS00_CollisionProjectInside( COL_POLY const *poly,
	FVECTOR const *point ) ;
int MGS00_CollisionMakeHit( COL_POLY *poly,
	MGS00_COLLISION_QUERY *query, MGS00_COLLISION_HIT *hit, u_int mask ) ;
MGS00_COLLISION_HIT *MGS00_CollisionTestSinglePoly(
	MGS00_COLLISION_QUERY *query, COL_POLY *poly, u_int mask ) ;
MGS00_COLLISION_HIT *MGS00_CollisionTestSinglePolyAt(
	float radius, COL_POLY *poly, FVECTOR const *position, u_int mask ) ;
void MGS00_CollisionAddPoly( COL_POLY *poly, u_int mask ) ;
int MGS00_CollisionPolyBBoxOverlaps( COL_POLY const *poly,
	MGS00_COLLISION_BBOX const *bbox ) ;
void MGS00_CollisionTestPolyList( COL_HAZNODE *node, u_int mask ) ;
void MGS00_CollisionTestNode( COL_HAZNODE *node, u_int mask ) ;
void MGS00_CollisionTestOctree( HZD_DEFAULT_NODE *root, u_int mask ) ;
void MGS00_CollisionTestGrid( MGS00_COLLISION_BBOX const *bbox,
	u_int mask ) ;
float MGS00_CollisionVectorCosine( FVECTOR const *a,
	FVECTOR const *b ) ;
int MGS00_CollisionPolygonsTouch( COL_POLY const *a,
	COL_POLY const *b ) ;
void MGS00_CollisionSelectNearest( MGS00_COLLISION_HIT **selected,
	MGS00_COLLISION_HIT *hits, int selectedCount, int hitCount ) ;
void MGS00_CollisionGetCombinedPush( FVECTOR *push ) ;
int MGS00_CollisionCollectHitOwners( COL_MOVER **owners ) ;
void MGS00_CollisionGetAuxPush( FVECTOR *push ) ;
void MGS00_CollisionSortHits( MGS00_COLLISION_HIT **sorted,
	MGS00_COLLISION_HIT *hits, int sortedCount, int hitCount ) ;
MGS00_COLLISION_HIT *MGS00_CollisionSelectSegmentHit( FVECTOR *push ) ;
MGS00_COLLISION_HIT *MGS00_CollisionSelectNearestHit( FVECTOR *push ) ;
MGS00_COLLISION_HIT *MGS00_CollisionFinalize( FVECTOR *fallback,
	MGS00_COLLISION_HIT *copyOut ) ;
MGS00_COLLISION_HIT *MGS00_CollisionFinalizeCurrent( FVECTOR *fallback,
	MGS00_COLLISION_HIT *copyOut ) ;
void MGS00_CollisionBegin( void ) ;

#endif
