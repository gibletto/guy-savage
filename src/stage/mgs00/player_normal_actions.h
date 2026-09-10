#ifndef __MGS00_PLAYER_NORMAL_ACTIONS_H__
#define __MGS00_PLAYER_NORMAL_ACTIONS_H__

#include "player.h"

void MGS00_PlayerBaseAction01Enter( MGS00_CHARACTER *character ) ;
void MGS00_PlayerJumpEnter( MGS00_CHARACTER *character ) ;
void MGS00_PlayerBaseAction03Enter( MGS00_CHARACTER *character ) ;
void MGS00_PlayerFormChangeEnter( MGS00_CHARACTER *character ) ;
void MGS00_PlayerBaseAction15Enter( MGS00_CHARACTER *character ) ;
void MGS00_PlayerBaseAction15Exit( MGS00_CHARACTER *character ) ;
void MGS00_PlayerMoveActionEnter( MGS00_CHARACTER *character ) ;
void MGS00_PlayerCombatActionEnter( MGS00_CHARACTER *character ) ;

void MGS00_PlayerBaseAction01Exit( MGS00_CHARACTER *character ) ;
void MGS00_PlayerJumpExit( MGS00_CHARACTER *character ) ;
void MGS00_PlayerBaseAction03Exit( MGS00_CHARACTER *character ) ;
void MGS00_PlayerFormChangeExit( MGS00_CHARACTER *character ) ;
void MGS00_PlayerMoveActionExit( MGS00_CHARACTER *character ) ;
void MGS00_PlayerCombatActionExit( MGS00_CHARACTER *character ) ;

void MGS00_PlayerBaseAction05Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerBaseAction06Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerBaseAction07Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerBaseAction08Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerBaseAction09Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerBaseAction10Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerBaseAction11Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerBaseAction12Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerBaseAction13Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerBaseAction14Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerBaseAction15Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerBaseAction16Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerDeathAct( MGS00_CHARACTER *character, int time ) ;

void MGS00_PlayerBaseAction01Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerJumpAct( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerBaseAction03Act( MGS00_CHARACTER *character, int time ) ;
void MGS00_PlayerWolfTransformAct( MGS00_CHARACTER *character, int time ) ;

#endif
