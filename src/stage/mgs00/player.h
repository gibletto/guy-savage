#ifndef __MGS00_PLAYER_H__
#define __MGS00_PLAYER_H__

#include "character_common.h"
#include "attack_volume.h"
#include "waving_cloth.h"
#include "player_registry.h"
#include "stage_params.h"
#include "cloth_presets.h"
#include "../../game/camera.h"

typedef struct _CAM_ATTACH_METHOD_TABLE CAM_ATTACH_METHOD_TABLE ;
typedef struct _MGS00_MENU_PRIM MGS00_MENU_PRIM ;

/* Rows of the player's action tables (player.c).  player->combat.form picks
   the live table: 0 the base moveset, 1 the wolf moveset.  Rows 0-3 mean the
   same thing in both.  Blade slot N of the base moveset is BLADE_BASE + N,
   which is why the aerial attack and the tornado are 34 and 35 at runtime.
   A row nothing has named yet keeps its index in the name. */
typedef enum _MGS00_PLAYER_ACTION {
	MGS00_PLAYER_ACTION_GROUND = 0,
	MGS00_PLAYER_ACTION_TRANSITION_01 = 1,
	MGS00_PLAYER_ACTION_JUMP = 2,
	MGS00_PLAYER_ACTION_TRANSITION_03 = 3,
	MGS00_PLAYER_ACTION_WOLF_TRANSFORM = 4,
	MGS00_PLAYER_ACTION_MOVE_05 = 5,
	MGS00_PLAYER_ACTION_MOVE_06 = 6,
	MGS00_PLAYER_ACTION_MOVE_07 = 7,
	MGS00_PLAYER_ACTION_MOVE_08 = 8,
	MGS00_PLAYER_ACTION_COMBAT_09 = 9,
	MGS00_PLAYER_ACTION_COMBAT_10 = 10,
	MGS00_PLAYER_ACTION_COMBAT_11 = 11,
	MGS00_PLAYER_ACTION_COMBAT_12 = 12,
	MGS00_PLAYER_ACTION_COMBAT_13 = 13,
	MGS00_PLAYER_ACTION_COMBAT_14 = 14,
	MGS00_PLAYER_ACTION_SPECIAL_15 = 15,
	MGS00_PLAYER_ACTION_ONESHOT_16 = 16,
	MGS00_PLAYER_ACTION_DEATH = 17,
	MGS00_PLAYER_ACTION_BLADE_BASE = 22,
	MGS00_PLAYER_ACTION_AERIAL_ATTACK = 34,
	MGS00_PLAYER_ACTION_TORNADO = 35,
	MGS00_PLAYER_ACTION_AUX_BASE = 37,
	MGS00_PLAYER_ACTION_COUNT = 41
} MGS00_PLAYER_ACTION ;

typedef enum _MGS00_PLAYER_WOLF_ACTION {
	MGS00_PLAYER_WOLF_ACTION_IDLE = 0,
	MGS00_PLAYER_WOLF_ACTION_TRANSITION_01 = 1,
	MGS00_PLAYER_WOLF_ACTION_JUMP = 2,
	MGS00_PLAYER_WOLF_ACTION_03 = 3,
	MGS00_PLAYER_WOLF_ACTION_04 = 4,
	MGS00_PLAYER_WOLF_ACTION_05 = 5,
	MGS00_PLAYER_WOLF_ACTION_REVERT = 6,
	MGS00_PLAYER_WOLF_ACTION_DEATH = 7,
	MGS00_PLAYER_WOLF_ACTION_GRAB_08 = 8,
	MGS00_PLAYER_WOLF_ACTION_GRAB_09 = 9,
	MGS00_PLAYER_WOLF_ACTION_GRAB_10 = 10,
	MGS00_PLAYER_WOLF_ACTION_GRAB_11 = 11,
	MGS00_PLAYER_WOLF_ACTION_CARRY = 12,
	MGS00_PLAYER_WOLF_ACTION_GRAB_13 = 13,
	MGS00_PLAYER_WOLF_ACTION_THROW = 14,
	MGS00_PLAYER_WOLF_ACTION_THROW_15 = 15,
	MGS00_PLAYER_WOLF_ACTION_COUNT = 16
} MGS00_PLAYER_WOLF_ACTION ;

#define MGS00_PLAYER_EFFECT_ACTIVE	0x00001001
#define MGS00_SCREEN_TRANSITION_ACTIVE	0x00000004

typedef struct _MGS00_DAMAGE_OBJECT {
	 	MGS00_DAMAGE_STATE	state ;
		COL_OBJ			*collision ;
	 	ACT_VTABLE const		*vtable ;
} MGS00_DAMAGE_OBJECT ;

typedef struct _MGS00_PLAYER_DAMAGE {
	 	MGS00_DAMAGE_OBJECT		base ;
	 	int				level ;
	 	int				threshold ;
	 	int				levelValue ;
	 	u_int				pending ;
	 	MGS00_PLAYER_DAMAGE_MODE const	*modeTable ;
	 	u_int				extra ;
	MGS00_PLAYER_DAMAGE_LEVEL const	*levels ;
} MGS00_PLAYER_DAMAGE ;

typedef struct _MGS00_PLAYER_MODEL_SET {
	 	u_int			flags ;
	 	struct _MGS00_PLAYER	*owner ;
	 	AN_MODEL		*model ;
	 	MGS00_MOTION		*motion ;
	 	int			action ;
	 	int			fadeTime ;
} MGS00_PLAYER_MODEL_SET ;

typedef struct _MGS00_PLAYER_COLLISION {
	u_int			flags ;
	 	u_char			reserved04[ 0x0c ] ;
	 	COL_OBJ			object ;
} MGS00_PLAYER_COLLISION ;

typedef struct _MGS00_PLAYER_TIMER {
	 	ACT_NODE	actor ;
	 	int		state ;
	 	int		time ;
	 	int		duration ;
	 	u_int		reserved4c ;
} MGS00_PLAYER_TIMER ;

typedef struct _MGS00_PLAYER_TRAIL {
	 	ACT_NODE	actor ;
	 	float		distanceSquared ;
	 	float		width ;
	 	int		delay ;
	 	int		remaining ;
	/* Colour word the trail tints with; the only creator passes
	   player->effectColor. Nothing reads it back yet. */
	 	int		*colorSource ;
	 	int		*active ;
	 	FVECTOR		*position ;
	 	u_int		reserved5c ;
	 	FVECTOR		previousPosition ;
	 	GS_MESH_PART	*part ;
	 	u_char		reserved74[ 0x0c ] ;
} MGS00_PLAYER_TRAIL ;

typedef struct _MGS00_PLAYER_BLADE {
	 	ACT_NODE	actor ;
	 	FVECTOR		attachment[ 3 ] ;
	 	FVECTOR		velocity[ 3 ][ 7 ] ;
	 	FVECTOR		control[ 3 ][ 7 ] ;
	 	float		samples[ 8 ] ;
	 	FMATRIX		*matrix ;
	 	GS_MESH_PART	*part ;
	 	u_int		flags ;
	 	float		*source ;
} MGS00_PLAYER_BLADE ;

typedef struct _MGS00_PLAYER_BLADE_EFFECT {
	 	ACT_NODE	actor ;
	 	FVECTOR		offset[ 2 ] ;
	 	FVECTOR		previous[ 2 ] ;
	 	FVECTOR		velocity[ 2 ] ;
	 	FMATRIX		*matrix ;
	 	GS_MESH_PART	*part ;
	 	short		count ;
	 	u_short		flags ;
	 	u_int		alternateColor ;
	 	float		*source ;
	 	float		samples[ 33 ] ;
	 	u_char		reserved138[ 8 ] ;
} MGS00_PLAYER_BLADE_EFFECT ;

typedef struct _MGS00_PLAYER_CHAIN_RIBBON {
	 	ACT_NODE	actor ;
	 	FVECTOR		previousEndpoint[ 2 ] ;
	 	FVECTOR		localEndpoint[ 2 ] ;
	 	FVECTOR		point[ 9 ] ;
	 	FVECTOR		velocity[ 9 ] ;
	 	FMATRIX		*matrix[ 2 ] ;
	 	float		length ;
	 	float		width ;
	 	float		reserved1b0 ;
	 	short		looseEndpoint ;
	 	u_short		flags ;
	 	GS_MESH_PART	*part ;
	 	u_int		reserved1bc ;
} MGS00_PLAYER_CHAIN_RIBBON ;

typedef struct _MGS00_PLAYER_FOG_ATTRIBUTE {
	 	short		r ;
	 	short		g ;
	 	short		b ;
	 	short		a ;
	 	short		u0 ;
	 	short		v0 ;
	 	short		q0 ;
	 	short		adc0 ;
	 	short		scaleX ;
	 	short		scaleY ;
	 	short		reserved14 ;
	 	short		reserved16 ;
	 	short		u1 ;
	 	short		v1 ;
	 	short		q1 ;
	 	short		adc1 ;
} MGS00_PLAYER_FOG_ATTRIBUTE ;

typedef struct _MGS00_PLAYER_FOG_GROUP {
	 	GS_MESH_PART	*part ;
	 	float		scale[ 16 ] ;
	 	float		angle[ 16 ] ;
	 	u_char		reserved084[ 0x0c ] ;
	 	FVECTOR		velocity[ 16 ] ;
	 	float		alpha[ 16 ] ;
	 	int		count ;
	 	u_char		reserved1d4[ 0x0c ] ;
} MGS00_PLAYER_FOG_GROUP ;

typedef struct _MGS00_PLAYER_FOG {
	 	ACT_NODE		actor ;
	 	int			frame ;
	 	u_char			reserved0044[ 0x0c ] ;
	 	MGS00_PLAYER_FOG_GROUP	group[ 16 ] ;
	 	int			emissionFrame ;
	 	int			*source ;
	 	u_char			reserved1e58[ 8 ] ;
} MGS00_PLAYER_FOG ;

typedef struct _MGS00_OOZE_COLOR_BINDING {
	AN_MODEL_UNIT *unit ;
	u_int *previous ;
	u_int *colors ;
} MGS00_OOZE_COLOR_BINDING ;

typedef struct _MGS00_PLAYER_OOZE_BLOOD {
	ACT_NODE	actor ;
	AN_MODEL	*model ;
	AN_CVD const *cvd ;
	CVECTOR		color ;
	u_int		*colors ;
	float		*weights ;
	MGS00_OOZE_COLOR_BINDING *bindings ;
	struct _MGS00_PLAYER_OOZE_BLOOD *next ;
	int bindingCount ;
	u_int previousModelFlag ;
} MGS00_PLAYER_OOZE_BLOOD ;

typedef struct _MGS00_PLAYER_SHADOW_WORK {
	 	u_long		handle ;
	 	u_int		reserved08 ;
	 	int		*flags ;
	 	GS_MESH_PART	*part[ 4 ] ;
	 	float		alpha ;
	 	AN_MODEL	*model ;
	 	MGS00_MOTION	*motion ;
	 	u_int		reserved2c ;
} MGS00_PLAYER_SHADOW_WORK ;

typedef struct _MGS00_PLAYER_SHADOW {
	 	ACT_NODE		actor ;
	 	MGS00_PLAYER_SHADOW_WORK	work ;
} MGS00_PLAYER_SHADOW ;

typedef struct _MGS00_PLAYER_FRAME_LINK {
	 	u_char	values[ 0x40 ] ;
	 	int	frame ;
} MGS00_PLAYER_FRAME_LINK ;

typedef struct _MGS00_PLAYER MGS00_PLAYER ;

typedef struct _MGS00_PLAYER_CONTROL MGS00_PLAYER_CONTROL ;

typedef struct _MGS00_PLAYER_CONTROL_STATE {
	u_short	reserved00 ;
	u_short	phase ;
	int	time ;
} MGS00_PLAYER_CONTROL_STATE ;

typedef void ( *MGS00_PLAYER_CONTROL_CALLBACK )(
	MGS00_PLAYER_CONTROL *control, MGS00_PLAYER_CONTROL_STATE *state ) ;

typedef struct _MGS00_PLAYER_CONTROL_ENTRY {
	MGS00_PLAYER_CONTROL_CALLBACK	callback ;
	int				requiredAction ;
	u_long				mask ;
	u_int				flags ;
	u_int				reserved14 ;
} MGS00_PLAYER_CONTROL_ENTRY ;

struct _MGS00_PLAYER_CONTROL {
	 	MGS00_PLAYER_CONTROL_ENTRY const	*entries ;
	 	MGS00_PLAYER_CONTROL_STATE	state[ 64 ] ;
	 	int				selectedIndex ;
	 	int				bitIndex ;
	 	u_int				selectedFlags ;
	 	MGS00_PLAYER			*owner ;
	 	int				entryIndex ;
	 	u_int				entryFlags ;
	 	u_int				reserved21c ;
} ;

/* The player's follow camera. mode picks the update routine; state is the
   live camera state (0 follow, 1 return behind, 2 blocked, 3 idle orbit)
   and nextState is adopted into it when statePending is set. */
typedef struct _MGS00_PLAYER_CHAIN {
	 	short			mode ;
	 	short			state ;
	 	short			nextState ;
	 	u_char			reserved006[ 2 ] ;
	 	u_int			stateTime ;
	 	u_int			statePending ;
	 	u_int			flags ;
	 	u_int			idleTime ;
	 	MGS00_PLAYER		*owner ;
	 	FMATRIX			*ownerMatrix ;
	/* reservedVector is only zeroed at construct; nothing reads it. */
	 	FVECTOR			reservedVector ;
	 	FVECTOR			anchor ;
	 	FVECTOR			lockPoint ;
	/* camera is what CAM_SetActiveDefault receives; targetCamera is
	   rebuilt from eye/lookAt each frame and blended into it. */
	 	FMATRIX			camera ;
	 	FMATRIX			targetCamera ;
	 	FMATRIX			previousCamera ;
	/* Frozen control frame: the stick is mapped through this, not the
	   live camera, so auto-orbit does not steer the player. */
	 	FMATRIX			inputCamera ;
	 	u_char			reserved150[ 0x40 ] ;
	 	FMATRIX			basis ;
	 	FMATRIX			targetBasis ;
	 	FVECTOR			eye ;
	 	FVECTOR			previousEye ;
	 	FVECTOR			eyeTarget ;
	 	FVECTOR			lookAt ;
	 	FVECTOR			previousLookAt ;
	 	FVECTOR			lookAtTarget ;
	 	FVECTOR			limits[ 2 ] ;
	 	float			weights[ 7 ] ;
	 	float			values[ 7 ] ;
	 	u_char			reserved2c8[ 8 ] ;
} MGS00_PLAYER_CHAIN ;

typedef struct _MGS00_PLAYER_COMBAT_STATE {
	u_int form ;
	u_int requestedForm ;
	u_int changePending ;
	u_int comboCount ;
	u_int comboTime ;
	u_int hitCount ;
	u_int hitTime ;
} MGS00_PLAYER_COMBAT_STATE ;

typedef struct _MGS00_PLAYER_INPUT_STATE {
	u_int killCount ;
	u_int reserved ;
	u_int previous ;
	u_int held ;
	u_int pressed ;
	u_int released ;
} MGS00_PLAYER_INPUT_STATE ;

struct _MGS00_PLAYER {
	 	MGS00_CHARACTER		character ;
		u_long			stateFlags ;
		u_long			crossActionFlags ;
	 	MGS00_PLAYER_DAMAGE	damage ;
	 	AN_MODEL		*bodyModel ;
	 	AN_MODEL		*wolfModel ;
	 	MGS00_PLAYER_MODEL_SET	modelSet ;
	/* One per blade, paired index-for-index with bladeEffect and
	   MGS00_PlayerBladeResources.modelId. */
	 	AN_MODEL		*bladeModel[ 2 ] ;
	 	int			bladeVariant ;
	 	MGS00_PLAYER_COMBAT_STATE combat ;
	 	u_long			enabledControlMask ;
	 	u_long			activeControlMask ;
	 	MGS00_PLAYER_CONTROL	control ;
	 	FVECTOR			dashDirection ;
	 	int			steerEnabled ;
	 	int			faceTarget ;
	 	int			stateda8 ;
	 	u_int			reserveddaC ;
	 	u_long			shadow ;
	 	int			shadowFlags ;
	 	u_int			reserveddbc ;
	 	u_long			bladeEffect[ 2 ] ;
	 	float			bladeEffectSource[ 2 ] ;
	 	u_long			effectHandle[ 4 ] ;
	 	float			effectSource[ 2 ] ;
	 	u_long			oozeBlood[ 2 ] ;
	 	u_long			hem ;
	 	u_int			effectColor ;
	 	int			effectSignal[ 2 ] ;
	 	COL_OBJ			*pendingCollision ;
	 	u_char			reservede28[ 8 ] ;
	 	FVECTOR			knockbackOrigin ;
	float			incomingDamage ;
	 	u_int			reservede44 ;
	 	u_long			attackTargetHandle ;
	 	FMATRIX			attackTargetMatrix ;
	 	FVECTOR			attackTargetPoint ;
	 	FVECTOR			attackTargetDirection ;
	 	float			attackTargetDistance ;
	 	u_char			reservedeb4[ 0x0c ] ;
	 	FMATRIX			chainTargetMatrix ;
	 	COL_OBJ			*targetCollision ;
		COL_OBJ			*candidateCollision ;
	 	u_long			chainTargetHandle ;
	 	float			chainTargetDistance ;
	 	float			distanceLimit ;
	 	float			heightLimit ;
	 	u_int			chainAttached ;
	 	int			timeLimit ;
	/* Chain-target input: the button hold that arms it, the cooldown
	   after an auto-switch, and two per-frame candidate tallies split
	   by group_id bits (0x1e and 0x20) that nothing reads back yet. */
	 	u_int			chainHoldTime ;
	 	u_int			chainSwitchTime ;
	 	u_int			chainCandidateCountA ;
	 	u_int			chainCandidateCountB ;
	 	int			timerReset ;
	/* Wolf form: frames spent in it and the 0..20000 transformation
	   gauge. Trigger: the attack-button charge (1500 fires action 5)
	   and the lockout that blocks the backward-press action 4. */
	 	u_int			wolfTime ;
	 	u_int			wolfMeter ;
	 	u_int			triggerCharge ;
	 	u_int			triggerCooldown ;
	 	float			chainFade ;
	 	u_int			reservedf4c ;
	 	FVECTOR			chargeVelocity ;
	 	MGS00_PLAYER_INPUT_STATE inputState ;
	 	float			chainPower ;
	 	float			chainPowerTime ;
	 	float			chainIdleTime ;
	/* Pad rumble request, index 0 = small actuator (on/off), index 1 =
	   large actuator (0..255 level); vibrationTime is the matching
	   countdown, 5 per frame. Nothing forwards these to
	   GM_PadVibrations yet, so the port never rumbles. */
	 	u_int			vibrationMotor[ 2 ] ;
	 	u_int			vibrationTime[ 2 ] ;
	 	u_int			actionSoundHandle ;
	 	u_int			chainInputMode ;
	 	MGS00_ATTACK_VOLUME	*attackVolume[ 2 ] ;
	 	u_char			reservedfa4[ 0x0c ] ;
	 	MGS00_PLAYER_COLLISION	collision ;
	 	CAM_ATTACH_CLIENT	attach0 ;
	 	CAM_ATTACH_CLIENT	attach1 ;
	 	FMATRIX			attachMatrix ;
	/* Grab attachment: attachAngle carries float degrees in its bits
	   (read through a word/value union), attachGroup the target's
	   group_id class. crossCount/crossTime are the clash exchange
	   John also reads. */
	 	u_int			attachAngle ;
	 	u_int			attachGroup ;
	 	u_int			crossCount ;
	 	u_int			crossTime ;
	 	u_long			crossTag ;
	 	u_char			reserved1248[ 8 ] ;
	 	FVECTOR			hitSourcePosition ;
	 	FVECTOR			hitContactPoint ;
	COL_HIT_PAYLOAD hitResponse ;
	 	MGS00_MENU_PRIM		*menuPrims[ 5 ] ;
	 	u_char			reserved12b4[ 0x0c ] ;
} ;

extern MGS00_METHOD_TABLE const	MGS00_PlayerMethodTable ;
extern ACT_VTABLE const		MGS00_PlayerDamageMethodTable ;
extern ACT_VTABLE const		MGS00_DamageObjectMethodTable ;

extern MGS00_ACTION_ENTRY	MGS00_PlayerBaseActionTable[ MGS00_PLAYER_ACTION_COUNT ] ;

extern ACT_VTABLE const		MGS00_PlayerTimerMethodTable ;
extern ACT_VTABLE const		MGS00_PlayerTrailMethodTable ;
extern ACT_VTABLE const		MGS00_PlayerBladeMethodTable ;
extern ACT_VTABLE const		MGS00_PlayerBladeEffectMethodTable ;
extern ACT_VTABLE const		MGS00_PlayerChainRibbonMethodTable ;
extern ACT_VTABLE const		MGS00_PlayerFogMethodTable ;
extern ACT_VTABLE const		MGS00_PlayerOozeBloodMethodTable ;
extern ACT_VTABLE const		MGS00_PlayerShadowMethodTable ;
extern MGS00_PLAYER_TIMER	*MGS00_PlayerTimer ;
extern u_long			MGS00_ScreenTransitionHandle ;

u_long MGS00_NewPlayer( void ) ;
int MGS00_ConfigurePlayerStatus( void ) ;
u_long MGS00_BloodDropCreate( float size,
	FVECTOR const *position, FVECTOR const *velocity, int count ) ;
u_long MGS00_BloodWaveCreate( float scale, FVECTOR const *position,
	FVECTOR const *direction, int packetWord, u_int color,
	u_int textureId ) ;

u_long MGS00_BloodWaveCreateMode0( float scale,
	FVECTOR const *position, FVECTOR const *direction, int packetWord,
	u_int color, u_int textureId ) ;

void MGS00_PlayerDamageAccumulate( MGS00_PLAYER_DAMAGE *damage,
	int amount ) ;
u_long MGS00_PlayerEmitModelParticle( FVECTOR const *position,
	FVECTOR const *origin ) ;
u_long MGS00_PlayerEmitModelParticleAlt( FVECTOR const *position,
	FVECTOR const *origin ) ;
void MGS00_CopyMeshQwordsToScratch( void *destination,
	void const *source, int count ) ;
void MGS00_FinishMeshScratchCopy( void ) ;
void MGS00_CopyMeshStreamToScratch( void *destination,
	void const *source, int stride, int count ) ;
long MGS00_PlayerEffectDispatch( int operation, MGS00_PLAYER *player,
	FX_OBJTAG const *arg2, void const *arg3, void const *arg4,
	void const *arg5 ) ;
void MGS00_PlayerConstruct( MGS00_PLAYER *player ) ;
int MGS00_PlayerInit( MGS00_PLAYER *player ) ;
void MGS00_PlayerDestruct( MGS00_PLAYER *player, u_long flags ) ;
void MGS00_PlayerBeforeAction( MGS00_PLAYER *player ) ;
void MGS00_PlayerAfterAction( MGS00_PLAYER *player ) ;
void MGS00_PlayerFinishInput( MGS00_PLAYER *player ) ;
void MGS00_PlayerUpdateScript( MGS00_PLAYER *player ) ;
void MGS00_PlayerPostInput( MGS00_PLAYER *player ) ;
void MGS00_PlayerUpdateStatus( MGS00_PLAYER *player ) ;
void MGS00_PlayerPrepareFrame( MGS00_PLAYER *player ) ;
void MGS00_PlayerUpdateFrameEffects( MGS00_PLAYER *player ) ;
void MGS00_PlayerUpdateFrameAttachments( MGS00_PLAYER *player ) ;
void MGS00_PlayerDetachWithOffset( MGS00_PLAYER *player,
	FVECTOR *offset ) ;
void MGS00_PlayerDetach( MGS00_PLAYER *player ) ;
void MGS00_PlayerChainUpdate( MGS00_PLAYER_CHAIN *chain ) ;
void MGS00_PlayerUpdateActionInput( MGS00_PLAYER *player ) ;
void MGS00_PlayerBeginControlTransition( MGS00_PLAYER *player,
	int time ) ;
void MGS00_PlayerStartTimerEffect( void ) ;
void MGS00_DamageObjectConstruct( MGS00_DAMAGE_OBJECT *damage ) ;
void MGS00_DamageObjectDestruct( MGS00_DAMAGE_OBJECT *damage,
	u_long flags ) ;
void MGS00_PlayerDamageConstruct( MGS00_PLAYER_DAMAGE *damage ) ;
void MGS00_PlayerDamageDestruct( MGS00_PLAYER_DAMAGE *damage,
	u_long flags ) ;
void MGS00_PlayerDamageInit( float attackDamage, float defense,
	MGS00_PLAYER_DAMAGE *damage, u_int id, signed char classId,
	signed char category, int level, int current, int maximum,
	MGS00_PLAYER_DAMAGE_MODE const *modeTable, u_int extra, u_int flags,
	MGS00_PLAYER_DAMAGE_LEVEL const *levels, int threshold ) ;
void MGS00_PlayerModelSetConstruct( MGS00_PLAYER_MODEL_SET *modelSet ) ;
void MGS00_PlayerModelSetDestruct( MGS00_PLAYER_MODEL_SET *modelSet,
	u_long flags ) ;
void MGS00_PlayerModelSetAction( MGS00_PLAYER_MODEL_SET *modelSet,
	int action, int force, int interpolation, int time ) ;
void MGS00_CharacterConfigureMotion( MGS00_CHARACTER *character,
	int motionNo, int force, int interpolation, int channel,
	int startTime, int mask ) ;
void MGS00_CharacterBlendMotionInput( MGS00_CHARACTER *character,
	FVECTOR const *direction, FMATRIX const *matrix, float scale,
	float blend ) ;
void MGS00_CharacterUpdateGroundModel( MGS00_CHARACTER *character ) ;
void MGS00_PlayerSetMotion( MGS00_PLAYER *player, int motionNo,
	int force, int interpolation, int channel, int startTime,
	u_long mask ) ;
void MGS00_PlayerSetMotionSpeed( MGS00_PLAYER *player, float speed ) ;
void MGS00_PlayerCompleteMotionChannels( MGS00_PLAYER *player ) ;

void MGS00_PlayerAccumulateBladeEffect( MGS00_PLAYER *player,
	float amount, int side ) ;
void MGS00_PlayerResetMotionTransition( MGS00_PLAYER *player ) ;
int MGS00_PlayerOrientToVector( float rate, MGS00_PLAYER *player,
	FVECTOR *direction ) ;
void MGS00_PlayerModelSetInit( MGS00_PLAYER_MODEL_SET *modelSet,
	MGS00_PLAYER *player, u_int modelId, u_int motionId ) ;
void MGS00_PlayerCollisionConstruct( MGS00_PLAYER_COLLISION *collision ) ;
int MGS00_PlayerCollisionInit( MGS00_PLAYER_COLLISION *collision,
	FMATRIX const *transform, u_long64 targetHandle, u_long64 selfHandle,
	u_int flags, u_char mode, u_char shape, u_char subId,
	u_char variantId, void ( *hitCallback )( COL_OBJ *self, COL_OBJ *other ),
	u_char priority, u_int exclusionId, u_int extraId ) ;
void MGS00_PlayerCollisionDestruct( MGS00_PLAYER_COLLISION *collision,
	u_long flags ) ;
int MGS00_PlayerReadVector( FVECTOR *vector ) ;
int MGS00_PlayerInitMenu( MGS00_PLAYER *player ) ;
void MGS00_PlayerCopyActions( MGS00_PLAYER *player,
	MGS00_ACTION_ENTRY const *actions ) ;
void MGS00_PlayerCopyActionSet( MGS00_PLAYER *player,
	MGS00_ACTION_ENTRY const *actions ) ;
void MGS00_PlayerCopyAuxActions( MGS00_PLAYER *player,
	MGS00_ACTION_ENTRY const *actions ) ;
int MGS00_PlayerInitBladeModels( MGS00_PLAYER *player, int variant ) ;
void MGS00_PlayerEnableEffect( u_long handle ) ;
void MGS00_InterpolateScreenTransition( FVECTOR *target0, FVECTOR *target1,
	FVECTOR const *start0, FVECTOR const *start1, float rate ) ;
void MGS00_SetScreenTransition( FVECTOR const *target0,
	FVECTOR const *target1, int duration ) ;
void MGS00_PlayerTimerConstruct( MGS00_PLAYER_TIMER *timer ) ;
void MGS00_PlayerTimerDestruct( MGS00_PLAYER_TIMER *timer, u_long flags ) ;
void MGS00_PlayerTimerUpdate( MGS00_PLAYER_TIMER *timer ) ;
u_long MGS00_PlayerTimerCreate( void ) ;
void MGS00_PlayerTrailReleasePart( MGS00_PLAYER_TRAIL *trail ) ;
void MGS00_PlayerTrailDestruct( MGS00_PLAYER_TRAIL *trail,
	u_long flags ) ;
void MGS00_PlayerTrailUpdate( MGS00_PLAYER_TRAIL *trail ) ;
int MGS00_PlayerTrailInit( MGS00_PLAYER_TRAIL *trail,
	FVECTOR *position, int *colorSource, int *active, float width ) ;
u_long MGS00_PlayerTrailCreate( FVECTOR *position, int *colorSource,
	int *active, float width ) ;
void MGS00_PlayerBladeBuildMesh( GS_MESH_PART *part,
	float const *samples ) ;
void MGS00_PlayerBladeReleasePart( MGS00_PLAYER_BLADE *blade ) ;
void MGS00_PlayerBladeDestruct( MGS00_PLAYER_BLADE *blade,
	u_long flags ) ;
void MGS00_PlayerBladeUpdate( MGS00_PLAYER_BLADE *blade ) ;
void MGS00_PlayerBladeInitStreams( GS_MESH_PART *part,
	DG_TEX const *texture, u_int color ) ;
int MGS00_PlayerBladeInit( MGS00_PLAYER_BLADE *blade, FMATRIX *matrix,
	FVECTOR const *attachment, u_int color, float *source ) ;
u_long MGS00_PlayerBladeCreate( FMATRIX *matrix,
	FVECTOR const *attachment, u_int color, float *source ) ;
void MGS00_PlayerBladeEffectBuildAlternate( GS_MESH_PART *part,
	FVECTOR const *current, FVECTOR const *previous,
	FVECTOR const *velocity, int count, float const *samples,
	short flags, u_int color ) ;
void MGS00_PlayerBladeEffectBuild( GS_MESH_PART *part,
	FVECTOR const *current, FVECTOR const *previous,
	FVECTOR const *velocity, int count, float const *samples,
	short flags ) ;
void MGS00_PlayerBladeEffectUpdate( MGS00_PLAYER_BLADE_EFFECT *effect ) ;
void MGS00_PlayerBladeEffectReleasePart(
	MGS00_PLAYER_BLADE_EFFECT *effect ) ;
void MGS00_PlayerBladeEffectInitStreams( GS_MESH_PART *part,
	DG_TEX const *texture, FVECTOR const *position, int count,
	int verticesPerSegment, u_int color ) ;
int MGS00_PlayerBladeEffectInit( MGS00_PLAYER_BLADE_EFFECT *effect,
	FMATRIX *matrix, FVECTOR const *offset0, FVECTOR const *offset1,
	int count, u_int color, float *source ) ;
u_long MGS00_PlayerBladeEffectCreate( FMATRIX *matrix,
	FVECTOR const *offset0, FVECTOR const *offset1, int count,
	u_int color, float *source ) ;
void MGS00_PlayerBladeEffectReset( u_long handle ) ;
void MGS00_PlayerBladeEffectSetColor( u_long handle, u_int color ) ;

void MGS00_PlayerBladeEffectAttachTexture( u_long handle ) ;

void MGS00_PlayerBladeEffectDetachTexture( u_long handle ) ;

void MGS00_PlayerBladeEffectDisable( u_long handle ) ;
void MGS00_PlayerBladeEffectDestruct( MGS00_PLAYER_BLADE_EFFECT *effect,
	u_long flags ) ;
void MGS00_PlayerChainRibbonBuildAlternate( GS_MESH_PART *part,
	float width, FVECTOR const *point, u_int color ) ;
void MGS00_PlayerChainRibbonBuild( GS_MESH_PART *part,
	float width, FVECTOR const *point ) ;
int MGS00_PlayerChainRibbonSolve( float length, FVECTOR *point,
	FVECTOR *velocity, FVECTOR const *endpoint,
	FVECTOR const *previousEndpoint ) ;
void MGS00_PlayerChainRibbonUpdate( MGS00_PLAYER_CHAIN_RIBBON *ribbon ) ;
void MGS00_PlayerChainRibbonReleasePart(
	MGS00_PLAYER_CHAIN_RIBBON *ribbon ) ;
void MGS00_PlayerChainRibbonDestruct( MGS00_PLAYER_CHAIN_RIBBON *ribbon,
	u_long flags ) ;
void MGS00_PlayerChainRibbonInitNormal( GS_MESH_PART *part,
	DG_TEX const *texture, FVECTOR const *point, u_int color ) ;
void MGS00_PlayerChainRibbonInitAlternate( GS_MESH_PART *part,
	DG_TEX const *texture, FVECTOR const *point, u_int color ) ;
int MGS00_PlayerChainRibbonInit( float length, float width,
	MGS00_PLAYER_CHAIN_RIBBON *ribbon, FMATRIX *matrix0,
	FVECTOR const *local0, FMATRIX *matrix1, FVECTOR const *local1,
	short looseEndpoint, u_int textureCode, u_short flags ) ;
void MGS00_PlayerChainRibbonActivate( u_long handle ) ;
u_long MGS00_PlayerChainRibbonCreate( float length, float width,
	FMATRIX *matrix0, FVECTOR const *local0, FMATRIX *matrix1,
	FVECTOR const *local1, short looseEndpoint, u_int textureCode,
	u_short flags ) ;
u_long MGS00_NewJohnInsideChainRibbon( float length,
	FMATRIX *matrix0, FVECTOR const *local0, FMATRIX *matrix1,
	FVECTOR const *local1, short looseEndpoint ) ;

u_long MGS00_PlayerChainRibbonCreatePlayerSet( void ) ;
void MGS00_PlayerChainRibbonCreateAttachedSet( u_long parentHandle,
	AN_MODEL *body ) ;
void MGS00_PlayerBoneMotionUpdate( void ) ;
FVECTOR *MGS00_GetPlayerBoneMotion( int index ) ;
void MGS00_PlayerFogInitGroup( GS_MESH_PART *part, DG_TEX const *texture,
	MGS00_PLAYER_FOG_GROUP *group ) ;
void MGS00_PlayerFogSpawn( MGS00_PLAYER_FOG_GROUP *group,
	FVECTOR *position, MGS00_PLAYER_FOG_ATTRIBUTE *attribute,
	int particle, int groupIndex, FVECTOR const *offset ) ;
void MGS00_PlayerFogUpdate( MGS00_PLAYER_FOG *fog ) ;
void MGS00_PlayerFogReleaseParts( MGS00_PLAYER_FOG *fog ) ;
int MGS00_PlayerFogInit( MGS00_PLAYER_FOG *fog, int *source ) ;
u_long MGS00_PlayerFogCreate( int *source ) ;
void MGS00_PlayerFogDestruct( MGS00_PLAYER_FOG *fog, u_long flags ) ;
int MGS00_OozeBloodUnpackVertices( AN_CVD const *cvd,
	AN_CVD_MODEL const *model, FVECTOR *vertices, int first, int count ) ;
void MGS00_OozeBloodLoadProgram( void ) ;
void MGS00_OozeBloodPrepareMatrices( AN_MODEL *model ) ;
int MGS00_OozeBloodSkinVertices( AN_CVD_MODEL const *model,
	FVECTOR *vertices, int first, int count ) ;
long MGS00_PlayerOozeBloodSignal( void *actor, int signal, ACT_SIGNAL_VALUE value ) ;
void MGS00_PlayerOozeBloodConstruct( MGS00_PLAYER_OOZE_BLOOD *work ) ;
void MGS00_PlayerOozeBloodDestruct( MGS00_PLAYER_OOZE_BLOOD *work,
	u_long flags ) ;
void MGS00_PlayerOozeBloodDetach( MGS00_PLAYER_OOZE_BLOOD *work ) ;
int MGS00_PlayerOozeBloodAllocBuffers( MGS00_PLAYER_OOZE_BLOOD *work,
	AN_MODEL *model ) ;
int MGS00_PlayerOozeBloodInit( MGS00_PLAYER_OOZE_BLOOD *work,
	AN_MODEL *model, int modelId ) ;
void MGS00_PlayerOozeBloodAddSignal( MGS00_PLAYER_OOZE_BLOOD *work,
	FVECTOR *position ) ;
void MGS00_PlayerOozeBloodAdd( MGS00_PLAYER_OOZE_BLOOD *work,
	FVECTOR *position, float range ) ;
void MGS00_PlayerOozeBloodClear( MGS00_PLAYER_OOZE_BLOOD *work,
	float scale ) ;
void MGS00_PlayerOozeBloodUpdate( MGS00_PLAYER_OOZE_BLOOD *work ) ;
u_long MGS00_PlayerOozeBloodCreate( AN_MODEL *model, int modelId ) ;
void MGS00_PlayerShadowConstruct( MGS00_PLAYER_SHADOW *shadow ) ;
void MGS00_PlayerShadowReleaseParts( MGS00_PLAYER_SHADOW_WORK *work ) ;
void MGS00_PlayerShadowDestruct( MGS00_PLAYER_SHADOW *shadow,
	u_long flags ) ;
int MGS00_PlayerShadowUpdateWork( MGS00_PLAYER_SHADOW_WORK *work ) ;
void MGS00_PlayerShadowUpdate( MGS00_PLAYER_SHADOW *shadow ) ;
int MGS00_PlayerShadowInit( float alpha, MGS00_PLAYER_SHADOW_WORK *work,
	AN_MODEL *model, MGS00_MOTION *motion, int *flags ) ;
u_long MGS00_PlayerShadowCreate( float alpha, AN_MODEL *model,
	MGS00_MOTION *motion, int *flags ) ;
void MGS00_PlayerShadowSetModel( u_long handle, AN_MODEL *model ) ;
void MGS00_PlayerChainConstruct( MGS00_PLAYER_CHAIN *chain ) ;
void MGS00_PlayerChainDestruct( MGS00_PLAYER_CHAIN *chain, u_long flags ) ;
int MGS00_PlayerChainInit( MGS00_PLAYER_CHAIN *chain,
	MGS00_PLAYER *player ) ;
MGS00_PLAYER_CHAIN *MGS00_PlayerChainCreate( MGS00_PLAYER *player ) ;
void MGS00_PlayerDestruct( MGS00_PLAYER *player, u_long flags ) ;
int MGS00_PlayerTargetIsValid( MGS00_PLAYER *player ) ;
void MGS00_PlayerSetEffectFlag2( u_long handle ) ;
void MGS00_PlayerResetEffectState( u_long handle ) ;
int MGS00_PlayerTargetCollisionIsActive( MGS00_PLAYER *player ) ;
int MGS00_PlayerCollisionTargetIsValid( MGS00_PLAYER *player ) ;
void MGS00_PlayerCommitAction( MGS00_PLAYER *player, int action ) ;
void MGS00_PlayerUpdateMotionState( MGS00_PLAYER *player ) ;
void MGS00_PlayerUpdateEffectState( MGS00_PLAYER *player ) ;

#endif
