#ifndef __MGS00_CHARACTER_COMMON_H__
#define __MGS00_CHARACTER_COMMON_H__

#include "../../include/mgs_type.h"
#include "action_data.h"
#include "motion.h"
#include "damage.h"
#include "ground_events.h"
#include "overlay_collision.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libeft/libeft.h"
#include "../../system/libhzx/libhzx.h"

/* MGS00_CHARACTER.flags. MGS00_CharacterFinishFrame() clears the event bits
   marked (frame) at the end of every MGS00_CharacterUpdateBase(); the vertical
   bits are cleared mid-frame by MGS00_CharacterResetFrameFlags() and
   re-asserted by whichever action still wants them. */
#define MGS00_CHAR_FIRST_FRAME		0x00000001	/* (frame) set by InitCommon: snap, do not blend */
#define MGS00_CHAR_ROOT_MOTION_LOCK	0x00000008
#define MGS00_CHAR_AIRBORNE		0x00000020
#define MGS00_CHAR_JUMPING		0x00000040	/* launched itself; pairs with groundBlocked */
#define MGS00_CHAR_KNOCKED_BACK		0x00000080	/* launched by a hit; pairs with groundLockA */
#define MGS00_CHAR_COLLISION_ADJUSTED	0x00000100	/* (frame) */
#define MGS00_CHAR_TARGET_CONTACT	0x00000200	/* (frame) body is touching the locked target */
#define MGS00_CHAR_LOW_GRAVITY		0x00000800	/* gravity x0.15, fall speed floored at -50 */
#define MGS00_CHAR_CROSS_CONTACT	0x00001000	/* (frame) crossTag/hitContactPoint just latched */
#define MGS00_CHAR_ACTION_OVERRIDE	0x00002000
#define MGS00_CHAR_CAMERA_ATTACHED	0x00040000	/* CAM_Attach* binding is live */
#define MGS00_CHAR_DAMAGE_LATCHED	0x00004000	/* (frame) pendingCollision holds a new hit */
#define MGS00_CHAR_WALL_BLOCKED		0x00008000	/* (frame) movement points into the wall plane */
#define MGS00_CHAR_ATTACK_CONNECTED	0x00010000	/* (frame) this character's attack dealt damage */
#define MGS00_CHAR_MODEL_TRANSFORM_LOCK	0x00100000
#define MGS00_CHAR_RADIUS_LOCK		0x00200000
#define MGS00_CHAR_MOTION_TRANSITION	0x00400000
#define MGS00_CHAR_AUX_COLLISION		0x00800000
#define MGS00_CHAR_AUX_BLEND		0x01000000
#define MGS00_CHAR_GROUND_CALLBACK	0x02000000

/* MGS00_CHARACTER.setupFlags, fixed for the life of the character. */
#define MGS00_CHAR_COLLISION_DEBUG	0x00000004
#define MGS00_CHAR_EXTERNAL_CONTROL	0x00000040
#define MGS00_CHAR_NO_MODEL_UPDATE	0x00000002
#define MGS00_CHAR_NO_COLLISION_UPDATE	0x00000008
#define MGS00_CHAR_NO_MOVE_UPDATE	0x00000010

/* MGS00_CHARACTER.rigFlags. */
#define MGS00_CHAR_RIG_ALLOC		0x00000001
#define MGS00_CHAR_RIG_EXPANDED		0x00000002

#define MGS00_INPUT_NONE		0
#define MGS00_INPUT_PAD		1
#define MGS00_INPUT_SCRIPT		2

#define MGS00_ACTION_SPECIAL		0x00000002

typedef struct _MGS00_ACTION_STATE {
	short	phases[ 4 ] ;
	u_int	timers[ 4 ] ;
} MGS00_ACTION_STATE ;

static inline void MGS00_ActionStateSetPhase(
	MGS00_ACTION_STATE *state, short phase )
{
	int i ;

	state->phases[ 0 ] = phase ;
	for( i = 1 ; i < 4 ; i++ ) state->phases[ i ] = 0 ;
	for( i = 0 ; i < 4 ; i++ ) state->timers[ i ] = 0 ;
}

typedef struct _MGS00_CHARACTER MGS00_CHARACTER ;
struct _MGS00_PLAYER_CHAIN ;
typedef COL_SURFACE_HIT MGS00_COLLISION_HIT ;

extern float MGS00_DefaultGravity ;

typedef void ( *MGS00_CHAR_CALLBACK )( MGS00_CHARACTER *character ) ;
typedef void ( *MGS00_ACTION_CALLBACK )( MGS00_CHARACTER *character,
	int time ) ;
typedef void ( *MGS00_COLLISION_CALLBACK )( COL_OBJ *self, COL_OBJ *other ) ;

typedef struct _MGS00_METHOD_TABLE {
	ACT_VTABLE		actor ;
	ACT_METHOD_CALLBACK	beforeAction ;
	ACT_METHOD_CALLBACK	afterAction ;
	ACT_METHOD_CALLBACK	finishInput ;
	ACT_METHOD_CALLBACK	reservedMethod06 ;
	ACT_METHOD_CALLBACK	applyMovement ;
	ACT_METHOD_CALLBACK	resolveWall ;
	ACT_METHOD_CALLBACK	resolveGround ;
	ACT_METHOD_CALLBACK	updateInput ;
	ACT_METHOD_CALLBACK	updatePad ;
	ACT_METHOD_CALLBACK	updateModel ;
	ACT_METHOD_CALLBACK	updateScript ;
	ACT_METHOD_CALLBACK	postInput ;
} MGS00_METHOD_TABLE ;

typedef struct _MGS00_BASE_METHOD_TABLE {
	ACT_VTABLE		actor ;
	ACT_METHOD_CALLBACK	beforeAction ;
	ACT_METHOD_CALLBACK	afterAction ;
	ACT_METHOD_CALLBACK	finishInput ;
	ACT_METHOD_CALLBACK	reservedMethod06 ;
	ACT_METHOD_CALLBACK	applyMovement ;
	ACT_METHOD_CALLBACK	resolveWall ;
	ACT_METHOD_CALLBACK	resolveGround ;
	ACT_METHOD_CALLBACK	updateInput ;
	ACT_METHOD_CALLBACK	updatePad ;
	ACT_METHOD_CALLBACK	updateModel ;
	ACT_METHOD_CALLBACK	updateScript ;
} MGS00_BASE_METHOD_TABLE ;

MGS00_METHOD_TABLE const *MGS00_CharacterMethods(
	MGS00_CHARACTER const *character ) ;
void MGS00_CharacterUpdateCallback( void *object ) ;
void MGS00_CharacterMovementCallback( void *object ) ;
void MGS00_CharacterWallCallback( void *object ) ;
void MGS00_CharacterGroundCallback( void *object ) ;
void MGS00_CharacterInputCallback( void *object ) ;
void MGS00_CharacterModelCallback( void *object ) ;
void MGS00_CharacterScriptCallback( void *object ) ;
void MGS00_CharacterPostInputCallback( void *object ) ;

typedef struct _MGS00_INPUT_STATE {
	u_char	type ;
	u_char	variant ;
	short	sequence ;
	u_int	flags ;
	u_char	mapping08[ 3 ] ;
	u_char	mapping0b ;
	u_char	mapping0c[ 0x10 ] ;
	u_char	mapping1c[ 3 ] ;
	u_char	reserved1f ;
	u_int	state20 ;
	u_int	state24 ;
	u_int	state28 ;
	u_int	state2c ;
	u_int	state30 ;
	u_int	state34 ;
	u_int	previousButtons ;
	u_int	currentButtons ;
	u_int	pressedButtons ;
	u_int	releasedButtons ;
} MGS00_INPUT_STATE ;

typedef struct _MGS00_ACTION_ENTRY {
	MGS00_ACTION_CALLBACK	act ;
	MGS00_CHAR_CALLBACK	enter ;
	MGS00_CHAR_CALLBACK	exit ;
	u_int			flags ;
	MGS00_ACTION_DATA data ;
} MGS00_ACTION_ENTRY ;

MGS00_COLLISION_HIT *MGS00_CollisionTestSweptSinglePoly(
	MGS00_COLLISION_SEGMENT_QUERY *query, COL_POLY *poly, u_int mask ) ;
MGS00_COLLISION_HIT *MGS00_CollisionTestSweptSinglePolyAt(
	float radius, COL_POLY *poly, FVECTOR const *start,
	FVECTOR const *end, u_int mask ) ;

typedef void ( *MGS00_STATE_ENTER_CALLBACK )( MGS00_CHARACTER *owner ) ;
typedef void ( *MGS00_STATE_ACT_CALLBACK )( MGS00_CHARACTER *owner ) ;
typedef void ( *MGS00_STATE_EXIT_CALLBACK )( MGS00_CHARACTER *owner,
	int state, int action ) ;
typedef void ( *MGS00_STATE_DECIDE_CALLBACK )( MGS00_CHARACTER *owner,
	int *state, int *action ) ;

typedef struct _MGS00_STATE_DESC {
	 	MGS00_STATE_ENTER_CALLBACK	enter ;
	 	MGS00_STATE_ACT_CALLBACK	act ;
	 	MGS00_STATE_DECIDE_CALLBACK	decide ;
	 	MGS00_STATE_EXIT_CALLBACK	exit ;
} MGS00_STATE_DESC ;

/* MGS00_STATE_MACHINE.flags. MGS00_StateMachineUpdate() drains the four
   pending bits every tick and drops LOCKED and FORCE once it has acted. */
#define MGS00_SM_DECIDE_PENDING		0x00000001	/* run the decide callback */
#define MGS00_SM_STARTED		0x00000004	/* initial state has been entered */
#define MGS00_SM_REQUEST_LOCKED		0x00000008	/* plain requests are refused */
#define MGS00_SM_EXCEPTION_PENDING	0x00000080
#define MGS00_SM_IMMEDIATE_PENDING	0x00000100	/* outranks an exception */
#define MGS00_SM_REQUEST_PENDING	0x00000200
#define MGS00_SM_FORCE			0x00100000	/* transition even to the same state */
#define MGS00_SM_ANY_PENDING		( MGS00_SM_DECIDE_PENDING | 	MGS00_SM_EXCEPTION_PENDING | MGS00_SM_IMMEDIATE_PENDING | 	MGS00_SM_REQUEST_PENDING )

typedef struct _MGS00_STATE_MACHINE {
	MGS00_CHARACTER		*owner ;
	MGS00_STATE_DESC const	*states ;
	int			currentState ;
	int			nextState ;
	int			initialState ;
	int			previousState ;
	int			requestedState ;
	int			requestedAction ;
	int			stateCount ;
	u_int			flags ;
	int			stateCommand ;
	int			actionResponse ;
	MGS00_STATE_ENTER_CALLBACK	enter ;
	MGS00_STATE_ACT_CALLBACK	act ;
	MGS00_STATE_EXIT_CALLBACK	exit ;
	MGS00_STATE_DECIDE_CALLBACK	decide ;
	u_int			elapsedTicks ;
	int			phases[ 4 ] ;
	int			timers[ 4 ] ;
	u_int			previousSignals ;
	u_int			signals ;
	u_int			raisedSignals ;
	u_int			clearedSignals ;
} MGS00_STATE_MACHINE ;

typedef struct _MGS00_CHARACTER_CONFIG {
	float	wallRadius ;
	float	damageRadius ;
	float	bodyRadius ;
	float	moveScale ;
	float	moveBlend ;
	u_int	hitCount ;
	float	collisionDuration ;
} MGS00_CHARACTER_CONFIG ;

typedef struct _MGS00_CHARACTER_RIG MGS00_CHARACTER_RIG ;

typedef struct _MGS00_EXPANDED_RIG MGS00_EXPANDED_RIG ;

typedef struct _MGS00_RIG_CHANNEL {
	 	FVECTOR	position ;
	 	FVECTOR	target ;
	 	float	angle0 ;
	 	float	targetAngle0 ;
	 	float	step0 ;
	 	float	angle1 ;
	 	float	targetAngle1 ;
	 	float	step1 ;
	 	float	angle2 ;
	 	float	step2 ;
	 	u_int	flags ;
	u_char	reserved44[ 0x0c ] ;
} MGS00_RIG_CHANNEL ;

typedef struct _MGS00_RIG_CONTROL {
	u_short	reserved00 ;
	u_short	mode ;
	u_char	reserved04[ 6 ] ;
	/* Change-detect reference for mode; nothing copies mode into it yet. */
	u_short	previousMode ;
	u_char	reserved0c[ 4 ] ;
	u_int	state10 ;
	u_int	state14 ;
} MGS00_RIG_CONTROL ;

typedef struct _MGS00_RIG_JOINT {
	 	FMATRIX	matrix ;
	 	FVECTOR	trans ;
	 	FVECTOR	rotate ;
	 	FVECTOR	base ;
	 	FVECTOR	maximum ;
	 	FVECTOR	minimum ;
	 	float	jointLength ;
	 	int	totalJoints ;
	 	int	parentIndex ;
	 	int	jointIndex ;
} MGS00_RIG_JOINT ;

typedef struct _MGS00_RIG_TARGET {
	 	FVECTOR	position ;
	 	FVECTOR	impactOffset ;
	 	FVECTOR	previousPosition ;
	 	FVECTOR	velocity ;
	 	FVECTOR	acceleration ;
	 	float	lastFloorHeight ;
	 	float	maximumLength ;
	 	int	reserved58[ 2 ] ;
} MGS00_RIG_TARGET ;

struct _MGS00_EXPANDED_RIG {
	 	MGS00_RIG_JOINT	head[ 5 ] ;
	 	MGS00_RIG_JOINT	leftArm[ 5 ] ;
	 	MGS00_RIG_JOINT	rightArm[ 5 ] ;
	 	MGS00_RIG_JOINT	leftLeg[ 4 ] ;
	 	MGS00_RIG_JOINT	rightLeg[ 4 ] ;
	 	MGS00_RIG_CONTROL	*control ;
	 	MGS00_CHARACTER_RIG	*owner ;
	 	AN_MODEL		*model ;
	 	u_int		reservedE6c ;
	 	MGS00_RIG_TARGET	leftArmTarget ;
	 	MGS00_RIG_TARGET	rightArmTarget ;
	 	MGS00_RIG_TARGET	leftLegTarget ;
	 	MGS00_RIG_TARGET	rightLegTarget ;
	 	MGS00_RIG_TARGET	headTarget ;
	 	u_char		reserved1050[ 0x30 ] ;
	 	int		mode ;
	 	int		returnMode ;
	 	u_int		flags ;
	 	u_int		reserved108c ;
	 	int		transitionFrames ;
	 	u_int		transitionEnabled ;
	 	u_char		reserved1098[ 8 ] ;
	 	FVECTOR		lastRootPosition ;
	 	u_char		reserved10b0[ 0x30 ] ;
} ;

struct _MGS00_CHARACTER_RIG {
	 	MGS00_RIG_CHANNEL	channels[ 4 ] ;
	 	FMATRIX			matrices[ 2 ] ;
	 	u_int			matrixFlags ;
	 	float			limit0 ;
	 	float			limit1 ;
	 	float			matrixScale ;
	 	FVECTOR			vectors[ 6 ] ;
	 	u_int			vectorStates[ 6 ] ;
	 	float			limit2 ;
	 	float			limit3 ;
	 	u_char			matrixState[ 3 ] ;
	 	u_char			reserved253[ 0x0d ] ;
	 	FMATRIX			rootMatrix ;
	 	FVECTOR			floorNormal[ 2 ] ;
	 	FVECTOR			floorPoint[ 2 ] ;
	 	float			motionRootHeight ;
	 	AN_MODEL		*model ;
	 	MGS00_MOTION		*motion ;
	 	MGS00_RIG_CONTROL	*control ;
	 	MGS00_RIG_CONTROL	controlStorage ;
	 	u_int			flags ;
	 	u_int			state30c ;
	 	MGS00_EXPANDED_RIG	*allocation ;
	 	u_char			reserved314[ 0x0c ] ;
} ;

void MGS00_RigSetPrimaryTarget( MGS00_CHARACTER_RIG *rig,
	FVECTOR const *target ) ;
void MGS00_RigSetUpperTarget( MGS00_CHARACTER_RIG *rig,
	FVECTOR const *target ) ;
void MGS00_RigSetBothTargets( MGS00_CHARACTER_RIG *rig,
	FVECTOR const *target ) ;

typedef HZD_NODE_CALLBACK MGS00_CHARACTER_RUNTIME ;

typedef struct _MGS00_CONFIG_LINK {
	struct _MGS00_CONFIG_LINK	*next ;
	int				list ;
	MGS00_CHARACTER			*owner ;
} MGS00_CONFIG_LINK ;

void MGS00_ResetCharacterLists( void ) ;

struct _MGS00_CHARACTER {
	 	ACT_NODE		actor ;
	 	u_int			flags ;
	 	MGS00_DAMAGE_STATE	*damage ;
	 	int			daemonSlot ;
	 	int			daemonSlot2 ;
	 	short			motionNo[ 2 ] ;
	 	AN_MODEL		*model ;
	 	MGS00_MOTION		*motion ;
	 	u_int			reserved05c ;
	 	FMATRIX			modelMatrix ;
	 	float			modelScale ;
	 	int			motionTransitionTime ;
	 	u_char			reserved0a8[ 8 ] ;
	 	FMATRIX			worldMatrix ;
	 	FVECTOR			origin ;
	/* Displacement measured after wall/ground resolve: position - origin. */
	 	FVECTOR			actualVelocity ;
	 	FMATRIX			lightMatrices[ 2 ] ;
	 	FVECTOR			efgVector ;
	/* velocity is added to the world position each frame after blending
	   toward targetVelocity by config->moveBlend; moveDirection/moveSpeed
	   are the normalised heading the analog stick and AI steer with. */
	 	FVECTOR			velocity ;
	 	FVECTOR			targetVelocity ;
	 	FVECTOR			moveDirection ;
	 	float			moveSpeed ;
	 	u_char			reserved1d4[ 0x0c ] ;
	/* Horizontal unit vector pointing away from the attacker; picks the
	   reaction motion and seeds targetVelocity on a knockback. */
	 	FVECTOR			knockbackDirection ;
	/* Only row 1 is used - the up axis gravity accelerates along. */
	 	FMATRIX			verticalBasis ;
	 	union {
		u_int	verticalState ;
		float	initialVerticalSpeed ;
	} ;
	 	float			verticalSpeed ;
	 	float			gravity ;
	 	float			verticalTime ;
	 	u_int			reserved240 ;
	 	float			groundDistance ;
	 	float			groundDistanceRaw ;
	 	float			previousGroundDistance ;
	 	FVECTOR			groundPoint ;
	 	COL_POLY		*groundNode ;
	 	u_char			reserved264[ 0x0c ] ;
	 	MGS00_CHARACTER_RUNTIME	runtime ;
	 	u_int			grounded ;
	 	u_int			groundLatch ;
	 	u_int			groundBlocked ;
	 	u_int			groundLockA ;
	 	u_int			groundLockB ;
	 	u_int			groundMode ;
	 	u_int			applyMotionRoot ;
	 	float			motionBaseHeight ;
	 	MGS00_INPUT_STATE	*input ;
	 	int			actionPending ;
	 	int			queuedActionPending ;
	 	int			currentAction ;
	 	int			requestedAction ;
	 	int			previousAction ;
	int			queuedAction ;
	int			actionTime ;
	int			actionDuration ;
	MGS00_ACTION_DATA const *actionData ;
	MGS00_ACTION_ENTRY	*actions ;
	int			actionLock ;
	int			actionQueueGate ;
		MGS00_ACTION_STATE	actionState ;
		MGS00_ACTION_STATE	secondaryActionState ;
	 	u_char			reserved354[ 0x0c ] ;
	 	COL_OBJ			collisionDamage ;
	 	COL_OBJ			collisionBody ;
	 	COL_OBJ			collisionSensor ;
	union {
		MGS00_COLLISION_SEGMENT_QUERY wallQuery ;
		struct {
			float wallRadius ;
			FVECTOR position ;
			FVECTOR previousPosition ;
		} ;
	} ;
	 	u_int			collisionExtent ;
	 	u_int			collisionCount ;
	 	u_char			reserved908[ 8 ] ;
	 	FVECTOR			vector910 ;
	 	COL_POLY		*wallContacts[ 32 ] ;
	 	u_int			groundEnabled ;
	 	float			groundBlend ;
	 	float			groundTarget ;
	 	float			groundRate ;
		MGS00_CHARACTER_CONFIG const	*config ;
	 	u_char			reserved9b4[ 0x0c ] ;
	 	FX_OBJTAG		fxTag ;
	 	u_char			reserveda08[ 8 ] ;
	 	MGS00_CONFIG_LINK	configLink ;
	 	u_int			setupFlags ;
	 	MGS00_ACTION_CALLBACK	actionAct ;
	 	MGS00_CHAR_CALLBACK	actionExit ;
	 	HZD_CALLBACK_FUNC	act ;
	 	u_int			reserveda2c ;
	 	u_int			rigFlags ;
	 	u_char			reserveda34[ 0x0c ] ;
	 	FVECTOR			orientDirection ;
	 	float			rigGroundOffset ;
	 	u_int			rigGroundValid ;
	 	u_int			rigState2 ;
	 	u_int			rigState3 ;
	 	float			rigGroundAdjust ;
	/* Ground hit under each foot: 0 is the ray from joint 17, 1 from joint
	   21, the end joints of the two leg chains. Not named left/right - the
	   rig calls 17 left while John's blade code calls the matching arm
	   joint right, so the handedness in this tree is unverified. */
	 	COL_POLY		*footGroundNode0 ;
	 	COL_POLY		*footGroundNode1 ;
		u_short const		*rigJoints ;
		struct _MGS00_PLAYER_CHAIN *playerChain ;
	 	MGS00_CHARACTER_RIG	*rig ;
	 	GV_PAD			*inputMap ;
	 	u_int			reserveda7c ;
	/* Raw stick samples plus their deadzoned 0..1 magnitude and a centred
	   flag; MGS00_CharacterApplyAnalog turns moveInput into moveDirection. */
	 	FVECTOR			moveInput ;
	 	FVECTOR			cameraInput ;
	 	float			moveInputLevel ;
	 	float			cameraInputLevel ;
	 	u_int			moveInputNeutral ;
	 	u_int			cameraInputNeutral ;
} ;

void MGS00_CharacterConstructBase( MGS00_CHARACTER *character ) ;
void MGS00_CharacterDestructBase( MGS00_CHARACTER *character,
	u_long flags ) ;
void MGS00_CharacterUpdateBase( MGS00_CHARACTER *character ) ;
void MGS00_CharacterApplyMovementBase( MGS00_CHARACTER *character ) ;
void MGS00_CharacterResolveWallBase( MGS00_CHARACTER *character ) ;
void MGS00_CharacterResolveGroundBase( MGS00_CHARACTER *character ) ;
void MGS00_CharacterUpdatePadInput( MGS00_CHARACTER *character ) ;
void MGS00_CharacterUpdateModelBase( MGS00_CHARACTER *character ) ;
void MGS00_CharacterMethod06( void *object ) ;
void MGS00_CharacterUpdatePadNoOp( void *object ) ;
int MGS00_CharacterSubtractDamage( MGS00_CHARACTER *character,
	int value, int amount ) ;
int MGS00_CharacterPlaySound3DPrimary( MGS00_CHARACTER *character,
	u_int soundId, FVECTOR *position, FVECTOR *orientation, void *aux ) ;
int MGS00_CharacterPlaySoundPrimary( MGS00_CHARACTER *character,
	u_int soundId ) ;
int MGS00_CharacterPlaySound3DSecondary( MGS00_CHARACTER *character,
	u_int soundId, FVECTOR *position, FVECTOR *orientation, void *aux ) ;
int MGS00_CharacterPlaySoundSecondary( MGS00_CHARACTER *character,
	u_int soundId ) ;
void MGS00_CharacterSetHitPriority( MGS00_CHARACTER *character,
	float duration, u_int hitCount ) ;
void MGS00_CharacterBlendMotionSpeed( MGS00_CHARACTER *character,
	float start, float target, float elapsed, float duration ) ;
int MGS00_CharacterConfigureBase( MGS00_CHARACTER *character,
	MGS00_DAMAGE_STATE *damage, u_int setupFlags,
	MGS00_CHARACTER_CONFIG const *config ) ;
int MGS00_CharacterLoadResources( MGS00_CHARACTER *character,
	u_int modelId, u_int motionId ) ;
void MGS00_CharacterSetTransform( MGS00_CHARACTER *character,
	FVECTOR const *position, FVECTOR const *rotation ) ;
void MGS00_CharacterSyncPosition( MGS00_CHARACTER *character ) ;
void MGS00_CharacterSetActionTable( MGS00_CHARACTER *character,
	MGS00_ACTION_ENTRY *actions ) ;
int MGS00_CollisionTestSegment( MGS00_COLLISION_SEGMENT_QUERY *query,
	u_int mask ) ;

int MGS00_CharacterInitCommon( MGS00_CHARACTER *character,
	MGS00_DAMAGE_STATE *damage, u_int setupFlags, u_int modelId,
	u_int motionId, FVECTOR const *position, FVECTOR const *rotation,
	MGS00_CHARACTER_CONFIG const *config, MGS00_ACTION_ENTRY *actions,
	u_char inputType, u_char inputVariant ) ;

void MGS00_CharacterInitCollision( float damageRadius, float bodyRadius,
	float duration, MGS00_CHARACTER *character, FMATRIX *collisionMatrix,
	u_long64 targetHandle, u_char mode, u_int exclusionId, u_char groupId,
	u_char subId, u_char variantId, u_int flags, u_int hitCount,
	MGS00_COLLISION_CALLBACK bodyCallback,
	MGS00_COLLISION_CALLBACK sensorCallback,
	MGS00_COLLISION_CALLBACK damageCallback, u_char priority,
	u_int exclusionGroup, u_int extraId ) ;

int MGS00_CharacterSetAction( MGS00_CHARACTER *character, int action,
	int force ) ;
void MGS00_StateMachineInit( MGS00_STATE_MACHINE *machine, MGS00_CHARACTER *owner,
	MGS00_STATE_DESC const *states, int stateCount ) ;
void MGS00_StateMachineConstruct( MGS00_STATE_MACHINE *machine ) ;
void MGS00_StateMachineDestruct( MGS00_STATE_MACHINE *machine,
	u_long flags ) ;
void MGS00_StateMachineDecide( MGS00_STATE_MACHINE *machine ) ;

void MGS00_StateMachineRequest( MGS00_STATE_MACHINE *machine, int state,
	int action, int force ) ;
void MGS00_StateMachineRequestException( MGS00_STATE_MACHINE *machine,
	int state, int action, int force ) ;
void MGS00_StateMachineRequestImmediate( MGS00_STATE_MACHINE *machine,
	int state, int action, int force ) ;
void MGS00_StateMachineUpdate( MGS00_STATE_MACHINE *machine ) ;
void MGS00_DamageStateInit( float attackDamage, float defense,
	MGS00_DAMAGE_STATE *damage, u_int id, signed char classId,
	signed char category, signed char variant, int current, int maximum,
	u_int flags ) ;
void MGS00_CharacterConstruct( MGS00_CHARACTER *character ) ;
void MGS00_CharacterDestruct( MGS00_CHARACTER *character, u_long flags ) ;
int MGS00_CharacterInitRig( MGS00_CHARACTER *character, u_short const *joints,
	u_int flags ) ;
void MGS00_CharacterApplyMovement( MGS00_CHARACTER *character ) ;
void MGS00_CharacterResolveWall( MGS00_CHARACTER *character ) ;
void MGS00_CharacterResolveGround( MGS00_CHARACTER *character ) ;
void MGS00_CharacterUpdateModel( MGS00_CHARACTER *character ) ;
void MGS00_CharacterUpdateInput( MGS00_CHARACTER *character ) ;
void MGS00_CharacterSetMoveVector( float speed,
	MGS00_CHARACTER *character, FVECTOR const *direction,
	FMATRIX const *matrix ) ;
void MGS00_CharacterMethod13( MGS00_CHARACTER *character ) ;
void MGS00_CharacterMethod14( MGS00_CHARACTER *character ) ;
void MGS00_CharacterRunActionExit( MGS00_CHARACTER *character ) ;

void MGS00_CharacterSyncMotion( MGS00_CHARACTER *character ) ;
void MGS00_CharacterSetMotionSpeed( float speed,
	MGS00_CHARACTER *character ) ;
void MGS00_RigReleaseAllocation( MGS00_CHARACTER_RIG *rig ) ;
void MGS00_RigBeforeMotion( MGS00_CHARACTER_RIG *rig ) ;

void MGS00_RigAfterMotion( MGS00_CHARACTER_RIG *rig ) ;

float MGS00_MathCosf( float value ) ;
float MGS00_MathSinf( float value ) ;
float MGS00_MathSqrtf( float value ) ;

void MGS00_InputInit( MGS00_INPUT_STATE *input, u_char type,
	u_char variant ) ;
void MGS00_RigInit( MGS00_CHARACTER_RIG *rig, AN_MODEL *model,
	MGS00_MOTION *motion ) ;
void MGS00_RigSetFlags( MGS00_CHARACTER_RIG *rig, u_int flags ) ;
void MGS00_RigBuildExpanded( MGS00_CHARACTER_RIG *rig ) ;

void MGS00_CharacterSampleAnalog( MGS00_CHARACTER *character ) ;
void MGS00_CharacterApplyAnalog( MGS00_CHARACTER *character ) ;
void MGS00_CharacterApplyGravity( MGS00_CHARACTER *character ) ;
void MGS00_CharacterSyncCollisionObjects( MGS00_CHARACTER *character ) ;
void MGS00_CharacterUpdateAction( MGS00_CHARACTER *character ) ;
void MGS00_CharacterResetFrameFlags( MGS00_CHARACTER *character ) ;
void MGS00_CharacterEnableGround( MGS00_CHARACTER *character ) ;
void MGS00_CharacterFinishFrame( MGS00_CHARACTER *character ) ;

/* The two HZD_CALLBACK entry points the collision system calls back into. */
void MGS00_CharacterAct( HZD_CALLBACK *entry, void *characterPointer,
	int eventType, void *param3 ) ;
void MGS00_CharacterRigAct( HZD_CALLBACK *entry, void *characterPointer,
	int eventType, void *param3 ) ;

#endif
