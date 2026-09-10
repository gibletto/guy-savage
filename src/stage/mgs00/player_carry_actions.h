#ifndef __MGS00_PLAYER_CARRY_ACTIONS_H__
#define __MGS00_PLAYER_CARRY_ACTIONS_H__

#include "player.h"

void MGS00_PlayerInitialAction00Act( MGS00_CHARACTER *character,
	int time ) ;
void MGS00_PlayerInitialAction01Act( MGS00_CHARACTER *character,
	int time ) ;
void MGS00_PlayerInitialAction02Act( MGS00_CHARACTER *character,
	int time ) ;

int MGS00_PlayerCollisionTraceSegment( float radius,
	MGS00_PLAYER_COLLISION *collision, FMATRIX *matrix,
	FVECTOR *start, FVECTOR *end, u_int lineMask,
	u_long64 ownerHandle, int checkBackLine ) ;
int MGS00_PlayerCollisionTraceSphere( float radius,
	MGS00_PLAYER_COLLISION *collision, FMATRIX *matrix,
	FVECTOR *position, u_int lineMask, u_long64 ownerHandle ) ;

void MGS00_PlayerVariant1000Action00Act( MGS00_CHARACTER *character,
	int time ) ;
void MGS00_PlayerVariant1000Action01Act( MGS00_CHARACTER *character,
	int time ) ;
void MGS00_PlayerVariant1000Action02Act( MGS00_CHARACTER *character,
	int time ) ;
void MGS00_PlayerVariant10000Action00Act( MGS00_CHARACTER *character,
	int time ) ;
void MGS00_PlayerVariant10000Action01Act( MGS00_CHARACTER *character,
	int time ) ;
void MGS00_PlayerVariant10000Action02Act( MGS00_CHARACTER *character,
	int time ) ;
void MGS00_PlayerVariant8000Action00Act( MGS00_CHARACTER *character,
	int time ) ;
void MGS00_PlayerVariant8000Action01Act( MGS00_CHARACTER *character,
	int time ) ;
void MGS00_PlayerVariant8000Action02Act( MGS00_CHARACTER *character,
	int time ) ;

#endif
