/* John's grab sequence: he seizes a target (actions 23/24/26), drags it along
   the link direction (22), and is himself held and thrown by the player (10).
   The pose-copy and spray helpers at the end exist only for this sequence. */
#include "John_sword_attachment.h"
#include "John_commands.h"
#include "stage_math.h"
#include "John_grab_cross.h"
#include "John_combat.h"
#include "John_damage_reactions.h"
#include "John_effects.h"
#include "John_hit_reactions.h"
#include "John_states.h"
#include "John_reaction_effects.h"
#include "frame_feedback_joint.h"
#include "frame_feedback_effects.h"
#include "frame_feedback.h"
#include "overlay_helpers.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libsnd/libsnd.h"
#include "../../system/libmt/libmt.h"

#include <math.h>

#include "mgs_mathf.h"
#include <stddef.h>
#include <string.h>
#include "John_interaction.h"
#include "John.h"
#include "ecom_jump.h"
#include "John_link.h"
#include "../../system/libeft/libeft.h"

typedef struct _MGS00_TEST_MODEL_LINK {
	FVECTOR	origin ;
	FVECTOR	offset ;
	FVECTOR	orientation ;
	FVECTOR	acceleration ;
	FVECTOR	angleMax ;
	FVECTOR	angleMin ;
	FVECTOR	boundUpper ;
	FVECTOR	boundLower ;
	float	radius ;
	short	parentIndex ;
	u_short	jointClass ;
	u_int	flags ;
	u_int	reserved8c ;
} MGS00_TEST_MODEL_LINK ;

typedef struct _MGS00_POSE_COPY_TEMPLATE {
	FVECTOR	origin ;
	FVECTOR	angleMax ;
	FVECTOR	angleMin ;
	float	radius ;
	u_short	jointClass ;
	u_short	reserved36 ;
	u_int	reserved38[ 2 ] ;
} MGS00_POSE_COPY_TEMPLATE ;

typedef struct _MGS00_POSE_COPY {
	ACT_NODE	actor ;
	MGS00_TEST_MODEL_LINK *links ;
	int		linkCount ;
	AN_MODEL	*model ;
	AN_MODEL	*sourceModel ;
	u_int		reserved50 ;
	int		selected ;
	float		fade ;
	u_int		reserved5c ;
} MGS00_POSE_COPY ;

typedef char mgs00_pose_link_layout_check[
	sizeof( MGS00_TEST_MODEL_LINK ) == 0x90 &&
	offsetof( MGS00_TEST_MODEL_LINK, radius ) == 0x80 &&
	offsetof( MGS00_TEST_MODEL_LINK, flags ) == 0x88 ? 1 : -1 ] ;
typedef char mgs00_pose_copy_layout_check[
	sizeof( MGS00_POSE_COPY ) == 0x28 + 14 * sizeof( void * ) &&
	offsetof( MGS00_POSE_COPY, links ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_POSE_COPY, model ) == 0x18 + 12 * sizeof( void * ) &&
	offsetof( MGS00_POSE_COPY, fade ) == 0x20 + 14 * sizeof( void * ) ? 1 : -1 ] ;

typedef struct _MGS00_ACTION23_SPRAY_ATTRIBUTE {
	short	r, g, b, a ;
	short	u, v, q, adc ;
} MGS00_ACTION23_SPRAY_ATTRIBUTE ;

typedef struct _MGS00_ACTION23_SPRAY {
	ACT_NODE	actor ;
	FVECTOR		position[ 4 ] ;
	FVECTOR		velocity[ 4 ] ;
	FVECTOR		direction ;
	FVECTOR		axis ;
	GS_MESH_PART	*part ;
	int		frame ;
	float		alpha ;
	u_int		reservedec ;
} MGS00_ACTION23_SPRAY ;

typedef char mgs00_action23_spray_layout_check[
	sizeof( MGS00_ACTION23_SPRAY ) == 0xb0 + 16 * sizeof( void * ) &&
	offsetof( MGS00_ACTION23_SPRAY, position ) == 0x10 + 12 * sizeof( void * ) &&
	offsetof( MGS00_ACTION23_SPRAY, velocity ) == 0x50 + 12 * sizeof( void * ) &&
	offsetof( MGS00_ACTION23_SPRAY, part ) == 0xb0 + 12 * sizeof( void * ) &&
	offsetof( MGS00_ACTION23_SPRAY, alpha ) == 0xb4 + 13 * sizeof( void * ) ? 1 : -1 ] ;

int MGS00_JohnSetRangeTarget( MGS00_CONTACT_RUNTIME *runtime,
	u_long64 target )
{
	runtime->selectedCollisionHandle = target ;
	return MGS00_JohnUpdateRangeRuntime( runtime ) ;
}

int MGS00_JohnUpdateRangeRuntime( MGS00_CONTACT_RUNTIME *runtime )

{
	COL_OBJ *target ;
	COL_OBJ *secondary ;
	u_long64 handle ;

	target = COL_ResolveHandle( runtime->selectedCollisionHandle ) ;
	if( target == NULL ) return 0 ;
	runtime->committedCollisionHandle = runtime->selectedCollisionHandle ;
	runtime->effectTag = target->effectTag ;
	runtime->variantId = target->variant_id ;
	runtime->attackAttributes = target->attackAttributes ;
	runtime->attackSubAttributes = target->attackSubAttributes ;
	runtime->groupId = target->group_id ;
	runtime->sourceGroupId = target->group_id ;
	runtime->sourceCollisionHandle = runtime->selectedCollisionHandle ;
	handle = target->damageTag ;
	if( handle != 0 ){
		runtime->sourceCollisionHandle = handle ;
		if( COL_IsHandleValid( handle ) == 0 ){
			DBG_Printf( "failed to acquire parent target!!! (%d)\n",
				ACT_TimerFrameCount ) ;
			runtime->selectedCollisionHandle = 0 ;
			runtime->committedCollisionHandle = 0 ;
			return 0 ;
		}
		secondary = COL_ResolveHandle( handle ) ;
		runtime->sourceGroupId = secondary->group_id ;
		DBG_Printf( "acquired parent target (%d)\n",
			ACT_TimerFrameCount ) ;
	}
	if( ( target->attackSubAttributes & 2U ) != 0 ){
		DBG_Printf( "large damage interval (%d)\n",
			ACT_TimerFrameCount ) ;
		runtime->cooldown = 100 ;
	}else{
		runtime->cooldown = 60 ;
	}
	DBG_Printf( "EnemyDef: Damage : %d\n",
		( int )target->damage ) ;
	runtime->damage = ( u_int )( int )target->damage ;
	return 1 ;
}

static float john_action_missing_dot3( FVECTOR const *left,
	FVECTOR const *right )
{
	return left->vx * right->vx + left->vy * right->vy +
		left->vz * right->vz ;
}

int MGS00_JohnBuildRangeContactResolved( FMATRIX const *matrix,
	COL_OBJ const *resolvedTarget, MGS00_CONTACT_FRAME *state )

{
	COL_OBJ const *target ;
	FVECTOR targetDirection ;
	FVECTOR normalizedDirection ;
	FVECTOR horizontal ;
	float lengthSquared ;
	float inverse ;
	float sideDot ;
	float forwardDot ;

	target = resolvedTarget ;
	if( ( target->link_flags & 1U ) != 0 ){
		state->matrix = target->traceMatrix ;
	}else{
		memset( &state->matrix, 0, sizeof( state->matrix ) ) ;
		state->matrix.m[ 0 ][ 0 ] = 1.0F ;
		state->matrix.m[ 1 ][ 1 ] = 1.0F ;
		state->matrix.m[ 2 ][ 2 ] = 1.0F ;
		state->matrix.m[ 3 ][ 3 ] = 1.0F ;
		state->matrix.row[ 3 ] = target->xform.row[ 3 ] ;
	}
	targetDirection.vx = state->matrix.m[ 3 ][ 0 ] - matrix->m[ 3 ][ 0 ] ;
	targetDirection.vy = state->matrix.m[ 3 ][ 1 ] - matrix->m[ 3 ][ 1 ] ;
	targetDirection.vz = state->matrix.m[ 3 ][ 2 ] - matrix->m[ 3 ][ 2 ] ;
	targetDirection.vw = state->matrix.m[ 3 ][ 3 ] - matrix->m[ 3 ][ 3 ] ;
	if( fabsf( targetDirection.vx ) < 1.0e-6F &&
		fabsf( targetDirection.vy ) < 1.0e-6F &&
		fabsf( targetDirection.vz ) < 1.0e-6F ){
		targetDirection = matrix->row[ 2 ] ;
	}else{
		lengthSquared = targetDirection.vx * targetDirection.vx +
			targetDirection.vy * targetDirection.vy +
			targetDirection.vz * targetDirection.vz ;
		if( lengthSquared > 1.0e-12F ){
			inverse = 1.0F / MGS00_MathSqrtf( lengthSquared ) ;
			targetDirection.vx *= inverse ;
			targetDirection.vy *= inverse ;
			targetDirection.vz *= inverse ;
			targetDirection.vw *= inverse ;
		}
	}
	state->targetDirection = targetDirection ;
	horizontal = targetDirection ;
	horizontal.vy = 0.0F ;
	state->flags = 0 ;
	if( fabsf( horizontal.vx ) < 1.0e-6F &&
		fabsf( horizontal.vy ) < 1.0e-6F &&
		fabsf( horizontal.vz ) < 1.0e-6F ){
		state->flags = 0x11U ;
	}else{
		sideDot = john_action_missing_dot3( &horizontal,
			&matrix->row[ 0 ] ) ;
		forwardDot = john_action_missing_dot3( &horizontal,
			&matrix->row[ 2 ] ) ;
		if( sideDot > 0.0F ){
			if( forwardDot > 0.0F ){
				state->flags |= 1U ;
				if( forwardDot > 0.9238795F ){
					state->flags |= 0x11U ;
				}else if( forwardDot > 0.3826834F ){
					state->flags |= 0x809U ;
				}else{
					state->flags |= 0x409U ;
				}
			}else{
				state->flags |= 2U ;
				if( forwardDot < -0.9238795F ){
					state->flags |= 0x102U ;
				}else if( forwardDot < -0.3826834F ){
					state->flags |= 0x20aU ;
				}else{
					state->flags |= 0x40aU ;
				}
			}
		}else if( forwardDot <= 0.0F ){
			state->flags |= 2U ;
			if( forwardDot < -0.9238795F ){
				state->flags |= 0x102U ;
			}else if( forwardDot < -0.3826834F ){
				state->flags |= 0x86U ;
			}else{
				state->flags |= 0x46U ;
			}
		}else{
			state->flags |= 1U ;
			if( forwardDot > 0.9238795F ){
				state->flags |= 0x11U ;
			}else if( forwardDot > 0.3826834F ){
				state->flags |= 0x45U ;
			}else{
				state->flags |= 0x25U ;
			}
		}
	}

	if( ( target->flags & 0x200U ) != 0 ){
		state->hitDirection = target->hitDirection ;
		normalizedDirection = target->hitDirection ;
		if( fabsf( target->hitDirection.vx ) < 1.0e-6F &&
			fabsf( target->hitDirection.vy ) < 1.0e-6F &&
			fabsf( target->hitDirection.vz ) < 1.0e-6F ){
			normalizedDirection = target->hitDirection ;
		}else{
			lengthSquared = target->hitDirection.vx *
				target->hitDirection.vx + target->hitDirection.vy *
				target->hitDirection.vy + target->hitDirection.vz *
				target->hitDirection.vz ;
			if( lengthSquared > 1.0e-12F ){
				inverse = 1.0F / MGS00_MathSqrtf( lengthSquared ) ;
				normalizedDirection.vx =
					target->hitDirection.vx * inverse ;
				normalizedDirection.vy =
					target->hitDirection.vy * inverse ;
				normalizedDirection.vz =
					target->hitDirection.vz * inverse ;
				normalizedDirection.vw =
					target->hitDirection.vw * inverse ;
			}
		}
		state->normalizedHitDirection = normalizedDirection ;
	}else{
		normalizedDirection.vx = -targetDirection.vx ;
		normalizedDirection.vy = -targetDirection.vy ;
		normalizedDirection.vz = -targetDirection.vz ;
		normalizedDirection.vw = -targetDirection.vw ;
		state->hitDirection = normalizedDirection ;
		state->normalizedHitDirection = normalizedDirection ;
	}
	return 1 ;
}

void MGS00_JohnBuildRangeContact( FMATRIX const *matrix, u_long64 target,
	MGS00_CONTACT_FRAME *state )
{
	COL_OBJ *work ;

	work = COL_ResolveHandle( target ) ;
	if( work != NULL ){
		MGS00_JohnBuildRangeContactResolved( matrix, work, state ) ;
	}
}

AN_MODEL *MGS00_GetPoseCopyModel( u_long64 handle )

{
	MGS00_POSE_COPY *work ;

	work = ( MGS00_POSE_COPY * )ACT_ResolveHandle( ( u_long )handle ) ;
	return work->model ;
}

int MGS00_JohnCheckPlayerInteraction( MGS00_JOHN *john )

{
	u_long64 playerHandle ;

	if( MGS00_PlayerWork == NULL ) return 0 ;
	if( ( int )MGS00_PlayerWork->crossCount <= 0 ) return 0 ;
	memcpy( &playerHandle, &MGS00_PlayerWork->crossTag,
		sizeof( playerHandle ) ) ;
	return playerHandle == john->character.fxTag.tag ? 2 : 1 ;
}

static float *john_grabbed_pose_fade( MGS00_JOHN *john )
{
	return &john->enemyWork.action10.poseFade ;
}

static int john_grabbed_motion_ready( MGS00_JOHN *john )
{
	MGS00_MOTION_CHANNEL *state ;

	if( john->character.motion == NULL ) return 1 ;
	state = john->character.motion->channels ;
	return ( state->flags & 4 ) != 0 ;
}

static void john_grabbed_normalize( FVECTOR *vector )
{
	float lengthSquared ;
	float inverse ;

	lengthSquared = vector->vx * vector->vx +
		vector->vy * vector->vy + vector->vz * vector->vz ;
	if( lengthSquared > 1.0e-12F ){
		inverse = 1.0F / MGS00_MathSqrtf( lengthSquared ) ;
		vector->vx *= inverse ;
		vector->vy *= inverse ;
		vector->vz *= inverse ;
		vector->vw *= inverse ;
	}
}

static void john_action_missing_normalize_unchecked( FVECTOR *vector )
{
	float inverse ;

	inverse = 1.0F / MGS00_MathSqrtf(
		vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ) ;
	vector->vx *= inverse ;
	vector->vy *= inverse ;
	vector->vz *= inverse ;
	vector->vw *= inverse ;
}

static void john_action24_normalize( FVECTOR *vector )
{
	float lengthSquared ;
	float inverse ;

	if( fabsf( vector->vx ) < 1.0e-6F &&
		fabsf( vector->vy ) < 1.0e-6F &&
		fabsf( vector->vz ) < 1.0e-6F ) return ;
	lengthSquared = vector->vx * vector->vx +
		vector->vy * vector->vy + vector->vz * vector->vz ;
	if( lengthSquared <= 1.0e-12F ) return ;
	inverse = 1.0F / MGS00_MathSqrtf( lengthSquared ) ;
	vector->vx *= inverse ;
	vector->vy *= inverse ;
	vector->vz *= inverse ;
	vector->vw *= inverse ;
}

static void john_grabbed_advance( MGS00_JOHN *john )
{
	MGS00_ActionStateSetPhase( &john->character.actionState, ( short )(
		( u_short )john->character.actionState.phases[ 0 ] + 1 ) ) ;
}

static void john_action_missing_set_phase( MGS00_JOHN *john,
	short phase )
{
	MGS00_ActionStateSetPhase( &john->character.actionState, phase ) ;
}

static float john_action_missing_motion_ratio( MGS00_CHARACTER *character )
{
	MGS00_MOTION_CHANNEL *state ;

	if( character->motion == NULL ) return 1.0F ;
	state = character->motion->channels ;
	return state->playTime / state->totalTime ;
}

static int john_action_missing_motion_window( MGS00_CHARACTER *character,
	float start )
{
	MGS00_MOTION_CHANNEL *state ;

	if( character->motion == NULL ) return 1 ;
	state = character->motion->channels ;
	return state->playTime >= start && state->playTime < state->playTick + start ;
}

static void john_action_missing_transform_position( FVECTOR *output,
	FMATRIX const *matrix, FVECTOR const *input )
{
	output->vx = matrix->m[ 0 ][ 0 ] * input->vx +
		matrix->m[ 1 ][ 0 ] * input->vy +
		matrix->m[ 2 ][ 0 ] * input->vz + matrix->m[ 3 ][ 0 ] ;
	output->vy = matrix->m[ 0 ][ 1 ] * input->vx +
		matrix->m[ 1 ][ 1 ] * input->vy +
		matrix->m[ 2 ][ 1 ] * input->vz + matrix->m[ 3 ][ 1 ] ;
	output->vz = matrix->m[ 0 ][ 2 ] * input->vx +
		matrix->m[ 1 ][ 2 ] * input->vy +
		matrix->m[ 2 ][ 2 ] * input->vz + matrix->m[ 3 ][ 2 ] ;
	output->vw = matrix->m[ 3 ][ 3 ] ;
}

static void john_action_missing_rotate_vector( FVECTOR *output,
	FMATRIX const *matrix, FVECTOR const *input )
{
	output->vx = matrix->m[ 0 ][ 0 ] * input->vx +
		matrix->m[ 1 ][ 0 ] * input->vy +
		matrix->m[ 2 ][ 0 ] * input->vz ;
	output->vy = matrix->m[ 0 ][ 1 ] * input->vx +
		matrix->m[ 1 ][ 1 ] * input->vy +
		matrix->m[ 2 ][ 1 ] * input->vz ;
	output->vz = matrix->m[ 0 ][ 2 ] * input->vx +
		matrix->m[ 1 ][ 2 ] * input->vy +
		matrix->m[ 2 ][ 2 ] * input->vz ;
	output->vw = matrix->m[ 0 ][ 3 ] ;
}

static void john_grabbed_play_sound( MGS00_JOHN *john, u_int sound )
{
	SD_Play3DObject( sound,
		( void * )( size_t )john->character.daemonSlot, NULL,
		&john->character.worldMatrix.row[ 3 ], NULL ) ;
}

static void john_grabbed_begin_fall( MGS00_JOHN *john,
	FVECTOR const *direction )
{
	john->linkTarget.direction = *direction ;
	john->linkTarget.direction.vy = 0.0F ;
	john_grabbed_normalize( &john->linkTarget.direction ) ;
	john->linkTarget.direction.vx = -john->linkTarget.direction.vx ;
	john->linkTarget.direction.vy = -john->linkTarget.direction.vy ;
	john->linkTarget.direction.vz = -john->linkTarget.direction.vz ;
	john->linkTarget.direction.vw = -john->linkTarget.direction.vw ;
	john->character.groundLatch = 0 ;
	john->character.groundBlocked = 0 ;
	john->character.flags &= ~( MGS00_CHAR_AIRBORNE | MGS00_CHAR_JUMPING ) ;
	john->character.initialVerticalSpeed = direction->vy ;
	john->character.verticalSpeed = direction->vy ;
	john->character.gravity = 6.0F ;
	john->character.targetVelocity.vx = direction->vx ;
	john->character.targetVelocity.vy = 0.0F ;
	john->character.targetVelocity.vz = direction->vz ;
	john->character.targetVelocity.vw = 1.0F ;
	john->character.groundLockA = 1 ;
	john->character.flags |= MGS00_CHAR_KNOCKED_BACK ;
}

static void john_grabbed_set_pose_fade( u_long64 handle,
	float fade )
{
	MGS00_POSE_COPY *work ;

	work = ( MGS00_POSE_COPY * )
		ACT_ResolveHandle( ( u_long )handle ) ;
	if( work == NULL ) return ;
	if( fade == 0.0F ){
		MGS00_CopyModelPoseAndDestroy( handle, NULL ) ;
	}else{
		work->fade = fade ;
	}
}

static int john_grabbed_update_pose_fade( MGS00_JOHN *john,
	float rate )
{
	float	*fade ;
	AN_MODEL *model ;

	fade = john_grabbed_pose_fade( john ) ;
	*fade = ( 1.0F - rate ) * *fade ;
	if( john->tail.poseCopyHandle == 0 ) return 1 ;
	if( *fade > 0.001F ){
		john_grabbed_set_pose_fade( john->tail.poseCopyHandle, *fade ) ;
		return 0 ;
	}
	john_grabbed_set_pose_fade( john->tail.poseCopyHandle, 0.0F ) ;
	john->tail.poseCopyHandle = 0 ;
	model = john->character.model ;
	if( model != NULL ) model->flags &= ~0x300U ;
	MGS00_AttachModelEffect( john->tail.swordEffect[ 0 ], model, model,
		&model->worldMats[ 14 ] ) ;
	MGS00_AttachModelEffect( john->tail.swordEffect[ 1 ], model, model,
		&model->worldMats[ 9 ] ) ;
	john->tail.swordVisible1 = 0 ;
	john->tail.swordVisible0 = 0 ;
	return 1 ;
}

static void john_grabbed_start_attack( MGS00_JOHN *john )

{
	FVECTOR	nearPoint ;
	MGS00_ATTACK_VOLUME *volume ;

	nearPoint = john->character.worldMatrix.row[ 3 ] ;
	nearPoint.vx += 5.0F ;
	volume = john->attackVolume ;
	MGS00_AttackVolumeSetCapsule( 650.0F, volume, &nearPoint,
		&john->character.worldMatrix.row[ 3 ] ) ;
	volume->collision.damage = 50.0F ;
	volume->collision.attackSubAttributes = 18 ;
	volume->collision.attackAttributes = 0x100 ;
	volume->remaining = 5 ;
	if( volume->source != NULL ) volume->source->variant_id = 5 ;
	MGS00_AttackVolumeSetShapeMotion( volume,
		&john->character.worldMatrix, 5 ) ;
}

void MGS00_JohnCrossGrabSetAttack( MGS00_JOHN *john )

{
	FVECTOR	direction ;
	FVECTOR	nearPoint ;
	FVECTOR	farPoint ;
	FVECTOR	*target ;
	MGS00_ATTACK_VOLUME *volume ;
	float	inverse ;

	target = &john->cameraTarget.boundMatrix.row[ 3 ] ;
	direction.vx = john->character.worldMatrix.m[ 3 ][ 0 ] - target->vx ;
	direction.vy = john->character.worldMatrix.m[ 3 ][ 1 ] - target->vy ;
	direction.vz = john->character.worldMatrix.m[ 3 ][ 2 ] - target->vz ;
	direction.vw = john->character.worldMatrix.m[ 3 ][ 3 ] - target->vw ;
	direction.vy = target->vy ;
	inverse = 800.0F / MGS00_MathSqrtf(
		direction.vx * direction.vx + direction.vy * direction.vy +
		direction.vz * direction.vz ) ;
	direction.vx *= inverse ;
	direction.vy *= inverse ;
	direction.vz *= inverse ;
	direction.vw *= inverse ;
	farPoint.vx = target->vx + direction.vx ;
	farPoint.vy = target->vy + direction.vy ;
	farPoint.vz = target->vz + direction.vz ;
	farPoint.vw = target->vw + direction.vw ;
	inverse = 200.0F / MGS00_MathSqrtf(
		direction.vx * direction.vx + direction.vy * direction.vy +
		direction.vz * direction.vz ) ;
	nearPoint.vx = target->vx + direction.vx * inverse ;
	nearPoint.vy = target->vy + direction.vy * inverse ;
	nearPoint.vz = target->vz + direction.vz * inverse ;
	nearPoint.vw = target->vw + direction.vw * inverse ;
	volume = john->attackVolume ;
	MGS00_AttackVolumeSetCapsule( 550.0F, volume,
		&nearPoint, &farPoint ) ;
	volume->collision.damage = 50.0F ;
	volume->collision.attackAttributes = 0x100 ;
	volume->collision.attackSubAttributes = 0 ;
	volume->remaining = 5 ;
	if( volume->source != NULL ) volume->source->variant_id = 5 ;
	MGS00_AttackVolumeSetShapeMotion( volume,
		&john->cameraTarget.boundMatrix, 5 ) ;
}

void MGS00_JohnGrabbedByPlayerAct( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_MOTION_CHANNEL	*motionState ;
	FVECTOR				direction ;
	float				motionRatio ;
	float				*poseFade ;
	int				probe ;

	( void )time ;
	motionState = NULL ;
	if( john->rangeState.runtime.committedCollisionHandle == 0 ){
		DBG_Printf( "unexpected: no committed target (thrown) (%d) (%d)\n",
			john->debugId, ACT_TimerFrameCount ) ;
		DBG_Printf( "state:%d  command:%d\n",
			john->character.currentAction,
			john->character.actionTime ) ;
		return ;
	}
	if( john->character.actionTime == 0 ){
		john->linkTarget.commands =
			MGS00_JohnCommandRecoveryTable ;
		john->character.collisionDamage.ignoredAttackAttributes =
			MGS00_JohnCommandMask( MGS00_JohnCommandRecoveryTable ) ;
		COL_SetSphereRadius( john->character.config->bodyRadius * 0.7F,
			&john->character.collisionBody ) ;
		COL_SetSphereRadius( john->character.config->bodyRadius * 0.7F,
			&john->character.collisionSensor ) ;
		john->character.wallRadius = 100.0F ;
		john->character.flags |= MGS00_CHAR_RADIUS_LOCK ;
		direction = john->rangeState.runtime.contactState.targetDirection ;
		direction.vy = 100.0F ;
		john_grabbed_begin_fall( john, &direction ) ;
		MGS00_CharacterConfigureMotion( &john->character,
			51, 0, 30, 0, 0, -1 ) ;
	}

	switch( john->character.actionState.phases[ 0 ] ){
	case 0:
		MGS00_CharacterFaceDirection( 0.1F, &john->character,
			&john->linkTarget.direction ) ;
		john_grabbed_start_attack( john ) ;
		*john_grabbed_pose_fade( john ) = 1.0F ;
		john_grabbed_advance( john ) ;
		break ;
	case 1:
		john->character.modelScale = 0.01F ;
		MGS00_CharacterFaceDirection( 0.1F, &john->character,
			&john->linkTarget.direction ) ;
		john_grabbed_update_pose_fade( john, 0.01F ) ;
		direction = john->character.targetVelocity ;
		if( fabsf( direction.vx ) >= 1.0e-6F ||
			fabsf( direction.vy ) >= 1.0e-6F ||
			fabsf( direction.vz ) >= 1.0e-6F ){
			john_grabbed_normalize( &direction ) ;
		}
		if( john->character.grounded == 0 ){
			probe = MGS00_CharacterProbeDirection(
				john->character.config->wallRadius + 50.0F,
				&john->character, &direction, 1 ) ;
			if( probe == 1 ){
				DBG_Printf( "hit a wall\n" ) ;
				john_grabbed_play_sound( john, 4207 ) ;
				john->character.actionState.phases[ 0 ] = 10 ;
				john->character.actionState.timers[ 0 ] = 0 ;
				john->character.actionState.phases[ 3 ] = 0 ;
				john->character.actionState.phases[ 2 ] = 0 ;
				john->character.actionState.phases[ 1 ] = 0 ;
				john->character.actionState.timers[ 3 ] = 0 ;
				john->character.actionState.timers[ 2 ] = 0 ;
				john->character.actionState.timers[ 1 ] = 0 ;
				break ;
			}
		}
		john_grabbed_start_attack( john ) ;
		if( john->character.grounded != 0 ){
			john_grabbed_play_sound( john, 4133 ) ;
			john->character.groundLockB = 1 ;
			john->character.flags |= ( MGS00_CHAR_AUX_COLLISION | MGS00_CHAR_AUX_BLEND ) ;
			john->character.groundBlend =
				john->character.config->wallRadius * 0.5F ;
			john->character.groundTarget =
				john->character.config->wallRadius ;
			john->character.groundRate = 0.2F ;
			MGS00_CharacterConfigureMotion( &john->character,
				53, 0, 30, 0, 0, -1 ) ;
			john_grabbed_advance( john ) ;
		}
		break ;
	case 2:
		MGS00_CharacterFaceDirection( 1.0F, &john->character,
			&john->linkTarget.direction ) ;
		john->character.targetVelocity.vx *= 0.8F ;
		john->character.targetVelocity.vz *= 0.8F ;
		MGS00_CharacterUpdateGroundModel( &john->character ) ;
		john_grabbed_update_pose_fade( john, 0.01F ) ;
		if( john_grabbed_motion_ready( john ) != 0 ){
			john->character.groundLockA = 0 ;
			john->character.flags &= ~MGS00_CHAR_KNOCKED_BACK ;
			john->character.gravity = 24.5F ;
			MGS00_CharacterConfigureMotion( &john->character,
				57, 0, 30, 0, 0, -1 ) ;
			john->damage.base.state.flags =
				( john->damage.base.state.flags & 0x8fffffffU ) |
				0x10000000U ;
			john_grabbed_advance( john ) ;
		}
		break ;
	case 3:
		MGS00_CharacterUpdateGroundModel( &john->character ) ;
		if( john_grabbed_update_pose_fade( john, 0.02F ) != 0 ){
			MGS00_StateMachineDecide( &john->stateMachine ) ;
			john_grabbed_advance( john ) ;
		}
		break ;
	case 10:
		john->character.targetVelocity.vx *= 0.8F ;
		john->character.targetVelocity.vz *= 0.8F ;
		MGS00_CharacterFaceDirection( 1.0F, &john->character,
			&john->linkTarget.direction ) ;
		MGS00_CharacterConfigureMotion( &john->character,
			102, 0, 30, 0, 0, -1 ) ;
		john->character.applyMotionRoot = 0 ;
		john->character.flags |= ( MGS00_CHAR_AUX_COLLISION | MGS00_CHAR_AUX_BLEND ) ;
		john->character.groundBlend =
			john->character.config->wallRadius * 0.5F ;
		john->character.groundTarget =
			john->character.config->wallRadius ;
		john->character.groundRate = 0.05F ;
		*john_grabbed_pose_fade( john ) = 1.0F ;
		john_grabbed_advance( john ) ;

	case 11:
		john->character.targetVelocity.vx *= 0.8F ;
		john->character.targetVelocity.vz *= 0.8F ;
		MGS00_CharacterUpdateGroundModel( &john->character ) ;
		motionRatio = 1.0F ;
		if( john->character.motion != NULL ){
			motionState = john->character.motion->channels ;
			motionRatio = motionState->playTime / motionState->totalTime ;
		}
		if( motionRatio > 0.95F && john->character.motion != NULL ){
			motionState->flags |= MGS00_MOTION_CHANNEL_HELD ;
		}
		if( john->character.grounded != 0 ){
			john->character.applyMotionRoot = 0 ;
			john_grabbed_play_sound( john, 4133 ) ;
			john->character.velocity.vx = 0.0F ;
			john->character.velocity.vy = 0.0F ;
			john->character.velocity.vz = 0.0F ;
			john->character.velocity.vw = 1.0F ;
			john->character.targetVelocity = john->character.velocity ;
			john->character.groundLockA = 0 ;
			john->character.flags &= ~MGS00_CHAR_KNOCKED_BACK ;
			john->character.gravity = 24.5F ;
			MGS00_CharacterConfigureMotion( &john->character,
				52, 0, 30, 0, 0, -1 ) ;
			john->damage.base.state.flags =
				( john->damage.base.state.flags & 0x8fffffffU ) |
				0x10000000U ;
			john_grabbed_advance( john ) ;
		}
		break ;
	case 12:
		MGS00_CharacterUpdateGroundModel( &john->character ) ;
		john->character.actionState.timers[ 0 ] += 5 ;
		if( john->character.actionState.timers[ 0 ] >= 140 &&
			john->character.actionState.timers[ 0 ] < 145 ){
			john_grabbed_play_sound( john, 4133 ) ;
		}
		poseFade = john_grabbed_pose_fade( john ) ;
		*poseFade *= 0.93F ;
		if( *poseFade > 0.001F ){
			if( john->tail.poseCopyHandle != 0 ){
				john_grabbed_set_pose_fade(
					john->tail.poseCopyHandle, *poseFade ) ;
			}
		}else if( john->tail.poseCopyHandle != 0 ){
			john_grabbed_set_pose_fade(
				john->tail.poseCopyHandle, 0.0F ) ;
			john->tail.poseCopyHandle = 0 ;
			if( john->character.model != NULL ){
				john->character.model->flags &= ~0x300U ;
			}
			MGS00_AttachModelEffect( john->tail.swordEffect[ 0 ],
				john->character.model, john->character.model,
				&john->character.model->worldMats[ 14 ] ) ;
			MGS00_AttachModelEffect( john->tail.swordEffect[ 1 ],
				john->character.model, john->character.model,
				&john->character.model->worldMats[ 9 ] ) ;
			john->tail.swordVisible1 = 0 ;
			john->tail.swordVisible0 = 0 ;
		}
		if( john_grabbed_motion_ready( john ) != 0 ){
			MGS00_CharacterConfigureMotion( &john->character,
				58, 0, 30, 0, 0, -1 ) ;
			john->damage.base.state.flags =
				( john->damage.base.state.flags & 0x8fffffffU ) |
				0x40000000U ;
			DBG_Printf( "slide-down -> knockdown : %d (%d)\n",
				john->debugId, ACT_TimerFrameCount ) ;
			MGS00_StateMachineDecide( &john->stateMachine ) ;
			john_grabbed_advance( john ) ;
		}
		break ;
	default:
		break ;
	}
}

void MGS00_JohnCrossGrabAct( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	AN_MODEL	*model ;
	FVECTOR		direction ;
	COL_OBJ *released ;
	u_long64	target ;
	u_int		cameraState ;
	u_int		seed ;
	u_int		modelEffectState ;
	int		phase ;

	if( john->rangeState.runtime.committedCollisionHandle == 0 ){
		DBG_Printf( "unexpected: no committed target (grab 1) (%d) (%d)\n",
			john->debugId, ACT_TimerFrameCount ) ;
		DBG_Printf( "state:%d  command:%d\n",
			john->character.currentAction,
			john->character.actionTime ) ;
		return ;
	}
	if( john->character.actionTime == 0 ){
		MGS00_CharacterConfigureMotion( &john->character,
			54, 0, 30, 0, 0, -1 ) ;
		COL_SetHitPriority( 0.8F,
			&john->character.collisionDamage, 101 ) ;
		COL_SetHitPriority( 0.8F,
			&john->character.collisionSensor, 101 ) ;
		COL_SetHitPriority( 0.8F,
			&john->character.collisionBody, 101 ) ;
		MGS00_NewJointBurst( -80.0F,
			&john->character.model->worldMats[ 0 ].row[ 3 ],
			&john->character.worldMatrix.row[ 2 ], 1 ) ;
	}
	if( ( u_int )time < 30U ){
		seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
		random_seed = seed ;
		if( ( seed & 0x100U ) != 0 ){
			direction = john->character.model->worldMats[ 0 ].row[ 2 ] ;
			direction.vx *= 10.0F ;
			direction.vy *= 10.0F ;
			direction.vz *= 10.0F ;
			direction.vw *= 10.0F ;
			MGS00_NewJohnAction11Debris(
				john->character.model->worldMats,
				&john->character.model->worldMats[ 0 ].row[ 3 ],
				&direction ) ;
			MGS00_NewJohnCrossGrabSpray(
				&john->character.model->worldMats[ 0 ].row[ 3 ],
				&direction, 0xff000080U ) ;
		}
	}

	phase = john->character.actionState.phases[ 0 ] ;
	if( phase == 0 ){
		cameraState = CAM_TargetLock( &john->cameraTarget ) ;
		if( cameraState == 1 ){
			if( john->tail.poseCopyHandle == 0 ){
				john->tail.poseCopyHandle = MGS00_NewPoseCopy( 0,
					john->linkTarget.modelResourceId,
					john->character.model ) ;
				if( john->tail.poseCopyHandle != 0 ){
					if( john->character.model != NULL ){
						john->character.model->flags |= 0x300U ;
					}
					model = MGS00_GetPoseCopyModel(
						john->tail.poseCopyHandle ) ;
					if( model != NULL ){
						modelEffectState = john->modelEffect.attachmentFlags ;
						MGS00_AttachModelEffect(
							john->tail.swordEffect[ 0 ],
							john->tail.model[ 0 ], model,
							&model->worldMats[ 14 ] ) ;
						MGS00_AttachModelEffect(
							john->tail.swordEffect[ 1 ],
							john->tail.model[ 1 ], model,
							&model->worldMats[ 9 ] ) ;
						john->tail.swordVisible1 =
							( modelEffectState & 2U ) != 0 ? -1 : 1 ;
						john->tail.swordVisible0 =
							( modelEffectState & 4U ) != 0 ? -1 : 1 ;
					}
				}
			}
			john_grabbed_advance( john ) ;
		}else if( ( int )cameraState < 0 ){
			DBG_Printf( "grab failed: %d\n",
				ACT_TimerFrameCount ) ;
			MGS00_StateMachineDecide( &john->stateMachine ) ;
		}
		return ;
	}
	if( phase != 1 ) return ;

	john->character.groundEnabled = 0 ;
	john->character.modelScale = 1.0e-8F ;
	john->character.groundMode = 0 ;
	cameraState = CAM_AttachUpdate( &john->cameraTarget,
		&john->character.modelMatrix ) ;
	john->character.worldMatrix.row[ 3 ] =
		john->character.modelMatrix.row[ 3 ] ;
	if( ( int )cameraState < 0 ){
		DBG_Printf( "error: detached %d\n",
			ACT_TimerFrameCount ) ;
		MGS00_StateMachineRequest( &john->stateMachine, MGS00_JOHN_STATE_01, MGS00_JOHN_ACTION_COMBAT_25, 1 ) ;
		return ;
	}
	if( cameraState == 1 ){
		DBG_Printf( " released %d\n",
			ACT_TimerFrameCount ) ;
		john->damage.base.state.hitSuppressionTime = 100 ;
		john->damage.base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
		MGS00_StateMachineRequest( &john->stateMachine, MGS00_JOHN_STATE_01, MGS00_JOHN_ACTION_COMBAT_25, 1 ) ;
		return ;
	}
	if( cameraState == 2 || cameraState == 4 ){
		released = CAM_AttachReleaseTarget( &john->cameraTarget ) ;
		if( released != NULL ){
			target = released->handle ;
			john->rangeState.runtime.selectedCollisionHandle = target ;
			MGS00_EnemyResetRangeContact(
				&john->rangeState.runtime.contactState ) ;
			MGS00_JohnBuildRangeContact( &john->character.worldMatrix,
				target, &john->rangeState.runtime.contactState ) ;
			if( cameraState == 2 ){
				john->character.worldMatrix =
					john->character.modelMatrix ;
				john->character.worldMatrix.m[ 1 ][ 0 ] = 0.0F ;
				john->character.worldMatrix.m[ 1 ][ 1 ] = 1.0F ;
				john->character.worldMatrix.m[ 1 ][ 2 ] = 0.0F ;
				john->character.worldMatrix.m[ 1 ][ 3 ] = 0.0F ;
				john_action_missing_normalize_unchecked(
					&john->character.worldMatrix.row[ 0 ] ) ;
				john_action_missing_normalize_unchecked(
					&john->character.worldMatrix.row[ 2 ] ) ;
			}
			if( MGS00_JohnUpdateRangeRuntime(
				&john->rangeState.runtime ) != 0 ){
				if( cameraState == 2 ){
					john->damage.base.state.hitSuppressionTime = 15 ;
					john->damage.base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
					MGS00_JohnCrossGrabSetAttack( john ) ;
					MGS00_StateMachineRequest(
						&john->stateMachine, MGS00_JOHN_STATE_DAMAGE, MGS00_JOHN_ACTION_HELD, 1 ) ;
					return ;
				}
				if( MGS00_JohnCanUseHeavyReaction( john ) != 0 ){
					john->damage.base.state.hitSuppressionTime = 100 ;
					john->damage.base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
					MGS00_StateMachineRequest(
						&john->stateMachine, MGS00_JOHN_STATE_DAMAGE, MGS00_JOHN_ACTION_SHATTER, 100 ) ;
					return ;
				}
			}
		}
		john->damage.base.state.hitSuppressionTime = 30 ;
		john->damage.base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
		MGS00_StateMachineRequest( &john->stateMachine, MGS00_JOHN_STATE_01, MGS00_JOHN_ACTION_COMBAT_25, 1 ) ;
		return ;
	}

	memcpy( john->character.worldMatrix.m[ 0 ],
		john->cameraTarget.boundMatrix.m[ 0 ], sizeof( FVECTOR ) ) ;
	memcpy( john->character.worldMatrix.m[ 1 ],
		john->cameraTarget.boundMatrix.m[ 1 ], sizeof( FVECTOR ) ) ;
	memcpy( john->character.worldMatrix.m[ 2 ],
		john->cameraTarget.boundMatrix.m[ 2 ], sizeof( FVECTOR ) ) ;
	if( ( john->damage.base.state.eventFlags & 0x20U ) != 0 ){
		MGS00_JohnCrossGrabSetAttack( john ) ;
		john->damage.base.state.eventFlags &= ~0x20U ;
	}
}

void MGS00_JohnCrossGrabDrillAct( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	AN_MODEL	*model ;
	FVECTOR		direction ;
	FVECTOR		position ;
	FVECTOR		oldPosition ;
	MGS00_DAMAGE_STATE *damage ;
	float		directionDot ;
	float		fade ;
	u_int		cameraState ;
	u_int		seed ;
	u_short		phase ;
	short		substate ;
	int		timer ;

	( void )time ;
	if( john->rangeState.runtime.committedCollisionHandle == 0 ){
		DBG_Printf( "unexpected: no committed target (grab 2) (%d) (%d)\n",
			john->debugId, ACT_TimerFrameCount ) ;
		DBG_Printf( "state:%d  command:%d\n",
			john->character.currentAction,
			john->character.actionTime ) ;
		return ;
	}

	model = john->character.model ;
	direction = model->worldMats[ 4 ].row[ 2 ] ;
	direction.vx *= 80.0F ;
	direction.vy *= 80.0F ;
	direction.vz *= 80.0F ;
	direction.vw *= 80.0F ;
	seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	random_seed = seed ;
	if( ( ( seed >> 16 ) & 7U ) == 0 ){
		MGS00_NewJohnCrossGrabSpray(
			model != NULL ?
				&model->worldMats[ 4 ].row[ 3 ] : NULL,
			&direction, 0xff000080U ) ;
	}

	if( john->character.actionTime == 0 ){
		MGS00_JohnSetHeadBloodHidden( john, 1 ) ;
		MGS00_CharacterConfigureMotion( &john->character,
			54, 0, 30, 0, 0, -1 ) ;
		COL_SetHitPriority( 0.8F,
			&john->character.collisionDamage, 103 ) ;
		COL_SetHitPriority( 0.8F,
			&john->character.collisionSensor, 103 ) ;
		COL_SetHitPriority( 0.8F,
			&john->character.collisionBody, 103 ) ;
		seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
		random_seed = seed ;
		MGS00_JohnPlayFallSound( john, seed ) ;
		damage = &john->damage.base.state ;
		MGS00_JohnApplyDamage( &john->damage,
			( int )john->rangeState.runtime.damage,
			john->rangeState.runtime.sourceGroupId ) ;
		if( damage->current <= 0 ){
			FX_ObjTagDispatch( john->rangeState.runtime.effectTag, 2,
				&john->character.fxTag,
				&john->character.collisionDamage,
				&john->rangeState.runtime.contactState.hitDirection,
				NULL ) ;
		}

		position = john->rangeState.runtime.contactState.matrix.row[ 3 ] ;
		position.vx -= john->character.worldMatrix.m[ 3 ][ 0 ] ;
		position.vy -= john->character.worldMatrix.m[ 3 ][ 1 ] ;
		position.vz -= john->character.worldMatrix.m[ 3 ][ 2 ] ;
		position.vw -= john->character.worldMatrix.m[ 3 ][ 3 ] ;
		position.vy = 0.0F ;
		john_action24_normalize( &position ) ;
		directionDot = position.vx *
			john->character.worldMatrix.m[ 2 ][ 0 ] +
			position.vy * john->character.worldMatrix.m[ 2 ][ 1 ] +
			position.vz * john->character.worldMatrix.m[ 2 ][ 2 ] ;
		DBG_Printf( "_fin : %f\n",
			( double )directionDot ) ;
		if( directionDot < 0.0F ){
			DBG_Printf( "back side\n" ) ;
			CAM_TargetBuildRotationMatrix( 0.0F, 0.0F, 0.0F,
				&john->cameraTarget ) ;
		}else{
			CAM_TargetBuildRotationMatrix( 0.0F, 3.1415927F, 0.0F,
				&john->cameraTarget ) ;
		}
		john->cameraTarget.positionOffset.vx = 0.0F ;
		john->cameraTarget.positionOffset.vy = 300.0F ;
		john->cameraTarget.positionOffset.vz = 1400.0F ;
		john->cameraTarget.positionOffset.vw = 1.0F ;
		MGS00_NewImpactMist(
			model != NULL ?
				&model->worldMats[ 4 ].row[ 3 ] : NULL,
			model != NULL ?
				&model->worldMats[ 4 ].row[ 2 ] : NULL ) ;
	}

	phase = ( u_short )john->character.actionState.phases[ 0 ] ;
	if( phase == 0 ){
		cameraState = CAM_TargetLock( &john->cameraTarget ) ;
		if( cameraState == 1 ){
			john_grabbed_advance( john ) ;
		}else if( ( int )cameraState < 0 ){
			MGS00_StateMachineDecide( &john->stateMachine ) ;
		}
	}else if( phase == 1 ){
		if( john->character.grounded != 0 ){
			john->character.rigGroundAdjust = 60.0F ;
		}
		oldPosition = john->character.worldMatrix.row[ 3 ] ;
		cameraState = CAM_AttachUpdate( &john->cameraTarget,
			&john->character.worldMatrix ) ;
		john->character.worldMatrix.m[ 3 ][ 1 ] = oldPosition.vy ;
		if( ( int )cameraState < 0 ){
			DBG_Printf( "error: detached %d\n",
				ACT_TimerFrameCount ) ;
			MGS00_StateMachineRequest(
				&john->stateMachine, MGS00_JOHN_STATE_01, MGS00_JOHN_ACTION_COMBAT_25, 1 ) ;
			return ;
		}
		if( cameraState == 1 ){
			DBG_Printf( " released %d\n",
				ACT_TimerFrameCount ) ;
			john->damage.base.state.hitSuppressionTime = 100 ;
			john->damage.base.state.flags |= phase ;
			MGS00_StateMachineRequest(
				&john->stateMachine, MGS00_JOHN_STATE_01, MGS00_JOHN_ACTION_COMBAT_25, 1 ) ;
			return ;
		}
		if( cameraState == 2 ){
			DBG_Printf( "was thrown %d\n",
				ACT_TimerFrameCount ) ;
			john->damage.base.state.hitSuppressionTime = 100 ;
			john->damage.base.state.flags |= phase ;
			MGS00_StateMachineRequest(
				&john->stateMachine, MGS00_JOHN_STATE_01, MGS00_JOHN_ACTION_COMBAT_25, 1 ) ;
			return ;
		}
		if( cameraState == 3 ){
			DBG_Printf( "was torn apart %d\n",
				ACT_TimerFrameCount ) ;
			john->damage.base.state.hitSuppressionTime = 100 ;
			john->damage.base.state.flags |= phase ;
			MGS00_StateMachineRequest(
				&john->stateMachine, MGS00_JOHN_STATE_DAMAGE, MGS00_JOHN_ACTION_HIT_11, 1 ) ;
			return ;
		}
		if( cameraState == 4 ){
			DBG_Printf( " detaching. %d\n",
				ACT_TimerFrameCount ) ;
			john->damage.base.state.hitSuppressionTime = 100 ;
			john->damage.base.state.flags |= phase ;
			MGS00_StateMachineRequest(
				&john->stateMachine, MGS00_JOHN_STATE_01, MGS00_JOHN_ACTION_COMBAT_25, 1 ) ;
			return ;
		}

		substate = john->character.secondaryActionState.phases[ 3 ] ;
		if( substate == 0 ){
			john->character.secondaryActionState.timers[ 3 ] = 0 ;
			john->character.secondaryActionState.phases[ 3 ] = 1 ;
			substate = 1 ;
		}
		fade = john->tail.materialFade + 10.0F ;
		if( fade > 250.0F ) fade = 250.0F ;
		john->tail.materialFade = fade ;
	}

	substate = john->character.secondaryActionState.phases[ 3 ] ;
	if( substate == 1 ){
		john->character.secondaryActionState.phases[ 3 ] = 2 ;
		john->character.secondaryActionState.timers[ 0 ] = 40 ;
		john->character.secondaryActionState.timers[ 3 ] = 0 ;
	}else if( substate == 2 ){
		timer = ( int )john->character.secondaryActionState.timers[ 0 ] - 5 ;
		john->character.secondaryActionState.timers[ 0 ] = ( u_int )timer ;
		if( timer <= 0 ){
			SD_Play3DObject( 0x000e10e2U,
				( void * )( size_t )john->character.daemonSlot,
				NULL,
				&john->character.worldMatrix.row[ 3 ],
				NULL ) ;
			john->character.secondaryActionState.phases[ 3 ] = 3 ;
			john->character.secondaryActionState.timers[ 3 ] = 0 ;
		}
	}
}

void MGS00_JohnAction26Act( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_MOTION_CHANNEL *motionState ;
	MGS00_CHARACTER *playerCharacter ;
	AN_MODEL	*model ;
	FVECTOR		direction ;
	FVECTOR		local ;
	FVECTOR		position ;
	float		lengthSquared ;
	float		inverse ;
	float		ratio ;
	short		phase ;
	short		playerMotion ;
	int		motionTime ;
	int		startTime ;

	( void )time ;
	playerCharacter = &MGS00_PlayerWork->character ;
	if( john->character.actionTime == 0 ){
		DBG_Printf( "JOHN: cross start act first frame (%d) (%d)\n",
			john->debugId, ACT_TimerFrameCount ) ;
		COL_SetHitPriority( 0.5F,
			&john->character.collisionDamage, 102 ) ;
		COL_SetHitPriority( 0.5F,
			&john->character.collisionSensor, 102 ) ;
		COL_SetHitPriority( 0.5F,
			&john->character.collisionBody, 102 ) ;
		john->character.velocity.vx = 0.0F ;
		john->character.velocity.vy = 0.0F ;
		john->character.velocity.vz = 0.0F ;
		john->character.velocity.vw = 1.0F ;
		john->character.targetVelocity = john->character.velocity ;
		MGS00_CharacterConfigureMotion( &john->character,
			110, 1, 25, 0, 0, -1 ) ;

		direction.vx = MGS00_PlayerPosition->vx -
			john->character.worldMatrix.m[ 3 ][ 0 ] ;
		direction.vy = MGS00_PlayerPosition->vy -
			john->character.worldMatrix.m[ 3 ][ 1 ] ;
		direction.vz = MGS00_PlayerPosition->vz -
			john->character.worldMatrix.m[ 3 ][ 2 ] ;
		direction.vw = MGS00_PlayerPosition->vw -
			john->character.worldMatrix.m[ 3 ][ 3 ] ;
		lengthSquared = direction.vx * direction.vx +
			direction.vy * direction.vy +
			direction.vz * direction.vz ;
		if( lengthSquared > 1.0e-12F ){
			inverse = 1.0F / MGS00_MathSqrtf( lengthSquared ) ;
			john->linkTarget.direction.vx = direction.vx * inverse ;
			john->linkTarget.direction.vy = direction.vy * inverse ;
			john->linkTarget.direction.vz = direction.vz * inverse ;
			john->linkTarget.direction.vw = direction.vw * inverse ;
		}
		inverse = 800.0F / MGS00_MathSqrtf( lengthSquared ) ;
		direction.vx *= inverse ;
		direction.vy *= inverse ;
		direction.vz *= inverse ;
		direction.vw *= inverse ;
		direction.vy += 100.0F ;
		model = john->character.model ;
		position = model->worldMats[ 2 ].row[ 3 ] ;
		position.vx += direction.vx ;
		position.vy += direction.vy ;
		position.vz += direction.vz ;
		position.vw += direction.vw ;
		MGS00_JohnSpawnBurstAtPosition( john, &position ) ;
		john->rangeState.runtime.grabBurstCount = 0 ;
		john->enemyWork.counterSet0[ 0 ] = 0 ;
		john->enemyWork.vector[ 0 ].vx = 0.0F ;
		john->enemyWork.vector[ 0 ].vy = 0.0F ;
		john->enemyWork.vector[ 0 ].vz = 0.0F ;
		john->enemyWork.vector[ 0 ].vw = 1.0F ;
	}

	john->linkTarget.direction =
		john->character.worldMatrix.row[ 2 ] ;
	direction.vx = MGS00_PlayerPosition->vx -
		john->character.worldMatrix.m[ 3 ][ 0 ] ;
	direction.vy = MGS00_PlayerPosition->vy -
		john->character.worldMatrix.m[ 3 ][ 1 ] ;
	direction.vz = MGS00_PlayerPosition->vz -
		john->character.worldMatrix.m[ 3 ][ 2 ] ;
	direction.vw = MGS00_PlayerPosition->vw -
		john->character.worldMatrix.m[ 3 ][ 3 ] ;
	if( fabsf( direction.vx ) >= 1.0e-6F ||
		fabsf( direction.vy ) >= 1.0e-6F ||
		fabsf( direction.vz ) >= 1.0e-6F ){
		lengthSquared = direction.vx * direction.vx +
			direction.vy * direction.vy +
			direction.vz * direction.vz ;
		if( lengthSquared > 1.0e-12F ){
			inverse = 1.0F / MGS00_MathSqrtf( lengthSquared ) ;
			john->linkTarget.direction.vx = direction.vx * inverse ;
			john->linkTarget.direction.vy = direction.vy * inverse ;
			john->linkTarget.direction.vz = direction.vz * inverse ;
			john->linkTarget.direction.vw = direction.vw * inverse ;
		}
	}
	MGS00_CharacterFaceDirection( 0.1F,
		&john->character, &john->linkTarget.direction ) ;
	john->actionCooldown = 25 ;
	playerMotion = playerCharacter->motionNo[ 0 ] ;
	if( john->character.motionNo[ 0 ] == 110 ||
		john->character.motionNo[ 0 ] == ( short )john->jointMap[ 0 ] ){
		if( john->character.grounded != 0 ){
			john->character.rigGroundAdjust = 60.0F ;
		}
	}

	if( john->enemyWork.counterSet0[ 0 ] != 0 ){
		direction = john->enemyWork.vector[ 0 ] ;
		direction.vx -= john->character.worldMatrix.m[ 3 ][ 0 ] ;
		direction.vy -= john->character.worldMatrix.m[ 3 ][ 1 ] ;
		direction.vz -= john->character.worldMatrix.m[ 3 ][ 2 ] ;
		direction.vw -= john->character.worldMatrix.m[ 3 ][ 3 ] ;
		direction.vy = 0.0F ;
		lengthSquared = direction.vx * direction.vx +
			direction.vy * direction.vy +
			direction.vz * direction.vz ;
		if( MGS00_MathSqrtf( lengthSquared ) > 30.0F ){
			inverse = 20.0F / MGS00_MathSqrtf( lengthSquared ) ;
			john->character.worldMatrix.m[ 3 ][ 0 ] +=
				direction.vx * inverse ;
			john->character.worldMatrix.m[ 3 ][ 1 ] +=
				direction.vy * inverse ;
			john->character.worldMatrix.m[ 3 ][ 2 ] +=
				direction.vz * inverse ;
		}else{
			john->character.worldMatrix.m[ 3 ][ 0 ] =
				john->enemyWork.vector[ 0 ].vx ;
			john->character.worldMatrix.m[ 3 ][ 1 ] =
				john->enemyWork.vector[ 0 ].vy ;
			john->character.worldMatrix.m[ 3 ][ 2 ] =
				john->enemyWork.vector[ 0 ].vz ;
		}
	}

	phase = ( u_short )john->character.actionState.phases[ 0 ] ;
	switch( phase ){
	case 0:
		if( MGS00_JohnCheckPlayerInteraction( john ) == 2 ){
			if( john->character.motionNo[ 0 ] == 110 ){
				john_action_missing_set_phase( john, 99 ) ;
			}else{
				john_action_missing_set_phase( john, 80 ) ;
			}
		}
		if( playerMotion == 346 ){
			MGS00_CharacterConfigureMotion( &john->character,
				33, 1, 60, 0, 0, -1 ) ;
			if( john->character.motion != NULL ){
				MGS00_MotionSetSpeed( 4.5F,
					john->character.motion ) ;
			}
			john_grabbed_advance( john ) ;
		}
		break ;
	case 1:
		john->enemyWork.counterSet0[ 0 ] = 1 ;
		local.vx = 2.0F ;
		local.vy = 0.0F ;
		local.vz = 1610.0F ;
		local.vw = 1.0F ;
		john_action_missing_rotate_vector(
			&position, MGS00_PlayerMatrix, &local ) ;
		position.vx += MGS00_PlayerPosition->vx ;
		position.vy += MGS00_PlayerPosition->vy ;
		position.vz += MGS00_PlayerPosition->vz ;
		position.vw += MGS00_PlayerPosition->vw ;
		john->enemyWork.vector[ 0 ] = position ;
		john_grabbed_advance( john ) ;
		break ;
	case 2:
		if( playerMotion != 346 ){
			john_action_missing_set_phase( john, 80 ) ;
			DBG_Printf( "@@@@@@@@@@@@@ A\n" ) ;
			break ;
		}
		ratio = john_action_missing_motion_ratio( &john->character ) ;
		switch( john->character.motionNo[ 0 ] ){
		case 33:
			if( ratio <= 0.13F ) break ;
			motionState = playerCharacter->motion != NULL ?
				playerCharacter->motion->channels : NULL ;
			motionTime = motionState != NULL ?
				( int )motionState->playTime : 0x4b18967f ;
			startTime = motionTime - 105 ;
			DBG_Printf( "PlayerMotFrm %f (%d)\n",
				( double )( motionState != NULL ?
					motionState->playTime : 9999999.0F ), startTime ) ;
			if( startTime < 0 ){
				startTime = ( ( -startTime + 1 ) / 5 ) * 5 + 5 ;
				DBG_Printf( "brief motion hold : %d\n",
					startTime ) ;
				MGS00_CharacterConfigureMotion( &john->character,
					29, 1, 30, 0, 0, -1 ) ;
				if( john->character.motion != NULL ){
					john->character.motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
				}
				john->character.motionTransitionTime = startTime ;
				john->character.flags |= MGS00_CHAR_MOTION_TRANSITION ;
			}else if( startTime > 0 ){
				DBG_Printf( "playing motion from midway\n" ) ;
				startTime = ( startTime / 5 ) * 5 + 5 ;
				DBG_Printf( "StartFrame : %d\n",
					startTime ) ;
				MGS00_CharacterConfigureMotion( &john->character,
					29, 1, 30, 0, startTime, -1 ) ;
			}else{
				MGS00_CharacterConfigureMotion( &john->character,
					29, 1, 30, 0, 0, -1 ) ;
			}
			break ;
		case 29:
			if( john_action_missing_motion_window(
				&john->character, 25.0F ) && playerMotion == 346 ){
				DBG_Printf( "--------- effect set 1\n" ) ;
				local.vx = 0.0F ;
				local.vy = 100.0F ;
				local.vz = 0.0F ;
				local.vw = 1.0F ;
				john_action_missing_transform_position( &position,
					&john->character.model->worldMats[ 14 ], &local ) ;
				MGS00_JohnSpawnBurstAtPosition( john, &position ) ;
				john->rangeState.runtime.grabBurstCount++ ;
			}
			if( ratio > 0.5F ){
				MGS00_CharacterConfigureMotion( &john->character,
					30, 1, 30, 0, 0, -1 ) ;
				john->enemyWork.counterSet0[ 0 ] = 0 ;
			}
			break ;
		case 30:
			if( john_action_missing_motion_window(
				&john->character, 20.0F ) && playerMotion == 346 ){
				DBG_Printf( "--------- effect set 2\n" ) ;
				local.vx = 0.0F ;
				local.vy = 120.0F ;
				local.vz = 0.0F ;
				local.vw = 1.0F ;
				john_action_missing_transform_position( &position,
					&john->character.model->worldMats[ 9 ], &local ) ;
				MGS00_JohnSpawnBurstAtPosition( john, &position ) ;
				john->rangeState.runtime.grabBurstCount++ ;
			}
			if( ratio > 0.42F ){
				MGS00_CharacterConfigureMotion( &john->character,
					31, 1, 30, 0, 0, -1 ) ;
			}
			break ;
		case 31:
			if( john_action_missing_motion_window(
				&john->character, 25.0F ) && playerMotion == 346 ){
				DBG_Printf( "--------- effect set 3\n" ) ;
				local.vx = 0.0F ;
				local.vy = 200.0F ;
				local.vz = 0.0F ;
				local.vw = 1.0F ;
				john_action_missing_transform_position( &position,
					&john->character.model->worldMats[ 9 ], &local ) ;
				MGS00_JohnSpawnBurstAtPosition( john, &position ) ;
				john->rangeState.runtime.grabBurstCount++ ;
			}
			if( ratio > 0.42F ){
				MGS00_CharacterConfigureMotion( &john->character,
					32, 1, 30, 0, 0, -1 ) ;
			}
			break ;
		case 32:
			if( john_action_missing_motion_window(
				&john->character, 30.0F ) && playerMotion == 346 ){
				DBG_Printf( "--------- effect set 4\n" ) ;
				local.vx = 0.0F ;
				local.vy = 200.0F ;
				local.vz = 0.0F ;
				local.vw = 1.0F ;
				john_action_missing_transform_position( &position,
					&john->character.model->worldMats[ 14 ], &local ) ;
				MGS00_JohnSpawnBurstAtPosition( john, &position ) ;
				john->rangeState.runtime.grabBurstCount++ ;
			}
			if( playerMotion == 346 &&
				john_action_missing_motion_ratio( playerCharacter ) < 0.2F ){
				motionState = playerCharacter->motion != NULL ?
					playerCharacter->motion->channels : NULL ;
				MGS00_CharacterConfigureMotion( &john->character,
					33, 1, 10, 0,
					motionState != NULL ? ( int )motionState->playTime :
						0x4b18967f, -1 ) ;
				DBG_Printf( "A: @@@@@@@@@ Go2 step 1\n" ) ;
				john_action_missing_set_phase( john, 1 ) ;
				break ;
			}
			if( ratio > 0.98F ){
				MGS00_CharacterConfigureMotion( &john->character,
					john->jointMap[ 0 ], 1, 60, 0, 0, -1 ) ;
				DBG_Printf( "@@@@@@@@@@@@@ B (%d) %f\n",
					playerMotion,
					( double )john_action_missing_motion_ratio(
						playerCharacter ) ) ;
			}
			break ;
		default:
			if( ratio < 0.1F ){
				DBG_Printf( "@@@@@@@@@@@@@ C (%d) %f\n",
					playerMotion,
					( double )ratio ) ;
				DBG_Printf( "B: @@@@@@@@@ Go2 step 1\n" ) ;
				john_action_missing_set_phase( john, 1 ) ;
			}
			if( ratio > 0.8F ){
				DBG_Printf( "@@@@@@@@@@@@@ D (%d) %f\n",
					playerMotion,
					( double )john_action_missing_motion_ratio(
						playerCharacter ) ) ;
				john_action_missing_set_phase( john, 80 ) ;
			}
			break ;
		}
		break ;
	case 80:
		john->enemyWork.counterSet0[ 0 ] = 0 ;
		john_action_missing_set_phase( john, 81 ) ;

	case 81:
		if( john->character.motionNo[ 0 ] ==
			( short )john->jointMap[ 0 ] ){
			john_action_missing_set_phase( john, 999 ) ;
			break ;
		}
		ratio = john_action_missing_motion_ratio( &john->character ) ;
		if( ratio < 0.1F || ratio > 0.99F ){
			john_action_missing_set_phase( john, 999 ) ;
		}
		break ;
	case 99:
		john->enemyWork.counterSet0[ 0 ] = 0 ;
		john_action_missing_set_phase( john, 100 ) ;

	case 100:
		if( john_action_missing_motion_ratio( &john->character ) > 0.5F ){
			john_action_missing_set_phase( john, 999 ) ;
		}
		break ;
	case 999:
		MGS00_StateMachineDecide( &john->stateMachine ) ;
		break ;
	default:
		break ;
	}
}

#define MGS00_ACTION23_SPRAY_FLAGS	0x00090002U
#define MGS00_ACTION23_SPRAY_COUNT	32
#define MGS00_ACTION23_SPRAY_VERTICES	64
#define MGS00_ACTION23_SPRAY_COLOR	0x0a0a0a80U
#define MGS00_ACTION23_SPRAY_LIFETIME	41

static void cross_spray_update( void *object ) ;
static void cross_spray_destruct( void *object,
	u_long flags ) ;

static ACT_VTABLE const Action23SprayVtable = {
	.destroy = cross_spray_destruct,
	.update = cross_spray_update
} ;

static void cross_spray_construct( MGS00_ACTION23_SPRAY *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &Action23SprayVtable ;
}

static void cross_spray_unit_matrix( FMATRIX *matrix )
{
	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ;
	matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ;
	matrix->m[ 3 ][ 3 ] = 1.0F ;
}

static void cross_spray_transform_direction( FVECTOR *output,
	FMATRIX const *matrix, FVECTOR const *input )
{
	FVECTOR result ;

	result.vx = matrix->m[ 0 ][ 0 ] * input->vx +
		matrix->m[ 1 ][ 0 ] * input->vy +
		matrix->m[ 2 ][ 0 ] * input->vz ;
	result.vy = matrix->m[ 0 ][ 1 ] * input->vx +
		matrix->m[ 1 ][ 1 ] * input->vy +
		matrix->m[ 2 ][ 1 ] * input->vz ;
	result.vz = matrix->m[ 0 ][ 2 ] * input->vx +
		matrix->m[ 1 ][ 2 ] * input->vy +
		matrix->m[ 2 ][ 2 ] * input->vz ;
	result.vw = matrix->m[ 0 ][ 3 ] ;
	*output = result ;
}

static void cross_spray_normalize( FVECTOR *output,
	FVECTOR const *input )
{
	float lengthSquared ;
	float inverse ;

	lengthSquared = input->vx * input->vx + input->vy * input->vy +
		input->vz * input->vz ;
	if( lengthSquared > 1.0e-12F ){
		*output = *input ;
		inverse = 1.0F / MGS00_MathSqrtf( lengthSquared ) ;
		output->vx *= inverse ;
		output->vy *= inverse ;
		output->vz *= inverse ;
		output->vw *= inverse ;
	}
}

static float cross_spray_random_signed( void )
{
	union {
		u_int bits ;
		float value ;
	} random ;

	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	random.bits = ( random_seed & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static int cross_spray_mesh_buffer( GS_MESH_PART *part )
{
	return ( int )part->bufferClock ;
}

static void cross_spray_load_spline_basis( void )
{
}

static void cross_spray_spline( FVECTOR *output, float rate,
	FVECTOR const *p0, FVECTOR const *p1, FVECTOR const *p2,
	FVECTOR const *p3 )
{
	FVECTOR a, b ;
	float rate2, rate3 ;

	a.vx = 2.0F * p0->vx - 2.0F * p1->vx + p2->vx + p3->vx ;
	a.vy = 2.0F * p0->vy - 2.0F * p1->vy + p2->vy + p3->vy ;
	a.vz = 2.0F * p0->vz - 2.0F * p1->vz + p2->vz + p3->vz ;
	a.vw = 2.0F * p0->vw - 2.0F * p1->vw + p2->vw + p3->vw ;
	b.vx = -3.0F * p0->vx + 3.0F * p1->vx - 2.0F * p2->vx - p3->vx ;
	b.vy = -3.0F * p0->vy + 3.0F * p1->vy - 2.0F * p2->vy - p3->vy ;
	b.vz = -3.0F * p0->vz + 3.0F * p1->vz - 2.0F * p2->vz - p3->vz ;
	b.vw = -3.0F * p0->vw + 3.0F * p1->vw - 2.0F * p2->vw - p3->vw ;
	rate2 = rate * rate ;
	rate3 = rate2 * rate ;
	output->vx = a.vx * rate3 + b.vx * rate2 + p2->vx * rate + p0->vx ;
	output->vy = a.vy * rate3 + b.vy * rate2 + p2->vy * rate + p0->vy ;
	output->vz = a.vz * rate3 + b.vz * rate2 + p2->vz * rate + p0->vz ;
	output->vw = a.vw * rate3 + b.vw * rate2 + p2->vw * rate + p0->vw ;
}

static void cross_spray_build_mesh( GS_MESH_PART *part,
	DG_TEX const *texture, u_int color,
	FVECTOR const *position )
{
	FVECTOR vertices[ MGS00_ACTION23_SPRAY_VERTICES ] ;
	MGS00_ACTION23_SPRAY_ATTRIBUTE attributes[ MGS00_ACTION23_SPRAY_VERTICES ] ;
	u_long64 packetWord ;
	float u0, u1, v ;
	int i ;

	TEX_BindMeshTexture( part, texture ) ;
	packetWord = 68 ;
	part->texture.alpha.data = packetWord ;
	u0 = texture->u_offset * 4096.0F ;
	u1 = ( texture->u_offset + texture->u_scale ) * 4096.0F ;
	for( i = 0 ; i < MGS00_ACTION23_SPRAY_COUNT ; i++ ){
		v = ( texture->v_offset + ( float )i * 0.03125F *
			texture->v_scale ) * 4096.0F ;
		vertices[ i * 2 ] = *position ;
		vertices[ i * 2 + 1 ] = *position ;
		attributes[ i * 2 ].r = ( short )( color & 0xffU ) ;
		attributes[ i * 2 ].g = ( short )( color >> 8 & 0xffU ) ;
		attributes[ i * 2 ].b = ( short )( color >> 16 & 0xffU ) ;
		attributes[ i * 2 ].a = 250 ;
		attributes[ i * 2 ].u = ( short )( int )u0 ;
		attributes[ i * 2 ].v = ( short )( int )v ;
		attributes[ i * 2 ].q = 0x1000 ;
		attributes[ i * 2 ].adc = ( short )( i == 0 ?
			( u_short )0x8fff : 0x0fff ) ;
		attributes[ i * 2 + 1 ] = attributes[ i * 2 ] ;
		attributes[ i * 2 + 1 ].u = ( short )( int )u1 ;
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertices, 0x10,
		MGS00_ACTION23_SPRAY_VERTICES ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertices, 0x10,
		MGS00_ACTION23_SPRAY_VERTICES ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attributes, 0x10,
		MGS00_ACTION23_SPRAY_VERTICES ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attributes, 0x10,
		MGS00_ACTION23_SPRAY_VERTICES ) ;
}

static int cross_spray_init( MGS00_ACTION23_SPRAY *work,
	FVECTOR const *position, FVECTOR const *direction,
	u_int color )
{
	DG_TEX *texture ;
	FMATRIX rotation ;
	FVECTOR axis ;
	FVECTOR vector ;
	float angle ;
	int i ;

	work->part = NULL ;
	work->part = GS_CreateMeshPartSimple( MGS00_ACTION23_SPRAY_FLAGS,
		MGS00_ACTION23_SPRAY_VERTICES ) ;
	if( work->part != NULL ) TEX_AcquireTexturePage( work->part, 0 ) ;
	if( work->part == NULL ){
		DBG_Printf( "prim null.\n" ) ;
		return -1 ;
	}
	texture = DG_GetTexture( STR_Strcode(
		( u_char const * )"blood_base01_alp" ) ) ;
	cross_spray_build_mesh( work->part, texture, color, position ) ;
	work->alpha = 250.0F ;
	MGS00_RandomRotateVector( -0.17453296F, &work->axis, direction ) ;
	work->direction = *direction ;
	cross_spray_unit_matrix( &rotation ) ;
	MGS00_RandomRotateVector( 0.5235988F, &work->axis, direction ) ;
	cross_spray_transform_direction( &vector, &rotation, direction ) ;
	cross_spray_normalize( &axis, direction ) ;
	angle = cross_spray_random_signed() * 3.1415927F ;
	GTE_MakeRotateAxis( &rotation, &axis, angle ) ;
	for( i = 0 ; i < 4 ; i++ ){
		work->position[ i ] = *position ;
		cross_spray_transform_direction( &vector, &rotation, &vector ) ;
		MGS00_RandomRotateVector( 0.34906584F,
			&work->velocity[ i ], &vector ) ;
		vector.vx *= 0.55F ;
		vector.vy *= 0.55F ;
		vector.vz *= 0.55F ;
		vector.vw *= 0.55F ;
		angle = ( ( 1.0F - ( float )i / 3.0F ) * 90.0F +
			90.0F ) * GS_Sinf( angle ) / 180.0F ;
		GTE_MakeRotateAxis( &rotation, &axis, angle ) ;
	}
	work->frame = 0 ;
	return 1 ;
}

static void cross_spray_update( void *object )

{
	MGS00_ACTION23_SPRAY *work = object ;

	FVECTOR curve[ MGS00_ACTION23_SPRAY_COUNT ] ;
	FVECTOR normal ;
	FVECTOR tangent0 ;
	FVECTOR tangent1 ;
	FMATRIX rotation ;
	FVECTOR *vertices ;
	MGS00_ACTION23_SPRAY_ATTRIBUTE *attributes ;
	float rate ;
	int movingCount ;
	int segment ;
	int buffer ;
	int i ;

	movingCount = work->frame < 4 ? work->frame : 4 ;
	for( i = 0 ; i < movingCount ; i++ ){
		work->position[ i ].vx += work->velocity[ i ].vx ;
		work->position[ i ].vy += work->velocity[ i ].vy ;
		work->position[ i ].vz += work->velocity[ i ].vz ;
		work->position[ i ].vw += work->velocity[ i ].vw ;
		work->velocity[ i ].vx *= 0.99F ;
		work->velocity[ i ].vy *= 0.99F ;
		work->velocity[ i ].vz *= 0.99F ;
		work->velocity[ i ].vw *= 0.99F ;
		work->velocity[ i ].vy -= 3.0F ;
	}
	cross_spray_load_spline_basis() ;
	rate = 0.0F ;
	segment = 0 ;
	for( i = 0 ; i < MGS00_ACTION23_SPRAY_COUNT ; i++ ){
		tangent0.vx = work->position[ segment + 1 ].vx -
			work->position[ segment ].vx ;
		tangent0.vy = work->position[ segment + 1 ].vy -
			work->position[ segment ].vy ;
		tangent0.vz = work->position[ segment + 1 ].vz -
			work->position[ segment ].vz ;
		tangent0.vw = work->position[ segment + 1 ].vw -
			work->position[ segment ].vw ;
		cross_spray_unit_matrix( &rotation ) ;
		MT_RotMatrixX( &rotation, &rotation,
			( float )work->frame / 40.0F * 3.1415927F ) ;
		MT_RotMatrixZ( &rotation, &rotation,
			( float )i / 31.0F * 3.1415927F ) ;
		tangent0.vx *= 5.0F ;
		tangent0.vy *= 5.0F ;
		tangent0.vz *= 5.0F ;
		tangent0.vw *= 5.0F ;
		tangent1 = tangent0 ;
		cross_spray_transform_direction( &tangent0, &rotation,
			&tangent0 ) ;
		cross_spray_transform_direction( &tangent1, &rotation,
			&tangent1 ) ;
		cross_spray_spline( &curve[ i ], rate,
			&work->position[ segment ],
			&work->position[ segment + 1 ], &tangent0, &tangent1 ) ;
		rate += 0.09677419F ;
		if( rate > 1.0F ){
			rate -= 1.0F ;
			segment++ ;
		}
	}
	work->alpha -= 6.25F ;
	if( work->alpha < 0.0F ) work->alpha = 0.0F ;
	buffer = cross_spray_mesh_buffer( work->part ) ;
	vertices = work->part->vertexBuf[ buffer ] ;
	attributes = ( MGS00_ACTION23_SPRAY_ATTRIBUTE * )
		work->part->attributeBuf[ buffer ] ;
	for( i = 0 ; i < MGS00_ACTION23_SPRAY_COUNT ; i++ ){
		if( i < MGS00_ACTION23_SPRAY_COUNT - 1 ){
			CAM_ComputeFacingNormal( 10.0F, &normal,
				&curve[ i ], &curve[ i + 1 ] ) ;
		}else{
			CAM_ComputeFacingNormal( 10.0F, &normal,
				&curve[ i - 1 ], &curve[ i ] ) ;
		}
		vertices[ i * 2 ].vx = curve[ i ].vx + normal.vx ;
		vertices[ i * 2 ].vy = curve[ i ].vy + normal.vy ;
		vertices[ i * 2 ].vz = curve[ i ].vz + normal.vz ;
		vertices[ i * 2 ].vw = curve[ i ].vw + normal.vw ;
		vertices[ i * 2 + 1 ].vx = curve[ i ].vx - normal.vx ;
		vertices[ i * 2 + 1 ].vy = curve[ i ].vy - normal.vy ;
		vertices[ i * 2 + 1 ].vz = curve[ i ].vz - normal.vz ;
		vertices[ i * 2 + 1 ].vw = curve[ i ].vw - normal.vw ;
		attributes[ i * 2 ].a = ( short )( int )work->alpha ;
		attributes[ i * 2 + 1 ].a = ( short )( int )work->alpha ;
	}
	if( work->frame >= MGS00_ACTION23_SPRAY_LIFETIME ){
		ACT_DestroyNode( &work->actor ) ;
	}
	work->frame++ ;
}

static void cross_spray_release( MGS00_ACTION23_SPRAY *work )

{
	if( work->part != NULL ){
		TEX_ReleaseTexturePage( work->part ) ;
		GS_FreeMeshPart( work->part ) ;
	}
}

static void cross_spray_destruct( void *object,
	u_long flags )
{
	MGS00_ACTION23_SPRAY *work = object ;

	work->actor.vtable = &Action23SprayVtable ;
	cross_spray_release( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( work ) ;
	}
}

u_long MGS00_NewJohnCrossGrabSpray( FVECTOR const *position,
	FVECTOR const *direction, u_int color )
{
	MGS00_ACTION23_SPRAY *work ;
	u_long handle ;
	float available ;
	float total ;

	( void )color ;
	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;
	work = ( MGS00_ACTION23_SPRAY * )MEM_Alloc(
		sizeof( MGS00_ACTION23_SPRAY ), 2, 0x10 ) ;
	if( work != NULL ) cross_spray_construct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( cross_spray_init( work, position, direction,
		MGS00_ACTION23_SPRAY_COLOR ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

#define MGS00_POSE_COPY_GRAVITY		-5.4444447F
#define MGS00_POSE_COPY_DAMPING		0.98F
#define MGS00_POSE_COPY_IMMOBILE	0x00000001U

static MGS00_POSE_COPY_TEMPLATE const PoseCopyTemplates[ 25 ] = {
	{ { 0.0F, -36.5938F, 29.2188F, 1.0F },
	  { 1.3962635F, 1.3962635F, 1.3962635F, 0.0F },
	  { -1.3962635F, -1.3962635F, -1.3962635F, 0.0F },
	  200.0F, 0xffff, 0xffff, { 0, 0 } },
	{ { 0.0F, 146.75F, 21.1562F, 1.0F },
	  { 0.69813174F, 0.34906587F, 0.17453294F, 0.0F },
	  { -0.2617994F, -0.34906587F, -0.17453294F, 0.0F },
	  0.0F, 0xffff, 0xffff, { 0, 0 } },
	{ { 0.0F, 124.6562F, 19.0F, 1.0F },
	  { 0.69813174F, 0.17453294F, 0.17453294F, 0.0F },
	  { -0.2617994F, -0.17453294F, -0.17453294F, 0.0F },
	  200.0F, 0, 0, { 0, 0 } },
	{ { 0.0F, 85.0938F, 4.9375F, 1.0F },
	  { 0.34906587F, 0.17453294F, 0.17453294F, 0.0F },
	  { -0.34906587F, -0.17453294F, -0.17453294F, 0.0F },
	  0.0F, 0xffff, 0xffff, { 0, 0 } },
	{ { 0.0F, 60.5F, 4.9375F, 1.0F },
	  { 0.34906587F, 0.34906587F, 0.34906587F, 0.0F },
	  { -0.5235988F, -0.34906587F, -0.34906587F, 0.0F },
	  100.0F, 2, 0, { 0, 0 } },
	{ { 55.7811F, -0.0F, -1.7812F, 1.0F },
	  { 0.017453292F, 0.2617994F, 0.34906587F, 0.0F },
	  { -0.017453292F, -0.2617994F, -0.17453294F, 0.0F },
	  0.0F, 0xffff, 0xffff, { 0, 0 } },
	{ { 145.8125F, -0.7812F, 0.5F, 1.0F },
	  { 0.017453292F, 0.87266463F, 1.3962635F, 0.0F },
	  { -0.017453292F, -0.5235988F, -1.0471976F, 0.0F },
	  150.0F, 0xffff, 0xffff, { 0, 0 } },
	{ { 63.25F, -0.6875F, 0.1875F, 1.0F },
	  { 0.87266463F, 0.17453294F, 0.017453292F, 0.0F },
	  { -0.17453294F, -0.87266463F, -0.017453292F, 0.0F },
	  150.0F, 2, 0, { 0, 0 } },
	{ { 77.2188F, -0.75F, 0.1875F, 1.0F },
	  { 0.017453292F, 0.17453294F, 0.17453294F, 0.0F },
	  { -0.017453292F, -0.17453294F, -0.17453294F, 0.0F },
	  0.0F, 0xffff, 0xffff, { 0, 0 } },
	{ { 67.7188F, -0.6562F, 0.1875F, 1.0F },
	  { 1.0471976F, 0.17453294F, 0.34906587F, 0.0F },
	  { -1.0471976F, -0.87266463F, -0.34906587F, 0.0F },
	  100.0F, 2, 0, { 0, 0 } },
	{ { -55.7814F, -0.0F, -1.7812F, 1.0F },
	  { 0.017453292F, 0.2617994F, 0.17453294F, 0.0F },
	  { -0.017453292F, -0.2617994F, -0.34906587F, 0.0F },
	  0.0F, 0xffff, 0xffff, { 0, 0 } },
	{ { -145.8125F, -0.7812F, 0.5001F, 1.0F },
	  { 0.017453292F, 0.5235988F, 1.3962635F, 0.0F },
	  { -0.017453292F, -0.87266463F, -1.0471976F, 0.0F },
	  150.0F, 0xffff, 0xffff, { 0, 0 } },
	{ { -63.25F, -0.6875F, 0.1875F, 1.0F },
	  { 0.87266463F, 0.87266463F, 0.017453292F, 0.0F },
	  { -0.17453294F, -0.17453294F, -0.017453292F, 0.0F },
	  150.0F, 2, 0, { 0, 0 } },
	{ { -77.2188F, -0.75F, 0.1875F, 1.0F },
	  { 1.0471976F, 0.17453294F, 0.17453294F, 0.0F },
	  { -1.0471976F, -0.17453294F, -0.17453294F, 0.0F },
	  0.0F, 0xffff, 0xffff, { 0, 0 } },
	{ { -67.7188F, -0.6562F, 0.1875F, 1.0F },
	  { 0.017453292F, 0.87266463F, 0.17453294F, 0.0F },
	  { -0.017453292F, -0.17453294F, -0.17453294F, 0.0F },
	  100.0F, 2, 0, { 0, 0 } },
	{ { -0.5312F, -235.125F, -0.5313F, 1.0F },
	  { 0.34906587F, 0.017453292F, 1.3962635F, 0.0F },
	  { -1.2217306F, -0.017453292F, -0.0F, 0.0F },
	  0.0F, 0xffff, 0xffff, { 0, 0 } },
	{ { -0.4688F, -160.1876F, -0.8744F, 1.0F },
	  { 1.3962635F, 0.017453292F, 0.017453292F, 0.0F },
	  { -0.0F, -0.017453292F, -0.017453292F, 0.0F },
	  120.0F, 0, 0, { 0, 0 } },
	{ { -19.7187F, -8.656F, 0.6215F, 1.0F },
	  { 0.5235988F, 0.34906587F, 0.34906587F, 0.0F },
	  { -0.5235988F, -0.34906587F, -0.34906587F, 0.0F },
	  100.0F, 0, 0, { 0, 0 } },
	{ { -9.0625F, 34.844F, 34.7152F, 1.0F },
	  { 0.017453292F, 0.017453292F, 0.017453292F, 0.0F },
	  { -0.017453292F, -0.017453292F, -0.017453292F, 0.0F },
	  0.0F, 0xffff, 0xffff, { 0, 0 } },
	{ { 0.5312F, -235.125F, -0.5312F, 1.0F },
	  { 0.34906587F, 0.017453292F, 0.0F, 0.0F },
	  { -1.2217306F, -0.017453292F, -1.3962635F, 0.0F },
	  0.0F, 0xffff, 0xffff, { 0, 0 } },
	{ { 0.4689F, -160.1875F, -0.875F, 1.0F },
	  { 1.3962635F, 0.017453292F, 0.017453292F, 0.0F },
	  { -0.0F, -0.017453292F, -0.017453292F, 0.0F },
	  120.0F, 0, 0, { 0, 0 } },
	{ { 19.7189F, -8.6561F, 0.6223F, 1.0F },
	  { 0.5235988F, 0.34906587F, 0.34906587F, 0.0F },
	  { -0.5235988F, -0.34906587F, -0.34906587F, 0.0F },
	  100.0F, 0, 0, { 0, 0 } },
	{ { 9.0627F, 34.8439F, 34.7161F, 1.0F },
	  { 0.017453292F, 0.017453292F, 0.017453292F, 0.0F },
	  { -0.017453292F, -0.017453292F, -0.017453292F, 0.0F },
	  0.0F, 0xffff, 0xffff, { 0, 0 } },
	{ { 0.0F, 0.0F, 0.0F, 0.0F }, { 0.0F, 0.0F, 0.0F, 0.0F },
	  { 0.0F, 0.0F, 0.0F, 0.0F }, 0.0F, 0, 0, { 0, 0 } },
	{ { 0.0F, 0.0F, 0.0F, 0.0F }, { 0.0F, 0.0F, 0.0F, 0.0F },
	  { 0.0F, 0.0F, 0.0F, 0.0F }, 0.0F, 0, 0, { 0, 0 } }
} ;

static void pose_copy_update( void *object ) ;
static void pose_copy_destruct( void *object, u_long flags ) ;

static ACT_VTABLE const PoseCopyVtable = {
	.destroy = pose_copy_destruct,
	.update = pose_copy_update
} ;

static void pose_copy_construct( MGS00_POSE_COPY *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &PoseCopyVtable ;
}

static void pose_copy_unit_matrix( FMATRIX *matrix )
{
	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ;
	matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ;
	matrix->m[ 3 ][ 3 ] = 1.0F ;
}

static void pose_copy_transform( FVECTOR *out, FMATRIX const *matrix,
	FVECTOR const *vector )
{
	FVECTOR result ;

	result.vx = matrix->m[ 0 ][ 0 ] * vector->vx +
		matrix->m[ 1 ][ 0 ] * vector->vy +
		matrix->m[ 2 ][ 0 ] * vector->vz +
		matrix->m[ 3 ][ 0 ] * vector->vw ;
	result.vy = matrix->m[ 0 ][ 1 ] * vector->vx +
		matrix->m[ 1 ][ 1 ] * vector->vy +
		matrix->m[ 2 ][ 1 ] * vector->vz +
		matrix->m[ 3 ][ 1 ] * vector->vw ;
	result.vz = matrix->m[ 0 ][ 2 ] * vector->vx +
		matrix->m[ 1 ][ 2 ] * vector->vy +
		matrix->m[ 2 ][ 2 ] * vector->vz +
		matrix->m[ 3 ][ 2 ] * vector->vw ;
	result.vw = matrix->m[ 0 ][ 3 ] * vector->vx +
		matrix->m[ 1 ][ 3 ] * vector->vy +
		matrix->m[ 2 ][ 3 ] * vector->vz +
		matrix->m[ 3 ][ 3 ] * vector->vw ;
	*out = result ;
}

static void pose_copy_mul_matrix( FMATRIX *out, FMATRIX const *left,
	FMATRIX const *right )
{
	FMATRIX result ;
	int i ;

	for( i = 0 ; i < 4 ; i++ ){
		pose_copy_transform( &result.row[ i ], left,
			&right->row[ i ] ) ;
	}
	*out = result ;
}

static float pose_copy_dot( FVECTOR const *left, FVECTOR const *right )
{
	return left->vx * right->vx + left->vy * right->vy +
		left->vz * right->vz ;
}

static void pose_copy_normalize( FVECTOR *vector )
{
	float lengthSquared ;
	float inverse ;

	lengthSquared = pose_copy_dot( vector, vector ) ;
	if( lengthSquared > 1.0e-12F ){
		inverse = 1.0F / MGS00_MathSqrtf( lengthSquared ) ;
		vector->vx *= inverse ;
		vector->vy *= inverse ;
		vector->vz *= inverse ;
	}
	vector->vw = 0.0F ;
}

static void pose_copy_align_quat( FVECTOR *out, FMATRIX const *reference,
	FMATRIX const *rotation, FVECTOR const *direction )
{
	FMATRIX inverse ;
	FVECTOR transformed ;
	FVECTOR original ;

	MT_InversMatrix( &inverse, rotation ) ;
	pose_copy_transform( &transformed, reference, direction ) ;
	pose_copy_transform( &transformed, &inverse, &transformed ) ;
	original = *direction ;
	pose_copy_normalize( &transformed ) ;
	pose_copy_normalize( &original ) ;
	MGS00_QuatBetween( out, &original, &transformed ) ;
}

static void pose_copy_clamp_euler( FVECTOR *angles,
	MGS00_TEST_MODEL_LINK const *link )
{
	if( angles->vx > link->angleMax.vx ) angles->vx = link->angleMax.vx ;
	if( angles->vx < link->angleMin.vx ) angles->vx = link->angleMin.vx ;
	if( angles->vy > link->angleMax.vy ) angles->vy = link->angleMax.vy ;
	if( angles->vy < link->angleMin.vy ) angles->vy = link->angleMin.vy ;
	if( angles->vz > link->angleMax.vz ) angles->vz = link->angleMax.vz ;
	if( angles->vz < link->angleMin.vz ) angles->vz = link->angleMin.vz ;
}

static void pose_copy_clamp_bounds( FVECTOR *angles,
	MGS00_TEST_MODEL_LINK const *link )
{
	if( angles->vx > link->boundUpper.vx ) angles->vx = link->boundUpper.vx ;
	if( angles->vx < link->boundLower.vx ) angles->vx = link->boundLower.vx ;
	if( angles->vy > link->boundUpper.vy ) angles->vy = link->boundUpper.vy ;
	if( angles->vy < link->boundLower.vy ) angles->vy = link->boundLower.vy ;
	if( angles->vz > link->boundUpper.vz ) angles->vz = link->boundUpper.vz ;
	if( angles->vz < link->boundLower.vz ) angles->vz = link->boundLower.vz ;
}

static void pose_copy_integrate_link( MGS00_TEST_MODEL_LINK *link,
	FMATRIX *world, FMATRIX *parent, FMATRIX const *reference,
	FVECTOR const *gravity )
{
	FMATRIX local ;
	FMATRIX combined ;
	FVECTOR correction ;
	FVECTOR angles ;
	FVECTOR direction ;
	FVECTOR perpendicular ;
	float projection ;

	MT_QuatToMatrix( &local, &link->orientation ) ;
	local.row[ 3 ] = link->offset ;
	pose_copy_mul_matrix( &combined, parent, &local ) ;
	( &combined.row[ 3 ] )->vx += link->acceleration.vx ;
	( &combined.row[ 3 ] )->vy += link->acceleration.vy ;
	( &combined.row[ 3 ] )->vz += link->acceleration.vz ;
	( &combined.row[ 3 ] )->vw += link->acceleration.vw ;
	pose_copy_align_quat( &correction, reference, &combined,
		&link->origin ) ;
	MT_QuatFromVectors( &link->orientation, &link->orientation,
		&correction ) ;
	MGS00_QuatToEuler( &angles, &link->orientation ) ;
	pose_copy_clamp_euler( &angles, link ) ;
	MGS00_EulerToQuat( &link->orientation, &angles ) ;
	MT_QuatToMatrix( &local, &link->orientation ) ;
	local.row[ 3 ] = link->offset ;
	pose_copy_mul_matrix( world, parent, &local ) ;
	direction.vx = parent->m[ 3 ][ 0 ] - world->m[ 3 ][ 0 ] ;
	direction.vy = parent->m[ 3 ][ 1 ] - world->m[ 3 ][ 1 ] ;
	direction.vz = parent->m[ 3 ][ 2 ] - world->m[ 3 ][ 2 ] ;
	direction.vw = parent->m[ 3 ][ 3 ] - world->m[ 3 ][ 3 ] ;
	pose_copy_normalize( &direction ) ;
	projection = -pose_copy_dot( &direction, gravity ) ;
	perpendicular.vx = gravity->vx - direction.vx * projection ;
	perpendicular.vy = gravity->vy - direction.vy * projection ;
	perpendicular.vz = gravity->vz - direction.vz * projection ;
	perpendicular.vw = gravity->vw - direction.vw * projection ;
	link->acceleration.vx *= MGS00_POSE_COPY_DAMPING ;
	link->acceleration.vy *= MGS00_POSE_COPY_DAMPING ;
	link->acceleration.vz *= MGS00_POSE_COPY_DAMPING ;
	link->acceleration.vw *= MGS00_POSE_COPY_DAMPING ;
	perpendicular.vy = -perpendicular.vy ;
	link->acceleration.vx += perpendicular.vx ;
	link->acceleration.vy += perpendicular.vy ;
	link->acceleration.vz += perpendicular.vz ;
	link->acceleration.vw += perpendicular.vw ;
}

static int pose_copy_solve_links( MGS00_POSE_COPY *work,
	FMATRIX const *rootMatrix, int selected )
{
	MGS00_TEST_MODEL_LINK *link ;
	MGS00_TEST_MODEL_LINK *parentLink ;
	FMATRIX *world ;
	FMATRIX inverseLocal ;
	FMATRIX parentWorld ;
	FVECTOR inverseQuat ;
	FVECTOR inverseTranslation ;
	FVECTOR correction ;
	FVECTOR angles ;
	FVECTOR direction ;
	FVECTOR perpendicular ;
	FVECTOR gravity ;
	float projection ;
	int current ;
	int parentIndex ;
	int i ;

	gravity.vx = 0.0F ;
	gravity.vy = MGS00_POSE_COPY_GRAVITY ;
	gravity.vz = 0.0F ;
	gravity.vw = 0.0F ;
	world = work->model->worldMats ;
	world[ selected ] = *rootMatrix ;
	work->links[ selected ].acceleration.vx = 0.0F ;
	work->links[ selected ].acceleration.vy = 0.0F ;
	work->links[ selected ].acceleration.vz = 0.0F ;
	work->links[ selected ].acceleration.vw = 0.0F ;
	work->links[ selected ].flags |= MGS00_POSE_COPY_IMMOBILE ;

	current = selected ;
	parentIndex = work->links[ current ].parentIndex ;
	while( parentIndex >= 0 ){
		link = &work->links[ current ] ;
		parentLink = &work->links[ parentIndex ] ;
		MGS00_QuatInverse( &inverseQuat, &link->orientation ) ;
		MT_QuatToMatrix( &inverseLocal, &inverseQuat ) ;
		inverseTranslation.vx = -link->offset.vx ;
		inverseTranslation.vy = -link->offset.vy ;
		inverseTranslation.vz = -link->offset.vz ;
		inverseTranslation.vw = 1.0F ;
		pose_copy_transform( &inverseTranslation, &inverseLocal,
			&inverseTranslation ) ;
		inverseLocal.row[ 3 ] = inverseTranslation ;
		pose_copy_mul_matrix( &parentWorld, &world[ current ],
			&inverseLocal ) ;
		( &parentWorld.row[ 3 ] )->vx +=
			parentLink->acceleration.vx ;
		( &parentWorld.row[ 3 ] )->vy +=
			parentLink->acceleration.vy ;
		( &parentWorld.row[ 3 ] )->vz +=
			parentLink->acceleration.vz ;
		( &parentWorld.row[ 3 ] )->vw +=
			parentLink->acceleration.vw ;
		direction.vx = -parentLink->origin.vx ;
		direction.vy = -parentLink->origin.vy ;
		direction.vz = -parentLink->origin.vz ;
		direction.vw = 1.0F ;
		pose_copy_align_quat( &correction, &world[ parentIndex ],
			&parentWorld, &direction ) ;
		MT_QuatFromVectors( &inverseQuat, &inverseQuat, &correction ) ;
		MGS00_QuatToEuler( &angles, &inverseQuat ) ;
		pose_copy_clamp_bounds( &angles, link ) ;
		MGS00_EulerToQuat( &inverseQuat, &angles ) ;
		MGS00_QuatInverse( &link->orientation, &inverseQuat ) ;
		MT_QuatToMatrix( &inverseLocal, &inverseQuat ) ;
		inverseTranslation.vx = -link->offset.vx ;
		inverseTranslation.vy = -link->offset.vy ;
		inverseTranslation.vz = -link->offset.vz ;
		inverseTranslation.vw = 1.0F ;
		pose_copy_transform( &inverseTranslation, &inverseLocal,
			&inverseTranslation ) ;
		inverseLocal.row[ 3 ] = inverseTranslation ;
		pose_copy_mul_matrix( &world[ parentIndex ], &world[ current ],
			&inverseLocal ) ;
		direction.vx = world[ current ].m[ 3 ][ 0 ] -
			world[ parentIndex ].m[ 3 ][ 0 ] ;
		direction.vy = world[ current ].m[ 3 ][ 1 ] -
			world[ parentIndex ].m[ 3 ][ 1 ] ;
		direction.vz = world[ current ].m[ 3 ][ 2 ] -
			world[ parentIndex ].m[ 3 ][ 2 ] ;
		direction.vw = world[ current ].m[ 3 ][ 3 ] -
			world[ parentIndex ].m[ 3 ][ 3 ] ;
		pose_copy_normalize( &direction ) ;
		projection = -pose_copy_dot( &direction, &gravity ) ;
		perpendicular.vx = gravity.vx - direction.vx * projection ;
		perpendicular.vy = gravity.vy - direction.vy * projection ;
		perpendicular.vz = gravity.vz - direction.vz * projection ;
		perpendicular.vw = gravity.vw - direction.vw * projection ;
		parentLink->acceleration.vx *= MGS00_POSE_COPY_DAMPING ;
		parentLink->acceleration.vy *= MGS00_POSE_COPY_DAMPING ;
		parentLink->acceleration.vz *= MGS00_POSE_COPY_DAMPING ;
		parentLink->acceleration.vw *= MGS00_POSE_COPY_DAMPING ;
		perpendicular.vy = -perpendicular.vy ;
		parentLink->acceleration.vx += perpendicular.vx ;
		parentLink->acceleration.vy += perpendicular.vy ;
		parentLink->acceleration.vz += perpendicular.vz ;
		parentLink->acceleration.vw += perpendicular.vw ;
		parentLink->flags |= MGS00_POSE_COPY_IMMOBILE ;
		current = parentIndex ;
		parentIndex = parentLink->parentIndex ;
	}

	work->links[ 0 ].flags &= ~MGS00_POSE_COPY_IMMOBILE ;
	for( i = 1 ; i < work->linkCount ; i++ ){
		link = &work->links[ i ] ;
		if( ( link->flags & MGS00_POSE_COPY_IMMOBILE ) == 0 ){
			pose_copy_integrate_link( link, &world[ i ],
				&world[ link->parentIndex ], &world[ i ], &gravity ) ;
		}
		link->flags &= ~MGS00_POSE_COPY_IMMOBILE ;
	}
	return 0 ;
}

static void pose_copy_blend( AN_MODEL *model, AN_MODEL *source,
	float fade )
{
	FVECTOR position ;
	FVECTOR sourceQuat ;
	FVECTOR modelQuat ;
	int i ;

	for( i = 0 ; i < model->matrixCount ; i++ ){
		AN_VecLerp( fade, &position,
			&model->worldMats[ i ].row[ 3 ],
			&source->worldMats[ i ].row[ 3 ] ) ;
		MT_MatrixToQuat( &sourceQuat, &source->worldMats[ i ] ) ;
		MT_MatrixToQuat( &modelQuat, &model->worldMats[ i ] ) ;
		MT_QuatSlerp( fade, &modelQuat, &sourceQuat, &modelQuat ) ;
		MT_QuatNormalize( &modelQuat, &modelQuat ) ;
		MT_QuatToMatrix( &model->worldMats[ i ], &modelQuat ) ;
		model->worldMats[ i ].row[ 3 ] = position ;
	}
}

static void pose_copy_update( void *object )
{
	MGS00_POSE_COPY *work = object ;

	pose_copy_solve_links( work,
		&work->sourceModel->worldMats[ work->selected ], work->selected ) ;
	MGS00_TestModelBuildMatrices( work->model->worldMats, work->links,
		work->selected, work->linkCount ) ;
	work->model->local = work->model->worldMats[ 0 ] ;
	if( work->fade != 0.0F ){
		pose_copy_blend( work->model, work->sourceModel, work->fade ) ;
		work->fade = 0.0F ;
	}
}

static void pose_copy_release( MGS00_POSE_COPY *work )
{
	if( work->model != NULL ){
		AN_RefreshFrame( work->model ) ;
		AN_DestroyModel( work->model ) ;
	}
	if( work->links != NULL ) MEM_Free( work->links ) ;
}

static void pose_copy_destruct( void *object,
	u_long flags )
{
	MGS00_POSE_COPY *work = object ;

	work->actor.vtable = &PoseCopyVtable ;
	pose_copy_release( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( work ) ;
	}
}

static void pose_copy_initialize_link( MGS00_POSE_COPY *work, int index,
	MGS00_POSE_COPY_TEMPLATE const *config )
{
	MGS00_TEST_MODEL_LINK *link ;
	AN_SKELETON *skeleton ;
	AN_SKELETON *parentSkeleton ;
	FMATRIX inverse ;
	FMATRIX relative ;
	FMATRIX matrix ;
	FVECTOR first ;
	FVECTOR second ;
	int parentIndex ;

	link = &work->links[ index ] ;
	skeleton = &work->model->skeleton[ index ] ;
	work->model->worldMats[ index ] =
		work->sourceModel->worldMats[ index ] ;
	link->flags = 0 ;
	memset( &link->offset, 0, sizeof( link->offset ) ) ;
	memset( &link->acceleration, 0, sizeof( link->acceleration ) ) ;
	link->reserved8c = 0 ;
	parentIndex = skeleton->parentIndex ;
	if( parentIndex >= 0 ){
		parentSkeleton = &work->model->skeleton[ parentIndex ] ;
		link->offset.vx = skeleton->boundOffset.vx -
			parentSkeleton->boundOffset.vx ;
		link->offset.vy = skeleton->boundOffset.vy -
			parentSkeleton->boundOffset.vy ;
		link->offset.vz = skeleton->boundOffset.vz -
			parentSkeleton->boundOffset.vz ;
		link->offset.vw = skeleton->boundOffset.vw -
			parentSkeleton->boundOffset.vw ;
		MT_InversMatrix( &inverse,
			&work->model->worldMats[ parentIndex ] ) ;
		pose_copy_mul_matrix( &relative, &inverse,
			&work->model->worldMats[ index ] ) ;
		MT_MatrixToQuat( &link->orientation, &relative ) ;
		link->orientation.vw = 1.0F ;
	}else{
		link->orientation.vx = 0.0F ;
		link->orientation.vy = 0.0F ;
		link->orientation.vz = 0.0F ;
		link->orientation.vw = 1.0F ;
		link->acceleration.vw = 1.0F ;
	}
	link->radius = config->radius ;
	link->jointClass = config->jointClass ;
	link->parentIndex = ( short )parentIndex ;
	link->angleMax = config->angleMax ;
	link->angleMin = config->angleMin ;
	link->origin = config->origin ;
	link->origin.vx *= 8.0F ;
	link->origin.vy *= 8.0F ;
	link->origin.vz *= 8.0F ;
	link->origin.vw *= 8.0F ;
	link->origin.vw = 1.0F ;

	pose_copy_unit_matrix( &matrix ) ;
	MT_RotMatrixZ( &matrix, &matrix, config->angleMax.vz ) ;
	MT_RotMatrixX( &matrix, &matrix, config->angleMax.vx ) ;
	MT_RotMatrixY( &matrix, &matrix, config->angleMax.vy ) ;
	MT_InversMatrix( &inverse, &matrix ) ;
	MGS00_TestModelMatrixToEuler( &first, &inverse ) ;
	pose_copy_unit_matrix( &matrix ) ;
	MT_RotMatrixZ( &matrix, &matrix, config->angleMin.vz ) ;
	MT_RotMatrixX( &matrix, &matrix, config->angleMin.vx ) ;
	MT_RotMatrixY( &matrix, &matrix, config->angleMin.vy ) ;
	MT_InversMatrix( &inverse, &matrix ) ;
	MGS00_TestModelMatrixToEuler( &second, &inverse ) ;
	link->boundUpper.vx = second.vx < first.vx ? first.vx : second.vx ;
	link->boundUpper.vy = second.vy < first.vy ? first.vy : second.vy ;
	link->boundUpper.vz = second.vz < first.vz ? first.vz : second.vz ;
	link->boundUpper.vw = 0.0F ;
	link->boundLower.vx = second.vx < first.vx ? second.vx : first.vx ;
	link->boundLower.vy = second.vy < first.vy ? second.vy : first.vy ;
	link->boundLower.vz = second.vz < first.vz ? second.vz : first.vz ;
	link->boundLower.vw = 0.0F ;
}

static int pose_copy_init( MGS00_POSE_COPY *work, int mode,
	u_int modelResourceId, AN_MODEL *sourceModel )
{
	AN_MODEL_RESOURCE *data ;
	u_int key ;
	int i ;

	( void )mode ;
	work->links = NULL ;
	work->model = NULL ;
	work->sourceModel = sourceModel ;
	work->linkCount = sourceModel->matrixCount ;
	work->selected = 0 ;
	work->fade = 0.0F ;
	modelResourceId &= FS_RESID_MASK ;
	key = FS_RESID_KEY( FS_RESID_MODEL_A, modelResourceId ) ;
	data = AN_GetModelResource( key );
	if( data == NULL ){
		DBG_Printf( "ERR NO MODEL MDC DATA<%d>\n", modelResourceId ) ;
		key = FS_RESID_KEY( FS_RESID_MODEL_B, modelResourceId ) ;
		data = AN_GetModelResource( key );
		if( data == NULL ){
			DBG_Printf( "ERR NO MODEL MDB DATA<%d>\n",
				modelResourceId ) ;
			return -1 ;
		}
	}
	work->model = AN_CreateModel( data, 0 ) ;
	if( work->model != NULL ) AN_SetFrame( work->model, 0 ) ;
	if( work->model == NULL ) return -1 ;
	work->model->fade = sourceModel->fade ;
	work->model->light = sourceModel->light ;
	work->links = ( MGS00_TEST_MODEL_LINK * )MEM_Alloc(
		work->linkCount * sizeof( MGS00_TEST_MODEL_LINK ), 2, 0x10 ) ;
	if( work->links == NULL ) return -1 ;
	work->model->jointMask = sourceModel->jointMask ;
	work->model->boundTree = sourceModel->boundTree ;
	for( i = 0 ; i < work->model->n_parts ; i++ ){
		work->model->parts[ i ].flags = sourceModel->parts[ i ].flags ;
	}
	work->model->local = sourceModel->local ;
	for( i = 0 ; i < work->linkCount ; i++ ){
		pose_copy_initialize_link( work, i, &PoseCopyTemplates[ i ] ) ;
	}
	return 0 ;
}

u_long64 MGS00_NewPoseCopy( int mode, u_int modelResourceId,
	AN_MODEL *model )
{
	MGS00_POSE_COPY *work ;
	u_long64 handle ;

	work = ( MGS00_POSE_COPY * )MEM_Alloc(
		sizeof( MGS00_POSE_COPY ), 2, 0x10 ) ;
	if( work != NULL ) pose_copy_construct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 6, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( pose_copy_init( work, mode, modelResourceId, model ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

void MGS00_CopyModelPose( u_long64 handle,
	FMATRIX *destination )
{
	MGS00_POSE_COPY *work ;
	FMATRIX *source ;
	int i ;

	work = ( MGS00_POSE_COPY * )ACT_ResolveHandle( handle ) ;
	if( work == NULL ) return ;
	if( destination == NULL ) destination = ( FMATRIX * )GS_SCRATCHPAD_BASE ;
	source = work->model->worldMats ;
	for( i = 0 ; i < work->linkCount ; i++ ) destination[ i ] = source[ i ] ;
}

void MGS00_SetPoseCopyModelFlag( u_long64 handle )
{
	MGS00_POSE_COPY *work ;

	work = ( MGS00_POSE_COPY * )ACT_ResolveHandle( handle ) ;
	if( work != NULL ) work->model->createFlags |= DG_EVMOBJ_INVISIBLE0 ;
}

void MGS00_ClearPoseCopyModelFlag( u_long64 handle )
{
	MGS00_POSE_COPY *work ;

	work = ( MGS00_POSE_COPY * )ACT_ResolveHandle( handle ) ;
	if( work != NULL ) work->model->createFlags &= ~DG_EVMOBJ_INVISIBLE0 ;
}

void MGS00_CopyModelPoseAndDestroy( u_long64 handle,
	FMATRIX *destination )
{
	MGS00_POSE_COPY	*work ;
	FMATRIX				*source ;
	int				i ;

	work = ( MGS00_POSE_COPY * )ACT_ResolveHandle( handle ) ;
	if( work == 0 ) return ;
	if( destination == 0 ){
		destination = ( FMATRIX * )GS_SCRATCHPAD_BASE ;
	}
	source = work->model->worldMats ;
	for( i = 0 ; i < work->linkCount ; i++ ){
		destination[ i ] = source[ i ] ;
	}
	ACT_DestroyNode( &work->actor ) ;
}

void MGS00_JohnCrossGrabEnter( MGS00_CHARACTER *characterContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	COL_OBJ	*cameraHitSource ;

	john->character.collisionDamage.frame_flags |=
		COL_FRAME_RESERVED1 | COL_FRAME_DISABLED ;
	john->character.collisionDamage.flags &= ~2U ;
	cameraHitSource = &john->cameraTarget.hitSource ;
	cameraHitSource->frame_flags |= COL_FRAME_DISABLED ;
	john->character.velocity.vx = 0.0F ;
	john->character.velocity.vy = 0.0F ;
	john->character.velocity.vz = 0.0F ;
	john->character.velocity.vw = 1.0F ;
	john->character.targetVelocity.vx = 0.0F ;
	john->character.targetVelocity.vy = 0.0F ;
	john->character.targetVelocity.vz = 0.0F ;
	john->character.targetVelocity.vw = 1.0F ;
}

void MGS00_JohnCrossGrabExit( MGS00_CHARACTER *characterContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	DBG_Printf( "grabbed: exit (%d) (%d)\n", john->debugId,
		ACT_TimerFrameCount ) ;
	john->character.modelScale = 0.2F ;
}

void MGS00_JohnGrabbedByPlayerExit( MGS00_CHARACTER *characterContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_CHARACTER_CONFIG const	*config ;
	AN_MODEL		*model ;
	u_long64		modelState ;

	MGS00_JohnHitReactionExit( &john->character ) ;
	model = john->character.model ;
	if( john->tail.poseCopyHandle != 0 ){
		MGS00_CopyModelPoseAndDestroy( john->tail.poseCopyHandle,
			model->worldMats ) ;
		john->tail.poseCopyHandle = 0 ;
	}
	if( model != 0 ){
		model->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
	}
	MGS00_AttachModelEffect( john->tail.swordEffect[ 0 ],
		john->tail.model[ 0 ], model, model->worldMats + 14 ) ;
	MGS00_AttachModelEffect( john->tail.swordEffect[ 1 ],
		john->tail.model[ 1 ], model, model->worldMats + 9 ) ;
	john->tail.swordVisible1 = 0 ;
	john->tail.swordVisible0 = 0 ;
	modelState = john->modelEffect.attachmentFlags ;
	john->tail.swordVisible1 = ( modelState & 2 ) != 0 ? -1 : 0 ;
	john->tail.swordVisible0 = ( modelState & 4 ) != 0 ? -1 : 0 ;
	config = john->character.config ;
	COL_SetSphereRadius( config->bodyRadius,
		&john->character.collisionBody ) ;
	COL_SetSphereRadius( config->bodyRadius,
		&john->character.collisionSensor ) ;
	john->character.modelScale = 0.2F ;
}

/* Action 22, the drag along the link direction, and the link-direction
   query it shares with the rest of the grab sequence. */

#define MGS00_JOHN_LINK_DIRECTION_EPSILON	1.0e-6F
#define MGS00_JOHN_LINK_LENGTH_EPSILON		1.0e-12F
#define MGS00_JOHN_JUMP_SPEED			350.0F
#define MGS00_JOHN_JUMP_GRAVITY_SCALE		0.75F
#define MGS00_JOHN_JUMP_SOUND			4122U
#define MGS00_JOHN_JUMP_PHASE_START		0
#define MGS00_JOHN_JUMP_PHASE_FALL		1
#define MGS00_JOHN_JUMP_PHASE_LAND		2
#define MGS00_JOHN_JUMP_PHASE_DONE		99

typedef char john_action22_motion_state_layout_check[
	offsetof( MGS00_MOTION_CHANNEL, flags ) == 0x10 + 4 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, playTime ) == 0x28 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char john_action22_character_vertical_layout_check[
	offsetof( MGS00_CHARACTER, initialVerticalSpeed ) == 0x1f0 + 16 * sizeof( void * ) &&
	offsetof( MGS00_CHARACTER, verticalSpeed ) == 0x1f4 + 16 * sizeof( void * ) ? 1 : -1 ] ;

static void john_action22_reset_phase( MGS00_CHARACTER *character )
{
	character->secondaryActionState.timers[ 0 ] = 0 ;
	character->secondaryActionState.phases[ 3 ] = 0 ;
	character->secondaryActionState.phases[ 2 ] = 0 ;
	character->secondaryActionState.phases[ 1 ] = 0 ;
	character->secondaryActionState.timers[ 3 ] = 0 ;
	character->secondaryActionState.timers[ 2 ] = 0 ;
	character->secondaryActionState.timers[ 1 ] = 0 ;
}

static float john_action22_motion_time( MGS00_MOTION *motion )
{
	MGS00_MOTION_CHANNEL *state ;

	if( motion == NULL ) return 9999999.0F ;
	state = motion->channels ;
	return state->playTime ;
}

static int john_action22_motion_ready( MGS00_MOTION *motion )
{
	if( motion == NULL ) return 1 ;
	return ( motion->channels->flags & MGS00_MOTION_CHANNEL_ENDING ) != 0 ;
}

static void john_action22_set_vertical_speed( MGS00_CHARACTER *character,
	float speed )
{
	character->initialVerticalSpeed = speed ;
	character->verticalSpeed = speed ;
}

int MGS00_JohnGetLinkDirection( MGS00_JOHN_LINK_TARGET *target,
	FVECTOR *direction, FVECTOR const *position,
	FVECTOR const *fallback )
{
	FX_OBJTAG *tag ;
	FVECTOR *targetPosition ;
	FVECTOR difference ;
	float lengthSquared ;
	float inverseLength ;

	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		*direction = *fallback ;
		return 0 ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	targetPosition = tag->position ;
	difference.vx = targetPosition->vx - position->vx ;
	difference.vy = targetPosition->vy - position->vy ;
	difference.vz = targetPosition->vz - position->vz ;
	difference.vw = targetPosition->vw - position->vw ;
	if( fabsf( difference.vx ) < MGS00_JOHN_LINK_DIRECTION_EPSILON &&
		fabsf( difference.vy ) < MGS00_JOHN_LINK_DIRECTION_EPSILON &&
		fabsf( difference.vz ) < MGS00_JOHN_LINK_DIRECTION_EPSILON ){
		*direction = *fallback ;
		return 0 ;
	}
	lengthSquared = difference.vx * difference.vx +
		difference.vy * difference.vy + difference.vz * difference.vz ;
	if( lengthSquared > MGS00_JOHN_LINK_LENGTH_EPSILON ){
		inverseLength = 1.0F / sqrtf( lengthSquared ) ;
		direction->vx = difference.vx * inverseLength ;
		direction->vy = difference.vy * inverseLength ;
		direction->vz = difference.vz * inverseLength ;
		direction->vw = difference.vw * inverseLength ;
	}
	return 1 ;
}

void MGS00_JohnAction22Act( MGS00_CHARACTER *characterContext,
	int time )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_CHARACTER *character ;
	FVECTOR direction ;
	FVECTOR lowVector ;
	FVECTOR highVector ;
	FVECTOR movement ;
	FVECTOR const *targetPosition ;
	float gravity ;
	u_int valid ;
	u_short phase ;

	( void )time ;
	character = &john->character ;
	if( character->actionTime == 0 ){
		if( MGS00_JohnGetLinkDirection( &john->linkTarget, &direction,
			&character->worldMatrix.row[ 3 ],
			&character->worldMatrix.row[ 2 ] ) == 0 ){
			MGS00_StateMachineDecide( &john->stateMachine ) ;
			return ;
		}
		gravity = MGS00_DefaultGravity * MGS00_JOHN_JUMP_GRAVITY_SCALE ;
		MGS00_JohnLinkTargetGetPosition( &john->linkTarget,
			&targetPosition, 1 ) ;
		if( MGS00_ECOM_GetJumpVectors( MGS00_JOHN_JUMP_SPEED, gravity,
			&character->worldMatrix.row[ 3 ], targetPosition,
			&lowVector, &highVector, &valid ) == 0 ){
			MGS00_StateMachineDecide( &john->stateMachine ) ;
			return ;
		}
		movement = highVector ;
		if( character->groundLockA == 0 && character->groundLatch == 0 &&
			character->groundBlocked == 0 && character->groundLockB == 0 ){
			john_action22_set_vertical_speed( character, movement.vy ) ;
			character->flags |= MGS00_CHAR_EXTERNAL_CONTROL ;
			character->groundBlocked = 1 ;
		}
		character->gravity = gravity < 0.0F ? MGS00_DefaultGravity : gravity ;
		MGS00_CharacterConfigureMotion( character,
			114, 0, 30, 0, 0, -1 ) ;
		movement.vy = 0.0F ;
		character->velocity.vx = movement.vx ;
		character->velocity.vy = movement.vy ;
		character->velocity.vz = movement.vz ;
		character->targetVelocity.vx = movement.vx ;
		character->targetVelocity.vy = movement.vy ;
		character->targetVelocity.vz = movement.vz ;
	}

	phase = ( u_short )character->secondaryActionState.phases[ 0 ] ;
	if( phase == MGS00_JOHN_JUMP_PHASE_START ){
		if( john_action22_motion_time( character->motion ) >= 20.0F ){
			MGS00_CharacterConfigureMotion( character,
				115, 0, 30, 0, 0, -1 ) ;
			character->secondaryActionState.phases[ 0 ] = MGS00_JOHN_JUMP_PHASE_FALL ;
			john_action22_reset_phase( character ) ;
		}
	}else if( phase == MGS00_JOHN_JUMP_PHASE_FALL ){
		if( character->verticalSpeed < 10.0F ){
			MGS00_CharacterConfigureMotion( character,
				117, 0, 50, 0, 0, -1 ) ;
			character->secondaryActionState.phases[ 0 ] = MGS00_JOHN_JUMP_PHASE_LAND ;
			john_action22_reset_phase( character ) ;
		}
	}else if( phase == MGS00_JOHN_JUMP_PHASE_LAND ){
		if( character->verticalSpeed <= 0.0F &&
			character->groundDistance <= 100.0F ){
			MGS00_CharacterConfigureMotion( character,
				118, 0, 50, 0, 0, -1 ) ;
			character->velocity.vx = 0.0F ;
			character->velocity.vy = 0.0F ;
			character->velocity.vz = 0.0F ;
			character->velocity.vw = 1.0F ;
			character->targetVelocity = character->velocity ;
			character->flags &= ~MGS00_CHAR_EXTERNAL_CONTROL ;
			character->groundBlocked = 0 ;
			SD_Play3DObject( MGS00_JOHN_JUMP_SOUND,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->worldMatrix.row[ 3 ], NULL ) ;
			character->secondaryActionState.phases[ 0 ] = MGS00_JOHN_JUMP_PHASE_DONE ;
			john_action22_reset_phase( character ) ;
		}
	}else if( phase == MGS00_JOHN_JUMP_PHASE_DONE ){
		if( john_action22_motion_ready( character->motion ) != 0 ){
			if( character->grounded != 0 ){
				character->rigGroundAdjust = 60.0F ;
			}
			MGS00_CharacterConfigureMotion( character,
				john->jointMap[ 0 ], 0, 50, 0, 0, -1 ) ;
			MGS00_StateMachineDecide( &john->stateMachine ) ;
		}
	}
}
