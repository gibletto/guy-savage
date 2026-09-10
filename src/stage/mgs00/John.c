#include "pc_runtime.h"
#include "John.h"
#include "John_steering.h"
#include "John_combat.h"
#include "John_actions_table.h"
#include "John_link.h"
#include "John_reaction_effects.h"
#include "John_states.h"
#include "John_sword_attachment.h"
#include "player.h"
#include "../../game/game.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libsnd/libsnd.h"
#include <math.h>
#include <string.h>

#include "frame_feedback.h"
#include <stdio.h>
#include <stdlib.h>
#include "libmt.h"
#include "character_common.h"
#include "John_interaction.h"

DECL_ALIGN16 MGS00_JOHN_COMMAND_ENTRY const MGS00_JohnCommands[ 13 ] ALIGN16 = {
	{ 0x00010000U, 7 }, { 0x00000008U, 11 },
	{ 0x00000004U, 13 }, { 0x00004000U, 9 },
	{ 0x00002000U, 9 }, { 0x00001000U, 9 },
	{ 0x00000400U, 9 }, { 0x00000200U, 9 },
	{ 0x00000100U, 9 }, { 0x00000002U, 8 },
	{ 0x00000020U, 7 }, { 0x00000010U, 7 },
	{ 0, -1 }
} ;

typedef struct _MGS00_JOHN_TRACE_STATE {
	MGS00_JOHN	*john ;
	int		health ;
	int		characterHealth ;
	int		action ;
	u_int		stateFlags ;
} MGS00_JOHN_TRACE_STATE ;

#define MGS00_JOHN_TRACE_STATE_COUNT	16

static void john_trace_combat_state( MGS00_JOHN *john )
{
	static MGS00_JOHN_TRACE_STATE state[ MGS00_JOHN_TRACE_STATE_COUNT ] ;
	MGS00_JOHN_TRACE_STATE *entry ;
	int i ;

	if( GS_Environment( "GS_TRACE_JOHN_COMBAT" ) == NULL || john->character.damage == NULL )
		return ;
	entry = NULL ;
	for( i = 0 ; i < MGS00_JOHN_TRACE_STATE_COUNT ; i++ ){
		if( state[ i ].john == john ){
			entry = &state[ i ] ;
			break ;
		}
		if( entry == NULL && state[ i ].john == NULL ) entry = &state[ i ] ;
	}
	if( entry == NULL ) return ;
	if( entry->john == john && entry->health == john->damage.base.state.current &&
		entry->characterHealth == john->character.damage->current &&
		entry->action == john->character.currentAction &&
		entry->stateFlags == john->damage.base.state.flags ) return ;
	entry->john = john ;
	entry->health = john->damage.base.state.current ;
	entry->characterHealth = john->character.damage->current ;
	entry->action = john->character.currentAction ;
	entry->stateFlags = john->damage.base.state.flags ;
	fprintf( stderr, "[john-combat] frame=%u john=%p model=%p health=%d/%d "
		"character-damage=%p expected-damage=%p character-health=%d action=%d "
		"action-time=%d state=%08x contact=%08x event=%08x effect=%08x "
		"world=(%g,%g,%g,%g) model-matrix=(%g,%g,%g,%g)\n",
		ACT_FrameCount, ( void * )john, ( void * )john->character.model,
		john->damage.base.state.current,
		john->damage.base.state.maximum, ( void * )john->character.damage,
		( void * )&john->damage.base.state,
		john->character.damage->current, john->character.currentAction,
		john->character.actionTime, john->damage.base.state.flags,
		john->damage.base.state.previousFlags, john->damage.base.state.eventFlags,
		john->modelEffect.attachmentFlags,
		john->character.worldMatrix.m[ 3 ][ 0 ],
		john->character.worldMatrix.m[ 3 ][ 1 ],
		john->character.worldMatrix.m[ 3 ][ 2 ],
		john->character.worldMatrix.m[ 3 ][ 3 ],
		john->character.modelMatrix.m[ 3 ][ 0 ],
		john->character.modelMatrix.m[ 3 ][ 1 ],
		john->character.modelMatrix.m[ 3 ][ 2 ],
		john->character.modelMatrix.m[ 3 ][ 3 ] ) ;
}

static void john_trace_motion_state( MGS00_JOHN const *john )
{
	MGS00_MOTION const *motion ;
	u_int first, last ;
	char const *text ;

	text = GS_Environment( "GS_TRACE_JOHN_MOTION_FROM" ) ;
	if( text == NULL ) return ;
	first = ( u_int )strtoul( text, NULL, 0 ) ;
	text = GS_Environment( "GS_TRACE_JOHN_MOTION_TO" ) ;
	last = text != NULL ? ( u_int )strtoul( text, NULL, 0 ) : first ;
	if( ACT_FrameCount < first || ACT_FrameCount > last ) return ;
	motion = john->character.motion ;
	fprintf( stderr,
		"[john-motion] frame=%u john=%p action=%d time=%d motion=%p no=%d "
		"play=(%.9g/%.9g) root=(%.9g,%.9g) "
		"world=(%.9g,%.9g,%.9g,%.9g) "
		"move-a=(%.9g,%.9g,%.9g,%.9g) move-b=(%.9g,%.9g,%.9g,%.9g) "
		"move-c=(%.9g,%.9g,%.9g,%.9g)\n",
		ACT_FrameCount, ( void const * )john,
		john->character.currentAction, john->character.actionTime,
		( void const * )motion, john->character.motionNo[ 0 ],
		motion != NULL && motion->channels != NULL ? motion->channels->playTime : -1.0F,
		motion != NULL && motion->channels != NULL ? motion->channels->totalTime : -1.0F,
		motion != NULL ? motion->step.vx : 0.0F,
		motion != NULL ? motion->step.vz : 0.0F,
		john->character.worldMatrix.m[ 3 ][ 0 ],
		john->character.worldMatrix.m[ 3 ][ 1 ],
		john->character.worldMatrix.m[ 3 ][ 2 ],
		john->character.worldMatrix.m[ 3 ][ 3 ],
		john->character.velocity.vx, john->character.velocity.vy,
		john->character.velocity.vz, john->character.velocity.vw,
		john->character.targetVelocity.vx, john->character.targetVelocity.vy,
		john->character.targetVelocity.vz, john->character.targetVelocity.vw,
		john->character.moveDirection.vx, john->character.moveDirection.vy,
		john->character.moveDirection.vz, john->character.moveDirection.vw ) ;
}

static void john_trace_range_state( MGS00_JOHN const *john )
{
	FVECTOR const *playerPosition ;
	float dx, dy, dz, distance ;
	u_int first, last ;
	char const *text ;

	text = GS_Environment( "GS_TRACE_JOHN_RANGE_FROM" ) ;
	if( text == NULL || MGS00_PlayerWork == NULL ) return ;
	first = ( u_int )strtoul( text, NULL, 0 ) ;
	text = GS_Environment( "GS_TRACE_JOHN_RANGE_TO" ) ;
	last = text != NULL ? ( u_int )strtoul( text, NULL, 0 ) : first ;
	if( ACT_FrameCount < first || ACT_FrameCount > last ) return ;
	playerPosition = &MGS00_PlayerWork->character.worldMatrix.row[ 3 ] ;
	dx = playerPosition->vx - john->character.worldMatrix.m[ 3 ][ 0 ] ;
	dy = playerPosition->vy - john->character.worldMatrix.m[ 3 ][ 1 ] ;
	dz = playerPosition->vz - john->character.worldMatrix.m[ 3 ][ 2 ] ;
	distance = sqrtf( dx * dx + dy * dy + dz * dz ) ;
	fprintf( stderr,
		"[john-range] frame=%u john=%p state=%d action=%d time=%d "
		"health=%d distance=%.9g flags68=%08x request6c=%08x "
		"rig=%d grounded=%d world=(%.9g,%.9g,%.9g) "
		"player=(%.9g,%.9g,%.9g) delta=(%.9g,%.9g,%.9g)\n",
		ACT_FrameCount, ( void const * )john,
		john->stateMachine.currentState, john->character.currentAction,
		john->character.actionTime,
		john->character.damage != NULL ? john->damage.base.state.current : -1, distance,
		( u_int )john->stateMachine.signals,
		( u_int )john->stateMachine.raisedSignals,
		john->character.moveInputNeutral, john->character.grounded,
		john->character.worldMatrix.m[ 3 ][ 0 ],
		john->character.worldMatrix.m[ 3 ][ 1 ],
		john->character.worldMatrix.m[ 3 ][ 2 ],
		playerPosition->vx, playerPosition->vy, playerPosition->vz,
		dx, dy, dz ) ;
}

static void john_trace_nonfinite_stage( char const *stage,
	MGS00_JOHN const *john )
{
	static u_int reportCount ;
	MGS00_CHARACTER const *character ;
	FVECTOR const *world ;
	MGS00_MOTION const *motion ;
	int row, column, finite ;

	if( GS_Environment( "GS_TRACE_JOHN_NONFINITE" ) == NULL ||
		reportCount >= 32 ) return ;
	character = &john->character ;
	world = &character->worldMatrix.row[ 3 ] ;
	finite = 1 ;
	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			if( !isfinite( character->worldMatrix.m[ row ][ column ] ) ){
				finite = 0 ;
			}
		}
	}
	if( finite &&
		isfinite( character->velocity.vx ) &&
		isfinite( character->velocity.vy ) &&
		isfinite( character->velocity.vz ) &&
		isfinite( character->targetVelocity.vx ) &&
		isfinite( character->targetVelocity.vy ) &&
		isfinite( character->targetVelocity.vz ) &&
		isfinite( character->moveDirection.vx ) &&
		isfinite( character->moveDirection.vy ) &&
		isfinite( character->moveDirection.vz ) ) return ;
	motion = character->motion ;
	reportCount++ ;
	fprintf( stderr,
		"[john-nonfinite] frame=%u stage=%s john=%p action=%d time=%d "
		"motion=%d root=(%.9g,%.9g) world=(%.9g,%.9g,%.9g,%.9g) "
		"basis0=(%.9g,%.9g,%.9g,%.9g) basis1=(%.9g,%.9g,%.9g,%.9g) "
		"basis2=(%.9g,%.9g,%.9g,%.9g) "
		"a=(%.9g,%.9g,%.9g,%.9g) b=(%.9g,%.9g,%.9g,%.9g) "
		"c=(%.9g,%.9g,%.9g,%.9g)\n",
		ACT_FrameCount, stage, ( void const * )john,
		character->currentAction, character->actionTime,
		character->motionNo[ 0 ], motion != NULL ? motion->step.vx : 0.0F,
		motion != NULL ? motion->step.vz : 0.0F,
		world->vx, world->vy, world->vz, world->vw,
		character->worldMatrix.m[ 0 ][ 0 ],
		character->worldMatrix.m[ 0 ][ 1 ],
		character->worldMatrix.m[ 0 ][ 2 ],
		character->worldMatrix.m[ 0 ][ 3 ],
		character->worldMatrix.m[ 1 ][ 0 ],
		character->worldMatrix.m[ 1 ][ 1 ],
		character->worldMatrix.m[ 1 ][ 2 ],
		character->worldMatrix.m[ 1 ][ 3 ],
		character->worldMatrix.m[ 2 ][ 0 ],
		character->worldMatrix.m[ 2 ][ 1 ],
		character->worldMatrix.m[ 2 ][ 2 ],
		character->worldMatrix.m[ 2 ][ 3 ],
		character->velocity.vx, character->velocity.vy,
		character->velocity.vz, character->velocity.vw,
		character->targetVelocity.vx, character->targetVelocity.vy,
		character->targetVelocity.vz, character->targetVelocity.vw,
		character->moveDirection.vx, character->moveDirection.vy,
		character->moveDirection.vz, character->moveDirection.vw ) ;
}

static s64 john_receive_event( int message, void *object,
	FX_OBJTAG const *sourceTag, void const *data, void const *extra,
	void const *context )
{
	return MGS00_JohnReceiveMessage( message, object, sourceTag,
		data, extra, context ) ;
}

#define MGS00_JOHN_BLADE_COLOR		0x902a210c
#define MGS00_JOHN_BLADE_POINT_COUNT	10

static char const *JohnEnabledJoints[] = {
	"MESH_neckU", "MESH_neckF", "MESH_LarmF", "MESH_LarmU",
	"MESH_RarmF", "MESH_RarmU", "MESH_LchestU", "MESH_LchestF",
	"MESH_RchestU", "MESH_RchestF", "MESH_LspineU", "MESH_LspineF",
	"MESH_RspineU", "MESH_RspineF", "MESH_waistU", "MESH_waistF",
	"MESH_LthighU", "MESH_LthighF", "MESH_RthighU", "MESH_RthighF",
	"MESH_RarmBLD", "MESH_LarmBLD", "MESH_headBLD"
} ;

static FVECTOR const JohnRightBladePoints[ 4 ] = {
	{ 1050.0F, -29.98F, -85.0F, 1.0F },
	{ 108.33F, -30.0F, -135.0F, 1.0F },
	{ 121.66F, -30.0F, -95.0F, 1.0F },
	{ -152.5F, -29.98F, -65.0F, 1.0F }
} ;

static FVECTOR const JohnLeftBladePoints[ 4 ] = {
	{ -1050.0F, -29.98F, -85.0F, 1.0F },
	{ -108.33F, -30.0F, -135.0F, 1.0F },
	{ -121.66F, -30.0F, -95.0F, 1.0F },
	{ 152.5F, -29.98F, -65.0F, 1.0F }
} ;

static MGS00_CHARACTER_CONFIG const JohnCharacterConfig = {
	700.0F, 500.0F, 700.0F, 100.0F, 0.25F, 1, 0.5F
} ;

static u_short const JohnRigJoints[ 4 ] = { 4, 11, 8, 0 } ;

void MGS00_JohnEnableDamageCollision(
	MGS00_JOHN *john )
{
	COL_OBJ *cameraHitSource ;

	cameraHitSource = &john->cameraTarget.hitSource ;
	john->character.collisionDamage.frame_flags &= ~COL_FRAME_DISABLED ;
	cameraHitSource->frame_flags &= ~COL_FRAME_DISABLED ;
}

void MGS00_JohnDisableDamageCollision(
	MGS00_JOHN *john )
{
	COL_OBJ *cameraHitSource ;

	cameraHitSource = &john->cameraTarget.hitSource ;
	john->character.collisionDamage.frame_flags |= COL_FRAME_DISABLED ;
	cameraHitSource->frame_flags |= COL_FRAME_DISABLED ;
}

void MGS00_JohnEnableCollisions( MGS00_JOHN *john )
{
	MGS00_JohnEnableDamageCollision( john ) ;
	MGS00_CharacterEnableBodyCollision( &john->character ) ;
}

void MGS00_CharacterEnableBodyCollision(
	MGS00_CHARACTER *character )
{
	character->collisionBody.frame_flags &= ~COL_FRAME_DISABLED ;
	character->collisionSensor.frame_flags &= ~COL_FRAME_DISABLED ;
}

typedef char mgs00_john_init_param_layout_check[
	sizeof( MGS00_ENEMY_PLACEMENT ) == 0x0c &&
	offsetof( MGS00_ENEMY_PLACEMENT, yaw ) == 0x02 &&
	offsetof( MGS00_ENEMY_PLACEMENT, mode ) == 0x08 ? 1 : -1 ] ;
typedef char mgs00_john_tail_layout_check[
	sizeof( MGS00_ENEMY_MOVEMENT ) == 0x30 &&
	offsetof( MGS00_JOHN_TAIL, messageVector0 ) == 0x40 &&
	offsetof( MGS00_JOHN_TAIL, messageVector1 ) == 0x50 &&
	offsetof( MGS00_JOHN_TAIL, swordEffect ) == 0x70 &&
	offsetof( MGS00_JOHN_TAIL, bladeEffect ) == 0x80 &&
	offsetof( MGS00_JOHN_TAIL, bladeValue ) == 0xa8 &&
	offsetof( MGS00_JOHN_TAIL, headPart ) == 0xb8 &&
	offsetof( MGS00_JOHN_TAIL, model ) == 0xb8 + 2 * sizeof( void * ) ? 1 : -1 ] ;

void MGS00_EnemyClearCounterSet0( MGS00_JOHN *john ) ;
void MGS00_EnemyClearCounterSet1( MGS00_JOHN *john ) ;
void MGS00_EnemyClearVectors( MGS00_JOHN *john ) ;
void MGS00_EnemyClearMatrix( MGS00_JOHN *john ) ;
void MGS00_EnemyResetRangeContact( MGS00_CONTACT_FRAME *state ) ;
void MGS00_EnemyResetEffects( MGS00_JOHN *john ) ;
void MGS00_JohnTickRangeRuntime( MGS00_CONTACT_RUNTIME *runtime ) ;
int MGS00_JohnValidateRangeTarget( MGS00_CONTACT_RUNTIME *runtime ) ;
void MGS00_JohnBuildRangeContact( FMATRIX const *matrix, u_long64 target,
	MGS00_CONTACT_FRAME *state ) ;
int MGS00_JohnBuildRangeContactResolved( FMATRIX const *matrix,
	COL_OBJ const *resolvedTarget, MGS00_CONTACT_FRAME *state ) ;

int MGS00_JohnUpdateRangeRuntime(
	MGS00_CONTACT_RUNTIME *runtime ) ;

void MGS00_JohnDamageCollision( COL_OBJ *self,
	COL_OBJ *other ) ;
void MGS00_JohnAttackHit( void *owner, COL_OBJ *self,
	COL_OBJ *other ) ;
void MGS00_JohnAttackSourceHit( void *owner, COL_OBJ *self,
	COL_OBJ *other ) ;
void MGS00_JohnCameraHit( COL_OBJ *self,
	COL_OBJ *other ) ;

void MGS00_JohnMethodUpdate( void *object ) ;
void MGS00_JohnDispatchInput( MGS00_JOHN *john ) ;
void MGS00_JohnFinishInput( MGS00_JOHN *john ) ;
void MGS00_JohnUpdateState( MGS00_JOHN *john ) ;
void MGS00_JohnHandleDamageFlags( MGS00_JOHN *john ) ;
void MGS00_JohnUpdateActor( MGS00_JOHN *john ) ;
void MGS00_JohnFrameUpkeep( void *object ) ;
void MGS00_JohnNoOp( void *object ) ;
int MGS00_JohnResetPlacement( void *object ) ;
int MGS00_JohnFinishSpecial( void *object ) ;
void MGS00_JohnDamageMethod( void *object, u_long flags ) ;
void MGS00_JohnDamageBaseMethod( void *object, u_long flags ) ;
void MGS00_JohnCameraDestroy( CAM_ATTACH_TARGET *target, u_long flags ) ;
void MGS00_JohnCameraMethod( CAM_ATTACH_TARGET *target,
	FMATRIX *matrix ) ;

static void john_dispatch_input_callback( void *object )
{
	MGS00_JohnDispatchInput( object ) ;
}

static void john_finish_input_callback( void *object )
{
	MGS00_JohnFinishInput( object ) ;
}

static void john_update_state_callback( void *object )
{
	MGS00_JohnUpdateState( object ) ;
}

static void john_update_actor_callback( void *object )
{
	MGS00_JohnUpdateActor( object ) ;
}

static void enemy_destroy_callback( void *object, u_long flags )
{
	MGS00_EnemyDestruct( object, flags ) ;
}

static MGS00_JOHN_METHOD_TABLE const JohnMethodTable = {
	.character = {
		.actor = {
			.destroy = MGS00_JohnDestroy,
			.update = MGS00_CharacterUpdateCallback
		},
		.beforeAction = MGS00_JohnMethodUpdate,
		.afterAction = john_dispatch_input_callback,
		.finishInput = john_finish_input_callback,
		.reservedMethod06 = MGS00_CharacterMethod06,
		.applyMovement = MGS00_CharacterMovementCallback,
		.resolveWall = MGS00_CharacterWallCallback,
		.resolveGround = MGS00_CharacterGroundCallback,
		.updateInput = MGS00_CharacterInputCallback,
		.updatePad = john_update_state_callback,
		.updateModel = MGS00_CharacterModelCallback,
		.updateScript = MGS00_CharacterScriptCallback,
		.postInput = MGS00_CharacterPostInputCallback
	},
	.updateActor = john_update_actor_callback,
	.dispatchInput = MGS00_JohnFrameUpkeep,
	.finishInput = MGS00_JohnNoOp,
	.resetPlacement = MGS00_JohnResetPlacement,
	.finishSpecial = MGS00_JohnFinishSpecial,
	.applyInput = MGS00_JohnApplyInput
} ;
static ACT_VTABLE const JohnDamageMethodTable = {
	.destroy = MGS00_JohnDamageMethod,
	.update = NULL
} ;
static ACT_VTABLE const JohnDamageBaseMethodTable = {
	.destroy = MGS00_JohnDamageBaseMethod,
	.update = NULL
} ;
static CAM_TARGET_METHOD_TABLE const JohnCameraMethodTable = {
	.destroy = MGS00_JohnCameraDestroy,
	.setupBasic = CAM_TargetSetupBasic,
	.setupFull = CAM_TargetSetupFull,
	.setAttackSide = CAM_TargetNullMethod3,
	.notifyGrab = MGS00_JohnCameraMethod
} ;

static void enemy_update_actor_noop( void *object )
{
	( void )object ;
}

static void enemy_dispatch_input_noop( void *object )
{
	( void )object ;
}

static void enemy_finish_input_noop( void *object )
{
	( void )object ;
}

static int enemy_reset_placement_noop( void *object )
{
	( void )object ;
	return 0 ;
}

static int enemy_finish_special_noop( void *object )
{
	( void )object ;
	return 0 ;
}

static void enemy_apply_input_noop( void *object, MGS00_JOHN *john )
{
	( void )object ;
	( void )john ;
}

static MGS00_JOHN_METHOD_TABLE const EnemyMethodTable = {
	.character = {
		.actor = {
			.destroy = enemy_destroy_callback,
			.update = MGS00_CharacterUpdateCallback
		},
		.beforeAction = MGS00_JohnMethodUpdate,
		.afterAction = john_dispatch_input_callback,
		.finishInput = john_finish_input_callback,
		.reservedMethod06 = MGS00_CharacterMethod06,
		.applyMovement = MGS00_CharacterMovementCallback,
		.resolveWall = MGS00_CharacterWallCallback,
		.resolveGround = MGS00_CharacterGroundCallback,
		.updateInput = MGS00_CharacterInputCallback,
		.updatePad = MGS00_CharacterUpdatePadNoOp,
		.updateModel = MGS00_CharacterModelCallback,
		.updateScript = MGS00_CharacterScriptCallback,
		.postInput = MGS00_CharacterPostInputCallback
	},
	.updateActor = enemy_update_actor_noop,
	.dispatchInput = enemy_dispatch_input_noop,
	.finishInput = enemy_finish_input_noop,
	.resetPlacement = enemy_reset_placement_noop,
	.finishSpecial = enemy_finish_special_noop,
	.applyInput = enemy_apply_input_noop
} ;

static MGS00_JOHN_METHOD_TABLE const *john_method_table( void )
{
	return &JohnMethodTable ;
}

static MGS00_JOHN_METHOD_TABLE const *enemy_method_table( void )
{
	return &EnemyMethodTable ;
}

static ACT_VTABLE const *john_damage_method_table( void )
{
	return &JohnDamageMethodTable ;
}

static ACT_VTABLE const *john_damage_base_method_table( void )
{
	return &JohnDamageBaseMethodTable ;
}

static CAM_TARGET_METHOD_TABLE const *john_camera_method_table( void )
{
	return &JohnCameraMethodTable ;
}

void MGS00_JohnDamageBaseMethod( void *object,
	u_long flags )
{
	MGS00_JOHN_DAMAGE *damage ;

	damage = object ;
	damage->base.vtable = john_damage_base_method_table() ;
	MGS00_DamageObjectDestruct( &damage->base, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		MEM_Free( damage ) ;
	}
}

void MGS00_JohnDamageMethod( void *object,
	u_long flags )
{
	MGS00_JOHN_DAMAGE *damage ;

	damage = object ;
	damage->base.vtable = john_damage_base_method_table() ;
	MGS00_DamageObjectDestruct( &damage->base, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		MEM_Free( damage ) ;
	}
}

void MGS00_JohnCameraDestroy( CAM_ATTACH_TARGET *target,
	u_long flags )
{
	target->classDesc = john_camera_method_table() ;
	CAM_TargetDestroy( target, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		MEM_Free( target ) ;
	}
}

void MGS00_JohnCameraMethod( CAM_ATTACH_TARGET *target,
	FMATRIX *matrix )
{
	COL_OBJ *collision ;
	MGS00_JOHN *john ;

	collision = &target->hitSource ;
	john = ( MGS00_JOHN * )ACT_ResolveHandle(
		( u_long )collision->self_handle ) ;
	if( john != NULL ){
		john->rangeState.runtime.contactState.matrix = *matrix ;
		john->damage.base.state.eventFlags |= 0x20 ;
	}
}

static MGS00_CHARACTER_CONFIG const *john_character_config( void )
{
	return &JohnCharacterConfig ;
}

static MGS00_ACTION_ENTRY *john_action_table( void )
{
	return MGS00_JohnActions ;
}

static MGS00_STATE_DESC const *john_state_table( void )
{
	return MGS00_JohnStates ;
}

void MGS00_JohnRangeConstruct(
	MGS00_JOHN_RANGE_STATE *range )
{
	int i ;
	int row ;
	int column ;

	range->probeFlags = 0 ;
	range->targetFlags = 0 ;
	range->heightMinimum = 0.0F ;
	range->heightMaximum = 0.0F ;
	range->nearMinimum = 1.0F ;
	range->nearMaximum = 1.0F ;
	range->farMinimum = 1.0F ;
	range->farMaximum = 1.0F ;
	range->searchDistance = 0.0F ;
	range->directionState = 0 ;
	range->persistenceCounter = 0 ;
	range->collisionMask = 0 ;
	for( i = 0 ; i < 4 ; i++ ){
		range->steeringSource.component[ i ] = 0.0F ;
	}
	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			range->matrix.m[ row ][ column ] = 0.0F ;
		}
		range->matrix.m[ row ][ row ] = 1.0F ;
	}
}

static void john_range_apply_matrix( FVECTOR *output,
	FVECTOR const *input, FMATRIX const *matrix )
{
	FVECTOR vector ;

	vector = *input ;
	output->vx = matrix->m[ 0 ][ 0 ] * vector.vx +
		matrix->m[ 1 ][ 0 ] * vector.vy +
		matrix->m[ 2 ][ 0 ] * vector.vz +
		matrix->m[ 3 ][ 0 ] * vector.vw ;
	output->vy = matrix->m[ 0 ][ 1 ] * vector.vx +
		matrix->m[ 1 ][ 1 ] * vector.vy +
		matrix->m[ 2 ][ 1 ] * vector.vz +
		matrix->m[ 3 ][ 1 ] * vector.vw ;
	output->vz = matrix->m[ 0 ][ 2 ] * vector.vx +
		matrix->m[ 1 ][ 2 ] * vector.vy +
		matrix->m[ 2 ][ 2 ] * vector.vz +
		matrix->m[ 3 ][ 2 ] * vector.vw ;
	output->vw = matrix->m[ 0 ][ 3 ] * vector.vx +
		matrix->m[ 1 ][ 3 ] * vector.vy +
		matrix->m[ 2 ][ 3 ] * vector.vz +
		matrix->m[ 3 ][ 3 ] * vector.vw ;
}

static void john_range_configure_vectors( MGS00_JOHN_RANGE_STATE *range,
	float nearDistance, float farDistance, float height )
{
	FMATRIX rotation ;
	FVECTOR vector ;
	float angle ;
	int row ;
	int column ;

	range->localProbe[ 0 ].component[ 0 ] = 0.0F ;
	range->localProbe[ 0 ].component[ 1 ] = 0.0F ;
	range->localProbe[ 0 ].component[ 2 ] = nearDistance ;
	range->localProbe[ 0 ].component[ 3 ] = 1.0F ;
	range->localProbe[ 1 ].component[ 0 ] = 0.0F ;
	range->localProbe[ 1 ].component[ 1 ] = 0.0F ;
	range->localProbe[ 1 ].component[ 2 ] = farDistance ;
	range->localProbe[ 1 ].component[ 3 ] = 1.0F ;
	range->localProbe[ 2 ].component[ 0 ] = 0.0F ;
	range->localProbe[ 2 ].component[ 1 ] = 0.0F ;
	range->localProbe[ 2 ].component[ 2 ] = farDistance ;
	range->localProbe[ 2 ].component[ 3 ] = 1.0F ;

	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			rotation.m[ row ][ column ] = 0.0F ;
		}
		rotation.m[ row ][ row ] = 1.0F ;
	}
	angle = height * 3.1415927F / 180.0F ;
	MT_RotMatrixY( &rotation, &rotation, -angle ) ;
	vector.vx = 0.0F ;
	vector.vy = 0.0F ;
	vector.vz = farDistance ;
	vector.vw = 1.0F ;
	john_range_apply_matrix( &vector, &vector, &rotation ) ;
	range->localProbe[ 1 ].component[ 0 ] = vector.vx ;
	range->localProbe[ 1 ].component[ 1 ] = vector.vy ;
	range->localProbe[ 1 ].component[ 2 ] = vector.vz ;
	range->localProbe[ 1 ].component[ 3 ] = vector.vw ;

	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			rotation.m[ row ][ column ] = 0.0F ;
		}
		rotation.m[ row ][ row ] = 1.0F ;
	}
	MT_RotMatrixY( &rotation, &rotation, angle ) ;
	vector.vx = 0.0F ;
	vector.vy = 0.0F ;
	vector.vz = farDistance ;
	vector.vw = 1.0F ;
	john_range_apply_matrix( &vector, &vector, &rotation ) ;
	range->localProbe[ 2 ].component[ 0 ] = vector.vx ;
	range->localProbe[ 2 ].component[ 1 ] = vector.vy ;
	range->localProbe[ 2 ].component[ 2 ] = vector.vz ;
	range->localProbe[ 2 ].component[ 3 ] = vector.vw ;
}

void MGS00_JohnInitRange( float nearDistance, float farDistance,
	float height, float limit, MGS00_JOHN_RANGE_STATE *range,
	u_int extent )
{
	MGS00_JohnRangeConstruct( range ) ;
	range->heightMinimum = height ;
	range->heightMaximum = height ;
	range->nearMinimum = nearDistance ;
	range->nearMaximum = nearDistance ;
	range->farMinimum = farDistance ;
	range->farMaximum = farDistance ;
	range->searchDistance = limit ;
	range->collisionMask = extent | 0x0c00 ;
	john_range_configure_vectors( range, nearDistance, farDistance,
		height ) ;
}

static void enemy_reset_runtime( MGS00_CONTACT_RUNTIME *runtime )
{
	int i ;

	runtime->cooldown = 0 ;
	runtime->contactReactionCount = 0 ;
	runtime->burstReactionCount = 0 ;
	runtime->grabBurstCount = 0 ;
	runtime->damage = 0 ;
	runtime->cachedVariantId = 0 ;
	runtime->cachedCollisionHandle = 0 ;
	runtime->cachedAttackAttributes = 0 ;
	runtime->cachedAttackSubAttributes = 0 ;
	runtime->effectTag = 0 ;
	runtime->committedCollisionHandle = 0 ;
	runtime->sourceCollisionHandle = 0 ;
	runtime->selectedCollisionHandle = 0 ;
	runtime->variantId = 0 ;
	runtime->attackAttributes = 0 ;
	runtime->attackSubAttributes = 0 ;
	runtime->groupId = 0 ;
	runtime->sourceGroupId = 0 ;
	MGS00_EnemyResetRangeContact( &runtime->contactState ) ;
	runtime->historyCursor = 0 ;
	for( i = 3 ; i >= 0 ; i-- ){
		runtime->historyVariantIds[ i ] = 0 ;
		runtime->historyCollisionHandles[ i ] = 0 ;
		runtime->historyAttackAttributes[ i ] = 0 ;
		runtime->historyAttackSubAttributes[ i ] = 0 ;
	}
}

static void enemy_reset_movement( MGS00_JOHN *john )
{
	john->movementConfig.distance = 60.0F ;
	john->movementConfig.scale = 1.0F ;
	john->movementConfig.height = 0.0F ;
	john->movementConfig.weight = 1.0F ;
	john->movementConfig.minimumBlend = 0.1F ;
	john->movementConfig.maximumBlend = 0.2F ;
}

void MGS00_EnemyConstruct( MGS00_JOHN *john )
{
	MGS00_CharacterConstruct( &john->character ) ;
	john->character.actor.vtable = &enemy_method_table()->character.actor ;
	MGS00_StateMachineConstruct( &john->stateMachine ) ;
	MGS00_JohnRangeConstruct( &john->rangeState ) ;
	enemy_reset_runtime( &john->rangeState.runtime ) ;
	enemy_reset_movement( john ) ;

	john->linkTarget.tag = 0 ;
	john->linkTarget.threshold[ 0 ] = 2500.0F ;
	john->linkTarget.threshold[ 1 ] = 4000.0F ;
	john->linkTarget.threshold[ 2 ] = 12000.0F ;
	john->linkTarget.threshold[ 3 ] = 20000.0F ;
	john->linkTarget.distance = 10000000.0F ;
	john->linkTarget.directionDot = 0.0F ;
	john->linkTarget.targetDirectionDot = 0.0F ;
}

void MGS00_EnemyDestruct( MGS00_JOHN *john,
	u_long flags )
{
	john->character.actor.vtable = &enemy_method_table()->character.actor ;
	enemy_reset_movement( john ) ;
	enemy_reset_runtime( &john->rangeState.runtime ) ;
	MGS00_StateMachineDestruct( &john->stateMachine, 2 ) ;
	MGS00_CharacterDestruct( &john->character, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( john->character.actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( john ) ;
	}
}

void MGS00_JohnConstruct( MGS00_JOHN *john )
{
	MGS00_EnemyConstruct( john ) ;
	john->character.actor.vtable = &john_method_table()->character.actor ;
	CAM_TargetCreate( &john->cameraTarget ) ;
	john->cameraTarget.classDesc = john_camera_method_table() ;
	MGS00_DamageObjectConstruct( &john->damage.base ) ;
	john->damage.flags = 0 ;
	john->damage.state = 0 ;
	john->damage.base.vtable = john_damage_method_table() ;
	john->tail.modelEffectHandle = 0 ;
	john->tail.bladeEffect[ 0 ] = 0 ;
	john->tail.bladeEffect[ 1 ] = 0 ;
	john->tail.bladeValue[ 0 ] = 0.0F ;
	john->tail.bladeValue[ 1 ] = 0.0F ;
	john->tail.effectHandle[ 0 ] = 0 ;
	john->tail.effectHandle[ 1 ] = 0 ;
	john->tail.effectHandle[ 2 ] = 0 ;
	john->tail.model[ 0 ] = NULL ;
	john->tail.model[ 1 ] = NULL ;
}

static void john_release_blade_effects( MGS00_JOHN *john )
{
	for( int i = 0 ; i < 2 ; i++ ){
		if( ACT_IsHandleValid( john->tail.bladeEffect[ i ] ) ){
			ACT_DestroyActor( john->tail.bladeEffect[ i ] ) ;
		}
		john->tail.bladeEffect[ i ] = 0 ;
	}
}

void MGS00_JohnDestroy( void *object, u_long flags )
{
	MGS00_JOHN	*john ;

	john = object ;
	john_release_blade_effects( john ) ;
	john->character.actor.vtable = &john_method_table()->character.actor ;
	if( john->tail.model[ 0 ] != NULL ){
		AN_RefreshFrame( john->tail.model[ 0 ] ) ;
		AN_DestroyModel( john->tail.model[ 0 ] ) ;
	}
	if( john->tail.model[ 1 ] != NULL ){
		AN_RefreshFrame( john->tail.model[ 1 ] ) ;
		AN_DestroyModel( john->tail.model[ 1 ] ) ;
	}
	john->damage.base.vtable = john_damage_base_method_table() ;
	MGS00_DamageObjectDestruct( &john->damage.base, 0 ) ;
	john->cameraTarget.classDesc = john_camera_method_table() ;
	CAM_TargetDestroy( &john->cameraTarget, 0 ) ;
	MGS00_EnemyDestruct( john, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( john->character.actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( john ) ;
	}
}

void MGS00_JohnResetFields( MGS00_JOHN *john )
{
	MGS00_ENEMY_MOVEMENT	*values ;

	values = &john->tail.control ;
	john->tail.poseCopyHandle = 0 ;
	john->tail.bladeValue[ 0 ] = 0.0F ;
	john->tail.bladeValue[ 1 ] = 0.0F ;
	john->tail.swordVisible1 = 0 ;
	john->tail.swordVisible0 = 0 ;
	values->mode = 0 ;
	values->procedure = 0 ;
	values->speed = 0.8F ;
	values->target.vx = 0.0F ;
	values->target.vy = 0.0F ;
	values->target.vz = 0.0F ;
	values->target.vw = 1.0F ;
	values->stopDistance = 500.0F ;
	values->distanceLimit0 = -1.0F ;
	values->distanceLimit1 = -1.0F ;
	john->frameLimit = 600 ;
	john->tail.materialFade = 0.0F ;
}

static void john_initialize_enemy( MGS00_JOHN *john, int index ) ;

int MGS00_JohnInit( MGS00_JOHN *john, u_long64 group, int value0,
	int index, int value1, MGS00_ENEMY_PLACEMENT const *param,
	FVECTOR const *position )
{
	MGS00_ATTACK_VOLUME	*attack ;
	COL_OBJ				*cameraCollision ;
	FVECTOR				zero ;
	FVECTOR				*worldPosition ;
	MGS00_CHARACTER_CONFIG const	*config ;
	u_long64			serial ;
	u_long64			damageTag ;
	u_long64			effectTag ;
	u_long				handle ;

	zero.vx = 0.0F ;
	zero.vy = 0.0F ;
	zero.vz = 0.0F ;
	zero.vw = 1.0F ;
	john->linkTarget.modelResourceId = STR_Strcode(
		( u_char const * )"police_test00" ) ;
	MGS00_DamageStateInit( 1.0F, 1.0F, &john->damage.base.state,
		value0, 5, 2, 0, 600, 600, 0 ) ;
	john->damage.base.collision = &john->character.collisionDamage ;
	john->damage.flags |= value1 ;

	MGS00_CharacterInitCommon( &john->character, &john->damage.base.state,
		0, john->linkTarget.modelResourceId,
		STR_Strcode( ( u_char const * )"gbs" ), position, &zero,
		john_character_config(), john_action_table(), 1, 0 ) ;
	MGS00_CharacterInitRig( &john->character, JohnRigJoints, 0 ) ;
	FX_ObjTagInit( &john->character.fxTag, john->character.actor.handle,
		&john->character.worldMatrix,
		&john->character.worldMatrix.row[ 3 ],
		&john->damage.base.state, index, 2 ) ;
	john->character.fxTag.handler = john_receive_event ;
	john_initialize_enemy( john, index ) ;

	worldPosition = &john->character.worldMatrix.row[ 3 ] ;
	john->messagePosition = *worldPosition ;
	john->initParam = *param ;
	MGS00_JohnLoadResources( john ) ;
	john->jointMap[ 0 ] = 0 ;
	john->jointMap[ 1 ] = 8 ;
	john->jointMap[ 2 ] = 11 ;
	john->jointMap[ 3 ] = 12 ;
	john->jointMap[ 4 ] = 10 ;
	john->jointMap[ 5 ] = 9 ;
	john->jointMap[ 6 ] = 14 ;
	john->jointMap[ 7 ] = 107 ;

	MGS00_CharacterConfigureMotion( &john->character, 0, 1, 1, 0, 0, -1 ) ;
	MGS00_StateMachineInit( &john->stateMachine, &john->character, john_state_table(),
		( int )( sizeof( MGS00_JohnStates ) / sizeof( MGS00_JohnStates[ 0 ] ) ) ) ;
	john->stateMachine.initialState = MGS00_JOHN_STATE_IDLE ;
	john->stateMachine.previousState = MGS00_JOHN_STATE_IDLE ;
	MGS00_CharacterSetAction( &john->character, MGS00_JOHN_ACTION_REAPPEAR, 1 ) ;

	serial = COL_NextSerial() ;
	config = john->character.config ;
	MGS00_CharacterInitCollision( config->damageRadius,
		config->bodyRadius, config->collisionDuration, &john->character,
		&john->character.worldMatrix, serial, 1, value0, 4,
		( u_char )john->damage.base.state.classId, 25, 2, config->hitCount + index,
		MGS00_JohnResolveCollision, MGS00_JohnApplyCollisionPush,
		MGS00_JohnDamageCollision, 0x80, ( u_int )-1, 0 ) ;
	john->character.collisionDamage.frame_flags = value1 ;
	john->character.collisionBody.frame_flags = value1 ;
	john->character.collisionSensor.frame_flags = value1 ;

	john->attackVolume = NULL ;
	handle = MGS00_AttackVolumeCreate( 10.0F, 300.0F, NULL, NULL, 1,
		serial, john->character.actor.handle, 1, ( u_char )john->damage.base.state.classId, 2,
		1, MGS00_JohnAttackHit, MGS00_JohnAttackSourceHit,
		( u_int )value0 ) ;
	if( handle == 0 ){
		john_release_blade_effects( john ) ;
		return -1 ;
	}
	if( handle != 0 ){
		ACT_AddChildActor( john->character.actor.handle, handle ) ;
		john->attackVolume = ( MGS00_ATTACK_VOLUME * )ACT_ResolveHandle(
			handle ) ;
		damageTag = john->character.collisionDamage.handle ;
		attack = john->attackVolume ;
		attack->collision.damageTag = damageTag ;
		if( attack->source != NULL ){
			attack->source->damageTag = damageTag ;
		}
	}
	john->character.collisionDamage.damageState = &john->damage.base.state ;
	effectTag = john->character.fxTag.tag ;
	john->character.collisionDamage.effectTag = effectTag ;
	john->character.collisionBody.effectTag = effectTag ;
	john->character.collisionSensor.effectTag = effectTag ;
	attack = john->attackVolume ;
	attack->collision.effectTag = effectTag ;
	if( attack->source != NULL ){
		attack->source->effectTag = effectTag ;
	}

	MGS00_JohnInitRange( 4000.0F, 5500.0F, 20.0F, 6000.0F,
		&john->rangeState, john->character.collisionExtent ) ;
	john->linkTarget.commands = MGS00_JohnCommands ;
	MGS00_JohnInitLinkTarget( &john->linkTarget,
		MGS00_PlayerWork->character.fxTag.tag, worldPosition,
		&john->character.worldMatrix.row[ 2 ] ) ;

	CAM_TargetInitWithParam( &john->cameraTarget,
		&john->character.worldMatrix, serial,
		john->character.actor.handle, 1, 1, 0x8000, 0x01000000,
		( u_char )john->damage.base.state.classId, MGS00_JohnCameraHit, 0x80, value0, 0 ) ;
	cameraCollision = &john->cameraTarget.hitSource ;
	cameraCollision->frame_flags |= 8 ;
	john->cameraTarget.grabPushLength = 1500.0F ;
	john->cameraTarget.hazardMask = john->character.collisionExtent ;
	cameraCollision->damageState = &john->damage.base.state ;
	damageTag = john->character.collisionDamage.handle ;
	cameraCollision->damageTag = damageTag ;
	cameraCollision->xform.row[ 3 ] = *worldPosition ;
	cameraCollision->xform.m[ 3 ][ 3 ] = 1.0F ;
	cameraCollision->world_pos = *worldPosition ;
	cameraCollision->world_pos.vw = 1.0F ;
	COL_SetSphereRadius( 900.0F, cameraCollision ) ;
	cameraCollision->ignoredAttackAttributes = 12 ;
	COL_ExchangeHitSource( &john->character.collisionDamage,
		john->cameraTarget.handle ) ;
	MGS00_JohnEnableModels( john ) ;
	john->tail.modelEffectHandle = MGS00_JohnCreateModelEffect(
		john->character.model, &john->modelEffect ) ;
	( void )group ;
	return 1 ;
}

static void john_set_head_parts( MGS00_JOHN *john, int normal,
	AN_MODEL_PART const *openHead, AN_MODEL_PART const *head )
{
	if( normal ){
		AN_DisableJoint( john->character.model, openHead->jointId ) ;
		AN_EnableJoint( john->character.model, head->jointId ) ;
	}else{
		AN_EnableJoint( john->character.model, openHead->jointId ) ;
		AN_DisableJoint( john->character.model, head->jointId ) ;
	}
}

void MGS00_JohnSetHeadNormal( MGS00_JOHN *john,
	int normal )
{
	john_set_head_parts( john, normal, john->tail.openHeadPart,
		john->tail.headPart ) ;
}

void MGS00_JohnSetHeadBloodHidden( MGS00_JOHN *john,
	int hidden )
{
	int jointId ;

	jointId = STR_Strcode( ( u_char const * )"MESH_headBLD" ) ;
	if( hidden ){
		AN_DisableJoint( john->character.model, jointId ) ;
	}else{
		AN_EnableJoint( john->character.model, jointId ) ;
	}
}

void MGS00_JohnEnableModels( MGS00_JOHN *john )
{
	int i ;

	if( john->character.model != NULL ){
		john->character.model->createFlags |= DG_EVMOBJ_INVISIBLE ;
	}
	for( i = 0 ; i < 2 ; i++ ){
		john->tail.model[ i ]->createFlags |= DG_EVMOBJ_INVISIBLE ;
	}
	MGS00_JohnReleaseEffects( john ) ;
}

void MGS00_JohnReleaseEffects( MGS00_JOHN *john )
{
	if( john->tail.effectHandle[ 1 ] != 0 ){
		if( ACT_IsHandleValid( john->tail.effectHandle[ 1 ] ) ){
			ACT_DestroyActor( john->tail.effectHandle[ 1 ] ) ;
		}
		john->tail.effectHandle[ 1 ] = 0 ;
	}
	if( john->tail.effectHandle[ 2 ] != 0 ){
		if( ACT_IsHandleValid( john->tail.effectHandle[ 2 ] ) ){
			ACT_DestroyActor( john->tail.effectHandle[ 2 ] ) ;
		}
		john->tail.effectHandle[ 2 ] = 0 ;
	}
	if( john->tail.effectHandle[ 0 ] != 0 ){
		if( ACT_IsHandleValid( john->tail.effectHandle[ 0 ] ) ){
			ACT_DestroyActor( john->tail.effectHandle[ 0 ] ) ;
		}
		john->tail.effectHandle[ 0 ] = 0 ;
	}
	john->character.model->createFlags &= ~0x00100000 ;
}

void MGS00_JohnUpdateActor( MGS00_JOHN *john )
{
	COL_OBJ		*cameraCollision ;
	FVECTOR		*cameraPosition ;
	FVECTOR const	*characterPosition ;

	cameraCollision = &john->cameraTarget.hitSource ;
	cameraPosition = &cameraCollision->xform.row[ 3 ] ;
	characterPosition =
		&john->character.worldMatrix.row[ 3 ] ;
	*cameraPosition = *characterPosition ;
	cameraPosition->vw = 1.0F ;
	MGS00_JohnUpdateInteraction( john ) ;
	john_trace_nonfinite_stage( "interaction", john ) ;
	MGS00_JohnHandleDamageFlags( john ) ;
	john_trace_nonfinite_stage( "damage-flags", john ) ;
	MGS00_CharacterUpdateInput( &john->character ) ;
	john_trace_nonfinite_stage( "character-input", john ) ;
	MGS00_CharacterRunActionExit( &john->character ) ;
	john_trace_nonfinite_stage( "action-exit", john ) ;
	john_trace_combat_state( john ) ;
}

void MGS00_JohnHandleDamageFlags( MGS00_JOHN *john )
{
	MGS00_STATE_MACHINE	*machine ;
	u_int			flags ;
	int			action ;

	flags = john->damage.base.state.flags ;
	if( ( flags & 0x38 ) != 0 || ( flags & 0x400 ) != 0 ) return ;

	machine = &john->stateMachine ;
	if( machine->requestedState == MGS00_JOHN_STATE_DAMAGE || machine->requestedState == MGS00_JOHN_STATE_GRAB ) return ;

	action = john->character.currentAction ;
	if( action != MGS00_JOHN_ACTION_IDLE &&
		( action < MGS00_JOHN_ACTION_MOVE_04 || ( action >= MGS00_JOHN_ACTION_HIT && action != MGS00_JOHN_ACTION_MOVE_36 ) ) ){
		return ;
	}

	if( ( john->damage.base.state.eventFlags & 0x10000000 ) != 0 ){
		DBG_Printf( "====== Order MOVE_PLAYER ======\n" ) ;
		MGS00_StateMachineRequest( machine, MGS00_JOHN_STATE_01, MGS00_JOHN_ACTION_MOVE_36, 1 ) ;
	}
	if( ( john->damage.base.state.eventFlags & 0x10 ) != 0 ){
		DBG_Printf( "====== Order MOVE_POINT ======\n" ) ;
		MGS00_StateMachineRequest( machine, MGS00_JOHN_STATE_01, MGS00_JOHN_ACTION_MOVE_06, 1 ) ;
	}
}

void MGS00_JohnResetSwordAttachments( MGS00_JOHN *john )
{
	AN_MODEL *model ;

	john->tail.poseCopyHandle = 0 ;
	model = john->character.model ;
	if( model != NULL ) model->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
	MGS00_AttachModelEffect( john->tail.swordEffect[ 0 ],
		john->tail.model[ 0 ], model, model->worldMats + 14 ) ;
	MGS00_AttachModelEffect( john->tail.swordEffect[ 1 ],
		john->tail.model[ 1 ], model, model->worldMats + 9 ) ;
	john->tail.swordVisible1 = 0 ;
	john->tail.swordVisible0 = 0 ;
}

void MGS00_JohnUpdateState( MGS00_JOHN *john )
{
	john->character.moveDirection.vx = 0.0F ;
	john->character.moveDirection.vy = 0.0F ;
	john->character.moveDirection.vz = 0.0F ;
	john->character.moveDirection.vw = 1.0F ;
	john->character.moveInput.vx = 0.0F ;
	john->character.moveInput.vy = 0.0F ;
	john->character.moveInput.vz = 0.0F ;
	john->character.moveInput.vw = 1.0F ;
	john->character.cameraInput.vx = 0.0F ;
	john->character.cameraInput.vy = 0.0F ;
	john->character.cameraInput.vz = 0.0F ;
	john->character.cameraInput.vw = 1.0F ;
	john->character.moveInputLevel = 0 ;
	john->character.cameraInputLevel = 0 ;
	john->character.moveInputNeutral = 1 ;
	john->character.cameraInputNeutral = 1 ;
	if( GS_Environment( "GS_TRACE_JOHN_POS" ) != NULL ){
		float dx = 0.0F, dz = 0.0F, dist = 0.0F ;
		if( MGS00_PlayerWork != NULL ){
			dx = john->character.worldMatrix.m[ 3 ][ 0 ] -
				MGS00_PlayerWork->character.worldMatrix.m[ 3 ][ 0 ] ;
			dz = john->character.worldMatrix.m[ 3 ][ 2 ] -
				MGS00_PlayerWork->character.worldMatrix.m[ 3 ][ 2 ] ;
			dist = MGS00_MathSqrtf( dx * dx + dz * dz ) ;
		}
		fprintf( stderr, "[jpos] frame=%u id=%p state=%d hp=%d x=%.1f z=%.1f distPlayer=%.1f\n",
			ACT_FrameCount, ( void * )&john->damage,
			john->stateMachine.currentState, john->damage.base.state.current,
			john->character.worldMatrix.m[ 3 ][ 0 ],
			john->character.worldMatrix.m[ 3 ][ 2 ], dist ) ;
	}
	MGS00_StateMachineUpdate( &john->stateMachine ) ;
}

static int john_vector_is_zero( FVECTOR const *vector )
{
	return fabsf( vector->vx ) < 1.0e-6F &&
		fabsf( vector->vy ) < 1.0e-6F &&
		fabsf( vector->vz ) < 1.0e-6F ;
}

static float john_vector_dot( FVECTOR const *left,
	FVECTOR const *right )
{
	return left->vx * right->vx + left->vy * right->vy +
		left->vz * right->vz ;
}

static float john_vector_length_squared( FVECTOR const *vector )
{
	return vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
}

static void john_vector_normalize( FVECTOR *vector )
{
	float lengthSquared ;
	float inverse ;

	lengthSquared = john_vector_length_squared( vector ) ;
	if( lengthSquared > 1.0e-12F ){
		inverse = 1.0F / sqrtf( lengthSquared ) ;
		vector->vx *= inverse ;
		vector->vy *= inverse ;
		vector->vz *= inverse ;
		vector->vw *= inverse ;
	}
}

static int john_select_direction_motion( FVECTOR const *direction,
	FMATRIX const *matrix, u_char const *motion )
{
	FVECTOR const *side ;
	FVECTOR const *forward ;
	float sideDot ;
	float forwardDot ;

	if( direction->vx == 0.0F && direction->vz == 0.0F ){
		return motion[ 0 ] ;
	}

	side = &matrix->row[ 0 ] ;
	forward = &matrix->row[ 2 ] ;
	sideDot = john_vector_dot( direction, side ) ;
	forwardDot = john_vector_dot( direction, forward ) ;

	if( sideDot > 0.0F ){
		if( forwardDot > 0.0F ){
			if( forwardDot > 0.9238795F ) return motion[ 0 ] ;
			return motion[ 3 ] ;
		}
		if( forwardDot < -0.9238795F ) return motion[ 1 ] ;
		return motion[ 3 ] ;
	}
	if( forwardDot <= 0.0F ){
		if( forwardDot < -0.9238795F ) return motion[ 1 ] ;
		return motion[ 2 ] ;
	}
	if( forwardDot > 0.9238795F ) return motion[ 0 ] ;
	return motion[ 2 ] ;
}

int MGS00_JohnSelectMovementMotion( MGS00_JOHN *john,
	MGS00_JOHN_MOVEMENT_CONFIG *config, int *motionNo )

{
	MGS00_CHARACTER *character ;
	MGS00_MOTION *motion ;
	FX_OBJTAG *target ;
	FVECTOR *direction ;
	FVECTOR *facing ;
	FVECTOR displacement ;
	FVECTOR movement ;
	float scale ;
	float progress ;
	int selected ;
	int changed ;

	character = &john->character ;
	changed = 0 ;
	if( character->moveInputNeutral != 0 ){
		direction = &character->velocity ;
		if( john_vector_is_zero( direction ) ){
			memset( &character->moveDirection, 0,
				sizeof( character->moveDirection ) ) ;
		}else{
			MGS00_CharacterSetMoveVector( 1.0F, character,
				direction, NULL ) ;
		}
	}else{
		MGS00_CharacterSetMoveVector( 1.0F, character,
			&character->moveInput, NULL ) ;
		direction = &character->velocity ;
	}

	facing = &john->linkTarget.direction ;
	selected = john->jointMap[ 1 ] ;
	if( ( john->stateMachine.signals & 0x10 ) != 0 ){
		if( john_vector_length_squared( direction ) > config->distance ){
			*facing = *direction ;
			john_vector_normalize( facing ) ;
			if( ( john->stateMachine.signals & 0x20 ) != 0 ){
				selected = john->jointMap[ 6 ] ;
			}else{
				selected = john->jointMap[ 2 ] ;
			}
			if( character->motionNo[ 0 ] != selected ) changed = 1 ;
		}else if( character->moveInputNeutral != 0 ){
			memset( &character->velocity, 0,
				sizeof( character->velocity ) ) ;
			memset( &character->targetVelocity, 0,
				sizeof( character->targetVelocity ) ) ;
		}else{
			john_vector_normalize( facing ) ;
			if( ( john->stateMachine.signals & 0x20 ) != 0 ){
				selected = john->jointMap[ 6 ] ;
			}else{
				selected = john->jointMap[ 2 ] ;
			}
		}
	}else{
		*facing = character->worldMatrix.row[ 2 ] ;
		if( MGS00_JohnLinkTargetIsActive( &john->linkTarget ) != 0 ){
			target = FX_ResolveTag( john->linkTarget.tag ) ;
			if( target != NULL && target->position != NULL ){
				displacement = *target->position ;
				displacement.vx -= character->worldMatrix.m[ 3 ][ 0 ] ;
				displacement.vy -= character->worldMatrix.m[ 3 ][ 1 ] ;
				displacement.vz -= character->worldMatrix.m[ 3 ][ 2 ] ;
				displacement.vw -= character->worldMatrix.m[ 3 ][ 3 ] ;
				if( !john_vector_is_zero( &displacement ) ){
					john_vector_normalize( &displacement ) ;
					*facing = displacement ;
				}
			}
		}

		if( john_vector_length_squared( direction ) <= config->distance ){
			if( character->moveInputNeutral != 0 ){
				selected = john->jointMap[ 1 ] ;
			}else{
				displacement = character->moveInput ;
				john_vector_normalize( &displacement ) ;
				selected = john_select_direction_motion( &displacement,
					&character->worldMatrix, &john->jointMap[ 2 ] ) ;
			}
			if( character->motionNo[ 0 ] != selected ) changed = 1 ;
		}else{
			motion = character->motion ;
			if( motion != NULL ){
				progress = motion->channels->playTime /
					motion->channels->totalTime ;
			}else{
				progress = 1.0F ;
			}
			if( progress > 0.7F ){
				selected = character->motionNo[ 0 ] ;
			}else{
				displacement = *direction ;
				john_vector_normalize( &displacement ) ;
				selected = john_select_direction_motion( &displacement,
					&character->worldMatrix, &john->jointMap[ 2 ] ) ;
			}
		}
	}

	MGS00_CharacterFaceDirection(
		config->maximumBlend > 1.0F ? 1.0F : config->maximumBlend,
		character, facing ) ;
	if( selected == john->jointMap[ 1 ] ){
		config->scale = 1.0F ;
	}else{
		if( character->moveInputNeutral == 0 ){
			config->scale = ( 1.0F - character->moveInputLevel ) *
				config->height + character->moveInputLevel * config->weight ;
		}
		config->scale = ( 1.0F - config->minimumBlend ) *
			config->scale + config->minimumBlend * config->height ;
	}

	motion = character->motion ;
	scale = config->scale ;
	movement.vx = motion->step.vx * scale ;
	movement.vy = 0.0F ;
	movement.vz = motion->step.vz * scale ;
	movement.vw = 1.0F ;
	if( motion != NULL ) MGS00_MotionSetSpeed( scale * 5.0F, motion ) ;

	if( character->moveInputNeutral != 0 ){
		MGS00_CharacterBlendMotionInput( character, NULL, NULL,
			0.0F, 1.0F ) ;
	}else{
		MGS00_CharacterBlendMotionInput( character,
			&character->moveDirection, NULL,
			sqrtf( john_vector_length_squared( &movement ) ), 1.0F ) ;
	}
	*motionNo = selected ;
	character->applyMotionRoot = 0 ;
	return changed ;
}

void MGS00_JohnMethodUpdate( void *object )
{
	MGS00_JOHN *john ;
	FVECTOR *position ;
	FVECTOR *forward ;
	FVECTOR difference ;
	FVECTOR playerForward ;
	float lengthSquared ;
	float inverse ;

	john = object ;
	john_trace_nonfinite_stage( "method-entry", john ) ;
	john_trace_motion_state( john ) ;
	john_trace_range_state( john ) ;

	position = &john->character.worldMatrix.row[ 3 ] ;
	forward = &john->character.worldMatrix.row[ 2 ] ;
	MGS00_JohnUpdateLinkTarget( &john->linkTarget, position, forward ) ;

	if( GS_Environment( "GS_TRACE_JOHN_LINK_REACTION" ) != NULL ){
		fprintf( stderr, "[john-link-state] frame=%u john=%p action=%d "
			"state=%d distance=%.7g facing=%.7g target-facing=%.7g "
			"frame-limit=%d request=%08x tag-player=%d "
			"world=(%.7g,%.7g,%.7g) player=(%.7g,%.7g,%.7g)\n",
			ACT_FrameCount, ( void * )john, john->character.currentAction,
			john->stateMachine.currentState, john->linkTarget.distance,
			john->linkTarget.directionDot, john->linkTarget.targetDirectionDot,
			john->frameLimit, john->stateMachine.signals,
			john->linkTarget.tag == MGS00_PlayerWork->character.fxTag.tag,
			position->vx, position->vy, position->vz,
			MGS00_PlayerWork->character.worldMatrix.m[ 3 ][ 0 ],
			MGS00_PlayerWork->character.worldMatrix.m[ 3 ][ 1 ],
			MGS00_PlayerWork->character.worldMatrix.m[ 3 ][ 2 ] ) ;
	}

	if( john->linkTarget.tag == MGS00_PlayerWork->character.fxTag.tag ){
		john->playerDistance =
			john->linkTarget.distance ;
		john->playerDirectionDot = john->linkTarget.directionDot ;
		john->playerFacingDot = john->linkTarget.targetDirectionDot ;
	}else{
		difference.vx = MGS00_PlayerPosition->vx - position->vx ;
		difference.vy = MGS00_PlayerPosition->vy - position->vy ;
		difference.vz = MGS00_PlayerPosition->vz - position->vz ;
		difference.vw = MGS00_PlayerPosition->vw - position->vw ;
		john->playerDistance = sqrtf(
			difference.vx * difference.vx +
			difference.vy * difference.vy +
			difference.vz * difference.vz ) ;

		difference.vx = position->vx - MGS00_PlayerPosition->vx ;
		difference.vy = 0.0F ;
		difference.vz = position->vz - MGS00_PlayerPosition->vz ;
		difference.vw = position->vw - MGS00_PlayerPosition->vw ;
		if( john_vector_is_zero( &difference ) ){
			john->playerDirectionDot = -1.0F ;
		}else{
			lengthSquared = difference.vx * difference.vx +
				difference.vy * difference.vy +
				difference.vz * difference.vz ;
			if( lengthSquared > 1.0e-12F ){
				inverse = 1.0F / sqrtf( lengthSquared ) ;
				difference.vx *= inverse ;
				difference.vy *= inverse ;
				difference.vz *= inverse ;
				difference.vw *= inverse ;
			}
			john->playerDirectionDot = john_vector_dot( forward,
				&difference ) ;
		}

		playerForward = MGS00_PlayerMatrix->row[ 2 ] ;
		if( john_vector_is_zero( &playerForward ) ){
			john->playerFacingDot = -1.0F ;
		}else{
			john->playerFacingDot = john_vector_dot( forward,
				&playerForward ) ;
		}
	}
	MGS00_JohnUpdateActor( john ) ;
	john_trace_nonfinite_stage( "method-exit", john ) ;
}

void MGS00_JohnDispatchInput( MGS00_JOHN *john )
{
	MGS00_JOHN_METHOD_TABLE const *methods ;

	methods = ( MGS00_JOHN_METHOD_TABLE const * )john->character.actor.vtable ;
	methods->dispatchInput( john ) ;
}

void MGS00_JohnFinishInput( MGS00_JOHN *john )
{
	MGS00_JOHN_METHOD_TABLE const *methods ;

	methods = ( MGS00_JOHN_METHOD_TABLE const * )john->character.actor.vtable ;
	methods->finishInput( john ) ;
	john->linkedTag = 0 ;
	john->linkedState = 0 ;
	john->rangeState.runtime.selectedCollisionHandle = 0 ;
	john->character.damage->eventFlags = 0 ;
}

void MGS00_JohnNoOp( void *object )
{
	( void )object ;
}

void MGS00_JohnAttackHit( void *owner, COL_OBJ *self,
	COL_OBJ *other )
{
	MGS00_JOHN *john ;

	john = owner ;
	if( GS_Environment( "GS_TRACE_JOHN_COLLISION" ) != NULL ){
		fprintf( stderr, "[john-collision] frame=%u callback=attack-hit "
			"john=%p self=%p other=%p self-kind=%u other-kind=%u "
			"self-flags=%08x other-flags=%08x linked=%016llx\n",
			ACT_FrameCount, ( void * )john, ( void * )self, ( void * )other,
			self->kind, other->kind, self->flags, other->flags,
			john->linkedState ) ;
	}
	if( john->linkedState != 0 ) return ;
	if( ( other->flags & 0x00080000U ) == 0 ) return ;
	if( ( self->flags & 0x00080000U ) == 0 ) return ;
	john->linkedState = other->handle ;
}

void MGS00_JohnAttackSourceHit( void *owner, COL_OBJ *self,
	COL_OBJ *other )
{
	MGS00_JOHN *john ;

	john = owner ;
	if( GS_Environment( "GS_TRACE_JOHN_COLLISION" ) != NULL ){
		fprintf( stderr, "[john-collision] frame=%u callback=attack-source "
			"john=%p self=%p other=%p self-kind=%u other-kind=%u "
			"self-flags=%08x other-flags=%08x linked=%016llx\n",
			ACT_FrameCount, ( void * )john, ( void * )self, ( void * )other,
			self->kind, other->kind, self->flags, other->flags,
			john->linkedState ) ;
	}
	if( john->linkedState != 0 ) return ;
	if( ( self->flags & 0x00080000U ) == 0 ) return ;
	if( ( other->flags & 0x00080000U ) == 0 ) return ;
	john->linkedState = self->handle ;
}

static int john_select_damage_contact( MGS00_JOHN_DAMAGE *status,
	MGS00_CONTACT_RUNTIME *runtime, COL_OBJ *self, COL_OBJ *other )

{
	COL_OBJ *selected ;
	int differs ;
	int replace ;

	if( ( status->base.state.flags & MGS00_DAMAGE_HIT_SUPPRESSED ) != 0 ) return 0 ;
	if( ( other->ignoredAttackAttributes & self->attackAttributes ) != 0 ) return 0 ;

	differs = runtime->cachedVariantId != self->variant_id ||
		runtime->cachedAttackAttributes != self->attackAttributes ||
		runtime->cachedAttackSubAttributes != ( u_int )self->attackSubAttributes ;
	if( runtime->cooldown != 0 ){
		if( ( self->attackSubAttributes & 1 ) == 0 || !differs ) return 0 ;
	}else if( !differs ){
		return 0 ;
	}

	if( runtime->selectedCollisionHandle == 0 ){
		runtime->selectedCollisionHandle = self->handle ;
		return 1 ;
	}

	selected = COL_ResolveHandle( runtime->selectedCollisionHandle ) ;
	if( selected == NULL ) return 1 ;
	replace = selected->priority < self->priority ;
	if( ( self->attackSubAttributes & 1 ) != 0 &&
		( selected->attackSubAttributes & 1 ) == 0 ){
		replace = 1 ;
	}
	if( replace ) runtime->selectedCollisionHandle = self->handle ;
	return 1 ;
}

void MGS00_JohnDamageCollision( COL_OBJ *self,
	COL_OBJ *other )
{
	MGS00_JOHN *john ;

	COL_NativeTraceCallback( "john-damage", self, other ) ;
	john = ( MGS00_JOHN * )ACT_ResolveHandle(
		( u_long )other->self_handle ) ;

	if( GS_Environment( "GS_TRACE_JOHN_COLLISION" ) != NULL ){
		fprintf( stderr, "[john-collision] frame=%u callback=damage "
			"john=%p self=%p other=%p self-kind=%u other-kind=%u "
			"self-flags=%08x other-flags=%08x self-variant=%u "
			"self-group=%u self-handle=%016llx other-handle=%016llx\n",
			ACT_FrameCount, ( void * )john, ( void * )self, ( void * )other,
			self->kind, other->kind, self->flags, other->flags,
			self->variant_id, self->group_id,
			( unsigned long long )self->self_handle,
			( unsigned long long )other->self_handle ) ;
	}
	if( john == NULL ){
		COL_NativeTraceCallbackResult( "john-damage-reject-john", self, other ) ;
		return ;
	}
	if( ( john->damage.base.state.flags & 0x400 ) != 0 ){
		COL_NativeTraceCallbackResult( "john-damage-reject-status", self, other ) ;
		return ;
	}
	if( self->kind != 0 ){
		COL_NativeTraceCallbackResult( "john-damage-reject-kind", self, other ) ;
		return ;
	}
	if( john_select_damage_contact( &john->damage,
		&john->rangeState.runtime, self, other ) == 0 ){
		COL_NativeTraceCallbackResult( "john-damage-reject-contact", self, other ) ;
		return ;
	}
	john->character.flags |= MGS00_CHAR_DAMAGE_LATCHED ;
	COL_NativeTraceCallbackResult( "john-damage-latched", self, other ) ;
}

static u_long64 john_select_camera_contact( MGS00_JOHN_DAMAGE *status,
	MGS00_CONTACT_RUNTIME *runtime, COL_OBJ *self, COL_OBJ *other )

{
	int differs ;

	if( ( status->base.state.flags & MGS00_DAMAGE_HIT_SUPPRESSED ) != 0 ) return 0 ;
	if( ( other->ignoredAttackAttributes & self->attackAttributes ) != 0 ) return 0 ;
	differs = runtime->cachedVariantId != self->variant_id ||
		runtime->cachedAttackAttributes != self->attackAttributes ||
		runtime->cachedAttackSubAttributes != ( u_int )self->attackSubAttributes ;
	if( runtime->cooldown != 0 ){
		if( ( self->attackSubAttributes & 1 ) == 0 || !differs ) return 0 ;
	}else if( !differs ){
		return 0 ;
	}
	return self->handle ;
}

static void john_reset_contact_runtime( MGS00_CONTACT_RUNTIME *runtime )
{
	runtime->cooldown = 0 ;
	runtime->damage = 0 ;
	runtime->cachedVariantId = 0 ;
	runtime->cachedCollisionHandle = 0 ;
	runtime->cachedAttackAttributes = 0 ;
	runtime->cachedAttackSubAttributes = 0 ;
	runtime->effectTag = 0 ;
	runtime->committedCollisionHandle = 0 ;
	runtime->sourceCollisionHandle = 0 ;
	runtime->selectedCollisionHandle = 0 ;
	runtime->variantId = 0 ;
	runtime->attackAttributes = 0 ;
	runtime->attackSubAttributes = 0 ;
	runtime->groupId = 0 ;
	runtime->sourceGroupId = 0 ;
	MGS00_EnemyResetRangeContact( &runtime->contactState ) ;
}

static void john_exchange_collision_target( COL_OBJ *collision,
	u_long64 target )
{
	collision->saved_target_handle = collision->target_handle ;
	collision->target_handle = target ;
}

void MGS00_JohnCameraHit( COL_OBJ *self,
	COL_OBJ *other )
{
	MGS00_JOHN *john ;
	MGS00_CONTACT_RUNTIME *runtime ;
	CAM_ATTACH_TARGET *target ;
	COL_OBJ *targetCollision ;
	u_long64 selected ;
	u_int modelEffectState ;

	john = ( MGS00_JOHN * )ACT_ResolveHandle(
		( u_long )other->self_handle ) ;
	if( john == NULL ) return ;
	target = COL_ReleaseHitSource( other ) ;
	if( target == NULL ) return ;
	if( ( john->damage.base.state.flags & 0x439 ) != 0 ) return ;
	modelEffectState = john->modelEffect.attachmentFlags ;
	if( modelEffectState != 0 ) return ;
	if( ( target->flags & 0x00010000U ) != 0 ) return ;

	runtime = &john->rangeState.runtime ;
	selected = john_select_camera_contact( &john->damage, runtime,
		self, other ) ;
	if( selected == 0 ) return ;
	if( CAM_TargetBindSource( target, self ) == 0 ) return ;

	if( ( john->character.flags & MGS00_CHAR_DAMAGE_LATCHED ) != 0 ){
		john->damage.base.state.flags &= ~0x00000200U ;
		john_reset_contact_runtime( runtime ) ;
	}
	runtime->selectedCollisionHandle = selected ;
	john->damage.base.state.flags |= 0x00000400U ;

	john_exchange_collision_target( &john->character.collisionDamage,
		self->target_handle ) ;
	john_exchange_collision_target( &john->character.collisionBody,
		self->target_handle ) ;
	john_exchange_collision_target( &john->character.collisionSensor,
		self->target_handle ) ;
	targetCollision = &target->hitSource ;
	john_exchange_collision_target( targetCollision,
		self->target_handle ) ;

	if( ( other->flags & 0x00200000U ) != 0 && self->callback != NULL ){
		self->callback( self, other ) ;
	}
}

void MGS00_EnemyResetCollisionTransforms( MGS00_JOHN *john,
	FMATRIX *matrix )
{
	john->character.collisionDamage.frame_flags = 0 ;
	john->character.collisionBody.frame_flags = 0 ;
	john->character.collisionSensor.frame_flags = 0 ;
	john->character.collisionDamage.ignoredAttackAttributes = 0 ;
	if( matrix != NULL ){
		COL_SetTransform( &john->character.collisionDamage,
			matrix ) ;
		COL_SetTransform( &john->character.collisionBody,
			matrix ) ;
		COL_SetTransform( &john->character.collisionSensor,
			matrix ) ;
	}
}

void MGS00_JohnResetCollisionTransforms( MGS00_JOHN *john,
	FMATRIX *matrix )
{
	COL_OBJ *cameraCollision ;

	MGS00_EnemyResetCollisionTransforms( john, matrix ) ;
	john->character.collisionDamage.flags &= ~0x00080000U ;
	cameraCollision = &john->cameraTarget.hitSource ;
	cameraCollision->frame_flags = 0 ;
	if( matrix != NULL ){
		COL_SetTransform( cameraCollision, matrix ) ;
	}
}

int MGS00_JohnResetPlacement( void *object )
{
	MGS00_JOHN *john ;
	MGS00_JOHN_DAMAGE *status ;

	john = object ;
	MGS00_JohnResetFields( john ) ;
	MGS00_EnemyResetJohn( john, MGS00_JohnCommands ) ;
	MGS00_JohnResetCollisionTransforms( john,
		&john->character.worldMatrix ) ;
	john->character.flags = 0 ;

	status = &john->damage ;
	status->base.state.flags &= ~0x71fc07f9U ;
	status->state = 0 ;
	status->lethalHitSource = 0 ;
	status->base.state.hitSuppressionTime = 0 ;
	status->base.state.eventFlags = 0 ;
	status->state = status->flags ;
	status->base.state.hitSuppressionTime = 10 ;
	status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;

	MGS00_JohnEnableModels( john ) ;
	MGS00_JohnSetHeadNormal( john, ( status->state & 4 ) != 0 ) ;
	return 1 ;
}

void MGS00_JohnLoadResources( MGS00_JOHN *john )
{
	FVECTOR		position ;
	FVECTOR		rotation ;
	AN_MODEL	*model ;
	AN_MODEL_PART	*inside ;
	AN_MODEL_RESOURCE *fileData ;
	u_int		resourceId ;
	u_int		jointId ;
	u_long		handle ;
	int		i ;

	MGS00_CharacterConfigureMotion( &john->character, 0, 1, 1, 0, 0, -1 ) ;
	john->tail.headPart = AN_FindModelPart( john->character.model,
		STR_Strcode( ( u_char const * )"MESH_head" ) ) ;
	john->tail.openHeadPart = AN_FindModelPart( john->character.model,
		STR_Strcode( ( u_char const * )"MESH_openhead" ) ) ;

	for( i = 0 ; i < ( int )( sizeof( JohnEnabledJoints ) /
		sizeof( JohnEnabledJoints[ 0 ] ) ) ; i++ ){
		jointId = STR_Strcode( ( u_char const * )JohnEnabledJoints[ i ] ) ;
		AN_EnableJoint( john->character.model, jointId ) ;
	}
	MGS00_JohnSetHeadNormal( john, 1 ) ;
	MGS00_JohnSetHeadBloodHidden( john, 0 ) ;

	jointId = STR_Strcode( ( u_char const * )"MESH_inside" ) ;
	inside = AN_FindModelPart( john->character.model, jointId ) ;
	john->tail.bladeEffect[ 0 ] = 0 ;
	if( inside != NULL ) AN_EnableJoint( john->character.model, jointId ) ;
	john->tail.bladeEffect[ 0 ] = 0 ;
	john->tail.bladeEffect[ 1 ] = 0 ;
	john->tail.bladeValue[ 0 ] = 0.0F ;
	john->tail.bladeValue[ 1 ] = 0.0F ;

	/* Joint 9 is called right here but is the end of the chain
	   character_common.c calls leftArm; the handedness is unverified. */
	john->tail.bladeEffect[ 0 ] = MGS00_PlayerBladeEffectCreate(
		&john->character.model->worldMats[ 9 ],
		&JohnRightBladePoints[ 0 ], &JohnRightBladePoints[ 3 ],
		MGS00_JOHN_BLADE_POINT_COUNT, MGS00_JOHN_BLADE_COLOR,
		&john->tail.bladeValue[ 0 ] ) ;
	john->tail.bladeEffect[ 1 ] = MGS00_PlayerBladeEffectCreate(
		&john->character.model->worldMats[ 14 ],
		&JohnLeftBladePoints[ 0 ], &JohnLeftBladePoints[ 3 ],
		MGS00_JOHN_BLADE_POINT_COUNT, MGS00_JOHN_BLADE_COLOR,
		&john->tail.bladeValue[ 1 ] ) ;

	resourceId = STR_Strcode( ( u_char const * )"enemy_swd" ) ;
	resourceId = FS_RESID_KEY( FS_RESID_MODEL_A, resourceId ) ;
	fileData = AN_GetModelResource( resourceId );
	for( i = 0 ; i < 2 ; i++ ){
		model = AN_CreateModel( fileData, 0 ) ;
		john->tail.model[ i ] = model ;
		AN_SetFrame( model, 0 ) ;
		model->local.m[ 3 ][ 0 ] = 0.0F ;
		model->local.m[ 3 ][ 1 ] = 0.0F ;
		model->local.m[ 3 ][ 2 ] = 0.0F ;
		model->local.m[ 3 ][ 3 ] = 1.0F ;
		AN_UpdateJointMatrices( model ) ;
		DG_SetLightMatrix( model, john->character.lightMatrices ) ;
		model->createFlags |= DG_EVMOBJ_INVISIBLE ;
		john->character.model->efgRange =
			STG_EfgGetRange( john->linkTarget.modelResourceId ) ;
	}

	position.vx = -60.0F ;
	position.vy = 0.0F ;
	position.vz = 0.0F ;
	position.vw = 1.0F ;
	rotation.vx = 0.0F ;
	rotation.vy = 0.0F ;
	rotation.vz = 3.1415927F ;
	rotation.vw = 0.0F ;
	handle = MGS00_JohnCreateSwordAttachment( john->tail.model[ 0 ],
		john->character.model, &john->character.model->worldMats[ 14 ],
		&position, &rotation, &john->tail.swordVisible0, 6, 0x81 ) ;
	john->tail.swordEffect[ 0 ] = handle ;
	ACT_AddChildActor( john->character.actor.handle, handle ) ;

	position.vx = 60.0F ;
	rotation.vz = 0.0F ;
	handle = MGS00_JohnCreateSwordAttachment( john->tail.model[ 1 ],
		john->character.model, &john->character.model->worldMats[ 9 ],
		&position, &rotation, &john->tail.swordVisible1, 6, 0x81 ) ;
	john->tail.swordEffect[ 1 ] = handle ;
	ACT_AddChildActor( john->character.actor.handle, handle ) ;
}

static int john_set_orders( MGS00_JOHN *john, MGS00_ENEMY_ORDERS const *orders )
{
	u_int masks[ MGS00_ENEMY_ORDER_GROUPS ] = { 0 } ;
	u_int index = 0 ;
	u_int group = 0 ;

	if( orders == NULL || orders->wordCount > MGS00_ENEMY_ORDER_WORDS ||
		orders->groupCount > MGS00_ENEMY_ORDER_WORDS ) return -1 ;
	while( index < orders->wordCount && group < MGS00_ENEMY_ORDER_GROUPS ){
		int count = orders->words[ index++ ] ;
		if( count == 0 ) break ;
		if( count < 0 || ( u_int )count > orders->wordCount - index ) return -1 ;
		for( int i = 0 ; i < count ; i++ ){
			masks[ group ] |= ( u_int )orders->words[ index++ ] ;
		}
		group++ ;
	}
	memcpy( john->modelEffect.messageMask, masks, sizeof( masks ) ) ;
	john->modelEffect.attachmentLimit = orders->groupCount ;
	return 1 ;
}

int MGS00_JohnReceiveMessage( int message, MGS00_JOHN *john,
	FX_OBJTAG const *sourceTag, void const *data, void const *extra,
	void const *context )
{
	COL_HIT_PAYLOAD const		*hit ;
	MGS00_ENEMY_ACTIVATION const *activation ;

	( void )context ;
	( void )extra ;
	switch( message ){
	case 7:
		if( john->damage.base.state.eventFlags & 2 ) return 1 ;
		DBG_Printf( "JOHN(%d): received 'become normal cross' message (%d)\n",
			john->debugId, ACT_TimerFrameCount ) ;
		john->damage.base.state.eventFlags |= 2 ;
		hit = data ;
		john->sourceTag = sourceTag->tag ;
		john->linkedTag = hit->collision->handle ;
		john->tail.messageVector1 = hit->point ;
		john->tail.messageVector0 = hit->source ;
		return 1 ;

	case 8:
		if( john->damage.base.state.eventFlags & 8 ) return 1 ;
		DBG_Printf( "JOHN(%d): received 'become cross-back' message (%d)\n",
			john->debugId, ACT_TimerFrameCount ) ;
		john->damage.base.state.eventFlags |= 8 ;
		hit = data ;
		john->sourceTag = sourceTag->tag ;
		john->linkedTag = hit->collision->handle ;
		john->tail.messageVector1 = hit->point ;
		john->tail.messageVector0 = hit->source ;
		return 1 ;

	case 9:
		john->damage.base.state.eventFlags |= 0x10 ;
		john->tail.control = *( MGS00_ENEMY_MOVEMENT const * )data ;
		DBG_Printf( "JOHN(%d): received 'move to target point' message (%d)\n",
			john->debugId, ACT_TimerFrameCount ) ;
		return 1 ;

	case 15:
		return john_set_orders( john, data ) ;

	case 16:
		john->damage.base.state.eventFlags |= 0x04000000 ;
		return 1 ;

	case 19:
		john->damage.base.state.eventFlags |= 0x10000000 ;
		john->tail.control = *( MGS00_ENEMY_MOVEMENT const * )data ;
		DBG_Printf( "JOHN(%d): received 'move to player' message (%d)\n",
			john->debugId, ACT_TimerFrameCount ) ;
		return 1 ;

	case 20:
		DBG_Printf( "received 'become active' message\n" ) ;
		if( john->stateMachine.currentState == MGS00_JOHN_STATE_IDLE &&
			john->character.currentAction == MGS00_JOHN_ACTION_REAPPEAR &&
			( john->damage.base.state.flags & 4 ) != 0 ){
			john->damage.base.state.eventFlags |= 1 ;
			activation = data ;
			john->messagePosition.vx = activation->position.vx * 10.0F ;
			john->messagePosition.vy = activation->position.vy * 10.0F ;
			john->messagePosition.vz = activation->position.vz * 10.0F ;
			john->messagePosition.vw = 1.0F ;
			john->initParam = activation->placement ;
			DBG_Printf( "'become active' message succeeded\n" ) ;
			return 1 ;
		}
		DBG_Printf( "'become active' message failed\n" ) ;
		return 99 ;
	}
	return 1 ;
}

void MGS00_JohnResolveCollision( COL_OBJ *collision,
	COL_OBJ *other )
{
	COL_NativeTraceCallback( "john-resolve", collision, other ) ;
	( void )other ;
}

void MGS00_JohnApplyCollisionPush( COL_OBJ *source,
	COL_OBJ *target )
{
	MGS00_CHARACTER	*character ;
	FVECTOR		push ;
	FVECTOR		*translation ;

	COL_NativeTraceCallback( "john-sensor", source, target ) ;
	character = ( MGS00_CHARACTER * )ACT_ResolveHandle(
		( u_long )target->self_handle ) ;
	if( character == NULL ){
		COL_NativeTraceCallbackResult( "john-sensor-reject-john", source, target ) ;
		return ;
	}
	if( source->kind != 1 ){
		COL_NativeTraceCallbackResult( "john-sensor-reject-kind", source, target ) ;
		return ;
	}

	COL_ResolveShapePair( -0.5F, target, &push, source, 1 ) ;
	translation = &character->worldMatrix.row[ 3 ] ;
	translation->vx += push.vx ;
	translation->vy += push.vy ;
	translation->vz += push.vz ;
	translation->vw += push.vw ;
	COL_NativeTraceCallbackResult( "john-sensor-push", source, target ) ;
}

static void john_initialize_enemy( MGS00_JOHN *john, int index )
{
	int	i ;

	for( i = 7 ; i >= 0 ; i-- ){
		john->jointMap[ i ] = 0 ;
	}
	john->debugId = index ;
	john->initialPlacementPending = 1 ;
	john->messagePosition.vx = 0.0F ;
	john->messagePosition.vy = 0.0F ;
	john->messagePosition.vz = 0.0F ;
	john->messagePosition.vw = 1.0F ;
	memset( &john->initParam, 0, sizeof( john->initParam ) ) ;

	john->modelEffect.attachmentFlags = 0 ;
	john->modelEffect.attachmentCount = 0 ;
	john->modelEffect.attachmentLimit = 0 ;
	memset( john->modelEffect.messageMask, 0,
		sizeof( john->modelEffect.messageMask ) ) ;
	MGS00_EnemyResetJohn( john, NULL ) ;
}

void MGS00_EnemyResetJohn( MGS00_JOHN *john,
	MGS00_JOHN_COMMAND_ENTRY const *commands )
{
	MGS00_CONTACT_RUNTIME	*runtime ;
	int				i ;

	runtime = &john->rangeState.runtime ;
	john->playerDistance = 10000000.0F ;
	john->playerDirectionDot = 0.0F ;
	john->playerFacingDot = 0.0F ;
	john->actionCooldown = 0 ;
	MGS00_EnemyClearCounterSet0( john ) ;
	MGS00_EnemyClearCounterSet1( john ) ;
	MGS00_EnemyClearVectors( john ) ;
	MGS00_EnemyClearMatrix( john ) ;

	runtime->cooldown = 0 ;
	runtime->damage = 0 ;
	runtime->cachedVariantId = 0 ;
	runtime->cachedCollisionHandle = 0 ;
	runtime->cachedAttackAttributes = 0 ;
	runtime->cachedAttackSubAttributes = 0 ;
	runtime->variantId = 0 ;
	runtime->attackAttributes = 0 ;
	runtime->attackSubAttributes = 0 ;
	runtime->groupId = 0 ;
	runtime->sourceGroupId = 0 ;
	runtime->historyCursor = 0 ;
	MGS00_EnemyResetRangeContact( &runtime->contactState ) ;
	runtime->effectTag = 0 ;
	runtime->sourceCollisionHandle = 0 ;
	runtime->committedCollisionHandle = 0 ;
	for( i = 3 ; i >= 0 ; i-- ){
		runtime->historyVariantIds[ i ] = 0 ;
		runtime->historyCollisionHandles[ i ] = 0 ;
		runtime->historyAttackAttributes[ i ] = 0 ;
		runtime->historyAttackSubAttributes[ i ] = 0 ;
	}
	runtime->contactReactionCount = 0 ;
	runtime->selectedCollisionHandle = 0 ;
	runtime->burstReactionCount = 0 ;
	runtime->grabBurstCount = 0 ;

	john->movementConfig.maximumBlend = 0.2F ;
	john->movementConfig.distance = 60.0F ;
	john->movementConfig.weight = 1.0F ;
	john->movementConfig.minimumBlend = 0.1F ;
	john->movementConfig.scale = 1.0F ;
	john->movementConfig.height = 0.0F ;
	john->resetValue = 0.0F ;
	john->frameLimit = 0 ;
	john->resetCounter = 0 ;
	MGS00_EnemyResetEffects( john ) ;

	john->linkTarget.direction.vx = 0.0F ;
	john->linkTarget.direction.vy = 0.0F ;
	john->linkTarget.direction.vz = 0.0F ;
	john->linkTarget.direction.vw = 1.0F ;
	john->linkTarget.commands = commands ;
	john->resetFlags = 0 ;
	john->linkedTag = 0 ;
	john->linkedState = 0 ;
	john->sourceTag = 0 ;
	john->sourceState = 0 ;
}

void MGS00_EnemyResetRangeContact(
	MGS00_CONTACT_FRAME *state )
{
	FVECTOR direction = { 0.0F, 0.0F, 1.0F, 1.0F } ;
	int	row ;
	int	column ;

	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			state->matrix.m[ row ][ column ] = 0.0F ;
		}
		state->matrix.m[ row ][ row ] = 1.0F ;
	}
	state->hitDirection = direction ;
	state->normalizedHitDirection = direction ;
	state->targetDirection = direction ;
	state->flags = 0 ;
}

void MGS00_JohnTickRangeRuntime(
	MGS00_CONTACT_RUNTIME *runtime )
{
	if( runtime->cooldown != 0 ){
		runtime->cooldown -= 5 ;
		if( ( int )runtime->cooldown <= 0 ){
			runtime->cachedAttackSubAttributes = 0 ;
			runtime->cooldown = 0 ;
			runtime->cachedVariantId = 0 ;
			runtime->cachedCollisionHandle = 0 ;
			runtime->cachedAttackAttributes = 0 ;
		}
	}
}

int MGS00_JohnValidateRangeTarget(
	MGS00_CONTACT_RUNTIME *runtime )
{
	static char const invalidTargetText[] =
		"target does not exist (%d)\n" ;

	if( runtime->selectedCollisionHandle == 0 ) return 0 ;
	if( COL_IsHandleValid( runtime->selectedCollisionHandle ) != 0 ) return 1 ;
	runtime->selectedCollisionHandle = 0 ;
	DBG_Printf( invalidTargetText, ACT_TimerFrameCount ) ;
	return 0 ;
}

int MGS00_JohnTryGrabbedTarget( MGS00_JOHN *john,
	COL_OBJ *target )
{
	static char const grabbedDrillText[] =
		"transitioning to drill grab\n" ;
	static char const grabbedEnemyText[] =
		"transitioning to normal grab\n" ;

	if( target == NULL ) return 0 ;
	MGS00_EnemyResetRangeContact(
		&john->rangeState.runtime.contactState ) ;
	MGS00_JohnBuildRangeContactResolved( &john->character.worldMatrix,
		target, &john->rangeState.runtime.contactState ) ;
	if( MGS00_JohnUpdateRangeRuntime( &john->rangeState.runtime ) != 0 ){
		if( target->attackAttributes == 0x10000U ){
			DBG_Printf( grabbedDrillText ) ;
			MGS00_StateMachineRequest( &john->stateMachine,
				MGS00_JOHN_STATE_GRAB, MGS00_JOHN_ACTION_CROSS_GRAB_DRILL, 1 ) ;
		}else{
			DBG_Printf( grabbedEnemyText ) ;
			MGS00_StateMachineRequest( &john->stateMachine,
				MGS00_JOHN_STATE_GRAB, MGS00_JOHN_ACTION_CROSS_GRAB, 1 ) ;
		}
	}
	return 1 ;
}

void MGS00_EnemyResetEffects( MGS00_JOHN *john )
{
	john->effectState.state14 = 0 ;
	john->effectState.recovery = NULL ;
	john->effectState.phase = 0 ;
	john->effectState.timer = 0 ;
	john->effectState.state0c = 0 ;
	john->effectState.flags = 0 ;
}

int MGS00_JohnFinishSpecial( void *object )
{
	MGS00_JOHN *john ;
	AN_MODEL *model ;

	john = object ;
	model = john->character.model ;
	DBG_Printf( "JOHN_DOE : Go2unrealSub ------ start \n" ) ;
	john->modelEffect.attachmentFlags = 0 ;
	john->modelEffect.attachmentCount = 0 ;

	AN_DisableJoint( model, STR_Strcode(
		( u_char const * )"MESH_Rsld" ) ) ;
	AN_DisableJoint( model, STR_Strcode(
		( u_char const * )"MESH_Lsld" ) ) ;
	AN_DisableJoint( model, STR_Strcode(
		( u_char const * )"MESH_Rarm" ) ) ;
	AN_DisableJoint( model, STR_Strcode(
		( u_char const * )"MESH_Larm" ) ) ;
	AN_DisableJoint( model, STR_Strcode(
		( u_char const * )"MESH_chest" ) ) ;
	AN_DisableJoint( model, STR_Strcode(
		( u_char const * )"MESH_spine" ) ) ;
	AN_DisableJoint( model, STR_Strcode(
		( u_char const * )"MESH_Lleg" ) ) ;
	AN_DisableJoint( model, STR_Strcode(
		( u_char const * )"MESH_Rleg" ) ) ;
	AN_DisableJoint( model, STR_Strcode(
		( u_char const * )"MESH_waist" ) ) ;
	AN_DisableJoint( model, STR_Strcode(
		( u_char const * )"MESH_waist_cloth" ) ) ;

	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_neckU" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_neckF" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_LarmF" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_LarmU" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_RarmF" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_RarmU" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_LchestU" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_LchestF" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_RchestU" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_RchestF" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_LspineU" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_LspineF" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_RspineU" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_RspineF" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_waistU" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_waistF" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_LthighU" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_LthighF" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_RthighU" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_RthighF" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_RarmBLD" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_LarmBLD" ) ) ;
	AN_EnableJoint( model, STR_Strcode(
		( u_char const * )"MESH_headBLD" ) ) ;

	MGS00_EnemyResetEffects( john ) ;
	DBG_Printf( "JOHN_DOE : Go2unrealSub ------ end \n" ) ;
	return 1 ;
}

static int john_motion_crossed_time( MGS00_MOTION *motion,
	float threshold )
{
	MGS00_MOTION_CHANNEL *state ;

	if( motion == NULL ) return 1 ;
	state = motion->channels ;
	if( state->playTime < threshold ) return 0 ;
	return state->playTime < state->playTick + threshold ;
}

/* John's `.dispatchInput` hook, run once a frame from MGS00_JohnDispatchInput:
   fade, cooldown decay, opponent re-target, zone occupancy and motion sounds.
   Plain ENE_MAN enemies need none of it and install a no-op instead. */
void MGS00_JohnFrameUpkeep( void *object )
{
	static u_int const motionSoundA[ 4 ] = {
		0x000c112c, 0x000c1130, 0x000c1134, 0x000c1138
	} ;
	static u_int const motionSoundB[ 4 ] = {
		0x000c113c, 0x000c1140, 0x000c1144, 0x000c1148
	} ;
	MGS00_JOHN *john ;
	MGS00_JOHN_DAMAGE *status ;
	COL_ZONE_OBJ *zone ;
	COL_ZONE_RESULT cell ;
	FVECTOR *position ;
	FVECTOR *direction ;
	float fade ;
	int invalidTarget ;
	int soundIndex ;
	int motionNo ;
	int playSound ;

	john = object ;
	status = &john->damage ;
	fade = john->tail.materialFade ;
	john->character.model->fade = ( u_char )( int )fade ;

	john->frameLimit -= 5 ;
	if( john->frameLimit < 0 ) john->frameLimit = 0 ;
	if( ( status->base.state.flags & 0x38U ) != 0 ) return ;

	if( ( status->state & 2U ) == 0 &&
		( john->stateMachine.currentState == MGS00_JOHN_STATE_LINK_REACTION ||
		john->stateMachine.currentState == MGS00_JOHN_STATE_APPROACH ) ){
		invalidTarget =
			MGS00_JohnLinkTargetIsSelectable( &john->linkTarget ) == 0 ;
		if( invalidTarget != 0 &&
			( MGS00_PlayerWork->stateFlags & 1U ) == 0 ){
			DBG_Printf( "switching opponent to player\n" ) ;
			position = &john->character.worldMatrix.row[ 3 ] ;
			direction = &john->character.worldMatrix.row[ 2 ] ;
			MGS00_JohnInitLinkTarget( &john->linkTarget,
				MGS00_PlayerWork->character.fxTag.tag,
				position, direction ) ;
			MGS00_StateMachineRequest( &john->stateMachine,
				MGS00_JOHN_STATE_NEUTRAL, MGS00_JOHN_ACTION_IDLE, 1 ) ;
		}
	}

	if( ( status->base.state.flags & 0x400U ) == 0 &&
		john->character.grounded != 0 &&
		( status->base.state.eventFlags & 0x04000000U ) != 0 ){
		DBG_Printf( "@@@@@@@@@@@@@@@@@@@@@@@@@@@@ Act MotionStart!!!\n" ) ;
		MGS00_StateMachineRequest( &john->stateMachine, MGS00_JOHN_STATE_01, MGS00_JOHN_ACTION_EMPTY_33, 1 ) ;
	}

	if( john->actionCooldown > 0 ){
		john->actionCooldown -= 5 ;
		if( john->actionCooldown <= 0 ){
			john->actionCooldown = 0 ;
			john->character.collisionDamage.flags &= ~0x00080000U ;
		}
	}

	if( john->stateMachine.currentState != MGS00_JOHN_STATE_IDLE &&
		john->stateMachine.currentState != MGS00_JOHN_STATE_DEATH ){
		zone = MGS00_JohnLinkTargetZoneObject( &john->linkTarget ) ;
		if( zone != NULL ){
			position = &john->character.worldMatrix.row[ 3 ] ;
			if( COL_ClassifyZone( 2000.0F, zone, position,
				&cell, 0 ) >= 0 ){
				COL_ZoneIncrementCell( zone,
					&cell, 0 ) ;
			}
			if( COL_ClassifyZone( 2000.0F, zone, position,
				&cell, 1 ) >= 0 ){
				COL_ZoneIncrementCell( zone,
					&cell, 1 ) ;
			}
		}
	}

	if( ( status->base.state.flags & MGS00_DAMAGE_TARGET_EXCLUDE ) != 0 ) return ;
	motionNo = john->character.motionNo[ 0 ] ;
	if( motionNo < 9 ) return ;
	soundIndex = john->debugId % 4 ;
	if( soundIndex < 0 ) soundIndex += 4 ;

	if( motionNo < 13 ){
		playSound = john_motion_crossed_time(
			john->character.motion, 25.0F ) ;
		if( playSound == 0 ){
			playSound = john_motion_crossed_time(
				john->character.motion, 180.0F ) ;
		}
		if( playSound != 0 ){
			SD_Play3DObject( motionSoundA[ soundIndex ],
				( void * )( size_t )john->character.daemonSlot,
				NULL, &john->character.worldMatrix.row[ 3 ],
				NULL ) ;
		}
	}else if( motionNo == 14 ){
		playSound = john_motion_crossed_time(
			john->character.motion, 5.0F ) ;
		if( playSound == 0 ){
			playSound = john_motion_crossed_time(
				john->character.motion, 80.0F ) ;
		}
		if( playSound != 0 ){
			SD_Play3DObject( motionSoundB[ soundIndex ],
				( void * )( size_t )john->character.daemonSlot,
				NULL, &john->character.worldMatrix.row[ 3 ],
				NULL ) ;
		}
	}
}

void MGS00_EnemyClearCounterSet0( MGS00_JOHN *john )
{
	int	i ;

	for( i = 3 ; i >= 0 ; i-- ){
		john->enemyWork.counterSet0[ i ] = 0 ;
	}
}

void MGS00_EnemyClearCounterSet1( MGS00_JOHN *john )
{
	int	i ;

	for( i = 3 ; i >= 0 ; i-- ){
		john->enemyWork.counterSet1[ i ] = 0 ;
	}
}

void MGS00_EnemyClearVectors( MGS00_JOHN *john )
{
	int	i ;

	for( i = 0 ; i < 2 ; i++ ){
		john->enemyWork.vector[ i ].vx = 0.0F ;
		john->enemyWork.vector[ i ].vy = 0.0F ;
		john->enemyWork.vector[ i ].vz = 0.0F ;
		john->enemyWork.vector[ i ].vw = 1.0F ;
	}
}

void MGS00_EnemyClearMatrix( MGS00_JOHN *john )
{
	int	row ;
	int	column ;

	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			john->enemyWork.matrix.m[ row ][ column ] = 0.0F ;
		}
		john->enemyWork.matrix.m[ row ][ row ] = 1.0F ;
	}
}

u_long MGS00_JohnCreate( u_long64 group, int value0, int index,
	int value1, short value2, u_int value3,
	FVECTOR const *position )
{
	MGS00_JOHN		*john ;
	MGS00_ENEMY_PLACEMENT	param ;
	u_long			handle ;

	param.pitch = 0 ;
	param.yaw = value2 ;
	param.roll = 0 ;
	param.reserved06 = 0 ;
	param.mode = value3 ;
	john = ( MGS00_JOHN * )MEM_Alloc( sizeof( MGS00_JOHN ), 2, 0x10 ) ;
	if( john != NULL ) MGS00_JohnConstruct( john ) ;
	if( john == NULL ) return 0 ;

	handle = ACT_CreateNode( &john->character.actor, 4, 0xa4, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &john->character.actor ) ;
		return 0 ;
	}
	if( MGS00_JohnInit( john, group, value0, index, value1,
		&param, position ) >= 0 ) return handle ;

	ACT_DestroyNode( &john->character.actor ) ;
	return 0 ;
}

u_long MGS00_NewJohn( void )
{
	FVECTOR	position ;
	u_long64	group ;
	int		index ;
	int		value0 ;
	int		value1 ;
	int		value2 ;
	int		value3 ;
	u_long		handle ;

	DBG_Printf( "%s\n", "int COM_NewJohn_ResPos ()" ) ;
	group = ( int )GCL_GetOptionValue( 'g', 0 ) ;
	DBG_Printf( "JohnDoe : Group: %d\n", ( u_int )group ) ;
	position.vx = 1.0F ;
	position.vy = 1.0F ;
	position.vz = 1.0F ;
	position.vw = 1.0F ;
	index = 0 ;
	if( GCL_GetOption( 'i' ) == NULL ) return 0 ;

	while( GCL_NextStr() != NULL ){
		value0 = GCL_GetNextInt() ;
		value1 = GCL_GetNextInt() ;
		MGS00_PlayerReadVector( &position ) ;
		value2 = GCL_GetNextInt() ;
		value3 = GCL_GetNextInt() ;
		handle = MGS00_JohnCreate( group, value0, index, value1,
			( short )value2, ( u_int )value3, &position ) ;
		index++ ;
		if( handle == 0 ) break ;
	}
	return 0 ;
}

int MGS00_JohnInvokeResetPlacement( MGS00_JOHN *john )
{
	MGS00_JOHN_METHOD_TABLE const *methods ;

	methods = ( MGS00_JOHN_METHOD_TABLE const * )john->character.actor.vtable ;
	return methods->resetPlacement( john ) ;
}

int MGS00_JohnInvokeFinishSpecial( MGS00_JOHN *john )
{
	MGS00_JOHN_METHOD_TABLE const *methods ;

	methods = ( MGS00_JOHN_METHOD_TABLE const * )john->character.actor.vtable ;
	return methods->finishSpecial( john ) ;
}

void MGS00_JohnInvokeInput( MGS00_JOHN *john )
{
	MGS00_JOHN_METHOD_TABLE const *methods ;

	methods = ( MGS00_JOHN_METHOD_TABLE const * )john->character.actor.vtable ;
	methods->applyInput( john, john ) ;
}
