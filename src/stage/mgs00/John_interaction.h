#ifndef __MGS00_JOHN_INTERACTION_H__
#define __MGS00_JOHN_INTERACTION_H__

#include "John.h"

void MGS00_JohnUpdateInteraction( MGS00_JOHN *john ) ;
void MGS00_EnemyResetRangeContact( MGS00_CONTACT_FRAME *state ) ;
void MGS00_JohnTickRangeRuntime( MGS00_CONTACT_RUNTIME *runtime ) ;
int MGS00_JohnValidateRangeTarget( MGS00_CONTACT_RUNTIME *runtime ) ;
int MGS00_JohnBuildRangeContactResolved( FMATRIX const *matrix,
	COL_OBJ const *target, MGS00_CONTACT_FRAME *state ) ;
int MGS00_JohnUpdateRangeRuntime( MGS00_CONTACT_RUNTIME *runtime ) ;

#endif
