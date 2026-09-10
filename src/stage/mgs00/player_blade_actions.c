/* The blade moveset spliced in at global action 22: the ground combo, the
   aerial swing (34) and the tornado (35), plus the auxiliary swings. */
#include "pc_runtime.h"
#include "player_blade_actions.h"
#include "player_blade_impact.h"
#include "player_model_swap.h"

#include "../../system/libsnd/libsnd.h"

#include <math.h>
#include <string.h>

#include <stdio.h>
#include <stdlib.h>

#define MGS00_BLADE_ACTION_DONE		99
#define MGS00_BLADE_EFFECT_ON		0x00001001U
#define MGS00_BLADE_ATTACK_FLAG		0x00002000U
#define MGS00_BLADE_GROUND_LOCK		0x00200000U
#define MGS00_BLADE_ACTION_TIMEOUT	9999999.0F

static u_int mgs00_player_air_attack_sound ;

static float blade_play_time( MGS00_CHARACTER const *character )
{
	MGS00_MOTION_CHANNEL const *state ;

	if( character->motion == NULL || character->motion->channels == NULL ){
		return MGS00_BLADE_ACTION_TIMEOUT ;
	}
	state = character->motion->channels ;
	return state->playTime ;
}

static int blade_motion_crossed( MGS00_CHARACTER const *character,
	float frame )
{
	MGS00_MOTION_CHANNEL const *state ;

	if( character->motion == NULL || character->motion->channels == NULL ){
		return 1 ;
	}
	state = character->motion->channels ;
	return frame <= state->playTime && state->playTime < frame + state->playTick ;
}

static int blade_motion_complete( MGS00_CHARACTER const *character )
{
	MGS00_MOTION_CHANNEL const *state ;

	if( character->motion == NULL || character->motion->channels == NULL ){
		return 1 ;
	}
	state = character->motion->channels ;
	return ( state->flags & 4U ) != 0 ;
}

static int blade_vector_is_zero( FVECTOR const *vector )
{
	return fabsf( vector->vx ) < 1.0e-6F &&
		fabsf( vector->vy ) < 1.0e-6F &&
		fabsf( vector->vz ) < 1.0e-6F ;
}

static void blade_copy_input( MGS00_CHARACTER *character )
{
	if( character->grounded != 0 && !blade_vector_is_zero(
		&character->moveDirection ) ){
		character->orientDirection = character->moveDirection ;
	}
}

static void blade_enable( u_long handle )
{
	MGS00_PLAYER_BLADE_EFFECT *effect ;

	effect = ( MGS00_PLAYER_BLADE_EFFECT * )ACT_ResolveHandle( handle ) ;
	if( effect == NULL ) return ;
	effect->flags |= MGS00_BLADE_EFFECT_ON ;
	if( effect->part != NULL ) effect->part->flags |= DG_PRIM2_INVISIBLE ;
}

static void blade_disable( u_long handle )
{
	MGS00_PLAYER_BLADE *effect ;
	int i ;

	effect = ( MGS00_PLAYER_BLADE * )ACT_ResolveHandle( handle ) ;
	if( effect == NULL ) return ;
	effect->flags = ( effect->flags & ~0x1000U ) | 2U ;
	for( i = 0 ; i < 8 ; i++ ) effect->samples[ i ] = 0.0F ;
}

static void blade_clear_state( MGS00_CHARACTER *character )
{
	MGS00_ActionStateSetPhase( &character->actionState, 0 ) ;
}

static void blade_add_chain_ticks( MGS00_PLAYER const *player,
	u_int *ticks, u_int amount, u_int mask )
{
	u_int bits ;

	bits = ( player->inputState.pressed | player->inputState.released ) & mask ;
	while( bits != 0 ){
		if( ( bits & 1U ) != 0 ) *ticks += amount ;
		bits >>= 1 ;
	}
}

static void blade_add_effect( MGS00_PLAYER *player, float amount, int side )

{
	if( side == 0 || side == 2 ){
		player->effectSource[ 0 ] += amount ;
		if( 255.0F < player->effectSource[ 0 ] )
			player->effectSource[ 0 ] = 255.0F ;
	}
	if( side == 1 || side == 2 ){
		player->effectSource[ 1 ] += amount ;
		if( 255.0F < player->effectSource[ 1 ] )
			player->effectSource[ 1 ] = 255.0F ;
	}
	if( side == 0 ) player->stateFlags |= 0x400000ULL ;
	else if( side == 1 ) player->stateFlags |= 0x800000ULL ;
	else if( side == 2 ) player->stateFlags |= 0xc00000ULL ;
}

static void blade_set_model_capsule( MGS00_PLAYER *player,
	int index, AN_MODEL const *model, float radius, float scale,
	int negateDirection )
{
	MGS00_ATTACK_VOLUME *volume ;
	FVECTOR start, direction, end ;

	volume = player->attackVolume[ index ] ;
	if( volume == NULL || model == NULL ) return ;
	start = model->local.row[ 3 ] ;
	start.vy = player->character.worldMatrix.m[ 3 ][ 1 ] ;
	direction = model->local.row[ 0 ] ;
	if( negateDirection != 0 ) scale = -scale ;
	direction.vx *= scale ;
	direction.vy *= scale ;
	direction.vz *= scale ;
	direction.vw = 0.0F ;
	end.vx = start.vx + direction.vx ;
	end.vy = start.vy + direction.vy ;
	end.vz = start.vz + direction.vz ;
	end.vw = start.vw ;
	MGS00_AttackVolumeSetCapsule( radius, volume, &start, &end ) ;
	MGS00_AttackVolumeSetMotion( volume, &player->character.worldMatrix ) ;
}

static void blade_finish( MGS00_CHARACTER *character )
{
	character->actionLock = 1 ;
	character->flags |= MGS00_BLADE_ATTACK_FLAG ;
}

static void blade_set_ground_capsule( MGS00_PLAYER *player, int index,
	FVECTOR const *position, FVECTOR const *direction, float radius,
	float scale, int flattenDirection )
{
	MGS00_ATTACK_VOLUME *volume ;
	FVECTOR start, end ;

	volume = player->attackVolume[ index ] ;
	if( volume == NULL ) return ;
	start = *position ;
	start.vy = player->character.worldMatrix.m[ 3 ][ 1 ] ;
	end.vx = start.vx + direction->vx * scale ;
	end.vy = start.vy + ( flattenDirection ? 0.0F : direction->vy * scale ) ;
	end.vz = start.vz + direction->vz * scale ;
	end.vw = start.vw ;
	MGS00_AttackVolumeSetCapsule( radius, volume, &start, &end ) ;
	MGS00_AttackVolumeSetMotion( volume, &player->character.worldMatrix ) ;
}

static void blade_set_slash_capsule( MGS00_PLAYER *player,
	AN_MODEL const *model, float radius, float scale )
{
	if( model == NULL ) return ;
	blade_set_ground_capsule( player, 0,
		&model->local.row[ 3 ],
		&model->local.row[ 0 ], radius, scale, 1 ) ;
}

static void blade_set_joint_capsule( MGS00_PLAYER *player, int index,
	int joint, float radius, float scale )
{
	MGS00_CHARACTER *character ;

	character = &player->character ;
	if( character->model == NULL ) return ;
	blade_set_ground_capsule( player, index,
		&character->model->worldMats[ joint ].row[ 3 ],
		&character->worldMatrix.row[ 2 ], radius, scale, 0 ) ;
}

static void blade_init_secondary_attack( MGS00_PLAYER *player,
	MGS00_BLADE_ACTION_DATA const *data, u_int attackAttributes, u_int attackSubAttributes )
{
	MGS00_ATTACK_VOLUME *primary, *secondary ;

	primary = player->attackVolume[ 0 ] ;
	secondary = player->attackVolume[ 1 ] ;
	if( primary == NULL || secondary == NULL ) return ;
	secondary->collision.damage = primary->collision.damage ;
	secondary->collision.variant_id = ( u_int )data->weapon ;
	if( secondary->source != NULL ){
		secondary->source->variant_id = secondary->collision.variant_id ;
	}
	secondary->collision.attackAttributes = attackAttributes ;
	secondary->collision.attackSubAttributes = attackSubAttributes ;
}

void MGS00_PlayerBladeActionEnter( MGS00_CHARACTER *character )

{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	MGS00_ATTACK_VOLUME *volume ;
	u_int weapon ;
	u_int damageValue ;
	float damageAmount ;

	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	player->combat.comboCount++ ;
	player->combat.comboTime = ( int )data->attackStart ;
	player->collision.object.frame_flags &= ~COL_FRAME_HIT_LINKED ;
	player->collision.object.frame_flags |= COL_FRAME_DISABLED ;

	player->control.bitIndex = player->control.selectedIndex ;
	if( GS_Environment( "GS_TRACE_PLAYER_COMBO" ) != NULL ){
		fprintf( stderr,
			"[player-combo] enter action=%d previous=%d actionTime=%d "
			"selected=%d bit=%d count=%u timer=%d queue=%.3f lock=%.3f\n",
			character->currentAction, character->previousAction,
			character->actionTime, player->control.selectedIndex,
			player->control.bitIndex, player->combat.comboCount,
			player->combat.comboTime, ( double )data->queueTime,
			( double )data->lockTime ) ;
	}
	if( character->groundLatch == 0 && character->grounded != 0 ){
		MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
			NULL, 0.0F, 1.0F ) ;
	}else if( character->groundLatch != 0 ||
	    ( character->input->currentButtons & 2U ) == 0 ||
	    character->verticalSpeed <= 0.0F ){
		MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
			NULL, 0.0F, 1.0F ) ;
		character->groundBlocked = 0 ;
		character->groundLatch = 0 ;
		character->flags &= ~( MGS00_CHAR_AIRBORNE | MGS00_CHAR_JUMPING ) ;
		if( character->groundLockA == 0 && character->groundLockB == 0 ){
			character->initialVerticalSpeed = 15.0F ;
			character->verticalSpeed = 15.0F ;
			character->flags |= MGS00_CHAR_JUMPING ;
			character->groundBlocked = 1 ;
		}
		character->flags |= MGS00_CHAR_LOW_GRAVITY ;
	}
	COL_SetSphereRadius( character->config->damageRadius * 2.0F,
		&character->collisionBody ) ;
	weapon = ( u_int )data->weapon ;
	volume = player->attackVolume[ 0 ] ;
	damageValue = 0 ;
	if( player->damage.modeTable != NULL ){

		damageValue = player->damage.modeTable[
			weapon % MGS00_PLAYER_DAMAGE_MODE_COUNT ].damage ;
		damageAmount = player->damage.base.state.attackDamage +
			( float )damageValue ;
	}else{
		damageAmount = player->damage.base.state.attackDamage ;
	}
	if( player->combat.form == 1 ) damageAmount *= 10.0F ;
	if( volume != NULL ){
		volume->collision.variant_id = weapon ;
		if( volume->source != NULL ) volume->source->variant_id = weapon ;
		volume->collision.damage = damageAmount ;
		volume->collision.attackAttributes = ( u_int )data->attackAttributes ;
		volume->collision.attackSubAttributes = ( u_int )data->attackSubAttributes ;
	}
	player->stateFlags |= ( u_long )( int )data->attackFlags ;
	player->damage.base.state.flags |= 0x100U ;
	if( character->grounded != 0 ) player->stateFlags &= ~0x4000ULL ;
	if( character->currentAction == MGS00_PLAYER_ACTION_TORNADO ){
		MGS00_PlayerBladeEffectAttachTexture( player->bladeEffect[ 0 ] ) ;
		MGS00_PlayerBladeEffectAttachTexture( player->bladeEffect[ 1 ] ) ;
	}
}

void MGS00_PlayerBladeActionExit( MGS00_CHARACTER *character )

{
	MGS00_PLAYER *player ;
	float playTime ;

	player = ( MGS00_PLAYER * )character ;
	character->groundBlocked = 0 ;
	character->flags &= ~( MGS00_CHAR_JUMPING | MGS00_CHAR_LOW_GRAVITY ) ;
	character->gravity = MGS00_DefaultGravity ;
	COL_SetSphereRadius( character->config->damageRadius,
		&character->collisionDamage ) ;
	COL_SetSphereRadius( character->config->damageRadius,
		&character->collisionBody ) ;
	player->bladeEffectSource[ 0 ] = 0.0F ;
	player->bladeEffectSource[ 1 ] = 0.0F ;
	player->stateFlags &= ~0x300f3ULL ;
	character->collisionDamage.flags &=
		~0x00080000U ;
	character->flags &= ~MGS00_BLADE_GROUND_LOCK ;
	if( character->currentAction == MGS00_PLAYER_ACTION_TORNADO ){
		MGS00_PlayerBladeEffectSetColor( player->bladeEffect[ 0 ], 0x40606060U ) ;
		MGS00_PlayerBladeEffectSetColor( player->bladeEffect[ 1 ], 0x40606060U ) ;
		MGS00_PlayerBladeEffectDetachTexture( player->bladeEffect[ 0 ] ) ;
		MGS00_PlayerBladeEffectDetachTexture( player->bladeEffect[ 1 ] ) ;
	}
	if( character->currentAction == MGS00_PLAYER_WOLF_ACTION_CARRY && player->combat.form == 1 ){
		blade_enable( player->bladeEffect[ 0 ] ) ;
		blade_enable( player->bladeEffect[ 1 ] ) ;
		blade_disable( player->effectHandle[ 0 ] ) ;
		blade_disable( player->effectHandle[ 1 ] ) ;
	}
	player->damage.base.state.flags &= ~0x100U ;
	playTime = blade_play_time( character ) ;
	if( character->motion != NULL && character->motion->channels != NULL &&
		character->motion->channelCount > 1 &&
		( character->motion->channels[ 1 ].flags & MGS00_MOTION_CHANNEL_PLAYING ) != 0 ){
		MGS00_PlayerSetMotion( player, character->motionNo[ 0 ], 1, 30,
			0, ( int )playTime, ( u_long )-1 ) ;
	}
}

void MGS00_PlayerBladeAction00Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 23, 0, 30, 0, 0,
			( u_long )-1 ) ;
		blade_copy_input( character ) ;
	}
	playTime = blade_play_time( character ) ;
	if( 20.0F < playTime ) player->faceTarget = 0 ;
	if( 30.0F <= playTime && playTime <= 45.0F ){
		blade_set_slash_capsule( player, player->bladeModel[ 1 ], data->attackRadius,
			data->normalScale ) ;
		MGS00_PlayerAccumulateBladeEffect( player, 64.0F, 1 ) ;
		if( blade_motion_crossed( character, 30.0F ) ){
			player->actionSoundHandle = SD_Play3DObject( 0x6107b,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->origin, NULL ) ;
		}
	}
	if( character->grounded != 0 && playTime < 40.0F &&
		( character->flags & MGS00_CHAR_TARGET_CONTACT ) == 0 ){
		MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
			NULL, 75.0F, 1.0F ) ;
	}else{
		character->velocity.vx = 0.0F ; character->velocity.vy = 0.0F ;
		character->velocity.vz = 0.0F ; character->velocity.vw = 0.0F ;
		character->targetVelocity = character->velocity ;
	}
	if( character->groundDistance <= 100.0F ){
		character->groundBlocked = 0 ; character->flags &= ~MGS00_CHAR_JUMPING ;
	}
	character->actionQueueGate = data->queueTime <= playTime ;
	character->actionLock = data->lockTime <= playTime ;
	character->applyMotionRoot = character->grounded ;
	if( blade_motion_complete( character ) ||
		( character->grounded == 0 && 100.0F < playTime ) ) blade_finish( character ) ;
}

void MGS00_PlayerBladeAction01Act( MGS00_CHARACTER *character,
	int time )
{
	( void )character ;
	( void )time ;
}

void MGS00_PlayerBladeAction02Act( MGS00_CHARACTER *character,
	int time )
{
	( void )character ;
	( void )time ;
}

void MGS00_PlayerBladeAction03Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 26, 0, 30, 0, 0,
			( u_long )-1 ) ;
		blade_copy_input( character ) ;
	}
	playTime = blade_play_time( character ) ;
	if( 20.0F < playTime ) player->faceTarget = 0 ;
	if( 30.0F <= playTime && playTime <= 40.0F ){
		blade_set_slash_capsule( player, player->bladeModel[ 0 ], data->attackRadius,
			data->normalScale ) ;
		MGS00_PlayerAccumulateBladeEffect( player, 64.0F, 0 ) ;
		if( blade_motion_crossed( character, 30.0F ) ){
			player->actionSoundHandle = SD_Play3DObject( 0x6107b,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->origin, NULL ) ;
		}
	}
	if( character->groundDistance <= 100.0F ){
		character->groundBlocked = 0 ;
		character->flags &= ~MGS00_CHAR_JUMPING ;
	}
	character->actionQueueGate = data->queueTime <= playTime ;
	character->actionLock = data->lockTime <= playTime ;
	character->applyMotionRoot = character->grounded != 0 &&
		( character->flags & MGS00_CHAR_TARGET_CONTACT ) == 0 ;
	if( blade_motion_complete( character ) ||
		( character->grounded == 0 && playTime > 90.0F ) ) blade_finish( character ) ;
}

void MGS00_PlayerBladeAction04Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 27, 0, 30, 0, 0,
			( u_long )-1 ) ;
		blade_copy_input( character ) ;
	}
	playTime = blade_play_time( character ) ;
	if( 20.0F < playTime ) player->faceTarget = 0 ;
	if( 35.0F <= playTime && playTime <= 50.0F ){
		blade_set_slash_capsule( player, player->bladeModel[ 1 ], data->attackRadius,
			data->normalScale ) ;
		MGS00_PlayerAccumulateBladeEffect( player, 64.0F, 1 ) ;
		if( blade_motion_crossed( character, 35.0F ) ){
			player->actionSoundHandle = SD_Play3DObject( 0x6107b,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->origin, NULL ) ;
		}
	}
	if( character->groundDistance <= 100.0F ){
		character->groundBlocked = 0 ;
		character->flags &= ~MGS00_CHAR_JUMPING ;
	}
	character->actionQueueGate = data->queueTime <= playTime ;
	character->actionLock = data->lockTime <= playTime ;
	character->applyMotionRoot = character->grounded != 0 &&
		( character->flags & MGS00_CHAR_TARGET_CONTACT ) == 0 ;
	if( blade_motion_complete( character ) ||
		( character->grounded == 0 && playTime > 100.0F ) ) blade_finish( character ) ;
}

void MGS00_PlayerBladeAction05Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 28, 0, 30, 0, 0,
			( u_long )-1 ) ;
		blade_copy_input( character ) ;
	}
	playTime = blade_play_time( character ) ;
	if( 20.0F < playTime ) player->faceTarget = 0 ;
	if( 35.0F <= playTime && playTime <= 50.0F ){
		blade_set_slash_capsule( player, player->bladeModel[ 0 ], data->attackRadius,
			data->normalScale ) ;
		MGS00_PlayerAccumulateBladeEffect( player, 64.0F, 0 ) ;
		if( blade_motion_crossed( character, 35.0F ) ){
			player->actionSoundHandle = SD_Play3DObject( 0x6107b,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->origin, NULL ) ;
		}
	}
	if( character->grounded != 0 && playTime < 40.0F &&
		( character->flags & MGS00_CHAR_TARGET_CONTACT ) == 0 ){
		MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
			NULL, 75.0F, 1.0F ) ;
	}else if( character->grounded == 0 ){
		character->velocity.vx = 0.0F ;
		character->velocity.vy = 0.0F ;
		character->velocity.vz = 0.0F ;
		character->velocity.vw = 0.0F ;
		character->targetVelocity = character->velocity ;
	}
	if( character->groundDistance <= 100.0F ){
		character->groundBlocked = 0 ;
		character->flags &= ~MGS00_CHAR_JUMPING ;
	}
	character->actionQueueGate = data->queueTime <= playTime ;
	character->actionLock = data->lockTime <= playTime ;
	character->applyMotionRoot = character->grounded ;
	if( blade_motion_complete( character ) ||
		( character->grounded == 0 && playTime > 100.0F ) ) blade_finish( character ) ;
}

void MGS00_PlayerBladeAction06Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 336, 0, 30, 0, 0,
			( u_long )-1 ) ;
		character->wallRadius = 400.0F ;
		character->flags |= MGS00_BLADE_GROUND_LOCK ;
		blade_init_secondary_attack( player, data, 0x2000U, 0 ) ;
		blade_copy_input( character ) ;
	}
	playTime = blade_play_time( character ) ;
	if( 80.0F < playTime && !( 200.0F <= playTime && playTime <= 220.0F ) ){
		player->faceTarget = 0 ;
	}
	if( character->actionState.phases[ 0 ] == 0 &&
		110.0F <= playTime && playTime <= 130.0F ){
		blade_set_slash_capsule( player, player->bladeModel[ 0 ], data->attackRadius,
			data->normalScale ) ;
		if( blade_motion_crossed( character, 110.0F ) ){
			player->actionSoundHandle = SD_Play3DObject( 0x6107b,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->origin, NULL ) ;
		}
	}
	if( character->actionState.phases[ 0 ] == 0 && playTime > 150.0F ){
		blade_clear_state( character ) ;
		character->actionState.phases[ 0 ] = 1 ;
	}
	if( character->actionState.phases[ 0 ] == 1 &&
		280.0F <= playTime && playTime <= 290.0F ){
		blade_set_joint_capsule( player, 1, 21, 350.0F, 500.0F ) ;
		if( blade_motion_crossed( character, 280.0F ) ){
			player->actionSoundHandle = SD_Play3DObject( 0x6107b,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->origin, NULL ) ;
		}
	}
	if( 90.0F <= playTime && playTime <= 150.0F ){
		MGS00_PlayerAccumulateBladeEffect( player, 64.0F, 0 ) ;
	}else if( character->actionState.phases[ 0 ] == 1 &&
		260.0F <= playTime && playTime <= 310.0F ){
		blade_add_effect( player, 64.0F, 1 ) ;
	}
	if( playTime >= 70.0F ){
		player->damage.base.state.hitSuppressionTime = 10 ;
		player->damage.base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
	}
	character->actionQueueGate = data->queueTime <= playTime &&
		playTime <= 180.0F ;
	character->applyMotionRoot = character->grounded != 0 &&
		( character->flags & MGS00_CHAR_TARGET_CONTACT ) == 0 ;
	if( blade_motion_complete( character ) ) blade_finish( character ) ;
}

void MGS00_PlayerBladeAction07Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 337, 0, 30, 0, 0,
			( u_long )-1 ) ;
		blade_init_secondary_attack( player, data, 0x20U, 0x200U ) ;
		blade_copy_input( character ) ;
	}
	playTime = blade_play_time( character ) ;
	if( 30.0F < playTime && !( 110.0F <= playTime && playTime <= 150.0F ) )
		player->faceTarget = 0 ;
	if( character->actionState.phases[ 0 ] == 0 &&
		35.0F <= playTime && playTime <= 45.0F ){
		if( player->bladeModel[ 1 ] != NULL ){
			blade_set_ground_capsule( player, 0,
				&player->bladeModel[ 1 ]->local.row[ 3 ],
				&character->worldMatrix.row[ 2 ],
				data->attackRadius, data->normalScale, 0 ) ;
		}
		if( blade_motion_crossed( character, 35.0F ) ){
			player->actionSoundHandle = SD_Play3DObject( 0x6107b,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->origin, NULL ) ;
		}
	}
	if( playTime > 80.0F && character->actionState.phases[ 0 ] == 0 ){
		blade_clear_state( character ) ;
		character->actionState.phases[ 0 ] = 1 ;
	}
	if( character->actionState.phases[ 0 ] == 1 &&
		190.0F <= playTime && playTime <= 200.0F ){
		blade_set_joint_capsule( player, 1, 4,
			data->attackRadius + 200.0F, data->normalScale + 100.0F ) ;
	}
	if( 30.0F <= playTime && playTime <= 60.0F )
		MGS00_PlayerAccumulateBladeEffect( player, 64.0F, 1 ) ;
	if( character->actionState.phases[ 0 ] == 1 &&
		180.0F <= playTime && playTime <= 220.0F )
		MGS00_PlayerAccumulateBladeEffect( player, 64.0F, 2 ) ;
	if( playTime >= 30.0F ){
		player->damage.base.state.hitSuppressionTime = 10 ;
		player->damage.base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
	}
	character->actionQueueGate = data->queueTime <= playTime ;
	character->applyMotionRoot = character->grounded != 0 &&
		( character->flags & MGS00_CHAR_TARGET_CONTACT ) == 0 ;
	if( blade_motion_complete( character ) ) blade_finish( character ) ;
}

void MGS00_PlayerBladeAction08Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 338, 0, 30, 0, 0,
			( u_long )-1 ) ;
		blade_init_secondary_attack( player, data, 0x200U, 0x10U ) ;
		blade_copy_input( character ) ;
	}
	playTime = blade_play_time( character ) ;
	if( 30.0F <= playTime && !( 180.0F <= playTime && playTime <= 300.0F ) )
		player->faceTarget = 0 ;
	if( character->actionState.phases[ 0 ] == 0 &&
		120.0F <= playTime && playTime <= 130.0F ){
		blade_set_joint_capsule( player, 0, 4, data->attackRadius,
			data->normalScale ) ;
		if( blade_motion_crossed( character, 120.0F ) ){
			player->actionSoundHandle = SD_Play3DObject( 0x6107b,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->origin, NULL ) ;
		}
	}
	if( playTime > 150.0F && character->actionState.phases[ 0 ] == 0 ){
		blade_clear_state( character ) ;
		character->actionState.phases[ 0 ] = 1 ;
	}
	if( character->actionState.phases[ 0 ] == 1 &&
		315.0F <= playTime && playTime <= 330.0F ){
		blade_set_joint_capsule( player, 1, 4, data->attackRadius,
			data->normalScale + 100.0F ) ;
	}
	if( 115.0F <= playTime && playTime <= 135.0F )
		MGS00_PlayerAccumulateBladeEffect( player, 64.0F, 1 ) ;
	if( character->actionState.phases[ 0 ] == 1 &&
		300.0F <= playTime && playTime <= 340.0F )
		MGS00_PlayerAccumulateBladeEffect( player, 64.0F, 2 ) ;
	if( playTime >= 50.0F ){
		player->damage.base.state.hitSuppressionTime = 10 ;
		player->damage.base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
	}
	character->actionQueueGate = data->queueTime <= playTime ;
	character->applyMotionRoot = character->grounded != 0 &&
		( character->flags & MGS00_CHAR_TARGET_CONTACT ) == 0 ;
	if( blade_motion_complete( character ) ) blade_finish( character ) ;
}

void MGS00_PlayerBladeAction09Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	MGS00_ATTACK_VOLUME *volume ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 339, 0, 30, 0, 0,
			( u_long )-1 ) ;
		character->wallRadius = 300.0F ;
		character->flags |= MGS00_BLADE_GROUND_LOCK ;
		blade_copy_input( character ) ;
	}
	playTime = blade_play_time( character ) ;
	if( 140.0F <= playTime && playTime <= 310.0F )
		blade_add_effect( player, 64.0F, 0 ) ;
	if( 310.0F <= playTime && playTime <= 350.0F )
		MGS00_PlayerAccumulateBladeEffect( player, 64.0F, 0 ) ;
	if( blade_motion_crossed( character, 335.0F ) ){
		volume = player->attackVolume[ 0 ] ;
		if( volume != NULL ){
			MGS00_PlayerBladeImpactCreate( &character->worldMatrix,
				&character->collisionDamage, 0, ( u_char )data->weapon, 512,
				1, ( player->stateFlags & 0x0008000000000000ULL ) != 0,
				data->attackRadius, 300.0F,
				volume->collision.damage ) ;
		}
	}
	if( playTime >= 50.0F ){
		player->damage.base.state.hitSuppressionTime = 10 ;
		player->damage.base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
	}
	character->applyMotionRoot = character->grounded != 0 &&
		( character->flags & MGS00_CHAR_TARGET_CONTACT ) == 0 ;
	if( blade_motion_complete( character ) ) blade_finish( character ) ;
}

void MGS00_PlayerBladeAction10Act( MGS00_CHARACTER *character,
	int time )
{
	( void )character ;
	( void )time ;
}

void MGS00_PlayerBladeAction11Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	MGS00_ATTACK_VOLUME *volume ;
	FVECTOR start, end ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 321, 0, 30, 0, 0,
			( u_long )-1 ) ;
		MGS00_PlayerSetMotionSpeed( player, 7.5F ) ;
		blade_copy_input( character ) ;
	}
	playTime = blade_play_time( character ) ;
	if( playTime > 90.0F ) player->faceTarget = 0 ;
	if( 125.0F <= playTime && playTime <= 140.0F ){
		volume = player->attackVolume[ 0 ] ;
		if( volume != NULL && character->model != NULL ){
			start = character->model->worldMats[ 17 ].row[ 3 ] ;
			start.vy = character->worldMatrix.m[ 3 ][ 1 ] ;
			end.vx = start.vx + character->worldMatrix.m[ 2 ][ 0 ] * data->normalScale ;
			end.vy = start.vy + character->worldMatrix.m[ 2 ][ 1 ] * data->normalScale ;
			end.vz = start.vz + character->worldMatrix.m[ 2 ][ 2 ] * data->normalScale ;
			end.vw = start.vw ;
			MGS00_AttackVolumeSetCapsule( data->attackRadius, volume, &start, &end ) ;
			MGS00_AttackVolumeSetMotion( volume, &character->worldMatrix ) ;
		}
		if( blade_motion_crossed( character, 125.0F ) ){
			player->actionSoundHandle = SD_Play3DObject( 0x1097,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->worldMatrix.row[ 3 ], NULL ) ;
		}
	}
	if( playTime >= 90.0F ){
		player->damage.base.state.hitSuppressionTime = 10 ;
		player->damage.base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
	}
	if( 95.0F <= playTime && playTime <= 160.0F )
		blade_add_effect( player, 64.0F, 0 ) ;
	character->applyMotionRoot = ( int )player->crossCount <= 0 ?
		character->grounded : 0 ;
	if( ( character->flags & MGS00_CHAR_ATTACK_CONNECTED ) != 0 ){
		player->actionSoundHandle = SD_Play3DObject( 0x1080,
			( void * )( size_t )character->daemonSlot, NULL,
			&character->worldMatrix.row[ 3 ], NULL ) ;
		if( character->actionState.phases[ 0 ] == 0 ){
			blade_clear_state( character ) ;
			character->actionState.phases[ 0 ] = MGS00_BLADE_ACTION_DONE ;
		}
	}
	if( blade_motion_complete( character ) ) blade_finish( character ) ;
}

void MGS00_PlayerAerialBladeAct( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	MGS00_ATTACK_VOLUME *volume ;
	FVECTOR *position ;
	FVECTOR start, end, direction ;
	float playTime ;
	int hit ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	volume = player->attackVolume[ 0 ] ;
	position = &character->worldMatrix.row[ 3 ] ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 327, 0, 30, 0, 0,
			( u_long )-1 ) ;
		MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
			NULL, 0.0F, 1.0F ) ;
		character->groundBlocked = 0 ;
		character->groundLatch = 0 ;
		character->flags &= ~( MGS00_CHAR_AIRBORNE | MGS00_CHAR_JUMPING ) ;
		if( character->groundLockA == 0 && character->groundLockB == 0 ){
			character->verticalSpeed = 400.0F ;
			character->initialVerticalSpeed = 400.0F ;
			character->flags |= MGS00_CHAR_JUMPING ;
			character->groundBlocked = 1 ;
		}
		character->flags &= ~MGS00_CHAR_LOW_GRAVITY ;
		player->actionSoundHandle = SD_Play3DObject( 0x106b,
			( void * )( size_t )character->daemonSlot, NULL,
			position, NULL ) ;
		mgs00_player_air_attack_sound = 0 ;
	}
	switch( character->actionState.phases[ 0 ] ){
	case 0:
		if( blade_motion_complete( character ) ){
			MGS00_PlayerSetMotion( player, 328, 0, 30, 0, 0,
				( u_long )-1 ) ;
			blade_clear_state( character ) ;
			character->actionState.phases[ 0 ] = 1 ;
		}
		break ;
	case 1:
		if( character->groundDistance < 2000.0F ){
			MGS00_PlayerSetMotion( player, 329, 0, 1, 0, 0,
				( u_long )-1 ) ;
			character->wallRadius = 300.0F ;
			character->flags |= MGS00_BLADE_GROUND_LOCK ;
			blade_clear_state( character ) ;
			character->actionState.phases[ 0 ] = 2 ;
			player->actionSoundHandle = SD_Play3DObject( 0x6107b,
				( void * )( size_t )character->daemonSlot, NULL,
				position, NULL ) ;
		}
		break ;
	case 2:
		if( character->groundDistance < 300.0F ){
			character->groundBlocked = 0 ;
			character->flags &= ~MGS00_CHAR_JUMPING ;
			blade_clear_state( character ) ;
			character->actionState.phases[ 0 ] = 3 ;
		}
		break ;
	case 3:
		if( character->grounded != 0 ){
			SD_Play3DObject( 0xc102a,
				( void * )( size_t )character->daemonSlot,
				NULL, position, NULL ) ;
			blade_clear_state( character ) ;
			character->actionState.phases[ 0 ] = MGS00_BLADE_ACTION_DONE ;
		}
		break ;
	default:
		if( blade_motion_complete( character ) ) blade_finish( character ) ;
		break ;
	}
	if( ( character->flags & MGS00_CHAR_ATTACK_CONNECTED ) != 0 ){
		player->actionSoundHandle = SD_Play3DObject( 0x107a,
			( void * )( size_t )character->daemonSlot, NULL,
			position, NULL ) ;
	}
	playTime = blade_play_time( character ) ;
	if( character->motionNo[ 0 ] == 329 && 0.0F < playTime ){
		player->faceTarget = 0 ;
		if( playTime < 50.0F )
			MGS00_PlayerAccumulateBladeEffect( player, 64.0F, 2 ) ;
	}
	if( character->motionNo[ 0 ] == 329 && 10.0F < playTime &&
		playTime < 50.0F ){
		start = player->bladeModel[ 1 ]->local.row[ 3 ] ;
		direction = player->bladeModel[ 1 ]->local.row[ 0 ] ;
		end.vx = start.vx + direction.vx * data->normalScale ;
		end.vy = start.vy + direction.vy * data->normalScale ;
		end.vz = start.vz + direction.vz * data->normalScale ;
		end.vw = start.vw ;
		MGS00_AttackVolumeSetCapsule( data->attackRadius, volume,
			&start, &end ) ;
		MGS00_AttackVolumeSetMotion( volume, &character->worldMatrix ) ;
		if( blade_motion_crossed( character, 10.0F ) )
			player->actionSoundHandle = SD_Play3DObject( 0x6107b,
				( void * )( size_t )character->daemonSlot, NULL,
				position, NULL ) ;
	}
	if( character->grounded != 0 ){
		player->damage.base.state.hitSuppressionTime = 10 ;
		player->damage.base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
	}
	character->applyMotionRoot = character->grounded ;
	if( character->secondaryActionState.phases[ 0 ] == 0 ){
		hit = ( character->flags & MGS00_CHAR_ATTACK_CONNECTED ) != 0 ;
		if( hit || ( volume->commandFlags & 0x10U ) != 0 ){
			if( mgs00_player_air_attack_sound != 0 )
				SD_Stop( mgs00_player_air_attack_sound ) ;
			if( !hit ){
				player->actionSoundHandle = SD_Play3DObject( 0x107a,
					( void * )( size_t )character->daemonSlot, NULL,
					position, NULL ) ;
			}
			character->secondaryActionState.phases[ 0 ] = 1 ;
			character->secondaryActionState.phases[ 1 ] = 0 ;
			character->secondaryActionState.phases[ 2 ] = 0 ;
			character->secondaryActionState.phases[ 3 ] = 0 ;
			memset( character->secondaryActionState.timers, 0,
				sizeof( character->secondaryActionState.timers ) ) ;
		}else if( character->motionNo[ 0 ] == 329 &&
			blade_motion_crossed( character, 35.0F ) ){
			mgs00_player_air_attack_sound = SD_Play3DObject( 0x10b9,
				( void * )( size_t )character->daemonSlot, NULL,
				position, NULL ) ;
			player->actionSoundHandle = mgs00_player_air_attack_sound ;
		}
	}
	if( character->motionNo[ 0 ] == 329 &&
		blade_motion_crossed( character, 30.0F ) ){
		SD_Play3DObject( 0xc102a, ( void * )( size_t )character->daemonSlot,
			NULL, position, NULL ) ;
	}
}

void MGS00_PlayerTornadoSpinAct( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	MGS00_ATTACK_VOLUME *primary, *secondary ;
	FVECTOR *position ;
	float playTime ;
	int bladePhase ;
	u_int weapon ;

	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	position = &character->worldMatrix.row[ 3 ] ;
	bladePhase = 0 ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 335, 0, 30, 0, 0,
			( u_long )-1 ) ;
		primary = player->attackVolume[ 0 ] ;
		secondary = player->attackVolume[ 1 ] ;
		secondary->collision.damage = primary->collision.damage ;
		weapon = ( u_int )data->weapon ;
		secondary->collision.variant_id = weapon ;
		if( secondary->source != NULL )
			secondary->source->variant_id = weapon ;
		secondary->collision.attackSubAttributes = 0x1000U ;
		secondary->collision.attackAttributes = 0x10U ;
	}
	switch( character->actionState.phases[ 0 ] ){
	case 0:
		if( ( character->input->currentButtons & 0x400U ) == 0 ){
			blade_clear_state( character ) ;
			character->actionState.phases[ 0 ] = MGS00_BLADE_ACTION_DONE ;
			bladePhase = 1 ;
		}else if( blade_motion_crossed( character, 467.0F ) ){
			MGS00_PlayerSetMotion( player, 335, 1, 1, 0, 410,
				( u_long )-1 ) ;
			bladePhase = 1 ;
		}else if( character->grounded != 0 && ( u_int )time >= 0x5ddU ){
			MGS00_PlayerSetMotion( player, 120, 0, 30, 0, 0,
				( u_long )-1 ) ;
			character->wallRadius = 100.0F ;
			character->flags |= MGS00_BLADE_GROUND_LOCK ;
			blade_clear_state( character ) ;
			character->actionState.phases[ 0 ] = 1 ;
			character->secondaryActionState.phases[ 0 ] = 1 ;
			character->secondaryActionState.phases[ 1 ] = 0 ;
			character->secondaryActionState.phases[ 2 ] = 0 ;
			character->secondaryActionState.phases[ 3 ] = 0 ;
			memset( character->secondaryActionState.timers, 0,
				sizeof( character->secondaryActionState.timers ) ) ;
			MGS00_PlayerResetChainState( player ) ;
			player->stateFlags |= 0x402ULL ;
			character->velocity.vx = 0.0F ;
			character->velocity.vy = 0.0F ;
			character->velocity.vz = 0.0F ;
			character->velocity.vw = 1.0F ;
			character->targetVelocity = character->velocity ;
			SD_Play3DObject( 0x1091,
				( void * )( size_t )character->daemonSlot,
				NULL, position, NULL ) ;
			COL_SetSphereRadius( character->config->damageRadius * 2.0F,
				&character->collisionDamage ) ;
			player->vibrationMotor[ 1 ] = 0xb0 ;
			player->vibrationTime[ 1 ] = 50 ;
		}else{
			bladePhase = 1 ;
		}
		break ;
	case 1:
		if( blade_motion_crossed( character, 690.0F ) ){
			SD_Play3DObject( 0x1025,
				( void * )( size_t )character->daemonSlot,
				NULL, position, NULL ) ;
		}
		if( blade_motion_complete( character ) ){
			MGS00_PlayerCompleteMotionChannels( player ) ;
			blade_clear_state( character ) ;
			character->actionState.phases[ 0 ] = 2 ;
		}
		character->applyMotionRoot = 1 ;
		break ;
	case 2:
		if( character->actionState.timers[ 0 ] > 599 ){
			blade_finish( character ) ;
			player->stateFlags &= ~0x400ULL ;
		}
		character->actionState.timers[ 0 ] += 5 ;
		blade_add_chain_ticks( player, &character->actionState.timers[ 0 ], 5,
			( u_int )-1 ) ;
		break ;
	default:
		if( blade_motion_complete( character ) ) blade_finish( character ) ;
		bladePhase = 1 ;
		break ;
	}
	playTime = blade_play_time( character ) ;
	if( character->secondaryActionState.phases[ 0 ] == 0 &&
		190.0F <= playTime && playTime <= 530.0F ){
		if( character->secondaryActionState.timers[ 0 ] == 0 ){
			player->actionSoundHandle = SD_Play3DObject( 0x1093,
				( void * )( size_t )character->daemonSlot, NULL,
				position, NULL ) ;
		}
		if( character->secondaryActionState.timers[ 0 ] < 25 )
			character->secondaryActionState.timers[ 0 ] += 5 ;
		else character->secondaryActionState.timers[ 0 ] = 0 ;
	}
	if( bladePhase && blade_motion_crossed( character, 180.0F ) ){
		MGS00_PlayerBladeEffectSetColor( player->bladeEffect[ 0 ], 0x282d4142U ) ;
		MGS00_PlayerBladeEffectSetColor( player->bladeEffect[ 1 ], 0x282d4142U ) ;
	}
	if( bladePhase &&
		190.0F <= playTime && playTime <= 570.0F ){
		blade_set_model_capsule( player, 0, player->bladeModel[ 0 ], data->attackRadius,
			data->normalScale, 0 ) ;
		blade_set_model_capsule( player, 1, player->bladeModel[ 1 ], data->attackRadius,
			data->normalScale, 0 ) ;
		MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
			NULL, 200.0F, 0.03F ) ;
		player->vibrationMotor[ 1 ] = 64 ;
		player->vibrationTime[ 1 ] = 10 ;
	}
	if( bladePhase &&
		180.0F <= playTime && playTime <= 590.0F )
		MGS00_PlayerAccumulateBladeEffect( player, 64.0F, 2 ) ;
	if( bladePhase && blade_motion_crossed( character, 590.0F ) ){
		MGS00_PlayerBladeImpactCreate( &character->worldMatrix,
			&character->collisionDamage, 0, ( u_char )data->weapon, 512, 1,
			( player->stateFlags & 0x0008000000000000ULL ) != 0,
			2200.0F, 400.0F, 2000.0F ) ;
		SD_Play3DObject( 0x1094,
			( void * )( size_t )character->daemonSlot, NULL,
			position, NULL ) ;
		character->velocity.vx = 0.0F ;
		character->velocity.vy = 0.0F ;
		character->velocity.vz = 0.0F ;
		character->velocity.vw = 1.0F ;
		character->targetVelocity = character->velocity ;
		player->vibrationMotor[ 0 ] = 1 ;
		player->vibrationMotor[ 1 ] = 255 ;
		player->vibrationTime[ 0 ] = 20 ;
		player->vibrationTime[ 1 ] = 20 ;
	}
	if( ( character->flags & MGS00_CHAR_ATTACK_CONNECTED ) != 0 ){
		player->actionSoundHandle = SD_Play3DObject( 0x61081,
			( void * )( size_t )character->daemonSlot, NULL,
			position, NULL ) ;
	}
	if( character->motionNo[ 0 ] == 335 && playTime >= 170.0F ){
		player->damage.base.state.hitSuppressionTime = 10 ;
		player->damage.base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
	}
	player->steerEnabled = 0 ;
}

void MGS00_PlayerBladeAuxAction00Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 346, 1, 30, 0, 0,
			( u_long )-1 ) ;
		blade_copy_input( character ) ;
	}
	playTime = blade_play_time( character ) ;
	if( 20.0F < playTime ) player->faceTarget = 0 ;
	character->actionQueueGate = data->queueTime <= playTime ;
	character->actionLock = data->lockTime <= playTime ;
	character->applyMotionRoot = character->grounded ;
	if( blade_motion_complete( character ) ) blade_finish( character ) ;
}

void MGS00_PlayerBladeAuxAction01Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	MGS00_ATTACK_VOLUME *volume ;
	FVECTOR start, direction, end ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 348, 1, 30, 0, 0,
			( u_long )-1 ) ;
		blade_copy_input( character ) ;
	}
	playTime = blade_play_time( character ) ;
	if( 20.0F < playTime ) player->faceTarget = 0 ;
	if( 30.0F <= playTime && playTime <= 45.0F ){
		volume = player->attackVolume[ 0 ] ;
		if( volume != NULL && character->model != NULL &&
			player->modelSet.model != NULL ){
			start = character->model->worldMats[ 9 ].row[ 3 ] ;
			direction = player->modelSet.model->worldMats[ 1 ].row[ 0 ] ;
			direction.vx *= data->normalScale ; direction.vy *= data->normalScale ;
			direction.vz *= data->normalScale ; direction.vw = 0.0F ;
			end.vx = start.vx + direction.vx ; end.vy = start.vy + direction.vy ;
			end.vz = start.vz + direction.vz ; end.vw = start.vw ;
			MGS00_AttackVolumeSetCapsule( data->attackRadius, volume, &start, &end ) ;
			MGS00_AttackVolumeSetMotion( volume, &character->worldMatrix ) ;
		}
		MGS00_PlayerAccumulateBladeEffect( player, 64.0F, 0 ) ;
		if( blade_motion_crossed( character, 30.0F ) ){
			player->actionSoundHandle = SD_Play3DObject( 0x6107b,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->origin, NULL ) ;
		}
	}
	if( character->groundDistance <= 100.0F ){
		character->groundBlocked = 0 ;
		character->flags &= ~MGS00_CHAR_JUMPING ;
	}
	character->actionQueueGate = data->queueTime <= playTime ;
	character->applyMotionRoot = character->grounded != 0 &&
		( character->flags & MGS00_CHAR_TARGET_CONTACT ) == 0 ;
	if( blade_motion_complete( character ) ) blade_finish( character ) ;
}

void MGS00_PlayerBladeAuxAction02Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	MGS00_ATTACK_VOLUME *volume ;
	FVECTOR start, direction, end ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 349, 1, 30, 0, 0,
			( u_long )-1 ) ;
		blade_copy_input( character ) ;
	}
	playTime = blade_play_time( character ) ;
	if( 20.0F < playTime ) player->faceTarget = 0 ;
	if( 30.0F <= playTime && playTime <= 45.0F ){
		volume = player->attackVolume[ 0 ] ;
		if( volume != NULL && character->model != NULL &&
			player->modelSet.model != NULL ){
			start = character->model->worldMats[ 14 ].row[ 3 ] ;
			direction = player->modelSet.model->worldMats[ 2 ].row[ 0 ] ;
			direction.vx *= -data->normalScale ; direction.vy *= -data->normalScale ;
			direction.vz *= -data->normalScale ; direction.vw = 0.0F ;
			end.vx = start.vx + direction.vx ; end.vy = start.vy + direction.vy ;
			end.vz = start.vz + direction.vz ; end.vw = start.vw ;
			MGS00_AttackVolumeSetCapsule( data->attackRadius, volume, &start, &end ) ;
			MGS00_AttackVolumeSetMotion( volume, &character->worldMatrix ) ;
		}
		MGS00_PlayerAccumulateBladeEffect( player, 64.0F, 2 ) ;
		if( blade_motion_crossed( character, 30.0F ) ){
			player->actionSoundHandle = SD_Play3DObject( 0x6107b,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->origin, NULL ) ;
		}
	}
	if( character->groundDistance <= 100.0F ){
		character->groundBlocked = 0 ;
		character->flags &= ~MGS00_CHAR_JUMPING ;
	}
	character->actionQueueGate = data->queueTime <= playTime ;
	character->applyMotionRoot = character->grounded != 0 &&
		( character->flags & MGS00_CHAR_TARGET_CONTACT ) == 0 ;
	if( blade_motion_complete( character ) ) blade_finish( character ) ;
}

void MGS00_PlayerBladeAuxAction03Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_BLADE_ACTION_DATA const *data ;
	MGS00_ATTACK_VOLUME *volume ;
	FVECTOR start, direction, end ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->blade ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 350, 1, 30, 0, 0,
			( u_long )-1 ) ;
		blade_copy_input( character ) ;
	}
	playTime = blade_play_time( character ) ;
	if( 20.0F < playTime ) player->faceTarget = 0 ;
	if( 30.0F <= playTime && playTime <= 45.0F ){
		volume = player->attackVolume[ 0 ] ;
		if( volume != NULL && character->model != NULL &&
			player->modelSet.model != NULL ){
			start = character->model->worldMats[ 14 ].row[ 3 ] ;
			direction = player->modelSet.model->worldMats[ 2 ].row[ 0 ] ;
			direction.vx *= -data->normalScale ; direction.vy *= -data->normalScale ;
			direction.vz *= -data->normalScale ; direction.vw = 0.0F ;
			end.vx = start.vx + direction.vx ; end.vy = start.vy + direction.vy ;
			end.vz = start.vz + direction.vz ; end.vw = start.vw ;
			MGS00_AttackVolumeSetCapsule( data->attackRadius, volume, &start, &end ) ;
			MGS00_AttackVolumeSetMotion( volume, &character->worldMatrix ) ;
		}
		MGS00_PlayerAccumulateBladeEffect( player, 64.0F, 2 ) ;
		if( blade_motion_crossed( character, 30.0F ) ){
			player->actionSoundHandle = SD_Play3DObject( 0x6107b,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->origin, NULL ) ;
		}
	}
	if( character->groundDistance <= 100.0F ){
		character->groundBlocked = 0 ;
		character->flags &= ~MGS00_CHAR_JUMPING ;
	}
	character->actionQueueGate = data->queueTime <= playTime ;
	character->applyMotionRoot = character->grounded != 0 &&
		( character->flags & MGS00_CHAR_TARGET_CONTACT ) == 0 ;
	if( blade_motion_complete( character ) ) blade_finish( character ) ;
}
