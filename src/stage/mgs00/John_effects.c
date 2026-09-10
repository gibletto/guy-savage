/* The particle bursts John emits, and the three actions that are nothing but
   an emission (29/30/31). */
#include "John_effects.h"
#include "stage_math.h"
#include "John_burst_pair.h"
#include "../../game/camera.h"
#include "../../system/libeft/libeft.h"
#include "../../system/libsnd/libsnd.h"

#include <string.h>
#include "player.h"
#include "break_callback_splatter.h"
#include "frame_feedback_joint.h"
#include <math.h>
#include "libsnd.h"

static u_int john_action_effect_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float john_action_effect_random_unit( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( john_action_effect_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static int john_action_effect_motion_ready( MGS00_JOHN *john )
{
	MGS00_MOTION *motion ;

	motion = john->character.motion ;
	if( motion == NULL ) return 1 ;
	return ( motion->channels->flags & MGS00_MOTION_CHANNEL_ENDING ) != 0 ;
}

static void john_action_effect_advance( MGS00_JOHN *john )
{
	MGS00_ActionStateSetPhase( &john->character.actionState, ( short )(
		( u_short )john->character.actionState.phases[ 0 ] + 1 ) ) ;
}

static void john_action_effect_transform_point( FVECTOR *point,
	FMATRIX const *matrix )
{
	FVECTOR source ;

	source = *point ;
	point->vx = matrix->m[ 0 ][ 0 ] * source.vx +
		matrix->m[ 1 ][ 0 ] * source.vy +
		matrix->m[ 2 ][ 0 ] * source.vz + matrix->m[ 3 ][ 0 ] ;
	point->vy = matrix->m[ 0 ][ 1 ] * source.vx +
		matrix->m[ 1 ][ 1 ] * source.vy +
		matrix->m[ 2 ][ 1 ] * source.vz + matrix->m[ 3 ][ 1 ] ;
	point->vz = matrix->m[ 0 ][ 2 ] * source.vx +
		matrix->m[ 1 ][ 2 ] * source.vy +
		matrix->m[ 2 ][ 2 ] * source.vz + matrix->m[ 3 ][ 2 ] ;
	point->vw = matrix->m[ 0 ][ 3 ] ;
}

void MGS00_SpawnMatrixBurstPair( FMATRIX *matrix )

{
	MGS00_NewBurstRing( 0.31415927F, 200.0F, 1300.0F,
		&matrix->row[ 3 ], 30, 50, 0xffc07040U ) ;
	MGS00_NewBurstFlash( 80.0F, matrix, 7, 7, 50, 0xffc0c0c0U ) ;
}

void MGS00_JohnSpawnBurstAtPosition( MGS00_JOHN *john,
	FVECTOR const *position )
{
	FMATRIX	matrix ;
	u_int	soundId ;

	memcpy( &matrix, CAM_GetMatrixPtr(), sizeof( matrix ) ) ;
	matrix.m[ 3 ][ 0 ] = position->vx ;
	matrix.m[ 3 ][ 1 ] = position->vy ;
	matrix.m[ 3 ][ 2 ] = position->vz ;
	if( john_action_effect_random_unit() < 0.5F ){
		soundId = 4221 ;
	}else{
		soundId = 4223 ;
	}
	SD_Play3DObject( soundId,
		( void * )( size_t )john->character.daemonSlot, NULL,
		&john->character.worldMatrix.row[ 3 ], NULL ) ;
	MGS00_SpawnMatrixBurstPair( &matrix ) ;
}

void MGS00_JohnAction29Act( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	COL_HIT_PAYLOAD		payload ;
	MGS00_MOTION			*motion ;
	FVECTOR				upperPoint ;
	FVECTOR				lowerPoint ;
	FVECTOR				*position ;

	( void )time ;
	if( john->character.actionTime == 0 ){
		motion = john->character.motion ;
		if( motion != NULL ){
			motion->channels->flags &= ~MGS00_MOTION_CHANNEL_HELD ;
			john->character.motionTransitionTime = 0 ;
			john->character.flags &= ~MGS00_CHAR_MOTION_TRANSITION ;
		}
		if( john_action_effect_random_unit() > 0.3F ){
			john->sourceState = 0 ;
			MGS00_CharacterConfigureMotion( &john->character,
				120, 1, 35, 0, 120, -1 ) ;
		}else{
			john->sourceState = 1 ;
			MGS00_CharacterConfigureMotion( &john->character,
				120, 1, 45, 0, 320, -1 ) ;
		}
		motion = john->character.motion ;
		if( motion != NULL ){
			motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
			john->character.motionTransitionTime =
				john->sourceState != 0 ? 30 : 120 ;
			john->character.flags |= MGS00_CHAR_MOTION_TRANSITION ;
		}
		upperPoint.vx = 150.0F ;
		upperPoint.vy = 800.0F ;
		upperPoint.vz = 700.0F ;
		upperPoint.vw = 1.0F ;
		john_action_effect_transform_point( &upperPoint,
			&john->character.worldMatrix ) ;
		lowerPoint = upperPoint ;
		lowerPoint.vy -= 1200.0F ;
		MGS00_AttackVolumeSetCapsule( 550.0F, john->attackVolume,
			&upperPoint, &lowerPoint ) ;
	}

	if( john_action_effect_motion_ready( john ) != 0 ){
		MGS00_CharacterConfigureMotion( &john->character,
			john->jointMap[ 0 ], 1, 60, 0, 0, -1 ) ;
	}
	if( john->character.grounded != 0 ){
		john->character.rigGroundAdjust = 60.0F ;
	}
	if( john->character.actionState.phases[ 0 ] != 0 ) return ;
	if( ( john->linkedTag == 0 && john->linkedState == 0 ) ||
		( john->damage.base.state.flags & 0x01000000U ) != 0 ){
		MGS00_AttackVolumeActivate( john->attackVolume,
			&john->character.worldMatrix ) ;
		return ;
	}

	john->damage.base.state.flags =
		( john->damage.base.state.flags & 0xfe03ffffU ) | 0x00200000U ;

	payload.point = john->tail.messageVector0 ;
	payload.source = john->character.worldMatrix.row[ 3 ] ;
	payload.collision = &john->character.collisionDamage ;
	payload.sourceFlags = john->sourceState != 0 ?
		0x00100000U : 0x00800000U ;
	payload.hitFlags = 0x00200000U ;
	COL_QueueHitCandidate( john->sourceTag, 7,
		&john->character.fxTag,
		&payload,
		john->playerDistance ) ;
	position = NULL ;
	if( john->character.model != NULL ){
		if( john->sourceState != 0 ){
			position = &john->character.model->worldMats[ 22 ].row[ 3 ] ;
		}else{
			position = &john->character.model->worldMats[ 9 ].row[ 3 ] ;
			upperPoint = *position ;
			upperPoint.vy += 400.0F ;
			position = &upperPoint ;
		}
	}
	MGS00_JohnSpawnBurstAtPosition( john, position ) ;
	john_action_effect_advance( john ) ;
}

void MGS00_JohnAction30Act( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	COL_HIT_PAYLOAD	payload ;
	MGS00_MOTION		*motion ;
	FVECTOR			*position ;
	int			counter ;

	( void )time ;
	if( john->character.actionTime == 0 ){
		motion = john->character.motion ;
		if( motion != NULL ){
			motion->channels->flags &= ~MGS00_MOTION_CHANNEL_HELD ;
			john->character.motionTransitionTime = 0 ;
			john->character.flags &= ~MGS00_CHAR_MOTION_TRANSITION ;
		}
		motion = john->character.motion ;
		if( motion != NULL ){
			motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
			john->character.motionTransitionTime = 30 ;
			john->character.flags |= MGS00_CHAR_MOTION_TRANSITION ;
		}
	}
	if( john->character.grounded != 0 ){
		john->character.rigGroundAdjust = 60.0F ;
	}
	if( ( john->linkedTag != 0 || john->linkedState != 0 ) &&
		( john->damage.base.state.flags & 0x01000000U ) == 0 ){
		position = NULL ;
		if( john->character.model != NULL ){
			position = &john->character.model->worldMats[ 16 ].row[ 3 ] ;
		}
		MGS00_JohnSpawnBurstAtPosition( john, position ) ;
		payload.point = john->tail.messageVector0 ;
		payload.source = john->character.worldMatrix.row[ 3 ] ;
		payload.collision = &john->character.collisionDamage ;
		payload.sourceFlags = 0x02000000U ;
		payload.hitFlags = 0x00200000U ;
		COL_QueueHitCandidate( john->sourceTag, 7,
			&john->character.fxTag,
			&payload,
			john->playerDistance ) ;
	}
	if( john_action_effect_motion_ready( john ) != 0 ){
		MGS00_CharacterConfigureMotion( &john->character,
			john->jointMap[ 0 ], 1, 60, 0, 0, -1 ) ;
	}
	if( john->character.actionState.phases[ 0 ] != 0 ) return ;
	counter = john->character.actionState.timers[ 0 ] + 5 ;
	john->character.actionState.timers[ 0 ] = counter ;
	if( counter < 60 || counter >= 65 ) return ;
	MGS00_CharacterConfigureMotion( &john->character,
		105, 1, 40, 0, 270, -1 ) ;
	motion = john->character.motion ;
	if( motion != NULL ){
		motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
		john->character.motionTransitionTime = 120 ;
		john->character.flags |= MGS00_CHAR_MOTION_TRANSITION ;
	}
	john_action_effect_advance( john ) ;
}

void MGS00_JohnAction31Act( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	COL_HIT_PAYLOAD	payload ;
	MGS00_MOTION		*motion ;
	FVECTOR			farPoint ;
	FVECTOR			nearPoint ;
	FVECTOR			*position ;

	( void )time ;
	if( john->character.actionTime == 0 ){
		motion = john->character.motion ;
		if( motion != NULL ){
			motion->channels->flags &= ~MGS00_MOTION_CHANNEL_HELD ;
			john->character.motionTransitionTime = 0 ;
			john->character.flags &= ~MGS00_CHAR_MOTION_TRANSITION ;
		}
		if( ( john_action_effect_random() & 1 ) == 0 ){
			MGS00_CharacterConfigureMotion( &john->character,
				120, 1, 35, 0, 70, -1 ) ;
		}else{
			MGS00_CharacterConfigureMotion( &john->character,
				119, 1, 35, 0, 590, -1 ) ;
		}
		motion = john->character.motion ;
		if( motion != NULL ){
			motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
			john->character.motionTransitionTime = 120 ;
			john->character.flags |= MGS00_CHAR_MOTION_TRANSITION ;
		}
		farPoint.vx = -500.0F ;
		farPoint.vy = 0.0F ;
		farPoint.vz = 500.0F ;
		farPoint.vw = 1.0F ;
		nearPoint.vx = -500.0F ;
		nearPoint.vy = 0.0F ;
		nearPoint.vz = 200.0F ;
		nearPoint.vw = 1.0F ;
		john_action_effect_transform_point( &farPoint,
			&john->character.worldMatrix ) ;
		john_action_effect_transform_point( &nearPoint,
			&john->character.worldMatrix ) ;
		MGS00_AttackVolumeSetCapsule( 450.0F, john->attackVolume,
			&farPoint, &nearPoint ) ;
	}
	if( john->character.grounded != 0 ){
		john->character.rigGroundAdjust = 60.0F ;
	}
	if( john->character.actionState.phases[ 0 ] != 0 ) return ;
	if( ( john->linkedTag != 0 || john->linkedState != 0 ) &&
		( john->damage.base.state.flags & 0x01000000U ) == 0 ){
		payload.point = john->tail.messageVector0 ;
		payload.source = john->character.worldMatrix.row[ 3 ] ;
		payload.collision = &john->character.collisionDamage ;
		payload.sourceFlags = 0x01000000U ;
		payload.hitFlags = 0x00200000U ;
		COL_QueueHitCandidate( john->sourceTag, 7,
			&john->character.fxTag,
			&payload,
			john->playerDistance ) ;
		position = NULL ;
		if( john->character.model != NULL ){
			position = &john->character.model->worldMats[ 12 ].row[ 3 ] ;
		}
		MGS00_JohnSpawnBurstAtPosition( john, position ) ;
		john_action_effect_advance( john ) ;
	}else{
		MGS00_AttackVolumeActivate( john->attackVolume,
			&john->character.worldMatrix ) ;
	}
}

/* The paired-joint variant of the same burst effect. */

#define MGS00_JOINT_PAIR_EPSILON		1.0e-6F
#define MGS00_JOINT_PAIR_LENGTH_EPSILON	1.0e-12F

static float joint_pair_random_unit( void )
{
	union { u_int bits ; float value ; } random ;

	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	random.bits = ( random_seed & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static int joint_pair_is_small( FVECTOR const *vector )
{
	return fabsf( vector->vx ) < MGS00_JOINT_PAIR_EPSILON &&
		fabsf( vector->vy ) < MGS00_JOINT_PAIR_EPSILON &&
		fabsf( vector->vz ) < MGS00_JOINT_PAIR_EPSILON ;
}

static void joint_pair_normalize( FVECTOR *vector )
{
	float lengthSquared ;
	float inverse ;

	if( joint_pair_is_small( vector ) ) return ;
	lengthSquared = vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
	if( lengthSquared <= MGS00_JOINT_PAIR_LENGTH_EPSILON ) return ;
	inverse = 1.0F / sqrtf( lengthSquared ) ;
	vector->vx *= inverse ;
	vector->vy *= inverse ;
	vector->vz *= inverse ;
	vector->vw *= inverse ;
}

void MGS00_SpawnJohnReactionJointPairEffects( float spread,
	float *state, AN_MODEL *model, int sourceJoint, int targetJoint,
	int flags )
{
	FVECTOR direction ;
	FVECTOR *position ;
	int i ;

	direction.vx = model->worldMats[ targetJoint ].m[ 3 ][ 0 ] -
		model->worldMats[ sourceJoint ].m[ 3 ][ 0 ] ;
	direction.vy = model->worldMats[ targetJoint ].m[ 3 ][ 1 ] -
		model->worldMats[ sourceJoint ].m[ 3 ][ 1 ] ;
	direction.vz = model->worldMats[ targetJoint ].m[ 3 ][ 2 ] -
		model->worldMats[ sourceJoint ].m[ 3 ][ 2 ] ;
	direction.vw = model->worldMats[ targetJoint ].m[ 3 ][ 3 ] -
		model->worldMats[ sourceJoint ].m[ 3 ][ 3 ] ;
	joint_pair_normalize( &direction ) ;
	direction.vx += joint_pair_random_unit() * spread ;
	direction.vy += joint_pair_random_unit() * spread ;
	direction.vz += joint_pair_random_unit() * spread ;
	joint_pair_normalize( &direction ) ;
	direction.vx = -direction.vx ;
	direction.vy = -direction.vy ;
	direction.vz = -direction.vz ;
	direction.vw = -direction.vw ;
	if( flags == 0 || ( flags & 1 ) != 0 ){
		position = &model->worldMats[ sourceJoint ].row[ 3 ] ;
		MGS00_NewBurstWave( 100.0F, 120.0F, 500.0F, 0.88F,
			position, &direction, 32, 30, 0 ) ;
	}
	if( ( flags & 2 ) != 0 ){
		position = &model->worldMats[ sourceJoint ].row[ 3 ] ;
		MGS00_NewFixedBurstWave( 10.0F, position, &direction, 0 ) ;
	}
	if( ( flags & 4 ) != 0 ){
		direction.vx *= -600.0F ;
		direction.vy *= -600.0F ;
		direction.vz *= -600.0F ;
		direction.vw *= -600.0F ;
		for( i = 0 ; i < 6 ; i++ ){
			position = &model->worldMats[ sourceJoint ].row[ 3 ] ;
			MGS00_NewJointSplatter( position, &direction,
				0x80208020U, 0x80c8c800U ) ;
		}
	}
	( void )state ;
}
