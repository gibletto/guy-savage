#include "motion_workspace.h"
#include "motion_sequence.h"
#include <limits.h>
#include "pc_runtime.h"
#include "character_common.h"
#include "player.h"
#include "player_registry.h"
#include "frame_feedback.h"
#include "overlay_collision.h"
#include "collision_workspace.h"
#include "stage_math.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libdg/light_types.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"
#include "../../game/game.h"

#include <math.h>

#include "mgs_mathf.h"
#include <string.h>

#include <stdio.h>
#include <stdlib.h>
#include "John_damage_reactions.h"
#include "ground_events.h"
#include "motion.h"

static void character_trace_nonfinite_stage( char const *phase,
	MGS00_CHARACTER const *character )
{
	static u_int reportCount ;
	MGS00_MOTION const *motion ;
	int row, column ;

	if( GS_Environment( "GS_TRACE_CHARACTER_NONFINITE" ) == NULL ||
		reportCount >= 64 ) return ;
	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			if( !isfinite( character->worldMatrix.m[ row ][ column ] ) )
				goto report ;
		}
	}
	if( isfinite( character->velocity.vx ) &&
		isfinite( character->velocity.vy ) &&
		isfinite( character->velocity.vz ) &&
		isfinite( character->targetVelocity.vx ) &&
		isfinite( character->targetVelocity.vy ) &&
		isfinite( character->targetVelocity.vz ) ) return ;
report:
	motion = character->motion ;
	reportCount++ ;
	fprintf( stderr,
		"[character-nonfinite] frame=%u phase=%s character=%p action=%d "
		"time=%d motion=%d root=(%.9g,%.9g) "
		"world=(%.9g,%.9g,%.9g,%.9g) "
		"a=(%.9g,%.9g,%.9g,%.9g) b=(%.9g,%.9g,%.9g,%.9g)\n",
		ACT_FrameCount, phase, ( void const * )character,
		character->currentAction, character->actionTime,
		character->motionNo[ 0 ], motion != NULL ? motion->step.vx : 0.0F,
		motion != NULL ? motion->step.vz : 0.0F,
		character->worldMatrix.m[ 3 ][ 0 ],
		character->worldMatrix.m[ 3 ][ 1 ],
		character->worldMatrix.m[ 3 ][ 2 ],
		character->worldMatrix.m[ 3 ][ 3 ],
		character->velocity.vx, character->velocity.vy,
		character->velocity.vz, character->velocity.vw,
		character->targetVelocity.vx, character->targetVelocity.vy,
		character->targetVelocity.vz, character->targetVelocity.vw ) ;
}

#define MGS00_INPUT_SIZE		0x48
#define MGS00_RIG_SIZE			( 0x300 + 8 * sizeof( void * ) )

#define MGS00_COLLISION_SHAPE_SPHERE	1
#define MGS00_COLLISION_OBJECT_FLAG	0x01000000

#define MGS00_DAEMON_FIXED_LIMIT	16
#define MGS00_DAEMON_SMALL		16
#define MGS00_DAEMON_MEDIUM		17
#define MGS00_DAEMON_LARGE		19

#define MGS00_VALUE_LIMIT		1000.0F
#define MGS00_STATE_LIMIT		255

#define MGS00_COLLISION_MASK		0x00080c00
#define MGS00_COLLISION_QUERY_MASK	0x08000000
#define MGS00_COLLISION_DOUBLE_SIDED	0x04000000
#define MGS00_COLLISION_PLANE_EPSILON	0.001F
#define MGS00_COLLISION_VECTOR_EPSILON	0.010000001F

#define MGS00_COLLISION_SELECT_DISTANCE_MAX	0x1.fffffcp+127F
#define MGS00_COLLISION_SWEEP_SKIP_DISTANCE	100000.0F
#define MGS00_COLLISION_SWEEP_LONG_STEP	-5000.0F
#define MGS00_COLLISION_MAX_PUSH_SQ	2000.0F
#define MGS00_GROUND_RAY_LENGTH		5000.0F
#define MGS00_GROUND_NEAR_LIMIT		100.0F
#define MGS00_GROUND_LIMIT		400.0F
#define MGS00_GROUND_ROOT_MARGIN		10.0F
#define MGS00_GROUND_JOINT_RAY		400.0F
#define MGS00_WALL_FALL_LIMIT		-0.5F
#define MGS00_MODEL_BLEND_SCALE		0.9F
#define MGS00_MODEL_BLEND_STEP		0.1F
#define MGS00_MOTION_TRANSITION_STEP	5
#define MGS00_GROUND_NODE_DYNAMIC	HZD_NODEREF_BONE

static int collision_trace_swept_skip( void )
{
	static int enabled = -1 ;

	if( enabled < 0 ){
		enabled = GS_Environment( "GS_TRACE_COLLISION_SWEEP_SKIP" ) != NULL ;
	}
	return enabled ;
}

#define MGS00_SQRTF( value ) sqrtf( fabsf( value ) )
#define MGS00_FABSF( value ) fabsf( value )

typedef char mgs00_method_table_base_check[
	offsetof( MGS00_BASE_METHOD_TABLE, actor ) == 0 &&
	offsetof( MGS00_METHOD_TABLE, actor ) == 0 ? 1 : -1 ] ;
typedef char mgs00_actor_node_size_check[
	sizeof( ACT_NODE ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( ACT_NODE, vtable ) == 0x10 + 8 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_fx_tag_size_check[
	sizeof( FX_OBJTAG ) == 0x28 + 8 * sizeof( void * ) &&
	offsetof( FX_OBJTAG, vtable ) == 0x20 + 8 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_model_layout_check[
	offsetof( AN_MODEL, local ) == 4 * sizeof( void * ) &&
	offsetof( AN_MODEL, efgRange ) == 0x80 + 20 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_input_state_size_check[
	sizeof( MGS00_INPUT_STATE ) == MGS00_INPUT_SIZE &&
	offsetof( MGS00_INPUT_STATE, previousButtons ) == 0x38 &&
	offsetof( MGS00_INPUT_STATE, releasedButtons ) == 0x44 ? 1 : -1 ] ;
typedef char mgs00_action_entry_size_check[
	sizeof( MGS00_ACTION_DATA ) == 40 &&
	sizeof( MGS00_ACTION_ENTRY ) == 40 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_action_state_size_check[
	sizeof( MGS00_ACTION_STATE ) == 0x18 &&
	offsetof( MGS00_ACTION_STATE, timers ) == 0x08 &&
	offsetof( MGS00_CHARACTER, actionState ) == 0x2b8 + 27 * sizeof( void * ) &&
	offsetof( MGS00_CHARACTER, secondaryActionState ) == 0x2d0 + 27 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_state_desc_size_check[
	sizeof( MGS00_STATE_DESC ) == 4 * sizeof( void * ) &&
	offsetof( MGS00_STATE_DESC, act ) == sizeof( void * ) &&
	offsetof( MGS00_STATE_DESC, decide ) == 2 * sizeof( void * ) &&
	offsetof( MGS00_STATE_DESC, exit ) == 3 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_state_machine_size_check[
	sizeof( MGS00_STATE_MACHINE ) == 0x58 + 7 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, nextState ) == 0x4 + 2 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, initialState ) == 0x8 + 2 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, previousState ) == 0xc + 2 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, requestedState ) == 0x10 + 2 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, requestedAction ) == 0x14 + 2 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, stateCount ) == 0x18 + 2 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, stateCommand ) == 0x20 + 2 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, actionResponse ) == 0x24 + 2 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, enter ) == 0x28 + 2 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, act ) == 0x28 + 3 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, exit ) == 0x28 + 4 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, decide ) == 0x28 + 5 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, elapsedTicks ) == 0x28 + 6 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, phases ) == 0x2c + 6 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, timers ) == 0x3c + 6 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, previousSignals ) == 0x4c + 6 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, signals ) == 0x50 + 6 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, raisedSignals ) == 0x54 + 6 * sizeof( void * ) &&
	offsetof( MGS00_STATE_MACHINE, clearedSignals ) == 0x58 + 6 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_character_action_check[
	sizeof( MGS00_CHARACTER_RUNTIME ) == 0x50 + 4 * sizeof( void * ) &&
	sizeof( MGS00_CONFIG_LINK ) == 3 * sizeof( void * ) &&
	offsetof( MGS00_CHARACTER, runtime ) +
		offsetof( MGS00_CHARACTER_RUNTIME, callback ) +
		offsetof( HZD_CALLBACK, owner ) == 0x220 + 23 * sizeof( void * ) &&
	offsetof( MGS00_CHARACTER, motionBaseHeight ) == 0x28c + 24 * sizeof( void * ) &&
	offsetof( MGS00_CHARACTER, input ) == 0x290 + 24 * sizeof( void * ) &&
	offsetof( MGS00_CHARACTER, actions ) == 0x2b0 + 26 * sizeof( void * ) &&
	offsetof( MGS00_CHARACTER, config ) == 0x8c0 + 60 * sizeof( void * ) &&
	offsetof( MGS00_CHARACTER, fxTag ) == 0x8c8 + 62 * sizeof( void * ) &&
	offsetof( MGS00_CHARACTER, configLink ) == 0x8f8 + 70 * sizeof( void * ) &&
	offsetof( MGS00_CHARACTER, setupFlags ) == 0x8f8 + 73 * sizeof( void * ) &&
	offsetof( MGS00_CHARACTER, actionExit ) == 0x8f8 + 75 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_character_rig_check[
	sizeof( MGS00_RIG_CHANNEL ) == 0x50 &&
	sizeof( MGS00_RIG_CONTROL ) == 0x18 &&
	sizeof( MGS00_RIG_JOINT ) == 0xa0 &&
	offsetof( MGS00_RIG_JOINT, trans ) == 0x40 &&
	offsetof( MGS00_RIG_JOINT, totalJoints ) == 0x94 &&
	sizeof( MGS00_RIG_TARGET ) == 0x60 &&
	sizeof( MGS00_EXPANDED_RIG ) == 0x10d0 + 4 * sizeof( void * ) &&
	offsetof( MGS00_EXPANDED_RIG, leftArm ) == 0x320 &&
	offsetof( MGS00_EXPANDED_RIG, rightArm ) == 0x640 &&
	offsetof( MGS00_EXPANDED_RIG, leftLeg ) == 0x960 &&
	offsetof( MGS00_EXPANDED_RIG, rightLeg ) == 0xbe0 &&
	offsetof( MGS00_EXPANDED_RIG, control ) == 0xe60 &&
	offsetof( MGS00_EXPANDED_RIG, leftArmTarget ) == 0xe60 + 4 * sizeof( void * ) &&
	offsetof( MGS00_EXPANDED_RIG, headTarget ) == 0xfe0 + 4 * sizeof( void * ) &&
	offsetof( MGS00_EXPANDED_RIG, mode ) == 0x1070 + 4 * sizeof( void * ) &&
	offsetof( MGS00_EXPANDED_RIG, flags ) == 0x1078 + 4 * sizeof( void * ) &&
	offsetof( MGS00_EXPANDED_RIG, transitionFrames ) == 0x1080 + 4 * sizeof( void * ) &&
	offsetof( MGS00_EXPANDED_RIG, lastRootPosition ) == 0x1090 + 4 * sizeof( void * ) &&
	sizeof( MGS00_CHARACTER_RIG ) == MGS00_RIG_SIZE &&
	offsetof( MGS00_CHARACTER_RIG, matrices ) == 0x140 &&
	offsetof( MGS00_CHARACTER_RIG, model ) == 0x2e0 + sizeof( void * ) &&
	offsetof( MGS00_CHARACTER_RIG, control ) == 0x2e0 + 3 * sizeof( void * ) &&
	offsetof( MGS00_CHARACTER_RIG, flags ) == 0x2f8 + 4 * sizeof( void * ) &&
	offsetof( MGS00_CHARACTER, rigFlags ) == 0x8fc + 77 * sizeof( void * ) &&
	offsetof( MGS00_CHARACTER, rig ) == 0x920 + 85 * sizeof( void * ) &&
	offsetof( MGS00_CHARACTER, cameraInputNeutral ) == 0x94c + 88 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_common_motion_layout_check[
	offsetof( MGS00_MOTION_CHANNEL, flags ) == 0x10 + 4 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, totalTime ) == 0x20 + 4 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, playTime ) == 0x28 + 4 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, playTick ) == 0x2c + 4 * sizeof( void * ) &&
	offsetof( MGS00_MOTION, rootHeight ) == 0x34 + 10 * sizeof( void * ) &&
	offsetof( MGS00_MOTION, step.vx ) == 0x60 + 12 * sizeof( void * ) &&
	offsetof( MGS00_MOTION, step.vz ) == 0x68 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_collision_contact_check[
	offsetof( MGS00_COLLISION_HIT, type ) == 0x14 + sizeof( void * ) &&
	offsetof( MGS00_COLLISION_HIT, normal ) == 0x50 ? 1 : -1 ] ;

extern MGS00_BASE_METHOD_TABLE const MGS00_CharacterBaseMethodTable ;

extern MGS00_METHOD_TABLE const MGS00_CharacterMethodTable ;
#define MGS00_InputMapPad \
	( &GV_PadData[ GV_PAD_2 ] )
#define MGS00_InputMapScript \
	( &GV_PadData[ GV_PAD_1 ] )

float MGS00_DefaultGravity = 24.5F ;

static void ground_event_manager_act( void *object ) ;
static void ground_event_manager_die( void *object, u_long flags ) ;

static ACT_VTABLE const GroundEventManagerVtable = {
	.destroy = ground_event_manager_die,
	.update = ground_event_manager_act
} ;

static void character_method_03( void *object )
{
	( void )object ;
}

static void character_method_04( void *object )
{
	( void )object ;
}

static void character_method_05( void *object )
{
	( void )object ;
}

void MGS00_CharacterMethod06( void *object )
{
	( void )object ;
}

void MGS00_CharacterUpdatePadNoOp( void *object )
{
	( void )object ;
}

int MGS00_CharacterSubtractDamage( MGS00_CHARACTER *character,
	int value, int amount )
{
	return MGS00_SubtractDamage( character->damage, value, amount ) ;
}

void MGS00_CharacterSetHitPriority( MGS00_CHARACTER *character,
	float duration, u_int hitCount )
{
	COL_SetHitPriority( duration, &character->collisionDamage, hitCount ) ;
	COL_SetHitPriority( duration, &character->collisionSensor, hitCount ) ;
	COL_SetHitPriority( duration, &character->collisionBody, hitCount ) ;
}

static void character_destroy_base_callback( void *object, u_long flags )
{
	MGS00_CharacterDestructBase( object, flags ) ;
}

static void character_destroy_callback( void *object, u_long flags )
{
	MGS00_CharacterDestruct( object, flags ) ;
}

void MGS00_CharacterUpdateCallback( void *object )
{
	MGS00_CharacterUpdateBase( object ) ;
}

static void character_movement_base_callback( void *object )
{
	MGS00_CharacterApplyMovementBase( object ) ;
}

static void character_wall_base_callback( void *object )
{
	MGS00_CharacterResolveWallBase( object ) ;
}

static void character_ground_base_callback( void *object )
{
	MGS00_CharacterResolveGroundBase( object ) ;
}

static void character_pad_callback( void *object )
{
	MGS00_CharacterUpdatePadInput( object ) ;
}

static void character_model_base_callback( void *object )
{
	MGS00_CharacterUpdateModelBase( object ) ;
}

void MGS00_CharacterMovementCallback( void *object )
{
	MGS00_CharacterApplyMovement( object ) ;
}

void MGS00_CharacterWallCallback( void *object )
{
	MGS00_CharacterResolveWall( object ) ;
}

void MGS00_CharacterGroundCallback( void *object )
{
	MGS00_CharacterResolveGround( object ) ;
}

void MGS00_CharacterInputCallback( void *object )
{
	MGS00_CharacterUpdateInput( object ) ;
}

void MGS00_CharacterModelCallback( void *object )
{
	MGS00_CharacterUpdateModel( object ) ;
}

void MGS00_CharacterScriptCallback( void *object )
{
	MGS00_CharacterMethod13( object ) ;
}

void MGS00_CharacterPostInputCallback( void *object )
{
	MGS00_CharacterMethod14( object ) ;
}

MGS00_BASE_METHOD_TABLE const MGS00_CharacterBaseMethodTable = {
	.actor = {
		.destroy = character_destroy_base_callback,
		.update = MGS00_CharacterUpdateCallback
	},
	.beforeAction = character_method_03,
	.afterAction = character_method_04,
	.finishInput = character_method_05,
	.reservedMethod06 = MGS00_CharacterMethod06,
	.applyMovement = character_movement_base_callback,
	.resolveWall = character_wall_base_callback,
	.resolveGround = character_ground_base_callback,
	.updateInput = character_pad_callback,
	.updatePad = MGS00_CharacterUpdatePadNoOp,
	.updateModel = character_model_base_callback,
	.updateScript = NULL
} ;

MGS00_METHOD_TABLE const MGS00_CharacterMethodTable = {
	.actor = {
		.destroy = character_destroy_callback,
		.update = MGS00_CharacterUpdateCallback
	},
	.beforeAction = character_method_03,
	.afterAction = character_method_04,
	.finishInput = character_method_05,
	.reservedMethod06 = MGS00_CharacterMethod06,
	.applyMovement = MGS00_CharacterMovementCallback,
	.resolveWall = MGS00_CharacterWallCallback,
	.resolveGround = MGS00_CharacterGroundCallback,
	.updateInput = MGS00_CharacterInputCallback,
	.updatePad = MGS00_CharacterUpdatePadNoOp,
	.updateModel = MGS00_CharacterModelCallback,
	.updateScript = MGS00_CharacterScriptCallback,
	.postInput = MGS00_CharacterPostInputCallback
} ;

static MGS00_CONFIG_LINK *MGS00_CharacterLists[ 3 ] ;
static MGS00_CONFIG_LINK *MGS00_CharacterListCursors[ 3 ] ;

void MGS00_ResetCharacterLists( void )
{
	unsigned int i;
	for( i = 0; i < sizeof( MGS00_CharacterLists ) / sizeof( MGS00_CharacterLists[ 0 ] ); i++ ){
		MGS00_CharacterLists[ i ] = NULL;
		MGS00_CharacterListCursors[ i ] = NULL;
	}
}

static void unit_vector( FVECTOR *vector ) ;

static void input_reset( MGS00_INPUT_STATE *input )
{
	input->mapping08[ 0 ] = 0xff ;
	input->mapping08[ 1 ] = 0xff ;
	input->mapping08[ 2 ] = 0xff ;
	input->flags = 0 ;
	input->mapping1c[ 0 ] = 0 ;
	input->mapping1c[ 1 ] = 0 ;
	input->mapping1c[ 2 ] = 0 ;
	input->mapping0b = 0 ;
	memset( input->mapping0c, 0xff, sizeof( input->mapping0c ) ) ;
	input->state20 = 0 ;
	input->mapping08[ 1 ] = 0xff ;
	input->state24 = 0 ;
	input->flags |= 1 ;
	input->state34 = 0 ;
	input->state30 = 0 ;
	input->state2c = 0 ;
	input->state28 = 0 ;
	input->previousButtons = 0 ;
	input->currentButtons = 0 ;
	input->pressedButtons = 0 ;
	input->releasedButtons = 0 ;
}

void MGS00_InputInit( MGS00_INPUT_STATE *input, u_char type,
	u_char variant )
{
	input->type = type ;
	input->variant = variant ;
	input->sequence = 0 ;
	input_reset( input ) ;
}

static void rig_reset_channels( MGS00_CHARACTER_RIG *rig )

{
	int index ;

	for( index = 0 ; index < 4 ; index++ ){
		rig->channels[ index ].angle0 = 0.0F ;
		rig->channels[ index ].angle1 = 0.0F ;
		rig->channels[ index ].angle2 = 0.0F ;
		rig->channels[ index ].flags = 0 ;
		rig->channels[ index ].step0 = 0.0F ;
		rig->channels[ index ].step1 = 0.0F ;
	}
}

static void rig_init_matrix_limits( MGS00_CHARACTER_RIG *rig )

{
	rig->limit3 = 90.0F ;
	rig->matrixScale = 1.0F ;
	rig->limit0 = 60.0F ;
	rig->limit1 = 160.0F ;
	rig->limit2 = 60.0F ;
	rig->matrixFlags = 0 ;
}

static void rig_init_matrix_state( MGS00_CHARACTER_RIG *rig )

{
	int index ;

	rig->matrixState[ 0 ] = 0 ;
	rig->matrixState[ 1 ] = 0 ;
	rig->matrixState[ 2 ] = 0 ;
	for( index = 0 ; index < 8 ; index++ ){
		unit_vector( &( ( FVECTOR * )rig->matrices )[ index ] ) ;
	}
	for( index = 0 ; index < 6 ; index++ ){
		unit_vector( &rig->vectors[ index ] ) ;
		rig->vectorStates[ index ] = 0 ;
	}
	rig_init_matrix_limits( rig ) ;
}

void MGS00_RigInit( MGS00_CHARACTER_RIG *rig, AN_MODEL *model,
	MGS00_MOTION *motion )
{
	rig->control = &rig->controlStorage ;
	rig->model = model ;
	rig->motion = motion ;
	rig->controlStorage.mode = 0 ;
	rig->control->previousMode = 0 ;
	rig->control->state10 = 0 ;
	rig->control->state14 = 0 ;
	rig->state30c = 0 ;
	rig->flags = 0 ;
	rig->allocation = NULL ;
	rig_reset_channels( rig ) ;
	rig_init_matrix_state( rig ) ;
}

void MGS00_RigReleaseAllocation( MGS00_CHARACTER_RIG *rig )
{
	if( rig == NULL || rig->allocation == NULL ) return ;
	MEM_Free( rig->allocation ) ;
	rig->allocation = NULL ;
}

void MGS00_RigSetFlags( MGS00_CHARACTER_RIG *rig,
	u_int flags )
{
	rig->flags |= flags ;
}

static void unit_vector( FVECTOR *vector )
{
	vector->vx = 0.0F ;
	vector->vy = 0.0F ;
	vector->vz = 0.0F ;
	vector->vw = 1.0F ;
}

static void unit_matrix( FMATRIX *matrix )
{
	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ;
	matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ;
	matrix->m[ 3 ][ 3 ] = 1.0F ;
}

static void mul_matrix( FMATRIX *dst, FMATRIX const *basis,
	FMATRIX const *source )
{
	FMATRIX basisCopy, sourceCopy ;
	int row, column ;

	basisCopy = *basis ;
	sourceCopy = *source ;
	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			dst->m[ row ][ column ] =
				basisCopy.m[ 0 ][ column ] * sourceCopy.m[ row ][ 0 ] +
				basisCopy.m[ 1 ][ column ] * sourceCopy.m[ row ][ 1 ] +
				basisCopy.m[ 2 ][ column ] * sourceCopy.m[ row ][ 2 ] +
				basisCopy.m[ 3 ][ column ] * sourceCopy.m[ row ][ 3 ] ;
		}
	}
}

static void insert_config_link( MGS00_CONFIG_LINK **list,
	MGS00_CONFIG_LINK *link, int listNo )
{
	link->next = *list ;
	*list = link ;
	link->list = listNo ;
}

static FVECTOR *world_position( MGS00_CHARACTER *character )
{
	return ( FVECTOR * )character->worldMatrix.m[ 3 ] ;
}

static float vector_length_sq( FVECTOR const *vector )
{
	return vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
}

static void add_vector( FVECTOR *position, FVECTOR const *offset )
{
	position->vx += offset->vx ;
	position->vy += offset->vy ;
	position->vz += offset->vz ;
}

static void copy_vector_xyz( FVECTOR *dst, FVECTOR const *src )
{
	dst->vx = src->vx ;
	dst->vy = src->vy ;
	dst->vz = src->vz ;
}

static void sub_vector( FVECTOR *result, FVECTOR const *a,
	FVECTOR const *b )
{
	result->vx = a->vx - b->vx ;
	result->vy = a->vy - b->vy ;
	result->vz = a->vz - b->vz ;
	result->vw = a->vw - b->vw ;
}

static void rig_set_joint_info( MGS00_RIG_JOINT *joint, int jointIndex,
	AN_MODEL *model, int maximumX, int minimumX, int maximumY,
	int minimumY, int maximumZ, int minimumZ )
{
	AN_SKELETON *skeleton ;
	float degrees ;

	skeleton = &model->skeleton[ jointIndex ] ;
	joint->jointIndex = jointIndex ;
	joint->parentIndex = skeleton->parentIndex ;
	unit_vector( &joint->rotate ) ;
	unit_vector( &joint->base ) ;
	joint->trans = skeleton->trans ;
	joint->jointLength = MGS00_SQRTF( vector_length_sq( &joint->trans ) ) ;
	degrees = 180.0F ;
	joint->maximum.vx = ( ( float )maximumX / degrees ) * 3.1415927F ;
	joint->minimum.vz = ( ( float )minimumZ / degrees ) * 3.1415927F ;
	joint->maximum.vy = ( ( float )maximumY / degrees ) * 3.1415927F ;
	joint->maximum.vz = ( ( float )maximumZ / degrees ) * 3.1415927F ;
	joint->minimum.vx = ( ( float )minimumX / degrees ) * 3.1415927F ;
	joint->minimum.vy = ( ( float )minimumY / degrees ) * 3.1415927F ;
}

static void rig_init_target( MGS00_EXPANDED_RIG *work,
	MGS00_RIG_TARGET *target, FVECTOR const *position )
{
	FVECTOR line[ 3 ] ;
	FVECTOR hit ;

	line[ 0 ] = *( FVECTOR * )work->model->local.m[ 3 ] ;
	line[ 0 ].vy += 250.0F ;
	target->position = *position ;
	line[ 1 ] = target->position ;
	sub_vector( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
	if( COL_LineCheck( line, &hit, 0 ) != 0 ){
		target->position = hit ;
	}
	target->previousPosition = target->position ;
	target->acceleration.vx = 0.0F ;
	target->acceleration.vy = -2.0F ;
	target->acceleration.vz = 0.0F ;
	target->acceleration.vw = 1.0F ;
	line[ 0 ] = target->position ;
	line[ 1 ] = target->position ;
	line[ 1 ].vy -= 3000.0F ;
	sub_vector( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
	if( COL_LineCheck( line, &hit, 0 ) == 0 ){
		hit.vy = -32768.0F ;
	}
	target->lastFloorHeight = hit.vy ;
}

static void rig_solve_joints( MGS00_RIG_JOINT *joints, int count,
	FVECTOR *target )
{
	FMATRIX matrix, local, inverse ;
	FVECTOR directionToEnd, directionToTarget ;
	FVECTOR from, to, value, adjustment, relative, euler ;
	MGS00_RIG_JOINT *joint ;
	float lengthSq, inverseLength ;
	int index, rebuild ;

	matrix = joints[ 0 ].matrix ;
	for( index = 1 ; index < count ; index++ ){
		joints[ index ].trans.vw = 1.0F ;
		MT_QuatToMatrix( &local, &joints[ index ].rotate ) ;
		*( FVECTOR * )local.m[ 3 ] = joints[ index ].trans ;
		mul_matrix( &matrix, &matrix, &local ) ;
		joints[ index ].matrix = matrix ;
	}
	for( index = count - 2 ; index > 0 ; index-- ){
		joint = &joints[ index ] ;
		sub_vector( &directionToEnd,
			( FVECTOR * )joints[ count - 1 ].matrix.m[ 3 ],
			( FVECTOR * )joint->matrix.m[ 3 ] ) ;
		sub_vector( &directionToTarget, target,
			( FVECTOR * )joint->matrix.m[ 3 ] ) ;
		MT_InversMatrix( &inverse, &joint->matrix ) ;
		directionToEnd.vw = 0.0F ;
		directionToTarget.vw = 0.0F ;
		value.vx = inverse.m[ 0 ][ 0 ] * directionToEnd.vx +
			inverse.m[ 1 ][ 0 ] * directionToEnd.vy +
			inverse.m[ 2 ][ 0 ] * directionToEnd.vz ;
		value.vy = inverse.m[ 0 ][ 1 ] * directionToEnd.vx +
			inverse.m[ 1 ][ 1 ] * directionToEnd.vy +
			inverse.m[ 2 ][ 1 ] * directionToEnd.vz ;
		value.vz = inverse.m[ 0 ][ 2 ] * directionToEnd.vx +
			inverse.m[ 1 ][ 2 ] * directionToEnd.vy +
			inverse.m[ 2 ][ 2 ] * directionToEnd.vz ;
		value.vw = inverse.m[ 0 ][ 3 ] ;
		directionToEnd = value ;
		value.vx = inverse.m[ 0 ][ 0 ] * directionToTarget.vx +
			inverse.m[ 1 ][ 0 ] * directionToTarget.vy +
			inverse.m[ 2 ][ 0 ] * directionToTarget.vz ;
		value.vy = inverse.m[ 0 ][ 1 ] * directionToTarget.vx +
			inverse.m[ 1 ][ 1 ] * directionToTarget.vy +
			inverse.m[ 2 ][ 1 ] * directionToTarget.vz ;
		value.vz = inverse.m[ 0 ][ 2 ] * directionToTarget.vx +
			inverse.m[ 1 ][ 2 ] * directionToTarget.vy +
			inverse.m[ 2 ][ 2 ] * directionToTarget.vz ;
		value.vw = inverse.m[ 0 ][ 3 ] ;
		directionToTarget = value ;
		from = directionToEnd ;
		to = directionToTarget ;
		lengthSq = vector_length_sq( &from ) ;
		if( lengthSq > 1.0e-12F ){
			inverseLength = 1.0F / MGS00_SQRTF( lengthSq ) ;
			from.vx *= inverseLength ;
			from.vy *= inverseLength ;
			from.vz *= inverseLength ;
			from.vw *= inverseLength ;
		}
		lengthSq = vector_length_sq( &to ) ;
		if( lengthSq > 1.0e-12F ){
			inverseLength = 1.0F / MGS00_SQRTF( lengthSq ) ;
			to.vx *= inverseLength ;
			to.vy *= inverseLength ;
			to.vz *= inverseLength ;
			to.vw *= inverseLength ;
		}
		MGS00_QuatBetween( &adjustment, &from, &to ) ;
		MT_QuatFromVectors( &adjustment, &joint->rotate, &adjustment ) ;
		MGS00_QuatInverse( &relative, &joint->base ) ;
		MT_QuatFromVectors( &relative, &adjustment, &relative ) ;
		MGS00_QuatToEuler( &euler, &relative ) ;
		if( euler.vx > joint->maximum.vx ) euler.vx = joint->maximum.vx ;
		if( euler.vy > joint->maximum.vy ) euler.vy = joint->maximum.vy ;
		if( euler.vz > joint->maximum.vz ) euler.vz = joint->maximum.vz ;
		if( euler.vx < joint->minimum.vx ) euler.vx = joint->minimum.vx ;
		if( euler.vy < joint->minimum.vy ) euler.vy = joint->minimum.vy ;
		if( euler.vz < joint->minimum.vz ) euler.vz = joint->minimum.vz ;
		MGS00_EulerToQuat( &relative, &euler ) ;
		MT_QuatFromVectors( &adjustment, &relative, &joint->base ) ;
		joint->rotate = adjustment ;
		matrix = joints[ index - 1 ].matrix ;
		for( rebuild = index ; rebuild < count ; rebuild++ ){
			MT_QuatToMatrix( &local, &joints[ rebuild ].rotate ) ;
			*( FVECTOR * )local.m[ 3 ] = joints[ rebuild ].trans ;
			mul_matrix( &matrix, &matrix, &local ) ;
			joints[ rebuild ].matrix = matrix ;
		}
	}
}

static void rig_calculate_chain( MGS00_RIG_JOINT *joints,
	MGS00_RIG_TARGET *target, AN_MODEL *model, int iterations )

{
	int index ;

	index = joints[ 0 ].jointIndex ;
	joints[ 0 ].matrix = model->worldMats[ index ] ;
	while( iterations > 0 ){
		iterations-- ;
		rig_solve_joints( joints, joints[ 0 ].totalJoints,
			&target->position ) ;
	}
}

void MGS00_RigBuildExpanded(
	MGS00_CHARACTER_RIG *rig )
{
	MGS00_EXPANDED_RIG *work ;
	AN_MODEL *model ;

	if( rig == NULL || rig->allocation != NULL ) return ;
	work = MEM_Alloc( sizeof( *work ), 2, 16 ) ;
	if( work == NULL ){
		rig->allocation = NULL ;
		return ;
	}
	memset( work, 0, sizeof( *work ) ) ;
	rig->allocation = work ;
	work->control = rig->control ;
	work->owner = rig ;
	work->model = rig->model ;
	model = work->model ;

	work->head[ 0 ].totalJoints = 5 ;
	rig_set_joint_info( &work->head[ 0 ], 0, model, 0, 0, 0, 0, 0, 0 ) ;
	rig_set_joint_info( &work->head[ 1 ], 1, model, 140, -140, 0, 0, 30, -30 ) ;
	rig_set_joint_info( &work->head[ 2 ], 2, model, 130, -130, 0, 0, 30, -30 ) ;
	rig_set_joint_info( &work->head[ 3 ], 3, model, 50, -50, 30, -30, 0, 0 ) ;
	rig_set_joint_info( &work->head[ 4 ], 4, model, 0, 0, 0, 0, 0, 0 ) ;
	rig_init_target( work, &work->headTarget,
		( FVECTOR * )model->worldMats[ 4 ].m[ 3 ] ) ;
	rig_calculate_chain( work->head, &work->headTarget, model, 3 ) ;

	work->rightArm[ 0 ].totalJoints = 5 ;
	rig_set_joint_info( &work->rightArm[ 0 ], 10, model, 0, 0, 0, 0, 0, 0 ) ;
	rig_set_joint_info( &work->rightArm[ 1 ], 11, model, 120, -120, 40, -40, 80, -50 ) ;
	rig_set_joint_info( &work->rightArm[ 2 ], 12, model, 0, -150, 20, -20, 0, 0 ) ;
	rig_set_joint_info( &work->rightArm[ 3 ], 13, model, 0, 0, 0, 0, 0, 0 ) ;
	rig_set_joint_info( &work->rightArm[ 4 ], 14, model, 0, 0, 0, 0, 0, 0 ) ;
	rig_init_target( work, &work->rightArmTarget,
		( FVECTOR * )model->worldMats[ 14 ].m[ 3 ] ) ;
	rig_calculate_chain( work->rightArm, &work->rightArmTarget, model, 3 ) ;

	/* left/right here disagree with John.c, which binds this chain's end
	   joint 9 to JohnRightBladePoints. The model data carries no joint
	   names, so one of the two labels is wrong and nothing settles it. */
	work->leftArm[ 0 ].totalJoints = 5 ;
	rig_set_joint_info( &work->leftArm[ 0 ], 5, model, 0, 0, 0, 0, 0, 0 ) ;
	rig_set_joint_info( &work->leftArm[ 1 ], 6, model, 120, -120, 40, -40, 80, -50 ) ;
	rig_set_joint_info( &work->leftArm[ 2 ], 7, model, 0, -150, 20, -20, 0, 0 ) ;
	rig_set_joint_info( &work->leftArm[ 3 ], 8, model, 0, 0, 0, 0, 0, 0 ) ;
	rig_set_joint_info( &work->leftArm[ 4 ], 9, model, 0, 0, 0, 0, 0, 0 ) ;
	rig_init_target( work, &work->leftArmTarget,
		( FVECTOR * )model->worldMats[ 9 ].m[ 3 ] ) ;
	rig_calculate_chain( work->leftArm, &work->leftArmTarget, model, 3 ) ;

	work->rightLeg[ 0 ].totalJoints = 4 ;
	rig_set_joint_info( &work->rightLeg[ 0 ], 0, model, 0, 0, 0, 0, 0, 0 ) ;
	rig_set_joint_info( &work->rightLeg[ 1 ], 19, model, 40, -120, 40, -70, 20, -70 ) ;
	rig_set_joint_info( &work->rightLeg[ 2 ], 20, model, 150, 0, 0, 0, 0, 0 ) ;
	rig_set_joint_info( &work->rightLeg[ 3 ], 21, model, 0, 0, 0, 0, 0, 0 ) ;
	rig_init_target( work, &work->rightLegTarget,
		( FVECTOR * )model->worldMats[ 21 ].m[ 3 ] ) ;
	rig_calculate_chain( work->rightLeg, &work->rightLegTarget, model, 3 ) ;

	work->leftLeg[ 0 ].totalJoints = 4 ;
	rig_set_joint_info( &work->leftLeg[ 0 ], 0, model, 0, 0, 0, 0, 0, 0 ) ;
	rig_set_joint_info( &work->leftLeg[ 1 ], 15, model, 40, -120, 70, -40, 70, -20 ) ;
	rig_set_joint_info( &work->leftLeg[ 2 ], 16, model, 150, 0, 0, 0, 0, 0 ) ;
	rig_set_joint_info( &work->leftLeg[ 3 ], 17, model, 0, 0, 0, 0, 0, 0 ) ;
	rig_init_target( work, &work->leftLegTarget,
		( FVECTOR * )model->worldMats[ 17 ].m[ 3 ] ) ;
	rig_calculate_chain( work->leftLeg, &work->leftLegTarget, model, 3 ) ;
}

static void scale_vector( FVECTOR *result, FVECTOR const *vector,
	float scale )
{
	result->vx = vector->vx * scale ;
	result->vy = vector->vy * scale ;
	result->vz = vector->vz * scale ;
	result->vw = vector->vw * scale ;
}

static void limit_push_vector( FVECTOR *push )
{
	float lengthSq ;
	float scale ;

	lengthSq = vector_length_sq( push ) ;
	if( lengthSq > MGS00_COLLISION_MAX_PUSH_SQ ){
		scale = MGS00_SQRTF( MGS00_COLLISION_MAX_PUSH_SQ / lengthSq ) ;
		scale_vector( push, push, scale ) ;
	}
}

static void sync_model_position( MGS00_CHARACTER *character )
{
	if( character->model == NULL ) return ;

	*( FVECTOR * )character->modelMatrix.m[ 3 ] = *world_position( character ) ;
	character->model->local = character->modelMatrix ;
	MGS00_MotionSync( character->motion, character->model ) ;
}

static void set_collision_contact_state( MGS00_CHARACTER *character )
{
	if( character->collisionCount >= 2 ){
		character->collisionBody.flags |= 0x1000 ;
		character->collisionSensor.flags |= 0x1000 ;
	}else{
		character->collisionBody.flags &= ~0x1000 ;
		character->collisionSensor.flags &= ~0x1000 ;
	}
	character->groundEnabled = 1 ;
}

static void remove_ground_callback( MGS00_CHARACTER *character )
{
	HZD_CALLBACK *callback ;

	callback = &character->runtime.callback ;
	if( callback->tree != NULL ){
		COL_RemoveTreeCallback( callback->tree, callback ) ;
	}else if( callback->owner != NULL ){
		COL_RemoveCallback( callback->owner, callback ) ;
	}
	callback->owner = NULL ;
	callback->tree = NULL ;
}

static void update_model_matrix( MGS00_CHARACTER *character )
{
	FVECTOR sourceQuat ;
	FVECTOR targetQuat ;
	FVECTOR translation ;
	float blend ;

	if( character->flags & MGS00_CHAR_MODEL_TRANSFORM_LOCK ) return ;

	if( character->modelScale < 1.0F ){
		character->modelScale = character->modelScale *
			MGS00_MODEL_BLEND_SCALE + MGS00_MODEL_BLEND_STEP ;
		blend = character->modelScale ;
		if( blend > 1.0F ) blend = 1.0F ;
		translation = *( FVECTOR * )character->modelMatrix.m[ 3 ] ;
		MT_MatrixToQuat( &sourceQuat, &character->modelMatrix ) ;
		MT_MatrixToQuat( &targetQuat, &character->worldMatrix ) ;
		MT_QuatSlerp( blend, &targetQuat, &sourceQuat, &targetQuat ) ;
		MT_QuatNormalize( &targetQuat, &targetQuat ) ;
		MT_QuatToMatrix( &character->modelMatrix, &targetQuat ) ;
		*( FVECTOR * )character->modelMatrix.m[ 3 ] = translation ;
	}else{
		character->modelMatrix = character->worldMatrix ;
	}
}

static void put_model_matrix( MGS00_CHARACTER *character )
{
	if( character->model == NULL ) return ;

	*( FVECTOR * )character->modelMatrix.m[ 3 ] = *world_position( character ) ;
	character->model->local = character->modelMatrix ;
}

int MGS00_CollisionTestOffset( MGS00_COLLISION_QUERY *query,
	u_int mask )
{
	return MGS00_TestModelCollisionPrepared( query, mask ) ;
}

typedef char mgs00_common_collision_layout_check[
	sizeof( MGS00_COLLISION_SEGMENT_QUERY ) == 0x30 &&
	offsetof( MGS00_COLLISION_SEGMENT_QUERY, start ) == 0x10 &&
	offsetof( MGS00_COLLISION_SEGMENT_QUERY, end ) == 0x20 &&
	sizeof( MGS00_COLLISION_STATE ) == 0x10 + 7 * sizeof( void * ) &&
	offsetof( MGS00_COLLISION_STATE, resultFlags ) == 0x0c &&
	offsetof( MGS00_COLLISION_STATE, secondaryQuery ) == 0x10 + 3 * sizeof( void * ) ?
	1 : -1 ] ;

static int collision_trace_frame_enabled( void )
{
	char const *fromText, *toText ;
	u_int from, to ;

	fromText = GS_Environment( "GS_TRACE_COLLISION_STATE_FROM" ) ;
	if( fromText == NULL ) return 0 ;
	from = ( u_int )strtoul( fromText, NULL, 0 ) ;
	toText = GS_Environment( "GS_TRACE_COLLISION_STATE_TO" ) ;
	to = toText != NULL ? ( u_int )strtoul( toText, NULL, 0 ) : from ;
	return from <= ACT_FrameCount && ACT_FrameCount <= to ;
}

static void collision_trace_wall_state( MGS00_CHARACTER const *character,
	char const *phase, FVECTOR const *push )
{
	MGS00_COLLISION_STATE const *state ;
	MGS00_COLLISION_HIT const *hits ;
	MGS00_COLLISION_SEGMENT_QUERY const *query ;
	int index, count ;

	if( !collision_trace_frame_enabled() ) return ;
	state = &MGS00_CollisionWorkspace.state ;
	hits = MGS00_CollisionWorkspace.hits ;
	query = &character->wallQuery ;
	fprintf( stderr, "[collision-wall] frame=%u phase=%s radius=%g "
		"start=(%g,%g,%g) end=(%g,%g,%g) count=%d flags=%08x "
		"world=(%g,%g,%g,%g) push=(%g,%g,%g,%g)\n",
		ACT_FrameCount, phase, query->radius,
		query->start.vx, query->start.vy, query->start.vz,
		query->end.vx, query->end.vy, query->end.vz,
		state->count, state->resultFlags,
		character->worldMatrix.m[ 3 ][ 0 ], character->worldMatrix.m[ 3 ][ 1 ],
		character->worldMatrix.m[ 3 ][ 2 ], character->worldMatrix.m[ 3 ][ 3 ],
		push != NULL ? push->vx : 0.0F, push != NULL ? push->vy : 0.0F,
		push != NULL ? push->vz : 0.0F, push != NULL ? push->vw : 0.0F ) ;
	count = state->count < 8 ? state->count : 8 ;
	for( index = 0 ; index < count ; index++ ){
		fprintf( stderr, "[collision-wall-hit] frame=%u index=%d poly=%p "
			"type=%08x dist=%g plane=%g contact=%g "
			"point=(%g,%g,%g) push=(%g,%g,%g,%g) normal=(%g,%g,%g,%g)\n",
			ACT_FrameCount, index, hits[ index ].polygon, hits[ index ].type,
			hits[ index ].distance, hits[ index ].planeDistance,
			hits[ index ].contactDistance,
			hits[ index ].point.vx, hits[ index ].point.vy,
			hits[ index ].point.vz, hits[ index ].push.vx,
			hits[ index ].push.vy, hits[ index ].push.vz,
			hits[ index ].push.vw, hits[ index ].normal.vx,
			hits[ index ].normal.vy, hits[ index ].normal.vz,
			hits[ index ].normal.vw ) ;
	}
	fflush( stderr ) ;
}

static FILE *collision_trace_floor_stream( void )
{
	static FILE *stream = NULL ;
	static int initialized = 0 ;
	char const *path ;

	if( initialized ) return stream ;
	initialized = 1 ;
	path = GS_Environment( "GS_TRACE_FALL_LOG" ) ;
	if( path != NULL && path[ 0 ] != '\0' ) stream = fopen( path, "wb" ) ;
	if( stream == NULL ) stream = stderr ;
	return stream ;
}

typedef struct _MGS00_GROUND_TRACE_RAY {
	FVECTOR	start ;
	FVECTOR	end ;
	FVECTOR	hit ;
	COL_POLY *node ;
	COL_POLY *poly ;
	COL_MOVER *owner ;
} MGS00_GROUND_TRACE_RAY ;

#define MGS00_GROUND_TRACE_HISTORY 16

typedef struct _MGS00_GROUND_TRACE_SAMPLE {
	u_int	frame ;
	int	action ;
	int	actionTime ;
	FVECTOR	world ;
	float	groundDistanceRaw ;
	float	groundDistance ;
	MGS00_GROUND_TRACE_RAY ray[ 3 ] ;
} MGS00_GROUND_TRACE_SAMPLE ;

static void collision_trace_floor_loss( MGS00_CHARACTER const *character,
	MGS00_GROUND_TRACE_RAY const *ray,
	float rootHeight, float rayHeight )
{
	static int enabled = -1 ;
	static int missing = 0 ;
	static MGS00_GROUND_TRACE_SAMPLE history[ MGS00_GROUND_TRACE_HISTORY ] ;
	static int historyCount = 0 ;
	static int historyWrite = 0 ;
	static u_int lastStableFrame = 0 ;
	static FVECTOR lastStablePosition ;
	static int lastStableAction = 0 ;
	MGS00_GROUND_TRACE_SAMPLE *sample ;
	float rootDistance ;
	int lost, index, slot ;
	FVECTOR const *world ;
	FILE *stream ;

	if( enabled < 0 ){
		enabled = GS_Environment( "GS_TRACE_FALL" ) != NULL ;
	}
	if( !enabled || ( void const * )character !=
		( void const * )MGS00_PlayerWork ) return ;
	stream = collision_trace_floor_stream() ;

	rootDistance = ray[ 0 ].node != NULL ?
		character->groundDistanceRaw - rayHeight : MGS00_GROUND_RAY_LENGTH ;
	lost = character->footGroundNode0 == NULL &&
		character->footGroundNode1 == NULL &&
		( ray[ 0 ].node == NULL || rootDistance > MGS00_GROUND_LIMIT ) ;
	world = ( FVECTOR const * )character->worldMatrix.m[ 3 ] ;
	sample = &history[ historyWrite ] ;
	sample->frame = ACT_FrameCount ;
	sample->action = character->currentAction ;
	sample->actionTime = character->actionTime ;
	sample->world = *world ;
	sample->groundDistanceRaw = character->groundDistanceRaw ;
	sample->groundDistance = character->groundDistance ;
	memcpy( sample->ray, ray, sizeof( sample->ray ) ) ;
	historyWrite = ( historyWrite + 1 ) % MGS00_GROUND_TRACE_HISTORY ;
	if( historyCount < MGS00_GROUND_TRACE_HISTORY ) historyCount++ ;
	if( !lost ){
		lastStableFrame = ACT_FrameCount ;
		lastStablePosition = *world ;
		lastStableAction = character->currentAction ;
		if( missing ){
			fprintf( stream,
				"[fall] frame=%u event=recovered action=%d time=%d "
				"world=(%.7g,%.7g,%.7g,%.7g) root-node=%p "
				"rig-nodes=(%p,%p) root-distance=%.7g\n",
				ACT_FrameCount, character->currentAction,
				character->actionTime, world->vx, world->vy, world->vz,
				world->vw, ( void const * )ray[ 0 ].node,
				( void const * )character->footGroundNode0,
				( void const * )character->footGroundNode1, rootDistance ) ;
			fflush( stream ) ;
		}
		missing = 0 ;
		return ;
	}
	if( missing || lastStableFrame == 0 ) return ;
	for( index = 0 ; index < historyCount ; index++ ){
		slot = ( historyWrite - historyCount + index +
			MGS00_GROUND_TRACE_HISTORY ) % MGS00_GROUND_TRACE_HISTORY ;
		sample = &history[ slot ] ;
		fprintf( stream,
			"[ground-history] frame=%u action=%d time=%d "
			"world=(%.7g,%.7g,%.7g) ground=(%.7g,%.7g) "
			"root=(%p,%p,%p; %.7g,%.7g,%.7g -> %.7g,%.7g,%.7g; "
			"hit=%.7g,%.7g,%.7g) "
			"left=(%p,%p,%p; %.7g,%.7g,%.7g -> %.7g,%.7g,%.7g; "
			"hit=%.7g,%.7g,%.7g) "
			"right=(%p,%p,%p; %.7g,%.7g,%.7g -> %.7g,%.7g,%.7g; "
			"hit=%.7g,%.7g,%.7g)\n",
			sample->frame, sample->action, sample->actionTime,
			sample->world.vx, sample->world.vy, sample->world.vz,
			sample->groundDistanceRaw, sample->groundDistance,
			( void * )sample->ray[ 0 ].node,
			( void * )sample->ray[ 0 ].owner,
			( void * )sample->ray[ 0 ].poly,
			sample->ray[ 0 ].start.vx, sample->ray[ 0 ].start.vy,
			sample->ray[ 0 ].start.vz, sample->ray[ 0 ].end.vx,
			sample->ray[ 0 ].end.vy, sample->ray[ 0 ].end.vz,
			sample->ray[ 0 ].hit.vx, sample->ray[ 0 ].hit.vy,
			sample->ray[ 0 ].hit.vz,
			( void * )sample->ray[ 1 ].node,
			( void * )sample->ray[ 1 ].owner,
			( void * )sample->ray[ 1 ].poly,
			sample->ray[ 1 ].start.vx, sample->ray[ 1 ].start.vy,
			sample->ray[ 1 ].start.vz, sample->ray[ 1 ].end.vx,
			sample->ray[ 1 ].end.vy, sample->ray[ 1 ].end.vz,
			sample->ray[ 1 ].hit.vx, sample->ray[ 1 ].hit.vy,
			sample->ray[ 1 ].hit.vz,
			( void * )sample->ray[ 2 ].node,
			( void * )sample->ray[ 2 ].owner,
			( void * )sample->ray[ 2 ].poly,
			sample->ray[ 2 ].start.vx, sample->ray[ 2 ].start.vy,
			sample->ray[ 2 ].start.vz, sample->ray[ 2 ].end.vx,
			sample->ray[ 2 ].end.vy, sample->ray[ 2 ].end.vz,
			sample->ray[ 2 ].hit.vx, sample->ray[ 2 ].hit.vy,
			sample->ray[ 2 ].hit.vz ) ;
	}

	fprintf( stream,
		"[fall] frame=%u event=surface-gap cause=%s action=%d time=%d "
		"flags=%08x grounded=%u latch=%u blocked=%u locks=(%u,%u) "
		"vertical=(%08x,%.7g,%.7g) ground=(%.7g,%.7g) contacts=%u "
		"world=(%.7g,%.7g,%.7g,%.7g) previous=(%.7g,%.7g,%.7g) "
		"up=(%.7g,%.7g,%.7g,%.7g) root=%.7g ray=%.7g "
		"line0=(%.7g,%.7g,%.7g,%.7g) line1=(%.7g,%.7g,%.7g,%.7g) "
		"root-node=%p root-hit=(%.7g,%.7g,%.7g,%.7g) "
		"rig-nodes=(%p,%p) last-stable=(frame=%u action=%d "
		"world=%.7g,%.7g,%.7g,%.7g)\n",
		ACT_FrameCount, ray[ 0 ].node == NULL ? "ray-miss" : "distant-hit",
		character->currentAction, character->actionTime,
		character->flags, character->grounded, character->groundLatch,
		character->groundBlocked, character->groundLockA,
		character->groundLockB, character->verticalState,
		character->initialVerticalSpeed, character->verticalSpeed,
		character->groundDistanceRaw,
		character->groundDistance, character->collisionCount,
		world->vx, world->vy, world->vz, world->vw,
		character->previousPosition.vx, character->previousPosition.vy,
		character->previousPosition.vz,
		character->worldMatrix.m[ 1 ][ 0 ],
		character->worldMatrix.m[ 1 ][ 1 ],
		character->worldMatrix.m[ 1 ][ 2 ],
		character->worldMatrix.m[ 1 ][ 3 ], rootHeight, rayHeight,
		ray[ 0 ].start.vx, ray[ 0 ].start.vy, ray[ 0 ].start.vz,
		ray[ 0 ].start.vw, ray[ 0 ].end.vx, ray[ 0 ].end.vy,
		ray[ 0 ].end.vz, ray[ 0 ].end.vw,
		( void const * )ray[ 0 ].node,
		ray[ 0 ].node != NULL ? ray[ 0 ].hit.vx : 0.0F,
		ray[ 0 ].node != NULL ? ray[ 0 ].hit.vy : 0.0F,
		ray[ 0 ].node != NULL ? ray[ 0 ].hit.vz : 0.0F,
		ray[ 0 ].node != NULL ? ray[ 0 ].hit.vw : 0.0F,
		( void const * )character->footGroundNode0,
		( void const * )character->footGroundNode1,
		lastStableFrame, lastStableAction,
		lastStablePosition.vx, lastStablePosition.vy,
		lastStablePosition.vz, lastStablePosition.vw ) ;
	fflush( stream ) ;
	missing = 1 ;
}

static MGS00_COLLISION_HIT *collision_radius_find_furthest(
	MGS00_COLLISION_HIT *hits )
{
	MGS00_COLLISION_HIT *furthest ;
	int index ;

	furthest = hits ;
	for( index = 1 ; index < MGS00_COLLISION_MAX_HITS ; index++ ){
		if( furthest->distance < hits[ index ].distance ){
			furthest = &hits[ index ] ;
		}
	}
	return furthest ;
}

static void collision_radius_store_bbox(
	MGS00_COLLISION_BBOX const *bbox )
{
	MGS00_COLLISION_BBOX *scratchBBox ;

	scratchBBox = &MGS00_CollisionWorkspace.bbox ;
	*scratchBBox = *bbox ;
}

static void collision_radius_add_hit(
	MGS00_COLLISION_HIT const *candidate )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_HIT *hits, *furthest ;

	state = &MGS00_CollisionWorkspace.state ;
	hits = MGS00_CollisionWorkspace.hits ;
	if( state->count < MGS00_COLLISION_MAX_HITS ){
		hits[ state->count++ ] = *candidate ;
		return ;
	}
	furthest = collision_radius_find_furthest( hits ) ;
	if( candidate->distance < furthest->distance ){
		*furthest = *candidate ;
	}
}

static int collision_radius_bbox_overlaps(
	MGS00_COLLISION_BBOX const *bbox,
	FVECTOR const *minimum, FVECTOR const *maximum )
{
	return minimum->vx <= bbox->max.vx && bbox->min.vx <= maximum->vx &&
		minimum->vz <= bbox->max.vz && bbox->min.vz <= maximum->vz &&
		minimum->vy <= bbox->max.vy && bbox->min.vy <= maximum->vy ;
}

static void collision_radius_make_bbox( MGS00_COLLISION_BBOX *bbox,
	MGS00_COLLISION_QUERY const *query )
{
	float radius ;

	radius = query->radius ;
	bbox->min.vx = query->position.vx - radius ;
	bbox->min.vy = query->position.vy - radius ;
	bbox->min.vz = query->position.vz - radius ;
	bbox->min.vw = query->position.vw - radius ;
	bbox->max.vx = query->position.vx + radius ;
	bbox->max.vy = query->position.vy + radius ;
	bbox->max.vz = query->position.vz + radius ;
	bbox->max.vw = query->position.vw + radius ;
}

static void collision_radius_test_poly_list( COL_HAZNODE *node,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_BBOX *bbox ;
	MGS00_COLLISION_HIT *candidate ;
	COL_POLY *poly ;
	int count ;

	state = &MGS00_CollisionWorkspace.state ;
	bbox = &MGS00_CollisionWorkspace.bbox ;
	candidate = &MGS00_CollisionWorkspace.candidate ;
	count = node->n_ptree ;
	poly = node->ptree ;
	while( count > 0 ){
		if( MGS00_CollisionPolyBBoxOverlaps( poly, bbox ) &&
		    MGS00_CollisionMakeHit( poly, state->query,
		    candidate, mask ) ){
			collision_radius_add_hit( candidate ) ;
		}
		count-- ;
		poly++ ;
	}
}

static void collision_radius_test_node( COL_HAZNODE *node,
	u_int mask )
{
	MGS00_COLLISION_BBOX *bbox ;

	if( node->child_b != NULL ){
		collision_radius_test_node( node->child_b, mask ) ;
	}
	if( node->flags2 & COL_NODE_DISABLED ) return ;
	bbox = &MGS00_CollisionWorkspace.bbox ;
	if( !collision_radius_bbox_overlaps( bbox, &node->bbox_min,
	    &node->bbox_max ) ) return ;
	if( node->ptree != NULL ){
		if( node->mask & mask ) return ;
		collision_radius_test_poly_list( node, mask ) ;
	}
	if( node->child_a != NULL ){
		collision_radius_test_node( node->child_a, mask ) ;
	}
}

static void collision_radius_test_octree( HZD_DEFAULT_NODE *root,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_BBOX *bbox ;
	MGS00_COLLISION_HIT *candidate ;
	COL_PLANE_MGR *node ;
	COL_OCTPOLY *poly ;

	state = &MGS00_CollisionWorkspace.state ;
	bbox = &MGS00_CollisionWorkspace.bbox ;
	candidate = &MGS00_CollisionWorkspace.candidate ;
	for( node = root->head ; node != NULL ; node = node->active_next ){
		if( node->state & COL_OCTNODE_EMPTY ) continue ;
		if( !( node->bmin[ 1 ] <= bbox->max.vy &&
		    bbox->min.vy <= node->bmax[ 1 ] &&
		    node->bmin[ 0 ] <= bbox->max.vx &&
		    bbox->min.vx <= node->bmax[ 0 ] &&
		    node->bmin[ 2 ] <= bbox->max.vz &&
		    bbox->min.vz <= node->bmax[ 2 ] ) ) continue ;
		for( poly = node->head ; poly != NULL ; poly = poly->next ){
			if( poly->local.mask & mask ) continue ;
			state->octPoly = poly ;
			if( MGS00_CollisionMakeHit( &poly->local, state->query,
			    candidate, mask ) ){
				collision_radius_add_hit( candidate ) ;
			}
		}
	}
}

static int collision_radius_grid_index( float value, float minimum,
	float inverseSize )
{
	return ( int )( ( value - minimum ) * inverseSize ) ;
}

static void collision_radius_test_grid( u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_BBOX *bbox ;
	MGS00_COLLISION_HIT *hits, *candidate ;
	HZD_HDR *grid ;
	COL_HAZNODE *node ;
	COL_POLY *poly ;
	u_short const **cells ;
	u_char *visited ;
	u_short const *indices ;
	u_short header ;
	int gridIndex, cellCount, volume ;
	int minX, minY, minZ, maxX, maxY, maxZ ;
	int x, y, z, i, j, count, moverCount, moverIndex ;
	int duplicate ;

	state = &MGS00_CollisionWorkspace.state ;
	bbox = &MGS00_CollisionWorkspace.bbox ;
	hits = MGS00_CollisionWorkspace.hits ;
	candidate = &MGS00_CollisionWorkspace.candidate ;
	cells = MGS00_CollisionWorkspace.cells ;
	visited = MGS00_CollisionWorkspace.visited ;
	for( gridIndex = HZD_CurrentHdrCache->count - 1 ;
	     gridIndex >= 0 ; gridIndex-- ){
		grid = HZD_CurrentHdrCache->headers[ gridIndex ] ;
		memset( visited, 0, MGS00_COLLISION_VISITED_SIZE ) ;
		cellCount = 0 ;
		if( grid->bounds_min[ 1 ] <= bbox->max.vy &&
		    bbox->min.vy <= grid->bounds_max[ 1 ] &&
		    grid->bounds_min[ 0 ] <= bbox->max.vx &&
		    bbox->min.vx <= grid->bounds_max[ 0 ] &&
		    grid->bounds_min[ 2 ] <= bbox->max.vz &&
		    bbox->min.vz <= grid->bounds_max[ 2 ] ){
			minX = collision_radius_grid_index( bbox->min.vx,
				grid->bounds_min[ 0 ], grid->cell_size_x ) ;
			maxX = collision_radius_grid_index( bbox->max.vx,
				grid->bounds_min[ 0 ], grid->cell_size_x ) ;
			minY = collision_radius_grid_index( bbox->min.vy,
				grid->bounds_min[ 1 ], grid->cell_size_y ) ;
			maxY = collision_radius_grid_index( bbox->max.vy,
				grid->bounds_min[ 1 ], grid->cell_size_y ) ;
			minZ = collision_radius_grid_index( bbox->min.vz,
				grid->bounds_min[ 2 ], grid->cell_size_z ) ;
			maxZ = collision_radius_grid_index( bbox->max.vz,
				grid->bounds_min[ 2 ], grid->cell_size_z ) ;
			if( minX < 0 ) minX = 0 ;
			if( maxX >= grid->grid_dim_x ) maxX = grid->grid_dim_x - 1 ;
			if( minY < 0 ) minY = 0 ;
			if( maxY >= grid->grid_dim_y ) maxY = grid->grid_dim_y - 1 ;
			if( minZ < 0 ) minZ = 0 ;
			if( maxZ >= grid->grid_dim_z ) maxZ = grid->grid_dim_z - 1 ;
			volume = ( maxX - minX + 1 ) * ( maxY - minY + 1 ) *
				( maxZ - minZ + 1 ) ;
			for( z = minZ ; z <= maxZ &&
			     cellCount < MGS00_COLLISION_MAX_CELLS ; z++ ){
				for( y = minY ; y <= maxY &&
				     cellCount < MGS00_COLLISION_MAX_CELLS ; y++ ){
					for( x = minX ; x <= maxX &&
					     cellCount < MGS00_COLLISION_MAX_CELLS ; x++ ){
						cells[ cellCount++ ] = HZD_GridCell( grid, x, y, z ) ;
					}
				}
			}
			cellCount = volume < MGS00_COLLISION_MAX_CELLS ?
				volume : MGS00_COLLISION_MAX_CELLS ;
		}
		for( i = 0 ; i < cellCount ; i++ ){
			indices = cells[ i ] ;
			if( indices == NULL ) continue ;
			header = *indices++ ;
			count = header & 0x7fff ;
			for( j = 0 ; j < count ; j++, indices++ ){
				poly = grid->index_a + ( short )*indices ;
				if( poly->mask & mask ) continue ;
				duplicate = 0 ;
				for( x = 0 ; x < state->count ; x++ ){
					if( hits[ x ].polygon == poly ){
						duplicate = 1 ;
						break ;
					}
				}
				if( !duplicate && MGS00_CollisionMakeHit( poly,
				    state->query, candidate, mask ) ){
					collision_radius_add_hit( candidate ) ;
				}
			}
			if( ( header & 0x8000 ) == 0 ) continue ;
			moverCount = ( short )*indices ;
			while( moverCount > 0 ){
				indices++ ;
				moverIndex = ( short )*indices ;
				node = grid->planes + moverIndex ;
				if( ( node->flags2 & COL_NODE_DISABLED ) == 0 &&
				    visited[ moverIndex ] == 0 ){
					visited[ moverIndex ] = 1 ;
					poly = node->ptree ;
					for( count = node->n_ptree ; count > 0 ;
					     count--, poly++ ){
						if( ( poly->mask & mask ) == 0 &&
						    MGS00_CollisionMakeHit( poly,
						    state->query, candidate, mask ) ){
							collision_radius_add_hit( candidate ) ;
						}
					}
				}
				moverCount-- ;
			}
		}
	}
}

static void collision_radius_transform_query( MGS00_COLLISION_QUERY *out,
	MGS00_COLLISION_QUERY const *query, COL_MOVER const *mover )
{
	float x, y, z ;

	out->radius = query->radius ;
	x = query->position.vx ;
	y = query->position.vy ;
	z = query->position.vz ;
	out->position.vx = x * mover->inverse.row[ 0 ].vx + y * mover->inverse.row[ 1 ].vx +
		z * mover->inverse.row[ 2 ].vx + mover->inverse.row[ 3 ].vx ;
	out->position.vy = x * mover->inverse.row[ 0 ].vy + y * mover->inverse.row[ 1 ].vy +
		z * mover->inverse.row[ 2 ].vy + mover->inverse.row[ 3 ].vy ;
	out->position.vz = x * mover->inverse.row[ 0 ].vz + y * mover->inverse.row[ 1 ].vz +
		z * mover->inverse.row[ 2 ].vz + mover->inverse.row[ 3 ].vz ;
	out->position.vw = mover->inverse.row[ 3 ].vw ;
}

static int collision_radius_query( MGS00_COLLISION_QUERY *query,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_QUERY *localQuery ;
	MGS00_COLLISION_BBOX bbox ;
	HZD_TRAP_POOL *manager ;
	COL_MOVER *mover ;
	u_int moverType ;
	int index ;

	state = &MGS00_CollisionWorkspace.state ;
	localQuery = &MGS00_CollisionWorkspace.localQuery.sphere ;
	mask |= MGS00_COLLISION_QUERY_MASK ;
	MGS00_CollisionPublishResults( 2 ) ;
	state->count = 0 ;
	state->mask = mask ;
	state->resultFlags = 0 ;
	state->query = query ;
	state->segmentQuery = NULL ;
	state->baseQuery = query ;
	state->secondaryQuery = NULL ;
	state->mover = NULL ;
	state->octPoly = NULL ;
	state->segmentPushMode = 1 ;
	memset( MGS00_CollisionWorkspace.cache,
		0, 0x80 ) ;
	collision_radius_make_bbox( &bbox, query ) ;
	collision_radius_store_bbox( &bbox ) ;
	collision_radius_test_grid( mask ) ;
	collision_radius_test_octree( HZD_CurrentListNode, mask ) ;

	manager = HZD_CurrentTrapManager ;
	if( manager->instanceCount != 0 ){
		for( index = manager->instanceCount - 1 ; index >= 0 ; index-- ){
			mover = manager->index[ index ] ;
			if( mover->transformFlags & COL_MOVER_DISABLED ) continue ;
			state->mover = mover ;
			moverType = mover->transformFlags & COL_MOVER_TYPE_MASK ;
			if( moverType == COL_MOVER_TYPE_TRANSLATE ){
				localQuery->radius = query->radius ;
				localQuery->position.vx = mover->inverse.row[ 3 ].vx +
					query->position.vx ;
				localQuery->position.vy = mover->inverse.row[ 3 ].vy +
					query->position.vy ;
				localQuery->position.vz = mover->inverse.row[ 3 ].vz +
					query->position.vz ;
				localQuery->position.vw = 1.0F ;
				state->query = localQuery ;
			}else if( moverType < 3 ){
				if( moverType == COL_MOVER_TYPE_IDENTITY ){
					state->query = query ;
				}
			}else if( moverType == COL_MOVER_TYPE_MATRIX ){
				collision_radius_transform_query( localQuery,
					query, mover ) ;
				state->query = localQuery ;
			}
			collision_radius_make_bbox( &bbox, state->query ) ;
			collision_radius_store_bbox( &bbox ) ;
			collision_radius_test_node( mover->root, mask ) ;
		}
	}
	state->query = query ;
	return state->count ;
}

int MGS00_CollisionTestRadius( MGS00_COLLISION_QUERY *query,
	u_int mask )
{
	return collision_radius_query( query, mask ) ;
}

static float collision_swept_dot( FVECTOR const *a,
	FVECTOR const *b )
{
	return a->vx * b->vx + a->vy * b->vy + a->vz * b->vz ;
}

static float collision_swept_cosine( FVECTOR const *a,
	FVECTOR const *b )
{
	float aLengthSq, bLengthSq ;

	aLengthSq = vector_length_sq( a ) ;
	bLengthSq = vector_length_sq( b ) ;
	if( ( aLengthSq < bLengthSq ? aLengthSq : bLengthSq ) >=
	    MGS00_COLLISION_VECTOR_EPSILON ){
		return collision_swept_dot( a, b ) /
			MGS00_SQRTF( aLengthSq * bLengthSq ) ;
	}
	return 1.0F ;
}

static void collision_swept_zero( FVECTOR *vector )
{
	vector->vx = 0.0F ;
	vector->vy = 0.0F ;
	vector->vz = 0.0F ;
	vector->vw = 1.0F ;
}

static float collision_swept_closest_point( FVECTOR const *point,
	FVECTOR const *segmentStart, FVECTOR const *segmentEnd,
	MGS00_COLLISION_HIT *hit )
{
	FVECTOR axis, relative ;
	float along ;

	sub_vector( &axis, segmentEnd, segmentStart ) ;
	sub_vector( &relative, point, segmentStart ) ;
	along = collision_swept_dot( &relative, &axis ) /
		collision_swept_dot( &axis, &axis ) ;
	hit->point.vx = segmentStart->vx + axis.vx * along ;
	hit->point.vy = segmentStart->vy + axis.vy * along ;
	hit->point.vz = segmentStart->vz + axis.vz * along ;
	hit->point.vw = 1.0F ;
	sub_vector( &relative, &hit->point, point ) ;
	hit->distance = MGS00_SQRTF( vector_length_sq( &relative ) ) ;
	return along ;
}

static float collision_swept_closest_segments(
	MGS00_COLLISION_SEGMENT_QUERY const *query,
	FVECTOR const *edgeStart, FVECTOR const *edgeEnd,
	MGS00_COLLISION_HIT *hit )
{
	FVECTOR *motion ;
	FVECTOR edge, relative, edgePoint, motionPoint ;
	float motionLengthSq, edgeLengthSq, cross ;
	float relativeMotion, relativeEdge, divisor ;
	float motionAlong, edgeAlong, firstAlong, secondAlong ;

	motion = &MGS00_CollisionWorkspace.segmentDelta ;
	sub_vector( &edge, edgeEnd, edgeStart ) ;
	sub_vector( &relative, &query->end, edgeStart ) ;
	motionLengthSq = collision_swept_dot( motion, motion ) ;
	edgeLengthSq = collision_swept_dot( &edge, &edge ) ;
	cross = collision_swept_dot( motion, &edge ) ;
	relativeMotion = collision_swept_dot( &relative, motion ) ;
	relativeEdge = collision_swept_dot( &relative, &edge ) ;
	divisor = cross * cross - motionLengthSq * edgeLengthSq ;
	if( divisor != 0.0F ){
		motionAlong = ( relativeMotion * edgeLengthSq -
			relativeEdge * cross ) / divisor ;
		if( motionAlong < 0.0F ){
			hit->type = 1 ;
			return collision_swept_closest_point( &query->end,
				edgeStart, edgeEnd, hit ) ;
		}
		if( motionAlong > 1.0F ){
			hit->type = 2 ;
			return collision_swept_closest_point( &query->start,
				edgeStart, edgeEnd, hit ) ;
		}
		edgeAlong = ( relativeMotion * cross -
			relativeEdge * motionLengthSq ) / divisor ;
		edgePoint.vx = edgeStart->vx + edge.vx * edgeAlong ;
		edgePoint.vy = edgeStart->vy + edge.vy * edgeAlong ;
		edgePoint.vz = edgeStart->vz + edge.vz * edgeAlong ;
		edgePoint.vw = 1.0F ;
		motionPoint.vx = query->end.vx + motion->vx * motionAlong ;
		motionPoint.vy = query->end.vy + motion->vy * motionAlong ;
		motionPoint.vz = query->end.vz + motion->vz * motionAlong ;
		motionPoint.vw = 1.0F ;
		hit->point = edgePoint ;
		sub_vector( &relative, &edgePoint, &motionPoint ) ;
		hit->distance = MGS00_SQRTF( vector_length_sq( &relative ) ) ;
		hit->type = 3 ;
		return edgeAlong ;
	}

	firstAlong = collision_swept_closest_point( &query->end,
		edgeStart, edgeEnd, hit ) ;
	if( firstAlong < 0.0F ){
		secondAlong = collision_swept_closest_point( &query->start,
			edgeStart, edgeEnd, hit ) ;
		if( secondAlong <= firstAlong ){
			hit->type = 1 ;
			return firstAlong ;
		}
		if( secondAlong < 0.0F ){
			hit->point = *edgeStart ;
			hit->type = 3 ;
			return 0.0F ;
		}
	}else{
		if( firstAlong <= 1.0F ){
			hit->type = 1 ;
			return firstAlong ;
		}
		secondAlong = collision_swept_closest_point( &query->start,
			edgeStart, edgeEnd, hit ) ;
		if( firstAlong <= secondAlong ){
			hit->type = 1 ;
			return firstAlong ;
		}
		if( secondAlong > 1.0F ){
			hit->type = 2 ;
			return secondAlong ;
		}
		hit->point = *edgeEnd ;
		hit->type = 3 ;
		return 1.0F ;
	}
	hit->type = 2 ;
	return collision_swept_closest_point( &query->start,
		edgeStart, edgeEnd, hit ) ;
}

static void collision_swept_closest_vertex(
	MGS00_COLLISION_SEGMENT_QUERY const *query, FVECTOR const *vertex,
	MGS00_COLLISION_HIT *hit )
{
	FVECTOR difference ;
	float along ;

	along = collision_swept_closest_point( vertex, &query->end,
		&query->start, hit ) ;
	hit->point = *vertex ;
	if( along < 0.0F ){
		sub_vector( &difference, &query->end, vertex ) ;
		hit->distance = MGS00_SQRTF( vector_length_sq( &difference ) ) ;
		hit->type = 1 ;
	}else if( along > 1.0F ){
		sub_vector( &difference, &query->start, vertex ) ;
		hit->distance = MGS00_SQRTF( vector_length_sq( &difference ) ) ;
		hit->type = 2 ;
	}else{
		hit->type = 3 ;
	}
}

static void collision_swept_transform_vector( FVECTOR *out,
	FVECTOR const *vector, COL_MOVER const *mover )
{
	float x, y, z ;

	x = vector->vx ;
	y = vector->vy ;
	z = vector->vz ;
	out->vx = x * mover->world.row[ 0 ].vx + y * mover->world.row[ 1 ].vx +
		z * mover->world.row[ 2 ].vx ;
	out->vy = x * mover->world.row[ 0 ].vy + y * mover->world.row[ 1 ].vy +
		z * mover->world.row[ 2 ].vy ;
	out->vz = x * mover->world.row[ 0 ].vz + y * mover->world.row[ 1 ].vz +
		z * mover->world.row[ 2 ].vz ;
	out->vw = mover->world.row[ 0 ].vw ;
}

static void collision_swept_transform_point( FVECTOR *out,
	FVECTOR const *point, COL_MOVER const *mover )
{
	float x, y, z ;

	x = point->vx ;
	y = point->vy ;
	z = point->vz ;
	out->vx = x * mover->world.row[ 0 ].vx + y * mover->world.row[ 1 ].vx +
		z * mover->world.row[ 2 ].vx + mover->world.row[ 3 ].vx ;
	out->vy = x * mover->world.row[ 0 ].vy + y * mover->world.row[ 1 ].vy +
		z * mover->world.row[ 2 ].vy + mover->world.row[ 3 ].vy ;
	out->vz = x * mover->world.row[ 0 ].vz + y * mover->world.row[ 1 ].vz +
		z * mover->world.row[ 2 ].vz + mover->world.row[ 3 ].vz ;
	out->vw = mover->world.row[ 3 ].vw ;
}

static void collision_swept_finish_hit(
	MGS00_COLLISION_SEGMENT_QUERY const *query,
	MGS00_COLLISION_HIT *hit )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_HIT nearest ;
	FVECTOR *sweepPoint ;
	COL_POLY *poly ;
	COL_MOVER *mover ;
	FVECTOR *motion, *reference ;
	FVECTOR projected, difference, scaled, farPoint, planePoint ;
	float distance, length, projection, farProjection, amount ;
	u_int moverType ;
	int pushReady ;

	state = &MGS00_CollisionWorkspace.state ;
	motion = &MGS00_CollisionWorkspace.segmentDelta ;
	sweepPoint = &MGS00_CollisionWorkspace.sweepPoint ;
	poly = ( COL_POLY * )hit->polygon ;
	reference = NULL ;
	distance = hit->distance ;
	pushReady = 0 ;
	switch( hit->type & 3 ){
	case 1:
		reference = ( FVECTOR * )&query->end ;
		break ;
	case 2:
		reference = ( FVECTOR * )&query->start ;
		break ;
	case 3:
		if( hit->type & 0x10 ){
			if( ( MGS00_CollisionWorkspace.sweepMask &
			    MGS00_COLLISION_DOUBLE_SIDED ) == 0 ){
				sub_vector( &difference, sweepPoint,
					&query->start ) ;
				projection = collision_swept_dot( &difference,
					&poly->normal ) ;
				if( projection >= 0.0F ){
					projection += query->radius ;
				}else{
					projection -= query->radius ;
				}
				scale_vector( &hit->push, &poly->normal,
					projection ) ;
				hit->push.vw = 0.0F ;
			}else{
				length = MGS00_SQRTF( vector_length_sq( motion ) ) ;
				if( length < MGS00_COLLISION_PLANE_EPSILON ){
					length = 1.0F ;
					difference.vx = 1.0F ;
					difference.vy = 0.0F ;
					difference.vz = 0.0F ;
					difference.vw = 1.0F ;
				}else{
					difference = *motion ;
				}
				scale_vector( &difference, &difference,
					query->radius / length ) ;
				difference.vx += query->start.vx - hit->point.vx ;
				difference.vy += query->start.vy - hit->point.vy ;
				difference.vz += query->start.vz - hit->point.vz ;
				scale_vector( &hit->push, &difference, -1.0F ) ;
			}
			pushReady = 1 ;
			break ;
		}
		if( state->segmentPushMode != 1 ){
			collision_swept_closest_point( &hit->point, &query->end,
				&query->start, &nearest ) ;
			sub_vector( &hit->push, &nearest.point, &hit->point ) ;
			scale_vector( &hit->push, &hit->push,
				query->radius / nearest.distance - 1.0F ) ;
			if( ( MGS00_CollisionWorkspace.sweepMask &
			    MGS00_COLLISION_DOUBLE_SIDED ) != 0 ){
				collision_swept_zero( &hit->push ) ;
				hit->distance = MGS00_COLLISION_SWEEP_SKIP_DISTANCE ;
				return ;
			}
			pushReady = 1 ;
			break ;
		}
		sub_vector( &difference, &hit->point, &query->end ) ;
		amount = collision_swept_dot( motion, &difference ) /
			collision_swept_dot( motion, motion ) ;
		projected.vx = query->end.vx + motion->vx * amount ;
		projected.vy = query->end.vy + motion->vy * amount ;
		projected.vz = query->end.vz + motion->vz * amount ;
		projected.vw = query->end.vw + motion->vw * amount ;
		reference = &projected ;
		break ;
	default:
		break ;
	}

	if( !pushReady ){
		if( distance == 0.0F ){
			collision_swept_zero( &hit->push ) ;
		}else if( ( MGS00_CollisionWorkspace.sweepMask &
		    MGS00_COLLISION_DOUBLE_SIDED ) != 0 &&
		    ( hit->type & 3 ) == 2 && vector_length_sq( motion ) != 0.0F ){
			if( ( hit->type & 0x10 ) == 0 ){
				scale_vector( &hit->push, motion,
					( distance - query->radius ) /
					MGS00_SQRTF( vector_length_sq( motion ) ) ) ;
				hit->push.vw = 0.0F ;
			}else{
				sub_vector( &difference, &hit->point, reference ) ;
				scale_vector( &scaled, &difference,
					query->radius / distance ) ;
				projected.vx = reference->vx + scaled.vx ;
				projected.vy = reference->vy + scaled.vy ;
				projected.vz = reference->vz + scaled.vz ;
				projected.vw = reference->vw + scaled.vw ;
				scale_vector( &difference, &scaled, -1.0F ) ;
				scale_vector( &farPoint, motion,
					MGS00_COLLISION_SWEEP_LONG_STEP ) ;
				farPoint.vx += projected.vx ;
				farPoint.vy += projected.vy ;
				farPoint.vz += projected.vz ;
				sub_vector( &planePoint, &poly->vertices[ 0 ],
					&projected ) ;
				projection = collision_swept_dot( &poly->normal,
					&planePoint ) ;
				sub_vector( &planePoint, &poly->vertices[ 0 ],
					&farPoint ) ;
				farProjection = collision_swept_dot( &poly->normal,
					&planePoint ) ;
				if( projection * farProjection > 0.0F ){
					collision_swept_zero( &hit->push ) ;
					hit->distance = MGS00_COLLISION_SWEEP_SKIP_DISTANCE ;
					return ;
				}
				amount = MGS00_FABSF( projection ) /
					( MGS00_FABSF( projection ) +
					MGS00_FABSF( farProjection ) ) ;
				scale_vector( &planePoint, motion,
					MGS00_COLLISION_SWEEP_LONG_STEP * amount ) ;
				hit->push.vx = projected.vx + planePoint.vx +
					difference.vx - reference->vx ;
				hit->push.vy = projected.vy + planePoint.vy +
					difference.vy - reference->vy ;
				hit->push.vz = projected.vz + planePoint.vz +
					difference.vz - reference->vz ;
				hit->push.vw = projected.vw + planePoint.vw +
					difference.vw - reference->vw ;
			}
		}else{
			sub_vector( &hit->push, &hit->point, reference ) ;
			scale_vector( &hit->push, &hit->push,
				1.0F - query->radius / distance ) ;
		}
	}

	sub_vector( &difference, &hit->point, &query->end ) ;
	hit->distance = vector_length_sq( &difference ) ;
	hit->normal = poly->normal ;
	mover = state->mover ;
	if( mover != NULL ){
		moverType = mover->transformFlags & COL_MOVER_TYPE_MASK ;
		if( moverType == COL_MOVER_TYPE_MATRIX ){
			collision_swept_transform_vector( &hit->push,
				&hit->push, mover ) ;
			collision_swept_transform_vector( &hit->normal,
				&hit->normal, mover ) ;
		}else if( moverType != COL_MOVER_TYPE_TRANSLATE ){
			return ;
		}
		collision_swept_transform_point( &hit->point,
			&hit->point, mover ) ;
	}
}

static int collision_swept_test_poly( COL_POLY *poly,
	MGS00_COLLISION_SEGMENT_QUERY *query, MGS00_COLLISION_HIT *hit,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	FVECTOR *vertices, *motion, *sweepPoint ;
	FVECTOR difference, projectedEnd, projectedStart ;
	float endDistance, startDistance, edgeAlong ;
	float radius ;
	int inside, edgeIndex, nextIndex, followingIndex, vertexCount ;

	state = &MGS00_CollisionWorkspace.state ;
	vertices = MGS00_CollisionWorkspace.polygonVertices ;
	motion = &MGS00_CollisionWorkspace.segmentDelta ;
	sweepPoint = &MGS00_CollisionWorkspace.sweepPoint ;
	radius = query->radius ;
	vertices[ 0 ] = poly->vertices[ 0 ] ;
	if( ( mask & MGS00_COLLISION_DOUBLE_SIDED ) == 0 ){
		sub_vector( &difference, &query->end, &vertices[ 0 ] ) ;
		if( collision_swept_dot( &difference,
		    &poly->normal ) < 0.0F ){
			MGS00_CollisionWorkspace.sweepMask = mask ;
			return 0 ;
		}
	}

	sub_vector( &difference, &vertices[ 0 ], &query->end ) ;
	endDistance = collision_swept_dot( &difference,
		&poly->normal ) ;
	scale_vector( &projectedEnd, &poly->normal, endDistance ) ;
	projectedEnd.vx += query->end.vx ;
	projectedEnd.vy += query->end.vy ;
	projectedEnd.vz += query->end.vz ;
	projectedEnd.vw = 1.0F ;
	sub_vector( &difference, &vertices[ 0 ], &query->start ) ;
	startDistance = collision_swept_dot( &difference,
		&poly->normal ) ;
	scale_vector( &projectedStart, &poly->normal, startDistance ) ;
	projectedStart.vx += query->start.vx ;
	projectedStart.vy += query->start.vy ;
	projectedStart.vz += query->start.vz ;
	projectedStart.vw = 1.0F ;
	hit->contactDistance = endDistance ;
	hit->planeDistance = startDistance ;
	MGS00_CollisionWorkspace.sweepMask = mask ;

	if( endDistance * startDistance < 0.0F ){
		scale_vector( &hit->point, motion,
			MGS00_FABSF( endDistance ) /
			( MGS00_FABSF( endDistance ) +
			MGS00_FABSF( startDistance ) ) ) ;
		hit->point.vx += query->end.vx ;
		hit->point.vy += query->end.vy ;
		hit->point.vz += query->end.vz ;
		hit->distance = 0.0F ;
		hit->type = 0x13 ;
	}else{
		endDistance = MGS00_FABSF( endDistance ) ;
		startDistance = MGS00_FABSF( startDistance ) ;
		if( endDistance < startDistance ){
			if( radius < endDistance ) return 0 ;
			hit->point = projectedEnd ;
			hit->type = 0x11 ;
			hit->distance = endDistance ;
		}else{
			if( radius < startDistance ) return 0 ;
			hit->point = projectedStart ;
			hit->type = 0x12 ;
			hit->distance = startDistance ;
		}
	}

	*sweepPoint = hit->point ;
	MGS00_CollisionWorkspace.sweepDistance = hit->distance ;
	hit->polygon = poly ;
	hit->owner = state->mover ;
	vertices[ 1 ] = poly->vertices[ 1 ] ;
	vertices[ 2 ] = poly->vertices[ 2 ] ;
	vertices[ 3 ] = poly->vertices[ 3 ] ;
	inside = MGS00_CollisionProjectInside( poly, &hit->point ) ;
	edgeIndex = -inside ;
	if( edgeIndex < 0 ){
		collision_swept_finish_hit( query, hit ) ;
		if( hit->distance != 0.0F ) return 1 ;
		switch( hit->type & 3 ){
		case 1:
			scale_vector( &hit->push, &hit->normal, radius ) ;
			if( mask & MGS00_COLLISION_DOUBLE_SIDED ){
				sub_vector( &difference, &vertices[ 0 ],
					&query->start ) ;
				if( collision_swept_dot( &difference,
				    &poly->normal ) < 0.0F ){
					scale_vector( &hit->push, &hit->push, -1.0F ) ;
				}
			}
			hit->push.vx -= motion->vx ;
			hit->push.vy -= motion->vy ;
			hit->push.vz -= motion->vz ;
			return 1 ;
		case 2:
			scale_vector( &hit->push, &hit->normal, radius ) ;
			if( mask & MGS00_COLLISION_DOUBLE_SIDED ){
				sub_vector( &difference, &query->end,
					&vertices[ 0 ] ) ;
				if( collision_swept_dot( &difference,
				    &poly->normal ) < 0.0F ){
					scale_vector( &hit->push, &hit->push, -1.0F ) ;
				}
			}
			return 1 ;
		default:
			return 1 ;
		}
	}

	vertexCount = ( poly->flags & COL_POLY_TRIANGLE ) ? 3 : 4 ;
	nextIndex = edgeIndex + 1 ;
	if( nextIndex >= vertexCount ) nextIndex = 0 ;
	edgeAlong = collision_swept_closest_segments( query,
		&vertices[ edgeIndex ], &vertices[ nextIndex ], hit ) ;
	if( radius <= hit->distance ) return 0 ;
	if( edgeAlong < 0.0F ){
		collision_swept_closest_vertex( query, &vertices[ edgeIndex ], hit ) ;
		if( hit->distance <= radius ){
			collision_swept_finish_hit( query, hit ) ;
			return 1 ;
		}
		if( edgeIndex != 0 ) return 0 ;
		edgeAlong = collision_swept_closest_segments( query,
			&vertices[ vertexCount - 1 ], &vertices[ 0 ], hit ) ;
		if( radius <= hit->distance || edgeAlong > 1.0F ) return 0 ;
		collision_swept_finish_hit( query, hit ) ;
		return 1 ;
	}
	if( edgeAlong <= 1.0F ){
		collision_swept_finish_hit( query, hit ) ;
		return 1 ;
	}

	collision_swept_closest_vertex( query, &vertices[ nextIndex ], hit ) ;
	if( hit->distance <= radius ){
		collision_swept_finish_hit( query, hit ) ;
		return 1 ;
	}
	if( edgeIndex == vertexCount - 1 ) return 0 ;
	followingIndex = nextIndex + 1 ;
	if( followingIndex >= vertexCount ) followingIndex = 0 ;
	edgeAlong = collision_swept_closest_segments( query,
		&vertices[ nextIndex ], &vertices[ followingIndex ], hit ) ;
	if( radius < hit->distance || edgeAlong < 0.0F ) return 0 ;
	collision_swept_finish_hit( query, hit ) ;
	return 1 ;
}

MGS00_COLLISION_HIT *MGS00_CollisionTestSweptSinglePoly(
	MGS00_COLLISION_SEGMENT_QUERY *query, COL_POLY *poly,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_HIT *hit ;
	FVECTOR *motion ;

	if( poly == NULL ) return NULL ;
	mask |= MGS00_COLLISION_QUERY_MASK ;
	if( poly->flags & mask ) return NULL ;
	state = &MGS00_CollisionWorkspace.state ;
	hit = &MGS00_CollisionWorkspace.singleHit ;
	motion = &MGS00_CollisionWorkspace.segmentDelta ;
	state->count = 0 ;
	state->mask = mask ;
	state->query = NULL ;
	state->segmentQuery = query ;
	state->baseQuery = NULL ;
	state->secondaryQuery = query ;
	sub_vector( motion, &query->start, &query->end ) ;
	if( !collision_swept_test_poly( poly, query, hit, mask ) ) return NULL ;
	return hit ;
}

MGS00_COLLISION_HIT *MGS00_CollisionTestSweptSinglePolyAt(
	float radius, COL_POLY *poly, FVECTOR const *start,
	FVECTOR const *end, u_int mask )
{
	MGS00_COLLISION_SEGMENT_QUERY *query ;

	query = &MGS00_CollisionWorkspace.singleQuery.segment ;
	query->radius = radius ;
	query->start = *start ;
	query->end = *end ;
	return MGS00_CollisionTestSweptSinglePoly( query, poly, mask ) ;
}

static void collision_segment_make_bbox( MGS00_COLLISION_BBOX *bbox,
	MGS00_COLLISION_SEGMENT_QUERY const *query )
{
	float radius ;

	radius = query->radius ;
	bbox->min.vx = ( query->start.vx < query->end.vx ?
		query->start.vx : query->end.vx ) - radius ;
	bbox->min.vy = ( query->start.vy < query->end.vy ?
		query->start.vy : query->end.vy ) - radius ;
	bbox->min.vz = ( query->start.vz < query->end.vz ?
		query->start.vz : query->end.vz ) - radius ;
	bbox->min.vw = 1.0F ;
	bbox->max.vx = ( query->start.vx > query->end.vx ?
		query->start.vx : query->end.vx ) + radius ;
	bbox->max.vy = ( query->start.vy > query->end.vy ?
		query->start.vy : query->end.vy ) + radius ;
	bbox->max.vz = ( query->start.vz > query->end.vz ?
		query->start.vz : query->end.vz ) + radius ;
	bbox->max.vw = 1.0F ;
}

static void collision_segment_test_poly_list( COL_HAZNODE *node,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_BBOX *bbox ;
	MGS00_COLLISION_HIT *candidate ;
	COL_POLY *poly ;
	u_int count ;

	state = &MGS00_CollisionWorkspace.state ;
	bbox = &MGS00_CollisionWorkspace.bbox ;
	candidate = &MGS00_CollisionWorkspace.candidate ;
	count = node->n_ptree ;
	poly = node->ptree ;
	while( count != 0 ){
		if( MGS00_CollisionPolyBBoxOverlaps( poly, bbox ) &&
		    collision_swept_test_poly( poly, state->segmentQuery,
		    candidate, mask ) ){
			collision_radius_add_hit( candidate ) ;
		}
		count-- ;
		poly++ ;
	}
}

static void collision_segment_test_node( COL_HAZNODE *node,
	u_int mask )
{
	MGS00_COLLISION_BBOX *bbox ;

	if( node->child_b != NULL ){
		collision_segment_test_node( node->child_b, mask ) ;
	}
	if( node->flags2 & COL_NODE_DISABLED ) return ;
	bbox = &MGS00_CollisionWorkspace.bbox ;
	if( !collision_radius_bbox_overlaps( bbox, &node->bbox_min,
	    &node->bbox_max ) ) return ;
	if( node->ptree != NULL ){
		if( node->mask & mask ) return ;
		collision_segment_test_poly_list( node, mask ) ;
	}
	if( node->child_a != NULL ){
		collision_segment_test_node( node->child_a, mask ) ;
	}
}

static void collision_segment_test_octree( HZD_DEFAULT_NODE *root,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_BBOX *bbox ;
	MGS00_COLLISION_HIT *candidate ;
	COL_PLANE_MGR *node ;
	COL_OCTPOLY *poly ;

	state = &MGS00_CollisionWorkspace.state ;
	bbox = &MGS00_CollisionWorkspace.bbox ;
	candidate = &MGS00_CollisionWorkspace.candidate ;
	for( node = root->head ; node != NULL ; node = node->active_next ){
		if( node->state & COL_OCTNODE_EMPTY ) continue ;
		if( !( node->bmin[ 1 ] <= bbox->max.vy &&
		    bbox->min.vy <= node->bmax[ 1 ] &&
		    node->bmin[ 0 ] <= bbox->max.vx &&
		    bbox->min.vx <= node->bmax[ 0 ] &&
		    node->bmin[ 2 ] <= bbox->max.vz &&
		    bbox->min.vz <= node->bmax[ 2 ] ) ) continue ;
		for( poly = node->head ; poly != NULL ; poly = poly->next ){
			if( poly->local.mask & mask ) continue ;
			state->octPoly = poly ;
			if( collision_swept_test_poly( &poly->local,
			    state->segmentQuery, candidate, mask ) ){
				collision_radius_add_hit( candidate ) ;
			}
		}
	}
}

static void collision_segment_test_grid( u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_BBOX *bbox ;
	MGS00_COLLISION_HIT *hits, *candidate ;
	HZD_HDR *grid ;
	COL_HAZNODE *node ;
	COL_POLY *poly ;
	u_short const **cells ;
	u_char *visited ;
	u_short const *indices ;
	u_short header ;
	int gridIndex, cellCount, volume ;
	int minX, minY, minZ, maxX, maxY, maxZ ;
	int x, y, z, i, j, count, moverCount, moverIndex ;
	int duplicate ;

	state = &MGS00_CollisionWorkspace.state ;
	bbox = &MGS00_CollisionWorkspace.bbox ;
	hits = MGS00_CollisionWorkspace.hits ;
	candidate = &MGS00_CollisionWorkspace.candidate ;
	cells = MGS00_CollisionWorkspace.cells ;
	visited = MGS00_CollisionWorkspace.visited ;
	for( gridIndex = HZD_CurrentHdrCache->count - 1 ;
	     gridIndex >= 0 ; gridIndex-- ){
		grid = HZD_CurrentHdrCache->headers[ gridIndex ] ;
		memset( visited, 0, MGS00_COLLISION_VISITED_SIZE ) ;
		cellCount = 0 ;
		if( grid->bounds_min[ 1 ] <= bbox->max.vy &&
		    bbox->min.vy <= grid->bounds_max[ 1 ] &&
		    grid->bounds_min[ 0 ] <= bbox->max.vx &&
		    bbox->min.vx <= grid->bounds_max[ 0 ] &&
		    grid->bounds_min[ 2 ] <= bbox->max.vz &&
		    bbox->min.vz <= grid->bounds_max[ 2 ] ){
			minX = collision_radius_grid_index( bbox->min.vx,
				grid->bounds_min[ 0 ], grid->cell_size_x ) ;
			maxX = collision_radius_grid_index( bbox->max.vx,
				grid->bounds_min[ 0 ], grid->cell_size_x ) ;
			minY = collision_radius_grid_index( bbox->min.vy,
				grid->bounds_min[ 1 ], grid->cell_size_y ) ;
			maxY = collision_radius_grid_index( bbox->max.vy,
				grid->bounds_min[ 1 ], grid->cell_size_y ) ;
			minZ = collision_radius_grid_index( bbox->min.vz,
				grid->bounds_min[ 2 ], grid->cell_size_z ) ;
			maxZ = collision_radius_grid_index( bbox->max.vz,
				grid->bounds_min[ 2 ], grid->cell_size_z ) ;
			if( minX < 0 ) minX = 0 ;
			if( maxX >= grid->grid_dim_x ) maxX = grid->grid_dim_x - 1 ;
			if( minY < 0 ) minY = 0 ;
			if( maxY >= grid->grid_dim_y ) maxY = grid->grid_dim_y - 1 ;
			if( minZ < 0 ) minZ = 0 ;
			if( maxZ >= grid->grid_dim_z ) maxZ = grid->grid_dim_z - 1 ;
			volume = ( maxX - minX + 1 ) * ( maxY - minY + 1 ) *
				( maxZ - minZ + 1 ) ;
			for( z = minZ ; z <= maxZ &&
			     cellCount < MGS00_COLLISION_MAX_CELLS ; z++ ){
				for( y = minY ; y <= maxY &&
				     cellCount < MGS00_COLLISION_MAX_CELLS ; y++ ){
					for( x = minX ; x <= maxX &&
					     cellCount < MGS00_COLLISION_MAX_CELLS ; x++ ){
						cells[ cellCount++ ] = HZD_GridCell( grid, x, y, z ) ;
					}
				}
			}
			cellCount = volume < MGS00_COLLISION_MAX_CELLS ?
				volume : MGS00_COLLISION_MAX_CELLS ;
		}
		for( i = 0 ; i < cellCount ; i++ ){
			indices = cells[ i ] ;
			if( indices == NULL ) continue ;
			header = *indices++ ;
			count = header & 0x7fff ;
			for( j = 0 ; j < count ; j++, indices++ ){
				poly = grid->index_a + ( short )*indices ;
				if( poly->mask & mask ) continue ;
				duplicate = 0 ;
				for( x = 0 ; x < state->count ; x++ ){
					if( hits[ x ].polygon == poly ){
						duplicate = 1 ;
						break ;
					}
				}
				if( !duplicate && collision_swept_test_poly( poly,
				    state->segmentQuery, candidate, mask ) ){
					collision_radius_add_hit( candidate ) ;
				}
			}
			if( ( header & 0x8000 ) == 0 ) continue ;
			moverCount = ( short )*indices ;
			while( moverCount > 0 ){
				indices++ ;
				moverIndex = ( short )*indices ;
				node = grid->planes + moverIndex ;
				if( ( node->flags2 & COL_NODE_DISABLED ) == 0 &&
				    visited[ moverIndex ] == 0 ){
					visited[ moverIndex ] = 1 ;
					poly = node->ptree ;
					for( count = node->n_ptree ; count > 0 ;
					     count--, poly++ ){
						if( ( poly->mask & mask ) == 0 &&
						    collision_swept_test_poly( poly,
						    state->segmentQuery, candidate, mask ) ){
							collision_radius_add_hit( candidate ) ;
						}
					}
				}
				moverCount-- ;
			}
		}
	}
}

static int collision_segment_query( MGS00_COLLISION_SEGMENT_QUERY *query,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_SEGMENT_QUERY *localQuery, *activeQuery ;
	MGS00_COLLISION_BBOX bbox ;
	FVECTOR *motion ;
	HZD_TRAP_POOL *manager ;
	COL_MOVER *mover ;
	float lengthSq ;
	float x, y, z ;
	u_int moverType ;
	int index ;

	state = &MGS00_CollisionWorkspace.state ;
	motion = &MGS00_CollisionWorkspace.segmentDelta ;
	localQuery = &MGS00_CollisionWorkspace.localQuery.segment ;
	sub_vector( motion, &query->start, &query->end ) ;
	lengthSq = vector_length_sq( motion ) ;
	if( lengthSq < 0.1F ){
		index = MGS00_CollisionTestRadius(
			&query->sphere, mask ) ;
		state->segmentQuery = query ;
		return index ;
	}

	mask |= MGS00_COLLISION_QUERY_MASK ;
	MGS00_CollisionPublishResults( 3 ) ;
	state->segmentPushMode = 1 ;
	state->mask = mask ;
	state->resultFlags = 0 ;
	state->count = 0 ;
	state->baseQuery = NULL ;
	state->query = NULL ;
	state->mover = NULL ;
	state->octPoly = NULL ;
	MGS00_CollisionWorkspace.segmentLengthSq = lengthSq ;
	state->segmentQuery = query ;
	state->secondaryQuery = query ;
	memset( MGS00_CollisionWorkspace.cache,
		0, 0x80 ) ;
	collision_segment_make_bbox( &bbox, query ) ;
	collision_radius_store_bbox( &bbox ) ;
	collision_segment_test_grid( mask ) ;
	collision_segment_test_octree( HZD_CurrentListNode, mask ) ;

	manager = HZD_CurrentTrapManager ;
	if( manager->instanceCount != 0 ){
		for( index = manager->instanceCount - 1 ; index >= 0 ; index-- ){
			mover = manager->index[ index ] ;
			if( mover->transformFlags & COL_MOVER_DISABLED ) continue ;
			state->mover = mover ;
			activeQuery = state->segmentQuery ;
			moverType = mover->transformFlags & COL_MOVER_TYPE_MASK ;
			if( moverType == COL_MOVER_TYPE_TRANSLATE ){
				localQuery->radius = query->radius ;
				localQuery->start.vx = query->start.vx +
					mover->inverse.row[ 3 ].vx ;
				localQuery->start.vy = query->start.vy +
					mover->inverse.row[ 3 ].vy ;
				localQuery->start.vz = query->start.vz +
					mover->inverse.row[ 3 ].vz ;
				localQuery->start.vw = 1.0F ;
				localQuery->end.vx = query->end.vx +
					mover->inverse.row[ 3 ].vx ;
				localQuery->end.vy = query->end.vy +
					mover->inverse.row[ 3 ].vy ;
				localQuery->end.vz = query->end.vz +
					mover->inverse.row[ 3 ].vz ;
				localQuery->end.vw = 1.0F ;
				activeQuery = localQuery ;
			}else if( moverType == COL_MOVER_TYPE_IDENTITY ){
				activeQuery = query ;
			}else if( moverType == COL_MOVER_TYPE_MATRIX ){
				localQuery->radius = query->radius ;
				x = query->start.vx ;
				y = query->start.vy ;
				z = query->start.vz ;
				localQuery->start.vx = x * mover->inverse.row[ 0 ].vx +
					y * mover->inverse.row[ 1 ].vx + z * mover->inverse.row[ 2 ].vx +
					mover->inverse.row[ 3 ].vx ;
				localQuery->start.vy = x * mover->inverse.row[ 0 ].vy +
					y * mover->inverse.row[ 1 ].vy + z * mover->inverse.row[ 2 ].vy +
					mover->inverse.row[ 3 ].vy ;
				localQuery->start.vz = x * mover->inverse.row[ 0 ].vz +
					y * mover->inverse.row[ 1 ].vz + z * mover->inverse.row[ 2 ].vz +
					mover->inverse.row[ 3 ].vz ;
				localQuery->start.vw = mover->inverse.row[ 3 ].vw ;
				x = query->end.vx ;
				y = query->end.vy ;
				z = query->end.vz ;
				localQuery->end.vx = x * mover->inverse.row[ 0 ].vx +
					y * mover->inverse.row[ 1 ].vx + z * mover->inverse.row[ 2 ].vx +
					mover->inverse.row[ 3 ].vx ;
				localQuery->end.vy = x * mover->inverse.row[ 0 ].vy +
					y * mover->inverse.row[ 1 ].vy + z * mover->inverse.row[ 2 ].vy +
					mover->inverse.row[ 3 ].vy ;
				localQuery->end.vz = x * mover->inverse.row[ 0 ].vz +
					y * mover->inverse.row[ 1 ].vz + z * mover->inverse.row[ 2 ].vz +
					mover->inverse.row[ 3 ].vz ;
				localQuery->end.vw = mover->inverse.row[ 3 ].vw ;
				activeQuery = localQuery ;
			}
			state->segmentQuery = activeQuery ;
			collision_segment_make_bbox( &bbox, activeQuery ) ;
			collision_radius_store_bbox( &bbox ) ;
			collision_segment_test_node( mover->root, mask ) ;
		}
	}
	state->segmentQuery = query ;
	return state->count ;
}

int MGS00_CollisionTestSegment( MGS00_COLLISION_SEGMENT_QUERY *query,
	u_int mask )
{
	return collision_segment_query( query, mask ) ;
}

static void collision_swept_remove_hit( MGS00_COLLISION_HIT *hits,
	int count, int index )
{
	if( index + 1 < count ){
		memmove( &hits[ index ], &hits[ index + 1 ],
			( count - index - 1 ) * sizeof( hits[ 0 ] ) ) ;
	}
}

static void collision_swept_add_poly( COL_POLY *poly,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_HIT *candidate, *hits, *hit, *furthest ;
	float cosine, candidateLengthSq, hitLengthSq ;
	int candidateBarrier, hitBarrier ;
	int count, index, removed ;

	state = &MGS00_CollisionWorkspace.state ;
	candidate = &MGS00_CollisionWorkspace.candidate ;
	hits = MGS00_CollisionWorkspace.hits ;
	if( !collision_swept_test_poly( poly, state->segmentQuery,
	    candidate, mask ) ) return ;
	if( collision_trace_swept_skip() &&
	    candidate->distance == MGS00_COLLISION_SWEEP_SKIP_DISTANCE ){
		DBG_Printf( "[collision-swept-skip] count=%d poly=%p type=%08x mask=%08x query=%p start=(%g,%g,%g) end=(%g,%g,%g)\n",
			state->count, poly, candidate->type, mask, state->segmentQuery,
			state->segmentQuery->start.vx, state->segmentQuery->start.vy,
			state->segmentQuery->start.vz, state->segmentQuery->end.vx,
			state->segmentQuery->end.vy, state->segmentQuery->end.vz ) ;
	}

	for( ;; ){
		removed = 0 ;
		for( index = 0 ; index < state->count ; index++ ){
			hit = &hits[ index ] ;
			cosine = collision_swept_cosine( &candidate->push,
				&hit->push ) ;
			if( 1.0F - cosine < MGS00_COLLISION_PLANE_EPSILON ){
				candidateLengthSq = vector_length_sq( &candidate->push ) ;
				hitLengthSq = vector_length_sq( &hit->push ) ;
				if( candidateLengthSq <= hitLengthSq ) return ;
				count = state->count < MGS00_COLLISION_MAX_HITS ?
					state->count : MGS00_COLLISION_MAX_HITS ;
				collision_swept_remove_hit( hits, count, index ) ;
				state->count-- ;
				removed = 1 ;
				break ;
			}
			if( collision_swept_dot( &candidate->push,
			    &hit->push ) < 0.0F ){
				candidateBarrier = ( candidate->type & 0x10 ) != 0 ;
				hitBarrier = ( hit->type & 0x10 ) != 0 ;
				if( !candidateBarrier && hitBarrier ) return ;
				if( candidateBarrier && !hitBarrier ){
					count = state->count < MGS00_COLLISION_MAX_HITS ?
						state->count : MGS00_COLLISION_MAX_HITS ;
					collision_swept_remove_hit( hits, count, index ) ;
					state->count-- ;
					removed = 1 ;
					break ;
				}
			}
		}
		if( !removed ) break ;
	}

	for( index = 0 ; index < state->count ; index++ ){
		hit = &hits[ index ] ;
		cosine = collision_swept_cosine( &candidate->push, &hit->push ) ;
		if( cosine + 1.0F < MGS00_COLLISION_PLANE_EPSILON ){
			hit->push.vx += candidate->push.vx ;
			hit->push.vy += candidate->push.vy ;
			hit->push.vz += candidate->push.vz ;
			hit->push.vw += candidate->push.vw ;
			return ;
		}
	}
	if( state->count < MGS00_COLLISION_MAX_HITS ){
		hits[ state->count++ ] = *candidate ;
		return ;
	}
	furthest = &hits[ 0 ] ;
	for( index = 1 ; index < MGS00_COLLISION_MAX_HITS ; index++ ){
		if( furthest->distance < hits[ index ].distance ){
			furthest = &hits[ index ] ;
		}
	}
	if( candidate->distance < furthest->distance ) *furthest = *candidate ;
}

static void collision_swept_test_poly_list( COL_HAZNODE *node,
	u_int mask )
{
	MGS00_COLLISION_BBOX *bbox ;
	COL_POLY *poly ;
	u_int count ;

	bbox = &MGS00_CollisionWorkspace.bbox ;
	count = node->n_ptree ;
	poly = node->ptree ;
	while( count != 0 ){
		if( MGS00_CollisionPolyBBoxOverlaps( poly, bbox ) ){
			collision_swept_add_poly( poly, mask ) ;
		}
		count-- ;
		poly++ ;
	}
}

static void collision_swept_test_node( COL_HAZNODE *node,
	u_int mask )
{
	MGS00_COLLISION_BBOX *bbox ;

	if( node->child_b != NULL ){
		collision_swept_test_node( node->child_b, mask ) ;
	}
	if( node->flags2 & COL_NODE_DISABLED ) return ;
	bbox = &MGS00_CollisionWorkspace.bbox ;
	if( !collision_radius_bbox_overlaps( bbox, &node->bbox_min,
	    &node->bbox_max ) ) return ;
	if( node->ptree != NULL ){
		if( node->mask & mask ) return ;
		collision_swept_test_poly_list( node, mask ) ;
	}
	if( node->child_a != NULL ){
		collision_swept_test_node( node->child_a, mask ) ;
	}
}

static void collision_swept_test_octree( HZD_DEFAULT_NODE *root,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_BBOX *bbox ;
	COL_PLANE_MGR *node ;
	COL_OCTPOLY *poly ;

	state = &MGS00_CollisionWorkspace.state ;
	bbox = &MGS00_CollisionWorkspace.bbox ;
	for( node = root->head ; node != NULL ; node = node->active_next ){
		if( node->state & COL_OCTNODE_EMPTY ) continue ;
		if( !( node->bmin[ 1 ] <= bbox->max.vy &&
		    bbox->min.vy <= node->bmax[ 1 ] &&
		    node->bmin[ 0 ] <= bbox->max.vx &&
		    bbox->min.vx <= node->bmax[ 0 ] &&
		    node->bmin[ 2 ] <= bbox->max.vz &&
		    bbox->min.vz <= node->bmax[ 2 ] ) ) continue ;
		for( poly = node->head ; poly != NULL ; poly = poly->next ){
			if( poly->local.mask & mask ) continue ;
			state->octPoly = poly ;
			collision_swept_add_poly( &poly->local, mask ) ;
		}
	}
}

static void collision_swept_test_grid( MGS00_COLLISION_BBOX const *bbox,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_HIT *hits ;
	HZD_HDR *grid ;
	COL_HAZNODE *node ;
	COL_POLY *poly ;
	u_short const **cells ;
	u_char *visited ;
	u_short const *indices ;
	u_short header ;
	int gridIndex, cellCount, volume ;
	int minX, minY, minZ, maxX, maxY, maxZ ;
	int x, y, z, i, j, count, moverCount, moverIndex ;
	int duplicate ;

	state = &MGS00_CollisionWorkspace.state ;
	hits = MGS00_CollisionWorkspace.hits ;
	cells = MGS00_CollisionWorkspace.cells ;
	visited = MGS00_CollisionWorkspace.visited ;
	for( gridIndex = HZD_CurrentHdrCache->count - 1 ;
	     gridIndex >= 0 ; gridIndex-- ){
		grid = HZD_CurrentHdrCache->headers[ gridIndex ] ;
		memset( visited, 0, MGS00_COLLISION_VISITED_SIZE ) ;
		cellCount = 0 ;
		if( grid->bounds_min[ 1 ] <= bbox->max.vy &&
		    bbox->min.vy <= grid->bounds_max[ 1 ] &&
		    grid->bounds_min[ 0 ] <= bbox->max.vx &&
		    bbox->min.vx <= grid->bounds_max[ 0 ] &&
		    grid->bounds_min[ 2 ] <= bbox->max.vz &&
		    bbox->min.vz <= grid->bounds_max[ 2 ] ){
			minX = collision_radius_grid_index( bbox->min.vx,
				grid->bounds_min[ 0 ], grid->cell_size_x ) ;
			maxX = collision_radius_grid_index( bbox->max.vx,
				grid->bounds_min[ 0 ], grid->cell_size_x ) ;
			minY = collision_radius_grid_index( bbox->min.vy,
				grid->bounds_min[ 1 ], grid->cell_size_y ) ;
			maxY = collision_radius_grid_index( bbox->max.vy,
				grid->bounds_min[ 1 ], grid->cell_size_y ) ;
			minZ = collision_radius_grid_index( bbox->min.vz,
				grid->bounds_min[ 2 ], grid->cell_size_z ) ;
			maxZ = collision_radius_grid_index( bbox->max.vz,
				grid->bounds_min[ 2 ], grid->cell_size_z ) ;
			if( minX < 0 ) minX = 0 ;
			if( maxX >= grid->grid_dim_x ) maxX = grid->grid_dim_x - 1 ;
			if( minY < 0 ) minY = 0 ;
			if( maxY >= grid->grid_dim_y ) maxY = grid->grid_dim_y - 1 ;
			if( minZ < 0 ) minZ = 0 ;
			if( maxZ >= grid->grid_dim_z ) maxZ = grid->grid_dim_z - 1 ;
			volume = ( maxX - minX + 1 ) * ( maxY - minY + 1 ) *
				( maxZ - minZ + 1 ) ;
			for( z = minZ ; z <= maxZ &&
			     cellCount < MGS00_COLLISION_MAX_CELLS ; z++ ){
				for( y = minY ; y <= maxY &&
				     cellCount < MGS00_COLLISION_MAX_CELLS ; y++ ){
					for( x = minX ; x <= maxX &&
					     cellCount < MGS00_COLLISION_MAX_CELLS ; x++ ){
						cells[ cellCount++ ] = HZD_GridCell( grid, x, y, z ) ;
					}
				}
			}
			cellCount = volume < MGS00_COLLISION_MAX_CELLS ?
				volume : MGS00_COLLISION_MAX_CELLS ;
		}
		for( i = 0 ; i < cellCount ; i++ ){
			indices = cells[ i ] ;
			if( indices == NULL ) continue ;
			header = *indices++ ;
			count = header & 0x7fff ;
			for( j = 0 ; j < count ; j++, indices++ ){
				poly = grid->index_a + ( short )*indices ;
				if( poly->mask & mask ) continue ;
				duplicate = 0 ;
				for( x = 0 ; x < state->count ; x++ ){
					if( hits[ x ].polygon == poly ){
						duplicate = 1 ;
						break ;
					}
				}
				if( !duplicate ) collision_swept_add_poly( poly, mask ) ;
			}
			if( ( header & 0x8000 ) == 0 ) continue ;
			moverCount = ( short )*indices ;
			while( moverCount > 0 ){
				indices++ ;
				moverIndex = ( short )*indices ;
				node = grid->planes + moverIndex ;
				if( ( node->flags2 & COL_NODE_DISABLED ) == 0 &&
				    visited[ moverIndex ] == 0 ){
					visited[ moverIndex ] = 1 ;
					poly = node->ptree ;
					for( count = node->n_ptree ; count > 0 ;
					     count--, poly++ ){
						if( ( poly->mask & mask ) == 0 ){
							collision_swept_add_poly( poly, mask ) ;
						}
					}
				}
				moverCount-- ;
			}
		}
	}
}

static void collision_swept_make_bbox( MGS00_COLLISION_BBOX *bbox,
	MGS00_COLLISION_SEGMENT_QUERY const *query )
{
	float radius ;

	radius = query->radius ;
	bbox->min.vx = ( query->start.vx < query->end.vx ?
		query->start.vx : query->end.vx ) - radius ;
	bbox->min.vy = ( query->start.vy < query->end.vy ?
		query->start.vy : query->end.vy ) - radius ;
	bbox->min.vz = ( query->start.vz < query->end.vz ?
		query->start.vz : query->end.vz ) - radius ;
	bbox->max.vx = ( query->start.vx > query->end.vx ?
		query->start.vx : query->end.vx ) + radius ;
	bbox->max.vy = ( query->start.vy > query->end.vy ?
		query->start.vy : query->end.vy ) + radius ;
	bbox->max.vz = ( query->start.vz > query->end.vz ?
		query->start.vz : query->end.vz ) + radius ;
}

static void collision_swept_transform_query_point( FVECTOR *out,
	FVECTOR const *point, COL_MOVER const *mover )
{
	float x, y, z ;

	x = point->vx ;
	y = point->vy ;
	z = point->vz ;
	out->vx = x * mover->inverse.row[ 0 ].vx + y * mover->inverse.row[ 1 ].vx +
		z * mover->inverse.row[ 2 ].vx + mover->inverse.row[ 3 ].vx ;
	out->vy = x * mover->inverse.row[ 0 ].vy + y * mover->inverse.row[ 1 ].vy +
		z * mover->inverse.row[ 2 ].vy + mover->inverse.row[ 3 ].vy ;
	out->vz = x * mover->inverse.row[ 0 ].vz + y * mover->inverse.row[ 1 ].vz +
		z * mover->inverse.row[ 2 ].vz + mover->inverse.row[ 3 ].vz ;
	out->vw = mover->inverse.row[ 3 ].vw ;
}

static int collision_swept_query( MGS00_COLLISION_SEGMENT_QUERY *query,
	u_int mask )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_SEGMENT_QUERY *localQuery, *activeQuery ;
	MGS00_COLLISION_BBOX *scratchBBox ;
	MGS00_COLLISION_BBOX bbox ;
	FVECTOR *motion ;
	HZD_TRAP_POOL *manager ;
	COL_MOVER *mover ;
	float lengthSq ;
	u_int moverType ;
	int index ;

	state = &MGS00_CollisionWorkspace.state ;
	motion = &MGS00_CollisionWorkspace.segmentDelta ;
	scratchBBox = &MGS00_CollisionWorkspace.bbox ;
	localQuery = &MGS00_CollisionWorkspace.transformedSweep ;
	state->resultFlags = 0 ;
	state->segmentPushMode = 0 ;
	state->count = 0 ;
	state->baseQuery = NULL ;
	state->query = NULL ;
	sub_vector( motion, &query->start, &query->end ) ;
	state->mover = NULL ;
	mask |= MGS00_COLLISION_QUERY_MASK ;
	state->octPoly = NULL ;
	state->mask = mask ;
	collision_swept_make_bbox( &bbox, query ) ;
	copy_vector_xyz( &scratchBBox->min, &bbox.min ) ;
	copy_vector_xyz( &scratchBBox->max, &bbox.max ) ;
	MGS00_CollisionPublishResults( 3 ) ;
	lengthSq = vector_length_sq( motion ) ;
	MGS00_CollisionWorkspace.segmentLengthSq = lengthSq ;
	state->segmentQuery = query ;
	state->secondaryQuery = query ;
	if( lengthSq < 0.5F ){
		return MGS00_CollisionTestOffset(
			&query->sphere, mask ) ;
	}

	memset( MGS00_CollisionWorkspace.cache,
		0, 0x80 ) ;
	collision_swept_test_grid( &bbox, mask ) ;
	collision_swept_test_octree( HZD_CurrentListNode, mask ) ;
	manager = HZD_CurrentTrapManager ;
	if( manager->instanceCount != 0 ){
		localQuery->radius = query->radius ;
		for( index = manager->instanceCount - 1 ; index >= 0 ; index-- ){
			mover = manager->index[ index ] ;
			if( mover->transformFlags & COL_MOVER_DISABLED ) continue ;
			state->mover = mover ;
			activeQuery = state->segmentQuery ;
			moverType = mover->transformFlags & COL_MOVER_TYPE_MASK ;
			if( moverType == COL_MOVER_TYPE_TRANSLATE ){
				localQuery->start.vx = query->start.vx + mover->inverse.row[ 3 ].vx ;
				localQuery->start.vy = query->start.vy + mover->inverse.row[ 3 ].vy ;
				localQuery->start.vz = query->start.vz + mover->inverse.row[ 3 ].vz ;
				localQuery->end.vx = query->end.vx + mover->inverse.row[ 3 ].vx ;
				localQuery->end.vy = query->end.vy + mover->inverse.row[ 3 ].vy ;
				localQuery->end.vz = query->end.vz + mover->inverse.row[ 3 ].vz ;
				activeQuery = localQuery ;
			}else if( moverType == COL_MOVER_TYPE_IDENTITY ){
				activeQuery = query ;
			}else if( moverType == COL_MOVER_TYPE_MATRIX ){
				query->start.vw = 1.0F ;
				query->end.vw = 1.0F ;
				collision_swept_transform_query_point( &localQuery->start,
					&query->start, mover ) ;
				collision_swept_transform_query_point( &localQuery->end,
					&query->end, mover ) ;
				activeQuery = localQuery ;
			}
			state->segmentQuery = activeQuery ;
			collision_swept_make_bbox( &bbox, activeQuery ) ;
			copy_vector_xyz( &scratchBBox->min, &bbox.min ) ;
			copy_vector_xyz( &scratchBBox->max, &bbox.max ) ;
			collision_swept_test_node( mover->root, mask ) ;
		}
		state->segmentQuery = query ;
		if( state->count < 0 ) state->count = 0 ;
	}
	return state->count ;
}

int MGS00_CollisionPrepare( MGS00_COLLISION_SEGMENT_QUERY *query,
	u_int mask )
{
	return collision_swept_query( query, mask ) ;
}

static int collision_collect_polygons(
	COL_POLY **contacts )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_HIT *hits ;
	MGS00_COLLISION_HIT *selected[ MGS00_COLLISION_MAX_HITS ] ;
	int count, index ;

	state = &MGS00_CollisionWorkspace.state ;
	hits = MGS00_CollisionWorkspace.hits ;
	memset( contacts, 0,
		MGS00_COLLISION_MAX_HITS * sizeof( *contacts ) ) ;
	count = state->count ;
	if( count > MGS00_COLLISION_MAX_HITS ){
		count = MGS00_COLLISION_MAX_HITS ;
	}
	MGS00_CollisionSelectNearest( selected, hits, count, count ) ;
	for( index = 0 ; index < count ; index++ ){
		contacts[ index ] = selected[ index ]->polygon ;
	}
	return count ;
}

int MGS00_CollisionCollect(
	COL_POLY **contacts )
{
	return collision_collect_polygons( contacts ) ;
}

void MGS00_CollisionGetPush( FVECTOR *push )
{
	MGS00_COLLISION_STATE *state ;
	MGS00_COLLISION_SEGMENT_QUERY *segment ;
	MGS00_COLLISION_QUERY *query ;
	FVECTOR *start ;
	FVECTOR correction ;
	u_int mask ;

	state = &MGS00_CollisionWorkspace.state ;
	MGS00_CollisionGetCombinedPush( push ) ;
	segment = state->secondaryQuery ;
	if( segment != NULL && ( state->resultFlags & 3 ) != 0 ){
		start = &MGS00_CollisionWorkspace.correctionStart ;
		query = &MGS00_CollisionWorkspace.correctionQuery ;
		*start = segment->start ;
		query->radius = segment->radius ;
		query->position = segment->end ;
		mask = state->mask ;
		if( MGS00_CollisionTestOffset( query, mask ) > 0 ){
			MGS00_CollisionGetAuxPush( &correction ) ;
			if( ( state->resultFlags & 3 ) == 0 ){
				push->vx = correction.vx + query->position.vx - start->vx ;
				push->vy = correction.vy + query->position.vy - start->vy ;
				push->vz = correction.vz + query->position.vz - start->vz ;
				push->vw = 1.0F ;
			}
		}
	}
}

MGS00_COLLISION_HIT *MGS00_CollisionGetContact(
	u_int index )
{
	return MGS00_CollisionGetCachedHit( index ) ;
}

typedef char mgs00_common_motion_sync_layout_check[
	sizeof( MGS00_MOTION_CHANNEL ) == 0x40 + 12 * sizeof( void * ) &&
	offsetof( MGS00_MOTION, absoluteRotations ) == 0x30 + 6 * sizeof( void * ) &&
	offsetof( MGS00_MOTION, sequence ) == 0x38 + 10 * sizeof( void * ) &&
	offsetof( MGS00_MOTION, moveLayer ) == 0x50 + 11 * sizeof( void * ) &&
	offsetof( MGS00_MOTION, step ) == 0x60 + 12 * sizeof( void * ) &&
	sizeof( MGS00_MOTION ) == 0x70 + 12 * sizeof( void * ) &&
	sizeof( MGS00_MOTION_FIX_SEGMENT ) == 0x20 + 4 * sizeof( void * ) &&
	sizeof( MGS00_MOTION_JOINT_SEGMENT ) == 0x50 + 4 * sizeof( void * ) &&
	sizeof( MGS00_MOTION_TRANS_SEGMENT ) == 0x60 + 4 * sizeof( void * ) &&
	sizeof( AN_SKELETON ) == 0x50 &&
	offsetof( AN_MDC_DEF, skeleton ) == 0x10 + sizeof( void * ) &&
	sizeof( MGS00_MOTION_EVENT ) == 0x10 ? 1 : -1 ] ;

static void motion_trace_player_stage( char const *phase,
	MGS00_CHARACTER const *character )
{
	MGS00_MOTION const *motion ;
	MGS00_MOTION_CHANNEL const *channel ;
	MGS00_MOTION_JOINT_SEGMENT const *joint ;
	char const *frameText ;
	u_int frame ;
	int channelIndex, index ;

	if( GS_Environment( "GS_TRACE_MOTION_STAGES" ) == NULL ||
		character == NULL || character->currentAction != 35 ) return ;
	frameText = GS_Environment( "GS_TRACE_PLAYER_FRAME" ) ;
	frame = frameText != NULL ? ( u_int )strtoul( frameText, NULL, 0 ) :
		ACT_FrameCount ;
	if( ACT_FrameCount != frame ) return ;
	motion = character->motion ;
	if( motion == NULL || motion->absoluteRotations == NULL ) return ;
	fprintf( stderr,
		"[motion-stage] frame=%u phase=%s character=%p action=%d "
		"flags=%08x rigFlags=%08x rig=%p motion=%p joints=%d\n",
		ACT_FrameCount, phase, ( void const * )character,
		character->currentAction, character->flags, character->rigFlags,
		( void const * )character->rig, ( void const * )motion,
		motion->jointCount ) ;
	channel = motion->channels ;
	for( channelIndex = 0 ; channelIndex < motion->channelCount ;
	     channelIndex++, channel++ ){
		fprintf( stderr,
			"[motion-stage-channel] frame=%u phase=%s index=%d "
			"flags=%08x time=%d loop=%d playTime=%.9g playTick=%.9g "
			"mask=%016llx joints=%p\n",
			ACT_FrameCount, phase, channelIndex, channel->flags,
			channel->time, channel->loop, channel->playTime,
			channel->playTick, ( unsigned long long )channel->mask,
			channel->joints ) ;
		if( channel->joints != NULL && channel->file != NULL &&
			channel->file->rot_units > 0 ){
			joint = channel->joints ;
			fprintf( stderr,
				"[motion-stage-decoder] frame=%u phase=%s "
				"channel=%d joint=0 time=%.9g inverseTime=%.9g "
				"p=(%.9g,%.9g,%.9g,%.9g) "
				"n=(%.9g,%.9g,%.9g,%.9g)\n",
				ACT_FrameCount, phase, channelIndex, joint->time,
				joint->inverseTime, joint->previous.vx,
				joint->previous.vy, joint->previous.vz,
				joint->previous.vw, joint->next.vx, joint->next.vy,
				joint->next.vz, joint->next.vw ) ;
		}
	}
	for( index = 0 ; index < motion->jointCount ; index++ ){
		FVECTOR const *rotation = &motion->absoluteRotations[ index ] ;
		fprintf( stderr,
			"[motion-stage-joint] frame=%u phase=%s index=%d "
			"q=(%.9g,%.9g,%.9g,%.9g)\n",
			ACT_FrameCount, phase, index, rotation->vx, rotation->vy,
			rotation->vz, rotation->vw ) ;
	}
}

#define MGS00_MOTION_APPLY_MATRIX( output, matrix, input ) { \
	FVECTOR mgs00_motion_input = *( input ) ; \
	FVECTOR mgs00_motion_output ; \
	mgs00_motion_output.vx = \
		mgs00_motion_input.vx * ( matrix )->m[ 0 ][ 0 ] + \
		mgs00_motion_input.vy * ( matrix )->m[ 1 ][ 0 ] + \
		mgs00_motion_input.vz * ( matrix )->m[ 2 ][ 0 ] + \
		mgs00_motion_input.vw * ( matrix )->m[ 3 ][ 0 ] ; \
	mgs00_motion_output.vy = \
		mgs00_motion_input.vx * ( matrix )->m[ 0 ][ 1 ] + \
		mgs00_motion_input.vy * ( matrix )->m[ 1 ][ 1 ] + \
		mgs00_motion_input.vz * ( matrix )->m[ 2 ][ 1 ] + \
		mgs00_motion_input.vw * ( matrix )->m[ 3 ][ 1 ] ; \
	mgs00_motion_output.vz = \
		mgs00_motion_input.vx * ( matrix )->m[ 0 ][ 2 ] + \
		mgs00_motion_input.vy * ( matrix )->m[ 1 ][ 2 ] + \
		mgs00_motion_input.vz * ( matrix )->m[ 2 ][ 2 ] + \
		mgs00_motion_input.vw * ( matrix )->m[ 3 ][ 2 ] ; \
	mgs00_motion_output.vw = \
		mgs00_motion_input.vx * ( matrix )->m[ 0 ][ 3 ] + \
		mgs00_motion_input.vy * ( matrix )->m[ 1 ][ 3 ] + \
		mgs00_motion_input.vz * ( matrix )->m[ 2 ][ 3 ] + \
		mgs00_motion_input.vw * ( matrix )->m[ 3 ][ 3 ] ; \
	*( output ) = mgs00_motion_output ; \
}

MGS00_MOTION_WORKSPACE MGS00_MotionWorkspace ;

static void motion_native_slerp( FVECTOR *result,
	FVECTOR const *previous, FVECTOR const *next, float time )
{
	FVECTOR target ;
	float cosine, angle, inverseSine, previousScale, nextScale ;

	target = *next ;
	cosine = previous->vx * target.vx + previous->vy * target.vy +
		previous->vz * target.vz + previous->vw * target.vw ;
	if( cosine < 0.0F ){
		cosine = -cosine ;
		target.vx = -target.vx ;
		target.vy = -target.vy ;
		target.vz = -target.vz ;
		target.vw = -target.vw ;
	}
	if( cosine > 1.0F ) cosine = 1.0F ;
	if( cosine < 0.999999F ){
		angle = GS_Acosf( cosine ) ;
		inverseSine = 1.0F / GS_Sinf( angle ) ;
		previousScale = GS_Sinf( ( 1.0F - time ) * angle ) * inverseSine ;
		nextScale = GS_Sinf( time * angle ) * inverseSine ;
	}else{
		previousScale = 1.0F - time ;
		nextScale = time ;
	}
	result->vx = previous->vx * previousScale + target.vx * nextScale ;
	result->vy = previous->vy * previousScale + target.vy * nextScale ;
	result->vz = previous->vz * previousScale + target.vz * nextScale ;
	result->vw = previous->vw * previousScale + target.vw * nextScale ;
}

static void motion_set_slerp( FVECTOR *previous, FVECTOR *next,
	float time )
{

	motion_native_slerp( &MGS00_MotionWorkspace.slerpResult,
		previous, next, time ) ;
}

static void motion_get_slerp( FVECTOR *result )
{
	*result = MGS00_MotionWorkspace.slerpResult ;
}

static void motion_play_channel(
	MGS00_MOTION_CHANNEL *channel )
{
	MGS00_MOTION_FIX_SEGMENT *fix ;
	float length, nextTime ;
	u_int fileFlags ;
	int end ;

	if( ( channel->flags & MGS00_MOTION_CHANNEL_PLAYING ) == 0 ) return ;
	if( ( channel->flags & MGS00_MOTION_CHANNEL_HELD ) != 0 ) return ;

	end = 0 ;
	channel->time++ ;
	channel->flags &= ~( MGS00_MOTION_CHANNEL_LOOPED |
		MGS00_MOTION_CHANNEL_ENDING ) ;
	channel->playTime += channel->playTick ;
	length = ( float )channel->file->motion_length *
		( float )channel->file->motion_base_tick ;
	if( length < channel->playTime ){
		end = 1 ;
		channel->flags |= MGS00_MOTION_CHANNEL_LOOPED ;
		channel->time = 0 ;
		channel->loop++ ;
		channel->playTime -= length ;
		channel->lastCheckTime = 0 ;
		if( channel->file->motion_length == 1 ){
			/* a one-frame motion has nowhere to advance to */
			channel->flags |= MGS00_MOTION_CHANNEL_LOOPED |
				MGS00_MOTION_CHANNEL_HELD ;
		}
	}else{
		nextTime = length - channel->playTick ;
		if( nextTime < channel->playTime )
			channel->flags |= MGS00_MOTION_CHANNEL_ENDING ;
	}

	fileFlags = ( u_int )channel->file->flag ;
	if( channel->move != NULL && ( fileFlags & MT3_FLAG_MOVE_PART ) != 0 ){
		MGS00_MotionPlayMove( channel, end ) ;
	}
	if( channel->move2 != NULL && ( fileFlags & MT3_FLAG_MOVE2_PART ) != 0 ){
		MGS00_MotionPlayMove2( channel, end ) ;
	}
	if( channel->root != NULL ){
		MGS00_MotionPlayRoot( channel, end ) ;
	}
	if( channel->fix != NULL ){
		if( ( fileFlags & MT3_FLAG_FIX_PART ) != 0 ){
			MGS00_MotionPlayFix( channel, end ) ;
		}else{
			fix = channel->fix ;
			fix->joint = -1 ;
		}
	}
	if( channel->joints != NULL && ( fileFlags & MT3_FLAG_ROT_PART ) != 0 ){
		MGS00_MotionPlayJoints( channel, end ) ;
	}
	if( channel->translation != NULL && ( fileFlags & MT3_FLAG_TRANS_PART ) != 0 ){
		MGS00_MotionPlayTranslations( channel, 0 ) ;
	}
}

static void motion_write_translations(
	MGS00_MOTION_CHANNEL *channel,
	long64 mask )
{
	MGS00_MOTION_TRANS_SEGMENT *translation ;
	FVECTOR *output ;
	int count ;

	if( mask == 0 ) return ;
	count = channel->file->rot_units ;
	translation = channel->translation ;
	output = MGS00_MotionWorkspace.phase.pose.translations ;
	while( count-- > 0 ){
		if( ( mask & 1 ) != 0 ) *output = translation->position ;
		mask >>= 1 ;
		translation++ ;
		output++ ;
	}
}

static void motion_write_joints( MGS00_MOTION_CHANNEL *channel,
	long64 mask )
{
	MGS00_MOTION_JOINT_SEGMENT *joint ;
	FVECTOR *output ;
	float time ;
	int count ;

	if( mask == 0 ) return ;
	count = channel->file->rot_units ;
	joint = channel->joints ;
	output = MGS00_MotionWorkspace.phase.pose.rotations ;
	while( count-- > 0 ){
		if( ( mask & 1 ) != 0 ){
			time = joint->time * joint->inverseTime ;
			motion_set_slerp( &joint->previous, &joint->next, time ) ;
			motion_get_slerp( output ) ;
			MT_QuatNormalize( output, output ) ;
		}
		mask >>= 1 ;
		joint++ ;
		output++ ;
	}
}

static void motion_multiply_quaternion( FVECTOR *result,
	FVECTOR const *left, FVECTOR const *right )
{
	FVECTOR value ;

	value.vx = right->vx * left->vw + right->vw * left->vx +
		right->vz * left->vy - right->vy * left->vz ;
	value.vy = right->vy * left->vw + right->vw * left->vy +
		right->vx * left->vz - right->vz * left->vx ;
	value.vz = right->vz * left->vw + right->vw * left->vz +
		right->vy * left->vx - right->vx * left->vy ;
	value.vw = right->vw * left->vw - right->vx * left->vx -
		right->vy * left->vy - right->vz * left->vz ;
	*result = value ;
}

static void motion_reverse_joints( FVECTOR *joints,
	u_int flags )
{
	static u_char const human1Upper[][ 2 ] = {
		{ 7, 2 }, { 8, 3 }, { 9, 4 }
	} ;
	static u_char const human1Lower[][ 2 ] = {
		{ 13, 10 }, { 14, 11 }, { 15, 12 }
	} ;
	static u_char const human2Upper[][ 2 ] = {
		{ 7, 3 }, { 8, 4 }, { 9, 5 }, { 10, 6 }
	} ;
	static u_char const human2Lower[][ 2 ] = {
		{ 17, 13 }, { 18, 14 }, { 19, 15 }, { 20, 16 }
	} ;
	static u_char const objectUpper[][ 2 ] = {
		{ 5, 10 }, { 6, 11 }, { 7, 12 }, { 8, 13 }, { 9, 14 }
	} ;
	static u_char const objectLower[][ 2 ] = {
		{ 15, 19 }, { 16, 20 }, { 17, 21 }, { 18, 22 }, { 0, 0 }
	} ;
	u_char const ( *pairs )[ 2 ] ;
	FVECTOR temporary ;
	u_long64 mask ;
	u_int type ;
	int count, index, layout, swapCount ;

	if( ( flags & 0x300 ) == 0 ) return ;
	type = flags & 0x000f0000U ;
	mask = 0 ;
	layout = -1 ;
	if( type == 0x00010000U ){
		layout = 0 ;
		count = 16 ;
		if( ( flags & 0x100 ) != 0 ) mask = 0x03feULL ;
		if( ( flags & 0x200 ) != 0 ) mask |= 0xfc01ULL ;
	}else if( type == 0x00020000U ){
		layout = 1 ;
		count = 21 ;
		if( ( flags & 0x100 ) != 0 ) mask = 0x001ffeULL ;
		if( ( flags & 0x200 ) != 0 ) mask |= 0x1fe001ULL ;
	}else if( type == 0x00040000U ){
		layout = 2 ;
		count = 23 ;
		if( ( flags & 0x100 ) != 0 ) mask = 0x007ffeULL ;
		if( ( flags & 0x200 ) != 0 ) mask |= 0x7f8001ULL ;
	}else{
		return ;
	}

	for( index = 0 ; index < count ; index++ ){
		if( ( mask & 1 ) != 0 ){
			joints[ index ].vx = -joints[ index ].vx ;
			joints[ index ].vw = -joints[ index ].vw ;
		}
		mask >>= 1 ;
	}
	if( layout == 0 ){
		pairs = human1Upper ;
		swapCount = 3 ;
	}else if( layout == 1 ){
		pairs = human2Upper ;
		swapCount = 4 ;
	}else{
		pairs = objectUpper ;
		swapCount = 5 ;
	}
	if( ( flags & 0x100 ) != 0 ){
		for( index = 0 ; index < swapCount ; index++ ){
			temporary = joints[ pairs[ index ][ 0 ] ] ;
			joints[ pairs[ index ][ 0 ] ] =
				joints[ pairs[ index ][ 1 ] ] ;
			joints[ pairs[ index ][ 1 ] ] = temporary ;
		}
	}
	if( layout == 0 ) pairs = human1Lower ;
	else if( layout == 1 ) pairs = human2Lower ;
	else pairs = objectLower ;
	if( ( flags & 0x200 ) != 0 ){
		for( index = 0 ; index < swapCount ; index++ ){
			temporary = joints[ pairs[ index ][ 0 ] ] ;
			joints[ pairs[ index ][ 0 ] ] =
				joints[ pairs[ index ][ 1 ] ] ;
			joints[ pairs[ index ][ 1 ] ] = temporary ;
		}
	}
}

static void motion_apply_core( MGS00_MOTION *motion,
	AN_MODEL *model )
{
	MGS00_MOTION_CHANNEL *channel ;
	AN_MDC_DEF *definition ;
	AN_SKELETON *sourceSkeleton ;
	MGS00_MOTION_FIX_SEGMENT *fix ;
	AN_SKELETON *skeleton ;
	FVECTOR *joints, *adjustment, *translations ;
	FVECTOR *move, *root, *parentRotation ;
	FVECTOR zeroQuaternion, vector, total, correction ;
	FMATRIX *rootMatrix ;
	FMATRIX matrix ;
	long64 remaining, mergeMask, adjustmentMask ;
	int moveLayer, index, processCount, child, parent, startFrame ;

	if( motion == NULL ) return ;
	if( ( motion->flags & 4 ) != 0 ){
		channel = motion->channels ;
		for( index = 0 ; index < motion->channelCount ;
		     index++, channel++ ){
			if( ( channel->flags & MGS00_MOTION_CHANNEL_PLAYING ) == 0 ||
			    ( channel->flags & 8 ) != 0 ) continue ;
			startFrame = ( int )( channel->playTime -
				3.0F * channel->playTick ) ;
			if( startFrame < 0 ){
				startFrame = ( int )( channel->totalTime -
					3.0F * channel->motionTick ) ;
			}
			if( !MGS00_MotionSetChannelData( channel, channel->file,
				startFrame ) ) continue ;
			channel->flags |= MGS00_MOTION_CHANNEL_PLAYING ;
		}
	}

	moveLayer = 0 ;
	if( ( motion->flags & 1 ) != 0 ) moveLayer = motion->moveLayer ;
	remaining = ~( u_long64 )0 ;
	mergeMask = 0 ;
	channel = motion->channels + motion->channelCount - 1 ;
	for( index = motion->channelCount - 1 ; index >= 0 ;
	     index--, channel-- ){
		if( ( channel->flags & MGS00_MOTION_CHANNEL_PLAYING ) == 0 ) continue ;
		motion_write_joints( channel, remaining & channel->mask ) ;
		mergeMask |= ( remaining & channel->mask ) & channel->mergeMask ;
		remaining &= ~channel->mask ;
	}
	move = motion->channels[ moveLayer ].move != NULL ?
		&motion->channels[ moveLayer ].move->step : NULL ;
	move->vx = 0.0F ;
	move->vy = 0.0F ;
	move->vz = 0.0F ;
	channel = motion->channels ;
	for( index = 0 ; index < motion->channelCount ; index++, channel++ ){
		motion_play_channel( channel ) ;
	}
	if( ( motion->flags & 2 ) != 0 ){
		remaining = ~( u_long64 )0 ;
		mergeMask = 0 ;
		channel = motion->channels + motion->channelCount - 1 ;
		for( index = motion->channelCount - 1 ; index >= 0 ;
		     index--, channel-- ){
			if( ( channel->flags & MGS00_MOTION_CHANNEL_PLAYING ) == 0 ) continue ;
			motion_write_translations( channel,
				remaining & channel->mask ) ;
			mergeMask |= ( remaining & channel->mask ) &
				channel->mergeMask ;
			remaining &= ~channel->mask ;
		}
	}

	joints = MGS00_MotionWorkspace.phase.pose.rotations ;
	if( model != NULL ){
		zeroQuaternion.vx = 0.0F ;
		zeroQuaternion.vy = 0.0F ;
		zeroQuaternion.vz = 0.0F ;
		zeroQuaternion.vw = 1.0F ;
		MGS00_MotionWorkspace.phase.pose.root = zeroQuaternion ;
		definition = ( AN_MDC_DEF * )model->fileData ;
		sourceSkeleton = definition->skeleton ;
		processCount = motion->jointCount ;
		if( model->matrixCount < processCount ){
			processCount = model->matrixCount ;
		}
		remaining = mergeMask ;
		adjustmentMask = motion->adjustmentMask ;
		adjustment = motion->adjustments ;
		for( index = 0 ; index < processCount ; index++ ){
			if( ( remaining & 1 ) == 0 ){
				parentRotation = sourceSkeleton->parentIndex < 0 ?
					&MGS00_MotionWorkspace.phase.pose.root :
					&joints[ sourceSkeleton->parentIndex ] ;
				motion_multiply_quaternion( &joints[ index ],
					parentRotation, &joints[ index ] ) ;
			}
			if( ( adjustmentMask & 1 ) != 0 ){
				if( ( remaining & 1 ) == 0 ){
					MT_QuatNormalize( &joints[ index ],
						&joints[ index ] ) ;
				}
				motion_multiply_quaternion( &joints[ index ],
					&adjustment[ index ], &joints[ index ] ) ;
			}
			remaining >>= 1 ;
			adjustmentMask >>= 1 ;
			sourceSkeleton++ ;
		}
	}
	motion_reverse_joints( joints, motion->flags ) ;
	if( ( motion->flags & 0x200 ) != 0 ) move->vx = -move->vx ;

	rootMatrix = &MGS00_MotionWorkspace.rootMatrix ;
	if( model != NULL ){
		if( model->localSource != NULL ) *rootMatrix = *model->localSource ;
		else *rootMatrix = model->local ;
	}
	root = motion->channels[ moveLayer ].root != NULL ?
		&motion->channels[ moveLayer ].root->step : NULL ;
	if( ( motion->flags & 4 ) != 0 ){
		move->vx = -move->vx ;
		move->vz = -move->vz ;
		root->vx = -root->vx ;
		root->vz = -root->vz ;
	}
	vector.vx = move->vx ;
	vector.vy = 0.0F ;
	vector.vz = move->vz ;
	vector.vw = 0.0F ;
	MGS00_MOTION_APPLY_MATRIX( &motion->step, rootMatrix, &vector ) ;
	motion->step.vw = move->vy ;
	vector.vx = root->vx ;
	vector.vy = 0.0F ;
	vector.vz = root->vz ;
	vector.vw = 0.0F ;
	MGS00_MotionWorkspace.translation = vector ;
	if( ( motion->interpolationMask & 0x80000000ULL ) == 0 ){
		motion->rootHeight = move->vw ;
	}else{
		motion->rootHeight = ( move->vw - motion->oldRootHeight ) *
			motion->interpolationTime + motion->oldRootHeight ;
	}

	for( index = 0 ; index < motion->jointCount ; index++ ){
		MT_QuatNormalize( &joints[ index ], &joints[ index ] ) ;
	}
	memcpy( motion->absoluteRotations, joints,
		motion->jointCount * sizeof( *joints ) ) ;
	if( ( motion->flags & 2 ) != 0 ){
		translations = MGS00_MotionWorkspace.phase.pose.translations ;
		memcpy( motion->translations, translations,
			motion->jointCount * sizeof( *translations ) ) ;
	}

	fix = motion->channels[ 0 ].fix ;
	if( fix == NULL || fix->joint == -1 ) return ;
	skeleton = model->skeleton ;
	total.vx = 0.0F ;
	total.vy = 0.0F ;
	total.vz = 0.0F ;
	total.vw = 1.0F ;
	child = fix->joint ;
	while( child != 0 ){
		parent = skeleton[ child ].parentIndex ;
		MT_QuatToMatrix( &matrix, &joints[ parent ] ) ;
		vector = skeleton[ child ].trans ;
		vector.vw = 0.0F ;
		MGS00_MOTION_APPLY_MATRIX( &vector, &matrix, &vector ) ;
		total.vx += vector.vx ;
		total.vy += vector.vy ;
		total.vz += vector.vz ;
		total.vw += vector.vw ;
		child = parent ;
	}
	MGS00_MOTION_APPLY_MATRIX( &total, rootMatrix, &total ) ;
	total.vx += motion->step.vx ;
	total.vz += motion->step.vz ;
	if( fix->flags != 0 ){
		fix->position = total ;
		fix->flags = 0 ;
	}
	correction.vx = fix->position.vx - total.vx ;
	correction.vy = fix->position.vy - total.vy ;
	correction.vz = fix->position.vz - total.vz ;
	correction.vw = fix->position.vw - total.vw ;
	motion->step.vx = correction.vx ;
	motion->step.vz = correction.vz ;
}

void MGS00_MotionApply( MGS00_MOTION *motion,
	AN_MODEL *model )
{
	motion_apply_core( motion, model ) ;
}

float MGS00_MathCosf( float value )
{
	return GS_Cosf( value ) ;
}

float MGS00_MathSinf( float value )
{
	return GS_Sinf( value ) ;
}

float MGS00_MathSqrtf( float value )
{
	return MGS00_SQRTF( value ) ;
}

static int motion_sequence_default( MGS00_MOTION_SEQUENCE_INSTANCE *instance,
	int layer, void *param )
{
	( void )instance ;
	( void )layer ;
	( void )param ;
	return 1 ;
}

static MGS00_MOTION_EVENT *motion_event_buffer;
static int motion_event_capacity = MGS00_MOTION_MAX_EVENTS;

static int motion_sequence_collect( MGS00_MOTION_SEQUENCE_INSTANCE *instance,
	int layer, void *param )
{
	MGS00_MOTION_EVENT *event ;
	MGS00_SEQUENCE_RECORD record;
	MGS00_SEQUENCE_EVENT source;
	int *eventCount ;

	( void )param ;
	eventCount = &MGS00_MotionWorkspace.phase.sequence.count ;
	if( *eventCount < 0 || *eventCount >= motion_event_capacity ||
		!MotionSequenceRecord(instance, instance->data, &record) || record.time == 0xffff ||
		!MotionSequenceEvent(instance, record.index, &source) ) return 0;
	event = (motion_event_buffer != NULL ? motion_event_buffer :
		MGS00_MotionWorkspace.phase.sequence.events) + *eventCount;
	( *eventCount )++ ;
	event->code = source.code;
	event->maskBit = source.maskBit;
	event->tableId = source.tableId;
	event->layer = ( short )layer ;
	event->time = ( short )( int )instance->time ;
	return 1 ;
}

static void motion_sequence_advance(
	MGS00_MOTION_SEQUENCE *sequence )
{
	MGS00_MOTION_SEQUENCE_INSTANCE *instance ;
	u_char *data;
	MGS00_SEQUENCE_RECORD record;
	MT_SAR_LIST *list ;
	int execute, index ;

	if( sequence == NULL || sequence->instanceCount < 0 ||
		sequence->instanceCount > MGS00_MOTION_MAX_LAYERS ) return ;
	instance = sequence->instances;
	for( index = 0 ; index < sequence->instanceCount ; index++, instance++ ){
		if( instance->archive == NULL ) continue ;
		if( ( instance->flags & 1 ) == 0 ||
		    ( instance->flags & 8 ) != 0 ) continue ;

		instance->time += instance->baseTick ;
		data = instance->data;
		if( !MotionSequenceRecord(instance, data, &record) ) goto INVALID;
		if( ( float )record.time <= instance->time ){
			if( record.time != 0xffff ){
				do {
					if( ( instance->flags & 2 ) == 0 ){
						execute = 0 ;
						if( sequence->callback != NULL ){
							execute = sequence->callback( instance,
								index, sequence->param ) ;
						}
						if( execute == 0 && sequence->type == 1 ){
							motion_sequence_default( instance,
								index, sequence->param ) ;
						}
					}
					if( !MotionSequenceRecord(instance, data, &record) || record.time == 0xffff ) goto INVALID;
					data += record.size;
					instance->data = data ;
					if( !MotionSequenceRecord(instance, data, &record) ) goto INVALID;
					if( instance->time < ( float )record.time ) break ;
				} while( record.time != 0xffff ) ;
			}
		}

		if( ( instance->flags & 4 ) != 0 ){
			if( instance->loopTime <= instance->time ){
				instance->time -= instance->loopTime ;
				list = MotionSequenceEntry(instance);
				if( list == NULL ) goto INVALID;
				instance->data = list->data + list->local_header_size ;
			}
			data = instance->data;
		}
		else {
			data = instance->data;
		}
		if( !MotionSequenceRecord(instance, data, &record) ) goto INVALID;
		if( record.time == 0xffff && ( instance->flags & 4 ) == 0 ){
			instance->flags = 0 ;
			return ;
		}
	}
	return;
INVALID:
	instance->flags = 0;
}

static int motion_sequence_pending( MGS00_MOTION_SEQUENCE *sequence, MGS00_MOTION const *motion )
{
	int index, count = 0;
	for( index = 0; index < sequence->instanceCount; ++index ){
		MGS00_MOTION_SEQUENCE_INSTANCE instance = sequence->instances[index];
		MGS00_SEQUENCE_RECORD record;
		MGS00_SEQUENCE_EVENT event;
		u_char const *data = instance.data;
		if( index < motion->channelCount && (motion->channels[index].flags & MGS00_MOTION_CHANNEL_PLAYING) ){
			instance.baseTick = motion->channels[index].playTick;
			if( motion->channels[index].flags & 2 ) instance.flags |= 8;
			else instance.flags &= ~8U;
		}
		if( instance.archive == NULL || !(instance.flags & 1) || (instance.flags & 8) ) continue;
		instance.time += instance.baseTick;
		if( !isfinite(instance.time) || (double)instance.time < INT_MIN || (double)instance.time > INT_MAX ||
			!MotionSequenceRecord(&instance, data, &record) ) return -1;
		while( record.time != 0xffff && (float)record.time <= instance.time ){
			if( !(instance.flags & 2) ){
				if( !MotionSequenceEvent(&instance, record.index, &event) ||
					(u_int)count == INT_MAX / sizeof(MGS00_MOTION_EVENT) ) return -1;
				++count;
			}
			data += record.size;
			if( !MotionSequenceRecord(&instance, data, &record) ) return -1;
		}
		if( instance.flags & 4 ){
			if( instance.loopTime <= instance.time ){
				MT_SAR_LIST *entry = MotionSequenceEntry(&instance);
				if( entry == NULL || !MotionSequenceRecord(&instance,
					entry->data + entry->local_header_size, &record) ) return -1;
			}
		}else if( record.time == 0xffff ) break;
	}
	return count;
}

static void motion_sequence_act( MGS00_MOTION_SEQUENCE *sequence,
	MGS00_MOTION *motion,
	AN_MODEL *model )
{
	MGS00_MOTION_CHANNEL *channel ;
	MGS00_MOTION_EVENT *event ;
	u_long64 *masks ;
	u_long64 remaining ;
	MT_EXCHANGE_SOUND *sound ;
	int *eventCount ;
	int index ;
	int capacity;
	MGS00_MOTION_EVENT *overflow = NULL;

	( void )model ;
	if( sequence == NULL || sequence->instanceCount < 0 || sequence->instanceCount > MGS00_MOTION_MAX_LAYERS ||
		motion == NULL || motion->channelCount <= 0 || motion->channelCount > sequence->instanceCount ) return ;
	capacity = motion_sequence_pending(sequence, motion);
	if( capacity < 0 ) return;
	if( capacity > MGS00_MOTION_MAX_EVENTS ){
		overflow = MEM_Alloc((u_int)capacity * sizeof(*overflow), 2, 16);
		if( overflow == NULL ) return;
	}
	masks = MGS00_MotionWorkspace.phase.sequence.masks ;
	remaining = ~( u_long64 )0 ;
	channel = motion->channels + motion->channelCount - 1 ;
	for( index = motion->channelCount - 1 ; index >= 0 ;
	     index--, channel-- ){
		if( ( channel->flags & MGS00_MOTION_CHANNEL_PLAYING ) != 0 ){
			masks[ index ] = remaining & channel->mask ;
			remaining &= ~channel->mask ;
			sequence->instances[index].baseTick = channel->playTick ;
			if( ( channel->flags & MGS00_MOTION_CHANNEL_HELD ) != 0 ){
				sequence->instances[index].flags |= 8 ;
			}
			else {
				sequence->instances[index].flags &= ~8U ;
			}
		}
	}

	eventCount = &MGS00_MotionWorkspace.phase.sequence.count ;
	*eventCount = 0 ;
	motion_event_buffer = overflow;
	motion_event_capacity = overflow != NULL ? capacity : MGS00_MOTION_MAX_EVENTS;
	sequence->callback = motion_sequence_collect ;
	motion_sequence_advance( sequence ) ;
	event = overflow != NULL ? overflow : MGS00_MotionWorkspace.phase.sequence.events;
	sound = &MGS00_MotionWorkspace.phase.sequence.sound ;
	for( index = 0 ; index < *eventCount ; index++, event++ ){
		if( ( masks[ event->layer ] &
		    ( u_long64 )( long )( int )
		    ( 1U << ( event->maskBit & 31 ) ) ) == 0 ){
			continue ;
		}
		if( motion->mapName == -1 ) continue ;
		if( motion->sequenceTable == -1 ){
			sound->se_code = ( int )event->code ;
			sound->noise_vol = 0 ;
			sound->flag = 0 ;
		}
		else {
			MT_GetExchangeSe( sound, ( int )event->code,
				motion->sequenceTable, motion->hazardType,
				motion->segmentType ) ;
		}
	}
	motion_event_buffer = NULL;
	motion_event_capacity = MGS00_MOTION_MAX_EVENTS;
	if( overflow != NULL ) MEM_Free(overflow);
}

static void motion_sync_core( MGS00_MOTION *motion,
	AN_MODEL *model )
{
	AN_MDC_DEF *definition ;
	AN_SKELETON *skeleton ;
	FMATRIX *root, *matrices, *parent ;
	FVECTOR *rotations, *translations, *translation ;
	int index ;

	if( motion == NULL ) return ;
	root = &MGS00_MotionWorkspace.rootMatrix ;
	if( model->localSource != NULL ) *root = *model->localSource ;
	else *root = model->local ;

	rotations = MGS00_MotionWorkspace.phase.pose.rotations ;
	memcpy( rotations, motion->absoluteRotations,
		motion->jointCount * sizeof( *rotations ) ) ;
	translations = NULL ;
	if( ( motion->flags & 2 ) != 0 ){
		translations = MGS00_MotionWorkspace.phase.pose.translations ;
		memcpy( translations, motion->translations,
			motion->jointCount * sizeof( *translations ) ) ;
	}

	definition = ( AN_MDC_DEF * )model->fileData ;
	skeleton = definition->skeleton ;
	matrices = MGS00_MotionWorkspace.matrices ;
	for( index = 0 ; index < definition->matrixCount ;
	     index++, skeleton++ ){
		if( index < motion->jointCount ){
			MT_QuatToMatrix( &matrices[ index ], &rotations[ index ] ) ;
			MT_MulMatrix( &matrices[ index ], root,
				&matrices[ index ] ) ;
			translation = &MGS00_MotionWorkspace.translation ;
			*translation = skeleton->trans ;
			if( translations != NULL ){
				translation->vx += translations[ index ].vx ;
				translation->vy += translations[ index ].vy ;
				translation->vz += translations[ index ].vz ;
				translation->vw += translations[ index ].vw ;
			}
			translation->vw = 1.0F ;
			if( skeleton->parentIndex < 0 ) parent = root ;
			else parent = &matrices[ skeleton->parentIndex ] ;
			MGS00_MOTION_APPLY_MATRIX(
				&matrices[ index ].row[ 3 ], parent,
				translation ) ;
		}
		else {
			if( skeleton->parentIndex < 0 ) parent = root ;
			else parent = &matrices[ skeleton->parentIndex ] ;
			matrices[ index ] = *parent ;
		}
		model->worldMats[ index ] = matrices[ index ] ;
	}
	motion->flags &= ~0x3800U ;
	motion_sequence_act( motion->sequence, motion, model ) ;
}

void MGS00_MotionSync( MGS00_MOTION *motion,
	AN_MODEL *model )
{
	motion_sync_core( motion, model ) ;
}

void MGS00_CharacterSyncMotion( MGS00_CHARACTER *character )
{
	if( character->model != NULL ){
		MGS00_MotionSync( character->motion, character->model ) ;
	}
}

void MGS00_CharacterSetMotionSpeed( float speed,
	MGS00_CHARACTER *character )
{
	if( character->motion != NULL ){
		MGS00_MotionSetSpeed( speed, character->motion ) ;
	}
}

void MGS00_CharacterBlendMotionSpeed( MGS00_CHARACTER *character,
	float start, float target, float elapsed,
	float duration )
{
	float startSpeed, targetSpeed ;

	if( character->motion == NULL ) return ;
	startSpeed = start * 5.0F ;
	targetSpeed = target * 5.0F ;
	MGS00_MotionSetSpeed( startSpeed +
		( targetSpeed - startSpeed ) * ( elapsed / duration ),
		character->motion ) ;
}

int MGS00_CharacterPlaySound3DPrimary( MGS00_CHARACTER *character,
	u_int soundId, FVECTOR *position, FVECTOR *orientation,
	void *aux )
{
	return SD_Play3DObject( soundId,
		( void * )( size_t )character->daemonSlot, aux,
		position, orientation ) ;
}

int MGS00_CharacterPlaySoundPrimary( MGS00_CHARACTER *character,
	u_int soundId )
{
	return SD_Play( soundId ) ;
}

int MGS00_CharacterPlaySound3DSecondary( MGS00_CHARACTER *character,
	u_int soundId, FVECTOR *position, FVECTOR *orientation,
	void *aux )
{
	return SD_Play3DObject( soundId,
		( void * )( size_t )character->daemonSlot2, aux,
		position, orientation ) ;
}

int MGS00_CharacterPlaySoundSecondary( MGS00_CHARACTER *character,
	u_int soundId )
{
	return SD_Play( soundId ) ;
}

typedef struct _MGS00_RIG_SOLVER_NODE {
	 	FMATRIX	matrix ;
	 	FVECTOR	translation ;
	 	FVECTOR	rotation ;
	 	FVECTOR	axis ;
} MGS00_RIG_SOLVER_NODE ;

typedef char mgs00_rig_solver_layout_check[
	sizeof( MGS00_RIG_SOLVER_NODE ) == 0x70 &&
	offsetof( MGS00_CHARACTER_RIG, rootMatrix ) == 0x260 &&
	offsetof( MGS00_CHARACTER_RIG, floorNormal ) == 0x2a0 &&
	offsetof( MGS00_CHARACTER_RIG, floorPoint ) == 0x2c0 &&
	offsetof( MGS00_CHARACTER_RIG, motionRootHeight ) == 0x2e0 ? 1 : -1 ] ;

static void rig_apply_matrix( FVECTOR *out, FMATRIX const *matrix,
	FVECTOR const *in )
{
	FVECTOR value ;

	value = *in ;
	out->vx = value.vx * matrix->m[ 0 ][ 0 ] +
		value.vy * matrix->m[ 1 ][ 0 ] +
		value.vz * matrix->m[ 2 ][ 0 ] +
		value.vw * matrix->m[ 3 ][ 0 ] ;
	out->vy = value.vx * matrix->m[ 0 ][ 1 ] +
		value.vy * matrix->m[ 1 ][ 1 ] +
		value.vz * matrix->m[ 2 ][ 1 ] +
		value.vw * matrix->m[ 3 ][ 1 ] ;
	out->vz = value.vx * matrix->m[ 0 ][ 2 ] +
		value.vy * matrix->m[ 1 ][ 2 ] +
		value.vz * matrix->m[ 2 ][ 2 ] +
		value.vw * matrix->m[ 3 ][ 2 ] ;
	out->vw = value.vx * matrix->m[ 0 ][ 3 ] +
		value.vy * matrix->m[ 1 ][ 3 ] +
		value.vz * matrix->m[ 2 ][ 3 ] +
		value.vw * matrix->m[ 3 ][ 3 ] ;
}

static void rig_normalize( FVECTOR *vector )
{
	float lengthSquared, inverse ;

	lengthSquared = vector_length_sq( vector ) ;
	if( lengthSquared > 1.0e-12F ){
		inverse = 1.0F / MGS00_SQRTF( lengthSquared ) ;
		vector->vx *= inverse ;
		vector->vy *= inverse ;
		vector->vz *= inverse ;
		vector->vw *= inverse ;
	}
}

static void rig_cross( FVECTOR *out, FVECTOR const *a,
	FVECTOR const *b )
{
	FVECTOR value ;

	value.vx = a->vy * b->vz - a->vz * b->vy ;
	value.vy = a->vz * b->vx - a->vx * b->vz ;
	value.vz = a->vx * b->vy - a->vy * b->vx ;
	value.vw = 0.0F ;
	*out = value ;
}

static float rig_distance( FVECTOR const *a, FVECTOR const *b )
{
	FVECTOR difference ;

	sub_vector( &difference, a, b ) ;
	return MGS00_SQRTF( vector_length_sq( &difference ) ) ;
}

static float rig_step_toward( float value, float target, float step )
{
	if( value < target ){
		value += step ;
		if( value > target ) value = target ;
	}else if( value > target ){
		value -= step ;
		if( value < target ) value = target ;
	}
	return value ;
}

static void motion_apply_adjustments(
	MGS00_MOTION *motion, AN_MODEL *model )

{
	FVECTOR *rotation, *adjustment ;
	long64 mask ;
	int count ;

	if( model == NULL ) return ;
	count = motion->jointCount ;
	rotation = motion->absoluteRotations ;
	adjustment = motion->adjustments ;
	mask = ( long64 )motion->adjustmentMask ;
	while( count-- > 0 ){
		if( ( mask & 1 ) != 0 ){
			MT_QuatFromVectors( rotation, adjustment, rotation ) ;
		}
		mask >>= 1 ;
		rotation++ ;
		adjustment++ ;
	}
}

static void rig_apply_motion_adjustments( MGS00_MOTION *motion,
	AN_MODEL *model )
{
	motion_apply_adjustments(
		motion, model ) ;
}

static void rig_joint_matrix( FMATRIX *out, MGS00_CHARACTER_RIG *rig,
	int joint )
{
	MGS00_MOTION *motion ;
	AN_SKELETON *skeleton ;
	FMATRIX rotation ;
	FVECTOR total, translated ;

	motion = rig->motion ;
	MT_QuatToMatrix( out, &motion->absoluteRotations[ joint ] ) ;
	total.vx = 0.0F ;
	total.vy = 0.0F ;
	total.vz = 0.0F ;
	total.vw = 0.0F ;
	while( joint != 0 ){
		skeleton = &rig->model->skeleton[ joint ] ;
		joint = skeleton->parentIndex ;
		MT_QuatToMatrix( &rotation,
			&motion->absoluteRotations[ joint ] ) ;
		rig_apply_matrix( &translated, &rotation, &skeleton->trans ) ;
		total.vx += translated.vx ;
		total.vy += translated.vy ;
		total.vz += translated.vz ;
		total.vw += translated.vw ;
	}
	*( FVECTOR * )out->m[ 3 ] = total ;
	out->m[ 3 ][ 3 ] = 1.0F ;
}

static void rig_chain_matrix( FMATRIX *out, MGS00_CHARACTER_RIG *rig,
	int joint )
{
	MGS00_MOTION *motion ;
	AN_SKELETON *skeleton ;
	FMATRIX rotation ;
	FVECTOR total, translated ;

	motion = rig->motion ;
	MT_QuatToMatrix( out, &motion->absoluteRotations[ joint ] ) ;
	total.vx = 0.0F ;
	total.vy = 0.0F ;
	total.vz = 0.0F ;
	total.vw = 1.0F ;
	while( joint != 0 ){
		skeleton = &rig->model->skeleton[ joint ] ;
		joint = skeleton->parentIndex ;
		MT_QuatToMatrix( &rotation,
			&motion->absoluteRotations[ joint ] ) ;
		rig_apply_matrix( &translated, &rotation, &skeleton->trans ) ;
		total.vx += translated.vx ;
		total.vy += translated.vy ;
		total.vz += translated.vz ;
	}
	*( FVECTOR * )out->m[ 3 ] = total ;
}

static void rig_append_joint_matrix( FMATRIX *out, FMATRIX const *parent,
	MGS00_CHARACTER_RIG *rig, int joint )
{
	MGS00_MOTION *motion ;
	FVECTOR translation ;

	motion = rig->motion ;
	MT_QuatToMatrix( out, &motion->absoluteRotations[ joint ] ) ;
	rig_apply_matrix( &translation, parent,
		&rig->model->skeleton[ joint ].trans ) ;
	*( FVECTOR * )out->m[ 3 ] = translation ;
}

static void rig_build_solver_chain( MGS00_CHARACTER_RIG *rig,
	MGS00_RIG_SOLVER_NODE *nodes, int firstJoint,
	int count )
{
	MGS00_MOTION *motion ;
	FMATRIX inverse ;
	FVECTOR previous, next, axis, unitX ;
	int parent, index, joint ;

	motion = rig->motion ;
	parent = rig->model->skeleton[ firstJoint ].parentIndex ;
	rig_chain_matrix( &nodes[ 0 ].matrix, rig, parent ) ;
	nodes[ 0 ].translation.vx = 0.0F ;
	nodes[ 0 ].translation.vy = 0.0F ;
	nodes[ 0 ].translation.vz = 0.0F ;
	nodes[ 0 ].translation.vw = 0.0F ;
	nodes[ 0 ].rotation = motion->absoluteRotations[ parent ] ;
	for( index = 1 ; index < count ; index++ ){
		joint = firstJoint + index - 1 ;
		rig_append_joint_matrix( &nodes[ index ].matrix,
			&nodes[ index - 1 ].matrix, rig, joint ) ;
		nodes[ index ].translation =
			rig->model->skeleton[ joint ].trans ;
		MGS00_QuatInverse( &axis,
			&motion->absoluteRotations[
				rig->model->skeleton[ joint ].parentIndex ] ) ;
		MT_QuatFromVectors( &nodes[ index ].rotation, &axis,
			&motion->absoluteRotations[ joint ] ) ;
	}
	for( index = 0 ; index < count ; index++ ){
		mul_matrix( &nodes[ index ].matrix, &rig->rootMatrix,
			&nodes[ index ].matrix ) ;
	}
	unitX.vx = 1.0F ;
	unitX.vy = 0.0F ;
	unitX.vz = 0.0F ;
	unitX.vw = 0.0F ;
	for( index = 1 ; index < count - 1 ; index++ ){
		if( index == 1 ){
			rig_apply_matrix( &axis, &nodes[ 0 ].matrix, &unitX ) ;
		}else{
			sub_vector( &previous,
				( FVECTOR * )nodes[ index ].matrix.m[ 3 ],
				( FVECTOR * )nodes[ index - 1 ].matrix.m[ 3 ] ) ;
			sub_vector( &next,
				( FVECTOR * )nodes[ index + 1 ].matrix.m[ 3 ],
				( FVECTOR * )nodes[ index ].matrix.m[ 3 ] ) ;
			rig_cross( &axis, &previous, &next ) ;
		}
		MT_InversMatrix( &inverse, &nodes[ index ].matrix ) ;
		axis.vw = 0.0F ;
		rig_apply_matrix( &nodes[ index ].axis, &inverse, &axis ) ;
		nodes[ index ].axis.vw = 0.0F ;
		rig_normalize( &nodes[ index ].axis ) ;
	}
}

static int rig_solve_solver_chain( MGS00_RIG_SOLVER_NODE *nodes,
	int count, FVECTOR const *target, int constrained )

{
	FMATRIX inverse, local, matrix ;
	FVECTOR toEnd, toTarget, from, to, adjustment, axisAngle ;
	int index, rebuild ;

	for( index = count - 2 ; index > 0 ; index-- ){
		sub_vector( &toEnd,
			( FVECTOR * )nodes[ count - 1 ].matrix.m[ 3 ],
			( FVECTOR * )nodes[ index ].matrix.m[ 3 ] ) ;
		sub_vector( &toTarget, target,
			( FVECTOR * )nodes[ index ].matrix.m[ 3 ] ) ;
		toEnd.vw = 0.0F ;
		toTarget.vw = 0.0F ;
		MT_InversMatrix( &inverse, &nodes[ index ].matrix ) ;
		rig_apply_matrix( &from, &inverse, &toEnd ) ;
		rig_apply_matrix( &to, &inverse, &toTarget ) ;
		from.vw = 0.0F ;
		to.vw = 0.0F ;
		if( constrained != 0 ){
			from.vy = 0.0F ;
			to.vy = 0.0F ;
		}
		rig_normalize( &from ) ;
		rig_normalize( &to ) ;
		MGS00_QuatBetween( &adjustment, &from, &to ) ;
		if( constrained != 0 ){
			MGS00_QuatToAxisAngle( &axisAngle, &adjustment ) ;
			axisAngle.vx = nodes[ index ].axis.vx ;
			axisAngle.vy = nodes[ index ].axis.vy ;
			axisAngle.vz = nodes[ index ].axis.vz ;
			MGS00_QuatSetValue( &adjustment, &axisAngle ) ;
		}
		MT_QuatFromVectors( &nodes[ index ].rotation,
			&nodes[ index ].rotation, &adjustment ) ;
		matrix = nodes[ index - 1 ].matrix ;
		for( rebuild = index ; rebuild < count ; rebuild++ ){
			MT_QuatToMatrix( &local, &nodes[ rebuild ].rotation ) ;
			*( FVECTOR * )local.m[ 3 ] = nodes[ rebuild ].translation ;
			mul_matrix( &matrix, &matrix, &local ) ;
			nodes[ rebuild ].matrix = matrix ;
		}
		if( rig_distance(
			( FVECTOR * )nodes[ count - 1 ].matrix.m[ 3 ],
			target ) <= 10.0F ) return 1 ;
	}
	return 0 ;
}

static void rig_measure_channel( MGS00_CHARACTER_RIG *rig,
	MGS00_RIG_CHANNEL *channel )
{
	FMATRIX jointMatrix, inverse ;
	FVECTOR jointPosition, direction, local, horizontal ;
	float length, horizontalLength, angle ;

	rig_joint_matrix( &jointMatrix, rig, 3 ) ;
	rig_apply_matrix( &jointPosition, &rig->rootMatrix,
		( FVECTOR * )jointMatrix.m[ 3 ] ) ;
	sub_vector( &direction, &channel->position, &jointPosition ) ;
	direction.vw = 0.0F ;
	MT_InversMatrix( &inverse, &rig->rootMatrix ) ;
	rig_apply_matrix( &local, &inverse, &direction ) ;
	local.vw = 0.0F ;
	horizontal.vx = local.vx ;
	horizontal.vy = 0.0F ;
	horizontal.vz = local.vz ;
	horizontal.vw = 0.0F ;
	horizontalLength = MGS00_SQRTF( vector_length_sq( &horizontal ) ) ;
	if( horizontal.vx == 0.0F && horizontal.vz == 0.0F ){
		horizontal.vz = 1.0F ;
	}
	rig_normalize( &horizontal ) ;
	angle = GS_Acosf( horizontal.vz ) ;
	if( horizontal.vx < 0.0F ) angle = -angle ;
	channel->targetAngle0 = angle * ( 180.0F / 3.1415927F ) ;
	length = MGS00_SQRTF( vector_length_sq( &local ) ) ;
	angle = 0.0F ;
	if( length != 0.0F ){
		angle = GS_Acosf( horizontalLength / length ) ;
		if( local.vy < 0.0F ) angle = -angle ;
	}
	channel->targetAngle1 = angle * ( 180.0F / 3.1415927F ) ;
}

static void rig_apply_axis_rotation( FVECTOR *rotation, float x,
	float y, float z, float degrees )
{
	FVECTOR axisAngle, quaternion ;

	axisAngle.vx = x ;
	axisAngle.vy = y ;
	axisAngle.vz = z ;
	axisAngle.vw = degrees * 0.017453292F ;
	MGS00_QuatSetValue( &quaternion, &axisAngle ) ;
	MT_QuatFromVectors( rotation, &quaternion, rotation ) ;
}

static void rig_feedback_solver_chain( MGS00_CHARACTER_RIG *rig,
	MGS00_RIG_SOLVER_NODE *nodes, int firstJoint, int count )
{
	MGS00_MOTION *motion ;
	int index, joint, parent ;

	motion = rig->motion ;
	for( index = 1 ; index < count - 1 ; index++ ){
		joint = firstJoint + index - 1 ;
		parent = rig->model->skeleton[ joint ].parentIndex ;
		MT_QuatFromVectors( &motion->absoluteRotations[ joint ],
			&motion->absoluteRotations[ parent ],
			&nodes[ index ].rotation ) ;
	}
}

static int rig_solve_leg( MGS00_CHARACTER_RIG *rig, int side,
	FVECTOR const *target, int iterations, FMATRIX *saved,
	int constrained )
{
	MGS00_RIG_SOLVER_NODE nodes[ 4 ] ;
	FVECTOR bendAxis, bend ;
	int firstJoint, iteration, solved ;

	firstJoint = side == 1 ? 19 : 15 ;
	rig_build_solver_chain( rig, nodes, firstJoint, 4 ) ;
	bendAxis.vx = 1.0F ;
	bendAxis.vy = 0.0F ;
	bendAxis.vz = 0.0F ;
	bendAxis.vw = -0.78539819F ;
	MGS00_QuatSetValue( &bend, &bendAxis ) ;
	MT_QuatFromVectors( &nodes[ 1 ].rotation,
		&nodes[ 1 ].rotation, &bend ) ;
	solved = 0 ;
	for( iteration = 0 ; iteration < iterations && solved == 0 ;
		iteration++ ){
			solved = rig_solve_solver_chain( nodes, 4, target,
			constrained ) ;
	}
	( void )saved ;
	if( ( rig->matrixState[ 0 ] & 4 ) == 0 ){
		rig_feedback_solver_chain( rig, nodes, firstJoint, 4 ) ;
	}
	return solved ;
}

static void rig_build_joint_correction( MGS00_RIG_SOLVER_NODE *nodes,
	int joint, MGS00_CHARACTER_RIG *rig, FVECTOR *correction )

{
	MGS00_MOTION *motion ;
	FMATRIX parent, current, next, end, inverse, local ;
	FVECTOR from, to, localFrom, localTo, between ;
	FVECTOR inverseRotation, relative ;
	int parentJoint ;

	motion = rig->motion ;
	parentJoint = rig->model->skeleton[ joint ].parentIndex ;
	rig_chain_matrix( &parent, rig, parentJoint ) ;
	rig_append_joint_matrix( &current, &parent, rig, joint ) ;
	rig_append_joint_matrix( &next, &current, rig, joint + 1 ) ;
	rig_append_joint_matrix( &end, &next, rig, joint + 2 ) ;
	mul_matrix( &parent, &rig->rootMatrix, &parent ) ;
	mul_matrix( &current, &rig->rootMatrix, &current ) ;
	mul_matrix( &next, &rig->rootMatrix, &next ) ;
	mul_matrix( &end, &rig->rootMatrix, &end ) ;
	sub_vector( &from, ( FVECTOR * )next.m[ 3 ],
		( FVECTOR * )current.m[ 3 ] ) ;
	sub_vector( &to, ( FVECTOR * )end.m[ 3 ],
		( FVECTOR * )current.m[ 3 ] ) ;
	MT_InversMatrix( &inverse, &current ) ;
	from.vw = 0.0F ;
	to.vw = 0.0F ;
	rig_apply_matrix( &localFrom, &inverse, &from ) ;
	rig_apply_matrix( &localTo, &inverse, &to ) ;
	localFrom.vw = 0.0F ;
	localTo.vw = 0.0F ;
	rig_normalize( &localFrom ) ;
	rig_normalize( &localTo ) ;
	MGS00_QuatBetween( &between, &localTo, &localFrom ) ;
	MGS00_QuatInverse( correction, &between ) ;
	nodes[ 0 ].translation = rig->model->skeleton[ joint ].trans ;
	nodes[ 0 ].translation.vw = 1.0F ;
	MGS00_QuatInverse( &inverseRotation,
		&motion->absoluteRotations[ parentJoint ] ) ;
	MT_QuatFromVectors( &relative, &inverseRotation,
		&motion->absoluteRotations[ joint ] ) ;
	MT_QuatFromVectors( &nodes[ 0 ].rotation, &relative, &between ) ;
	MT_QuatToMatrix( &local, &nodes[ 0 ].rotation ) ;
	*( FVECTOR * )local.m[ 3 ] = nodes[ 0 ].translation ;
	mul_matrix( &nodes[ 0 ].matrix, &parent, &local ) ;
	nodes[ 0 ].axis = localFrom ;
	nodes[ 1 ].matrix = end ;
	nodes[ 1 ].translation = localTo ;
	nodes[ 1 ].translation.vw = 1.0F ;
	MGS00_QuatInverse( &inverseRotation,
		&motion->absoluteRotations[ joint ] ) ;
	MT_QuatFromVectors( &nodes[ 1 ].rotation, &inverseRotation,
		&motion->absoluteRotations[ joint + 2 ] ) ;
	nodes[ 1 ].axis = localTo ;
	nodes[ 2 ].matrix = next ;
	nodes[ 3 ].matrix = end ;
}

static void rig_apply_leg_solver( MGS00_CHARACTER_RIG *rig,
	FVECTOR const *target, int joint )
{
	MGS00_MOTION *motion ;
	MGS00_RIG_SOLVER_NODE nodes[ 4 ], correctionNodes[ 4 ] ;
	FVECTOR endCorrection, jointCorrection, inverse ;
	int iteration, solved, parent ;

	motion = rig->motion ;
	MGS00_QuatInverse( &inverse,
		&motion->absoluteRotations[ joint + 1 ] ) ;
	MT_QuatFromVectors( &endCorrection, &inverse,
		&motion->absoluteRotations[ joint + 2 ] ) ;
	rig_build_solver_chain( rig, nodes, joint, 4 ) ;
	rig_build_joint_correction( correctionNodes, joint + 1, rig,
		&jointCorrection ) ;
	solved = 0 ;
	for( iteration = 0 ; iteration < 4 && solved == 0 ; iteration++ ){
		solved = rig_solve_solver_chain( nodes, 4, target, 0 ) ;
	}
	parent = rig->model->skeleton[ joint ].parentIndex ;
	MT_QuatFromVectors( &motion->absoluteRotations[ joint ],
		&motion->absoluteRotations[ parent ], &nodes[ 1 ].rotation ) ;
	MT_QuatFromVectors( &motion->absoluteRotations[ joint + 1 ],
		&motion->absoluteRotations[ joint ], &nodes[ 2 ].rotation ) ;
	MT_QuatFromVectors( &motion->absoluteRotations[ joint + 1 ],
		&motion->absoluteRotations[ joint + 1 ], &jointCorrection ) ;
	MT_QuatFromVectors( &motion->absoluteRotations[ joint + 2 ],
		&motion->absoluteRotations[ joint + 1 ], &endCorrection ) ;
}

static void rig_apply_leg_solver_entry( MGS00_CHARACTER_RIG *rig,
	FVECTOR const *target, int joint )
{
	rig_apply_leg_solver( rig, target, joint ) ;
}

static void rig_apply_end_target( MGS00_CHARACTER_RIG *rig,
	MGS00_RIG_CHANNEL *channel )
{
	FMATRIX jointMatrix, world ;
	FVECTOR position ;

	if( channel->angle2 == 0.0F ) return ;
	rig_joint_matrix( &jointMatrix, rig, 14 ) ;
	mul_matrix( &world, &rig->rootMatrix, &jointMatrix ) ;
	rig_apply_matrix( &position, &world, &channel->target ) ;
	rig_apply_leg_solver_entry( rig, &position, 6 ) ;
}

static void rig_set_primary_target( MGS00_CHARACTER_RIG *rig,
	FVECTOR const *target, MGS00_RIG_CHANNEL *channel )

{
	( void )rig ;
	channel->flags = 1 ;
	channel->position = *target ;
}

static void rig_set_upper_target( MGS00_CHARACTER_RIG *rig,
	FVECTOR const *target, MGS00_RIG_CHANNEL *channel )

{
	( void )rig ;
	channel->flags = 2 ;
	channel->position = *target ;
}

void MGS00_RigSetPrimaryTarget( MGS00_CHARACTER_RIG *rig,
	FVECTOR const *target )
{
	rig_set_primary_target( rig, target, &rig->channels[ 0 ] ) ;
}

void MGS00_RigSetUpperTarget( MGS00_CHARACTER_RIG *rig,
	FVECTOR const *target )
{
	rig_set_upper_target( rig, target, &rig->channels[ 1 ] ) ;
}

void MGS00_RigSetBothTargets( MGS00_CHARACTER_RIG *rig,
	FVECTOR const *target )
{
	rig_set_primary_target( rig, target, &rig->channels[ 0 ] ) ;
	rig_set_upper_target( rig, target, &rig->channels[ 1 ] ) ;
}

static void rig_apply_body_pitch( MGS00_CHARACTER_RIG *rig,
	MGS00_RIG_CHANNEL *channel )
{
	MGS00_MOTION *motion ;
	int joint ;

	motion = rig->motion ;
	rig_apply_axis_rotation( &motion->absoluteRotations[ 1 ],
		-1.0F, 0.0F, 0.0F, channel->angle1 * 0.5F ) ;
	rig_apply_axis_rotation( &motion->absoluteRotations[ 2 ],
		-1.0F, 0.0F, 0.0F, channel->angle1 * 0.5F ) ;
	for( joint = 5 ; joint <= 14 ; joint++ ){
		rig_apply_axis_rotation( &motion->absoluteRotations[ joint ],
			-1.0F, 0.0F, 0.0F, channel->angle1 + channel->angle2 ) ;
	}

}

static void rig_apply_body_yaw( MGS00_CHARACTER_RIG *rig,
	MGS00_RIG_CHANNEL *channel )
{
	MGS00_MOTION *motion ;
	int joint ;

	motion = rig->motion ;
	rig_apply_axis_rotation( &motion->absoluteRotations[ 0 ],
		0.0F, 1.0F, 0.0F, channel->angle0 / 1.5F ) ;
	rig_apply_axis_rotation( &motion->absoluteRotations[ 1 ],
		0.0F, 1.0F, 0.0F, channel->angle0 ) ;
	for( joint = 2 ; joint <= 14 ; joint++ ){
		rig_apply_axis_rotation( &motion->absoluteRotations[ joint ],
			0.0F, 1.0F, 0.0F, channel->angle0 ) ;
	}
}

static void rig_get_joint_world_position( MGS00_CHARACTER_RIG *rig,
	int joint, FVECTOR *position )
{
	FMATRIX local, world ;

	rig_joint_matrix( &local, rig, joint ) ;
	mul_matrix( &world, &rig->rootMatrix, &local ) ;
	*position = *( FVECTOR * )world.m[ 3 ] ;
}

static void rig_solve_target_pair( MGS00_CHARACTER_RIG *rig,
	FVECTOR const *left, FVECTOR const *right )
{
	MGS00_MOTION *motion ;
	FVECTOR *saved ;
	int side, firstJoint, index, joint, parent ;

	motion = rig->motion ;
	saved = ( FVECTOR * )rig->matrices ;
	if( ( rig->matrixState[ 0 ] & 8 ) == 0 ){
		if( left != NULL ) rig_solve_leg( rig, 0, left, 20,
			rig->matrices, 0 ) ;
		if( right != NULL ) rig_solve_leg( rig, 1, right, 20,
			rig->matrices, 0 ) ;
		rig->matrixState[ 1 ] |= 0x0f ;
		return ;
	}
	for( side = 0 ; side < 2 ; side++ ){
		firstJoint = side == 0 ? 15 : 19 ;
		for( index = 0 ; index < 2 ; index++ ){
			joint = firstJoint + index ;
			parent = rig->model->skeleton[ joint ].parentIndex ;
			MT_QuatFromVectors( &motion->absoluteRotations[ joint ],
				&motion->absoluteRotations[ parent ],
				&saved[ side * 4 + index ] ) ;
		}
	}
	MT_QuatFromVectors( &motion->absoluteRotations[ 21 ],
		&motion->absoluteRotations[ 21 ], &saved[ 7 ] ) ;
	MT_QuatFromVectors( &motion->absoluteRotations[ 17 ],
		&motion->absoluteRotations[ 17 ], &saved[ 3 ] ) ;
}

static void rig_solve_target_pair_entry( MGS00_CHARACTER_RIG *rig,
	FVECTOR const *left, FVECTOR const *right )
{
	rig_solve_target_pair( rig, left, right ) ;
}

static void rig_process_primary_channel( MGS00_CHARACTER_RIG *rig,
	MGS00_RIG_CHANNEL *channel )
{
	MGS00_MOTION *motion ;
	FVECTOR left, right ;
	float yawLimit, pitchLimit, bodyLimit, step ;
	int yawDelta, pitchDelta, forceTarget ;

	motion = rig->motion ;
	rig_measure_channel( rig, channel ) ;
	yawLimit = channel->targetAngle0 ;
	if( yawLimit > 60.0F ) yawLimit = 60.0F ;
	if( yawLimit < -60.0F ) yawLimit = -60.0F ;
	pitchLimit = channel->targetAngle1 > 0.0F ? 25.0F : -90.0F ;
	bodyLimit = channel->targetAngle1 > 0.0F ? 90.0F : -90.0F ;
	step = ( float )( int )channel->step0 ;
	channel->angle0 = rig_step_toward( channel->angle0,
		channel->targetAngle0, step ) ;
	if( channel->angle0 > 60.0F )
		channel->angle0 = rig_step_toward( channel->angle0, 60.0F, step ) ;
	if( channel->angle0 < -60.0F )
		channel->angle0 = rig_step_toward( channel->angle0, -60.0F, step ) ;
	if( channel->angle0 > 60.0F ) channel->angle0 = 60.0F ;
	if( channel->angle0 < -60.0F ) channel->angle0 = -60.0F ;
	step = ( float )( int )channel->step1 ;
	channel->angle1 = rig_step_toward( channel->angle1,
		channel->targetAngle1, step ) ;
	if( pitchLimit > 0.0F && channel->angle1 > pitchLimit )
		channel->angle1 = rig_step_toward( channel->angle1,
			pitchLimit, step ) ;
	if( pitchLimit < 0.0F && channel->angle1 < pitchLimit )
		channel->angle1 = rig_step_toward( channel->angle1,
			pitchLimit, step ) ;
	step = ( float )( int )channel->step2 ;
	channel->angle2 = rig_step_toward( channel->angle2,
		channel->targetAngle1, step ) ;
	if( bodyLimit > 0.0F && channel->angle2 > bodyLimit )
		channel->angle2 = rig_step_toward( channel->angle2,
			bodyLimit, step ) ;
	if( bodyLimit < 0.0F && channel->angle2 < bodyLimit )
		channel->angle2 = rig_step_toward( channel->angle2,
			bodyLimit, step ) ;
	yawDelta = ( int )MGS00_FABSF( yawLimit - channel->angle0 ) ;
	pitchDelta = ( int )MGS00_FABSF( channel->targetAngle1 -
		channel->angle1 ) ;
	if( yawDelta < pitchDelta ){
		channel->step1 = 5.0F ;
		channel->step0 = pitchDelta > 0 ?
			( float )( ( yawDelta * 5 ) / pitchDelta ) : 0.0F ;
	}else{
		channel->step0 = 5.0F ;
		channel->step1 = yawDelta > 0 ?
			( float )( ( pitchDelta * 5 ) / yawDelta ) : 0.0F ;
	}
	if( ( channel->targetAngle1 > 0.0F &&
		channel->targetAngle1 <= pitchLimit ) ||
		( channel->targetAngle1 <= 0.0F &&
		channel->targetAngle1 >= pitchLimit ) ){
		channel->step2 = 0.0F ;
	}else{
		channel->step2 = channel->step1 *
			MGS00_FABSF( channel->targetAngle1 - channel->angle1 ) /
			MGS00_FABSF( pitchLimit ) ;
	}
	forceTarget = ( motion->interpolationMask & 1 ) != 0 ||
		rig->control->mode != rig->control->previousMode ;
	if( forceTarget != 0 && ( rig->flags & 0x100 ) != 0 )
		channel->angle0 = yawLimit ;
	rig_apply_body_pitch( rig, channel ) ;
	rig_get_joint_world_position( rig, 17, &left ) ;
	rig_get_joint_world_position( rig, 21, &right ) ;
	rig_apply_body_yaw( rig, channel ) ;
	{
		u_char state = rig->matrixState[ 0 ] ;
		rig->matrixState[ 0 ] = 0x81 ;
		rig_solve_target_pair_entry( rig, &left, &right ) ;
		rig->matrixState[ 0 ] = state ;
	}
}

static void rig_reset_primary_channel( MGS00_CHARACTER_RIG *rig,
	MGS00_RIG_CHANNEL *channel )
{
	FVECTOR left, right ;
	int yawDelta, pitchDelta ;

	channel->targetAngle0 = 0.0F ;
	channel->targetAngle1 = 0.0F ;
	yawDelta = ( int )MGS00_FABSF( channel->angle0 ) ;
	pitchDelta = ( int )MGS00_FABSF( channel->angle1 ) ;
	channel->angle0 = rig_step_toward( channel->angle0, 0.0F,
		channel->step0 ) ;
	channel->angle1 = rig_step_toward( channel->angle1, 0.0F,
		channel->step1 ) ;
	channel->angle2 = rig_step_toward( channel->angle2, 0.0F,
		channel->step2 ) ;
	if( yawDelta < pitchDelta ){
		channel->step1 = 5.0F ;
		channel->step0 = pitchDelta > 0 ?
			( float )( ( yawDelta * 5 ) / pitchDelta ) : 0.0F ;
	}else{
		channel->step0 = 5.0F ;
		channel->step1 = yawDelta > 0 ?
			( float )( ( pitchDelta * 5 ) / yawDelta ) : 0.0F ;
	}
	if( channel->angle0 == 0.0F && channel->angle1 == 0.0F &&
		channel->angle2 == 0.0F ){
		channel->step0 = 0.0F ;
		channel->step1 = 0.0F ;
		channel->step2 = 0.0F ;
		channel->flags = 0 ;
	}
	rig_apply_body_pitch( rig, channel ) ;
	rig_apply_end_target( rig, channel ) ;
	rig_get_joint_world_position( rig, 17, &left ) ;
	rig_get_joint_world_position( rig, 21, &right ) ;
	rig_apply_body_yaw( rig, channel ) ;
	{
		u_char state = rig->matrixState[ 0 ] ;
		rig->matrixState[ 0 ] = 0x81 ;
		rig_solve_target_pair_entry( rig, &left, &right ) ;
		rig->matrixState[ 0 ] = state ;
	}
}

static void rig_apply_upper_rotations( MGS00_CHARACTER_RIG *rig,
	MGS00_RIG_CHANNEL *channel )
{
	MGS00_MOTION *motion ;

	motion = rig->motion ;
	rig_apply_axis_rotation( &motion->absoluteRotations[ 3 ],
		-1.0F, 0.0F, 0.0F, channel->angle1 * 0.5F ) ;
	rig_apply_axis_rotation( &motion->absoluteRotations[ 4 ],
		-1.0F, 0.0F, 0.0F, channel->angle1 ) ;
	rig_apply_axis_rotation( &motion->absoluteRotations[ 3 ],
		0.0F, 1.0F, 0.0F, channel->angle0 * 0.5F ) ;
	rig_apply_axis_rotation( &motion->absoluteRotations[ 4 ],
		0.0F, 1.0F, 0.0F, channel->angle0 ) ;
}

static void rig_process_upper_channel( MGS00_CHARACTER_RIG *rig,
	MGS00_RIG_CHANNEL *channel )
{
	MGS00_MOTION *motion ;
	float yawTarget, pitchTarget, yawDelta, pitchDelta ;
	float yawLimit, pitchLimit, step ;
	int primaryActive, forceTarget ;

	motion = rig->motion ;
	primaryActive = rig->channels[ 0 ].flags != 0 ;
	rig_measure_channel( rig, channel ) ;
	yawTarget = channel->targetAngle0 ;
	pitchTarget = channel->targetAngle1 ;
	yawLimit = primaryActive != 0 ? 60.0F : 50.0F ;
	pitchLimit = primaryActive != 0 ? 90.0F : 60.0F ;
	if( MGS00_FABSF( yawTarget ) > yawLimit ||
		( pitchTarget > 0.0F && pitchTarget > pitchLimit ) ||
		( pitchTarget <= 0.0F && pitchTarget < -pitchLimit ) ){
		yawTarget = 0.0F ;
		pitchTarget = 0.0F ;
		yawLimit = 0.0F ;
		pitchLimit = 0.0F ;
		channel->targetAngle0 = 0.0F ;
		channel->targetAngle1 = 0.0F ;
	}
	step = ( float )( int )channel->step0 ;
	channel->angle0 = rig_step_toward( channel->angle0, yawTarget, step ) ;
	if( channel->angle0 > yawLimit )
		channel->angle0 = rig_step_toward( channel->angle0,
			yawLimit, step ) ;
	if( channel->angle0 < -yawLimit )
		channel->angle0 = rig_step_toward( channel->angle0,
			-yawLimit, step ) ;
	step = ( float )( int )channel->step1 ;
	channel->angle1 = rig_step_toward( channel->angle1, pitchTarget, step ) ;
	if( pitchTarget > 0.0F && channel->angle1 > pitchLimit )
		channel->angle1 = rig_step_toward( channel->angle1,
			pitchLimit, step ) ;
	if( pitchTarget <= 0.0F && channel->angle1 < -pitchLimit )
		channel->angle1 = rig_step_toward( channel->angle1,
			-pitchLimit, step ) ;
	yawDelta = ( float )( int )MGS00_FABSF(
		yawTarget - channel->angle0 ) ;
	pitchDelta = ( float )( int )MGS00_FABSF(
		pitchTarget - channel->angle1 ) ;
	if( yawDelta < pitchDelta ){
		channel->step1 = 8.0F ;
		channel->step0 = pitchDelta > 0.0F ?
			yawDelta * 8.0F / pitchDelta : 0.0F ;
	}else{
		channel->step0 = 8.0F ;
		channel->step1 = yawDelta > 0.0F ?
			pitchDelta * 8.0F / yawDelta : 0.0F ;
	}
	forceTarget = ( motion->interpolationMask & 1 ) != 0 ||
		rig->control->mode != rig->control->previousMode ;
	if( forceTarget != 0 && ( rig->flags & 0x100 ) != 0 ){
		if( yawTarget > 0.0F ){
			channel->angle0 = yawTarget < yawLimit ? yawTarget : yawLimit ;
		}else{
			channel->angle0 = yawTarget > -yawLimit ? yawTarget : -yawLimit ;
		}
	}
	rig_apply_upper_rotations( rig, channel ) ;
}

static void rig_reset_upper_channel( MGS00_CHARACTER_RIG *rig,
	MGS00_RIG_CHANNEL *channel )
{
	float step ;
	int yawDelta, pitchDelta ;

	channel->targetAngle0 = 0.0F ;
	channel->targetAngle1 = 0.0F ;
	step = ( float )( int )channel->step0 ;
	channel->angle0 = rig_step_toward( channel->angle0, 0.0F, step ) ;
	step = ( float )( int )channel->step1 ;
	channel->angle1 = rig_step_toward( channel->angle1, 0.0F, step ) ;
	yawDelta = ( int )MGS00_FABSF( channel->angle0 ) ;
	pitchDelta = ( int )MGS00_FABSF( channel->angle1 ) ;
	if( yawDelta < pitchDelta ){
		channel->step1 = 8.0F ;
		channel->step0 = pitchDelta > 0 ?
			( float )( ( yawDelta << 3 ) / pitchDelta ) : 0.0F ;
	}else{
		channel->step0 = 8.0F ;
		channel->step1 = yawDelta > 0 ?
			( float )( ( pitchDelta << 3 ) / yawDelta ) : 0.0F ;
	}
	if( channel->angle0 == 0.0F && channel->angle1 == 0.0F ){
		channel->step0 = 0.0F ;
		channel->step1 = 0.0F ;
		channel->flags = 0 ;
	}
	rig_apply_upper_rotations( rig, channel ) ;
}

static void rig_apply_floor_tilt( MGS00_CHARACTER_RIG *rig,
	MGS00_RIG_CHANNEL *channel )
{
	MGS00_MOTION *motion ;
	FVECTOR line[ 3 ], hit, normal, localNormal ;
	FMATRIX inverse ;
	float slope, target, magnitude ;

	motion = rig->motion ;
	if( ( rig->flags & 0x40 ) == 0 ){
		line[ 0 ] = *( FVECTOR * )rig->rootMatrix.m[ 3 ] ;
		line[ 0 ].vy += 1000.0F ;
		line[ 1 ] = line[ 0 ] ;
		line[ 1 ].vy -= 3000.0F ;
		sub_vector( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
		if( COL_LineCheck( line, &hit, 0 ) == 0 ) return ;
		normal = COL_HitPlaneVec ;
	}else{
		normal.vx = rig->floorNormal[ 0 ].vx +
			rig->floorNormal[ 1 ].vx ;
		normal.vy = rig->floorNormal[ 0 ].vy +
			rig->floorNormal[ 1 ].vy ;
		normal.vz = rig->floorNormal[ 0 ].vz +
			rig->floorNormal[ 1 ].vz ;
		normal.vw = 0.0F ;
		rig_normalize( &normal ) ;
	}
	MT_InversMatrix( &inverse, &rig->rootMatrix ) ;
	normal.vw = 0.0F ;
	rig_apply_matrix( &localNormal, &inverse, &normal ) ;
	localNormal.vx = 0.0F ;
	localNormal.vw = 0.0F ;
	rig_normalize( &localNormal ) ;
	slope = GS_Asinf( localNormal.vz ) *
		( 180.0F / 3.1415927F ) ;
	magnitude = MGS00_FABSF( slope ) ;
	if( magnitude < channel->targetAngle0 ){
		target = 0.0F ;
	}else{
		target = slope < 0.0F ? 20.0F : -30.0F ;
		if( magnitude < channel->targetAngle0 + 10.0F ){
			target *= ( magnitude - channel->targetAngle0 ) / 10.0F ;
		}
	}
	channel->targetAngle1 = target ;
	channel->angle1 = rig_step_toward( channel->angle1, target,
		channel->step1 ) ;
	rig_apply_axis_rotation( &motion->absoluteRotations[ 1 ],
		1.0F, 0.0F, 0.0F, channel->angle1 * 0.5F ) ;
	rig_apply_axis_rotation( &motion->absoluteRotations[ 2 ],
		1.0F, 0.0F, 0.0F, channel->angle1 ) ;
}

static void rig_apply_root_channel( MGS00_CHARACTER_RIG *rig,
	MGS00_RIG_CHANNEL *channel )
{
	MGS00_MOTION *motion ;
	FVECTOR offset, worldOffset ;
	float pitch, yaw ;
	int joint ;

	motion = rig->motion ;
	if( channel->targetAngle1 == 0.0F ){
		channel->angle1 = rig_step_toward( channel->angle1, 0.0F,
			channel->step1 ) ;
		channel->angle0 = rig_step_toward( channel->angle0, 0.0F,
			channel->step0 ) ;
	}else{
		channel->angle1 = channel->targetAngle1 ;
		channel->angle0 = channel->targetAngle0 ;
		channel->targetAngle0 = 0.0F ;
		channel->targetAngle1 = 0.0F ;
	}
	channel->angle2 -= channel->step2 ;
	if( channel->angle2 < 0.0F ) channel->angle2 = 0.0F ;
	offset.vx = 0.0F ;
	offset.vy = channel->angle2 ;
	offset.vz = 0.0F ;
	offset.vw = 0.0F ;
	rig_apply_matrix( &worldOffset, &rig->rootMatrix, &offset ) ;
	rig->rootMatrix.m[ 3 ][ 0 ] -= worldOffset.vx ;
	rig->rootMatrix.m[ 3 ][ 1 ] -= worldOffset.vy ;
	rig->rootMatrix.m[ 3 ][ 2 ] -= worldOffset.vz ;
	pitch = channel->angle1 ;
	rig_apply_axis_rotation( &motion->absoluteRotations[ 1 ],
		-1.0F, 0.0F, 0.0F, pitch / 10.0F ) ;
	for( joint = 2 ; joint <= 4 ; joint++ ){
		rig_apply_axis_rotation( &motion->absoluteRotations[ joint ],
			-1.0F, 0.0F, 0.0F, pitch ) ;
	}
	for( joint = 5 ; joint <= 14 ; joint++ ){
		rig_apply_axis_rotation( &motion->absoluteRotations[ joint ],
			-1.0F, 0.0F, 0.0F,
			( rig->channels[ 0 ].flags == 0 ) ? pitch / 3.0F : pitch ) ;
	}
	yaw = channel->angle0 ;
	rig_apply_axis_rotation( &motion->absoluteRotations[ 1 ],
		0.0F, 1.0F, 0.0F, yaw * 0.5F ) ;
	for( joint = 2 ; joint <= 4 ; joint++ ){
		rig_apply_axis_rotation( &motion->absoluteRotations[ joint ],
			0.0F, 1.0F, 0.0F, yaw ) ;
	}
	for( joint = 5 ; joint <= 14 ; joint++ ){
		rig_apply_axis_rotation( &motion->absoluteRotations[ joint ],
			0.0F, 1.0F, 0.0F, yaw / 3.0F ) ;
	}
	if( channel->angle0 == 0.0F && channel->angle1 == 0.0F &&
		channel->angle2 == 0.0F ) channel->flags = 0 ;
}

static int rig_sample_foot_floor( MGS00_CHARACTER_RIG *rig, int joint,
	FVECTOR *point, FVECTOR *normal )
{
	FMATRIX foot ;
	FVECTOR line[ 3 ], hit ;

	rig_chain_matrix( &foot, rig, joint ) ;
	mul_matrix( &foot, &rig->rootMatrix, &foot ) ;
	line[ 0 ] = *( FVECTOR * )foot.m[ 3 ] ;
	line[ 0 ].vx += foot.m[ 2 ][ 0 ] * 60.0F ;
	line[ 0 ].vy += foot.m[ 2 ][ 1 ] * 60.0F + 1000.0F ;
	line[ 0 ].vz += foot.m[ 2 ][ 2 ] * 60.0F ;
	line[ 1 ] = line[ 0 ] ;
	line[ 1 ].vy -= 4000.0F ;
	sub_vector( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
	if( COL_LineCheck( line, &hit, 0 ) == 0 ){
		*point = line[ 1 ] ;
		point->vy -= 10000.0F ;
		return 0 ;
	}
	*point = hit ;
	*normal = COL_HitPlaneVec ;
	return 1 ;
}

static void rig_place_feet( MGS00_CHARACTER_RIG *rig )

{
	FVECTOR centerLine[ 3 ], centerHit, leftTarget, rightTarget ;
	FVECTOR leftPoint, rightPoint, leftNormal, rightNormal ;
	FVECTOR leftCurrent, rightCurrent ;
	float centerHeight, rootAdjustment ;
	int leftHit, rightHit, leftNeedsSolve, rightNeedsSolve ;

	leftNormal = rig->floorNormal[ 0 ] ;
	rightNormal = rig->floorNormal[ 1 ] ;
	rightHit = rig_sample_foot_floor( rig, 21, &rightPoint,
		&rightNormal ) ;
	leftHit = rig_sample_foot_floor( rig, 17, &leftPoint,
		&leftNormal ) ;
	if( rightHit == 0 || ( rig->matrixState[ 0 ] & 2 ) == 0 ){
		rig->floorPoint[ 1 ] = rightPoint ;
		if( rightHit != 0 ) rig->floorNormal[ 1 ] = rightNormal ;
	}
	if( leftHit == 0 || ( rig->matrixState[ 0 ] & 2 ) == 0 ){
		rig->floorPoint[ 0 ] = leftPoint ;
		if( leftHit != 0 ) rig->floorNormal[ 0 ] = leftNormal ;
	}
	centerLine[ 0 ] = *( FVECTOR * )rig->model->local.m[ 3 ] ;
	centerLine[ 1 ] = centerLine[ 0 ] ;
	centerLine[ 1 ].vy -= 4000.0F ;
	sub_vector( &centerLine[ 2 ], &centerLine[ 1 ], &centerLine[ 0 ] ) ;
	if( COL_LineCheck( centerLine, &centerHit, 0 ) != 0 ){
		centerHeight = centerHit.vy ;
	}else{
		centerHeight = ( leftPoint.vy + rightPoint.vy ) * 0.5F ;
	}
	if( MGS00_FABSF( leftPoint.vy - centerHeight ) > 750.0F )
		leftPoint.vy = centerHeight ;
	if( MGS00_FABSF( rightPoint.vy - centerHeight ) > 750.0F )
		rightPoint.vy = centerHeight ;
	if( rightNormal.vy == 1.0F && leftNormal.vy == 1.0F ) return ;
	rootAdjustment = ( leftPoint.vy < rightPoint.vy ?
		leftPoint.vy : rightPoint.vy ) -
		( rig->rootMatrix.m[ 3 ][ 1 ] - rig->motionRootHeight ) ;
	if( rootAdjustment > 0.0F ) rootAdjustment = 0.0F ;
	rig->rootMatrix.m[ 3 ][ 1 ] += rootAdjustment ;
	rig->motionRootHeight += rootAdjustment ;
	rig_get_joint_world_position( rig, 17, &leftCurrent ) ;
	rig_get_joint_world_position( rig, 21, &rightCurrent ) ;
	leftTarget = leftCurrent ;
	rightTarget = rightCurrent ;
	leftTarget.vy = leftPoint.vy + rig->limit3 ;
	rightTarget.vy = rightPoint.vy + rig->limit3 ;
	leftNeedsSolve = leftCurrent.vy <= leftTarget.vy - rig->limit2 ||
		( ( rig->matrixState[ 0 ] & 2 ) != 0 &&
		leftTarget.vy + rig->limit2 <= leftCurrent.vy ) ;
	rightNeedsSolve = rightCurrent.vy <= rightTarget.vy - rig->limit2 ||
		( ( rig->matrixState[ 0 ] & 2 ) != 0 &&
		rightTarget.vy + rig->limit2 <= rightCurrent.vy ) ;
	if( rig->motionRootHeight < 750.0F &&
		MGS00_FABSF( rightPoint.vy - leftPoint.vy ) > 300.0F ){
		leftNeedsSolve = leftNeedsSolve && leftPoint.vy < rightPoint.vy ;
		rightNeedsSolve = rightNeedsSolve && leftPoint.vy >= rightPoint.vy ;
	}
	if( rightHit != 0 && rightNeedsSolve != 0 ){
		rig_solve_leg( rig, 1, &rightTarget, 20, rig->matrices, 0 ) ;
		rig->matrixState[ 1 ] |= 1 ;
	}
	if( leftHit != 0 && leftNeedsSolve != 0 ){
		rig_solve_leg( rig, 0, &leftTarget, 20, rig->matrices, 0 ) ;
		rig->matrixState[ 1 ] |= 4 ;
	}
}

static void rig_update_floor_state( MGS00_CHARACTER_RIG *rig )

{
	MGS00_MOTION *motion ;
	signed char rightX, rightY ;

	motion = rig->motion ;
	rig->matrixState[ 2 ] = rig->matrixState[ 1 ] ;
	rig->matrixState[ 1 ] = 0 ;
	rightX = ( signed char )GV_PadData[ 0 ].rightDx ;
	rightY = ( signed char )GV_PadData[ 0 ].rightDy ;
	if( rightX >= -48 && rightX <= 48 &&
		rightY >= -48 && rightY <= 48 ){
		rig->matrixState[ 0 ] = ( u_char )(
			( rig->matrixState[ 0 ] & 0x80 ) |
			( ( motion->interpolationMask & 1 ) == 0 ? 2 : 1 ) ) ;
	}else{
		rig->matrixState[ 0 ] = ( u_char )(
			( rig->matrixState[ 0 ] & 0x80 ) | 1 ) ;
	}
	rig_place_feet( rig ) ;
}

static void rig_process_channels( MGS00_CHARACTER_RIG *rig )

{
	u_int flags ;

	flags = rig->flags ;
	if( ( flags & 0x200 ) != 0 &&
		( rig->channels[ 2 ].flags & 4 ) != 0 ){
		rig_apply_floor_tilt( rig, &rig->channels[ 2 ] ) ;
	}
	if( ( flags & 0x80 ) != 0 ){
		if( ( rig->channels[ 0 ].flags & 1 ) != 0 ){
			rig_process_primary_channel( rig, &rig->channels[ 0 ] ) ;
		}else if( ( rig->channels[ 0 ].flags & 0x10 ) != 0 ){
			rig_reset_primary_channel( rig, &rig->channels[ 0 ] ) ;
		}
		if( ( rig->channels[ 1 ].flags & 2 ) != 0 ){
			rig_process_upper_channel( rig, &rig->channels[ 1 ] ) ;
		}else if( ( rig->channels[ 1 ].flags & 0x20 ) != 0 ){
			rig_reset_upper_channel( rig, &rig->channels[ 1 ] ) ;
		}
	}
	if( ( flags & 0x400 ) != 0 &&
		( rig->channels[ 3 ].flags & 8 ) != 0 ){
		rig_apply_root_channel( rig, &rig->channels[ 3 ] ) ;
	}
}

static void rig_process_channels_entry(
	MGS00_CHARACTER_RIG *rig )
{
	rig_process_channels( rig ) ;
}

static void rig_update_floor_state_entry(
	MGS00_CHARACTER_RIG *rig )
{
	rig_update_floor_state( rig ) ;
}

static void rig_write_leg_rotations( MGS00_CHARACTER_RIG *rig )

{
	static int const joints[ 6 ] = { 19, 20, 21, 15, 16, 17 } ;
	MGS00_MOTION *motion ;
	int index ;

	motion = rig->motion ;
	for( index = 0 ; index < 6 ; index++ ){
		rig->vectors[ index ] = motion->absoluteRotations[ joints[ index ] ] ;
	}
}

void MGS00_RigBeforeMotion(
	MGS00_CHARACTER_RIG *rig )
{
	rig->rootMatrix = rig->model->local ;
	rig->motionRootHeight = rig->motion->rootHeight ;
	if( ( rig->flags & 0x40 ) != 0 ){
		rig_update_floor_state_entry( rig ) ;
		rig_write_leg_rotations( rig ) ;
	}
	if( ( rig->flags & 0x680 ) != 0 ){
		rig_process_channels_entry( rig ) ;
		rig_write_leg_rotations( rig ) ;
	}
	rig_apply_motion_adjustments( rig->motion, rig->model ) ;
}

static void rig_capture_chain_rotations( MGS00_EXPANDED_RIG *work,
	MGS00_RIG_JOINT *joints )
{
	MGS00_MOTION *motion ;
	MGS00_RIG_JOINT *joint ;
	FVECTOR rotation, inverse ;
	int index ;

	motion = work->owner->motion ;
	for( index = 1 ; index < joints[ 0 ].totalJoints - 1 ; index++ ){
		joint = &joints[ index ] ;
		if( joint->parentIndex == -1 ){
			rotation = motion->absoluteRotations[ joint->jointIndex ] ;
		}else{
			MGS00_QuatInverse( &inverse,
				&motion->absoluteRotations[ joint->parentIndex ] ) ;
			MT_QuatFromVectors( &rotation, &inverse,
				&motion->absoluteRotations[ joint->jointIndex ] ) ;
		}
		joint->base = rotation ;
		joint->rotate = rotation ;
	}
}

static void rig_write_chain_rotations( MGS00_EXPANDED_RIG *work,
	MGS00_RIG_JOINT *joints )
{
	MGS00_MOTION *motion ;
	MGS00_RIG_JOINT *joint ;
	int index ;

	motion = work->owner->motion ;
	for( index = 1 ; index < joints[ 0 ].totalJoints - 1 ; index++ ){
		joint = &joints[ index ] ;
		MT_QuatFromVectors(
			&motion->absoluteRotations[ joint->jointIndex ],
			&motion->absoluteRotations[ joint->parentIndex ],
			&joint->rotate ) ;
	}
}

static void rig_get_joint_position( FVECTOR *position, AN_MODEL *model,
	int joint )
{
	*position = *( FVECTOR * )model->worldMats[ joint ].m[ 3 ] ;
}

static int rig_limit_target( float distance, FVECTOR *position,
	FVECTOR const *target )
{
	FVECTOR difference ;

	sub_vector( &difference, position, target ) ;
	if( distance * distance < vector_length_sq( &difference ) ){
		*position = *target ;
		return 1 ;
	}
	return 0 ;
}

static void rig_update_target( MGS00_EXPANDED_RIG *work,
	MGS00_RIG_JOINT *joints,
	MGS00_RIG_TARGET *target )
{
	FVECTOR line[ 3 ] ;
	FVECTOR hit, desired, difference ;
	int joint ;

	if( work->mode == 1 ){
		desired = target->previousPosition ;
		line[ 0 ] = desired ;
		line[ 0 ].vy -= 800.0F ;
		line[ 1 ] = desired ;
		line[ 1 ].vy += 800.0F ;
		sub_vector( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
		if( COL_LineCheck( line, &hit, 0 ) != 0 ){
			hit.vy += 150.0F ;
			sub_vector( &difference, &desired, &hit ) ;
			if( 20.0F < MGS00_SQRTF(
			    vector_length_sq( &difference ) ) ){
				if( hit.vy < desired.vy ) desired.vy -= 20.0F ;
				else if( desired.vy < hit.vy ) desired.vy += 20.0F ;
			}
		}
	}else{
		joint = joints[ joints[ 0 ].totalJoints - 1 ].jointIndex ;
		rig_get_joint_position( &desired, work->model, joint ) ;
		desired.vx += target->impactOffset.vx ;
		desired.vy += target->impactOffset.vy ;
		desired.vz += target->impactOffset.vz ;
		target->impactOffset.vx *= 0.8F ;
		target->impactOffset.vy *= 0.8F ;
		target->impactOffset.vz *= 0.8F ;
	}
	if( rig_limit_target( 5.0F, &target->position, &desired ) == 0 ){
		work->transitionEnabled |= 1 ;
	}
}

void MGS00_RigAfterMotion(
	MGS00_CHARACTER_RIG *rig )
{
	MGS00_MOTION *motion ;
	MGS00_EXPANDED_RIG *work ;
	FVECTOR difference, *rootPosition ;
	u_int flags ;

	if( rig == NULL || rig->allocation == NULL ) return ;
	work = rig->allocation ;
	flags = work->flags ;
	if( flags == 0 ) return ;
	motion = rig->motion ;

	if( ( int )flags < 0 ){
		rig_init_target( work, &work->headTarget,
			( FVECTOR * )work->model->worldMats[ 4 ].m[ 3 ] ) ;
		rig_init_target( work, &work->rightArmTarget,
			( FVECTOR * )work->model->worldMats[ 14 ].m[ 3 ] ) ;
		rig_init_target( work, &work->leftArmTarget,
			( FVECTOR * )work->model->worldMats[ 9 ].m[ 3 ] ) ;
		rig_init_target( work, &work->rightLegTarget,
			( FVECTOR * )work->model->worldMats[ 21 ].m[ 3 ] ) ;
		rig_init_target( work, &work->leftLegTarget,
			( FVECTOR * )work->model->worldMats[ 17 ].m[ 3 ] ) ;
		flags = ( flags & 0x7fffffffU ) | 0x40000000U ;
		work->flags = flags ;
	}
	if( flags & 0x40000000U ){
		rig_capture_chain_rotations( work, work->rightArm ) ;
		rig_capture_chain_rotations( work, work->rightLeg ) ;
		rig_capture_chain_rotations( work, work->leftArm ) ;
		rig_capture_chain_rotations( work, work->leftLeg ) ;
		rig_capture_chain_rotations( work, work->head ) ;
		flags &= ~0x40000000U ;
		work->flags = flags ;
	}

	if( flags & 0x10 ){
		rig_update_target( work, work->head, &work->headTarget ) ;
		flags = work->flags ;
	}
	if( flags & 8 ){
		rig_update_target( work, work->rightArm,
			&work->rightArmTarget ) ;
		flags = work->flags ;
	}
	if( flags & 4 ){
		rig_update_target( work, work->leftArm,
			&work->leftArmTarget ) ;
		flags = work->flags ;
	}
	if( flags & 2 ){
		rig_update_target( work, work->rightLeg,
			&work->rightLegTarget ) ;
		flags = work->flags ;
	}
	if( flags & 1 ){
		rig_update_target( work, work->leftLeg,
			&work->leftLegTarget ) ;
		flags = work->flags ;
	}

	if( flags & 0x10 ){
		rig_calculate_chain( work->head, &work->headTarget,
			work->model, 2 ) ;
		rig_write_chain_rotations( work, work->head ) ;
		motion->absoluteRotations[ 4 ] = motion->absoluteRotations[ 3 ] ;
		MGS00_MotionSync( rig->motion, work->model ) ;
		flags = work->flags ;
	}
	if( flags & 2 ){
		rig_calculate_chain( work->rightLeg, &work->rightLegTarget,
			work->model, 2 ) ;
		rig_write_chain_rotations( work, work->rightLeg ) ;
		motion->absoluteRotations[ 21 ] = motion->absoluteRotations[ 20 ] ;
		flags = work->flags ;
	}
	if( flags & 1 ){
		rig_calculate_chain( work->leftLeg, &work->leftLegTarget,
			work->model, 2 ) ;
		rig_write_chain_rotations( work, work->leftLeg ) ;
		motion->absoluteRotations[ 17 ] = motion->absoluteRotations[ 16 ] ;
		flags = work->flags ;
	}
	if( flags & 8 ){
		rig_calculate_chain( work->rightArm, &work->rightArmTarget,
			work->model, 3 ) ;
		rig_write_chain_rotations( work, work->rightArm ) ;
		motion->absoluteRotations[ 14 ] = motion->absoluteRotations[ 13 ] ;
		flags = work->flags ;
	}
	if( flags & 4 ){
		rig_calculate_chain( work->leftArm, &work->leftArmTarget,
			work->model, 3 ) ;
		rig_write_chain_rotations( work, work->leftArm ) ;
		motion->absoluteRotations[ 9 ] = motion->absoluteRotations[ 8 ] ;
	}
	MGS00_MotionSync( rig->motion, work->model ) ;

	rootPosition = ( FVECTOR * )work->model->local.m[ 3 ] ;
	if( work->mode == 3 ){
		sub_vector( &difference, rootPosition,
			&work->lastRootPosition ) ;
		if( 5.0F < MGS00_SQRTF( vector_length_sq( &difference ) ) ){
			work->transitionFrames = 0 ;
			work->mode = work->returnMode ;
			DBG_Printf( "ik wake up\n" ) ;
		}
		return ;
	}

	rig_get_joint_position( &work->headTarget.previousPosition,
		work->model, 4 ) ;
	rig_get_joint_position( &work->rightArmTarget.previousPosition,
		work->model, 14 ) ;
	rig_get_joint_position( &work->leftArmTarget.previousPosition,
		work->model, 9 ) ;
	rig_get_joint_position( &work->rightLegTarget.previousPosition,
		work->model, 21 ) ;
	rig_get_joint_position( &work->leftLegTarget.previousPosition,
		work->model, 17 ) ;
	if( work->mode == 3 ){
		sub_vector( &difference, rootPosition,
			&work->lastRootPosition ) ;
		if( 5.0F < MGS00_SQRTF( vector_length_sq( &difference ) ) ){
			work->transitionFrames = 0 ;
			work->mode = work->returnMode ;
			DBG_Printf( "ik wake up\n" ) ;
		}
		return ;
	}
	if( work->mode == 2 ){
		if( work->transitionEnabled == 0 ){
			work->transitionFrames = 0 ;
		}else{
			work->transitionFrames++ ;
			if( work->transitionFrames >= 11 ){
				work->returnMode = 2 ;
				work->mode = 3 ;
				DBG_Printf( "ik sleep\n" ) ;
			}
		}
		sub_vector( &difference, rootPosition,
			&work->lastRootPosition ) ;
		if( 5.0F < MGS00_SQRTF( vector_length_sq( &difference ) ) ){
			work->transitionFrames = 0 ;
		}
	}
	work->lastRootPosition = *rootPosition ;
}

#undef MGS00_MOTION_APPLY_MATRIX

float MGS00_MotionFloat16( u_short value )
{
	union {
		u_int bits ;
		float value ;
	} result ;
	u_int exponent ;

	exponent = value & 0x7c00 ;
	if( exponent != 0 ){
		exponent += ( 127 - 8 ) << 10 ;
		exponent <<= 13 ;
	}
	result.bits = ( ( u_int )( value & 0x8000 ) << 16 ) |
		exponent | ( ( u_int )( value & 0x03ff ) << 13 ) ;
	return result.value ;
}

float MGS00_MotionGetBaseHeight( MGS00_MOTION *motion, int channel )
{
	MT_MAR_HEADER *archive ;
	MT3_FILE_HEADER *file ;

	if( motion == NULL || motion->channels == NULL ) return 0.0F ;
	archive = motion->channels->archive ;
	if( archive == NULL || archive->n_motion <= 0 || archive->data_table == NULL ) return 0.0F ;
	if( channel < 0 || archive->n_motion <= channel ) channel = 0 ;
	file = archive->data_table[ channel ].addr ;
	if( file == NULL || file->archives_data == NULL || file->move_offset < 0 ||
	    file->archives_size < 2 || file->move_offset > file->archives_size - 2 ) return 0.0F ;
	return MGS00_MotionFloat16(
		( u_short )file->archives_data[ file->move_offset + 1 ] ) ;
}

static FMATRIX MGS00_AnalogBasis ;

static void character_cross( FVECTOR *result, FVECTOR const *left,
	FVECTOR const *right )
{
	result->vx = left->vy * right->vz - left->vz * right->vy ;
	result->vy = left->vz * right->vx - left->vx * right->vz ;
	result->vz = left->vx * right->vy - left->vy * right->vx ;
	result->vw = 0.0F ;
}

static void character_normalize_xyz( FVECTOR *vector )
{
	float inverse ;

	inverse = 1.0F / MGS00_SQRTF( vector_length_sq( vector ) ) ;
	vector->vx *= inverse ;
	vector->vy *= inverse ;
	vector->vz *= inverse ;
}

static void character_make_upright_basis( FMATRIX *basis,
	FMATRIX const *source )
{
	FMATRIX original ;
	FVECTOR up, row2, side, forward ;
	int sideIsZero ;

	original = *source ;
	unit_vector( &up ) ;
	up.vy = 1.0F ;
	up.vw = 0.0F ;
	row2 = *( FVECTOR * )source->m[ 2 ] ;
	character_cross( &side, &up, &row2 ) ;
	character_cross( &forward, &side, &up ) ;
	sideIsZero = side.vx == 0.0F && side.vy == 0.0F &&
		side.vz == 0.0F ;
	if( sideIsZero ){
		*basis = original ;
		return ;
	}
	character_normalize_xyz( &side ) ;
	character_normalize_xyz( &forward ) ;
	*( FVECTOR * )basis->m[ 0 ] = side ;
	*( FVECTOR * )basis->m[ 1 ] = up ;
	*( FVECTOR * )basis->m[ 2 ] = forward ;
	*( FVECTOR * )basis->m[ 3 ] = *( FVECTOR * )original.m[ 3 ] ;
}

static void character_transform_direction( FVECTOR *result,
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
	transformed.vw = matrix->m[ 0 ][ 3 ] ;
	*result = transformed ;
}

void MGS00_CharacterSetMoveVector( float speed,
	MGS00_CHARACTER *character, FVECTOR const *direction,
	FMATRIX const *matrix )
{
	float lengthSq, inverse ;

	if( MGS00_FABSF( direction->vx ) < 1.0e-6F &&
		MGS00_FABSF( direction->vy ) < 1.0e-6F &&
		MGS00_FABSF( direction->vz ) < 1.0e-6F ){
		unit_vector( &character->moveDirection ) ;
	}else{
		lengthSq = vector_length_sq( direction ) ;
		if( lengthSq > 1.0e-12F ){
			inverse = 1.0F / MGS00_SQRTF( lengthSq ) ;
			character->moveDirection.vx = direction->vx * inverse ;
			character->moveDirection.vy = direction->vy * inverse ;
			character->moveDirection.vz = direction->vz * inverse ;
			character->moveDirection.vw = direction->vw * inverse ;
		}
		if( matrix != NULL ){
			character_make_upright_basis( &MGS00_AnalogBasis, matrix ) ;
			character_transform_direction( &character->moveDirection,
				&MGS00_AnalogBasis, &character->moveDirection ) ;
		}
	}
	character->moveSpeed = speed ;
}

void MGS00_CharacterApplyAnalog(
	MGS00_CHARACTER *character )
{
	FMATRIX *matrix ;
	float maximum, speed ;

	maximum = character->config->moveScale ;
	speed = maximum * MGS00_SQRTF(
		vector_length_sq( &character->moveInput ) ) * 0.007874016F ;
	if( speed > maximum ) speed = maximum ;
	if( character->playerChain != NULL ){
		matrix = &character->playerChain->inputCamera ;
	}else{
		matrix = ( FMATRIX * )CAM_GetMatrixPtr() ;
	}
	MGS00_CharacterSetMoveVector( speed, character,
		&character->moveInput, matrix ) ;
}

void MGS00_CharacterSampleAnalog(
	MGS00_CHARACTER *character )
{
	GV_PAD *pad ;
	int value, rightX, rightY, leftX, leftY, rightX2, rightY2 ;
	float magnitude ;

	if( character->inputMap == NULL ) return ;
	pad = character->inputMap ;
	rightX = ( signed char )pad->rightDx ;
	rightY = ( signed char )pad->rightDy ;
	leftX = ( signed char )pad->leftDx ;
	leftY = ( signed char )pad->leftDy ;
	rightX2 = ( signed char )pad->rightDx2 ;
	rightY2 = ( signed char )pad->rightDy2 ;
	unit_vector( &character->moveInput ) ;

	value = rightY ;
	if( value < 0 ) value = -value ;
	if( value < 90 ){
		character->moveInput.vx = ( float )rightX ;
	}else{
		value = rightX2 ;
		if( value < 0 ) value = -value ;
		character->moveInput.vx = value < 20 ? 0.0F :
			( float )rightX2 ;
	}
	value = rightX ;
	if( value < 0 ) value = -value ;
	if( value < 90 ){
		character->moveInput.vz = ( float )rightY ;
	}else{
		value = rightY2 ;
		if( value < 0 ) value = -value ;
		character->moveInput.vz = value < 20 ? 0.0F :
			( float )rightY2 ;
	}
	magnitude = ( MGS00_SQRTF( vector_length_sq(
		&character->moveInput ) ) - 48.0F ) * 0.012658228F ;
	if( magnitude < 0.0F ) magnitude = 0.0F ;
	if( magnitude > 1.0F ) magnitude = 1.0F ;
	character->moveInputLevel = magnitude ;
	character->moveInputNeutral = rightX == 0 && rightY == 0 ;

	unit_vector( &character->cameraInput ) ;
	character->cameraInput.vx = ( float )leftX ;
	character->cameraInput.vz = ( float )leftY ;
	magnitude = ( MGS00_SQRTF( vector_length_sq(
		&character->cameraInput ) ) - 48.0F ) * 0.012658228F ;
	if( magnitude < 0.0F ) magnitude = 0.0F ;
	if( magnitude > 1.0F ) magnitude = 1.0F ;
	character->cameraInputLevel = magnitude ;
	character->cameraInputNeutral = leftX == 0 && leftY == 0 ;
}

static FMATRIX *character_ground_source_matrix( HZD_CALLBACK *callback )
{
	if( callback->owner != NULL ){
		return &callback->owner->transform ;
	}
	if( callback->tree != NULL ){
		return &callback->tree->world ;
	}
	return NULL ;
}

static void character_transform_point( FVECTOR *result,
	FMATRIX const *matrix, FVECTOR const *point )
{
	FVECTOR transformed ;

	transformed.vx = matrix->m[ 0 ][ 0 ] * point->vx +
		matrix->m[ 1 ][ 0 ] * point->vy +
		matrix->m[ 2 ][ 0 ] * point->vz + matrix->m[ 3 ][ 0 ] ;
	transformed.vy = matrix->m[ 0 ][ 1 ] * point->vx +
		matrix->m[ 1 ][ 1 ] * point->vy +
		matrix->m[ 2 ][ 1 ] * point->vz + matrix->m[ 3 ][ 1 ] ;
	transformed.vz = matrix->m[ 0 ][ 2 ] * point->vx +
		matrix->m[ 1 ][ 2 ] * point->vy +
		matrix->m[ 2 ][ 2 ] * point->vz + matrix->m[ 3 ][ 2 ] ;
	transformed.vw = matrix->m[ 3 ][ 3 ] ;
	*result = transformed ;
}

static void character_follow_ground( HZD_NODE_CALLBACK *nodeCallback,
	HZD_CALLBACK *callback, MGS00_CHARACTER *character, float height )
{
	FMATRIX inverse, localMatrix, upright ;
	FMATRIX *source ;
	FVECTOR local, up ;

	MT_InversMatrix( &inverse, &nodeCallback->matrix ) ;
	character_transform_point( &local, &inverse, &character->groundPoint ) ;
	source = character_ground_source_matrix( callback ) ;
	character_transform_point( &character->groundPoint, source, &local ) ;

	MT_InversMatrix( &inverse, &nodeCallback->matrix ) ;
	mul_matrix( &localMatrix, &inverse, &character->worldMatrix ) ;
	source = character_ground_source_matrix( callback ) ;
	mul_matrix( &character->worldMatrix, source, &localMatrix ) ;
	character_make_upright_basis( &upright, &character->worldMatrix ) ;
	character->worldMatrix = upright ;

	unit_vector( &up ) ;
	up.vy = 1.0F ;
	character->position.vx = character->groundPoint.vx + up.vx * height ;
	character->position.vy = character->groundPoint.vy + up.vy * height ;
	character->position.vz = character->groundPoint.vz + up.vz * height ;
	if( character->flags & MGS00_CHAR_MODEL_TRANSFORM_LOCK ){
		MGS00_CharacterUpdateGroundModel( character ) ;
	}
}

void MGS00_CharacterAct( HZD_CALLBACK *entry, void *characterPointer,
	int eventType, void *param3 )
{
	MGS00_CHARACTER *character = characterPointer ;
	float height ;
	HZD_CALLBACK *callback ;

	( void )param3 ;
	if( character->actor.handle == 0 ) return ;
	if( eventType <= 0 || eventType >= 3 ) return ;
	callback = entry ;
	if( character->motion == NULL ){
		height = character->wallRadius ;
	}else{
		height = character->motion->rootHeight ;
	}
	character_follow_ground( ( HZD_NODE_CALLBACK * )entry,
		callback, character, height ) ;
}

void MGS00_CharacterRigAct( HZD_CALLBACK *entry, void *characterPointer,
	int eventType, void *param3 )
{
	MGS00_CHARACTER *character = characterPointer ;
	HZD_CALLBACK *callback ;
	float height ;

	( void )param3 ;
	if( character->actor.handle == 0 ) return ;
	if( eventType <= 0 ) return ;
	callback = entry ;
	if( eventType < 3 ){
		if( character->rigGroundValid == 0 ){
			height = character->rigGroundOffset ;
		}else{
			height = character->motion->rootHeight ;
		}
		character_follow_ground( ( HZD_NODE_CALLBACK * )entry,
			callback, character, height ) ;
	}else if( eventType == 4 ){
		DBG_Printf( "    #### Dynamic Hazard Break!!! %08x\n",
			callback->owner ) ;
		if( character->runtime.node_ref == ( void * )callback->owner ){
			remove_ground_callback( character ) ;
		}
	}
}

typedef struct _MGS00_GROUND_EVENT_BUFFER {
	MGS00_GROUND_EVENT events[ MGS00_GROUND_EVENT_CAPACITY ] ;
	int count ;
} MGS00_GROUND_EVENT_BUFFER ;

static MGS00_GROUND_EVENT_BUFFER ground_events[ 2 ] ;
static int ground_event_write_buffer ;

static int ground_event_manager_init( void )
{
	ground_event_write_buffer = 0 ;
	ground_events[ 0 ].count = 0 ;
	ground_events[ 1 ].count = 0 ;
	return 0 ;
}

static void ground_event_manager_act( void *object )
{
	( void )object ;
	ground_event_write_buffer = 1 - ground_event_write_buffer ;
	ground_events[ ground_event_write_buffer ].count = 0 ;
}

static void ground_event_manager_die( void *object,
	u_long flags )
{
	ACT_NODE *actor ;

	actor = object ;
	actor->vtable = &GroundEventManagerVtable ;
	ACT_ReleaseNode( actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( actor->flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( actor ) ;
	}
}

static void ground_event_manager_construct( ACT_NODE *actor )
{
	ACT_InitNodeBase( actor ) ;
	actor->vtable = &GroundEventManagerVtable ;
}

int MGS00_FindGroundOwnerEvent( void const *owner,
	MGS00_GROUND_EVENT const **event )
{
	MGS00_GROUND_EVENT_BUFFER const *buffer ;
	MGS00_GROUND_EVENT const *current ;
	int remaining ;

	buffer = &ground_events[ 1 - ground_event_write_buffer ] ;
	current = buffer->events ;
	remaining = buffer->count ;
	while( remaining-- > 0 ){
		if( current->owner == owner ){
			*event = current ;
			return current->groupCount ;
		}
		current++ ;
	}
	return 0 ;
}

u_long MGS00_NewGroundEventManager( void )
{
	ACT_NODE *actor ;
	u_long handle ;

	actor = ( ACT_NODE * )MEM_Alloc( sizeof( *actor ), 2, 0x10 ) ;
	if( actor != NULL ) ground_event_manager_construct( actor ) ;
	if( actor == NULL ) return 0 ;

	handle = ACT_CreateNode( actor, 6, 128, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( actor ) ;
		return 0 ;
	}
	if( ground_event_manager_init() < 0 ){
		ACT_DestroyNode( actor ) ;
		return 0 ;
	}
	return handle ;
}

int MGS00_NotifyGroundOwner( void const *owner, signed char classId,
	int event )
{
	MGS00_GROUND_EVENT_BUFFER *buffer ;
	MGS00_GROUND_EVENT *events, *current, *first ;
	int count, matches, remaining ;

	buffer = &ground_events[ ground_event_write_buffer ] ;
	count = buffer->count ;
	if( count >= MGS00_GROUND_EVENT_CAPACITY ) return 0 ;
	buffer->count = count + 1 ;
	events = buffer->events ;
	current = events ;
	first = NULL ;
	matches = 0 ;
	for( remaining = count ; remaining > 0 ; remaining--, current++ ){
		if( current->owner == owner ){
			if( first == NULL ) first = current ;
			matches++ ;
		}else if( current != events && current[ -1 ].owner == owner ){
			memmove( current + 1, current,
				remaining * sizeof( *current ) ) ;
			break ;
		}
	}
	if( first == NULL ) first = current ;
	current->owner = owner ;
	current->classId = classId ;
	current->event = event ;
	first->groupCount = matches + 1 ;
	return 1 ;
}

void MGS00_CharacterApplyGravity(
	MGS00_CHARACTER *character )
{
	float gravity, minimum ;

	if( character->setupFlags & 0x10 ) return ;
	if( character->groundMode == 0 ||
		( character->setupFlags & 0x20 ) ){
		character->verticalTime = 0.0F ;
		character->verticalState = 0 ;
		character->verticalSpeed = 0.0F ;
		return ;
	}
	if( ( character->flags & ( MGS00_CHAR_AIRBORNE | MGS00_CHAR_JUMPING | MGS00_CHAR_KNOCKED_BACK ) ) == 0 ){

	}else{
		character->verticalTime = 0.0F ;
	}
	if( character->grounded == 0 || ( character->flags & ( MGS00_CHAR_JUMPING | MGS00_CHAR_KNOCKED_BACK ) ) ){
		minimum = -1000.0F ;
		gravity = character->gravity ;
		if( character->flags & MGS00_CHAR_LOW_GRAVITY ){
			minimum = -50.0F ;
			gravity *= 0.15F ;
		}
		character->verticalSpeed -= gravity ;
		if( character->verticalSpeed < minimum ){
			character->verticalSpeed = minimum ;
		}
		character->verticalTime += 1.0F ;
	}
	character->worldMatrix.m[ 3 ][ 0 ] +=
		character->verticalBasis.m[ 1 ][ 0 ] * character->verticalSpeed ;
	character->worldMatrix.m[ 3 ][ 1 ] +=
		character->verticalBasis.m[ 1 ][ 1 ] * character->verticalSpeed ;
	character->worldMatrix.m[ 3 ][ 2 ] +=
		character->verticalBasis.m[ 1 ][ 2 ] * character->verticalSpeed ;
}

void MGS00_CharacterSyncCollisionObjects(
	MGS00_CHARACTER *character )
{
	if( character->setupFlags & 4 ) return ;
	character->collisionDamage.xform = character->worldMatrix ;
	character->collisionDamage.xform.m[ 3 ][ 3 ] = 1.0F ;
	character->collisionSensor.xform = character->worldMatrix ;
	character->collisionSensor.xform.m[ 3 ][ 3 ] = 1.0F ;
	if( ( character->flags & 2 ) == 0 ){
		character->collisionBody.xform = character->worldMatrix ;
		character->collisionBody.xform.m[ 3 ][ 3 ] = 1.0F ;
		COL_ClearOwner( &character->collisionBody ) ;
	}
}

void MGS00_CharacterUpdateAction(
	MGS00_CHARACTER *character )
{
	MGS00_ACTION_ENTRY *entry ;
	u_int flags ;

	if( character->actions == NULL ) return ;
	if( character->flags & MGS00_CHAR_ACTION_OVERRIDE ){
		MGS00_CharacterSetAction( character, 0, 1 ) ;
	}
	if( character->actionPending ){
		character->previousAction = character->currentAction ;
		character->currentAction = character->requestedAction ;
		entry = &character->actions[ character->requestedAction ] ;
		character->actionTime = 0 ;
		character->actionPending = 0 ;
		character->actionDuration = ( int )entry->flags ;
		character->actionAct = entry->act ;
		character->actionData = &entry->data ;
		character->actionExit = entry->exit ;
		MGS00_ActionStateSetPhase( &character->actionState, 0 ) ;
		MGS00_ActionStateSetPhase( &character->secondaryActionState, 0 ) ;
		if( entry->enter != NULL ) entry->enter( character ) ;
	}
	flags = ( u_int )character->actionDuration ;
	character->actionQueueGate = 0 ;
	character->actionLock = ( int )( ( flags ^ 1 ) & 1 ) ;
	if( character->actionAct != NULL ){
		character->actionAct( character, character->actionTime ) ;
		character->actionTime += 5 ;
	}
	if( character->queuedActionPending && ( character->actionLock ||
		( character->flags & MGS00_CHAR_ACTION_OVERRIDE ) ) ){
		MGS00_CharacterSetAction( character,
			character->queuedAction, 1 ) ;
		character->queuedActionPending = 0 ;
	}
}

void MGS00_CharacterResetFrameFlags(
	MGS00_CHARACTER *character )
{
	u_int flags ;

	flags = character->flags ;
	/* 0x00020000 is set per frame by the base actions but not yet identified. */
	character->flags = flags & ~( u_int )( MGS00_CHAR_AIRBORNE |
		MGS00_CHAR_JUMPING | MGS00_CHAR_KNOCKED_BACK |
		MGS00_CHAR_MODEL_TRANSFORM_LOCK | 0x00020000 ) ;
	character->applyMotionRoot = ( flags & MGS00_CHAR_ROOT_MOTION_LOCK ) == 0 ;
}

void MGS00_CharacterEnableGround(
	MGS00_CHARACTER *character )
{
	character->groundMode = 1 ;
}

void MGS00_CharacterFinishFrame(
	MGS00_CHARACTER *character )
{
	u_int oldFlags ;

	character->flags &= ~( u_int )( MGS00_CHAR_FIRST_FRAME |
		MGS00_CHAR_COLLISION_ADJUSTED | MGS00_CHAR_TARGET_CONTACT |
		MGS00_CHAR_CROSS_CONTACT | MGS00_CHAR_DAMAGE_LATCHED |
		MGS00_CHAR_WALL_BLOCKED | MGS00_CHAR_ATTACK_CONNECTED ) ;
	oldFlags = character->damage->previousFlags ;
	character->damage->previousFlags = character->damage->flags ;
	character->damage->newlySetFlags =
		~oldFlags & character->damage->flags ;
}

void MGS00_CharacterConstructBase( MGS00_CHARACTER *character )
{
	ACT_InitNodeBase( &character->actor ) ;
	character->actor.vtable = &MGS00_CharacterBaseMethodTable.actor ;
	memset( &character->runtime, 0, sizeof( character->runtime ) ) ;
	COL_ConstructObject( &character->collisionDamage ) ;
	COL_ConstructObject( &character->collisionBody ) ;
	COL_ConstructObject( &character->collisionSensor ) ;
	FX_ObjTagConstruct( &character->fxTag ) ;

	character->flags = 0 ;
	character->motionNo[ 0 ] = -1 ;
	character->motionNo[ 1 ] = -1 ;
	character->daemonSlot = -1 ;
	character->daemonSlot2 = -1 ;
	character->model = NULL ;
	character->motion = NULL ;
	unit_matrix( &character->modelMatrix ) ;
	character->modelScale = 1.0F ;
	character->motionTransitionTime = 0 ;
	unit_matrix( &character->worldMatrix ) ;
	unit_vector( &character->origin ) ;
	unit_vector( &character->actualVelocity ) ;
	character->lightMatrices[ 0 ] = DG_LightMatrices[ 0 ] ;
	character->lightMatrices[ 1 ] = DG_LightMatrices[ 1 ] ;
	unit_vector( &character->efgVector ) ;
	unit_vector( &character->velocity ) ;
	unit_vector( &character->targetVelocity ) ;
	unit_vector( &character->moveDirection ) ;
	character->moveSpeed = 0.0F ;
	unit_vector( &character->knockbackDirection ) ;
	unit_matrix( &character->verticalBasis ) ;
	character->verticalState = 0 ;
	character->verticalSpeed = 0.0F ;
	character->gravity = MGS00_DefaultGravity ;
	character->verticalTime = 0.0F ;
	character->reserved240 = 0 ;
	character->groundDistance = 0.0F ;
	character->groundDistanceRaw = 0.0F ;
	character->previousGroundDistance = 0.0F ;
	unit_vector( &character->groundPoint ) ;
	character->groundNode = NULL ;

	character->grounded = 0 ;
	character->groundLatch = 0 ;
	character->groundBlocked = 0 ;
	character->groundLockA = 0 ;
	character->groundLockB = 0 ;
	character->groundMode = 1 ;
	character->applyMotionRoot = 1 ;
	character->motionBaseHeight = 0.0F ;
	character->input = NULL ;
	character->damage = NULL ;
	character->actionPending = 0 ;
	character->queuedActionPending = 0 ;
	character->currentAction = 0 ;
	character->requestedAction = 0 ;
	character->previousAction = 0 ;
	character->queuedAction = 0 ;
	character->actionTime = 0 ;
	character->actionDuration = 0 ;
	character->actionData = NULL ;
	character->actions = NULL ;
	character->actionLock = 1 ;
	character->actionQueueGate = 0 ;
	MGS00_ActionStateSetPhase( &character->actionState, 0 ) ;
	MGS00_ActionStateSetPhase( &character->secondaryActionState, 0 ) ;

	character->actionAct = NULL ;
	character->actionExit = NULL ;
	character->collisionExtent = 0 ;
	character->collisionCount = 0 ;
	unit_vector( &character->vector910 ) ;
	memset( character->wallContacts, 0, 3 * sizeof( *character->wallContacts ) ) ;
	character->groundEnabled = 1 ;
	character->groundBlend = 0.0F ;
	character->groundTarget = 0.0F ;
	character->groundRate = 0.2F ;
	character->config = NULL ;
	character->configLink.next = NULL ;
	character->configLink.list = -1 ;
	character->configLink.owner = character ;
	character->setupFlags = 0 ;
}

void MGS00_CharacterDestructBase( MGS00_CHARACTER *character,
	u_long flags )
{
	MGS00_CONFIG_LINK **link ;
	MGS00_CONFIG_LINK *current ;
	int listNo ;

	character->actor.vtable = &MGS00_CharacterBaseMethodTable.actor ;
	if( character->model != NULL ){
		AN_RefreshFrame( character->model ) ;
		AN_DestroyModel( character->model ) ;
	}
	if( character->motion != NULL ){
		MGS00_MotionDestroy( character->motion ) ;
	}
	if( character->input != NULL ){
		MEM_Free( character->input ) ;
	}
	if( character->daemonSlot >= 0 ){
		SD_FreeDaemonSlot( character->daemonSlot ) ;
	}
	if( character->daemonSlot2 >= 0 ){
		SD_FreeDaemonSlot( character->daemonSlot2 ) ;
	}

	listNo = character->configLink.list ;
	if( ( unsigned int )listNo < sizeof( MGS00_CharacterLists ) /
		sizeof( MGS00_CharacterLists[ 0 ] ) ){
		link = &MGS00_CharacterLists[ listNo ] ;
		for( ;; ){
			current = *link ;
			MGS00_CharacterListCursors[ listNo ] = current ;
			if( current == NULL || current->owner == NULL ) break ;
			if( current == &character->configLink ){
				*link = character->configLink.next ;
				break ;
			}
			link = &current->next ;
		}
	}

	FX_ObjTagDestruct( &character->fxTag, 2 ) ;
	COL_DestroyObject( &character->collisionSensor, 2 ) ;
	COL_DestroyObject( &character->collisionBody, 2 ) ;
	COL_DestroyObject( &character->collisionDamage, 2 ) ;
	remove_ground_callback( character ) ;
	ACT_ReleaseNode( &character->actor, 0 ) ;

	if( flags & ACT_RELEASE_FREEMEM ){
		if( ( character->actor.flags & ACT_NODE_STATIC ) == 0 ){
			MEM_Free( character ) ;
		}
	}
}

int MGS00_CharacterConfigureBase( MGS00_CHARACTER *character,
	MGS00_DAMAGE_STATE *damage, u_int setupFlags,
	MGS00_CHARACTER_CONFIG const *config )
{
	character->damage = damage ;
	character->setupFlags |= setupFlags ;

	switch( damage->category ){
	case 1:
		insert_config_link( &MGS00_CharacterLists[ 0 ],
			&character->configLink, 0 ) ;
		break ;
	case 2:
	case 3:
		insert_config_link( &MGS00_CharacterLists[ 1 ],
			&character->configLink, 1 ) ;
		break ;
	}
	character->config = config ;
	return 1 ;
}

int MGS00_CharacterLoadResources( MGS00_CHARACTER *character,
	u_int modelId, u_int motionId )
{
	u_int modelKey ;

	if( modelId != 0 ){
		modelKey = FS_RESID_KEY( FS_RESID_MODEL_A, modelId ) ;
		character->model = AN_CreateModel(
			AN_GetModelResource( modelKey ), 0 ) ;
		AN_SetFrame( character->model, 0 ) ;
		character->model->local.m[ 3 ][ 0 ] = 0.0F ;
		character->model->local.m[ 3 ][ 1 ] = 0.0F ;
		character->model->local.m[ 3 ][ 2 ] = 0.0F ;
		character->model->local.m[ 3 ][ 3 ] = 1.0F ;
		AN_UpdateJointMatrices( character->model ) ;
		DG_SetLightMatrix( character->model, &character->lightMatrices[ 0 ] ) ;
		STG_EfgGetVector( &character->efgVector, modelId ) ;
		character->model->efgRange = STG_EfgGetRange( modelId ) ;
		character->modelMatrix = character->worldMatrix ;
	}

	if( character->setupFlags & 2 ){
		DBG_Printf( "ID[%08x]", character->damage->id ) ;
		return 1 ;
	}

	if( motionId != 0 ){
		character->motion = MGS00_MotionCreate( character->model, 2,
			motionId, 0x00040000 ) ;
		MGS00_CharacterConfigureMotion( character, 0, 1, 1,
			0, 0, -1 ) ;
		character->motionBaseHeight =
			MGS00_MotionGetBaseHeight( character->motion, 0 ) ;
	}
	return 1 ;
}

void MGS00_CharacterSetTransform( MGS00_CHARACTER *character,
	FVECTOR const *position, FVECTOR const *rotation )
{
	FMATRIX rotationMatrix ;

	character->worldMatrix.m[ 3 ][ 0 ] = position->vx ;
	character->worldMatrix.m[ 3 ][ 1 ] = position->vy ;
	character->worldMatrix.m[ 3 ][ 2 ] = position->vz ;
	character->origin.vx = position->vx ;
	character->origin.vy = position->vy ;
	character->origin.vz = position->vz ;

	unit_matrix( &rotationMatrix ) ;
	MT_RotMatrixX( &rotationMatrix, &rotationMatrix, rotation->vx ) ;
	MT_RotMatrixY( &rotationMatrix, &rotationMatrix, rotation->vy ) ;
	MT_RotMatrixZ( &rotationMatrix, &rotationMatrix, rotation->vz ) ;
	mul_matrix( &character->worldMatrix, &character->worldMatrix,
		&rotationMatrix ) ;
}

void MGS00_CharacterSyncPosition( MGS00_CHARACTER *character )
{
	if( character->setupFlags & 8 ){
		DBG_Printf( "ID[%08x]", character->damage->id ) ;
		return ;
	}
	character->wallRadius = character->config->wallRadius ;
	character->position.vx = character->worldMatrix.m[ 3 ][ 0 ] ;
	character->position.vy = character->worldMatrix.m[ 3 ][ 1 ] ;
	character->position.vz = character->worldMatrix.m[ 3 ][ 2 ] ;
	character->previousPosition.vx = character->worldMatrix.m[ 3 ][ 0 ] ;
	character->previousPosition.vy = character->worldMatrix.m[ 3 ][ 1 ] ;
	character->previousPosition.vz = character->worldMatrix.m[ 3 ][ 2 ] ;
}

void MGS00_CharacterSetActionTable( MGS00_CHARACTER *character,
	MGS00_ACTION_ENTRY *actions )
{
	character->actions = actions ;
}

void MGS00_CharacterUpdateBase( MGS00_CHARACTER *character )
{
	FMATRIX const *camera ;

	MGS00_CharacterMethods( character )->applyMovement( character ) ;
	character_trace_nonfinite_stage( "movement", character ) ;
	MGS00_CharacterApplyGravity( character ) ;
	character_trace_nonfinite_stage( "gravity", character ) ;
	MGS00_CharacterMethods( character )->updateModel( character ) ;
	character_trace_nonfinite_stage( "method12", character ) ;
	MGS00_CharacterMethods( character )->resolveWall( character ) ;
	character_trace_nonfinite_stage( "wall", character ) ;
	MGS00_CharacterResetFrameFlags( character ) ;
	MGS00_CharacterMethods( character )->resolveGround( character ) ;
	character_trace_nonfinite_stage( "ground", character ) ;
	sub_vector( &character->actualVelocity, world_position( character ),
		&character->origin ) ;
	MGS00_CharacterEnableGround( character ) ;
	MGS00_CharacterSyncCollisionObjects( character ) ;

	MGS00_DamageStateTickHitSuppression( character->damage ) ;
	MGS00_CharacterMethods( character )->beforeAction( character ) ;
	MGS00_CharacterUpdateAction( character ) ;
	MGS00_CharacterMethods( character )->afterAction( character ) ;
	MGS00_CharacterMethods( character )->finishInput( character ) ;
	MGS00_CharacterFinishFrame( character ) ;
	character_trace_nonfinite_stage( "finish", character ) ;
	copy_vector_xyz( &character->origin, world_position( character ) ) ;

	CAM_GetInvMatrixPtr() ;
	character->model->poly_alpha = ( int )STG_EfgGetScale() ;
	camera = ( FMATRIX const * )CAM_GetMatrixPtr() ;
	DG_GetModelLightMatrix( world_position( character ), character->model->light,
		camera, &character->efgVector ) ;
}

static void apply_movement( MGS00_CHARACTER *character )
{
	float blend ;

	if( character->setupFlags & MGS00_CHAR_NO_MOVE_UPDATE ) return ;

	if( ( character->damage->flags & 0x10 ) == 0 ){
		blend = character->config->moveBlend ;
		character->velocity.vx = character->velocity.vx *
			( 1.0F - blend ) + character->targetVelocity.vx * blend ;
		character->velocity.vy = character->velocity.vy *
			( 1.0F - blend ) + character->targetVelocity.vy * blend ;
		character->velocity.vz = character->velocity.vz *
			( 1.0F - blend ) + character->targetVelocity.vz * blend ;
		character->velocity.vw = character->velocity.vw *
			( 1.0F - blend ) + character->targetVelocity.vw * blend ;
	}else{
		character->velocity = character->targetVelocity ;
	}
	add_vector( world_position( character ), &character->velocity ) ;
}

void MGS00_CharacterApplyMovementBase( MGS00_CHARACTER *character )
{
	apply_movement( character ) ;
}

void MGS00_CharacterResolveWallBase( MGS00_CHARACTER *character )
{
	COL_POLY *contact ;
	FVECTOR push ;
	float blend ;
	u_int index ;

	if( character->setupFlags & MGS00_CHAR_NO_COLLISION_UPDATE ) return ;

	if( ( character->flags & MGS00_CHAR_RADIUS_LOCK ) == 0 ){
		character->wallRadius = character->wallRadius * 0.8F +
			character->config->wallRadius * 0.2F ;
	}
	if( character->flags & MGS00_CHAR_AUX_COLLISION ){
		if( character->flags & MGS00_CHAR_AUX_BLEND ){
			blend = character->groundRate ;
			if( blend > 1.0F ) blend = 1.0F ;
			character->groundBlend = blend * character->groundTarget +
				( 1.0F - blend ) * character->groundBlend ;
		if( MGS00_FABSF( character->groundBlend -
				character->groundTarget ) < 1.0e-5F ){
				character->groundBlend = character->groundTarget ;
				character->flags &= ~MGS00_CHAR_AUX_BLEND ;
			}
		}
	}

	copy_vector_xyz( &character->previousPosition, &character->position ) ;
	copy_vector_xyz( &character->position, world_position( character ) ) ;
	unit_vector( &push ) ;
	push.vx = 0.0F ;
	push.vy = 0.0F ;
	push.vz = 0.0F ;
	character->collisionCount = 0 ;

	if( character->groundEnabled ){
		if( MGS00_CollisionPrepare( &character->wallQuery,
			character->collisionExtent ) ){
			collision_trace_wall_state( character, "prepared", NULL ) ;
			character->collisionCount = MGS00_CollisionCollect(
				character->wallContacts ) ;
			MGS00_CollisionGetPush( &push ) ;
			collision_trace_wall_state( character, "push", &push ) ;
			add_vector( world_position( character ), &push ) ;
			sync_model_position( character ) ;
			copy_vector_xyz( &character->position,
				world_position( character ) ) ;
			character->flags |= MGS00_CHAR_COLLISION_ADJUSTED ;
		}
		else{
			collision_trace_wall_state( character, "empty", NULL ) ;
		}

		if( character->verticalSpeed > 0.0F ){
			for( index = 0 ; index < character->collisionCount ; index++ ){
				contact = character->wallContacts[ index ] ;
				if( contact->normal.vy < MGS00_WALL_FALL_LIMIT ){
					character->verticalSpeed = 0.0F ;
					break ;
				}
			}
		}
	}
	set_collision_contact_state( character ) ;
}

void MGS00_CharacterResolveGroundBase( MGS00_CHARACTER *character )
{
	FVECTOR line[ 3 ] ;
	FVECTOR hit ;
	FVECTOR offset ;
	COL_POLY *groundNode ;
	float limit ;

	if( character->setupFlags & MGS00_CHAR_NO_COLLISION_UPDATE ) return ;

	character->previousGroundDistance = character->groundDistance ;
	character->groundNode = NULL ;
	line[ 0 ] = *world_position( character ) ;
	scale_vector( &offset, ( FVECTOR * )character->worldMatrix.m[ 1 ],
		character->wallRadius + MGS00_GROUND_RAY_LENGTH ) ;
	line[ 1 ] = line[ 0 ] ;
	line[ 1 ].vx -= offset.vx ;
	line[ 1 ].vy -= offset.vy ;
	line[ 1 ].vz -= offset.vz ;
	sub_vector( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;

	groundNode = COL_LineCheckAlt( line, &hit,
		character->collisionExtent, MGS00_COLLISION_MASK ) ;
	if( groundNode == NULL ){
		character->groundDistance = MGS00_GROUND_RAY_LENGTH ;
	}else{
		sub_vector( &offset, &line[ 0 ], &hit ) ;
		character->groundDistance = MGS00_SQRTF(
			vector_length_sq( &offset ) ) - character->wallRadius ;
		if( character->groundBlocked == 0 ){
			limit = character->groundLatch ? MGS00_GROUND_NEAR_LIMIT :
				MGS00_GROUND_LIMIT ;
			if( character->groundDistance <= limit ){
				copy_vector_xyz( &character->groundPoint, &hit ) ;
				character->groundNode = groundNode ;
				character->groundDistance = 0.0F ;
			}
		}
	}

	if( character->groundDistance <= 0.0F ){
		character->groundDistance = 0.0F ;
		if( character->groundBlocked == 0 ) character->grounded = 1 ;
		character->groundLatch = 0 ;
		character->flags &= ~MGS00_CHAR_AIRBORNE ;
	}else if( character->groundMode == 1 ){
		character->grounded = 0 ;
		if( character->groundLockA || character->groundLatch ||
			character->groundBlocked || character->groundLockB ){
			return ;
		}
		character->groundLatch = 1 ;
		character->flags |= MGS00_CHAR_AIRBORNE ;
	}else{
		character->grounded = 1 ;
		character->groundLatch = 0 ;
		character->flags &= ~MGS00_CHAR_AIRBORNE ;
	}
}

void MGS00_CharacterUpdatePadInput( MGS00_CHARACTER *character )
{
	MGS00_INPUT_STATE *input ;
	u_int previous ;
	u_int current ;

	input = character->input ;
	if( input->type == MGS00_INPUT_NONE ) return ;

	input->previousButtons = input->currentButtons ;
	input->currentButtons = 0 ;
	MGS00_CharacterMethods( character )->updatePad( character ) ;
	input->sequence = 0 ;
	previous = input->previousButtons ;
	current = input->currentButtons ;
	input->pressedButtons = ~previous & current ;
	input->releasedButtons = previous & ~current ;
}

static void apply_motion_root( MGS00_CHARACTER *character )
{
	if( character->flags & MGS00_CHAR_ROOT_MOTION_LOCK ) return ;
	if( character->applyMotionRoot == 0 ) return ;

	character->model->local.m[ 3 ][ 0 ] += character->motion->step.vx ;
	character->model->local.m[ 3 ][ 2 ] += character->motion->step.vz ;
	world_position( character )->vx = character->model->local.m[ 3 ][ 0 ] ;
	world_position( character )->vz = character->model->local.m[ 3 ][ 2 ] ;
}

static void finish_motion_transition( MGS00_CHARACTER *character )
{
	if( character->flags & MGS00_CHAR_MOTION_TRANSITION ){
		character->motionTransitionTime -= MGS00_MOTION_TRANSITION_STEP ;
		if( character->motionTransitionTime < 0 ) character->motionTransitionTime = 0 ;
		if( character->motionTransitionTime == 0 && character->motion != NULL ){
			character->motion->channels->flags &= ~MGS00_MOTION_CHANNEL_HELD ;
			character->motionTransitionTime = 0 ;
			character->flags &= ~MGS00_CHAR_MOTION_TRANSITION ;
		}
	}else{
		character->motionTransitionTime = 0 ;
	}
}

void MGS00_CharacterUpdateModelBase( MGS00_CHARACTER *character )
{
	update_model_matrix( character ) ;
	put_model_matrix( character ) ;

	if( character->setupFlags & MGS00_CHAR_NO_MODEL_UPDATE ){
		AN_UpdateJointMatrices( character->model ) ;
		return ;
	}

	MGS00_MotionApply( character->motion, character->model ) ;
	apply_motion_root( character ) ;
	MGS00_MotionAdvance( character->motion, character->model ) ;
	MGS00_MotionSync( character->motion, character->model ) ;
	finish_motion_transition( character ) ;
}

static int daemon_tier( signed char classId )
{
	if( classId == 1 ) return MGS00_DAEMON_SMALL ;
	if( classId == 2 || classId == 3 ) return MGS00_DAEMON_MEDIUM ;
	return MGS00_DAEMON_LARGE ;
}

int MGS00_CharacterInitCommon( MGS00_CHARACTER *character,
	MGS00_DAMAGE_STATE *damage, u_int setupFlags, u_int modelId,
	u_int motionId, FVECTOR const *position, FVECTOR const *rotation,
	MGS00_CHARACTER_CONFIG const *config, MGS00_ACTION_ENTRY *actions,
	u_char inputType, u_char inputVariant )
{
	FVECTOR zero ;
	int tier ;

	MGS00_CharacterConfigureBase( character, damage, setupFlags, config ) ;

	zero.vx = 0.0F ;
	zero.vy = 0.0F ;
	zero.vz = 0.0F ;
	zero.vw = 1.0F ;
	if( position == NULL ) position = &zero ;
	if( rotation == NULL ) rotation = &zero ;
	MGS00_CharacterSetTransform( character, position, rotation ) ;

	tier = daemon_tier( damage->category ) ;
	character->daemonSlot = SD_AllocDaemonSlot( tier ) ;

	MGS00_CharacterLoadResources( character, modelId, motionId ) ;
	character->runtime.callback.owner = NULL ;
	MGS00_CharacterSyncPosition( character ) ;
	MGS00_CharacterSetActionTable( character, actions ) ;

	if( character->setupFlags & MGS00_CHAR_EXTERNAL_CONTROL ){
		DBG_Printf( "ID[%08x]", damage->id ) ;
	}else{
		character->input = MEM_Alloc( MGS00_INPUT_SIZE, 2, 16 ) ;
		MGS00_InputInit( character->input, inputType, inputVariant ) ;
	}

	character->act = MGS00_CharacterAct ;
	character->flags |= 1 ;
	return 1 ;
}

void MGS00_CharacterInitCollision( float damageRadius, float bodyRadius,
	float duration, MGS00_CHARACTER *character, FMATRIX *collisionMatrix,
	u_long64 targetHandle, u_char mode, u_int exclusionId, u_char groupId,
	u_char subId, u_char variantId, u_int flags, u_int hitCount,
	MGS00_COLLISION_CALLBACK bodyCallback,
	MGS00_COLLISION_CALLBACK sensorCallback,
	MGS00_COLLISION_CALLBACK damageCallback, u_char priority,
	u_int exclusionGroup, u_int extraId )
{
	u_int objectFlags ;
	u_int bodyFlags ;

	( void )collisionMatrix ;
	if( character->setupFlags & MGS00_CHAR_COLLISION_DEBUG ){
		DBG_Printf( "ID[%08x]", character->damage->id ) ;
		return ;
	}

	character->collisionExtent = mode ? 0x100 : 0x40 ;
	objectFlags = flags | MGS00_COLLISION_OBJECT_FLAG ;
	bodyFlags = objectFlags & ~2 ;

	COL_CreateAndAttach( duration, &character->collisionBody,
		&character->worldMatrix, targetHandle,
		character->actor.handle, 3, MGS00_COLLISION_SHAPE_SPHERE,
		groupId, bodyFlags, subId, variantId, hitCount,
		bodyCallback, priority, exclusionId, exclusionGroup ) ;
	COL_SetSphereRadius( bodyRadius, &character->collisionBody ) ;

	COL_CreateObjectB( duration, &character->collisionDamage,
		&character->worldMatrix, targetHandle,
		character->actor.handle, 3, mode, MGS00_COLLISION_SHAPE_SPHERE,
		groupId, objectFlags, subId, variantId, hitCount,
		damageCallback, priority, exclusionId, exclusionGroup, extraId ) ;
	COL_SetSphereRadius( damageRadius, &character->collisionDamage ) ;

	COL_CreateObjectB( duration, &character->collisionSensor,
		&character->worldMatrix, targetHandle,
		character->actor.handle, 5, mode, MGS00_COLLISION_SHAPE_SPHERE,
		groupId, bodyFlags, subId, variantId, hitCount,
		sensorCallback, priority, exclusionId, exclusionGroup, extraId ) ;
	COL_SetSphereRadius( bodyRadius, &character->collisionSensor ) ;
}

int MGS00_CharacterSetAction( MGS00_CHARACTER *character, int action,
	int force )
{
	MGS00_ACTION_ENTRY *entry ;
	int ordinary ;

	if( !force && action == character->currentAction ) return 0 ;

	entry = &character->actions[ action ] ;
	ordinary = ( entry->flags & MGS00_ACTION_SPECIAL ) == 0 ;

	if( character->actionLock == 0 && ordinary ){
		if( character->actionQueueGate && !character->queuedActionPending ){
			character->queuedAction = action ;
			character->queuedActionPending = 1 ;
			return 2 ;
		}
		return 0 ;
	}

	if( character->actionPending && ordinary ) return 0 ;

	character->requestedAction = action ;
	character->flags &= ~MGS00_CHAR_ACTION_OVERRIDE ;
	character->actionPending = 1 ;
	character->queuedActionPending = 0 ;
	return 1 ;
}

void MGS00_StateMachineConstruct(
	MGS00_STATE_MACHINE *machine )
{
	machine->currentState = -1 ;
	machine->nextState = 0 ;
	machine->initialState = 0 ;
	machine->previousState = 0 ;
	machine->requestedState = 0 ;
	machine->requestedAction = 0 ;
	machine->stateCount = 0 ;
	machine->flags = 0 ;
	machine->stateCommand = 0 ;
	machine->actionResponse = 0 ;
	machine->enter = NULL ;
	machine->act = NULL ;
	machine->exit = NULL ;
	machine->decide = NULL ;
	machine->elapsedTicks = 0 ;
	machine->phases[ 0 ] = 0 ;
	machine->phases[ 1 ] = 0 ;
	machine->phases[ 2 ] = 0 ;
	machine->phases[ 3 ] = 0 ;
	machine->timers[ 0 ] = 0 ;
	machine->timers[ 1 ] = 0 ;
	machine->timers[ 2 ] = 0 ;
	machine->timers[ 3 ] = 0 ;
	machine->previousSignals = 0 ;
	machine->signals = 0 ;
	machine->raisedSignals = 0 ;
	machine->clearedSignals = 0 ;
}

void MGS00_StateMachineDestruct( MGS00_STATE_MACHINE *machine,
	u_long flags )
{
	if( flags & ACT_RELEASE_FREEMEM ){
		MEM_Free( machine ) ;
	}
}

void MGS00_StateMachineInit( MGS00_STATE_MACHINE *machine, MGS00_CHARACTER *owner,
	MGS00_STATE_DESC const *states, int stateCount )
{
	int count ;

	machine->owner = owner ;
	machine->currentState = -1 ;
	machine->phases[ 3 ] = 0 ;
	machine->phases[ 2 ] = 0 ;
	machine->phases[ 1 ] = 0 ;
	machine->phases[ 0 ] = 0 ;
	machine->timers[ 3 ] = 0 ;
	machine->timers[ 2 ] = 0 ;
	machine->timers[ 1 ] = 0 ;
	machine->timers[ 0 ] = 0 ;
	machine->act = NULL ;
	machine->enter = NULL ;
	machine->exit = NULL ;
	machine->decide = NULL ;
	machine->previousState = 0 ;
	machine->initialState = 0 ;
	machine->nextState = 0 ;
	machine->requestedState = 0 ;
	machine->requestedAction = 0 ;
	machine->flags = 0 ;
	machine->stateCommand = 0 ;
	machine->actionResponse = 0 ;
	machine->previousSignals = 0 ;
	machine->signals = 0 ;
	machine->raisedSignals = 0 ;
	machine->clearedSignals = 0 ;
	machine->elapsedTicks = 0 ;
	machine->states = states ;
	machine->stateCount = 0 ;

	if( states != NULL ){
		count = 0 ;
		while( count < stateCount && count < MGS00_STATE_LIMIT &&
			states[ count ].act != NULL ){
			count++ ;
		}
		machine->stateCount = count ;
	}
	DBG_Printf( "------ StateMax:%d -------", machine->stateCount ) ;
}

static int state_machine_has_request(
	MGS00_STATE_MACHINE *machine )
{
	return ( machine->flags & MGS00_SM_ANY_PENDING ) != 0 ;
}

static void state_machine_clear_request(
	MGS00_STATE_MACHINE *machine )
{
	machine->flags &= ~( u_int )MGS00_SM_ANY_PENDING ;
}

void MGS00_StateMachineDecide(
	MGS00_STATE_MACHINE *machine )
{
	machine->flags |= MGS00_SM_DECIDE_PENDING ;
}

static int state_machine_get_request( MGS00_STATE_MACHINE *machine,
	int *state, int *action, int *force )
{
	if( ( machine->flags & MGS00_SM_REQUEST_PENDING ) == 0 ) return 0 ;
	if( state != NULL ) *state = machine->requestedState ;
	if( action != NULL ) *action = machine->requestedAction ;
	if( force != NULL ) *force = ( machine->flags & MGS00_SM_FORCE ) != 0 ;
	return 1 ;
}

void MGS00_StateMachineRequest( MGS00_STATE_MACHINE *machine, int state,
	int action, int force )
{
	u_int flags ;

	flags = machine->flags ;
	if( ( flags & MGS00_SM_REQUEST_LOCKED ) == 0 ){
		if( force ){
			flags |= MGS00_SM_FORCE ;
			machine->flags = flags ;
		}
		machine->requestedAction = action ;
		machine->requestedState = state ;
		machine->flags = flags | MGS00_SM_REQUEST_PENDING ;
	}
	else {
		DBG_Printf( "--------- state locking ----------\n" ) ;
		DBG_Printf( "ExceptState:%d    _State:%d\n",
			machine->requestedState, state ) ;
	}
}

static int state_machine_get_exception( MGS00_STATE_MACHINE *machine,
	int *state, int *action, int *force )
{
	/* an immediate request outranks a pending exception */
	if( ( machine->flags & ( MGS00_SM_EXCEPTION_PENDING |
		MGS00_SM_IMMEDIATE_PENDING ) ) != MGS00_SM_EXCEPTION_PENDING ) return 0 ;
	if( state != NULL ) *state = machine->requestedState ;
	if( action != NULL ) *action = machine->requestedAction ;
	if( force != NULL ) *force = ( machine->flags & MGS00_SM_FORCE ) != 0 ;
	return 1 ;
}

static int state_machine_get_immediate( MGS00_STATE_MACHINE *machine,
	int *state, int *action, int *force )
{
	if( ( machine->flags & MGS00_SM_IMMEDIATE_PENDING ) == 0 ) return 0 ;
	if( state != NULL ) *state = machine->requestedState ;
	if( action != NULL ) *action = machine->requestedAction ;
	if( force != NULL ) *force = ( machine->flags & MGS00_SM_FORCE ) != 0 ;
	return 1 ;
}

void MGS00_StateMachineRequestException( MGS00_STATE_MACHINE *machine,
	int state, int action, int force )
{
	u_int flags ;

	flags = machine->flags ;
	if( ( flags & MGS00_SM_IMMEDIATE_PENDING ) != 0 ) return ;
	if( force ){
		flags |= MGS00_SM_FORCE ;
		machine->flags = flags ;
	}
	machine->requestedState = state ;
	machine->requestedAction = action ;
	machine->flags = flags | MGS00_SM_REQUEST_LOCKED |
		MGS00_SM_EXCEPTION_PENDING ;
}

void MGS00_StateMachineRequestImmediate( MGS00_STATE_MACHINE *machine,
	int state, int action, int force )
{
	if( force ) machine->flags |= MGS00_SM_FORCE ;
	machine->requestedState = state ;
	machine->requestedAction = action ;
	machine->flags |= MGS00_SM_REQUEST_LOCKED | MGS00_SM_IMMEDIATE_PENDING ;
}

static void state_machine_transition( MGS00_STATE_MACHINE *machine,
	int state, int force )
{
	MGS00_STATE_DESC const *desc ;

	if( state < 0 || state >= machine->stateCount ){
		DBG_Printf( "_stateNo:%d(max:%d)\n",
			state, machine->stateCount ) ;
		return ;
	}
	desc = &machine->states[ state ] ;
	if( !force && machine->currentState == machine->nextState ){
		DBG_Printf( "not overwriting\n" ) ;
		return ;
	}

	machine->previousState = machine->currentState ;
	machine->currentState = machine->nextState ;
	machine->enter = desc->enter ;
	machine->act = desc->act ;
	machine->exit = desc->exit ;
	machine->decide = desc->decide ;
	machine->elapsedTicks = 0 ;
	machine->phases[ 3 ] = 0 ;
	machine->phases[ 2 ] = 0 ;
	machine->phases[ 1 ] = 0 ;
	machine->phases[ 0 ] = 0 ;
	machine->timers[ 3 ] = 0 ;
	machine->timers[ 2 ] = 0 ;
	machine->timers[ 1 ] = 0 ;
	machine->timers[ 0 ] = 0 ;
}

void MGS00_StateMachineUpdate(
	MGS00_STATE_MACHINE *machine )
{
	int action ;
	int force ;
	int found ;

	action = -1 ;
	force = 1 ;
	machine->previousSignals = machine->signals ;
	machine->signals = 0 ;
	if( ( machine->flags & MGS00_SM_STARTED ) == 0 ){
		DBG_Printf( "---- Begin state : %d\n",
			machine->initialState ) ;
		state_machine_transition( machine, machine->initialState, 1 ) ;
		machine->flags |= MGS00_SM_STARTED ;
	}
	else if( state_machine_has_request( machine ) ){
		found = state_machine_get_immediate( machine,
			&machine->nextState, &action, &force ) ;
		if( !found ){
			found = state_machine_get_exception( machine,
				&machine->nextState, &action, &force ) ;
		}
		if( !found ){
			found = state_machine_get_request( machine,
				&machine->nextState, &action, &force ) ;
		}
		state_machine_clear_request( machine ) ;
		if( found ){
			if( ( force || machine->nextState != machine->currentState ) &&
				machine->exit != NULL ){
				machine->exit( machine->owner, machine->nextState,
					action ) ;
			}
			if( action >= 0 ){
				MGS00_CharacterSetAction(
					machine->owner,
					action, 1 ) ;
			}
			state_machine_transition( machine, machine->nextState,
				force ) ;
		}
		else {
			if( machine->decide != NULL ){
				machine->decide( machine->owner,
					&machine->nextState, &action ) ;
				if( machine->exit != NULL ){
					machine->exit( machine->owner,
						machine->nextState, action ) ;
				}
				if( action >= 0 ){
					MGS00_CharacterSetAction(
						machine->owner,
						action, 1 ) ;
				}
			}
			state_machine_transition( machine,
				machine->nextState, 1 ) ;
		}
	}

	machine->requestedAction = -1 ;
	machine->flags &= ~( u_int )( MGS00_SM_REQUEST_LOCKED | MGS00_SM_FORCE ) ;
	machine->requestedState = -1 ;
	machine->stateCommand = 0 ;
	if( machine->enter != NULL && machine->elapsedTicks == 0 ){
		machine->enter( machine->owner ) ;
	}
	if( machine->act != NULL ) machine->act( machine->owner ) ;
	machine->clearedSignals = machine->previousSignals & ~machine->signals ;
	machine->elapsedTicks += 5 ;
	machine->raisedSignals = ~machine->previousSignals & machine->signals ;
	machine->actionResponse = 0 ;
}

void MGS00_DamageStateInit( float attackDamage, float defense,
	MGS00_DAMAGE_STATE *damage, u_int id, signed char classId,
	signed char category, signed char variant, int current, int maximum,
	u_int flags )
{
	damage->maximum = maximum ;
	if( maximum >= current ) maximum = current ;
	damage->current = maximum ;
	damage->id = id ;
	damage->classId = classId ;
	damage->category = category ;
	damage->variant = variant ;
	damage->attackDamage = attackDamage > MGS00_VALUE_LIMIT ? MGS00_VALUE_LIMIT : attackDamage ;
	damage->defense = defense > MGS00_VALUE_LIMIT ? MGS00_VALUE_LIMIT : defense ;
	damage->hitSuppressionTime = 0 ;
	damage->flags = flags & ~MGS00_DAMAGE_HIT_SUPPRESSED ;
}

void MGS00_CharacterConstruct( MGS00_CHARACTER *character )
{
	MGS00_CharacterConstructBase( character ) ;
	character->rigFlags = 0 ;
	character->actor.vtable = &MGS00_CharacterMethodTable.actor ;
	character->orientDirection.vx = 0.0F ;
	character->orientDirection.vy = 0.0F ;
	character->orientDirection.vz = 0.0F ;
	character->orientDirection.vw = 1.0F ;
	character->rigGroundOffset = 0.0F ;
	character->rigGroundValid = 1 ;
	character->rigState2 = 0 ;
	character->rigState3 = 0 ;
	character->rigGroundAdjust = 0.0F ;
	character->footGroundNode0 = NULL ;
	character->footGroundNode1 = NULL ;
	character->rigJoints = NULL ;
	character->playerChain = NULL ;
	character->rig = NULL ;
	character->inputMap = NULL ;
	character->moveInput = character->orientDirection ;
	character->cameraInput = character->orientDirection ;
	character->cameraInputNeutral = 0 ;
	character->moveInputLevel = 0 ;
	character->cameraInputLevel = 0 ;
	character->moveInputNeutral = 0 ;
}

void MGS00_CharacterDestruct( MGS00_CHARACTER *character,
	u_long flags )
{
	character->actor.vtable = &MGS00_CharacterMethodTable.actor ;
	if( character->playerChain != NULL ){
		MGS00_PlayerChainDestruct( character->playerChain, 3 ) ;
	}
	if( character->rig != NULL ){
		MEM_Free( character->rig ) ;
	}
	MGS00_CharacterDestructBase( character, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		if( ( character->actor.flags & ACT_NODE_STATIC ) == 0 ){
			MEM_Free( character ) ;
		}
	}
}

int MGS00_CharacterInitRig( MGS00_CHARACTER *character, u_short const *joints,
	u_int flags )
{
	character->rigJoints = joints ;
	character->rigFlags |= flags ;

	if( character->rigFlags & MGS00_CHAR_RIG_ALLOC ){
		character->rig = MEM_Alloc( MGS00_RIG_SIZE, 2, 16 ) ;
		if( character->rig != NULL ){
			MGS00_RigInit( character->rig, character->model,
				character->motion ) ;
			MGS00_RigSetFlags( character->rig, 0xc0 ) ;
			if( character->rigFlags & MGS00_CHAR_RIG_EXPANDED ){
				MGS00_RigBuildExpanded( character->rig ) ;
			}
		}
	}

	if( ( character->setupFlags & MGS00_CHAR_EXTERNAL_CONTROL ) == 0 ){
		if( character->input->type == MGS00_INPUT_SCRIPT ){
			character->inputMap = MGS00_InputMapScript ;
		}else{
			character->inputMap = MGS00_InputMapPad ;
		}
	}

	character->act = MGS00_CharacterRigAct ;
	return 1 ;
}

void MGS00_CharacterApplyMovement( MGS00_CHARACTER *character )
{
	apply_movement( character ) ;
}

void MGS00_CharacterResolveWall( MGS00_CHARACTER *character )
{
	MGS00_COLLISION_HIT *contact ;
	MGS00_COLLISION_QUERY query ;
	FVECTOR testPosition ;
	FVECTOR line[ 3 ] ;
	FVECTOR hit ;
	FVECTOR push ;
	FVECTOR offset ;
	float blend ;
	float radius ;
	u_int index ;
	int count ;

	if( character->setupFlags & MGS00_CHAR_NO_COLLISION_UPDATE ) return ;

	if( ( character->flags & MGS00_CHAR_RADIUS_LOCK ) == 0 ){
		character->wallRadius = character->wallRadius * 0.8F +
			character->config->wallRadius * 0.2F ;
	}
	if( character->flags & MGS00_CHAR_AUX_COLLISION ){
		if( character->flags & MGS00_CHAR_AUX_BLEND ){
			blend = character->groundRate ;
			if( blend > 1.0F ) blend = 1.0F ;
			character->groundBlend = blend * character->groundTarget +
				( 1.0F - blend ) * character->groundBlend ;
			if( MGS00_FABSF( character->groundBlend -
				character->groundTarget ) < 1.0e-5F ){
				character->groundBlend = character->groundTarget ;
				character->flags &= ~MGS00_CHAR_AUX_BLEND ;
			}
		}
	}

	if( character->groundEnabled &&
		( character->flags & MGS00_CHAR_AUX_COLLISION ) ){
		query.radius = character->groundBlend ;
		query.position = *world_position( character ) ;
		if( MGS00_CollisionTestRadius( &query,
			character->collisionExtent | MGS00_COLLISION_MASK ) ){
			MGS00_CollisionGetAuxPush( &push ) ;
			limit_push_vector( &push ) ;
			push.vy = 0.0F ;
			add_vector( world_position( character ), &push ) ;
			sync_model_position( character ) ;
			copy_vector_xyz( &character->position,
				world_position( character ) ) ;
			character->flags |= MGS00_CHAR_COLLISION_ADJUSTED ;
		}
	}
	character_trace_nonfinite_stage( "wall-aux", character ) ;

	if( character->damage->category == 1 &&
		( character->groundLatch || character->groundBlocked ) ){
		radius = character->wallRadius ;
		if( character->groundLatch ) radius -= 200.0F ;
		scale_vector( &testPosition, &character->moveDirection, -700.0F ) ;
		add_vector( &testPosition, world_position( character ) ) ;
		query.radius = radius ;
		query.position = testPosition ;
		if( character->groundEnabled && MGS00_CollisionTestOffset( &query,
			character->collisionExtent | MGS00_COLLISION_MASK ) ){
			MGS00_CollisionGetAuxPush( &push ) ;
			push.vy = 0.0F ;
			add_vector( world_position( character ), &push ) ;
			sync_model_position( character ) ;
			copy_vector_xyz( &character->position,
				world_position( character ) ) ;
			character->flags |= MGS00_CHAR_COLLISION_ADJUSTED ;
		}
	}
	character_trace_nonfinite_stage( "wall-damage-offset", character ) ;

	copy_vector_xyz( &character->previousPosition, &character->position ) ;
	copy_vector_xyz( &character->position, world_position( character ) ) ;
	unit_vector( &push ) ;
	push.vx = 0.0F ;
	push.vy = 0.0F ;
	push.vz = 0.0F ;
	character->collisionCount = 0 ;

	if( character->groundEnabled ){
		count = MGS00_CollisionPrepare( &character->wallQuery,
			character->collisionExtent ) ;
		if( count != 0 ){
			collision_trace_wall_state( character, "player-prepared", NULL ) ;
			character->collisionCount = count ;
			MGS00_CollisionBegin() ;
			if( character->collisionCount != 0 &&
				character->verticalSpeed > 0.0F ){
				for( index = 0 ; index < character->collisionCount ; index++ ){
					contact = MGS00_CollisionGetContact( index ) ;
					if( contact != NULL && contact->normal.vy <
						MGS00_WALL_FALL_LIMIT &&
						( contact->type & 0x10 ) != 0 ){
						character->verticalSpeed = 0.0F ;
					}
				}
			}
			MGS00_CollisionGetPush( &push ) ;
			limit_push_vector( &push ) ;
			collision_trace_wall_state( character, "player-push", &push ) ;
			if( character->groundLockA || character->groundLockB ){
				push.vy = 0.0F ;
			}
			add_vector( world_position( character ), &push ) ;
			collision_trace_wall_state( character, "player-added", &push ) ;

			line[ 0 ] = character->previousPosition ;
			line[ 1 ] = *world_position( character ) ;
			sub_vector( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
			if( COL_LineCheck( line, &hit, character->collisionExtent ) ){
				DBG_Printf( "hehehe...\n" ) ;
				scale_vector( &offset, &COL_HitPlaneVec, 50.0F ) ;
				copy_vector_xyz( world_position( character ), &hit ) ;
				add_vector( world_position( character ), &offset ) ;
				collision_trace_wall_state( character, "player-line-hit", &hit ) ;
			}

			sync_model_position( character ) ;
			copy_vector_xyz( &character->position,
				world_position( character ) ) ;
			character->flags |= MGS00_CHAR_COLLISION_ADJUSTED ;
		}
		else{
			collision_trace_wall_state( character, "player-empty", NULL ) ;
		}
	}
	set_collision_contact_state( character ) ;
}

static void update_ground_callback( MGS00_CHARACTER *character )
{
	HZD_CALLBACK *callback ;
	COL_POLY *groundNode ;

	callback = &character->runtime.callback ;
	groundNode = character->groundNode ;
	character->rigGroundValid = 1 ;
	if( groundNode != NULL &&
		( groundNode->mask & MGS00_GROUND_NODE_DYNAMIC ) ){
		if( callback->owner != NULL ){
			if( character->runtime.node_ref == groundNode ){
				MGS00_NotifyGroundOwner( groundNode,
					character->damage->classId,
					MGS00_GROUND_EVENT_SAME ) ;
				return ;
			}
			MGS00_NotifyGroundOwner( callback->owner,
				character->damage->classId,
				MGS00_GROUND_EVENT_DETACH ) ;
			remove_ground_callback( character ) ;
		}
		callback->callback = character->act ;
		callback->work1 = character ;
		character->runtime.node_ref = groundNode ;
		unit_matrix( &character->runtime.matrix ) ;
		HZD_AddNodeCallback( groundNode, &character->runtime ) ;
		character->flags |= MGS00_CHAR_GROUND_CALLBACK ;
		MGS00_NotifyGroundOwner( groundNode,
			character->damage->classId, MGS00_GROUND_EVENT_ATTACH ) ;
		return ;
	}

	if( callback->owner != NULL ){
		MGS00_NotifyGroundOwner( callback->owner,
			character->damage->classId, MGS00_GROUND_EVENT_DETACH ) ;
		remove_ground_callback( character ) ;
		character->flags &= ~MGS00_CHAR_GROUND_CALLBACK ;
	}
}

void MGS00_CharacterResolveGround( MGS00_CHARACTER *character )
{
	FVECTOR line[ 3 ] ;
	FVECTOR rootHit ;
	FVECTOR rigHit ;
	FVECTOR offset ;
	FVECTOR target ;
	COL_POLY *groundNode ;
	float rootHeight ;
	float rayHeight ;
	float limit ;
	COL_POLY *rootNode ;
	COL_POLY *rootPoly ;
	COL_MOVER *rootOwner ;
	MGS00_GROUND_TRACE_RAY traceRay[ 3 ] ;

	if( character->setupFlags & MGS00_CHAR_NO_COLLISION_UPDATE ) return ;

	character->previousGroundDistance = character->groundDistance ;
	character->groundNode = NULL ;
	character->footGroundNode0 = NULL ;
	character->footGroundNode1 = NULL ;
	memset( traceRay, 0, sizeof( traceRay ) ) ;
	if( character->rigGroundValid ){
		rootHeight = character->motion->rootHeight ;
	}else{
		rootHeight = character->rigGroundOffset ;
	}
	rootHeight += character->rigGroundAdjust ;
	if( character->groundLockA || character->groundLockB ){
		rayHeight = rootHeight ;
	}else{
		rayHeight = character->wallRadius + MGS00_GROUND_ROOT_MARGIN ;
		if( rootHeight > rayHeight ) rayHeight = rootHeight ;
	}
	character->rigGroundAdjust = 0.0F ;

	line[ 0 ] = *world_position( character ) ;
	scale_vector( &offset, ( FVECTOR * )character->worldMatrix.m[ 1 ],
		-( rayHeight + MGS00_GROUND_RAY_LENGTH ) ) ;
	line[ 1 ] = line[ 0 ] ;
	add_vector( &line[ 1 ], &offset ) ;
	sub_vector( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
	groundNode = COL_LineCheckAlt( line, &rootHit,
		character->collisionExtent, MGS00_COLLISION_MASK ) ;
	rootNode = groundNode ;
	rootPoly = COL_HitPoly ;
	rootOwner = COL_HitOwner ;
	traceRay[ 0 ].start = line[ 0 ] ;
	traceRay[ 0 ].end = line[ 1 ] ;
	traceRay[ 0 ].hit = rootHit ;
	traceRay[ 0 ].node = rootNode ;
	traceRay[ 0 ].poly = rootPoly ;
	traceRay[ 0 ].owner = rootOwner ;
	if( groundNode == NULL ){
		character->groundDistanceRaw = MGS00_GROUND_RAY_LENGTH ;
		character->groundDistance = MGS00_GROUND_RAY_LENGTH ;
	}else{
		sub_vector( &offset, &line[ 0 ], &rootHit ) ;
		character->groundDistanceRaw = MGS00_SQRTF(
			vector_length_sq( &offset ) ) ;
		character->groundDistance = character->groundDistanceRaw - rayHeight ;
		if( character->groundBlocked == 0 &&
			character->verticalSpeed <= 0.0F ){
			if( character->groundLatch || character->groundLockA ||
				character->groundLockB ){
				limit = MGS00_GROUND_NEAR_LIMIT ;
			}else{
				limit = MGS00_GROUND_LIMIT ;
			}
			if( character->groundDistance <= limit ){
				copy_vector_xyz( &character->groundPoint, &rootHit ) ;
				character->groundNode = groundNode ;
				character->groundDistance = 0.0F ;
			}
		}
	}

	if( character->groundLatch == 0 && character->groundBlocked == 0 &&
		character->groundLockA == 0 && character->groundLockB == 0 ){
		line[ 0 ] = *( FVECTOR * )character->model->worldMats[ 17 ].m[ 3 ] ;
		scale_vector( &offset, ( FVECTOR * )character->worldMatrix.m[ 1 ],
			-MGS00_GROUND_JOINT_RAY ) ;
		line[ 1 ] = line[ 0 ] ;
		add_vector( &line[ 1 ], &offset ) ;
		sub_vector( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
		groundNode = COL_LineCheckAlt( line, &rigHit,
			character->collisionExtent, MGS00_COLLISION_MASK ) ;
		traceRay[ 1 ].start = line[ 0 ] ;
		traceRay[ 1 ].end = line[ 1 ] ;
		traceRay[ 1 ].hit = rigHit ;
		traceRay[ 1 ].node = groundNode ;
		traceRay[ 1 ].poly = COL_HitPoly ;
		traceRay[ 1 ].owner = COL_HitOwner ;
		if( groundNode != NULL ){
			character->footGroundNode0 = groundNode ;
			if( character->groundNode == NULL ){
				character->groundNode = groundNode ;
				rootHit.vx = world_position( character )->vx ;
				rootHit.vy = rigHit.vy ;
				rootHit.vz = world_position( character )->vz ;
				copy_vector_xyz( &character->groundPoint, &rootHit ) ;
				character->groundDistance = 0.0F ;
			}
		}

		line[ 0 ] = *( FVECTOR * )character->model->worldMats[ 21 ].m[ 3 ] ;
		line[ 1 ] = line[ 0 ] ;
		add_vector( &line[ 1 ], &offset ) ;
		sub_vector( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
		groundNode = COL_LineCheckAlt( line, &rigHit,
			character->collisionExtent, MGS00_COLLISION_MASK ) ;
		traceRay[ 2 ].start = line[ 0 ] ;
		traceRay[ 2 ].end = line[ 1 ] ;
		traceRay[ 2 ].hit = rigHit ;
		traceRay[ 2 ].node = groundNode ;
		traceRay[ 2 ].poly = COL_HitPoly ;
		traceRay[ 2 ].owner = COL_HitOwner ;
		if( groundNode != NULL ){
			character->footGroundNode1 = groundNode ;
			if( character->groundNode == NULL &&
				character->footGroundNode0 == NULL ){
				character->groundNode = groundNode ;
				rootHit.vx = world_position( character )->vx ;
				rootHit.vy = rigHit.vy ;
				rootHit.vz = world_position( character )->vz ;
				copy_vector_xyz( &character->groundPoint, &rootHit ) ;
				character->groundDistance = 0.0F ;
			}
		}
	}
	{
		char const *fromText, *toText ;
		u_int fromFrame, toFrame ;

		fromText = GS_Environment( "GS_TRACE_GROUND_FROM" ) ;
		toText = GS_Environment( "GS_TRACE_GROUND_TO" ) ;
		fromFrame = fromText != NULL ?
			( u_int )strtoul( fromText, NULL, 0 ) : 1U ;
		toFrame = toText != NULL ?
			( u_int )strtoul( toText, NULL, 0 ) : fromFrame ;
		if( fromText != NULL && ACT_FrameCount >= fromFrame &&
			ACT_FrameCount <= toFrame && character->damage != NULL &&
			character->damage->classId == 5 ){
			fprintf( stderr,
				"[ground-ray] frame=%u character=%p action=%d time=%d "
				"world=(%.9g,%.9g,%.9g) vertical=%.9g grounded=%u "
				"locks=(%u,%u) root-height=%.9g ray-height=%.9g "
				"line=(%.9g,%.9g,%.9g):(%.9g,%.9g,%.9g) "
				"node=%p owner=%p poly=%p poly-flags=%08x "
				"hit=(%.9g,%.9g,%.9g) raw=%.9g distance=%.9g "
				"rig=(%p,%p)\n",
				ACT_FrameCount, ( void * )character,
				character->currentAction, character->actionTime,
				world_position( character )->vx,
				world_position( character )->vy,
				world_position( character )->vz,
				character->verticalSpeed, character->grounded,
				character->groundLockA, character->groundLockB,
				rootHeight, rayHeight,
				line[ 0 ].vx, line[ 0 ].vy, line[ 0 ].vz,
				line[ 1 ].vx, line[ 1 ].vy, line[ 1 ].vz,
				( void * )rootNode, ( void * )rootOwner,
				( void * )rootPoly, rootPoly != NULL ? rootPoly->flags : 0U,
				rootNode != NULL ? rootHit.vx : 0.0F,
				rootNode != NULL ? rootHit.vy : 0.0F,
				rootNode != NULL ? rootHit.vz : 0.0F,
				character->groundDistanceRaw,
				character->groundDistance,
				( void * )character->footGroundNode0,
				( void * )character->footGroundNode1 ) ;
		}
	}
	collision_trace_floor_loss( character, traceRay,
		rootHeight, rayHeight ) ;

	if( character->groundDistance <= 0.0F &&
		character->verticalSpeed <= 0.0F ){
		scale_vector( &target, ( FVECTOR * )character->worldMatrix.m[ 1 ],
			rootHeight ) ;
		add_vector( &target, &rootHit ) ;
		target.vw += rootHit.vw ;
		if( character->groundMode != 0 ){
			copy_vector_xyz( world_position( character ), &target ) ;
			sync_model_position( character ) ;
			copy_vector_xyz( &character->position,
				world_position( character ) ) ;
		}
		character->groundDistance = 0.0F ;
		if( character->groundBlocked == 0 ) character->grounded = 1 ;
		character->groundLatch = 0 ;
		character->flags &= ~MGS00_CHAR_AIRBORNE ;
		character->verticalState = 0 ;
		character->verticalSpeed = 0.0F ;
		character->verticalTime = 0.0F ;
	}else if( character->groundMode == 1 ){
		character->grounded = 0 ;
		if( character->groundLockA == 0 && character->groundLatch == 0 &&
			character->groundBlocked == 0 && character->groundLockB == 0 ){
			character->groundLatch = 1 ;
			character->flags |= MGS00_CHAR_AIRBORNE ;
		}
	}else{
		character->grounded = 1 ;
		character->groundLatch = 0 ;
		character->flags &= ~MGS00_CHAR_AIRBORNE ;
	}
	update_ground_callback( character ) ;
}

void MGS00_CharacterUpdateModel( MGS00_CHARACTER *character )
{
	int transitionTime ;

	update_model_matrix( character ) ;
	put_model_matrix( character ) ;
	if( character->setupFlags & MGS00_CHAR_NO_MODEL_UPDATE ){
		AN_UpdateJointMatrices( character->model ) ;
		return ;
	}

	if( character->flags & MGS00_CHAR_MOTION_TRANSITION ){
		transitionTime = character->motionTransitionTime ;
		if( transitionTime == 0 ){
			if( character->motion != NULL ){
				character->motion->channels->flags &= ~MGS00_MOTION_CHANNEL_HELD ;
				character->motionTransitionTime = 0 ;
				character->flags &= ~MGS00_CHAR_MOTION_TRANSITION ;
			}
			character->flags &= ~MGS00_CHAR_MOTION_TRANSITION ;
		}
		transitionTime -= MGS00_MOTION_TRANSITION_STEP ;
		if( transitionTime < 0 ) transitionTime = 0 ;
		character->motionTransitionTime = transitionTime ;
	}else{
		character->motionTransitionTime = 0 ;
	}

	motion_trace_player_stage( "entry", character ) ;
	MGS00_MotionApply( character->motion, character->model ) ;
	motion_trace_player_stage( "apply", character ) ;
	apply_motion_root( character ) ;
	if( ( character->rigFlags & MGS00_CHAR_RIG_ALLOC ) &&
		character->rig != NULL ){
		MGS00_RigBeforeMotion( character->rig ) ;
	}
	motion_trace_player_stage( "rig-before", character ) ;
	MGS00_MotionAdvance( character->motion, character->model ) ;
	motion_trace_player_stage( "advance", character ) ;
	if( ( character->rigFlags &
		( MGS00_CHAR_RIG_ALLOC | MGS00_CHAR_RIG_EXPANDED ) ) &&
		character->rig != NULL ){
		MGS00_RigAfterMotion( character->rig ) ;
	}
	motion_trace_player_stage( "rig-after", character ) ;
	MGS00_MotionSync( character->motion, character->model ) ;
	motion_trace_player_stage( "sync", character ) ;
}

MGS00_METHOD_TABLE const *MGS00_CharacterMethods(
	MGS00_CHARACTER const *character )
{
	return ( MGS00_METHOD_TABLE const * )character->actor.vtable ;
}

void MGS00_CharacterUpdateInput( MGS00_CHARACTER *character )
{
	MGS00_INPUT_STATE *input ;
	u_int previous ;
	u_int current ;

	if( character->setupFlags & MGS00_CHAR_EXTERNAL_CONTROL ) return ;

	input = character->input ;
	if( input->type == MGS00_INPUT_NONE ) return ;

	input->previousButtons = input->currentButtons ;
	input->currentButtons = 0 ;

	if( input->type == MGS00_INPUT_PAD ){
		MGS00_CharacterMethods( character )->updatePad( character ) ;
		input->sequence = 0 ;
	}else{
		MGS00_CharacterSampleAnalog( character ) ;
		MGS00_CharacterApplyAnalog( character ) ;
		MGS00_CharacterMethods( character )->updateScript( character ) ;
	}

	previous = input->previousButtons ;
	current = input->currentButtons ;
	input->pressedButtons = ~previous & current ;
	input->releasedButtons = previous & ~current ;
}

void MGS00_CharacterRunActionExit( MGS00_CHARACTER *character )
{
	if( character->actionPending == 0 &&
		( character->flags & MGS00_CHAR_ACTION_OVERRIDE ) == 0 ){
		return ;
	}
	if( character->actionExit != NULL ){
		character->actionExit( character ) ;
		character->actionExit = NULL ;
	}
}

void MGS00_CharacterMethod13( MGS00_CHARACTER *character )
{
	( void )character ;
}

void MGS00_CharacterMethod14( MGS00_CHARACTER *character )
{
	( void )character ;
}
