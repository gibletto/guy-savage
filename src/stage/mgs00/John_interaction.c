#include "pc_runtime.h"
#include <stdio.h>
#include "John_interaction.h"
#include "John_commands.h"
#include "stage_math.h"
#include "John_effects.h"
#include "John_hit_reactions.h"
#include "frame_feedback_impact.h"
#include "frame_feedback_effects.h"
#include "frame_feedback_joint.h"
#include "../../system/libeft/libeft.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"

#include <string.h>
#include "John.h"

#define MGS00_JOHN_STATUS_INTERACTION	0x00000038U
#define MGS00_JOHN_STATUS_GRABBED		0x00000020U
#define MGS00_JOHN_STATUS_BUSY			0x70000000U
#define MGS00_JOHN_TARGET_BLOCKED		0x00000030U
#define MGS00_JOHN_TARGET_ACTION_A		0x00000010U
#define MGS00_JOHN_TARGET_ACTION_B		0x00000020U
#define MGS00_JOHN_TARGET_STATE_A		0x00000040U
#define MGS00_JOHN_TARGET_PLAYER		0x00010000U
#define MGS00_JOHN_CONTACT_ACTION		MGS00_JOHN_ACTION_LINK_REACTION

static u_int john_interaction_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float john_interaction_random_unit( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( john_interaction_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static int john_interaction_effect_is_idle( MGS00_JOHN *john )
{
	u_long64 tag ;

	tag = john->modelEffect.attachmentFlags ;
	return ( tag & 6 ) == 0 ;
}

static void john_interaction_build_contact( MGS00_JOHN *john,
	COL_OBJ *target )
{
	MGS00_EnemyResetRangeContact( &john->rangeState.runtime.contactState ) ;
	MGS00_JohnBuildRangeContactResolved( &john->character.worldMatrix,
		target, &john->rangeState.runtime.contactState ) ;
}

static void john_interaction_transform_vector( FVECTOR *output,
	FMATRIX const *matrix, FVECTOR const *input )
{
	FVECTOR vector ;

	vector.vx = matrix->m[ 0 ][ 0 ] * input->vx +
		matrix->m[ 1 ][ 0 ] * input->vy +
		matrix->m[ 2 ][ 0 ] * input->vz ;
	vector.vy = matrix->m[ 0 ][ 1 ] * input->vx +
		matrix->m[ 1 ][ 1 ] * input->vy +
		matrix->m[ 2 ][ 1 ] * input->vz ;
	vector.vz = matrix->m[ 0 ][ 2 ] * input->vx +
		matrix->m[ 1 ][ 2 ] * input->vy +
		matrix->m[ 2 ][ 2 ] * input->vz ;

	vector.vw = matrix->m[ 0 ][ 3 ] ;
	*output = vector ;
}

static void john_interaction_emit_grab_response( MGS00_JOHN *john )
{
	static FVECTOR const scaleBase = { 0.8F, 0.8F, 0.8F, 0.0F } ;
	static FVECTOR const scaleRange = { 1.2F, 1.2F, 1.2F, 0.0F } ;
	FMATRIX inverseCamera ;
	FMATRIX const *camera ;
	FVECTOR direction ;
	FVECTOR transformed ;
	u_int modelId ;

	camera = ( FMATRIX const * )CAM_GetMatrixPtr() ;
	MT_InversMatrix( &inverseCamera, ( FMATRIX * )camera ) ;
	memcpy( &direction,
		&john->rangeState.runtime.contactState.hitDirection,
		sizeof( direction ) ) ;
	john_interaction_transform_vector( &transformed, &inverseCamera,
		&direction ) ;

	transformed.vz = 0.0F ;
	john_interaction_transform_vector( &direction, camera, &transformed ) ;
	MGS00_NewJointBurst( 80.0F,
		&john->character.worldMatrix.row[ 3 ], &direction, 1 ) ;
	modelId = STR_Strcode( ( u_char const * )"piece01" ) +
		( john_interaction_random() >> 16 & 3U ) ;
	MGS00_NewDebrisScatter( 10.0F, 20.0F, 50.0F, -2.7222223F, 0.98F,
		&john->character.worldMatrix.row[ 3 ], &direction,
		&scaleBase, &scaleRange, 0x80505080U, 0x01010101U,
		1200, 300, modelId, 3, 2 ) ;
}

static void john_interaction_dispatch( MGS00_JOHN *john, int operation,
	int includeRangeData )
{
	MGS00_CONTACT_RUNTIME *runtime ;
	FVECTOR const *contactArgument ;
	u_int const *directionArgument ;

	runtime = &john->rangeState.runtime ;
	if( includeRangeData != 0 ){
		contactArgument = &runtime->contactState.hitDirection ;
		directionArgument = &runtime->variantId ;
	}else{
		contactArgument = 0 ;
		directionArgument = 0 ;
	}
	FX_ObjTagDispatch( runtime->effectTag, operation,
		&john->character.fxTag,
		&john->character.collisionDamage,
		contactArgument, directionArgument ) ;
}

static void john_interaction_request_contact( MGS00_JOHN *john,
	int action )
{
	john->rangeState.runtime.contactReactionCount++ ;
	if( GS_Environment( "GS_TRACE_JOHN_COUNT" ) != NULL )
		fprintf( stderr, "[jcount] frame=%u id=%p INC -> %d action=%d state=%d\n",
			ACT_FrameCount, ( void * )&john->damage,
			john->rangeState.runtime.contactReactionCount,
			john->character.currentAction, john->stateMachine.currentState ) ;
	MGS00_StateMachineRequestException( &john->stateMachine,
		MGS00_JOHN_CONTACT_ACTION, action, 1 ) ;
}

static int john_interaction_select_grab( MGS00_JOHN *john,
	COL_OBJ *target,
	MGS00_CONTACT_RUNTIME *runtime )

{
	MGS00_JOHN_DAMAGE *status ;

	if( target == NULL ) return -1 ;
	if( john_interaction_effect_is_idle( john ) == 0 ) return -1 ;
	status = &john->damage ;
	if( ( john->damage.base.state.eventFlags & MGS00_JOHN_STATUS_BUSY ) != 0 ){
		return -1 ;
	}
	if( status->base.state.current <= 0 ) return -1 ;
	if( john->character.groundLockA != 0 ) return -1 ;
	if( ( target->attackSubAttributes & MGS00_JOHN_TARGET_BLOCKED ) != 0 ) return -1 ;
	if( ( john->damage.base.state.eventFlags & 0x80U ) != 0 ) return -1 ;
	if( ( status->state & 4U ) == 0 ) return -1 ;
	if( john_interaction_random_unit() < 0.3F ) return 21 ;
	(void)runtime ;
	return -1 ;
}

static int john_interaction_select_contact( MGS00_JOHN *john,
	COL_OBJ *target,
	MGS00_CONTACT_RUNTIME *runtime )

{
	MGS00_JOHN_DAMAGE *status ;
	float probability ;

	if( target == NULL ) return -2 ;
	if( john_interaction_effect_is_idle( john ) == 0 ) return -2 ;
	status = &john->damage ;
	if( ( john->damage.base.state.eventFlags & MGS00_JOHN_STATUS_BUSY ) != 0 ){
		return -2 ;
	}
	if( status->base.state.current <= 0 ) return -2 ;
	if( john->character.groundLockA != 0 ) return -2 ;
	if( ( target->attackSubAttributes & MGS00_JOHN_TARGET_ACTION_A ) != 0 ) return -1 ;
	if( ( target->attackSubAttributes & MGS00_JOHN_TARGET_ACTION_B ) != 0 ) return -2 ;
	if( ( status->state & 4U ) == 0 ) return -2 ;
	probability = 0.3F ;
	if( runtime->burstReactionCount < 4 ){
		probability = 0.4F ;
	}
	if( john_interaction_random_unit() < probability ) return 21 ;
	return -2 ;
}

static int john_interaction_select_fallback( MGS00_JOHN *john,
	COL_OBJ *target,
	MGS00_CONTACT_RUNTIME *runtime )

{
	MGS00_JOHN_DAMAGE *status ;

	if( target == NULL ) return -2 ;
	if( john_interaction_effect_is_idle( john ) == 0 ) return -2 ;
	status = &john->damage ;
	if( ( john->damage.base.state.eventFlags & MGS00_JOHN_STATUS_BUSY ) != 0 ){
		return -2 ;
	}
	if( status->base.state.current <= 0 ) return -2 ;
	if( john->character.groundLockA != 0 ) return -2 ;
	if( ( target->attackSubAttributes & MGS00_JOHN_TARGET_ACTION_A ) != 0 ) return -1 ;
	if( ( target->attackSubAttributes & MGS00_JOHN_TARGET_ACTION_B ) != 0 ) return -2 ;
	(void)runtime ;
	if( ( john->damage.base.state.eventFlags & MGS00_JOHN_TARGET_STATE_A ) != 0 ){
		return 21 ;
	}
	return -2 ;
}

static int john_interaction_register( MGS00_CONTACT_RUNTIME *runtime,
	u_long64 collisionHandle, u_int variantId, u_int attackAttributes,
	u_int attackSubAttributes )

{
	u_int index ;

	if( ( attackSubAttributes & 0x1000U ) != 0 ) return 1 ;
	if( runtime->historyCursor >= 4 ) return 0 ;
	if( runtime->historyCursor != 0 ){
		for( index = 0 ; index < runtime->historyCursor ; index++ ){
			if( runtime->historyVariantIds[ index ] != variantId ) continue ;
			if( runtime->historyCollisionHandles[ index ] != collisionHandle ) continue ;
			if( runtime->historyAttackAttributes[ index ] != attackAttributes ) continue ;
			if( runtime->historyAttackSubAttributes[ index ] == attackSubAttributes ) return 0 ;
		}
	}
	index = runtime->historyCursor & 3U ;
	runtime->historyVariantIds[ index ] = variantId ;
	runtime->historyCollisionHandles[ index ] = collisionHandle ;
	runtime->historyAttackAttributes[ index ] = attackAttributes ;
	runtime->historyAttackSubAttributes[ index ] = attackSubAttributes ;
	runtime->historyCursor = ( runtime->historyCursor + 1U ) & 3U ;
	return 1 ;
}

static void john_interaction_start_burst( MGS00_JOHN *john,
	MGS00_CONTACT_RUNTIME *runtime )

{
	if( john_interaction_register( runtime, runtime->committedCollisionHandle,
		runtime->variantId, runtime->attackAttributes, runtime->attackSubAttributes ) != 0 ){
		FMATRIX matrix ;
		AN_MODEL *model ;
		FVECTOR *start ;
		FVECTOR *end ;
		u_int soundId ;

		memcpy( &matrix, CAM_GetMatrixPtr(), sizeof( matrix ) ) ;
		model = john->character.model ;
		start = NULL ;
		end = NULL ;
		if( model != NULL ){
			start = &model->worldMats[ 14 ].row[ 3 ] ;
			end = &model->worldMats[ 9 ].row[ 3 ] ;
		}
		AN_VecLerp( 0.5F, &matrix.row[ 3 ], start, end ) ;
		if( john_interaction_random_unit() < 0.5F ){
			soundId = 4221 ;
		}else{
			soundId = 4223 ;
		}
		SD_Play3DObject( soundId,
			( void * )( size_t )john->character.daemonSlot, NULL,
			&john->character.worldMatrix.row[ 3 ], NULL ) ;
		MGS00_SpawnMatrixBurstPair( &matrix ) ;
	}
}

static void john_interaction_commit( MGS00_JOHN *john, int action )

{
	MGS00_CONTACT_RUNTIME *runtime ;

	runtime = &john->rangeState.runtime ;
	john_interaction_dispatch( john, MGS00_JOHN_CONTACT_ACTION, 0 ) ;
	john_interaction_start_burst( john, runtime ) ;
	runtime->burstReactionCount++ ;
	MGS00_StateMachineRequestException( &john->stateMachine, MGS00_JOHN_STATE_GUARD,
		action, 1 ) ;
}

static void john_interaction_handle_guarded( MGS00_JOHN *john,
	COL_OBJ *target )

{
	MGS00_CONTACT_RUNTIME *runtime ;
	MGS00_JOHN_COMMAND_ENTRY const *entry ;
	int action ;

	if( target == NULL ) return ;
	runtime = &john->rangeState.runtime ;
	john_interaction_build_contact( john, target ) ;
	action = john_interaction_select_grab( john, target, runtime ) ;
	if( action >= 0 && MGS00_JohnUpdateRangeRuntime( runtime ) != 0 ){
		john_interaction_commit( john, action ) ;
		return ;
	}
	entry = john->linkTarget.commands ;
	action = MGS00_JohnSelectCommand( entry, target->attackAttributes ) ;
	if( action >= 0 && MGS00_JohnUpdateRangeRuntime( runtime ) != 0 ){
		john_interaction_dispatch( john, 1, 1 ) ;
		john_interaction_request_contact( john, action ) ;
	}
}

static void john_interaction_handle_active( MGS00_JOHN *john,
	COL_OBJ *target )

{
	MGS00_CONTACT_RUNTIME *runtime ;
	MGS00_JOHN_COMMAND_ENTRY const *entry ;
	int action ;
	int contactAction ;

	if( john->damage.base.state.flags & MGS00_DAMAGE_HIT_SUPPRESSED ){
		if( GS_Environment( "GS_TRACE_JOHN_COUNT" ) != NULL )
			fprintf( stderr, "[jwhiff] frame=%u id=%p suppressed hp=%d suppressT=%d state=%d\n",
				ACT_FrameCount, ( void * )&john->damage,
				john->damage.base.state.current,
				john->damage.base.state.hitSuppressionTime,
				john->stateMachine.currentState ) ;
		return ;
	}
	if( target == NULL ) return ;
	runtime = &john->rangeState.runtime ;
	john_interaction_build_contact( john, target ) ;
	action = john_interaction_select_contact( john, target, runtime ) ;
	if( action >= 0 && MGS00_JohnUpdateRangeRuntime( runtime ) != 0 ){
		john_interaction_commit( john, action ) ;
		return ;
	}
	contactAction = action ;
	entry = john->linkTarget.commands ;
	action = MGS00_JohnSelectCommand( entry, target->attackAttributes ) ;
	if( action >= 0 && MGS00_JohnUpdateRangeRuntime( runtime ) != 0 ){
		if( contactAction == -1 ){
			john_interaction_dispatch( john, 3, 0 ) ;
		}
		john_interaction_dispatch( john, 1, 1 ) ;
		john_interaction_request_contact( john, action ) ;
	}
}

static void john_interaction_handle_default( MGS00_JOHN *john,
	COL_OBJ *target )

{
	MGS00_CONTACT_RUNTIME *runtime ;
	MGS00_JOHN_COMMAND_ENTRY const *entry ;
	int action ;

	if( target == NULL ) return ;
	runtime = &john->rangeState.runtime ;
	john_interaction_build_contact( john, target ) ;
	if( ( john->damage.base.state.flags & 0x01fc0000U ) == 0 ){
		action = john_interaction_select_grab( john, target, runtime ) ;
		if( action >= 0 && MGS00_JohnUpdateRangeRuntime( runtime ) != 0 ){
			john_interaction_commit( john, action ) ;
			return ;
		}
		action = john_interaction_select_fallback( john, target, runtime ) ;
		if( action >= 0 && MGS00_JohnUpdateRangeRuntime( runtime ) != 0 ){
			john_interaction_commit( john, action ) ;
			return ;
		}
	}
	entry = john->linkTarget.commands ;
	action = MGS00_JohnSelectCommand( entry, target->attackAttributes ) ;
	if( action >= 0 && MGS00_JohnUpdateRangeRuntime( runtime ) != 0 ){
		john_interaction_dispatch( john, 1, 1 ) ;
		john_interaction_request_contact( john, action ) ;
	}
}

void MGS00_JohnUpdateInteraction( MGS00_JOHN *john )
{
	MGS00_CONTACT_RUNTIME *runtime ;
	COL_OBJ *target ;
	u_int flags ;

	runtime = &john->rangeState.runtime ;
	MGS00_JohnTickRangeRuntime( runtime ) ;
	flags = john->damage.base.state.eventFlags ;
	if( ( flags & MGS00_JOHN_STATUS_INTERACTION ) != 0 ){
		if( ( flags & MGS00_JOHN_STATUS_GRABBED ) == 0 ) return ;
		if( MGS00_JohnValidateRangeTarget( runtime ) == 0 ) return ;
		target = COL_ResolveHandle( runtime->selectedCollisionHandle ) ;
		if( ( john->cameraTarget.flags & 0x00010000U ) != 0 ) return ;
		john_interaction_build_contact( john, target ) ;
		if( MGS00_JohnUpdateRangeRuntime( runtime ) != 0 ){
			john_interaction_emit_grab_response( john ) ;
		}
		return ;
	}
	if( MGS00_JohnValidateRangeTarget( runtime ) == 0 ) return ;
	target = COL_ResolveHandle( runtime->selectedCollisionHandle ) ;
	if( ( john->cameraTarget.flags & 0x00010000U ) != 0 ){
		if( MGS00_JohnTryGrabbedTarget( john, target ) != 0 ) return ;

		CAM_TargetMarkReady( &john->cameraTarget ) ;
		CAM_TargetResetBinding( &john->cameraTarget ) ;
		return ;
	}
	if( ( flags & 0x00000200U ) != 0 ){
		john_interaction_handle_guarded( john, target ) ;
	}else if( ( flags & 0x000000c0U ) != 0 ){
		john_interaction_handle_active( john, target ) ;
	}else{
		john_interaction_handle_default( john, target ) ;
	}
}
