#ifndef __MGS00_CLOTH_COLLISION_DIRECT_H__
#define __MGS00_CLOTH_COLLISION_DIRECT_H__

#include "player.h"

int MGS00_WavingClothCollideAllDirect( FVECTOR *result,
	FVECTOR const *position, AN_MODEL *target,
	float ovalParameter ) ;
int MGS00_WavingClothCollideJointDirect( FVECTOR *result,
	FVECTOR const *position, AN_MODEL *target, int joint,
	float ovalParameter ) ;

#endif
