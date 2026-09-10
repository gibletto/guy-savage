#ifndef __MGS00_JOHN_HIT_REACTIONS_H__
#define __MGS00_JOHN_HIT_REACTIONS_H__

#include "John.h"

extern MGS00_JOHN_COMMAND_ENTRY const MGS00_JohnCommandRecoveryTable[] ;

void MGS00_JohnLethalHitAct( MGS00_CHARACTER *characterContext, int time ) ;

void MGS00_JohnAction09Act( MGS00_CHARACTER *characterContext, int time ) ;

void MGS00_JohnAction11Act( MGS00_CHARACTER *characterContext, int time ) ;

void MGS00_JohnKnockdownAct( MGS00_CHARACTER *characterContext, int time ) ;

void MGS00_JohnAction18Act( MGS00_CHARACTER *characterContext, int time ) ;

void MGS00_JohnAction19Act( MGS00_CHARACTER *characterContext, int time ) ;

void MGS00_JohnKnockdownEnter( MGS00_CHARACTER *characterContext ) ;

void MGS00_JohnKnockdownExit( MGS00_CHARACTER *characterContext ) ;

void MGS00_JohnAction18Exit( MGS00_CHARACTER *characterContext ) ;

#endif
