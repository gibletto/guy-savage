#include "motion_workspace.h"
#include "motion_sequence.h"
#include "pc_runtime.h"
#include "character_skin.h"
#include "player.h"
#include "model_binding.h"
#include "../../include/packed_math.h"
#include "menuprim.h"
#include "player_camera_input.h"
#include "break_callback.h"
#include "frame_feedback.h"
#include "frame_feedback_effects.h"
#include "overlay_collision.h"
#include "overlay_helpers.h"
#include "player_effect_math.h"
#include "player_ribbons.h"
#include "player_particles.h"
#include "player_shadow.h"
#include "player_model_swap.h"
#include "stage_math.h"
#include "wind_manager.h"
#include "../../game/camera.h"
#include "../../game/game.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"

#include <math.h>

#include "mgs_mathf.h"
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "native_display.h"
#include "John_damage_reactions.h"
#include "player_normal_actions.h"
#include "player_wolf_actions.h"
#include "player_blade_actions.h"
#include "player_carry_actions.h"
#include "John_effects.h"
#include "motion.h"

MGS00_PLAYER *MGS00_PlayerWork ;
FMATRIX *MGS00_PlayerMatrix ;
FVECTOR *MGS00_PlayerPosition ;
FMATRIX *MGS00_PlayerLocalMatrix ;
FMATRIX *MGS00_PlayerWorldMatrices ;
AN_MODEL *MGS00_PlayerBody ;
COL_OBJ *MGS00_PlayerAuxiliary ;

static void player_register( MGS00_PLAYER *player )
{
	MGS00_PlayerWork = player ;
	MGS00_PlayerMatrix = &player->character.worldMatrix ;
	MGS00_PlayerPosition = &player->character.worldMatrix.row[ 3 ] ;
	MGS00_PlayerLocalMatrix = &player->bodyModel->local ;
	MGS00_PlayerWorldMatrices = player->bodyModel->worldMats ;
	MGS00_PlayerBody = player->bodyModel ;
	MGS00_PlayerAuxiliary = &player->character.collisionDamage ;
	SD_SetListener( &player->character.actor, MGS00_PlayerPosition ) ;
}

static void player_unregister( void )
{
	MGS00_PlayerWork = NULL ;
	MGS00_PlayerMatrix = NULL ;
	MGS00_PlayerPosition = NULL ;
	MGS00_PlayerLocalMatrix = NULL ;
	MGS00_PlayerWorldMatrices = NULL ;
	MGS00_PlayerBody = NULL ;
	MGS00_PlayerAuxiliary = NULL ;
	SD_SetListener( NULL, NULL ) ;
}

#define MGS00_PLAYER_MENU_STRIP		2
#define MGS00_PLAYER_MENU_RECT		3
#define MGS00_PLAYER_MENU_DISABLED	0x10
#define MGS00_PLAYER_MENU_ALPHA		0x0000008000000044ULL
#define MGS00_PLAYER_MENU_RGBA		0x80ffffff

#define MGS00_PLAYER_TIMER_IDLE		0
#define MGS00_PLAYER_TIMER_WAIT		1
#define MGS00_PLAYER_TIMER_EFFECT	2
#define MGS00_PLAYER_TIMER_RECOVER	3
#define MGS00_PLAYER_TIMER_STEP		5
#define MGS00_PLAYER_TIMER_EFFECT_TIME	200
#define MGS00_PLAYER_TIMER_HOLD_TIME	300
#define MGS00_PLAYER_TIMER_RECOVER_TIME	150
#define MGS00_PLAYER_TIMER_SOUND_ID	4202
#define MGS00_PLAYER_TIMER_SOUND_HOLD	112
#define MGS00_PLAYER_TIMER_SOUND_RECOVER	96

#define MGS00_PLAYER_COLLISION_ACTIVE	0x00000001
#define MGS00_PLAYER_COLLISION_KIND	2
#define MGS00_PLAYER_COLLISION_GROUP	0x00040000
#define MGS00_PLAYER_COLLISION_NO_EXCLUSION_GROUP	( ( u_int )-1 )

#define MGS00_PLAYER_INPUT_PRIMARY	0x00000001U
#define MGS00_PLAYER_INPUT_SECONDARY	0x00000002U
#define MGS00_PLAYER_INPUT_ACTION0	0x00000100U
#define MGS00_PLAYER_INPUT_ACTION1	0x00000200U
#define MGS00_PLAYER_INPUT_ACTION2	0x00000400U
#define MGS00_PLAYER_INPUT_CHARGE_RELEASE	0x01000000U
#define MGS00_PLAYER_INPUT_CHARGE_HOLD	0x02000000U
#define MGS00_PLAYER_INPUT_AUXILIARY	0x04000000U
#define MGS00_PLAYER_INPUT_MENU	0x08000000U
#define MGS00_PLAYER_TRIGGER_READY	0x01000000U
#define MGS00_PLAYER_TRIGGER_SOUND_ID	4240

#define MGS00_PLAYER_ACTION_SET_COUNT	14
#define MGS00_PLAYER_AUX_ACTION_COUNT	4
#define MGS00_PLAYER_BASE_ACTION_COUNT	22
#define MGS00_PLAYER_ALTERNATE_ACTION_COUNT	16
#define MGS00_PLAYER_INITIAL_ACTION_COUNT	3
#define MGS00_PLAYER_MODEL_SET_FADE	0x00400000U
#define MGS00_PLAYER_MOTION_MASK_ALL	( ( u_long )0xffffffffU )
#define MGS00_PLAYER_MOTION_DEFAULT_SPEED	-1.0F
#define MGS00_PLAYER_IDLE_COUNTER_START	99
#define MGS00_PLAYER_IDLE_COUNTER_LIMIT	300
#define MGS00_PLAYER_BASE_ACTION_BLEND	30
#define MGS00_PLAYER_BASE_ACTION_OVERRIDE	352
#define MGS00_PLAYER_BASE_SOUND_LEFT	0x000c104eU
#define MGS00_PLAYER_BASE_SOUND_RIGHT	0x000c102aU
#define MGS00_PLAYER_TARGET_FRAME_MASK	0x00000019U
#define MGS00_PLAYER_TARGET_KIND	6
#define MGS00_PLAYER_TARGET_NEAR	2000.0F
#define MGS00_PLAYER_TARGET_FAR	4000.0F

#define MGS00_PLAYER_EFFECT_PARTICLE_COLOR	0x80202064U
#define MGS00_PLAYER_EFFECT_PARTICLE_COUNT	68
#define MGS00_PLAYER_EFFECT_PARTICLE_SCALE	0.15F
#define MGS00_PLAYER_EFFECT_DIRECTION_SCALE	300.0F
#define MGS00_PLAYER_EFFECT_RANDOM_ANGLE	0.5235988F
#define MGS00_PLAYER_EFFECT_RANDOM_XZ	640.0F
#define MGS00_PLAYER_EFFECT_RANDOM_Y	240.0F

typedef struct _MGS00_PLAYER_BLADE_OFFSETS {
	FVECTOR	vector[ MGS00_PLAYER_BLADE_OFFSET_COUNT ] ;
} MGS00_PLAYER_BLADE_OFFSETS ;

static MGS00_CHARACTER_CONFIG const PlayerCharacterConfig = {
	500.0F, 400.0F, 400.0F, 60.0F, 0.5F, 101, 0.5F
} ;

static u_short const PlayerRigJoints[ 4 ] = { 4, 11, 8, 0 } ;
static float const PlayerZoneRadii[ 3 ] = { 2000.0F, 3500.0F, 4500.0F } ;
static FVECTOR const PlayerTargetUp = { 0.0F, 1.0F, 0.0F, 0.0F } ;

static FVECTOR const PlayerEffectOffsets[ 2 ][ 2 ] = {
	{
		{ -35.6F, -500.0F, -80.0F, 1.0F },
		{ -35.6F, 300.0F, -80.0F, 1.0F }
	},
	{
		{ 35.6F, -500.0F, -80.0F, 1.0F },
		{ 35.6F, 300.0F, -80.0F, 1.0F }
	}
} ;

static FVECTOR const PlayerBladeAttachments[ 2 ][ 3 ] = {
	{
		{ 456.84F, 0.0F, 0.0F, 1.0F },
		{ 456.84F, 0.0F, 50.0F, 1.0F },
		{ 456.84F, 0.0F, -50.0F, 1.0F }
	},
	{
		{ -456.84F, 0.0F, 0.0F, 1.0F },
		{ -456.84F, 0.0F, 50.0F, 1.0F },
		{ -456.84F, 0.0F, -50.0F, 1.0F }
	}
} ;

static MGS00_PLAYER_BLADE_OFFSETS const PlayerBladeModelOffsets[ 2 ] = {
	{ {
		{ 996.516F, 0.0F, 0.0F, 1.0F },
		{ 108.33F, -30.0F, -135.0F, 1.0F },
		{ 249.542F, 0.0F, 0.0F, 1.0F },
		{ 152.5F, -29.98F, -65.0F, 1.0F }
	} },
	{ {
		{ 996.516F, 0.0F, 0.0F, 1.0F },
		{ -108.33F, -30.0F, -135.0F, 1.0F },
		{ -249.542F, 0.0F, 0.0F, 1.0F },
		{ -152.5F, -29.98F, -65.0F, 1.0F }
	} }
} ;

void MGS00_PlayerGroundCallback( HZD_CALLBACK *entry, void *playerPointer,
	int eventType, void *param3 ) ;
void MGS00_CharacterUpdateGroundModel( MGS00_CHARACTER *character ) ;
void MGS00_PlayerAttackHit( void *owner, COL_OBJ *self, COL_OBJ *other ) ;
void MGS00_PlayerCollisionHit( COL_OBJ *self, COL_OBJ *other ) ;
void MGS00_PlayerBodyCollision( COL_OBJ *self, COL_OBJ *other ) ;
void MGS00_PlayerSensorCollision( COL_OBJ *self, COL_OBJ *other ) ;
void MGS00_PlayerDamageCollision( COL_OBJ *self, COL_OBJ *other ) ;
long MGS00_PlayerEffectDispatch( int operation, MGS00_PLAYER *player,
	FX_OBJTAG const *arg2, void const *arg3, void const *arg4,
	void const *arg5 ) ;

typedef char mgs00_player_state_flags_check[
	sizeof( ( ( MGS00_PLAYER * )0 )->stateFlags ) == 8 &&
	sizeof( ( ( MGS00_PLAYER * )0 )->crossActionFlags ) == 8 ? 1 : -1 ] ;
typedef char mgs00_player_model_set_layout_check[
	sizeof( MGS00_PLAYER_MODEL_SET ) == 0x8 + 4 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_MODEL_SET, owner ) == sizeof( void * ) &&
	offsetof( MGS00_PLAYER_MODEL_SET, model ) == 2 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_MODEL_SET, motion ) == 3 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_MODEL_SET, action ) == 4 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_MODEL_SET, fadeTime ) == 0x4 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_player_attach_layout_check[
	sizeof( CAM_ATTACH_CLIENT ) == 0x28 + 2 * sizeof( void * ) &&
	offsetof( CAM_ATTACH_CLIENT, vtable ) == 0x20 + sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_player_blade_offsets_layout_check[
	sizeof( MGS00_PLAYER_BLADE_OFFSETS ) == 0x40 ? 1 : -1 ] ;

typedef char mgs00_player_motion_state_layout_check[
	offsetof( MGS00_MOTION_CHANNEL, playTime ) == 0x28 + 4 * sizeof( void * ) ? 1 : -1 ] ;

int MGS00_PlayerTargetIsValid( MGS00_PLAYER *player )
{
	MGS00_DAMAGE_STATE *desc ;
	FX_OBJTAG *tag ;

	if( FX_ObjTagIsValid( player->crossTag ) == 0 ) return 0 ;
	tag = FX_ResolveTag( player->crossTag ) ;
	if( tag == NULL ) return 0 ;
	desc = tag->desc ;
	if( ( desc->flags & 0x400U ) != 0 ) return 0 ;
	return ( desc->flags & MGS00_DAMAGE_TARGET_EXCLUDE ) == 0 ;
}

typedef char mgs00_player_effect_layout_check[
	offsetof( GS_MESH_PART, flags ) == 0x80 + 6 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE, samples ) == 0x2e0 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE, part ) == 0x300 + 13 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE, flags ) == 0x300 + 14 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_player_timer_layout_check[
	sizeof( MGS00_PLAYER_TIMER ) == 0x28 + 10 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_TIMER, actor.vtable ) == 0x10 + 8 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_TIMER, state ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_TIMER, duration ) == 0x20 + 10 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_player_trail_layout_check[
	sizeof( MGS00_PLAYER_TRAIL ) == 0x30 + 20 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_TRAIL, distanceSquared ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_TRAIL, width ) == 0x1c + 10 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_TRAIL, delay ) == 0x20 + 10 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_TRAIL, remaining ) == 0x24 + 10 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_TRAIL, colorSource ) == 0x28 + 10 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_TRAIL, active ) == 0x28 + 11 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_TRAIL, position ) == 0x28 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_TRAIL, previousPosition ) == 0x20 + 16 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_TRAIL, part ) == 0x30 + 16 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_player_trail_attribute_layout_check[
	sizeof( MGS00_PLAYER_TRAIL_ATTRIBUTE ) == 0x10 ? 1 : -1 ] ;
typedef char mgs00_player_blade_layout_check[
	sizeof( MGS00_PLAYER_BLADE ) == 0x300 + 16 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE, attachment ) == 0x10 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE, velocity ) == 0x40 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE, control ) == 0x190 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE, samples ) == 0x2e0 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE, matrix ) == 0x300 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE, part ) == 0x300 + 13 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE, flags ) == 0x300 + 14 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE, source ) == 0x300 + 15 * sizeof( void * ) &&
	sizeof( ( ( MGS00_PLAYER_BLADE * )0 )->samples ) /
		sizeof( float ) == MGS00_PLAYER_BLADE_SAMPLE_COUNT &&
	sizeof( MGS00_PLAYER_BLADE ) == 0x300 + 16 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_player_blade_attribute_layout_check[
	sizeof( MGS00_PLAYER_BLADE_ATTRIBUTE ) == 0x10 ? 1 : -1 ] ;
typedef char mgs00_player_blade_effect_layout_check[
	sizeof( MGS00_PLAYER_BLADE_EFFECT ) == 0x100 + 16 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE_EFFECT, offset ) == 0x10 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE_EFFECT, previous ) == 0x30 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE_EFFECT, velocity ) == 0x50 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE_EFFECT, matrix ) == 0x70 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE_EFFECT, part ) == 0x70 + 13 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE_EFFECT, count ) == 0x70 + 14 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE_EFFECT, flags ) == 0x72 + 14 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE_EFFECT, alternateColor ) == 0x74 + 14 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE_EFFECT, source ) == 0x78 + 14 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_BLADE_EFFECT, samples ) == 0x78 + 15 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_player_chain_ribbon_layout_check[
	sizeof( MGS00_PLAYER_CHAIN_RIBBON ) == 0x180 + 16 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN_RIBBON, previousEndpoint ) == 0x10 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN_RIBBON, localEndpoint ) == 0x30 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN_RIBBON, point ) == 0x50 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN_RIBBON, velocity ) == 0xe0 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN_RIBBON, matrix ) == 0x170 + 12 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN_RIBBON, length ) == 0x170 + 14 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN_RIBBON, part ) == 0x180 + 14 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_player_chain_layout_check[
	sizeof( MGS00_PLAYER_CHAIN ) == 0x2c0 + 4 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN, flags ) == 0x10 &&
	offsetof( MGS00_PLAYER_CHAIN, owner ) == 0x18 &&
	offsetof( MGS00_PLAYER_CHAIN, ownerMatrix ) == 0x18 + sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN, reservedVector ) == 0x10 + 4 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN, anchor ) == 0x20 + 4 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN, camera ) == 0x40 + 4 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN, inputCamera ) == 0x100 + 4 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN, basis ) == 0x180 + 4 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN, eye ) == 0x200 + 4 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN, lookAt ) == 0x230 + 4 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN, limits ) == 0x260 + 4 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN, weights ) == 0x280 + 4 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CHAIN, values ) == 0x29c + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_player_control_layout_check[
	sizeof( MGS00_PLAYER_CONTROL_STATE ) == 0x08 &&
	sizeof( MGS00_PLAYER_CONTROL_ENTRY ) == 0x10 + 2 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CONTROL, state ) == sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CONTROL, selectedIndex ) == 0x200 + sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CONTROL, owner ) == 0x208 + 2 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_CONTROL, entryFlags ) == 0x20c + 3 * sizeof( void * ) &&
	sizeof( MGS00_PLAYER_CONTROL ) == 0x210 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_motion_channel_layout_check[
	sizeof( MGS00_MOTION_CHANNEL ) == 0x40 + 12 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, playTick ) == 0x2c + 4 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, move ) == 0x40 + 4 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, rotations ) == 0x40 + 11 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_motion_control_layout_check[
	offsetof( MGS00_MOTION, interpolationWork ) == 0x18 + 2 * sizeof( void * ) &&
	offsetof( MGS00_MOTION, sequence ) == 0x38 + 10 * sizeof( void * ) &&
	offsetof( MGS00_MOTION, sequenceTable ) == 0x44 + 11 * sizeof( void * ) &&
	sizeof( MGS00_MOTION ) == 0x70 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_motion_interpolation_joint_layout_check[
	sizeof( MGS00_MOTION_INTERPOLATION_JOINT ) == 0x0c ? 1 : -1 ] ;
typedef char mgs00_motion_segment_layout_check[
	sizeof( MGS00_MOTION_MOVE_SEGMENT ) == 0x20 + 4 * sizeof( void * ) &&
	sizeof( MGS00_MOTION_MOVE2_SEGMENT ) == 0x70 + 4 * sizeof( void * ) &&
	sizeof( MGS00_MOTION_ROOT_SEGMENT ) == 0x50 + 4 * sizeof( void * ) &&
	sizeof( MGS00_MOTION_FIX_SEGMENT ) == 0x20 + 4 * sizeof( void * ) &&
	sizeof( MGS00_MOTION_JOINT_SEGMENT ) == 0x50 + 4 * sizeof( void * ) &&
	sizeof( MGS00_MOTION_TRANS_SEGMENT ) == 0x60 + 4 * sizeof( void * ) ? 1 : -1 ] ;

int MGS00_WavingClothSetModel( u_long handle,
	u_int modelId ) ;

static void player_action_input_reset_silent( MGS00_PLAYER *player ) ;
int MGS00_PlayerOrientToVector( float rate, MGS00_PLAYER *player,
	FVECTOR *direction ) ;

void MGS00_PlayerGroundMoveAct( MGS00_CHARACTER *character, int time ) ;

void MGS00_PlayerBaseActionEnter( MGS00_CHARACTER *character ) ;

static s64 player_effect_callback( int operation, void *object,
	FX_OBJTAG const *arg2, void const *arg3, void const *arg4,
	void const *arg5 )
{
	return MGS00_PlayerEffectDispatch( operation, object,
		arg2, arg3, arg4, arg5 ) ;
}

static void player_destruct_callback( void *object, u_long flags )
{
	MGS00_PlayerDestruct( object, flags ) ;
}

static void player_before_action_callback( void *object )
{
	MGS00_PlayerBeforeAction( object ) ;
}

static void player_after_action_callback( void *object )
{
	MGS00_PlayerAfterAction( object ) ;
}

static void player_finish_input_callback( void *object )
{
	MGS00_PlayerFinishInput( object ) ;
}

static void player_update_script_callback( void *object )
{
	MGS00_PlayerUpdateScript( object ) ;
}

static void player_post_input_callback( void *object )
{
	MGS00_PlayerPostInput( object ) ;
}

static void player_damage_destruct_callback( void *object, u_long flags )
{
	MGS00_PlayerDamageDestruct( object, flags ) ;
}

static void player_timer_destruct_callback( void *object, u_long flags )
{
	MGS00_PlayerTimerDestruct( object, flags ) ;
}

static void player_timer_update_callback( void *object )
{
	MGS00_PlayerTimerUpdate( object ) ;
}

static void damage_object_destruct_callback( void *object, u_long flags )
{
	MGS00_DamageObjectDestruct( object, flags ) ;
}

MGS00_METHOD_TABLE const MGS00_PlayerMethodTable = {
	.actor = {
		.destroy = player_destruct_callback,
		.update = MGS00_CharacterUpdateCallback
	},
	.beforeAction = player_before_action_callback,
	.afterAction = player_after_action_callback,
	.finishInput = player_finish_input_callback,
	.reservedMethod06 = MGS00_CharacterMethod06,
	.applyMovement = MGS00_CharacterMovementCallback,
	.resolveWall = MGS00_CharacterWallCallback,
	.resolveGround = MGS00_CharacterGroundCallback,
	.updateInput = MGS00_CharacterInputCallback,
	.updatePad = MGS00_CharacterUpdatePadNoOp,
	.updateModel = MGS00_CharacterModelCallback,
	.updateScript = player_update_script_callback,
	.postInput = player_post_input_callback
} ;

ACT_VTABLE const MGS00_PlayerDamageMethodTable = {
	.destroy = player_damage_destruct_callback,
	.update = NULL
} ;

ACT_VTABLE const MGS00_PlayerTimerMethodTable = {
	.destroy = player_timer_destruct_callback,
	.update = player_timer_update_callback
} ;

ACT_VTABLE const MGS00_DamageObjectMethodTable = {
	.destroy = damage_object_destruct_callback,
	.update = NULL
} ;

MGS00_ACTION_ENTRY MGS00_PlayerBaseActionTable[ MGS00_PLAYER_ACTION_COUNT ] ;
#define MGS00_PlayerActionSet	( &MGS00_PlayerBaseActionTable[ MGS00_PLAYER_ACTION_BLADE_BASE ] )
#define MGS00_PlayerAuxActions	( &MGS00_PlayerBaseActionTable[ MGS00_PLAYER_ACTION_AUX_BASE ] )
static MGS00_ACTION_ENTRY MGS00_PlayerAlternateActionTable[
	MGS00_PLAYER_ALTERNATE_ACTION_COUNT ] ;
static MGS00_ACTION_ENTRY MGS00_PlayerInitialActions[
	MGS00_PLAYER_INITIAL_ACTION_COUNT ] ;
static MGS00_ACTION_ENTRY MGS00_PlayerVariant1000Actions[
	MGS00_PLAYER_INITIAL_ACTION_COUNT ] ;
static MGS00_ACTION_ENTRY MGS00_PlayerVariant4000Actions[
	MGS00_PLAYER_INITIAL_ACTION_COUNT ] ;
static MGS00_ACTION_ENTRY MGS00_PlayerVariant10000Actions[
	MGS00_PLAYER_INITIAL_ACTION_COUNT ] ;
static MGS00_ACTION_ENTRY MGS00_PlayerVariant8000Actions[
	MGS00_PLAYER_INITIAL_ACTION_COUNT ] ;
static MGS00_ACTION_ENTRY MGS00_PlayerBladeActionSet[
	MGS00_PLAYER_ACTION_SET_COUNT ] ;
static MGS00_ACTION_ENTRY MGS00_PlayerBladeAuxActions[
	MGS00_PLAYER_AUX_ACTION_COUNT ] ;
MGS00_PLAYER_TIMER *MGS00_PlayerTimer ;
u_long MGS00_ScreenTransitionHandle ;

typedef struct _MGS00_PLAYER_ACTION_CALLBACKS {
	MGS00_ACTION_CALLBACK	act ;
	MGS00_CHAR_CALLBACK	enter ;
	MGS00_CHAR_CALLBACK	exit ;
	u_int			flags ;
} MGS00_PLAYER_ACTION_CALLBACKS ;

/*
 * The player's action space is one flat index, and these tables are the pieces
 * copied into it.  Rows 0-17 below are global actions 0-17; rows 18-21 are
 * unused padding, because the blade set is spliced in at global index 22
 * (MGS00_PlayerActionSet).  Blade slot N is therefore global action 22 + N,
 * which is why the runtime traces call the aerial attack "action 34" and the
 * tornado "action 35" while the source calls them blade slots 12 and 13.
 *
 * player->combat.form chooses which whole table is live: 0 is this base moveset,
 * 1 is the alternate (wolf) moveset below.  Action 4 here and action 6 there are
 * the two halves of the change between them.
 *
 * A row whose Act still carries its index is one nothing has named yet; the
 * comment then says only which cluster it belongs to, which its shared enter and
 * exit already tell you (MoveActionEnter/Exit vs CombatActionEnter/Exit).
 */
static MGS00_PLAYER_ACTION_CALLBACKS const player_base_action_callbacks[
	MGS00_PLAYER_BASE_ACTION_COUNT ] = {
	/* 00  ground locomotion and idle */
	{ MGS00_PlayerGroundMoveAct, MGS00_PlayerBaseActionEnter, NULL, 0 },
	/* 01  short transition, own enter/exit (unnamed) */
	{ MGS00_PlayerBaseAction01Act, MGS00_PlayerBaseAction01Enter,
		MGS00_PlayerBaseAction01Exit, 0 },
	/* 02  jump: motion 330 -> 331 -> 332, arc from the .jump action data */
	{ MGS00_PlayerJumpAct, MGS00_PlayerJumpEnter,
		MGS00_PlayerJumpExit, 0 },
	/* 03  short transition, own enter/exit (unnamed) */
	{ MGS00_PlayerBaseAction03Act, MGS00_PlayerBaseAction03Enter,
		MGS00_PlayerBaseAction03Exit, 0 },
	/* 04  change into the wolf form, requested when the meter fills */
	{ MGS00_PlayerWolfTransformAct, MGS00_PlayerFormChangeEnter,
		MGS00_PlayerFormChangeExit, 3 },
	/* 05  move cluster (unnamed) */
	{ MGS00_PlayerBaseAction05Act, MGS00_PlayerMoveActionEnter,
		MGS00_PlayerMoveActionExit, 2 },
	/* 06  move cluster (unnamed) */
	{ MGS00_PlayerBaseAction06Act, MGS00_PlayerMoveActionEnter,
		MGS00_PlayerMoveActionExit, 2 },
	/* 07  move cluster (unnamed) */
	{ MGS00_PlayerBaseAction07Act, MGS00_PlayerMoveActionEnter,
		MGS00_PlayerMoveActionExit, 2 },
	/* 08  move cluster; also listed in player_release_actions (unnamed) */
	{ MGS00_PlayerBaseAction08Act, MGS00_PlayerMoveActionEnter,
		MGS00_PlayerMoveActionExit, 2 },
	/* 09  combat cluster; also listed in player_release_actions (unnamed) */
	{ MGS00_PlayerBaseAction09Act, MGS00_PlayerCombatActionEnter,
		MGS00_PlayerCombatActionExit, 2 },
	/* 10  combat cluster, grounded variant (unnamed) */
	{ MGS00_PlayerBaseAction10Act, MGS00_PlayerCombatActionEnter,
		MGS00_PlayerCombatActionExit, 2 },
	/* 11  combat cluster, grounded variant (unnamed) */
	{ MGS00_PlayerBaseAction11Act, MGS00_PlayerCombatActionEnter,
		MGS00_PlayerCombatActionExit, 2 },
	/* 12  combat cluster, grounded variant (unnamed) */
	{ MGS00_PlayerBaseAction12Act, MGS00_PlayerCombatActionEnter,
		MGS00_PlayerCombatActionExit, 2 },
	/* 13  combat cluster (unnamed) */
	{ MGS00_PlayerBaseAction13Act, MGS00_PlayerCombatActionEnter,
		MGS00_PlayerCombatActionExit, 2 },
	/* 14  combat cluster (unnamed) */
	{ MGS00_PlayerBaseAction14Act, MGS00_PlayerCombatActionEnter,
		MGS00_PlayerCombatActionExit, 2 },
	/* 15  own enter/exit despite the combat flags (unnamed) */
	{ MGS00_PlayerBaseAction15Act, MGS00_PlayerBaseAction15Enter,
		MGS00_PlayerBaseAction15Exit, 2 },
	/* 16  one-shot, no enter/exit (unnamed) */
	{ MGS00_PlayerBaseAction16Act, NULL, NULL, 1 },
	/* 17  death: motion 74, blood burst, GM_GameOverStart */
	{ MGS00_PlayerDeathAct, MGS00_PlayerMoveActionEnter,
		MGS00_PlayerMoveActionExit, 3 },
	/* 18-21  padding; the blade set starts at global index 22 */
	{ NULL, NULL, NULL, 0 }, { NULL, NULL, NULL, 0 },
	{ NULL, NULL, NULL, 0 }, { NULL, NULL, NULL, 0 }
} ;

/* The wolf-form moveset (player->combat.form == 1).  Rows 8-14 are the grab and
   throw set that stands in for the base form's blade swings; rows 7 and 15 have
   no Act of their own and reuse another row's, as in the original table. */
static MGS00_PLAYER_ACTION_CALLBACKS const player_alternate_action_callbacks[
	MGS00_PLAYER_ALTERNATE_ACTION_COUNT ] = {
	/* 00  idle */
	{ MGS00_PlayerAlternateAction00Act, MGS00_PlayerBaseActionEnter, NULL, 0 },
	/* 01  short transition, reuses base 1's enter/exit (unnamed) */
	{ MGS00_PlayerAlternateAction01Act, MGS00_PlayerBaseAction01Enter,
		MGS00_PlayerBaseAction01Exit, 0 },
	/* 02  short transition, reuses the jump enter/exit (unnamed) */
	{ MGS00_PlayerAlternateAction02Act, MGS00_PlayerJumpEnter,
		MGS00_PlayerJumpExit, 0 },
	/* 03  no enter/exit (unnamed) */
	{ MGS00_PlayerAlternateAction03Act, NULL, NULL, 0 },
	/* 04  no enter/exit (unnamed) */
	{ MGS00_PlayerAlternateAction04Act, NULL, NULL, 3 },
	/* 05  no enter/exit (unnamed) */
	{ MGS00_PlayerAlternateAction05Act, NULL, NULL, 3 },
	/* 06  change back out of the wolf form */
	{ MGS00_PlayerWolfRevertAct, MGS00_PlayerFormChangeEnter,
		MGS00_PlayerFormChangeExit, 3 },
	/* 07  death; the same Act as base 17, there is no alternate version */
	{ MGS00_PlayerDeathAct, MGS00_PlayerMoveActionEnter,
		MGS00_PlayerMoveActionExit, 3 },
	/* 08  grab/throw set (unnamed) */
	{ MGS00_PlayerAlternateAction08Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	/* 09  grab/throw set (unnamed) */
	{ MGS00_PlayerAlternateAction09Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	/* 10  grab/throw set (unnamed) */
	{ MGS00_PlayerAlternateAction10Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	/* 11  grab/throw set, has its own Finish helper (unnamed) */
	{ MGS00_PlayerAlternateAction11Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	/* 12  the carry: holds the target until it escapes or is let go */
	{ MGS00_PlayerAlternateAction12Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerAlternateAction12Exit, 1 },
	/* 13  grab/throw set; reused as debris variant action 0 (unnamed) */
	{ MGS00_PlayerAlternateAction13Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	/* 14  the throw */
	{ MGS00_PlayerAlternateAction14Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	/* 15  repeats row 14's Act; no AlternateAction15Act exists */
	{ MGS00_PlayerAlternateAction14Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 }
} ;

/* One three-action moveset per category of thing the player can pick up:
   0 takes hold of it, 1 carries, 2 throws.  The category is the
   MGS00_PLAYER_ATTACH_GROUP_* bit the held object matches, and the tables
   below are copied over the action set when that bit is set.  This first one
   is the pole ("umai bo"); the bodies are in player_carry_actions.c. */
static MGS00_PLAYER_ACTION_CALLBACKS const player_initial_action_callbacks[
	MGS00_PLAYER_INITIAL_ACTION_COUNT ] = {
	{ MGS00_PlayerInitialAction00Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerInitialAction01Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerInitialAction02Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 }
} ;

/* ATTACH_GROUP_1000: the pole again, thrown from the carried pose. */
static MGS00_PLAYER_ACTION_CALLBACKS const player_variant_1000_callbacks[
	MGS00_PLAYER_INITIAL_ACTION_COUNT ] = {
	{ MGS00_PlayerVariant1000Action00Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerVariant1000Action01Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerVariant1000Action02Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 }
} ;

/* ATTACH_GROUP_4000: loose debris.  No Acts of its own - it reuses the wolf
   form's grab-and-throw pair, and row 2 repeats row 1 as in the original. */
static MGS00_PLAYER_ACTION_CALLBACKS const player_variant_4000_callbacks[
	MGS00_PLAYER_INITIAL_ACTION_COUNT ] = {
	{ MGS00_PlayerAlternateAction13Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerAlternateAction14Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerAlternateAction14Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 }
} ;

/* ATTACH_GROUP_10000: a large body. */
static MGS00_PLAYER_ACTION_CALLBACKS const player_variant_10000_callbacks[
	MGS00_PLAYER_INITIAL_ACTION_COUNT ] = {
	{ MGS00_PlayerVariant10000Action00Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerVariant10000Action01Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerVariant10000Action02Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 }
} ;

/* ATTACH_GROUP_8000: a medium body. */
static MGS00_PLAYER_ACTION_CALLBACKS const player_variant_8000_callbacks[
	MGS00_PLAYER_INITIAL_ACTION_COUNT ] = {
	{ MGS00_PlayerVariant8000Action00Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerVariant8000Action01Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerVariant8000Action02Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 }
} ;

/* The blade moveset, spliced into the flat action space at global index 22, so
   slot N here is global action 22 + N.  Slots 0-11 are the ground combo steps;
   only the last two have been pinned to a named move. */
static MGS00_PLAYER_ACTION_CALLBACKS const player_blade_action_callbacks[
	MGS00_PLAYER_ACTION_SET_COUNT ] = {
	{ MGS00_PlayerBladeAction00Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerBladeAction01Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerBladeAction02Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerBladeAction03Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerBladeAction04Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerBladeAction05Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerBladeAction06Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerBladeAction07Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerBladeAction08Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerBladeAction09Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerBladeAction10Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerBladeAction11Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	/* 12 (global 34)  aerial attack: leaps, then swings mid-air */
	{ MGS00_PlayerAerialBladeAct, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	/* 13 (global 35)  tornado spin finisher, motion 335 */
	{ MGS00_PlayerTornadoSpinAct, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 }
} ;

static MGS00_PLAYER_ACTION_CALLBACKS const player_blade_aux_action_callbacks[
	MGS00_PLAYER_AUX_ACTION_COUNT ] = {
	{ MGS00_PlayerBladeAuxAction00Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerBladeAuxAction01Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerBladeAuxAction02Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 },
	{ MGS00_PlayerBladeAuxAction03Act, MGS00_PlayerBladeActionEnter,
		MGS00_PlayerBladeActionExit, 1 }
} ;

static MGS00_ACTION_DATA const player_base_action_data[
	MGS00_PLAYER_BASE_ACTION_COUNT ] = {
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .jump = { 300.0F, 400.0F, 11.0F, 150.0F } },
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .base = { 150.0F, 150.0F, 300.0F } },
	{ .base = { 150.0F, 150.0F, 450.0F } },
	{ .base = { 150.0F, 150.0F, 0.0F } },
	{ .base = { 150.0F, 150.0F, 0.0F } },
	{ .base = { 150.0F, 150.0F, 0.0F } },
	{ .base = { 150.0F, 150.0F, 0.0F } },
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .blade = { 0 } }
} ;

static MGS00_ACTION_DATA const player_alternate_action_data[
	MGS00_PLAYER_ALTERNATE_ACTION_COUNT ] = {
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .jump = { 300.0F, 400.0F, 11.0F, 150.0F } },
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .blade = { 0 } },
	{ .blade = { 120.0F, 70.0F, 80.0F, 1000.0F, 300.0F, 200.0F, 2.0F, 16.0F, 32.0F, 65552.0F } },
	{ .blade = { 120.0F, 70.0F, 80.0F, 1000.0F, 300.0F, 200.0F, 3.0F, 16.0F, 32.0F, 131088.0F } },
	{ .blade = { 100.0F, 60.0F, 130.0F, 1000.0F, 300.0F, 200.0F, 15.0F, 16.0F, 32.0F, 65568.0F } },
	{ .blade = { 100.0F, 60.0F, 130.0F, 1000.0F, 300.0F, 200.0F, 15.0F, 32.0F, 32.0F, 131104.0F } },
	{ .blade = { 100.0F, 60.0F, 130.0F, 2000.0F, 300.0F, 200.0F, 22.0F, 65536.0F, 32.0F, 196672.0F } },
	{ .blade = { 5.0F, 40.0F, 60.0F, 1000.0F, 300.0F, 200.0F, 4.0F, 16.0F, 32.0F, 128.0F } },
	{ .blade = { 5.0F, 40.0F, 60.0F, 1000.0F, 300.0F, 200.0F, 4.0F, 16.0F, 32.0F, 32.0F } },
	{ .blade = { 5.0F, 40.0F, 60.0F, 1000.0F, 300.0F, 200.0F, 4.0F, 16.0F, 32.0F, 32.0F } }
} ;

static MGS00_ACTION_DATA const player_initial_action_data[
	MGS00_PLAYER_INITIAL_ACTION_COUNT ] = {
	{ .blade = { 5.0F, 40.0F, 60.0F, 1000.0F, 300.0F, 200.0F, 4.0F, 16.0F, 32.0F, 128.0F } },
	{ .blade = { 5.0F, 130.0F, 150.0F, 1000.0F, 300.0F, 200.0F, 4.0F, 16.0F, 32.0F, 16.0F } },
	{ .blade = { 5.0F, 40.0F, 60.0F, 1000.0F, 300.0F, 200.0F, 4.0F, 16.0F, 32.0F, 32.0F } }
} ;

static MGS00_ACTION_DATA const player_variant_1000_data[
	MGS00_PLAYER_INITIAL_ACTION_COUNT ] = {
	{ .blade = { 5.0F, 40.0F, 60.0F, 1000.0F, 300.0F, 200.0F, 4.0F, 16.0F, 32.0F, 128.0F } },
	{ .blade = { 5.0F, 300.0F, 400.0F, 1000.0F, 300.0F, 200.0F, 4.0F, 16.0F, 32.0F, 16.0F } },
	{ .blade = { 5.0F, 40.0F, 60.0F, 1000.0F, 300.0F, 200.0F, 4.0F, 16.0F, 32.0F, 32.0F } }
} ;

static MGS00_ACTION_DATA const player_variant_4000_data[
	MGS00_PLAYER_INITIAL_ACTION_COUNT ] = {
	{ .blade = { 5.0F, 40.0F, 60.0F, 1000.0F, 300.0F, 200.0F, 4.0F, 16.0F, 32.0F, 128.0F } },
	{ .blade = { 5.0F, 40.0F, 60.0F, 1000.0F, 300.0F, 200.0F, 4.0F, 16.0F, 32.0F, 32.0F } },
	{ .blade = { 5.0F, 40.0F, 60.0F, 1000.0F, 300.0F, 200.0F, 4.0F, 16.0F, 32.0F, 32.0F } }
} ;

static MGS00_ACTION_DATA const player_variant_special_data[
	MGS00_PLAYER_INITIAL_ACTION_COUNT ] = {
	{ .blade = { 5.0F, 40.0F, 60.0F, 1000.0F, 300.0F, 200.0F, 4.0F, 16.0F, 32.0F, 65664.0F } },
	{ .blade = { 5.0F, 130.0F, 150.0F, 1000.0F, 300.0F, 200.0F, 4.0F, 16.0F, 32.0F, 16.0F } },
	{ .blade = { 5.0F, 40.0F, 60.0F, 1000.0F, 300.0F, 200.0F, 4.0F, 16.0F, 32.0F, 32.0F } }
} ;

static MGS00_ACTION_DATA const player_blade_action_data[
	MGS00_PLAYER_ACTION_SET_COUNT ] = {
	{ .blade = { 160.0F, 40.0F, 60.0F, 1000.0F, 200.0F, 200.0F, 3.0F, 16.0F, 0.0F, 131088.0F } },
	{ .blade = { 160.0F, 40.0F, 60.0F, 1000.0F, 200.0F, 200.0F, 3.0F, 16.0F, 0.0F, 65552.0F } },
	{ .blade = { 160.0F, 40.0F, 60.0F, 1000.0F, 200.0F, 200.0F, 4.0F, 16.0F, 0.0F, 65552.0F } },
	{ .blade = { 160.0F, 40.0F, 60.0F, 1000.0F, 200.0F, 200.0F, 2.0F, 16.0F, 0.0F, 65552.0F } },
	{ .blade = { 160.0F, 40.0F, 60.0F, 1000.0F, 200.0F, 200.0F, 5.0F, 16.0F, 0.0F, 131088.0F } },
	{ .blade = { 160.0F, 40.0F, 60.0F, 1000.0F, 200.0F, 200.0F, 4.0F, 16.0F, 0.0F, 65552.0F } },
	{ .blade = { 200.0F, 120.0F, 160.0F, 1000.0F, 200.0F, 200.0F, 4.0F, 32.0F, 0.0F, 65568.0F } },
	{ .blade = { 200.0F, 60.0F, 80.0F, 1000.0F, 200.0F, 200.0F, 4.0F, 32.0F, 0.0F, 196640.0F } },
	{ .blade = { 200.0F, 120.0F, 160.0F, 400.0F, 400.0F, 200.0F, 4.0F, 32.0F, 0.0F, 32.0F } },
	{ .blade = { 180.0F, 40.0F, 60.0F, 200.0F, 3000.0F, 200.0F, 4.0F, 32.0F, 0.0F, 65568.0F } },
	{ .blade = { 100.0F, 40.0F, 60.0F, 1000.0F, 500.0F, 200.0F, 16.0F, 16.0F, 0.0F, 16.0F } },
	{ .blade = { 100.0F, 40.0F, 60.0F, 300.0F, 500.0F, 200.0F, 16.0F, 512.0F, 16.0F, 32.0F } },
	{ .blade = { 100.0F, 40.0F, 60.0F, 1500.0F, 200.0F, 200.0F, 3.0F, 16.0F, 6160.0F, 196640.0F } },
	{ .blade = { 160.0F, 40.0F, 60.0F, 1000.0F, 200.0F, 200.0F, 4.0F, 16.0F, 4096.0F, 196672.0F } }
} ;

static MGS00_ACTION_DATA const player_blade_aux_action_data[
	MGS00_PLAYER_AUX_ACTION_COUNT ] = {
	{ .blade = { 200.0F, 600.0F, 700.0F, 1000.0F, 200.0F, 200.0F, 3.0F, 16.0F, 0.0F, 131088.0F } },
	{ .blade = { 200.0F, 40.0F, 60.0F, 1000.0F, 200.0F, 200.0F, 3.0F, 16.0F, 0.0F, 65552.0F } },
	{ .blade = { 200.0F, 40.0F, 60.0F, 1000.0F, 200.0F, 200.0F, 3.0F, 16.0F, 0.0F, 131088.0F } },
	{ .blade = { 200.0F, 40.0F, 60.0F, 1000.0F, 200.0F, 200.0F, 3.0F, 16.0F, 0.0F, 196624.0F } }
} ;

static int mgs00_player_bone_motion_frame ;
static FVECTOR mgs00_player_bone_position[ MGS00_PLAYER_FOG_BONE_COUNT ] ;

static FVECTOR mgs00_player_bone_motion[ MGS00_PLAYER_FOG_BONE_COUNT ] ;

void MGS00_PlayerBoneMotionUpdate( void )
{
	MGS00_PLAYER_FRAME_LINK	*frameLink ;
	FVECTOR	*world ;
	int	frame ;
	int	i ;

	frameLink = ( MGS00_PLAYER_FRAME_LINK * )linkvarbuf ;
	frame = frameLink->frame ;
	if( mgs00_player_bone_motion_frame == frame ) return ;

	if( mgs00_player_bone_motion_frame == 0 ){
		mgs00_player_bone_motion_frame = 0 ;
		for( i = 0 ; i < MGS00_PLAYER_FOG_BONE_COUNT ; i++ ){
			mgs00_player_bone_position[ i ].vx = 0.0F ;
			mgs00_player_bone_position[ i ].vy = 0.0F ;
			mgs00_player_bone_position[ i ].vz = 0.0F ;
			mgs00_player_bone_position[ i ].vw = 1.0F ;
			mgs00_player_bone_motion[ i ] =
				mgs00_player_bone_position[ i ] ;
		}
		return ;
	}

	mgs00_player_bone_motion_frame = frame ;
	for( i = 0 ; i < MGS00_PLAYER_FOG_BONE_COUNT ; i++ ){
		world = ( FVECTOR * )( void * )
			MGS00_PlayerBody->worldMats[ i ].m[ 3 ] ;
		mgs00_player_bone_motion[ i ].vx = world->vx -
			mgs00_player_bone_position[ i ].vx ;
		mgs00_player_bone_motion[ i ].vy = world->vy -
			mgs00_player_bone_position[ i ].vy ;
		mgs00_player_bone_motion[ i ].vz = world->vz -
			mgs00_player_bone_position[ i ].vz ;
		mgs00_player_bone_position[ i ].vx = world->vx ;
		mgs00_player_bone_position[ i ].vy = world->vy ;
		mgs00_player_bone_position[ i ].vz = world->vz ;
	}
}

FVECTOR *MGS00_GetPlayerBoneMotion( int index )
{
	return &mgs00_player_bone_motion[ index ] ;
}

static int motion_crossed_time( MGS00_MOTION *motion,
	float time ) ;

static void player_control_select( MGS00_PLAYER_CONTROL *control )
{
	if( control->selectedIndex == -1 ){
		control->selectedIndex = control->entryIndex ;
		control->selectedFlags = control->entryFlags ;
		if( GS_Environment( "GS_TRACE_PLAYER_COMBO" ) != NULL ){
			MGS00_PLAYER *player = control->owner ;
			fprintf( stderr,
				"[player-combo] select frame=%d action=%d actionTime=%d "
				"entry=%d required=%d bit=%d count=%u timer=%d "
				"lock=%d gate=%d pressed=%08x\n",
				ACT_TimerFrameCount, player->character.currentAction,
				player->character.actionTime, control->entryIndex,
				control->entries[ control->entryIndex ].requiredAction,
				control->bitIndex, player->combat.comboCount,
				player->combat.comboTime, player->character.actionLock,
				player->character.actionQueueGate,
				player->character.input->pressedButtons ) ;
		}
	}
}

static void player_control_primary( MGS00_PLAYER_CONTROL *control,
	MGS00_PLAYER_CONTROL_STATE *state )
{
	MGS00_PLAYER *player ;

	if( state->phase != 0 ) return ;
	player = control->owner ;
	if( ( player->character.input->pressedButtons & 0x100 ) == 0 ) return ;
	player_control_select( control ) ;
}

void MGS00_PlayerBeginControlTransition( MGS00_PLAYER *player,
	int time )
{
	MGS00_MOTION *motion ;

	motion = player->character.motion ;
	if( motion != NULL ){
		motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
		player->character.motionTransitionTime = time ;
		player->character.flags |= MGS00_CHAR_MOTION_TRANSITION ;
	}
	motion = player->modelSet.motion ;
	motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
	player->modelSet.fadeTime = time ;
	player->modelSet.flags |= 0x00400000 ;
}

static void player_control_timed( MGS00_PLAYER_CONTROL *control,
	MGS00_PLAYER_CONTROL_STATE *state )
{
	MGS00_PLAYER *player ;
	MGS00_MOTION *motion ;

	player = control->owner ;
	if( state->phase == 0 ){
		if( ( player->character.input->pressedButtons & 0x100 ) == 0 ){
			return ;
		}
		if( state->time < 50 ) return ;
		if( state->time < 90 ){
			state->phase = 99 ;
		}else if( state->time < 151 ){
			state->phase = 1 ;
		}else{
			state->phase = 99 ;
		}
		return ;
	}
	if( state->phase != 1 ) return ;
	motion = player->character.motion ;
	if( !motion_crossed_time( motion, 285.0F ) ) return ;
	player_control_select( control ) ;
	MGS00_PlayerBeginControlTransition( player, 100 ) ;
	state->phase = 0 ;
	state->time = 0 ;
	player->combat.comboCount = 0 ;
	player->combat.comboTime = 0 ;
	MGS00_SpawnMatrixBurstPair( &player->bladeModel[ 1 ]->local ) ;
}

static void player_control_secondary( MGS00_PLAYER_CONTROL *control,
	MGS00_PLAYER_CONTROL_STATE *state )
{
	MGS00_PLAYER *player ;

	if( state->phase != 0 ) return ;
	player = control->owner ;
	if( ( player->character.input->pressedButtons & 0x100 ) == 0 ) return ;
	player_control_select( control ) ;
}

static void player_control_grounded( MGS00_PLAYER_CONTROL *control,
	MGS00_PLAYER_CONTROL_STATE *state )
{
	MGS00_PLAYER *player ;

	if( state->phase != 0 ) return ;
	player = control->owner ;
	if( ( player->character.input->pressedButtons & 0x100 ) == 0 ) return ;
	player_control_select( control ) ;
}

static void player_control_height( MGS00_PLAYER_CONTROL *control,
	MGS00_PLAYER_CONTROL_STATE *state )
{
	MGS00_PLAYER *player ;

	if( state->phase != 0 ) return ;
	player = control->owner ;
	if( ( player->character.input->pressedButtons & 0x100 ) == 0 ) return ;
	if( player->character.groundDistance <= 1000.0F ) return ;
	player_control_select( control ) ;
}

static void player_control_release( MGS00_PLAYER_CONTROL *control,
	MGS00_PLAYER_CONTROL_STATE *state )
{
	MGS00_PLAYER *player ;

	if( state->phase != 0 ) return ;
	player = control->owner ;
	if( player->timerReset != 0 ) return ;
	if( ( player->character.input->pressedButtons & 0x400 ) == 0 ) return ;
	player_control_select( control ) ;
}

static void player_control_target( MGS00_PLAYER_CONTROL *control,
	MGS00_PLAYER_CONTROL_STATE *state )
{
	MGS00_PLAYER *player ;

	if( state->phase != 0 ) return ;
	player = control->owner ;
	if( ( player->character.input->pressedButtons & 0x400 ) == 0 ) return ;
	if( !MGS00_PlayerCollisionTargetIsValid( player ) ) return ;
	player_control_select( control ) ;
}

static void player_control_attack( MGS00_PLAYER_CONTROL *control,
	MGS00_PLAYER_CONTROL_STATE *state )
{
	MGS00_PLAYER *player ;

	if( state->phase != 0 ) return ;
	player = control->owner ;
	if( ( player->character.input->pressedButtons & 0x400 ) == 0 ) return ;
	player_control_select( control ) ;
}

static MGS00_PLAYER_CONTROL_ENTRY const player_control_entries[] = {
	{ player_control_primary,    0, ( u_long )0xffffffffU, 0x0001, 0 },
	{ player_control_primary,    1, ( u_long )0x00000011U, 0x0001, 0 },
	{ player_control_primary,    2, ( u_long )0x00000002U, 0x0001, 0 },
	{ player_control_primary,    3, ( u_long )0x00000004U, 0x0001, 0 },
	{ player_control_timed,      4, ( u_long )0x00000000U, 0x0001, 0 },
	{ player_control_secondary, -1, ( u_long )0xffffffffU, 0x2041, 0 },
	{ player_control_secondary,  1, ( u_long )0x00000020U, 0x0041, 0 },
	{ player_control_secondary,  2, ( u_long )0x00000040U, 0x0041, 0 },
	{ player_control_secondary,  3, ( u_long )0x00000080U, 0x0041, 0 },
	{ player_control_grounded,  -1, ( u_long )0xffffffffU, 0x0011, 0 },
	{ player_control_height,    -1, ( u_long )0xffffffffU, 0x0002, 0 },
	{ player_control_release,   -1, ( u_long )0xffffffffU, 0x1101, 0 },
	{ player_control_target,    -1, ( u_long )0x00000000U, 0x0301, 0 },
	{ player_control_primary,   -1, ( u_long )0xffffffffU, 0x0321, 0 },
	{ player_control_attack,    -1, ( u_long )0xffffffffU, 0x0323, 0 },
	{ NULL,                      0, ( u_long )0x00000000U, 0x0000, 0 }
} ;

static int player_control_entry_is_active( MGS00_PLAYER *player,
	u_int flags )
{
	int mode ;

	if( ( ( player->character.flags & MGS00_CHAR_CAMERA_ATTACHED ) != 0 ) !=
	    ( ( flags & 0x0020 ) != 0 ) ) return 0 ;
	if( ( player->crossCount > 0 ) != ( ( flags & 0x0040 ) != 0 ) ){
		if( ( flags & 0x0200 ) == 0 ) return 0 ;
		if( ( ( player->character.flags & 0x00020000 ) != 0 ) !=
		    ( ( flags & 0x0010 ) != 0 ) &&
		    ( flags & 0x0100 ) == 0 ) return 0 ;
	}else if( ( ( player->character.flags & 0x00020000 ) != 0 ) !=
		( ( flags & 0x0010 ) != 0 ) && ( flags & 0x0100 ) == 0 ){
		return 0 ;
	}
	if( player->character.grounded == 0 ||
	    player->character.groundLatch != 0 ){
		mode = 2 ;
	}else if( player->character.groundBlocked == 0 ){
		mode = 1 ;
	}else{
		mode = 2 ;
	}
	return ( flags & mode ) != 0 ;
}

static int player_control_update(
	MGS00_PLAYER_CONTROL *control )
{
	MGS00_PLAYER_CONTROL_ENTRY const *entry ;
	MGS00_PLAYER_CONTROL_STATE *state ;
	MGS00_PLAYER *player ;
	u_long active ;
	u_short phase ;
	u_int bit ;

	player = control->owner ;
	if( player->character.actionPending != 0 ) return 0 ;
	if( player->character.queuedActionPending != 0 ) return 0 ;
	control->selectedFlags = 0 ;
	control->selectedIndex = -1 ;
	player->activeControlMask = 0 ;
	active = player->enabledControlMask ;
	control->entryIndex = 0 ;
	while( active != 0 ){
		if( ( active & 1 ) != 0 ){
			entry = &control->entries[ control->entryIndex ] ;
			state = &control->state[ control->entryIndex ] ;
			control->entryFlags = entry->flags ;
			if( player_control_entry_is_active( player, entry->flags ) ){
				if( entry->requiredAction == -1 ||
				    player->combat.comboCount ==
					( u_int )entry->requiredAction ){
					bit = 1U << ( control->bitIndex & 31 ) ;
					if( ( entry->mask & ( u_long )bit ) != 0 ){
						phase = state->phase ;
						entry->callback( control, state ) ;
						if( phase == state->phase ){
							state->time += 5 ;
						}else{
							state->time = 0 ;
						}
						player->activeControlMask |=
							( u_long )( 1U <<
							( control->entryIndex & 31 ) ) ;
					}
				}
			}
		}
		control->entryIndex++ ;
		active >>= 1 ;
	}
	return control->selectedIndex != -1 ;
}

int MGS00_PlayerCollisionTargetIsValid(
	MGS00_PLAYER *player )
{
	MGS00_DAMAGE_STATE *damage ;
	COL_OBJ *target ;
	FVECTOR line[ 3 ] ;
	FVECTOR point ;
	FVECTOR direction ;
	float distance ;
	float lengthSquared ;
	float inverse ;
	int result ;

	result = 0 ;
	ACT_BeginFindKind3A2() ;
	for( target = ACT_FindFirstKind6() ;
	     target != NULL ;
	     target = ACT_FindFirstKind6() ){
		damage = target->damageState ;
		if( damage != NULL && damage->current <= 0 ) continue ;
		if( ( target->frame_flags & MGS00_PLAYER_TARGET_FRAME_MASK ) != 0 ){
			continue ;
		}
		if( target->kind != MGS00_PLAYER_TARGET_KIND ) continue ;
		distance = COL_ClosestPointOnShape( target,
			&player->character.worldMatrix.row[ 3 ],
			0, &point, &direction ) ;
		if( distance >= MGS00_PLAYER_TARGET_NEAR ) continue ;
		if( direction.vx != 0.0F || direction.vz != 0.0F ){
			direction.vy = 0.0F ;
			lengthSquared = direction.vx * direction.vx +
				direction.vy * direction.vy +
				direction.vz * direction.vz ;
			if( lengthSquared > MGS00_PLAYER_FX_EPSILON_SQ ){
				inverse = 1.0F / MGS00_MathSqrtf( lengthSquared ) ;
				direction.vx *= inverse ;
				direction.vy *= inverse ;
				direction.vz *= inverse ;
				direction.vw *= inverse ;
			}
		}
		if( MGS00_PlayerFxDot( &direction,
		    &player->character.worldMatrix.row[ 2 ] ) < -1.0F ){
			continue ;
		}
		line[ 0 ] = player->character.worldMatrix.row[ 3 ] ;
		line[ 1 ] = point ;
		MGS00_PlayerFxSubtract( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
		if( COL_LineCheck( line, NULL, 0 ) != 0 ) return 1 ;
	}

	if( player->chainAttached != 0 ){
		target = player->targetCollision ;
		distance = COL_ClosestPointOnShape( target,
			&player->character.worldMatrix.row[ 3 ],
			0, &point, &direction ) ;
		if( distance >= MGS00_PLAYER_TARGET_FAR ) return 3 ;
		if( distance >= MGS00_PLAYER_TARGET_NEAR ) return 2 ;
		line[ 0 ] = player->character.worldMatrix.row[ 3 ] ;
		line[ 1 ] = point ;
		MGS00_PlayerFxSubtract( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
		if( COL_LineCheck( line, NULL, 0 ) == 0 ){
			result = COL_ReleaseHitSource( target ) != NULL ;
		}
	}
	return result ;
}

void MGS00_PlayerBaseActionEnter(
	MGS00_CHARACTER *character )
{
	MGS00_PLAYER *player ;

	player = ( MGS00_PLAYER * )character ;
	player->stateFlags &= ~( u_long )0x4000 ;
	memset( player->control.state, 0, sizeof( player->control.state ) ) ;
}

void MGS00_CharacterBlendMotionInput( MGS00_CHARACTER *character,
	FVECTOR const *direction, FMATRIX const *matrix, float scale,
	float blend )
{
	FMATRIX basis ;
	FVECTOR up, forward, side, rebuiltForward, scaled ;
	float inverse, lengthSquared ;

	if( direction == NULL ){
		memset( &character->targetVelocity, 0,
			sizeof( character->targetVelocity ) ) ;
		return ;
	}

	scaled.vx = direction->vx * scale ;
	scaled.vy = direction->vy * scale ;
	scaled.vz = direction->vz * scale ;
	scaled.vw = 0.0F ;
	if( matrix != NULL ){
		up.vx = 0.0F ;
		up.vy = 1.0F ;
		up.vz = 0.0F ;
		up.vw = 0.0F ;
		forward = matrix->row[ 2 ] ;
		MGS00_PlayerFxCross( &side, &up, &forward ) ;
		MGS00_PlayerFxCross( &rebuiltForward, &side, &up ) ;
		lengthSquared = MGS00_PlayerFxDot( &side, &side ) ;
		if( side.vx == 0.0F && side.vy == 0.0F &&
		    side.vz == 0.0F ){
			basis = *matrix ;
		}else{
			inverse = 1.0F / sqrtf( lengthSquared ) ;
			side.vx *= inverse ;
			side.vy *= inverse ;
			side.vz *= inverse ;
			lengthSquared = MGS00_PlayerFxDot( &rebuiltForward,
				&rebuiltForward ) ;
			inverse = 1.0F / sqrtf( lengthSquared ) ;
			rebuiltForward.vx *= inverse ;
			rebuiltForward.vy *= inverse ;
			rebuiltForward.vz *= inverse ;
			basis.row[ 0 ] = side ;
			basis.row[ 1 ] = up ;
			basis.row[ 2 ] = rebuiltForward ;
			basis.row[ 3 ] =
				matrix->row[ 3 ] ;
		}
		scaled.vx = basis.m[ 0 ][ 0 ] * direction->vx * scale +
			basis.m[ 1 ][ 0 ] * direction->vy * scale +
			basis.m[ 2 ][ 0 ] * direction->vz * scale ;
		scaled.vy = basis.m[ 0 ][ 1 ] * direction->vx * scale +
			basis.m[ 1 ][ 1 ] * direction->vy * scale +
			basis.m[ 2 ][ 1 ] * direction->vz * scale ;
		scaled.vz = basis.m[ 0 ][ 2 ] * direction->vx * scale +
			basis.m[ 1 ][ 2 ] * direction->vy * scale +
			basis.m[ 2 ][ 2 ] * direction->vz * scale ;
		scaled.vw = basis.m[ 0 ][ 3 ] ;
	}

	character->targetVelocity.vx = character->targetVelocity.vx *
		( 1.0F - blend ) + scaled.vx * blend ;
	character->targetVelocity.vy = character->targetVelocity.vy *
		( 1.0F - blend ) + scaled.vy * blend ;
	character->targetVelocity.vz = character->targetVelocity.vz *
		( 1.0F - blend ) + scaled.vz * blend ;
	character->targetVelocity.vw = character->targetVelocity.vw *
		( 1.0F - blend ) + scaled.vw * blend ;
}

void MGS00_PlayerSetMotion( MGS00_PLAYER *player, int motionNo,
	int force, int interpolation, int channel, int startTime,
	u_long mask )
{
	int modelAction, modelInterpolation ;

	MGS00_CharacterConfigureMotion( &player->character, motionNo, force,
		interpolation, channel, startTime, ( int )mask ) ;
	modelAction = motionNo - 346 ;
	modelInterpolation = interpolation ;
	if( channel == 0 ){
		if( ( u_int )modelAction < 19U ){
			modelInterpolation = 1 ;
		}else{
			modelAction = 6 ;
		}
		MGS00_PlayerModelSetAction( &player->modelSet, modelAction,
			force, modelInterpolation, startTime ) ;
	}
}

void MGS00_PlayerSetMotionSpeed( MGS00_PLAYER *player,
	float speed )
{
	if( player->character.motion != NULL ){
		MGS00_MotionSetSpeed( speed, player->character.motion ) ;
	}
	MGS00_MotionSetSpeed( speed, player->modelSet.motion ) ;
}

void MGS00_PlayerCompleteMotionChannels(
	MGS00_PLAYER *player )
{
	if( player->character.motion != NULL ){
		player->character.motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
	}
	player->modelSet.motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
}

void MGS00_PlayerResetMotionTransition(
	MGS00_PLAYER *player )
{
	MGS00_MOTION *motion ;

	motion = player->character.motion ;
	if( motion != NULL ){
		motion->channels[ 0 ].flags &= ~MGS00_MOTION_CHANNEL_HELD ;
		player->character.motionTransitionTime = 0 ;
		player->character.flags &= ~MGS00_CHAR_MOTION_TRANSITION ;
	}
	motion = player->modelSet.motion ;
	motion->channels[ 0 ].flags &= ~MGS00_MOTION_CHANNEL_HELD ;
	player->modelSet.fadeTime = 0 ;
	player->modelSet.flags &= ~0x00400000U ;
}

static int motion_crossed_time( MGS00_MOTION *motion,
	float time )
{
	MGS00_MOTION_CHANNEL *channel ;

	if( motion == NULL ) return 1 ;
	channel = motion->channels ;
	return time <= channel->playTime &&
		channel->playTime < time + channel->playTick ;
}

void MGS00_PlayerGroundMoveAct( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_MOTION *motion ;
	FVECTOR direction, side ;
	float dot, inputScale, lengthSquared, motionSpeed ;
	int action, startTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	action = 0 ;
	startTime = 0 ;
	if( character->actionTime == 0 ){
		character->orientDirection.vx = 0.0F ;
		character->orientDirection.vy = 0.0F ;
		character->orientDirection.vz = 0.0F ;
		character->orientDirection.vw = 1.0F ;
		if( character->flags & MGS00_CHAR_FIRST_FRAME ){
			character->actionState.phases[ 0 ] =
				MGS00_PLAYER_IDLE_COUNTER_START ;
			character->actionState.phases[ 1 ] = 0 ;
			character->actionState.phases[ 2 ] = 0 ;
			character->actionState.phases[ 3 ] = 0 ;
			character->actionState.timers[ 0 ] = 0 ;
			character->actionState.timers[ 1 ] = 0 ;
			character->actionState.timers[ 2 ] = 0 ;
			character->actionState.timers[ 3 ] = 0 ;
		}
	}

	if( fabsf( character->moveDirection.vx ) >= 1.0e-6F ||
	    fabsf( character->moveDirection.vy ) >= 1.0e-6F ||
	    fabsf( character->moveDirection.vz ) >= 1.0e-6F ){
		character->orientDirection.vx = character->moveDirection.vx ;
		character->orientDirection.vy = character->moveDirection.vy ;
		character->orientDirection.vz = character->moveDirection.vz ;
	}

	if( character->moveInputNeutral == 0 ){
		character->actionState.phases[ 0 ] = 0 ;
	}else{
		motion = character->motion ;
		if( motion == NULL || ( motion->channels->flags & MGS00_MOTION_CHANNEL_ENDING ) != 0 ){
			character->actionState.phases[ 0 ] = 0 ;
		}else if( ( int )character->actionState.timers[ 0 ] >
			MGS00_PLAYER_IDLE_COUNTER_LIMIT ){
			character->actionState.phases[ 0 ] = 0 ;
		}
	}
	character->actionState.timers[ 0 ] += 5 ;

	if( player->stateFlags & 0x20000000UL ){
		MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
			NULL, 0.0F, 1.0F ) ;
		MGS00_PlayerSetMotion( player, MGS00_PLAYER_BASE_ACTION_OVERRIDE,
			0, MGS00_PLAYER_BASE_ACTION_BLEND, 0, 0,
			( u_long )-1 ) ;
		character->applyMotionRoot = 1 ;
		return ;
	}

	if( character->moveInputNeutral != 0 ){
		if( character->actionState.phases[ 0 ] !=
		    MGS00_PLAYER_IDLE_COUNTER_START ){
			action = player->chainAttached != 0 ? 2 : 0 ;
			MGS00_CharacterBlendMotionInput( character,
				&character->moveDirection, NULL, 0.0F, 1.0F ) ;
			MGS00_PlayerSetMotion( player, action, 0,
				MGS00_PLAYER_BASE_ACTION_BLEND, 0, 0,
				( u_long )-1 ) ;
			character->applyMotionRoot = 1 ;
		}
	}else{
		motion = character->motion ;
		motionSpeed = -1.0F ;
		if( player->chainAttached == 0 ){
			action = 32 ;
			if( character->moveInputLevel > 0.7F &&
			    ( character->flags & MGS00_CHAR_WALL_BLOCKED ) == 0 ){
				action = 34 ;
			}
			if( character->motionNo[ 0 ] == 32 ||
			    character->motionNo[ 0 ] == 34 ){
				startTime = motion == NULL ? 9999999 :
					( int )motion->channels->playTime ;
			}
			if( character->moveInputLevel <= 0.7F ){
				motionSpeed = ( character->moveInputLevel - 0.5F ) *
					4.0F + 5.0F ;
			}
		}else{
			direction.vx = player->chainTargetMatrix.m[ 3 ][ 0 ] -
				character->worldMatrix.m[ 3 ][ 0 ] ;
			direction.vy = 0.0F ;
			direction.vz = player->chainTargetMatrix.m[ 3 ][ 2 ] -
				character->worldMatrix.m[ 3 ][ 2 ] ;
			direction.vw = player->chainTargetMatrix.m[ 3 ][ 3 ] -
				character->worldMatrix.m[ 3 ][ 3 ] ;
			if( fabsf( direction.vx ) >= 1.0e-6F ||
			    fabsf( direction.vy ) >= 1.0e-6F ||
			    fabsf( direction.vz ) >= 1.0e-6F ){
				lengthSquared = MGS00_PlayerFxDot( &direction, &direction ) ;
				if( lengthSquared > 1.0e-12F ){
					MGS00_PlayerFxNormalize( &direction ) ;
				}
				side.vx = direction.vz ;
				side.vy = 0.0F ;
				side.vz = -direction.vx ;
				side.vw = 1.0F ;
				dot = MGS00_PlayerFxDot( &character->moveDirection,
					&direction ) ;
				if( fabsf( dot ) >= 0.707F ){
					action = dot >= 0.0F ? 6 : 7 ;
				}else{
					dot = MGS00_PlayerFxDot( &character->moveDirection,
						&side ) ;
					action = dot >= 0.0F ? 4 : 5 ;
				}
				if( ( character->motionNo[ 0 ] == 20 ||
				      character->motionNo[ 0 ] == 21 ||
				      character->motionNo[ 0 ] == 18 ||
				      character->motionNo[ 0 ] == 19 ) &&
				    ( action == 20 || action == 21 ||
				      action == 18 || action == 19 ) ){
					startTime = motion == NULL ? 9999999 :
						( int )motion->channels->playTime ;
				}
			}
		}

		inputScale = sqrtf( MGS00_PlayerFxDot( &motion->step, &motion->step ) ) ;
		MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
			NULL, inputScale, 1.0F ) ;
		MGS00_PlayerSetMotion( player, action, 0,
			MGS00_PLAYER_BASE_ACTION_BLEND, 0, startTime,
			( u_long )-1 ) ;
		MGS00_PlayerSetMotionSpeed( player, motionSpeed ) ;
	}

	motion = character->motion ;
	if( character->motionNo[ 0 ] == 32 ){
		if( motion_crossed_time( motion, 25.0F ) ||
		    motion_crossed_time( motion, 180.0F ) ){
			SD_Play3DObject( MGS00_PLAYER_BASE_SOUND_LEFT,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->worldMatrix.row[ 3 ], NULL ) ;
		}
	}else if( character->motionNo[ 0 ] == 34 ){
		if( motion_crossed_time( motion, 10.0F ) ||
		    motion_crossed_time( motion, 110.0F ) ){
			SD_Play3DObject( MGS00_PLAYER_BASE_SOUND_RIGHT,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->worldMatrix.row[ 3 ], NULL ) ;
		}
	}else if( character->motionNo[ 0 ] >= 4 &&
		  character->motionNo[ 0 ] < 8 ){
		if( motion_crossed_time( motion, 165.0F ) ||
		    motion_crossed_time( motion, 315.0F ) ){
			SD_Play3DObject( MGS00_PLAYER_BASE_SOUND_LEFT,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->worldMatrix.row[ 3 ], NULL ) ;
		}
	}
}

void MGS00_DamageObjectConstruct( MGS00_DAMAGE_OBJECT *damage )
{
	damage->vtable = &MGS00_DamageObjectMethodTable ;
	damage->collision = NULL ;
	damage->state.maximum = 0 ;
	damage->state.current = 0 ;
	damage->state.id = 0 ;
	damage->state.classId = 0 ;
	damage->state.category = 0 ;
	damage->state.variant = 0 ;
	damage->state.attackDamage = 0.0F ;
	damage->state.defense = 0.0F ;
	damage->state.flags = 0 ;
	damage->state.newlySetFlags = 0 ;
	damage->state.previousFlags = 0 ;
	damage->state.eventFlags = 0 ;
	damage->state.hitSuppressionTime = 0 ;
}

void MGS00_DamageObjectDestruct( MGS00_DAMAGE_OBJECT *damage,
	u_long flags )
{
	damage->vtable = &MGS00_DamageObjectMethodTable ;
	if( flags & ACT_RELEASE_FREEMEM ){
		MEM_Free( damage ) ;
	}
}

void MGS00_PlayerDamageConstruct( MGS00_PLAYER_DAMAGE *damage )
{
	MGS00_DamageObjectConstruct( &damage->base ) ;
	damage->levels = NULL ;
	damage->level = 0 ;
	damage->base.vtable = &MGS00_PlayerDamageMethodTable ;
	damage->levelValue = 0 ;
	damage->threshold = 0 ;
	damage->pending = 0 ;
	damage->modeTable = NULL ;
	damage->extra = 0 ;
}

void MGS00_PlayerDamageDestruct( MGS00_PLAYER_DAMAGE *damage,
	u_long flags )
{
	damage->base.vtable = &MGS00_PlayerDamageMethodTable ;
	MGS00_DamageObjectDestruct( &damage->base, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		MEM_Free( damage ) ;
	}
}

void MGS00_PlayerDamageInit( float attackDamage, float defense,
	MGS00_PLAYER_DAMAGE *damage, u_int id, signed char classId,
	signed char category, int level, int current, int maximum,
	MGS00_PLAYER_DAMAGE_MODE const *modeTable, u_int extra, u_int flags,
	MGS00_PLAYER_DAMAGE_LEVEL const *levels, int threshold )
{
	MGS00_DamageStateInit( attackDamage, defense, &damage->base.state, id,
		classId, category, 0, current, maximum, flags ) ;

	if( level <= 0 ){
		damage->level = 1 ;
	}else if( level <= MGS00_PLAYER_DAMAGE_LEVEL_COUNT ){
		damage->level = level ;
	}else{
		damage->level = MGS00_PLAYER_DAMAGE_LEVEL_COUNT ;
	}
	damage->modeTable = modeTable ;
	damage->extra = extra ;
	if( levels != NULL ){
		damage->levels = levels ;
		if( level >= 0 && level < MGS00_PLAYER_DAMAGE_LEVEL_COUNT ){
			damage->levelValue = levels[ level ].value ;
		}
	}
	if( threshold >= 0 ){
		damage->threshold = threshold ;
	}
	damage->pending = 0 ;
}

static int player_damage_advance_level(
	MGS00_PLAYER_DAMAGE *damage )
{
	MGS00_PLAYER_DAMAGE_LEVEL const *entry ;
	int level, nextLevel ;

	damage->base.state.flags &= ~2U ;
	level = damage->level ;
	if( level >= MGS00_PLAYER_DAMAGE_LEVEL_COUNT ){
		DBG_Printf( "Ah, can't level up any further, boss\n" ) ;
		return -1 ;
	}

	entry = &damage->levels[ level ] ;
	damage->base.state.current += entry->currentAdd ;
	damage->base.state.maximum += entry->currentAdd ;
	damage->base.state.attackDamage += ( float )entry->attackDamageAdd ;
	if( damage->base.state.attackDamage > 1000.0F ){
		damage->base.state.attackDamage = 1000.0F ;
	}
	damage->base.state.defense += ( float )entry->defenseAdd ;
	if( damage->base.state.defense > 1000.0F ){
		damage->base.state.defense = 1000.0F ;
	}

	nextLevel = level + 1 ;
	damage->level = nextLevel ;
	if( nextLevel >= MGS00_PLAYER_DAMAGE_LEVEL_COUNT ) return 0 ;
	damage->levelValue = damage->levels[ nextLevel ].value ;
	if( damage->threshold < damage->levelValue ){
		DBG_Printf( "Level up! You've really grown\n" ) ;
		return 0 ;
	}
	DBG_Printf( "Ah, it still goes up, boss\n" ) ;
	return 1 ;
}

void MGS00_PlayerModelSetConstruct( MGS00_PLAYER_MODEL_SET *modelSet )
{
	modelSet->fadeTime = 0 ;
	modelSet->flags = 0 ;
	modelSet->owner = NULL ;
	modelSet->model = NULL ;
	modelSet->motion = NULL ;
	modelSet->action = 0 ;
}

void MGS00_PlayerModelSetDestruct( MGS00_PLAYER_MODEL_SET *modelSet,
	u_long flags )
{
	if( modelSet->model != NULL ){
		AN_RefreshFrame( modelSet->model ) ;
		AN_DestroyModel( modelSet->model ) ;
	}
	if( modelSet->motion != NULL ){
		MGS00_MotionDestroy( modelSet->motion ) ;
	}
	if( flags & ACT_RELEASE_FREEMEM ){
		MEM_Free( modelSet ) ;
	}
}

void MGS00_PlayerModelSetAction( MGS00_PLAYER_MODEL_SET *modelSet,
	int action, int force, int interpolation,
	int time )
{
	if( force == 0 && action == modelSet->action ) return ;

	modelSet->action = action ;
	MGS00_MotionSetSpeed( MGS00_PLAYER_MOTION_DEFAULT_SPEED,
		modelSet->motion ) ;
	MGS00_MotionSetAction( modelSet->motion, 0, action, time,
		MGS00_PLAYER_MOTION_MASK_ALL ) ;
	if( interpolation != 0 ){
		MGS00_MotionSetInterpolation( modelSet->motion, interpolation,
			MGS00_PLAYER_MOTION_MASK_ALL, 0 ) ;
		MGS00_MotionAdvance( modelSet->motion, modelSet->model ) ;
	}
	modelSet->fadeTime = 0 ;
	modelSet->flags &= ~MGS00_PLAYER_MODEL_SET_FADE ;
}

void MGS00_PlayerModelSetInit( MGS00_PLAYER_MODEL_SET *modelSet,
	MGS00_PLAYER *player, u_int modelId,
	u_int motionId )
{
	u_int	key ;

	modelSet->flags = 0 ;
	modelSet->owner = player ;
	key = FS_RESID_KEY( FS_RESID_MODEL_A, modelId ) ;
	modelSet->model = AN_CreateModel(
		AN_GetModelResource( key ), 0 ) ;
	AN_SetFrame( modelSet->model, 0 ) ;
	modelSet->model->local.m[ 3 ][ 0 ] = 0.0F ;
	modelSet->model->local.m[ 3 ][ 1 ] = 0.0F ;
	modelSet->model->local.m[ 3 ][ 2 ] = 0.0F ;
	modelSet->model->local.m[ 3 ][ 3 ] = 1.0F ;
	AN_UpdateJointMatrices( modelSet->model ) ;
	DG_SetLightMatrix( modelSet->model,
		&player->character.lightMatrices[ 0 ] ) ;
	modelSet->motion = MGS00_MotionCreate( modelSet->model, 1,
		motionId, 0 ) ;
	MGS00_PlayerModelSetAction( modelSet, 0, 1, 1, 0 ) ;
}

static void player_model_set_copy_matrix(
	MGS00_PLAYER_MODEL_SET *modelSet )
{
	modelSet->model->local = modelSet->owner->character.modelMatrix ;
}

static void player_model_set_update(
	MGS00_PLAYER_MODEL_SET *modelSet )
{
	MGS00_MOTION_CHANNEL *state ;
	int fade ;

	player_model_set_copy_matrix( modelSet ) ;
	modelSet->model->fade = modelSet->owner->bodyModel->fade ;
	MGS00_MotionApply( modelSet->motion, modelSet->model ) ;
	MGS00_MotionAdvance( modelSet->motion, modelSet->model ) ;
	MGS00_MotionSync( modelSet->motion, modelSet->model ) ;
	if( ( modelSet->flags & MGS00_PLAYER_MODEL_SET_FADE ) == 0 ){
		modelSet->fadeTime = 0 ;
		return ;
	}
	fade = modelSet->fadeTime - 5 ;
	if( fade < 0 ) fade = 0 ;
	modelSet->fadeTime = fade ;
	if( fade != 0 ) return ;
	state = modelSet->motion->channels ;
	state->flags &= ~2U ;
	modelSet->fadeTime = 0 ;
	modelSet->flags &= ~MGS00_PLAYER_MODEL_SET_FADE ;
}

static void player_model_copy_xyz( float *target, float const *source )
{
	target[ 0 ] = source[ 0 ] ;
	target[ 1 ] = source[ 1 ] ;
	target[ 2 ] = source[ 2 ] ;
}

static void player_model_set_sync_attachments(
	MGS00_PLAYER_MODEL_SET *modelSet )
{
	MGS00_PLAYER *player ;
	AN_MODEL *model, *left, *right, *body ;
	FVECTOR offset, transformed ;
	int row ;

	player_model_set_copy_matrix( modelSet ) ;
	MGS00_MotionSync( modelSet->motion, modelSet->model ) ;
	player = modelSet->owner ;
	model = modelSet->model ;
	left = player->bladeModel[ 0 ] ;
	right = player->bladeModel[ 1 ] ;
	body = player->character.model ;

	if( ( player->stateFlags & 1 ) != 0 ||
	    player->combat.form != 0 ){
		left->createFlags |= DG_EVMOBJ_INVISIBLE ;
		right->createFlags |= DG_EVMOBJ_INVISIBLE ;
		model->createFlags |= DG_EVMOBJ_INVISIBLE ;
	}else if( player->character.motionNo[ 0 ] >= 346 &&
	         player->character.motionNo[ 0 ] < 365 ){
		left->createFlags |= DG_EVMOBJ_INVISIBLE ;
		right->createFlags |= DG_EVMOBJ_INVISIBLE ;
		model->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
		for( row = 0 ; row < 3 ; row++ ){
			player_model_copy_xyz( left->local.m[ row ],
				model->worldMats[ 1 ].m[ row ] ) ;
		}
		for( row = 0 ; row < 3 ; row++ ){
			if( row == 0 ){
				right->local.m[ row ][ 0 ] =
					-model->worldMats[ 2 ].m[ row ][ 0 ] ;
				right->local.m[ row ][ 1 ] =
					-model->worldMats[ 2 ].m[ row ][ 1 ] ;
				right->local.m[ row ][ 2 ] =
					-model->worldMats[ 2 ].m[ row ][ 2 ] ;
			}else{
				player_model_copy_xyz( right->local.m[ row ],
					model->worldMats[ 2 ].m[ row ] ) ;
			}
		}
	}else{
		left->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
		right->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
		model->createFlags |= DG_EVMOBJ_INVISIBLE ;
		for( row = 0 ; row < 3 ; row++ ){
			player_model_copy_xyz( model->worldMats[ 1 ].m[ row ],
				left->local.m[ row ] ) ;
			player_model_copy_xyz( model->worldMats[ 2 ].m[ row ],
				right->local.m[ row ] ) ;
		}
	}

	offset.vx = 110.0F ;
	offset.vy = -35.0F ;
	offset.vz = -30.0F ;
	offset.vw = 1.0F ;
	MGS00_ApplyMatrix( &transformed, &body->worldMats[ 9 ], &offset ) ;
	model->worldMats[ 1 ].m[ 3 ][ 0 ] = transformed.vx ;
	model->worldMats[ 1 ].m[ 3 ][ 1 ] = transformed.vy ;
	model->worldMats[ 1 ].m[ 3 ][ 2 ] = transformed.vz ;
	offset.vx = -110.0F ;
	MGS00_ApplyMatrix( &transformed, &body->worldMats[ 14 ], &offset ) ;
	model->worldMats[ 2 ].m[ 3 ][ 0 ] = transformed.vx ;
	model->worldMats[ 2 ].m[ 3 ][ 1 ] = transformed.vy ;
	model->worldMats[ 2 ].m[ 3 ][ 2 ] = transformed.vz ;
}

void MGS00_PlayerCollisionConstruct( MGS00_PLAYER_COLLISION *collision )
{
	COL_ConstructObject( &collision->object ) ;
	collision->flags = 0 ;
}

int MGS00_PlayerCollisionInit( MGS00_PLAYER_COLLISION *collision,
	FMATRIX const *transform, u_long64 targetHandle, u_long64 selfHandle,
	u_int flags, u_char mode, u_char shape, u_char subId,
	u_char variantId, void ( *hitCallback )( COL_OBJ *self, COL_OBJ *other ),
	u_char priority, u_int exclusionId, u_int extraId )
{
	FMATRIX	identity ;
	int	row, column ;

	if( transform == NULL ){
		for( row = 0 ; row < 4 ; row++ ){
			for( column = 0 ; column < 4 ; column++ ){
				identity.m[ row ][ column ] = 0.0F ;
			}
		}
		for( row = 0 ; row < 4 ; row++ ){
			identity.m[ row ][ row ] = 1.0F ;
		}
		transform = &identity ;
	}

	collision->flags = 0 ;
	if( shape == 6 || shape == 1 ){
		COL_CreateObjectA( 0.0F, &collision->object, transform,
			targetHandle, selfHandle, MGS00_PLAYER_COLLISION_KIND,
			mode, shape, MGS00_PLAYER_COLLISION_GROUP, flags,
			subId, variantId, hitCallback, priority, exclusionId,
			MGS00_PLAYER_COLLISION_NO_EXCLUSION_GROUP, extraId ) ;
		collision->flags |= MGS00_PLAYER_COLLISION_ACTIVE ;
		return 1 ;
	}
	return 0 ;
}

void MGS00_PlayerCollisionDestruct( MGS00_PLAYER_COLLISION *collision,
	u_long flags )
{
	COL_DestroyObject( &collision->object, 2 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		MEM_Free( collision ) ;
	}
}

int MGS00_PlayerReadVector( FVECTOR *vector )
{
	IVECTOR	integer ;

	if( GCL_NextStr() == NULL ) return -1 ;

	integer.vw = 0 ;
	GCL_GetNextIV( &integer.vx ) ;
	vector->vx = ( float )integer.vx ;
	vector->vy = ( float )integer.vy ;
	vector->vz = ( float )integer.vz ;
	vector->vw = ( float )integer.vw ;
	return 0 ;
}

int MGS00_PlayerInitMenu( MGS00_PLAYER *player )
{
	MGS00_MENU_RECT_VERTEX	*rect ;
	MGS00_MENU_STRIP_VERTEX	*vertex ;
	int			i ;

	player->menuPrims[ 0 ] = MGS00_MenuPrimCreate(
		MGS00_PLAYER_MENU_RECT, 1, 0 ) ;
	player->menuPrims[ 0 ]->alpha = MGS00_PLAYER_MENU_ALPHA ;
	rect = ( MGS00_MENU_RECT_VERTEX * )player->menuPrims[ 0 ]->vertices ;
	rect->x = 36 ;
	rect->y = 394 ;
	rect->height = 10 ;
	rect->anchor = 0 ;

	player->menuPrims[ 1 ] = MGS00_MenuPrimCreate(
		MGS00_PLAYER_MENU_STRIP, 5, 0 ) ;
	player->menuPrims[ 1 ]->alpha = MGS00_PLAYER_MENU_ALPHA ;
	vertex = ( MGS00_MENU_STRIP_VERTEX * )player->menuPrims[ 1 ]->vertices ;
	for( i = 0 ; i < 5 ; i++ ){
		switch( i ){
		case 0:
		case 4:
			vertex[ i ].x = 35 ;
			vertex[ i ].y = 393 ;
			break ;
		case 1:
			vertex[ i ].y = 393 ;
			break ;
		case 2:
			vertex[ i ].y = 405 ;
			break ;
		case 3:
			vertex[ i ].x = 35 ;
			vertex[ i ].y = 405 ;
			break ;
		}
		vertex[ i ].rgba = MGS00_PLAYER_MENU_RGBA ;
	}

	player->menuPrims[ 2 ] = MGS00_MenuPrimCreate(
		MGS00_PLAYER_MENU_RECT, 1, 0 ) ;
	player->menuPrims[ 2 ]->alpha = MGS00_PLAYER_MENU_ALPHA ;
	rect = ( MGS00_MENU_RECT_VERTEX * )player->menuPrims[ 2 ]->vertices ;
	rect->x = 456 ;
	rect->y = 374 ;
	rect->width = 12 ;
	rect->anchor = 0 ;

	player->menuPrims[ 3 ] = MGS00_MenuPrimCreate(
		MGS00_PLAYER_MENU_STRIP, 5, 0 ) ;
	player->menuPrims[ 3 ]->alpha = MGS00_PLAYER_MENU_ALPHA ;
	vertex = ( MGS00_MENU_STRIP_VERTEX * )player->menuPrims[ 3 ]->vertices ;
	for( i = 0 ; i < 5 ; i++ ){
		switch( i ){
		case 0:
		case 4:
			vertex[ i ].x = 455 ;
			vertex[ i ].y = 74 ;
			break ;
		case 1:
			vertex[ i ].x = 468 ;
			vertex[ i ].y = 74 ;
			break ;
		case 2:
			vertex[ i ].x = 468 ;
			vertex[ i ].y = 375 ;
			break ;
		case 3:
			vertex[ i ].x = 455 ;
			vertex[ i ].y = 375 ;
			break ;
		}
		vertex[ i ].rgba = MGS00_PLAYER_MENU_RGBA ;
	}

	player->menuPrims[ 4 ] = MGS00_MenuPrimCreate(
		MGS00_PLAYER_MENU_STRIP, 4, 0 ) ;
	player->menuPrims[ 4 ]->alpha = MGS00_PLAYER_MENU_ALPHA ;
	vertex = ( MGS00_MENU_STRIP_VERTEX * )player->menuPrims[ 4 ]->vertices ;
	for( i = 0 ; i < 4 ; i++ ){
		vertex[ i ].rgba = MGS00_PLAYER_MENU_RGBA ;
	}

	player->menuPrims[ 0 ]->flags |= MGS00_PLAYER_MENU_DISABLED ;
	player->menuPrims[ 1 ]->flags |= MGS00_PLAYER_MENU_DISABLED ;
	player->menuPrims[ 2 ]->flags |= MGS00_PLAYER_MENU_DISABLED ;
	player->menuPrims[ 3 ]->flags |= MGS00_PLAYER_MENU_DISABLED ;
	return 1 ;
}

static void player_build_action_table( MGS00_ACTION_ENTRY *actions,
	MGS00_PLAYER_ACTION_CALLBACKS const *callbacks,
	MGS00_ACTION_DATA const *data, int count )
{
	int i ;

	for( i = 0 ; i < count ; i++ ){
		actions[ i ].act = callbacks[ i ].act ;
		actions[ i ].enter = callbacks[ i ].enter ;
		actions[ i ].exit = callbacks[ i ].exit ;
		actions[ i ].flags = callbacks[ i ].flags ;
		actions[ i ].data = data[ i ] ;
	}
}

static void player_install_action_tables( void )
{
	static int installed ;

	if( installed != 0 ) return ;
	player_build_action_table( MGS00_PlayerBaseActionTable,
		player_base_action_callbacks, player_base_action_data,
		MGS00_PLAYER_BASE_ACTION_COUNT ) ;
	player_build_action_table( MGS00_PlayerAlternateActionTable,
		player_alternate_action_callbacks, player_alternate_action_data,
		MGS00_PLAYER_ALTERNATE_ACTION_COUNT ) ;
	player_build_action_table( MGS00_PlayerInitialActions,
		player_initial_action_callbacks, player_initial_action_data,
		MGS00_PLAYER_INITIAL_ACTION_COUNT ) ;
	player_build_action_table( MGS00_PlayerVariant1000Actions,
		player_variant_1000_callbacks, player_variant_1000_data,
		MGS00_PLAYER_INITIAL_ACTION_COUNT ) ;
	player_build_action_table( MGS00_PlayerVariant4000Actions,
		player_variant_4000_callbacks, player_variant_4000_data,
		MGS00_PLAYER_INITIAL_ACTION_COUNT ) ;
	player_build_action_table( MGS00_PlayerVariant10000Actions,
		player_variant_10000_callbacks, player_variant_special_data,
		MGS00_PLAYER_INITIAL_ACTION_COUNT ) ;
	player_build_action_table( MGS00_PlayerVariant8000Actions,
		player_variant_8000_callbacks, player_variant_special_data,
		MGS00_PLAYER_INITIAL_ACTION_COUNT ) ;
	player_build_action_table( MGS00_PlayerBladeActionSet,
		player_blade_action_callbacks, player_blade_action_data,
		MGS00_PLAYER_ACTION_SET_COUNT ) ;
	player_build_action_table( MGS00_PlayerBladeAuxActions,
		player_blade_aux_action_callbacks,
		player_blade_aux_action_data, MGS00_PLAYER_AUX_ACTION_COUNT ) ;
	installed = 1 ;
}

void MGS00_PlayerCopyActions( MGS00_PLAYER *player,
	MGS00_ACTION_ENTRY const *actions )
{
	( void )player ;
	memcpy( &MGS00_PlayerBaseActionTable[ 18 ], actions,
		sizeof( MGS00_ACTION_ENTRY ) * MGS00_PLAYER_INITIAL_ACTION_COUNT ) ;
}

void MGS00_PlayerAccumulateBladeEffect( MGS00_PLAYER *player,
	float amount, int side )
{
	if( side == 0 || side == 2 ){
		player->bladeEffectSource[ 0 ] += amount ;
		if( player->bladeEffectSource[ 0 ] > 255.0F ){
			player->bladeEffectSource[ 0 ] = 255.0F ;
		}
	}
	if( side == 1 || side == 2 ){
		player->bladeEffectSource[ 1 ] += amount ;
		if( player->bladeEffectSource[ 1 ] > 255.0F ){
			player->bladeEffectSource[ 1 ] = 255.0F ;
		}
	}
	if( side == 0 ) player->stateFlags |= 0x00100000ULL ;
	else if( side == 1 ) player->stateFlags |= 0x00200000ULL ;
	else if( side == 2 ) player->stateFlags |= 0x00300000ULL ;
}

static void player_update_direction_flags(
	MGS00_PLAYER *player )
{
	u_int previous, current ;
	u_short mapped ;

	previous = player->inputState.held ;
	player->inputState.previous = previous ;
	mapped = player->character.inputMap->digitalStatusAlt ;
	current = mapped & 0xff06U ;
	if( player->character.moveInput.vx > 0.0F ) current |= 0x80 ;
	else if( player->character.moveInput.vx < 0.0F ) current |= 0x20 ;
	if( player->character.moveInput.vz > 0.0F ) current |= 0x10 ;
	else if( player->character.moveInput.vz < 0.0F ) current |= 0x40 ;
	player->inputState.held = current ;
	player->inputState.pressed = ~previous & current ;
	player->inputState.released = previous & ~current ;
}

static void player_apply_ground_correction(
	MGS00_PLAYER *player )
{
	MGS00_CHARACTER *character ;
	MGS00_COLLISION_QUERY query ;
	FVECTOR push ;
	AN_MODEL *model ;
	float lengthSquared, inverse ;
	u_int mask ;
	int joint ;

	character = &player->character ;
	if( character->groundLockA == 0 &&
	    character->groundLockB == 0 ) return ;

	model = character->model ;
	if( character->rigJoints == NULL || model == NULL ||
		model->worldMats == NULL ) return ;
	joint = character->rigJoints[ 0 ] ;
	if( joint >= model->matrixCount ) return ;
	query.position = model->worldMats[ joint ].row[ 3 ] ;
	query.radius = 200.0F ;
	mask = character->collisionExtent | 0x00080c00U ;
	if( character->groundEnabled == 0 ||
	    !MGS00_CollisionTestOffset( &query, mask ) ) return ;

	MGS00_CollisionGetAuxPush( &push ) ;
	lengthSquared = push.vx * push.vx + push.vy * push.vy +
		push.vz * push.vz ;
	if( lengthSquared > 4000000.0F ){
		inverse = 2000.0F / sqrtf( lengthSquared ) ;
		push.vx *= inverse ;
		push.vy *= inverse ;
		push.vz *= inverse ;
		push.vw *= inverse ;
	}
	push.vy = 0.0F ;
	character->worldMatrix.m[ 3 ][ 0 ] += push.vx ;
	character->worldMatrix.m[ 3 ][ 1 ] += push.vy ;
	character->worldMatrix.m[ 3 ][ 2 ] += push.vz ;

	if( model != NULL ){
		character->modelMatrix.row[ 3 ] =
			character->worldMatrix.row[ 3 ] ;
		model->local = character->modelMatrix ;
		MGS00_MotionSync( character->motion, model ) ;
	}
	character->position.vx = character->worldMatrix.m[ 3 ][ 0 ] ;
	character->position.vy = character->worldMatrix.m[ 3 ][ 1 ] ;
	character->position.vz = character->worldMatrix.m[ 3 ][ 2 ] ;
	character->flags |= MGS00_CHAR_COLLISION_ADJUSTED ;
}

void MGS00_PlayerUpdateMotionState(
	MGS00_PLAYER *player )
{
	MGS00_CHARACTER *character ;
	MGS00_COLLISION_QUERY query ;
	FVECTOR hit, direction, normal ;
	FVECTOR line[ 3 ] ;
	float lengthSquared, inverse, dot ;

	character = &player->character ;
	if( fabsf( character->moveDirection.vx ) < 1.0e-6F &&
	    fabsf( character->moveDirection.vy ) < 1.0e-6F &&
	    fabsf( character->moveDirection.vz ) < 1.0e-6F ) return ;

	query.radius = character->wallRadius + 300.0F ;
	query.position = character->worldMatrix.row[ 3 ] ;
	if( character->groundEnabled == 0 ||
	    MGS00_CollisionTestRadius( &query,
		character->collisionExtent ) == 0 ) return ;

	hit.vx = character->worldMatrix.m[ 3 ][ 0 ] ;
	hit.vy = character->worldMatrix.m[ 3 ][ 1 ] - 50.0F ;
	hit.vz = character->worldMatrix.m[ 3 ][ 2 ] ;
	direction.vx = character->moveDirection.vx *
		( character->wallRadius + 500.0F ) ;
	direction.vy = character->moveDirection.vy *
		( character->wallRadius + 500.0F ) ;
	direction.vz = character->moveDirection.vz *
		( character->wallRadius + 500.0F ) ;
	line[ 0 ].vx = hit.vx ;
	line[ 0 ].vy = hit.vy ;
	line[ 0 ].vz = hit.vz ;
	line[ 1 ].vx = hit.vx + direction.vx ;
	line[ 1 ].vy = hit.vy + direction.vy ;
	line[ 1 ].vz = hit.vz + direction.vz ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	if( COL_LineCheck( line, NULL,
		character->collisionExtent ) == 0 ) return ;
	if( COL_HitPlaneVec.vx == 0.0F &&
	    COL_HitPlaneVec.vz == 0.0F ) return ;

	normal.vx = COL_HitPlaneVec.vx ;
	normal.vy = 0.0F ;
	normal.vz = COL_HitPlaneVec.vz ;
	normal.vw = 1.0F ;
	lengthSquared = normal.vx * normal.vx +
		normal.vy * normal.vy + normal.vz * normal.vz ;
	if( lengthSquared > 1.0e-12F ){
		inverse = 1.0F / sqrtf( lengthSquared ) ;
		normal.vx *= inverse ;
		normal.vy *= inverse ;
		normal.vz *= inverse ;
		normal.vw *= inverse ;
	}
	dot = character->moveDirection.vx * normal.vx +
		character->moveDirection.vz * normal.vz ;
	if( dot <= 0.0F ) character->flags |= MGS00_CHAR_WALL_BLOCKED ;
}

static void player_transform_attachment_position( FMATRIX *matrix,
	FVECTOR const *offset )
{
	matrix->m[ 3 ][ 0 ] = matrix->m[ 0 ][ 0 ] * offset->vx +
		matrix->m[ 1 ][ 0 ] * offset->vy +
		matrix->m[ 2 ][ 0 ] * offset->vz +
		matrix->m[ 3 ][ 0 ] * offset->vw ;
	matrix->m[ 3 ][ 1 ] = matrix->m[ 0 ][ 1 ] * offset->vx +
		matrix->m[ 1 ][ 1 ] * offset->vy +
		matrix->m[ 2 ][ 1 ] * offset->vz +
		matrix->m[ 3 ][ 1 ] * offset->vw ;
	matrix->m[ 3 ][ 2 ] = matrix->m[ 0 ][ 2 ] * offset->vx +
		matrix->m[ 1 ][ 2 ] * offset->vy +
		matrix->m[ 2 ][ 2 ] * offset->vz +
		matrix->m[ 3 ][ 2 ] * offset->vw ;
}

static void player_multiply_attachment_matrix( FMATRIX *matrix,
	FMATRIX const *right )
{
	FMATRIX result ;
	int row, lane ;

	for( row = 0 ; row < 4 ; row++ ){
		for( lane = 0 ; lane < 4 ; lane++ ){
			result.m[ row ][ lane ] =
				matrix->m[ 0 ][ lane ] * right->m[ row ][ 0 ] +
				matrix->m[ 1 ][ lane ] * right->m[ row ][ 1 ] +
				matrix->m[ 2 ][ lane ] * right->m[ row ][ 2 ] +
				matrix->m[ 3 ][ lane ] * right->m[ row ][ 3 ] ;
		}
	}
	*matrix = result ;
}

static void player_rotate_attachment( FMATRIX *matrix )
{
	FMATRIX rotation ;

	memset( &rotation, 0, sizeof( rotation ) ) ;
	rotation.m[ 0 ][ 0 ] = 1.0F ;
	rotation.m[ 1 ][ 1 ] = 1.0F ;
	rotation.m[ 2 ][ 2 ] = 1.0F ;
	rotation.m[ 3 ][ 3 ] = 1.0F ;
	MT_RotMatrixZ( &rotation, &rotation, 3.1415927F ) ;
	player_multiply_attachment_matrix( matrix, &rotation ) ;
}

void MGS00_PlayerUpdateEffectState(
	MGS00_PLAYER *player )
{
	MGS00_CHARACTER *character ;
	AN_MODEL *model, *body ;
	FMATRIX *source ;
	FVECTOR offset ;

	character = &player->character ;
	model = player->bladeModel[ 0 ] ;
	if( model != NULL ){
		body = character->model ;
		source = NULL ;
		if( body != NULL ) source = body->worldMats + 9 ;
		model->local = *source ;
		offset.vx = 110.0F ;
		offset.vy = -35.0F ;
		offset.vz = -30.0F ;
		offset.vw = 1.0F ;
		player_transform_attachment_position( &model->local, &offset ) ;
		if( ( player->stateFlags & 0x10010000ULL ) == 0 ){
			player_rotate_attachment( &model->local ) ;
		}
		model->fade = player->bodyModel->fade ;
		AN_UpdateJointMatrices( model ) ;
	}

	model = player->bladeModel[ 1 ] ;
	if( model != NULL ){
		body = character->model ;
		source = NULL ;
		if( body != NULL ) source = body->worldMats + 14 ;
		model->local = *source ;
		offset.vx = -110.0F ;
		offset.vy = -35.0F ;
		offset.vz = -30.0F ;
		offset.vw = 1.0F ;
		player_transform_attachment_position( &model->local, &offset ) ;
		model->local.m[ 0 ][ 0 ] *= -1.0F ;
		model->local.m[ 0 ][ 1 ] *= -1.0F ;
		model->local.m[ 0 ][ 2 ] *= -1.0F ;
		if( ( player->stateFlags & 0x00020000ULL ) == 0 ){
			player_rotate_attachment( &model->local ) ;
		}
		model->fade = player->bodyModel->fade ;
		AN_UpdateJointMatrices( model ) ;
	}
}

static int player_trace_value_is_finite( FVECTOR const *value )
{
	return isfinite( value->vx ) && isfinite( value->vy ) &&
		isfinite( value->vz ) && isfinite( value->vw ) ;
}

static FILE *player_trace_target_stream( void )
{
	static FILE *stream = NULL ;
	static int initialized = 0 ;
	char const *path ;

	if( initialized ) return stream ;
	initialized = 1 ;
	path = GS_Environment( "GS_TRACE_TARGET_LOG" ) ;
	if( path != NULL && path[ 0 ] != '\0' ) stream = fopen( path, "wb" ) ;
	if( stream == NULL ) stream = stderr ;
	return stream ;
}

static void player_trace_invalid_target( MGS00_PLAYER const *player,
	COL_OBJ const *object )
{
	FILE *stream ;
	FVECTOR const *position ;

	if( GS_Environment( "GS_TRACE_FALL" ) == NULL ) return ;
	position = &object->xform.row[ 3 ] ;
	stream = player_trace_target_stream() ;
	fprintf( stream,
		"[target] frame=%u event=invalid-closest-point action=%d time=%d "
		"handle=%016llx object=%p flags=%08x shape=%u radius=%.9g "
		"query=(%.9g,%.9g,%.9g,%.9g) target=(%.9g,%.9g,%.9g,%.9g) "
		"distance=%.9g point=(%.9g,%.9g,%.9g,%.9g) "
		"direction=(%.9g,%.9g,%.9g,%.9g)\n",
		ACT_FrameCount, player->character.currentAction,
		player->character.actionTime,
		( unsigned long long )player->attackTargetHandle, ( void const * )object,
		object->frame_flags, ( u_int )object->shape, object->radius,
		player->character.position.vx, player->character.position.vy,
		player->character.position.vz, player->character.position.vw,
		position->vx, position->vy, position->vz, position->vw,
		player->attackTargetDistance,
		player->attackTargetPoint.vx, player->attackTargetPoint.vy,
		player->attackTargetPoint.vz, player->attackTargetPoint.vw,
		player->attackTargetDirection.vx, player->attackTargetDirection.vy,
		player->attackTargetDirection.vz, player->attackTargetDirection.vw ) ;
	fflush( stream ) ;
}

static void player_update_shape_distance(
	MGS00_PLAYER *player )
{
	COL_OBJ *object ;
	float lengthSquared, inverse ;

	if( !COL_IsHandleValid( player->attackTargetHandle ) ||
	    ( object = COL_ResolveHandle(
		player->attackTargetHandle ) ) == NULL ||
	    ( object->frame_flags & MGS00_COL_FRAME_TARGET_REJECT ) != 0 ){
		player->attackTargetDistance = -1.0F ;
		return ;
	}

	object = COL_ResolveHandle( player->attackTargetHandle ) ;
	player->attackTargetDistance = COL_ClosestPointOnShape( object,
		&player->character.position, 0, &player->attackTargetPoint,
		&player->attackTargetDirection ) ;
	player->attackTargetMatrix = object->xform ;
	if( !isfinite( player->attackTargetDistance ) ||
		!player_trace_value_is_finite( &player->attackTargetPoint ) ||
		!player_trace_value_is_finite( &player->attackTargetDirection ) ){
		player_trace_invalid_target( player, object ) ;
	}

	if( player->attackTargetDirection.vx == 0.0F &&
	    player->attackTargetDirection.vz == 0.0F ) return ;
	player->attackTargetDirection.vy = 0.0F ;
	lengthSquared = player->attackTargetDirection.vx * player->attackTargetDirection.vx +
		player->attackTargetDirection.vy * player->attackTargetDirection.vy +
		player->attackTargetDirection.vz * player->attackTargetDirection.vz ;
	if( lengthSquared > MGS00_PLAYER_FX_EPSILON_SQ ){
		inverse = 1.0F / sqrtf( lengthSquared ) ;
		player->attackTargetDirection.vx *= inverse ;
		player->attackTargetDirection.vy *= inverse ;
		player->attackTargetDirection.vz *= inverse ;
		player->attackTargetDirection.vw *= inverse ;
	}
}

static void player_commit_normalize_direction( FVECTOR *direction )
{
	float lengthSquared, inverse ;

	if( direction->vx == 0.0F && direction->vz == 0.0F ) return ;
	direction->vy = 0.0F ;
	lengthSquared = direction->vx * direction->vx +
		direction->vy * direction->vy + direction->vz * direction->vz ;
	if( lengthSquared > 1.0e-12F ){
		inverse = 1.0F / sqrtf( lengthSquared ) ;
		direction->vx *= inverse ;
		direction->vy *= inverse ;
		direction->vz *= inverse ;
		direction->vw *= inverse ;
	}
}

static int player_commit_line_clear( FVECTOR const *origin,
	FVECTOR const *target )
{
	FVECTOR line[ 3 ] ;

	line[ 0 ] = *origin ;
	line[ 1 ] = *target ;
	MGS00_PlayerFxSubtract( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
	return COL_LineCheck( line, NULL, 0 ) == 0 ;
}

static u_long player_commit_find_primary_target(
	MGS00_PLAYER *player )
{
	MGS00_CHARACTER *character ;
	MGS00_DAMAGE_STATE *damage ;
	COL_OBJ *target ;
	FVECTOR point, direction ;
	FVECTOR const *facing ;
	float nearest, distance, threshold ;
	u_long handle ;

	character = &player->character ;
	if( character->moveInputNeutral != 0 ){
		facing = &character->worldMatrix.row[ 2 ] ;
		threshold = 0.0F ;
	}else{
		facing = &character->moveDirection ;
		threshold = 0.707F ;
	}
	handle = 0 ;
	nearest = 2000.0F ;
	ACT_ResetCategory5() ;
	for( target = ACT_DrainCategory5UntilKind3() ;
	     target != NULL ;
	     target = ACT_DrainCategory5UntilKind3() ){
		damage = target->damageState ;
		if( damage == NULL || damage->current <= 0 ) continue ;
		if( ( target->frame_flags & MGS00_COL_FRAME_TARGET_REJECT ) != 0 ) continue ;
		if( ( target->flags & 2U ) == 0 ||
		    ( target->flags & 0x2000U ) != 0 ) continue ;
		if( target->kind != 3 && target->kind != 4 ) continue ;
		distance = COL_ClosestPointOnShape( target,
			&character->worldMatrix.row[ 3 ], 0,
			&point, &direction ) ;
		if( distance >= nearest ) continue ;
		player_commit_normalize_direction( &direction ) ;
		if( MGS00_PlayerFxDot( &direction, facing ) < threshold ) continue ;
		if( !player_commit_line_clear(
			&character->worldMatrix.row[ 3 ],
			&point ) ) continue ;
		handle = target->handle ;
		nearest = distance ;
	}
	return handle ;
}

static u_long player_commit_find_secondary_target(
	MGS00_PLAYER *player )
{
	MGS00_CHARACTER *character ;
	MGS00_DAMAGE_STATE *damage ;
	COL_OBJ *target, *excluded ;
	FVECTOR point, direction ;
	float distance ;

	character = &player->character ;
	excluded = player->targetCollision ;
	ACT_BeginFindKind3A2() ;
	for( target = ACT_FindFirstKind6() ;
	     target != NULL ;
	     target = ACT_FindFirstKind6() ){
		damage = target->damageState ;
		if( damage != NULL && damage->current <= 0 ) continue ;
		if( ( target->frame_flags & MGS00_COL_FRAME_TARGET_REJECT ) != 0 ) continue ;
		if( player->chainAttached != 0 &&
		    target->self_handle == excluded->self_handle ) continue ;
		if( target->kind != 6 ) continue ;
		distance = COL_ClosestPointOnShape( target,
			&character->worldMatrix.row[ 3 ], 0,
			&point, &direction ) ;
		if( distance >= 2000.0F ) continue ;
		player_commit_normalize_direction( &direction ) ;
		if( MGS00_PlayerFxDot( &direction,
			&character->worldMatrix.row[ 2 ] ) < -1.0F ){
			continue ;
		}
		if( player_commit_line_clear(
			&character->worldMatrix.row[ 3 ],
			&point ) ) return target->handle ;
	}
	return 0 ;
}

static u_long player_commit_fallback_target( MGS00_PLAYER *player )
{
	CAM_ATTACH_TARGET *source ;
	COL_OBJ *target ;
	float distance ;

	target = player->targetCollision ;
	distance = COL_ClosestPointOnShape( target,
		&player->character.worldMatrix.row[ 3 ],
		0, NULL, NULL ) ;
	if( distance >= 2000.0F ) return 0 ;
	source = COL_ReleaseHitSource( target ) ;
	if( source == NULL ) return 0 ;
	return source->hitSource.handle ;
}

static MGS00_ACTION_ENTRY *player_commit_select_actions(
	MGS00_PLAYER *player, COL_OBJ *target )
{
	MGS00_ACTION_ENTRY *actions ;
	u_int group ;

	actions = MGS00_PlayerInitialActions ;
	group = target->group_id & MGS00_PLAYER_ATTACH_GROUP_MASK ;
	switch( group ){
	case MGS00_PLAYER_ATTACH_GROUP_1000:
		DBG_Printf( "grab target: pole\n" ) ;
		player->attachGroup = group ;
		actions = MGS00_PlayerVariant1000Actions ;
		break ;
	case MGS00_PLAYER_ATTACH_GROUP_2000:
		DBG_Printf( "grab target: dropped object\n" ) ;
		player->attachGroup = group ;
		break ;
	case MGS00_PLAYER_ATTACH_GROUP_4000:
		DBG_Printf( "grab target: bus\n" ) ;
		player->attachGroup = group ;
		actions = MGS00_PlayerVariant4000Actions ;
		break ;
	case MGS00_PLAYER_ATTACH_GROUP_8000:
		DBG_Printf( "grab target: enemy/human (medium)\n" ) ;
		if( player->character.inputMap->digitalStatusAlt & 0x1000U ){
			actions = MGS00_PlayerVariant8000Actions ;
		}else{
			actions = MGS00_PlayerVariant10000Actions ;
		}
		player->attachGroup = MGS00_PLAYER_ATTACH_GROUP_8000 ;
		break ;
	case MGS00_PLAYER_ATTACH_GROUP_10000:
		DBG_Printf( "grab target: enemy/human (large)\n" ) ;
		player->attachGroup = group ;
		actions = MGS00_PlayerVariant10000Actions ;
		break ;
	case MGS00_PLAYER_ATTACH_GROUP_20000:
		player->attachGroup = group ;
		break ;
	}
	return actions ;
}

void MGS00_PlayerCommitAction( MGS00_PLAYER *player,
	int action )
{
	MGS00_ACTION_ENTRY *actions ;
	COL_OBJ *target ;
	int special ;

	player->attackTargetHandle = 0 ;
	if( action == -1 ) action = player->character.currentAction ;
	if( player->combat.form == 0 ){
		if( action < 18 || action == 20 ) return ;
		special = action == 18 ;
	}else{
		if( action < MGS00_PLAYER_WOLF_ACTION_GRAB_08 || action == MGS00_PLAYER_WOLF_ACTION_THROW_15 ) return ;
		special = action == MGS00_PLAYER_WOLF_ACTION_GRAB_13 ;
	}

	if( special ){
		player->attackTargetHandle = player_commit_find_secondary_target( player ) ;
		if( player->attackTargetHandle == 0 && player->chainAttached != 0 ){
			player->attackTargetHandle = player_commit_fallback_target( player ) ;
		}
	}else if( player->chainAttached != 0 ){
		player->attackTargetHandle = player_commit_fallback_target( player ) ;
	}else{
		player->attackTargetHandle = player_commit_find_primary_target( player ) ;
	}

	target = COL_ResolveHandle( player->attackTargetHandle ) ;
	if( target != NULL ){
		player->attachGroup = 0 ;
		actions = player_commit_select_actions( player, target ) ;
		MGS00_PlayerCopyActions( player, actions ) ;
	}
	player_update_shape_distance( player ) ;
}

void MGS00_PlayerUpdateFrameEffects(
	MGS00_PLAYER *player )
{
	MGS00_CHARACTER		*character ;
	CAM_ATTACH_CLIENT	*attach ;
	CAM_ATTACH_CLIENT	*client ;
	CAM_ATTACH_TARGET	*target ;
	COL_OBJ			*collision ;
	AN_MODEL		*model ;
	FMATRIX			inverse ;
	FMATRIX			rotation ;
	FVECTOR			position ;
	FVECTOR			orientation ;
	FVECTOR			difference ;
	FVECTOR			quaternion ;
	void			*attachment ;
	void			*resource ;
	union {
		u_int word ;
		float value ;
	} attachmentAngle ;
	float			methodRate ;
	float			dot ;
	u_int			group ;
	int			result ;

	character = &player->character ;
	attach = &player->attach0 ;
	switch( attach->state ){
	case 0:
		client = attach ;
		if( ( client->flags & CAM_ATTACH_F_BOUND ) != 0 ){
			attach->state = 1 ;
		}
		return ;

	case 1:
		result = CAM_AttachLock( attach ) ;
		if( result != 1 ){
			if( result >= 0 ) return ;
			break ;
		}

		target = CAM_AttachFind( attach ) ;
		collision = &target->hitSource ;
		group = collision->group_id & MGS00_PLAYER_ATTACH_GROUP_MASK ;
		methodRate = 0.1F ;
		switch( group ){
		case MGS00_PLAYER_ATTACH_GROUP_1000:
			model = character->model ;
			attachment = model != NULL ?
				&model->worldMats[ 9 ] : NULL ;
			position.vx = 0.0F ;
			position.vy = 0.0F ;
			position.vz = -600.0F ;
			position.vw = 1.0F ;
			orientation.vx = 0.0F ;
			orientation.vy = 0.0F ;
			orientation.vz = 0.0F ;
			orientation.vw = 1.0F ;
			break ;

		case MGS00_PLAYER_ATTACH_GROUP_4000:
			player->attachMatrix = character->worldMatrix ;
			model = character->model ;
			attachment = model != NULL ?
				model->worldMats[ 14 ].m[ 3 ] : NULL ;
			player->attachMatrix.m[ 3 ][ 0 ] =
				( ( FVECTOR * )attachment )->vx ;
			player->attachMatrix.m[ 3 ][ 1 ] =
				( ( FVECTOR * )attachment )->vy ;
			player->attachMatrix.m[ 3 ][ 2 ] =
				( ( FVECTOR * )attachment )->vz ;
			MT_InversMatrix( &inverse, &player->attachMatrix ) ;
			position.vx = inverse.m[ 0 ][ 0 ] *
				player->attackTargetMatrix.m[ 3 ][ 0 ] +
				inverse.m[ 1 ][ 0 ] *
				player->attackTargetMatrix.m[ 3 ][ 1 ] +
				inverse.m[ 2 ][ 0 ] *
				player->attackTargetMatrix.m[ 3 ][ 2 ] + inverse.m[ 3 ][ 0 ] ;
			position.vy = inverse.m[ 0 ][ 1 ] *
				player->attackTargetMatrix.m[ 3 ][ 0 ] +
				inverse.m[ 1 ][ 1 ] *
				player->attackTargetMatrix.m[ 3 ][ 1 ] +
				inverse.m[ 2 ][ 1 ] *
				player->attackTargetMatrix.m[ 3 ][ 2 ] + inverse.m[ 3 ][ 1 ] ;
			position.vz = inverse.m[ 0 ][ 2 ] *
				player->attackTargetMatrix.m[ 3 ][ 0 ] +
				inverse.m[ 1 ][ 2 ] *
				player->attackTargetMatrix.m[ 3 ][ 1 ] +
				inverse.m[ 2 ][ 2 ] *
				player->attackTargetMatrix.m[ 3 ][ 2 ] + inverse.m[ 3 ][ 2 ] ;
			position.vw = inverse.m[ 0 ][ 3 ] *
				player->attackTargetMatrix.m[ 3 ][ 0 ] +
				inverse.m[ 1 ][ 3 ] *
				player->attackTargetMatrix.m[ 3 ][ 1 ] +
				inverse.m[ 2 ][ 3 ] *
				player->attackTargetMatrix.m[ 3 ][ 2 ] + inverse.m[ 3 ][ 3 ] ;
			difference.vx = character->worldMatrix.m[ 3 ][ 0 ] -
				player->attackTargetMatrix.m[ 3 ][ 0 ] ;
			difference.vy = character->worldMatrix.m[ 3 ][ 1 ] -
				player->attackTargetMatrix.m[ 3 ][ 1 ] ;
			difference.vz = character->worldMatrix.m[ 3 ][ 2 ] -
				player->attackTargetMatrix.m[ 3 ][ 2 ] ;
			dot = difference.vx * player->attackTargetMatrix.m[ 0 ][ 0 ] +
				difference.vy * player->attackTargetMatrix.m[ 0 ][ 1 ] +
				difference.vz * player->attackTargetMatrix.m[ 0 ][ 2 ] ;
			orientation.vx = 0.0F ;
			orientation.vy = dot >= 0.0F ?
				1.57079637F : -1.57079637F ;
			orientation.vz = 0.0F ;
			orientation.vw = 1.0F ;
			player->attachAngle = 0 ;
			break ;

		case MGS00_PLAYER_ATTACH_GROUP_8000:
			if( character->motionNo[ 0 ] == 359 ){
				model = player->modelSet.model ;
				attachment = &model->worldMats[ 2 ] ;
				position.vx = -800.0F ;
				position.vy = 0.0F ;
				position.vz = 0.0F ;
				position.vw = 1.0F ;
				orientation.vx = 0.0F ;
				orientation.vy = 1.57079637F ;
				orientation.vz = 0.0F ;
				orientation.vw = 1.0F ;
			}else{
				attachment = &player->bladeModel[ 0 ]->local ;
				position.vx = 600.0F ;
				position.vy = 0.0F ;
				position.vz = 0.0F ;
				position.vw = 1.0F ;
				orientation.vx = 0.0F ;
				orientation.vy = -1.57079637F ;
				orientation.vz = -0.785398185F ;
				orientation.vw = 1.0F ;
			}
			break ;

		case MGS00_PLAYER_ATTACH_GROUP_10000:
			attachment = &player->bladeModel[ 0 ]->local ;
			position.vx = -110.0F ;
			position.vy = -35.0F ;
			position.vz = -30.0F ;
			position.vw = 1.0F ;
			orientation.vx = 0.0F ;
			orientation.vy = 0.0F ;
			orientation.vz = 0.0F ;
			orientation.vw = 1.0F ;
			break ;

		case MGS00_PLAYER_ATTACH_GROUP_2000:
		case MGS00_PLAYER_ATTACH_GROUP_20000:
			model = character->model ;
			attachment = model != NULL ?
				&model->worldMats[ 9 ] : NULL ;
			position.vx = -110.0F ;
			position.vy = -35.0F ;
			position.vz = -30.0F ;
			position.vw = 1.0F ;
			orientation.vx = 0.0F ;
			orientation.vy = 0.0F ;
			orientation.vz = 0.0F ;
			orientation.vw = 1.0F ;
			break ;

		default:
			__builtin_unreachable() ;
		}

		DBG_Printf( "grabbed object : %08x\n",
			collision->group_id ) ;
		result = CAM_AttachInvokeMethod2( attach,
			&character->worldMatrix, attachment, &position,
			&orientation, 0, &methodRate ) != 0 ;
		if( result == 0 ) break ;

		if( player->targetCollision != NULL ){
			resource = CAM_AttachGetResource(
				attach ) ;
			if( resource != player->targetCollision ){
				player_action_input_reset_silent( player ) ;
			}
		}
		character->flags |= MGS00_CHAR_CAMERA_ATTACHED ;
		attach->state = 2 ;
		if( group == MGS00_PLAYER_ATTACH_GROUP_4000 ){
			player->stateFlags |= MGS00_PLAYER_ATTACH_PRIMARY_FLAG ;
		}else if( group == MGS00_PLAYER_ATTACH_GROUP_8000 ||
		         group == MGS00_PLAYER_ATTACH_GROUP_10000 ){
			player->stateFlags |= MGS00_PLAYER_ATTACH_SECONDARY_FLAG ;
		}
		return ;

	case 2:
		if( player->attachGroup == MGS00_PLAYER_ATTACH_GROUP_4000 ){
			player->attachMatrix = character->worldMatrix ;
			attachmentAngle.word = player->attachAngle ;
			if( attachmentAngle.value != 0.0F ){
				memset( &rotation, 0, sizeof( rotation ) ) ;
				rotation.m[ 0 ][ 0 ] = 1.0F ;
				rotation.m[ 1 ][ 1 ] = 1.0F ;
				rotation.m[ 2 ][ 2 ] = 1.0F ;
				rotation.m[ 3 ][ 3 ] = 1.0F ;
				orientation.vx = character->worldMatrix.m[ 0 ][ 0 ] ;
				orientation.vy = character->worldMatrix.m[ 0 ][ 1 ] ;
				orientation.vz = character->worldMatrix.m[ 0 ][ 2 ] ;
				orientation.vw = attachmentAngle.value *
					0.017453292F ;
				MGS00_QuatSetValue( &quaternion, &orientation ) ;
				MT_QuatToMatrix( &rotation, &quaternion ) ;
				MT_MulMatrix( &player->attachMatrix,
					&rotation, &player->attachMatrix ) ;
			}
			model = character->model ;
			attachment = model != NULL ?
				model->worldMats[ 14 ].m[ 3 ] : NULL ;
			player->attachMatrix.m[ 3 ][ 0 ] =
				( ( FVECTOR * )attachment )->vx ;
			player->attachMatrix.m[ 3 ][ 1 ] =
				( ( FVECTOR * )attachment )->vy ;
			player->attachMatrix.m[ 3 ][ 2 ] =
				( ( FVECTOR * )attachment )->vz ;
		}

		result = CAM_AttachSetMatrix( attach,
			&character->worldMatrix ) ;
		if( result < 0 ){
			DBG_Printf( "PLAYER : some error occurred. releasing. %d\n",
				ACT_TimerFrameCount ) ;
		}else if( result == 1 ){
			DBG_Printf( "PLAYER : opponent detached %d\n",
				ACT_TimerFrameCount ) ;
		}else if( ( character->inputMap->digitalPress &
		             MGS00_PLAYER_ATTACH_RELEASE_BUTTON ) == 0 ){
			return ;
		}else{
			DBG_Printf( "PLAYER : released %d\n",
				ACT_TimerFrameCount ) ;
		}
		break ;

	default:
		return ;
	}

	CAM_AttachInitMatrix( attach,
		&character->worldMatrix ) ;
	CAM_AttachResetBinding( attach ) ;
	attach->state = 0 ;
	character->flags &= ~MGS00_CHAR_CAMERA_ATTACHED ;
	player->stateFlags &=
		~( ( u_long )MGS00_PLAYER_ATTACH_FLAG_MASK ) ;
}

static float mgs00_player_marker_rotation ;
static float mgs00_player_marker_bob ;

void MGS00_PlayerPrepareFrame(
	MGS00_PLAYER *player )
{
	MGS00_PLAYER_DAMAGE		*damage ;
	MGS00_MENU_RECT_VERTEX		*rect ;
	MGS00_MENU_STRIP_VERTEX		*strip ;
	MGS00_MENU_PRIM			*prim ;
	FVECTOR				point[ 4 ] ;
	FVECTOR				projected ;
	FVECTOR				target ;
	FMATRIX				matrix ;
	float				healthRatio ;
	float				timerRatio ;
	float				distanceRatio ;
	float				markerSizeRatio ;
	float				halfSize ;
	float				bob ;
	int				x ;
	u_int				alpha ;
	int				i, row ;

	damage = &player->damage ;
	rect = ( MGS00_MENU_RECT_VERTEX * )
		player->menuPrims[ 0 ]->vertices ;
	healthRatio = ( float )damage->base.state.current / 1000.0F ;
	rect->width = ( short )( int )( healthRatio * 150.0F ) ;
	if( healthRatio > 0.4F ) rect->rgba = 0x4000ffffU ;
	else rect->rgba = 0x800000ffU ;

	strip = ( MGS00_MENU_STRIP_VERTEX * )
		player->menuPrims[ 1 ]->vertices ;
	healthRatio = ( float )damage->base.state.maximum / 1000.0F ;
	x = ( int )( healthRatio * 150.0F ) + 37 ;
	strip[ 1 ].x = ( short )x ;
	strip[ 2 ].x = ( short )x ;

	rect = ( MGS00_MENU_RECT_VERTEX * )
		player->menuPrims[ 2 ]->vertices ;
	timerRatio = ( float )( int )player->wolfMeter / 20000.0F ;
	rect->height = ( short )( int )( timerRatio * -300.0F ) ;
	if( ( player->bladeVariant == 0 && timerRatio > 0.75F ) ||
	    ( player->bladeVariant != 0 && timerRatio > 0.25F ) ){
		rect->rgba = 0x800000ffU ;
	}else{
		rect->rgba = 0x40ffff00U ;
	}

	prim = player->menuPrims[ 4 ] ;
	if( player->chainAttached == 0 || player->chainSwitchTime != 0 ){
		prim->flags |= MGS00_PLAYER_MENU_DISABLED ;
		return ;
	}
	prim->flags &= ~MGS00_PLAYER_MENU_DISABLED ;

	markerSizeRatio = 0.0F ;
	halfSize = ( 1.0F - markerSizeRatio ) * 80.0F + 50.0F ;
	memset( &point[ 0 ], 0, sizeof( point[ 0 ] ) ) ;
	memset( &point[ 3 ], 0, sizeof( point[ 3 ] ) ) ;
	point[ 1 ].vx = -halfSize ;
	point[ 1 ].vy = halfSize + 150.0F ;
	point[ 1 ].vz = 0.0F ;
	point[ 1 ].vw = 0.0F ;
	point[ 2 ].vx = halfSize ;
	point[ 2 ].vy = halfSize + 150.0F ;
	point[ 2 ].vz = 0.0F ;
	point[ 2 ].vw = 0.0F ;

	distanceRatio = player->chainTargetDistance / player->heightLimit ;
	mgs00_player_marker_bob += 0.06981317F ;
	mgs00_player_marker_rotation +=
		( ( 1.0F - distanceRatio ) * 11.0F + 1.0F ) *
		0.017453292F ;
	if( mgs00_player_marker_rotation > 3.14F ){
		mgs00_player_marker_rotation -= 6.28F ;
	}
	if( mgs00_player_marker_bob > 3.14F ){
		mgs00_player_marker_bob -= 6.28F ;
	}

	memset( &matrix, 0, sizeof( matrix ) ) ;
	for( row = 0 ; row < 4 ; row++ ) matrix.m[ row ][ row ] = 1.0F ;
	MT_RotMatrixY( &matrix, &matrix,
		mgs00_player_marker_rotation ) ;
	target = player->chainTargetMatrix.row[ 3 ] ;
	bob = MGS00_PlayerFxSineAngle( mgs00_player_marker_bob ) * 50.0F +
		1000.0F ;
	target.vy += bob ;
	matrix.m[ 3 ][ 0 ] = target.vx ;
	matrix.m[ 3 ][ 1 ] = target.vy ;
	matrix.m[ 3 ][ 2 ] = target.vz ;

	strip = ( MGS00_MENU_STRIP_VERTEX * )prim->vertices ;
	alpha = ( u_int )( ( int )( distanceRatio * 80.0F ) + 16 ) ;
	for( i = 0 ; i < 4 ; i++ ){
		projected.vx = matrix.m[ 0 ][ 0 ] * point[ i ].vx +
			matrix.m[ 1 ][ 0 ] * point[ i ].vy +
			matrix.m[ 2 ][ 0 ] * point[ i ].vz +
			matrix.m[ 3 ][ 0 ] ;
		projected.vy = matrix.m[ 0 ][ 1 ] * point[ i ].vx +
			matrix.m[ 1 ][ 1 ] * point[ i ].vy +
			matrix.m[ 2 ][ 1 ] * point[ i ].vz +
			matrix.m[ 3 ][ 1 ] ;
		projected.vz = matrix.m[ 0 ][ 2 ] * point[ i ].vx +
			matrix.m[ 1 ][ 2 ] * point[ i ].vy +
			matrix.m[ 2 ][ 2 ] * point[ i ].vz +
			matrix.m[ 3 ][ 2 ] ;
		projected.vw = 1.0F ;
		CAM_ProjectPoint(
			projected.component,
			projected.component ) ;

		projected.vx /= GS_NativeDisplayScaleX() ;
		strip[ i ].x = ( short )( int )( 256.0F - projected.vx ) ;
		strip[ i ].y = ( short )( int )( 224.0F - projected.vy ) ;
		strip[ i ].rgba = ( strip[ i ].rgba & 0x00ffffffU ) |
			( ( alpha & 0xffU ) << 24 ) ;
	}
}

void MGS00_PlayerUpdateFrameAttachments(
	MGS00_PLAYER *player )
{
	MGS00_CHARACTER		*character ;
	MGS00_CHARACTER		*targetCharacter ;
	MGS00_PLAYER_CHAIN	*chain ;
	COL_OBJ			*target ;
	FVECTOR			position ;
	u_long			flags ;
	int			action ;

	character = &player->character ;
	chain = character->playerChain ;
	flags = player->stateFlags ;
	if( ( flags & 1U ) == 0 ){
		action = character->currentAction ;
		if( player->attachGroup == 0x4000 &&
		    ( ( flags & 0x20000000U ) != 0 ||
		      ( action >= 18 && action < 21 ) ) ){
			chain->flags |= MGS00_PLAYER_CHAIN_MODEL_PRIMARY |
				MGS00_PLAYER_CHAIN_ACTION_ACTIVE ;
		}

		if( player->combat.form == 1 ){
			if( player->attachGroup == 0x4000 &&
			    ( ( flags & 0x20000000U ) != 0 ||
			      ( action >= 13 && action < 16 ) ) ){
				chain->flags |= MGS00_PLAYER_CHAIN_MODEL_PRIMARY |
					MGS00_PLAYER_CHAIN_ACTION_ACTIVE ;
			}else{
				chain->flags |= MGS00_PLAYER_CHAIN_MODEL_SECONDARY ;
			}
		}

		if( player->chainAttached != 0 ){
			target = player->targetCollision ;
			targetCharacter = ( MGS00_CHARACTER * )
				ACT_ResolveHandle( target->self_handle ) ;
			position = player->chainTargetMatrix.row[ 3 ] ;
			if( targetCharacter->grounded != 0 ){
				if( targetCharacter->motion != NULL ){
					position.vy += targetCharacter->motionBaseHeight -
						targetCharacter->motion->rootHeight ;
				}else{
					position.vy += targetCharacter->motionBaseHeight ;
				}
			}else if( targetCharacter->groundDistanceRaw <
			         targetCharacter->motionBaseHeight ){
				position.vy += targetCharacter->motionBaseHeight -
					targetCharacter->groundDistanceRaw ;
			}
			chain->flags |= MGS00_PLAYER_CHAIN_LOCKED ;
			chain->lockPoint = position ;
		}else if( ( flags & 4U ) == 0 ){
			if( action == 0 &&
			    ( character->input->pressedButtons &
			      MGS00_PLAYER_INPUT_AUXILIARY ) != 0 ){
				chain->flags |= MGS00_PLAYER_CHAIN_ALTERNATE_INIT ;
			}
			if( action != 0 ){
				chain->flags |= MGS00_PLAYER_CHAIN_ACTION_ACTIVE |
					MGS00_PLAYER_CHAIN_ACTION_SECONDARY ;
			}
		}
	}
	MGS00_PlayerChainUpdate( chain ) ;
}

static void player_action_input_cross( FVECTOR *result,
	FVECTOR const *left, FVECTOR const *right )
{
	result->vx = left->vy * right->vz - left->vz * right->vy ;
	result->vy = left->vz * right->vx - left->vx * right->vz ;
	result->vz = left->vx * right->vy - left->vy * right->vx ;
	result->vw = 0.0F ;
}

static void player_action_input_normalize_basis( FVECTOR *vector )
{
	float lengthSquared, inverse ;

	lengthSquared = vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
	if( lengthSquared > 0.0F ){
		inverse = 1.0F / sqrtf( lengthSquared ) ;
		vector->vx *= inverse ;
		vector->vy *= inverse ;
		vector->vz *= inverse ;
		vector->vw *= inverse ;
	}
}

static int player_action_input_normalize( FVECTOR *vector )
{
	float lengthSquared, inverse ;

	if( fabsf( vector->vx ) < 1.0e-6F &&
	    fabsf( vector->vy ) < 1.0e-6F &&
	    fabsf( vector->vz ) < 1.0e-6F ) return 0 ;
	lengthSquared = vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
	if( lengthSquared > 1.0e-12F ){
		inverse = 1.0F / sqrtf( lengthSquared ) ;
		vector->vx *= inverse ;
		vector->vy *= inverse ;
		vector->vz *= inverse ;
		vector->vw *= inverse ;
	}
	return 1 ;
}

static void player_action_input_camera_basis( FMATRIX *basis )
{
	FMATRIX const *camera ;
	FVECTOR const *up ;
	FVECTOR side, forward ;

	camera = ( FMATRIX const * )CAM_GetMatrixPtr() ;
	up = &PlayerTargetUp ;
	player_action_input_cross( &side, up,
		&camera->row[ 2 ] ) ;
	player_action_input_cross( &forward, &side, up ) ;
	player_action_input_normalize_basis( &side ) ;
	player_action_input_normalize_basis( &forward ) ;
	if( side.vx == 0.0F && side.vy == 0.0F && side.vz == 0.0F ){
		*basis = *camera ;
		return ;
	}
	basis->row[ 0 ] = side ;
	basis->row[ 1 ] = *up ;
	basis->m[ 1 ][ 3 ] = 0.0F ;
	basis->row[ 2 ] = forward ;
	basis->row[ 3 ] = camera->row[ 3 ] ;
}

static void player_action_input_transform_direction( FVECTOR *result,
	FMATRIX const *matrix, FVECTOR const *vector )
{
	result->vx = matrix->m[ 0 ][ 0 ] * vector->vx +
		matrix->m[ 1 ][ 0 ] * vector->vy +
		matrix->m[ 2 ][ 0 ] * vector->vz ;
	result->vy = matrix->m[ 0 ][ 1 ] * vector->vx +
		matrix->m[ 1 ][ 1 ] * vector->vy +
		matrix->m[ 2 ][ 1 ] * vector->vz ;
	result->vz = matrix->m[ 0 ][ 2 ] * vector->vx +
		matrix->m[ 1 ][ 2 ] * vector->vy +
		matrix->m[ 2 ][ 2 ] * vector->vz ;
	result->vw = matrix->m[ 0 ][ 3 ] ;
}

static int player_action_input_candidate( MGS00_PLAYER *player,
	COL_OBJ *target, float *distanceSquared, FVECTOR *direction )
{
	MGS00_DAMAGE_STATE *damage ;
	FVECTOR const *playerPosition, *targetPosition ;
	FVECTOR vertical ;
	FVECTOR const *up ;

	damage = target->damageState ;
	if( damage == NULL || damage->current <= 0 ) return 0 ;
	if( ( target->frame_flags & MGS00_COL_FRAME_TARGET_REJECT ) != 0 ) return 0 ;
	if( ( target->flags & 2U ) == 0 ||
	    ( target->flags & 0x2000U ) != 0 ) return 0 ;
	if( target == player->targetCollision ) return 0 ;
	if( target->kind != 3 && target->kind != 4 ) return 0 ;

	playerPosition = &player->character.worldMatrix.row[ 3 ] ;
	targetPosition = &target->xform.row[ 3 ] ;
	direction->vx = targetPosition->vx - playerPosition->vx ;
	direction->vy = targetPosition->vy - playerPosition->vy ;
	direction->vz = targetPosition->vz - playerPosition->vz ;
	direction->vw = targetPosition->vw - playerPosition->vw ;
	*distanceSquared = direction->vx * direction->vx +
		direction->vy * direction->vy + direction->vz * direction->vz ;
	if( *distanceSquared >= player->distanceLimit ) return 0 ;
	if( !player_commit_line_clear( playerPosition, targetPosition ) ) return 0 ;
	if( !player_action_input_normalize( direction ) ) return 0 ;
	if( *distanceSquared > MGS00_PLAYER_TARGET_FAR_DISTANCE_SQ ){
		vertical = *direction ;
		up = &PlayerTargetUp ;
		if( fabsf( MGS00_PlayerFxDot( &vertical, up ) ) >
		    MGS00_PLAYER_TARGET_ALIGNMENT ) return 0 ;
	}
	return 1 ;
}

static void player_action_input_set_candidate( MGS00_PLAYER *player,
	COL_OBJ *target )
{
	player->candidateCollision = target ;
}

static void player_action_input_find_primary(
	MGS00_PLAYER *player )
{
	MGS00_CHARACTER *character ;
	COL_OBJ *target, *selected, *fallback ;
	FMATRIX basis ;
	FVECTOR direction, input, worldInput ;
	float distanceSquared, selectedDistance, fallbackDistance ;
	u_int group ;

	character = &player->character ;
	selected = NULL ;
	fallback = NULL ;
	selectedDistance = player->distanceLimit ;
	fallbackDistance = selectedDistance ;
	player->candidateCollision = NULL ;
	ACT_BeginFindKind3A() ;
	player_action_input_camera_basis( &basis ) ;
	for( target = ACT_FindNextKind3A() ;
	     target != NULL ;
	     target = ACT_FindNextKind3A() ){
		if( !player_action_input_candidate( player, target,
			&distanceSquared, &direction ) ) continue ;
		group = target->group_id ;
		if( ( group & 0x1eU ) != 0 ) player->chainCandidateCountA++ ;
		if( ( ( group >> 5 ) & 1U ) != 0 ) player->chainCandidateCountB++ ;
		if( fabsf( character->moveDirection.vx ) < 1.0e-6F &&
		    fabsf( character->moveDirection.vy ) < 1.0e-6F &&
		    fabsf( character->moveDirection.vz ) < 1.0e-6F ){
			if( distanceSquared < selectedDistance ){
				selected = target ;
				selectedDistance = distanceSquared ;
			}
			continue ;
		}

		input.vx = ( float )( signed char )character->inputMap->rightDx2 ;
		input.vy = 0.0F ;
		input.vz = ( float )( signed char )character->inputMap->rightDy2 ;
		input.vw = 1.0F ;
		player_action_input_normalize( &input ) ;
		player_action_input_transform_direction( &worldInput,
			&basis, &input ) ;
		direction.vy = 0.0F ;
		if( !player_action_input_normalize( &direction ) ) continue ;
		if( MGS00_PlayerFxDot( &worldInput, &direction ) >=
		    MGS00_PLAYER_TARGET_ALIGNMENT ){
			if( distanceSquared < selectedDistance ){
				selected = target ;
				selectedDistance = distanceSquared ;
			}
		}else if( distanceSquared < fallbackDistance ){
			fallback = target ;
			fallbackDistance = distanceSquared ;
		}
	}
	if( selected == NULL ) selected = fallback ;
	if( selected != NULL ) player_action_input_set_candidate( player,
		selected ) ;
}

static COL_OBJ *player_action_input_find_nearest_list(
	MGS00_PLAYER *player, int category6 )
{
	COL_OBJ *target, *selected ;
	FVECTOR direction ;
	float distanceSquared, selectedDistance ;

	selected = NULL ;
	selectedDistance = player->distanceLimit ;
	for( target = category6 ?
		ACT_DrainCategory6UntilKind3() :
		ACT_DrainCategory5UntilKind3() ;
	     target != NULL ;
	     target = category6 ?
		ACT_DrainCategory6UntilKind3() :
		ACT_DrainCategory5UntilKind3() ){
		if( !player_action_input_candidate( player, target,
			&distanceSquared, &direction ) ) continue ;
		if( category6 ) player->chainCandidateCountB++ ;
		else player->chainCandidateCountA++ ;
		if( distanceSquared < selectedDistance ){
			selected = target ;
			selectedDistance = distanceSquared ;
		}
	}
	return selected ;
}

static void player_action_input_find_alternate(
	MGS00_PLAYER *player )
{
	COL_OBJ *selected ;

	player->candidateCollision = NULL ;
	ACT_SelectCategory6() ;
	selected = player_action_input_find_nearest_list( player, 1 ) ;
	if( selected == NULL ){
		ACT_ResetCategory5() ;
		player->candidateCollision = NULL ;
		selected = player_action_input_find_nearest_list( player, 0 ) ;
	}
	if( selected != NULL ) player_action_input_set_candidate( player,
		selected ) ;
}

static void player_action_input_activate_target( MGS00_PLAYER *player,
	COL_OBJ *target )
{
	MGS00_PLAYER_CHAIN *chain ;

	player->targetCollision = target ;
	player->candidateCollision = NULL ;
	player->chainTargetHandle = target->self_handle ;
	player->chainTargetDistance = 0 ;
	player->chainAttached = 1 ;
	player->chainSwitchTime = 0 ;
	chain = player->character.playerChain ;
	chain->statePending = 1 ;
	chain->nextState = 0 ;
	SD_Play( 0x1085 ) ;
}

static void player_action_input_reset_silent(
	MGS00_PLAYER *player )
{
	MGS00_PLAYER_CHAIN *chain ;

	if( player->chainAttached == 0 ) return ;
	chain = player->character.playerChain ;
	player->targetCollision = NULL ;
	player->candidateCollision = NULL ;
	player->chainTargetHandle = 0 ;
	player->chainTargetDistance = 0 ;
	player->chainAttached = 0 ;
	chain->statePending = 1 ;
	chain->nextState = 0 ;
}

static int player_action_input_target_valid(
	MGS00_PLAYER *player )
{
	COL_OBJ *target ;

	if( !ACT_IsHandleValid( player->chainTargetHandle ) ) return 0 ;
	target = player->targetCollision ;
	return ( target->frame_flags &
		MGS00_COL_FRAME_TARGET_RETIRED ) == 0 ;
}

static void player_action_input_update_target(
	MGS00_PLAYER *player )
{
	COL_OBJ *target ;
	FVECTOR difference ;
	float distanceSquared, distance ;
	int keepTarget, timer ;

	if( player->chainAttached == 0 ) return ;
	keepTarget = player_action_input_target_valid( player ) ;
	if( !keepTarget ){
		player_action_input_find_primary( player ) ;
		target = player->candidateCollision ;
		if( target == NULL ){
			player_action_input_reset_silent( player ) ;
			return ;
		}
		player_action_input_activate_target( player, target ) ;
		timer = player->bladeVariant != 0 ? 300 : 150 ;
		player->chainSwitchTime = timer ;
	}

	timer = player->chainSwitchTime ;
	if( timer > 0 ){
		timer -= 5 ;
		if( timer < 0 ) timer = 0 ;
		player->chainSwitchTime = timer ;
	}
	target = player->targetCollision ;
	if( timer <= 0 ) player->chainTargetMatrix = target->xform ;
	if( ( target->group_id & 0x1eU ) != 0 ) player->chainCandidateCountA++ ;
	if( ( ( target->group_id >> 5 ) & 1U ) != 0 ) player->chainCandidateCountB++ ;
	difference.vx = player->character.worldMatrix.m[ 3 ][ 0 ] -
		player->chainTargetMatrix.m[ 3 ][ 0 ] ;
	difference.vy = player->character.worldMatrix.m[ 3 ][ 1 ] -
		player->chainTargetMatrix.m[ 3 ][ 1 ] ;
	difference.vz = player->character.worldMatrix.m[ 3 ][ 2 ] -
		player->chainTargetMatrix.m[ 3 ][ 2 ] ;
	distanceSquared = difference.vx * difference.vx +
		difference.vy * difference.vy + difference.vz * difference.vz ;
	distance = sqrtf( distanceSquared ) ;
	player->chainTargetDistance = distance ;
	if( distance > player->heightLimit ){
		MGS00_PlayerResetChainState( player ) ;
	}
}

void MGS00_PlayerUpdateActionInput(
	MGS00_PLAYER *player )
{
	MGS00_INPUT_STATE *input ;
	int mode ;

	player->chainCandidateCountA = 0 ;
	player->chainCandidateCountB = 0 ;
	if( ( player->stateFlags & 2U ) == 0 ){
		input = player->character.input ;
		mode = ( int )player->chainInputMode ;
		if( mode == 0 ){
			if( player->bladeVariant == 0 ||
			    ( player->bladeVariant == 1 &&
			      ( player->stateFlags & 0x01000000U ) == 0 ) ){
				player_action_input_find_primary( player ) ;
			}else{
				player_action_input_find_alternate( player ) ;
			}
			if( ( input->currentButtons &
			      MGS00_PLAYER_INPUT_CHARGE_HOLD ) != 0 &&
			    player->chainAttached != 0 ){
				MGS00_PlayerResetChainState( player ) ;
			}
			if( ( input->pressedButtons &
			      MGS00_PLAYER_INPUT_CHARGE_RELEASE ) != 0 &&
			    player->candidateCollision != NULL ){
				player_action_input_activate_target( player,
					player->candidateCollision ) ;
			}
			if( player->chainAttached == 0 ) player->timeLimit += 5 ;
			else player->timeLimit = 0 ;
		}else if( mode == 1 ){
			player_action_input_find_primary( player ) ;
			if( ( input->currentButtons &
			      MGS00_PLAYER_INPUT_CHARGE_HOLD ) != 0 &&
			    player->chainAttached != 0 ){
				MGS00_PlayerResetChainState( player ) ;
			}
			if( ( input->pressedButtons &
			      MGS00_PLAYER_INPUT_CHARGE_RELEASE ) != 0 &&
			    player->candidateCollision != NULL ){
				player_action_input_activate_target( player,
					player->candidateCollision ) ;
			}
		}

	}
	player_action_input_update_target( player ) ;
}

static int player_update_status_target(
	MGS00_PLAYER *player )
{
	MGS00_CHARACTER			*character ;
	MGS00_PLAYER_DAMAGE		*damage ;
	MGS00_DAMAGE_STATE	*desc ;
	COL_OBJ				*target ;
	FX_OBJTAG			*tag ;
	COL_HIT_PAYLOAD			contact ;
	FVECTOR				direction ;
	FVECTOR const			*source ;
	u_long64			handle ;
	float				lengthSquared ;
	float				inverse ;
	int				valid ;

	character = &player->character ;
	damage = &player->damage ;
	if( ( damage->base.state.eventFlags & 0x0eU ) != 0 ){
		player->pendingCollision = NULL ;
	}

	target = player->pendingCollision ;
	if( target != NULL &&
	    ( target->flags & 0x00080000U ) != 0 &&
	    ( target->flags & 0x00040000U ) != 0 &&
	    ( character->collisionDamage.flags & 0x00080000U ) != 0 ){
		DBG_Printf( "PLAYER: enemy cross weapon hit body (%d)\n",
			ACT_TimerFrameCount ) ;
		if( ( target->link_flags & COL_LINK_HAS_EYEPOS ) != 0 ){
			source = &target->traceMatrix.row[ 3 ] ;
		}else{
			source = &target->xform.row[ 3 ] ;
		}
		handle = target->effectTag ;
		if( player->crossTag != handle ){
			player->crossCount = 0 ;
			player->crossTime = 0 ;
			player->crossTag = 0 ;
		}
		if( player->crossTag == 0 ){
			player->combat.comboCount = 0 ;
			player->combat.comboTime = 0 ;
			player->chainPower = 500.0F ;
			player->chainPowerTime = 0.0F ;
			player->crossTag = handle ;
		}
		player->hitSourcePosition = *source ;
		player->hitContactPoint = target->contact_point ;
		character->flags |= MGS00_CHAR_CROSS_CONTACT ;
	}

	valid = 0 ;
	if( ( character->flags & MGS00_CHAR_CROSS_CONTACT ) != 0 &&
	    FX_ObjTagIsValid( player->crossTag ) ){
		tag = FX_ResolveTag( player->crossTag ) ;
		if( tag != NULL ){
			desc = tag->desc ;
			if( ( desc->flags & 0x400U ) == 0 ){
				valid = ( desc->flags & MGS00_DAMAGE_TARGET_EXCLUDE ) == 0 ;
			}
		}
	}
	if( valid == 0 && ( damage->base.state.eventFlags & 0x0eU ) == 0 ){
		return 0 ;
	}

	player->knockbackOrigin = player->hitSourcePosition ;
	if( ( damage->base.state.eventFlags & 0x0eU ) == 0 ){
		DBG_Printf( "PLAYER: issued cross message (%d)\n",
			ACT_TimerFrameCount ) ;
		contact.point = player->hitContactPoint ;
		contact.source = character->worldMatrix.row[ 3 ] ;
		contact.collision = &character->collisionDamage ;
		contact.sourceFlags = 0x02000000U ;
		contact.hitFlags = 0x00200000U ;
		FX_ObjTagDispatch( player->crossTag, 7,
			&character->fxTag,
			&contact, NULL, NULL ) ;
	}

	direction.vx = character->worldMatrix.m[ 3 ][ 0 ] -
		player->knockbackOrigin.vx ;
	direction.vy = 0.0F ;
	direction.vz = character->worldMatrix.m[ 3 ][ 2 ] -
		player->knockbackOrigin.vz ;
	direction.vw = character->worldMatrix.m[ 3 ][ 3 ] -
		player->knockbackOrigin.vw ;
	if( fabsf( direction.vx ) < 1.0e-6F &&
	    fabsf( direction.vy ) < 1.0e-6F &&
	    fabsf( direction.vz ) < 1.0e-6F ){
		character->knockbackDirection.vx = character->worldMatrix.m[ 2 ][ 0 ] ;
		character->knockbackDirection.vy = character->worldMatrix.m[ 2 ][ 1 ] ;
		character->knockbackDirection.vz = character->worldMatrix.m[ 2 ][ 2 ] ;
	}else{
		lengthSquared = direction.vx * direction.vx +
			direction.vy * direction.vy +
			direction.vz * direction.vz ;
		if( lengthSquared > 1.0e-12F ){
			inverse = 1.0F / sqrtf( lengthSquared ) ;
			character->knockbackDirection.vx = direction.vx * inverse ;
			character->knockbackDirection.vy = direction.vy * inverse ;
			character->knockbackDirection.vz = direction.vz * inverse ;
			character->knockbackDirection.vw = direction.vw * inverse ;
		}
	}

	damage->base.state.hitSuppressionTime = 60 ;
	damage->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
	DBG_Printf( "PLAYER: cross command set (%d)\n",
		ACT_TimerFrameCount ) ;
	character->actionLock = 1 ;
	player->crossActionFlags = player->stateFlags ;
	MGS00_CharacterSetAction( character, 15, 1 ) ;
	return 1 ;
}

void MGS00_PlayerUpdateStatus(
	MGS00_PLAYER *player )
{
	MGS00_CHARACTER		*character ;
	MGS00_PLAYER_DAMAGE	*damage ;
	COL_OBJ			*target ;
	FVECTOR			direction ;
	FVECTOR const		*source ;
	float			lengthSquared ;
	float			inverse ;
	float			damageAmount ;
	int			amount ;
	int			action ;

	character = &player->character ;
	damage = &player->damage ;
	/* Diagnostic: GS_DIAG_FORCE_WOLF starts the wolf transform (action 4)
	   without needing kills, so headless runs can be captured in wolf form. */
	if( GS_Environment( "GS_DIAG_FORCE_WOLF" ) != NULL ){
		static int forcedWolf = 0 ;
		if( !forcedWolf && ACT_FrameCount >= 180U && player->combat.form == 0 &&
			character->currentAction != MGS00_PLAYER_ACTION_WOLF_TRANSFORM ){
			forcedWolf = 1 ;
			MGS00_CharacterSetAction( character, MGS00_PLAYER_ACTION_WOLF_TRANSFORM, 1 ) ;
		}
	}
	if( ( damage->base.state.flags & MGS00_DAMAGE_HIT_SUPPRESSED ) != 0 ){
		damage->base.state.flags |= 0x2000U ;
	}else{
		damage->base.state.flags &= ~0x2000U ;
	}
	if( player_update_status_target( player ) != 0 ) return ;
	if( ( character->flags & MGS00_CHAR_DAMAGE_LATCHED ) == 0 ) return ;

	damage->base.state.hitSuppressionTime = 60 ;
	damage->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
	target = player->pendingCollision ;
	DBG_Printf( "damage : %f, att : %08x, sub att : %08x\n",
		( double )target->damage, target->attackAttributes,
		target->attackSubAttributes ) ;
	if( ( target->link_flags & COL_LINK_HAS_EYEPOS ) != 0 ){
		source = &target->traceMatrix.row[ 3 ] ;
	}else{
		source = &target->xform.row[ 3 ] ;
	}
	player->knockbackOrigin = *source ;
	direction.vx = character->worldMatrix.m[ 3 ][ 0 ] -
		player->knockbackOrigin.vx ;
	direction.vy = 0.0F ;
	direction.vz = character->worldMatrix.m[ 3 ][ 2 ] -
		player->knockbackOrigin.vz ;
	direction.vw = character->worldMatrix.m[ 3 ][ 3 ] -
		player->knockbackOrigin.vw ;
	if( fabsf( direction.vx ) < 1.0e-6F &&
	    fabsf( direction.vy ) < 1.0e-6F &&
	    fabsf( direction.vz ) < 1.0e-6F ){
		character->knockbackDirection.vx = character->worldMatrix.m[ 2 ][ 0 ] ;
		character->knockbackDirection.vy = character->worldMatrix.m[ 2 ][ 1 ] ;
		character->knockbackDirection.vz = character->worldMatrix.m[ 2 ][ 2 ] ;
	}else{
		lengthSquared = direction.vx * direction.vx +
			direction.vy * direction.vy +
			direction.vz * direction.vz ;
		if( lengthSquared > 1.0e-12F ){
			inverse = 1.0F / sqrtf( lengthSquared ) ;
			character->knockbackDirection.vx = direction.vx * inverse ;
			character->knockbackDirection.vy = direction.vy * inverse ;
			character->knockbackDirection.vz = direction.vz * inverse ;
			character->knockbackDirection.vw = direction.vw * inverse ;
		}
	}

	player->incomingDamage = target->damage ;
	if( ( player->stateFlags & 0x0002000000000000ULL ) == 0 ){
		damageAmount = target->damage - damage->base.state.defense ;
		if( damageAmount < 1.0F ) damageAmount = 1.0F ;
		if( ( player->stateFlags & 0x400U ) != 0 ){
			DBG_Printf( "3x damage while stunned\n" ) ;
			damageAmount *= 3.0F ;
		}
		amount = ( int )damageAmount ;
		if( MGS00_SubtractDamage( &damage->base.state,
			amount, amount ) != 0 ){
			player->stateFlags |= 1 ;
		}
	}
	if( player->combat.form == 1 ) return ;

	action = -1 ;
	if( ( player->stateFlags & 1U ) != 0 ){
		action = 17 ;
	}else if( ( target->attackAttributes & 0x34U ) != 0 ){
		if( ( player->stateFlags & 0x200U ) == 0 ){
			if( ( player->stateFlags & 0x400U ) != 0 ){
				action = 10 ;
			}else if( ( target->attackAttributes & 0x10U ) != 0 ){
				action = 5 ;
			}else{
				action = 7 ;
			}
		}
	}else if( ( target->attackAttributes & 0x700U ) != 0 ){
		action = 10 ;
	}
	if( action >= 0 ){
		MGS00_CharacterSetAction( character, action, 1 ) ;
	}

	SD_Play3DObject( 0x000e10deU,
		( void * )( size_t )character->daemonSlot, NULL,
		&character->worldMatrix.row[ 3 ], NULL ) ;
	if( CAM_AttachIsValid( &player->attach0 ) != 0 ){
		DBG_Printf( "PLAYER : took damage, releasing %d\n",
			ACT_TimerFrameCount ) ;
		CAM_AttachInitMatrix( &player->attach0,
			&character->worldMatrix ) ;
		CAM_AttachResetBinding(
			&player->attach0 ) ;
		player->attach0.state = 0 ;
		character->flags &= ~MGS00_CHAR_CAMERA_ATTACHED ;
		player->stateFlags &= ~( ( u_long )0x30000000U ) ;
	}
}

void MGS00_PlayerStartTimerEffect( void )
{
	FVECTOR start, target ;

	if( MGS00_PlayerTimer == NULL ) return ;
	start.vx = 37.0F ;
	start.vy = 41.0F ;
	start.vz = 107.0F ;
	start.vw = 1.0F ;
	target.vx = 120.0F ;
	target.vy = 112.0F ;
	target.vz = 106.0F ;
	target.vw = 23.0F ;
	MGS00_SetScreenTransition( &start, &target, 20 ) ;
	MGS00_PlayerTimer->duration = 20 ;
	MGS00_PlayerTimer->state = MGS00_PLAYER_TIMER_WAIT ;
	MGS00_PlayerTimer->time = 0 ;
	SD_PlayWithVolume( MGS00_PLAYER_TIMER_SOUND_ID, 0, 127 ) ;
}

static void player_update_distance_input(
	MGS00_PLAYER *player )
{
	MGS00_INPUT_STATE *input ;
	MGS00_DAMAGE_STATE *damage ;
	COL_OBJ *target ;
	FVECTOR delta ;
	float lengthSquared ;
	u_int choice ;

	if( player->chainAttached == 0 ) return ;
	if( ACT_IsHandleValid( player->chainTargetHandle ) ){
		target = player->targetCollision ;
		if( ( target->frame_flags &
		    MGS00_COL_FRAME_TARGET_RETIRED ) != 0 ) return ;
	}
	delta.vx = player->character.worldMatrix.m[ 3 ][ 0 ] -
		player->chainTargetMatrix.m[ 3 ][ 0 ] ;
	delta.vy = player->character.worldMatrix.m[ 3 ][ 1 ] -
		player->chainTargetMatrix.m[ 3 ][ 1 ] ;
	delta.vz = player->character.worldMatrix.m[ 3 ][ 2 ] -
		player->chainTargetMatrix.m[ 3 ][ 2 ] ;
	lengthSquared = delta.vx * delta.vx + delta.vy * delta.vy +
		delta.vz * delta.vz ;
	input = player->character.input ;
	if( lengthSquared > 1440000.0F ){
		if( player->character.currentAction == MGS00_PLAYER_ACTION_TRANSITION_01 ) return ;
		if( ( input->pressedButtons & 1 ) != 0 ) return ;
		input->currentButtons |= 1 ;
		return ;
	}

	target = player->targetCollision ;
	damage = target->damageState ;
	if( damage->current <= 0 ) return ;
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	choice = random_seed % 100U ;
	if( choice < 51U ) input->currentButtons |= 0x100U ;
	else input->currentButtons |= 0x400U ;
}

typedef struct _MGS00_PLAYER_BUTTON_MAP {
	u_short	action ;
	u_short	mask ;
} MGS00_PLAYER_BUTTON_MAP ;

static MGS00_PLAYER_BUTTON_MAP const mgs00_player_button_map[ 10 ] = {
	{ 7, 0x8000 },
	{ 4, 0x1000 },
	{ 5, 0x2000 },
	{ 5, 0x2000 },
	{ 6, 0x4000 },
	{ 11, 0x0200 },
	{ 11, 0x0200 },
	{ 9, 0x0800 },
	{ 8, 0x0400 },
	{ 10, 0x0100 }
} ;

static int player_surface_allows_break(
	COL_POLY const *surface )
{
	return HZD_PolyIsDynamicHazard( surface ) ;
}

static int const player_control_actions[ 15 ] = {
	25, 22, 27, 26, 25, 37, 38, 39, 40, 33, 34, 35, 18, 19, 20
} ;

static int const player_release_actions[ 2 ] = { 8, 9 } ;
static int const player_ground_actions[ 3 ] = { 11, 10, 12 } ;

typedef struct _MGS00_PLAYER_ACTION_LIMITS {
	float	distance ;
	float	height ;
} MGS00_PLAYER_ACTION_LIMITS ;

static MGS00_ACTION_ENTRY *player_action_tables[ 2 ] = {
	MGS00_PlayerBaseActionTable, MGS00_PlayerAlternateActionTable
} ;

static MGS00_PLAYER_ACTION_LIMITS const player_action_limits[ 2 ] = {
	{ -1.0F, -1.0F },
	{ 625000000.0F, 25000.0F }
} ;

int MGS00_PlayerOrientToVector( float rate, MGS00_PLAYER *player,
	FVECTOR *direction )
{
	FMATRIX basis ;
	FVECTOR sourceQuaternion ;
	FVECTOR targetQuaternion ;
	FVECTOR position ;
	FVECTOR forward ;
	FVECTOR up ;
	FVECTOR side ;
	FVECTOR rebuiltForward ;
	float lengthSquared ;
	float inverse ;
	float dot ;

	lengthSquared = direction->vx * direction->vx +
		direction->vy * direction->vy +
		direction->vz * direction->vz ;
	if( lengthSquared < 0.001F ) return -1 ;
	forward = *direction ;
	if( lengthSquared > 1.0e-12F ){
		inverse = 1.0F / MGS00_MathSqrtf( lengthSquared ) ;
		forward.vx = direction->vx * inverse ;
		forward.vy = direction->vy * inverse ;
		forward.vz = direction->vz * inverse ;
		forward.vw = direction->vw * inverse ;
	}
	dot = forward.vy ;
	if( dot < 0.0F ) dot = -dot ;
	if( dot > 0.866F ) return -1 ;

	memset( &basis, 0, sizeof( basis ) ) ;
	basis.m[ 0 ][ 0 ] = 1.0F ;
	basis.m[ 1 ][ 1 ] = 1.0F ;
	basis.m[ 2 ][ 2 ] = 1.0F ;
	basis.m[ 3 ][ 3 ] = 1.0F ;
	up.vx = 0.0F ;
	up.vy = 1.0F ;
	up.vz = 0.0F ;
	up.vw = 0.0F ;
	MGS00_PlayerFxCross( &side, &up, &forward ) ;
	MGS00_PlayerFxCross( &rebuiltForward, &side, &up ) ;
	lengthSquared = MGS00_PlayerFxDot( &side, &side ) ;
	inverse = 1.0F / MGS00_MathSqrtf( lengthSquared ) ;
	side.vx *= inverse ;
	side.vy *= inverse ;
	side.vz *= inverse ;
	lengthSquared = MGS00_PlayerFxDot( &rebuiltForward, &rebuiltForward ) ;
	inverse = 1.0F / MGS00_MathSqrtf( lengthSquared ) ;
	rebuiltForward.vx *= inverse ;
	rebuiltForward.vy *= inverse ;
	rebuiltForward.vz *= inverse ;
	basis.row[ 0 ] = side ;
	basis.row[ 1 ] = up ;
	basis.row[ 2 ] = rebuiltForward ;

	position = player->character.worldMatrix.row[ 3 ] ;
	MT_MatrixToQuat( &sourceQuaternion,
		&player->character.worldMatrix ) ;
	MT_MatrixToQuat( &targetQuaternion, &basis ) ;
	MT_QuatSlerp( rate, &targetQuaternion, &sourceQuaternion,
		&targetQuaternion ) ;
	MT_QuatNormalize( &targetQuaternion, &targetQuaternion ) ;
	MT_QuatToMatrix( &player->character.worldMatrix,
		&targetQuaternion ) ;
	player->character.worldMatrix.row[ 3 ] = position ;
	dot = player->character.worldMatrix.m[ 2 ][ 0 ] *
		basis.m[ 2 ][ 0 ] +
		player->character.worldMatrix.m[ 2 ][ 1 ] *
		basis.m[ 2 ][ 1 ] +
		player->character.worldMatrix.m[ 2 ][ 2 ] *
		basis.m[ 2 ][ 2 ] ;
	return dot == 0.9961F ;
}

void MGS00_PlayerBeforeAction( MGS00_PLAYER *player )
{
	MGS00_CHARACTER *character ;
	MGS00_PLAYER_ACTION_LIMITS const *limits ;
	FX_OBJTAG *tag ;
	MGS00_DAMAGE_STATE *desc ;
	FVECTOR *position ;
	float ratio ;
	int valid ;
	int timer ;

	character = &player->character ;
	player_model_set_update( &player->modelSet ) ;
	player_update_direction_flags( player ) ;
	if( player->combat.changePending != 0 ){
		if( GS_Environment( "GS_TRACE_ATROCIOUS" ) != NULL ){
			fprintf( stderr, "[atrocious] mode-switch frame=%u "
				"current=%u requested=%u action=%d\n", ACT_FrameCount,
				player->combat.form, player->combat.requestedForm,
				character->currentAction ) ;
		}
		MGS00_CharacterSetActionTable( character,
			player_action_tables[ player->combat.requestedForm ] ) ;
		MGS00_CharacterSetAction( character, MGS00_PLAYER_ACTION_GROUND, 1 ) ;
		limits = &player_action_limits[ player->combat.requestedForm ] ;
		player->distanceLimit = limits->distance ;
		if( player->distanceLimit < 0.0F ){
			player->distanceLimit = 100000000.0F ;
		}
		player->heightLimit = limits->height ;
		if( player->heightLimit < 0.0F ){
			player->heightLimit = 10000.0F ;
		}
		player->combat.form = player->combat.requestedForm ;
		player->combat.changePending = 0 ;
	}

	timer = ( int )player->combat.comboTime ;
	if( timer > 0 ){
		timer -= 5 ;
		player->combat.comboTime = ( u_int )timer ;
		if( timer <= 0 ){
			player->combat.comboCount = 0 ;
			player->combat.comboTime = 0 ;
		}
	}
	if( ( character->flags & MGS00_CHAR_ATTACK_CONNECTED ) != 0 ){
		player->combat.hitTime = 450 ;
		player->combat.hitCount++ ;
	}else{
		timer = ( int )player->combat.hitTime ;
		if( timer > 0 ){
			timer -= 5 ;
			player->combat.hitTime = ( u_int )timer ;
			if( timer <= 0 ){
				player->combat.hitCount = 0 ;
				player->combat.hitTime = 0 ;
			}
		}
	}

	valid = 0 ;
	if( FX_ObjTagIsValid( player->crossTag ) ){
		tag = FX_ResolveTag( player->crossTag ) ;
		if( tag != NULL ){
			desc = tag->desc ;
			if( ( desc->flags & 0x400 ) == 0 ){
				valid = ( desc->flags & MGS00_DAMAGE_TARGET_EXCLUDE ) == 0 ;
			}
		}
	}
	if( valid == 0 ){
		player->crossCount = 0 ;
		player->crossTime = 0 ;
		player->crossTag = 0 ;
	}else if( ( int )player->crossTime > 0 ){
		timer = ( int )player->crossTime ;
		if( ( player->stateFlags & 0xf0 ) == 0 ){
			if( character->currentAction != MGS00_PLAYER_ACTION_GROUND ) timer -= 5 ;
			else timer -= 20 ;
			player->crossTime = ( u_int )timer ;
		}
		if( timer <= 0 ){
			player->crossCount = 0 ;
			player->crossTime = 0 ;
			player->crossTag = 0 ;
		}else{
			tag = FX_ResolveTag( player->crossTag ) ;
			position = tag->position ;
			player->hitSourcePosition = *position ;
		}
	}

	ratio = player->chainPower / 1000.0F ;
	if( ( player->stateFlags & 0x100 ) == 0 &&
	    ( int )player->crossCount > 0 &&
	    ( character->inputMap->digitalPress &
	      mgs00_player_button_map[ 0 ].mask ) != 0 ){
		if( player->chainIdleTime < 2.0F ){
			DBG_Printf( "turbo pad not allowed\n" ) ;
			player->chainIdleTime = 0.0F ;
		}
		player->chainPower += 50.0F ;
		if( player->chainPower > 1000.0F ){
			player->chainPower = 1000.0F ;
		}
		player->chainPowerTime = 0.0F ;
		player->chainIdleTime = 0.0F ;
	}else{
		player->chainIdleTime += 1.0F ;
		player->chainPowerTime += 1.0F ;
		player->chainPower -= player->chainPowerTime * ratio * 2.0F ;
		if( player->chainPower <= 0.0F ){
			memset( &player->inputState, 0, sizeof( player->inputState ) ) ;
	player->chainPower = 0.0F ;
		}
	}

	MGS00_PlayerUpdateStatus( player ) ;
	if( ( player->stateFlags & 1 ) == 0 ){
		if( ( player->damage.base.state.flags & 2 ) != 0 ){
			while( player_damage_advance_level( &player->damage ) != 0 ){
			}
		}
		MGS00_CharacterMethods( &player->character )->updateInput( player ) ;
	}
	MGS00_CharacterRunActionExit( character ) ;
	if( character->actionPending != 0 ){
		MGS00_PlayerCommitAction( player, character->requestedAction ) ;
	}else if( ( character->flags & MGS00_CHAR_ACTION_OVERRIDE ) != 0 ){
		player->attackTargetHandle = 0 ;
	}
	MGS00_PlayerUpdateMotionState( player ) ;
	if( ( player->stateFlags & 0x00030000 ) != 0 ){
		MGS00_PlayerUpdateEffectState( player ) ;
	}
	player_update_shape_distance( player ) ;
	character->applyMotionRoot = 0 ;
	player->stateFlags &= ~( ( u_long )0x3000U ) ;
	player->stateda8 = 0 ;
	if( player->combat.form == 0 ){
		if( character->currentAction != MGS00_PLAYER_ACTION_WOLF_TRANSFORM ) player->timerReset = 0 ;
	}else if( player->combat.form == 1 ){
		if( character->currentAction != MGS00_PLAYER_WOLF_ACTION_REVERT ) player->timerReset = 4 ;
	}
}

void MGS00_PlayerAfterAction( MGS00_PLAYER *player )
{
	MGS00_CHARACTER *character ;
	COL_OBJ *target ;
	FVECTOR *source ;
	int updateFallback ;

	character = &player->character ;
	if( ( player->stateFlags & 1 ) != 0 ) return ;
	player_apply_ground_correction( player ) ;

	if( player->steerEnabled == 0 ){
		character->orientDirection.vx = 0.0F ;
		character->orientDirection.vy = 0.0F ;
		character->orientDirection.vz = 0.0F ;
		character->orientDirection.vw = 1.0F ;
		player->faceTarget = 1 ;
		player->steerEnabled = 1 ;
	}else if( player->chainAttached == 0 ){
		updateFallback = 1 ;
		if( character->grounded != 0 ){
			target = NULL ;
			if( COL_IsHandleValid( player->attackTargetHandle ) ){
				target = COL_ResolveHandle(
					player->attackTargetHandle ) ;
			}
			if( target != NULL &&
			    ( target->frame_flags & MGS00_COL_FRAME_TARGET_REJECT ) == 0 ){
				if( player->faceTarget != 0 ){
					character->orientDirection.vx = player->attackTargetPoint.vx -
						character->worldMatrix.m[ 3 ][ 0 ] ;
					character->orientDirection.vy = player->attackTargetPoint.vy -
						character->worldMatrix.m[ 3 ][ 1 ] ;
					character->orientDirection.vz = player->attackTargetPoint.vz -
						character->worldMatrix.m[ 3 ][ 2 ] ;
				}else{
					player->faceTarget = 1 ;
				}
				MGS00_PlayerOrientToVector( 0.3F, player,
					&character->orientDirection ) ;
				updateFallback = 0 ;
			}
		}
		if( updateFallback != 0 ){
			MGS00_PlayerOrientToVector( 0.14F, player,
				&character->orientDirection ) ;
		}
	}else{
		if( player->faceTarget != 0 ){
			target = NULL ;
			if( COL_IsHandleValid( player->attackTargetHandle ) ){
				target = COL_ResolveHandle(
					player->attackTargetHandle ) ;
			}
			if( target != NULL &&
			    ( target->frame_flags & MGS00_COL_FRAME_TARGET_REJECT ) == 0 ){
				source = &player->attackTargetPoint ;
			}else{
				source = &player->chainTargetMatrix.row[ 3 ] ;
			}
			character->orientDirection.vx = source->vx -
				character->worldMatrix.m[ 3 ][ 0 ] ;
			character->orientDirection.vy = source->vy -
				character->worldMatrix.m[ 3 ][ 1 ] ;
			character->orientDirection.vz = source->vz -
				character->worldMatrix.m[ 3 ][ 2 ] ;
		}else{
			player->faceTarget = 1 ;
		}
		MGS00_PlayerOrientToVector( 0.2F, player,
			&character->orientDirection ) ;
	}

	MGS00_PlayerUpdateActionInput( player ) ;
	MGS00_CharacterMethods( &player->character )->postInput( player ) ;
	if( character->collisionDamage.shape_extra != NULL ){
		COL_ZoneUpdate( 0.3F,
			character->collisionDamage.shape_extra,
			&character->worldMatrix, NULL ) ;
	}
}

/* One line per player frame, emitted after the action and motion update.
   The regression harness diffs these between runs to prove a refactor
   changed nothing the player can observe. */
static void player_trace_frame_state( MGS00_PLAYER const *player )
{
#if defined( GS_ENABLE_DIAGNOSTICS )
	MGS00_CHARACTER const *character ;
	MGS00_INPUT_STATE const *input ;
	MGS00_MOTION_CHANNEL const *channel ;
	float motionTime, motionDuration ;

	/* This frame is the harness's only reproducible origin: the async stage
	   load ahead of it costs a wall-clock-dependent number of frames. */
	GS_PadScriptAnchorFrame( ACT_FrameCount ) ;
	if( GS_Environment( "GS_TRACE_PLAYER_STATE" ) == NULL ) return ;
	character = &player->character ;
	input = character->input ;
	channel = character->motion != NULL ? character->motion->channels : NULL ;
	motionTime = channel != NULL ? channel->playTime : 0.0F ;
	motionDuration = channel != NULL ? channel->totalTime : 0.0F ;
	fprintf( stderr,
		"[player-state] frame=%u action=%d request=%d pending=%d "
		"actionTime=%d motionNo=%d motionTime=%.6g motionDuration=%.6g "
		"flags=%08x buttons=%08x pressed=%08x health=%d/%d "
		"world=(%.6g,%.6g,%.6g)\n",
		ACT_FrameCount, character->currentAction,
		character->requestedAction, character->actionPending,
		character->actionTime, character->motionNo[ 0 ],
		motionTime, motionDuration, character->flags,
		input != NULL ? input->currentButtons : 0U,
		input != NULL ? input->pressedButtons : 0U,
		player->damage.base.state.current,
		player->damage.base.state.maximum,
		character->worldMatrix.m[ 3 ][ 0 ],
		character->worldMatrix.m[ 3 ][ 1 ],
		character->worldMatrix.m[ 3 ][ 2 ] ) ;
	/* The same two matrices as above but exact, for comparing one build's
	   simulation against another's: %.6g hides a differing low bit, and the
	   camera is here because the analog stick is steered through it. */
	if( GS_Environment( "GS_TRACE_PLAYER_BITS" ) != NULL ){
		float const *camera = CAM_GetMatrixPtr() ;
		int i ;

		fprintf( stderr, "[player-bits] frame=%u world=", ACT_FrameCount ) ;
		for( i = 0 ; i < 16 ; i++ ){
			fprintf( stderr, "%a,", character->worldMatrix.m[ i / 4 ][ i % 4 ] ) ;
		}
		fprintf( stderr, " camera=" ) ;
		for( i = 0 ; i < 16 ; i++ ) fprintf( stderr, "%a,", camera[ i ] ) ;
		fprintf( stderr, "\n" ) ;
	}
#else
	( void )player ;
#endif
}

void MGS00_PlayerFinishInput( MGS00_PLAYER *player )
{
	MGS00_CHARACTER *character ;
	AN_MODEL *model ;
	FVECTOR start, direction, end, hit ;
	FVECTOR line[ 3 ] ;
	FVECTOR const *position ;
	float timerRatio ;
	float phase ;
	float angle ;
	float fade ;
	u_int mode ;
	u_int flags ;
	u_int value ;
	int increment ;
	int timer ;
	int alpha ;
	int index ;
	int tracePreviousTimer ;

	character = &player->character ;
	MGS00_PlayerPrepareFrame( player ) ;
	flags = ( u_int )player->stateFlags ;
	if( ( flags & 0x00100000U ) == 0 ) player->bladeEffectSource[ 0 ] = 0.0F ;
	if( ( flags & 0x00200000U ) == 0 ) player->bladeEffectSource[ 1 ] = 0.0F ;
	player->stateFlags &= ~( ( u_long )0x00300000U ) ;
	flags = ( u_int )player->stateFlags ;
	if( ( flags & 0x00400000U ) == 0 ) player->effectSource[ 0 ] = 0.0F ;
	if( ( flags & 0x00800000U ) == 0 ) player->effectSource[ 1 ] = 0.0F ;
	player->stateFlags &= ~( ( u_long )0x00c00000U ) ;

	MGS00_PlayerUpdateEffectState( player ) ;
	player_model_set_sync_attachments( &player->modelSet ) ;
	MGS00_PlayerUpdateFrameAttachments( player ) ;
	MGS00_PlayerUpdateFrameEffects( player ) ;

	mode = player->combat.form ;
	timer = ( int )player->wolfMeter ;
	timerRatio = ( float )timer / 20000.0F ;
	model = player->bodyModel ;
	if( timer <= 0 ){
		model->fade = 32 ;
		player->chainFade = 0.0F ;
	}else if( mode == 0 ){
		phase = ( timerRatio - 0.5F ) * 2.0F ;
		if( phase < 0.0F ) phase = 0.0F ;
		angle = ( 90.0F - phase * 90.0F ) * 0.017453292F ;
		if( angle < 0.0F ){
			angle = 1.57079637F + angle ;
		}else{
			angle = 1.57079637F - angle ;
		}
		fade = MGS00_PlayerFxSine( angle ) ;
		model->fade = ( u_char )( ( int )( fade * 223.0F ) + 32 ) ;
		model->poly_alpha = ( int )( ( 1.0F - fade ) * 128.0F ) ;
		player->chainFade = timerRatio ;
	}else{
		if( timerRatio > 0.7F && player->wolfTime % 180U == 0 ){
			SD_PlayWithVolume( 4202, 0, 128 ) ;
		}
		if( timerRatio > 0.4F ){
			if( player->wolfTime % 240U == 0 ){
				SD_PlayWithVolume( 4202, 0, 120 ) ;
			}
		}else if( player->wolfTime % 300U == 0 ){
			SD_PlayWithVolume( 4202, 0, 112 ) ;
		}
		player->chainFade = 1.0F ;
	}

	if( ( character->flags & ( MGS00_CHAR_DAMAGE_LATCHED | MGS00_CHAR_ATTACK_CONNECTED ) ) != 0 ){
		tracePreviousTimer = timer ;
		if( mode == 0 ){
			if( character->currentAction == MGS00_PLAYER_ACTION_TORNADO ) increment = 340 ;
			else increment = 800 ;
		}else{
			increment = 300 ;
		}
		timer = ( int )player->wolfMeter ;
		if( mode == 0 &&
		    ( ( timer >= 10000 && timer < 10000 + increment ) ||
		      ( timer >= 14000 && timer < 14000 + increment ) ||
		      ( timer >= 16000 && timer < 16000 + increment ) ||
		      ( timer >= 18000 && timer < 18000 + increment ) ) ){
			MGS00_PlayerStartTimerEffect() ;
			player->vibrationMotor[ 1 ] = 128 ;
			player->vibrationTime[ 1 ] = 100 ;
		}
		timer += increment ;
		if( timer > 20000 ) timer = 20000 ;
		player->wolfMeter = ( u_int )timer ;
		if( GS_Environment( "GS_TRACE_ATROCIOUS" ) != NULL ){
			fprintf( stderr, "[atrocious] meter frame=%u flags=%08x "
				"mode=%u action=%d value=%d->%d increment=%d\n",
				ACT_FrameCount, character->flags, mode,
				character->currentAction, tracePreviousTimer, timer,
				increment ) ;
		}
		if( mode == 0 && timer == 20000 ){
			MGS00_CharacterSetAction( character, MGS00_PLAYER_ACTION_WOLF_TRANSFORM, 0 ) ;
			if( GS_Environment( "GS_TRACE_ATROCIOUS" ) != NULL ){
				fprintf( stderr, "[atrocious] transform-request frame=%u "
					"current=%d requested=%d pending=%d lock=%d gate=%d\n",
					ACT_FrameCount, character->currentAction,
					character->requestedAction, character->actionPending,
					character->actionLock, character->actionQueueGate ) ;
			}
		}
	}else if( character->currentAction != 4 &&
		 ( int )player->wolfMeter > 0 ){
		timer = ( int )player->wolfMeter ;
		if( character->currentAction == MGS00_PLAYER_ACTION_GROUND && character->moveInputNeutral != 0 ){
			timer -= mode != 0 ? 80 : 30 ;
		}else{
			timer -= mode != 0 ? 10 : 5 ;
		}
		player->wolfMeter = ( u_int )timer ;
		if( timer <= 0 ){
			if( mode == 1 ) MGS00_CharacterSetAction( character, MGS00_PLAYER_WOLF_ACTION_REVERT, 0 ) ;
			player->wolfMeter = 0 ;
		}
	}

	if( mode == 1 && ( ( MGS00_PlayerFxRandom() >> 8 ) & 1U ) == 0 ){
		index = ( int )( ( MGS00_PlayerFxRandom() >> 8 ) % 23U ) ;
		if( character->model != NULL ){
			position = ( FVECTOR const * )character->model->
				worldMats[ index ].m[ 3 ] ;
		}else{
			position = NULL ;
		}
		MGS00_PlayerEmitModelParticle( position,
			&character->worldMatrix.row[ 3 ] ) ;
	}
	if( MGS00_PlayerFxRandom() % 3U == 0 ){
		ACT_SignalActor( player->oozeBlood[ mode == 0 ? 0 : 1 ],
			2, ACT_SignalNumber( ( int )4091.904F ) ) ;
	}
	MGS00_PlayerFxRandom() ;

	alpha = ( int )( player->effectColor >> 24 ) ;
	if( ( player->stateFlags & 0x2000 ) != 0 ){
		alpha += 64 ;
		if( alpha > 128 ) alpha = 128 ;
	}else{
		alpha -= 16 ;
		if( alpha < 0 ) alpha = 0 ;
	}
	player->effectColor = ( ( u_int )alpha << 24 ) | 0x00ffffffU ;
	player->effectSignal[ 0 ] = alpha != 0 ;
	player->effectSignal[ 1 ] = mode == 1 ;

	if( ( player->stateFlags & 0x3000 ) != 0 ){
		start = character->worldMatrix.row[ 3 ] ;
		fade = -( character->motion->rootHeight + 500.0F ) ;
		direction.vx = character->worldMatrix.m[ 1 ][ 0 ] * fade ;
		direction.vy = character->worldMatrix.m[ 1 ][ 1 ] * fade ;
		direction.vz = character->worldMatrix.m[ 1 ][ 2 ] * fade ;
		direction.vw = character->worldMatrix.m[ 1 ][ 3 ] ;
		end.vx = start.vx + direction.vx ;
		end.vy = start.vy + direction.vy ;
		end.vz = start.vz + direction.vz ;
		end.vw = start.vw + direction.vw ;
		line[ 0 ] = start ;
		line[ 1 ] = end ;
		line[ 2 ].vx = end.vx - start.vx ;
		line[ 2 ].vy = end.vy - start.vy ;
		line[ 2 ].vz = end.vz - start.vz ;
		line[ 2 ].vw = end.vw - start.vw ;
		if( COL_LineCheck( line, &hit, 0 ) != 0 ){
			hit.vy -= 100.0F ;
			MGS00_EmitFragmentMark( &hit, 0xffffffffU ) ;
		}
	}

	if( mode == 1 ){
		static int const copyJoints[ 5 ] = { 0, 8, 9, 13, 14 } ;
		for( index = 0 ; index < 5 ; index++ ){
			value = ( u_int )copyJoints[ index ] ;
			player->bodyModel->worldMats[ value ] =
				player->wolfModel->worldMats[ value ] ;
		}
	}
	player->pendingCollision = NULL ;
	player->damage.base.state.eventFlags &= ~0x0000000eU ;
	if( mode == 1 ) player->wolfTime += 5 ;
	else player->wolfTime = 0 ;
	player->stateFlags &= ~( ( u_long )0x04000000U ) ;
	if( ( character->flags & MGS00_CHAR_ATTACK_CONNECTED ) != 0 ){
		player->vibrationMotor[ 0 ] = 1 ;
		player->vibrationTime[ 0 ] = 10 ;
	}
	if( ( int )player->vibrationTime[ 0 ] > 0 ) player->vibrationTime[ 0 ] -= 5 ;
	if( ( int )player->vibrationTime[ 1 ] > 0 ) player->vibrationTime[ 1 ] -= 5 ;
	player_trace_frame_state( player ) ;
}

void MGS00_PlayerPostInput( MGS00_PLAYER *player )
{
	MGS00_CHARACTER *character ;
	MGS00_INPUT_STATE *input ;
	MGS00_PLAYER_CONTROL *control ;
	float motionTime ;
	int action ;
	int result ;

	character = &player->character ;
	if( ( character->flags & MGS00_CHAR_FIRST_FRAME ) != 0 ) return ;

	if( character->groundMode != 0 ){
		if( ( character->flags & MGS00_CHAR_AIRBORNE ) != 0 ||
		    ( ( character->flags & MGS00_CHAR_ACTION_OVERRIDE ) != 0 &&
		      character->groundDistance > 100.0F &&
		      character->groundLockA == 0 ) ){
			if( ( player->stateFlags & 0xb0 ) != 0 ){
				character->actionLock = 1 ;
			}
			MGS00_CharacterSetAction( character, MGS00_PLAYER_ACTION_TRANSITION_03, 0 ) ;
			if( ( player->stateFlags & 0x20000000 ) != 0 ){
				CAM_AttachInitMatrix( &player->attach0,
					&character->worldMatrix ) ;
				CAM_AttachResetBinding(
					&player->attach0 ) ;
				player->attach0.state = 0 ;
				character->flags &= ~MGS00_CHAR_CAMERA_ATTACHED ;
				player->stateFlags &= ~( ( u_long )0x30000000U ) ;
			}
			return ;
		}

		input = character->input ;
		if( ( input->pressedButtons & 2 ) != 0 &&
		    character->groundLatch == 0 &&
		    character->groundBlocked == 0 &&
		    character->groundLockA == 0 &&
		    ( player->stateFlags & ( u_long )0x20000100U ) == 0 ){
			MGS00_CharacterSetAction( character, MGS00_PLAYER_ACTION_JUMP, 0 ) ;
			if( player->stateda8 != 0 ){
				player->stateFlags |= 0x4000 ;
			}
			return ;
		}
	}

	if( player->combat.form != 0 || character->moveInputNeutral == 0 ){
		input = character->input ;
		if( ( input->pressedButtons & 1 ) != 0 &&
		    ( player->stateFlags & ( u_long )0x20000100U ) == 0 &&
		    ( character->groundLatch == 0 ||
		      ( player->stateFlags & 0x1000 ) != 0 ) &&
		    ( character->groundBlocked == 0 ||
		      ( player->stateFlags & 0x1000 ) != 0 ) &&
		    character->groundLockA == 0 && character->groundLockB == 0 ){
			result = MGS00_CharacterSetAction( character, MGS00_PLAYER_ACTION_TRANSITION_01, 1 ) ;
			if( result != 0 ){
				player->dashDirection.vx = character->moveDirection.vx ;
				player->dashDirection.vy = character->moveDirection.vy ;
				player->dashDirection.vz = character->moveDirection.vz ;
				return ;
			}
		}
	}

	if( player->combat.form == 1 ){
		input = character->input ;
		if( ( input->currentButtons & 0x100 ) != 0 ){
			if( ( character->flags & MGS00_CHAR_CAMERA_ATTACHED ) != 0 ){
				action = 14 ;
			}else{
				action = player_release_actions[
					player->combat.comboCount % 2 ] ;
			}
			MGS00_CharacterSetAction( character, action, 0 ) ;
		}
		input = character->input ;
		if( ( input->pressedButtons & 0x400 ) != 0 &&
		    character->grounded != 0 ){
			MGS00_CharacterSetAction( character,
				player_ground_actions[ 2 ], 0 ) ;
		}
		return ;
	}

	if( ( player->stateFlags & 0x1100 ) != 0 ) return ;
	control = &player->control ;
	if( player_control_update( control ) == 0 ) return ;
	action = player_control_actions[ control->selectedIndex ] ;
	if( ( control->selectedFlags & 0x1000 ) != 0 ){
		character->actionLock = 1 ;
	}
	result = MGS00_CharacterSetAction( character, action,
		( control->selectedFlags & 0x2000 ) != 0 ) ;
	if( GS_Environment( "GS_TRACE_PLAYER_COMBO" ) != NULL ){
		fprintf( stderr,
			"[player-combo] request frame=%d current=%d selected=%d "
			"target=%d result=%d requested=%d queued=%d pending=%d/%d "
			"count=%u timer=%d bit=%d lock=%d gate=%d\n",
			ACT_TimerFrameCount, character->currentAction,
			control->selectedIndex, action, result,
			character->requestedAction, character->queuedAction,
			character->actionPending, character->queuedActionPending,
			player->combat.comboCount, player->combat.comboTime,
			control->bitIndex, character->actionLock,
			character->actionQueueGate ) ;
	}
	if( result > 0 ){
		DBG_Printf( "PLAYER command change : %d, %d, %d, %d\n",
			result, character->requestedAction,
			character->queuedAction, ACT_TimerFrameCount ) ;
		if( character->motion != NULL ){
			motionTime = character->motion->channels->playTime ;
		}else{
			motionTime = 9999999.0F ;
		}
		DBG_Printf( "motion time : %f\n",
			( double )motionTime ) ;
	}else{
		DBG_Printf( "PLAYER command change failed : %d, %d, %d, %d, %d, %d, %d\n",
			character->requestedAction, character->queuedAction,
			action, character->actionLock, character->actionQueueGate,
			ACT_TimerFrameCount ) ;
	}
}

static void player_blend_vector( FVECTOR *value,
	FVECTOR const *target, float rate )
{
	value->vx = value->vx * ( 1.0F - rate ) + target->vx * rate ;
	value->vy = value->vy * ( 1.0F - rate ) + target->vy * rate ;
	value->vz = value->vz * ( 1.0F - rate ) + target->vz * rate ;
	value->vw = value->vw * ( 1.0F - rate ) + target->vw * rate ;
}

void MGS00_PlayerUpdateScript( MGS00_PLAYER *player )
{
	MGS00_CHARACTER *character ;
	MGS00_INPUT_STATE *input ;
	GV_PAD *pad ;
	MGS00_COLLISION_QUERY query ;
	MGS00_COLLISION_HIT *hit ;
	COL_POLY *surface ;
	FVECTOR fallback, target ;
	float rootLength, scale, rate, dot ;
	int hitCount, index, counter, triggerInput ;

	character = &player->character ;
	if( player->combat.form == 1 && player->timerReset == 4 ){
		player->damage.base.state.hitSuppressionTime = 100 ;
		player->damage.base.state.flags |= player->combat.form ;

		query.radius = character->wallRadius + 100.0F ;
		query.position = character->worldMatrix.row[ 3 ] ;
		hitCount = MGS00_CollisionTestRadius( &query, 0 ) ;
		if( hitCount != 0 ){
			MGS00_CollisionFinalizeCurrent( &fallback, NULL ) ;
			for( index = 0 ; index < hitCount ; index++ ){
				hit = MGS00_CollisionGetCachedHit( index ) ;
				surface = ( COL_POLY * )hit->polygon ;
				if( player_surface_allows_break( surface ) ){
					HZD_PlaneBreak( surface, NULL, 0 ) ;
				}
			}
		}

		if( player->stateFlags & MGS00_PLAYER_TRIGGER_READY ){
			triggerInput = 1 ;
			if( ( player->chainAttached != 0 || character->currentAction == 6 ) &&
			    player->combat.comboCount < 4 ){
				triggerInput = 0 ;
			}
			if( triggerInput ){
				input = character->input ;
				if( !( input->pressedButtons &
				      MGS00_PLAYER_INPUT_CHARGE_RELEASE ) ){
					input->currentButtons |=
						MGS00_PLAYER_INPUT_CHARGE_RELEASE ;
					if( player->combat.comboCount >= 4 ){
						player->combat.comboCount = 0 ;
						player->combat.comboTime = 0 ;
					}
				}
			}
		}

		if( player->chainAttached != 0 &&
		    ( player->stateFlags & MGS00_PLAYER_TRIGGER_READY ) ){
			if( character->currentAction == 5 ) return ;
			player_update_distance_input( player ) ;
			character->input->sequence = 0 ;
			character->groundLatch = 0 ;
			character->groundBlocked = 0 ;
			character->flags &= ~( MGS00_CHAR_AIRBORNE | MGS00_CHAR_JUMPING ) ;
			if( character->currentAction == 4 ||
			    character->currentAction == 5 ) return ;

			if( player->inputState.pressed & 0xf0U ){
				player->triggerCharge += 300 ;
				if( player->triggerCooldown == 0 ){
					dot = MGS00_PlayerFxDot(
						&character->worldMatrix.row[ 2 ],
						&character->moveDirection ) ;
					if( dot <= -0.5F ){
						character->actionLock = 1 ;
						MGS00_CharacterSetAction( character, 4, 0 ) ;
						player->triggerCooldown = 150 ;
					}
				}
				rootLength = sqrtf(
					character->motion->step.vx * character->motion->step.vx +
					character->motion->step.vy *
						character->motion->step.vy +
					character->motion->step.vz * character->motion->step.vz ) ;
				scale = rootLength * character->moveInputLevel * 0.55F ;
				MGS00_PlayerFxScale( &target, &character->moveDirection, scale ) ;
				rate = 0.9F ;
			}else if( player->inputState.held & 0xf0U ){
				player->triggerCharge += 10 ;
				rootLength = sqrtf(
					character->motion->step.vx * character->motion->step.vx +
					character->motion->step.vy *
						character->motion->step.vy +
					character->motion->step.vz * character->motion->step.vz ) ;
				scale = rootLength * character->moveInputLevel * 0.3F ;
				MGS00_PlayerFxScale( &target, &character->moveDirection, scale ) ;
				rate = 0.01F ;
			}else{
				player->chargeVelocity.vx = 0.0F ;
				player->chargeVelocity.vy = 0.0F ;
				player->chargeVelocity.vz = 0.0F ;
				player->chargeVelocity.vw = 1.0F ;
				rate = -1.0F ;
			}
			if( rate >= 0.0F ){
				player_blend_vector( &player->chargeVelocity, &target, rate ) ;
			}

			if( ( int )player->triggerCharge >= 1500 ){
				player->triggerCharge = 1500 ;
				character->actionLock = 1 ;
				player->triggerCooldown = 0 ;
				MGS00_CharacterSetAction( character, 5, 1 ) ;
				player->chargeVelocity.vx = 0.0F ;
				player->chargeVelocity.vy = 0.0F ;
				player->chargeVelocity.vz = 0.0F ;
				player->chargeVelocity.vw = 1.0F ;
			}
			counter = ( int )player->triggerCooldown - 5 ;
			player->triggerCooldown = counter > 0 ? ( u_int )counter : 0 ;
			return ;
		}
	}else{
		player->stateFlags &= ~( u_long )MGS00_PLAYER_TRIGGER_READY ;
	}

	counter = ( int )player->triggerCharge - 5 ;
	player->triggerCharge = counter > 0 ? ( u_int )counter : 0 ;
	if( ( u_int )( player->triggerCharge - 46U ) < 5U ){
		SD_Play3DObject( MGS00_PLAYER_TRIGGER_SOUND_ID,
			( void * )( size_t )character->daemonSlot, NULL,
			&character->worldMatrix.row[ 3 ], NULL ) ;
	}
	if( ( u_int )( player->triggerCharge - 1U ) < 5U ){
		player->vibrationMotor[ 1 ] = 255 ;
		player->vibrationTime[ 1 ] = 25 ;
	}
	if( player->triggerCharge == 0 ){
		player->stateFlags |= MGS00_PLAYER_TRIGGER_READY ;
	}

	input = character->input ;
	pad = character->inputMap ;
	if( pad->digitalPress & mgs00_player_button_map[ 7 ].mask ){
		input->currentButtons |= MGS00_PLAYER_INPUT_MENU ;
	}
	if( pad->digitalStatusAlt & mgs00_player_button_map[ 5 ].mask ){
		input->currentButtons |= MGS00_PLAYER_INPUT_PRIMARY ;
	}
	if( pad->digitalStatusAlt & mgs00_player_button_map[ 0 ].mask ){
		input->currentButtons |= MGS00_PLAYER_INPUT_ACTION0 ;
	}
	if( pad->digitalStatusAlt & mgs00_player_button_map[ 1 ].mask ){
		input->currentButtons |= MGS00_PLAYER_INPUT_ACTION1 ;
	}
	if( pad->digitalStatusAlt & mgs00_player_button_map[ 3 ].mask ){
		input->currentButtons |= MGS00_PLAYER_INPUT_ACTION2 ;
	}
	if( pad->digitalStatusAlt & mgs00_player_button_map[ 4 ].mask ){
		input->currentButtons |= MGS00_PLAYER_INPUT_SECONDARY ;
	}

	if( player->chainInputMode == 0 ){
		if( player->chainHoldTime >= 100U ){
			input->currentButtons |= MGS00_PLAYER_INPUT_CHARGE_HOLD ;
		}else if( pad->digitalRelease &
			 mgs00_player_button_map[ 9 ].mask ){
			input->currentButtons |= MGS00_PLAYER_INPUT_CHARGE_RELEASE ;
		}
		if( pad->digitalStatusAlt & mgs00_player_button_map[ 9 ].mask ){
			player->chainHoldTime += 5 ;
			player->timeLimit = 0 ;
		}else{
			player->chainHoldTime = 0 ;
		}
	}else if( player->chainInputMode == 1 ){
		if( pad->digitalStatusAlt & mgs00_player_button_map[ 9 ].mask ){
			input->currentButtons |= MGS00_PLAYER_INPUT_CHARGE_RELEASE ;
			player->chainHoldTime = 0 ;
		}else{
			player->chainHoldTime += 5 ;
			if( player->chainHoldTime >= 151U ){
				player->chainHoldTime = 150 ;
				input->currentButtons |= MGS00_PLAYER_INPUT_CHARGE_HOLD ;
			}
		}
	}
	if( pad->digitalPress & mgs00_player_button_map[ 8 ].mask ){
		input->currentButtons |= MGS00_PLAYER_INPUT_AUXILIARY ;
	}
}

void MGS00_PlayerCopyActionSet( MGS00_PLAYER *player,
	MGS00_ACTION_ENTRY const *actions )
{
	MGS00_ACTION_ENTRY	*target ;

	( void )player ;
	target = MGS00_PlayerActionSet ;
	memcpy( target, actions,
		sizeof( MGS00_ACTION_ENTRY ) * MGS00_PLAYER_ACTION_SET_COUNT ) ;
}

void MGS00_PlayerCopyAuxActions( MGS00_PLAYER *player,
	MGS00_ACTION_ENTRY const *actions )
{
	MGS00_ACTION_ENTRY	*target ;

	( void )player ;
	target = MGS00_PlayerAuxActions ;
	memcpy( target, actions,
		sizeof( MGS00_ACTION_ENTRY ) * MGS00_PLAYER_AUX_ACTION_COUNT ) ;
}

int MGS00_PlayerInitBladeModels( MGS00_PLAYER *player,
	int variant )
{
	MGS00_PLAYER_BLADE_OFFSETS	offset0 ;
	MGS00_PLAYER_BLADE_OFFSETS	offset1 ;
	MGS00_ACTION_ENTRY const	*actionSet ;
	MGS00_ACTION_ENTRY const	*auxActions ;
	MGS00_PLAYER_BLADE_RESOURCES const *resource ;
	u_int				key ;

	if( variant != 0 ) return -1 ;
	resource = &MGS00_PlayerBladeResources ;
	if( resource->modelId[ 0 ] != 0 ){
		key = FS_RESID_KEY( FS_RESID_MODEL_A,
			resource->modelId[ 0 ] ) ;
		player->bladeModel[ 0 ] = AN_CreateModel(
			AN_GetModelResource( key ), 0 ) ;
		AN_SetFrame( player->bladeModel[ 0 ], 0 ) ;
		player->bladeModel[ 0 ]->local.m[ 3 ][ 0 ] = 0.0F ;
		player->bladeModel[ 0 ]->local.m[ 3 ][ 1 ] = 0.0F ;
		player->bladeModel[ 0 ]->local.m[ 3 ][ 2 ] = 0.0F ;
		player->bladeModel[ 0 ]->local.m[ 3 ][ 3 ] = 1.0F ;
		AN_UpdateJointMatrices( player->bladeModel[ 0 ] ) ;
		DG_SetLightMatrix( player->bladeModel[ 0 ],
			&player->character.lightMatrices[ 0 ] ) ;
		STG_EfgGetVector( &player->character.efgVector, resource->modelId[ 0 ] ) ;
	}

	if( resource->modelId[ 1 ] != 0 ){
		key = FS_RESID_KEY( FS_RESID_MODEL_A,
			resource->modelId[ 1 ] ) ;
		player->bladeModel[ 1 ] = AN_CreateModel(
			AN_GetModelResource( key ), 0 ) ;
		AN_SetFrame( player->bladeModel[ 1 ], 0 ) ;
		player->bladeModel[ 1 ]->local.m[ 3 ][ 0 ] = 0.0F ;
		player->bladeModel[ 1 ]->local.m[ 3 ][ 1 ] = 0.0F ;
		player->bladeModel[ 1 ]->local.m[ 3 ][ 2 ] = 0.0F ;
		player->bladeModel[ 1 ]->local.m[ 3 ][ 3 ] = 1.0F ;
		AN_UpdateJointMatrices( player->bladeModel[ 1 ] ) ;
		DG_SetLightMatrix( player->bladeModel[ 1 ],
			&player->character.lightMatrices[ 0 ] ) ;
		STG_EfgGetVector( &player->character.efgVector, resource->modelId[ 0 ] ) ;
	}

	offset0 = PlayerBladeModelOffsets[ 0 ] ;
	offset1 = PlayerBladeModelOffsets[ 1 ] ;

	player->bladeEffect[ 0 ] = MGS00_PlayerBladeEffectCreate(
		&player->bladeModel[ 0 ]->local, &offset0.vector[ 0 ],
		&offset0.vector[ 3 ], MGS00_PLAYER_BLADE_EFFECT_COUNT,
		MGS00_PLAYER_BLADE_EFFECT_COLOR,
		&player->bladeEffectSource[ 0 ] ) ;
	player->bladeEffect[ 1 ] = MGS00_PlayerBladeEffectCreate(
		&player->bladeModel[ 1 ]->local, &offset1.vector[ 0 ],
		&offset1.vector[ 3 ], MGS00_PLAYER_BLADE_EFFECT_COUNT,
		MGS00_PLAYER_BLADE_EFFECT_COLOR,
		&player->bladeEffectSource[ 1 ] ) ;

	player->bladeVariant = variant ;
	player->damage.modeTable = MGS00_PlayerDamageModes ;
	actionSet = MGS00_PlayerBladeActionSet ;
	MGS00_PlayerCopyActionSet( player, actionSet ) ;
	auxActions = MGS00_PlayerBladeAuxActions ;
	MGS00_PlayerCopyAuxActions( player, auxActions ) ;
	return 1 ;
}

void MGS00_PlayerEnableEffect( u_long handle )
{
	MGS00_PLAYER_BLADE	*effect ;

	effect = ( MGS00_PLAYER_BLADE * )ACT_ResolveHandle( handle ) ;
	if( effect != NULL ){
		effect->flags |= MGS00_PLAYER_EFFECT_ACTIVE ;
		effect->part->flags |= DG_PRIM2_INVISIBLE ;
	}
}

void MGS00_PlayerSetEffectFlag2( u_long handle )
{
	MGS00_PLAYER_BLADE *effect ;

	effect = ( MGS00_PLAYER_BLADE * )ACT_ResolveHandle( handle ) ;
	if( effect != NULL ) effect->flags |= 2U ;
}

void MGS00_PlayerResetEffectState( u_long handle )
{
	MGS00_PLAYER_BLADE *effect ;
	int i ;

	effect = ( MGS00_PLAYER_BLADE * )ACT_ResolveHandle( handle ) ;
	if( effect == NULL ) return ;
	effect->flags |= 2U ;
	for( i = 0 ; i < 8 ; i++ ) effect->samples[ i ] = 0.0F ;
}

int MGS00_PlayerTargetCollisionIsActive( MGS00_PLAYER *player )
{
	COL_OBJ *target ;

	if( COL_IsHandleValid( player->attackTargetHandle ) == 0 ) return 0 ;
	target = COL_ResolveHandle( player->attackTargetHandle ) ;
	if( target == NULL ) return 0 ;
	return ( target->frame_flags & MGS00_COL_FRAME_TARGET_REJECT ) == 0 ;
}

void MGS00_PlayerDetachWithOffset( MGS00_PLAYER *player,
	FVECTOR *offset )
{
	CAM_AttachSetOffsetDefault( &player->attach0,
		&player->character.worldMatrix, offset,
		player->character.collisionDamage.handle ) ;
	CAM_AttachResetBinding( &player->attach0 ) ;
	player->attach0.state = 0 ;
	player->character.flags &= ~MGS00_CHAR_CAMERA_ATTACHED ;
	player->stateFlags &=
		~( ( u_long )MGS00_PLAYER_ATTACH_FLAG_MASK ) ;
}

void MGS00_PlayerDetach( MGS00_PLAYER *player )
{
	CAM_AttachInitMatrix( &player->attach0,
		&player->character.worldMatrix ) ;
	CAM_AttachResetBinding( &player->attach0 ) ;
	player->attach0.state = 0 ;
	player->character.flags &= ~MGS00_CHAR_CAMERA_ATTACHED ;
	player->stateFlags &=
		~( ( u_long )MGS00_PLAYER_ATTACH_FLAG_MASK ) ;
}

void MGS00_InterpolateScreenTransition( FVECTOR *target0, FVECTOR *target1,
	FVECTOR const *start0, FVECTOR const *start1,
	float rate )
{
	target0->vx = ( target0->vx - start0->vx ) * rate + start0->vx ;
	target0->vy = ( target0->vy - start0->vy ) * rate + start0->vy ;
	target0->vz = ( target0->vz - start0->vz ) * rate + start0->vz ;

	target1->vx = ( target1->vx - start1->vx ) * rate + start1->vx ;
	target1->vy = ( target1->vy - start1->vy ) * rate + start1->vy ;
	target1->vz = ( target1->vz - start1->vz ) * rate + start1->vz ;
	target1->vw = ( target1->vw - start1->vw ) * rate + start1->vw ;
}

void MGS00_SetScreenTransition( FVECTOR const *target0,
	FVECTOR const *target1, int duration )
{
	MGS00_FrameFeedbackSetTransition( target0, target1, duration ) ;
	if( GS_Environment( "GS_TRACE_SCREEN_EFFECTS" ) != NULL ){
		fprintf( stderr, "[screen-transition] frame=%u duration=%d "
			"subtract=%g,%g,%g add=%g,%g,%g,%g mode=%u action=%d reset=%d\n",
			ACT_FrameCount, duration, target0->vx, target0->vy, target0->vz,
			target1->vx, target1->vy, target1->vz, target1->vw,
			MGS00_PlayerWork != NULL ? MGS00_PlayerWork->combat.form : 0,
			MGS00_PlayerWork != NULL ? MGS00_PlayerWork->character.currentAction : -1,
			MGS00_PlayerWork != NULL ? MGS00_PlayerWork->timerReset : -1 ) ;
	}
}

void MGS00_PlayerTimerConstruct( MGS00_PLAYER_TIMER *timer )
{
	ACT_InitNodeBase( &timer->actor ) ;
	timer->duration = 0 ;
	timer->actor.vtable = &MGS00_PlayerTimerMethodTable ;
	timer->state = 0 ;
	timer->time = 0 ;
	MGS00_PlayerTimer = NULL ;
}

void MGS00_PlayerTimerDestruct( MGS00_PLAYER_TIMER *timer,
	u_long flags )
{
	timer->actor.vtable = &MGS00_PlayerTimerMethodTable ;
	MGS00_PlayerTimer = NULL ;
	ACT_ReleaseNode( &timer->actor, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		if( ( timer->actor.flags & ACT_NODE_STATIC ) == 0 ){
			MEM_Free( timer ) ;
		}
	}
}

void MGS00_PlayerTimerUpdate( MGS00_PLAYER_TIMER *timer )
{
	FVECTOR	start ;
	FVECTOR	target ;

	if( MGS00_PlayerWork->timerReset > 0 ){
		timer->state = MGS00_PLAYER_TIMER_IDLE ;
	}

	switch( timer->state ){
	case MGS00_PLAYER_TIMER_IDLE:
		return ;

	case MGS00_PLAYER_TIMER_WAIT:
		if( timer->time < timer->duration ){
			timer->time += MGS00_PLAYER_TIMER_STEP ;
			return ;
		}
		start.vx = 0.0F ;
		start.vy = 0.0F ;
		start.vz = 0.0F ;
		start.vw = 1.0F ;
		target.vx = 128.0F ;
		target.vy = 128.0F ;
		target.vz = 128.0F ;
		target.vw = 8.0F ;
		MGS00_SetScreenTransition( &start, &target,
			MGS00_PLAYER_TIMER_EFFECT_TIME ) ;
		timer->duration = MGS00_PLAYER_TIMER_HOLD_TIME ;
		timer->state = MGS00_PLAYER_TIMER_EFFECT ;
		timer->time = 0 ;
		return ;

	case MGS00_PLAYER_TIMER_EFFECT:
		if( ( u_int )( timer->time - MGS00_PLAYER_TIMER_RECOVER_TIME ) <
			MGS00_PLAYER_TIMER_STEP ){
			SD_PlayWithVolume( MGS00_PLAYER_TIMER_SOUND_ID, 0,
				MGS00_PLAYER_TIMER_SOUND_HOLD ) ;
		}
		if( timer->time < timer->duration ){
			timer->time += MGS00_PLAYER_TIMER_STEP ;
			return ;
		}
		timer->duration = MGS00_PLAYER_TIMER_RECOVER_TIME ;
		timer->state = MGS00_PLAYER_TIMER_RECOVER ;
		timer->time = 0 ;
		SD_PlayWithVolume( MGS00_PLAYER_TIMER_SOUND_ID, 0,
			MGS00_PLAYER_TIMER_SOUND_RECOVER ) ;
		return ;

	default:
		if( timer->time < timer->duration ){
			timer->time += MGS00_PLAYER_TIMER_STEP ;
		}else{
			timer->time = 0 ;
			timer->state = MGS00_PLAYER_TIMER_IDLE ;
		}
		return ;
	}
}

u_long MGS00_PlayerTimerCreate( void )
{
	MGS00_PLAYER_TIMER	*timer ;
	u_long			handle ;

	timer = ( MGS00_PLAYER_TIMER * )MEM_Alloc( sizeof( MGS00_PLAYER_TIMER ),
		2, 16 ) ;
	if( timer != NULL ){
		MGS00_PlayerTimerConstruct( timer ) ;
	}

	handle = 0 ;
	if( timer != NULL ){
		handle = ACT_CreateNode( timer, 4, 0x80, 0 ) ;
		if( handle == 0 ){
			ACT_DestroyNode( &timer->actor ) ;
		}
	}
	MGS00_PlayerTimer = ( MGS00_PLAYER_TIMER * )ACT_ResolveHandle( handle ) ;
	return handle ;
}

static void player_identity_matrix( FMATRIX *matrix )
{
	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ;
	matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ;
	matrix->m[ 3 ][ 3 ] = 1.0F ;
}

void MGS00_PlayerAttackHit( void *owner, COL_OBJ *self,
	COL_OBJ *other )
{
	( void )owner ;
	( void )self ;
	( void )other ;
}

void MGS00_PlayerCollisionHit( COL_OBJ *self,
	COL_OBJ *other )
{
	MGS00_PLAYER	*player ;

	player = ( MGS00_PLAYER * )ACT_ResolveHandle( self->self_handle ) ;
	if( player == NULL ) return ;
	if( other->kind != 6 ) return ;
	if( player->stateFlags & 0x4001 ) return ;
	if( self->frame_flags & 2 ) return ;
	if( COL_TryLinkHitTargets( self, other ) != 0 ){
		DBG_Printf( "PLAYER: grabbed~ (%d)\n",
			ACT_TimerFrameCount ) ;
	}
}

void MGS00_PlayerBodyCollision( COL_OBJ *self,
	COL_OBJ *other )
{
	MGS00_DAMAGE_STATE	*damage ;
	MGS00_PLAYER		*player ;

	COL_NativeTraceCallback( "player-body", self, other ) ;
	player = ( MGS00_PLAYER * )ACT_ResolveHandle( self->self_handle ) ;
	if( player == NULL ){
		COL_NativeTraceCallbackResult( "player-body-reject-player", self, other ) ;
		return ;
	}
	damage = other->damageState ;
	if( damage == NULL ){
		COL_NativeTraceCallbackResult( "player-body-reject-damage", self, other ) ;
		return ;
	}
	if( player->targetCollision == other &&
		damage->current > 0 ){
		player->character.flags |= MGS00_CHAR_TARGET_CONTACT ;
	}
	COL_SetOneShotFlag( self ) ;
	COL_NativeTraceCallbackResult( "player-body-oneshot", self, other ) ;
}

void MGS00_PlayerSensorCollision( COL_OBJ *self,
	COL_OBJ *other )
{
	MGS00_PLAYER	*player ;
	FVECTOR		push ;
	FVECTOR		*translation ;

	COL_NativeTraceCallback( "player-sensor", self, other ) ;
	player = ( MGS00_PLAYER * )ACT_ResolveHandle( other->self_handle ) ;
	if( player == NULL ){
		COL_NativeTraceCallbackResult( "player-sensor-reject-player", self, other ) ;
		return ;
	}
	if( self->kind != 1 ){
		COL_NativeTraceCallbackResult( "player-sensor-reject-kind", self, other ) ;
		return ;
	}
	COL_ResolveShapePair( -0.5F, other, &push, self, 1 ) ;
	translation = &player->character.worldMatrix.row[ 3 ] ;
	translation->vx += push.vx ;
	translation->vy += push.vy ;
	translation->vz += push.vz ;
	translation->vw += push.vw ;
	COL_NativeTraceCallbackResult( "player-sensor-push", self, other ) ;
}

void MGS00_PlayerDamageCollision( COL_OBJ *self,
	COL_OBJ *other )
{
	MGS00_PLAYER	*player ;
	COL_OBJ		*pending ;
	int		select ;

	COL_NativeTraceCallback( "player-damage", self, other ) ;
	player = ( MGS00_PLAYER * )ACT_ResolveHandle( other->self_handle ) ;
	if( player == NULL ){
		COL_NativeTraceCallbackResult( "player-damage-reject-player", self, other ) ;
		return ;
	}
	if( player->stateFlags & 0x0001000000000001ULL ){
		COL_NativeTraceCallbackResult( "player-damage-reject-status", self, other ) ;
		return ;
	}
	if( player->damage.base.state.flags & MGS00_DAMAGE_HIT_SUPPRESSED ){
		COL_NativeTraceCallbackResult( "player-damage-reject-flags", self, other ) ;
		return ;
	}
	COL_SetOneShotFlag( other ) ;
	if( self->kind != 0 ){
		COL_NativeTraceCallbackResult( "player-damage-reject-kind", self, other ) ;
		return ;
	}

	player->character.flags |= MGS00_CHAR_DAMAGE_LATCHED ;
	pending = player->pendingCollision ;
	if( pending == NULL ){
		player->pendingCollision = self ;
		COL_NativeTraceCallbackResult( "player-damage-latched-new", self, other ) ;
		return ;
	}
	select = 0 ;
	if( self->attackSubAttributes & 1 ){
		if( ( pending->attackSubAttributes & 1 ) == 0 ){
			select = 1 ;
		}else if( pending->priority < self->priority ){
			select = 1 ;
		}
	}else if( pending->priority < self->priority ){
		select = 1 ;
	}
	if( select ){
		player->pendingCollision = self ;
	}
	COL_NativeTraceCallbackResult( select != 0 ?
		"player-damage-latched-replace" : "player-damage-retained", self, other ) ;
}

void MGS00_PlayerDamageAccumulate( MGS00_PLAYER_DAMAGE *damage,
	int amount )
{
	if( damage->level < MGS00_PLAYER_DAMAGE_LEVEL_COUNT ){
		damage->threshold += amount ;
		if( damage->threshold >= damage->levelValue ){
			damage->base.state.flags |= 2 ;
		}
	}
}

static void player_stop_state_sound( MGS00_PLAYER *player )
{
	if( player->actionSoundHandle != 0 ){
		SD_Stop( player->actionSoundHandle ) ;
		player->actionSoundHandle = 0 ;
	}
}

long MGS00_PlayerEffectDispatch( int operation, MGS00_PLAYER *player,
	FX_OBJTAG const *arg2, void const *arg3, void const *arg4,
	void const *arg5 )
{
	COL_OBJ const *collision ;
	COL_HIT_PAYLOAD const *payload ;
	FX_OBJTAG const *source ;
	FVECTOR		axisAngle ;
	FVECTOR		basis ;
	FVECTOR		direction ;
	FVECTOR		hitPosition ;
	FMATRIX		rotation ;
	u_long64	handle ;
	u_long64	tag ;
	u_int		texture ;
	float		lengthSq ;
	float		inverse ;
	int		emitted ;
	int		particleCount ;
	int		spawnParticles ;

	if( ( u_int )( operation - 1 ) >= 7 ) return 0 ;

	switch( operation ){
	case 1:
		collision = arg3 ;
		tag = collision->effectTag ;
		if( player->crossTag == tag ){
			DBG_Printf( "PLAYER : hit an enemy that is in a cross!!\n" ) ;
			player->crossCount = 0 ;
			player->crossTime = 0 ;
			player->crossTag = 0 ;
		}
		DBG_Printf( "dealt damage (%d)\n",
			ACT_TimerFrameCount ) ;

		spawnParticles = 1 ;
		if( arg5 != NULL && *( int const * )arg5 == 16 ){
			spawnParticles = 0 ;
		}
		basis = arg4 == NULL ?
			player->character.worldMatrix.row[ 2 ] :
			MT_LoadVector( arg4 ) ;
		if( spawnParticles ){
			particleCount = ( int )( ( MGS00_PlayerFxRandom() >> 16 ) % 3 ) + 1 ;
			if( particleCount != 0 ){
				emitted = 0 ;
				do {
					axisAngle.vx = MGS00_PlayerFxRandomSigned() ;
					axisAngle.vy = MGS00_PlayerFxRandomSigned() ;
					axisAngle.vz = MGS00_PlayerFxRandomSigned() ;
					if( MGS00_PlayerFxVectorIsZero( &axisAngle ) ){
						axisAngle.vz = 1.0F ;
					}
					lengthSq = axisAngle.vx * axisAngle.vx +
						axisAngle.vy * axisAngle.vy +
						axisAngle.vz * axisAngle.vz ;
					if( lengthSq > MGS00_PLAYER_FX_EPSILON_SQ ){
						inverse = 1.0F / sqrtf( lengthSq ) ;
						axisAngle.vx *= inverse ;
						axisAngle.vy *= inverse ;
						axisAngle.vz *= inverse ;
					}
					axisAngle.vw = MGS00_PlayerFxRandomSigned() *
						MGS00_PLAYER_EFFECT_RANDOM_ANGLE ;
					MGS00_QuatSetValue( &axisAngle, &axisAngle ) ;
					MT_QuatNormalize( &axisAngle, &axisAngle ) ;
					MT_QuatToMatrix( &rotation, &axisAngle ) ;
					MGS00_PlayerFxTransformDirection( &direction, &rotation,
						&basis ) ;
					if( MGS00_PlayerFxVectorIsZero( &direction ) ){
						direction.vx =
							player->character.worldMatrix.m[ 2 ][ 0 ] *
							MGS00_PLAYER_EFFECT_DIRECTION_SCALE ;
						direction.vy =
							player->character.worldMatrix.m[ 2 ][ 1 ] *
							MGS00_PLAYER_EFFECT_DIRECTION_SCALE ;
						direction.vz =
							player->character.worldMatrix.m[ 2 ][ 2 ] *
							MGS00_PLAYER_EFFECT_DIRECTION_SCALE ;
						direction.vw =
							player->character.worldMatrix.m[ 2 ][ 3 ] *
							MGS00_PLAYER_EFFECT_DIRECTION_SCALE ;
					}
					texture = STR_Strcode( ( u_char const * )"blood_17_alp" ) ;
					MGS00_BloodWaveCreate(
						MGS00_PLAYER_EFFECT_PARTICLE_SCALE,
						&collision->xform.row[ 3 ],
						&direction,
						MGS00_PLAYER_EFFECT_PARTICLE_COUNT,
						MGS00_PLAYER_EFFECT_PARTICLE_COLOR, texture ) ;
					emitted++ ;
					particleCount = ( int )(
						( MGS00_PlayerFxRandom() >> 16 ) % 3 ) + 1 ;
				} while( emitted < particleCount ) ;
			}
		}

		direction.vx = collision->xform.m[ 3 ][ 0 ] -
			player->character.worldMatrix.m[ 3 ][ 0 ] ;
		direction.vy = collision->xform.m[ 3 ][ 1 ] -
			player->character.worldMatrix.m[ 3 ][ 1 ] ;
		direction.vz = collision->xform.m[ 3 ][ 2 ] -
			player->character.worldMatrix.m[ 3 ][ 2 ] ;
		if( !MGS00_PlayerFxVectorIsZero( &direction ) ){
			lengthSq = direction.vx * direction.vx +
				direction.vy * direction.vy +
				direction.vz * direction.vz ;
			if( lengthSq > MGS00_PLAYER_FX_EPSILON_SQ ){
				inverse = 1.0F / sqrtf( lengthSq ) ;
				direction.vx *= inverse ;
				direction.vy *= inverse ;
				direction.vz *= inverse ;
			}
			hitPosition.vx = direction.vx *
				MGS00_PLAYER_EFFECT_DIRECTION_SCALE +
				player->character.worldMatrix.m[ 3 ][ 0 ] ;
			hitPosition.vy = direction.vy *
				MGS00_PLAYER_EFFECT_DIRECTION_SCALE +
				player->character.worldMatrix.m[ 3 ][ 1 ] ;
			hitPosition.vz = direction.vz *
				MGS00_PLAYER_EFFECT_DIRECTION_SCALE +
				player->character.worldMatrix.m[ 3 ][ 2 ] ;
			hitPosition.vx += MGS00_PlayerFxRandomSigned() *
				MGS00_PLAYER_EFFECT_RANDOM_XZ ;
			hitPosition.vy += MGS00_PlayerFxRandomSigned() *
				MGS00_PLAYER_EFFECT_RANDOM_Y ;
			hitPosition.vz += MGS00_PlayerFxRandomSigned() *
				MGS00_PLAYER_EFFECT_RANDOM_XZ ;
			ACT_SignalActor( player->oozeBlood[
				player->bladeVariant == 0 ? 0 : 1 ], 1,
				ACT_SignalData( &hitPosition ) ) ;
		}
		player->character.flags |= MGS00_CHAR_ATTACK_CONNECTED ;
		MGS00_PlayerDamageAccumulate( &MGS00_PlayerWork->damage, 10 ) ;
		if( GS_Environment( "GS_TRACE_ATROCIOUS" ) != NULL ){
			fprintf( stderr, "[atrocious] contact frame=%u player=%p "
				"flags=%08x meter=%d mode=%u action=%d pending=%d\n",
				ACT_FrameCount, ( void * )player, player->character.flags,
				( int )player->wolfMeter, player->combat.form,
				player->character.currentAction,
				player->character.actionPending ) ;
		}
		player_stop_state_sound( player ) ;
		break ;

	case 2:
		DBG_Printf( "killed it (%d)\n",
			ACT_TimerFrameCount ) ;
		break ;

	case 3:
		DBG_Printf( "broke guard (%d)\n",
			ACT_TimerFrameCount ) ;
		break ;

	case 4:
		DBG_Printf( "tore it apart (%d)\n",
			ACT_TimerFrameCount ) ;
		player->stateFlags |= 0x04000000 ;
		break ;

	case 5:
		DBG_Printf( "was guarded (%d)\n",
			ACT_TimerFrameCount ) ;
		break ;

	case 6:
		break ;

	case 7:
		if( player->damage.base.state.eventFlags & 2 ) break ;
		DBG_Printf( "PLAYER: received 'become normal cross' message (%d)\n",
			ACT_TimerFrameCount ) ;
		player->damage.base.state.eventFlags |= 2 ;
		payload = arg3 ;
		source = arg2 ;
		player->hitResponse = *payload ;
		handle = source->tag ;
		if( player->crossTag != handle ){
			player->crossCount = 0 ;
			player->crossTime = 0 ;
			player->crossTag = 0 ;
		}
		if( player->crossTag == 0 ){
			player->combat.comboCount = 0 ;
			player->chainPower = 500.0F ;
			player->combat.comboTime = 0 ;
			player->chainPowerTime = 0.0F ;
			player->crossTag = handle ;
		}
		player->hitSourcePosition = payload->point ;
		player->hitContactPoint = payload->source ;
		player->character.flags |= MGS00_CHAR_CROSS_CONTACT ;
		break ;
	}
	return 0 ;
}

u_long MGS00_NewPlayer( void )
{
	MGS00_PLAYER	*player ;
	u_long		handle ;

	player = ( MGS00_PLAYER * )MEM_Alloc( sizeof( MGS00_PLAYER ), 2, 16 ) ;
	if( player != NULL ){
		MGS00_PlayerConstruct( player ) ;
	}

	handle = 0 ;
	if( player != NULL ){
		handle = ACT_CreateNode( player, 4, 96, 0 ) ;
		if( handle == 0 ){
			ACT_DestroyNode( &player->character.actor ) ;
			return 0 ;
		}
		if( MGS00_PlayerInit( player ) < 0 ){
			ACT_DestroyNode( &player->character.actor ) ;
			handle = 0 ;
		}
	}
	return handle ;
}

int MGS00_ConfigurePlayerStatus( void )
{
	MGS00_PLAYER		*player ;
	MGS00_PLAYER_DAMAGE	*damage ;
	u_int			id ;
	int			level ;
	int			current ;
	int			maximum ;
	float			attackDamage ;
	float			defense ;

	player = MGS00_PlayerWork ;
	damage = &player->damage ;
	if( GCL_GetOption( 's' ) != NULL ){
		id = damage->base.state.id ;
		level = GCL_GetNextInt() ;
		current = GCL_GetNextInt() ;
		maximum = GCL_GetNextInt() ;
		attackDamage = ( float )GCL_GetNextInt() ;
		defense = ( float )GCL_GetNextInt() ;
		if( player->bladeVariant != 0 || level < 1 ||
		    level > MGS00_PLAYER_DAMAGE_LEVEL_COUNT ) return -1 ;
		MGS00_PlayerDamageInit( attackDamage, defense, damage, id, 1, 1,
			level, current, maximum,
			MGS00_PlayerDamageModes, 0, 0, MGS00_PlayerDamageLevels,
			-1 ) ;
		player->character.collisionDamage.damageState = &damage->base.state ;
		damage->base.collision = &player->character.collisionDamage ;
	}
	return 1 ;
}

void MGS00_PlayerConstruct( MGS00_PLAYER *player )
{
	int	i ;

	MGS00_CharacterConstruct( &player->character ) ;
	player->character.actor.vtable = &MGS00_PlayerMethodTable.actor ;
	MGS00_PlayerDamageConstruct( &player->damage ) ;
	MGS00_PlayerModelSetConstruct( &player->modelSet ) ;
	MGS00_PlayerCollisionConstruct( &player->collision ) ;
	CAM_AttachCreate( &player->attach0 ) ;
	CAM_AttachCreate( &player->attach1 ) ;

	player->stateFlags = 0 ;
	player->bodyModel = NULL ;
	player->wolfModel = NULL ;
	player->bladeModel[ 0 ] = NULL ;
	player->bladeModel[ 1 ] = NULL ;
	player->bladeVariant = -1 ;
	memset( &player->combat, 0, sizeof( player->combat ) ) ;
	player->enabledControlMask = 0 ;
	player->activeControlMask = 0 ;

	player->dashDirection.vx = 0.0F ;
	player->dashDirection.vy = 0.0F ;
	player->dashDirection.vz = 0.0F ;
	player->dashDirection.vw = 1.0F ;
	player->steerEnabled = 1 ;
	player->faceTarget = 1 ;
	player->stateda8 = 0 ;
	player->shadow = 0 ;
	player->shadowFlags = 0 ;
	player->bladeEffect[ 0 ] = 0 ;
	player->bladeEffect[ 1 ] = 0 ;
	player->bladeEffectSource[ 0 ] = 0.0F ;
	player->bladeEffectSource[ 1 ] = 0.0F ;
	for( i = 0 ; i < 4 ; i++ ){
		player->effectHandle[ i ] = 0 ;
	}
	player->effectSource[ 0 ] = 0.0F ;
	player->effectSource[ 1 ] = 0.0F ;
	player->oozeBlood[ 0 ] = 0 ;
	player->oozeBlood[ 1 ] = 0 ;
	player->hem = 0 ;
	player->effectColor = 0x00ffffff ;
	player->effectSignal[ 0 ] = 0 ;
	player->effectSignal[ 1 ] = 0 ;
	player->pendingCollision = NULL ;
	player->knockbackOrigin.vx = 0.0F ;
	player->knockbackOrigin.vy = 0.0F ;
	player->knockbackOrigin.vz = 0.0F ;
	player->knockbackOrigin.vw = 1.0F ;
	player->incomingDamage = 0 ;
	player->attackTargetHandle = 0 ;
	player_identity_matrix( &player->attackTargetMatrix ) ;
	player->attackTargetPoint.vx = 0.0F ;
	player->attackTargetPoint.vy = 0.0F ;
	player->attackTargetPoint.vz = 0.0F ;
	player->attackTargetPoint.vw = 1.0F ;
	player->attackTargetDirection.vx = 0.0F ;
	player->attackTargetDirection.vy = 0.0F ;
	player->attackTargetDirection.vz = 0.0F ;
	player->attackTargetDirection.vw = 1.0F ;
	player->attackTargetDistance = 0.0F ;
	player_identity_matrix( &player->chainTargetMatrix ) ;

	player->targetCollision = NULL ;
	player->candidateCollision = NULL ;
	player->chainTargetHandle = 0 ;
	player->chainTargetDistance = 0 ;
	player->distanceLimit = 100000000.0F ;
	player->heightLimit = 10000.0F ;
	player->chainAttached = 0 ;
	player->timeLimit = 3000 ;
	player->chainHoldTime = 0 ;
	player->chainSwitchTime = 0 ;
	player->chainCandidateCountA = 0 ;
	player->chainCandidateCountB = 0 ;
	player->timerReset = 0 ;
	player->wolfTime = 0 ;
	player->wolfMeter = 0 ;
	player->triggerCharge = 0 ;
	player->triggerCooldown = 0 ;
	player->chainFade = 0.0F ;
	player->chargeVelocity.vx = 0.0F ;
	player->chargeVelocity.vy = 0.0F ;
	player->chargeVelocity.vz = 0.0F ;
	player->chargeVelocity.vw = 1.0F ;
	player->vibrationMotor[ 0 ] = 0 ;
	player->vibrationMotor[ 1 ] = 0 ;
	player->vibrationTime[ 0 ] = 0 ;
	player->vibrationTime[ 1 ] = 0 ;
	player->actionSoundHandle = 0 ;
	player->chainInputMode = 0 ;
	memset( &player->inputState, 0, sizeof( player->inputState ) ) ;
	player->chainPower = 0.0F ;
	player->chainPowerTime = 0.0F ;
	player->chainIdleTime = 0.0F ;

	player_identity_matrix( &player->attachMatrix ) ;
	player->attachAngle = 0 ;
	player->attachGroup = 0 ;
	player->crossCount = 0 ;
	player->crossTime = 0 ;
	player->crossTag = 0 ;
	player->hitSourcePosition.vx = 0.0F ;
	player->hitSourcePosition.vy = 0.0F ;
	player->hitSourcePosition.vz = 0.0F ;
	player->hitSourcePosition.vw = 1.0F ;
	player->hitContactPoint.vx = 0.0F ;
	player->hitContactPoint.vy = 0.0F ;
	player->hitContactPoint.vz = 0.0F ;
	player->hitContactPoint.vw = 1.0F ;
	player->hitResponse.point.vx = 0.0F ;
	player->hitResponse.point.vy = 0.0F ;
	player->hitResponse.point.vz = 0.0F ;
	player->hitResponse.point.vw = 1.0F ;
	player->hitResponse.source.vx = 0.0F ;
	player->hitResponse.source.vy = 0.0F ;
	player->hitResponse.source.vz = 0.0F ;
	player->hitResponse.source.vw = 1.0F ;
	player->hitResponse.collision = 0 ;
	player->hitResponse.sourceFlags = 0x02000000 ;
	player->hitResponse.hitFlags = 0 ;
	for( i = 0 ; i < 5 ; i++ ){
		player->menuPrims[ i ] = NULL ;
	}
}

int MGS00_PlayerInit( MGS00_PLAYER *player )
{
	MGS00_CHARACTER_CONFIG const	*config ;
	MGS00_ATTACK_VOLUME	*attack ;
	STG_EFG_RANGE const	*range ;
	FVECTOR			position ;
	FVECTOR			rotation ;
	FVECTOR			effectOffset[ 2 ] ;
	FVECTOR			bladeAttachment[ 3 ] ;
	FMATRIX			*matrix ;
	u_long64		serial ;
	u_long64		damageTag ;
	u_long64		effectTag ;
	u_long			handle ;
	u_int			modelId ;
	u_int			extraModelId ;
	u_int			motionId ;
	u_int			key ;
	u_int			nameHash ;
	int			motionNo ;
	int			motionMode ;

	player_install_action_tables() ;
	modelId = 0 ;
	extraModelId = 0 ;
	motionId = 0 ;
	motionNo = 0 ;
	motionMode = 0 ;
	nameHash = ( u_int )hash_call_arg ;
	if( GCL_GetOption( 'm' ) != NULL ){
		modelId = ( u_int )GCL_GetNextInt() ;
		extraModelId = ( u_int )GCL_GetNextInt() ;
		motionId = ( u_int )GCL_GetNextInt() ;
	}
	if( GCL_GetOption( 'o' ) != NULL ){
		motionNo = GCL_GetNextInt() ;
		motionMode = GCL_GetNextInt() ;
	}
	rotation.vx = 0.0F ;
	rotation.vy = 0.0F ;
	rotation.vz = 0.0F ;
	rotation.vw = 1.0F ;
	if( GCL_GetOption( 'p' ) != NULL ){
		MGS00_PlayerReadVector( &position ) ;
	}
	if( GCL_GetOption( 'd' ) != NULL ){
		rotation.vy = ( float )GCL_GetNextInt() * 0.017453292F ;
	}

	MGS00_PlayerDamageInit( 20.0F, 20.0F, &player->damage,
		nameHash, 1, 1, 1, 1000, 1000,
		MGS00_PlayerDamageModes, 0, 0, MGS00_PlayerDamageLevels, -1 ) ;
	player->damage.base.collision = &player->character.collisionDamage ;

	config = &PlayerCharacterConfig ;
	MGS00_CharacterInitCommon( &player->character,
		&player->damage.base.state, 0, modelId, motionId,
		&position, &rotation, config,
		MGS00_PlayerBaseActionTable,
		2, 1 ) ;
	FX_ObjTagInit( &player->character.fxTag,
		player->character.actor.handle,
		&player->character.worldMatrix,
		&player->character.worldMatrix.row[ 3 ],
		&player->damage, 0, 1 ) ;
	player->character.fxTag.handler = player_effect_callback ;
	if( motionNo > 0 ){
		MGS00_CharacterConfigureMotion( &player->character,
			motionNo, 1, 1, 0, motionMode, -1 ) ;
	}

	player->bodyModel = player->character.model ;
	key = FS_RESID_KEY( FS_RESID_MODEL_A, extraModelId ) ;
	player->wolfModel = AN_CreateModel(
		AN_GetModelResource( key ), 0 ) ;
	AN_SetFrame( player->wolfModel, 0 ) ;
	player->wolfModel->local.m[ 3 ][ 0 ] = 0.0F ;
	player->wolfModel->local.m[ 3 ][ 1 ] = 0.0F ;
	player->wolfModel->local.m[ 3 ][ 2 ] = 0.0F ;
	player->wolfModel->local.m[ 3 ][ 3 ] = 1.0F ;
	AN_UpdateJointMatrices( player->wolfModel ) ;
	DG_SetLightMatrix( player->wolfModel,
		&player->character.lightMatrices[ 0 ] ) ;
	STG_EfgGetVector( &player->character.efgVector, extraModelId ) ;
	player->wolfModel->createFlags |= DG_EVMOBJ_INVISIBLE ;
	AN_EnableJoint( player->bodyModel, STR_Strcode(
		( u_char const * )"MESH_02_innerholla" ) ) ;
	AN_EnableJoint( player->wolfModel, STR_Strcode(
		( u_char const * )"MESH_03_hair" ) ) ;
	range = STG_EfgGetRange( extraModelId ) ;
	player->wolfModel->efgRange = range ;
	player->damage.base.state.maximum = 1000 ;
	player->damage.base.state.current = 1000 ;

	MGS00_CharacterInitRig( &player->character,
		PlayerRigJoints, 0 ) ;
	player->enabledControlMask |= 0x00007fff ;
	player->control.entries = player_control_entries ;
	memset( player->control.state, 0, sizeof( player->control.state ) ) ;
	player->control.selectedIndex = -1 ;
	player->control.bitIndex = -1 ;
	player->control.selectedFlags = 0 ;
	player->control.owner = player ;
	player->character.act =
		MGS00_PlayerGroundCallback ;
	MGS00_CharacterSetAction( &player->character, MGS00_PLAYER_ACTION_GROUND, 1 ) ;

	serial = COL_NextSerial() ;
	MGS00_CharacterInitCollision( config->damageRadius,
		config->bodyRadius, config->collisionDuration,
		&player->character, &player->character.worldMatrix,
		serial, 0, nameHash, 1, 1, 25, 0,
		config->hitCount, MGS00_PlayerBodyCollision,
		MGS00_PlayerSensorCollision, MGS00_PlayerDamageCollision,
		0x80, ( u_int )-1, 0 ) ;
	if( !COL_ZoneAllocate( &player->character.collisionDamage ) ) return -1 ;
	COL_AllocHitHistory( &player->character.collisionDamage ) ;
	COL_ZoneConfigure( 0.3F,
		player->character.collisionDamage.shape_extra,
		&player->character.worldMatrix, 0,
		PlayerZoneRadii ) ;

	player->attackVolume[ 0 ] = NULL ;
	player->attackVolume[ 1 ] = NULL ;
	handle = MGS00_AttackVolumeCreate( 10.0F, 300.0F, NULL, NULL, 1,
		serial, player->character.actor.handle, 0, 1, 2, 1,
		MGS00_PlayerAttackHit, NULL,
		nameHash ) ;
	if( handle != 0 ){
		ACT_AddChildActor( player->character.actor.handle, handle ) ;
		attack = ( MGS00_ATTACK_VOLUME * )ACT_ResolveHandle( handle ) ;
		player->attackVolume[ 0 ] = attack ;
		damageTag = player->character.collisionDamage.handle ;
		attack->collision.damageTag = damageTag ;
		if( attack->source != NULL ){
			attack->source->damageTag = damageTag ;
		}
		attack->collision.priority = 0xb4 ;
	}
	handle = MGS00_AttackVolumeCreate( 10.0F, 300.0F, NULL, NULL, 1,
		serial, player->character.actor.handle, 0, 1, 2, 1,
		MGS00_PlayerAttackHit, NULL,
		nameHash ) ;
	if( handle != 0 ){
		ACT_AddChildActor( player->character.actor.handle, handle ) ;
		attack = ( MGS00_ATTACK_VOLUME * )ACT_ResolveHandle( handle ) ;
		player->attackVolume[ 1 ] = attack ;
		damageTag = player->character.collisionDamage.handle ;
		attack->collision.damageTag = damageTag ;
		if( attack->source != NULL ){
			attack->source->damageTag = damageTag ;
		}
		attack->collision.priority = 0xb4 ;
	}

	MGS00_PlayerCollisionInit( &player->collision, NULL, serial,
		player->character.actor.handle, 0, 0, 6, 1, 24,
		MGS00_PlayerCollisionHit, 0xb9, nameHash, 0 ) ;
	damageTag = player->character.collisionDamage.handle ;
	player->collision.object.damageTag = damageTag ;
	COL_ExchangeHitTarget( &player->collision.object,
		player->attach0.handle ) ;
	player->collision.object.link_flags &= ~2 ;
	player->collision.object.link_flags |= 8 ;

	effectTag = player->character.fxTag.tag ;
	player->character.collisionDamage.effectTag = effectTag ;
	player->character.collisionBody.effectTag = effectTag ;
	player->character.collisionSensor.effectTag = effectTag ;
	if( player->attackVolume[ 0 ] != NULL ){
		attack = player->attackVolume[ 0 ] ;
		attack->collision.effectTag = effectTag ;
		if( attack->source != NULL ){
			attack->source->effectTag = effectTag ;
		}
	}
	if( player->attackVolume[ 1 ] != NULL ){
		attack = player->attackVolume[ 1 ] ;
		attack->collision.effectTag = effectTag ;
		if( attack->source != NULL ){
			attack->source->effectTag = effectTag ;
		}
	}
	player->collision.object.effectTag = effectTag ;

	if( GCL_GetOption( 'e' ) != NULL ){
		player->bladeModel[ 0 ] = NULL ;
		player->bladeModel[ 1 ] = NULL ;
		if( MGS00_PlayerInitBladeModels( player, GCL_GetNextInt() ) < 0 ){
			return -1 ;
		}
	}
	MGS00_PlayerModelSetInit( &player->modelSet, player,
		STR_Strcode( ( u_char const * )"enoki" ),
		STR_Strcode( ( u_char const * )"player_wp" ) ) ;
	player->character.playerChain = MGS00_PlayerChainCreate( player ) ;

	player_register( player ) ;

	player->shadowFlags = 50 ;
	player->shadow = MGS00_PlayerShadowCreate( 1.0F, player->bodyModel,
		player->character.motion, &player->shadowFlags ) ;
	if( player->shadow != 0 ){
		ACT_AddChildActor( player->character.actor.handle, player->shadow ) ;
	}
	handle = MGS00_WavingClothCreate( 1.0F, 0x1234,
		STR_Strcode( ( u_char const * )"ply_hem_skl" ), 11,
		player->bodyModel, 0, NULL, NULL, 0, 0, 1, 0, 0 ) ;
	ACT_AddChildActor( player->character.actor.handle, handle ) ;
	ACT_SignalActor( handle, 0x4006, ACT_SignalNumber( 0 ) ) ;
	ACT_SignalActor( handle, 0x4008,
		ACT_SignalData( player->bodyModel ) ) ;
	ACT_SignalActor( handle, 0x4009, ACT_SignalNumber( 23 ) ) ;
	player->hem = handle ;

	player->oozeBlood[ 0 ] = MGS00_PlayerOozeBloodCreate(
		player->bodyModel, modelId ) ;
	if( player->oozeBlood[ 0 ] != 0 ){
		ACT_AddChildActor( player->character.actor.handle,
			player->oozeBlood[ 0 ] ) ;
		ACT_SignalActor( player->oozeBlood[ 0 ], 0, ACT_SignalNumber( 0 ) ) ;
	}
	player->oozeBlood[ 1 ] = MGS00_PlayerOozeBloodCreate(
		player->wolfModel, extraModelId ) ;
	if( player->oozeBlood[ 1 ] != 0 ){
		ACT_AddChildActor( player->character.actor.handle,
			player->oozeBlood[ 1 ] ) ;
		ACT_SignalActor( player->oozeBlood[ 1 ], 0, ACT_SignalNumber( 0 ) ) ;
	}
	MGS00_PlayerChainRibbonCreatePlayerSet() ;

	handle = MGS00_PlayerTrailCreate( MGS00_PlayerPosition,
		( int * )&player->effectColor, &player->effectSignal[ 0 ],
		1000.0F ) ;
	ACT_AddChildActor( player->character.actor.handle, handle ) ;
	handle = MGS00_PlayerFogCreate( &player->effectSignal[ 1 ] ) ;
	ACT_AddChildActor( player->character.actor.handle, handle ) ;

	memcpy( effectOffset, PlayerEffectOffsets[ 0 ],
		sizeof( effectOffset ) ) ;
	matrix = player->bodyModel == NULL ? NULL :
		&player->bodyModel->worldMats[ 16 ] ;
	player->effectHandle[ 2 ] = MGS00_PlayerBladeEffectCreate( matrix,
		&effectOffset[ 0 ], &effectOffset[ 1 ], 10, 0x40606060,
		&player->effectSource[ 0 ] ) ;
	memcpy( effectOffset, PlayerEffectOffsets[ 1 ],
		sizeof( effectOffset ) ) ;
	matrix = player->bodyModel == NULL ? NULL :
		&player->bodyModel->worldMats[ 20 ] ;
	player->effectHandle[ 3 ] = MGS00_PlayerBladeEffectCreate( matrix,
		&effectOffset[ 0 ], &effectOffset[ 1 ], 10, 0x40606060,
		&player->effectSource[ 1 ] ) ;

	memcpy( bladeAttachment,
		PlayerBladeAttachments[ 0 ],
		sizeof( bladeAttachment ) ) ;
	matrix = player->bodyModel == NULL ? NULL :
		&player->bodyModel->worldMats[ 9 ] ;
	player->effectHandle[ 0 ] = MGS00_PlayerBladeCreate( matrix,
		&bladeAttachment[ 0 ], 0x80101010,
		&player->bladeEffectSource[ 0 ] ) ;
	memcpy( bladeAttachment,
		PlayerBladeAttachments[ 1 ],
		sizeof( bladeAttachment ) ) ;
	matrix = player->bodyModel == NULL ? NULL :
		&player->bodyModel->worldMats[ 14 ] ;
	player->effectHandle[ 1 ] = MGS00_PlayerBladeCreate( matrix,
		&bladeAttachment[ 0 ], 0x80101010,
		&player->bladeEffectSource[ 1 ] ) ;
	MGS00_PlayerEnableEffect( player->effectHandle[ 0 ] ) ;
	MGS00_PlayerEnableEffect( player->effectHandle[ 1 ] ) ;

	MGS00_PlayerTimerCreate() ;
	MGS00_PlayerCopyActions( player,
		MGS00_PlayerInitialActions ) ;
	MGS00_PlayerInitMenu( player ) ;
	return 0 ;
}

void MGS00_PlayerDestruct( MGS00_PLAYER *player,
	u_long flags )
{
	int	i ;

	player->character.actor.vtable = &MGS00_PlayerMethodTable.actor ;
	if( player->character.model == player->bodyModel ||
		player->character.model == player->wolfModel ||
		player->character.model == player->bladeModel[ 0 ] ||
		player->character.model == player->bladeModel[ 1 ] ){
		player->character.model = NULL ;
	}
	if( player->bodyModel != NULL ){
		AN_RefreshFrame( player->bodyModel ) ;
		AN_DestroyModel( player->bodyModel ) ;
	}
	if( player->wolfModel != NULL ){
		AN_RefreshFrame( player->wolfModel ) ;
		AN_DestroyModel( player->wolfModel ) ;
	}
	if( player->bladeModel[ 0 ] != NULL ){
		AN_RefreshFrame( player->bladeModel[ 0 ] ) ;
		AN_DestroyModel( player->bladeModel[ 0 ] ) ;
	}
	if( player->bladeModel[ 1 ] != NULL ){
		AN_RefreshFrame( player->bladeModel[ 1 ] ) ;
		AN_DestroyModel( player->bladeModel[ 1 ] ) ;
	}

	for( i = 0 ; i < 5 ; i++ ){
		if( player->menuPrims[ i ] != NULL ){
			MGS00_MenuPrimDestroy( player->menuPrims[ i ] ) ;
		}
	}

	player_unregister() ;
	CAM_AttachDestroy( &player->attach1, 2 ) ;
	CAM_AttachDestroy( &player->attach0, 2 ) ;
	MGS00_PlayerCollisionDestruct( &player->collision, 2 ) ;
	MGS00_PlayerModelSetDestruct( &player->modelSet, 2 ) ;
	MGS00_PlayerDamageDestruct( &player->damage, 2 ) ;
	MGS00_CharacterDestruct( &player->character, 0 ) ;

	if( flags & ACT_RELEASE_FREEMEM ){
		if( ( player->character.actor.flags & ACT_NODE_STATIC ) == 0 ){
			MEM_Free( player ) ;
		}
	}
}
