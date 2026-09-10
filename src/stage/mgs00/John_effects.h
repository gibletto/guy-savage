#ifndef __MGS00_JOHN_EFFECTS_H__
#define __MGS00_JOHN_EFFECTS_H__

#include "John.h"

void MGS00_SpawnMatrixBurstPair( FMATRIX *matrix ) ;

void MGS00_JohnSpawnBurstAtPosition( MGS00_JOHN *john,
	FVECTOR const *position ) ;

void MGS00_JohnAction30Act( MGS00_CHARACTER *characterContext, int time ) ;

void MGS00_JohnAction31Act( MGS00_CHARACTER *characterContext, int time ) ;

void MGS00_JohnAction29Act( MGS00_CHARACTER *characterContext, int time ) ;

void MGS00_SpawnJohnReactionJointPairEffects( float spread,
	float *state, AN_MODEL *model, int sourceJoint, int targetJoint,
	int flags ) ;

#endif
