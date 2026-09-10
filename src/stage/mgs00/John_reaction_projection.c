#include "John_reaction_projection.h"
#include "stage_math.h"
#include "frame_feedback_ash.h"
#include "character_common.h"
#include "wind_manager.h"
#include "../../game/camera.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libsnd/libsnd.h"

#include <string.h>

#define MGS00_REACTION_PROJECTION_HEAP		2
#define MGS00_REACTION_PROJECTION_ALIGN		16
#define MGS00_REACTION_PROJECTION_KIND		6
#define MGS00_REACTION_PROJECTION_PRIORITY	128
#define MGS00_REACTION_MESH_FLAGS		0x000a0004U
#define MGS00_REACTION_TEXTURE_PAGE		0
#define MGS00_REACTION_TIME_STEP		50.0F
#define MGS00_REACTION_START_RANGE		100.0F
#define MGS00_REACTION_WIND_SCALE		300.0F
#define MGS00_REACTION_VERTICAL_DECAY		2.0F
#define MGS00_REACTION_POINT_SCALE		4096.0F
#define MGS00_REACTION_VERTEX_STEP		15
#define MGS00_REACTION_VERTEX_FLOOR		80
#define MGS00_REACTION_VERTEX_CEILING		128
#define MGS00_REACTION_VERTEX_DECAY		20
#define MGS00_REACTION_POINT_DECAY		2
#define MGS00_REACTION_RANDOM_SCALE		0.009F
#define MGS00_REACTION_RANDOM_BIAS		0.001f
#define MGS00_REACTION_POINT_ACTIVE		0x00000001U
#define MGS00_REACTION_POINT_DONE		0x00000002U
#define MGS00_REACTION_MESH_HIDE_FLAGS		0x00000300U
#define MGS00_REACTION_TEXTURE_ALPHA		0x0000008000000044ULL

typedef struct _MGS00_REACTION_PROJECTION_RECORD {
	FVECTOR		impulse ;
	u_int		flags ;
	float		sourceW ;
	float		windScale ;
	u_int		reserved1c ;
} MGS00_REACTION_PROJECTION_RECORD ;

typedef struct _MGS00_REACTION_PROJECTION_ATTRIBUTE {
	short		r, g, b, a ;
	short		u0, v0, q0, adc0 ;
	short		reserved10, reserved12, reserved14, reserved16 ;
	short		u1, v1, q1, adc1 ;
} MGS00_REACTION_PROJECTION_ATTRIBUTE ;

typedef struct _MGS00_REACTION_PROJECTION_WORK {
	ACT_NODE	actor ;
	AN_MODEL	*model ;
	AN_CHUNKC_HEADER const	*pointFile ;
	AN_MDC_DEF const	*projectionFile ;
	GS_MESH_PART	*part ;
	MGS00_REACTION_PROJECTION_RECORD	*record ;
	u_char		reserved54[ 4 ] ;
	int		count ;
	int		state ;
	int		frame ;
	float		time ;
	u_char		reserved68[ 8 ] ;
} MGS00_REACTION_PROJECTION_WORK ;

typedef char mgs00_reaction_projection_record_size_check[
	sizeof( MGS00_REACTION_PROJECTION_RECORD ) == 0x20 ? 1 : -1 ] ;
typedef char mgs00_reaction_projection_attribute_size_check[
	sizeof( MGS00_REACTION_PROJECTION_ATTRIBUTE ) == 0x20 ? 1 : -1 ] ;
typedef char mgs00_reaction_projection_work_size_check[
	sizeof( MGS00_REACTION_PROJECTION_WORK ) == 0x30 + 16 * sizeof( void * ) ? 1 : -1 ] ;

static void ReactionProjectionAct( void *object ) ;
static void ReactionProjectionDie( void *object,
	u_long flags ) ;
static void ReactionProjectionConstruct( MGS00_REACTION_PROJECTION_WORK *work )
	__attribute__(( used )) ;

static ACT_VTABLE const ReactionProjectionVtable = {
	.destroy = ReactionProjectionDie,
	.update = ReactionProjectionAct
} ;

static u_int reaction_projection_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1U ;
	return random_seed ;
}

static float reaction_projection_random_unit( void )
{
	union { u_int word ; float value ; } random ;

	random.word = ( reaction_projection_random() &
		MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static void reaction_projection_transform( FVECTOR *destination,
	FMATRIX const *matrix, FVECTOR const *source )
{
	FVECTOR input = *source ;

	destination->vx = matrix->m[ 0 ][ 0 ] * input.vx +
		matrix->m[ 1 ][ 0 ] * input.vy +
		matrix->m[ 2 ][ 0 ] * input.vz + matrix->m[ 3 ][ 0 ] * input.vw ;
	destination->vy = matrix->m[ 0 ][ 1 ] * input.vx +
		matrix->m[ 1 ][ 1 ] * input.vy +
		matrix->m[ 2 ][ 1 ] * input.vz + matrix->m[ 3 ][ 1 ] * input.vw ;
	destination->vz = matrix->m[ 0 ][ 2 ] * input.vx +
		matrix->m[ 1 ][ 2 ] * input.vy +
		matrix->m[ 2 ][ 2 ] * input.vz + matrix->m[ 3 ][ 2 ] * input.vw ;
		destination->vw = matrix->m[ 0 ][ 3 ] * input.vx +
		matrix->m[ 1 ][ 3 ] * input.vy +
		matrix->m[ 2 ][ 3 ] * input.vz + matrix->m[ 3 ][ 3 ] * input.vw ;
}

static int ReactionProjectionAdvanceWind( GS_MESH_PART *part, int count,
	MGS00_REACTION_PROJECTION_RECORD *record, float rangeSquared,
	FMATRIX const *matrix )
{
	FVECTOR *current ;
	FVECTOR *previous ;
	MGS00_REACTION_PROJECTION_ATTRIBUTE *currentAttribute ;
	MGS00_REACTION_PROJECTION_ATTRIBUTE *previousAttribute ;
	FVECTOR wind ;
	int buffer, i, completed ;

	MGS00_CopyWindVector( &wind ) ;
	memset( &part->local, 0, sizeof( part->local ) ) ;
	part->local.m[ 0 ][ 0 ] = 1.0F ;
	part->local.m[ 1 ][ 1 ] = 1.0F ;
	part->local.m[ 2 ][ 2 ] = 1.0F ;
	part->local.m[ 3 ][ 3 ] = 1.0F ;
	buffer = 1 - ( int )part->bufferClock ;
	part->bufferClock = ( u_int )buffer ;
	current = part->vertexBuf[ buffer ] ;
	previous = part->vertexBuf[ 1 - buffer ] ;
	currentAttribute = ( MGS00_REACTION_PROJECTION_ATTRIBUTE * )
		part->attributeBuf[ buffer ] ;
	previousAttribute = ( MGS00_REACTION_PROJECTION_ATTRIBUTE * )
		part->attributeBuf[ 1 - buffer ] ;
	completed = 0 ;
	for( i = 0 ; i < count ; i++, current++, previous++,
		currentAttribute++, previousAttribute++, record++ ){
		if( matrix != NULL ){
			record->flags &= ~3U ;
			reaction_projection_transform( current, matrix, current ) ;
		}else *current = *previous ;
		if( record->flags & MGS00_REACTION_POINT_DONE ){
			completed++ ;
			continue ;
		}
		if( record->flags & MGS00_REACTION_POINT_ACTIVE ){
			if( record->reserved1c == 0 ){
			currentAttribute->reserved10 = ( short )( previousAttribute->reserved10 -
				MGS00_REACTION_VERTEX_DECAY ) ;
			currentAttribute->reserved12 = ( short )( previousAttribute->reserved12 -
				MGS00_REACTION_VERTEX_DECAY ) ;
			if( previousAttribute->reserved12 < MGS00_REACTION_VERTEX_FLOOR ){
				currentAttribute->reserved10 = MGS00_REACTION_VERTEX_FLOOR ;
				currentAttribute->reserved12 = MGS00_REACTION_VERTEX_FLOOR ;
				record->reserved1c++ ;
				completed++ ;
			}
			}else if( record->reserved1c == 1 ){
			current->vx = previous->vx + record->impulse.vx ;
			current->vy = previous->vy + record->impulse.vy ;
			current->vz = previous->vz + record->impulse.vz ;
			current->vw = previous->vw + record->impulse.vw ;
			record->impulse.vx += wind.vx * record->windScale ;
			record->impulse.vy += wind.vy * record->windScale ;
			record->impulse.vz += wind.vz * record->windScale ;
			record->impulse.vw += wind.vw * record->windScale ;
			record->impulse.vy -= MGS00_REACTION_VERTICAL_DECAY ;
			currentAttribute->a = ( short )( previousAttribute->a -
				MGS00_REACTION_POINT_DECAY ) ;
			if( currentAttribute->a <= 0 ){
				currentAttribute->a = 0 ;
				record->flags |= MGS00_REACTION_POINT_DONE ;
				completed++ ;
			}else{
				completed++ ;
			}
		}
		}else if( record->sourceW < rangeSquared ){
			record->flags |= MGS00_REACTION_POINT_ACTIVE ;
			completed++ ;
		}
	}
	return completed == count ? 0 : -1 ;
}

static int ReactionProjectionAdvanceFade( GS_MESH_PART *part, int count,
	MGS00_REACTION_PROJECTION_RECORD *record, float rangeSquared )

{
	FVECTOR *current ;
	FVECTOR *previous ;
	MGS00_REACTION_PROJECTION_ATTRIBUTE *currentAttribute ;
	MGS00_REACTION_PROJECTION_ATTRIBUTE *previousAttribute ;
	FVECTOR world ;
	int buffer, i, done ;

	buffer = 1 - ( int )part->bufferClock ;
	part->bufferClock = ( u_int )buffer ;
	current = part->vertexBuf[ buffer ] ;
	previous = part->vertexBuf[ 1 - buffer ] ;
	currentAttribute = ( MGS00_REACTION_PROJECTION_ATTRIBUTE * )part->attributeBuf[ buffer ] ;
	previousAttribute = ( MGS00_REACTION_PROJECTION_ATTRIBUTE * )part->attributeBuf[ 1 - buffer ] ;
	done = 0 ;
	for( i = 0 ; i < count ; i++, current++, previous++,
		currentAttribute++, previousAttribute++, record++ ){
		if( record->flags & MGS00_REACTION_POINT_DONE ){
			done++ ;
			continue ;
		}
		if( record->flags & MGS00_REACTION_POINT_ACTIVE ){
			currentAttribute->reserved10 = ( short )( previousAttribute->reserved10 +
				MGS00_REACTION_VERTEX_STEP ) ;
			currentAttribute->reserved12 = ( short )( previousAttribute->reserved12 +
				MGS00_REACTION_VERTEX_STEP ) ;
			currentAttribute->a = ( short )( previousAttribute->a + 16 ) ;
			if( previousAttribute->a == MGS00_REACTION_VERTEX_CEILING ){
				currentAttribute->reserved10 = previousAttribute->reserved10 ;
				currentAttribute->reserved12 = previousAttribute->reserved12 ;
				currentAttribute->a = previousAttribute->a ;
				record->flags |= MGS00_REACTION_POINT_DONE ;
				done++ ;
			}
		}else{
			if( record->sourceW < rangeSquared ){
				record->flags |= MGS00_REACTION_POINT_ACTIVE ;
				reaction_projection_transform( &world, &part->local, current ) ;
				if( ( i & 0x10 ) != 0 ) MGS00_NewAshFire( &world ) ;
			}
		}
	}
	return done == count ? 0 : -1 ;
}

static void ReactionProjectionBuildMatrix( FMATRIX *matrix,
	FVECTOR const *from, FVECTOR const *to )
{
	FVECTOR direction ;
	float lengthSquared, inverse ;

	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ; matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ; matrix->m[ 3 ][ 3 ] = 1.0F ;
	direction.vx = to->vx - from->vx ; direction.vy = to->vy - from->vy ;
	direction.vz = to->vz - from->vz ; direction.vw = to->vw - from->vw ;
	lengthSquared = direction.vx * direction.vx + direction.vy * direction.vy +
		direction.vz * direction.vz ;
	if( 1.0e-12F < lengthSquared ){
		inverse = 1.0F / MGS00_MathSqrtf( lengthSquared ) ;
		direction.vx *= inverse ; direction.vy *= inverse ;
		direction.vz *= inverse ; direction.vw *= inverse ;
	}
	matrix->m[ 3 ][ 0 ] += direction.vx * MGS00_REACTION_WIND_SCALE ;
	matrix->m[ 3 ][ 1 ] += direction.vy * MGS00_REACTION_WIND_SCALE ;
	matrix->m[ 3 ][ 2 ] += direction.vz * MGS00_REACTION_WIND_SCALE ;
	matrix->m[ 3 ][ 3 ] += direction.vw * MGS00_REACTION_WIND_SCALE ;
}

static void ReactionProjectionAct( void *object )

{
	MGS00_REACTION_PROJECTION_WORK *work = object ;

	FMATRIX camera, matrix ;
	AN_MODEL *model ;
	int result ;

	camera = *( FMATRIX const * )CAM_GetMatrixPtr() ;
	model = work->model ;
	if( work->state == 0 ){
		ReactionProjectionBuildMatrix( &work->part->local,
			&model->local.row[ 3 ], &camera.row[ 3 ] ) ;
		work->time += MGS00_REACTION_START_RANGE ;
		result = ReactionProjectionAdvanceFade( work->part, work->count,
			work->record, work->time * work->time ) ;
		work->frame++ ;
		if( result == 0 ){
			DBG_Printf( "past time %d\n", work->frame ) ;
			work->frame = 0 ; work->time = 0.0F ; work->state++ ;
			model->createFlags |= MGS00_REACTION_MESH_HIDE_FLAGS ;
		}
		return ;
	}
	if( work->state == 1 ){
		ReactionProjectionBuildMatrix( &matrix,
			&model->local.row[ 3 ], &camera.row[ 3 ] ) ;
		( void )ReactionProjectionAdvanceWind( work->part, work->count,
			work->record, work->time * work->time, &matrix ) ;
		work->state++ ;
		return ;
	}
	if( work->state == 2 ){
		result = ReactionProjectionAdvanceWind( work->part, work->count,
			work->record, work->time * work->time, NULL ) ;
		work->time += MGS00_REACTION_TIME_STEP ;
		if( result == 0 ){
			work->frame = 0 ; work->state++ ;
		}
		return ;
	}
	ACT_DestroyNode( &work->actor ) ;
}

static void ReactionProjectionRelease( MGS00_REACTION_PROJECTION_WORK *work )

{
	if( work->part != NULL ){
		TEX_ReleaseTexturePage( work->part ) ;
		GS_FreeMeshPart( work->part ) ;
	}
	if( work->record != NULL ) MEM_Free( work->record ) ;
}

static void ReactionProjectionInitializeMesh( GS_MESH_PART *part,
	DG_TEX const *texture, int count,
	MGS00_REACTION_PROJECTION_RECORD *record, FVECTOR *source,
	FVECTOR const *unit, u_int color )
{
	MGS00_REACTION_PROJECTION_ATTRIBUTE *attribute0 ;
	MGS00_REACTION_PROJECTION_ATTRIBUTE *attribute1 ;
	FVECTOR *vertices = source ;
	int i ;
	float u0, v0, u1, v1 ;

	( void )unit ;
	u0 = ( texture->u_offset + texture->u_scale ) * MGS00_REACTION_POINT_SCALE ;
	v0 = ( texture->v_offset + texture->v_scale ) * MGS00_REACTION_POINT_SCALE ;
	u1 = texture->u_offset * MGS00_REACTION_POINT_SCALE ;
	v1 = texture->v_offset * MGS00_REACTION_POINT_SCALE ;
	attribute0 = ( MGS00_REACTION_PROJECTION_ATTRIBUTE * )part->attributeBuf[ 0 ] ;
	attribute1 = ( MGS00_REACTION_PROJECTION_ATTRIBUTE * )part->attributeBuf[ 1 ] ;
	for( i = 0 ; i < count ; i++, attribute0++, attribute1++, record++, source++ ){
		attribute0->r = ( short )( color & 0xffU ) ;
		attribute0->g = ( short )( color >> 8 & 0xffU ) ;
		attribute0->b = ( short )( color >> 16 & 0xffU ) ;
		attribute0->a = 0 ;
		attribute0->u0 = ( short )u1 ; attribute0->v0 = ( short )v1 ;
		attribute0->q0 = 0x1000 ; attribute0->adc0 = -28673 ;
		attribute0->reserved10 = 0 ; attribute0->reserved12 = 0 ;
		attribute0->u1 = ( short )u0 ; attribute0->v1 = ( short )v0 ;
		attribute0->q1 = 0x1000 ; attribute0->adc1 = 0x0fff ;
		*attribute1 = *attribute0 ;
		memset( record, 0, sizeof( *record ) ) ;
		record->sourceW = source->vw ; source->vw = 1.0F ;
		record->windScale = ( reaction_projection_random_unit() *
			MGS00_REACTION_RANDOM_SCALE ) + MGS00_REACTION_RANDOM_BIAS ;
	}
	memcpy( part->vertexBuf[ 0 ], vertices, count * sizeof( *vertices ) ) ;
	memcpy( part->vertexBuf[ 1 ], vertices, count * sizeof( *vertices ) ) ;
}

static int ReactionProjectionInit( MGS00_REACTION_PROJECTION_WORK *work,
	AN_MODEL *model, u_int modelId, FVECTOR *projectionData,
	int const *counts, u_int textureCode, u_int color )

{
	AN_CHUNKC_HEADER const *pointFile ;
	DG_TEX *texture ;
	FVECTOR unit ;
	int i, total ;

	memset( &unit, 0, sizeof( unit ) ) ;
	unit.vw = 1.0F ;
	work->model = model ; work->part = NULL ; work->record = NULL ;
	work->state = 0 ; work->frame = 0 ; work->time = 0.0F ;
	if( model == NULL || counts == NULL || projectionData == NULL ) return -1 ;
	work->projectionFile = AN_GetMdcDefinition(
		FS_RESID_KEY( FS_RESID_MODEL_A, modelId ) );
	if( work->projectionFile == NULL || work->projectionFile->matrixCount <= 0 ||
	    work->projectionFile->matrixCount > MGS00_PROJECTION_JOINT_LIMIT ||
	    work->projectionFile->matrixCount != model->matrixCount ) return -1 ;
	pointFile = DG_GetVertexGroups( modelId ) ;
	work->pointFile = pointFile ;
	if( pointFile == NULL || ( pointFile->flags & 1 ) == 0 ||
	    pointFile->count != work->projectionFile->matrixCount ) return -1 ;
	total = 0 ;
	for( i = 0 ; i < pointFile->count ; i++ ){
		if( counts[ i ] < 0 || counts[ i ] > MGS00_PROJECTION_VERTEX_LIMIT - total ) return -1 ;
		total += counts[ i ] ;
	}
	if( total == 0 ) return -1 ;
	work->count = total ;
	work->record = ( MGS00_REACTION_PROJECTION_RECORD * )MEM_Alloc(
		total * sizeof( *work->record ), MGS00_REACTION_PROJECTION_HEAP,
		MGS00_REACTION_PROJECTION_ALIGN ) ;
	if( work->record == NULL ) return -1 ;
	texture = DG_GetTexture( textureCode ) ;
	if( texture == NULL ) return -1 ;
	work->part = GS_CreateMeshPartSimple( MGS00_REACTION_MESH_FLAGS, total ) ;
	if( work->part == NULL ) return -1 ;
	TEX_AcquireTexturePage( work->part, MGS00_REACTION_TEXTURE_PAGE ) ;
	TEX_BindMeshTexture( work->part, texture ) ;
	work->part->texture.alpha.data = MGS00_REACTION_TEXTURE_ALPHA ;
	ReactionProjectionInitializeMesh( work->part, texture, total,
		work->record, projectionData, &unit, color ) ;
	SD_Play3DObject( 0x000e10f4U, NULL, NULL,
		&work->model->local.row[ 3 ], NULL ) ;
	return 0 ;
}

u_long MGS00_NewJohnReactionProjection( AN_MODEL *model, u_int modelId,
	FVECTOR *projectionData, int const *counts, u_int textureCode,
	u_int color )

{
	MGS00_REACTION_PROJECTION_WORK *work ;
	u_long handle ;

	work = ( MGS00_REACTION_PROJECTION_WORK * )MEM_Alloc( sizeof( *work ),
		MGS00_REACTION_PROJECTION_HEAP, MGS00_REACTION_PROJECTION_ALIGN ) ;
	if( work == NULL ) return 0 ;
	ReactionProjectionConstruct( work ) ;
	handle = ACT_CreateNode( &work->actor, MGS00_REACTION_PROJECTION_KIND,
		MGS00_REACTION_PROJECTION_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( ReactionProjectionInit( work, model, modelId, projectionData, counts,
		textureCode, color ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void ReactionProjectionConstruct( MGS00_REACTION_PROJECTION_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &ReactionProjectionVtable ;
	work->model = NULL ;
	work->pointFile = NULL ;
	work->projectionFile = NULL ;
	work->part = NULL ;
	work->record = NULL ;
}

static void ReactionProjectionDie( void *object,
	u_long flags )
{
	MGS00_REACTION_PROJECTION_WORK *work = object ;

	work->actor.vtable = &ReactionProjectionVtable ;
	ReactionProjectionRelease( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}
