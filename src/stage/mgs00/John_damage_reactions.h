#ifndef __MGS00_JOHN_DAMAGE_REACTIONS_H__
#define __MGS00_JOHN_DAMAGE_REACTIONS_H__

#include "John.h"

extern ACT_VTABLE const MGS00_JohnReactionDistanceMethodTable ;

int MGS00_SubtractDamage( MGS00_DAMAGE_STATE *damage,
	int value, int amount ) ;
void MGS00_JohnReactionDistanceConstruct( void *object ) ;

void MGS00_JohnAction03Act( MGS00_CHARACTER *characterContext, int time ) ;
void MGS00_JohnAction03Exit( MGS00_CHARACTER *characterContext ) ;
void MGS00_JohnAction00Act( MGS00_CHARACTER *characterContext, int time ) ;
void MGS00_JohnDeathAct( MGS00_CHARACTER *characterContext, int time ) ;
void MGS00_JohnAction16Act( MGS00_CHARACTER *characterContext, int time ) ;
void MGS00_JohnBerserkAppearAct( MGS00_CHARACTER *characterContext, int time ) ;
void MGS00_JohnHitReactionAct( MGS00_CHARACTER *characterContext, int time ) ;
void MGS00_JohnShatterAct( MGS00_CHARACTER *characterContext, int time ) ;
void MGS00_JohnShatterAltAct( MGS00_CHARACTER *characterContext, int time ) ;
void MGS00_JohnHitReactionEnter( MGS00_CHARACTER *characterContext ) ;
void MGS00_JohnAction09Enter( MGS00_CHARACTER *characterContext ) ;
void MGS00_JohnHitReactionExit( MGS00_CHARACTER *characterContext ) ;
void MGS00_JohnDismembermentAct( MGS00_CHARACTER *characterContext, int time ) ;
void MGS00_JohnAction05Act( MGS00_CHARACTER *characterContext, int time ) ;
void MGS00_JohnAction05Exit( MGS00_CHARACTER *characterContext ) ;

int MGS00_JohnCanUseHeavyReaction( MGS00_JOHN *john ) ;

void MGS00_SetJohnHeavyRecoveryTarget( float distance,
	float height, float depth, float radius, float lift, float scale,
	float *state, int count, FVECTOR const *position,
	FVECTOR const *direction, int minimum, int maximum ) ;

void MGS00_SpawnJohnReactionJointEffects( float spread,
	float *state, AN_MODEL *model, FVECTOR const *direction,
	int joint, int flags ) ;
int MGS00_JohnApplyDamage( MGS00_JOHN_DAMAGE *status,
	int amount, u_int exhaustedState ) ;
void MGS00_JohnPlayFallSound( MGS00_JOHN *john, u_int value ) ;

int MGS00_JohnFaceTargetPoint( float rate,
	MGS00_CHARACTER *character, FVECTOR const *target ) ;

#endif
