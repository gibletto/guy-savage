#ifndef __MGS00_JOHN_STATES_H__
#define __MGS00_JOHN_STATES_H__

#include "John.h"

extern MGS00_STATE_DESC const MGS00_JohnStates[ MGS00_JOHN_STATE_COUNT ] ;

int MGS00_JohnSelectLinkRange( float distance,
	MGS00_JOHN_LINK_TARGET *target ) ;
int MGS00_JohnTrackLinkHit( MGS00_JOHN_LINK_TARGET *target,
	MGS00_ATTACK_VOLUME *attack ) ;

void MGS00_CharacterUpdateRigInputMagnitude( MGS00_CHARACTER *character ) ;
void MGS00_CharacterSetRigInput( MGS00_CHARACTER *character,
	FVECTOR const *input ) ;
int MGS00_JohnQueueRandomSideFlag( MGS00_JOHN *john,
	u_int stateFlag ) ;
void MGS00_JohnThinkCrossInteraction( MGS00_JOHN *john ) ;
int MGS00_CharacterSetApproachVector( float range, float innerRange,
	float minimumScale, float maximumScale, MGS00_CHARACTER *character,
	FVECTOR const *target ) ;
int MGS00_JohnApproachLinkTarget( MGS00_JOHN *john ) ;

int MGS00_JohnHasRearObstacle( MGS00_JOHN *john ) ;

int MGS00_JohnCheckLinkReaction( MGS00_JOHN *john ) ;

float MGS00_CharacterMovementBlend( MGS00_CHARACTER *character,
	FVECTOR *movement ) ;
int MGS00_JohnResolveZoneMovement( MGS00_JOHN *john ) ;

void MGS00_MakeYawDirection( float angle, FVECTOR *direction ) ;

int MGS00_JohnChooseReactionDirection( float chance, MGS00_JOHN *john,
	int randomDirection ) ;
void MGS00_JohnPathInit( float limit, MGS00_JOHN_PATH *path,
	FVECTOR const *start, FVECTOR const *end, int reverse,
	int segmentCount ) ;
int MGS00_JohnPathAdvance( MGS00_JOHN_PATH *path, FVECTOR *position,
	u_int collisionMask ) ;
void MGS00_JohnThinkApproachAct( MGS00_CHARACTER *ownerContext ) ;

void MGS00_JohnThinkGrabbedExit( MGS00_CHARACTER *ownerContext, int state,
	int action ) ;

#endif
