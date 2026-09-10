#include "pc_runtime.h"
#include "John_reaction_effects.h"
#include "effect_pool.h"
#include "frame_feedback.h"
#include "frame_feedback_arc.h"
#include "overlay_helpers.h"
#include "stage_math.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"

#include <math.h>
#include <string.h>

#include "pc_io.h"
#include <stdio.h>
#include <stdlib.h>

#define MGS00_REACTION_RIBBON_MAX	16
#define MGS00_REACTION_PARTICLE_MAX	32
#define MGS00_REACTION_POOL_ALPHA	0x80
#define MGS00_REACTION_PARTICLE_SIZE	( 0x2e0 + 16 * sizeof( void * ) )
#define MGS00_REACTION_COLLISION_PAD	16.0F
#define MGS00_REACTION_COLLISION_DISTANCE	0.86F
#define MGS00_REACTION_COLLISION_SOUND_ODD	0x100e
#define MGS00_REACTION_COLLISION_SOUND_EVEN	0x1010
#define MGS00_REACTION_COLLISION_KEEP_Y	0x10000000U
#define MGS00_REACTION_COLLISION_OWNER_CHECK	0x20000000U

typedef struct _MGS00_REACTION_ATTRIBUTE {
	short r, g, b, a ;
	short u, v, q, adc ;
} MGS00_REACTION_ATTRIBUTE ;

typedef struct _MGS00_REACTION_RIBBON {
	ACT_NODE	actor ;
	FMATRIX		matrix[ MGS00_REACTION_RIBBON_MAX ] ;
	FVECTOR		velocity[ MGS00_REACTION_RIBBON_MAX ] ;
	int		count ;
	float		range ;
	float		radius ;
	FMATRIX const	*sourceMatrix ;
	FVECTOR		offset ;
	int		start ;
	int		timer ;
	float		width[ MGS00_REACTION_RIBBON_MAX ] ;
	int		alpha ;
	u_int		collisionMask ;
	u_int		activeMask ;
	int		collisionReady ;
	int		emitEnabled ;
	int		poolIndex ;
	GS_MESH_PART	*part ;
	MGS00_EFFECT_POOL_CLIENT poolClient ;
} MGS00_REACTION_RIBBON ;

typedef struct _MGS00_REACTION_PARTICLE {
	ACT_NODE	actor ;
	FVECTOR		position ;
	FVECTOR		direction ;
	FVECTOR		velocity ;
	FVECTOR		origin ;
	FVECTOR		point[ MGS00_REACTION_PARTICLE_MAX ] ;
	FVECTOR		corner[ 4 ] ;
	FMATRIX		rotation ;
	GS_MESH_PART	*strip ;
	GS_MESH_PART	*quad ;
	FVECTOR const	*sourcePosition ;
	FMATRIX const	*matrix ;
	int		count ;
	int		spawned ;
	float		scale ;
	u_int		flags ;
} MGS00_REACTION_PARTICLE ;

typedef char mgs00_reaction_ribbon_size_check[
	sizeof( MGS00_REACTION_RIBBON ) == 0x590 + 16 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_reaction_ribbon_client_check[
	offsetof( MGS00_REACTION_RIBBON, poolClient ) == 0x580 + 17 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_reaction_particle_size_check[
	sizeof( MGS00_REACTION_PARTICLE ) == MGS00_REACTION_PARTICLE_SIZE ? 1 : -1 ] ;

static void ReactionRibbonAct( void *object ) ;
static void ReactionRibbonDie( void *object, u_long flags ) ;
static void ReactionParticleAct( void *object ) ;
static void ReactionParticleReleaseParts( MGS00_REACTION_PARTICLE *work ) ;
static void ReactionParticleDie( void *object, u_long flags ) ;

static ACT_VTABLE const ReactionRibbonVtable = {
	.destroy = ReactionRibbonDie,
	.update = ReactionRibbonAct
} ;
static ACT_VTABLE const ReactionParticleVtable = {
	.destroy = ReactionParticleDie,
	.update = ReactionParticleAct
} ;

static void ReactionParticleConstruct(
	MGS00_REACTION_PARTICLE *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &ReactionParticleVtable ;
}

static void ReactionRibbonConstruct(
	MGS00_REACTION_RIBBON *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &ReactionRibbonVtable ;
	work->poolIndex = -1 ;
	work->part = NULL ;
	work->poolClient.next = NULL ;
}

static u_int reactionNativeParticleCreated8 ;
static u_int reactionNativeParticleCreated12 ;
static u_int reactionNativeParticleCreatedOther ;
static u_int reactionNativeParticleRetired ;
static u_int reactionNativeRibbonActive ;
static u_int reactionNativeRibbonRetired ;
static u_int reactionNativeRibbonCollisionFrames ;
static u_int reactionNativeRibbonOpenFrames ;

static int reaction_native_trace_enabled( void )
{
	static int enabled = -1 ;

	if( enabled < 0 ){
		enabled = GS_Environment( "GS_TRACE_REACTION_LIFETIME" ) != NULL ;
	}
	return enabled ;
}

static void reaction_native_trace_report( void )
{
	static u_int lastFrame = ~0U ;

	if( !reaction_native_trace_enabled() || ACT_FrameCount == lastFrame ||
	    ACT_FrameCount == 0 || ( ACT_FrameCount % 120U ) != 0 ) return ;
	lastFrame = ACT_FrameCount ;
	fprintf( stderr, "[reaction-life] frame=%u particle-new=8:%u,12:%u,other:%u retired=%u active=%u ribbon-active=%u ribbon-retired=%u collision-frames=%u open-frames=%u\n",
		ACT_FrameCount, reactionNativeParticleCreated8,
		reactionNativeParticleCreated12, reactionNativeParticleCreatedOther,
		reactionNativeParticleRetired,
		reactionNativeParticleCreated8 + reactionNativeParticleCreated12 +
			reactionNativeParticleCreatedOther - reactionNativeParticleRetired,
		reactionNativeRibbonActive, reactionNativeRibbonRetired,
		reactionNativeRibbonCollisionFrames, reactionNativeRibbonOpenFrames ) ;
}

static void *reaction_scratch( u_int offset )
{
	return GS_NativeScratchpad + offset ;
}

static u_int reaction_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1U ;
	return random_seed ;
}

static float reaction_unit( void )
{
	union { u_int bits ; float value ; } value ;

	value.bits = ( reaction_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
	return value.value - 1.0F ;
}

static float reaction_signed( void )
{
	union { u_int bits ; float value ; } value ;

	value.bits = ( reaction_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	return value.value - 3.0F ;
}

static void reaction_identity( FMATRIX *matrix )
{
	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ; matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ; matrix->m[ 3 ][ 3 ] = 1.0F ;
}

static void reaction_normalize( FVECTOR *vector )
{
	float length2 ;
	float inverse ;

	length2 = vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
	if( length2 <= 1.0e-12F ) return ;
	inverse = 1.0F / sqrtf( length2 ) ;
	vector->vx *= inverse ; vector->vy *= inverse ;
	vector->vz *= inverse ; vector->vw *= inverse ;
}

static void reaction_transform( FVECTOR *destination, FMATRIX const *matrix,
	FVECTOR const *source )
{
	destination->vx = matrix->m[ 0 ][ 0 ] * source->vx +
		matrix->m[ 1 ][ 0 ] * source->vy + matrix->m[ 2 ][ 0 ] * source->vz +
		matrix->m[ 3 ][ 0 ] ;
	destination->vy = matrix->m[ 0 ][ 1 ] * source->vx +
		matrix->m[ 1 ][ 1 ] * source->vy + matrix->m[ 2 ][ 1 ] * source->vz +
		matrix->m[ 3 ][ 1 ] ;
	destination->vz = matrix->m[ 0 ][ 2 ] * source->vx +
		matrix->m[ 1 ][ 2 ] * source->vy + matrix->m[ 2 ][ 2 ] * source->vz +
		matrix->m[ 3 ][ 2 ] ;
	destination->vw = matrix->m[ 0 ][ 3 ] * source->vx +
		matrix->m[ 1 ][ 3 ] * source->vy + matrix->m[ 2 ][ 3 ] * source->vz +
		matrix->m[ 3 ][ 3 ] ;
}

static void reaction_transform_point_xyz( FVECTOR *destination,
	FMATRIX const *matrix, FVECTOR const *source )
{
	destination->vx = matrix->m[ 0 ][ 0 ] * source->vx +
		matrix->m[ 1 ][ 0 ] * source->vy + matrix->m[ 2 ][ 0 ] * source->vz +
		matrix->m[ 3 ][ 0 ] ;
	destination->vy = matrix->m[ 0 ][ 1 ] * source->vx +
		matrix->m[ 1 ][ 1 ] * source->vy + matrix->m[ 2 ][ 1 ] * source->vz +
		matrix->m[ 3 ][ 1 ] ;
	destination->vz = matrix->m[ 0 ][ 2 ] * source->vx +
		matrix->m[ 1 ][ 2 ] * source->vy + matrix->m[ 2 ][ 2 ] * source->vz +
		matrix->m[ 3 ][ 2 ] ;
}

static void ReactionParticleSetTextureAlpha( GS_MESH_PART *part )
{
	DG_TEX_TRANS *packet ;

	packet = &part->texture ;
	packet->alpha.data = 0x44 ;
}

static void ReactionParticleBuildStrip( GS_MESH_PART *part,
	DG_TEX const *texture )
{
	FVECTOR *vertex ;
	MGS00_REACTION_ATTRIBUTE *attribute ;
	int i ;
	short u0, u1, v0, v1 ;

	vertex = ( FVECTOR * )reaction_scratch( 0 ) ;
	attribute = ( MGS00_REACTION_ATTRIBUTE * )reaction_scratch( 0x200 ) ;
	u0 = ( short )( int )( texture->u_offset * 4096.0F ) ;
	u1 = ( short )( int )( ( texture->u_offset + texture->u_scale ) * 4096.0F ) ;
	v0 = ( short )( int )( texture->v_offset * 4096.0F ) ;
	v1 = ( short )( int )( ( texture->v_offset + texture->v_scale ) * 4096.0F ) ;
	for( i = 0 ; i < MGS00_REACTION_PARTICLE_MAX ; i++ ){
		memset( &vertex[ i ], 0, sizeof( vertex[ i ] ) ) ;

		attribute[ i * 2 ].r = 0x40 ; attribute[ i * 2 ].g = 0x10 ;
		attribute[ i * 2 ].b = 0 ; attribute[ i * 2 ].a = 0 ;
		attribute[ i * 2 ].u = u0 ; attribute[ i * 2 ].v = v0 ;
		attribute[ i * 2 ].q = 0x1000 ;
		attribute[ i * 2 ].adc = ( short )( u_short )0x8fff ;
		attribute[ i * 2 + 1 ].r = 0x40 ;
		attribute[ i * 2 + 1 ].g = 0x10 ;
		attribute[ i * 2 + 1 ].b = 0 ; attribute[ i * 2 + 1 ].a = 0 ;
		attribute[ i * 2 + 1 ].u = u1 ; attribute[ i * 2 + 1 ].v = v1 ;
		attribute[ i * 2 + 1 ].q = 0x1000 ;
		attribute[ i * 2 + 1 ].adc = ( short )0x0fff ;
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertex, 0x10, 0x20 ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertex, 0x10, 0x20 ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attribute, 0x20, 0x20 ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 0x20, 0x20 ) ;
}

static void ReactionParticleBuildQuad( GS_MESH_PART *part,
	DG_TEX const *texture )
{
	FVECTOR *vertex ;
	MGS00_REACTION_ATTRIBUTE *attribute ;
	int i, j ;
	short u[ 2 ], v[ 2 ] ;

	vertex = ( FVECTOR * )reaction_scratch( 0 ) ;
	attribute = ( MGS00_REACTION_ATTRIBUTE * )reaction_scratch( 0x800 ) ;
	u[ 0 ] = ( short )( int )( texture->u_offset * 4096.0F ) ;
	u[ 1 ] = ( short )( int )( ( texture->u_offset + texture->u_scale ) * 4096.0F ) ;
	v[ 0 ] = ( short )( int )( texture->v_offset * 4096.0F ) ;
	v[ 1 ] = ( short )( int )( ( texture->v_offset + texture->v_scale ) * 4096.0F ) ;
	for( i = 0 ; i < MGS00_REACTION_PARTICLE_MAX ; i++ ){
		for( j = 0 ; j < 4 ; j++ ){
			memset( &vertex[ i * 4 + j ], 0, sizeof( FVECTOR ) ) ;
			attribute[ i * 4 + j ].r = 0x40 ;
			attribute[ i * 4 + j ].g = 0x10 ;
			attribute[ i * 4 + j ].b = 0 ;
			attribute[ i * 4 + j ].a = 0 ;
			attribute[ i * 4 + j ].u = u[ j & 1 ] ;
			attribute[ i * 4 + j ].v = v[ j >> 1 ] ;
			attribute[ i * 4 + j ].q = 0x1000 ;
			attribute[ i * 4 + j ].adc = j < 2 ?
				( short )( u_short )0x8fff : ( short )0x0fff ;
		}
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertex, 0x10, 0x80 ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertex, 0x10, 0x80 ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attribute, 0x10, 0x80 ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 0x10, 0x80 ) ;
}

static int ReactionParticleInit( float scale, MGS00_REACTION_PARTICLE *work,
	FMATRIX const *matrix, FVECTOR const *position, FVECTOR const *velocity,
	int mode, int enabled )

{
	DG_TEX *texture ;
	int i ;

	work->scale = scale ; work->flags = ( u_int )enabled ;

	work->strip = NULL ; work->quad = NULL ;
	work->sourcePosition = position ; work->matrix = matrix ;
	work->count = 0 ; work->spawned = 0 ;
	reaction_identity( &work->rotation ) ;
	work->position = *position ; work->origin = *position ;

	if( enabled != 0 && matrix == NULL ) work->sourcePosition = &work->position ;
	work->direction = *velocity ; work->velocity = *velocity ;
	work->velocity.vx *= scale ; work->velocity.vy *= scale ;
	work->velocity.vz *= scale ; work->velocity.vw *= scale ;
	if( matrix != NULL ){
		FMATRIX inverse ;

		work->sourcePosition = NULL ;
		reaction_transform( &work->origin, matrix, velocity ) ;
		MT_InversMatrix( &inverse, matrix ) ;
		reaction_transform( &work->direction, &inverse, velocity ) ;
		work->velocity = work->direction ;
		work->velocity.vx *= scale ; work->velocity.vy *= scale ;
		work->velocity.vz *= scale ; work->velocity.vw *= scale ;
	}
	texture = DG_GetTexture( STR_Strcode( ( u_char const * )"blood_19_alp" ) ) ;
	work->strip = GS_CreateMeshPart( 0x000b0004U, 4, 8 ) ;
	if( work->strip != NULL ) TEX_AcquireTexturePage( work->strip, 0 ) ;
	if( work->strip == NULL ) return -1 ;
	TEX_BindMeshTexture( work->strip, texture ) ;
	ReactionParticleSetTextureAlpha( work->strip ) ;
	ReactionParticleBuildStrip( work->strip, texture ) ;
	work->quad = GS_CreateMeshPart( 0x000b0002U, 4, 0x20 ) ;
	if( work->quad != NULL ) TEX_AcquireTexturePage( work->quad, 0 ) ;
	if( work->quad == NULL ) return -1 ;
	TEX_BindMeshTexture( work->quad, texture ) ;
	ReactionParticleSetTextureAlpha( work->quad ) ;
	ReactionParticleBuildQuad( work->quad, texture ) ;
	for( i = 0 ; i < MGS00_REACTION_PARTICLE_MAX ; i++ )
		memset( &work->point[ i ], 0, sizeof( work->point[ i ] ) ) ;
	work->corner[ 0 ].vx = -20.0F ; work->corner[ 0 ].vy = 1.0F ;
	work->corner[ 0 ].vz = -20.0F ; work->corner[ 0 ].vw = 0.0F ;
	work->corner[ 1 ].vx = 20.0F ; work->corner[ 1 ].vy = 1.0F ;
	work->corner[ 1 ].vz = -20.0F ; work->corner[ 1 ].vw = 0.0F ;
	work->corner[ 2 ].vx = -20.0F ; work->corner[ 2 ].vy = 1.0F ;
	work->corner[ 2 ].vz = 20.0F ; work->corner[ 2 ].vw = 0.0F ;
	work->corner[ 3 ].vx = 20.0F ; work->corner[ 3 ].vy = 1.0F ;
	work->corner[ 3 ].vz = 20.0F ; work->corner[ 3 ].vw = 0.0F ;
	( void )mode ;
	return 0 ;
}

static int ReactionParticleEmit( FVECTOR *state,
	FVECTOR const *current, FVECTOR const *previous,
	FVECTOR const *direction, float scale, FVECTOR const *velocity,
	int used )

{
	FVECTOR delta ;
	FVECTOR scaledDirection ;
	FVECTOR position ;
	FVECTOR *scratch ;
	int count ;
	int emitted ;

	if( used == MGS00_REACTION_PARTICLE_MAX ) return 0 ;
	delta.vx = current->vx - previous->vx ;
	delta.vy = current->vy - previous->vy ;
	delta.vz = current->vz - previous->vz ;
	delta.vw = current->vw - previous->vw ;
	count = ( int )( sqrtf( delta.vx * delta.vx + delta.vy * delta.vy +
		delta.vz * delta.vz + scale * scale ) / 10.0F ) ;
	if( count < 5 ) count = 5 ;
	scaledDirection.vx = direction->vx * scale ;
	scaledDirection.vy = direction->vy * scale ;
	scaledDirection.vz = direction->vz * scale ;
	scaledDirection.vw = direction->vw * scale ;
	state += used ;
	scratch = ( FVECTOR * )reaction_scratch( 0 ) ;
	for( emitted = 0 ; emitted < count && used < MGS00_REACTION_PARTICLE_MAX ;
		emitted++, used++, state++, scratch++ ){
		float rate = ( float )emitted / ( float )count ;
		float stateW = state->vw ;

		AN_VecLerp( rate, state, &scaledDirection, ( FVECTOR * )velocity ) ;
		state->vw = stateW ;
		state->vy += ( 1.0F - rate ) * -2.7222223F ;
		AN_VecLerp( rate, &position, &delta, &scaledDirection ) ;
		scratch->vx = position.vx + previous->vx ;
		scratch->vy = position.vy + previous->vy ;
		scratch->vz = position.vz + previous->vz ;
		scratch->vw = position.vw + previous->vw ;
	}
	return emitted ;
}

static int ReactionParticleStep( MGS00_REACTION_PARTICLE *work,
	int emitted )
{
	FVECTOR *stripVertex, *previousStrip, *quadVertex ;
	MGS00_REACTION_ATTRIBUTE *stripAttribute, *previousStripAttribute ;
	MGS00_REACTION_ATTRIBUTE *quadAttribute ;
	FVECTOR *scratch ;
	int buffer, previous, stableCount, i, dead, scratchCount ;

	buffer = 1 - ( int )work->strip->bufferClock ;
	previous = 1 - buffer ;
	work->strip->bufferClock = ( u_int )buffer ;
	work->quad->bufferClock = 1 - work->quad->bufferClock ;
	stripVertex = work->strip->vertexBuf[ buffer ] ;
	previousStrip = work->strip->vertexBuf[ previous ] ;
	stripAttribute = ( MGS00_REACTION_ATTRIBUTE * )
		work->strip->attributeBuf[ buffer ] ;
	previousStripAttribute = ( MGS00_REACTION_ATTRIBUTE * )
		work->strip->attributeBuf[ previous ] ;
	quadVertex = work->quad->vertexBuf[ buffer ] ;
	quadAttribute = ( MGS00_REACTION_ATTRIBUTE * )
		work->quad->attributeBuf[ buffer ] ;
	scratch = ( FVECTOR * )reaction_scratch( 0 ) ;
	stableCount = work->count - work->spawned - emitted ;
	dead = 0 ; scratchCount = 0 ;
	for( i = 0 ; i < work->count ; i++ ){
		u_int flags ;
		int corner ;

		memcpy( &flags, &work->point[ i ].vw, sizeof( flags ) ) ;
		if( flags & 0x00010000U ){
			if( flags & 0x00020000U ){
				flags++ ;
				if( ( flags & 0xffffU ) >= 181U ){
					for( corner = 0 ; corner < 4 ; corner++ ){
						quadVertex[ i * 4 + corner ].vx =
							previousStrip[ i ].vx + work->corner[ corner ].vx ;
						quadVertex[ i * 4 + corner ].vy =
							previousStrip[ i ].vy + work->corner[ corner ].vy ;
						quadVertex[ i * 4 + corner ].vz =
							previousStrip[ i ].vz + work->corner[ corner ].vz ;
						quadVertex[ i * 4 + corner ].vw =
							previousStrip[ i ].vw + work->corner[ corner ].vw ;
						if( quadAttribute[ i * 4 + corner ].a != 0 )
							quadAttribute[ i * 4 + corner ].a-- ;
					}
					if( quadAttribute[ i * 4 ].a == 0 ){
						flags |= 0x00040000U ; dead++ ;
					}
				}
			}else{
				stripVertex[ i ] = previousStrip[ i ] ;
				flags |= 0x00020000U ;
				stripAttribute[ i * 2 ].a = 0 ;
				stripAttribute[ i * 2 + 1 ].r = 0 ;
				stripAttribute[ i * 2 + 1 ].g = 0 ;
				for( corner = 0 ; corner < 4 ; corner++ ){
					quadVertex[ i * 4 + corner ].vx =
						stripVertex[ i ].vx + work->corner[ corner ].vx ;
					quadVertex[ i * 4 + corner ].vy =
						stripVertex[ i ].vy + work->corner[ corner ].vy ;
					quadVertex[ i * 4 + corner ].vz =
						stripVertex[ i ].vz + work->corner[ corner ].vz ;
					quadVertex[ i * 4 + corner ].vw =
						stripVertex[ i ].vw + work->corner[ corner ].vw ;
					quadAttribute[ i * 4 + corner ].a = 64 ;
				}
			}
		}else if( i >= work->count - emitted ){
			stripVertex[ i ] = scratch[ scratchCount++ ] ;
		}else{
			stripVertex[ i ].vx = previousStrip[ i ].vx + work->point[ i ].vx ;
			stripVertex[ i ].vy = previousStrip[ i ].vy + work->point[ i ].vy ;
			stripVertex[ i ].vz = previousStrip[ i ].vz + work->point[ i ].vz ;
			work->point[ i ].vy -= 2.7222223F ;
			if( stripVertex[ i ].vy < 0.0F ){
				stripVertex[ i ].vy = 0.0F ; flags |= 0x00010000U ;
				stripAttribute[ i * 2 ].a = 0 ;
				stripAttribute[ i * 2 + 1 ].r = 0 ;
				stripAttribute[ i * 2 + 1 ].g = 0 ;
				for( corner = 0 ; corner < 4 ; corner++ )
					quadAttribute[ i * 4 + corner ].a = 64 ;
			}
			if( i < stableCount ){
				short alpha = ( short )( int )( 25.0F -
					reaction_unit() * 8.0F ) ;
				stripAttribute[ i * 2 + 1 ].r = alpha ;
				stripAttribute[ i * 2 + 1 ].g = alpha ;
			}else{
				stripAttribute[ i * 2 + 1 ].r =
					previousStripAttribute[ i * 2 + 1 ].r ;
				stripAttribute[ i * 2 + 1 ].g =
					previousStripAttribute[ i * 2 + 1 ].g ;
			}
			stripAttribute[ i * 2 ].a = 128 ;
		}
		memcpy( &work->point[ i ].vw, &flags, sizeof( flags ) ) ;
	}
	return dead == MGS00_REACTION_PARTICLE_MAX ;
}

static void ReactionParticleAct( void *object )
{
	MGS00_REACTION_PARTICLE *work = object ;

	FVECTOR current ;
	FVECTOR direction ;
	FVECTOR axis ;
	int emitted ;

	reaction_native_trace_report() ;

	if( work->flags & 1U ){
		current = *work->sourcePosition ;
		direction = work->direction ;
	}else if( work->matrix != NULL ){
		reaction_transform( &current, work->matrix, &work->position ) ;
		reaction_transform( &direction, work->matrix, &work->direction ) ;
	}else{
		current = work->position ; direction = work->direction ;
	}
	axis.vx = reaction_signed() ; axis.vy = reaction_signed() ;
	axis.vz = reaction_signed() ; axis.vw = reaction_signed() *
		30.0F * 3.1415927F / 180.0F ;
	if( axis.vx == 0.0F && axis.vy == 0.0F && axis.vz == 0.0F ) axis.vz = 1.0F ;
	reaction_normalize( &axis ) ;
	MGS00_QuatSetValue( &axis, &axis ) ;
	MT_QuatToMatrix( &work->rotation, &axis ) ;
	for( emitted = 0 ; emitted < 4 ; emitted++ ){
		FVECTOR transformed ;
		reaction_transform( &transformed, &work->rotation,
			&work->corner[ emitted ] ) ;
		work->corner[ emitted ] = transformed ;
	}
	emitted = 0 ;
	if( ( reaction_random() & 0x01010010U ) != 0 ){
		emitted = ReactionParticleEmit( work->point, &current, &work->origin,
			&direction, work->scale, &work->velocity, work->count ) ;
		work->count += emitted ;
	}
	if( ReactionParticleStep( work, emitted ) ){
		work->strip->flags |= DG_PRIM2_INVISIBLE ;
		work->quad->flags |= DG_PRIM2_INVISIBLE ;
		ACT_DestroyNode( &work->actor ) ;
	}
	work->origin = current ;
	work->velocity.vx = direction.vx * work->scale ;
	work->velocity.vy = direction.vy * work->scale ;
	work->velocity.vz = direction.vz * work->scale ;
	work->velocity.vw = direction.vw * work->scale ;
	work->spawned = emitted ;
	work->scale *= 0.92F ;
}

static void ReactionParticleReleaseParts( MGS00_REACTION_PARTICLE *work )

{
	if( work->strip != NULL ){
		TEX_ReleaseTexturePage( work->strip ) ; GS_FreeMeshPart( work->strip ) ;
	}
	if( work->quad != NULL ){
		TEX_ReleaseTexturePage( work->quad ) ; GS_FreeMeshPart( work->quad ) ;
	}
}

static void ReactionParticleDie( void *object, u_long flags )

{
	MGS00_REACTION_PARTICLE *work = object ;

	reactionNativeParticleRetired++ ;
	work->actor.vtable = &ReactionParticleVtable ;
	ReactionParticleReleaseParts( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

u_long MGS00_NewReactionParticle( float scale, FMATRIX const *matrix,
	FVECTOR const *position, FVECTOR const *velocity, int mode,
	int enabled )

{
	MGS00_REACTION_PARTICLE *work ;
	u_long handle ;

	work = ( MGS00_REACTION_PARTICLE * )MEM_Alloc( sizeof( *work ), 2, 0x10 ) ;
	if( work == NULL ) return 0 ;
	ReactionParticleConstruct( work ) ;
	handle = ACT_CreateNode( &work->actor, 6, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	if( ReactionParticleInit( scale, work, matrix, position, velocity,
		mode, enabled ) < 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	if( scale == 8.0F ) reactionNativeParticleCreated8++ ;
	else if( scale == 12.0F ) reactionNativeParticleCreated12++ ;
	else reactionNativeParticleCreatedOther++ ;
	return handle ;
}

static void ReactionRibbonBuild( MGS00_REACTION_RIBBON *work,
	FVECTOR const *anchor )
{
	FVECTOR step ;
	FVECTOR endpointA ;
	FVECTOR endpointB ;
	FVECTOR randomOffset ;
	int i ;

	if( work->sourceMatrix == NULL ){
		reaction_identity( &work->matrix[ 0 ] ) ;
		work->matrix[ 0 ].m[ 3 ][ 0 ] = anchor->vx ;
		work->matrix[ 0 ].m[ 3 ][ 1 ] = anchor->vy ;
		work->matrix[ 0 ].m[ 3 ][ 2 ] = anchor->vz ;
	}else{
		work->matrix[ 0 ] = *work->sourceMatrix ;
		reaction_transform_point_xyz( &work->matrix[ 0 ].row[ 3 ],
			work->sourceMatrix, &work->offset ) ;
	}
	step.vx = work->radius ; step.vy = 0.0F ;
	step.vz = 0.0F ; step.vw = 1.0F ;
	for( i = 1 ; i < work->count ; i++ ){
		reaction_identity( &work->matrix[ i ] ) ;
		endpointA = *( FVECTOR * )work->matrix[ i - 1 ].m[ 3 ] ;
		if( i & 1 ){
			endpointA.vx += step.vx ; endpointA.vy += step.vy ;
			endpointA.vz += step.vz ;
		}else{
			endpointA.vx -= step.vx ; endpointA.vy -= step.vy ;
			endpointA.vz -= step.vz ;
		}
		endpointA.vy -= 10.0F ;
		work->matrix[ i ].row[ 3 ] = endpointA ;
		randomOffset.vx = ( reaction_unit() - 1.0F ) * 20.0F + 10.0F ;
		randomOffset.vy = ( reaction_unit() - 1.0F ) * 20.0F + 10.0F ;
		randomOffset.vz = ( reaction_unit() - 1.0F ) * 20.0F + 10.0F ;
		randomOffset.vw = 1.0F ;
		endpointA.vx = work->matrix[ i ].m[ 3 ][ 0 ] - randomOffset.vx ;
		endpointA.vy = work->matrix[ i ].m[ 3 ][ 1 ] - randomOffset.vy ;
		endpointA.vz = work->matrix[ i ].m[ 3 ][ 2 ] - randomOffset.vz ;
		endpointA.vw = work->matrix[ i ].m[ 3 ][ 3 ] - randomOffset.vw ;
		endpointB.vx = work->matrix[ i ].m[ 3 ][ 0 ] + randomOffset.vx ;
		endpointB.vy = work->matrix[ i ].m[ 3 ][ 1 ] + randomOffset.vy ;
		endpointB.vz = work->matrix[ i ].m[ 3 ][ 2 ] + randomOffset.vz ;
		endpointB.vw = work->matrix[ i ].m[ 3 ][ 3 ] + randomOffset.vw ;
		if( ( i & 7 ) == 0 )
			MGS00_NewJointArc( &work->matrix[ i ], &endpointA, &endpointB ) ;
	}

	for( i = 0 ; i < work->count ; i++ )
		work->width[ i ] = ( reaction_unit() - 1.0F ) * 10.0F + 16.0F ;
}

static void ReactionRibbonScatter( MGS00_REACTION_RIBBON *work,
	FVECTOR const *offset )
{
	int i ;

	for( i = 0 ; i < work->count ; i++ ){

		work->velocity[ i ].vx = ( reaction_unit() - 1.0F ) * 32.0F - 16.0F ;
		work->velocity[ i ].vy = ( reaction_unit() - 1.0F ) * 32.0F ;
		work->velocity[ i ].vz = ( reaction_unit() - 1.0F ) * 32.0F - 16.0F ;
		work->velocity[ i ].vw = 0.0F ;
	}
	work->velocity[ work->start ] = *offset ;
	work->velocity[ reaction_random() % ( u_int )work->count ] = *offset ;
}

static void ReactionRibbonWriteMesh( MGS00_REACTION_RIBBON *work )
{
	FVECTOR *vertex ;
	MGS00_REACTION_ATTRIBUTE *attribute ;
	FVECTOR normal ;
	int buffer ;
	int i ;

	buffer = 1 - ( int )work->part->bufferClock ;
	work->part->bufferClock = ( u_int )buffer ;
	vertex = work->part->vertexBuf[ buffer ] ;
	attribute = ( MGS00_REACTION_ATTRIBUTE * )
		work->part->attributeBuf[ buffer ] ;
	CAM_ComputeFacingNormal( work->width[ 0 ], &normal,
		&work->matrix[ 0 ].row[ 3 ],
		&work->matrix[ 1 ].row[ 3 ] ) ;
	vertex[ 0 ].vx = work->matrix[ 0 ].m[ 3 ][ 0 ] + normal.vx ;
	vertex[ 0 ].vy = work->matrix[ 0 ].m[ 3 ][ 1 ] + normal.vy ;
	vertex[ 0 ].vz = work->matrix[ 0 ].m[ 3 ][ 2 ] + normal.vz ;
	vertex[ 1 ].vx = work->matrix[ 0 ].m[ 3 ][ 0 ] - normal.vx ;
	vertex[ 1 ].vy = work->matrix[ 0 ].m[ 3 ][ 1 ] - normal.vy ;
	vertex[ 1 ].vz = work->matrix[ 0 ].m[ 3 ][ 2 ] - normal.vz ;
	for( i = 1 ; i < work->count ; i++ ){
		CAM_ComputeFacingNormal( work->width[ i ], &normal,
			( FVECTOR * )work->matrix[ i - 1 ].m[ 3 ],
			&work->matrix[ i ].row[ 3 ] ) ;
		vertex[ i * 2 ].vx = work->matrix[ i ].m[ 3 ][ 0 ] + normal.vx ;
		vertex[ i * 2 ].vy = work->matrix[ i ].m[ 3 ][ 1 ] + normal.vy ;
		vertex[ i * 2 ].vz = work->matrix[ i ].m[ 3 ][ 2 ] + normal.vz ;
		vertex[ i * 2 + 1 ].vx = work->matrix[ i ].m[ 3 ][ 0 ] - normal.vx ;
		vertex[ i * 2 + 1 ].vy = work->matrix[ i ].m[ 3 ][ 1 ] - normal.vy ;
		vertex[ i * 2 + 1 ].vz = work->matrix[ i ].m[ 3 ][ 2 ] - normal.vz ;
	}
	if( work->alpha < 0x80 ){
		for( i = 0 ; i < work->count ; i++ ){
			attribute[ i * 2 ].a = ( short )work->alpha ;
			attribute[ i * 2 + 1 ].a = ( short )work->alpha ;
		}
	}else if( work->alpha > 0x80 ){
		work->part->flags &= ~DG_PRIM2_INVISIBLE ; work->alpha = 0x80 ;
	}
}

static void reaction_add_link_force( MGS00_REACTION_RIBBON *work,
	FVECTOR *candidate, int current, int neighbour )
{
	FVECTOR axis ;
	FVECTOR relative ;
	float dot ;

	axis.vx = work->matrix[ current ].m[ 3 ][ 0 ] -
		work->matrix[ neighbour ].m[ 3 ][ 0 ] ;
	axis.vy = work->matrix[ current ].m[ 3 ][ 1 ] -
		work->matrix[ neighbour ].m[ 3 ][ 1 ] ;
	axis.vz = work->matrix[ current ].m[ 3 ][ 2 ] -
		work->matrix[ neighbour ].m[ 3 ][ 2 ] ;
	axis.vw = 1.0F ;
	if( fabsf( axis.vx ) < 1.0e-6F && fabsf( axis.vy ) < 1.0e-6F &&
		fabsf( axis.vz ) < 1.0e-6F ){
		axis.vx = 0.0F ; axis.vy = 0.0F ; axis.vz = 1.0F ;
	}
	reaction_normalize( &axis ) ;
	relative.vx = work->velocity[ neighbour ].vx -
		work->velocity[ current ].vx ;
	relative.vy = work->velocity[ neighbour ].vy -
		work->velocity[ current ].vy ;
	relative.vz = work->velocity[ neighbour ].vz -
		work->velocity[ current ].vz ;
	relative.vx *= work->radius * 0.005F ;
	relative.vy *= work->radius * 0.005F ;
	relative.vz *= work->radius * 0.005F ;
	dot = axis.vx * relative.vx + axis.vy * relative.vy +
		axis.vz * relative.vz ;
	if( dot < 0.0F ){
		candidate->vx += axis.vx * dot ;
		candidate->vy += axis.vy * dot ;
		candidate->vz += axis.vz * dot ;
	}
}

static void ReactionRibbonSolve( MGS00_REACTION_RIBBON *work )
{
	int i ;

	for( i = 0 ; i < work->count ; i++ ){
		FVECTOR candidate ;

		if( work->collisionMask & ( 1U << i ) ) continue ;
		work->velocity[ i ].vy -= work->radius * 0.001F * 9.8F ;
		candidate = work->velocity[ i ] ;
		candidate.vx = work->velocity[ i ].vx * -0.001F ;
		candidate.vy = work->velocity[ i ].vy * -0.001F ;
		candidate.vz = work->velocity[ i ].vz * -0.001F ;
		if( i != 0 ) reaction_add_link_force( work, &candidate, i, i - 1 ) ;
		if( i < work->count - 1 )
			reaction_add_link_force( work, &candidate, i, i + 1 ) ;
		work->matrix[ i ].m[ 3 ][ 0 ] += candidate.vx ;
		work->matrix[ i ].m[ 3 ][ 1 ] += candidate.vy ;
		work->matrix[ i ].m[ 3 ][ 2 ] += candidate.vz ;
	}
}

static void ReactionRibbonCollision( MGS00_REACTION_RIBBON *work )
{
	FVECTOR link[ MGS00_REACTION_RIBBON_MAX ] ;
	FVECTOR previous[ MGS00_REACTION_RIBBON_MAX ] ;
	int i ;

	for( i = 0 ; i < work->count ; i++ ){
		previous[ i ] = work->matrix[ i ].row[ 3 ] ;
		work->matrix[ i ].m[ 3 ][ 0 ] += work->velocity[ i ].vx ;
		work->matrix[ i ].m[ 3 ][ 1 ] += work->velocity[ i ].vy ;
		work->matrix[ i ].m[ 3 ][ 2 ] += work->velocity[ i ].vz ;
	}
	for( i = 1 ; i < work->count ; i++ ){
		link[ i ].vx = work->matrix[ i ].m[ 3 ][ 0 ] -
			work->matrix[ i - 1 ].m[ 3 ][ 0 ] ;
		link[ i ].vy = work->matrix[ i ].m[ 3 ][ 1 ] -
			work->matrix[ i - 1 ].m[ 3 ][ 1 ] ;
		link[ i ].vz = work->matrix[ i ].m[ 3 ][ 2 ] -
			work->matrix[ i - 1 ].m[ 3 ][ 2 ] ;
	}
	for( i = work->start ; i > 0 ; i-- ){
		FVECTOR delta ;
		float length ;
		float target ;

		delta.vx = -link[ i ].vx ; delta.vy = -link[ i ].vy ;
		delta.vz = -link[ i ].vz ;
		delta.vw = 0.0F ;
		length = sqrtf( delta.vx * delta.vx + delta.vy * delta.vy +
			delta.vz * delta.vz ) ;
		if( length == 0.0F ) continue ;
		if( length < work->range * 0.6F ) target = work->range * 0.6F ;
		else if( length > work->range * 1.4F ) target = work->range * 1.4F ;
		else continue ;
		delta.vx *= target / length ; delta.vy *= target / length ;
		delta.vz *= target / length ;
		work->matrix[ i - 1 ].m[ 3 ][ 0 ] = work->matrix[ i ].m[ 3 ][ 0 ] + delta.vx ;
		work->matrix[ i - 1 ].m[ 3 ][ 1 ] = work->matrix[ i ].m[ 3 ][ 1 ] + delta.vy ;
		work->matrix[ i - 1 ].m[ 3 ][ 2 ] = work->matrix[ i ].m[ 3 ][ 2 ] + delta.vz ;
	}
	for( i = work->start ; i < work->count - 1 ; i++ ){
		FVECTOR delta ;
		float length ;
		float target ;

		delta = link[ i + 1 ] ;
		length = sqrtf( delta.vx * delta.vx + delta.vy * delta.vy +
			delta.vz * delta.vz ) ;
		if( length == 0.0F ) continue ;
		if( length < work->range * 0.6F ) target = work->range * 0.6F ;
		else if( length > work->range * 1.4F ) target = work->range * 1.4F ;
		else continue ;
		delta.vx *= target / length ; delta.vy *= target / length ;
		delta.vz *= target / length ;
		work->matrix[ i + 1 ].m[ 3 ][ 0 ] = work->matrix[ i ].m[ 3 ][ 0 ] + delta.vx ;
		work->matrix[ i + 1 ].m[ 3 ][ 1 ] = work->matrix[ i ].m[ 3 ][ 1 ] + delta.vy ;
		work->matrix[ i + 1 ].m[ 3 ][ 2 ] = work->matrix[ i ].m[ 3 ][ 2 ] + delta.vz ;
	}
	if( work->collisionMask == work->activeMask || work->emitEnabled == 0 )
		return ;
	if( work->collisionReady == 0 ){
		FVECTOR center ;
		float distance ;
		float inverseCount ;

		center.vx = 0.0F ; center.vy = 0.0F ; center.vz = 0.0F ;
		center.vw = 1.0F ;
		for( i = 0 ; i < work->count ; i++ ){
			center.vx += work->matrix[ i ].m[ 3 ][ 0 ] ;
			center.vy += work->matrix[ i ].m[ 3 ][ 1 ] ;
			center.vz += work->matrix[ i ].m[ 3 ][ 2 ] ;
		}
		inverseCount = 1.0F / ( float )work->count ;
		center.vx *= inverseCount ; center.vy *= inverseCount ;
		center.vz *= inverseCount ; center.vw *= inverseCount ;
		distance = 0.0F ;
		for( i = 0 ; i < work->count ; i++ ){
			FVECTOR delta ;
			float length2 ;

			delta.vx = work->matrix[ i ].m[ 3 ][ 0 ] - center.vx ;
			delta.vy = work->matrix[ i ].m[ 3 ][ 1 ] - center.vy ;
			delta.vz = work->matrix[ i ].m[ 3 ][ 2 ] - center.vz ;
			length2 = delta.vx * delta.vx + delta.vy * delta.vy +
				delta.vz * delta.vz ;
			if( distance < length2 ) distance = length2 ;
		}
		if( MGS00_TestModelCollision( sqrtf( distance ) +
			MGS00_REACTION_COLLISION_PAD, &center, 0 ) == 0 ) return ;
		work->collisionReady = 1 ;
	}
	for( i = 0 ; i < work->count ; i++ ){
		FVECTOR line[ 3 ] ;
		FVECTOR hit ;
		FVECTOR direction ;
		COL_POLY *polygon ;

		if( work->collisionMask & ( 1U << i ) ) continue ;
		line[ 0 ] = previous[ i ] ;
		line[ 1 ] = work->matrix[ i ].row[ 3 ] ;
		direction.vx = line[ 1 ].vx - line[ 0 ].vx ;
		direction.vy = line[ 1 ].vy - line[ 0 ].vy ;
		direction.vz = line[ 1 ].vz - line[ 0 ].vz ;
		if( fabsf( direction.vx ) < 1.0e-6F &&
			fabsf( direction.vy ) < 1.0e-6F &&
			fabsf( direction.vz ) < 1.0e-6F ) continue ;
		reaction_normalize( &direction ) ;
		direction.vx *= MGS00_REACTION_COLLISION_PAD ;
		direction.vy *= MGS00_REACTION_COLLISION_PAD ;
		direction.vz *= MGS00_REACTION_COLLISION_PAD ;
		direction.vw *= MGS00_REACTION_COLLISION_PAD ;
		line[ 1 ].vx += direction.vx ;
		line[ 1 ].vy += direction.vy ;
		line[ 1 ].vz += direction.vz ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		polygon = COL_LineCheck( line, &hit, 0 ) ;
		if( polygon == NULL ) continue ;
		line[ 1 ] = hit ;
		work->velocity[ i ].vx = 0.0F ;
		work->velocity[ i ].vz = 0.0F ;
		if( polygon->normal.vy > MGS00_REACTION_COLLISION_DISTANCE ){
			int stop ;

			stop = 1 ;
			if( ( polygon->mask & MGS00_REACTION_COLLISION_KEEP_Y ) == 0 &&
				( polygon->mask & MGS00_REACTION_COLLISION_OWNER_CHECK ) != 0 ){
				stop = polygon->treeNode != NULL &&
					( polygon->treeNode->flags2 & 1U ) != 0 ;
			}
			if( stop == 0 ){
				work->velocity[ i ].vy = 0.0F ;
				if( work->collisionMask == 0 ){
					u_int soundId ;

					soundId = ( ACT_FrameCount & 1U ) != 0 ?
						MGS00_REACTION_COLLISION_SOUND_ODD :
						MGS00_REACTION_COLLISION_SOUND_EVEN ;
					SD_Play3DObject( soundId, NULL, NULL, &line[ 1 ], NULL ) ;
				}
				work->collisionMask |= 1U << i ;
			}else{
				work->velocity[ i ].vy = -reaction_unit() * 8.0F ;
			}
		}
		line[ 1 ].vx -= direction.vx ;
		line[ 1 ].vy -= direction.vy ;
		line[ 1 ].vz -= direction.vz ;
		work->matrix[ i ].row[ 3 ] = line[ 1 ] ;
	}
}

static void ReactionRibbonAct( void *object )
{
	MGS00_REACTION_RIBBON *work = object ;

	FVECTOR localPosition ;
	FVECTOR position ;
	FVECTOR velocity ;
	int i ;

	if( work->collisionMask != 0 ) reactionNativeRibbonCollisionFrames++ ;
	else reactionNativeRibbonOpenFrames++ ;
	reaction_native_trace_report() ;

	ReactionRibbonSolve( work ) ;
	ReactionRibbonCollision( work ) ;
	ReactionRibbonWriteMesh( work ) ;
	if( ( work->emitEnabled == 0 || work->collisionMask == 0 ) &&
		work->timer < 900 &&
		( ACT_FrameCount % 30U ) == 0 ){
		for( i = 0 ; i < work->count ; i++ ){
			if( ( int )( ACT_FrameCount / 30U ) % work->count != i ) continue ;
			localPosition.vx = ( reaction_unit() - 1.0F ) * 64.0F ;
			localPosition.vy = ( reaction_unit() - 1.0F ) * 64.0F ;
			localPosition.vz = 0.0F ; localPosition.vw = 1.0F ;
			velocity.vx = reaction_signed() ;
			velocity.vy = reaction_unit() - 1.7F ;
			velocity.vz = reaction_signed() ;

			reaction_transform( &position, &work->matrix[ i ], &localPosition ) ;
			MGS00_NewReactionParticle( 12.0F, NULL, &position, &velocity, 0, 1 ) ;
		}
	}
	work->timer += 5 ;
	if( work->timer >= 900 && MGS00_EffectPoolAvailable() < 24 &&
		MGS00_EffectPoolIsTail( &work->poolClient ) ){
		work->alpha -= 8 ;
		if( work->alpha < 0 ){
			MGS00_EffectPoolUnregisterClient( &work->poolClient ) ;
			ACT_DestroyNode( &work->actor ) ;
		}
	}
}

static void ReactionRibbonDie( void *object, u_long flags )

{
	MGS00_REACTION_RIBBON *work = object ;

	if( reactionNativeRibbonActive != 0 ) reactionNativeRibbonActive-- ;
	reactionNativeRibbonRetired++ ;
	work->actor.vtable = &ReactionRibbonVtable ;
	MGS00_EffectPoolUnregisterClient( &work->poolClient ) ;
	MGS00_EffectPoolRelease( work->poolIndex ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

static int ReactionRibbonAcquirePool( MGS00_REACTION_RIBBON *work )
{
	work->poolIndex = MGS00_EffectPoolFindFree() ;
	if( work->poolIndex < 0 ) return -1 ;
	work->part = MGS00_EffectPoolAcquire( work->poolIndex ) ;
	work->part->flags |= DG_PRIM2_INVISIBLE ;
	MGS00_EffectPoolSetPairCount( work->part, work->count,
		MGS00_REACTION_POOL_ALPHA ) ;
	work->alpha = MGS00_REACTION_POOL_ALPHA + 1 ;
	return 0 ;
}

static int ReactionRibbonInit( MGS00_REACTION_RIBBON *work, float radius,
	float range, FVECTOR const *jointPosition, int count,
	FMATRIX const *sourceMatrix,
	FVECTOR const *modeOffset, FVECTOR const *offset, int index, int enabled )

{
	if( count > MGS00_REACTION_RIBBON_MAX ) count = MGS00_REACTION_RIBBON_MAX ;
	if( index >= count ) index = count - 1 ;
	work->count = count ; work->range = radius ; work->radius = range ;
	work->sourceMatrix = sourceMatrix ;
	work->offset = modeOffset != NULL ? *modeOffset :
		( FVECTOR ){ 0.0F, 0.0F, 0.0F, 1.0F } ;
	work->start = index ;
	ReactionRibbonBuild( work, jointPosition ) ;
	ReactionRibbonScatter( work, offset ) ;
	if( ReactionRibbonAcquirePool( work ) < 0 ) return -1 ;
	work->timer = 0 ; work->collisionMask = 0 ; work->activeMask = 0 ;
	for( index = 0 ; index < count ; index++ )
		work->activeMask |= 1U << index ;
	work->emitEnabled = enabled ; work->collisionReady = 0 ;
	MGS00_EffectPoolRegisterClient( &work->poolClient ) ;
	return 0 ;
}

u_long MGS00_NewJohnReactionScatter( float radius, float range,
	FVECTOR const *jointPosition, int count, FMATRIX const *sourceMatrix,
	FVECTOR const *modeOffset,
	FVECTOR const *offset, int index, int enabled )

{
	MGS00_REACTION_RIBBON *work ;
	u_long handle ;
	float freeBytes ;
	float totalBytes ;

	freeBytes = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	totalBytes = ( float )( u_int )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < freeBytes / totalBytes ) ) return 0 ;
	work = ( MGS00_REACTION_RIBBON * )MEM_Alloc( sizeof( *work ), 2, 0x10 ) ;
	if( work == NULL ) return 0 ;
	ReactionRibbonConstruct( work ) ;
	handle = ACT_CreateNode( &work->actor, 6, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	if( ReactionRibbonInit( work, radius, range, jointPosition, count,
		sourceMatrix,
		modeOffset, offset, index, enabled ) < 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}

	reactionNativeRibbonActive++ ;
	work->actor.flags |= 0x0800U ;
	return handle ;
}
