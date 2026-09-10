/* Reading John's command table: which action a set of attack-attribute bits
   selects, and John's answer to the cross command the player just issued. */
#include "John_commands.h"
#include "John_combat.h"
#include "John_states.h"
#include "enemy_manager.h"

#include <math.h>
#include <stddef.h>

int MGS00_JohnSelectCommand(
	MGS00_JOHN_COMMAND_ENTRY const *entry, u_int mask )

{
	if( entry == NULL || mask == 0 ) return -1 ;
	while( entry->command >= 0 ){
		if( ( entry->mask & mask ) != 0 ) return entry->command ;
		entry++ ;
	}
	return -1 ;
}

u_int MGS00_JohnCommandMask(
	MGS00_JOHN_COMMAND_ENTRY const *entry )
{
	u_int mask ;

	mask = 0 ;
	if( entry != NULL ){
		if( entry->command < 0 ){
			mask = ~0U ;
		}else{
			do {
				mask |= entry->mask ;
				entry++ ;
			} while( entry->command >= 0 ) ;
			mask = ~mask ;
		}
	}
	return mask ;
}

void MGS00_JohnActionCommand( MGS00_JOHN *john )
{
	FVECTOR difference ;
	float lengthSquared ;
	float inverseLength ;
	int action ;
	int playerAction ;
	int timer ;

	john->linkTarget.direction =
		john->character.worldMatrix.row[ 2 ] ;
	difference.vx = MGS00_PlayerPosition->vx -
		john->character.worldMatrix.m[ 3 ][ 0 ] ;
	difference.vy = MGS00_PlayerPosition->vy -
		john->character.worldMatrix.m[ 3 ][ 1 ] ;
	difference.vz = MGS00_PlayerPosition->vz -
		john->character.worldMatrix.m[ 3 ][ 2 ] ;
	difference.vw = MGS00_PlayerPosition->vw -
		john->character.worldMatrix.m[ 3 ][ 3 ] ;
	if( !( fabsf( difference.vx ) < 1.0e-6F &&
		fabsf( difference.vy ) < 1.0e-6F &&
		fabsf( difference.vz ) < 1.0e-6F ) ){
		lengthSquared = difference.vx * difference.vx +
			difference.vy * difference.vy +
			difference.vz * difference.vz ;
		if( lengthSquared > 1.0e-12F ){
			inverseLength = 1.0F / sqrtf( lengthSquared ) ;
			john->linkTarget.direction.vx =
				difference.vx * inverseLength ;
			john->linkTarget.direction.vy =
				difference.vy * inverseLength ;
			john->linkTarget.direction.vz =
				difference.vz * inverseLength ;
			john->linkTarget.direction.vw =
				difference.vw * inverseLength ;
		}
	}

	MGS00_CharacterFaceDirection( 0.1F,
		&john->character, &john->linkTarget.direction ) ;
	john->character.applyMotionRoot = 0 ;
	john->actionCooldown = 25 ;

	timer = john->stateMachine.timers[ 1 ] + 5 ;
	john->stateMachine.timers[ 1 ] = timer ;
	if( timer < 250 ){
		if( MGS00_JohnQueueRandomSideFlag( john, 1 ) != 0 ){
			MGS00_StateMachineRequest( &john->stateMachine,
				MGS00_JOHN_STATE_ATTACK_09, MGS00_JOHN_ACTION_KNOCKDOWN_18, 1 ) ;
		}else{
			MGS00_StateMachineDecide( &john->stateMachine ) ;
		}
		return ;
	}

	playerAction = MGS00_EnemyManagerGetChangedAction() ;
	if( playerAction != 0 ){
		DBG_Printf( "PlCommand : %d (%d)\n",
			playerAction, ACT_TimerFrameCount ) ;
		if( ( u_int )( playerAction - 37 ) < 4 ){
			DBG_Printf( "PlCross : %d (%d)\n",
				playerAction - 37, ACT_TimerFrameCount ) ;
		}
	}

	switch( playerAction ){
	case 38:
		action = 31 ;
		break ;
	case 37:
	case 39:
		action = 29 ;
		break ;
	case 40:
		action = 30 ;
		break ;
	default:
		return ;
	}

	john->stateMachine.timers[ 1 ] = 0 ;
	MGS00_CharacterSetAction( &john->character, action, 1 ) ;
}
