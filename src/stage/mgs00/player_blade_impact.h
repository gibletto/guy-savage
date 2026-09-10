#ifndef __MGS00_PLAYER_BLADE_IMPACT_H__
#define __MGS00_PLAYER_BLADE_IMPACT_H__

#include "player.h"

u_long MGS00_PlayerBladeImpactCreate( FMATRIX const *transform,
	COL_OBJ const *damageSource, u_char mode, u_char weapon,
	u_int attackAttributes, u_int attackSubAttributes, int breakWalls, float radius,
	float maximumRadius, float radiusStep ) ;

#endif
