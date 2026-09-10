/* What John does when he is hit: the lethal reaction, the knockdown and the
   blade-knockdown variants, and the reaction helpers they share. */
#include "John_hit_reactions.h"
#include "John_commands.h"
#include "John_states.h"
#include "enemy_manager.h"
#include "stage_math.h"
#include "John_combat.h"
#include "John_damage_reactions.h"
#include "John_link.h"
#include "John_sword_attachment.h"
#include "John_reaction_effects.h"
#include "frame_feedback_effects.h"
#include "frame_feedback_joint.h"
#include "../../game/game.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

static MGS00_JOHN_COMMAND_ENTRY const john_command_fatal[] = {
	{ 0x00007700U, 13 }, { 0, -1 }
} ;

MGS00_JOHN_COMMAND_ENTRY const MGS00_JohnCommandRecoveryTable[] = {
	{ 0x00004000U, 9 }, { 0x00002000U, 9 },
	{ 0x00001000U, 9 }, { 0x00000400U, 9 },
	{ 0x00000200U, 9 }, { 0x00000100U, 9 },
	{ 0x00000002U, 8 }, { 0x00000020U, 7 },
	{ 0x00000010U, 7 }, { 0, -1 }
} ;

static u_int john_reaction_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float john_reaction_random_unit( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( john_reaction_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float john_reaction_random_signed( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( john_reaction_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static float *john_reaction_recovery_state( MGS00_JOHN *john )
{
	return &john->recoveryState ;
}

static float john_reaction_length_squared( FVECTOR const *vector )
{
	return vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
}

static int john_reaction_is_nearly_zero( FVECTOR const *vector )
{
	return fabsf( vector->vx ) < 1.0e-6F &&
		fabsf( vector->vy ) < 1.0e-6F &&
		fabsf( vector->vz ) < 1.0e-6F ;
}

static void john_reaction_normalize( FVECTOR *vector )
{
	float lengthSquared ;

	if( john_reaction_is_nearly_zero( vector ) ) return ;
	lengthSquared = john_reaction_length_squared( vector ) ;
	if( lengthSquared > 1.0e-12F ){
		float inverse = 1.0F / sqrtf( lengthSquared ) ;
		vector->vx *= inverse ;
		vector->vy *= inverse ;
		vector->vz *= inverse ;
		vector->vw *= inverse ;
	}
}

static void john_reaction_cross( FVECTOR *result, FVECTOR const *left,
	FVECTOR const *right )
{
	result->vx = left->vy * right->vz - left->vz * right->vy ;
	result->vy = left->vz * right->vx - left->vx * right->vz ;
	result->vz = left->vx * right->vy - left->vy * right->vx ;
	result->vw = 0.0F ;
}

static void john_reaction_transform_direction( FVECTOR *result,
	FMATRIX const *matrix, FVECTOR const *direction )
{
	FVECTOR transformed ;

	transformed.vx = matrix->m[ 0 ][ 0 ] * direction->vx +
		matrix->m[ 1 ][ 0 ] * direction->vy +
		matrix->m[ 2 ][ 0 ] * direction->vz ;
	transformed.vy = matrix->m[ 0 ][ 1 ] * direction->vx +
		matrix->m[ 1 ][ 1 ] * direction->vy +
		matrix->m[ 2 ][ 1 ] * direction->vz ;
	transformed.vz = matrix->m[ 0 ][ 2 ] * direction->vx +
		matrix->m[ 1 ][ 2 ] * direction->vy +
		matrix->m[ 2 ][ 2 ] * direction->vz ;
	transformed.vw = matrix->m[ 0 ][ 3 ] * direction->vx +
		matrix->m[ 1 ][ 3 ] * direction->vy +
		matrix->m[ 2 ][ 3 ] * direction->vz ;
	*result = transformed ;
}

static void john_reaction_build_basis( FMATRIX *matrix,
	FVECTOR const *direction )
{
	FVECTOR up ;
	FVECTOR side ;
	FVECTOR adjustedUp ;

	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ;
	matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ;
	matrix->m[ 3 ][ 3 ] = 1.0F ;
	up.vx = 0.0F ;
	up.vy = 1.0F ;
	up.vz = 0.0F ;
	up.vw = 0.0F ;
	john_reaction_cross( &side, &up, direction ) ;
	john_reaction_cross( &adjustedUp, direction, &side ) ;
	if( side.vx == 0.0F && side.vy == 0.0F && side.vz == 0.0F ){
		return ;
	}
	{
		float inverse ;
		inverse = 1.0F / sqrtf( john_reaction_length_squared( &side ) ) ;
		side.vx *= inverse ;
		side.vy *= inverse ;
		side.vz *= inverse ;
		inverse = 1.0F /
			sqrtf( john_reaction_length_squared( &adjustedUp ) ) ;
		adjustedUp.vx *= inverse ;
		adjustedUp.vy *= inverse ;
		adjustedUp.vz *= inverse ;
	}
	matrix->row[ 0 ] = side ;
	matrix->row[ 1 ] = adjustedUp ;
	matrix->row[ 2 ] = *direction ;
}

static void john_reaction_blend_basis( FMATRIX *destination,
	FMATRIX const *source, FMATRIX const *target )
{
	FVECTOR sourceQuat ;
	FVECTOR targetQuat ;
	FVECTOR translation ;

	translation = source->row[ 3 ] ;
	MT_MatrixToQuat( &sourceQuat, ( FMATRIX * )source ) ;
	MT_MatrixToQuat( &targetQuat, ( FMATRIX * )target ) ;
	MT_QuatSlerp( 1.0F, &targetQuat, &sourceQuat, &targetQuat ) ;
	MT_QuatNormalize( &targetQuat, &targetQuat ) ;
	MT_QuatToMatrix( destination, &targetQuat ) ;
	destination->row[ 3 ] = translation ;
}

static void john_reaction_build_heavy_recovery( MGS00_JOHN *john,
	int count )
{
	FMATRIX basis ;
	FMATRIX rotation ;
	FVECTOR direction ;
	FVECTOR rotated ;
	FVECTOR *position ;

	if( john->character.model == NULL ) return ;
	if( count > 10 ) count = 10 ;
	direction.vx = john->character.position.vx -
		john->rangeState.runtime.contactState.matrix.m[ 3 ][ 0 ] ;
	direction.vy = -john->character.position.vy ;
	direction.vz = john->character.position.vz -
		john->rangeState.runtime.contactState.matrix.m[ 3 ][ 2 ] ;
	direction.vw = john->character.position.vw -
		john->rangeState.runtime.contactState.matrix.m[ 3 ][ 3 ] ;
	if( john_reaction_is_nearly_zero( &direction ) ) return ;
	john_reaction_normalize( &direction ) ;
	john_reaction_build_basis( &basis, &direction ) ;
	GTE_MakeRotateAxis( &rotation, &basis.row[ 0 ],
		1.0471976F ) ;
	rotated.vx = rotation.m[ 0 ][ 0 ] * direction.vx +
		rotation.m[ 1 ][ 0 ] * direction.vy +
		rotation.m[ 2 ][ 0 ] * direction.vz ;
	rotated.vy = rotation.m[ 0 ][ 1 ] * direction.vx +
		rotation.m[ 1 ][ 1 ] * direction.vy +
		rotation.m[ 2 ][ 1 ] * direction.vz ;
	rotated.vz = rotation.m[ 0 ][ 2 ] * direction.vx +
		rotation.m[ 1 ][ 2 ] * direction.vy +
		rotation.m[ 2 ][ 2 ] * direction.vz ;
	rotated.vw = rotation.m[ 0 ][ 3 ] * direction.vx +
		rotation.m[ 1 ][ 3 ] * direction.vy +
		rotation.m[ 2 ][ 3 ] * direction.vz ;
	position = &john->character.model->worldMats[ 4 ].row[ 3 ] ;
	MGS00_SetJohnHeavyRecoveryTarget( 70.0F, 2000.0F, 1000.0F,
		200.0F, 300.0F, 1.1F,
		john_reaction_recovery_state( john ), count,
		position, &rotated, 150, 150 ) ;
}

void MGS00_JohnAlignDownPose( MGS00_JOHN *john )

{
	FMATRIX fullBasis ;
	FMATRIX horizontalBasis ;
	FVECTOR direction ;
	FVECTOR horizontal ;
	FVECTOR joint1 ;
	FVECTOR joint2 ;
	FVECTOR joint3 ;
	FVECTOR joint4 ;

	joint1 = john->character.model->worldMats[ 1 ].row[ 3 ] ;
	joint2 = john->character.model->worldMats[ 2 ].row[ 3 ] ;
	joint3 = john->character.model->worldMats[ 3 ].row[ 3 ] ;
	joint4 = john->character.model->worldMats[ 4 ].row[ 3 ] ;
	direction.vx = ( joint4.vx - joint1.vx ) +
		( joint3.vx - joint1.vx ) + ( joint2.vx - joint1.vx ) ;
	direction.vy = ( joint4.vy - joint1.vy ) +
		( joint3.vy - joint1.vy ) + ( joint2.vy - joint1.vy ) ;
	direction.vz = ( joint4.vz - joint1.vz ) +
		( joint3.vz - joint1.vz ) + ( joint2.vz - joint1.vz ) ;
	direction.vw = ( joint4.vw - joint1.vw ) +
		( joint3.vw - joint1.vw ) + ( joint2.vw - joint1.vw ) ;
	if( ( john->character.damage->flags & 0x10000000U ) != 0 ){
		direction.vx = -direction.vx ;
		direction.vy = -direction.vy ;
		direction.vz = -direction.vz ;
		direction.vw = -direction.vw ;
	}
	if( john_reaction_is_nearly_zero( &direction ) ) return ;
	john_reaction_normalize( &direction ) ;
	john_reaction_build_basis( &fullBasis, &direction ) ;
	horizontal = direction ;
	horizontal.vy = 0.0F ;
	john_reaction_build_basis( &horizontalBasis, &horizontal ) ;
	john_reaction_blend_basis( &john->character.worldMatrix,
		&john->character.worldMatrix, &horizontalBasis ) ;
	john_reaction_blend_basis( &john->character.modelMatrix,
		&john->character.modelMatrix, &fullBasis ) ;
	john->character.modelMatrix.row[ 3 ] =
		john->character.worldMatrix.row[ 3 ] ;
	john->character.model->local = john->character.modelMatrix ;
	MGS00_MotionSync( john->character.motion, john->character.model ) ;
}

static MGS00_MOTION_CHANNEL *john_reaction_motion_state(
	MGS00_JOHN *john )
{
	return john->character.motion->channels ;
}

static float john_reaction_motion_progress( MGS00_JOHN *john )
{
	MGS00_MOTION_CHANNEL *state ;

	if( john->character.motion == NULL ) return 1.0F ;
	state = john_reaction_motion_state( john ) ;
	return state->playTime / state->totalTime ;
}

static int john_reaction_motion_ready( MGS00_JOHN *john )
{
	MGS00_MOTION_CHANNEL *state ;

	if( john->character.motion == NULL ) return 1 ;
	state = john_reaction_motion_state( john ) ;
	return ( state->flags & 4U ) != 0 ;
}

static int john_reaction_motion_event( MGS00_JOHN *john, float frame )
{
	MGS00_MOTION_CHANNEL *state ;

	if( john->character.motion == NULL ) return 1 ;
	state = john_reaction_motion_state( john ) ;
	return state->playTime >= frame && state->playTime < frame + state->playTick ;
}

static void john_reaction_advance( MGS00_JOHN *john )
{
	MGS00_ActionStateSetPhase( &john->character.actionState, ( short )(
		( u_short )john->character.actionState.phases[ 0 ] + 1 ) ) ;
}

static void john_reaction_set_phase( MGS00_JOHN *john, short phase )
{
	MGS00_ActionStateSetPhase( &john->character.actionState, phase ) ;
}

static void john_reaction_zero_motion( MGS00_JOHN *john )
{
	memset( &john->character.velocity, 0,
		sizeof( john->character.velocity ) ) ;
	memset( &john->character.targetVelocity, 0,
		sizeof( john->character.targetVelocity ) ) ;
}

static void john_reaction_disable_body_pair( MGS00_JOHN *john )

{
	john->character.collisionBody.frame_flags |= COL_FRAME_DISABLED ;
	john->character.collisionSensor.frame_flags |= COL_FRAME_DISABLED ;
}

static void john_reaction_stop_blade( u_long64 handle )

{
	MGS00_PLAYER_BLADE_EFFECT *effect ;

	effect = ( MGS00_PLAYER_BLADE_EFFECT * )ACT_ResolveHandle(
		( u_long )handle ) ;
	if( effect != NULL ) effect->flags |= 2 ;
}

static void john_reaction_stop_first_blade( MGS00_JOHN *john )

{
	john_reaction_stop_blade( john->tail.bladeEffect[ 0 ] ) ;
}

static void john_reaction_stop_second_blade( MGS00_JOHN *john )

{
	john_reaction_stop_blade( john->tail.bladeEffect[ 1 ] ) ;
}

static void john_reaction_set_blade_rotation( u_long64 handle,
	FVECTOR const *rotation )
{
	MGS00_JohnSwordAttachmentSetRotation( handle, rotation ) ;
}

static void john_reaction_reset_sword_rotations( MGS00_JOHN *john )

{
	FVECTOR rotation ;

	memset( &rotation, 0, sizeof( rotation ) ) ;
	john_reaction_set_blade_rotation( john->tail.swordEffect[ 1 ],
		&rotation ) ;
	rotation.vz = 3.1415927F ;
	john_reaction_set_blade_rotation( john->tail.swordEffect[ 0 ],
		&rotation ) ;
}

static FVECTOR *john_reaction_joint_position( MGS00_JOHN *john,
	int joint )
{
	if( john->character.model == NULL ) return NULL ;
	return &john->character.model->worldMats[ joint ].row[ 3 ] ;
}

static void john_reaction_set_attack( MGS00_JOHN *john,
	int nearJoint, int farJoint, float length, float radius,
	float damageAmount, u_int attackAttributes, u_int variant )
{
	FVECTOR *nearPoint ;
	FVECTOR *farJointPoint ;
	FVECTOR direction ;
	FVECTOR farPoint ;
	float scale ;

	nearPoint = john_reaction_joint_position( john, nearJoint ) ;
	farJointPoint = john_reaction_joint_position( john, farJoint ) ;
	direction.vx = farJointPoint->vx - nearPoint->vx ;
	direction.vy = farJointPoint->vy - nearPoint->vy ;
	direction.vz = farJointPoint->vz - nearPoint->vz ;
	direction.vw = farJointPoint->vw - nearPoint->vw ;
	scale = length / sqrtf( john_reaction_length_squared( &direction ) ) ;
	direction.vx *= scale ;
	direction.vy = 0.0F ;
	direction.vz *= scale ;
	direction.vw *= scale ;
	farPoint.vx = nearPoint->vx + direction.vx ;
	farPoint.vy = nearPoint->vy + direction.vy ;
	farPoint.vz = nearPoint->vz + direction.vz ;
	farPoint.vw = nearPoint->vw + direction.vw ;
	MGS00_AttackVolumeSetCapsule( radius, john->attackVolume,
		nearPoint, &farPoint ) ;
	MGS00_AttackVolumeSetMotion( john->attackVolume,
		&john->character.worldMatrix ) ;
	john->attackVolume->collision.damage = damageAmount ;
	john->attackVolume->collision.attackAttributes = attackAttributes ;
	john->attackVolume->collision.attackSubAttributes = 0 ;
	john->attackVolume->collision.variant_id = variant ;
	if( john->attackVolume->source != NULL ){
		john->attackVolume->source->variant_id = variant ;
	}
}

static void john_reaction_configure_action09( MGS00_JOHN *john )

{
	FVECTOR direction ;

	direction = john->rangeState.runtime.contactState.targetDirection ;
	MGS00_CharacterFaceDirection( 1.0F, &john->character, &direction ) ;
	direction.vx *= -100.0F ;
	direction.vy = 0.0F ;
	direction.vz *= -100.0F ;
	direction.vw = 1.0F ;
	john->character.targetVelocity = direction ;
	john->character.flags &= ~( MGS00_CHAR_AIRBORNE | MGS00_CHAR_JUMPING ) ;
	john->character.gravity = 5.0F ;
	john->character.verticalSpeed = 130.0F ;
	john->character.verticalState = 130 ;
	john->character.groundLatch = 0 ;
	john->character.groundBlocked = 0 ;
	john->character.groundLockA = 1 ;
	john->character.flags |= MGS00_CHAR_KNOCKED_BACK ;
	MGS00_CharacterConfigureMotion( &john->character,
		51, 0, 30, 0, 0, -1 ) ;
}

static void john_reaction_action11_recovery( MGS00_JOHN *john )
{
	FMATRIX rotation ;
	FVECTOR direction ;
	FVECTOR position ;

	position = john->character.position ;
	MT_RotMatrixZ( &rotation, &john->character.worldMatrix,
		1.9198622F ) ;
	direction = rotation.row[ 1 ] ;
	MGS00_SetJohnHeavyRecoveryTarget( 30.0F, 2000.0F, 300.0F,
		200.0F, 300.0F, 1.0F, NULL, 32, &position,
		&direction, 10, 10 ) ;
	MT_RotMatrixZ( &rotation, &john->character.worldMatrix,
		-1.9198622F ) ;
	direction = rotation.row[ 1 ] ;
	MGS00_SetJohnHeavyRecoveryTarget( 30.0F, 2000.0F, 300.0F,
		200.0F, 300.0F, 1.0F, NULL, 32, &position,
		&direction, 10, 10 ) ;
	direction = john->character.worldMatrix.row[ 1 ] ;
	direction.vx = -direction.vx ;
	direction.vy = -direction.vy ;
	direction.vz = -direction.vz ;
	direction.vw = -direction.vw ;
	MGS00_SetJohnHeavyRecoveryTarget( 30.0F, 2000.0F, 300.0F,
		200.0F, 300.0F, 1.0F, NULL, 32, &position,
		&direction, 10, 10 ) ;
}

static void john_reaction_play_action11_sound( MGS00_JOHN *john )

{
	SD_Play3DObject( 0x106c,
		( void * )( size_t )john->character.daemonSlot, NULL,
		&john->character.worldMatrix.row[ 3 ], NULL ) ;
}

static void john_reaction_action11_impact( MGS00_JOHN *john )
{
	FVECTOR line[ 3 ] ;
	FVECTOR hit ;
	FVECTOR direction ;
	FMATRIX rotation ;
	COL_POLY *polygon ;
	u_int textureId ;
	int i ;

	line[ 0 ] = john->character.position ;
	direction = john->character.worldMatrix.row[ 2 ] ;
	line[ 1 ].vx = direction.vx * -1500.0F ;
	line[ 1 ].vy = direction.vy * -1500.0F ;
	line[ 1 ].vz = direction.vz * -1500.0F ;
	line[ 1 ].vw = direction.vw * -1500.0F ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	polygon = COL_LineCheck( line, &hit, 0 ) ;
	if( polygon == NULL ) return ;
	GTE_MakeRotateAxis( &rotation,
		&john->character.worldMatrix.row[ 1 ],
		( john_reaction_random_unit() * 10.0F + 20.0F ) *
		3.1415927F / 180.0F ) ;
	direction = john->character.worldMatrix.row[ 2 ] ;
	direction.vx *= 10.0F ;
	direction.vy = direction.vy * 10.0F - 30.0F ;
	direction.vz *= 10.0F ;
	direction.vw *= 10.0F ;
	for( i = 0 ; i < 4 ; i++ ){
		FVECTOR rotated ;
		rotated.vx = rotation.m[ 0 ][ 0 ] * direction.vx +
			rotation.m[ 1 ][ 0 ] * direction.vy +
			rotation.m[ 2 ][ 0 ] * direction.vz ;
		rotated.vy = rotation.m[ 0 ][ 1 ] * direction.vx +
			rotation.m[ 1 ][ 1 ] * direction.vy +
			rotation.m[ 2 ][ 1 ] * direction.vz ;
		rotated.vz = rotation.m[ 0 ][ 2 ] * direction.vx +
			rotation.m[ 1 ][ 2 ] * direction.vy +
			rotation.m[ 2 ][ 2 ] * direction.vz ;
		rotated.vw = direction.vw ;
		direction = rotated ;
		textureId = STR_Strcode( ( u_char const * )
			"blood_03_alp" ) ;
		MGS00_NewBloodDecal( 500.0F, &hit, &direction,
			polygon, 1, 8, 2, 0, textureId ) ;
	}
}

static void john_reaction_apply_root_motion( MGS00_JOHN *john,
	float facingRate )
{
	FVECTOR const *target ;
	FVECTOR direction ;
	FVECTOR root ;
	float blend ;

	if( facingRate > 0.0F ){
		john->linkTarget.direction =
			john->character.worldMatrix.row[ 2 ] ;
		if( MGS00_JohnLinkTargetIsActive( &john->linkTarget ) != 0 &&
			MGS00_JohnLinkTargetGetPosition( &john->linkTarget,
				&target, 1 ) != 0 ){
			direction.vx = target->vx - john->character.position.vx ;
			direction.vy = target->vy - john->character.position.vy ;
			direction.vz = target->vz - john->character.position.vz ;
			direction.vw = target->vw - john->character.position.vw ;
			if( john_reaction_length_squared( &direction ) > 1.0e-12F ){
				john_reaction_normalize( &direction ) ;
				john->linkTarget.direction = direction ;
			}
		}
		MGS00_CharacterFaceDirection( facingRate, &john->character,
			&john->linkTarget.direction ) ;
	}
	root.vx = john->character.motion->step.vx * john->movementConfig.height ;
	root.vy = 0.0F ;
	root.vz = john->character.motion->step.vz * john->movementConfig.height ;
	root.vw = 1.0F ;
	blend = sqrtf( root.vx * root.vx + root.vz * root.vz ) ;
	MGS00_CharacterBlendMotionInput( &john->character,
		&john->character.worldMatrix.row[ 2 ], NULL,
		blend, 1.0F ) ;
	john->character.applyMotionRoot = 0 ;
}

static void john_reaction_enter_action12( MGS00_JOHN *john )
{
	MGS00_JohnDisableDamageCollision( john ) ;
	MGS00_CharacterSetAction( &john->character, MGS00_JOHN_ACTION_SHATTER, 1 ) ;
}

void MGS00_JohnLethalHitAct( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_DAMAGE *status ;
	MGS00_MOTION_CHANNEL *motionState ;
	FVECTOR contactDirection ;
	u_short phase ;
	int motionNo ;

	( void )time ;
	status = &john->damage ;
	if( john->rangeState.runtime.committedCollisionHandle == 0 ){
		DBG_Printf( "unexpected: no committed target (4) (%d) (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
		DBG_Printf( "state:%d  command:%d\n",
			john->stateMachine.currentState,
			john->character.currentAction ) ;
		return ;
	}
	if( john->character.actionTime == 0 ){
		DBG_Printf( "damage (legs) act first frame : Life:%d  (%d) (%d)\n",
			status->base.state.current,
			john->debugId, ACT_TimerFrameCount ) ;
		MGS00_JohnPlayFallSound( john, john_reaction_random() ) ;
		john_reaction_zero_motion( john ) ;
		MGS00_JohnApplyDamage( status,
			( int )john->rangeState.runtime.damage,
			john->rangeState.runtime.sourceGroupId ) ;
		MGS00_JohnUpdateDamageFade( john ) ;
		MGS00_CharacterConfigureMotion( &john->character,
			41, 1, 30, 0, 0, -1 ) ;
		contactDirection = john->rangeState.runtime.contactState.normalizedHitDirection ;
		MGS00_SpawnJohnReactionJointEffects( 0.005F,
			john_reaction_recovery_state( john ),
			john->character.model,
			&contactDirection,
			john_reaction_random_unit() < 0.5F ? 20 : 16, 0 ) ;
		john_reaction_build_heavy_recovery( john,
			( ( int )john->rangeState.runtime.contactReactionCount / 4 ) * 4 + 1 ) ;
		if( status->base.state.current < 1 ){
			FX_ObjTagDispatch( john->rangeState.runtime.effectTag, 2,
				&john->character.fxTag,
				&john->character.collisionDamage,
				&john->rangeState.runtime.contactState.hitDirection, NULL ) ;
			MGS00_JohnDisableDamageCollision( john ) ;
			john->character.collisionDamage.frame_flags |= MGS00_COL_FRAME_TARGET_RETIRED ;
			status->base.state.hitSuppressionTime = 1000000 ;
			status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
			john->linkTarget.commands = john_command_fatal ;
			john->character.collisionDamage.ignoredAttackAttributes =
				( int )MGS00_JohnCommandMask( john_command_fatal ) ;
			john_reaction_set_phase( john, 40 ) ;
		}else{
			john->linkTarget.commands = MGS00_JohnCommands ;
			john->character.collisionDamage.ignoredAttackAttributes =
				( int )MGS00_JohnCommandMask( MGS00_JohnCommands ) ;
		}
	}
	phase = ( u_short )john->character.actionState.phases[ 0 ] ;
	switch( phase ){
	case 0:
		john->character.applyMotionRoot = 0 ;
		if( !john_reaction_motion_ready( john ) ) return ;
		if( john->character.motion != NULL ){
			motionState = john_reaction_motion_state( john ) ;
			motionState->flags |= MGS00_MOTION_CHANNEL_HELD ;
		}
		motionNo = john->character.motionNo[ 0 ] ;
		if( motionNo == 41 ){
			if( john->rangeState.runtime.contactReactionCount < 2 ){
				motionNo = 43 ;
			}else{
				john->character.groundLockB = 1 ;
				john->character.wallRadius = 100.0F ;
				john->character.flags |= MGS00_CHAR_RADIUS_LOCK ;
				status->base.state.hitSuppressionTime = 1000000 ;
				status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
				motionNo = 42 ;
			}
			MGS00_CharacterConfigureMotion( &john->character,
				motionNo, 0, 30, 0, 0, -1 ) ;
			return ;
		}
		if( motionNo == 42 ){
			status->base.state.flags =
				( status->base.state.flags & 0x8fffffffU ) |
				0x20000000U ;
			MGS00_StateMachineDecide( &john->stateMachine ) ;
			return ;
		}
		if( motionNo == 43 ){
			MGS00_StateMachineDecide( &john->stateMachine ) ;
			john_reaction_advance( john ) ;
		}
		break ;
	case 40:
		if( john_reaction_motion_ready( john ) ){
			john->character.groundLockB = 1 ;
			john->character.wallRadius = 100.0F ;
			john->character.flags |= MGS00_CHAR_RADIUS_LOCK ;
			status->base.state.hitSuppressionTime = 1000000 ;
			status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
			MGS00_CharacterConfigureMotion( &john->character,
				42, 0, 30, 0, 0, -1 ) ;
		}
		break ;
	case 41:
		if( !john_reaction_motion_ready( john ) ) return ;
		john_reaction_disable_body_pair( john ) ;
		MGS00_CharacterConfigureMotion( &john->character,
			58, 0, 30, 0, 0, -1 ) ;
		john_reaction_advance( john ) ;
		break ;
	case 42:
		john->character.actionState.timers[ 0 ] += 5 ;
		if( john->character.actionState.timers[ 0 ] >= 60 &&
			john->character.actionState.timers[ 0 ] < 65 ){
			status->base.state.flags =
				( status->base.state.flags & ~0x38U ) | 8 ;
			MGS00_StateMachineRequestImmediate( &john->stateMachine,
				MGS00_JOHN_STATE_DEATH, MGS00_JOHN_ACTION_DEATH, 1 ) ;
		}
		break ;
	default:
		break ;
	}
}

void MGS00_JohnAction09Act( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_DAMAGE *status ;
	MGS00_MOTION_CHANNEL *motionState ;
	FMATRIX inverseCamera ;
	FMATRIX const *camera ;
	FVECTOR direction ;
	float progress ;
	float radius ;
	u_int modelState ;
	u_short phase ;
	int counter ;

	( void )time ;
	status = &john->damage ;
	if( john->rangeState.runtime.committedCollisionHandle == 0 ){
		DBG_Printf( "unexpected: no committed target (6) (%d) (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
		DBG_Printf( "state:%d  command:%d\n",
			john->stateMachine.currentState,
			john->character.currentAction ) ;
		return ;
	}
	if( john->character.actionTime == 0 ){
		DBG_Printf( "damage small blow-away act first frame : Life:%d  (%d) (%d)\n",
			status->base.state.current,
			john->debugId, ACT_TimerFrameCount ) ;
		john->linkTarget.commands =
			MGS00_JohnCommandRecoveryTable ;
		john->character.collisionDamage.ignoredAttackAttributes =
			( int )MGS00_JohnCommandMask(
				MGS00_JohnCommandRecoveryTable ) ;
		MGS00_JohnApplyDamage( status,
			( int )john->rangeState.runtime.damage,
			john->rangeState.runtime.sourceGroupId ) ;
		MGS00_JohnUpdateDamageFade( john ) ;
		if( status->base.state.current < 1 ){
			FX_ObjTagDispatch( john->rangeState.runtime.effectTag, 2,
				&john->character.fxTag,
				&john->character.collisionDamage,
				&john->rangeState.runtime.contactState.hitDirection, NULL ) ;
			john->character.collisionDamage.frame_flags |= MGS00_COL_FRAME_TARGET_RETIRED ;
			status->base.state.hitSuppressionTime = 1000000 ;
			status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
		}
		if( john->rangeState.runtime.variantId == 16 ){
			SD_Play3DObject( 0x1070,
				( void * )( size_t )john->character.daemonSlot, NULL,
				&john->character.worldMatrix.row[ 3 ], NULL ) ;
		}else{
			MGS00_JohnPlayFallSound( john, john_reaction_random() ) ;
			camera = ( FMATRIX const * )CAM_GetMatrixPtr() ;
			MT_InversMatrix( &inverseCamera, camera ) ;
			direction = john->rangeState.runtime.contactState.hitDirection ;
			john_reaction_transform_direction( &direction,
				&inverseCamera,
				&direction ) ;
			direction.vy = 0.0F ;
			camera = ( FMATRIX const * )CAM_GetMatrixPtr() ;
			john_reaction_transform_direction( &direction, camera,
				&direction ) ;
			john_reaction_normalize( &direction ) ;
			MGS00_NewJointBurst( 50.0F,
				&john->character.worldMatrix.row[ 3 ],
				&direction, 1 ) ;
		}
		john->character.wallRadius = 100.0F ;
		john->character.flags |= MGS00_CHAR_RADIUS_LOCK ;
		if( status->base.state.current == 0 ){
			modelState = john->modelEffect.attachmentFlags ;
			if( john_reaction_random_unit() < 0.3F &&
				GM_CheckAtrociousFlag( 0x40 ) != 0 &&
				modelState == 0 &&
				MGS00_JohnCanUseHeavyReaction( john ) != 0 ){
				status->base.state.hitSuppressionTime = 1000000 ;
				status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
				john_reaction_enter_action12( john ) ;
				return ;
			}
		}
		john_reaction_configure_action09( john ) ;
	}
	phase = ( u_short )john->character.actionState.phases[ 0 ] ;
	switch( phase ){
	case 0:
		john_reaction_advance( john ) ;
		break ;
	case 1:
		direction = john->character.targetVelocity ;
		if( john_reaction_length_squared( &direction ) > 1.0e-12F ){
			john_reaction_normalize( &direction ) ;
		}
		if( MGS00_CharacterProbeDirection(
			john->character.config->wallRadius + 50.0F,
			&john->character, &direction,
			john->character.grounded == 0 ) == 1 ){
			SD_Play3DObject( 0x106f,
				( void * )( size_t )john->character.daemonSlot, NULL,
				&john->character.worldMatrix.row[ 3 ], NULL ) ;
			john_reaction_set_phase( john, 10 ) ;
		}else if( john->character.grounded != 0 ){
			SD_Play3DObject( 0x1025,
				( void * )( size_t )john->character.daemonSlot, NULL,
				&john->character.worldMatrix.row[ 3 ], NULL ) ;
			john->character.groundLockB = 1 ;
			john->character.flags |= MGS00_CHAR_AUX_COLLISION ;
			radius = john->character.config->wallRadius ;
			john->character.flags |= MGS00_CHAR_AUX_BLEND ;
			john->character.groundRate = 0.2F ;
			john->character.groundTarget = radius * 1.5F ;
			john->character.groundBlend = radius * 0.5F ;
			MGS00_CharacterConfigureMotion( &john->character,
				53, 0, 30, 0, 0, -1 ) ;
			john_reaction_advance( john ) ;
		}
		break ;
	case 2:
		john->character.targetVelocity.vx *= 0.95F ;
		john->character.targetVelocity.vz *= 0.95F ;
		MGS00_CharacterUpdateGroundModel( &john->character ) ;
		counter = john->character.actionState.timers[ 0 ] + 5 ;
		john->character.actionState.timers[ 0 ] = counter ;
		if( counter >= 95 && counter < 100 ){
			modelState = john->modelEffect.attachmentFlags ;
			if( john_reaction_random_unit() < 0.4F &&
				GM_CheckAtrociousFlag( 0x40 ) != 0 &&
				modelState == 0 &&
				MGS00_JohnCanUseHeavyReaction( john ) != 0 ){
				status->base.state.hitSuppressionTime = 1000000 ;
				status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
				john->character.groundLockA = 0 ;
				john->character.flags &= ~MGS00_CHAR_KNOCKED_BACK ;
				john_reaction_enter_action12( john ) ;
				return ;
			}
		}
		if( john_reaction_motion_ready( john ) ){
			john->character.groundLockA = 0 ;
			john->character.flags &= ~MGS00_CHAR_KNOCKED_BACK ;
			john->character.gravity = MGS00_DefaultGravity ;
			MGS00_CharacterConfigureMotion( &john->character,
				57, 0, 30, 0, 0, -1 ) ;
			if( status->base.state.current < 1 ){
				DBG_Printf( "blow-away -> death handling : %d : (%d)\n",
					john->debugId, ACT_TimerFrameCount ) ;
				status->base.state.hitSuppressionTime = 1000000 ;
				status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
				MGS00_JohnDisableDamageCollision( john ) ;
				status->base.state.flags =
					( status->base.state.flags & ~0x38U ) | 8 ;
				MGS00_StateMachineRequestImmediate(
					&john->stateMachine, MGS00_JOHN_STATE_DEATH, MGS00_JOHN_ACTION_DEATH, 1 ) ;
				return ;
			}
			status->base.state.flags =
				( status->base.state.flags & 0x8fffffffU ) |
				0x10000000U ;
			DBG_Printf( "blow-away -> knockdown : %d (%d)\n",
				john->debugId, ACT_TimerFrameCount ) ;
			MGS00_StateMachineDecide( &john->stateMachine ) ;
			john_reaction_advance( john ) ;
		}
		break ;
	case 10:
		john->character.targetVelocity.vx *= 0.95F ;
		john->character.targetVelocity.vz *= 0.95F ;
		MGS00_CharacterConfigureMotion( &john->character,
			102, 0, 30, 0, 0, -1 ) ;
		john->character.applyMotionRoot = 0 ;
		john->character.flags |= MGS00_CHAR_AUX_COLLISION ;
		radius = john->character.config->wallRadius ;
		john->character.flags |= MGS00_CHAR_AUX_BLEND ;
		john->character.groundRate = 0.05F ;
		john->character.groundTarget = radius * 1.2F ;
		john->character.groundBlend = radius * 0.1F ;
		john_reaction_advance( john ) ;

	case 11:
		john->character.actionState.timers[ 0 ] += 5 ;
		john->character.targetVelocity.vx *= 0.95F ;
		john->character.targetVelocity.vz *= 0.95F ;
		if( john->character.actionState.timers[ 0 ] >= 30 &&
			john->character.actionState.timers[ 0 ] < 35 ){
			modelState = john->modelEffect.attachmentFlags ;
			if( john_reaction_random_unit() < 0.2F &&
				GM_CheckAtrociousFlag( 0x40 ) != 0 &&
				modelState == 0 &&
				MGS00_JohnCanUseHeavyReaction( john ) != 0 ){
				john->character.groundLockA = 0 ;
				john->character.flags &= ~MGS00_CHAR_KNOCKED_BACK ;
				john_reaction_enter_action12( john ) ;
				return ;
			}
		}
		progress = john_reaction_motion_progress( john ) ;
		if( progress > 0.95F && john->character.motion != NULL ){
			motionState = john_reaction_motion_state( john ) ;
			motionState->flags |= MGS00_MOTION_CHANNEL_HELD ;
		}
		MGS00_CharacterUpdateGroundModel( &john->character ) ;
		john->character.applyMotionRoot = 0 ;
		if( john->character.grounded != 0 ){
			radius = john->character.config->wallRadius ;
			john->character.groundRate = 0.2F ;
			john->character.flags |= MGS00_CHAR_AUX_BLEND ;
			john->character.groundTarget = radius * 1.2F ;
			SD_Play3DObject( 0x1025,
				( void * )( size_t )john->character.daemonSlot, NULL,
				&john->character.worldMatrix.row[ 3 ], NULL ) ;
			john->character.groundLockB = 1 ;
			MGS00_CharacterConfigureMotion( &john->character,
				52, 0, 30, 0, 0, -1 ) ;
			john_reaction_zero_motion( john ) ;
			john->character.groundLockA = 0 ;
			john->character.flags &= ~MGS00_CHAR_KNOCKED_BACK ;
			john->character.gravity = MGS00_DefaultGravity ;
			john_reaction_advance( john ) ;
		}
		break ;
	case 12:
		MGS00_CharacterUpdateGroundModel( &john->character ) ;
		john->character.actionState.timers[ 0 ] += 5 ;
		if( john->character.actionState.timers[ 0 ] >= 140 &&
			john->character.actionState.timers[ 0 ] < 145 ){
			SD_Play3DObject( 0x161099,
				( void * )( size_t )john->character.daemonSlot, NULL,
				&john->character.worldMatrix.row[ 3 ], NULL ) ;
		}
		if( john_reaction_motion_ready( john ) ){
			MGS00_CharacterConfigureMotion( &john->character,
				58, 0, 30, 0, 0, -1 ) ;
			if( status->base.state.current < 1 ){
				MGS00_JohnTryFatalEffect( 0.8F, john ) ;
				MGS00_JohnDisableDamageCollision( john ) ;
				status->base.state.hitSuppressionTime = 1000000 ;
				status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
				status->base.state.flags =
					( status->base.state.flags & ~0x38U ) | 8 ;
				DBG_Printf( "slide-down -> death handling : %d : (%d)\n",
					john->debugId, ACT_TimerFrameCount ) ;
				MGS00_StateMachineRequestImmediate(
					&john->stateMachine, MGS00_JOHN_STATE_DEATH, MGS00_JOHN_ACTION_DEATH, 1 ) ;
				return ;
			}
			status->base.state.flags =
				( status->base.state.flags & 0x8fffffffU ) |
				0x40000000U ;
			DBG_Printf( "slide-down -> knockdown : %d (%d)\n",
				john->debugId, ACT_TimerFrameCount ) ;
			MGS00_StateMachineDecide( &john->stateMachine ) ;
			john_reaction_advance( john ) ;
		}
		break ;
	default:
		break ;
	}
}

void MGS00_JohnAction11Act( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_DAMAGE *status ;
	MGS00_MOTION_CHANNEL *motionState ;
	FMATRIX sprayMatrix ;
	FVECTOR direction ;
	FVECTOR randomDirection ;
	FVECTOR *position ;
	u_long handle ;
	u_int textureId ;
	float progress ;
	float spread ;
	float randomScale ;
	int counter ;
	int i ;
	u_short phase ;

	status = &john->damage ;
	if( john->rangeState.runtime.committedCollisionHandle == 0 ){
		DBG_Printf( "unexpected: no committed target (7) (%d) (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
		DBG_Printf( "state:%d  command:%d\n",
			john->stateMachine.currentState,
			john->character.currentAction ) ;
		return ;
	}
	position = &john->character.worldMatrix.row[ 3 ] ;
	if( john->character.actionTime == 0 ){
		john->cameraTarget.hitSource.frame_flags |= 8U ;
		MGS00_JohnSetHeadBloodHidden( john, 1 ) ;
		for( i = 0 ; i < 8 ; i++ ){
			sprayMatrix = john->character.worldMatrix ;
			MT_RotMatrixZ( &sprayMatrix, &sprayMatrix,
				( john_reaction_random_unit() * 30.0F + 10.0F ) *
				3.1415927F / 180.0F ) ;
			MT_RotMatrixY( &sprayMatrix, &sprayMatrix,
				john_reaction_random_signed() * 30.0F *
				3.1415927F / 180.0F ) ;
			spread = john_reaction_random_unit() * 40.0F ;
			textureId = STR_Strcode( ( u_char const * )
				"blood_16_alp" ) ;
			MGS00_NewJohnAction11Spray( spread + 50.0F,
				position, &sprayMatrix, 68,
				0xfa001040U, textureId ) ;
			sprayMatrix = john->character.worldMatrix ;
			MT_RotMatrixZ( &sprayMatrix, &sprayMatrix,
				-( john_reaction_random_unit() * 30.0F + 10.0F ) *
				3.1415927F / 180.0F ) ;
			MT_RotMatrixY( &sprayMatrix, &sprayMatrix,
				john_reaction_random_signed() * 30.0F *
				3.1415927F / 180.0F ) ;
			spread = john_reaction_random_unit() * 40.0F ;
			textureId = STR_Strcode( ( u_char const * )
				"blood_16_alp" ) ;
			MGS00_NewJohnAction11Spray( -50.0F - spread,
				position, &sprayMatrix, 68,
				0xfa001040U, textureId ) ;
		}
		MGS00_NewJohnAction11Cloud( 1000.0F, position, 30, 180 ) ;
		direction = john->character.worldMatrix.row[ 0 ] ;
		MGS00_NewJointBurst( 100.0F, position, &direction, 1 ) ;
		MGS00_NewJointBurst( -100.0F, position, &direction, 1 ) ;
		DBG_Printf( "damage split-in-two act first frame : Life:%d  (%d) (%d)\n",
			status->base.state.current,
			john->debugId, ACT_TimerFrameCount ) ;
		john_reaction_play_action11_sound( john ) ;
		john->character.secondaryActionState.phases[ 3 ] = 1 ;
		john->character.secondaryActionState.timers[ 3 ] = 0 ;
		john->character.collisionDamage.ignoredAttackAttributes = -1 ;
		FX_ObjTagDispatch( john->rangeState.runtime.effectTag, 4,
			&john->character.fxTag,
			&john->character.collisionDamage,
			NULL, NULL ) ;
		if( status->base.state.current > 0 ){
			FX_ObjTagDispatch( john->rangeState.runtime.effectTag, 2,
				&john->character.fxTag,
				&john->character.collisionDamage,
				&john->rangeState.runtime.contactState.hitDirection, NULL ) ;
		}
		MGS00_JohnApplyDamage( status, -1,
			john->rangeState.runtime.sourceGroupId ) ;
		MGS00_JohnUpdateDamageFade( john ) ;
		status->base.state.hitSuppressionTime = 1000000 ;
		status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
		if( status->base.state.current < 1 ){
			john->character.collisionDamage.frame_flags |= MGS00_COL_FRAME_TARGET_RETIRED ;
		}
		MGS00_CharacterConfigureMotion( &john->character,
			76, 0, 30, 0, 0, -1 ) ;
		john_reaction_zero_motion( john ) ;
		COL_SetHitPriority( 0.5F, &john->character.collisionDamage, 102 ) ;
		COL_SetHitPriority( 0.5F, &john->character.collisionSensor, 102 ) ;
		COL_SetHitPriority( 0.5F, &john->character.collisionBody, 102 ) ;
		MGS00_NewJohnAction11Pulse( 300.0F,
			&john->character.worldMatrix, 16,
			0xfa465aa0U ) ;
		john_reaction_action11_recovery( john ) ;
	}
	if( ( u_int )time < 100U &&
		( john_reaction_random() & 0x10000U ) != 0 ){
		randomDirection = john->character.worldMatrix.row[ 2 ] ;
		randomScale = john_reaction_random_signed() * 100.0F + 100.0F ;
		randomDirection.vx *= randomScale ;
		randomDirection.vy *= randomScale ;
		randomDirection.vz *= randomScale ;
		randomDirection.vw *= randomScale ;
		MGS00_RandomRotateVector( 0.7853982F, &randomDirection,
			&randomDirection ) ;
		handle = MGS00_NewJohnAction11Debris( NULL,
			position, &randomDirection ) ;
		ACT_AddChildActor( john->character.actor.handle, handle ) ;
	}
	if( john->character.secondaryActionState.phases[ 3 ] == 1 ){
		john->character.secondaryActionState.phases[ 3 ] = 2 ;
		john->character.secondaryActionState.timers[ 0 ] = 0 ;
		john->character.secondaryActionState.timers[ 1 ] = 0 ;
		john->character.secondaryActionState.timers[ 3 ] = 0 ;
	}else if( john->character.secondaryActionState.phases[ 3 ] == 2 ){
		john->character.secondaryActionState.timers[ 0 ] += 5 ;
		john->character.secondaryActionState.timers[ 1 ] += 5 ;
		counter = ( int )john->character.secondaryActionState.timers[ 0 ] ;
		if( counter >= 20 && counter < 25 ){
			SD_Play3DObject( 0x1210cf,
				( void * )( size_t )john->character.daemonSlot, NULL,
				position, NULL ) ;
			SD_Play3DObject( 0x10b0,
				( void * )( size_t )john->character.daemonSlot, NULL,
				position, NULL ) ;
			DBG_Printf( "@@@@@@@@@@@@ SD_S_BLOOD25&35\n" ) ;
		}
		counter = ( int )john->character.secondaryActionState.timers[ 1 ] ;
		if( counter >= 80 && counter < 85 ){
			SD_Play3DObject( 0x1210ea,
				( void * )( size_t )john->character.daemonSlot, NULL,
				position, NULL ) ;
			DBG_Printf( "@@@@@@@@@@@@ SD_S_BLOOD52\n" ) ;
		}
	}
	phase = ( u_short )john->character.actionState.phases[ 0 ] ;
	switch( phase ){
	case 0:
		john->character.groundLockB = 1 ;
		john->character.flags &= ~MGS00_CHAR_RADIUS_LOCK ;
		john_reaction_advance( john ) ;
		break ;
	case 1:
		MGS00_JohnSetHeadEffectState( john ) ;
		john_reaction_advance( john ) ;
		break ;
	case 2:
		progress = john_reaction_motion_progress( john ) ;
		if( progress <= 0.15F ) return ;
		john_reaction_action11_recovery( john ) ;
		john_reaction_action11_impact( john ) ;
		john_reaction_advance( john ) ;
		break ;
	case 3:
		if( john_reaction_motion_event( john, 505.0F ) ){
			SD_Play3DObject( 0x6109f,
				( void * )( size_t )john->character.daemonSlot, NULL,
				position, NULL ) ;
		}
		if( john_reaction_motion_progress( john ) <= 0.95F ) return ;
		if( john->character.motion != NULL ){
			motionState = john_reaction_motion_state( john ) ;
			motionState->flags |= MGS00_MOTION_CHANNEL_HELD ;
		}
		DBG_Printf( "split-in-two -> death handling : %d : (%d)\n",
			john->debugId, ACT_TimerFrameCount ) ;
		MGS00_JohnEnableModels( john ) ;
		status->base.state.flags =
			( status->base.state.flags & ~0x38U ) | 8 ;
		MGS00_StateMachineRequestImmediate( &john->stateMachine,
			MGS00_JOHN_STATE_DEATH, MGS00_JOHN_ACTION_HIT_16, 1 ) ;
		john_reaction_advance( john ) ;
		break ;
	default:
		break ;
	}
}

void MGS00_JohnKnockdownAct( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_DAMAGE *status ;
	MGS00_MOTION_CHANNEL *motionState ;
	FVECTOR const *target ;
	u_short phase ;
	u_int reaction ;
	float progress ;
	float radius ;

	( void )time ;
	status = &john->damage ;
	if( john->character.actionTime == 0 ){
		john->character.flags |= MGS00_CHAR_AUX_COLLISION ;
		john->character.groundLockB = 1 ;
		john->character.groundRate = 0.05F ;
		john->character.groundTarget = john->character.config->wallRadius ;
		john->character.flags |= MGS00_CHAR_AUX_BLEND ;
		john_reaction_zero_motion( john ) ;
		john->character.wallRadius = 80.0F ;
		john->character.flags |= MGS00_CHAR_RADIUS_LOCK ;
	}
	phase = ( u_short )john->character.actionState.phases[ 0 ] ;
	if( phase == 0 ){
		MGS00_CharacterUpdateGroundModel( &john->character ) ;
		if( john->character.damage->current == 0 ){
			status->base.state.flags =
				( status->base.state.flags & ~0x38U ) | 8 ;
			DBG_Printf( "knockdown -> death handling : %d : (%d)\n",
				john->debugId, ACT_TimerFrameCount ) ;
			MGS00_StateMachineRequestImmediate( &john->stateMachine,
				MGS00_JOHN_STATE_DEATH, MGS00_JOHN_ACTION_DEATH, 1 ) ;
			return ;
		}
		john->character.collisionDamage.xform =
			john->character.worldMatrix ;
		john->character.collisionDamage.xform.m[ 3 ][ 1 ] += 300.0F ;
		john->character.collisionDamage.xform.m[ 3 ][ 3 ] = 1.0F ;
		john->character.actionState.timers[ 0 ] += 5 ;
		if( john->character.actionState.timers[ 0 ] >= 300 &&
			john->character.actionState.timers[ 0 ] < 305 ){
			reaction = status->base.state.flags & 0x70000000U ;
			if( reaction == 0x10000000U ){
				MGS00_CharacterConfigureMotion( &john->character,
					59, 1, 80, 0, 0, -1 ) ;
			}else if( reaction == 0x20000000U ){
				MGS00_CharacterConfigureMotion( &john->character,
					61, 1, 80, 0, 0, -1 ) ;
			}else if( reaction == 0x40000000U ){
				MGS00_CharacterConfigureMotion( &john->character,
					62, 1, 80, 0, 0, -1 ) ;
			}
			if( ( status->base.state.flags & 0x40000000U ) == 0 ){
				MGS00_JohnAlignDownPose( john ) ;
			}
			john_reaction_set_phase( john, 1 ) ;
		}
	}else if( phase == 1 ){
		if( ( status->state & 2U ) == 0 &&
			MGS00_JohnLinkTargetGetPosition( &john->linkTarget,
				&target, 1 ) != 0 ){
			MGS00_JohnFaceTargetPoint( 0.02F, &john->character, target ) ;
		}
		progress = john_reaction_motion_progress( john ) ;
		if( progress < 0.5F ){
			MGS00_CharacterUpdateGroundModel( &john->character ) ;
		}
		if( progress > 0.4F ){
			MGS00_CharacterEnableBodyCollision( &john->character ) ;
		}
		if( progress > 0.7F ) john->character.groundLockB = 0 ;
		if( john_reaction_motion_ready( john ) ){
			status->base.state.hitSuppressionTime = 0 ;
			status->base.state.flags &= ~MGS00_DAMAGE_HIT_SUPPRESSED ;
			if( john->character.motion != NULL ){
				motionState = john_reaction_motion_state( john ) ;
				motionState->flags |= MGS00_MOTION_CHANNEL_HELD ;
			}
			DBG_Printf( "JOHN @@@@@@@@@@ DownEnd : %d (%d)\n",
				john->debugId, ACT_TimerFrameCount ) ;
			MGS00_StateMachineDecide( &john->stateMachine ) ;
			john_reaction_set_phase( john, 2 ) ;
		}
	}
	phase = ( u_short )john->character.actionState.phases[ 0 ] ;
	if( phase == 1 ){
		radius = john->character.wallRadius + 2.0F ;
		if( radius > john->character.config->wallRadius ){
			radius = john->character.config->wallRadius ;
		}
		if( radius >= 0.0F ){
			john->character.wallRadius = radius ;
			john->character.flags |= MGS00_CHAR_RADIUS_LOCK ;
		}else{
			john->character.flags &= ~MGS00_CHAR_RADIUS_LOCK ;
		}
	}else{
		john->character.wallRadius = john->character.grounded != 0 ||
			john->character.groundDistance < 500.0F ? 100.0F : 200.0F ;
		john->character.flags |= MGS00_CHAR_RADIUS_LOCK ;
	}
}

void MGS00_JohnAction18Act( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_DAMAGE *status ;
	FVECTOR rotation ;
	float progress ;
	u_short phase ;

	( void )time ;
	status = &john->damage ;
	if( john->character.grounded != 0 ){
		john->character.rigGroundAdjust = 60.0F ;
	}
	if( john->character.actionTime == 0 ){
		COL_SetHitPriority( 0.5F, &john->character.collisionDamage, 100 ) ;
		COL_SetHitPriority( 0.5F, &john->character.collisionSensor, 100 ) ;
		COL_SetHitPriority( 0.5F, &john->character.collisionBody, 100 ) ;
		john->tail.bladeFade = 0.0F ;
		john_reaction_zero_motion( john ) ;
		john->resetValue = 3.5F ;
	}
	phase = ( u_short )john->character.actionState.phases[ 0 ] ;
	if( phase == 0 ){
		if( john->stateMachine.stateCommand == 2 ){
			if( ( john->resetCounter & 4U ) != 0 ){
				MGS00_CharacterConfigureMotion( &john->character,
					16, 0, 30, 0, 0, -1 ) ;
				if( john->character.motion != NULL ){
					MGS00_MotionSetSpeed( john->resetValue,
						john->character.motion ) ;
				}
				john->tail.bladeValue[ 0 ] = john->tail.bladeFade ;
				john_reaction_stop_first_blade( john ) ;
				rotation.vx = -0.4363323F ;
				rotation.vy = 1.5707964F ;
				rotation.vz = -1.5707964F ;
				rotation.vw = 0.0F ;
				john_reaction_set_blade_rotation(
					john->tail.swordEffect[ 1 ], &rotation ) ;
			}else if( ( john->resetCounter & 8U ) != 0 ){
				MGS00_CharacterConfigureMotion( &john->character,
					17, 0, 30, 0, 0, -1 ) ;
				john->tail.bladeValue[ 1 ] = john->tail.bladeFade ;
				john_reaction_stop_second_blade( john ) ;
				rotation.vx = -0.5235988F ;
				rotation.vy = -1.5707964F ;
				rotation.vz = -1.5707964F ;
				rotation.vw = 0.0F ;
				john_reaction_set_blade_rotation(
					john->tail.swordEffect[ 0 ], &rotation ) ;
			}
			john_reaction_advance( john ) ;
		}
	}else if( phase == 1 ){
		progress = john_reaction_motion_progress( john ) ;
		if( john_reaction_motion_event( john, 85.0F ) ){
			SD_Play3DObject( 0x1096,
				( void * )( size_t )john->character.daemonSlot, NULL,
				&john->character.worldMatrix.row[ 3 ], NULL ) ;
		}
		if( progress > 0.15F && progress < 0.48F &&
			( status->state & 1U ) != 0 ){
			COL_SetFlags( &john->character.collisionDamage, 0x80000U ) ;
		}
		if( progress > 0.22F && progress < 0.4F ){
			if( john->character.motionNo[ 0 ] == 16 ){
				john_reaction_set_attack( john, 7, 9, 800.0F,
					350.0F, 200.0F, 0x20U, 0 ) ;
			}else{
				john_reaction_set_attack( john, 12, 14, 800.0F,
					350.0F, 200.0F, 0x20U, 0 ) ;
			}
			john->tail.bladeFade += 20.0F ;
			if( john->tail.bladeFade > 100.0F ){
				john->tail.bladeFade = 100.0F ;
			}
		}else{
			john->tail.bladeFade = 0.0F ;
		}
		if( john->character.motionNo[ 0 ] == 16 ){
			john->tail.bladeValue[ 0 ] = john->tail.bladeFade ;
		}else{
			john->tail.bladeValue[ 1 ] = john->tail.bladeFade ;
		}
		if( progress > 0.8F ){
			john_reaction_reset_sword_rotations( john ) ;
			MGS00_CharacterConfigureMotion( &john->character,
				john->jointMap[ 0 ], 1, 100, 0, 0, -1 ) ;
			john_reaction_advance( john ) ;
		}
	}else if( phase == 2 ){
		if( john->character.motion == NULL ||
			john_reaction_motion_state( john )->playTime > 100.0F ){
			john->stateMachine.actionResponse = 4 ;
			john_reaction_advance( john ) ;
		}
	}
	john_reaction_apply_root_motion( john, 0.2F ) ;
}

void MGS00_JohnAction19Act( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_DAMAGE *status ;
	FVECTOR rotation ;
	FVECTOR const *target ;
	FVECTOR direction ;
	float progress ;
	float facingRate ;
	u_short phase ;

	( void )time ;
	status = &john->damage ;
	if( john->character.grounded != 0 ){
		john->character.rigGroundAdjust = 60.0F ;
	}
	if( john->character.actionTime == 0 ){
		COL_SetHitPriority( 0.5F, &john->character.collisionDamage, 100 ) ;
		COL_SetHitPriority( 0.5F, &john->character.collisionSensor, 100 ) ;
		COL_SetHitPriority( 0.5F, &john->character.collisionBody, 100 ) ;
		john->character.wallRadius = 400.0F ;
		john->character.flags |= MGS00_CHAR_RADIUS_LOCK ;
		john->resetValue = 4.0F ;
		john->tail.bladeFade = 0.0F ;
		john_reaction_zero_motion( john ) ;
	}
	phase = ( u_short )john->character.actionState.phases[ 0 ] ;
	switch( phase ){
	case 0:
		if( john->stateMachine.stateCommand != 3 ) break ;
		MGS00_CharacterConfigureMotion( &john->character,
			24, 0, 30, 0, 0, -1 ) ;
		if( john->character.motion != NULL ){
			MGS00_MotionSetSpeed( john->resetValue,
				john->character.motion ) ;
		}
		john->tail.bladeValue[ 0 ] = john->tail.bladeFade ;
		john_reaction_stop_first_blade( john ) ;
		rotation.vx = 0.0F ;
		rotation.vy = 1.5707964F ;
		rotation.vz = 3.1415927F ;
		rotation.vw = 0.0F ;
		john_reaction_set_blade_rotation( john->tail.swordEffect[ 1 ],
			&rotation ) ;
		john_reaction_advance( john ) ;
		break ;
	case 1:
		progress = john_reaction_motion_progress( john ) ;
		if( john_reaction_motion_event( john, 30.0F ) ){
			SD_Play3DObject( 0x1095,
				( void * )( size_t )john->character.daemonSlot, NULL,
				&john->character.worldMatrix.row[ 3 ], NULL ) ;
		}
		if( john->character.motion != NULL ){
			if( progress < 0.03F ){
				MGS00_MotionSetSpeed( 0.25F, john->character.motion ) ;
			}else if( progress < 0.05F ){
				MGS00_MotionSetSpeed( 0.5F, john->character.motion ) ;
			}else{
				MGS00_MotionSetSpeed( john->resetValue,
					john->character.motion ) ;
			}
		}
		if( progress > 0.06F && progress < 0.3F &&
			( status->state & 1U ) != 0 ){
			COL_SetFlags( &john->character.collisionDamage, 0x80000U ) ;
		}
		if( progress > 0.08F && progress < 0.15F ){
			john_reaction_set_attack( john, 7, 9, 1000.0F,
				400.0F, 50.0F, 0x10U, 2 ) ;
			john->tail.bladeValue[ 0 ] = 255.0F ;
		}else{
			john->tail.bladeFade = 0.0F ;
			john->tail.bladeValue[ 0 ] = john->tail.bladeFade ;
		}
		if( progress > 0.4F ){
			john_reaction_stop_second_blade( john ) ;
			MGS00_CharacterConfigureMotion( &john->character,
				21, 0, 30, 0, 0, -1 ) ;
			if( john->character.motion != NULL ){
				MGS00_MotionSetSpeed( john->resetValue,
					john->character.motion ) ;
			}
			rotation.vx = 0.0F ;
			rotation.vy = -1.5707964F ;
			rotation.vz = 0.0F ;
			rotation.vw = 0.0F ;
			john_reaction_set_blade_rotation(
				john->tail.swordEffect[ 0 ], &rotation ) ;
			john_reaction_advance( john ) ;
		}
		break ;
	case 2:
		progress = john_reaction_motion_progress( john ) ;
		if( john_reaction_motion_event( john, 30.0F ) ){
			SD_Play3DObject( 0x1096,
				( void * )( size_t )john->character.daemonSlot, NULL,
				&john->character.worldMatrix.row[ 3 ], NULL ) ;
		}
		if( progress > 0.07F && progress < 0.3F &&
			( status->state & 1U ) != 0 ){
			COL_SetFlags( &john->character.collisionDamage, 0x80000U ) ;
		}
		if( progress > 0.12F && progress < 0.2F ){
			john_reaction_set_attack( john, 12, 14, 800.0F,
				350.0F, 50.0F, 0x10U, 3 ) ;
			john->tail.bladeValue[ 1 ] = 255.0F ;
		}else{
			john->tail.bladeFade = 0.0F ;
			john->tail.bladeValue[ 1 ] = john->tail.bladeFade ;
		}
		if( progress > 0.35F ){
			john_reaction_stop_first_blade( john ) ;
			john_reaction_set_phase( john, 5 ) ;
		}
		break ;
	case 3:
		progress = john_reaction_motion_progress( john ) ;
		if( progress > 0.07F && progress < 0.3F &&
			( status->state & 1U ) != 0 ){
			COL_SetFlags( &john->character.collisionDamage, 0x80000U ) ;
		}
		if( progress > 0.14F && progress < 0.23F ){
			john_reaction_set_attack( john, 7, 9, 800.0F,
				350.0F, 50.0F, 0x10U, 4 ) ;
			john->tail.bladeValue[ 0 ] = 255.0F ;
		}else{
			john->tail.bladeFade = 0.0F ;
			john->tail.bladeValue[ 0 ] = john->tail.bladeFade ;
		}
		if( progress > 0.35F ){
			john_reaction_stop_second_blade( john ) ;
			if( john_reaction_random_unit() < 0.3F ){
				john_reaction_set_phase( john, 5 ) ;
			}else{
				MGS00_CharacterConfigureMotion( &john->character,
					25, 0, 30, 0, 0, -1 ) ;
				if( john->character.motion != NULL ){
					MGS00_MotionSetSpeed( john->resetValue,
						john->character.motion ) ;
				}
				john_reaction_advance( john ) ;
				SD_Play3DObject( 0x1096,
					( void * )( size_t )john->character.daemonSlot,
					NULL, &john->character.worldMatrix.row[ 3 ], NULL ) ;
			}
		}
		break ;
	case 4:
		progress = john_reaction_motion_progress( john ) ;
		if( progress > 0.07F && progress < 0.3F &&
			( status->state & 1U ) != 0 ){
			COL_SetFlags( &john->character.collisionDamage, 0x80000U ) ;
		}
		if( progress > 0.12F && progress < 0.23F ){
			john_reaction_set_attack( john, 12, 14, 800.0F,
				350.0F, 50.0F, 0x100U, 5 ) ;
			john->tail.bladeValue[ 1 ] = 255.0F ;
		}else{
			john->tail.bladeFade = 0.0F ;
			john->tail.bladeValue[ 1 ] = john->tail.bladeFade ;
		}
		if( progress > 0.7F ) john_reaction_advance( john ) ;
		break ;
	case 5:
		if( john_reaction_motion_progress( john ) > 0.75F ){
			MGS00_CharacterConfigureMotion( &john->character,
				john->jointMap[ 0 ], 1, 100, 0, 0, -1 ) ;
			john_reaction_advance( john ) ;
		}
		break ;
	case 6:
		if( john->character.motion == NULL ||
			john_reaction_motion_state( john )->playTime > 100.0F ){
			john->stateMachine.actionResponse = 4 ;
		}
		break ;
	default:
		break ;
	}
	phase = ( u_short )john->character.actionState.phases[ 0 ] ;
	if( phase == 1 && john_reaction_motion_progress( john ) < 0.3F ){
		john->linkTarget.direction =
			john->character.worldMatrix.row[ 2 ] ;
		if( MGS00_JohnLinkTargetIsActive( &john->linkTarget ) != 0 &&
			MGS00_JohnLinkTargetGetPosition( &john->linkTarget,
				&target, 1 ) != 0 ){
			direction.vx = target->vx - john->character.position.vx ;
			direction.vy = target->vy - john->character.position.vy ;
			direction.vz = target->vz - john->character.position.vz ;
			direction.vw = target->vw - john->character.position.vw ;
			if( john_reaction_length_squared( &direction ) > 1.0e-12F ){
				john_reaction_normalize( &direction ) ;
				john->linkTarget.direction = direction ;
			}
		}
		facingRate = john->movementConfig.maximumBlend <= 1.0F ?
			john->movementConfig.maximumBlend : 1.0F ;
		MGS00_CharacterFaceDirection( facingRate, &john->character,
			&john->linkTarget.direction ) ;
	}
	john_reaction_apply_root_motion( john, 0.0F ) ;
}

static void john_reset_blade_effects( MGS00_JOHN *john )
{
	MGS00_PlayerBladeEffectReset( john->tail.bladeEffect[ 0 ] ) ;
	MGS00_PlayerBladeEffectReset( john->tail.bladeEffect[ 1 ] ) ;
}

static MGS00_ENEMY_MANAGER *john_action_late_enemy_manager( void )
{
	return MGS00_EnemyManager ;
}

void MGS00_JohnKnockdownEnter( MGS00_CHARACTER *characterContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	DBG_Printf( "knockdown init : %d : (%d)\n", john->debugId,
		john_action_late_enemy_manager()->tickCount ) ;
}

void MGS00_JohnKnockdownExit( MGS00_CHARACTER *characterContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_CHARACTER_CONFIG const	*config ;

	DBG_Printf( "knockdown cleanup : %d : (%d)\n", john->debugId,
		john_action_late_enemy_manager()->tickCount ) ;
	john->character.flags &= ~MGS00_CHAR_RADIUS_LOCK ;
	config = john->character.config ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionDamage, config->hitCount ) ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionSensor, config->hitCount ) ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionBody, config->hitCount ) ;
	MGS00_CharacterEnableBodyCollision( &john->character ) ;
	john->character.groundLockB = 0 ;
}

void MGS00_JohnAction18Exit( MGS00_CHARACTER *characterContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	if( john->character.motion != 0 ){
		MGS00_MotionSetSpeed( -1.0F, john->character.motion ) ;
	}
	john->tail.bladeFade = 0.0F ;
	john->tail.bladeValue[ 0 ] = john->tail.bladeFade ;
	john->tail.bladeValue[ 1 ] = john->tail.bladeFade ;
	john_reset_blade_effects( john ) ;
	john->character.flags &= ~MGS00_CHAR_RADIUS_LOCK ;
	MGS00_JohnUpdateDamageFade( john ) ;
}
