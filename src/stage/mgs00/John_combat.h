#ifndef __MGS00_JOHN_COMBAT_H__
#define __MGS00_JOHN_COMBAT_H__

#include "John.h"

int MGS00_JohnStartSeverReaction( MGS00_JOHN *john, FVECTOR const *start,
	FVECTOR const *end, FVECTOR const *direction ) ;

int MGS00_CharacterFaceDirection( float rate,
	MGS00_CHARACTER *character, FVECTOR const *direction ) ;

void MGS00_JohnAction21Act( MGS00_CHARACTER *characterContext, int time ) ;

void MGS00_JohnAction25Act( MGS00_CHARACTER *characterContext, int time ) ;

int MGS00_JohnPrepareDismemberment( MGS00_JOHN *john ) ;

int MGS00_JohnTryCombatSeverReaction( float probability,
	MGS00_JOHN *john ) ;
void MGS00_JohnActionLowHealth( MGS00_JOHN *john, int time ) ;

void MGS00_JohnActionDefaultCombat( MGS00_JOHN *john, int time ) ;

void MGS00_JohnPlayLowHealthStart( MGS00_JOHN *john,
	u_int randomValue ) ;
void MGS00_JohnBuildLowHealthRecoveryA( MGS00_JOHN *john, int count ) ;

void MGS00_JohnBuildLowHealthRecoveryB( MGS00_JOHN *john, int count ) ;

typedef int ( *MGS00_JOHN_LOW_HEALTH_CALLBACK )( MGS00_JOHN *john ) ;
typedef struct _MGS00_JOHN_LOW_HEALTH_DESCRIPTOR {
	MGS00_JOHN_LOW_HEALTH_CALLBACK	callback ;
	int					motionNo ;
	int					threshold ;
	u_char					reserved0c[ 24 ] ;
} MGS00_JOHN_LOW_HEALTH_DESCRIPTOR ;

void MGS00_JohnSetLowHealthRecovery( MGS00_JOHN *john,
	MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *descriptor ) ;

MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *
MGS00_JohnSelectLowHealthRecovery( MGS00_JOHN *john,
	MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *table, u_int randomValue ) ;

void MGS00_JohnChooseLowHealthRecovery( MGS00_JOHN *john ) ;

int MGS00_JohnRunLowHealthCallback( MGS00_JOHN *john ) ;

void MGS00_JohnAction32Act( MGS00_CHARACTER *characterContext, int time ) ;

#endif
