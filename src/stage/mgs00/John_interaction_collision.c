#include "John_interaction.h"
#include "John_effects.h"
#include "player.h"
#include "../../system/libeft/libeft.h"

#include <stddef.h>
#include <string.h>
#include "John.h"

#define MGS00_JOHN_EFFECT_BUSY_MASK		6ULL
#define MGS00_JOHN_STATUS_ACTIVE		0x00000001U
/* Same value as John_interaction.c's macro of this name, but read off a
   different field there (eventFlags, not flags), so the two stay apart. */
#define MGS00_JOHN_STATUS_BUSY		0x70000000U
#define MGS00_JOHN_DAMAGE_PENDING_MASK	0x0000000eU
#define MGS00_JOHN_HIT_FLAG_MASK		0xfe03ffffU
#define MGS00_JOHN_HIT_FLAG_REACTION	0x01000000U
#define MGS00_JOHN_HIT_FLAG_CONTACT		0x00200000U
#define MGS00_JOHN_HIT_FLAG_SOURCE		0x02000000U
#define MGS00_JOHN_REACTION_STATE		MGS00_JOHN_STATE_CROSS
#define MGS00_JOHN_REACTION_ACTION		MGS00_JOHN_ACTION_EMPTY_02
#define MGS00_JOHN_HIT_SOURCE_TAG		7
#define MGS00_JOHN_CHAIN_COUNTER_LIMIT	16

int MGS00_JohnTryCollisionReaction( MGS00_JOHN *john,
	COL_OBJ *collision )
{
	MGS00_JOHN_DAMAGE		*status ;
	MGS00_STATE_MACHINE		*machine ;
	COL_HIT_PAYLOAD	payload ;
	COL_OBJ				*linkedCollision ;
	u_long64			linkedHandle ;
	u_long64			effectTag ;
	u_long64			modelState ;

	modelState = john->modelEffect.attachmentFlags ;
	if( ( modelState & MGS00_JOHN_EFFECT_BUSY_MASK ) != 0 ) return -2 ;

	status = &john->damage ;
	if( ( status->state & MGS00_JOHN_STATUS_ACTIVE ) == 0 ) return -2 ;
	if( ( status->base.state.flags & MGS00_JOHN_STATUS_BUSY ) != 0 ) return -2 ;
	if( status->base.state.current <= 0 ) return -2 ;
	if( john->character.groundLockA != 0 ) return -2 ;
	if( MGS00_JohnCheckPlayerInteraction( john ) == 1 ) return -2 ;

	if( collision != NULL &&
	    ( collision->flags & COL_FLAG_RESERVED_800000 ) != 0 &&
	    ( collision->flags & COL_FLAG_JOINED_ONESIDE ) != 0 &&
	    ( john->character.collisionDamage.flags &
		COL_FLAG_RESERVED_800000 ) != 0 ){
		DBG_Printf( "JOHN: converting damage to cross (%d) (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
		john->linkedTag = collision->handle ;
	}

	linkedHandle = john->linkedState ;
	if( linkedHandle == 0 ) linkedHandle = john->linkedTag ;
	if( linkedHandle == 0 &&
	    ( status->base.state.eventFlags & MGS00_JOHN_DAMAGE_PENDING_MASK ) == 0 ){
		return -2 ;
	}

	if( ( status->base.state.eventFlags & MGS00_JOHN_DAMAGE_PENDING_MASK ) != 0 ){
		if( ( status->base.state.eventFlags & 2U ) == 0 ) return 1 ;
		DBG_Printf( "JOHN: to order cross (%d) (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
		status->base.state.eventFlags &= ~MGS00_JOHN_DAMAGE_PENDING_MASK ;
		machine = &john->stateMachine ;
		if( machine->currentState == MGS00_JOHN_REACTION_STATE ) return 1 ;
		MGS00_StateMachineRequestException( machine,
			MGS00_JOHN_REACTION_STATE, MGS00_JOHN_REACTION_ACTION, 1 ) ;
		return 1 ;
	}

	DBG_Printf( "JOHN: preparing to send cross notification to opponent (%d), (%d)\n", john->debugId,
		ACT_TimerFrameCount ) ;
	if( COL_IsHandleValid( linkedHandle ) == 0 ) return -2 ;
	linkedCollision = COL_ResolveHandle( linkedHandle ) ;
	effectTag = linkedCollision->effectTag ;
	john->sourceTag = effectTag ;
	if( ( int )MGS00_PlayerWork->crossCount <
		MGS00_JOHN_CHAIN_COUNTER_LIMIT ){
		john->tail.messageVector0 = linkedCollision->contact_point ;
		if( ( linkedCollision->link_flags & COL_LINK_HAS_EYEPOS ) != 0 ){
			john->tail.messageVector1 = linkedCollision->traceMatrix.row[ 3 ] ;
		}else{
			john->tail.messageVector1 =
				linkedCollision->xform.row[ 3 ] ;
		}
		machine = &john->stateMachine ;
		if( machine->currentState == MGS00_JOHN_REACTION_STATE ) return 1 ;

		DBG_Printf( "JOHN: cross notification to opponent (%d), (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
		status->base.state.flags = ( status->base.state.flags &
			MGS00_JOHN_HIT_FLAG_MASK ) | MGS00_JOHN_HIT_FLAG_CONTACT ;
		payload.point = john->tail.messageVector0 ;
		payload.source =
			john->character.worldMatrix.row[ 3 ] ;
		payload.collision = &john->character.collisionDamage ;
		payload.sourceFlags = MGS00_JOHN_HIT_FLAG_SOURCE ;
		payload.hitFlags = MGS00_JOHN_HIT_FLAG_CONTACT ;
		if( COL_QueueHitCandidate( john->sourceTag,
			MGS00_JOHN_HIT_SOURCE_TAG,
			&john->character.fxTag,
			&payload,
			john->playerDistance ) == 0 ){
			return -2 ;
		}
		MGS00_StateMachineRequestException( machine,
			MGS00_JOHN_REACTION_STATE, MGS00_JOHN_REACTION_ACTION, 1 ) ;
		return 1 ;
	}

	status->base.state.flags = ( status->base.state.flags &
		MGS00_JOHN_HIT_FLAG_MASK ) | MGS00_JOHN_HIT_FLAG_REACTION ;
	john->actionCooldown = 0 ;
	DBG_Printf( "lost the push\n" ) ;
	return -2 ;
}
