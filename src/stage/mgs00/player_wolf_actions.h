#ifndef __MGS00_PLAYER_WOLF_ACTIONS_H__
#define __MGS00_PLAYER_WOLF_ACTIONS_H__

#include "player.h"

typedef struct _MGS00_SEGMENT_QUERY {
	u_int	flags ;
	u_char	reserved04[ 0x0c ] ;
	FVECTOR	position ;
	COL_OBJ	*object ;
} MGS00_SEGMENT_QUERY ;

extern FVECTOR const	MGS00_AlternateAction12TrailLocalPoint ;
extern FVECTOR		MGS00_AlternateAction12TrailPoint[ 4 ] ;

int MGS00_QuerySegmentCollision( float length, float radius,
	MGS00_SEGMENT_QUERY *query, u_long64 ignoredHandle,
	FVECTOR const *origin, FVECTOR const *direction, u_int lineMask,
	int findNearestObject, int adjustToHitPlane ) ;

u_long64 MGS00_CollisionSetAttach( MGS00_PLAYER_COLLISION *collision,
	u_long64 handle ) ;

void MGS00_PlayerAlternateAction00Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerAlternateAction01Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerAlternateAction02Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerAlternateAction03Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerAlternateAction04Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerAlternateAction05Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerWolfRevertAct( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerAlternateAction08Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerAlternateAction09Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerAlternateAction10Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerAlternateAction11Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerAlternateAction11Finish( MGS00_CHARACTER *character ) ;
void MGS00_PlayerAlternateAction12RandomBurst( FVECTOR const *position,
	FVECTOR const *direction ) ;
void MGS00_PlayerAlternateAction12Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerAlternateAction13Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerAlternateAction14Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerAlternateAction12Exit( MGS00_CHARACTER *character ) ;

#endif
