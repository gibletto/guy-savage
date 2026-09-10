#ifndef __MGS00_JOHN_LINK_H__
#define __MGS00_JOHN_LINK_H__

#include "John.h"

void MGS00_JohnSetLinkTargetTag( MGS00_JOHN_LINK_TARGET *target,
	u_long64 tag ) ;
void MGS00_JohnInitLinkTarget( MGS00_JOHN_LINK_TARGET *target,
	u_long64 tag, FVECTOR *position, FVECTOR *direction ) ;
int MGS00_JohnLinkTargetIsSelectable( MGS00_JOHN_LINK_TARGET *target ) ;
int MGS00_JohnLinkTargetIsActive( MGS00_JOHN_LINK_TARGET *target ) ;

u_int MGS00_JohnLinkTargetGetId( MGS00_JOHN_LINK_TARGET *target ) ;
int MGS00_JohnLinkTargetGetSubtype( MGS00_JOHN_LINK_TARGET *target ) ;
int MGS00_JohnLinkTargetGetCategory( MGS00_JOHN_LINK_TARGET *target ) ;
int MGS00_JohnLinkTargetGetPosition( MGS00_JOHN_LINK_TARGET *target,
	FVECTOR const **position, int usePlayerPosition ) ;
int MGS00_JohnLinkTargetGetDirection( MGS00_JOHN_LINK_TARGET *target,
	FMATRIX const **direction ) ;
float MGS00_JohnLinkTargetDistance( MGS00_JOHN_LINK_TARGET *target,
	FVECTOR *position ) ;
float MGS00_JohnLinkTargetMeasureDistance( MGS00_JOHN_LINK_TARGET *target,
	FVECTOR *position ) ;
int MGS00_JohnUpdateLinkTarget( MGS00_JOHN_LINK_TARGET *target,
	FVECTOR *position, FVECTOR *direction ) ;
int MGS00_JohnTryLinkTarget( float distance,
	MGS00_JOHN_LINK_TARGET *target, FVECTOR *position, FVECTOR *direction,
	int useNearest, int replace ) ;
int MGS00_JohnTryLinkCandidate( MGS00_JOHN_LINK_TARGET *target,
	FVECTOR *position, FVECTOR *direction, u_long64 candidateTag,
	int replace ) ;
float MGS00_JohnLinkTargetDirectionDot( MGS00_JOHN_LINK_TARGET *target,
	FVECTOR *direction, FVECTOR *position ) ;
float MGS00_JohnLinkTargetDirectionDot3D( MGS00_JOHN_LINK_TARGET *target,
	FVECTOR *direction, FVECTOR *position ) ;
float MGS00_JohnLinkTargetVerticalDelta( MGS00_JOHN_LINK_TARGET *target,
	FVECTOR *position ) ;
COL_ZONE_OBJ *MGS00_JohnLinkTargetZoneObject(
	MGS00_JOHN_LINK_TARGET *target ) ;

int MGS00_JohnLinkTargetAddHitHistory( MGS00_JOHN_LINK_TARGET *target,
	u_long64 *handle ) ;

#endif
