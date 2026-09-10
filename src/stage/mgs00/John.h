#ifndef __MGS00_JOHN_H__
#define __MGS00_JOHN_H__

#include "player.h"
#include "enemy_messages.h"
#include "../../game/camera.h"
#include "../../include/packed_math.h"

typedef struct _MGS00_JOHN MGS00_JOHN ;

/* Rows of MGS00_JohnActions (John_actions_table.c).  A row nothing has
   named yet keeps its index in the name, next to the cluster it belongs to. */
typedef enum _MGS00_JOHN_ACTION {
	MGS00_JOHN_ACTION_IDLE = 0,
	MGS00_JOHN_ACTION_IDLE_SNAPPY = 1,
	MGS00_JOHN_ACTION_EMPTY_02 = 2,
	MGS00_JOHN_ACTION_RECOVERY_03 = 3,
	MGS00_JOHN_ACTION_MOVE_04 = 4,
	MGS00_JOHN_ACTION_LINK_REACTION = 5,
	MGS00_JOHN_ACTION_MOVE_06 = 6,
	MGS00_JOHN_ACTION_HIT = 7,
	MGS00_JOHN_ACTION_LETHAL_HIT = 8,
	MGS00_JOHN_ACTION_HIT_09 = 9,
	MGS00_JOHN_ACTION_HELD = 10,
	MGS00_JOHN_ACTION_HIT_11 = 11,
	MGS00_JOHN_ACTION_SHATTER = 12,
	MGS00_JOHN_ACTION_SHATTER_2 = 13,
	MGS00_JOHN_ACTION_KNOCKDOWN = 14,
	MGS00_JOHN_ACTION_DEATH = 15,
	MGS00_JOHN_ACTION_HIT_16 = 16,
	MGS00_JOHN_ACTION_REAPPEAR = 17,
	MGS00_JOHN_ACTION_KNOCKDOWN_18 = 18,
	MGS00_JOHN_ACTION_KNOCKDOWN_19 = 19,
	MGS00_JOHN_ACTION_STEER_MOVE = 20,
	MGS00_JOHN_ACTION_COMBAT_21 = 21,
	MGS00_JOHN_ACTION_DRAG = 22,
	MGS00_JOHN_ACTION_CROSS_GRAB = 23,
	MGS00_JOHN_ACTION_CROSS_GRAB_DRILL = 24,
	MGS00_JOHN_ACTION_COMBAT_25 = 25,
	MGS00_JOHN_ACTION_CROSS_GRAB_26 = 26,
	MGS00_JOHN_ACTION_CROSS_GRAB_27 = 27,
	MGS00_JOHN_ACTION_MOVE_28 = 28,
	MGS00_JOHN_ACTION_BURST = 29,
	MGS00_JOHN_ACTION_BURST_30 = 30,
	MGS00_JOHN_ACTION_BURST_31 = 31,
	MGS00_JOHN_ACTION_SCRIPTED_ATTACK = 32,
	MGS00_JOHN_ACTION_EMPTY_33 = 33,
	MGS00_JOHN_ACTION_EMPTY_34 = 34,
	MGS00_JOHN_ACTION_DISMEMBER = 35,
	MGS00_JOHN_ACTION_MOVE_36 = 36,
	MGS00_JOHN_ACTION_IDLE_NO_BLEND = 37,
	MGS00_JOHN_ACTION_COUNT = 38
} MGS00_JOHN_ACTION ;

/* Rows of MGS00_JohnStates (John_states.c), the think-states. */
typedef enum _MGS00_JOHN_STATE {
	MGS00_JOHN_STATE_NEUTRAL = 0,
	MGS00_JOHN_STATE_01 = 1,
	MGS00_JOHN_STATE_02 = 2,
	MGS00_JOHN_STATE_APPROACH = 3,
	MGS00_JOHN_STATE_LINK_REACTION = 4,
	MGS00_JOHN_STATE_DAMAGE = 5,
	MGS00_JOHN_STATE_KNOCKDOWN = 6,
	MGS00_JOHN_STATE_DEATH = 7,
	MGS00_JOHN_STATE_IDLE = 8,
	MGS00_JOHN_STATE_ATTACK_09 = 9,
	MGS00_JOHN_STATE_ATTACK_COMBO = 10,
	MGS00_JOHN_STATE_ATTACK_11 = 11,
	MGS00_JOHN_STATE_STEER = 12,
	MGS00_JOHN_STATE_STEER_2 = 13,
	MGS00_JOHN_STATE_GUARD = 14,
	MGS00_JOHN_STATE_15 = 15,
	MGS00_JOHN_STATE_GRAB = 16,
	MGS00_JOHN_STATE_CROSS = 17,
	MGS00_JOHN_STATE_AFTER_CROSS = 18,
	MGS00_JOHN_STATE_COUNT = 19
} MGS00_JOHN_STATE ;

typedef struct _MGS00_JOHN_COMMAND_ENTRY {
	u_int	mask ;
	int	command ;
} MGS00_JOHN_COMMAND_ENTRY ;

extern MGS00_JOHN_COMMAND_ENTRY const MGS00_JohnCommands[ 13 ] ;

typedef struct _MGS00_JOHN_METHOD_TABLE {
	MGS00_METHOD_TABLE	character ;
	ACT_METHOD_CALLBACK	updateActor ;
	ACT_METHOD_CALLBACK	dispatchInput ;
	ACT_METHOD_CALLBACK	finishInput ;
	int ( *resetPlacement )( void *object ) ;
	int ( *finishSpecial )( void *object ) ;
	void ( *applyInput )( void *object, MGS00_JOHN *john ) ;
} MGS00_JOHN_METHOD_TABLE ;

typedef char MGS00_JOHN_METHOD_TABLE_layout_check[
	offsetof( MGS00_JOHN_METHOD_TABLE, character ) == 0 ? 1 : -1 ] ;

typedef struct _MGS00_JOHN_DAMAGE {
	 	MGS00_DAMAGE_OBJECT	base ;
	 	u_int			flags ;
	 	u_int			state ;
	 	u_int			lethalHitSource ;
} MGS00_JOHN_DAMAGE ;

typedef struct _MGS00_JOHN_LINK_TARGET {
	u_long64 tag ;
	float	threshold[ 4 ] ;
	float	distance ;
	float	directionDot ;
	float	targetDirectionDot ;
	u_char	reserved24[ 0x0c ] ;
	u_int	modelResourceId ;
	MGS00_JOHN_COMMAND_ENTRY const *commands ;
	u_char	reserved38[ 8 ] ;
	FVECTOR	direction ;
} MGS00_JOHN_LINK_TARGET ;

typedef struct _MGS00_JOHN_MODEL_EFFECT {
	u_int	attachmentFlags ;
	int	attachmentCount ;
	u_int	attachmentLimit ;
	u_int	messageMask[ 8 ] ;
} MGS00_JOHN_MODEL_EFFECT ;

typedef struct _MGS00_CONTACT_FRAME {
	FMATRIX	matrix ;
	FVECTOR	hitDirection ;
	FVECTOR	normalizedHitDirection ;
	FVECTOR	targetDirection ;
	u_int	flags ;
} MGS00_CONTACT_FRAME ;

typedef struct _MGS00_CONTACT_RUNTIME {
	u_int		cooldown ;
	u_int		contactReactionCount ;
	u_int		burstReactionCount ;
	u_int		grabBurstCount ;
	u_int		damage ;
	u_int		cachedVariantId ;
	u_long64	cachedCollisionHandle ;
	u_int		cachedAttackAttributes ;
	u_int		cachedAttackSubAttributes ;
	u_long64	effectTag ;
	u_long64	committedCollisionHandle ;
	u_long64	sourceCollisionHandle ;
	u_long64	selectedCollisionHandle ;
	u_int		variantId ;
	u_int		attackAttributes ;
	u_int		attackSubAttributes ;
	u_int		groupId ;
	u_int		sourceGroupId ;
	MGS00_CONTACT_FRAME contactState ;
	u_int		historyCursor ;
	u_int		historyVariantIds[ 4 ] ;
	u_long64	historyCollisionHandles[ 4 ] ;
	u_int		historyAttackAttributes[ 4 ] ;
	u_int		historyAttackSubAttributes[ 4 ] ;
} MGS00_CONTACT_RUNTIME ;

typedef struct _MGS00_JOHN_RANGE_STATE {
	u_int			probeFlags ;
	u_int			targetFlags ;
	float			heightMinimum ;
	float			heightMaximum ;
	float			nearMinimum ;
	float			nearMaximum ;
	float			farMinimum ;
	float			farMaximum ;
	float			searchDistance ;
	int			directionState ;
	u_int			persistenceCounter ;
	u_int			collisionMask ;
	FVECTOR			localProbe[ 3 ] ;
	FVECTOR			worldProbe[ 3 ] ;
	FVECTOR			steeringSource ;
	FMATRIX			matrix ;
	MGS00_CONTACT_RUNTIME	runtime ;
} MGS00_JOHN_RANGE_STATE ;

typedef char MGS00_CONTACT_RUNTIME_layout_check[
	sizeof( MGS00_CONTACT_FRAME ) == 0x80 &&
	sizeof( MGS00_CONTACT_RUNTIME ) == 0x140 &&
	offsetof( MGS00_CONTACT_FRAME, flags ) == 0x70 &&
	offsetof( MGS00_CONTACT_RUNTIME, contactState ) == 0x60 &&
	offsetof( MGS00_CONTACT_RUNTIME, historyCursor ) == 0xe0 &&
	offsetof( MGS00_CONTACT_RUNTIME, historyCollisionHandles ) == 0xf8 &&
	sizeof( MGS00_JOHN_RANGE_STATE ) == 0x220 ? 1 : -1 ] ;

typedef struct _MGS00_JOHN_ENEMY_WORK {
	u_int		counterSet0[ 4 ] ;
	union {
		u_int	counterSet1[ 4 ] ;
		struct {
			float	poseFade ;
			u_int	reserved[ 3 ] ;
		} action10 ;
	} ;
	FVECTOR		vector[ 2 ] ;
	FMATRIX		matrix ;
} MGS00_JOHN_ENEMY_WORK ;

typedef struct _MGS00_JOHN_STATE12_OSCILLATOR {
	int counter ;
	int delay ;
	int inactive ;
	float yawDegrees ;
} MGS00_JOHN_STEER_OSCILLATOR ;

typedef struct _MGS00_JOHN_MOVEMENT_CONFIG {
	float	distance ;
	float	scale ;
	float	height ;
	float	weight ;
	float	minimumBlend ;
	float	maximumBlend ;
} MGS00_JOHN_MOVEMENT_CONFIG ;

typedef struct _MGS00_JOHN_EFFECT_STATE {
	struct _MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *recovery ;
	/* Low-health recovery script: phase advances one step per callback,
	   timer opens a one-tick window in phase 2, flags is a one-shot bit. */
	u_int	phase ;
	u_int	timer ;
	u_int	state0c ;
	u_int	flags ;
	u_int	state14 ;
} MGS00_JOHN_EFFECT_STATE ;

typedef struct _MGS00_JOHN_PATH {
	int		index ;
	int		count ;
	float		distance ;
	float		angleStep ;
	float		limit ;
	u_char		reserved14[ 0x0c ] ;
	FVECTOR	start ;
	FVECTOR	step ;
	FVECTOR	direction ;
	FVECTOR	directionChoice[ 2 ] ;
	FVECTOR	probeChoice[ 2 ] ;
} MGS00_JOHN_PATH ;

typedef struct _MGS00_JOHN_TAIL {
	MGS00_ENEMY_MOVEMENT	control ;
	/* Sword visibility for tail.model[ N ] / swordEffect[ N ]: >0 shows the
	   sword, <0 hides it, 0 leaves it alone. Note the declaration order is
	   the reverse of the index - swordVisible1 comes first. */
	 	u_int		swordVisible1 ;
	 	u_int		swordVisible0 ;
	 	float		materialFade ;
	 	FVECTOR		messageVector0 ;
	 	FVECTOR		messageVector1 ;
	 	float		bladeFade ;
	 	u_int		reserved64 ;
	 	u_long64	poseCopyHandle ;
	 	u_long64	swordEffect[ 2 ] ;
	 	u_long64	bladeEffect[ 2 ] ;
	 	u_long64	effectHandle[ 3 ] ;
	 	float		bladeValue[ 2 ] ;
	 	u_long64	modelEffectHandle ;
	 	AN_MODEL_PART	*headPart ;
	 	AN_MODEL_PART	*openHeadPart ;
	 	AN_MODEL	*model[ 2 ] ;
	 	u_char		reservedc8[ 8 ] ;
} MGS00_JOHN_TAIL ;

struct _MGS00_JOHN {
	 	MGS00_CHARACTER		character ;
	 	MGS00_JOHN_ENEMY_WORK	enemyWork ;
	 	int			debugId ;
	 	MGS00_STATE_MACHINE	stateMachine ;
	 	MGS00_JOHN_RANGE_STATE	rangeState ;
		float			playerDistance ;
		float			playerDirectionDot ;
		float			playerFacingDot ;
		int			actionCooldown ;
		float			recoveryState ;
	 	int			frameLimit ;
	 	u_int			resetCounter ;
	 	float			resetValue ;
	 	u_int			resetFlags ;
	 	u_char			reserveddf4[ 4 ] ;
	 	u_long64		linkedTag ;
	 	u_long64		linkedState ;
	 	u_long64		sourceTag ;
	 	u_int			sourceState ;
	 	u_char			reservede14[ 0x0c ] ;
	 	MGS00_JOHN_MOVEMENT_CONFIG movementConfig ;
	 	u_char			reservede38[ 8 ] ;
	 	MGS00_JOHN_MODEL_EFFECT	modelEffect ;
	 	u_char			reservede6c[ 4 ] ;
	 	MGS00_JOHN_LINK_TARGET	linkTarget ;
	 	FVECTOR			messagePosition ;
	MGS00_ENEMY_PLACEMENT	initParam ;
	 	u_char			jointMap[ 8 ] ;
	 	MGS00_JOHN_STEER_OSCILLATOR steeringOscillator ;
	 	int			initialPlacementPending ;
	 	MGS00_JOHN_EFFECT_STATE	effectState ;
	 	MGS00_ATTACK_VOLUME	*attackVolume ;
	 	u_char			reservedf14[ 0x0c ] ;
	 	MGS00_JOHN_PATH		path ;
	 	FVECTOR			pathPosition ;
	 	CAM_ATTACH_TARGET	cameraTarget ;
	 	MGS00_JOHN_DAMAGE	damage ;
	 	u_char			reserved1338[ 8 ] ;
	 	MGS00_JOHN_TAIL		tail ;
} ;

typedef char MGS00_JOHN_character_base_check[
	offsetof( MGS00_JOHN, character ) == 0 ? 1 : -1 ] ;

/* Commits a resolved collision object as the grab target; returns 0 when the
   contact runtime rejects it. */
int MGS00_JohnTryGrabbedTarget( MGS00_JOHN *john, COL_OBJ *target ) ;

int MGS00_JohnInvokeResetPlacement( MGS00_JOHN *john ) ;
int MGS00_JohnInvokeFinishSpecial( MGS00_JOHN *john ) ;
void MGS00_JohnInvokeInput( MGS00_JOHN *john ) ;

void MGS00_JohnConstruct( MGS00_JOHN *john ) ;
void MGS00_EnemyConstruct( MGS00_JOHN *john ) ;
void MGS00_EnemyDestruct( MGS00_JOHN *john, u_long flags ) ;
void MGS00_EnemyResetCollisionTransforms( MGS00_JOHN *john,
	FMATRIX *matrix ) ;
void MGS00_JohnResetCollisionTransforms( MGS00_JOHN *john,
	FMATRIX *matrix ) ;
void MGS00_JohnRangeConstruct( MGS00_JOHN_RANGE_STATE *range ) ;
void MGS00_JohnInitRange( float nearDistance, float farDistance,
	float height, float limit, MGS00_JOHN_RANGE_STATE *range,
	u_int extent ) ;
int MGS00_JohnSetRangeTarget( MGS00_CONTACT_RUNTIME *runtime,
	u_long64 target ) ;
void MGS00_JohnDestroy( void *object, u_long flags ) ;
void MGS00_JohnResetFields( MGS00_JOHN *john ) ;
int MGS00_JohnInit( MGS00_JOHN *john, u_long64 group, int value0,
	int index, int value1, MGS00_ENEMY_PLACEMENT const *param,
	FVECTOR const *position ) ;
void MGS00_JohnLoadResources( MGS00_JOHN *john ) ;
u_long64 MGS00_JohnCreateModelEffect( AN_MODEL *model,
	MGS00_JOHN_MODEL_EFFECT *effect ) ;
void MGS00_JohnStopModelEffect( u_long64 handle ) ;
void MGS00_JohnEnableModels( MGS00_JOHN *john ) ;
void MGS00_JohnResetSwordAttachments( MGS00_JOHN *john ) ;
void MGS00_JohnReleaseEffects( MGS00_JOHN *john ) ;
void MGS00_JohnSetHeadNormal( MGS00_JOHN *john, int normal ) ;
void MGS00_JohnSetHeadBloodHidden( MGS00_JOHN *john, int hidden ) ;
void MGS00_JohnEnableDamageCollision( MGS00_JOHN *john ) ;

void MGS00_JohnDisableDamageCollision( MGS00_JOHN *john ) ;

void MGS00_JohnEnableCollisions( MGS00_JOHN *john ) ;
void MGS00_CharacterEnableBodyCollision( MGS00_CHARACTER *character ) ;

int MGS00_JohnReceiveMessage( int message, MGS00_JOHN *john,
	FX_OBJTAG const *sourceTag, void const *data, void const *extra,
	void const *context ) ;
void MGS00_JohnResolveCollision( COL_OBJ *collision, COL_OBJ *other ) ;
void MGS00_JohnApplyCollisionPush( COL_OBJ *source, COL_OBJ *target ) ;
void MGS00_JohnUpdateDamageFade( MGS00_JOHN *john ) ;

int MGS00_JohnTryCollisionReaction( MGS00_JOHN *john,
	COL_OBJ *collision ) ;
int MGS00_JohnCheckPlayerInteraction( MGS00_JOHN *john ) ;
int MGS00_JohnSelectMovementMotion( MGS00_JOHN *john,
	MGS00_JOHN_MOVEMENT_CONFIG *config, int *motionNo ) ;

void MGS00_EnemyResetJohn( MGS00_JOHN *john,
	MGS00_JOHN_COMMAND_ENTRY const *commands ) ;
u_long MGS00_JohnCreate( u_long64 group, int value0, int index,
	int value1, short value2, u_int value3, FVECTOR const *position ) ;
u_long MGS00_NewJohn( void ) ;

#endif
