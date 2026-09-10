#include "pole.h"
#include "break_callback.h"
#include "John_damage_reactions.h"
#include "John_interaction.h"
#include "../../game/game.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libgcl/libgcl.h"

#include <math.h>
#include <string.h>
#include "libmt.h"
#include "libgv.h"

#define MGS00_POLE_AXIS_EPSILON		0.000001F
#define MGS00_POLE_AXIS_SCALE		( 1.0F / 127.0F )
#define MGS00_POLE_REPEAT_START		20
#define MGS00_POLE_REPEAT_LIMIT		51
#define MGS00_POLE_REPEAT_STEP		3
#define MGS00_POLE_DAMAGE_SELECTED	0x00000400U
#define MGS00_POLE_HIT_CONSUMED		0x02000000U
#define MGS00_POLE_FRAGMENT_GRAVITY	-2.722222F
#define MGS00_POLE_HIDDEN_JOINT		0x972e72U
#define MGS00_POLE_VISIBLE_JOINT		0x972e73U
#define MGS00_POLE_COLLISION_GROUP	0x08000000U
#define MGS00_POLE_CAMERA_GROUP		0x00001000U

typedef struct {
	int length ;
	u_int color ;
	float alpha ;
	float distance ;
	int frames ;
	int textureEnabled ;
	int offset[ 2 ] ;
} POLE_OPTIONS ;

static POLE_OPTIONS PoleOptions = {
	4, 0x40606060U, 255.0F, 64.0F, 10, 0, { 1600, 4000 }
} ;

static void pole_camera_destroy( CAM_ATTACH_TARGET *target, u_long flags ) ;
static void pole_camera_setup_basic( CAM_ATTACH_TARGET *target,
	FMATRIX *matrix, FMATRIX *sourceMatrix, FVECTOR *position,
	FVECTOR *rotation, u_int flags, float *rate ) ;
static void pole_camera_setup_matrix( CAM_ATTACH_TARGET *target,
	FMATRIX *matrix, FMATRIX *sourceMatrix, FVECTOR *position,
	FVECTOR *rotation, u_int flags, float *rate ) ;
static void pole_camera_set_attack_side( CAM_ATTACH_TARGET *target,
	int side ) ;
static void pole_camera_set_grabbed( CAM_ATTACH_TARGET *target,
	FMATRIX *matrix ) ;
static void pole_apply_matrix( FVECTOR *result, FMATRIX const *matrix,
	FVECTOR const *vector ) ;
static void pole_update( MGS00_POLE_WORK *work ) ;
static void pole_destroy( MGS00_POLE_WORK *work, u_long flags ) ;
static void pole_grab_collision( COL_OBJ *self, COL_OBJ *other ) ;
static void pole_damage_collision( COL_OBJ *self, COL_OBJ *other ) ;
static void pole_push_collision( COL_OBJ *self, COL_OBJ *other ) ;
static void pole_break_model( MGS00_POLE_WORK *work ) ;

static void pole_destroy_callback( void *object, u_long flags )
{
	pole_destroy( object, flags ) ;
}

static void pole_update_callback( void *object )
{
	pole_update( object ) ;
}

static void pole_attack_hit( void *object, COL_OBJ *self, COL_OBJ *other )
{
	( void )self ;
	( void )other ;
	pole_break_model( object ) ;
}

static ACT_VTABLE const PoleActorMethodTable = {
	.destroy = pole_destroy_callback,
	.update = pole_update_callback
} ;

static CAM_TARGET_METHOD_TABLE const PoleCameraMethodTable = {
	.destroy = pole_camera_destroy,
	.setupBasic = pole_camera_setup_basic,
	.setupFull = pole_camera_setup_matrix,
	.setAttackSide = pole_camera_set_attack_side,
	.notifyGrab = pole_camera_set_grabbed
} ;

static CAM_TARGET_METHOD_TABLE const *pole_camera_method_table( void )
{
	return &PoleCameraMethodTable ;
}

static ACT_VTABLE const *pole_actor_method_table( void )
{
	return &PoleActorMethodTable ;
}

void MGS00_ResetPoleData( void )
{
	PoleOptions = ( POLE_OPTIONS ){
		4, 0x40606060U, 255.0F, 64.0F, 10, 0, { 1600, 4000 }
	} ;
}

int MGS00_PoleReadOptions( void )
{
	int color[ 4 ] ;

	PoleOptions.length =
		GCL_GetOptionValue( 'l', 4 ) ;
	if( GCL_GetOption( 'c' ) != NULL ){
		GCL_GetNextIV( color ) ;
		PoleOptions.color =
			( u_int )color[ 0 ] |
			( ( u_int )color[ 1 ] << 8 ) |
			( ( u_int )color[ 2 ] << 16 ) ;
	}
	PoleOptions.alpha =
		( float )GCL_GetOptionValue( 'a', 255 ) ;
	PoleOptions.distance =
		( float )GCL_GetOptionValue( 'd', 64 ) ;
	PoleOptions.frames =
		GCL_GetOptionValue( 'f', 10 ) ;
	if( GCL_GetOption( 'o' ) != NULL ){
		PoleOptions.offset[ 0 ] =
			GCL_GetNextInt() ;
		PoleOptions.offset[ 1 ] =
			GCL_GetNextInt() ;
	}
	if( GCL_GetOption( 'p' ) != NULL ){
		PoleOptions.textureEnabled = 1 ;
	}
	return 0 ;
}

static void pole_vector_zero( FVECTOR *vector )
{
	vector->vx = 0.0F ;
	vector->vy = 0.0F ;
	vector->vz = 0.0F ;
	vector->vw = 1.0F ;
}

static void pole_identity( FMATRIX *matrix )
{
	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ;
	matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ;
	matrix->m[ 3 ][ 3 ] = 1.0F ;
}

static void pole_range_clear( MGS00_CONTACT_RUNTIME *range )
{
	int i ;

	range->cooldown = 0 ;
	range->damage = 0 ;
	range->cachedVariantId = 0 ;
	range->cachedCollisionHandle = 0 ;
	range->cachedAttackAttributes = 0 ;
	range->cachedAttackSubAttributes = 0 ;
	range->variantId = 0 ;
	range->attackAttributes = 0 ;
	range->attackSubAttributes = 0 ;
	range->groupId = 0 ;
	range->sourceGroupId = 0 ;
	MGS00_EnemyResetRangeContact( &range->contactState ) ;
	range->effectTag = 0 ;
	range->committedCollisionHandle = 0 ;
	range->sourceCollisionHandle = 0 ;
	range->historyCursor = 0 ;
	for( i = 0 ; i < 4 ; i++ ){
		range->historyVariantIds[ i ] = 0 ;
		range->historyCollisionHandles[ i ] = 0 ;
		range->historyAttackAttributes[ i ] = 0 ;
		range->historyAttackSubAttributes[ i ] = 0 ;
	}
	range->contactReactionCount = 0 ;
	range->selectedCollisionHandle = 0 ;
	range->burstReactionCount = 0 ;
	range->grabBurstCount = 0 ;
}

static void pole_construct( MGS00_POLE_WORK *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = pole_actor_method_table() ;
	CAM_TargetCreate( &work->cameraTarget ) ;
	work->cameraTarget.classDesc = pole_camera_method_table() ;
	COL_ConstructObject( &work->cameraCollision ) ;
	COL_ConstructObject( &work->bodyCollision ) ;
	COL_ConstructObject( &work->attackCollision ) ;
	pole_vector_zero( &work->motion.input[ 0 ] ) ;
	pole_vector_zero( &work->motion.input[ 1 ] ) ;
	work->motion.amount[ 0 ] = 0.0F ;
	work->motion.amount[ 1 ] = 0.0F ;
	work->motion.inputZero[ 0 ] = 1 ;
	work->motion.inputZero[ 1 ] = 1 ;
	pole_vector_zero( &work->motion.channel[ 0 ].direction ) ;
	pole_vector_zero( &work->motion.channel[ 0 ].filtered ) ;
	pole_vector_zero( &work->motion.channel[ 1 ].direction ) ;
	pole_range_clear( &work->range ) ;
	MGS00_DamageObjectConstruct( &work->damage ) ;
	work->model = NULL ;
}

static void pole_destroy( MGS00_POLE_WORK *work,
	u_long flags )
{
	work->actor.vtable = pole_actor_method_table() ;
	if( work->model != NULL ){
		AN_RefreshFrame( work->model ) ;
		AN_DestroyModel( work->model ) ;
	}
	MGS00_DamageObjectDestruct( &work->damage, 2 ) ;
	pole_range_clear( &work->range ) ;
	COL_DestroyObject( &work->attackCollision, 2 ) ;
	COL_DestroyObject( &work->bodyCollision, 2 ) ;
	COL_DestroyObject( &work->cameraCollision, 2 ) ;
	work->cameraTarget.classDesc = pole_camera_method_table() ;
	CAM_TargetDestroy( &work->cameraTarget, 0 ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( work ) ;
	}
}

static void pole_camera_setup_basic( CAM_ATTACH_TARGET *target,
	FMATRIX *matrix, FMATRIX *sourceMatrix, FVECTOR *position,
	FVECTOR *rotation, u_int flags, float *rate )
{
	if( CAM_TargetInitInterp( target, flags, rate ) ){
		target->boundMatrix = *matrix ;
		if( position == NULL ) position = &target->row0Default ;
		if( rotation == NULL ) rotation = &target->row1Default ;
		target->sourceMatrix = sourceMatrix ;
		target->row0Ptr = position ;
		target->rotAnglesPtr = &rotation->vx ;
		DBG_Printf( "pole: attached (full reference) %d\n", ACT_TimerFrameCount ) ;
	}
}

static void pole_camera_setup_matrix( CAM_ATTACH_TARGET *target,
	FMATRIX *matrix, FMATRIX *sourceMatrix, FVECTOR *position,
	FVECTOR *rotation, u_int flags, float *rate )
{
	if( CAM_TargetInitInterp( target, flags, rate ) ){
		target->boundMatrix = *matrix ;
		target->sourceMatrix = sourceMatrix ;
		target->row0Ptr = &target->row0Default ;
		target->rotAnglesPtr = &target->row1Default.vx ;
		if( position != NULL ) target->row0Default = *position ;
		if( rotation != NULL ){
			target->flags |= CAM_TARGET_F_ROTOVERRIDE ;
			MT_RotMatrixZ( &target->localMatrix,
				&target->localMatrix, rotation->vz ) ;
			MT_RotMatrixX( &target->localMatrix,
				&target->localMatrix, rotation->vx ) ;
			MT_RotMatrixY( &target->localMatrix,
				&target->localMatrix, rotation->vy ) ;
		}
		DBG_Printf( "pole: attached (matrix reference only) %d\n", ACT_TimerFrameCount ) ;
	}
}

static void pole_camera_set_attack_side( CAM_ATTACH_TARGET *target,
	int side )
{
	COL_OBJ *collision ;
	MGS00_POLE_WORK *work ;

	collision = &target->hitSource ;
	work = ( MGS00_POLE_WORK * )ACT_ResolveHandle(
		( u_long )collision->self_handle ) ;
	if( work != NULL ){
		work->attackShape = side ;
		DBG_Printf( "attack side changed (%d)\n", side ) ;
	}
}

static void pole_camera_set_grabbed( CAM_ATTACH_TARGET *target,
	FMATRIX *matrix )
{
	COL_OBJ *collision ;
	MGS00_POLE_WORK *work ;

	( void )matrix ;
	collision = &target->hitSource ;
	work = ( MGS00_POLE_WORK * )ACT_ResolveHandle(
		( u_long )collision->self_handle ) ;
	if( work != NULL ) work->flags |= 1 ;
}

static void pole_frame_tracker_construct( MGS00_POLE_FRAME_TRACKER *tracker,
	GV_PAD *pad )
{
	tracker->pad = pad ;
	tracker->currentInput = 0 ;
	tracker->previousInput = 0 ;
	tracker->pressed = 0 ;
	tracker->counter = 0 ;
}

static void pole_frame_tracker_update(
	MGS00_POLE_FRAME_TRACKER *tracker )
{
	int input ;

	tracker->pressed = tracker->pad->press ;
	input = tracker->pad->statusAlt ;
	if( input == 0 ){
		tracker->previousInput = 0 ;
		tracker->interval = MGS00_POLE_REPEAT_START ;
		tracker->currentInput = 0 ;
		tracker->counter = 0 ;
	}else if( tracker->currentInput != input ){
		tracker->previousInput = input ;
		tracker->interval = MGS00_POLE_REPEAT_START ;
		tracker->currentInput = input ;
		tracker->counter = 0 ;
	}else if( tracker->counter <= tracker->interval ){
		tracker->previousInput = 0 ;
		tracker->counter++ ;
	}else{
		if( tracker->interval < MGS00_POLE_REPEAT_LIMIT ){
			tracker->interval += MGS00_POLE_REPEAT_STEP ;
		}else{
			tracker->counter = tracker->interval ;
		}
		tracker->previousInput = tracker->currentInput ;
		tracker->counter++ ;
	}
}

static void pole_motion_construct( MGS00_POLE_MOTION *motion,
	int secondPad )
{
	motion->pad = secondPad ? &GV_PadData[ GV_PAD_2 ] :
		&GV_PadData[ GV_PAD_1 ] ;
	pole_frame_tracker_construct( &motion->frame, motion->pad ) ;
}

static void pole_motion_sample_axis( MGS00_POLE_MOTION *motion,
	int channel, FVECTOR *input, int *isZero,
	float *amount )
{
	float length ;
	int x, y ;

	pole_vector_zero( input ) ;
	if( channel == 0 ){
		x = ( signed char )motion->pad->rightDx ;
		y = ( signed char )motion->pad->rightDy ;
	}else{
		x = ( signed char )motion->pad->leftDx ;
		y = ( signed char )motion->pad->leftDy ;
	}
	input->vx = ( float )x ;
	input->vz = ( float )y ;
	if( fabsf( input->vx ) < MGS00_POLE_AXIS_EPSILON &&
		fabsf( input->vy ) < MGS00_POLE_AXIS_EPSILON &&
		fabsf( input->vz ) < MGS00_POLE_AXIS_EPSILON ){
		*isZero = 1 ;
		*amount = 0.0F ;
		return ;
	}
	*isZero = 0 ;
	length = sqrtf( input->vx * input->vx + input->vy * input->vy +
		input->vz * input->vz ) * MGS00_POLE_AXIS_SCALE ;
	if( length < 0.0F ) length = 0.0F ;
	if( length > 1.0F ) length = 1.0F ;
	*amount = length ;
}

static void pole_motion_read( MGS00_POLE_MOTION *motion )
{
	pole_frame_tracker_update( &motion->frame ) ;
	pole_motion_sample_axis( motion, 0, &motion->input[ 0 ],
		&motion->inputZero[ 0 ], &motion->amount[ 0 ] ) ;
	pole_motion_sample_axis( motion, 1, &motion->input[ 1 ],
		&motion->inputZero[ 1 ], &motion->amount[ 1 ] ) ;
}

static int pole_normalize( FVECTOR *result, FVECTOR const *vector )
{
	float length ;

	length = vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
	if( length <= 0.000000000001F ) return 0 ;
	length = 1.0F / sqrtf( length ) ;
	result->vx = vector->vx * length ;
	result->vy = vector->vy * length ;
	result->vz = vector->vz * length ;
	result->vw = vector->vw ;
	return 1 ;
}

static void pole_cross( FVECTOR *result, FVECTOR const *left,
	FVECTOR const *right )
{
	result->vx = left->vy * right->vz - left->vz * right->vy ;
	result->vy = left->vz * right->vx - left->vx * right->vz ;
	result->vz = left->vx * right->vy - left->vy * right->vx ;
	result->vw = 0.0F ;
}

static void pole_lerp_vector( FVECTOR *result, FVECTOR const *target,
	float rate )
{
	result->vx += ( target->vx - result->vx ) * rate ;
	result->vy += ( target->vy - result->vy ) * rate ;
	result->vz += ( target->vz - result->vz ) * rate ;
}

static void pole_motion_update( MGS00_POLE_MOTION *motion,
	int mode )
{
	FMATRIX *camera ;
	FMATRIX basis ;
	FVECTOR up, side, forward ;
	FVECTOR direction, vertical, desired ;

	if( mode != 0 ) return ;
	pole_vector_zero( &up ) ;
	up.vy = 1.0F ;
	up.vw = 0.0F ;
	if( motion->inputZero[ 0 ] == 0 &&
		motion->inputZero[ 1 ] != 0 ){
		pole_vector_zero( &motion->channel[ 0 ].direction ) ;
		pole_vector_zero( &motion->channel[ 1 ].direction ) ;
	}else{
		if( !pole_normalize( &direction, &motion->input[ 0 ] ) ){
			pole_vector_zero( &direction ) ;
		}
		camera = ( FMATRIX * )CAM_GetMatrixPtr() ;
		forward.vx = camera->m[ 2 ][ 0 ] ;
		forward.vy = camera->m[ 2 ][ 1 ] ;
		forward.vz = camera->m[ 2 ][ 2 ] ;
		forward.vw = 0.0F ;
		pole_cross( &side, &up, &forward ) ;
		if( !pole_normalize( &side, &side ) ){
			side.vx = camera->m[ 0 ][ 0 ] ;
			side.vy = camera->m[ 0 ][ 1 ] ;
			side.vz = camera->m[ 0 ][ 2 ] ;
			side.vw = 0.0F ;
		}
		pole_cross( &forward, &side, &up ) ;
		if( !pole_normalize( &forward, &forward ) ){
			forward.vx = camera->m[ 2 ][ 0 ] ;
			forward.vy = camera->m[ 2 ][ 1 ] ;
			forward.vz = camera->m[ 2 ][ 2 ] ;
			forward.vw = 0.0F ;
		}
		memset( &basis, 0, sizeof( basis ) ) ;
		basis.m[ 0 ][ 0 ] = side.vx ;
		basis.m[ 0 ][ 1 ] = side.vy ;
		basis.m[ 0 ][ 2 ] = side.vz ;
		basis.m[ 1 ][ 0 ] = up.vx ;
		basis.m[ 1 ][ 1 ] = up.vy ;
		basis.m[ 1 ][ 2 ] = up.vz ;
		basis.m[ 2 ][ 0 ] = forward.vx ;
		basis.m[ 2 ][ 1 ] = forward.vy ;
		basis.m[ 2 ][ 2 ] = forward.vz ;
		basis.m[ 3 ][ 0 ] = camera->m[ 3 ][ 0 ] ;
		basis.m[ 3 ][ 1 ] = camera->m[ 3 ][ 1 ] ;
		basis.m[ 3 ][ 2 ] = camera->m[ 3 ][ 2 ] ;
		basis.m[ 3 ][ 3 ] = camera->m[ 3 ][ 3 ] ;
		pole_apply_matrix( &motion->channel[ 0 ].direction,
			&basis, &direction ) ;
		pole_vector_zero( &vertical ) ;
		if( pole_normalize( &direction, &motion->input[ 1 ] ) ){
			vertical.vy = direction.vz ;
		}
		if( fabsf( vertical.vx ) >= MGS00_POLE_AXIS_EPSILON ||
			fabsf( vertical.vy ) >= MGS00_POLE_AXIS_EPSILON ||
			fabsf( vertical.vz ) >= MGS00_POLE_AXIS_EPSILON ){
			motion->channel[ 0 ].direction.vx += vertical.vx ;
			motion->channel[ 0 ].direction.vy += vertical.vy ;
			motion->channel[ 0 ].direction.vz += vertical.vz ;
		}
	}
	desired = motion->channel[ 0 ].direction ;
	desired.vx *= motion->movementScale ;
	desired.vy *= motion->movementScale ;
	desired.vz *= motion->movementScale ;
	pole_lerp_vector( &motion->channel[ 1 ].direction, &desired,
		motion->movementScale ) ;
	pole_lerp_vector( &motion->channel[ 0 ].filtered,
		&motion->channel[ 1 ].direction, motion->smoothing ) ;
	motion->channel[ 1 ].filtered.vx =
		motion->channel[ 0 ].filtered.vx ;
	motion->channel[ 1 ].filtered.vy =
		motion->channel[ 0 ].filtered.vy ;
	motion->channel[ 1 ].filtered.vz =
		motion->channel[ 0 ].filtered.vz ;
}

static void pole_apply_matrix( FVECTOR *result, FMATRIX const *matrix,
	FVECTOR const *vector )
{
	result->vx = matrix->m[ 0 ][ 0 ] * vector->vx +
		matrix->m[ 1 ][ 0 ] * vector->vy +
		matrix->m[ 2 ][ 0 ] * vector->vz +
		matrix->m[ 3 ][ 0 ] * vector->vw ;
	result->vy = matrix->m[ 0 ][ 1 ] * vector->vx +
		matrix->m[ 1 ][ 1 ] * vector->vy +
		matrix->m[ 2 ][ 1 ] * vector->vz +
		matrix->m[ 3 ][ 1 ] * vector->vw ;
	result->vz = matrix->m[ 0 ][ 2 ] * vector->vx +
		matrix->m[ 1 ][ 2 ] * vector->vy +
		matrix->m[ 2 ][ 2 ] * vector->vz +
		matrix->m[ 3 ][ 2 ] * vector->vw ;
	result->vw = matrix->m[ 0 ][ 3 ] * vector->vx +
		matrix->m[ 1 ][ 3 ] * vector->vy +
		matrix->m[ 2 ][ 3 ] * vector->vz +
		matrix->m[ 3 ][ 3 ] * vector->vw ;
}

static void pole_multiply_matrix( FMATRIX *result, FMATRIX const *left,
	FMATRIX const *right )
{
	FVECTOR row ;
	int i ;

	for( i = 0 ; i < 4 ; i++ ){
		row.vx = right->m[ i ][ 0 ] ;
		row.vy = right->m[ i ][ 1 ] ;
		row.vz = right->m[ i ][ 2 ] ;
		row.vw = right->m[ i ][ 3 ] ;
		pole_apply_matrix( ( FVECTOR * )result->m[ i ], left, &row ) ;
	}
}

static void pole_update_model_matrix( MGS00_POLE_WORK *work )
{
	FMATRIX matrix ;

	pole_multiply_matrix( &matrix, &work->world, &work->local ) ;
	matrix.m[ 3 ][ 0 ] = work->world.m[ 3 ][ 0 ] ;
	matrix.m[ 3 ][ 1 ] = work->world.m[ 3 ][ 1 ] ;
	matrix.m[ 3 ][ 2 ] = work->world.m[ 3 ][ 2 ] ;
	work->model->local = matrix ;
	AN_UpdateJointMatrices( work->model ) ;
}

static void pole_update_collision( MGS00_POLE_WORK *work )
{
	COL_OBJ *targetCollision ;
	FVECTOR farPoint, nearPoint ;

	pole_apply_matrix( &farPoint, &work->world, &work->capsuleFar ) ;
	pole_apply_matrix( &nearPoint, &work->world, &work->capsuleNear ) ;
	targetCollision = &work->cameraTarget.hitSource ;
	COL_SetCapsuleShape( work->cameraRadius, targetCollision,
		&nearPoint, &farPoint ) ;
	COL_SetCapsuleShape( work->collisionRadius, &work->bodyCollision,
		&nearPoint, &farPoint ) ;
	COL_SetCapsuleShape( work->collisionRadius, &work->attackCollision,
		&nearPoint, &farPoint ) ;
	COL_SetCapsuleShape( work->collisionRadius, &work->cameraCollision,
		&nearPoint, &farPoint ) ;
	MGS00_AttackVolumeSetCapsule( work->attackRadius, work->attackVolume,
		&nearPoint, &farPoint ) ;
}

static int pole_select_damage_contact( MGS00_DAMAGE_STATE *status,
	MGS00_CONTACT_RUNTIME *range, COL_OBJ *self, COL_OBJ *other )
{
	COL_OBJ *selected ;
	int differs, replace ;

	if( ( status->flags & 1 ) != 0 ) return 0 ;
	if( ( other->ignoredAttackAttributes & self->attackAttributes ) != 0 ) return 0 ;
	differs = range->cachedVariantId != self->variant_id ||
		range->cachedAttackAttributes != self->attackAttributes ||
		range->cachedAttackSubAttributes != ( u_int )self->attackSubAttributes ;
	if( range->cooldown != 0 ){
		if( ( self->attackSubAttributes & 1 ) == 0 || !differs ) return 0 ;
	}else if( !differs ){
		return 0 ;
	}
	if( range->selectedCollisionHandle == 0 ){
		range->selectedCollisionHandle = self->handle ;
		return 1 ;
	}
	selected = COL_ResolveHandle( range->selectedCollisionHandle ) ;
	if( selected == NULL ) return 1 ;
	replace = selected->priority < self->priority ;
	if( ( self->attackSubAttributes & 1 ) != 0 &&
		( selected->attackSubAttributes & 1 ) == 0 ){
		replace = 1 ;
	}
	if( replace ) range->selectedCollisionHandle = self->handle ;
	return 1 ;
}

static void pole_set_collision_target( COL_OBJ *collision,
	u_long64 target )
{
	collision->saved_target_handle = collision->target_handle ;
	collision->target_handle = target ;
}

static void pole_commit_collision_target( COL_OBJ *collision )
{
	if( collision->saved_target_handle == 0 ) return ;
	collision->target_handle = collision->saved_target_handle ;
	collision->saved_target_handle = 0 ;
}

static void pole_set_collision_state( MGS00_POLE_WORK *work,
	u_int disabled )
{
	COL_OBJ *targetCollision ;
	u_int mask ;

	targetCollision = &work->cameraTarget.hitSource ;
	mask = COL_FRAME_DISABLED ;
	if( disabled ){
		work->cameraCollision.frame_flags |= mask ;
		work->bodyCollision.frame_flags |= mask ;
		work->attackCollision.frame_flags |= mask ;
		targetCollision->frame_flags |= mask ;
	}else{
		work->cameraCollision.frame_flags &= ~mask ;
		work->bodyCollision.frame_flags &= ~mask ;
		work->attackCollision.frame_flags &= ~mask ;
		targetCollision->frame_flags &= ~mask ;
	}
}

static void pole_commit_collision_targets( MGS00_POLE_WORK *work )
{
	COL_OBJ *targetCollision ;

	pole_commit_collision_target( &work->cameraCollision ) ;
	pole_commit_collision_target( &work->bodyCollision ) ;
	pole_commit_collision_target( &work->attackCollision ) ;
	pole_commit_collision_target( &work->attackVolume->collision ) ;
	if( work->attackVolume->source != NULL ){
		pole_commit_collision_target( work->attackVolume->source ) ;
	}
	targetCollision = &work->cameraTarget.hitSource ;
	pole_commit_collision_target( targetCollision ) ;
}

static void pole_grab_collision( COL_OBJ *self,
	COL_OBJ *other )
{
	MGS00_POLE_WORK *work ;
	CAM_ATTACH_TARGET *source ;
	int grabbed ;

	work = ( MGS00_POLE_WORK * )ACT_ResolveHandle(
		( u_long )other->self_handle ) ;
	source = COL_ReleaseHitSource( other ) ;
	if( work == NULL || source == NULL ) return ;
	if( ( source->flags & CAM_TARGET_F_BOUND ) != 0 ) return ;
	if( ( other->ignoredAttackAttributes & self->attackAttributes ) != 0 ) return ;
	grabbed = 0 ;
	if( ( work->damage.state.flags & 0x00000200U ) != 0 ){
		if( CAM_TargetBindSource( source, self ) ){
			work->damage.state.flags &= ~0x00000200U ;
			work->cameraCollision.frame_flags &=
				~MGS00_POLE_HIT_CONSUMED ;
			pole_range_clear( &work->range ) ;
			grabbed = 1 ;
		}
	}else if( CAM_TargetBindSource( source, self ) ){
		grabbed = 1 ;
	}
	if( !grabbed ) return ;
	work->damage.state.flags |= MGS00_POLE_DAMAGE_SELECTED ;
	pole_set_collision_target( &work->cameraCollision,
		self->target_handle ) ;
	pole_set_collision_target( &work->bodyCollision,
		self->target_handle ) ;
	pole_set_collision_target( &work->attackCollision,
		self->target_handle ) ;
	pole_set_collision_target( &work->attackVolume->collision,
		self->target_handle ) ;
	if( work->attackVolume->source != NULL ){
		pole_set_collision_target( work->attackVolume->source,
			self->target_handle ) ;
	}
	pole_set_collision_target( &source->hitSource,
		self->target_handle ) ;
	if( ( other->flags & COL_FLAG_SUPPRESS_OTHER ) != 0 &&
		self->callback != NULL ){
		self->callback( self, other ) ;
	}
}

static void pole_damage_collision( COL_OBJ *self,
	COL_OBJ *other )
{
	MGS00_POLE_WORK *work ;

	work = ( MGS00_POLE_WORK * )ACT_ResolveHandle(
		( u_long )other->self_handle ) ;
	if( work == NULL ) return ;
	if( ( other->frame_flags & MGS00_POLE_HIT_CONSUMED ) != 0 ) return ;
	if( ( work->damage.state.flags & MGS00_POLE_DAMAGE_SELECTED ) != 0 ){
		return ;
	}
	if( self->kind != 0 ) return ;
	if( pole_select_damage_contact( &work->damage.state, &work->range,
		self, other ) ){
		work->damage.state.flags |= MGS00_POLE_DAMAGE_SELECTED ;
		other->frame_flags |= MGS00_POLE_HIT_CONSUMED ;
	}
}

static void pole_push_collision( COL_OBJ *self,
	COL_OBJ *other )
{
	MGS00_POLE_WORK *work ;
	FVECTOR push ;

	work = ( MGS00_POLE_WORK * )ACT_ResolveHandle(
		( u_long )other->self_handle ) ;
	if( work == NULL || self->kind != 1 ) return ;
	COL_ResolveShapePair( -0.5F, other, &push, self, 1 ) ;
	work->world.m[ 3 ][ 0 ] += push.vx ;
	work->world.m[ 3 ][ 1 ] += push.vy ;
	work->world.m[ 3 ][ 2 ] += push.vz ;
}

static void pole_break_model( MGS00_POLE_WORK *work )
{
	if( work == NULL ) return ;
	work->deathTimer++ ;
	if( work->deathTimer < PoleOptions.length ) return ;
	if( ( work->flags & 2 ) != 0 || work->model == NULL ) return ;
	AN_EnableJoint( work->model, MGS00_POLE_HIDDEN_JOINT ) ;
	AN_DisableJoint( work->model, MGS00_POLE_VISIBLE_JOINT ) ;
	work->flags |= 2 ;
	MGS00_NewBreakFragments( &work->model->local, work->model->light,
		work->attackJoint, 1, MGS00_POLE_FRAGMENT_GRAVITY ) ;
}

void MGS00_PoleBreakModelNow( MGS00_POLE_WORK *work )
{
	if( ( work->flags & 2 ) != 0 || work->model == NULL ) return ;
	AN_EnableJoint( work->model, MGS00_POLE_HIDDEN_JOINT ) ;
	AN_DisableJoint( work->model, MGS00_POLE_VISIBLE_JOINT ) ;
	work->flags |= 2 ;
	MGS00_NewBreakFragments( &work->model->local, work->model->light,
		work->attackJoint, 1, MGS00_POLE_FRAGMENT_GRAVITY ) ;
}

void MGS00_PoleRestoreModel( MGS00_POLE_WORK *work )
{
	if( work->model == NULL ) return ;
	AN_DisableJoint( work->model, MGS00_POLE_HIDDEN_JOINT ) ;
	AN_EnableJoint( work->model, MGS00_POLE_VISIBLE_JOINT ) ;
}

static void pole_rotate_model_joint( MGS00_POLE_WORK *work,
	float angle )
{
	FMATRIX *matrix ;
	FVECTOR translation ;

	matrix = &work->model->screenMats[ 2 ] ;
	translation = *( FVECTOR * )matrix->m[ 3 ] ;
	pole_vector_zero( ( FVECTOR * )matrix->m[ 3 ] ) ;
	MT_RotMatrixY( matrix, matrix, angle ) ;
	*( FVECTOR * )matrix->m[ 3 ] = translation ;
}

static void pole_integrate_landing( MGS00_POLE_WORK *work )
{
	float lengthSquared ;

	work->velocity.vy = 0.0F ;
	work->angularVelocity *= 0.8F ;
	work->velocity.vx *= 0.8F ;
	work->velocity.vy *= 0.8F ;
	work->velocity.vz *= 0.8F ;
	work->world.m[ 3 ][ 0 ] += work->velocity.vx ;
	work->world.m[ 3 ][ 1 ] += work->velocity.vy ;
	work->world.m[ 3 ][ 2 ] += work->velocity.vz ;
	lengthSquared = work->velocity.vx * work->velocity.vx +
		work->velocity.vy * work->velocity.vy +
		work->velocity.vz * work->velocity.vz ;
	if( lengthSquared < 1.0F ) work->state = 8 ;
}

static void pole_clear_damage_contact( MGS00_POLE_WORK *work )
{
	MGS00_CONTACT_RUNTIME *range ;

	range = &work->range ;
	range->cooldown = 0 ;
	range->damage = 0 ;
	range->cachedVariantId = 0 ;
	range->cachedCollisionHandle = 0 ;
	range->cachedAttackAttributes = 0 ;
	range->cachedAttackSubAttributes = 0 ;
	range->variantId = 0 ;
	range->attackAttributes = 0 ;
	range->attackSubAttributes = 0 ;
	range->groupId = 0 ;
	range->sourceGroupId = 0 ;
	MGS00_EnemyResetRangeContact( &range->contactState ) ;
	range->effectTag = 0 ;
	range->committedCollisionHandle = 0 ;
	range->sourceCollisionHandle = 0 ;
	work->damage.state.flags &= ~0x00000200U ;
}

static void pole_update( MGS00_POLE_WORK *work )
{
	static char const targetText[] =
		"damage (%d)\n" ;
	static char const grabbedText[] =
		"grab complete: %d\n" ;
	static char const grabErrorText[] =
		"grab error: %d\n" ;
	static char const attachErrorText[] =
		"error: detached %d\n" ;
	static char const releasedText[] =
		" released %d\n" ;
	static char const thrownText[] =
		"was thrown %d\n" ;
	static char const destroyText[] =
		"pole: destroyed\n" ;
	CAM_ATTACH_TARGET *cameraHandle ;
	u_int cameraState ;
	FVECTOR line[ 3 ] ;
	FVECTOR hit ;
	FVECTOR local ;

	pole_motion_read( &work->motion ) ;
	pole_motion_update( &work->motion, 0 ) ;
	MGS00_JohnTickRangeRuntime(
		&work->range ) ;
	if( ( work->flags & 1 ) == 0 ) work->trailBlend = 0.0F ;

	switch( work->state ){
	case 0:
		pole_set_collision_state( work, 0 ) ;
		work->damage.state.flags &= ~MGS00_POLE_DAMAGE_SELECTED ;
		pole_commit_collision_targets( work ) ;
		work->state = 1 ;

	case 1:
		if( MGS00_JohnValidateRangeTarget(
			&work->range ) ){
			if( MGS00_JohnUpdateRangeRuntime(
				&work->range ) ){
				DBG_Printf( targetText, ACT_TimerFrameCount ) ;
				work->damage.state.hitSuppressionTime = 100 ;
				work->damage.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
				work->state = 6 ;
			}
		}else if( ( work->cameraTarget.flags & CAM_TARGET_F_BOUND ) != 0 ){
			pole_set_collision_state( work, 1 ) ;
			work->state = 2 ;
		}
		break ;
	case 2:
		cameraHandle = &work->cameraTarget ;
		cameraState = CAM_TargetLock( cameraHandle ) ;
		if( cameraState == ( u_int )-1 ){
			DBG_Printf( grabErrorText, ACT_TimerFrameCount ) ;
			work->state = 0 ;
		}else if( cameraState == 1 ){
			DBG_Printf( grabbedText, ACT_TimerFrameCount ) ;
			work->state = 3 ;
		}
		break ;
	case 3:
		cameraState = CAM_AttachUpdate( &work->cameraTarget,
			&work->world ) ;
		if( ( int )cameraState < 0 ){
			DBG_Printf( attachErrorText, ACT_TimerFrameCount ) ;
			CAM_TargetResetBinding( &work->cameraTarget ) ;
			work->state = 7 ;
			break ;
		}
		if( cameraState == 1 ){
			DBG_Printf( releasedText, ACT_TimerFrameCount ) ;
			CAM_TargetResetBinding( &work->cameraTarget ) ;
			work->state = 0 ;
			break ;
		}
		if( cameraState == 2 ){
			DBG_Printf( thrownText, ACT_TimerFrameCount ) ;
			CAM_TargetResetBinding( &work->cameraTarget ) ;
			work->velocity.vx = work->cameraTarget.releaseVelocity.vx ;
			work->velocity.vy = work->cameraTarget.releaseVelocity.vy ;
			work->velocity.vz = work->cameraTarget.releaseVelocity.vz ;
			work->world.m[ 3 ][ 0 ] += work->velocity.vx ;
			work->world.m[ 3 ][ 1 ] += work->velocity.vy ;
			work->world.m[ 3 ][ 2 ] += work->velocity.vz ;
			work->state = 4 ;
			work->flightState = 0 ;
			work->angularVelocity = 0.1396263F ;
			work->flightCounter = 0 ;
			( &work->cameraTarget.hitSource )->frame_flags |=
				COL_FRAME_DISABLED ;
		}
		if( ( work->flags & 1 ) != 0 ){
			work->trailBlend += PoleOptions.distance ;
			if( work->trailBlend > PoleOptions.alpha ){
				work->trailBlend = PoleOptions.alpha ;
			}
			MGS00_AttackVolumeSetShapeMotion( work->attackVolume,
				&work->cameraTarget.boundMatrix,
				( u_char )work->attackShape ) ;
			work->flags &= ~1U ;
		}
		break ;
	case 4:
		if( work->world.m[ 3 ][ 1 ] > 420.0F ){
			work->world.m[ 3 ][ 0 ] += work->velocity.vx ;
			work->world.m[ 3 ][ 1 ] += work->velocity.vy ;
			work->world.m[ 3 ][ 2 ] += work->velocity.vz ;
			work->velocity.vx *= 0.99F ;
			work->velocity.vy -= 0.5444445F ;
			work->velocity.vz *= 0.99F ;
		}else{
			pole_integrate_landing( work ) ;
		}
		work->angularVelocity *= 0.99F ;
		pole_rotate_model_joint( work, work->angularVelocity ) ;
		break ;
	case 5:
		if( work->world.m[ 3 ][ 1 ] > 420.0F ){
			work->velocity.vy -= 2.722222F ;
			work->world.m[ 3 ][ 0 ] += work->velocity.vx ;
			work->world.m[ 3 ][ 1 ] += work->velocity.vy ;
			work->world.m[ 3 ][ 2 ] += work->velocity.vz ;
		}else{
			pole_integrate_landing( work ) ;
		}
		pole_rotate_model_joint( work, work->angularVelocity ) ;
		break ;
	case 6:
		MGS00_SubtractDamage( &work->damage.state,
			( int )work->range.damage, ( int )work->range.damage ) ;
		if( work->damage.state.current <= 0 ){
			pole_set_collision_state( work, 1 ) ;
			work->state = 7 ;
		}else{
			pole_clear_damage_contact( work ) ;
			work->state = 0 ;
		}
		break ;
	case 7:
		DBG_Printf( destroyText ) ;
		ACT_DestroyNode( &work->actor ) ;
		return ;
	default:
		break ;
	}

	pole_update_model_matrix( work ) ;
	pole_update_collision( work ) ;
	COL_ClearOwner( &work->bodyCollision ) ;
	MGS00_DamageStateTickHitSuppression( &work->damage.state ) ;
	if( work->state != 4 ) return ;

	work->range.selectedCollisionHandle = 0 ;
	local.vx = 0.0F ;
	local.vy = 0.0F ;
	local.vz = 1550.0F ;
	local.vw = 1.0F ;
	pole_apply_matrix( &line[ 1 ], &work->model->worldMats[ 1 ], &local ) ;
	local.vz = -1550.0F ;
	pole_apply_matrix( &line[ 0 ], &work->model->worldMats[ 1 ], &local ) ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	if( COL_LineCheck( line, &hit, 0 ) != 0 ){
		work->state = 5 ;
		work->angularVelocity *= -0.4F ;
		work->velocity.vy = 0.0F ;
		work->velocity.vz = -0.1F ;
		work->velocity.vx *= -0.1F ;
	}
}

static int pole_initialize( MGS00_POLE_WORK *work )
{
	AN_SKELETON *skeleton ;
	COL_OBJ *targetCollision ;
	FVECTOR position, rotation ;
	FVECTOR trailStart, trailEnd ;
	u_long64 serial, damageTag ;
	u_long attackHandle ;
	u_int resource, exclusionId ;
	float radians ;
	int trailTextureEnabled ;

	work->attackShape = 3 ;
	work->state = 0 ;
	work->flags = 0 ;
	work->attackSide = 0 ;
	work->deathTimer = 0 ;
	pole_range_clear( &work->range ) ;
	pole_motion_construct( &work->motion, 1 ) ;
	work->motion.movementScale = 40.0F ;
	work->motion.smoothing = 0.4F ;
	if( GCL_GetOption( 'n' ) != NULL ){
		work->attackSide = GCL_GetNextInt() ;
	}
	pole_vector_zero( &position ) ;
	pole_vector_zero( &rotation ) ;
	if( GCL_GetOption( 'p' ) != NULL ) MGS00_PlayerReadVector( &position ) ;
	if( GCL_GetOption( 'r' ) != NULL ) MGS00_PlayerReadVector( &rotation ) ;
	radians = 3.1415927F / 180.0F ;
	rotation.vx *= radians ;
	rotation.vy *= radians ;
	rotation.vz *= radians ;
	pole_identity( &work->world ) ;
	MT_RotMatrixZ( &work->world, &work->world, rotation.vz ) ;
	MT_RotMatrixX( &work->world, &work->world, rotation.vx ) ;
	MT_RotMatrixY( &work->world, &work->world, rotation.vy ) ;
	work->world.m[ 3 ][ 0 ] = position.vx ;
	work->world.m[ 3 ][ 1 ] = position.vy ;
	work->world.m[ 3 ][ 2 ] = position.vz ;
	pole_identity( &work->local ) ;
	work->attackJoint = GCL_GetOptionValue( 'b',
		STR_Strcode( ( u_char const * )"dt01_pole1_hahen" ) ) ;
	resource = GCL_GetOptionValue( 'm',
		STR_Strcode( ( u_char const * )"dt01_pole1" ) ) ;
	work->model = AN_CreateModel( AN_GetModelResource(
		FS_RESID_KEY( FS_RESID_MODEL_A, resource ) ), 0 ) ;
	if( work->model == NULL ) return -1 ;
	AN_SetFrame( work->model, 0 ) ;
	pole_update_model_matrix( work ) ;
	AN_EnableJoint( work->model, MGS00_POLE_VISIBLE_JOINT ) ;
	work->light = DG_LightMatrices[ 0 ] ;
	work->modelBasis = DG_LightMatrices[ 1 ] ;
	DG_SetLightMatrix( work->model, &work->light ) ;
	exclusionId = ( u_int )hash_call_arg ;
	serial = COL_NextSerial() ;
	CAM_TargetInitWithParam( &work->cameraTarget,
		&work->world, serial, work->actor.handle,
		1, 6, MGS00_POLE_CAMERA_GROUP, 0x01000000U, 6,
		pole_grab_collision, 128, exclusionId, 0 ) ;
	targetCollision = &work->cameraTarget.hitSource ;
	targetCollision->frame_flags &= ~COL_FRAME_DISABLED ;
	targetCollision->ignoredAttackAttributes = 0x0001000c ;
	skeleton = &work->model->skeleton[ 1 ] ;
	work->capsuleFar.vx = skeleton->boundOffset.vx ;
	work->capsuleFar.vy = skeleton->boundOffset.vy ;
	work->capsuleFar.vz = 3400.0F ;
	work->capsuleFar.vw = 1.0F ;
	work->capsuleNear.vx = skeleton->boundOffset.vx ;
	work->capsuleNear.vy = skeleton->boundOffset.vy ;
	work->capsuleNear.vz = 0.0F ;
	work->capsuleNear.vw = 1.0F ;
	work->cameraRadius = 280.0F ;
	COL_CreateObjectB( 0.5F, &work->cameraCollision,
		&work->world, serial, work->actor.handle,
		3, 1, 6, MGS00_POLE_COLLISION_GROUP, 0, 0, 0, 1,
		pole_damage_collision, 128, exclusionId, -1, 0 ) ;
	work->cameraCollision.ignoredAttackAttributes = 12 ;
	work->collisionRadius = 300.0F ;
	COL_CreateAndAttach( 0.5F, &work->bodyCollision,
		&work->world, serial, work->actor.handle,
		3, 6, MGS00_POLE_COLLISION_GROUP, 0, 6, 0, 102,
		NULL, 128, exclusionId, -1 ) ;
	COL_CreateObjectB( 0.5F, &work->attackCollision,
		&work->world, serial, work->actor.handle,
		5, 3, 6, MGS00_POLE_COLLISION_GROUP, 0, 6, 0, 102,
		pole_push_collision, 128, exclusionId, -1, 0 ) ;
	MGS00_DamageStateInit( 1.0F, 1.0F, &work->damage.state,
		0, 0, 0, 0, 800, 800, 0 ) ;
	work->cameraCollision.damageState = &work->damage.state ;
	work->attackVolume = NULL ;
	work->attackRadius = 300.0F ;
	attackHandle = MGS00_AttackVolumeCreate( 150.0F, 300.0F,
		NULL, NULL, 0, serial, work->actor.handle,
		( u_char )work->attackShape, 6, 2, 1,
		pole_attack_hit,
		NULL, exclusionId ) ;
	if( attackHandle != 0 ){
		ACT_AddChildActor( work->actor.handle, attackHandle ) ;
		work->attackVolume = ( MGS00_ATTACK_VOLUME * )
			ACT_ResolveHandle( attackHandle ) ;
		if( work->attackVolume != NULL ){
			damageTag = work->cameraCollision.handle ;
			work->attackVolume->collision.damageTag = damageTag ;
			if( work->attackVolume->source != NULL ){
				work->attackVolume->source->damageTag = damageTag ;
			}
			work->attackVolume->collision.hit_target =
				( work->attackVolume->collision.hit_target &
				~0x00ff0000ULL ) | 0x00b40000ULL ;
			work->attackVolume->collision.attackAttributes = 0x100 ;
			work->attackVolume->collision.attackSubAttributes = 0 ;
		}
	}
	work->trailBlend = 0.0F ;
	trailStart.vx = 115.0F ;
	trailStart.vy = -40.0F ;
	trailStart.vz = ( float )PoleOptions.offset[ 0 ] ;
	trailStart.vw = 1.0F ;
	trailEnd.vx = 115.0F ;
	trailEnd.vy = -40.98F ;
	trailEnd.vz = ( float )PoleOptions.offset[ 1 ] ;
	trailEnd.vw = 1.0F ;
	work->trailHandle = MGS00_PlayerBladeEffectCreate(
		&work->model->local, &trailStart, &trailEnd,
		PoleOptions.frames, PoleOptions.color,
		&work->trailBlend ) ;
	MGS00_PlayerBladeEffectDisable( ( u_long )work->trailHandle ) ;
	trailTextureEnabled = PoleOptions.textureEnabled ;
	if( trailTextureEnabled ){
		MGS00_PlayerBladeEffectAttachTexture( ( u_long )work->trailHandle ) ;
	}else{
		MGS00_PlayerBladeEffectDetachTexture( ( u_long )work->trailHandle ) ;
	}
	pole_update_collision( work ) ;
	return 1 ;
}

static void pole_camera_destroy( CAM_ATTACH_TARGET *target,
	u_long flags )
{
	target->classDesc = pole_camera_method_table() ;
	CAM_TargetDestroy( target, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ) MEM_Free( target ) ;
}

u_long MGS00_NewPole( void )
{
	MGS00_POLE_WORK *work ;
	u_long handle ;

	work = ( MGS00_POLE_WORK * )MEM_Alloc( sizeof( *work ), 2, 16 ) ;
	if( work != NULL ) pole_construct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 128, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( pole_initialize( work ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}
