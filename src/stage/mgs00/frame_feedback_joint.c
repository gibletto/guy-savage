#include "frame_feedback_joint.h"
#include "frame_feedback_effects.h"
#include "overlay_helpers.h"
#include "player.h"
#include "stage_math.h"
#include "wind_manager.h"
#include "../../game/camera.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libmt/libmt.h"

#include <math.h>

#include "mgs_mathf.h"
#include <stddef.h>
#include <string.h>
#include "libsnd.h"

#define MGS00_JOINT_BURST_WORK_SIZE	( 0x1530 + 24 * sizeof( void * ) )
#define MGS00_JOINT_BURST_GROUP_COUNT	8
#define MGS00_JOINT_BURST_CONTROL_COUNT	7
#define MGS00_JOINT_BURST_NOISE_COUNT	9
#define MGS00_JOINT_BURST_GROUP_SIZE	0x180
#define MGS00_JOINT_BURST_TRAIL_COUNT	16
#define MGS00_JOINT_BURST_DROP_COUNT	32

#define MGS00_SECONDARY_BURST_WORK_SIZE	( 0x11c0 + 16 * sizeof( void * ) )
#define MGS00_SECONDARY_BURST_GROUP_COUNT 2
#define MGS00_SECONDARY_BURST_PARTICLE_COUNT 80
#define MGS00_SECONDARY_BURST_GROUP_SIZE 0x8d0

#define MGS00_BURST_WAVE_WORK_SIZE	( 0x40 + 16 * sizeof( void * ) )

#define MGS00_VECTOR_EPSILON		1.0e-12F
#define MGS00_PI			3.1415927F
#define MGS00_HALF_PI			1.57079637F

typedef struct _MGS00_BURST_ATTRIBUTE {
	short r, g, b, a ;
	short u, v, q, adc ;
} MGS00_BURST_ATTRIBUTE ;

typedef struct _MGS00_BURST_STRIP_ATTRIBUTE {
	short r, g, b, a ;
	short u0, v0, q0, adc0 ;
	short reserved10[ 4 ] ;
	short u1, v1, q1, adc1 ;
} MGS00_BURST_STRIP_ATTRIBUTE ;

typedef struct _MGS00_JOINT_BURST_GROUP {
	FVECTOR control[ MGS00_JOINT_BURST_CONTROL_COUNT ] ;
	FVECTOR velocity[ MGS00_JOINT_BURST_CONTROL_COUNT ] ;
	FVECTOR noise[ MGS00_JOINT_BURST_NOISE_COUNT ] ;
	float alpha ;
	u_char reserved174[ 0x0c ] ;
} MGS00_JOINT_BURST_GROUP ;

typedef struct _MGS00_JOINT_BURST_PARTICLE {
	FVECTOR velocity ;
	float radius ;
	float alpha ;
	u_int reserved18 ;
	float sine ;
	float cosine ;
	u_int reserved24[ 3 ] ;
} MGS00_JOINT_BURST_PARTICLE ;

typedef struct _MGS00_JOINT_BURST {
	ACT_NODE actor ;
	FVECTOR direction ;
	MGS00_JOINT_BURST_GROUP group[ MGS00_JOINT_BURST_GROUP_COUNT ] ;
	GS_MESH_PART *groupPart[ MGS00_JOINT_BURST_GROUP_COUNT ] ;
	MGS00_JOINT_BURST_PARTICLE trail[ MGS00_JOINT_BURST_TRAIL_COUNT ] ;
	GS_MESH_PART *trailPart ;
	MGS00_JOINT_BURST_PARTICLE drop[ MGS00_JOINT_BURST_DROP_COUNT ] ;
	GS_MESH_PART *dropPart ;
	int frame ;
	u_int reserved1588[ 2 ] ;
} MGS00_JOINT_BURST ;

typedef struct _MGS00_SECONDARY_BURST_GROUP {
	FVECTOR velocity[ MGS00_SECONDARY_BURST_PARTICLE_COUNT ] ;
	float radius[ MGS00_SECONDARY_BURST_PARTICLE_COUNT ] ;
	float angle[ MGS00_SECONDARY_BURST_PARTICLE_COUNT ] ;
	float alpha[ MGS00_SECONDARY_BURST_PARTICLE_COUNT ] ;
	int mode ;
	u_int reserved8c4[ 3 ] ;
} MGS00_SECONDARY_BURST_GROUP ;

typedef struct _MGS00_SECONDARY_BURST {
	ACT_NODE actor ;
	MGS00_SECONDARY_BURST_GROUP group[ MGS00_SECONDARY_BURST_GROUP_COUNT ] ;
	FVECTOR position ;
	int frame ;
	GS_MESH_PART *part[ MGS00_SECONDARY_BURST_GROUP_COUNT ] ;
	u_int reserved11fc ;
} MGS00_SECONDARY_BURST ;

typedef struct _MGS00_BURST_WAVE_PARTICLE {
	FVECTOR velocity[ 2 ] ;
	float alpha ;
	int frame ;
	u_int reserved28[ 2 ] ;
} MGS00_BURST_WAVE_PARTICLE ;

typedef struct _MGS00_BURST_WAVE {
	ACT_NODE actor ;
	FVECTOR position ;
	GS_MESH_PART *part[ 2 ] ;
	MGS00_BURST_WAVE_PARTICLE *particle ;
	int age ;
	int count ;
	float radiusMin ;
	float radiusRange ;
	float tangentRange ;
	float damping ;
	int life ;
	int delay ;
	u_int reserved7c ;
} MGS00_BURST_WAVE ;

typedef char mgs00_joint_burst_layout_check[
	sizeof( MGS00_JOINT_BURST_GROUP ) == MGS00_JOINT_BURST_GROUP_SIZE &&
	sizeof( MGS00_JOINT_BURST_PARTICLE ) == 0x30 &&
	sizeof( MGS00_JOINT_BURST ) == MGS00_JOINT_BURST_WORK_SIZE &&
	offsetof( MGS00_JOINT_BURST, groupPart ) == 0xc20 + 12 * sizeof( void * ) &&
	offsetof( MGS00_JOINT_BURST, trail ) == 0xc20 + 20 * sizeof( void * ) &&
	offsetof( MGS00_JOINT_BURST, trailPart ) == 0xf20 + 20 * sizeof( void * ) &&
	offsetof( MGS00_JOINT_BURST, drop ) == 0xf30 + 20 * sizeof( void * ) &&
	offsetof( MGS00_JOINT_BURST, dropPart ) == 0x1530 + 20 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_secondary_burst_layout_check[
	sizeof( MGS00_SECONDARY_BURST_GROUP ) ==
		MGS00_SECONDARY_BURST_GROUP_SIZE &&
	sizeof( MGS00_SECONDARY_BURST ) == MGS00_SECONDARY_BURST_WORK_SIZE &&
	offsetof( MGS00_SECONDARY_BURST, position ) == 0x11b0 + 12 * sizeof( void * ) &&
	offsetof( MGS00_SECONDARY_BURST, part ) == 0x11c0 + 13 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_burst_wave_layout_check[
	sizeof( MGS00_BURST_WAVE_PARTICLE ) == 0x30 &&
	sizeof( MGS00_BURST_WAVE ) == MGS00_BURST_WAVE_WORK_SIZE &&
	offsetof( MGS00_BURST_WAVE, particle ) == 0x20 + 14 * sizeof( void * ) &&
	offsetof( MGS00_BURST_WAVE, delay ) == 0x3c + 15 * sizeof( void * ) ? 1 : -1 ] ;

static void JointBurstAct( void *actorContext ) ;
static void JointBurstDie( void *actorContext, u_long flags ) ;
static void SecondaryBurstAct( void *actorContext ) ;
static void SecondaryBurstDie( void *actorContext,
	u_long flags ) ;
static void BurstWaveAct( void *actorContext ) ;
static void BurstWaveDie( void *actorContext, u_long flags ) ;

static ACT_VTABLE const JointBurstVtable = {
	.destroy = JointBurstDie,
	.update = JointBurstAct
} ;
static ACT_VTABLE const SecondaryBurstVtable = {
	.destroy = SecondaryBurstDie,
	.update = SecondaryBurstAct
} ;
static ACT_VTABLE const BurstWaveVtable = {
	.destroy = BurstWaveDie,
	.update = BurstWaveAct
} ;

static void JointBurstConstruct( MGS00_JOINT_BURST *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &JointBurstVtable ;
}

static void SecondaryBurstConstruct( MGS00_SECONDARY_BURST *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &SecondaryBurstVtable ;
}

static void BurstWaveConstruct( MGS00_BURST_WAVE *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &BurstWaveVtable ;
}

static int SecondaryBurstFrame ;
static int SecondaryBurstCount ;

static u_int burst_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float burst_random_unit( void ) ;
static float burst_random_signed( void ) ;
static void burst_add( FVECTOR *output, FVECTOR const *left,
	FVECTOR const *right ) ;
static void burst_scale( FVECTOR *vector, float scale ) ;
static int burst_mesh_buffer( GS_MESH_PART *part ) ;
static void burst_set_mesh_buffer( GS_MESH_PART *part, int buffer ) ;
static short burst_short( float value ) ;
static void burst_free_part( GS_MESH_PART *part, int releaseTexture ) ;
static void BurstBuildStrip( GS_MESH_PART *part, DG_TEX *texture,
	u_int color, u_long64 state, FVECTOR const *position ) ;
static void BurstBuildParticles( GS_MESH_PART *part, DG_TEX *texture,
	FVECTOR const *position, u_int color, u_long64 state, int count ) ;
static void BurstRotateByAxis( FVECTOR *output, FVECTOR const *input,
	FVECTOR *axisAngle ) ;
u_long MGS00_NewBurstWave( float radiusMin, float radiusRange,
	float tangentRange, float damping, FVECTOR const *position,
	FVECTOR const *direction, int count, int life, int delay ) ;
static u_long NewSecondaryBurst( FVECTOR const *position,
	FVECTOR const *direction ) ;

static int JointBurstInit( MGS00_JOINT_BURST *work,
	FVECTOR const *position, FVECTOR const *direction,
	int withWave )
{
	MGS00_JOINT_BURST_GROUP *group ;
	MGS00_JOINT_BURST_PARTICLE *particle ;
	FVECTOR velocity, axis, waveDirection ;
	GS_MESH_PART *part ;
	DG_TEX *texture ;
	float angle, scale ;
	int i, j, groupIndex ;

	work->direction = *direction ;
	memset( work->groupPart, 0, sizeof( work->groupPart ) ) ;
	texture = DG_GetTexture( STR_Strcode( ( u_char const * )"blood_27_alp" ) ) ;
	for( i = 0 ; i < MGS00_JOINT_BURST_GROUP_COUNT ; i++ ){
		part = GS_CreateMeshPart( 0x000b0002U, 1, 18 ) ;
		work->groupPart[ i ] = part ;
		if( part == NULL ){
			DBG_Printf( "prim null.\n" ) ; return -1 ;
		}
		if( ( i & 3 ) == 0 ) TEX_AcquireTexturePage( part, 0 ) ;
		else GS_AttachMeshPart( work->groupPart[ i - 1 ], part ) ;
		BurstBuildStrip( part, texture,
			( i & 3 ) != 0 ? 0x80505028U : 0xc80a1478U,
			( i & 3 ) != 0 ? 0x42 : 0x48, position ) ;
		group = &work->group[ i ] ; group->alpha = 200.0F ;
		velocity = *direction ;
		scale = i < 4 ? burst_random_unit() * 2.5F + 2.5F :
			burst_random_unit() * 5.0F + 5.0F ;
		burst_scale( &velocity, scale ) ;
		MGS00_RandomRotateVector( MGS00_PI / 4.0F, &velocity,
			&velocity ) ;
		for( j = 0 ; j < MGS00_JOINT_BURST_CONTROL_COUNT ; j++ ){
			group->control[ j ] = *position ;
			axis.vx = burst_random_signed() ;
			axis.vy = burst_random_signed() ;
			axis.vz = burst_random_signed() ;
			if( axis.vx == 0.0F && axis.vy == 0.0F && axis.vz == 0.0F )
				axis.vz = 1.0F ;
			angle = burst_random_signed() * ( MGS00_PI / 12.0F ) ;
			axis.vw = angle ;
			BurstRotateByAxis( &group->velocity[ j ], &velocity, &axis ) ;
			burst_scale( &velocity, 0.7F ) ;
		}
		for( j = 0 ; j < MGS00_JOINT_BURST_NOISE_COUNT ; j++ ){
			group->noise[ j ].vx = burst_random_signed() * 140.0F ;
			group->noise[ j ].vy = burst_random_signed() * 140.0F ;
			group->noise[ j ].vz = burst_random_signed() * 140.0F ;
			group->noise[ j ].vw = 1.0F ;
		}
	}
	work->trailPart = GS_CreateMeshPartSimple( 0x000b0005U,
		MGS00_JOINT_BURST_TRAIL_COUNT ) ;
	if( work->trailPart != NULL ) TEX_AcquireTexturePage( work->trailPart, 0 ) ;
	if( work->trailPart == NULL ){
		DBG_Printf( "prim null.\n" ) ; return -1 ;
	}
	texture = DG_GetTexture( STR_Strcode( ( u_char const * )"blood_23_alp" ) ) ;
	BurstBuildParticles( work->trailPart, texture, position, 0xc80a1478U,
		0x48, MGS00_JOINT_BURST_TRAIL_COUNT ) ;
	for( i = 0 ; i < MGS00_JOINT_BURST_TRAIL_COUNT ; i++ ){
		particle = &work->trail[ i ] ;
		if( ( i & 1 ) == 0 ){
			groupIndex = i % 8 ;
			particle->velocity = work->group[ groupIndex ].velocity[ i % 7 ] ;
			burst_scale( &particle->velocity,
				( ( float )i * 0.0625F + 0.45F ) * 0.05F ) ;
		}else{
			MGS00_RandomRotateVector( MGS00_PI / 4.0F,
				&particle->velocity, direction ) ;
			burst_scale( &particle->velocity,
				( float )i * 0.03125F + 0.45F ) ;
		}
		particle->radius = burst_random_unit() * 100.0F + 50.0F ;
		angle = burst_random_signed() * MGS00_PI ;
		particle->sine = GS_Sinf( angle ) ; particle->cosine = GS_Cosf( angle ) ;
		particle->alpha = 200.0F ;
	}
	work->dropPart = GS_CreateMeshPartSimple( 0x000b0005U,
		MGS00_JOINT_BURST_DROP_COUNT ) ;
	if( work->dropPart != NULL ) TEX_AcquireTexturePage( work->dropPart, 0 ) ;
	if( work->dropPart == NULL ){
		DBG_Printf( "prim null.\n" ) ; return -1 ;
	}
	BurstBuildParticles( work->dropPart, texture, position, 0x80808050U,
		0x42, MGS00_JOINT_BURST_DROP_COUNT ) ;
	for( i = 0 ; i < MGS00_JOINT_BURST_DROP_COUNT ; i++ ){
		particle = &work->drop[ i ] ;
		if( ( i & 1 ) == 0 ){
			groupIndex = i % 8 ;
			particle->velocity = work->group[ groupIndex ].velocity[ i % 7 ] ;
			burst_scale( &particle->velocity,
				( ( float )i * 0.03125F + 0.9F ) * 0.05F ) ;
		}else{
			MGS00_RandomRotateVector( MGS00_PI / 4.0F,
				&particle->velocity, direction ) ;
			burst_scale( &particle->velocity,
				( float )i * 0.03125F + 0.9F ) ;
		}
		particle->radius = burst_random_unit() * 100.0F + 50.0F ;
		angle = burst_random_signed() * MGS00_PI ;
		particle->sine = GS_Sinf( angle ) ; particle->cosine = GS_Cosf( angle ) ;
		particle->alpha = 128.0F ;
	}
	work->frame = 0 ;
	if( withWave ){
		waveDirection = *direction ; burst_scale( &waveDirection, -1.0F ) ;
		MGS00_NewBurstWave( 50.0F, 100.0F, 100.0F, 0.88F,
			position, &waveDirection, 10, 24, 0 ) ;
	}
	return 1 ;
}

static void JointBurstUpdateGroup( MGS00_JOINT_BURST *work, int index )
{
	MGS00_JOINT_BURST_GROUP *group ;
	GS_MESH_PART *part ;
	FVECTOR bezier[ 9 ], normal, offset, *vertex ;
	MGS00_BURST_ATTRIBUTE *attribute ;
	float alpha ;
	int i, buffer ;

	group = &work->group[ index ] ;
	for( i = 0 ; i < MGS00_JOINT_BURST_CONTROL_COUNT ; i++ ){
		group->velocity[ i ].vy -=
			( 1.0F - ( float )i / 6.0F ) * 3.0F ;
		burst_scale( &group->velocity[ i ], 0.88F ) ;
		burst_add( &group->control[ i ], &group->control[ i ],
			&group->velocity[ i ] ) ;
	}
	MGS00_LoadBezier6( group->control ) ;
	for( i = 0 ; i < 9 ; i++ )
		MGS00_EvaluateBezier6( &bezier[ i ], ( float )i * 0.125F ) ;
	part = work->groupPart[ index ] ;
	burst_set_mesh_buffer( part, 1 - burst_mesh_buffer( part ) ) ;
	buffer = burst_mesh_buffer( part ) ;
	vertex = part->vertexBuf[ buffer ] ;
	attribute = ( MGS00_BURST_ATTRIBUTE * )part->attributeBuf[ buffer ] ;
	group->alpha -= ( ( float )index * 0.125F + 1.0F ) * 7.6923075F ;
	if( group->alpha < 0.0F ) group->alpha = 0.0F ;
	CAM_ComputeFacingNormal( 10.0F, &normal, &bezier[ 0 ], &bezier[ 8 ] ) ;
	offset = normal ; burst_scale( &offset, 8.0F ) ;
	for( i = 0 ; i < 9 ; i++ ){
		if( i == 0 ){
			vertex[ 0 ].vx = bezier[ 0 ].vx - offset.vx ;
			vertex[ 0 ].vy = bezier[ 0 ].vy - offset.vy ;
			vertex[ 0 ].vz = bezier[ 0 ].vz - offset.vz ;
			vertex[ 0 ].vw = bezier[ 0 ].vw - offset.vw ;
		}else vertex[ i * 2 ] = bezier[ i ] ;
		burst_add( &vertex[ i * 2 + 1 ], &vertex[ i * 2 ], &offset ) ;
		if( i != 0 ) burst_add( &vertex[ i * 2 + 1 ],
			&vertex[ i * 2 + 1 ], &group->noise[ i - 1 ] ) ;
		burst_scale( &group->noise[ i ], 0.8F ) ;
		alpha = group->alpha * ( 1.0F - ( float )i * 0.125F ) ;
		attribute[ i * 2 ].a = burst_short( alpha ) ;
		attribute[ i * 2 + 1 ].a = burst_short( alpha ) ;
	}
	part->flags &= ~DG_PRIM2_INVISIBLE ;
}

static void JointBurstUpdateParticles( GS_MESH_PART *part,
	MGS00_JOINT_BURST_PARTICLE *particle, int count,
	float alphaStep, int gravityCount, float const *randomValue )
{
	FVECTOR *current, *previous ;
	MGS00_BURST_STRIP_ATTRIBUTE *attribute ;
	int i, buffer ;

	burst_set_mesh_buffer( part, 1 - burst_mesh_buffer( part ) ) ;
	buffer = burst_mesh_buffer( part ) ;
	current = part->vertexBuf[ buffer ] ;
	previous = part->vertexBuf[ 1 - buffer ] ;
	attribute = ( MGS00_BURST_STRIP_ATTRIBUTE * )part->attributeBuf[ buffer ] ;
	for( i = 0 ; i < count ; i++, particle++ ){
		if( i < gravityCount ) particle->velocity.vy -= 2.0F ;
		burst_add( &current[ i ], &previous[ i ], &particle->velocity ) ;
		particle->alpha -= ( randomValue[ i & 7 ] * 0.5F + 1.0F ) *
			alphaStep ;
		if( particle->alpha < 0.0F ) particle->alpha = 0.0F ;
		attribute[ i ].a = burst_short( particle->alpha ) ;
		particle->radius *= 0.98F ;
		attribute[ i ].reserved10[ 0 ] = burst_short(
			particle->radius * particle->sine ) ;
		attribute[ i ].reserved10[ 1 ] = burst_short(
			particle->radius * particle->cosine ) ;
	}
	part->flags &= ~DG_PRIM2_INVISIBLE ;
}

void MGS00_JointBurstClearFirstControlX( u_long handle )
{
	MGS00_JOINT_BURST *work ;

	work = ( MGS00_JOINT_BURST * )ACT_ResolveHandle( handle ) ;
	if( work != NULL ) work->group[ 0 ].control[ 0 ].vx = 0.0F ;
}

static void JointBurstAct( void *actorContext )
{
	MGS00_JOINT_BURST *work = actorContext ;

	float randomValue[ 8 ] ;
	int i ;

	for( i = 0 ; i < MGS00_JOINT_BURST_GROUP_COUNT ; i++ )
		JointBurstUpdateGroup( work, i ) ;
	for( i = 0 ; i < 8 ; i++ ) randomValue[ i ] = burst_random_unit() ;
	JointBurstUpdateParticles( work->trailPart, work->trail,
		MGS00_JOINT_BURST_TRAIL_COUNT, 7.6923075F, 8, randomValue ) ;
	JointBurstUpdateParticles( work->dropPart, work->drop,
		MGS00_JOINT_BURST_DROP_COUNT, 4.923077F, 0, randomValue ) ;
	if( work->frame > 26 ) ACT_DestroyNode( &work->actor ) ;
	work->frame++ ;
}

static void JointBurstRelease( MGS00_JOINT_BURST *work )
{
	int i ;
	for( i = 0 ; i < MGS00_JOINT_BURST_GROUP_COUNT ; i++ )
		burst_free_part( work->groupPart[ i ], 1 ) ;
	burst_free_part( work->trailPart, 1 ) ;
	burst_free_part( work->dropPart, 1 ) ;
}

u_long MGS00_NewJointBurst( float scale, FVECTOR *position,
	FVECTOR *direction, int withWave )
{
	MGS00_JOINT_BURST *work ;
	FVECTOR scaledDirection ;
	u_long handle ;
	float available, total ;

	scaledDirection = *direction ; burst_scale( &scaledDirection, scale ) ;
	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	handle = 0 ;
	if( MEM_GetDebugTag() < available / total ){
		work = ( MGS00_JOINT_BURST * )MEM_Alloc( sizeof( *work ), 2, 0x10 ) ;
		if( work != NULL ){
			JointBurstConstruct( work ) ;
		}
		if( work != NULL ){
			handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
			if( handle == 0 ) ACT_DestroyNode( &work->actor ) ;
			else if( JointBurstInit( work, position, &scaledDirection,
				withWave == 1 ) < 0 ){
				ACT_DestroyNode( &work->actor ) ; handle = 0 ;
			}
		}
	}
	if( withWave == 1 ) NewSecondaryBurst( position, direction ) ;
	return handle ;
}

static void JointBurstDie( void *actorContext,
	u_long flags )
{
	MGS00_JOINT_BURST *work = actorContext ;

	work->actor.vtable = &JointBurstVtable ;
	JointBurstRelease( work ) ; ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

static float burst_random_unit( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( burst_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float burst_random_signed( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( burst_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static float burst_rsqrt( float value )
{
	return 1.0F / sqrtf( value ) ;
}

static void burst_normalize( FVECTOR *vector )
{
	float lengthSquared, scale ;

	lengthSquared = vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
	if( lengthSquared > MGS00_VECTOR_EPSILON ){
		scale = burst_rsqrt( lengthSquared ) ;
		vector->vx *= scale ; vector->vy *= scale ;
		vector->vz *= scale ;
	}
}

static void burst_add( FVECTOR *output, FVECTOR const *left,
	FVECTOR const *right )
{
	output->vx = left->vx + right->vx ;
	output->vy = left->vy + right->vy ;
	output->vz = left->vz + right->vz ;
	output->vw = left->vw + right->vw ;
}

static void burst_scale( FVECTOR *vector, float scale )
{
	vector->vx *= scale ; vector->vy *= scale ;
	vector->vz *= scale ; vector->vw *= scale ;
}

static int burst_mesh_buffer( GS_MESH_PART *part )
{
	return ( int )part->bufferClock ;
}

static void burst_set_mesh_buffer( GS_MESH_PART *part, int buffer )
{
	part->bufferClock = ( u_int )buffer ;
}

static void *burst_scratch( u_int offset )
{
	return GS_NativeScratchpad + offset ;
}

static short burst_short( float value )
{
	return ( short )( int )value ;
}

static void burst_free_part( GS_MESH_PART *part, int releaseTexture )
{
	if( part != NULL ){
		if( releaseTexture ) TEX_ReleaseTexturePage( part ) ;
		GS_FreeMeshPart( part ) ;
	}
}

static void BurstBuildStrip( GS_MESH_PART *part, DG_TEX *texture,
	u_int color, u_long64 state, FVECTOR const *position )
{
	FVECTOR *vertex ;
	MGS00_BURST_ATTRIBUTE *attribute ;
	short u0, u1, v ;
	int i ;

	TEX_BindMeshTexture( part, texture ) ;
	part->texture.alpha.data = state ;
	vertex = ( FVECTOR * )burst_scratch( 0 ) ;
	attribute = ( MGS00_BURST_ATTRIBUTE * )burst_scratch( 0x1000 ) ;
	u0 = burst_short( texture->u_offset * 4096.0F ) ;
	u1 = burst_short( ( texture->u_offset + texture->u_scale ) * 4096.0F ) ;
	for( i = 0 ; i < 9 ; i++ ){
		v = burst_short( ( texture->v_offset +
			( i == 0 ? 0.0F : ( float )i * 0.0625F + 0.5F ) *
			texture->v_scale ) * 4096.0F ) ;
		vertex[ i * 2 ] = *position ;
		vertex[ i * 2 + 1 ] = *position ;
		attribute[ i * 2 ].r = ( short )( color & 0xffU ) ;
		attribute[ i * 2 ].g = ( short )( color >> 8 & 0xffU ) ;
		attribute[ i * 2 ].b = ( short )( color >> 16 & 0xffU ) ;
		attribute[ i * 2 ].a = ( short )( color >> 24 & 0xffU ) ;
		attribute[ i * 2 ].u = u0 ;
		attribute[ i * 2 ].v = v ;
		attribute[ i * 2 ].q = 0x1000 ;
		attribute[ i * 2 ].adc = i == 0 ?
			( short )( u_short )0x8fff : 0x0fff ;
		attribute[ i * 2 + 1 ] = attribute[ i * 2 ] ;
		attribute[ i * 2 + 1 ].u = u1 ;
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertex, 0x10, 18 ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertex, 0x10, 18 ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attribute, 0x10, 18 ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 0x10, 18 ) ;
	part->flags |= DG_PRIM2_INVISIBLE ;
}

static void BurstBuildParticles( GS_MESH_PART *part, DG_TEX *texture,
	FVECTOR const *position, u_int color, u_long64 state,
	int count )
{
	FVECTOR *vertex ;
	MGS00_BURST_STRIP_ATTRIBUTE *attribute ;
	short u0, u1, v0, v1 ;
	int i ;

	TEX_BindMeshTexture( part, texture ) ;
	part->texture.alpha.data = state ;
	vertex = ( FVECTOR * )burst_scratch( 0 ) ;
	attribute = ( MGS00_BURST_STRIP_ATTRIBUTE * )burst_scratch( 0x1000 ) ;
	u0 = burst_short( texture->u_offset * 4096.0F ) ;
	u1 = burst_short( ( texture->u_offset + texture->u_scale ) * 4096.0F ) ;
	v0 = burst_short( texture->v_offset * 4096.0F ) ;
	v1 = burst_short( ( texture->v_offset + texture->v_scale ) * 4096.0F ) ;
	for( i = 0 ; i < count ; i++ ){
		vertex[ i ] = *position ;
		vertex[ i ].vx += burst_random_signed() * 100.0F ;
		vertex[ i ].vy += burst_random_signed() * 100.0F ;
		vertex[ i ].vz += burst_random_signed() * 100.0F ;
		attribute[ i ].r = ( short )( color & 0xffU ) ;
		attribute[ i ].g = ( short )( color >> 8 & 0xffU ) ;
		attribute[ i ].b = ( short )( color >> 16 & 0xffU ) ;
		attribute[ i ].a = ( short )( color >> 24 & 0xffU ) ;
		attribute[ i ].u0 = u0 ; attribute[ i ].v0 = v0 ;
		attribute[ i ].q0 = 0x1000 ; attribute[ i ].adc0 = 0x0fff ;
		attribute[ i ].u1 = u1 ; attribute[ i ].v1 = v1 ;
		attribute[ i ].q1 = 0x1000 ; attribute[ i ].adc1 = 0x0fff ;
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertex, 0x10, count ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertex, 0x10, count ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attribute, 0x20, count ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 0x20, count ) ;
	part->flags |= DG_PRIM2_INVISIBLE ;
}

static void BurstRotateByAxis( FVECTOR *output, FVECTOR const *input,
	FVECTOR *axisAngle )
{
	FVECTOR quaternion ;
	FMATRIX rotation ;

	burst_normalize( axisAngle ) ;
	MGS00_QuatSetValue( &quaternion, axisAngle ) ;
	MT_QuatNormalize( &quaternion, &quaternion ) ;
	MT_QuatToMatrix( &rotation, &quaternion ) ;
	output->vx = rotation.m[ 0 ][ 0 ] * input->vx +
		rotation.m[ 1 ][ 0 ] * input->vy +
		rotation.m[ 2 ][ 0 ] * input->vz ;
	output->vy = rotation.m[ 0 ][ 1 ] * input->vx +
		rotation.m[ 1 ][ 1 ] * input->vy +
		rotation.m[ 2 ][ 1 ] * input->vz ;
	output->vz = rotation.m[ 0 ][ 2 ] * input->vx +
		rotation.m[ 1 ][ 2 ] * input->vy +
		rotation.m[ 2 ][ 2 ] * input->vz ;
	output->vw = rotation.m[ 0 ][ 3 ] * input->vx +
		rotation.m[ 1 ][ 3 ] * input->vy +
		rotation.m[ 2 ][ 3 ] * input->vz ;
}

static void BurstWaveBuildMesh( GS_MESH_PART *part, u_int color,
	DG_TEX *texture, FVECTOR const *position, u_long64 state,
	int count )
{
	FVECTOR *vertex ;
	MGS00_BURST_ATTRIBUTE *attribute ;
	short u0, u1, v0, v1, swap ;
	u_int orientation ;
	int i, j ;

	TEX_BindMeshTexture( part, texture ) ;
	part->texture.alpha.data = state ;
	vertex = ( FVECTOR * )burst_scratch( 0 ) ;
	attribute = ( MGS00_BURST_ATTRIBUTE * )burst_scratch( 0x1000 ) ;
	for( i = 0 ; i < count ; i++ ){
		u0 = burst_short( texture->u_offset * 4096.0F ) ;
		u1 = burst_short( ( texture->u_offset + texture->u_scale ) *
			4096.0F ) ;
		v0 = burst_short( texture->v_offset * 4096.0F ) ;
		v1 = burst_short( ( texture->v_offset + texture->v_scale ) *
			4096.0F ) ;
		orientation = burst_random() >> 16 & 3U ;
		if( orientation == 1 || orientation == 3 ){
			swap = u0 ; u0 = u1 ; u1 = swap ;
		}
		if( orientation == 2 || orientation == 3 ){
			swap = v0 ; v0 = v1 ; v1 = swap ;
		}
		for( j = 0 ; j < 4 ; j++ ){
			vertex[ i * 4 + j ] = *position ;
			attribute[ i * 4 + j ].r = ( short )( color & 0xffU ) ;
			attribute[ i * 4 + j ].g =
				( short )( color >> 8 & 0xffU ) ;
			attribute[ i * 4 + j ].b =
				( short )( color >> 16 & 0xffU ) ;
			attribute[ i * 4 + j ].a =
				( short )( color >> 24 & 0xffU ) ;
			attribute[ i * 4 + j ].u = ( j & 1 ) ? u1 : u0 ;
			attribute[ i * 4 + j ].v = j < 2 ? v0 : v1 ;
			attribute[ i * 4 + j ].q = 0x1000 ;
			attribute[ i * 4 + j ].adc = j < 2 ?
				( short )( u_short )0x8fff : 0x0fff ;
		}
	}
	count *= 4 ;
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertex, 0x10, count ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertex, 0x10, count ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attribute, 0x10, count ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 0x10, count ) ;
}

static void BurstWaveSeedDirection( MGS00_BURST_WAVE *work,
	MGS00_BURST_WAVE_PARTICLE *particle, FVECTOR const *direction )
{
	FVECTOR axis, side, tangent ;
	float radial ;

	axis = *direction ;
	axis.vx = -axis.vx ; axis.vy = -axis.vy ;
	axis.vz = -axis.vz ; axis.vw = -axis.vw ;
	if( fabsf( axis.vx ) < 1.0e-6F && fabsf( axis.vy ) < 1.0e-6F &&
		fabsf( axis.vz ) < 1.0e-6F ){
		axis.vx = 0.0F ; axis.vy = 1.0F ; axis.vz = 0.0F ;
		axis.vw = 1.0F ;
	}
	burst_normalize( &axis ) ;
	side.vx = axis.vz ; side.vy = 0.0F ; side.vz = -axis.vx ;
	side.vw = 0.0F ;
	if( fabsf( side.vx ) < 1.0e-6F && fabsf( side.vz ) < 1.0e-6F ){
		side.vx = 1.0F ; side.vz = 0.0F ;
	}
	burst_normalize( &side ) ;
	tangent.vx = axis.vy * side.vz - axis.vz * side.vy ;
	tangent.vy = axis.vz * side.vx - axis.vx * side.vz ;
	tangent.vz = axis.vx * side.vy - axis.vy * side.vx ;
	tangent.vw = 0.0F ;
	burst_normalize( &tangent ) ;
	radial = ( ( burst_random() >> 16 & 1U ) ?
		burst_random_unit() : -burst_random_unit() ) *
		work->radiusRange + work->radiusMin ;
	particle->velocity[ 0 ] = side ;
	burst_scale( &particle->velocity[ 0 ], radial ) ;
	tangent = axis ;
	burst_scale( &tangent, burst_random_unit() * work->tangentRange +
		0.01F ) ;
	burst_add( &particle->velocity[ 0 ], &particle->velocity[ 0 ],
		&tangent ) ;
}

static int BurstWaveInit( MGS00_BURST_WAVE *work, float radiusMin,
	float radiusRange, float tangentRange, float damping,
	FVECTOR const *position, void const *source, FVECTOR const *direction,
	int count, int life, int delay )
{
	MGS00_BURST_WAVE_PARTICLE *particle ;
	FVECTOR sourceDirection, tangent ;
	GS_MESH_PART *part ;
	DG_TEX *texture ;
	u_char const *sourceBytes ;
	int i, sourceIndex, half ;

	work->age = 0 ;
	work->position = *position ;
	work->part[ 0 ] = NULL ; work->part[ 1 ] = NULL ;
	work->particle = ( MGS00_BURST_WAVE_PARTICLE * )MEM_Alloc(
		( u_int )( count * 0x30 ), 2, 0x10 ) ;
	if( work->particle == NULL ){
		DBG_Printf( "%s : punit NULL", "blood_wave.cc" ) ;
		return -1 ;
	}
	work->count = count ; work->radiusMin = radiusMin ;
	work->radiusRange = radiusRange ; work->tangentRange = tangentRange ;
	work->damping = damping ; work->life = life ; work->delay = delay ;
	particle = work->particle ;
	sourceBytes = ( u_char const * )source ;
	for( i = 0 ; i < count ; i++, particle++ ){
		if( source == NULL ){
			BurstWaveSeedDirection( work, particle, direction ) ;
			tangent = *direction ;
		}else{
			sourceIndex = ( int )( ( burst_random() >> 16 ) % 3U ) ;
			sourceDirection = *( FVECTOR const * )( void const * )
				( sourceBytes + 0x10 + sourceIndex * 0x10 ) ;
			sourceDirection.vx -= position->vx ;
			sourceDirection.vy -= position->vy ;
			sourceDirection.vz -= position->vz ;
			sourceDirection.vw -= position->vw ;
			if( fabsf( sourceDirection.vx ) < 1.0e-6F &&
				fabsf( sourceDirection.vy ) < 1.0e-6F &&
				fabsf( sourceDirection.vz ) < 1.0e-6F ){
				sourceDirection.vx = 0.0F ;
				sourceDirection.vy = 1.0F ;
				sourceDirection.vz = 0.0F ;
				sourceDirection.vw = 1.0F ;
			}
			burst_normalize( &sourceDirection ) ;
			particle->velocity[ 0 ] = sourceDirection ;
			burst_scale( &particle->velocity[ 0 ],
				burst_random_unit() * radiusRange + radiusMin ) ;
			tangent = *( FVECTOR const * )( void const * )
				( sourceBytes + 0x50 ) ;
			burst_scale( &tangent,
				burst_random_unit() * tangentRange ) ;
			burst_add( &particle->velocity[ 0 ],
				&particle->velocity[ 0 ], &tangent ) ;
		}
		particle->velocity[ 1 ] = particle->velocity[ 0 ] ;
		burst_scale( &particle->velocity[ 1 ], 0.1F ) ;
		particle->alpha = 128.0F ; particle->frame = 0 ;
	}
	half = count / 2 ;
	work->part[ 0 ] = GS_CreateMeshPartSimple( 0x000b0002U, half * 4 ) ;
	if( work->part[ 0 ] != NULL ) TEX_AcquireTexturePage( work->part[ 0 ], 0 ) ;
	work->part[ 1 ] = GS_CreateMeshPartSimple( 0x000b0002U, half * 4 ) ;
	if( work->part[ 0 ] == NULL || work->part[ 1 ] == NULL ){
		DBG_Printf( "null prim\n" ) ;
		return -1 ;
	}
	texture = DG_GetTexture( STR_Strcode( ( u_char const * )"blood_25_alp" ) ) ;
	part = work->part[ 0 ] ;
	BurstWaveBuildMesh( part, 0x80001460U, texture, position, 0x44, half ) ;
	texture = DG_GetTexture( STR_Strcode( ( u_char const * )"blood_03_alp" ) ) ;
	part = work->part[ 1 ] ;
	BurstWaveBuildMesh( part, 0x80646420U, texture, position, 0x42, half ) ;
	part->texture.sampler_or_test.data = 0x71641 ;
	GS_AttachMeshPart( work->part[ 0 ], work->part[ 1 ] ) ;
	if( delay > 0 ){
		work->part[ 0 ]->flags |= DG_PRIM2_INVISIBLE ;
		work->part[ 1 ]->flags |= DG_PRIM2_INVISIBLE ;
	}
	return 0 ;
}

static void BurstWaveUpdateHalf( MGS00_BURST_WAVE *work, int first,
	int count, int *alive )
{
	MGS00_BURST_WAVE_PARTICLE *particle ;
	GS_MESH_PART *part ;
	FVECTOR *current, *previous, facing, middle ;
	MGS00_BURST_ATTRIBUTE *attribute ;
	float alpha, fade ;
	int i, index ;

	part = work->part[ first ] ;
	burst_set_mesh_buffer( part, 1 - burst_mesh_buffer( part ) ) ;
	current = part->vertexBuf[ burst_mesh_buffer( part ) ] ;
	previous = part->vertexBuf[ 1 - burst_mesh_buffer( part ) ] ;
	attribute = ( MGS00_BURST_ATTRIBUTE * )
		part->attributeBuf[ burst_mesh_buffer( part ) ] ;
	particle = work->particle + first * count ;
	for( i = 0 ; i < count ; i++, particle++, current += 4,
		previous += 4, attribute += 4 ){
		particle->velocity[ 0 ].vy -= 3.0F ;
		burst_scale( &particle->velocity[ 0 ], work->damping ) ;
		burst_scale( &particle->velocity[ 1 ], work->damping ) ;
		particle->frame++ ;
		if( ( float )particle->frame > ( float )work->life * 0.6F ){
			index = i + first * count ;
			if( index < work->count / 4 ){
				fade = 128.0F / ( ( float )work->life * 0.4F ) ;
			}else{
				fade = 128.0F / ( ( float )work->life * 0.4F ) *
					( ( float )i / ( float )count + 0.5F ) * 4.0F ;
			}
			particle->alpha -= fade ;
		}
		if( particle->alpha <= 0.0F ){
			particle->alpha = 0.0F ; ( *alive )-- ;
		}
		burst_add( &current[ 0 ], &previous[ 0 ],
			&particle->velocity[ 0 ] ) ;
		burst_add( &current[ 3 ], &previous[ 3 ],
			&particle->velocity[ 1 ] ) ;
		CAM_ComputeFacingNormal( 300.0F, &facing, &current[ 0 ],
			&current[ 3 ] ) ;
		AN_VecLerp( 0.5F, &middle, &current[ 0 ], &current[ 3 ] ) ;
		burst_add( &current[ 1 ], &middle, &facing ) ;
		current[ 2 ].vx = middle.vx - facing.vx ;
		current[ 2 ].vy = middle.vy - facing.vy ;
		current[ 2 ].vz = middle.vz - facing.vz ;
		current[ 2 ].vw = middle.vw - facing.vw ;
		alpha = particle->alpha ;
		attribute[ 0 ].a = burst_short( alpha ) ;
		alpha += alpha ; if( alpha > 255.0F ) alpha = 255.0F ;
		attribute[ 1 ].a = burst_short( alpha ) ;
		attribute[ 2 ].a = burst_short( alpha ) ;
		alpha += alpha ; if( alpha > 255.0F ) alpha = 255.0F ;
		attribute[ 3 ].a = burst_short( alpha ) ;
	}
}

static void BurstWaveAct( void *actorContext )
{
	MGS00_BURST_WAVE *work = actorContext ;

	int alive, half ;

	if( work->delay > 1 ){
		work->delay-- ;
		return ;
	}
	if( work->delay == 1 ){
		work->part[ 0 ]->flags &= ~DG_PRIM2_INVISIBLE ;
		work->part[ 1 ]->flags &= ~DG_PRIM2_INVISIBLE ;
		work->delay = 0 ;
		return ;
	}
	work->part[ 0 ]->flags &= ~DG_PRIM2_INVISIBLE ;
	work->part[ 1 ]->flags &= ~DG_PRIM2_INVISIBLE ;
	alive = work->count ; half = work->count / 2 ;
	BurstWaveUpdateHalf( work, 0, half, &alive ) ;
	BurstWaveUpdateHalf( work, 1, half, &alive ) ;
	if( alive < 1 ){
		work->part[ 0 ]->flags |= DG_PRIM2_INVISIBLE ;
		work->part[ 1 ]->flags |= DG_PRIM2_INVISIBLE ;
		ACT_DestroyNode( &work->actor ) ;
	}else{
		work->age++ ;
	}
}

static void BurstWaveRelease( MGS00_BURST_WAVE *work )
{
	if( work->particle != NULL ) MEM_Free( work->particle ) ;
	burst_free_part( work->part[ 0 ], 1 ) ;
	burst_free_part( work->part[ 1 ], 0 ) ;
}

u_long MGS00_NewFixedBurstWave( float scale,
	FVECTOR const *position, FVECTOR const *direction, int delay )

{
	MGS00_BURST_WAVE *work ;
	u_long handle ;
	float available, total ;

	( void )scale ;
	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;
	work = ( MGS00_BURST_WAVE * )MEM_Alloc( sizeof( *work ), 2, 0x10 ) ;
	if( work != NULL ){
		BurstWaveConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( BurstWaveInit( work, 50.0F, 150.0F, 100.0F, 0.88F,
		position, NULL, direction, 80, 45, delay ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

u_long MGS00_NewBurstWave( float radiusMin, float radiusRange,
	float tangentRange, float damping, FVECTOR const *position,
	FVECTOR const *direction, int count, int life, int delay )

{
	MGS00_BURST_WAVE *work ;
	u_long handle ;
	float available, total ;

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;
	work = ( MGS00_BURST_WAVE * )MEM_Alloc( sizeof( *work ), 2, 0x10 ) ;
	if( work != NULL ){
		BurstWaveConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	if( BurstWaveInit( work, radiusMin, radiusRange, tangentRange,
		damping, position, NULL, direction, count,
		( int )( ( float )life * 1.5F ), delay ) < 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	return handle ;
}

static void BurstWaveDie( void *actorContext,
	u_long flags )
{
	MGS00_BURST_WAVE *work = actorContext ;

	work->actor.vtable = &BurstWaveVtable ;
	BurstWaveRelease( work ) ; ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

static void SecondaryBurstBuild( GS_MESH_PART *part, DG_TEX *texture,
	MGS00_SECONDARY_BURST_GROUP *group, FVECTOR const *position,
	FVECTOR const *direction )
{
	FVECTOR *vertex ;
	MGS00_BURST_STRIP_ATTRIBUTE *attribute ;
	FVECTOR velocity ;
	short baseU0, baseU1, baseV0, baseV1 ;
	short u0, u1, v0, v1, swap ;
	float angle, radius ;
	u_int orientation ;
	int i ;

	vertex = ( FVECTOR * )burst_scratch( 0 ) ;
	attribute = ( MGS00_BURST_STRIP_ATTRIBUTE * )burst_scratch( 0x500 ) ;
	baseU0 = burst_short( texture->u_offset * 4096.0F ) ;
	baseU1 = burst_short( ( texture->u_offset + texture->u_scale ) *
		4096.0F ) ;
	baseV0 = burst_short( texture->v_offset * 4096.0F ) ;
	baseV1 = burst_short( ( texture->v_offset + texture->v_scale ) *
		4096.0F ) ;
	for( i = 0 ; i < MGS00_SECONDARY_BURST_PARTICLE_COUNT ; i++ ){
		u0 = baseU0 ; u1 = baseU1 ; v0 = baseV0 ; v1 = baseV1 ;
		vertex[ i ] = *position ;
		vertex[ i ].vx += burst_random_signed() * 10.0F ;
		vertex[ i ].vy += burst_random_signed() * 10.0F ;
		vertex[ i ].vz += burst_random_signed() * 10.0F ;
		orientation = burst_random() >> 8 & 3U ;
		swap = u0 ;
		if( orientation == 1 || orientation == 2 ){
			u0 = u1 ; u1 = swap ;
		}
		swap = v0 ;
		if( orientation == 2 || orientation == 3 ){
			v0 = v1 ; v1 = swap ;
		}
		attribute[ i ].u0 = u0 ; attribute[ i ].v0 = v0 ;
		attribute[ i ].u1 = u1 ; attribute[ i ].v1 = v1 ;
		attribute[ i ].q0 = attribute[ i ].q1 = 0x1000 ;
		attribute[ i ].adc0 = attribute[ i ].adc1 = 0x0fff ;
		velocity = *direction ;
		MGS00_RandomRotateVector( MGS00_PI / 6.0F, &velocity,
			&velocity ) ;
		burst_scale( &velocity, burst_random_unit() * 100.0F *
			( ( float )i / 80.0F + 0.1F ) ) ;
		if( group->mode == 2 ){
			MGS00_RandomRotateVector( MGS00_PI, &velocity, &velocity ) ;
		}
		group->velocity[ i ] = velocity ;
		radius = burst_random_unit() * 20.0F + 40.0F ;
		angle = burst_random_signed() * MGS00_PI ;
		group->radius[ i ] = radius ; group->angle[ i ] = angle ;
		if( group->mode == 2 ) group->radius[ i ] = radius = 250.0F ;
		attribute[ i ].reserved10[ 0 ] = burst_short( radius * GS_Sinf( angle ) ) ;
		attribute[ i ].reserved10[ 1 ] = burst_short( radius * GS_Cosf( angle ) ) ;
		attribute[ i ].r = 0x50 ; attribute[ i ].g = 0x10 ;
		attribute[ i ].b = 0x08 ; attribute[ i ].a = 0x80 ;
		group->alpha[ i ] = 128.0F ;
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertex, 0x10,
		MGS00_SECONDARY_BURST_PARTICLE_COUNT ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertex, 0x10,
		MGS00_SECONDARY_BURST_PARTICLE_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attribute, 0x20,
		MGS00_SECONDARY_BURST_PARTICLE_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 0x20,
		MGS00_SECONDARY_BURST_PARTICLE_COUNT ) ;
}

static int SecondaryBurstInit( MGS00_SECONDARY_BURST *work,
	FVECTOR const *position, FVECTOR const *direction )
{
	DG_TEX *texture ;
	GS_MESH_PART *part ;
	int i ;

	work->frame = 0 ; work->position = *position ;
	work->part[ 0 ] = NULL ; work->part[ 1 ] = NULL ;
	texture = DG_GetTexture( STR_Strcode( ( u_char const * )"blood_24_alp" ) ) ;
	for( i = 0 ; i < MGS00_SECONDARY_BURST_GROUP_COUNT ; i++ ){
		part = GS_CreateMeshPart( 0x000a0005U, 10, 8 ) ;
		if( part != NULL ) TEX_AcquireTexturePage( part, 0 ) ;
		work->part[ i ] = part ;
		if( part == NULL ){
			DBG_Printf( "null prim\n" ) ; return -1 ;
		}
		work->group[ i ].mode = ( i & 1 ) == 0 ? 1 : 0 ;
		TEX_BindMeshTexture( part, texture ) ;
		part->texture.alpha.data = work->group[ i ].mode == 1 ? 0x44 : 0x48 ;
		SecondaryBurstBuild( part, texture, &work->group[ i ],
			position, direction ) ;
	}
	MGS00_NewImpactMist( ( FVECTOR * )position, ( FVECTOR * )direction ) ;
	return 0 ;
}

static void SecondaryBurstAct( void *actorContext )
{
	MGS00_SECONDARY_BURST *work = actorContext ;

	MGS00_SECONDARY_BURST_GROUP *group ;
	GS_MESH_PART *part ;
	FVECTOR wind, *current, *previous ;
	MGS00_BURST_STRIP_ATTRIBUTE *attribute ;
	float randomAngle, alpha, damping ;
	int i, j, alive, ordinal, buffer ;

	MGS00_CopyWindVector( &wind ) ;
	alive = MGS00_SECONDARY_BURST_GROUP_COUNT *
		MGS00_SECONDARY_BURST_PARTICLE_COUNT ;
	for( i = 0 ; i < MGS00_SECONDARY_BURST_GROUP_COUNT ; i++ ){
		group = &work->group[ i ] ; part = work->part[ i ] ;
		burst_set_mesh_buffer( part, 1 - burst_mesh_buffer( part ) ) ;
		buffer = burst_mesh_buffer( part ) ;
		current = part->vertexBuf[ buffer ] ;
		previous = part->vertexBuf[ 1 - buffer ] ;
		attribute = ( MGS00_BURST_STRIP_ATTRIBUTE * )
			part->attributeBuf[ buffer ] ;
		( void )burst_random() ;
		randomAngle = burst_random_unit() * 0.02617994F ;
		for( j = 0 ; j < MGS00_SECONDARY_BURST_PARTICLE_COUNT ; j++ ){
			ordinal = i * MGS00_SECONDARY_BURST_PARTICLE_COUNT + j + 1 ;
			group->radius[ j ] += burst_random_unit() *
				( group->mode == 1 ? 3.0F : 30.0F ) ;
			group->angle[ j ] -= randomAngle ;
			if( group->angle[ j ] < -MGS00_PI )
				group->angle[ j ] += 2.0F * MGS00_PI ;
			attribute[ j ].reserved10[ 0 ] = burst_short(
				group->radius[ j ] * GS_Sinf( group->angle[ j ] ) ) ;
			attribute[ j ].reserved10[ 1 ] = burst_short(
				group->radius[ j ] * GS_Cosf( group->angle[ j ] ) ) ;
			alpha = group->alpha[ j ] ;
			if( ordinal < 81 ){
				if( group->mode == 0 )
					alpha -= ( ( float )ordinal / 160.0F + 0.5F ) * 5.714286F ;
				else if( group->mode == 2 )
					alpha -= ( ( float )ordinal / 160.0F + 0.5F ) * 0.8F ;
				else
					alpha -= ( ( float )ordinal / 160.0F + 0.5F ) * 8.0F ;
			}else{
				alpha -= group->mode == 0 ? 5.714286F :
					( group->mode == 2 ? 0.8F : 8.0F ) ;
			}
			if( alpha <= 0.0F ){
				alpha = 0.0F ; alive-- ;
			}
			group->alpha[ j ] = alpha ;
			attribute[ j ].a = burst_short( alpha ) ;
			if( fabsf( wind.vx ) >= 1.0e-6F ||
				fabsf( wind.vy ) >= 1.0e-6F ||
				fabsf( wind.vz ) >= 1.0e-6F ){
				burst_scale( &wind, ( float )j * 0.003164557F ) ;
				burst_add( &group->velocity[ j ],
					&group->velocity[ j ], &wind ) ;
			}
			damping = group->mode == 1 ? 0.4F : 0.66F ;
			burst_scale( &group->velocity[ j ], damping ) ;
			group->velocity[ j ].vy -= 3.0F ;
			burst_add( &current[ j ], &previous[ j ],
				&group->velocity[ j ] ) ;
		}
	}
	if( alive < 1 ){
		for( i = 0 ; i < MGS00_SECONDARY_BURST_GROUP_COUNT ; i++ )
			work->part[ i ]->flags |= DG_PRIM2_INVISIBLE ;
		ACT_DestroyNode( &work->actor ) ;
	}
	work->frame++ ;
}

static void SecondaryBurstRelease( MGS00_SECONDARY_BURST *work )
{
	int i ;
	for( i = 0 ; i < MGS00_SECONDARY_BURST_GROUP_COUNT ; i++ )
		burst_free_part( work->part[ i ], 1 ) ;
}

static u_long NewSecondaryBurst( FVECTOR const *position,
	FVECTOR const *direction )
{
	MGS00_SECONDARY_BURST *work ;
	MGS00_PLAYER_FRAME_LINK *frameLink ;
	u_long handle ;
	float available, total ;
	int frame ;

	frameLink = ( MGS00_PLAYER_FRAME_LINK * )linkvarbuf ;
	frame = frameLink->frame ;
	if( SecondaryBurstFrame != frame ){
		SecondaryBurstCount = 0 ; SecondaryBurstFrame = frame ;
	}
	SecondaryBurstCount++ ;
	if( SecondaryBurstCount > 8 ) return 0 ;
	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;
	work = ( MGS00_SECONDARY_BURST * )MEM_Alloc( sizeof( *work ), 2, 0x10 ) ;
	if( work != NULL ){
		SecondaryBurstConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	if( SecondaryBurstInit( work, position, direction ) < 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	return handle ;
}

static void SecondaryBurstDie( void *actorContext,
	u_long flags )
{
	MGS00_SECONDARY_BURST *work = actorContext ;

	work->actor.vtable = &SecondaryBurstVtable ;
	SecondaryBurstRelease( work ) ; ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}
