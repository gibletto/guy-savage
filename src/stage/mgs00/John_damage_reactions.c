/* The effect actors John spawns when he takes damage - model, distance and
   joint reaction effects, the heavy-reaction setup and the damage fade - and
   the actions that drive them: the hit dispatcher 7, shatter 12/13, death 15,
   berserk reappearance 17 and dismemberment 35.  Idle 0 and the recovery pair
   3/5 sit here too because they share these file-local helpers. */
#include "John_sword_attachment.h"
#include "pc_runtime.h"
#include "John_damage_reactions.h"
#include "John_geometry.h"
#include "John_reaction_effects.h"
#include "John_link.h"
#include "John_states.h"
#include "break_callback.h"
#include "break_callback_splatter.h"
#include "frame_feedback_ash.h"
#include "frame_feedback_effects.h"
#include "frame_feedback_impact.h"
#include "frame_feedback_joint.h"
#include "script_lists.h"
#include "stage_math.h"
#include "../../game/camera.h"
#include "../../game/game.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include <stdio.h>
#include <stdlib.h>
#include "player.h"
#include "John_combat.h"
#include "John.h"

static u_long MGS00_NewJohnReactionModelEffect( AN_MODEL *model,
	u_int modelId, int duration, int flags, int mode, int value ) ;

static u_long MGS00_NewJohnReactionDistanceEffect( float distance,
	FVECTOR const *position ) ;
static void MGS00_JohnConfigureHeavyReaction( MGS00_JOHN *john,
	int enabled ) ;

static int MGS00_InitJohnReactionModelEffect( void *work,
	AN_MODEL *model, u_int modelId, int duration, int flags ) ;

void MGS00_InitializeReactionEffectSystem( void ) ;

int MGS00_InitJohnReactionDistanceEffect( float distance,
	void *work, FVECTOR const *position, int count, int life ) ;

typedef struct _MGS00_JOHN_ACTION_MODEL_MOTION_WORK {
	ACT_NODE	actor ;
	AN_MODEL	*model ;
	int		counter ;
	u_char		reserved48[ 8 ] ;
} MGS00_JOHN_ACTION_MODEL_MOTION_WORK ;

static void john_action_model_motion_update( void *object ) ;
static void john_action_model_motion_destruct( void *object, u_long flags ) ;

static ACT_VTABLE const JohnActionModelMotionMethodTable = {
	.destroy = john_action_model_motion_destruct,
	.update = john_action_model_motion_update
} ;

typedef struct _MGS00_JOHN_REACTION_MODEL_WORK {
	ACT_NODE actor ;
	AN_MODEL *model ;
	FMATRIX *sourceMatrix ;
	FMATRIX *rotationMatrix ;
	u_int modelId ;
	u_long64 flags ;
	int duration ;
	int timer ;
} MGS00_JOHN_REACTION_MODEL_WORK ;

static void john_reaction_model_update( void *object ) ;
static void john_reaction_model_destruct( void *object, u_long flags ) ;

static ACT_VTABLE const JohnReactionModelMethodTable = {
	.destroy = john_reaction_model_destruct,
	.update = john_reaction_model_update
} ;

typedef struct _MGS00_JOHN_REACTION_DISTANCE_WORK {
	ACT_NODE actor ;
	FVECTOR origin ;
	struct _MGS00_JOHN_REACTION_DISTANCE_PARTICLE *particle ;
	int life ;
	int count ;
	int timer ;
} MGS00_JOHN_REACTION_DISTANCE_WORK ;

typedef struct _MGS00_JOHN_REACTION_DISTANCE_PARTICLE {
	int age ;
	int resetAge ;
	GS_MESH_PART *part ;
	COL_POLY *polygon ;
	FVECTOR hit ;
	FVECTOR direction ;
} MGS00_JOHN_REACTION_DISTANCE_PARTICLE ;

static void john_reaction_distance_update( void *object ) ;
static void john_reaction_distance_destruct( void *object, u_long flags ) ;

ACT_VTABLE const MGS00_JohnReactionDistanceMethodTable = {
	.destroy = john_reaction_distance_destruct,
	.update = john_reaction_distance_update
} ;

typedef struct _MGS00_JOHN_REACTION_ATTRIBUTE {
	short r, g, b, a ;
	short u, v, q, adc ;
} MGS00_JOHN_REACTION_ATTRIBUTE ;

typedef struct {
	int initialized ;
	DECL_ALIGN16 FVECTOR vertex[ 32 ] ALIGN16 ;
	MGS00_JOHN_REACTION_ATTRIBUTE attribute[ 2 ][ 32 ] ;
} JOHN_REACTION_GEOMETRY ;

static JOHN_REACTION_GEOMETRY ReactionGeometry ;
static FVECTOR const RecoveryMaximum = { 450.0F, 800.0F, 450.0F, 1.0F } ;
static FVECTOR const RecoveryMinimum = { -450.0F, -800.0F, -450.0F, 1.0F } ;

typedef char john_reaction_geometry_layout_check[
	sizeof( JOHN_REACTION_GEOMETRY ) == 0x610 &&
	offsetof( JOHN_REACTION_GEOMETRY, vertex ) == 0x10 &&
	offsetof( JOHN_REACTION_GEOMETRY, attribute ) == 0x210 ? 1 : -1 ] ;

void MGS00_ResetReactionGeometry( void )
{
	memset( &ReactionGeometry, 0, sizeof( ReactionGeometry ) ) ;
}

void MGS00_EnsureReactionEffectSystem( void )
{
	if( !ReactionGeometry.initialized ) MGS00_InitializeReactionEffectSystem() ;
}

static void john_action_model_motion_construct(
	MGS00_JOHN_ACTION_MODEL_MOTION_WORK *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &JohnActionModelMotionMethodTable ;
}

void MGS00_JohnReactionDistanceConstruct( void *object )
{
	MGS00_JOHN_REACTION_DISTANCE_WORK *work ;

	work = ( MGS00_JOHN_REACTION_DISTANCE_WORK * )object ;
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &MGS00_JohnReactionDistanceMethodTable ;
	work->particle = NULL ;
}

static void john_reaction_model_construct(
	MGS00_JOHN_REACTION_MODEL_WORK *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &JohnReactionModelMethodTable ;
	work->sourceMatrix = NULL ;
	work->rotationMatrix = NULL ;
}

static void john_action_model_motion_release( void *object )
{
	( void )object ;
}

static int john_action_model_motion_init(
	MGS00_JOHN_ACTION_MODEL_MOTION_WORK *work,
	AN_MODEL *model )
{
	work->model = model ;
	work->counter = 0 ;
	return 0 ;
}

static float *john_action_recovery_state( MGS00_JOHN *john )
{
	return &john->recoveryState ;
}

static u_int john_action_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float john_action_random_unit( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( john_action_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float john_action_random_signed( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( john_action_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static float john_action_length_squared( FVECTOR const *vector )
{
	return vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
}

static float john_action_dot( FVECTOR const *left, FVECTOR const *right )
{
	return left->vx * right->vx + left->vy * right->vy +
		left->vz * right->vz ;
}

static void john_action_scale_vector( FVECTOR *vector, float scale )
{
	vector->vx *= scale ;
	vector->vy *= scale ;
	vector->vz *= scale ;
	vector->vw *= scale ;
}

static void john_action_cross( FVECTOR *result, FVECTOR const *left,
	FVECTOR const *right )
{
	result->vx = left->vy * right->vz - left->vz * right->vy ;
	result->vy = left->vz * right->vx - left->vx * right->vz ;
	result->vz = left->vx * right->vy - left->vy * right->vx ;
	result->vw = 0.0F ;
}

static void john_action_normalize( FVECTOR *vector )
{
	float inverse ;

	inverse = 1.0F / sqrtf( john_action_length_squared( vector ) ) ;
	vector->vx *= inverse ;
	vector->vy *= inverse ;
	vector->vz *= inverse ;
}

static void john_reaction_distance_update( void *object )
{
	MGS00_JOHN_REACTION_DISTANCE_WORK *work = object ;

	MGS00_JOHN_REACTION_DISTANCE_PARTICLE *particle ;
	FMATRIX const *camera ;
	GS_MESH_PART *part ;
	FVECTOR axis ;
	u_int seed ;
	int expired, i ;

	if( work->count > 0 ){
		work->count-- ;
		if( work->count > 0 ) return ;
		particle = work->particle ;
		for( i = 0 ; i < 40 ; i++, particle++ ){
			particle->part->flags &= ~DG_PRIM2_INVISIBLE ;
		}
		return ;
	}

	work->timer += 5 ;
	if( work->timer >= 151 ){
		seed = john_action_random() ;
		SD_Play3DObject( ( seed & 0x10000U ) != 0 ?
			0x0a0010d4U : 0x0a0010d7U,
			NULL, NULL, &work->origin, NULL ) ;
		work->timer = 0 ;
	}

	camera = ( FMATRIX const * )CAM_GetMatrixPtr() ;
	particle = work->particle ;
	expired = 40 ;
	for( i = 0 ; i < 40 ; i++, particle++ ){
		part = particle->part ;
		part->bufferClock = 1 - part->bufferClock ;
		john_action_cross( &axis,
			&part->local.row[ 1 ],
			&camera->row[ 2 ] ) ;
		if( john_action_length_squared( &axis ) > 1.0e-12F ){
			john_action_normalize( &axis ) ;
		}
		part->local.row[ 0 ] = axis ;
		john_action_cross( &axis,
			&part->local.row[ 0 ],
			&part->local.row[ 1 ] ) ;
		if( john_action_length_squared( &axis ) > 1.0e-12F ){
			john_action_normalize( &axis ) ;
		}
		part->local.row[ 2 ] = axis ;
		part->local.m[ 3 ][ 1 ] -= 200.0F ;

		particle->age-- ;
		if( particle->age > 0 ) continue ;
		if( work->life <= 0 ){
			part->flags |= DG_PRIM2_INVISIBLE ;
		}else{
			part->local.row[ 3 ] = particle->direction ;
			particle->age = particle->resetAge ;
		}
		expired-- ;
	}
	work->life-- ;
	if( work->life >= 0 ) return ;
	work->life = -1 ;
	if( expired <= 0 ) ACT_DestroyNode( &work->actor ) ;
}

static void john_reaction_distance_release(
	MGS00_JOHN_REACTION_DISTANCE_WORK *work )
{
	MGS00_JOHN_REACTION_DISTANCE_PARTICLE *particle ;
	int i ;

	particle = work->particle ;
	if( particle == NULL ) return ;
	for( i = 0 ; i < 40 && particle->part != NULL ; i++, particle++ ){
		TEX_ReleaseTexturePage( particle->part ) ;
		GS_FreeMeshPart( particle->part ) ;
	}
	MEM_Free( work->particle ) ;
}

static void john_reaction_distance_destruct( void *object,
	u_long flags )
{
	MGS00_JOHN_REACTION_DISTANCE_WORK *work = object ;

	work->actor.vtable = &MGS00_JohnReactionDistanceMethodTable ;
	john_reaction_distance_release( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( work ) ;
	}
}

int MGS00_JohnFaceTargetPoint( float rate,
	MGS00_CHARACTER *character, FVECTOR const *target )

{
	FMATRIX	basis ;
	FVECTOR	position ;
	FVECTOR	direction ;
	FVECTOR	up ;
	FVECTOR	side ;
	FVECTOR	forward ;
	FVECTOR	currentQuat ;
	FVECTOR	targetQuat ;
	float	distanceSquared ;
	float	dot ;

	position = character->worldMatrix.row[ 3 ] ;
	direction.vx = target->vx - position.vx ;
	direction.vy = target->vy - position.vy ;
	direction.vz = target->vz - position.vz ;
	direction.vw = 0.0F ;
	distanceSquared = john_action_length_squared( &direction ) ;
	if( distanceSquared < 0.001F ) return -1 ;
	if( distanceSquared > 1.0e-12F ) john_action_normalize( &direction ) ;
	if( distanceSquared > 1000000.0F ){
		dot = direction.vy ;
		if( dot < 0.0F ) dot = -dot ;
		if( dot > 0.866F ) return -1 ;
	}
	memset( &basis, 0, sizeof( basis ) ) ;
	basis.m[ 0 ][ 0 ] = 1.0F ;
	basis.m[ 1 ][ 1 ] = 1.0F ;
	basis.m[ 2 ][ 2 ] = 1.0F ;
	basis.m[ 3 ][ 3 ] = 1.0F ;
	basis.row[ 2 ] = direction ;
	memset( &up, 0, sizeof( up ) ) ;
	up.vy = 1.0F ;
	john_action_cross( &side, &up, &direction ) ;
	john_action_cross( &forward, &side, &up ) ;
	if( side.vx != 0.0F || side.vy != 0.0F || side.vz != 0.0F ){
		john_action_normalize( &side ) ;
		john_action_normalize( &forward ) ;
		basis.row[ 0 ] = side ;
		basis.row[ 1 ] = up ;
		basis.row[ 2 ] = forward ;
	}
	MT_MatrixToQuat( &currentQuat, &character->worldMatrix ) ;
	MT_MatrixToQuat( &targetQuat, &basis ) ;
	MT_QuatSlerp( rate, &targetQuat, &currentQuat, &targetQuat ) ;
	MT_QuatNormalize( &targetQuat, &targetQuat ) ;
	MT_QuatToMatrix( &character->worldMatrix, &targetQuat ) ;
	character->worldMatrix.row[ 3 ] = position ;
	dot = john_action_dot(
		&character->worldMatrix.row[ 2 ],
		&basis.row[ 2 ] ) ;
	return dot > 0.9961F ;
}

static void john_action_disable_models( MGS00_JOHN *john )

{
	AN_MODEL	*model ;
	int	i ;

	model = john->character.model ;
	if( model != NULL ) model->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
	for( i = 0 ; i < 2 ; i++ ){
		model = john->tail.model[ i ] ;
		model->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
	}
}

static void john_action_model_motion_destruct( void *object, u_long flags )

{
	MGS00_JOHN_ACTION_MODEL_MOTION_WORK *work = object ;

	work->actor.vtable = &JohnActionModelMotionMethodTable ;
	john_action_model_motion_release( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		if( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
			MEM_Free( work ) ;
		}
	}
}

static void john_action_model_motion_update( void *object )

{
	MGS00_JOHN_ACTION_MODEL_MOTION_WORK *work = object ;

	FMATRIX const *camera ;
	AN_MODEL *model ;
	FVECTOR position ;
	FVECTOR direction ;
	FVECTOR const *jointPosition ;
	float lengthSquared ;
	float inverse ;
	int joint ;
	int i ;

	camera = ( FMATRIX const * )CAM_GetMatrixPtr() ;
	model = work->model ;
	for( i = 1 ; i >= 0 ; i-- ){
		random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
		joint = ( int )( ( random_seed >> 8 ) % model->matrixCount ) ;
		jointPosition = &model->worldMats[ joint ].row[ 3 ] ;
		direction.vx = camera->m[ 3 ][ 0 ] - jointPosition->vx ;
		direction.vy = camera->m[ 3 ][ 1 ] - jointPosition->vy ;
		direction.vz = camera->m[ 3 ][ 2 ] - jointPosition->vz ;
		direction.vw = camera->m[ 3 ][ 3 ] - jointPosition->vw ;
		lengthSquared = direction.vx * direction.vx +
			direction.vy * direction.vy + direction.vz * direction.vz ;
		if( lengthSquared > 1.0e-12F ){
			inverse = 1.0F / sqrtf( lengthSquared ) ;
			direction.vx *= inverse ;
			direction.vy *= inverse ;
			direction.vz *= inverse ;
			direction.vw *= inverse ;
		}
		position.vx = jointPosition->vx + direction.vx * 500.0F ;
		position.vy = jointPosition->vy + direction.vy * 500.0F ;
		position.vz = jointPosition->vz + direction.vz * 500.0F ;
		position.vw = jointPosition->vw + direction.vw * 500.0F ;
		MGS00_EmitFragmentMark( &position, 0x80000000U ) ;
	}
	model->createFlags |= DG_EVMOBJ_INVISIBLE ;
	work->counter++ ;
	if( work->counter > 60 ){
		model->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
		ACT_DestroyNode( &work->actor ) ;
	}
}

static u_long john_action_create_model_motion_actor( AN_MODEL *model )

{
	MGS00_JOHN_ACTION_MODEL_MOTION_WORK *work ;
	u_long handle ;

	work = MEM_Alloc( sizeof( *work ), 2, 16 ) ;
	if( work == NULL ) return 0 ;
	john_action_model_motion_construct( work ) ;
	handle = ACT_CreateNode( &work->actor, 6, 128, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	john_action_model_motion_init( work, model ) ;
	return handle ;
}

static void john_action_hide_collision( MGS00_JOHN *john )

{
	MGS00_JohnDisableDamageCollision( john ) ;
	john->character.collisionBody.frame_flags |= COL_FRAME_DISABLED ;
	john->character.collisionSensor.frame_flags |= COL_FRAME_DISABLED ;
}

static void john_action_reset_collision( MGS00_JOHN *john )

{
	FMATRIX matrix ;

	john->character.collisionDamage.frame_flags = COL_FRAME_DISABLED ;
	john->character.collisionBody.frame_flags = COL_FRAME_DISABLED ;
	john->character.collisionSensor.frame_flags = COL_FRAME_DISABLED ;
	john->character.collisionDamage.ignoredAttackAttributes = 0 ;
	memset( &matrix, 0, sizeof( matrix ) ) ;
	matrix.m[ 0 ][ 0 ] = 1.0F ;
	matrix.m[ 1 ][ 1 ] = 1.0F ;
	matrix.m[ 2 ][ 2 ] = 1.0F ;
	matrix.m[ 3 ][ 0 ] = 10000.0F ;
	matrix.m[ 3 ][ 1 ] = -10000.0F ;
	matrix.m[ 3 ][ 2 ] = 10000.0F ;
	matrix.m[ 3 ][ 3 ] = 1.0F ;
	COL_SetTransform( &john->character.collisionDamage,
		&matrix ) ;
	COL_SetTransform( &john->character.collisionBody,
		&matrix ) ;
	COL_SetTransform( &john->character.collisionSensor,
		&matrix ) ;
}

static int john_action_invoke_finish_special( MGS00_JOHN *john )

{

	DBG_Printf( "ENE_HUMAN::Go2Unreal\n" ) ;
	if( ( john->character.damage->flags & 4 ) != 0 ) return 0 ;
	return MGS00_JohnInvokeFinishSpecial( john ) ;
}

static int john_action_commit_placement( MGS00_JOHN *john )

{

	DBG_Printf( "ENE_HUMAN::Go2Active\n" ) ;
	if( john->character.damage->current == 0 ) return 0 ;
	memcpy( &john->character.origin,
		john->character.worldMatrix.m[ 3 ], 12 ) ;
	memcpy( &john->character.position,
		john->character.worldMatrix.m[ 3 ], 12 ) ;
	memcpy( &john->character.previousPosition,
		john->character.worldMatrix.m[ 3 ], 12 ) ;
	return MGS00_JohnInvokeResetPlacement( john ) ;
}

static void john_action_finish_special( MGS00_JOHN *john )

{
	john->character.groundLockB = 0 ;
	john_action_invoke_finish_special( john ) ;
}

static void john_action_spawn_ash( MGS00_JOHN *john )

{
	u_int textureId ;

	textureId = STR_Strcode( ( u_char const * )"ash02_alpx2" ) ;
	MGS00_NewModelAsh( john->character.model,
		john->linkTarget.modelResourceId, textureId, 0x00202020U ) ;
}

int MGS00_SubtractDamage( MGS00_DAMAGE_STATE *damage,
	int value, int amount )
{
	( void )amount ;
	damage->current -= value ;
	if( damage->current > 0 ) return 0 ;
	damage->current = 0 ;
	return 1 ;
}

int MGS00_JohnApplyDamage( MGS00_JOHN_DAMAGE *status,
	int amount, u_int exhaustedState )
{
	if( GS_Environment( "GS_TRACE_JOHN_HP" ) != NULL )
		fprintf( stderr, "[john-hp] frame=%u id=%p amount=%d hp=%d/%d suppress=%d flags=%x\n",
			ACT_FrameCount, ( void * )status, amount, status->base.state.current,
			status->base.state.maximum, status->base.state.hitSuppressionTime,
			status->base.state.flags ) ;
	if( status->base.state.current <= 0 ) return 1 ;
	if( amount < 0 ){
		status->base.state.current = status->base.state.maximum < 0 ?
			status->base.state.maximum : 0 ;
	}else{
		MGS00_SubtractDamage( &status->base.state, amount, amount ) ;
	}
	if( status->base.state.current > 0 ) return 0 ;
	status->lethalHitSource = exhaustedState ;
	return 1 ;
}

void MGS00_JohnPlayFallSound( MGS00_JOHN *john, u_int value )

{
	u_int soundId ;

	switch( value % 5 ){
	case 0:
		soundId = 4129 ;
		break ;
	case 1:
		soundId = 4130 ;
		break ;
	case 2:
		soundId = 4131 ;
		break ;
	case 3:
		soundId = 4132 ;
		break ;
	default:
		soundId = 4096 ;
		break ;
	}
	SD_Play3DObject( soundId,
		( void * )( size_t )john->character.daemonSlot, NULL,
		&john->character.worldMatrix.row[ 3 ], NULL ) ;
}

static int MGS00_InitJohnReactionModelEffect( void *object,
	AN_MODEL *model, u_int modelId, int duration, int flags )

{
	MGS00_JOHN_REACTION_MODEL_WORK *work ;
	FMATRIX *source ;
	FMATRIX *rotation ;
	FVECTOR offset ;
	FVECTOR velocity ;
	FVECTOR line[ 3 ] ;
	FVECTOR hit ;
	COL_POLY *polygon ;
	u_long child ;
	u_int seed ;
	float angle ;
	int scatterCount ;
	int divisor ;
	int index ;
	int i ;

	work = ( MGS00_JOHN_REACTION_MODEL_WORK * )object ;
	work->flags = ( u_int )flags ;
	work->timer = duration ;
	work->modelId = modelId ;
	work->duration = duration ;
	work->model = model ;
	work->sourceMatrix = ( FMATRIX * )MEM_Alloc(
		( u_int )( model->matrixCount * sizeof( FMATRIX ) ), 2, 16 ) ;
	work->rotationMatrix = ( FMATRIX * )MEM_Alloc(
		( u_int )( model->matrixCount * sizeof( FMATRIX ) ), 2, 16 ) ;
	if( work->sourceMatrix == NULL || work->rotationMatrix == NULL ) return -1 ;
	for( i = 0 ; i < model->matrixCount ; i++ ){
		source = &work->sourceMatrix[ i ] ;
		rotation = &work->rotationMatrix[ i ] ;
		*source = model->worldMats[ i ] ;
		memset( rotation, 0, sizeof( *rotation ) ) ;
		rotation->m[ 0 ][ 0 ] = 1.0F ;
		rotation->m[ 1 ][ 1 ] = 1.0F ;
		rotation->m[ 2 ][ 2 ] = 1.0F ;
		rotation->m[ 3 ][ 3 ] = 1.0F ;
		angle = ( john_action_random_unit() * 16.0F - 8.0F ) *
			3.1415927F / 180.0F ;
		MT_RotMatrixY( rotation, rotation, angle ) ;
		angle = ( john_action_random_unit() * 16.0F - 8.0F ) *
			3.1415927F / 180.0F ;
		MT_RotMatrixX( rotation, rotation, angle ) ;
		angle = ( john_action_random_unit() * 16.0F - 8.0F ) *
			3.1415927F / 180.0F ;
		MT_RotMatrixZ( rotation, rotation, angle ) ;
		rotation->m[ 3 ][ 0 ] = john_action_random_unit() * 64.0F - 32.0F ;
		rotation->m[ 3 ][ 1 ] =
			( john_action_random_unit() * 64.0F - 16.0F ) * 2.0F ;
		rotation->m[ 3 ][ 2 ] = john_action_random_unit() * 64.0F - 32.0F ;
	}
	for( i = 0 ; i < model->n_parts ; i++ ){
		if( ( model->jointMask & ( ( u_long64 )1 << i ) ) != 0 ) continue ;
		child = MGS00_NewJohnReactionJointModel( model, modelId,
			duration, i, work->sourceMatrix, work->rotationMatrix ) ;
		if( child != 0 ) ACT_AddChildActor( work->actor.handle, child ) ;
	}
	scatterCount = ( int )( john_action_random() % 6U ) + 6 ;
	for( i = 0 ; i < scatterCount ; i++ ){
		offset.vx = john_action_random_unit() * 96.0F - 48.0F ;
		offset.vy = john_action_random_unit() * 256.0F - 48.0F ;
		offset.vz = john_action_random_unit() * 96.0F - 48.0F ;
		seed = john_action_random() ;
		divisor = ( int )( seed & 7U ) + 8 ;
		seed = john_action_random() ;
		index = ( int )( seed % ( u_int )divisor ) ;
		MGS00_NewJohnReactionScatter( 80.0F, 120.0F,
			&model->worldMats[ 1 ].row[ 3 ], divisor,
			NULL, NULL, &offset, index, 1 ) ;
	}
	velocity.vx = 0.0F ;
	velocity.vy = -1.0F ;
	velocity.vz = 0.0F ;
	velocity.vw = 1.0F ;
	line[ 0 ] = model->local.row[ 3 ] ;
	line[ 1 ] = line[ 0 ] ;
	line[ 1 ].vy -= 3000.0F ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	polygon = COL_LineCheck( line, &hit, 0 ) ;
	if( polygon != NULL ){
		MGS00_NewBloodDecal( 500.0F, &hit, &velocity, polygon,
			1, 4, 4, 1, STR_Strcode( ( u_char const * )
				"blood_03_alp" ) ) ;
	}
	SD_Play3DObject( 4096, NULL, NULL,
		( FVECTOR * )&model->local, NULL ) ;
	SD_Play3DObject( 4114, NULL, NULL,
		( FVECTOR * )&model->local, NULL ) ;
	return 0 ;
}

static void john_reaction_model_destruct( void *object, u_long flags )

{
	MGS00_JOHN_REACTION_MODEL_WORK *work = object ;

	work->actor.vtable = &JohnReactionModelMethodTable ;
	if( work->sourceMatrix != NULL ) MEM_Free( work->sourceMatrix ) ;
	if( work->rotationMatrix != NULL ) MEM_Free( work->rotationMatrix ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( work ) ;
	}
}

static void john_reaction_model_update( void *object )

{
	MGS00_JOHN_REACTION_MODEL_WORK *work = object ;

	static FVECTOR const scaleBase = { 0.8F, 0.8F, 0.8F, 0.0F } ;
	static FVECTOR const scaleRange = { 1.2F, 1.2F, 1.2F, 0.0F } ;
	AN_MODEL *model ;
	FMATRIX *source ;
	FMATRIX *rotation ;
	FVECTOR translation ;
	FVECTOR debrisOffset ;
	FVECTOR debrisPosition ;
	FVECTOR direction ;
	FVECTOR velocity ;
	u_long child ;
	u_int debrisModel ;
	u_int seed ;
	int listCount ;
	int selector ;
	int elapsed ;
	int i ;

	work->duration -= 5 ;
	if( work->duration < 0 ){
		if( work->duration < -3000 ) ACT_DestroyNode( &work->actor ) ;
		return ;
	}
	model = work->model ;
	if( work->duration == work->timer - 150 ){
		SD_Play3DObject( 4102, NULL, NULL,
			&model->local.row[ 3 ], NULL ) ;
	}

	debrisOffset.vx = 0.0F ;
	debrisOffset.vy = 0.0F ;
	debrisOffset.vz = 0.0F ;
	debrisOffset.vw = 1.0F ;
	for( i = 0 ; i < model->matrixCount ; i++ ){
		if( ( work->flags & ( ( u_long64 )1 << ( i & 63 ) ) ) != 0 )
			continue ;
		source = &work->sourceMatrix[ i ] ;
		rotation = &work->rotationMatrix[ i ] ;
		translation = source->row[ 3 ] ;
		MT_MulMatrix( source, rotation, source ) ;
		source->m[ 3 ][ 0 ] = translation.vx + rotation->m[ 3 ][ 0 ] ;
		source->m[ 3 ][ 1 ] = translation.vy + rotation->m[ 3 ][ 1 ] ;
		source->m[ 3 ][ 2 ] = translation.vz + rotation->m[ 3 ][ 2 ] ;
		source->m[ 3 ][ 3 ] = 1.0F ;
		model->worldMats[ i ] = *source ;
		elapsed = ( work->timer - work->duration ) / 5 ;
		rotation->m[ 3 ][ 1 ] -= ( float )elapsed * 0.2F ;
		if( work->duration < 0 ) continue ;

		if( ( i & 1 ) != 0 ){
			debrisOffset.vx = john_action_random_unit() * 64.0F - 32.0F ;
			debrisOffset.vy = john_action_random_unit() * 64.0F - 32.0F ;
			debrisOffset.vz = 0.0F ;
			debrisOffset.vw = 1.0F ;
			direction.vx = john_action_random_signed() ;
			direction.vy = john_action_random_unit() + 0.01F ;
			direction.vz = john_action_random_signed() ;
			direction.vw = 1.0F ;
			if( work->timer - work->duration < 6 ){
				if( i % 5 == 0 ){
					child = MGS00_NewBurstWave( 50.0F, 150.0F,
						100.0F, 0.88F, &source->row[ 3 ],
						&direction, 20, 16, 0 ) ;
					if( child != 0 )
						ACT_AddChildActor( work->actor.handle, child ) ;
				}
				if( i % 3 == 0 ){
					velocity = direction ;
					velocity.vx *= 480.0F ;
					velocity.vy *= 480.0F ;
					velocity.vz *= 480.0F ;
					child = MGS00_NewAttachBurstParticle(
						&source->row[ 3 ], &velocity ) ;
					if( child != 0 )
						ACT_AddChildActor( work->actor.handle, child ) ;
				}
			}
		}

		if( work->timer - work->duration >= 6 || ( i & 3 ) != 0 )
			continue ;
		direction.vx = john_action_random_signed() ;
		direction.vy = john_action_random_unit() + 0.01F ;
		direction.vz = john_action_random_signed() ;
		direction.vw = 1.0F ;
		debrisPosition.vx = source->m[ 3 ][ 0 ] + debrisOffset.vx ;
		debrisPosition.vy = source->m[ 3 ][ 1 ] + debrisOffset.vy ;
		debrisPosition.vz = source->m[ 3 ][ 2 ] + debrisOffset.vz ;
		debrisPosition.vw = 1.0F ;
		listCount = MGS00_GetScriptListCount( ( int )work->modelId ) ;
		if( listCount > 0 ){
			seed = john_action_random() ;
			selector = ( int )( seed % ( u_int )( listCount + 8 ) ) ;
			if( selector < listCount ){
				debrisModel = ( u_int )MGS00_GetScriptListItem(
					( int )work->modelId, selector ) ;
			}else{
				debrisModel = STR_Strcode( ( u_char const * )
					"piece01" ) +
					( john_action_random() & 3U ) ;
			}
		}else{
			debrisModel = STR_Strcode( ( u_char const * )
				"piece01" ) +
				( john_action_random() & 3U ) ;
		}
		MGS00_NewDebrisScatter( 10.0F, 4.0F, 180.0F,
			-2.7222223F, 0.98F, &debrisPosition, &direction,
			&scaleBase, &scaleRange, 0x80505080U, 0x01010101U,
			900, 300, debrisModel, 3U, 4 ) ;
	}
}

static u_long MGS00_NewJohnReactionModelEffect( AN_MODEL *model,
	u_int modelId, int duration, int flags, int mode, int value )

{
	MGS00_JOHN_REACTION_MODEL_WORK *work ;
	u_long handle ;

	work = ( MGS00_JOHN_REACTION_MODEL_WORK * )MEM_Alloc(
		sizeof( *work ), 2, 16 ) ;
	if( work != NULL ) john_reaction_model_construct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, mode & 0xff,
		value & 0xff, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( MGS00_InitJohnReactionModelEffect( work, model, modelId,
		duration, flags ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

void MGS00_InitializeReactionEffectSystem( void )

{
	FVECTOR *vertex ;
	MGS00_JOHN_REACTION_ATTRIBUTE *attribute0 ;
	MGS00_JOHN_REACTION_ATTRIBUTE *attribute1 ;
	FVECTOR local[ 4 ] ;
	FVECTOR offset ;
	DG_TEX *texture ;
	u_int color ;
	int u0, u1, v0, v1 ;
	int i, j ;

	ReactionGeometry.initialized = 1 ;
	vertex = ReactionGeometry.vertex ;
	attribute0 = ReactionGeometry.attribute[ 0 ] ;
	attribute1 = ReactionGeometry.attribute[ 1 ] ;
	memset( local, 0, sizeof( local ) ) ;
	local[ 0 ].vw = 1.0F ;
	local[ 1 ].vx = 10.0F ; local[ 1 ].vy = 60.000004F ;
	local[ 1 ].vw = 1.0F ;
	local[ 2 ].vx = -10.0F ; local[ 2 ].vy = 60.000004F ;
	local[ 2 ].vw = 1.0F ;
	local[ 3 ].vy = 1000.0F ; local[ 3 ].vw = 1.0F ;
	texture = DG_GetTexture( STR_Strcode( ( u_char const * )
		"blood_02_alp" ) ) ;
	u0 = ( int )( texture->u_offset * 4096.0F ) ;
	u1 = ( int )( ( texture->u_offset + texture->u_scale ) * 4096.0F ) ;
	v0 = ( int )( texture->v_offset * 4096.0F ) ;
	v1 = ( int )( ( texture->v_offset + texture->v_scale ) * 4096.0F ) ;
	for( i = 0 ; i < 8 ; i++ ){
		offset.vx = john_action_random_signed() * 1000.0F ;
		offset.vy = john_action_random_unit() * -2000.0F ;
		offset.vz = john_action_random_signed() * 1000.0F ;
		offset.vw = 1.0F ;
		for( j = 0 ; j < 4 ; j++, vertex++, attribute0++, attribute1++ ){
			vertex->vx = local[ j ].vx + offset.vx ;
			vertex->vy = local[ j ].vy + offset.vy ;
			vertex->vz = local[ j ].vz + offset.vz ;
			vertex->vw = local[ j ].vw + offset.vw ;
			attribute0->u = attribute1->u =
				( short )( ( j & 1 ) != 0 ? u0 : u1 ) ;
			attribute0->v = attribute1->v =
				( short )( j < 2 ? v0 : v1 ) ;
			attribute0->q = attribute1->q = 4096 ;
			attribute0->adc = attribute1->adc =
				( short )( j < 2 ? 0x8fff : 0x0fff ) ;
			color = MGS00_GetEffectColor() ;
			attribute0->r = ( short )( color & 0xffU ) ;
			color = MGS00_GetEffectColor() ;
			attribute0->g = ( short )( color >> 8 & 0xffU ) ;
			color = MGS00_GetEffectColor() ;
			attribute0->b = ( short )( color >> 16 & 0xffU ) ;
			attribute0->a = 128 ;
			attribute1->r = 160 ;
			attribute1->g = 16 ;
			attribute1->b = 16 ;
			attribute1->a = 130 ;
		}
	}
}

void MGS00_SetJohnHeavyRecoveryTarget( float distance,
	float height, float depth, float radius, float lift, float scale,
	float *state, int count, FVECTOR const *position,
	FVECTOR const *direction, int minimum, int maximum )

{
	FMATRIX rotation ;
	FVECTOR axisAngle ;
	FVECTOR offset ;
	FVECTOR candidate ;
	FVECTOR line[ 3 ] ;
	FVECTOR hit ;
	COL_POLY *polygon ;
	float randomRadius, randomMode ;
	float lengthSquared ;
	u_int seed ;
	int life ;
	int i ;

	( void )distance ;
	( void )state ;
	for( i = 0 ; i < count ; i++ ){
		offset = *direction ;
		john_action_scale_vector( &offset,
			height + john_action_random_unit() * depth ) ;
		axisAngle.vx = john_action_random_signed() * 0.1F ;
		axisAngle.vy = john_action_random_signed() * 0.1F ;
		axisAngle.vz = john_action_random_signed() * 0.1F ;
		axisAngle.vw = 0.0F ;
		if( fabsf( axisAngle.vx ) < 1.0e-6F &&
			fabsf( axisAngle.vy ) < 1.0e-6F &&
			fabsf( axisAngle.vz ) < 1.0e-6F ) axisAngle.vz = 1.0F ;
		lengthSquared = john_action_length_squared( &axisAngle ) ;
		if( lengthSquared > 1.0e-12F ) john_action_normalize( &axisAngle ) ;
		axisAngle.vw = john_action_random_signed() * 0.7853982F ;
		MGS00_QuatSetValue( &axisAngle, &axisAngle ) ;
		MT_QuatNormalize( &axisAngle, &axisAngle ) ;
		MT_QuatToMatrix( &rotation, &axisAngle ) ;
		candidate.vx = rotation.m[ 0 ][ 0 ] * offset.vx +
			rotation.m[ 1 ][ 0 ] * offset.vy +
			rotation.m[ 2 ][ 0 ] * offset.vz + position->vx ;
		candidate.vy = rotation.m[ 0 ][ 1 ] * offset.vx +
			rotation.m[ 1 ][ 1 ] * offset.vy +
			rotation.m[ 2 ][ 1 ] * offset.vz + position->vy ;
		candidate.vz = rotation.m[ 0 ][ 2 ] * offset.vx +
			rotation.m[ 1 ][ 2 ] * offset.vy +
			rotation.m[ 2 ][ 2 ] * offset.vz + position->vz ;
		candidate.vw = position->vw ;
		line[ 0 ] = *position ;
		line[ 1 ] = candidate ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		polygon = COL_LineCheck( line, &hit, 0 ) ;
		if( polygon == NULL ) continue ;
		randomRadius = john_action_random_unit() ;
		randomMode = john_action_random_unit() ;
		seed = john_action_random() ;
		life = minimum + ( int )( seed % ( u_int )maximum ) + 300 ;
		MGS00_NewBloodImpact( radius + randomRadius * lift, &hit,
			polygon, life, randomMode < scale,
			STR_Strcode( ( u_char const * )"blood_03_alp" ) ) ;
	}
}

void MGS00_SpawnJohnReactionJointEffects( float spread,
	float *state, AN_MODEL *model, FVECTOR const *source,
	int joint, int flags )

{
	FVECTOR direction ;
	FVECTOR *position ;
	int i ;

	direction = *source ;
	direction.vx += john_action_random_unit() * spread ;
	direction.vy += john_action_random_unit() * spread ;
	direction.vz += john_action_random_unit() * spread ;
	direction.vx = -direction.vx ;
	direction.vy = -direction.vy ;
	direction.vz = -direction.vz ;
	direction.vw = -direction.vw ;
	if( flags == 0 || ( flags & 1 ) != 0 ){
		position = &model->worldMats[ joint ].row[ 3 ] ;
		MGS00_NewBurstWave( 100.0F, 120.0F, 500.0F, 0.95F,
			position, &direction, 32, 30, 0 ) ;
	}
	if( ( flags & 2 ) != 0 ){
		position = &model->worldMats[ joint ].row[ 3 ] ;
		MGS00_NewFixedBurstWave( 10.0F, position, &direction, 0 ) ;
	}
	if( ( flags & 4 ) != 0 ){
		for( i = 0 ; i < 2 ; i++ ){
			position = &model->worldMats[ joint ].row[ 3 ] ;
			MGS00_NewJointBurst( -80.0F, position, &direction, 1 ) ;
			position = &model->worldMats[ joint ].row[ 3 ] ;
			MGS00_NewJointSplatter( position, &direction,
				0x80208020U, 0x80c8c800U ) ;
		}
	}
	( void )state ;
}

static void john_action_configure_distance_part( GS_MESH_PART *part,
	DG_TEX *texture, int alternate )

{
	FVECTOR *vertex ;
	MGS00_JOHN_REACTION_ATTRIBUTE *attribute0 ;
	MGS00_JOHN_REACTION_ATTRIBUTE *attribute1 ;

	vertex = ReactionGeometry.vertex ;
	attribute0 = ReactionGeometry.attribute[ 0 ] ;
	attribute1 = ReactionGeometry.attribute[ 1 ] ;
	TEX_BindMeshTexture( part, texture ) ;
	if( alternate ){
		part->texture.alpha.data = 72 ;
		AN_UpdateSkinOutput( part, vertex, vertex,
			attribute1, attribute0 ) ;
	}else{
		part->texture.alpha.data = 66 ;
		AN_UpdateSkinOutput( part, vertex, vertex,
			attribute0, attribute0 ) ;
	}
	part->flags |= DG_PRIM2_INVISIBLE ;
}

int MGS00_InitJohnReactionDistanceEffect( float distance,
	void *object, FVECTOR const *position, int count, int life )

{
	MGS00_JOHN_REACTION_DISTANCE_WORK *work ;
	MGS00_JOHN_REACTION_DISTANCE_PARTICLE *particle ;
	FMATRIX identity ;
	FVECTOR maximum ;
	FVECTOR minimum ;
	FVECTOR line[ 3 ] ;
	FVECTOR hit ;
	FVECTOR delta ;
	DG_TEX *texture ;
	COL_POLY *polygon ;
	float length ;
	int i ;

	work = ( MGS00_JOHN_REACTION_DISTANCE_WORK * )object ;
	work->particle = NULL ;
	memset( &identity, 0, sizeof( identity ) ) ;
	identity.m[ 0 ][ 0 ] = 1.0F ;
	identity.m[ 1 ][ 1 ] = 1.0F ;
	identity.m[ 2 ][ 2 ] = 1.0F ;
	identity.m[ 3 ][ 3 ] = 1.0F ;
	maximum.vx = position->vx + distance ;
	maximum.vy = position->vy + 5000.0F ;
	maximum.vz = position->vz + distance ;
	maximum.vw = 1.0F ;
	minimum.vx = position->vx - distance ;
	minimum.vy = position->vy - 3000.0F ;
	minimum.vz = position->vz - distance ;
	minimum.vw = 1.0F ;
	if( MGS00_IsReactionBoxRejected( &identity,
		&maximum, &minimum ) != 0 ) return -1 ;
	work->origin = *position ;
	work->life = life ;
	work->count = count ;
	work->timer = 149 ;
	work->particle = ( MGS00_JOHN_REACTION_DISTANCE_PARTICLE * )
		MEM_Alloc( sizeof( *particle ) * 40, 2, 16 ) ;
	if( work->particle == NULL ){
		DBG_Printf( "blood_drop.cc: null unit\n" ) ;
		return -1 ;
	}
	for( i = 0 ; i < 40 ; i++ ) work->particle[ i ].part = NULL ;
	texture = DG_GetTexture( STR_Strcode( ( u_char const * )
		"blood_02_alp" ) ) ;
	for( i = 0 ; i < 40 ; i++ ){
		particle = &work->particle[ i ] ;
		particle->part = GS_CreateMeshPartSimple( 0x002f0002U, 32 ) ;
		if( particle->part != NULL ){
			TEX_AcquireTexturePage( particle->part, 0 ) ;
		}
		if( particle->part == NULL ){
			DBG_Printf( "null prim\n" ) ;
			return -1 ;
		}
		john_action_configure_distance_part( particle->part,
			texture, ( i & 7 ) == 0 ) ;
		particle->part->local.row[ 3 ] = work->origin ;
		particle->part->local.m[ 3 ][ 0 ] +=
			john_action_random_signed() * distance ;
		particle->part->local.m[ 3 ][ 1 ] +=
			john_action_random_unit() * 3000.0F + 2000.0F ;
		particle->part->local.m[ 3 ][ 2 ] +=
			john_action_random_signed() * distance ;
		particle->direction = particle->part->local.row[ 3 ] ;
		line[ 0 ] = particle->part->local.row[ 3 ] ;
		line[ 1 ] = particle->part->local.row[ 2 ] ;
		john_action_scale_vector( &line[ 1 ], -6000.0F ) ;
		line[ 1 ].vx += line[ 0 ].vx ;
		line[ 1 ].vy += line[ 0 ].vy ;
		line[ 1 ].vz += line[ 0 ].vz ;
		line[ 1 ].vw += line[ 0 ].vw ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		polygon = COL_LineCheck( line, &hit, 0 ) ;
		particle->polygon = polygon ;
		if( polygon != NULL ){
			particle->hit = hit ;
			delta.vx = hit.vx - line[ 0 ].vx ;
			delta.vy = hit.vy - line[ 0 ].vy ;
			delta.vz = hit.vz - line[ 0 ].vz ;
			delta.vw = hit.vw - line[ 0 ].vw ;
			length = sqrtf( john_action_length_squared( &delta ) ) ;
			particle->age = ( int )( length / 200.0F ) ;
		}else{
			particle->hit.vx = 0.0F ;
			particle->hit.vy = 0.0F ;
			particle->hit.vz = 0.0F ;
			particle->hit.vw = 1.0F ;
			particle->age = 30 ;
		}
		particle->resetAge = particle->age ;
	}
	return 1 ;
}

static u_long MGS00_NewJohnReactionDistanceEffect( float distance,
	FVECTOR const *position )

{
	MGS00_JOHN_REACTION_DISTANCE_WORK *work ;
	u_long handle ;
	float available, total ;

	MGS00_EnsureReactionEffectSystem() ;
	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;
	work = ( MGS00_JOHN_REACTION_DISTANCE_WORK * )MEM_Alloc(
		sizeof( *work ), 2, 16 ) ;
	if( work != NULL ) MGS00_JohnReactionDistanceConstruct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 128, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( MGS00_InitJohnReactionDistanceEffect( distance, work,
		position, 20, 60 ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void MGS00_JohnConfigureHeavyReaction( MGS00_JOHN *john,
	int enabled )

{
	FMATRIX basis ;
	FMATRIX rotation ;
	FVECTOR direction ;
	FVECTOR side ;
	FVECTOR adjustedUp ;
	FVECTOR position ;
	FVECTOR rotated ;
	float *state ;

	if( john->character.model == NULL ) return ;
	if( enabled >= 11 ) enabled = 10 ;
	memset( &basis, 0, sizeof( basis ) ) ;
	basis.m[ 0 ][ 0 ] = 1.0F ;
	basis.m[ 1 ][ 1 ] = 1.0F ;
	basis.m[ 2 ][ 2 ] = 1.0F ;
	basis.m[ 3 ][ 3 ] = 1.0F ;
	direction = john->character.worldMatrix.row[ 2 ] ;
	direction.vx = -direction.vx ;
	direction.vy = -direction.vy ;
	direction.vz = -direction.vz ;
	direction.vw = -direction.vw ;
	john_action_cross( &side, &basis.row[ 1 ], &direction ) ;
	john_action_cross( &adjustedUp, &direction, &side ) ;
	if( side.vx != 0.0F || side.vy != 0.0F || side.vz != 0.0F ){
		john_action_normalize( &side ) ;
		john_action_normalize( &adjustedUp ) ;
		basis.row[ 0 ] = side ;
		basis.row[ 1 ] = adjustedUp ;
		basis.row[ 2 ] = direction ;
	}
	GTE_MakeRotateAxis( &rotation, &basis.row[ 0 ],
		0.9599311F ) ;
	rotated.vx = rotation.m[ 0 ][ 0 ] * direction.vx +
		rotation.m[ 1 ][ 0 ] * direction.vy +
		rotation.m[ 2 ][ 0 ] * direction.vz ;
	rotated.vy = rotation.m[ 0 ][ 1 ] * direction.vx +
		rotation.m[ 1 ][ 1 ] * direction.vy +
		rotation.m[ 2 ][ 1 ] * direction.vz ;
	rotated.vz = rotation.m[ 0 ][ 2 ] * direction.vx +
		rotation.m[ 1 ][ 2 ] * direction.vy +
		rotation.m[ 2 ][ 2 ] * direction.vz ;
	rotated.vw = rotation.m[ 0 ][ 3 ] ;
	position = john->character.worldMatrix.row[ 3 ] ;
	position.vy += 300.0F ;
	state = john_action_recovery_state( john ) ;
	MGS00_SetJohnHeavyRecoveryTarget( 80.0F, 3000.0F, 1000.0F,
		200.0F, 300.0F, 1.1F, state, enabled, &position,
		&rotated, 150, 200 ) ;
}

static int john_action_ensure_heavy_effect( MGS00_JOHN *john )

{
	u_long handle ;
	u_int modelState ;

	if( john->tail.effectHandle[ 0 ] != 0 ) return 0 ;
	modelState = john->modelEffect.attachmentFlags ;
	handle = MGS00_NewJohnReactionModelEffect( john->character.model,
		john->linkTarget.modelResourceId, 600,
		( modelState & 1U ) != 0 ? 16 : 0, 4, 166 ) ;
	john->tail.effectHandle[ 0 ] = handle ;
	if( handle == 0 ) return -1 ;
	ACT_AddChildActor( john->character.actor.handle, handle ) ;
	return 1 ;
}

static void john_action_spawn_heavy_bursts( MGS00_JOHN *john,
	int joint )
{
	FVECTOR position ;
	int delay ;
	int i ;

	for( i = 0 ; i < 2 ; i++ ){
		position = john->character.model->worldMats[ joint ].row[ 3 ] ;
		position.vx += john_action_random_signed() * 300.0F ;
		position.vy += john_action_random_signed() * 300.0F ;
		position.vz += john_action_random_signed() * 300.0F ;
		delay = ( int )( ( john_action_random() >> 16 ) % 3U ) + 9 ;
		MGS00_NewBurstWave( 50.0F, 150.0F, 100.0F,
			0.88F, &position,
			&john->character.worldMatrix.row[ 2 ],
			20, 15, delay ) ;
	}
}

int MGS00_JohnCanUseHeavyReaction( MGS00_JOHN *john )

{
	AN_MODEL *model ;
	FVECTOR *position ;
	float *state ;
	FMATRIX *cameraMatrix ;
	float dx, dy, dz, distance ;
	u_int modelState ;
	u_int seed ;
	int joint ;

	model = john->character.model ;
	if( ( model->createFlags & DG_EVMOBJ_INVISIBLE ) != 0 ){
		if( GS_Environment( "GS_TRACE_HEAVY_REACTION" ) != NULL ){
			fprintf( stderr, "[john-heavy] frame=%u john=%p reject=create-flags flags=%08x\n",
				ACT_FrameCount, ( void * )john, model->createFlags ) ;
		}
		return 0 ;
	}
	modelState = john->modelEffect.attachmentFlags ;
	if( modelState != 0 ){
		if( GS_Environment( "GS_TRACE_HEAVY_REACTION" ) != NULL ){
			fprintf( stderr, "[john-heavy] frame=%u john=%p reject=model-state state=%08x\n",
				ACT_FrameCount, ( void * )john, modelState ) ;
		}
		return 0 ;
	}
	if( john_action_ensure_heavy_effect( john ) < 0 ){
		if( GS_Environment( "GS_TRACE_HEAVY_REACTION" ) != NULL ){
			fprintf( stderr, "[john-heavy] frame=%u john=%p reject=effect-create\n",
				ACT_FrameCount, ( void * )john ) ;
		}
		return 0 ;
	}
	if( GS_Environment( "GS_TRACE_HEAVY_REACTION" ) != NULL ){
		fprintf( stderr, "[john-heavy] frame=%u john=%p accept flags=%08x state=%08x\n",
			ACT_FrameCount, ( void * )john, model->createFlags, modelState ) ;
	}
	state = john_action_recovery_state( john ) ;
	MGS00_SpawnJohnReactionJointEffects( 0.005F, state, model,
		&john->character.worldMatrix.row[ 2 ], 4, 2 ) ;
	seed = john_action_random() ;
	MGS00_JohnPlayFallSound( john, seed ) ;
	cameraMatrix = ( FMATRIX * )CAM_GetMatrixPtr() ;
	position = &john->character.worldMatrix.row[ 3 ] ;
	dx = cameraMatrix->m[ 3 ][ 0 ] - position->vx ;
	dy = cameraMatrix->m[ 3 ][ 1 ] - position->vy ;
	dz = cameraMatrix->m[ 3 ][ 2 ] - position->vz ;
	distance = sqrtf( dx * dx + dy * dy + dz * dz ) ;
	if( distance < 7500.0F ){
		MGS00_NewJohnReactionDistanceEffect( 1000.0F, position ) ;
	}
	john_action_spawn_heavy_bursts( john, 3 ) ;
	john_action_spawn_heavy_bursts( john, 20 ) ;
	joint = john_action_random_signed() < 0.5F ? 8 : 13 ;
	MGS00_SpawnJohnReactionJointEffects( 0.005F, state, model,
		&john->character.worldMatrix.row[ 2 ], joint, 6 ) ;
	MGS00_JohnConfigureHeavyReaction( john, 1 ) ;
	john_action_hide_collision( john ) ;
	return 1 ;
}

void MGS00_JohnUpdateDamageFade( MGS00_JOHN *john )

{
	MGS00_JOHN_DAMAGE const	*damage ;
	float			fade ;

	damage = &john->damage ;
	fade = 254.0F - ( float )damage->base.state.current /
		( float )damage->base.state.maximum * 254.0F ;
	john->tail.materialFade = fade ;
	DBG_Printf( "MaterialParam:%d (%d %d)\n", ( int )fade,
		damage->base.state.current, damage->base.state.maximum ) ;
	john->character.model->fade = ( u_char )( int )fade ;
}

static void john_action_advance_phase( MGS00_JOHN *john )
{
	MGS00_ActionStateSetPhase( &john->character.actionState, ( short )(
		( u_short )john->character.actionState.phases[ 0 ] + 1 ) ) ;
}

static void john_action_set_phase( MGS00_JOHN *john, short phase )
{
	MGS00_ActionStateSetPhase( &john->character.actionState, phase ) ;
}

void MGS00_JohnAction00Act( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_DAMAGE_STATE	*damage ;
	FVECTOR const		*target ;
	int			motionBlend ;
	int			limit ;

	( void )time ;
	if( john->character.actionTime == 0 ){
		memset( &john->character.velocity, 0,
			sizeof( john->character.velocity ) ) ;
		memset( &john->character.targetVelocity, 0,
			sizeof( john->character.targetVelocity ) ) ;
		john_action_disable_models( john ) ;
		motionBlend = ( int )john->character.actionData->motionBlend ;
		MGS00_CharacterConfigureMotion( &john->character,
			john->jointMap[ 0 ], 1, motionBlend, 0, 0, -1 ) ;
	}
	if( ( john->damage.base.state.flags & 2 ) != 0 ){
		if( MGS00_JohnLinkTargetGetPosition( &john->linkTarget,
			&target, 1 ) != 0 ){
			MGS00_JohnFaceTargetPoint( 0.05F, &john->character,
				target ) ;
		}
	}
	damage = john->character.damage ;
	if( damage->current == 0 ){
		limit = john_action_random() % 10 + 10 ;
		if( damage->maximum < limit ) limit = damage->maximum ;
		damage->current = limit ;
	}
	if( john->character.grounded != 0 ){
		john->character.rigGroundAdjust = 60.0F ;
	}
}

void MGS00_JohnAction03Act( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_MOTION_CHANNEL	*motionState ;
	MGS00_JOHN_DAMAGE		*status ;
	float					progress ;
	float					speed ;
	u_short					phase ;
	int					timer ;
	u_int					choice ;

	( void )time ;
	status = &john->damage ;
	if( john->character.actionTime == 0 ){
		status->base.state.hitSuppressionTime = 10000 ;
		status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
		MGS00_JohnDisableDamageCollision( john ) ;
		COL_SetHitPriority( 0.9F, &john->character.collisionDamage,
			102 ) ;
		COL_SetHitPriority( 0.9F, &john->character.collisionSensor,
			102 ) ;
		COL_SetHitPriority( 0.9F, &john->character.collisionBody,
			102 ) ;
		john->character.wallRadius = 50.0F ;
		john->character.flags |= MGS00_CHAR_RADIUS_LOCK ;
		memset( &john->character.velocity, 0,
			sizeof( john->character.velocity ) ) ;
		memset( &john->character.targetVelocity, 0,
			sizeof( john->character.targetVelocity ) ) ;
	}
	phase = ( u_short )john->character.actionState.phases[ 0 ] ;
	if( phase == 0 ){
		if( john->stateMachine.stateCommand != 5 ) return ;
		MGS00_JohnInitLinkTarget( &john->linkTarget,
			MGS00_PlayerWork->character.fxTag.tag,
			&john->character.worldMatrix.row[ 3 ],
			&john->character.worldMatrix.row[ 2 ] ) ;
		MGS00_JohnEnableModels( john ) ;
		MGS00_CharacterConfigureMotion( &john->character, 126, 0, 30,
			0, 0, -1 ) ;
		speed = john_action_random_unit() * 5.0F * 0.7F + 5.0F ;
		if( john->character.motion != NULL ){
			MGS00_MotionSetSpeed( speed, john->character.motion ) ;
		}
		john_action_create_model_motion_actor( john->character.model ) ;
		john_action_advance_phase( john ) ;
		john->character.actionState.timers[ 0 ] =
			john_action_random() % 50 + 50 ;
		return ;
	}
	if( phase != 1 ) return ;
	timer = john->character.actionState.timers[ 0 ] - 5 ;
	john->character.actionState.timers[ 0 ] = timer ;
	if( timer >= 0 && timer < 5 ){
		choice = john_action_random() % 3 ;
		if( choice == 0 ){
			SD_Play3DObject( 4235,
				( void * )( size_t )john->character.daemonSlot, 0,
				&john->character.worldMatrix.row[ 3 ], 0 ) ;
		}else if( choice == phase ){
			SD_Play3DObject( 4236,
				( void * )( size_t )john->character.daemonSlot, 0,
				&john->character.worldMatrix.row[ 3 ], 0 ) ;
		}
	}
	if( john->character.motion != NULL ){
		motionState = john->character.motion->channels ;
		progress = motionState->playTime / motionState->totalTime ;
	}else{
		motionState = NULL ;
		progress = 1.0F ;
	}
	if( progress > 0.99F ){
		if( motionState != NULL ) motionState->flags |= MGS00_MOTION_CHANNEL_HELD ;
		MGS00_StateMachineDecide( &john->stateMachine ) ;
	}
}

void MGS00_JohnDeathAct( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_DAMAGE	*status ;
	AN_MODEL			*model ;
	int				counter ;
	u_short				phase ;

	( void )time ;
	status = &john->damage ;
	if( john->character.actionTime == 0 ){
		john_action_hide_collision( john ) ;
		memset( &john->character.velocity, 0,
			sizeof( john->character.velocity ) ) ;
		memset( &john->character.targetVelocity, 0,
			sizeof( john->character.targetVelocity ) ) ;
		john->character.flags |= MGS00_CHAR_RADIUS_LOCK ;
		john->character.wallRadius = 100.0F ;
		DBG_Printf( "death transition act first frame : %d\n",
			ACT_TimerFrameCount ) ;
	}
	phase = ( u_short )john->character.actionState.phases[ 0 ] ;
	switch( phase ){
	case 0:
		john_action_reset_collision( john ) ;
		status->base.state.flags &= ~MGS00_DAMAGE_HIT_SUPPRESSED ;
		status->base.state.hitSuppressionTime = 0 ;
		model = john->character.model ;
		if( ( model->createFlags & DG_EVMOBJ_INVISIBLE ) != 0 ){
			john_action_set_phase( john, 99 ) ;
			break ;
		}
		if( ( status->base.state.flags & 0x10U ) == 0 ){
			john_action_spawn_ash( john ) ;
		}
		john_action_advance_phase( john ) ;
		break ;
	case 1:
		model = john->character.model ;
		if( model == NULL ){
			john_action_set_phase( john, 99 ) ;
			break ;
		}
		if( ( model->createFlags & DG_EVMOBJ_INVISIBLE ) != 0 ) return ;
		john_action_set_phase( john, 2 ) ;
		break ;
	case 2:
		counter = john->character.actionState.timers[ 0 ] + 5 ;
		john->character.actionState.timers[ 0 ] = counter ;
		if( counter >= 300 && counter < 305 ){
			john_action_set_phase( john, 99 ) ;
		}
		break ;
	case 99:
		john_action_finish_special( john ) ;
		MGS00_StateMachineDecide( &john->stateMachine ) ;
		john_action_advance_phase( john ) ;
		break ;
	}
}

void MGS00_JohnAction16Act( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_DAMAGE *status ;

	( void )time ;
	if( john->character.actionTime == 0 ){
		memset( &john->character.velocity, 0,
			sizeof( john->character.velocity ) ) ;
		memset( &john->character.targetVelocity, 0,
			sizeof( john->character.targetVelocity ) ) ;
	}
	if( ( u_short )john->character.actionState.phases[ 0 ] != 0 ) return ;
	john_action_reset_collision( john ) ;
	status = &john->damage ;
	status->base.state.flags &= ~MGS00_DAMAGE_HIT_SUPPRESSED ;
	status->base.state.hitSuppressionTime = 0 ;
	john_action_finish_special( john ) ;
	MGS00_StateMachineDecide( &john->stateMachine ) ;
	john_action_advance_phase( john ) ;
}

void MGS00_JohnShatterAct( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_MOTION_CHANNEL	*motionState ;
	MGS00_DAMAGE_STATE			*damage ;
	MGS00_JOHN_DAMAGE			*status ;
	int					counter ;

	( void )time ;
	if( john->rangeState.runtime.committedCollisionHandle == 0 ){
		DBG_Printf( "unexpected: no committed target (8) (%d) (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
		DBG_Printf( "state:%d  command:%d\n",
			john->character.actionTime, john->character.currentAction ) ;
		return ;
	}
	if( john->character.actionTime == 0 ){
		status = &john->damage ;
		damage = &status->base.state ;
		DBG_Printf( "damage shatter act first frame : Life:%d  (%d) (%d)\n", damage->current,
			john->debugId, ACT_TimerFrameCount ) ;
		memset( &john->character.velocity, 0,
			sizeof( john->character.velocity ) ) ;
		memset( &john->character.targetVelocity, 0,
			sizeof( john->character.targetVelocity ) ) ;
		john->character.collisionDamage.ignoredAttackAttributes = -1 ;
		if( damage->current > 0 ){
			FX_ObjTagDispatch( john->rangeState.runtime.effectTag, 2,
				&john->character.fxTag,
				&john->rangeState.runtime.contactState.hitDirection,
				NULL, NULL ) ;
		}
		MGS00_JohnApplyDamage( &john->damage, -1,
			john->rangeState.runtime.sourceGroupId ) ;
		MGS00_JohnUpdateDamageFade( john ) ;
		status->base.state.hitSuppressionTime = 1000000 ;
		status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
	}
	if( ( u_short )john->character.actionState.phases[ 0 ] != 0 ) return ;
	counter = john->character.actionState.timers[ 1 ] + 5 ;
	john->character.actionState.timers[ 1 ] = counter ;
	if( counter >= 200 && counter < 205 ){
		john->character.collisionDamage.frame_flags |= MGS00_COL_FRAME_TARGET_RETIRED ;
		if( john->character.motion != NULL ){
			motionState = john->character.motion->channels ;
			motionState->flags |= MGS00_MOTION_CHANNEL_HELD ;
		}
	}
	counter = john->character.actionState.timers[ 0 ] + 5 ;
	john->character.actionState.timers[ 0 ] = counter ;
	if( counter >= 580 && counter < 585 ){
		MGS00_JohnEnableModels( john ) ;
		john->damage.base.state.flags =
			( john->damage.base.state.flags & ~0x38U ) | 8U ;
		MGS00_StateMachineRequestImmediate( &john->stateMachine,
			MGS00_JOHN_STATE_DEATH, MGS00_JOHN_ACTION_HIT_16, 1 ) ;
		john_action_advance_phase( john ) ;
	}
}

void MGS00_JohnShatterAltAct( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_DAMAGE	*status ;
	u_int				modelState ;
	int				action ;

	( void )time ;
	if( john->rangeState.runtime.committedCollisionHandle == 0 ){
		DBG_Printf( "unexpected: no committed target (8.5) (%d) (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
		DBG_Printf( "state:%d  command:%d\n",
			john->character.actionTime, john->character.currentAction ) ;
		return ;
	}
	if( john->character.actionTime != 0 ) return ;
	DBG_Printf( "damage shatter #2 act first frame : Life:%d  (%d) (%d)\n",
		john->damage.base.state.current,
		john->debugId, ACT_TimerFrameCount ) ;
	status = &john->damage ;
	status->base.state.hitSuppressionTime = 15 ;
	status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
	action = 7 ;
	if( GM_CheckAtrociousFlag( 0x40 ) != 0 ){
		modelState = john->modelEffect.attachmentFlags ;
		if( modelState == 0 && MGS00_JohnCanUseHeavyReaction( john ) != 0 ){
			action = 12 ;
		}
	}
	MGS00_CharacterSetAction( &john->character, action, 1 ) ;
}

void MGS00_JohnHitReactionAct( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_DAMAGE	*status ;
	MGS00_DAMAGE_STATE		*damage ;
	u_int			modelState ;

	if( john->rangeState.runtime.committedCollisionHandle == 0 ){
		DBG_Printf( "unexpected: no committed target (1) (%d) (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
		DBG_Printf( "state:%d  command:%d\n",
			john->character.actionTime, john->character.currentAction ) ;
		return ;
	}
	if( MGS00_PlayerWork->combat.form == 1 ){
		MGS00_JohnActionDefaultCombat( john, time ) ;
		return ;
	}
	if( ( john->rangeState.runtime.attackSubAttributes & 0x800U ) != 0 &&
		GM_CheckAtrociousFlag( 0x10 ) != 0 &&
		john->character.currentAction != MGS00_JOHN_ACTION_DISMEMBER ){
		modelState = john->modelEffect.attachmentFlags ;
		if( modelState == 0 ){
			MGS00_CharacterSetAction( &john->character, MGS00_JOHN_ACTION_DISMEMBER, 1 ) ;
			status = &john->damage ;
			status->base.state.hitSuppressionTime = 20 ;
			status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
			return ;
		}
	}
	if( GS_Environment( "GS_TRACE_GORE" ) != NULL )
		fprintf( stderr, "[gore] frame=%u hp=%d/%d flag20=%d atr10=%d atr80=%d atr20=%d sub800=%d\n",
			ACT_FrameCount, john->damage.base.state.current, john->damage.base.state.maximum,
			( john->damage.base.state.flags & 0x20U ) != 0, GM_CheckAtrociousFlag( 0x10 ),
			GM_CheckAtrociousFlag( 0x80 ), GM_CheckAtrociousFlag( 0x20 ),
			( john->rangeState.runtime.attackSubAttributes & 0x800U ) != 0 ) ;
	if( ( john->damage.base.state.flags & 0x20U ) != 0 ){
		damage = &john->damage.base.state ;
		if( damage->current < damage->maximum / 3 &&
			GM_CheckAtrociousFlag( 0x80 ) != 0 &&
			( john->rangeState.runtime.attackSubAttributes & 0x800U ) == 0 ){
			MGS00_JohnActionLowHealth( john, time ) ;
			return ;
		}
	}
	MGS00_JohnActionDefaultCombat( john, time ) ;
}

void MGS00_JohnBerserkAppearAct( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_DAMAGE	*status ;
	MGS00_DAMAGE_STATE		*damage ;
	float				angle ;
	u_short				phase ;

	( void )time ;
	status = &john->damage ;
	damage = john->character.damage ;
	if( GS_Environment( "GS_TRACE_JOHN_PLACEMENT" ) != NULL ){
		fprintf( stderr,
			"[john-placement] frame=%u john=%p time=%d phase=%u health=%d event=%08x state=%08x pending=%d param=%d world=(%g,%g,%g,%g)\n",
			ACT_FrameCount, ( void * )john, john->character.actionTime,
			( u_int )( u_short )john->character.actionState.phases[ 0 ],
			damage->current, status->base.state.eventFlags,
			status->base.state.flags, john->initialPlacementPending,
			john->initParam.mode,
			john->character.worldMatrix.m[ 3 ][ 0 ],
			john->character.worldMatrix.m[ 3 ][ 1 ],
			john->character.worldMatrix.m[ 3 ][ 2 ],
			john->character.worldMatrix.m[ 3 ][ 3 ] ) ;
	}
	if( john->character.actionTime == 0 ){
		memset( &john->character.velocity, 0,
			sizeof( john->character.velocity ) ) ;
		memset( &john->character.targetVelocity, 0,
			sizeof( john->character.targetVelocity ) ) ;
		john->character.flags |= MGS00_CHAR_RADIUS_LOCK ;
		john->character.wallRadius = 50.0F ;
	}
	john->character.groundEnabled = 0 ;
	phase = ( u_short )john->character.actionState.phases[ 0 ] ;
	if( phase == 0 ){
		status->base.state.flags |= 4 ;
		if( john->initialPlacementPending != 0 ){
			memset( &john->character.worldMatrix, 0,
				sizeof( john->character.worldMatrix ) ) ;
			john->character.worldMatrix.m[ 0 ][ 0 ] = 1.0F ;
			john->character.worldMatrix.m[ 1 ][ 1 ] = 1.0F ;
			john->character.worldMatrix.m[ 2 ][ 2 ] = 1.0F ;
			john->character.worldMatrix.m[ 3 ][ 3 ] = 1.0F ;
			memset( &john->character.modelMatrix, 0,
				sizeof( john->character.modelMatrix ) ) ;
			john->character.modelMatrix.m[ 0 ][ 0 ] = 1.0F ;
			john->character.modelMatrix.m[ 1 ][ 1 ] = 1.0F ;
			john->character.modelMatrix.m[ 2 ][ 2 ] = 1.0F ;
			john->character.modelMatrix.m[ 3 ][ 3 ] = 1.0F ;
			memcpy( john->character.worldMatrix.m[ 3 ],
				&john->messagePosition, 12 ) ;
			memcpy( john->character.modelMatrix.m[ 3 ],
				&john->messagePosition, 12 ) ;
			angle = john_action_random_unit() * 2.0F - 1.0F ;
			MGS00_JohnBuildPlacement( angle,
				&john->character.worldMatrix, &john->initParam ) ;
			if( john_action_commit_placement( john ) == 0 ) return ;
			john->initialPlacementPending = 0 ;
			if( ( status->base.state.flags & 8U ) != 0 ){
				MGS00_StateMachineRequestImmediate( &john->stateMachine,
					MGS00_JOHN_STATE_NEUTRAL, MGS00_JOHN_ACTION_IDLE, 1 ) ;
			}else{
				MGS00_StateMachineRequestImmediate( &john->stateMachine,
					MGS00_JOHN_STATE_02, MGS00_JOHN_ACTION_RECOVERY_03, 1 ) ;
			}
			john_action_set_phase( john, 2 ) ;
			return ;
		}
		john_action_advance_phase( john ) ;
		john->character.actionState.timers[ 0 ] =
			john_action_random() % 500 + 800 ;
		return ;
	}
	if( phase != 1 ) return ;
	if( ( status->base.state.eventFlags & 1U ) != 0 ){
		status->base.state.eventFlags &= ~1U ;
		memset( &john->character.worldMatrix, 0,
			sizeof( john->character.worldMatrix ) ) ;
		john->character.worldMatrix.m[ 0 ][ 0 ] = 1.0F ;
		john->character.worldMatrix.m[ 1 ][ 1 ] = 1.0F ;
		john->character.worldMatrix.m[ 2 ][ 2 ] = 1.0F ;
		john->character.worldMatrix.m[ 3 ][ 3 ] = 1.0F ;
		memcpy( john->character.worldMatrix.m[ 3 ],
			&john->messagePosition, 12 ) ;
		angle = john_action_random_unit() * 2.0F - 1.0F ;
		MGS00_JohnBuildPlacement( angle, &john->character.worldMatrix,
			&john->initParam ) ;
		if( GS_Environment( "GS_TRACE_JOHN_PLACEMENT" ) != NULL ){
			fprintf( stderr,
				"[john-placement] frame=%u john=%p event=phase1-built angle=%g message=(%g,%g,%g,%g) player=(%g,%g,%g,%g) world=(%g,%g,%g,%g)\n",
				ACT_FrameCount, ( void * )john, angle,
				john->messagePosition.vx, john->messagePosition.vy,
				john->messagePosition.vz, john->messagePosition.vw,
				MGS00_PlayerPosition->vx, MGS00_PlayerPosition->vy,
				MGS00_PlayerPosition->vz, MGS00_PlayerPosition->vw,
				john->character.worldMatrix.m[ 3 ][ 0 ],
				john->character.worldMatrix.m[ 3 ][ 1 ],
				john->character.worldMatrix.m[ 3 ][ 2 ],
				john->character.worldMatrix.m[ 3 ][ 3 ] ) ;
		}
		damage->current = damage->maximum ;
		if( john_action_commit_placement( john ) == 0 ) return ;
		if( GS_Environment( "GS_TRACE_JOHN_PLACEMENT" ) != NULL ){
			fprintf( stderr,
				"[john-placement] frame=%u john=%p event=phase1-committed world=(%g,%g,%g,%g) model-matrix=(%g,%g,%g,%g)\n",
				ACT_FrameCount, ( void * )john,
				john->character.worldMatrix.m[ 3 ][ 0 ],
				john->character.worldMatrix.m[ 3 ][ 1 ],
				john->character.worldMatrix.m[ 3 ][ 2 ],
				john->character.worldMatrix.m[ 3 ][ 3 ],
				john->character.modelMatrix.m[ 3 ][ 0 ],
				john->character.modelMatrix.m[ 3 ][ 1 ],
				john->character.modelMatrix.m[ 3 ][ 2 ],
				john->character.modelMatrix.m[ 3 ][ 3 ] ) ;
		}
		if( ( status->base.state.flags & 8U ) != 0 ){
			MGS00_StateMachineRequestImmediate( &john->stateMachine,
				MGS00_JOHN_STATE_NEUTRAL, MGS00_JOHN_ACTION_IDLE, 1 ) ;
		}else{
			MGS00_JohnEnableModels( john ) ;
			MGS00_StateMachineRequestImmediate( &john->stateMachine,
				MGS00_JOHN_STATE_02, MGS00_JOHN_ACTION_RECOVERY_03, 1 ) ;
		}
		john_action_advance_phase( john ) ;
		return ;
	}
	if( MGS00_PlayerWork->combat.form == 1 &&
		MGS00_PlayerWork->timerReset == 4 &&
		MGS00_PlayerWork->wolfTime < 3000 &&
		MGS00_JohnFindRecoveryPosition( 1000.0F, 1200.0F, 4000.0F,
			john_action_recovery_state( john ),
			&john->character.worldMatrix, &john->character.worldMatrix,
			&RecoveryMaximum, &RecoveryMinimum,
			john->character.collisionExtent ) != 0 ){
		damage->current = damage->maximum ;
		if( john_action_commit_placement( john ) == 0 ) return ;
		DBG_Printf( "off-screen respawn while berserk (%d) (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
		status->base.state.hitSuppressionTime = 40 ;
		status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
		MGS00_StateMachineRequestImmediate( &john->stateMachine,
			MGS00_JOHN_STATE_NEUTRAL, MGS00_JOHN_ACTION_IDLE_SNAPPY, 1 ) ;
		john_action_advance_phase( john ) ;
	}
}

void MGS00_JohnAction03Exit( MGS00_CHARACTER *characterContext )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_CHARACTER_CONFIG const	*config ;
	MGS00_JOHN_DAMAGE	*status ;

	MGS00_JohnEnableDamageCollision( john ) ;
	status = &john->damage ;
	status->base.state.flags &= ~MGS00_DAMAGE_HIT_SUPPRESSED ;
	status->base.state.hitSuppressionTime = 0 ;
	if( john->character.motion != NULL ){
		MGS00_MotionSetSpeed( -1.0F, john->character.motion ) ;
	}
	config = john->character.config ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionDamage, config->hitCount ) ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionSensor, config->hitCount ) ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionBody, config->hitCount ) ;
	john->character.flags &= ~MGS00_CHAR_RADIUS_LOCK ;
}

void MGS00_JohnHitReactionEnter( MGS00_CHARACTER *characterContext )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	DBG_Printf( "damage init : %d : (%d)\n", john->debugId,
		ACT_TimerFrameCount ) ;
	COL_SetHitPriority( 0.9F, &john->character.collisionDamage, 101 ) ;
	COL_SetHitPriority( 0.9F, &john->character.collisionSensor, 101 ) ;
	COL_SetHitPriority( 0.9F, &john->character.collisionBody, 101 ) ;
}

void MGS00_JohnAction09Enter( MGS00_CHARACTER *characterContext )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	DBG_Printf( "blow-away init : %d : (%d)\n", john->debugId,
		ACT_TimerFrameCount ) ;
	COL_SetHitPriority( 0.5F, &john->character.collisionDamage, 106 ) ;
	COL_SetHitPriority( 0.5F, &john->character.collisionSensor, 106 ) ;
	COL_SetHitPriority( 0.5F, &john->character.collisionBody, 106 ) ;
}

void MGS00_JohnHitReactionExit( MGS00_CHARACTER *characterContext )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	DBG_Printf( "damage cleanup : %d : (%d)\n", john->debugId,
		ACT_TimerFrameCount ) ;
	john->character.flags &= ~MGS00_CHAR_RADIUS_LOCK ;
	john->character.flags &= ~MGS00_CHAR_AUX_COLLISION ;
	john->character.flags &= ~MGS00_CHAR_KNOCKED_BACK ;
	john->character.gravity = MGS00_DefaultGravity ;
	john->character.groundLockA = 0 ;
}

void MGS00_JohnDismembermentAct( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_DAMAGE	*status ;
	AN_MODEL			*model ;
	int				counter ;

	( void )time ;
	status = &john->damage ;
	if( john->character.actionTime == 0 ){
		if( MGS00_JohnPrepareDismemberment( john ) == 0 ){
			status->base.state.hitSuppressionTime = 10 ;
			status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
			MGS00_CharacterSetAction( &john->character, MGS00_JOHN_ACTION_HIT, 1 ) ;
			return ;
		}
		MGS00_JohnPlayFallSound( john, john_action_random() ) ;
		memset( &john->character.velocity, 0,
			sizeof( john->character.velocity ) ) ;
		memset( &john->character.targetVelocity, 0,
			sizeof( john->character.targetVelocity ) ) ;
		MGS00_JohnApplyDamage( &john->damage,
			-1, john->rangeState.runtime.sourceGroupId ) ;
		MGS00_JohnUpdateDamageFade( john ) ;
		MGS00_JohnDisableDamageCollision( john ) ;
		status->base.state.hitSuppressionTime = 1000000 ;
		status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
		MGS00_JohnStopModelEffect( john->tail.modelEffectHandle ) ;
		MGS00_CharacterConfigureMotion( &john->character,
			john->jointMap[ 0 ], 1, 30, 0, 0, -1 ) ;
		john_action_hide_collision( john ) ;
		john->character.collisionDamage.frame_flags |= MGS00_COL_FRAME_TARGET_RETIRED ;
		status->base.state.flags =
			( status->base.state.flags & ~0x38U ) | 8U ;
		john->character.groundMode = 0 ;
	}
	if( ( u_short )john->character.actionState.phases[ 0 ] != 0 ) return ;
	john->character.groundMode = 0 ;
	memset( &john->character.velocity, 0,
		sizeof( john->character.velocity ) ) ;
	memset( &john->character.targetVelocity, 0,
		sizeof( john->character.targetVelocity ) ) ;
	counter = john->character.actionState.timers[ 0 ] + 5 ;
	john->character.actionState.timers[ 0 ] = counter ;
	if( counter >= 600 && counter < 605 ){
		model = john->character.model ;
		john->tail.poseCopyHandle = 0 ;
		if( model != NULL ) model->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
		model = john->character.model ;
		MGS00_AttachModelEffect( john->tail.swordEffect[ 0 ],
			john->tail.model[ 0 ], model, model->worldMats + 14 ) ;
		MGS00_AttachModelEffect( john->tail.swordEffect[ 1 ],
			john->tail.model[ 1 ], model, model->worldMats + 9 ) ;
		john->tail.swordVisible1 = 0 ;
		john->tail.swordVisible0 = 0 ;
		if( model != NULL ) model->createFlags |= DG_EVMOBJ_INVISIBLE ;
		MGS00_StateMachineRequestImmediate( &john->stateMachine,
			MGS00_JOHN_STATE_DEATH, MGS00_JOHN_ACTION_DEATH, 1 ) ;
	}
}

void MGS00_JohnAction05Act( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_DAMAGE_STATE	*damage ;
	u_int			requestFlags ;
	int			motionNo ;
	int			motionForced ;
	int			limit ;

	( void )time ;
	if( john->character.actionTime == 0 ){
		memset( &john->character.velocity, 0,
			sizeof( john->character.velocity ) ) ;
		memset( &john->character.targetVelocity, 0,
			sizeof( john->character.targetVelocity ) ) ;
		john->movementConfig.distance = 60.0F ;
		john->movementConfig.scale = 1.5F ;
		john->movementConfig.height = 0.7F ;
		john->movementConfig.weight = 1.5F ;
		john->movementConfig.minimumBlend = 0.05F ;
		john->movementConfig.maximumBlend = 0.2F ;
	}
	requestFlags = ( u_int )john->stateMachine.raisedSignals ;
	if( ( requestFlags & 1U ) != 0 ){
		MGS00_StateMachineRequest( &john->stateMachine, MGS00_JOHN_STATE_ATTACK_09, MGS00_JOHN_ACTION_KNOCKDOWN_18, 1 ) ;
		return ;
	}
	if( ( requestFlags & 2U ) != 0 ){
		MGS00_StateMachineRequest( &john->stateMachine, MGS00_JOHN_STATE_ATTACK_11, MGS00_JOHN_ACTION_KNOCKDOWN_18, 1 ) ;
		return ;
	}
	if( ( requestFlags & 4U ) != 0 ){
		MGS00_StateMachineRequest( &john->stateMachine, MGS00_JOHN_STATE_ATTACK_COMBO, MGS00_JOHN_ACTION_KNOCKDOWN_19, 1 ) ;
		return ;
	}
	if( ( requestFlags & 0x40U ) != 0 ){
		MGS00_StateMachineRequest( &john->stateMachine, MGS00_JOHN_STATE_GUARD, MGS00_JOHN_ACTION_COMBAT_21, 1 ) ;
		return ;
	}
	if( ( john->stateMachine.signals & 8 ) != 0 ){
		john->movementConfig.maximumBlend = 0.05F ;
	}else{
		john->movementConfig.maximumBlend = 0.2F ;
	}
	motionForced = MGS00_JohnSelectMovementMotion( john,
		&john->movementConfig, &motionNo ) ;
	if( GS_Environment( "GS_TRACE_JOHN_COMBAT" ) != NULL ){
		fprintf( stderr, "[john-action5] frame=%u john=%p stage=selected "
			"motion=%d current=%d forced=%d motion-work=%p state=%p\n",
			ACT_FrameCount, ( void * )john, motionNo,
			john->character.motionNo[ 0 ], motionForced,
			( void * )john->character.motion,
			john->character.motion != NULL ?
				( void * )john->character.motion->channels : NULL ) ;
	}
	if( john->character.motionNo[ 0 ] != motionNo ){
		MGS00_CharacterConfigureMotion( &john->character, motionNo,
			motionForced != 0, motionForced != 0 ? 70 : 30,
			0, 0, -1 ) ;
		if( GS_Environment( "GS_TRACE_JOHN_COMBAT" ) != NULL ){
			fprintf( stderr, "[john-action5] frame=%u john=%p "
				"stage=configured motion=%d\n", ACT_FrameCount,
				( void * )john, motionNo ) ;
		}
	}
	if( john->character.grounded != 0 ){
		john->character.rigGroundAdjust = 60.0F ;
	}
	damage = john->character.damage ;
	if( GS_Environment( "GS_TRACE_JOHN_COMBAT" ) != NULL ){
		fprintf( stderr, "[john-action5] frame=%u john=%p stage=damage "
			"damage=%p\n", ACT_FrameCount, ( void * )john,
			( void * )damage ) ;
	}
	if( damage->current == 0 ){
		limit = john_action_random() % 10 + 10 ;
		if( damage->maximum < limit ) limit = damage->maximum ;
		damage->current = limit ;
	}
	john->character.worldMatrix.m[ 3 ][ 1 ] += 150.0F ;
}

void MGS00_JohnAction05Exit( MGS00_CHARACTER *characterContext )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	if( john->character.motion != NULL ){
		MGS00_MotionSetSpeed( -1.0F, john->character.motion ) ;
	}
}
