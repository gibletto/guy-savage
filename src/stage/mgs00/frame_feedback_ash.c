#include "pc_runtime.h"
#include "stage_math.h"
#include "frame_feedback_ash.h"
#include "player_registry.h"
#include "frame_feedback_attach.h"
#include "overlay_helpers.h"
#include "wind_manager.h"
#include "../../game/camera.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include <stdio.h>
#include <stdlib.h>

#if defined( _MSC_VER )
#include <malloc.h>
#define MGS00_ASH_ALLOCA( size ) _alloca( size )
#else
#define MGS00_ASH_ALLOCA( size ) __builtin_alloca( size )
#endif

#define MGS00_MODEL_ASH_WORK_SIZE	( 0x38 + 18 * sizeof( void * ) )
#define MGS00_ASH_FIRE_WORK_SIZE		( 0x80 + 16 * sizeof( void * ) )
#define MGS00_ASH_FIRE_CONFIG_COUNT	3
#define MGS00_ASH_FIRE_VERTICES_PER_CONFIG 10
#define MGS00_ASH_FIRE_VERTEX_COUNT	30
#define MGS00_ASH_FIRE_LIFE		40
#define MGS00_ASH_MAX_SOURCE_VERTICES	512
#define MGS00_ASH_MAX_GROUP_PARTICLES	256
#define MGS00_ASH_PARTICLE_STRIDE	0x20
#define MGS00_ASH_NORMAL_EPSILON	1.0e-12F
#define MGS00_ASH_PI			3.1415927F
#define MGS00_ASH_TWO_PI		6.2831855F
#define MGS00_ASH_HALF_PI_BITS		0x3fc90fdbU
#define MGS00_PLAYER_ASH_COLOR		0x00202020U

typedef struct _MGS00_ASH_ATTRIBUTE {
	short r, g, b, a ;
	short u0, v0, q0, adc0 ;
	short fade0, fade1, reserved14, reserved16 ;
	short u1, v1, q1, adc1 ;
} MGS00_ASH_ATTRIBUTE ;

typedef struct _MGS00_ASH_WORKSPACE {
	FVECTOR vertices[ MGS00_ASH_MAX_GROUP_PARTICLES ] ;
	MGS00_ASH_ATTRIBUTE attributes[ MGS00_ASH_MAX_GROUP_PARTICLES ] ;
	SVECTOR source[ MGS00_ASH_MAX_SOURCE_VERTICES ] ;
} MGS00_ASH_WORKSPACE ;

typedef struct _MGS00_ASH_PARTICLE {
	FVECTOR velocity ;
	u_int flags ;
	float distanceSquared ;
	float windScale ;
	int phase ;
} MGS00_ASH_PARTICLE ;

typedef struct _MGS00_MODEL_ASH {
	ACT_NODE actor ;
	AN_MODEL *model ;
	AN_CHUNKC_HEADER const *source ;
	AN_MDC_DEF *definition ;
	GS_MESH_PART **parts ;
	FVECTOR *groupVectors ;
	MGS00_ASH_PARTICLE *particles ;
	int *groupCounts ;
	int groupCount ;
	int particleCount ;
	int state ;
	int frame ;
	u_int activeGroupMask ;
	float radius ;
	u_int reserved74[ 3 ] ;
} MGS00_MODEL_ASH ;

typedef struct _MGS00_ASH_FIRE_ATTRIBUTE {
	short r, g, b, a ;
	short u, v, q, adc ;
} MGS00_ASH_FIRE_ATTRIBUTE ;

typedef struct _MGS00_ASH_FIRE_CONFIG {
	float phase ;
	float speed ;
	float damping ;
	float inverseLife ;
	float stepX ;
	float stepZ ;
	float amplitudeX ;
	float amplitudeZ ;
} MGS00_ASH_FIRE_CONFIG ;

typedef struct _MGS00_ASH_FIRE {
	ACT_NODE actor ;
	FVECTOR position ;
	GS_MESH_PART *part ;
	MGS00_ASH_FIRE_CONFIG config[ MGS00_ASH_FIRE_CONFIG_COUNT ] ;
	int life ;
	float scale ;
	u_int reservedbc ;
} MGS00_ASH_FIRE ;

typedef char mgs00_ash_particle_layout_check[
	sizeof( MGS00_ASH_PARTICLE ) == MGS00_ASH_PARTICLE_STRIDE &&
	offsetof( MGS00_ASH_PARTICLE, flags ) == 0x10 &&
	offsetof( MGS00_ASH_PARTICLE, phase ) == 0x1c ? 1 : -1 ] ;
typedef char mgs00_model_ash_layout_check[
	sizeof( MGS00_MODEL_ASH ) == MGS00_MODEL_ASH_WORK_SIZE &&
	offsetof( MGS00_MODEL_ASH, parts ) == 0x18 + 13 * sizeof( void * ) &&
	offsetof( MGS00_MODEL_ASH, particles ) == 0x18 + 15 * sizeof( void * ) &&
	offsetof( MGS00_MODEL_ASH, activeGroupMask ) == 0x28 + 17 * sizeof( void * ) &&
	offsetof( MGS00_MODEL_ASH, radius ) == 0x2c + 17 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_ash_fire_layout_check[
	sizeof( MGS00_ASH_FIRE_CONFIG ) == 0x20 &&
	sizeof( MGS00_ASH_FIRE ) == MGS00_ASH_FIRE_WORK_SIZE &&
	offsetof( MGS00_ASH_FIRE, config ) == 0x20 + 13 * sizeof( void * ) &&
	offsetof( MGS00_ASH_FIRE, life ) == 0x80 + 13 * sizeof( void * ) ? 1 : -1 ] ;

static void ModelAshAct( void *actorContext ) ;
static void ModelAshDie( void *actorContext, u_long flags ) ;
static void AshFireAct( void *actorContext ) ;
static void AshFireDie( void *actorContext, u_long flags ) ;

static ACT_VTABLE const ModelAshVtable = {
	.destroy = ModelAshDie,
	.update = ModelAshAct
} ;

static void ModelAshConstruct( MGS00_MODEL_ASH *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &ModelAshVtable ;
	work->parts = NULL ;
	work->groupVectors = NULL ;
	work->particles = NULL ;
	work->groupCounts = NULL ;
	work->groupCount = 0 ;
}

static ACT_VTABLE const AshFireVtable = {
	.destroy = AshFireDie,
	.update = AshFireAct
} ;

static char const AshGroupError[] =
	"ash: vertex count exceeds group limit\n" ;

static u_int ash_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1U ;
	return random_seed ;
}

static float ash_random_unit( void )
{
	union { u_int word ; float value ; } random ;

	random.word = ( ash_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float ash_random_signed( void )
{
	union { u_int word ; float value ; } random ;

	random.word = ( ash_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static float ash_random_word_unit( u_int word )
{
	union { u_int word ; float value ; } random ;

	random.word = ( word & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static int ash_mesh_buffer( GS_MESH_PART *part )
{
	return ( int )part->bufferClock ;
}

static void ash_set_mesh_buffer( GS_MESH_PART *part, int buffer )
{
	part->bufferClock = ( u_int )buffer ;
}

static void ash_unit_matrix( FMATRIX *matrix )
{
	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ;
	matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ;
	matrix->m[ 3 ][ 3 ] = 1.0F ;
}

static void ash_transform( FVECTOR *destination, FMATRIX const *matrix,
	FVECTOR const *source )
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

static int ModelAshCopySourcePoints( SVECTOR *destination,
	AN_CHUNKC_ENTRY const *group, AN_MODEL *model )
{
	AN_CHUNKC_SUBENTRY const *entry ;
	SVECTOR const *source ;
	int entryIndex, pointIndex, count ;

	if( group->subCount < 0 ||
	    ( group->subCount != 0 && group->subEntries == NULL ) ) return -1 ;
	count = 0 ;
	for( entryIndex = 0 ; entryIndex < group->subCount ; entryIndex++ ){
		entry = &group->subEntries[ entryIndex ] ;
		if( AN_IsJointDisabled( model, entry->jointId, 0 ) != 0 ) continue ;
		if( entry->pointCount < 0 ||
		    entry->pointCount > MGS00_ASH_MAX_SOURCE_VERTICES - count ||
		    ( entry->pointCount != 0 && entry->points == NULL ) ) return -1 ;
		count += entry->pointCount ;
	}
	count = 0 ;
	entry = group->subEntries ;
	for( entryIndex = 0 ; entryIndex < group->subCount ; entryIndex++, entry++ ){
		if( AN_IsJointDisabled( model, entry->jointId, 0 ) != 0 ) continue ;
		source = entry->points ;
		for( pointIndex = 0 ; pointIndex < entry->pointCount ; pointIndex++ ){
			*destination++ = *source++ ;
		}
		count += entry->pointCount ;
	}
	return count ;
}

static int ModelAshBuildParticles( GS_MESH_PART *part, DG_TEX *texture,
	int particleCount, MGS00_ASH_PARTICLE *particle,
	AN_CHUNKC_ENTRY const *group, FVECTOR const *reference,
	u_int color, AN_MODEL *model )
{
	MGS00_ASH_WORKSPACE workspace ;
	SVECTOR *source ;
	FVECTOR *vertex ;
	MGS00_ASH_ATTRIBUTE *attribute ;
	FVECTOR first, second, difference ;
	u_int firstRandom, secondRandom ;
	short u0, u1, v0, v1 ;
	int sourceCount, sourceIndex, i ;

	if( particleCount < 0 || particleCount > MGS00_ASH_MAX_GROUP_PARTICLES ) return -1 ;
	u0 = ( short )( int )( texture->u_offset * 4096.0F ) ;
	v0 = ( short )( int )( texture->v_offset * 4096.0F ) ;
	u1 = ( short )( int )( ( texture->u_offset + texture->u_scale ) *
		4096.0F ) ;
	v1 = ( short )( int )( ( texture->v_offset + texture->v_scale ) *
		4096.0F ) ;
	vertex = workspace.vertices ;
	attribute = workspace.attributes ;
	source = workspace.source ;
	sourceCount = ModelAshCopySourcePoints( source, group, model ) ;
	DBG_Printf( "%d\n", sourceCount ) ;
	if( sourceCount <= 0 ){
		DBG_Printf( "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n" ) ;
		return -1 ;
	}
	for( i = 0 ; i < particleCount ; i++ ){
		firstRandom = ash_random() ;
		secondRandom = ash_random() ;
		sourceIndex = ( int )( secondRandom >> 3 ) % sourceCount ;
		first.vx = ( float )source[ sourceIndex ].vx * 0.0625F ;
		first.vy = ( float )source[ sourceIndex ].vy * 0.0625F ;
		first.vz = ( float )source[ sourceIndex ].vz * 0.0625F ;
		first.vw = 1.0F ;
		sourceIndex = ( int )( ash_random() >> 5 ) % sourceCount ;
		second.vx = ( float )source[ sourceIndex ].vx * 0.0625F ;
		second.vy = ( float )source[ sourceIndex ].vy * 0.0625F ;
		second.vz = ( float )source[ sourceIndex ].vz * 0.0625F ;
		second.vw = 1.0F ;
		AN_VecLerp( ash_random_word_unit( firstRandom ), &vertex[ i ],
			&first, &second ) ;
		attribute[ i ].r = ( short )( color & 0xffU ) ;
		attribute[ i ].g = ( short )( color >> 8 & 0xffU ) ;
		attribute[ i ].b = ( short )( color >> 16 & 0xffU ) ;
		attribute[ i ].a = 0 ;
		attribute[ i ].u0 = u0 ; attribute[ i ].v0 = v0 ;
		attribute[ i ].q0 = 0x1000 ;
		attribute[ i ].adc0 = ( short )( u_short )0x8fff ;
		attribute[ i ].fade0 = 0 ; attribute[ i ].fade1 = 0 ;
		attribute[ i ].reserved14 = 0 ; attribute[ i ].reserved16 = 0 ;
		attribute[ i ].u1 = u1 ; attribute[ i ].v1 = v1 ;
		attribute[ i ].q1 = 0x1000 ; attribute[ i ].adc1 = 0x0fff ;
		memset( &particle[ i ].velocity, 0, sizeof( FVECTOR ) ) ;
		particle[ i ].flags = 0 ;
		difference.vx = vertex[ i ].vx - reference->vx ;
		difference.vy = vertex[ i ].vy - reference->vy ;
		difference.vz = vertex[ i ].vz - reference->vz ;
		difference.vw = vertex[ i ].vw - reference->vw ;
		particle[ i ].distanceSquared =
			difference.vx * difference.vx +
			difference.vy * difference.vy +
			difference.vz * difference.vz ;
		particle[ i ].windScale = ash_random_unit() * 0.007F + 0.001F ;
		particle[ i ].phase = 0 ;
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertex, 0x10,
		particleCount ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertex, 0x10,
		particleCount ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attribute, 0x20,
		particleCount ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 0x20,
		particleCount ) ;
	return 0 ;
}

static void ModelAshBuildMatrix( FMATRIX *destination,
	FMATRIX const *jointMatrix, FVECTOR const *boundOffset,
	FVECTOR const *camera )
{
	FVECTOR direction ;
	float lengthSquared, scale ;
	int lane ;

	for( lane = 0 ; lane < 4 ; lane++ ){
		destination->m[ 0 ][ lane ] = jointMatrix->m[ 0 ][ lane ] ;
		destination->m[ 1 ][ lane ] = jointMatrix->m[ 1 ][ lane ] ;
		destination->m[ 2 ][ lane ] = jointMatrix->m[ 2 ][ lane ] ;
		destination->m[ 3 ][ lane ] = jointMatrix->m[ 3 ][ lane ] -
			jointMatrix->m[ 0 ][ lane ] * boundOffset->vx -
			jointMatrix->m[ 1 ][ lane ] * boundOffset->vy -
			jointMatrix->m[ 2 ][ lane ] * boundOffset->vz ;
	}
	direction.vx = camera->vx - destination->m[ 3 ][ 0 ] ;
	direction.vy = camera->vy - destination->m[ 3 ][ 1 ] ;
	direction.vz = camera->vz - destination->m[ 3 ][ 2 ] ;
	direction.vw = camera->vw - destination->m[ 3 ][ 3 ] ;
	lengthSquared = direction.vx * direction.vx +
		direction.vy * direction.vy + direction.vz * direction.vz ;
	if( lengthSquared > MGS00_ASH_NORMAL_EPSILON ){
		scale = 1.0F / sqrtf( lengthSquared ) ;
		direction.vx *= scale ; direction.vy *= scale ;
		direction.vz *= scale ; direction.vw *= scale ;
	}
	destination->m[ 3 ][ 0 ] += direction.vx * 300.0F ;
	destination->m[ 3 ][ 1 ] += direction.vy * 300.0F ;
	destination->m[ 3 ][ 2 ] += direction.vz * 300.0F ;
	destination->m[ 3 ][ 3 ] += direction.vw * 300.0F ;
}

u_long MGS00_NewAshFire( FVECTOR const *position ) ;

static int ModelAshAdvanceForward( float radiusSquared,
	GS_MESH_PART **parts, int groupCount, int const *groupCounts,
	MGS00_ASH_PARTICLE *particle )
{
	GS_MESH_PART *part ;
	FVECTOR *vertex ;
	MGS00_ASH_ATTRIBUTE *currentAttribute, *previousAttribute ;
	FVECTOR spawnPosition ;
	int group, i, buffer, done, result ;

	result = 0 ;
	for( group = 0 ; group < groupCount ; group++ ){
		part = parts[ group ] ;
		buffer = 1 - ash_mesh_buffer( part ) ;
		ash_set_mesh_buffer( part, buffer ) ;
		vertex = part->vertexBuf[ buffer ] ;
		currentAttribute = ( MGS00_ASH_ATTRIBUTE * )part->attributeBuf[ buffer ] ;
		previousAttribute = ( MGS00_ASH_ATTRIBUTE * )
			part->attributeBuf[ 1 - buffer ] ;
		done = 0 ;
		for( i = 0 ; i < groupCounts[ group ] ; i++, particle++ ){
			if( particle->flags & 2U ){
				done++ ;
				continue ;
			}
			if( ( particle->flags & 1U ) == 0 ){
				if( !( particle->distanceSquared < radiusSquared ) ) continue ;
				particle->flags |= 1U ;
				ash_transform( &spawnPosition, &part->local, &vertex[ i ] ) ;
				if( ( i & 8 ) != 0 ) MGS00_NewAshFire( &spawnPosition ) ;
				continue ;
			}
			currentAttribute[ i ].fade0 =
				( short )( previousAttribute[ i ].fade0 + 15 ) ;
			currentAttribute[ i ].fade1 =
				( short )( previousAttribute[ i ].fade1 + 15 ) ;
			currentAttribute[ i ].a =
				( short )( previousAttribute[ i ].a + 16 ) ;
			if( previousAttribute[ i ].a == 128 ){
				currentAttribute[ i ].fade0 = previousAttribute[ i ].fade0 ;
				currentAttribute[ i ].fade1 = previousAttribute[ i ].fade1 ;
				currentAttribute[ i ].a = previousAttribute[ i ].a ;
				particle->flags |= 2U ;
			}
		}
		if( done != groupCounts[ group ] ) result-- ;
	}
	return result ;
}

static int ModelAshAdvanceReverse( float radiusSquared,
	GS_MESH_PART **parts, int groupCount, int const *groupCounts,
	MGS00_ASH_PARTICLE *particle, FMATRIX const *matrices )
{
	GS_MESH_PART *part ;
	FVECTOR wind, windStep ;
	FVECTOR *currentVertex, *previousVertex ;
	MGS00_ASH_ATTRIBUTE *currentAttribute, *previousAttribute ;
	int group, i, buffer, done, result ;

	MGS00_CopyWindVector( &wind ) ;
	result = 0 ;
	for( group = 0 ; group < groupCount ; group++ ){
		part = parts[ group ] ;
		buffer = 1 - ash_mesh_buffer( part ) ;
		ash_set_mesh_buffer( part, buffer ) ;
		currentVertex = part->vertexBuf[ buffer ] ;
		previousVertex = part->vertexBuf[ 1 - buffer ] ;
		currentAttribute = ( MGS00_ASH_ATTRIBUTE * )part->attributeBuf[ buffer ] ;
		previousAttribute = ( MGS00_ASH_ATTRIBUTE * )
			part->attributeBuf[ 1 - buffer ] ;
		ash_unit_matrix( &part->local ) ;
		done = 0 ;
		for( i = 0 ; i < groupCounts[ group ] ; i++, particle++ ){
			if( matrices == NULL ){
				currentVertex[ i ] = previousVertex[ i ] ;
			}else{
				particle->flags &= ~3U ;
				ash_transform( &currentVertex[ i ], &matrices[ group ],
					&currentVertex[ i ] ) ;
				particle->phase = 0 ;
			}
			if( particle->flags & 2U ){
				done++ ;
				continue ;
			}
			if( ( particle->flags & 1U ) == 0 ){
				if( !( radiusSquared > particle->distanceSquared ) ) continue ;
				particle->flags |= 1U ;
			}
			if( particle->phase == 0 ){
				currentAttribute[ i ].fade1 =
					( short )( previousAttribute[ i ].fade1 - 20 ) ;
				currentAttribute[ i ].fade0 =
					( short )( previousAttribute[ i ].fade0 - 20 ) ;
				if( previousAttribute[ i ].fade1 < 80 ){
					currentAttribute[ i ].fade1 = 80 ;
					currentAttribute[ i ].fade0 = 80 ;
					particle->phase++ ;
				}
			}else if( particle->phase == 1 ){
				currentVertex[ i ].vx = previousVertex[ i ].vx + particle->velocity.vx ;
				currentVertex[ i ].vy = previousVertex[ i ].vy + particle->velocity.vy ;
				currentVertex[ i ].vz = previousVertex[ i ].vz + particle->velocity.vz ;
				currentVertex[ i ].vw = previousVertex[ i ].vw + particle->velocity.vw ;
				windStep.vx = wind.vx * particle->windScale ;
				windStep.vy = wind.vy * particle->windScale ;
				windStep.vz = wind.vz * particle->windScale ;
				windStep.vw = wind.vw * particle->windScale ;
				particle->velocity.vx += windStep.vx ;
				particle->velocity.vy += windStep.vy ;
				particle->velocity.vz += windStep.vz ;
				particle->velocity.vw += windStep.vw ;
				particle->velocity.vy -= 4.0F ;
				currentAttribute[ i ].a =
					( short )( previousAttribute[ i ].a - 2 ) ;
				if( currentAttribute[ i ].a <= 0 ){
					currentAttribute[ i ].a = 0 ;
					particle->flags |= 2U ;
				}
			}
		}
		if( done != groupCounts[ group ] ) result-- ;
	}
	return result ;
}

static int ModelAshGroupIsActive( AN_CHUNKC_ENTRY const *group,
	AN_MODEL *model )
{
	int i ;

	for( i = 0 ; i < group->subCount ; i++ ){
		if( AN_IsJointDisabled( model, group->subEntries[ i ].jointId, 0 ) == 0 ){
			return 1 ;
		}
	}
	return 0 ;
}

static int ModelAshJointIndex( AN_MODEL const *model, int sourceIndex )
{
	return MGS00_AttachModelResolveJoint( model, sourceIndex ) ;
}

static int ModelAshInit( MGS00_MODEL_ASH *work, AN_MODEL *model,
	u_int modelId, u_int textureId, u_int color )
{
	AN_CHUNKC_ENTRY const *group, *groups ;
	AN_CHUNKC_SUBENTRY *entry ;
	AN_SKELETON *skeleton ;
	DG_TEX *texture ;
	FVECTOR reference = { 0.0F, 1000.0F, 0.0F, 1.0F } ;
	float volume ;
	int sourceIndex, entryIndex, activeIndex, count, totalCount, jointIndex ;

	work->parts = NULL ; work->groupVectors = NULL ;
	work->groupCounts = NULL ; work->particles = NULL ;
	work->state = 0 ; work->model = model ; work->frame = 0 ;
	work->radius = 0.0F ; work->activeGroupMask = 0 ;
	if( model == NULL ) return -1 ;
	work->definition = AN_GetMdcDefinition(
		FS_RESID_KEY( FS_RESID_MODEL_A, modelId ) );
	if( work->definition == NULL ) return -1 ;
	work->source = DG_GetVertexGroups( modelId ) ;
	if( work->source == NULL || ( work->source->flags & 1U ) == 0 ){
		return -1 ;
	}
	work->groupCount = 0 ;
	groups = work->source->groups ;
	for( sourceIndex = 0 ; sourceIndex < work->source->count ; sourceIndex++ ){
		if( ModelAshGroupIsActive( &groups[ sourceIndex ], model ) ){
			jointIndex = ModelAshJointIndex( model,
				groups[ sourceIndex ].jointId ) ;
			if( GS_Environment( "GS_TRACE_ATTACH" ) != NULL )
				fprintf( stderr, "[ash-effect-joint] frame=%u model=%p source=%d live=%d matrices=%d\n",
					ACT_FrameCount, ( void * )model,
					groups[ sourceIndex ].jointId,
					jointIndex, model->matrixCount ) ;
			if( jointIndex < 0 ) return -1 ;
			work->groupCount++ ;
		}
	}
	work->groupCounts = ( int * )MEM_Alloc( work->groupCount * sizeof( int ),
		2, 0x10 ) ;
	if( work->groupCounts == NULL ) return -1 ;
	work->parts = ( GS_MESH_PART ** )MEM_Alloc(
		work->groupCount * sizeof( GS_MESH_PART * ), 2, 0x10 ) ;
	if( work->parts == NULL ) return -1 ;
	memset( work->parts, 0, work->groupCount * sizeof( *work->parts ) ) ;
	work->groupVectors = ( FVECTOR * )MEM_Alloc(
		work->groupCount * sizeof( FVECTOR ), 2, 0x10 ) ;
	if( work->groupVectors == NULL ) return -1 ;
	activeIndex = -1 ; totalCount = 0 ;
	skeleton = work->definition->skeleton ;
	for( sourceIndex = 0 ; sourceIndex < work->source->count ; sourceIndex++ ){
		group = &groups[ sourceIndex ] ;
		if( !ModelAshGroupIsActive( group, model ) ) continue ;
		activeIndex++ ;
		work->activeGroupMask |= 1U << ( sourceIndex & 0x1f ) ;
		volume = ( skeleton[ group->jointId ].boundMin.vx -
			skeleton[ group->jointId ].boundMax.vx ) *
			( skeleton[ group->jointId ].boundMin.vy -
			skeleton[ group->jointId ].boundMax.vy ) *
			( skeleton[ group->jointId ].boundMin.vz -
			skeleton[ group->jointId ].boundMax.vz ) ;
		count = ( int )( volume * 3.3333333e-7F + 1.0F ) ;
		work->groupCounts[ activeIndex ] = count ;
		totalCount += count ;
		work->parts[ activeIndex ] = NULL ;
	}
	work->particleCount = totalCount ;
	work->particles = ( MGS00_ASH_PARTICLE * )MEM_Alloc(
		totalCount * sizeof( MGS00_ASH_PARTICLE ), 2, 0x10 ) ;
	if( work->particles == NULL ) return -1 ;
	texture = DG_GetTexture( textureId ) ;
	activeIndex = -1 ;
	totalCount = 0 ;
	for( sourceIndex = 0 ; sourceIndex < work->source->count ; sourceIndex++ ){
		group = &groups[ sourceIndex ] ;
		entry = group->subEntries ;
		for( entryIndex = 0 ; entryIndex < group->subCount ; entryIndex++, entry++ ){
			if( AN_IsJointDisabled( model, entry->jointId, 0 ) == 0 ) break ;
		}
		if( entryIndex == group->subCount ) continue ;
		activeIndex++ ;
		if( group->pointCount > MGS00_ASH_MAX_SOURCE_VERTICES ||
			work->groupCounts[ activeIndex ] > MGS00_ASH_MAX_GROUP_PARTICLES ){
			DBG_Printf( AshGroupError ) ;
			return -1 ;
		}
		work->parts[ activeIndex ] = GS_CreateMeshPartSimple( 0x000a0004U,
			work->groupCounts[ activeIndex ] ) ;
		if( work->parts[ activeIndex ] != NULL ){
			TEX_AcquireTexturePage( work->parts[ activeIndex ], 0 ) ;
		}
		if( work->parts[ activeIndex ] == NULL ) return -1 ;
		TEX_BindMeshTexture( work->parts[ activeIndex ], texture ) ;
		work->parts[ activeIndex ]->texture.alpha.data = 0x0000008000000044ULL ;
		if( ModelAshBuildParticles( work->parts[ activeIndex ], texture,
			work->groupCounts[ activeIndex ], work->particles + totalCount,
			group, &reference, color, model ) < 0 ) return -1 ;
		totalCount += work->groupCounts[ activeIndex ] ;
	}
	SD_Play3DObject( 0x000e10f4U, NULL, NULL,
		( FVECTOR * )( void * )model->local.m[ 3 ], NULL ) ;
	return 0 ;
}

static void ModelAshAct( void *actorContext )
{
	MGS00_MODEL_ASH *work = actorContext ;

	AN_CHUNKC_ENTRY const *group, *groups ;
	FMATRIX *matrices, *matrix ;
	FVECTOR camera ;
	float *cameraMatrix ;
	int sourceIndex, activeIndex, result, jointIndex ;

	if( GS_Environment( "GS_TRACE_PAIR" ) != NULL && ACT_FrameCount % 60 == 0 )
		fprintf( stderr, "[model-ash] frame=%u actor=%x state=%d radius=%g groups=%d\n",
			ACT_FrameCount, ( u_int )work->actor.handle, work->state,
			work->radius, work->groupCount ) ;
	matrices = ( FMATRIX * )MGS00_ASH_ALLOCA(
		( size_t )work->model->matrixCount * sizeof( FMATRIX ) ) ;
	groups = work->source->groups ;
	cameraMatrix = CAM_GetMatrixPtr() ;
	camera.vx = cameraMatrix[ 12 ] ; camera.vy = cameraMatrix[ 13 ] ;
	camera.vz = cameraMatrix[ 14 ] ; camera.vw = cameraMatrix[ 15 ] ;
	if( work->state == 0 ){
		activeIndex = 0 ;
		for( sourceIndex = 0 ; sourceIndex < work->source->count ; sourceIndex++ ){
			if( ( work->activeGroupMask &
				( 1U << ( sourceIndex & 0x1f ) ) ) == 0 ) continue ;
			group = &groups[ sourceIndex ] ;
			jointIndex = ModelAshJointIndex( work->model, group->jointId ) ;
			if( jointIndex < 0 ){
				ACT_SignalParent( work->actor.handle, 0, ACT_SignalNumber( 0 ) ) ;
				ACT_DestroyNode( &work->actor ) ;
				return ;
			}
			ModelAshBuildMatrix( &work->parts[ activeIndex ]->local,
				&work->model->worldMats[ jointIndex ],
				&work->definition->skeleton[ group->jointId ].boundOffset,
				&camera ) ;
			activeIndex++ ;
		}
		work->radius += 100.0F ;
		result = ModelAshAdvanceForward( work->radius * work->radius,
			work->parts, work->groupCount, work->groupCounts,
			work->particles ) ;
		work->frame++ ;
		if( result != 0 ) return ;
		work->frame = 0 ; work->radius = 0.0F ; work->state++ ;
		work->model->createFlags |= DG_EVMOBJ_INVISIBLE ;
		return ;
	}
	if( work->state == 1 ){
		matrix = matrices ;
		for( sourceIndex = 0 ; sourceIndex < work->source->count ; sourceIndex++ ){
			if( ( work->activeGroupMask &
				( 1U << ( sourceIndex & 0x1f ) ) ) == 0 ) continue ;
			group = &groups[ sourceIndex ] ;
			jointIndex = ModelAshJointIndex( work->model, group->jointId ) ;
			if( jointIndex < 0 ){
				ACT_SignalParent( work->actor.handle, 0, ACT_SignalNumber( 0 ) ) ;
				ACT_DestroyNode( &work->actor ) ;
				return ;
			}
			ModelAshBuildMatrix( matrix++,
				&work->model->worldMats[ jointIndex ],
				&work->definition->skeleton[ group->jointId ].boundOffset,
				&camera ) ;
		}
		ModelAshAdvanceReverse( work->radius * work->radius,
			work->parts, work->groupCount, work->groupCounts,
			work->particles, matrices ) ;
		work->state++ ;
		return ;
	}
	if( work->state == 2 ){
		result = ModelAshAdvanceReverse( work->radius * work->radius,
			work->parts, work->groupCount, work->groupCounts,
			work->particles, NULL ) ;
		work->radius += 50.0F ;
		if( result != 0 ) return ;
		work->frame = 0 ; work->state++ ;
		return ;
	}
	ACT_SignalParent( work->actor.handle, 0, ACT_SignalNumber( 0 ) ) ;
	ACT_DestroyNode( &work->actor ) ;
}

static void ModelAshRelease( MGS00_MODEL_ASH *work )
{
	int i ;

	if( work->parts != NULL ){
		for( i = 0 ; i < work->groupCount ; i++ ){
			if( work->parts[ i ] != NULL ){
				TEX_ReleaseTexturePage( work->parts[ i ] ) ;
				GS_FreeMeshPart( work->parts[ i ] ) ;
			}
		}
		MEM_Free( work->parts ) ;
	}
	if( work->particles != NULL ) MEM_Free( work->particles ) ;
	if( work->groupVectors != NULL ) MEM_Free( work->groupVectors ) ;
	if( work->groupCounts != NULL ) MEM_Free( work->groupCounts ) ;
}

static void ModelAshDie( void *actorContext, u_long flags )
{
	MGS00_MODEL_ASH *work = actorContext ;

	work->actor.vtable = &ModelAshVtable ;
	ModelAshRelease( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

u_long MGS00_NewModelAsh( AN_MODEL *model, u_int modelId,
	u_int textureId, u_int color )
{
	MGS00_MODEL_ASH *work ;
	u_long handle ;

	work = ( MGS00_MODEL_ASH * )MEM_Alloc( sizeof( *work ), 2, 0x10 ) ;
	if( work != NULL ){
		ModelAshConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 6, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	if( ModelAshInit( work, model, modelId, textureId, color ) < 0 ){
		if( GS_Environment( "GS_TRACE_PAIR" ) != NULL )
			fprintf( stderr, "[model-ash-failed] frame=%u model=%p resource=%x\n",
				ACT_FrameCount, ( void * )model, modelId ) ;
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	return handle ;
}

u_long MGS00_NewPlayerModelAsh( void )
{
	return MGS00_NewModelAsh( MGS00_PlayerBody,
		STR_Strcode( ( u_char const * )"test" ),
		STR_Strcode( ( u_char const * )"ash01_alp" ),
		MGS00_PLAYER_ASH_COLOR ) ;
}

static float AshFireSin( float angle )
{
	static float const coefficient[ 5 ] = {
		1.0F, -0.16666657F, 0.0083330255F,
		-0.00019807414F, 2.601887e-6F
	} ;
	union { float value ; u_int word ; } absolute ;
	float squared, cubed, fifth, seventh, ninth ;

	while( angle > MGS00_ASH_PI ) angle -= MGS00_ASH_TWO_PI ;
	absolute.value = angle ; absolute.word &= 0x7fffffffU ;
	if( absolute.word > MGS00_ASH_HALF_PI_BITS ){
		if( angle < 0.0F ) angle = absolute.value - MGS00_ASH_PI ;
		else angle = MGS00_ASH_PI - angle ;
	}
	squared = angle * angle ; cubed = angle * squared ;
	fifth = cubed * squared ; seventh = fifth * squared ;
	ninth = seventh * squared ;
	return angle * coefficient[ 0 ] + cubed * coefficient[ 1 ] +
		fifth * coefficient[ 2 ] + seventh * coefficient[ 3 ] +
		ninth * coefficient[ 4 ] ;
}

static void AshFireBuildVertices( float scale, FVECTOR *vertex,
	MGS00_ASH_FIRE_ATTRIBUTE *attribute, MGS00_ASH_FIRE_CONFIG *config,
	FVECTOR const *position, int life )
{
	FVECTOR wind, windOffset, current, previous, normal ;
	MGS00_ASH_FIRE_CONFIG *currentConfig ;
	float lifeRate, phase, angleX, angleZ, fade, nextPhase ;
	int alpha, group, step, output ;

	lifeRate = ( float )life / 40.0F ;
	alpha = ( int )( lifeRate * 128.0F ) ;
	MGS00_CopyWindVector( &wind ) ;
	wind.vx *= scale ; wind.vy *= scale ;
	wind.vz *= scale ; wind.vw *= scale ;
	output = 0 ;
	for( group = 0 ; group < MGS00_ASH_FIRE_CONFIG_COUNT ; group++ ){
		currentConfig = &config[ group ] ;
		currentConfig->phase += currentConfig->speed ;
		phase = currentConfig->phase ;
		angleX = currentConfig->stepX * phase +
			( lifeRate + lifeRate ) * MGS00_ASH_PI ;
		angleZ = currentConfig->stepZ * phase +
			( lifeRate + lifeRate ) * MGS00_ASH_PI ;
		fade = 1.0F - phase * currentConfig->inverseLife ;
		current.vx = fade * currentConfig->amplitudeX * AshFireSin( angleX ) ;
		current.vy = phase ;
		current.vz = fade * currentConfig->amplitudeZ * AshFireSin( angleZ ) ;
		current.vw = 1.0F ;
		windOffset.vx = wind.vx * ( phase * currentConfig->inverseLife ) ;
		windOffset.vy = wind.vy * ( phase * currentConfig->inverseLife ) ;
		windOffset.vz = wind.vz * ( phase * currentConfig->inverseLife ) ;
		windOffset.vw = wind.vw * ( phase * currentConfig->inverseLife ) ;
		current.vx += windOffset.vx ; current.vy += windOffset.vy ;
		current.vz += windOffset.vz ; current.vw += windOffset.vw ;
		vertex[ output++ ] = current ; vertex[ output++ ] = current ;
		previous = current ;
		nextPhase = phase * currentConfig->damping ;
		angleX *= currentConfig->damping ;
		angleZ *= currentConfig->damping ;
		for( step = 0 ; step < 4 ; step++ ){
			fade = 1.0F - nextPhase * currentConfig->inverseLife ;
			current.vx = fade * currentConfig->amplitudeX * AshFireSin( angleX ) ;
			current.vy = nextPhase ;
			current.vz = fade * currentConfig->amplitudeZ * AshFireSin( angleZ ) ;
			current.vw = previous.vw ;
			windOffset.vx = wind.vx * ( nextPhase * currentConfig->inverseLife ) ;
			windOffset.vy = wind.vy * ( nextPhase * currentConfig->inverseLife ) ;
			windOffset.vz = wind.vz * ( nextPhase * currentConfig->inverseLife ) ;
			windOffset.vw = wind.vw * ( nextPhase * currentConfig->inverseLife ) ;
			current.vx += windOffset.vx ; current.vy += windOffset.vy ;
			current.vz += windOffset.vz ; current.vw += windOffset.vw ;
			CAM_ComputeFacingNormal( 40.0F, &normal, &current, &previous ) ;
			normal.vw = 0.0F ;
			vertex[ output ].vx = current.vx + normal.vx ;
			vertex[ output ].vy = current.vy + normal.vy ;
			vertex[ output ].vz = current.vz + normal.vz ;
			vertex[ output ].vw = current.vw + normal.vw ;
			attribute[ output ].a = ( short )alpha ;
			output++ ;
			vertex[ output ].vx = current.vx - normal.vx ;
			vertex[ output ].vy = current.vy - normal.vy ;
			vertex[ output ].vz = current.vz - normal.vz ;
			vertex[ output ].vw = current.vw - normal.vw ;
			attribute[ output ].a = ( short )alpha ;
			output++ ;
			previous = current ;
			nextPhase *= currentConfig->damping ;
			angleX *= currentConfig->damping ;
			angleZ *= currentConfig->damping ;
		}
	}
	( void )position ;
}

static void AshFireBuildMesh( GS_MESH_PART *part, DG_TEX *texture,
	u_int color )
{
	FVECTOR vertex[ MGS00_ASH_FIRE_VERTEX_COUNT ] ;
	MGS00_ASH_FIRE_ATTRIBUTE attribute[ MGS00_ASH_FIRE_VERTEX_COUNT ] ;
	short u[ 2 ], v ;
	int group, i, index ;

	u[ 0 ] = ( short )( int )( texture->u_offset * 4096.0F ) ;
	u[ 1 ] = ( short )( int )( ( texture->u_offset + texture->u_scale ) *
		4096.0F ) ;
	index = 0 ;
	for( group = 0 ; group < MGS00_ASH_FIRE_CONFIG_COUNT ; group++ ){
		for( i = 0 ; i < MGS00_ASH_FIRE_VERTICES_PER_CONFIG ; i++, index++ ){
			memset( &vertex[ index ], 0, sizeof( FVECTOR ) ) ;
			attribute[ index ].r = ( short )( color & 0xffU ) ;
			attribute[ index ].g = ( short )( color >> 8 & 0xffU ) ;
			attribute[ index ].b = ( short )( color >> 16 & 0xffU ) ;
			attribute[ index ].a = ( short )( color >> 24 & 0xffU ) ;
			attribute[ index ].adc = i < 2 ?
				( short )( u_short )0x8fff : 0x0fff ;
			attribute[ index ].q = 0x1000 ;
			attribute[ index ].u = u[ i & 1 ] ;
			v = ( short )( int )( ( ( float )( i / 2 ) * 0.25F *
				texture->v_scale + texture->v_offset ) * 4096.0F ) ;
			attribute[ index ].v = v ;
		}
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertex, 0x10,
		MGS00_ASH_FIRE_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertex, 0x10,
		MGS00_ASH_FIRE_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attribute, 0x10,
		MGS00_ASH_FIRE_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 0x10,
		MGS00_ASH_FIRE_VERTEX_COUNT ) ;
}

static int AshFireInit( MGS00_ASH_FIRE *work,
	FVECTOR const *position )
{
	MGS00_ASH_FIRE_CONFIG *config ;
	DG_TEX *texture ;
	int i ;

	texture = DG_GetTexture( STR_Strcode(
		( u_char const * )"fire01_alp_rep" ) ) ;
	work->part = GS_CreateMeshPartSimple( 0x400b0002U,
		MGS00_ASH_FIRE_VERTEX_COUNT ) ;
	if( work->part != NULL ) TEX_AcquireTexturePage( work->part, 0 ) ;
	if( work->part == NULL ) return -1 ;
	work->part->local.m[ 3 ][ 0 ] = position->vx ;
	work->part->local.m[ 3 ][ 1 ] = position->vy ;
	work->part->local.m[ 3 ][ 2 ] = position->vz ;
	work->part->local.m[ 3 ][ 3 ] = position->vw ;
	TEX_BindMeshTexture( work->part, texture ) ;
	work->part->texture.alpha.data = 0x0000008000000048ULL ;
	AshFireBuildMesh( work->part, texture, 0x0020b4a0U ) ;
	work->life = MGS00_ASH_FIRE_LIFE ;
	work->scale = ash_random_unit() + 0.5F ;
	work->position = *position ;
	for( i = 0 ; i < MGS00_ASH_FIRE_CONFIG_COUNT ; i++ ){
		config = &work->config[ i ] ;
		config->phase = 0.0F ;
		config->speed = ash_random_unit() * 20.0F + 2.0F ;
		config->damping = 0.95F ;
		config->inverseLife = 1.0F / ( config->speed * 40.0F ) ;
		config->stepX = MGS00_ASH_TWO_PI /
			( ash_random_unit() * 200.0F + 200.0F ) ;
		config->stepZ = MGS00_ASH_TWO_PI /
			( ash_random_unit() * 200.0F + 200.0F ) ;
		config->amplitudeX = ash_random_signed() * 150.0F ;
		config->amplitudeZ = ash_random_signed() * 150.0F ;
	}
	return 0 ;
}

static void AshFireAct( void *actorContext )
{
	MGS00_ASH_FIRE *work = actorContext ;

	int buffer ;

	buffer = 1 - ash_mesh_buffer( work->part ) ;
	ash_set_mesh_buffer( work->part, buffer ) ;
	AshFireBuildVertices( work->scale,
		work->part->vertexBuf[ buffer ],
		( MGS00_ASH_FIRE_ATTRIBUTE * )work->part->attributeBuf[ buffer ],
		work->config, &work->position, work->life ) ;
	work->life-- ;
	if( work->life < 0 ){
		work->part->flags |= DG_PRIM2_INVISIBLE ;
		ACT_DestroyNode( &work->actor ) ;
	}
}

static void AshFireRelease( MGS00_ASH_FIRE *work )
{
	if( work->part != NULL ){
		TEX_ReleaseTexturePage( work->part ) ;
		GS_FreeMeshPart( work->part ) ;
	}
}

static void AshFireDie( void *actorContext, u_long flags )
{
	MGS00_ASH_FIRE *work = actorContext ;

	work->actor.vtable = &AshFireVtable ;
	AshFireRelease( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

u_long MGS00_NewAshFire( FVECTOR const *position )
{
	MGS00_ASH_FIRE *work ;
	u_long handle ;

	work = ( MGS00_ASH_FIRE * )MEM_Alloc( sizeof( *work ), 2, 0x10 ) ;
	if( work != NULL ){
		ACT_InitNodeBase( &work->actor ) ; work->actor.vtable = &AshFireVtable ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	if( AshFireInit( work, position ) < 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	return handle ;
}
