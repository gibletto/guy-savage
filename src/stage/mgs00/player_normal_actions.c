/* The normal form's whole moveset (player->combat.form == 0): the move and
   combat clusters, the jump and the change into the wolf form, every enter and
   exit they share, and the death action.  Ground locomotion (action 0) is the
   one exception, still in player.c with the state it reads. */
#include "pc_runtime.h"
#include "stage_math.h"
#include "player_normal_actions.h"
#include "frame_feedback_joint.h"
#include "frame_feedback_effects.h"
#include "John_reaction_effects.h"

#include "../../system/libsnd/libsnd.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libhzx/libhzx.h"
#include "../../game/game.h"

#include <string.h>
#include <math.h>

#include <stdio.h>
#include <stdlib.h>
#include "libmt.h"
#include "player.h"
#include "player_model_swap.h"
#include "../../game/camera.h"

static void player_native_new_damage_burst( MGS00_CHARACTER *character,
	float scale, FVECTOR *position, FVECTOR *direction )
{
	u_long handle ;

	handle = MGS00_NewJointBurst( scale, position, direction, 1 ) ;
	if( GS_Environment( "GS_TRACE_PLAYER_DAMAGE_BURST" ) != NULL ){
		fprintf( stderr,
			"[player-damage-burst] frame=%u action=%d action-time=%d "
			"counter=%u scale=%.9g model=%p position=%p direction=%p "
			"handle=%016llx\n",
			ACT_FrameCount, character->currentAction,
			character->actionTime, character->actionState.timers[ 0 ], scale,
			( void * )character->model, ( void * )position,
			( void * )direction, handle ) ;
	}
}

typedef union _MGS00_BASE_ACTION_RANDOM {
	u_int	bits ;
	float	value ;
} MGS00_BASE_ACTION_RANDOM ;

static float player_base_action_random( void )
{
	MGS00_BASE_ACTION_RANDOM random ;

	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	random.bits = ( random_seed & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static MGS00_MOTION_CHANNEL *player_base_action_channel(
	MGS00_CHARACTER const *character )
{
	MGS00_MOTION *motion ;

	motion = character->motion ;
	return motion == NULL ? NULL : motion->channels ;
}

static float player_base_action_play_time( MGS00_CHARACTER const *character )
{
	MGS00_MOTION_CHANNEL *channel ;

	channel = player_base_action_channel( character ) ;
	return channel == NULL ? 9999999.0F : channel->playTime ;
}

static void player_base_action_add_chain_ticks( MGS00_PLAYER const *player,
	u_int *timer, u_int step, u_int mask )
{
	u_int bits ;

	bits = ( player->inputState.pressed | player->inputState.released ) & mask ;
	while( bits != 0 ){
		if( ( bits & 1U ) != 0 ) *timer += step ;
		bits >>= 1 ;
	}
}

static void player_base_action_mark_motion_channels( MGS00_PLAYER *player )
{
	MGS00_MOTION *motion ;

	motion = player->character.motion ;
	if( motion != NULL && motion->channels != NULL )
		motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
	motion = player->modelSet.motion ;
	if( motion != NULL && motion->channels != NULL )
		motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
}

static void player_blade_effect_enable( u_long handle )

{
	MGS00_PLAYER_BLADE_EFFECT *effect ;

	effect = ( MGS00_PLAYER_BLADE_EFFECT * )ACT_ResolveHandle( handle ) ;
	if( effect == NULL ) return ;
	effect->flags |= 0x1001U ;
	effect->part->flags |= DG_PRIM2_INVISIBLE ;
}

void MGS00_PlayerBladeEffectDisable( u_long handle )

{
	MGS00_PLAYER_BLADE_EFFECT *effect ;
	int i ;

	effect = ( MGS00_PLAYER_BLADE_EFFECT * )ACT_ResolveHandle( handle ) ;
	if( effect == NULL ) return ;
	effect->flags = ( effect->flags & 0xefffU ) | 2U ;
	for( i = 32 ; i >= 0 ; i-- ) effect->samples[ i ] = 0.0F ;
}

static void player_effect_disable( u_long handle )

{
	MGS00_PLAYER_BLADE *effect ;

	effect = ( MGS00_PLAYER_BLADE * )ACT_ResolveHandle(
		handle ) ;
	if( effect == NULL ) return ;
	effect->flags = ( effect->flags & ~0x1000U ) | 2U ;
	memset( effect->samples, 0, sizeof( effect->samples ) ) ;
}

static void player_select_normal_effects( MGS00_PLAYER *player )

{
	MGS00_PlayerBladeEffectDisable( player->bladeEffect[ 0 ] ) ;
	MGS00_PlayerBladeEffectDisable( player->bladeEffect[ 1 ] ) ;
	MGS00_PlayerEnableEffect( player->effectHandle[ 0 ] ) ;
	MGS00_PlayerEnableEffect( player->effectHandle[ 1 ] ) ;
}

static void player_select_blade_effects( MGS00_PLAYER *player )

{
	player_blade_effect_enable( player->bladeEffect[ 0 ] ) ;
	player_blade_effect_enable( player->bladeEffect[ 1 ] ) ;
	player_effect_disable( player->effectHandle[ 0 ] ) ;
	player_effect_disable( player->effectHandle[ 1 ] ) ;
}

void MGS00_PlayerBaseAction01Enter(
	MGS00_CHARACTER *character )
{
	MGS00_PLAYER *player ;

	player = ( MGS00_PLAYER * )character ;
	character->groundLatch = 0 ;
	character->groundBlocked = 0 ;
	character->flags &= ~( MGS00_CHAR_AIRBORNE | MGS00_CHAR_JUMPING ) ;
	COL_SetSphereRadius( character->config->damageRadius * 2.0F,
		&character->collisionBody ) ;
	player->combat.comboCount = 0 ;
	player->combat.comboTime = 0 ;
}

void MGS00_PlayerJumpEnter(
	MGS00_CHARACTER *character )
{
	MGS00_PLAYER *player ;

	player = ( MGS00_PLAYER * )character ;
	player->combat.comboCount = 0 ;
	player->combat.comboTime = 0 ;
}

void MGS00_PlayerBaseAction03Enter(
	MGS00_CHARACTER *character )
{
	MGS00_PLAYER *player ;

	player = ( MGS00_PLAYER * )character ;
	player->stateFlags &= ~0x4000ULL ;
	player->combat.comboCount = 0 ;
	player->combat.comboTime = 0 ;
}

void MGS00_PlayerBaseAction15Enter(
	MGS00_CHARACTER *character )
{
	MGS00_PLAYER *player ;

	player = ( MGS00_PLAYER * )character ;
	player->crossCount++ ;
	player->crossTime = 300 ;
	player->stateFlags |= player->crossActionFlags & 0x30000ULL ;
}

void MGS00_PlayerMoveActionEnter(
	MGS00_CHARACTER *character )
{
	MGS00_PLAYER *player ;

	player = ( MGS00_PLAYER * )character ;
	player->stateFlags |= 0x100ULL ;
	player->stateFlags &= ~0x400ULL ;
	player->vibrationMotor[ 0 ] = 1 ;
	player->vibrationMotor[ 1 ] = 255 ;
	player->vibrationTime[ 0 ] = 25 ;
	player->vibrationTime[ 1 ] = 25 ;
	player->combat.comboCount = 0 ;
	player->combat.comboTime = 0 ;
	player->crossCount = 0 ;
	player->crossTime = 0 ;
	player->crossTag = 0 ;
}

void MGS00_PlayerCombatActionEnter(
	MGS00_CHARACTER *character )
{
	MGS00_PLAYER *player ;

	player = ( MGS00_PLAYER * )character ;
	player->stateFlags |= 0x300ULL ;
	player->stateFlags &= ~0x400ULL ;
	character->flags |= MGS00_CHAR_AUX_COLLISION ;
	player->vibrationMotor[ 0 ] = 1 ;
	player->vibrationMotor[ 1 ] = 255 ;
	player->vibrationTime[ 0 ] = 25 ;
	player->vibrationTime[ 1 ] = 25 ;
	player->combat.comboCount = 0 ;
	player->combat.comboTime = 0 ;
}

void MGS00_PlayerFormChangeEnter(
	MGS00_CHARACTER *character )
{
	MGS00_PLAYER *player ;

	player = ( MGS00_PLAYER * )character ;
	player->triggerCharge = 0 ;
	player->triggerCooldown = 0 ;
	player->combat.comboCount = 0 ;
	player->combat.comboTime = 0 ;
}

void MGS00_PlayerBaseAction01Exit(
	MGS00_CHARACTER *character )
{
	COL_SetSphereRadius( character->config->damageRadius,
		&character->collisionBody ) ;
}

void MGS00_PlayerJumpExit(
	MGS00_CHARACTER *character )
{
	character->flags &= ~MGS00_CHAR_RADIUS_LOCK ;
	character->gravity = MGS00_DefaultGravity ;
}

void MGS00_PlayerBaseAction03Exit(
	MGS00_CHARACTER *character )
{
	character->flags &= ~MGS00_CHAR_RADIUS_LOCK ;
	character->gravity = MGS00_DefaultGravity ;
}

void MGS00_PlayerFormChangeExit(
	MGS00_CHARACTER *character )
{
	MGS00_PLAYER *player ;

	player = ( MGS00_PLAYER * )character ;
	if( player->combat.form == 0 ){
		player_select_normal_effects( player ) ;
	}else{
		player_select_blade_effects( player ) ;
	}
}

void MGS00_PlayerBaseAction15Exit(
	MGS00_CHARACTER *character )
{
	MGS00_PLAYER *player ;

	player = ( MGS00_PLAYER * )character ;
	character->groundBlocked = 0 ;
	character->flags &= ~( MGS00_CHAR_JUMPING | MGS00_CHAR_LOW_GRAVITY ) ;
	character->gravity = MGS00_DefaultGravity ;
	COL_SetSphereRadius( character->config->damageRadius,
		&character->collisionBody ) ;
	player->bladeEffectSource[ 0 ] = 0.0F ;
	player->bladeEffectSource[ 1 ] = 0.0F ;
	player->stateFlags &= ~0x30000ULL ;
	character->collisionDamage.flags &= ~0x80000U ;
	player_select_normal_effects( player ) ;
	MGS00_PlayerResetMotionTransition( player ) ;
	player->damage.base.state.flags &= ~0x100U ;
}

void MGS00_PlayerMoveActionExit(
	MGS00_CHARACTER *character )
{
	MGS00_PLAYER *player ;

	player = ( MGS00_PLAYER * )character ;
	character->flags &= ~MGS00_CHAR_RADIUS_LOCK ;
	player->stateFlags &= ~0x303ULL ;
	character->gravity = MGS00_DefaultGravity ;
}

void MGS00_PlayerCombatActionExit(
	MGS00_CHARACTER *character )
{
	MGS00_PLAYER *player ;

	player = ( MGS00_PLAYER * )character ;
	character->flags &= ~( MGS00_CHAR_RADIUS_LOCK | MGS00_CHAR_AUX_COLLISION ) ;
	player->stateFlags &= ~0x303ULL ;
	character->gravity = MGS00_DefaultGravity ;
}

void MGS00_PlayerBaseAction05Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_MOTION_CHANNEL *motionState ;
	MGS00_BASE_ACTION_RANDOM random ;
	FVECTOR direction ;
	FVECTOR *position, *jointDirection ;
	float dot, playTime, effectScale, soundFrame ;
	int motionNo, crossed, complete ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		dot = character->worldMatrix.m[ 2 ][ 0 ] *
			character->knockbackDirection.vx +
			character->worldMatrix.m[ 2 ][ 1 ] *
			character->knockbackDirection.vy +
			character->worldMatrix.m[ 2 ][ 2 ] *
			character->knockbackDirection.vz ;
		direction = character->knockbackDirection ;
		if( dot <= 0.0F ){
			motionNo = 72 ;
			direction.vx = -direction.vx ;
			direction.vy = -direction.vy ;
			direction.vz = -direction.vz ;
		}else{
			motionNo = 73 ;
		}
		MGS00_PlayerSetMotion( player, motionNo, 1, 30, 0, 0,
			( u_long )-1 ) ;
		MGS00_PlayerSetMotionSpeed( player, 7.5F ) ;
		character->groundLatch = 0 ;
		character->groundBlocked = 0 ;
		character->flags &= ~( MGS00_CHAR_AIRBORNE | MGS00_CHAR_JUMPING ) ;
		MGS00_PlayerOrientToVector( 0.4F, player, &direction ) ;
		character->velocity.vx = 0.0F ;
		character->velocity.vy = 0.0F ;
		character->velocity.vz = 0.0F ;
		character->velocity.vw = 1.0F ;
		character->targetVelocity = character->velocity ;
		player->stateFlags |= 2ULL ;
		SD_Play3DObject( 0x1091,
			( void * )( size_t )character->daemonSlot, NULL,
			&character->worldMatrix.row[ 3 ], NULL ) ;
	}

	if( character->grounded != 0 ){
		motionState = character->motion == NULL ? NULL :
			character->motion->channels ;
		soundFrame = character->motionNo[ 0 ] == 72 ? 90.0F : 70.0F ;
		crossed = motionState == NULL ||
			( soundFrame <= motionState->playTime &&
			motionState->playTime < soundFrame + motionState->playTick ) ;
		if( crossed ){
			SD_Play3DObject( 0x0c102a,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->worldMatrix.row[ 3 ], NULL ) ;
		}
	}

	if( character->actionState.phases[ 0 ] == 0 ){
		if( character->actionState.timers[ 0 ] < 20U ){
			if( character->model == NULL ){
				position = NULL ;
				jointDirection = NULL ;
			}else{
				position = &character->model->worldMats[ 4 ].row[ 3 ] ;
				jointDirection = &character->model->worldMats[ 4 ].row[ 2 ] ;
			}
			random_seed = random_seed *
				MGS00_RANDOM_MULTIPLIER + 1 ;
			random.bits = ( random_seed &
				MGS00_RANDOM_MANTISSA ) |
				MGS00_RANDOM_ONE ;
			effectScale = ( random.value - 1.0F ) * 20.0F + 20.0F ;
			player_native_new_damage_burst( character, effectScale,
				position, jointDirection ) ;
		}
		character->actionState.timers[ 0 ] += 5 ;
	}

	motionState = character->motion == NULL ? NULL :
		character->motion->channels ;
	playTime = motionState == NULL ? 9999999.0F : motionState->playTime ;
	character->actionLock = playTime > 70.0F ;
	character->applyMotionRoot = 1 ;
	complete = motionState == NULL || ( motionState->flags & MGS00_MOTION_CHANNEL_ENDING ) != 0 ;
	if( complete ){
		character->actionLock = 1 ;
		character->flags |= MGS00_CHAR_ACTION_OVERRIDE ;
	}
	player->steerEnabled = 0 ;
}

void MGS00_PlayerBaseAction06Act( MGS00_CHARACTER *character,
	int time )
{
	( void )character ;
	( void )time ;
}

void MGS00_PlayerBaseAction07Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_MOTION_CHANNEL *motionState ;
	MGS00_BASE_ACTION_RANDOM random ;
	FVECTOR direction ;
	FVECTOR *position, *jointDirection ;
	float dot, playTime, effectScale, soundFrame ;
	int motionNo, crossed, complete ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		dot = character->worldMatrix.m[ 2 ][ 0 ] *
			character->knockbackDirection.vx +
			character->worldMatrix.m[ 2 ][ 1 ] *
			character->knockbackDirection.vy +
			character->worldMatrix.m[ 2 ][ 2 ] *
			character->knockbackDirection.vz ;
		direction = character->knockbackDirection ;
		if( dot <= 0.0F ){
			motionNo = 72 ;
			direction.vx = -direction.vx ;
			direction.vy = -direction.vy ;
			direction.vz = -direction.vz ;
		}else{
			motionNo = 73 ;
		}
		MGS00_PlayerSetMotion( player, motionNo, 1, 30, 0, 0,
			( u_long )-1 ) ;
		character->groundLatch = 0 ;
		character->groundBlocked = 0 ;
		character->flags &= ~( MGS00_CHAR_AIRBORNE | MGS00_CHAR_JUMPING ) ;
		MGS00_PlayerOrientToVector( 0.4F, player, &direction ) ;
		character->velocity.vx = 0.0F ;
		character->velocity.vy = 0.0F ;
		character->velocity.vz = 0.0F ;
		character->velocity.vw = 1.0F ;
		character->targetVelocity = character->velocity ;
		player->stateFlags |= 2ULL ;
		SD_Play3DObject( 0x1091,
			( void * )( size_t )character->daemonSlot, NULL,
			&character->worldMatrix.row[ 3 ], NULL ) ;
	}

	if( character->actionState.phases[ 0 ] == 0 ){
		if( character->actionState.timers[ 0 ] < 50U ){
			if( character->model == NULL ){
				position = NULL ;
				jointDirection = NULL ;
			}else{
				position = &character->model->worldMats[ 4 ].row[ 3 ] ;
				jointDirection = &character->model->worldMats[ 4 ].row[ 2 ] ;
			}
			random_seed = random_seed *
				MGS00_RANDOM_MULTIPLIER + 1 ;
			random.bits = ( random_seed &
				MGS00_RANDOM_MANTISSA ) |
				MGS00_RANDOM_ONE ;
			effectScale = ( random.value - 1.0F ) * 20.0F + 20.0F ;
			player_native_new_damage_burst( character, effectScale,
				position, jointDirection ) ;
		}
		character->actionState.timers[ 0 ] += 5 ;
	}

	if( character->grounded != 0 ){
		motionState = character->motion == NULL ? NULL :
			character->motion->channels ;
		soundFrame = character->motionNo[ 0 ] == 72 ? 90.0F : 70.0F ;
		crossed = motionState == NULL ||
			( soundFrame <= motionState->playTime &&
			motionState->playTime < soundFrame + motionState->playTick ) ;
		if( crossed ){
			SD_Play3DObject( 0x0c102a,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->worldMatrix.row[ 3 ], NULL ) ;
		}
	}

	motionState = character->motion == NULL ? NULL :
		character->motion->channels ;
	playTime = motionState == NULL ? 9999999.0F : motionState->playTime ;
	character->actionLock = playTime > 70.0F ;
	character->applyMotionRoot = 1 ;
	complete = motionState == NULL || ( motionState->flags & MGS00_MOTION_CHANNEL_ENDING ) != 0 ;
	if( complete ){
		character->actionLock = 1 ;
		character->flags |= MGS00_CHAR_ACTION_OVERRIDE ;
	}
	player->steerEnabled = 0 ;
}

void MGS00_PlayerBaseAction08Act( MGS00_CHARACTER *character,
	int time )
{
	( void )character ;
	( void )time ;
}

void MGS00_PlayerBaseAction09Act( MGS00_CHARACTER *character,
	int time )
{
	( void )character ;
	( void )time ;
}

void MGS00_PlayerBaseAction10Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BASE_ACTION_DATA const *data ;
	MGS00_MOTION_CHANNEL *channel ;
	FVECTOR direction ;
	FVECTOR *jointPosition, *jointDirection ;
	float dot, playTime, duration, limit ;
	u_int timer ;
	int phase, motionNo, contact ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->base ;
	if( character->actionTime == 0 ){
		direction.vx = character->knockbackDirection.vx * data->directionScale ;
		direction.vy = character->knockbackDirection.vy * data->directionScale ;
		direction.vz = character->knockbackDirection.vz * data->directionScale ;
		direction.vw = character->knockbackDirection.vw ;
		character->flags &= ~( MGS00_CHAR_AIRBORNE | MGS00_CHAR_JUMPING ) ;
		character->groundLatch = 0 ;
		character->groundBlocked = 0 ;
		character->targetVelocity.vx = direction.vx ;
		character->targetVelocity.vy = 0.0F ;
		character->targetVelocity.vz = direction.vz ;
		character->targetVelocity.vw = 1.0F ;
		character->initialVerticalSpeed = data->verticalSpeed ;
		character->verticalSpeed = data->verticalSpeed ;
		character->groundLockA = 1 ;
		character->verticalTime = 10.0F ;
		character->flags |= MGS00_CHAR_KNOCKED_BACK ;
		dot = character->worldMatrix.m[ 2 ][ 0 ] * direction.vx +
			character->worldMatrix.m[ 2 ][ 1 ] * direction.vy +
			character->worldMatrix.m[ 2 ][ 2 ] * direction.vz ;
		motionNo = 81 ;
		if( dot <= 0.0F ){
			motionNo = 80 ;
			direction.vx = -direction.vx ;
			direction.vy = -direction.vy ;
			direction.vz = -direction.vz ;
		}
		MGS00_PlayerSetMotion( player, motionNo, 1, 30, 0, 0,
			( u_long )-1 ) ;
		MGS00_PlayerOrientToVector( 1.0F, player, &direction ) ;
		player->stateFlags |= 2ULL ;
		SD_Play3DObject( 0x1091, ( void * )( size_t )character->daemonSlot,
			NULL, &character->origin, NULL ) ;
		if( character->model == NULL ){
			jointPosition = NULL ;
			jointDirection = NULL ;
		}else{
			jointPosition = &character->model->worldMats[ 4 ].row[ 3 ] ;
			jointDirection = &character->model->worldMats[ 4 ].row[ 2 ] ;
		}
		MGS00_NewJointBurst( player_base_action_random() * 20.0F + 20.0F,
			jointPosition, jointDirection, 1 ) ;
	}

	if( character->velocity.vx != 0.0F || character->velocity.vz != 0.0F ){
		direction = character->velocity ;
		direction.vy = 0.0F ;
		dot = direction.vx * direction.vx + direction.vz * direction.vz ;
		if( dot > 0.00000001F ){
			dot = 1.0F / sqrtf( dot ) ;
			direction.vx *= dot ; direction.vz *= dot ;
		}
		contact = MGS00_CharacterProbeDirection( 400.0F, character,
			&direction, character->grounded == 0 ) ;
		if( contact > 0 && character->groundDistance < 1000.0F &&
			character->verticalSpeed > 0.0F ){
			character->velocity.vx *= -0.3F ;
			character->velocity.vz *= -0.3F ;
			character->targetVelocity.vx = character->velocity.vx ;
			character->targetVelocity.vz = character->velocity.vz ;
			MGS00_PlayerSetMotion( player,
				character->motionNo[ 0 ] == 80 ? 385 : 386,
				1, 15, 0, 0, ( u_long )-1 ) ;
			MGS00_PlayerSetMotionSpeed( player, 10.0F ) ;
			SD_Play3DObject( 0x1091,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->origin, NULL ) ;
			SD_Play3DObject( 0x0e10de,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->origin, NULL ) ;
		}else if( contact > 0 ){
			character->velocity.vx = 0.0F ;
			character->velocity.vz = 0.0F ;
			character->targetVelocity.vx = 0.0F ;
			character->targetVelocity.vz = 0.0F ;
		}
	}

	phase = character->actionState.phases[ 0 ] ;
	playTime = player_base_action_play_time( character ) ;
	channel = player_base_action_channel( character ) ;
	if( phase == 0 ){
		if( character->grounded != 0 ){
			if( character->verticalSpeed <= 0.0F &&
				character->actionState.timers[ 0 ] == 0 ){
				SD_Play3DObject( 0x1025,
					( void * )( size_t )character->daemonSlot, NULL,
					&character->origin, NULL ) ;
				character->actionState.timers[ 0 ] += 5 ;
			}
			if( playTime >= 175.0F ){
				character->targetVelocity.vx *= 0.8F ;
				character->targetVelocity.vz *= 0.8F ;
			}
			motionNo = character->motionNo[ 0 ] ;
			if( motionNo == 88 || motionNo == 87 || motionNo == 390 ||
				motionNo == 391 ){
				MGS00_CharacterUpdateGroundModel( character ) ;
				character->actionState.phases[ 0 ] = 1 ;
				character->actionState.phases[ 1 ] = 0 ;
				character->actionState.phases[ 2 ] = 0 ;
				character->actionState.phases[ 3 ] = 0 ;
				character->actionState.timers[ 0 ] = 0 ;
				character->actionState.timers[ 1 ] = 0 ;
				character->actionState.timers[ 2 ] = 0 ;
				character->actionState.timers[ 3 ] = 0 ;
			}else if( playTime >= 100.0F ){
				MGS00_CharacterUpdateGroundModel( character ) ;
				if( channel == NULL || ( channel->flags & MGS00_MOTION_CHANNEL_ENDING ) != 0 ){
					if( motionNo == 80 || motionNo == 81 ){
						MGS00_PlayerSetMotion( player,
							motionNo == 80 ? 88 : 87, 0, 30, 0, 0,
							( u_long )-1 ) ;
					}else if( motionNo == 386 || motionNo == 385 ){
						MGS00_PlayerSetMotion( player,
							motionNo == 386 ? 391 : 390, 0, 30, 0, 0,
							( u_long )-1 ) ;
					}
				}
			}
		}
	}else if( phase == 1 ){
		if( character->grounded != 0 ){
			character->targetVelocity.vx *= 0.8F ;
			character->targetVelocity.vz *= 0.8F ;
			if( 100U <= character->actionState.timers[ 0 ] &&
				character->actionState.timers[ 0 ] < 105U ){
				character->groundLockA = 0 ;
				character->flags &= ~MGS00_CHAR_KNOCKED_BACK ;
			}
			if( character->actionState.timers[ 0 ] >= 50U ){
				player->damage.base.state.hitSuppressionTime = 10 ;
				player->damage.base.state.flags |= ( u_int )phase ;
			}
			MGS00_CharacterUpdateGroundModel( character ) ;
			duration = data->duration ;
			timer = character->actionState.timers[ 0 ] ;
			if( timer >= ( u_int )duration ){
				character->velocity.vx = 0.0F ;
				character->velocity.vy = 0.0F ;
				character->velocity.vz = 0.0F ;
				character->velocity.vw = 0.0F ;
				character->targetVelocity = character->velocity ;
				motionNo = character->motionNo[ 0 ] ;
				MGS00_PlayerSetMotion( player,
					( motionNo == 88 || motionNo == 87 || motionNo == 390 ) ?
					89 : 90, 0, 30, 0, 0, ( u_long )-1 ) ;
				character->actionState.phases[ 0 ] = 2 ;
				character->actionState.phases[ 1 ] = 0 ;
				character->actionState.phases[ 2 ] = 0 ;
				character->actionState.phases[ 3 ] = 0 ;
				character->actionState.timers[ 0 ] = 0 ;
				character->actionState.timers[ 1 ] = 0 ;
				character->actionState.timers[ 2 ] = 0 ;
				character->actionState.timers[ 3 ] = 0 ;
			}
			/* The knockdown recovers when the timer reaches the action's
			   duration.  Guarding the increment at duration-5 leaves it a
			   step short, so on level input the getup never fires; let it
			   reach the threshold and settle there. */
			limit = duration ;
			if( timer < ( u_int )limit ) character->actionState.timers[ 0 ] =
				timer + 5U ;
			player_base_action_add_chain_ticks( player,
				&character->actionState.timers[ 0 ], 5U, ( u_int )-1 ) ;
		}
	}else if( phase == 2 ){
		player->damage.base.state.hitSuppressionTime = 150 ;
		player->damage.base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
		if( channel == NULL || ( channel->flags & MGS00_MOTION_CHANNEL_ENDING ) != 0 ){
			character->groundLockA = 0 ;
			character->actionLock = 1 ;
			character->flags = ( character->flags | MGS00_CHAR_ACTION_OVERRIDE ) & ~MGS00_CHAR_KNOCKED_BACK ;
		}
	}

	motionNo = character->motionNo[ 0 ] ;
	if( motionNo == 89 || motionNo == 90 ){
		limit = character->wallRadius + 2.0F ;
		if( character->config->wallRadius < limit )
			limit = character->config->wallRadius ;
		if( limit < 0.0F ) character->flags &= ~MGS00_CHAR_RADIUS_LOCK ;
		else{
			character->wallRadius = limit ;
			character->flags |= MGS00_CHAR_RADIUS_LOCK ;
		}
	}else if( character->grounded == 0 ){
		character->wallRadius = character->groundDistanceRaw < 500.0F ?
			100.0F : 200.0F ;
		character->flags |= MGS00_CHAR_RADIUS_LOCK ;
	}
	player->steerEnabled = 0 ;
}

void MGS00_PlayerBaseAction11Act( MGS00_CHARACTER *character,
	int time )
{
	( void )character ;
	( void )time ;
}

void MGS00_PlayerBaseAction12Act( MGS00_CHARACTER *character,
	int time )
{
	( void )character ;
	( void )time ;
}

void MGS00_PlayerBaseAction13Act( MGS00_CHARACTER *character,
	int time )
{
	( void )character ;
	( void )time ;
}

void MGS00_PlayerBaseAction14Act( MGS00_CHARACTER *character,
	int time )
{
	( void )character ;
	( void )time ;
}

void MGS00_PlayerBaseAction15Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER			*player ;
	MGS00_MOTION_CHANNEL	*motionState ;
	FVECTOR				direction ;

	player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		player_blade_effect_enable( player->bladeEffect[ 0 ] ) ;
		player_blade_effect_enable( player->bladeEffect[ 1 ] ) ;
		DBG_Printf( "motion stopped (%d)\n",
			ACT_TimerFrameCount ) ;
		MGS00_PlayerSetMotionSpeed( player, 1.0F ) ;
		character->velocity.vx = 0.0F ;
		character->velocity.vy = 0.0F ;
		character->velocity.vz = 0.0F ;
		character->velocity.vw = 1.0F ;
		character->targetVelocity = character->velocity ;
		direction.vx = player->hitSourcePosition.vx - character->worldMatrix.m[ 3 ][ 0 ] ;
		direction.vy = player->hitSourcePosition.vy - character->worldMatrix.m[ 3 ][ 1 ] ;
		direction.vz = player->hitSourcePosition.vz - character->worldMatrix.m[ 3 ][ 2 ] ;
		direction.vw = player->hitSourcePosition.vw - character->worldMatrix.m[ 3 ][ 3 ] ;
		MGS00_PlayerOrientToVector( 0.3F, player, &direction ) ;
	}
	player->steerEnabled = 0 ;
	if( ( u_int )time < 121U ){
		motionState = character->motion == NULL ? NULL :
			character->motion->channels ;
		if( motionState != NULL && ( motionState->flags & MGS00_MOTION_CHANNEL_ENDING ) == 0 ) return ;
	}
	character->actionLock = 1 ;
	character->flags |= MGS00_CHAR_ACTION_OVERRIDE ;
}

void MGS00_PlayerBaseAction16Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_MOTION_CHANNEL *motionState ;
	float playTime ;

	( void )time ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( ( MGS00_PLAYER * )character, 383,
			1, 30, 0, 0, ( u_long )-1 ) ;
	}
	character->applyMotionRoot = character->grounded ;
	motionState = character->motion == NULL ? NULL :
		character->motion->channels ;
	playTime = motionState == NULL ? 9999999.0F : motionState->playTime ;
	if( playTime >= 200.0F ){
		character->actionLock = 1 ;
		character->flags |= MGS00_CHAR_ACTION_OVERRIDE ;
	}
}

void MGS00_PlayerDeathAct( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_MOTION_CHANNEL *channel ;
	MGS00_PLAYER_CHAIN *chain ;
	FVECTOR line[ 3 ], hit, direction, jointDirection, signalPosition ;
	FMATRIX rotation ;
	COL_POLY *polygon ;
	float length, playTime ;
	int i ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 74, 0, 30, 0, 0,
			( u_long )-1 ) ;
		character->flags &= ~( MGS00_CHAR_AIRBORNE | MGS00_CHAR_JUMPING ) ;
		character->collisionDamage.frame_flags = 8 ;
		character->groundLockB = 1 ;
		character->groundLatch = 0 ;
		character->groundBlocked = 0 ;
		character->velocity.vx = 0.0F ;
		character->velocity.vy = 0.0F ;
		character->velocity.vz = 0.0F ;
		character->velocity.vw = 0.0F ;
		character->targetVelocity = character->velocity ;
		player->bladeModel[ 0 ]->createFlags |= DG_EVMOBJ_INVISIBLE ;
		player->bladeModel[ 1 ]->createFlags |= DG_EVMOBJ_INVISIBLE ;
		character->wallRadius = 1000.0F ;
		character->flags |= MGS00_CHAR_RADIUS_LOCK ;
		SD_Play3DObject( 0x1092,
			( void * )( size_t )character->daemonSlot, NULL,
			&character->origin, NULL ) ;
		SD_Play3DObject( 0x1011,
			( void * )( size_t )character->daemonSlot, NULL,
			&character->origin, NULL ) ;

		for( i = 29 ; i > 0 ; i-- ){
			memset( &rotation, 0, sizeof( rotation ) ) ;
			rotation.m[ 0 ][ 0 ] = 1.0F ;
			rotation.m[ 1 ][ 1 ] = 1.0F ;
			rotation.m[ 2 ][ 2 ] = 1.0F ;
			rotation.m[ 3 ][ 3 ] = 1.0F ;
			MT_RotMatrixX( &rotation, &rotation,
				player_base_action_random() * 60.0F * 0.017453292F ) ;
			MT_RotMatrixY( &rotation, &rotation,
				( player_base_action_random() * 2.0F - 1.0F ) *
				90.0F * 0.017453292F ) ;
			line[ 0 ] = character->origin ;
			line[ 0 ].vy += 1000.0F ;
			direction = rotation.row[ 1 ] ;
			direction.vx *= -3000.0F ;
			direction.vy *= -3000.0F ;
			direction.vz *= -3000.0F ;
			line[ 1 ].vx = line[ 0 ].vx + direction.vx ;
			line[ 1 ].vy = line[ 0 ].vy + direction.vy ;
			line[ 1 ].vz = line[ 0 ].vz + direction.vz ;
			line[ 1 ].vw = line[ 0 ].vw + direction.vw ;
			line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
			line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
			line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
			line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
			polygon = COL_LineCheck( line, &hit, 0 ) ;
			if( polygon != NULL ){
				MGS00_NewBloodImpact( 400.0F, &hit, polygon, 180, 0,
					STR_Strcode( ( u_char const * )"blood_03_alp" ) ) ;
			}
		}
		player->vibrationMotor[ 0 ] = 1 ;
		player->vibrationMotor[ 1 ] = 112 ;
		player->vibrationTime[ 0 ] = 150 ;
		player->vibrationTime[ 1 ] = 150 ;
		GM_GameOverStart( &character->actor ) ;
	}

	if( character->actionState.phases[ 0 ] == 0 ){
		if( 15U <= character->actionState.timers[ 0 ] &&
			character->actionState.timers[ 0 ] < 20U ){
			jointDirection.vx = ( player_base_action_random() * 2.0F -
				1.0F ) * 0.5F ;
			jointDirection.vy = player_base_action_random() ;
			jointDirection.vz = ( player_base_action_random() * 2.0F -
				1.0F ) * 0.5F ;
			jointDirection.vw = 1.0F ;
			if( fabsf( jointDirection.vx ) >= 0.000001F ||
				fabsf( jointDirection.vy ) >= 0.000001F ||
				fabsf( jointDirection.vz ) >= 0.000001F ){
				length = sqrtf( jointDirection.vx * jointDirection.vx +
					jointDirection.vy * jointDirection.vy +
					jointDirection.vz * jointDirection.vz ) ;
				jointDirection.vx /= length ;
				jointDirection.vy /= length ;
				jointDirection.vz /= length ;
				jointDirection.vw /= length ;
			}
			MGS00_NewJohnAction11Debris(
				character->model == NULL ? NULL :
					&character->model->worldMats[ 4 ],
				character->model == NULL ? NULL : &character->model->worldMats[ 4 ].row[ 3 ],
				&jointDirection ) ;
			character->actionState.timers[ 0 ] = 0 ;
		}
		playTime = player_base_action_play_time( character ) ;
		if( playTime >= 400.0F )
			MGS00_CharacterUpdateGroundModel( character ) ;
		character->actionState.timers[ 0 ] += 5 ;
	}

	channel = player_base_action_channel( character ) ;
	playTime = player_base_action_play_time( character ) ;
	if( channel == NULL ||
		( 530.0F <= playTime && playTime < 530.0F + channel->playTick ) ){
		SD_Play3DObject( 0x10ab,
			( void * )( size_t )character->daemonSlot, NULL,
			&character->origin, NULL ) ;
	}
	if( channel == NULL ||
		( 800.0F <= playTime && playTime < 800.0F + channel->playTick ) ){
		SD_Play3DObject( 0x1025,
			( void * )( size_t )character->daemonSlot, NULL,
			&character->origin, NULL ) ;
	}
	character->applyMotionRoot = 1 ;
	if( channel == NULL || ( channel->flags & MGS00_MOTION_CHANNEL_ENDING ) != 0 ){
		player_base_action_mark_motion_channels( player ) ;
		GM_GameOverEnd( &character->actor ) ;
	}
	signalPosition = character->origin ;
	signalPosition.vw = 500.0F ;
	ACT_SignalActor( player->oozeBlood[ 0 ], 1,
		ACT_SignalData( &signalPosition ) ) ;
	chain = character->playerChain ;
	chain->flags |= 2U ;
	DBG_Printf( "Game over. Please restart.\n" ) ;
}

typedef char MGS00_PLAYER_ACTION_MOTION_STATE_time_check[
	__builtin_offsetof( MGS00_MOTION_CHANNEL, playTime ) ==
	0x28 + 4 * sizeof( void * ) ? 1 : -1 ] ;

#define MGS00_PLAYER_BUTTON_JUMP		0x00000002
#define MGS00_PLAYER_MOTION_JUMP_START	330
#define MGS00_PLAYER_MOTION_JUMP_RISE	331
#define MGS00_PLAYER_MOTION_JUMP_FALL	332
#define MGS00_PLAYER_MOTION_JUMP_LAND	333
#define MGS00_PLAYER_MOTION_JUMP_HARD_LAND	334
#define MGS00_PLAYER_ACTION_DONE		99

#define MGS00_PLAYER_FLAG_AIRBORNE		0x00000040
#define MGS00_PLAYER_FLAG_ACTION_LOCK		0x00002000
#define MGS00_PLAYER_FLAG_HARD_LAND		0x00200000
#define MGS00_PLAYER_CHAIN_JUMP		0x00000080
#define MGS00_PLAYER_STATE_LANDED		0x00001000ULL

static void player_action_clear_jump_state( MGS00_CHARACTER *character )
{
	character->secondaryActionState.phases[ 3 ] = 0 ;
	character->secondaryActionState.phases[ 2 ] = 0 ;
	character->secondaryActionState.phases[ 1 ] = 0 ;
	character->secondaryActionState.timers[ 3 ] = 0 ;
	character->secondaryActionState.timers[ 2 ] = 0 ;
	character->secondaryActionState.timers[ 1 ] = 0 ;
	character->secondaryActionState.timers[ 0 ] = 0 ;
}

static void player_action_clear_fall_state( MGS00_CHARACTER *character )
{
	character->actionState.phases[ 3 ] = 0 ;
	character->actionState.phases[ 2 ] = 0 ;
	character->actionState.phases[ 1 ] = 0 ;
	character->actionState.timers[ 3 ] = 0 ;
	character->actionState.timers[ 2 ] = 0 ;
	character->actionState.timers[ 1 ] = 0 ;
	character->actionState.timers[ 0 ] = 0 ;
}

static void player_action_clear_motion_vector( MGS00_CHARACTER *character )
{
	character->velocity.vx = 0.0F ;
	character->velocity.vy = 0.0F ;
	character->velocity.vz = 0.0F ;
	character->velocity.vw = 1.0F ;
	character->targetVelocity.vx = 0.0F ;
	character->targetVelocity.vy = 0.0F ;
	character->targetVelocity.vz = 0.0F ;
	character->targetVelocity.vw = 1.0F ;
}

static int player_action_motion_complete( MGS00_CHARACTER const *character )
{
	MGS00_MOTION_CHANNEL const *state ;

	if( character->motion == NULL ) return 1 ;
	state = character->motion->channels ;
	return ( state->flags & 4U ) != 0 ;
}

static int player_action_motion_crossed( MGS00_CHARACTER const *character,
	float frame )
{
	MGS00_MOTION_CHANNEL const *state ;

	if( character->motion == NULL ){
		return 1 ;
	}
	state = character->motion->channels ;
	return frame <= state->playTime &&
		state->playTime < frame + state->playTick ;
}

static float player_action_motion_time( MGS00_CHARACTER const *character )
{
	MGS00_MOTION_CHANNEL const *state ;

	if( character->motion == NULL ) return 9999999.0F ;
	state = character->motion->channels ;
	return state->playTime ;
}

static int player_action_input_complete( MGS00_CHARACTER const *character )
{
	if( character->motion == NULL ) return 1 ;
	return ( character->motion->channels->flags & MGS00_MOTION_CHANNEL_ENDING ) != 0 ;
}

static void player_action_scale_to_motion( FVECTOR *vector,
	FVECTOR const *step )
{
	float lengthSquared, length, scale ;

	length = sqrtf( step->vx * step->vx + step->vy * step->vy +
		step->vz * step->vz ) ;
	if( length <= 0.0F ){
		vector->vx = 0.0F ;
		vector->vy = 0.0F ;
		vector->vz = 0.0F ;
		vector->vw = 1.0F ;
		return ;
	}
	lengthSquared = vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
	scale = length / sqrtf( lengthSquared ) ;
	vector->vx *= scale ;
	vector->vy *= scale ;
	vector->vz *= scale ;
	vector->vw *= scale ;
}

static void player_action_scale_length_unchecked( FVECTOR *vector,
	float length )
{
	float lengthSquared, inverse ;

	lengthSquared = vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;

	if( vector->vx == 0.0F && vector->vy == 0.0F &&
		vector->vz == 0.0F && vector->vw == 0.0F ){
		return ;
	}
	inverse = length / sqrtf( lengthSquared ) ;
	vector->vx *= inverse ;
	vector->vy *= inverse ;
	vector->vz *= inverse ;
	vector->vw *= inverse ;
}

void MGS00_PlayerBaseAction01Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER	*player ;
	float		dot ;
	int		action ;

	player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		if( character->currentAction == character->previousAction ||
		    player->chainAttached != 0 ){
			dot = player->dashDirection.vx * character->worldMatrix.m[ 2 ][ 0 ] +
				player->dashDirection.vy * character->worldMatrix.m[ 2 ][ 1 ] +
				player->dashDirection.vz * character->worldMatrix.m[ 2 ][ 2 ] ;
			if( fabsf( dot ) >= 0.707F ){
				action = dot >= 0.0F ? 16 : 17 ;
			}else{
				dot = player->dashDirection.vx * character->worldMatrix.m[ 0 ][ 0 ] +
					player->dashDirection.vy * character->worldMatrix.m[ 0 ][ 1 ] +
					player->dashDirection.vz * character->worldMatrix.m[ 0 ][ 2 ] ;
				action = dot >= 0.0F ? 14 : 15 ;
			}
		}else{
			MGS00_PlayerOrientToVector( 0.5F, player, &player->dashDirection ) ;
			character->orientDirection = player->dashDirection ;
			action = 16 ;
		}
		MGS00_PlayerSetMotion( player, action, 1, 30, 0, 0,
			( u_long )-1 ) ;
		MGS00_CharacterBlendMotionInput( character, &player->dashDirection,
			NULL, 0.1F, 1.0F ) ;
		SD_Play( 0x1020 ) ;
	}else{
		player_action_scale_to_motion( &character->targetVelocity,
			&character->motion->step ) ;
	}
	if( ( u_int )( time - 21 ) < 59U ) player->stateFlags |= 0x2000ULL ;
	if( ( u_int )time < 80U ) character->flags |= 0x00020000U ;
	if( character->actionState.phases[ 0 ] == 0 && player_action_input_complete(
		character ) ){
		character->actionLock = 1 ;
		character->flags |= MGS00_CHAR_ACTION_OVERRIDE ;
	}
}

void MGS00_PlayerJumpAct( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER			*player ;
	MGS00_PLAYER_ACTION_DATA const *data ;
	FVECTOR				*direction ;
	float				dot ;
	float				landingHeight ;
	short				motionNo ;
	int				active, finished ;

	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->jump ;
	direction = &character->moveDirection ;
	active = 1 ;
	if( character->actionTime == 0 ){
		if( character->groundLockA == 0 && character->groundLatch == 0 &&
		    character->groundBlocked == 0 && character->groundLockB == 0 ){
			character->initialVerticalSpeed = data->initialVerticalSpeed ;
			character->verticalSpeed = data->initialVerticalSpeed ;
			character->flags |= MGS00_CHAR_JUMPING ;
			character->groundBlocked = 1 ;
		}
		MGS00_PlayerSetMotion( player, MGS00_PLAYER_MOTION_JUMP_START,
			0, 0, 0, 0, ( u_long )-1 ) ;
		if( character->moveInputNeutral == 0 ){
			MGS00_CharacterBlendMotionInput( character, direction, NULL,
				data->inputScale, 0.6F ) ;
		}
		SD_Play( 0x1074 ) ;
	}else if( character->actionState.phases[ 0 ] == 0 ){
		if( ( character->input->releasedButtons &
			MGS00_PLAYER_BUTTON_JUMP ) != 0 ||
		    character->verticalSpeed <= 0.0F ){
			character->actionState.phases[ 0 ] = 1 ;
			player_action_clear_fall_state( character ) ;
		}else if( ( character->input->currentButtons &
			MGS00_PLAYER_BUTTON_JUMP ) != 0 &&
			character->initialVerticalSpeed < data->maximumVerticalSpeed ){
			character->initialVerticalSpeed += data->verticalSpeedStep ;
			if( character->initialVerticalSpeed > data->maximumVerticalSpeed ){
				character->initialVerticalSpeed = data->maximumVerticalSpeed ;
			}
			character->verticalSpeed += data->verticalSpeedStep ;
			if( character->verticalSpeed > data->maximumVerticalSpeed ){
				character->verticalSpeed = data->maximumVerticalSpeed ;
			}
		}
	}

	character->playerChain->flags |= MGS00_PLAYER_CHAIN_JUMP ;

	switch( character->secondaryActionState.phases[ 0 ] ){
	case 0:
		if( 20.0F <= player_action_motion_time( character ) ){
			MGS00_PlayerSetMotion( player,
				MGS00_PLAYER_MOTION_JUMP_RISE, 0, 30, 0, 0,
				( u_long )-1 ) ;
			character->secondaryActionState.phases[ 0 ] = 1 ;
			player_action_clear_jump_state( character ) ;
		}
		break ;

	case 1:
		if( !( character->verticalSpeed < 300.0F ) ) break ;
		MGS00_PlayerSetMotion( player, MGS00_PLAYER_MOTION_JUMP_FALL,
			0, 30, 0, 0, ( u_long )-1 ) ;
		character->secondaryActionState.phases[ 0 ] = 2 ;
		player_action_clear_jump_state( character ) ;
		break ;

	case 2:
		if( character->verticalSpeed < 50.0F &&
			character->groundDistance <= 0.0F ){
			MGS00_PlayerSetMotion( player, 0, 0, 1, 0, 0,
				( u_long )-1 ) ;
			character->secondaryActionState.phases[ 0 ] = MGS00_PLAYER_ACTION_DONE ;
			player_action_clear_jump_state( character ) ;
			landingHeight = MGS00_MotionGetBaseHeight( character->motion,
				MGS00_PLAYER_MOTION_JUMP_LAND ) -
				MGS00_MotionGetBaseHeight( character->motion, 0 ) ;
			character->worldMatrix.m[ 3 ][ 1 ] -= landingHeight ;
			if( character->model != NULL ){
				character->modelMatrix.m[ 3 ][ 0 ] =
					character->worldMatrix.m[ 3 ][ 0 ] ;
				character->modelMatrix.m[ 3 ][ 1 ] =
					character->worldMatrix.m[ 3 ][ 1 ] ;
				character->modelMatrix.m[ 3 ][ 2 ] =
					character->worldMatrix.m[ 3 ][ 2 ] ;
				character->modelMatrix.m[ 3 ][ 3 ] =
					character->worldMatrix.m[ 3 ][ 3 ] ;
				character->model->local = character->modelMatrix ;
				MGS00_MotionSync( character->motion, character->model ) ;
			}
			SD_Play3DObject( 0x101a,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->worldMatrix.row[ 3 ], NULL ) ;
			break ;
		}
		if( player_action_input_complete( character ) ){
			MGS00_PlayerSetMotion( player, MGS00_PLAYER_MOTION_JUMP_LAND,
				0, 30, 0, 0, ( u_long )-1 ) ;
			character->secondaryActionState.phases[ 0 ] = 3 ;
			player_action_clear_jump_state( character ) ;
		}
		break ;

	case 3:
		if( !( character->verticalSpeed <= 0.0F ) ) break ;
		if( ( u_int )time >= 200U ){
			if( character->groundDistance < 400.0F ){
				MGS00_PlayerSetMotion( player,
					MGS00_PLAYER_MOTION_JUMP_HARD_LAND, 0, 30, 0,
					0, ( u_long )-1 ) ;
				MGS00_PlayerSetMotionSpeed( player, 10.0F ) ;
				character->wallRadius = 300.0F ;
				character->secondaryActionState.phases[ 0 ] = 4 ;
				character->flags = ( character->flags &
					~MGS00_PLAYER_FLAG_AIRBORNE ) |
					MGS00_PLAYER_FLAG_HARD_LAND ;
				player_action_clear_jump_state( character ) ;
				character->groundBlocked = 0 ;
			}
			break ;
		}
		if( character->groundDistance != 0.0F ) break ;
		MGS00_PlayerSetMotion( player, 0, 0, 1, 0, 0,
			( u_long )-1 ) ;
		character->secondaryActionState.phases[ 0 ] = MGS00_PLAYER_ACTION_DONE ;
		player_action_clear_jump_state( character ) ;
		landingHeight = MGS00_MotionGetBaseHeight( character->motion,
			MGS00_PLAYER_MOTION_JUMP_LAND ) -
			MGS00_MotionGetBaseHeight( character->motion, 0 ) ;
		character->worldMatrix.m[ 3 ][ 1 ] -= landingHeight ;
		if( character->model != NULL ){
			character->modelMatrix.m[ 3 ][ 0 ] =
				character->worldMatrix.m[ 3 ][ 0 ] ;
			character->modelMatrix.m[ 3 ][ 1 ] =
				character->worldMatrix.m[ 3 ][ 1 ] ;
			character->modelMatrix.m[ 3 ][ 2 ] =
				character->worldMatrix.m[ 3 ][ 2 ] ;
			character->modelMatrix.m[ 3 ][ 3 ] =
				character->worldMatrix.m[ 3 ][ 3 ] ;
			character->model->local = character->modelMatrix ;
			MGS00_MotionSync( character->motion, character->model ) ;
		}
		SD_Play3DObject( 0x101a, ( void * )( size_t )character->daemonSlot,
			NULL, &character->worldMatrix.row[ 3 ], NULL ) ;
		break ;

	case 4:
		active = 0 ;
		player->stateFlags |= MGS00_PLAYER_STATE_LANDED ;
		if( character->grounded != 0 ){
			SD_Play3DObject( 0x101a,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->worldMatrix.row[ 3 ], NULL ) ;
			character->secondaryActionState.phases[ 0 ] = MGS00_PLAYER_ACTION_DONE ;
			player_action_clear_jump_state( character ) ;
		}
		break ;

	default:
		active = 0 ;
		player->stateFlags |= MGS00_PLAYER_STATE_LANDED ;
		if( character->verticalSpeed <= 0.0F &&
			character->groundDistance == 0.0F ){
			motionNo = character->motionNo[ 0 ] ;
			finished = ( u_int )time < 200U || motionNo == 0 ||
				player_action_input_complete( character ) ;
			if( finished ){
				character->groundBlocked = 0 ;
				character->actionLock = 1 ;
				character->flags = ( character->flags &
					~MGS00_PLAYER_FLAG_AIRBORNE ) |
					MGS00_PLAYER_FLAG_ACTION_LOCK ;
				player_action_clear_motion_vector( character ) ;
			}
		}
		break ;
	}

	motionNo = character->motionNo[ 0 ] ;
	if( motionNo != MGS00_PLAYER_MOTION_JUMP_HARD_LAND &&
		character->verticalSpeed <= 0.0F &&
		character->groundDistance == 0.0F ){
		character->flags &= ~MGS00_PLAYER_FLAG_AIRBORNE ;
		player->stateFlags |= MGS00_PLAYER_STATE_LANDED ;
		character->groundBlocked = 0 ;
		if( character->moveInputNeutral == 0 ){
			MGS00_PlayerSetMotion( player, 0, 0, 1, 0, 0,
				( u_long )-1 ) ;
			character->actionLock = 1 ;
			character->flags |= MGS00_PLAYER_FLAG_ACTION_LOCK ;
			player_action_clear_motion_vector( character ) ;
		}
	}
	if( active != 0 && character->moveInputNeutral == 0 ){
		dot = character->worldMatrix.m[ 2 ][ 0 ] * direction->vx +
			character->worldMatrix.m[ 2 ][ 1 ] * direction->vy +
			character->worldMatrix.m[ 2 ][ 2 ] * direction->vz ;
		MGS00_CharacterBlendMotionInput( character, direction, NULL,
			data->inputScale, dot > 0.707F ? 0.03F : 0.01F ) ;
	}else{
		MGS00_CharacterBlendMotionInput( character, direction, NULL,
			0.0F, 0.1F ) ;
	}
	( void )time ;
}

void MGS00_PlayerBaseAction03Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER	*player ;
	int		active ;

	player = ( MGS00_PLAYER * )character ;
	active = 1 ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, MGS00_PLAYER_MOTION_JUMP_FALL,
			0, 30, 0, 0,
			( u_long )-1 ) ;
		if( character->config->moveScale <= 0.0F ){
			character->targetVelocity.vx = 0.0F ;
			character->targetVelocity.vy = 0.0F ;
			character->targetVelocity.vz = 0.0F ;
			character->targetVelocity.vw = 1.0F ;
		}else{
			player_action_scale_length_unchecked( &character->targetVelocity,
				character->config->moveScale ) ;
		}
	}
	switch( character->actionState.phases[ 0 ] ){
	case 0:
		if( player_action_input_complete( character ) ){
			MGS00_PlayerSetMotion( player, MGS00_PLAYER_MOTION_JUMP_LAND,
				0, 30, 0, 0, ( u_long )-1 ) ;
			character->actionState.phases[ 0 ] = 1 ;
			player_action_clear_fall_state( character ) ;
			break ;
		}
		if( !( character->groundDistance < 1000.0F ) ) break ;
		if( ( u_int )time < 100U ){
			MGS00_PlayerSetMotion( player, 0, 0, 30, 0, 0,
				( u_long )-1 ) ;
			character->actionState.phases[ 0 ] = MGS00_PLAYER_ACTION_DONE ;
		}else{
			MGS00_PlayerSetMotion( player,
				MGS00_PLAYER_MOTION_JUMP_HARD_LAND, 0, 30, 0, 0,
				( u_long )-1 ) ;
			MGS00_PlayerSetMotionSpeed( player, 10.0F ) ;
			character->wallRadius = 300.0F ;
			character->flags |= MGS00_PLAYER_FLAG_HARD_LAND ;
			character->actionState.phases[ 0 ] = MGS00_PLAYER_ACTION_DONE ;
		}
		player_action_clear_fall_state( character ) ;
		break ;

	case 1:
		if( !( character->groundDistance < 1000.0F ) ) break ;
		if( ( u_int )time < 100U ){
			MGS00_PlayerSetMotion( player, 0, 0, 30, 0, 0,
				( u_long )-1 ) ;
			character->actionState.phases[ 0 ] = MGS00_PLAYER_ACTION_DONE ;
		}else{
			MGS00_PlayerSetMotion( player,
				MGS00_PLAYER_MOTION_JUMP_HARD_LAND, 0, 30, 0, 0,
				( u_long )-1 ) ;
			MGS00_PlayerSetMotionSpeed( player, 10.0F ) ;
			character->wallRadius = 300.0F ;
			character->flags |= MGS00_PLAYER_FLAG_HARD_LAND ;
			character->actionState.phases[ 0 ] = 2 ;
		}
		player_action_clear_fall_state( character ) ;
		break ;

	case 2:
		active = 0 ;
		player->stateFlags |= MGS00_PLAYER_STATE_LANDED ;
		if( character->grounded != 0 ){
			SD_Play3DObject( 0x101a,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->worldMatrix.row[ 3 ], NULL ) ;
			character->actionState.phases[ 0 ] = MGS00_PLAYER_ACTION_DONE ;
			player_action_clear_fall_state( character ) ;
		}
		break ;

	default:
		active = 0 ;
		player->stateFlags |= MGS00_PLAYER_STATE_LANDED ;
		if( character->groundDistance == 0.0F ){
			if( character->motionNo[ 0 ] ==
				MGS00_PLAYER_MOTION_JUMP_HARD_LAND ||
				character->moveInputNeutral != 0 ){
				if( character->motionNo[ 0 ] == 0 ||
					player_action_input_complete( character ) ){
					character->actionLock = 1 ;
					character->flags |= MGS00_PLAYER_FLAG_ACTION_LOCK ;
					player_action_clear_motion_vector( character ) ;
				}
			}else{
				character->actionLock = 1 ;
				character->flags |= MGS00_PLAYER_FLAG_ACTION_LOCK ;
				player_action_clear_motion_vector( character ) ;
			}
			if( character->motionNo[ 0 ] !=
				MGS00_PLAYER_MOTION_JUMP_HARD_LAND ){
				SD_Play3DObject( 0x101a,
					( void * )( size_t )character->daemonSlot, NULL,
					&character->worldMatrix.row[ 3 ], NULL ) ;
			}
		}
		break ;
	}
	if( active != 0 && character->moveInputNeutral == 0 ){
		float dot ;

		dot = character->worldMatrix.m[ 2 ][ 0 ] *
			character->moveDirection.vx +
			character->worldMatrix.m[ 2 ][ 1 ] *
			character->moveDirection.vy +
			character->worldMatrix.m[ 2 ][ 2 ] *
			character->moveDirection.vz ;
		MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
			NULL, character->moveSpeed,
			dot > 0.707F ? 0.03F : 0.01F ) ;
	}else{
		MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
			NULL, 0.0F, 0.1F ) ;
	}
}

void MGS00_PlayerWolfTransformAct( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER	*player ;
	FVECTOR		target0, target1 ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		character->flags &= ~( MGS00_CHAR_AIRBORNE | MGS00_CHAR_JUMPING | MGS00_CHAR_KNOCKED_BACK ) ;
		character->groundLatch = 0 ;
		character->groundBlocked = 0 ;
		character->groundLockA = 0 ;
		MGS00_PlayerSetMotion( player, 318, 0, 30, 0, 0,
			( u_long )-1 ) ;
		MGS00_PlayerResetChainState( player ) ;
		player->stateFlags |= 2ULL ;
		character->playerChain->flags |= 4U ;
		player->damage.base.state.hitSuppressionTime = 600 ;
		player->damage.base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
		character->velocity.vx = 0.0F ;
		character->velocity.vy = 0.0F ;
		character->velocity.vz = 0.0F ;
		character->velocity.vw = 1.0F ;
		character->targetVelocity = character->velocity ;
		target0.vx = 40.0F ; target0.vy = 41.0F ;
		target0.vz = 107.0F ; target0.vw = 1.0F ;
		target1.vx = 112.0F ; target1.vy = 112.0F ;
		target1.vz = 106.0F ; target1.vw = 37.0F ;
		MGS00_SetScreenTransition( &target0, &target1, 50 ) ;
		player->timerReset = 1 ;
		SD_Play3DObject( 0x1062, ( void * )( size_t )character->daemonSlot,
			NULL, &character->worldMatrix.row[ 3 ], NULL ) ;
		if( CAM_AttachIsValid( &player->attach0 ) != 0 ){
			CAM_AttachInitMatrix( &player->attach0,
				&character->worldMatrix ) ;
			CAM_AttachResetBinding( &player->attach0 ) ;
			player->attach0.state = 0 ;
			character->flags &= ~MGS00_CHAR_CAMERA_ATTACHED ;
			player->stateFlags &= ~0x30000000ULL ;
		}
	}
	if( player_action_motion_crossed( character, 130.0F ) ){
		character->targetVelocity.vy = 100.0F ;
	}else{
		character->targetVelocity.vy *= 0.9F ;
	}
	if( player_action_motion_crossed( character, 155.0F ) ){
		SD_Play3DObject( 0x1063, ( void * )( size_t )character->daemonSlot,
			NULL, &character->worldMatrix.row[ 3 ], NULL ) ;
		player->vibrationMotor[ 1 ] = 255 ;
		player->vibrationTime[ 1 ] = 20 ;
	}
	if( player_action_motion_crossed( character, 470.0F ) ){
		SD_Play3DObject( 0x10ba, ( void * )( size_t )character->daemonSlot,
			NULL, &character->worldMatrix.row[ 3 ], NULL ) ;
	}
	if( player_action_motion_time( character ) < 470.0F ){
		player->timerReset = 2 ;
	}
	if( player_action_motion_crossed( character, 470.0F ) ){
		MGS00_PlayerSwapActionModel( player ) ;
		target0.vx = 37.0F ; target0.vy = 41.0F ;
		target0.vz = 107.0F ; target0.vw = 1.0F ;
		target1.vx = 120.0F ; target1.vy = 112.0F ;
		target1.vz = 106.0F ; target1.vw = 23.0F ;
		MGS00_SetScreenTransition( &target0, &target1, 150 ) ;
		player->vibrationMotor[ 1 ] = 255 ;
		player->timerReset = 3 ;
		player->combat.changePending = 1 ;
		player->combat.requestedForm = 1 ;
		player->vibrationTime[ 1 ] = 20 ;
	}
	if( player_action_motion_complete( character ) ){
		player->stateFlags |= 0x1000000ULL ;
		player->stateFlags &= ~2ULL ;
		character->actionLock = 1 ;
		character->flags |= MGS00_CHAR_ACTION_OVERRIDE ;
		player->damage.base.state.hitSuppressionTime = 0 ;
		player->damage.base.state.flags &= ~MGS00_DAMAGE_HIT_SUPPRESSED ;
		player->wolfMeter = 20000 ;
	}
	character->playerChain->flags |= 0x01000000U ;
	character->playerChain->flags |= 0x00020000U ;
	character->groundMode = 0 ;
}
