/* John's locomotion actions and the exits that stop them. */
#include "John_movement.h"
#include "stage_math.h"
#include "John_combat.h"
#include "John_states.h"
#include "../../system/libgcl/libgcl.h"

#include <math.h>
#include <string.h>
#include "libsnd.h"

static u_int john_action_movement_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static int john_action_movement_round( float value )
{
	return ( int )lrintf( value ) ;
}

void MGS00_JohnAction04Act( MGS00_CHARACTER *characterContext,
	int time )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_DAMAGE	*status ;
	MGS00_DAMAGE_STATE		*damage ;
	int				motionNo ;
	int				selected ;
	int				value ;

	( void )time ;
	if( john->character.actionTime == 0 ){
		john->character.velocity.vx = 0.0F ;
		john->character.velocity.vy = 0.0F ;
		john->character.velocity.vz = 0.0F ;
		john->character.velocity.vw = 1.0F ;
		john->character.targetVelocity = john->character.velocity ;
		john->movementConfig.distance = 60.0F ;
		john->movementConfig.scale = 0.8F ;
		john->movementConfig.height = 0.4F ;
		john->movementConfig.weight = 0.8F ;
		john->movementConfig.minimumBlend = 0.05F ;
		john->movementConfig.maximumBlend = 0.14F ;
	}
	status = &john->damage ;
	if( ( status->state & 2 ) == 0 &&
		MGS00_JohnChooseReactionDirection( 0.4F, john, 0 ) != 0 ){
		MGS00_StateMachineRequest( &john->stateMachine, MGS00_JOHN_STATE_STEER, MGS00_JOHN_ACTION_STEER_MOVE, 1 ) ;
		return ;
	}
	if( ( john->stateMachine.raisedSignals & 2 ) != 0 ){
		MGS00_StateMachineRequest( &john->stateMachine, MGS00_JOHN_STATE_ATTACK_11, MGS00_JOHN_ACTION_KNOCKDOWN_18, 1 ) ;
		return ;
	}
	selected = MGS00_JohnSelectMovementMotion( john,
		&john->movementConfig, &motionNo ) ;
	if( john->character.motionNo[ 0 ] != motionNo ){
		if( selected != 0 ){
			MGS00_CharacterConfigureMotion( &john->character,
				motionNo, 1, 70, 0, 0, -1 ) ;
		}else{
			MGS00_CharacterConfigureMotion( &john->character,
				motionNo, 0, 30, 0, 0, -1 ) ;
		}
	}
	if( john->character.grounded != 0 ){
		john->character.rigGroundAdjust = 60.0F ;
	}
	damage = john->character.damage ;
	if( damage->current != 0 ) return ;
	value = ( int )( john_action_movement_random() % 10 ) + 10 ;
	if( value > damage->maximum ) value = damage->maximum ;
	damage->current = value ;
}

void MGS00_JohnAction20Act( MGS00_CHARACTER *characterContext,
	int time )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_DAMAGE_STATE	*damage ;
	int			motionNo ;
	int			selected ;
	int			value ;

	( void )time ;
	if( john->character.actionTime == 0 ){
		john->character.velocity.vx = 0.0F ;
		john->character.velocity.vy = 0.0F ;
		john->character.velocity.vz = 0.0F ;
		john->character.velocity.vw = 1.0F ;
		john->character.targetVelocity = john->character.velocity ;
		john->movementConfig.distance = 60.0F ;
		if( john->stateMachine.currentState == MGS00_JOHN_STATE_STEER_2 ){
			john->movementConfig.scale = 0.6F ;
			john->movementConfig.height = 0.4F ;
			john->movementConfig.weight = 0.6F ;
		}else{
			john->movementConfig.scale = 0.8F ;
			john->movementConfig.height = 0.6F ;
			john->movementConfig.weight = 0.8F ;
		}
		john->movementConfig.minimumBlend = 0.05F ;
		john->movementConfig.maximumBlend = 0.18F ;
	}
	selected = MGS00_JohnSelectMovementMotion( john,
		&john->movementConfig, &motionNo ) ;
	if( john->character.motionNo[ 0 ] != motionNo ){
		if( selected != 0 ){
			MGS00_CharacterConfigureMotion( &john->character,
				motionNo, 1, 70, 0, 0, -1 ) ;
		}else{
			MGS00_CharacterConfigureMotion( &john->character,
				motionNo, 0, 30, 0, 0, -1 ) ;
		}
	}
	if( john->character.grounded != 0 ){
		john->character.rigGroundAdjust = 60.0F ;
	}
	damage = john->character.damage ;
	if( damage->current != 0 ) return ;
	value = ( int )( john_action_movement_random() % 10 ) + 10 ;
	if( value > damage->maximum ) value = damage->maximum ;
	damage->current = value ;
}

void MGS00_JohnAction06Act( MGS00_CHARACTER *characterContext,
	int time )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_DAMAGE	*status ;
	MGS00_ENEMY_MOVEMENT		*values ;
	FVECTOR				target ;
	FVECTOR				difference ;
	float				distance ;
	float				minimumScale ;
	int				motionNo ;
	int				selected ;

	( void )time ;
	values = &john->tail.control ;
	if( john->character.actionTime == 0 ){
		john->movementConfig.distance = 60.0F ;
		john->movementConfig.scale = values->speed ;
		john->movementConfig.height = 0.2F ;
		john->movementConfig.weight = values->speed ;
		john->movementConfig.minimumBlend = 0.05F ;
		john->movementConfig.maximumBlend = 0.16F ;
	}

	status = &john->damage ;
	if( ( status->state & 2 ) == 0 ||
		( status->base.state.eventFlags & 0x10000000U ) == 0 ){
		MGS00_StateMachineDecide( &john->stateMachine ) ;
		return ;
	}
	if( ( u_short )john->character.actionState.phases[ 0 ] != 0 ){
		if( john->character.grounded != 0 ){
			john->character.rigGroundAdjust = 60.0F ;
		}
		return ;
	}

	target = values->target ;
	target.vy = john->character.worldMatrix.m[ 3 ][ 1 ] ;
	difference.vx = target.vx - john->character.worldMatrix.m[ 3 ][ 0 ] ;
	difference.vy = target.vy - john->character.worldMatrix.m[ 3 ][ 1 ] ;
	difference.vz = target.vz - john->character.worldMatrix.m[ 3 ][ 2 ] ;
	distance = MGS00_MathSqrtf( difference.vx * difference.vx +
		difference.vy * difference.vy +
		difference.vz * difference.vz ) ;
	if( values->distanceLimit1 > 0.0F && distance > values->distanceLimit1 ){
		john->stateMachine.signals |= 0x10 ;
	}
	if( values->distanceLimit0 > 0.0F && distance > values->distanceLimit0 ){
		john->stateMachine.signals |= 0x20 ;
	}

	if( distance < 2000.0F ){
		minimumScale = 0.5F ;
	}else if( distance < 4000.0F ){
		minimumScale = 0.7F ;
	}else{
		minimumScale = 0.0F ;
	}
	selected = MGS00_CharacterSetApproachVector( 4000.0F,
		values->stopDistance, minimumScale, 1.0F, &john->character,
		&values->target ) ;
	if( MGS00_JohnSelectMovementMotion( john,
		&john->movementConfig, &motionNo ) != 0 ){
		if( john->character.motionNo[ 0 ] != motionNo ){
			MGS00_CharacterConfigureMotion( &john->character,
				motionNo, 1, 70, 0, 0, -1 ) ;
		}
	}else if( john->character.motionNo[ 0 ] != motionNo ){
		MGS00_CharacterConfigureMotion( &john->character,
			motionNo, 0, 30, 0, 0, -1 ) ;
	}

	if( selected != 0 ){
		MGS00_CharacterConfigureMotion( &john->character,
			john->jointMap[ 0 ], 0, 30, 0, 0, -1 ) ;
		john->character.actionState.phases[ 0 ] = ( short )(
			( u_short )john->character.actionState.phases[ 0 ] + 1 ) ;
		john->character.actionState.phases[ 1 ] = 0 ;
		john->character.actionState.phases[ 2 ] = 0 ;
		john->character.actionState.phases[ 3 ] = 0 ;
		john->character.actionState.timers[ 0 ] = 0 ;
		john->character.actionState.timers[ 1 ] = 0 ;
		john->character.actionState.timers[ 2 ] = 0 ;
		john->character.actionState.timers[ 3 ] = 0 ;
	}
	if( john->character.grounded != 0 ){
		john->character.rigGroundAdjust = 60.0F ;
	}
}

void MGS00_JohnAction28Act( MGS00_CHARACTER *characterContext,
	int time )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_MOTION_CHANNEL	*motionState ;
	MGS00_MOTION				*motion ;
	FVECTOR					difference ;
	u_long64				modelState ;
	float					lengthSquared ;
	float					inverse ;
	float					remaining ;
	int					counter ;
	int					duration ;
	u_short					phase ;

	( void )time ;
	if( john->character.actionTime == 0 ){
		DBG_Printf( "JOHN: weapon cross first frame (%d) (%d)\n",
			john->debugId, ACT_TimerFrameCount ) ;
		motion = john->character.motion ;
		if( motion != NULL && motion->channels != NULL ){
			motionState = motion->channels ;
			remaining = motionState->totalTime - motionState->playTime * 3.0F ;
		}else{
			motionState = NULL ;
			remaining = 9999999.0F ;
		}
		if( remaining < 0.0F ) remaining = 0.0F ;
		duration = john_action_movement_round( remaining ) ;
		MGS00_CharacterConfigureMotion( &john->character,
			john->character.motionNo[ 0 ], 1, 0, 0, duration, -1 ) ;
		motion = john->character.motion ;
		if( motion != NULL && motion->channels != NULL ){
			motionState = motion->channels ;
			motionState->flags |= MGS00_MOTION_CHANNEL_HELD ;
		}
		COL_SetHitPriority( 0.99F,
			&john->character.collisionDamage, 102 ) ;
		COL_SetHitPriority( 0.99F,
			&john->character.collisionSensor, 102 ) ;
		COL_SetHitPriority( 0.99F,
			&john->character.collisionBody, 102 ) ;
		john->character.velocity.vx = 0.0F ;
		john->character.velocity.vy = 0.0F ;
		john->character.velocity.vz = 0.0F ;
		john->character.velocity.vw = 1.0F ;
		john->character.targetVelocity = john->character.velocity ;
		john->linkTarget.direction =
			john->character.worldMatrix.row[ 2 ] ;
		difference.vx = john->tail.messageVector1.vx -
			john->character.worldMatrix.m[ 3 ][ 0 ] ;
		difference.vy = john->tail.messageVector1.vy -
			john->character.worldMatrix.m[ 3 ][ 1 ] ;
		difference.vz = john->tail.messageVector1.vz -
			john->character.worldMatrix.m[ 3 ][ 2 ] ;
		difference.vw = john->tail.messageVector1.vw -
			john->character.worldMatrix.m[ 3 ][ 3 ] ;
		if( fabsf( difference.vx ) >= 1.0e-6F ||
			fabsf( difference.vy ) >= 1.0e-6F ||
			fabsf( difference.vz ) >= 1.0e-6F ){
			lengthSquared = difference.vx * difference.vx +
				difference.vy * difference.vy +
				difference.vz * difference.vz ;
			if( lengthSquared > 1.0e-12F ){
				inverse = 1.0F / MGS00_MathSqrtf( lengthSquared ) ;
				john->linkTarget.direction.vx = difference.vx * inverse ;
				john->linkTarget.direction.vy = difference.vy * inverse ;
				john->linkTarget.direction.vz = difference.vz * inverse ;
				john->linkTarget.direction.vw = difference.vw * inverse ;
			}
		}
	}

	MGS00_CharacterFaceDirection( 0.15F,
		&john->character, &john->linkTarget.direction ) ;
	phase = ( u_short )john->character.actionState.phases[ 0 ] ;
	if( phase == 0 ){
		counter = ( int )john->character.actionState.timers[ 0 ] + 5 ;
		john->character.actionState.timers[ 0 ] = ( u_int )counter ;
		if( counter < 30 || counter >= 35 ) return ;
		motion = john->character.motion ;
		if( motion != NULL && motion->channels != NULL ){
			motionState = motion->channels ;
			motionState->flags &= ~MGS00_MOTION_CHANNEL_HELD ;
			john->character.motionTransitionTime = 0 ;
			john->character.flags &= ~MGS00_CHAR_MOTION_TRANSITION ;
		}
		MGS00_CharacterConfigureMotion( &john->character,
			110, 1, 80, 0, 0, -1 ) ;
		john->character.actionState.phases[ 0 ] = 1 ;
		john->character.actionState.phases[ 1 ] = 0 ;
		john->character.actionState.phases[ 2 ] = 0 ;
		john->character.actionState.phases[ 3 ] = 0 ;
		john->character.actionState.timers[ 0 ] = 0 ;
		john->character.actionState.timers[ 1 ] = 0 ;
		john->character.actionState.timers[ 2 ] = 0 ;
		john->character.actionState.timers[ 3 ] = 0 ;
		return ;
	}
	if( phase != 1 ) return ;
	counter = ( int )john->character.actionState.timers[ 0 ] + 5 ;
	john->character.actionState.timers[ 0 ] = ( u_int )counter ;
	if( counter < 80 || counter >= 85 ) return ;
	modelState = john->modelEffect.attachmentFlags ;
	if( ( modelState & 6 ) == 6 ){
		MGS00_StateMachineDecide( &john->stateMachine ) ;
	}else{
		MGS00_StateMachineRequest( &john->stateMachine, MGS00_JOHN_STATE_ATTACK_COMBO, MGS00_JOHN_ACTION_KNOCKDOWN_19, 1 ) ;
	}
}

void MGS00_JohnAction36Act( MGS00_CHARACTER *characterContext,
	int time )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_DAMAGE	*status ;
	MGS00_ENEMY_MOVEMENT		*values ;
	FVECTOR				target ;
	FVECTOR				difference ;
	float				distance ;
	int				motionNo ;
	int				selected ;

	( void )time ;
	values = &john->tail.control ;
	if( john->character.actionTime == 0 ){
		john->movementConfig.distance = 60.0F ;
		john->movementConfig.scale = values->speed ;
		john->movementConfig.height = 0.2F ;
		john->movementConfig.weight = values->speed ;
		john->movementConfig.minimumBlend = 0.05F ;
		john->movementConfig.maximumBlend = 0.16F ;
	}

	status = &john->damage ;
	if( ( status->state & 2 ) == 0 ||
		( status->base.state.eventFlags & 0x10 ) != 0 ){
		MGS00_StateMachineDecide( &john->stateMachine ) ;
		return ;
	}
	if( ( u_short )john->character.actionState.phases[ 0 ] != 0 ){
		if( john->character.grounded != 0 ){
			john->character.rigGroundAdjust = 60.0F ;
		}
		return ;
	}

	switch( values->mode ){
	case 0:
		target = values->target ;
		break ;

	case 1:
		target.vx = values->target.vx + MGS00_PlayerPosition->vx ;
		target.vy = values->target.vy + MGS00_PlayerPosition->vy ;
		target.vz = values->target.vz + MGS00_PlayerPosition->vz ;
		target.vw = values->target.vw + MGS00_PlayerPosition->vw ;
		break ;

	case 2:
		target.vx = MGS00_PlayerMatrix->m[ 0 ][ 0 ] * values->target.vx +
			MGS00_PlayerMatrix->m[ 1 ][ 0 ] * values->target.vy +
			MGS00_PlayerMatrix->m[ 2 ][ 0 ] * values->target.vz ;
		target.vy = MGS00_PlayerMatrix->m[ 0 ][ 1 ] * values->target.vx +
			MGS00_PlayerMatrix->m[ 1 ][ 1 ] * values->target.vy +
			MGS00_PlayerMatrix->m[ 2 ][ 1 ] * values->target.vz ;
		target.vz = MGS00_PlayerMatrix->m[ 0 ][ 2 ] * values->target.vx +
			MGS00_PlayerMatrix->m[ 1 ][ 2 ] * values->target.vy +
			MGS00_PlayerMatrix->m[ 2 ][ 2 ] * values->target.vz ;
		target.vw = MGS00_PlayerMatrix->m[ 0 ][ 3 ] +
			MGS00_PlayerPosition->vw ;
		target.vx += MGS00_PlayerPosition->vx ;
		target.vy += MGS00_PlayerPosition->vy ;
		target.vz += MGS00_PlayerPosition->vz ;
		break ;

	default:
		MGS00_StateMachineDecide( &john->stateMachine ) ;
		return ;
	}

	target.vy = john->character.worldMatrix.m[ 3 ][ 1 ] ;
	difference.vx = target.vx - john->character.worldMatrix.m[ 3 ][ 0 ] ;
	difference.vy = target.vy - john->character.worldMatrix.m[ 3 ][ 1 ] ;
	difference.vz = target.vz - john->character.worldMatrix.m[ 3 ][ 2 ] ;
	distance = MGS00_MathSqrtf( difference.vx * difference.vx +
		difference.vy * difference.vy +
		difference.vz * difference.vz ) ;
	if( values->distanceLimit1 > 0.0F && distance > values->distanceLimit1 ){
		john->stateMachine.signals |= 0x10 ;
	}
	if( values->distanceLimit0 > 0.0F && distance > values->distanceLimit0 ){
		john->stateMachine.signals |= 0x20 ;
	}

	selected = MGS00_CharacterSetApproachVector( 2000.0F,
		values->stopDistance, 1.0F, 1.0F, &john->character, &target ) ;
	if( MGS00_JohnSelectMovementMotion( john,
		&john->movementConfig, &motionNo ) != 0 ){
		if( john->character.motionNo[ 0 ] != motionNo ){
			MGS00_CharacterConfigureMotion( &john->character,
				motionNo, 1, 70, 0, 0, -1 ) ;
		}
	}else if( john->character.motionNo[ 0 ] != motionNo ){
		MGS00_CharacterConfigureMotion( &john->character,
			motionNo, 0, 30, 0, 0, -1 ) ;
	}

	if( selected != 0 ){
		if( values->procedure > 0 ){
			GCL_ExecProc( ( u_int )values->procedure, NULL ) ;
		}
		MGS00_CharacterConfigureMotion( &john->character,
			john->jointMap[ 0 ], 0, 30, 0, 0, -1 ) ;
		john->character.actionState.phases[ 0 ] = ( short )(
			( u_short )john->character.actionState.phases[ 0 ] + 1 ) ;
		john->character.actionState.phases[ 1 ] = 0 ;
		john->character.actionState.phases[ 2 ] = 0 ;
		john->character.actionState.phases[ 3 ] = 0 ;
		john->character.actionState.timers[ 0 ] = 0 ;
		john->character.actionState.timers[ 1 ] = 0 ;
		john->character.actionState.timers[ 2 ] = 0 ;
		john->character.actionState.timers[ 3 ] = 0 ;
	}
	if( john->character.grounded != 0 ){
		john->character.rigGroundAdjust = 60.0F ;
	}
}

void MGS00_JohnAction04Exit( MGS00_CHARACTER *characterContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	if( john->character.motion != 0 ){
		MGS00_MotionSetSpeed( -1.0F, john->character.motion ) ;
	}
}

void MGS00_JohnAction06Exit( MGS00_CHARACTER *characterContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	if( john->character.motion != 0 ){
		MGS00_MotionSetSpeed( -1.0F, john->character.motion ) ;
	}
}

void MGS00_JohnAction20Exit( MGS00_CHARACTER *characterContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	if( john->character.motion != 0 ){
		MGS00_MotionSetSpeed( -1.0F, john->character.motion ) ;
	}
}
