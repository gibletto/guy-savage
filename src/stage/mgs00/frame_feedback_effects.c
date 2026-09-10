#include "pc_runtime.h"
#include "frame_feedback_effects.h"
#include "break_callback_splatter.h"
#include "footstamp_source.h"
#include "overlay_helpers.h"
#include "player.h"
#include "stage_math.h"
#include "wind_manager.h"
#include "../../game/camera.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"

#include <math.h>
#include <string.h>

#include "pc_io.h"
#include <stdio.h>
#include <stdlib.h>

#define MGS00_SIGNAL_TIMER_COLLISION_FLAGS	0x00200000U
#define MGS00_SIGNAL_TIMER_COLLISION_GROUP	2
#define MGS00_SIGNAL_TIMER_COLLISION_SUB_ID	0x10
#define MGS00_SIGNAL_TIMER_COLLISION_VARIANT	0x19
#define MGS00_SIGNAL_TIMER_COLLISION_PRIORITY	0x80
#define MGS00_SIGNAL_TIMER_COLLISION_RADIUS	300.0F
#define MGS00_SIGNAL_TIMER_COLLISION_HEIGHT	600.0F
#define MGS00_SIGNAL_TIMER_RANGE_SQUARED	102400.0F
#define MGS00_SIGNAL_TIMER_SOURCE_ENABLED	0x01000000U
#define MGS00_SIGNAL_TIMER_SOURCE_DIRECTION	0x00000200U

#define MGS00_PAIR_BRIDGE_EVENT_PERIOD	5
#define MGS00_PAIR_BRIDGE_EVENT_COUNT	5
#define MGS00_PAIR_BRIDGE_SOUND_FRAME	60
#define MGS00_PAIR_BRIDGE_SPLATTER_COLOR	0xdc001078U
#define MGS00_PAIR_BRIDGE_VELOCITY	80.0F
#define MGS00_PAIR_BRIDGE_TRACE_SCALE	10.0F
#define MGS00_PAIR_BRIDGE_TRACE_Y	-50.0F
#define MGS00_PAIR_BRIDGE_TRACE_ANGLE	0.785398185F
#define MGS00_PAIR_BRIDGE_DECAL_RADIUS	500.0F

#define MGS00_EFFECT_VECTOR_EPSILON	1.0e-12F

#define MGS00_IMPACT_MIST_GROUP_COUNT	8
#define MGS00_IMPACT_MIST_PARTICLE_COUNT	8
#define MGS00_IMPACT_MIST_MESH_FLAGS	0x000a0005U
#define MGS00_IMPACT_MIST_MESH_STATE	0x42
#define MGS00_IMPACT_MIST_MESH_HIDE	0x00003000U
#define MGS00_IMPACT_MIST_POSITION_RANGE	200.0F
#define MGS00_IMPACT_MIST_RADIUS_MIN	10.0F
#define MGS00_IMPACT_MIST_RADIUS_RANGE	100.0F
#define MGS00_IMPACT_MIST_SIZE_MIN	160.0F
#define MGS00_IMPACT_MIST_SIZE_RANGE	80.0F
#define MGS00_IMPACT_MIST_ANGLE_STEP	0.02617994F
#define MGS00_IMPACT_MIST_VELOCITY_BLEND	0.5F
#define MGS00_IMPACT_MIST_VELOCITY_DAMPING	0.98F
#define MGS00_IMPACT_MIST_WIND_EPSILON	1.0e-6F
#define MGS00_IMPACT_MIST_WIND_RATE	0.035714287F
#define MGS00_IMPACT_MIST_ALPHA_START	128.0F
#define MGS00_IMPACT_MIST_ALPHA_STEP	5.12F
#define MGS00_IMPACT_MIST_PI		3.1415927F
#define MGS00_IMPACT_MIST_TWO_PI	6.2831855F
#define MGS00_IMPACT_MIST_HALF_PI	1.57079637F

#define MGS00_BLOOD_IMPACT_RECORD_COUNT	128
#define MGS00_BLOOD_IMPACT_REQUEST_COUNT	16
#define MGS00_BLOOD_IMPACT_VERTEX_COUNT	512
#define MGS00_BLOOD_IMPACT_MESH_FLAGS	0x000a0002U
#define MGS00_BLOOD_IMPACT_MESH_STATE	0x42
#define MGS00_BLOOD_IMPACT_MAX_ACTIVE	127
#define MGS00_BLOOD_IMPACT_CULL_THRESHOLD	96
#define MGS00_BLOOD_IMPACT_CULL_SCREEN	1.2F
#define MGS00_BLOOD_IMPACT_CULL_DISTANCE_SQ	400000000.0F
#define MGS00_BLOOD_IMPACT_QUAD_SCALE	1.2F
#define MGS00_BLOOD_IMPACT_QUAD_HEIGHT	70.0F
#define MGS00_BLOOD_IMPACT_POLY_EPSILON	1.0e-6F
#define MGS00_BLOOD_IMPACT_SURFACE_DELETE	0x08000000U
#define MGS00_BLOOD_IMPACT_SURFACE_KEEP	0x10000000U
#define MGS00_BLOOD_IMPACT_SURFACE_DYNAMIC	0x20000000U

#define MGS00_BLOOD_DECAL_TRACE_MASK	0x80U
#define MGS00_BLOOD_DECAL_SPEED	500.0F
#define MGS00_BLOOD_DECAL_BLEND	0.9F
#define MGS00_BLOOD_DECAL_DROP	30.0F
#define MGS00_BLOOD_DECAL_HIT_LIFT	1.0F
#define MGS00_BLOOD_DECAL_SCATTER	50.0F
#define MGS00_BLOOD_DECAL_MIN_RADIUS	50.0F

#define MGS00_SURFACE_DECAL_MESH_FLAGS	0x000a0002U
#define MGS00_SURFACE_DECAL_MESH_STATE	0x42
#define MGS00_SURFACE_DECAL_VERTEX_COUNT	4
#define MGS00_SURFACE_DECAL_ALPHA	128.0F
#define MGS00_SURFACE_DECAL_FADE_FRAME	1500
#define MGS00_SURFACE_DECAL_END_FRAME	1800
#define MGS00_SURFACE_DECAL_WALL_OFFSET	15.0F
#define MGS00_SURFACE_DECAL_PER_FRAME_LIMIT	8

typedef struct _MGS00_ACTOR_SIGNAL_TIMER {
	ACT_NODE	actor ;
	u_int		state ;
	int		*request ;
	COL_OBJ		collision ;
	FVECTOR		position ;
	FVECTOR		direction ;
	u_long64	targetHandle ;
	u_long		parentHandle ;
	MGS00_ACTOR_SIGNAL_CALLBACK callback ;
} MGS00_ACTOR_SIGNAL_TIMER ;

typedef struct _MGS00_PAIR_BRIDGE {
	ACT_NODE	actor ;
	AN_MODEL	*model[ 2 ] ;
	int		lifetime ;
	int		frame ;
} MGS00_PAIR_BRIDGE ;

typedef struct _MGS00_IMPACT_MIST_ATTRIBUTE {
	short r, g, b, a ;
	short u0, v0, q0, adc0 ;
	short tangentX, tangentY, tangentZ, tangentW ;
	short u1, v1, q1, adc1 ;
} MGS00_IMPACT_MIST_ATTRIBUTE ;

typedef struct _MGS00_IMPACT_MIST_GROUP {
	GS_MESH_PART	*part ;
	float		radius[ MGS00_IMPACT_MIST_PARTICLE_COUNT ] ;
	float		angle[ MGS00_IMPACT_MIST_PARTICLE_COUNT ] ;
	FVECTOR		velocity[ MGS00_IMPACT_MIST_PARTICLE_COUNT ] ;
	float		alpha[ MGS00_IMPACT_MIST_PARTICLE_COUNT ] ;
} MGS00_IMPACT_MIST_GROUP ;

typedef struct _MGS00_IMPACT_MIST {
	ACT_NODE	actor ;
	int		frame ;
	MGS00_IMPACT_MIST_GROUP group[ MGS00_IMPACT_MIST_GROUP_COUNT ] ;
	FVECTOR		position ;
} MGS00_IMPACT_MIST ;

typedef struct _MGS00_BLOOD_IMPACT_ATTRIBUTE {
	short r, g, b, a ;
	short u, v, q, adc ;
} MGS00_BLOOD_IMPACT_ATTRIBUTE ;

typedef struct _MGS00_BLOOD_IMPACT_RECORD {
	FVECTOR	position ;
	float	radius ;
	float	age ;
	COL_POLY *polygon ;
	struct _MGS00_BLOOD_IMPACT_RECORD *next ;
	u_int	flags ;
} MGS00_BLOOD_IMPACT_RECORD ;

typedef struct _MGS00_BLOOD_IMPACT_REQUEST {
	FVECTOR	corner[ 4 ] ;
	COL_POLY *polygon ;
	float	radius ;
} MGS00_BLOOD_IMPACT_REQUEST ;

typedef struct _MGS00_BLOOD_IMPACT_WORK {
	ACT_NODE actor ;
	MGS00_BLOOD_IMPACT_RECORD record[ MGS00_BLOOD_IMPACT_RECORD_COUNT ] ;
	MGS00_BLOOD_IMPACT_REQUEST request[ MGS00_BLOOD_IMPACT_REQUEST_COUNT ] ;
	GS_MESH_PART *part ;
	int requestCount ;
	MGS00_BLOOD_IMPACT_RECORD *activeHead ;
	int activeCount ;
	MGS00_BLOOD_IMPACT_RECORD *freeHead ;
} MGS00_BLOOD_IMPACT_WORK ;

typedef struct _MGS00_BLOOD_DECAL_WORK {
	ACT_NODE actor ;
	FVECTOR position ;
	FVECTOR velocity ;
	FVECTOR step ;
	int timer ;
	int period ;
	int remaining ;
	int mode ;
	int spawnCount ;
	float radius ;
	u_int flags ;
	u_int textureId ;
} MGS00_BLOOD_DECAL_WORK ;

typedef struct _MGS00_SURFACE_DECAL_WORK {
	ACT_NODE actor ;
	GS_MESH_PART *part ;
	int frame ;
	float alpha ;
	COL_POLY *polygon ;
	u_int flags ;
} MGS00_SURFACE_DECAL_WORK ;

typedef char mgs00_impact_mist_attribute_size_check[
	sizeof( MGS00_IMPACT_MIST_ATTRIBUTE ) == 0x20 ? 1 : -1 ] ;
typedef char mgs00_blood_impact_attribute_size_check[
	sizeof( MGS00_BLOOD_IMPACT_ATTRIBUTE ) == 0x10 ? 1 : -1 ] ;

static void ActorSignalTimerAct( void *actorContext ) ;
static void ActorSignalTimerDie( void *actorContext,
	u_long flags ) ;

static ACT_VTABLE const ActorSignalTimerVtable = {
	.destroy = ActorSignalTimerDie,
	.update = ActorSignalTimerAct
} ;

static void ActorSignalTimerConstruct(
	MGS00_ACTOR_SIGNAL_TIMER *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &ActorSignalTimerVtable ;
	COL_ConstructObject( &work->collision ) ;
}

static void PairBridgeAct( void *actorContext ) ;
static void PairBridgeDie( void *actorContext, u_long flags ) ;

static ACT_VTABLE const PairBridgeVtable = {
	.destroy = PairBridgeDie,
	.update = PairBridgeAct
} ;

static void PairBridgeConstruct( MGS00_PAIR_BRIDGE *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &PairBridgeVtable ;
}

static void ImpactMistAct( void *actorContext ) ;
static void ImpactMistDie( void *actorContext, u_long flags ) ;

static ACT_VTABLE const ImpactMistVtable = {
	.destroy = ImpactMistDie,
	.update = ImpactMistAct
} ;

static void ImpactMistConstruct( MGS00_IMPACT_MIST *work )

{
	int i ;

	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &ImpactMistVtable ;
	for( i = 0 ; i < MGS00_IMPACT_MIST_GROUP_COUNT ; i++ ){
		work->group[ i ].part = NULL ;
	}
}

static u_long BloodImpactHandle ;

void MGS00_ResetBloodImpactData( void )
{
	BloodImpactHandle = 0 ;
}

int MGS00_TestBloodImpactContact( FVECTOR const *position,
	COL_POLY const *polygon )
{
	MGS00_BLOOD_IMPACT_WORK *work ;
	MGS00_BLOOD_IMPACT_RECORD *record ;
	float dx, dy, dz ;

	if( polygon == NULL || BloodImpactHandle == 0 ) return 0 ;
	work = ( MGS00_BLOOD_IMPACT_WORK * )ACT_ResolveHandle( BloodImpactHandle ) ;
	if( work == NULL ) return 0 ;
	for( record = &work->record[ 0 ] ; record != NULL ; record = record->next ){
		if( record->polygon != polygon ) continue ;
		dx = record->position.vx - position->vx ;
		dy = record->position.vy - position->vy ;
		dz = record->position.vz - position->vz ;
		if( dx * dx + dy * dy + dz * dz < 4000000.0F ) return 1 ;
	}
	return 0 ;
}
static u_int EffectColor = 0x80646418U ;
static u_int ImpactColor = 0x80ababe8U ;

static void BloodImpactAct( void *actorContext ) ;
static void BloodImpactDie( void *actorContext, u_long flags ) ;

static ACT_VTABLE const BloodImpactVtable = {
	.destroy = BloodImpactDie,
	.update = BloodImpactAct
} ;

static void BloodImpactConstruct( MGS00_BLOOD_IMPACT_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &BloodImpactVtable ;
	work->part = NULL ;
}

static void BloodDecalAct( void *actorContext ) ;
static void BloodDecalDie( void *actorContext, u_long flags ) ;

static ACT_VTABLE const BloodDecalVtable = {
	.destroy = BloodDecalDie,
	.update = BloodDecalAct
} ;

static void BloodDecalConstruct( MGS00_BLOOD_DECAL_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &BloodDecalVtable ;
}

static void SurfaceDecalAct( void *actorContext ) ;
static void SurfaceDecalDie( void *actorContext,
	u_long flags ) ;

static ACT_VTABLE const SurfaceDecalVtable = {
	.destroy = SurfaceDecalDie,
	.update = SurfaceDecalAct
} ;

static void SurfaceDecalConstruct( MGS00_SURFACE_DECAL_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &SurfaceDecalVtable ;
	work->part = NULL ;
}

static int SurfaceDecalFrame ;
static int SurfaceDecalCount ;

static u_int effect_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static int PairBridgeInit( MGS00_PAIR_BRIDGE *work, AN_MODEL *first,
	AN_MODEL *second, int lifetime )
{
	work->model[ 0 ] = first ;
	work->model[ 1 ] = second ;
	work->lifetime = lifetime ;
	work->frame = 0 ;
	return 0 ;
}

static void PairBridgeAct( void *actorContext )
{
	MGS00_PAIR_BRIDGE *work = actorContext ;

	AN_MODEL *model ;
	FMATRIX *joint ;
	FVECTOR velocity, rotated, line[ 3 ], hit ;
	COL_POLY *polygon ;
	u_int side, jointIndex ;

	if( GS_Environment( "GS_TRACE_PAIR" ) != NULL &&
		( ACT_FrameCount % 60 == 0 || work->lifetime < 0 ) )
		fprintf( stderr, "[pair-bridge] frame=%u actor=%x life=%d\n",
			ACT_FrameCount, ( u_int )work->actor.handle, work->lifetime ) ;
	if( work->lifetime < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return ;
	}

	if( ( effect_random() >> 16 ) % MGS00_PAIR_BRIDGE_EVENT_PERIOD == 0 ){
		side = effect_random() >> 16 & 1U ;
		jointIndex = ( effect_random() >> 16 ) %
			MGS00_PAIR_BRIDGE_EVENT_COUNT ;
		model = work->model[ side ] ;
		joint = &model->worldMats[ jointIndex ] ;
		velocity = *( FVECTOR * )&joint->m[ 0 ][ 0 ] ;
		if( side == 0 ){
			velocity.vx *= -MGS00_PAIR_BRIDGE_VELOCITY ;
			velocity.vy *= -MGS00_PAIR_BRIDGE_VELOCITY ;
			velocity.vz *= -MGS00_PAIR_BRIDGE_VELOCITY ;
			velocity.vw *= -MGS00_PAIR_BRIDGE_VELOCITY ;
		}else{
			velocity.vx *= MGS00_PAIR_BRIDGE_VELOCITY ;
			velocity.vy *= MGS00_PAIR_BRIDGE_VELOCITY ;
			velocity.vz *= MGS00_PAIR_BRIDGE_VELOCITY ;
			velocity.vw *= MGS00_PAIR_BRIDGE_VELOCITY ;
		}
		MGS00_NewJointSplatter( ( FVECTOR * )&joint->m[ 3 ][ 0 ],
			&velocity, MGS00_PAIR_BRIDGE_SPLATTER_COLOR,
			MGS00_PAIR_BRIDGE_SPLATTER_COLOR ) ;
		MGS00_NewImpactMist( ( FVECTOR * )&joint->m[ 3 ][ 0 ],
			&velocity ) ;

		if( ( effect_random() >> 16 & 3U ) == 0 ){
			velocity.vy = MGS00_PAIR_BRIDGE_TRACE_Y ;
			velocity.vx *= MGS00_PAIR_BRIDGE_TRACE_SCALE ;
			velocity.vy *= MGS00_PAIR_BRIDGE_TRACE_SCALE ;
			velocity.vz *= MGS00_PAIR_BRIDGE_TRACE_SCALE ;
			velocity.vw *= MGS00_PAIR_BRIDGE_TRACE_SCALE ;
			MGS00_RandomRotateVector(
				MGS00_PAIR_BRIDGE_TRACE_ANGLE, &rotated, &velocity ) ;
			line[ 0 ] = *( FVECTOR * )&joint->m[ 3 ][ 0 ] ;
			line[ 1 ].vx = line[ 0 ].vx + rotated.vx ;
			line[ 1 ].vy = line[ 0 ].vy + rotated.vy ;
			line[ 1 ].vz = line[ 0 ].vz + rotated.vz ;
			line[ 1 ].vw = line[ 0 ].vw + rotated.vw ;
			line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
			line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
			line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
			line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
			polygon = COL_LineCheck( line, &hit, 0 ) ;
			if( polygon != NULL ){
				MGS00_NewBloodDecal(
					MGS00_PAIR_BRIDGE_DECAL_RADIUS,
					&hit, &velocity, polygon, 8, 1, 1, 0,
					STR_Strcode( ( u_char const * )"blood_03_alp" ) ) ;
			}
		}
	}

	if( work->frame >= 0 ){
		work->frame++ ;
		if( work->frame >= MGS00_PAIR_BRIDGE_SOUND_FRAME ){
			SD_Play3DObject( 0xe10f8, NULL, NULL,
				( FVECTOR * )&work->model[ 0 ]->worldMats[ 0 ].m[ 3 ][ 0 ],
				NULL ) ;
			SD_Play3DObject( 0xe10f8, NULL, NULL,
				( FVECTOR * )&work->model[ 1 ]->worldMats[ 0 ].m[ 3 ][ 0 ],
				NULL ) ;
			work->frame = -1 ;
		}
	}
	work->lifetime-- ;
}

u_long MGS00_NewPairBridge( AN_MODEL *first, AN_MODEL *second,
	int lifetime )
{
	MGS00_PAIR_BRIDGE *work ;
	u_long handle ;
	float available ;
	float total ;

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;

	work = ( MGS00_PAIR_BRIDGE * )MEM_Alloc(
		sizeof( MGS00_PAIR_BRIDGE ), 2, 0x10 ) ;
	if( work != NULL ){
		PairBridgeConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( PairBridgeInit( work, first, second, lifetime ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void PairBridgeRelease( MGS00_PAIR_BRIDGE *work )
{
	( void )work ;
}

static void PairBridgeDie( void *actorContext,
	u_long flags )
{
	MGS00_PAIR_BRIDGE *work = actorContext ;

	work->actor.vtable = &PairBridgeVtable ;
	PairBridgeRelease( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

static float effect_random_signed( void )
{
	union {
		u_int bits ;
		float value ;
	} random ;

	random.bits = ( effect_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static float effect_random_unit( void )
{
	union {
		u_int bits ;
		float value ;
	} random ;

	random.bits = ( effect_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float effect_rsqrt( float value )
{
	return 1.0F / sqrtf( value ) ;
}

void MGS00_RandomRotateVector( float maximumAngle, FVECTOR *output,
	FVECTOR const *input )
{
	FVECTOR axisAngle ;
	FVECTOR quaternion ;
	FVECTOR source ;
	FMATRIX rotation ;
	float lengthSquared, scale ;

	axisAngle.vx = effect_random_signed() ;
	axisAngle.vy = effect_random_signed() ;
	axisAngle.vz = effect_random_signed() ;
	if( axisAngle.vx == 0.0F && axisAngle.vy == 0.0F &&
		axisAngle.vz == 0.0F ){
		axisAngle.vz = 1.0F ;
	}
	lengthSquared = axisAngle.vx * axisAngle.vx +
		axisAngle.vy * axisAngle.vy + axisAngle.vz * axisAngle.vz ;
	if( lengthSquared > MGS00_EFFECT_VECTOR_EPSILON ){
		scale = effect_rsqrt( lengthSquared ) ;
		axisAngle.vx *= scale ;
		axisAngle.vy *= scale ;
		axisAngle.vz *= scale ;
	}
	axisAngle.vw = maximumAngle * effect_random_unit() ;
	MGS00_QuatSetValue( &quaternion, &axisAngle ) ;
	MT_QuatNormalize( &quaternion, &quaternion ) ;
	MT_QuatToMatrix( &rotation, &quaternion ) ;

	source = *input ;
	output->vx = rotation.m[ 0 ][ 0 ] * source.vx +
		rotation.m[ 1 ][ 0 ] * source.vy +
		rotation.m[ 2 ][ 0 ] * source.vz ;
	output->vy = rotation.m[ 0 ][ 1 ] * source.vx +
		rotation.m[ 1 ][ 1 ] * source.vy +
		rotation.m[ 2 ][ 1 ] * source.vz ;
	output->vz = rotation.m[ 0 ][ 2 ] * source.vx +
		rotation.m[ 1 ][ 2 ] * source.vy +
		rotation.m[ 2 ][ 2 ] * source.vz ;
	output->vw = rotation.m[ 0 ][ 3 ] * source.vx +
		rotation.m[ 1 ][ 3 ] * source.vy +
		rotation.m[ 2 ][ 3 ] * source.vz ;
}

static void *effect_scratch( u_int offset )
{
	return GS_NativeScratchpad + offset ;
}

static int effect_mesh_buffer( GS_MESH_PART *part )
{
	return ( int )part->bufferClock ;
}

static void effect_set_mesh_buffer( GS_MESH_PART *part, int buffer )
{
	part->bufferClock = ( u_int )buffer ;
}

static void blood_impact_transform( FVECTOR *destination,
	FMATRIX const *matrix, FVECTOR const *source )
{
	FVECTOR input ;

	input = *source ;
	destination->vx = matrix->m[ 0 ][ 0 ] * input.vx +
		matrix->m[ 1 ][ 0 ] * input.vy +
		matrix->m[ 2 ][ 0 ] * input.vz +
		matrix->m[ 3 ][ 0 ] * input.vw ;
	destination->vy = matrix->m[ 0 ][ 1 ] * input.vx +
		matrix->m[ 1 ][ 1 ] * input.vy +
		matrix->m[ 2 ][ 1 ] * input.vz +
		matrix->m[ 3 ][ 1 ] * input.vw ;
	destination->vz = matrix->m[ 0 ][ 2 ] * input.vx +
		matrix->m[ 1 ][ 2 ] * input.vy +
		matrix->m[ 2 ][ 2 ] * input.vz +
		matrix->m[ 3 ][ 2 ] * input.vw ;
	destination->vw = matrix->m[ 0 ][ 3 ] * input.vx +
		matrix->m[ 1 ][ 3 ] * input.vy +
		matrix->m[ 2 ][ 3 ] * input.vz +
		matrix->m[ 3 ][ 3 ] * input.vw ;
}

static int blood_impact_vector_is_zero( FVECTOR const *vector )
{
	return fabsf( vector->vx ) < MGS00_BLOOD_IMPACT_POLY_EPSILON &&
		fabsf( vector->vy ) < MGS00_BLOOD_IMPACT_POLY_EPSILON &&
		fabsf( vector->vz ) < MGS00_BLOOD_IMPACT_POLY_EPSILON ;
}

static void blood_impact_normalize( FVECTOR *vector )
{
	float lengthSquared, scale ;

	lengthSquared = vector->vx * vector->vx +
		vector->vy * vector->vy + vector->vz * vector->vz ;
	if( lengthSquared > MGS00_EFFECT_VECTOR_EPSILON ){
		scale = effect_rsqrt( lengthSquared ) ;
		vector->vx *= scale ;
		vector->vy *= scale ;
		vector->vz *= scale ;
		vector->vw *= scale ;
	}
}

static MGS00_BLOOD_IMPACT_RECORD *BloodImpactTakeFree(
	MGS00_BLOOD_IMPACT_WORK *work )
{
	MGS00_BLOOD_IMPACT_RECORD *record ;

	record = work->freeHead ;
	if( record != NULL ) work->freeHead = record->next ;
	return record ;
}

static void BloodImpactReturnFree( MGS00_BLOOD_IMPACT_WORK *work,
	MGS00_BLOOD_IMPACT_RECORD *record )
{
	record->next = work->freeHead ;
	work->freeHead = record ;
}

static void BloodImpactAppendActive( MGS00_BLOOD_IMPACT_WORK *work,
	MGS00_BLOOD_IMPACT_RECORD *record )
{
	MGS00_BLOOD_IMPACT_RECORD *tail ;

	if( work->activeHead == NULL ){
		work->activeHead = record ;
		record->next = NULL ;
		return ;
	}
	tail = work->activeHead ;
	while( tail->next != NULL ) tail = tail->next ;
	tail->next = record ;
	record->next = NULL ;
}

static void BloodImpactBuildMesh( DG_TEX *texture,
	GS_MESH_PART *part )
{
	FVECTOR *vertices ;
	MGS00_BLOOD_IMPACT_ATTRIBUTE *attribute ;
	short u0, u1, v0, v1 ;
	int i, vertex ;

	TEX_BindMeshTexture( part, texture ) ;
	part->texture.alpha.data = MGS00_BLOOD_IMPACT_MESH_STATE ;
	vertices = ( FVECTOR * )effect_scratch( 0 ) ;
	attribute = ( MGS00_BLOOD_IMPACT_ATTRIBUTE * )effect_scratch( 0x2000 ) ;
	u0 = ( short )( int )( texture->u_offset * 4096.0F ) ;
	u1 = ( short )( int )( ( texture->u_offset + texture->u_scale ) *
		4096.0F ) ;
	v0 = ( short )( int )( texture->v_offset * 4096.0F ) ;
	v1 = ( short )( int )( ( texture->v_offset + texture->v_scale ) *
		4096.0F ) ;
	memset( vertices, 0, sizeof( FVECTOR ) * MGS00_BLOOD_IMPACT_VERTEX_COUNT ) ;
	for( i = 0 ; i < MGS00_BLOOD_IMPACT_RECORD_COUNT ; i++ ){
		vertex = i * 4 ;
		attribute[ vertex + 0 ].u = u0 ;
		attribute[ vertex + 0 ].v = v0 ;
		attribute[ vertex + 0 ].adc = ( short )( u_short )0x8fff ;
		attribute[ vertex + 1 ].u = u1 ;
		attribute[ vertex + 1 ].v = v0 ;
		attribute[ vertex + 1 ].adc = ( short )( u_short )0x8fff ;
		attribute[ vertex + 2 ].u = u0 ;
		attribute[ vertex + 2 ].v = v1 ;
		attribute[ vertex + 2 ].adc = 0x0fff ;
		attribute[ vertex + 3 ].u = u1 ;
		attribute[ vertex + 3 ].v = v1 ;
		attribute[ vertex + 3 ].adc = 0x0fff ;
		for( vertex = i * 4 ; vertex < i * 4 + 4 ; vertex++ ){
			attribute[ vertex ].r = 0x20 ;
			attribute[ vertex ].g = 0x78 ;
			attribute[ vertex ].b = 0x78 ;
			attribute[ vertex ].a = 0 ;
			attribute[ vertex ].q = 0x1000 ;
		}
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertices, 0x10,
		MGS00_BLOOD_IMPACT_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertices, 0x10,
		MGS00_BLOOD_IMPACT_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attribute, 0x10,
		MGS00_BLOOD_IMPACT_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 0x10,
		MGS00_BLOOD_IMPACT_VERTEX_COUNT ) ;
}

static int BloodImpactInit( MGS00_BLOOD_IMPACT_WORK *work )

{
	MGS00_BLOOD_IMPACT_RECORD *record ;
	DG_TEX *texture ;
	int i ;

	work->part = NULL ;
	work->requestCount = 0 ;
	work->activeHead = NULL ;
	work->activeCount = 0 ;
	work->freeHead = &work->record[ 0 ] ;
	for( i = 0 ; i < MGS00_BLOOD_IMPACT_RECORD_COUNT ; i++ ){
		record = &work->record[ i ] ;
		memset( &record->position, 0, sizeof( record->position ) ) ;
		record->radius = 0.0F ;
		record->age = 0.0F ;
		record->polygon = NULL ;
		record->next = i < MGS00_BLOOD_IMPACT_RECORD_COUNT - 1 ?
			&work->record[ i + 1 ] : NULL ;
		record->flags = 0 ;
	}
	for( i = 0 ; i < MGS00_BLOOD_IMPACT_REQUEST_COUNT ; i++ ){
		memset( work->request[ i ].corner, 0,
			sizeof( work->request[ i ].corner ) ) ;
		work->request[ i ].polygon = NULL ;
		work->request[ i ].radius = 0.0F ;
	}
	texture = DG_GetTexture(
		STR_Strcode( ( u_char const * )"blood_03_alp" ) ) ;
	work->part = GS_CreateMeshPartSimple( MGS00_BLOOD_IMPACT_MESH_FLAGS,
		MGS00_BLOOD_IMPACT_VERTEX_COUNT ) ;
	if( work->part != NULL ) TEX_AcquireTexturePage( work->part, 0 ) ;
	if( work->part == NULL ){
		DBG_Printf( "null prim\n" ) ;
		return -1 ;
	}
	BloodImpactBuildMesh( texture, work->part ) ;
	return 0 ;
}

static int BloodImpactOffscreen( MGS00_BLOOD_IMPACT_RECORD const *record )
{
	FVECTOR projected ;
	float const *camera ;
	float dx, dy, dz ;

	blood_impact_transform( &projected,
		( FMATRIX const * )CAM_GetProjMatrixPtr(), &record->position ) ;
	projected.vx /= projected.vw ;
	projected.vy /= projected.vw ;
	projected.vz /= projected.vw ;
	projected.vw /= projected.vw ;
	if( fabsf( projected.vx ) <= MGS00_BLOOD_IMPACT_CULL_SCREEN &&
		fabsf( projected.vy ) <= MGS00_BLOOD_IMPACT_CULL_SCREEN ){
		return 0 ;
	}
	camera = CAM_GetMatrixPtr() + 12 ;
	dx = record->position.vx - camera[ 0 ] ;
	dy = record->position.vy - camera[ 1 ] ;
	dz = record->position.vz - camera[ 2 ] ;
	return dx * dx + dy * dy + dz * dz >
		MGS00_BLOOD_IMPACT_CULL_DISTANCE_SQ ;
}

static int BloodImpactSurfaceLives( COL_POLY const *polygon )
{
	u_int flags ;

	flags = polygon->mask ;
	if( flags & MGS00_BLOOD_IMPACT_SURFACE_DELETE ) return 0 ;
	if( flags & MGS00_BLOOD_IMPACT_SURFACE_KEEP ) return 1 ;
	if( ( flags & MGS00_BLOOD_IMPACT_SURFACE_DYNAMIC ) == 0 ) return 1 ;
	return HZD_IsPlaneMaterialIdle( polygon->treeNode ) != 0 ;
}

static void BloodImpactAct( void *actorContext )

{
	MGS00_BLOOD_IMPACT_WORK *work = actorContext ;

	MGS00_BLOOD_IMPACT_RECORD *record, *next, *previousActive ;
	MGS00_BLOOD_IMPACT_REQUEST *request ;
	FVECTOR *currentVertex, *previousVertex ;
	MGS00_BLOOD_IMPACT_ATTRIBUTE *currentAttribute, *previousAttribute ;
	int buffer, vertexCount, removalSeen, remove, i, j, requestCount ;

	buffer = 1 - effect_mesh_buffer( work->part ) ;
	effect_set_mesh_buffer( work->part, buffer ) ;
	currentVertex = work->part->vertexBuf[ buffer ] ;
	previousVertex = work->part->vertexBuf[ 1 - buffer ] ;
	currentAttribute = ( MGS00_BLOOD_IMPACT_ATTRIBUTE * )
		work->part->attributeBuf[ buffer ] ;
	previousAttribute = ( MGS00_BLOOD_IMPACT_ATTRIBUTE * )
		work->part->attributeBuf[ 1 - buffer ] ;
	vertexCount = 0 ;
	removalSeen = 0 ;
	previousActive = NULL ;
	record = work->activeHead ;
	while( record != NULL ){
		next = record->next ;
		if( removalSeen || ( record->flags & 1U ) != 0 ){
			memcpy( currentVertex, previousVertex,
				4 * sizeof( *currentVertex ) ) ;
			memcpy( currentAttribute, previousAttribute,
				4 * sizeof( *currentAttribute ) ) ;
			record->flags &= ~1U ;
		}
		if( removalSeen ) record->flags |= 1U ;
		currentVertex += 4 ;
		previousVertex += 4 ;
		currentAttribute += 4 ;
		previousAttribute += 4 ;
		vertexCount += 4 ;
		remove = 0 ;
		if( work->activeCount > MGS00_BLOOD_IMPACT_CULL_THRESHOLD &&
			BloodImpactOffscreen( record ) ){
			remove = 1 ;
		}else if( !BloodImpactSurfaceLives( record->polygon ) ){
			remove = 1 ;
		}
		if( remove ){
			removalSeen = 1 ;
			currentVertex -= 4 ;
			currentAttribute -= 4 ;
			if( previousActive == NULL ){
				work->activeHead = record->next ;
			}else{
				previousActive->next = record->next ;
			}
			BloodImpactReturnFree( work, record ) ;
			work->activeCount-- ;
		}else{
			previousActive = record ;
		}
		record = next ;
	}

	requestCount = work->requestCount ;
	if( requestCount + work->activeCount >=
		MGS00_BLOOD_IMPACT_RECORD_COUNT ){
		requestCount = MGS00_BLOOD_IMPACT_MAX_ACTIVE - work->activeCount ;
		work->requestCount = requestCount ;
	}
	request = work->request ;
	for( i = 0 ; i < requestCount &&
		vertexCount < MGS00_BLOOD_IMPACT_VERTEX_COUNT ; i++, request++ ){
		record = BloodImpactTakeFree( work ) ;
		if( record == NULL ) break ;
		AN_VecLerp( 0.5F, &record->position,
			&request->corner[ 0 ], &request->corner[ 3 ] ) ;
		record->radius = sqrtf(
			record->position.vx * record->position.vx +
			record->position.vy * record->position.vy +
			record->position.vz * record->position.vz ) ;
		record->age = 0.0F ;
		record->polygon = request->polygon ;
		record->radius = request->radius ;
		record->flags = 0 ;
		BloodImpactAppendActive( work, record ) ;
		work->activeCount++ ;
		memcpy( currentVertex, request->corner,
			4 * sizeof( *currentVertex ) ) ;
		for( j = 0 ; j < 4 ; j++ ){
			currentAttribute[ j ].a = 0x80 ;
		}
		record->flags = 1 ;
		currentVertex += 4 ;
		currentAttribute += 4 ;
		vertexCount += 4 ;
	}
	work->requestCount = 0 ;
	while( vertexCount < MGS00_BLOOD_IMPACT_VERTEX_COUNT ){
		memset( currentVertex, 0, sizeof( *currentVertex ) ) ;
		currentAttribute->a = 0 ;
		currentVertex++ ;
		currentAttribute++ ;
		vertexCount++ ;
	}
}

static int BloodImpactDuplicate( FVECTOR const *position,
	COL_POLY const *polygon )
{
	MGS00_BLOOD_IMPACT_WORK *work ;
	MGS00_BLOOD_IMPACT_RECORD *record ;
	float dx, dy, dz ;

	if( polygon == NULL || BloodImpactHandle == 0 ) return 0 ;
	work = ( MGS00_BLOOD_IMPACT_WORK * )
		ACT_ResolveHandle( BloodImpactHandle ) ;
	if( work == NULL ) return 0 ;
	for( record = work->activeHead ; record != NULL ; record = record->next ){
		if( record->polygon != polygon ) continue ;
		dx = record->position.vx - position->vx ;
		dy = record->position.vy - position->vy ;
		dz = record->position.vz - position->vz ;
		if( dx * dx + dy * dy + dz * dz <
			record->radius * record->radius ) return 1 ;
	}
	return 0 ;
}

static void BloodImpactRelease( MGS00_BLOOD_IMPACT_WORK *work )

{
	BloodImpactHandle = 0 ;
	if( work->part != NULL ){
		TEX_ReleaseTexturePage( work->part ) ;
		GS_FreeMeshPart( work->part ) ;
	}
}

static void BloodImpactDie( void *actorContext,
	u_long flags )
{
	MGS00_BLOOD_IMPACT_WORK *work = actorContext ;

	work->actor.vtable = &BloodImpactVtable ;
	BloodImpactRelease( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

u_long MGS00_NewBloodImpact( float radius, FVECTOR const *hitPoint,
	COL_POLY *polygon, int life, int mode, u_int textureId )

{
	MGS00_BLOOD_IMPACT_WORK *work ;
	MGS00_BLOOD_IMPACT_REQUEST *request ;
	FMATRIX basis ;
	FVECTOR difference, local[ 4 ], footstamp[ 4 ] ;
	u_long handle ;
	float available, total, scaledRadius ;
	int i ;

	( void )life ;
	( void )mode ;
	( void )textureId ;
	if( polygon == NULL || polygon->normal.vy == 0.0F ) return 0 ;
	if( polygon->flags & COL_POLY_TRIANGLE ){
		DBG_Printf( "not rectangle\n" ) ;
		return 0 ;
	}
	difference.vx = polygon->vertices[ 0 ].vx - polygon->vertices[ 1 ].vx ;
	difference.vy = polygon->vertices[ 0 ].vy - polygon->vertices[ 1 ].vy ;
	difference.vz = polygon->vertices[ 0 ].vz - polygon->vertices[ 1 ].vz ;
	difference.vw = polygon->vertices[ 0 ].vw - polygon->vertices[ 1 ].vw ;
	if( blood_impact_vector_is_zero( &difference ) ) return 0 ;

	if( BloodImpactHandle == 0 ){
		available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
		total = ( float )MEM_GetTotalMemorySize( 2 ) ;
		handle = 0 ;
		if( MEM_GetDebugTag() < available / total ){
			work = ( MGS00_BLOOD_IMPACT_WORK * )MEM_Alloc(
				sizeof( MGS00_BLOOD_IMPACT_WORK ), 2, 0x10 ) ;
			if( work != NULL ){
				BloodImpactConstruct( work ) ;
				handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
				if( handle == 0 ){
					ACT_DestroyNode( &work->actor ) ;
				}else if( BloodImpactInit( work ) < 0 ){
					ACT_DestroyNode( &work->actor ) ;
					handle = 0 ;
				}
			}
		}
		BloodImpactHandle = handle ;
	}
	if( BloodImpactDuplicate( hitPoint, polygon ) ) return 0 ;

	basis.m[ 0 ][ 0 ] = hitPoint->vx - polygon->vertices[ 0 ].vx ;
	basis.m[ 0 ][ 1 ] = hitPoint->vy - polygon->vertices[ 0 ].vy ;
	basis.m[ 0 ][ 2 ] = hitPoint->vz - polygon->vertices[ 0 ].vz ;
	basis.m[ 0 ][ 3 ] = hitPoint->vw - polygon->vertices[ 0 ].vw ;
	blood_impact_normalize( &basis.row[ 0 ] ) ;
	basis.row[ 1 ] = polygon->normal ;
	basis.m[ 2 ][ 0 ] = basis.m[ 0 ][ 1 ] * basis.m[ 1 ][ 2 ] -
		basis.m[ 0 ][ 2 ] * basis.m[ 1 ][ 1 ] ;
	basis.m[ 2 ][ 1 ] = basis.m[ 0 ][ 2 ] * basis.m[ 1 ][ 0 ] -
		basis.m[ 0 ][ 0 ] * basis.m[ 1 ][ 2 ] ;
	basis.m[ 2 ][ 2 ] = basis.m[ 0 ][ 0 ] * basis.m[ 1 ][ 1 ] -
		basis.m[ 0 ][ 1 ] * basis.m[ 1 ][ 0 ] ;
	basis.m[ 2 ][ 3 ] = 0.0F ;
	blood_impact_normalize( &basis.row[ 2 ] ) ;
	basis.row[ 3 ] = *hitPoint ;

	scaledRadius = radius * MGS00_BLOOD_IMPACT_QUAD_SCALE ;
	local[ 0 ].vx = -scaledRadius ; local[ 0 ].vy = MGS00_BLOOD_IMPACT_QUAD_HEIGHT ;
	local[ 0 ].vz = -scaledRadius ; local[ 0 ].vw = 1.0F ;
	local[ 1 ].vx = scaledRadius ; local[ 1 ].vy = MGS00_BLOOD_IMPACT_QUAD_HEIGHT ;
	local[ 1 ].vz = -scaledRadius ; local[ 1 ].vw = 1.0F ;
	local[ 2 ].vx = -scaledRadius ; local[ 2 ].vy = MGS00_BLOOD_IMPACT_QUAD_HEIGHT ;
	local[ 2 ].vz = scaledRadius ; local[ 2 ].vw = 1.0F ;
	local[ 3 ].vx = scaledRadius ; local[ 3 ].vy = MGS00_BLOOD_IMPACT_QUAD_HEIGHT ;
	local[ 3 ].vz = scaledRadius ; local[ 3 ].vw = 1.0F ;
	for( i = 0 ; i < 4 ; i++ ){
		blood_impact_transform( &local[ i ], &basis, &local[ i ] ) ;
	}
	work = ( MGS00_BLOOD_IMPACT_WORK * )
		ACT_ResolveHandle( BloodImpactHandle ) ;
	if( work != NULL && work->requestCount < MGS00_BLOOD_IMPACT_REQUEST_COUNT ){
		request = &work->request[ work->requestCount ] ;
		memcpy( request->corner, local, sizeof( request->corner ) ) ;
		request->polygon = polygon ;
		request->radius = radius ;
		work->requestCount++ ;

		local[ 0 ].vx = -radius ; local[ 0 ].vy = MGS00_BLOOD_IMPACT_QUAD_HEIGHT ;
		local[ 0 ].vz = -radius ; local[ 0 ].vw = 1.0F ;
		local[ 1 ].vx = radius ; local[ 1 ].vy = MGS00_BLOOD_IMPACT_QUAD_HEIGHT ;
		local[ 1 ].vz = -radius ; local[ 1 ].vw = 1.0F ;
		local[ 2 ].vx = -radius ; local[ 2 ].vy = MGS00_BLOOD_IMPACT_QUAD_HEIGHT ;
		local[ 2 ].vz = radius ; local[ 2 ].vw = 1.0F ;
		local[ 3 ].vx = radius ; local[ 3 ].vy = MGS00_BLOOD_IMPACT_QUAD_HEIGHT ;
		local[ 3 ].vz = radius ; local[ 3 ].vw = 1.0F ;
		for( i = 0 ; i < 4 ; i++ ){
			blood_impact_transform( &footstamp[ i ], &basis, &local[ i ] ) ;
		}
		MGS00_QueueFootstampQuad( footstamp, polygon ) ;
	}
	return 0 ;
}

u_int MGS00_GetEffectColor( void )
{
	return EffectColor ;
}

u_int MGS00_GetImpactColor( void )
{
	return ImpactColor ;
}

int MGS00_ReadEffectColorOption( void )
{
	u_short red, green, blue, alpha ;

	red = 32 ;
	green = 100 ;
	blue = 100 ;
	alpha = 128 ;
	if( GCL_GetOption( 'c' ) != NULL ){
		red = ( u_short )GCL_GetNextInt() ;
		green = ( u_short )GCL_GetNextInt() ;
		blue = ( u_short )GCL_GetNextInt() ;
		alpha = ( u_short )GCL_GetNextInt() ;
	}
	EffectColor = ( ( u_int )alpha << 24 ) |
		( ( u_int )blue & 0xffU ) << 16 |
		( ( u_int )green & 0xffU ) << 8 |
		( ( u_int )red & 0xffU ) ;
	ImpactColor = ( ( u_int )alpha << 24 ) |
		( ( u_int )( 255 - blue ) & 0xffU ) << 16 |
		( ( u_int )( 255 - green ) & 0xffU ) << 8 |
		( ( u_int )( 255 - red ) & 0xffU ) ;
	return 0 ;
}

static void BloodDecalRotate( FVECTOR *output, FVECTOR const *axis,
	FVECTOR *input )
{
	FVECTOR axisAngle, quaternion ;
	FMATRIX matrix ;
	float lengthSquared, scale ;

	axisAngle.vx = axis->vx ;
	axisAngle.vy = axis->vy ;
	axisAngle.vz = axis->vz ;
	lengthSquared = axisAngle.vx * axisAngle.vx +
		axisAngle.vy * axisAngle.vy + axisAngle.vz * axisAngle.vz ;
	if( lengthSquared > MGS00_EFFECT_VECTOR_EPSILON ){
		scale = effect_rsqrt( lengthSquared ) ;
		axisAngle.vx *= scale ;
		axisAngle.vy *= scale ;
		axisAngle.vz *= scale ;
	}
	axisAngle.vw = MGS00_IMPACT_MIST_PI ;
	MGS00_QuatSetValue( &quaternion, &axisAngle ) ;
	MT_QuatNormalize( &quaternion, &quaternion ) ;
	MT_QuatToMatrix( &matrix, &quaternion ) ;
	output->vx = -( matrix.m[ 0 ][ 0 ] * input->vx +
		matrix.m[ 1 ][ 0 ] * input->vy +
		matrix.m[ 2 ][ 0 ] * input->vz ) ;
	output->vy = -( matrix.m[ 0 ][ 1 ] * input->vx +
		matrix.m[ 1 ][ 1 ] * input->vy +
		matrix.m[ 2 ][ 1 ] * input->vz ) ;
	output->vz = -( matrix.m[ 0 ][ 2 ] * input->vx +
		matrix.m[ 1 ][ 2 ] * input->vy +
		matrix.m[ 2 ][ 2 ] * input->vz ) ;
	output->vw = 0.0F ;
	input->vw = 1.0F ;
}

static void SurfaceDecalBuild( float radius, GS_MESH_PART *part,
	DG_TEX *texture, FVECTOR const *position,
	COL_POLY const *polygon )
{
	FVECTOR *vertices ;
	MGS00_BLOOD_IMPACT_ATTRIBUTE *attribute ;
	FMATRIX basis ;
	FVECTOR side, up, normal, local ;
	float lengthSquared, scale ;
	short uLeft, uRight, vTop, vBottom, swap ;
	u_int color, mode ;
	short red, green, blue ;
	int i ;

	TEX_BindMeshTexture( part, texture ) ;
	part->texture.alpha.data = MGS00_SURFACE_DECAL_MESH_STATE ;
	memset( &basis, 0, sizeof( basis ) ) ;
	basis.m[ 0 ][ 0 ] = 1.0F ;
	basis.m[ 1 ][ 1 ] = 1.0F ;
	basis.m[ 2 ][ 2 ] = 1.0F ;
	basis.m[ 3 ][ 3 ] = 1.0F ;
	normal = polygon->normal ;
	side.vx = normal.vz ;
	side.vy = 0.0F ;
	side.vz = -normal.vx ;
	side.vw = 0.0F ;
	lengthSquared = side.vx * side.vx + side.vy * side.vy +
		side.vz * side.vz ;
	if( side.vx != 0.0F || side.vy != 0.0F || side.vz != 0.0F ){
		scale = effect_rsqrt( lengthSquared ) ;
		side.vx *= scale ;
		side.vy *= scale ;
		side.vz *= scale ;
		up.vx = normal.vy * side.vz - normal.vz * side.vy ;
		up.vy = normal.vz * side.vx - normal.vx * side.vz ;
		up.vz = normal.vx * side.vy - normal.vy * side.vx ;
		up.vw = 0.0F ;
		lengthSquared = up.vx * up.vx + up.vy * up.vy +
			up.vz * up.vz ;
		scale = effect_rsqrt( lengthSquared ) ;
		up.vx *= scale ;
		up.vy *= scale ;
		up.vz *= scale ;
		basis.row[ 0 ] = side ;
		basis.row[ 1 ] = up ;
		basis.row[ 2 ] = normal ;
	}
	basis.row[ 3 ] = *position ;

	vertices = ( FVECTOR * )effect_scratch( 0 ) ;
	attribute = ( MGS00_BLOOD_IMPACT_ATTRIBUTE * )effect_scratch( 0x40 ) ;
	uLeft = ( short )( int )( texture->u_offset * 4096.0F ) ;
	uRight = ( short )( int )( ( texture->u_offset + texture->u_scale ) *
		4096.0F ) ;
	vTop = ( short )( int )( texture->v_offset * 4096.0F ) ;
	vBottom = ( short )( int )( ( texture->v_offset + texture->v_scale ) *
		4096.0F ) ;
	mode = effect_random() >> 16 & 3U ;
	if( mode == 1 || mode == 3 ){
		swap = vTop ; vTop = vBottom ; vBottom = swap ;
	}
	if( mode == 2 || mode == 3 ){
		swap = uLeft ; uLeft = uRight ; uRight = swap ;
	}

	local.vx = 0.0F ; local.vy = radius ;
	local.vz = MGS00_SURFACE_DECAL_WALL_OFFSET ; local.vw = 1.0F ;
	blood_impact_transform( &vertices[ 0 ], &basis, &local ) ;
	local.vx = -radius ; local.vy = 0.0F ;
	blood_impact_transform( &vertices[ 1 ], &basis, &local ) ;
	local.vx = radius ;
	blood_impact_transform( &vertices[ 2 ], &basis, &local ) ;
	local.vx = 0.0F ; local.vy = -radius ;
	blood_impact_transform( &vertices[ 3 ], &basis, &local ) ;
	color = MGS00_GetEffectColor() ;
	red = ( short )( color & 0xffU ) ;
	color = MGS00_GetEffectColor() ;
	green = ( short )( color >> 8 & 0xffU ) ;
	color = MGS00_GetEffectColor() ;
	blue = ( short )( color >> 16 & 0xffU ) ;
	for( i = 0 ; i < MGS00_SURFACE_DECAL_VERTEX_COUNT ; i++ ){
		attribute[ i ].r = red ;
		attribute[ i ].g = green ;
		attribute[ i ].b = blue ;
		attribute[ i ].a = 0 ;
		attribute[ i ].q = 0x1000 ;
		attribute[ i ].adc = i < 2 ?
			( short )( u_short )0x8fff : 0x0fff ;
	}
	attribute[ 0 ].u = uLeft ; attribute[ 0 ].v = vTop ;
	attribute[ 1 ].u = uRight ; attribute[ 1 ].v = vTop ;
	attribute[ 2 ].u = uLeft ; attribute[ 2 ].v = vBottom ;
	attribute[ 3 ].u = uRight ; attribute[ 3 ].v = vBottom ;
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertices, 0x10,
		MGS00_SURFACE_DECAL_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertices, 0x10,
		MGS00_SURFACE_DECAL_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attribute, 0x10,
		MGS00_SURFACE_DECAL_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 0x10,
		MGS00_SURFACE_DECAL_VERTEX_COUNT ) ;
}

static int SurfaceDecalTrackSurface( COL_POLY const *polygon )
{
	HZD_PLANE const *plane ;

	if( polygon->mask & MGS00_BLOOD_IMPACT_SURFACE_KEEP ) return 1 ;
	if( ( polygon->mask & MGS00_BLOOD_IMPACT_SURFACE_DYNAMIC ) == 0 ){
		return 0 ;
	}
	plane = polygon->treeNode ;
	return plane != NULL && ( plane->flags2 & 1U ) != 0 ;
}

static int SurfaceDecalInit( MGS00_SURFACE_DECAL_WORK *work,
	float radius, FVECTOR const *position, COL_POLY *polygon )

{
	DG_TEX *texture ;

	work->part = NULL ;
	if( polygon->normal.vy != 0.0F ) return -1 ;
	work->part = GS_CreateMeshPartSimple( MGS00_SURFACE_DECAL_MESH_FLAGS,
		MGS00_SURFACE_DECAL_VERTEX_COUNT ) ;
	if( work->part != NULL ) TEX_AcquireTexturePage( work->part, 0 ) ;
	if( work->part == NULL ){
		DBG_Printf( "prim null.\n" ) ;
		return -1 ;
	}
	texture = DG_GetTexture(
		STR_Strcode( ( u_char const * )"blood_03_alp" ) ) ;
	work->alpha = MGS00_SURFACE_DECAL_ALPHA ;
	SurfaceDecalBuild( radius, work->part, texture, position, polygon ) ;
	work->frame = 0 ;
	work->flags = 0 ;
	work->polygon = polygon ;
	if( SurfaceDecalTrackSurface( polygon ) ) work->flags |= 1U ;
	return 0 ;
}

static void SurfaceDecalAct( void *actorContext )

{
	MGS00_SURFACE_DECAL_WORK *work = actorContext ;

	FVECTOR *current, *previous ;
	MGS00_BLOOD_IMPACT_ATTRIBUTE *attribute ;
	int buffer, i ;

	if( ( work->flags & 1U ) != 0 &&
		!BloodImpactSurfaceLives( work->polygon ) ){
		work->flags |= 0x1000U ;
	}
	buffer = 1 - effect_mesh_buffer( work->part ) ;
	effect_set_mesh_buffer( work->part, buffer ) ;
	current = work->part->vertexBuf[ buffer ] ;
	previous = work->part->vertexBuf[ 1 - buffer ] ;
	attribute = ( MGS00_BLOOD_IMPACT_ATTRIBUTE * )
		work->part->attributeBuf[ buffer ] ;
	if( work->frame > MGS00_SURFACE_DECAL_FADE_FRAME ){
		work->alpha -= effect_random_signed() * 2.0F + 2.0F ;
		if( work->alpha < 0.0F ) work->alpha = 0.0F ;
	}
	current[ 1 ].vy = previous[ 1 ].vy - effect_random_unit() * 4.5F ;
	current[ 2 ].vy = previous[ 2 ].vy - effect_random_unit() * 4.5F ;
	current[ 3 ].vy = previous[ 3 ].vy - effect_random_unit() * 15.0F ;
	for( i = 0 ; i < MGS00_SURFACE_DECAL_VERTEX_COUNT ; i++ ){
		attribute[ i ].a = ( short )( int )work->alpha ;
	}
	if( work->frame > MGS00_SURFACE_DECAL_END_FRAME ||
		( work->flags & 0x1000U ) != 0 ){
		work->part->flags |= DG_PRIM2_INVISIBLE ;
		ACT_DestroyNode( &work->actor ) ;
	}
	work->frame++ ;
}

static void SurfaceDecalRelease( MGS00_SURFACE_DECAL_WORK *work )

{
	if( work->part != NULL ){
		TEX_ReleaseTexturePage( work->part ) ;
		GS_FreeMeshPart( work->part ) ;
	}
}

static void SurfaceDecalDie( void *actorContext,
	u_long flags )
{
	MGS00_SURFACE_DECAL_WORK *work = actorContext ;

	work->actor.vtable = &SurfaceDecalVtable ;
	SurfaceDecalRelease( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

static u_long NewSurfaceDecal( float radius, FVECTOR *position,
	COL_POLY *polygon )
{
	MGS00_SURFACE_DECAL_WORK *work ;
	MGS00_PLAYER_FRAME_LINK *frameLink ;
	u_long handle ;
	int frame ;

	frameLink = ( MGS00_PLAYER_FRAME_LINK * )linkvarbuf ;
	frame = frameLink->frame ;
	if( SurfaceDecalFrame != frame ){
		SurfaceDecalCount = 0 ;
		SurfaceDecalFrame = frame ;
	}
	SurfaceDecalCount++ ;
	if( SurfaceDecalCount > MGS00_SURFACE_DECAL_PER_FRAME_LIMIT ) return 0 ;
	work = ( MGS00_SURFACE_DECAL_WORK * )MEM_Alloc(
		sizeof( MGS00_SURFACE_DECAL_WORK ), 2, 0x10 ) ;
	if( work != NULL ){
		SurfaceDecalConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( SurfaceDecalInit( work, radius, position, polygon ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static int BloodDecalInit( MGS00_BLOOD_DECAL_WORK *work,
	float radius, FVECTOR *position, FVECTOR *velocity,
	COL_POLY *polygon, int life, int mode, int subId,
	u_int flags, u_int textureId )
{
	float lengthSquared, scale ;

	work->mode = mode ;
	work->spawnCount = subId ;
	work->remaining = mode ;
	work->period = life ;
	work->timer = life ;
	work->radius = radius ;
	work->flags = flags ;
	work->textureId = textureId ;
	work->position = *position ;
	lengthSquared = velocity->vx * velocity->vx +
		velocity->vy * velocity->vy + velocity->vz * velocity->vz ;
	if( lengthSquared > MGS00_EFFECT_VECTOR_EPSILON ){
		scale = effect_rsqrt( lengthSquared ) ;
		work->velocity.vx = velocity->vx * scale ;
		work->velocity.vy = velocity->vy * scale ;
		work->velocity.vz = velocity->vz * scale ;
		work->velocity.vw = velocity->vw * scale ;
	}
	work->velocity.vx *= MGS00_BLOOD_DECAL_SPEED ;
	work->velocity.vy *= MGS00_BLOOD_DECAL_SPEED ;
	work->velocity.vz *= MGS00_BLOOD_DECAL_SPEED ;
	work->velocity.vw *= MGS00_BLOOD_DECAL_SPEED ;
	BloodDecalRotate( &work->step, &polygon->normal, velocity ) ;
	work->step.vx = work->step.vx * MGS00_BLOOD_DECAL_BLEND +
		velocity->vx * ( 1.0F - MGS00_BLOOD_DECAL_BLEND ) ;
	work->step.vy = work->step.vy * MGS00_BLOOD_DECAL_BLEND +
		velocity->vy * ( 1.0F - MGS00_BLOOD_DECAL_BLEND ) ;
	work->step.vz = work->step.vz * MGS00_BLOOD_DECAL_BLEND +
		velocity->vz * ( 1.0F - MGS00_BLOOD_DECAL_BLEND ) ;
	work->step.vw = work->step.vw * MGS00_BLOOD_DECAL_BLEND +
		velocity->vw * ( 1.0F - MGS00_BLOOD_DECAL_BLEND ) ;
	if( life == 0 ) return -1 ;
	MGS00_NewBloodImpact( radius, position, polygon, 300,
		( int )flags, textureId ) ;
	NewSurfaceDecal( effect_random_unit() * 100.0F + 250.0F,
		position, polygon ) ;
	return 0 ;
}

static void BloodDecalAct( void *actorContext )

{
	MGS00_BLOOD_DECAL_WORK *work = actorContext ;

	FVECTOR line[ 3 ], hit, endpoint ;
	COL_POLY *polygon ;
	float radius ;
	int i ;

	if( work->timer < work->period ){
		work->timer++ ;
	}else{
		work->timer = 1 ;
		for( i = 0 ; i < work->spawnCount ; i++ ){
			line[ 0 ] = work->position ;
			work->position.vx += work->step.vx ;
			work->position.vy += work->step.vy ;
			work->position.vz += work->step.vz ;
			work->position.vw += work->step.vw ;
			work->position.vy -= MGS00_BLOOD_DECAL_DROP ;
			line[ 1 ] = work->position ;
			line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
			line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
			line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
			line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
			polygon = COL_LineCheck( line, &hit, MGS00_BLOOD_DECAL_TRACE_MASK ) ;
			if( polygon != NULL ){
				work->position = hit ;
				work->position.vy += MGS00_BLOOD_DECAL_HIT_LIFT ;
			}

			endpoint.vx = line[ 0 ].vx + work->velocity.vx +
				effect_random_signed() * MGS00_BLOOD_DECAL_SCATTER ;
			endpoint.vy = line[ 0 ].vy + work->velocity.vy +
				effect_random_signed() * MGS00_BLOOD_DECAL_SCATTER ;
			endpoint.vz = line[ 0 ].vz + work->velocity.vz +
				effect_random_signed() * MGS00_BLOOD_DECAL_SCATTER ;
			endpoint.vw = line[ 0 ].vw + work->velocity.vw ;
			line[ 1 ] = endpoint ;
			line[ 2 ].vx = endpoint.vx - line[ 0 ].vx ;
			line[ 2 ].vy = endpoint.vy - line[ 0 ].vy ;
			line[ 2 ].vz = endpoint.vz - line[ 0 ].vz ;
			line[ 2 ].vw = endpoint.vw - line[ 0 ].vw ;
			polygon = COL_LineCheck( line, &hit, MGS00_BLOOD_DECAL_TRACE_MASK ) ;
			if( polygon != NULL ){
				if( ( polygon->flags & COL_POLY_TRIANGLE ) == 0 ){
					work->radius *= 0.95F ;
					MGS00_NewBloodImpact( work->radius, &hit, polygon,
						300, ( int )work->flags, work->textureId ) ;
				}
				if( ( effect_random() >> 16 ) % 3U == 0 ){
					if( ( effect_random() & 0x10000U ) != 0 ){
						NewSurfaceDecal( work->radius, &hit, polygon ) ;
					}else if( work->radius >= MGS00_BLOOD_DECAL_MIN_RADIUS ){
						radius = effect_random_unit() * 20.0F + 30.0F ;
						NewSurfaceDecal( radius, &hit, polygon ) ;
					}
				}
			}
			work->remaining-- ;
		}
	}
	if( work->remaining < 1 ) ACT_DestroyNode( &work->actor ) ;
}

static void BloodDecalRelease( MGS00_BLOOD_DECAL_WORK *work )

{
	( void )work ;
}

static void BloodDecalDie( void *actorContext,
	u_long flags )
{
	MGS00_BLOOD_DECAL_WORK *work = actorContext ;

	work->actor.vtable = &BloodDecalVtable ;
	BloodDecalRelease( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

u_long MGS00_NewBloodDecal( float radius, FVECTOR *position,
	FVECTOR *velocity, COL_POLY *polygon, int life, int mode,
	int subId, int flags, u_int textureId )
{
	MGS00_BLOOD_DECAL_WORK *work ;
	u_long handle ;
	float available, total ;

	if( GS_Environment( "GS_TRACE_REACTION_CONSTRUCTORS" ) != NULL ){
		fprintf( stderr, "[reaction-ctor] frame=%u type=blood-decal "
			"position=(%g,%g,%g) radius=%g life=%d mode=%d texture=%08x\n",
			ACT_FrameCount, position->vx, position->vy, position->vz,
			radius, life, mode, textureId ) ;
	}

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;
	work = ( MGS00_BLOOD_DECAL_WORK * )MEM_Alloc(
		sizeof( MGS00_BLOOD_DECAL_WORK ), 2, 0x10 ) ;
	if( work != NULL ){
		BloodDecalConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( BloodDecalInit( work, radius, position, velocity, polygon,
		life, mode, subId, ( u_int )flags, textureId ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static float impact_mist_sine_polynomial( float value )
{
	float square, fifth, seventh ;

	square = value * value ;
	fifth = value * square * square ;
	seventh = fifth * square ;
	return value + value * square * -0.166666567F +
		fifth * 0.0083330255F + seventh * -0.000198074136F +
		seventh * square * 2.60188699e-6F ;
}

static float impact_mist_sine( float angle )
{
	float magnitude, reduced ;

	magnitude = fabsf( angle ) ;
	reduced = angle ;
	if( magnitude > MGS00_IMPACT_MIST_HALF_PI ){
		if( angle < 0.0F ){
			reduced = magnitude - MGS00_IMPACT_MIST_PI ;
		}else{
			reduced = MGS00_IMPACT_MIST_PI - angle ;
		}
	}
	return impact_mist_sine_polynomial( reduced ) ;
}

static float impact_mist_cosine( float angle )
{
	float reduced ;

	if( angle < 0.0F ){
		reduced = MGS00_IMPACT_MIST_HALF_PI + angle ;
	}else{
		reduced = MGS00_IMPACT_MIST_HALF_PI - angle ;
	}
	return impact_mist_sine_polynomial( reduced ) ;
}

static void impact_mist_transform_vector( FVECTOR *destination,
	FMATRIX const *matrix, FVECTOR const *source )
{
	destination->vx = matrix->m[ 0 ][ 0 ] * source->vx +
		matrix->m[ 1 ][ 0 ] * source->vy +
		matrix->m[ 2 ][ 0 ] * source->vz ;
	destination->vy = matrix->m[ 0 ][ 1 ] * source->vx +
		matrix->m[ 1 ][ 1 ] * source->vy +
		matrix->m[ 2 ][ 1 ] * source->vz ;
	destination->vz = matrix->m[ 0 ][ 2 ] * source->vx +
		matrix->m[ 1 ][ 2 ] * source->vy +
		matrix->m[ 2 ][ 2 ] * source->vz ;
	destination->vw = matrix->m[ 0 ][ 3 ] * source->vx +
		matrix->m[ 1 ][ 3 ] * source->vy +
		matrix->m[ 2 ][ 3 ] * source->vz ;
}

static void ImpactMistBuild( GS_MESH_PART *part, DG_TEX *texture,
	MGS00_IMPACT_MIST_GROUP *group, FVECTOR const *position,
	FVECTOR const *baseVelocity )
{
	FVECTOR *vertices ;
	MGS00_IMPACT_MIST_ATTRIBUTE *attributes ;
	FVECTOR direction, local, rotated ;
	FMATRIX rotation ;
	float lengthSquared, scale, size, angle ;
	short u0, u1, v0, v1, swap ;
	u_int color, mode ;
	int i ;

	TEX_BindMeshTexture( part, texture ) ;
	part->texture.alpha.data = MGS00_IMPACT_MIST_MESH_STATE ;
	vertices = ( FVECTOR * )effect_scratch( 0 ) ;
	attributes = ( MGS00_IMPACT_MIST_ATTRIBUTE * )
		effect_scratch( 0x80 ) ;
	u0 = ( short )( int )( texture->u_offset * 4096.0F ) ;
	u1 = ( short )( int )( ( texture->u_offset + texture->u_scale ) *
		4096.0F ) ;
	v0 = ( short )( int )( texture->v_offset * 4096.0F ) ;
	v1 = ( short )( int )( ( texture->v_offset + texture->v_scale ) *
		4096.0F ) ;

	direction = *baseVelocity ;
	lengthSquared = direction.vx * direction.vx +
		direction.vy * direction.vy + direction.vz * direction.vz ;
	if( lengthSquared > MGS00_EFFECT_VECTOR_EPSILON ){
		scale = effect_rsqrt( lengthSquared ) ;
		direction.vx *= scale ;
		direction.vy *= scale ;
		direction.vz *= scale ;
		direction.vw *= scale ;
	}

	for( i = 0 ; i < MGS00_IMPACT_MIST_PARTICLE_COUNT ; i++ ){
		mode = effect_random() >> 8 & 3U ;
		vertices[ i ].vx = effect_random_signed() *
			MGS00_IMPACT_MIST_POSITION_RANGE + position->vx ;
		vertices[ i ].vy = effect_random_signed() *
			MGS00_IMPACT_MIST_POSITION_RANGE + position->vy ;
		vertices[ i ].vz = effect_random_signed() *
			MGS00_IMPACT_MIST_POSITION_RANGE + position->vz ;
		vertices[ i ].vw = 1.0F ;

		attributes[ i ].u0 = u0 ;
		attributes[ i ].u1 = u1 ;
		attributes[ i ].v0 = v0 ;
		attributes[ i ].v1 = v1 ;
		if( mode == 1 ){
			swap = attributes[ i ].u0 ;
			attributes[ i ].u0 = attributes[ i ].u1 ;
			attributes[ i ].u1 = swap ;
		}else if( mode == 2 ){
			swap = attributes[ i ].u0 ;
			attributes[ i ].u0 = attributes[ i ].u1 ;
			attributes[ i ].u1 = swap ;
			attributes[ i ].v0 = v1 ;
			attributes[ i ].v1 = v0 ;
		}else if( mode == 3 ){
			attributes[ i ].v0 = v1 ;
			attributes[ i ].v1 = v0 ;
		}
		attributes[ i ].q0 = 4096 ;
		attributes[ i ].adc0 = 4095 ;
		attributes[ i ].q1 = 4096 ;
		attributes[ i ].adc1 = 4095 ;

		size = effect_random_unit() * MGS00_IMPACT_MIST_RADIUS_RANGE +
			MGS00_IMPACT_MIST_RADIUS_MIN ;
		MT_UnitMatrix( &rotation ) ;
		MT_RotMatrixX( &rotation, &rotation,
			effect_random_signed() * MGS00_IMPACT_MIST_PI ) ;
		MT_RotMatrixY( &rotation, &rotation,
			effect_random_signed() * MGS00_IMPACT_MIST_PI ) ;
		local.vx = 0.0F ; local.vy = 0.0F ;
		local.vz = size ; local.vw = 1.0F ;
		impact_mist_transform_vector( &rotated, &rotation, &local ) ;
		group->velocity[ i ].vx =
			( rotated.vx + direction.vx ) *
			MGS00_IMPACT_MIST_VELOCITY_BLEND ;
		group->velocity[ i ].vy =
			( rotated.vy + direction.vy ) *
			MGS00_IMPACT_MIST_VELOCITY_BLEND ;
		group->velocity[ i ].vz =
			( rotated.vz + direction.vz ) *
			MGS00_IMPACT_MIST_VELOCITY_BLEND ;
		group->velocity[ i ].vw =
			( rotated.vw + direction.vw ) *
			MGS00_IMPACT_MIST_VELOCITY_BLEND ;

		group->radius[ i ] = effect_random_unit() *
			MGS00_IMPACT_MIST_SIZE_RANGE + MGS00_IMPACT_MIST_SIZE_MIN ;
		angle = effect_random_signed() * MGS00_IMPACT_MIST_PI ;
		group->angle[ i ] = angle ;
		attributes[ i ].tangentX = ( short )( int )
			( group->radius[ i ] * impact_mist_cosine( angle ) ) ;
		attributes[ i ].tangentY = ( short )( int )
			( group->radius[ i ] * impact_mist_sine( angle ) ) ;
		color = MGS00_GetEffectColor() ;
		attributes[ i ].r = ( short )( ( color & 0xffU ) >> 3 ) ;
		color = MGS00_GetEffectColor() ;
		attributes[ i ].g = ( short )( ( color >> 8 & 0xffU ) >> 3 ) ;
		color = MGS00_GetEffectColor() ;
		attributes[ i ].b = ( short )( ( color >> 16 & 0xffU ) >> 3 ) ;
		attributes[ i ].a = 0x80 ;
		group->alpha[ i ] = MGS00_IMPACT_MIST_ALPHA_START ;
	}

	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertices, 0x10,
		MGS00_IMPACT_MIST_PARTICLE_COUNT ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertices, 0x10,
		MGS00_IMPACT_MIST_PARTICLE_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attributes, 0x20,
		MGS00_IMPACT_MIST_PARTICLE_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attributes, 0x20,
		MGS00_IMPACT_MIST_PARTICLE_COUNT ) ;
}

static int ImpactMistInit( MGS00_IMPACT_MIST *work,
	FVECTOR const *position, FVECTOR const *velocity )
{
	DG_TEX *texture ;
	GS_MESH_PART *part ;
	int i ;

	work->frame = 0 ;
	work->position = *position ;
	texture = DG_GetTexture(
		STR_Strcode( ( u_char const * )"blood_03_alp" ) ) ;
	for( i = 0 ; i < MGS00_IMPACT_MIST_GROUP_COUNT ; i++ ){
		work->group[ i ].part = NULL ;
	}
	for( i = 0 ; i < MGS00_IMPACT_MIST_GROUP_COUNT ; i++ ){
		part = GS_CreateMeshPart( MGS00_IMPACT_MIST_MESH_FLAGS, 1,
			MGS00_IMPACT_MIST_PARTICLE_COUNT ) ;
		if( part != NULL ) TEX_AcquireTexturePage( part, 0 ) ;
		work->group[ i ].part = part ;
		if( part == NULL ){
			DBG_Printf( "null prim\n" ) ;
			return -1 ;
		}
		ImpactMistBuild( part, texture, &work->group[ i ], position,
			velocity ) ;
	}
	return 0 ;
}

static void ImpactMistAct( void *actorContext )
{
	MGS00_IMPACT_MIST *work = actorContext ;

	MGS00_IMPACT_MIST_GROUP *group ;
	MGS00_IMPACT_MIST_ATTRIBUTE *attribute ;
	FVECTOR *current, *previous, *velocity ;
	FVECTOR wind ;
	float expansion, angleStep, alphaStep ;
	int windIsZero, liveCount, buffer ;
	int groupIndex, particleIndex, sequence ;

	if( work->frame < 2 ){
		expansion = ( float )work->frame * 30.0F ;
	}else{
		expansion = 60.0F - ( float )( work->frame - 2 ) * 10.0F ;
		if( expansion < 0.0F ) expansion = 0.0F ;
	}
	MGS00_CopyWindVector( &wind ) ;
	windIsZero = fabsf( wind.vx ) < MGS00_IMPACT_MIST_WIND_EPSILON &&
		fabsf( wind.vy ) < MGS00_IMPACT_MIST_WIND_EPSILON &&
		fabsf( wind.vz ) < MGS00_IMPACT_MIST_WIND_EPSILON ;
	liveCount = MGS00_IMPACT_MIST_GROUP_COUNT *
		MGS00_IMPACT_MIST_PARTICLE_COUNT ;

	for( groupIndex = 0 ; groupIndex < MGS00_IMPACT_MIST_GROUP_COUNT ;
		groupIndex++ ){
		group = &work->group[ groupIndex ] ;
		buffer = 1 - effect_mesh_buffer( group->part ) ;
		effect_set_mesh_buffer( group->part, buffer ) ;
		current = group->part->vertexBuf[ buffer ] ;
		previous = group->part->vertexBuf[ 1 - buffer ] ;
		attribute = ( MGS00_IMPACT_MIST_ATTRIBUTE * )
			group->part->attributeBuf[ buffer ] ;
		effect_random() ;
		angleStep = effect_random_unit() * MGS00_IMPACT_MIST_ANGLE_STEP ;
		for( particleIndex = 0 ;
			particleIndex < MGS00_IMPACT_MIST_PARTICLE_COUNT ;
			particleIndex++ ){
			sequence = groupIndex * MGS00_IMPACT_MIST_PARTICLE_COUNT +
				particleIndex + 1 ;
			group->angle[ particleIndex ] -= angleStep ;
			group->radius[ particleIndex ] += expansion ;
			if( group->angle[ particleIndex ] <
				-MGS00_IMPACT_MIST_PI ){
				group->angle[ particleIndex ] +=
					MGS00_IMPACT_MIST_TWO_PI ;
			}
			attribute[ particleIndex ].tangentX = ( short )( int )
				( group->radius[ particleIndex ] *
				impact_mist_cosine( group->angle[ particleIndex ] ) ) ;
			attribute[ particleIndex ].tangentY = ( short )( int )
				( group->radius[ particleIndex ] *
				impact_mist_sine( group->angle[ particleIndex ] ) ) ;

			if( sequence < 33 ){
				alphaStep = ( ( float )sequence * 0.015625F + 0.5F ) *
					MGS00_IMPACT_MIST_ALPHA_STEP ;
			}else{
				alphaStep = MGS00_IMPACT_MIST_ALPHA_STEP ;
			}
			group->alpha[ particleIndex ] -= alphaStep ;
			if( group->alpha[ particleIndex ] <= 0.0F ){
				group->alpha[ particleIndex ] = 0.0F ;
				liveCount-- ;
			}
			attribute[ particleIndex ].a = ( short )( int )
				group->alpha[ particleIndex ] ;

			velocity = &group->velocity[ particleIndex ] ;
			if( !windIsZero ){
				wind.vx *= ( float )particleIndex *
					MGS00_IMPACT_MIST_WIND_RATE ;
				wind.vy *= ( float )particleIndex *
					MGS00_IMPACT_MIST_WIND_RATE ;
				wind.vz *= ( float )particleIndex *
					MGS00_IMPACT_MIST_WIND_RATE ;
				wind.vw *= ( float )particleIndex *
					MGS00_IMPACT_MIST_WIND_RATE ;
				velocity->vx += wind.vx ;
				velocity->vy += wind.vy ;
				velocity->vz += wind.vz ;
			}
			velocity->vx *= MGS00_IMPACT_MIST_VELOCITY_DAMPING ;
			velocity->vy *= MGS00_IMPACT_MIST_VELOCITY_DAMPING ;
			velocity->vz *= MGS00_IMPACT_MIST_VELOCITY_DAMPING ;
			velocity->vw *= MGS00_IMPACT_MIST_VELOCITY_DAMPING ;
			current[ particleIndex ] = previous[ particleIndex ] ;
			current[ particleIndex ].vx += velocity->vx ;
			current[ particleIndex ].vy += velocity->vy ;
			current[ particleIndex ].vz += velocity->vz ;
		}
	}

	if( liveCount < 1 ){
		for( groupIndex = 0 ; groupIndex < MGS00_IMPACT_MIST_GROUP_COUNT ;
			groupIndex++ ){
			work->group[ groupIndex ].part->flags |=
				MGS00_IMPACT_MIST_MESH_HIDE ;
		}
		ACT_DestroyNode( &work->actor ) ;
	}
	work->frame++ ;
}

static void ImpactMistRelease( MGS00_IMPACT_MIST *work )
{
	GS_MESH_PART *part ;
	int i ;

	for( i = 0 ; i < MGS00_IMPACT_MIST_GROUP_COUNT ; i++ ){
		part = work->group[ i ].part ;
		if( part != NULL ){
			TEX_ReleaseTexturePage( part ) ;
			GS_FreeMeshPart( part ) ;
		}
	}
}

u_long MGS00_NewImpactMist( FVECTOR *position,
	FVECTOR *velocity )
{
	MGS00_IMPACT_MIST *work ;
	u_long handle ;
	float available ;
	float total ;

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;
	work = ( MGS00_IMPACT_MIST * )MEM_Alloc(
		sizeof( MGS00_IMPACT_MIST ), 2, 0x10 ) ;
	if( work != NULL ){
		ImpactMistConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( ImpactMistInit( work, position, velocity ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void ImpactMistDie( void *actorContext,
	u_long flags )
{
	MGS00_IMPACT_MIST *work = actorContext ;

	work->actor.vtable = &ImpactMistVtable ;
	ImpactMistRelease( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

static void ActorSignalTimerHit( COL_OBJ *source,
	COL_OBJ *timerCollision )
{
	MGS00_ACTOR_SIGNAL_TIMER *timer ;
	FVECTOR delta ;
	float distanceSquared ;

	timer = ( MGS00_ACTOR_SIGNAL_TIMER * )
		ACT_ResolveHandle( timerCollision->self_handle ) ;
	if( timer == NULL || ( timer->state & 1 ) != 0 ) return ;
	if( source->kind != 0 && source->kind != 1 ) return ;
	if( ( source->flags & MGS00_SIGNAL_TIMER_SOURCE_ENABLED ) == 0 ){
		return ;
	}

	delta.vx = source->xform.m[ 3 ][ 0 ] - timer->position.vx ;
	delta.vy = source->xform.m[ 3 ][ 1 ] - timer->position.vy ;
	delta.vz = source->xform.m[ 3 ][ 2 ] - timer->position.vz ;
	delta.vw = 0.0F ;
	distanceSquared = delta.vx * delta.vx + delta.vy * delta.vy +
		delta.vz * delta.vz ;
	if( distanceSquared >= MGS00_SIGNAL_TIMER_RANGE_SQUARED ) return ;

	timerCollision->frame_flags |= COL_FRAME_DISABLED ;
	timer->state |= 1 ;
	timer->targetHandle = source->handle ;
	if( source->flags & MGS00_SIGNAL_TIMER_SOURCE_DIRECTION ){
		timer->direction = source->hitDirection ;
	}else{
		timer->direction.vx = source->xform.m[ 3 ][ 0 ] -
			source->world_pos.vx ;
		timer->direction.vy = source->xform.m[ 3 ][ 1 ] -
			source->world_pos.vy ;
		timer->direction.vz = source->xform.m[ 3 ][ 2 ] -
			source->world_pos.vz ;
		timer->direction.vw = source->xform.m[ 3 ][ 3 ] -
			source->world_pos.vw ;
	}
	timer->direction.vw = 1.0F ;
}

static int ActorSignalTimerInit( MGS00_ACTOR_SIGNAL_TIMER *work,
	FVECTOR const *position, u_long parentHandle, u_long64 targetHandle,
	int *request, MGS00_ACTOR_SIGNAL_CALLBACK callback )
{
	FMATRIX identity ;
	FVECTOR top ;

	work->request = request ;
	work->parentHandle = parentHandle ;
	work->callback = callback ;
	work->state = 0 ;
	work->targetHandle = 0 ;
	work->direction.vx = 0.0F ;
	work->direction.vy = 0.0F ;
	work->direction.vz = 0.0F ;
	work->direction.vw = 1.0F ;
	if( targetHandle == 0 ) targetHandle = COL_NextSerial() ;
	work->position = *position ;
	work->position.vw = 1.0F ;

	memset( &identity, 0, sizeof( identity ) ) ;
	identity.m[ 0 ][ 0 ] = 1.0F ;
	identity.m[ 1 ][ 1 ] = 1.0F ;
	identity.m[ 2 ][ 2 ] = 1.0F ;
	identity.m[ 3 ][ 3 ] = 1.0F ;
	memcpy( &identity.m[ 3 ][ 0 ], &work->position,
		3 * sizeof( float ) ) ;

	COL_CreateObjectB( 0.5F, &work->collision,
		&identity, targetHandle, work->actor.handle,
		4, 3, COL_SHAPE_SEGMENT, MGS00_SIGNAL_TIMER_COLLISION_GROUP,
		MGS00_SIGNAL_TIMER_COLLISION_FLAGS,
		MGS00_SIGNAL_TIMER_COLLISION_SUB_ID,
		MGS00_SIGNAL_TIMER_COLLISION_VARIANT, 1,
		ActorSignalTimerHit, MGS00_SIGNAL_TIMER_COLLISION_PRIORITY,
		0, ( u_int )-1, 0 ) ;
	work->collision.frame_flags |= COL_FRAME_DISABLED ;

	top = work->position ;
	top.vy += MGS00_SIGNAL_TIMER_COLLISION_HEIGHT ;
	COL_SetCapsuleShape( MGS00_SIGNAL_TIMER_COLLISION_RADIUS,
		&work->collision, &work->position, &top ) ;
	return 1 ;
}

static void ActorSignalTimerAct(
	void *actorContext )
{
	MGS00_ACTOR_SIGNAL_TIMER *work = actorContext ;

	void *target ;

	if( !ACT_IsHandleValid( work->parentHandle ) ){
		ACT_DestroyNode( &work->actor ) ;
		return ;
	}
	if( *work->request < 0 ){
		work->collision.frame_flags |= COL_FRAME_DISABLED ;
	}else if( ( work->state & 1 ) == 0 ){
		work->collision.frame_flags &= ~COL_FRAME_DISABLED ;
	}

	if( ( work->state & 1 ) == 0 ) return ;
	*work->request = 1 ;
	if( work->callback != NULL &&
		COL_IsHandleValid( work->targetHandle ) ){
		target = COL_ResolveHandle( work->targetHandle ) ;
		work->callback( work->parentHandle, target,
			&work->collision, &work->position, &work->direction ) ;
	}
	ACT_DestroyNode( &work->actor ) ;
}

u_long MGS00_NewActorSignalTimer( u_long parentHandle,
	FVECTOR const *position, int *request, u_long64 targetHandle,
	MGS00_ACTOR_SIGNAL_CALLBACK callback, int kind,
	int priority )
{
	MGS00_ACTOR_SIGNAL_TIMER *work ;
	u_long handle ;

	work = ( MGS00_ACTOR_SIGNAL_TIMER * )MEM_Alloc(
		sizeof( MGS00_ACTOR_SIGNAL_TIMER ), 2, 0x10 ) ;
	if( work != NULL ) ActorSignalTimerConstruct( work ) ;
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, ( u_char )kind,
		( u_char )priority, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( ActorSignalTimerInit( work, position, parentHandle, targetHandle,
		request, callback ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( parentHandle != 0 ){
		ACT_AddChildActor( parentHandle, handle ) ;
	}
	return handle ;
}

static void ActorSignalTimerDie( void *actorContext,
	u_long flags )
{
	MGS00_ACTOR_SIGNAL_TIMER *work = actorContext ;

	work->actor.vtable = &ActorSignalTimerVtable ;
	COL_DestroyObject( &work->collision, 2 ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}
