#ifndef MGS00_COLLISION_WORKSPACE_H
#define MGS00_COLLISION_WORKSPACE_H

#include "overlay_collision.h"

#define MGS00_COLLISION_MAX_HITS 32
#define MGS00_COLLISION_MAX_CELLS 256
#define MGS00_COLLISION_VISITED_SIZE 1024

typedef union _MGS00_COLLISION_QUERY_STORAGE {
	MGS00_COLLISION_QUERY sphere ;
	MGS00_COLLISION_SEGMENT_QUERY segment ;
} MGS00_COLLISION_QUERY_STORAGE ;

typedef struct _MGS00_COLLISION_STATE {
	int count ;
	u_int mask ;
	u_int planeFlags ;
	u_int resultFlags ;
	MGS00_COLLISION_QUERY *query ;
	MGS00_COLLISION_SEGMENT_QUERY *segmentQuery ;
	MGS00_COLLISION_QUERY *baseQuery ;
	MGS00_COLLISION_SEGMENT_QUERY *secondaryQuery ;
	COL_MOVER *mover ;
	COL_OCTPOLY *octPoly ;
	int segmentPushMode ;
} MGS00_COLLISION_STATE ;

typedef struct _MGS00_COLLISION_WORKSPACE {
	MGS00_COLLISION_STATE state ;
	MGS00_COLLISION_BBOX bbox ;
	FVECTOR segmentDelta ;
	FVECTOR negate ;
	FVECTOR candidatePush ;
	MGS00_COLLISION_QUERY_STORAGE singleQuery ;
	MGS00_COLLISION_QUERY_STORAGE localQuery ;
	MGS00_COLLISION_QUERY transformedSphere ;
	MGS00_COLLISION_SEGMENT_QUERY transformedSweep ;
	MGS00_COLLISION_HIT *cache[ MGS00_COLLISION_MAX_HITS ] ;
	MGS00_COLLISION_HIT hits[ MGS00_COLLISION_MAX_HITS ] ;
	MGS00_COLLISION_HIT candidate ;
	MGS00_COLLISION_HIT singleHit ;
	float segmentLengthSq ;
	int selectedIndex ;
	FVECTOR polygonVertices[ 4 ] ;
	MGS00_COLLISION_HIT reductionPair[ 2 ] ;
	FVECTOR sweepPoint ;
	float sweepDistance ;
	u_int sweepMask ;
	FVECTOR correctionStart ;
	MGS00_COLLISION_QUERY correctionQuery ;
	u_short const *cells[ MGS00_COLLISION_MAX_CELLS ] ;
	u_char visited[ MGS00_COLLISION_VISITED_SIZE ] ;
} MGS00_COLLISION_WORKSPACE ;

#ifdef __cplusplus
extern "C" {
#endif
extern MGS00_COLLISION_WORKSPACE MGS00_CollisionWorkspace ;
void MGS00_CollisionPublishResults( int mode ) ;
#ifdef __cplusplus
}
#endif

#endif
