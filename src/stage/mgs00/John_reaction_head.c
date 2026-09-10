#include "pc_runtime.h"
#include "stage_math.h"
#include "John_reaction_effects.h"
#include "break_callback_splatter.h"
#include "frame_feedback_effects.h"
#include "frame_feedback_impact.h"
#include "frame_feedback_joint.h"
#include "overlay_helpers.h"
#include "player.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libhzx/libhzx.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include <stdio.h>
#include <stdlib.h>

#define MGS00_HEAD_CHILD_SIZE		( 0x8d0 + 24 * sizeof( void * ) )
#define MGS00_HEAD_PARENT_SIZE		( 0xd0 + 20 * sizeof( void * ) )
#define MGS00_HEAD_MAX_RIBBONS		16
#define MGS00_HEAD_MAX_VERTICES		32

static u_short const HeadPartFlags[ 28 ] = {
	1, 1, 1, 0x20, 0x20, 1, 0x20, 0x20,
	0x20, 0x20, 1, 0x10, 0x10, 0x10, 0x10, 0x20,
	0x20, 0x20, 0x20, 0x10, 0x10, 0x10, 0x10, 0x20,
	0x10, 0, 0, 0
} ;

static float const HeadPartWeights[ 26 ] = {
	0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.7F, 0.7F,
	0.8F, 0.8F, 0.0F, 0.7F, 0.7F, 0.8F, 0.8F, 0.0F,
	0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.8F,
	0.8F, 0.0F
} ;

#define HEAD_TABLE_CAPACITY ( sizeof( HeadPartWeights ) / sizeof( HeadPartWeights[ 0 ] ) )

typedef struct _MGS00_HEAD_CHILD {
	ACT_NODE	actor ;
	FVECTOR		direction ;
	FVECTOR		minimum ;
	FVECTOR		maximum ;
	AN_MODEL	*model ;
	MGS00_REACTION_BINDING	*binding ;
	int		vertexCount ;
	u_char		*jointIndex ;
	u_char		*unitIndex ;
	AN_PACKED_VECTOR	**vertices ;
	AN_PACKED_VECTOR	*deltas ;
	u_char		*status ;
	int		duration ;
	int		timer ;
	u_short const	*partFlags ;
	float const	*partWeights ;
	float		scale ;
	float		range ;
	int		partIndex ;
	int		releasedRibbons ;
	u_long		ribbonHandle[ MGS00_HEAD_MAX_RIBBONS ] ;
	FMATRIX		vertexMatrix[ MGS00_HEAD_MAX_VERTICES ] ;
} MGS00_HEAD_CHILD ;

typedef struct _MGS00_HEAD_PARENT {
	ACT_NODE	actor ;
	AN_MODEL	*model ;
	u_int		modelId ;
	int		projectionCount[ MGS00_PROJECTION_JOINT_LIMIT ] ;
	FVECTOR		*projectionData ;
	int		duration ;
	int		timer ;
	u_char		reservedd4[ 0x0c ] ;
	FVECTOR		direction ;
	FVECTOR		minimum ;
	FVECTOR		maximum ;
	float		scale ;
	int		selectedPart ;
	u_short const	*partFlags ;
	float const	*partWeights ;
} MGS00_HEAD_PARENT ;

typedef char mgs00_head_packet_layout_check[
	sizeof( AN_MESH_PACKET ) == 0x8 + 6 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_head_packet16_layout_check[
	sizeof( AN_SKIN_PACKET ) == 0x10 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_head_unit_layout_check[
	sizeof( AN_MODEL_UNIT ) == 0x20 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_head_child_layout_check[
	sizeof( MGS00_HEAD_CHILD ) == MGS00_HEAD_CHILD_SIZE ? 1 : -1 ] ;
typedef char mgs00_head_parent_layout_check[
	sizeof( MGS00_HEAD_PARENT ) == MGS00_HEAD_PARENT_SIZE ? 1 : -1 ] ;

static FMATRIX HeadInverseModel ;
static u_char HeadChildKind ;
static u_char HeadChildPriority ;

static void HeadChildUpdate( void *object ) ;
static void HeadChildDestroy( void *object, u_long flags ) ;
static void HeadParentUpdate( void *object ) ;
static void HeadParentDestroy( void *object, u_long flags ) ;

static ACT_VTABLE const HeadChildVtable = {
	.destroy = HeadChildDestroy,
	.update = HeadChildUpdate
} ;

static ACT_VTABLE const HeadParentVtable = {
	.destroy = HeadParentDestroy,
	.update = HeadParentUpdate
} ;

static void HeadParentConstruct( MGS00_HEAD_PARENT *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &HeadParentVtable ;
	work->selectedPart = -1 ;
	work->projectionData = NULL ;
}

static int head_native_trace_enabled( void )
{
	static int enabled = -1 ;

	if( enabled < 0 )
		enabled = GS_Environment( "GS_TRACE_HEAD_REACTION" ) != NULL ;
	return enabled ;
}

static int head_tables_fit_model( AN_MODEL const *model )
{
	return model != NULL && model->matrixCount >= 0 &&
		model->matrixCount <= ( int )HEAD_TABLE_CAPACITY ;
}

static void head_transform_point( FVECTOR *destination,
	FMATRIX const *matrix, FVECTOR const *source )
{
	FVECTOR input ;

	input = *source ; source = &input ;
	destination->vx = matrix->m[ 0 ][ 0 ] * source->vx +
		matrix->m[ 1 ][ 0 ] * source->vy +
		matrix->m[ 2 ][ 0 ] * source->vz +
		matrix->m[ 3 ][ 0 ] * source->vw ;
	destination->vy = matrix->m[ 0 ][ 1 ] * source->vx +
		matrix->m[ 1 ][ 1 ] * source->vy +
		matrix->m[ 2 ][ 1 ] * source->vz +
		matrix->m[ 3 ][ 1 ] * source->vw ;
	destination->vz = matrix->m[ 0 ][ 2 ] * source->vx +
		matrix->m[ 1 ][ 2 ] * source->vy +
		matrix->m[ 2 ][ 2 ] * source->vz +
		matrix->m[ 3 ][ 2 ] * source->vw ;
	destination->vw = matrix->m[ 0 ][ 3 ] * source->vx +
		matrix->m[ 1 ][ 3 ] * source->vy +
		matrix->m[ 2 ][ 3 ] * source->vz +
		matrix->m[ 3 ][ 3 ] * source->vw ;
}

static void head_transform_direction( FVECTOR *destination,
	FMATRIX const *matrix, FVECTOR const *source )
{
	FVECTOR input ;

	input = *source ; source = &input ;
	destination->vx = matrix->m[ 0 ][ 0 ] * source->vx +
		matrix->m[ 1 ][ 0 ] * source->vy +
		matrix->m[ 2 ][ 0 ] * source->vz ;
	destination->vy = matrix->m[ 0 ][ 1 ] * source->vx +
		matrix->m[ 1 ][ 1 ] * source->vy +
		matrix->m[ 2 ][ 1 ] * source->vz ;
	destination->vz = matrix->m[ 0 ][ 2 ] * source->vx +
		matrix->m[ 1 ][ 2 ] * source->vy +
		matrix->m[ 2 ][ 2 ] * source->vz ;
	destination->vw = source->vw ;
}

static u_int head_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float head_random_unit( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( head_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float head_random_signed( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( head_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static FVECTOR head_unpack_vector( AN_PACKED_VECTOR const *packed,
	float divisor )
{
	FVECTOR result ;

	result.vx = ( float )packed->x / divisor ;
	result.vy = ( float )packed->y / divisor ;
	result.vz = ( float )packed->z / divisor ;
	result.vw = ( float )packed->w / divisor ;
	return result ;
}

static void HeadChildRelease( MGS00_HEAD_CHILD *work )

{
	if( work->vertices != NULL ) MEM_Free( work->vertices ) ;
	if( work->jointIndex != NULL ) MEM_Free( work->jointIndex ) ;
	if( work->unitIndex != NULL ) MEM_Free( work->unitIndex ) ;
	if( work->deltas != NULL ) MEM_Free( work->deltas ) ;
	if( work->status != NULL ) MEM_Free( work->status ) ;
	work->status = NULL ;
	work->vertices = NULL ;
	work->jointIndex = NULL ;
	work->unitIndex = NULL ;
	work->deltas = NULL ;
}

static void HeadChildConstruct( MGS00_HEAD_CHILD *work )

{
	int i ;

	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &HeadChildVtable ;
	work->model = NULL ;
	work->jointIndex = NULL ;
	work->binding = NULL ;
	work->vertices = NULL ;
	work->unitIndex = NULL ;
	work->deltas = NULL ;
	work->status = NULL ;
	for( i = 0 ; i < MGS00_HEAD_MAX_RIBBONS ; i++ )
		work->ribbonHandle[ i ] = 0 ;
	work->releasedRibbons = 0 ;
}

static void HeadChildDestroy( void *object, u_long flags )

{
	MGS00_HEAD_CHILD *work = object ;

	if( head_native_trace_enabled() )
		fprintf( stderr,
			"[head-reaction] child-destroy frame=%u handle=%llx part=%d\n",
			ACT_FrameCount, ( unsigned long long )work->actor.handle,
			work->partIndex ) ;
	work->actor.vtable = &HeadChildVtable ;
	HeadChildRelease( work ) ;
	if( work->binding != NULL ) MGS00_ReactionBindingRelease( work->binding ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

static int HeadChildBuildVertex( MGS00_HEAD_CHILD *work,
	AN_PACKED_VECTOR const *source, int outputIndex, int joint )

{
	AN_SKELETON const *skeleton ;
	FVECTOR localPoint, worldPoint, modelPoint, radial, direction ;
	FMATRIX inverse ;
	float factor, lengthSquared, dot ;

	if( !head_tables_fit_model( work->model ) ||
		joint < 0 || joint >= work->model->matrixCount ||
		joint >= ( int )HEAD_TABLE_CAPACITY ) return 0 ;
	if( ( work->partFlags[ joint ] & 0x30U ) != 0 ) return 0 ;
	skeleton = &work->model->skeleton[ joint ] ;
	localPoint = head_unpack_vector( source, 16.0F ) ;

	localPoint.vw = 1.0F ;
	localPoint.vx -= skeleton->boundOffset.vx ;
	localPoint.vy -= skeleton->boundOffset.vy ;
	localPoint.vz -= skeleton->boundOffset.vz ;
	head_transform_point( &worldPoint, &work->model->worldMats[ joint ],
		&localPoint ) ;
	head_transform_point( &modelPoint, &HeadInverseModel, &worldPoint ) ;
	if( modelPoint.vx < work->minimum.vx ||
		work->maximum.vx < modelPoint.vx ||
		modelPoint.vy < work->minimum.vy ||
		work->maximum.vy < modelPoint.vy ||
		modelPoint.vz < work->minimum.vz ||
		work->maximum.vz < modelPoint.vz ) return 0 ;
	if( work->deltas == NULL ) return 1 ;

	direction = work->model->local.row[ 0 ] ;
	MT_InversMatrix( &inverse, &work->model->worldMats[ joint ] ) ;
	head_transform_direction( &direction, &inverse, &direction ) ;
	if( ( work->partFlags[ joint ] & 1U ) != 0 ){
		float bound ;

		bound = work->direction.vy <= modelPoint.vy ?
			work->maximum.vy : work->minimum.vy ;
		factor = 1.0F - ( modelPoint.vy - work->direction.vy ) /
			( bound - work->direction.vy ) ;
	}else factor = work->partWeights[ joint ] ;
	factor *= factor ;
	if( 1.0F < factor ) factor = 1.0F ;
	if( factor < 0.0F ) factor = 0.0F ;
	factor *= work->scale ;
	direction.vx *= factor ;
	direction.vy *= factor ;
	direction.vz *= factor ;

	radial.vx = worldPoint.vx - work->model->local.m[ 3 ][ 0 ] ;
	radial.vy = worldPoint.vy - work->model->local.m[ 3 ][ 1 ] ;
	radial.vz = worldPoint.vz - work->model->local.m[ 3 ][ 2 ] ;
	radial.vw = 0.0F ;
	lengthSquared = radial.vx * radial.vx + radial.vy * radial.vy +
		radial.vz * radial.vz ;
	if( 1e-12F < lengthSquared )
		MT_VecNormalizeScale( 1.0F, &radial, &radial ) ;
	if( ( work->partFlags[ joint ] & 0x10U ) != 0 ) dot = -1.0F ;
	else if( ( work->partFlags[ joint ] & 0x20U ) != 0 ) dot = 1.0F ;
	else dot = radial.vx * work->model->local.m[ 0 ][ 0 ] +
		radial.vy * work->model->local.m[ 0 ][ 1 ] +
		radial.vz * work->model->local.m[ 0 ][ 2 ] ;
	if( dot < 0.0F ){
		direction.vx = -direction.vx ;
		direction.vy = -direction.vy ;
		direction.vz = -direction.vz ;
		work->status[ outputIndex ] = 1 ;
	}else work->status[ outputIndex ] = 0 ;
	work->deltas[ outputIndex ].x = ( short )( direction.vx * 16.0F ) ;
	work->deltas[ outputIndex ].y = ( short )( direction.vy * 16.0F ) ;
	work->deltas[ outputIndex ].z = ( short )( direction.vz * 16.0F ) ;
	work->deltas[ outputIndex ].w = ( short )( direction.vw * 16.0F ) ;
	return 1 ;
}

static int HeadChildBuildTopology( MGS00_HEAD_CHILD *work )

{
	int i ;

	for( i = 0 ; i < work->vertexCount - 2 ; i++ ){
		AN_PACKED_VECTOR *first, *second, *third ;

		first = work->vertices[ i ] ;
		second = work->vertices[ i + 1 ] ;
		third = work->vertices[ i + 2 ] ;
		if( ( u_char * )second - ( u_char * )first != 8 ||
			( u_char * )third - ( u_char * )second != 8 ) continue ;
		if( ( third->w & ( short )0x8000 ) != 0 ) continue ;
		if( ( work->status[ i ] & 0xfU ) ==
			( work->status[ i + 1 ] & 0xfU ) &&
			( work->status[ i ] & 0xfU ) ==
			( work->status[ i + 2 ] & 0xfU ) ) continue ;
		third->w |= ( short )0x8000 ;
		work->status[ i + 2 ] |= 0x20U ;
	}
	return 0 ;
}

static int head_select_format0_joint( AN_MODEL_UNIT const *unit,
	u_char const *stream )
{
	return AN_MeshVertexJoint( unit->paletteIndex,
		( AN_MESH_VERTEX const * )stream ) ;
}

static int head_select_format1_joint( AN_SKIN_PACKET const *packet,
	u_char const *stream )
{
	return AN_SkinVertexJoint( packet, ( AN_SKIN_VERTEX const * )stream ) ;
}

static int HeadChildCollectVertices( MGS00_HEAD_CHILD *work )

{
	AN_MODEL_UNIT *unit ;
	int pass, accepted, unitIndex ;

	MT_InversMatrix( &HeadInverseModel, &work->model->local ) ;
	pass = work->jointIndex != NULL ;
	do{
		accepted = 0 ;
		unit = work->model->units ;
		for( unitIndex = 0 ; unitIndex < work->model->n_units ;
			unitIndex++, unit++ ){
			int packetIndex ;
			u_char *destination ;

			if( unit->matchedPart != work->binding->partIndex ) continue ;
			destination = unit->bindingStream ;
			if( ( unit->mdlFlags & 0xfU ) == 0 ){
				AN_MESH_PACKET *packet ;

				packet = unit->meshPackets ;
				for( packetIndex = 0 ; packetIndex < unit->n_packs ;
					packetIndex++, packet++ ){
					u_char *source ;
					int vertex ;

					source = packet->stream ;
					for( vertex = 0 ; vertex < packet->vertexCount ; vertex++ ){
						int joint ;

						joint = head_select_format0_joint( unit, source ) ;
						if( HeadChildBuildVertex( work,
							( AN_PACKED_VECTOR const * )source,
							accepted, joint ) != 0 ){
							if( pass ){
								work->vertices[ accepted ] =
									( AN_PACKED_VECTOR * )destination ;
								work->jointIndex[ accepted ] = ( u_char )joint ;
								work->unitIndex[ accepted ] = ( u_char )unitIndex ;
							}
							accepted++ ;
						}
						source += packet->stride * 8 ;
						destination += 8 ;
					}
					if( ( packet->vertexCount & 1 ) != 0 ) destination += 8 ;
				}
			}else if( ( unit->mdlFlags & 0xfU ) == 1 ){
				AN_SKIN_PACKET *packet ;

				packet = unit->skinPackets ;
				for( packetIndex = 0 ; packetIndex < unit->n_packs ;
					packetIndex++, packet++ ){
					u_char *source ;
					int vertex ;

					source = packet->stream ;
					for( vertex = 0 ; vertex < packet->vertexCount ; vertex++ ){
						int joint ;

						joint = head_select_format1_joint( packet, source ) ;
						if( HeadChildBuildVertex( work,
							( AN_PACKED_VECTOR const * )source,
							accepted, joint ) != 0 ){
							if( pass ){
								work->vertices[ accepted ] =
									( AN_PACKED_VECTOR * )destination ;
								work->jointIndex[ accepted ] = ( u_char )joint ;
								work->unitIndex[ accepted ] = ( u_char )unitIndex ;
							}
							accepted++ ;
						}
						source += packet->stride * 8 ;
						destination += 8 ;
					}
					if( ( packet->vertexCount & 1 ) != 0 ) destination += 8 ;
				}
			}
		}
		if( accepted == 0 ) return -1 ;
		if( pass ){
			work->vertexCount = accepted ;
			return 0 ;
		}
		work->vertices = ( AN_PACKED_VECTOR ** )MEM_Alloc(
			accepted * sizeof( *work->vertices ), 2, 0x10 ) ;
		if( work->vertices == NULL ) return -1 ;
		work->jointIndex = ( u_char * )MEM_Alloc( accepted, 2, 0x10 ) ;
		if( work->jointIndex == NULL ) return -1 ;
		work->unitIndex = ( u_char * )MEM_Alloc( accepted, 2, 0x10 ) ;
		if( work->unitIndex == NULL ) return -1 ;
		work->deltas = ( AN_PACKED_VECTOR * )MEM_Alloc(
			accepted * sizeof( *work->deltas ), 2, 0x10 ) ;
		if( work->deltas == NULL ) return -1 ;
		work->status = ( u_char * )MEM_Alloc( accepted, 2, 0x10 ) ;
		if( work->status == NULL ) return -1 ;
		pass = 1 ;
	}while( 1 ) ;
}

static FVECTOR head_vertex_world_position( MGS00_HEAD_CHILD const *work,
	int vertex )
{
	AN_PACKED_VECTOR const *packed ;
	AN_SKELETON const *skeleton ;
	FVECTOR local, world ;
	int joint ;

	joint = work->jointIndex[ vertex ] ;
	packed = work->vertices[ vertex ] ;
	skeleton = &work->model->skeleton[ joint ] ;
	local = head_unpack_vector( packed, 16.0F ) ;

	local.vw = 1.0F ;
	local.vx -= skeleton->boundOffset.vx ;
	local.vy -= skeleton->boundOffset.vy ;
	local.vz -= skeleton->boundOffset.vz ;
	head_transform_point( &world, &work->model->worldMats[ joint ], &local ) ;
	return world ;
}

static void HeadChildAttachRibbons( MGS00_HEAD_CHILD *work )

{
	FVECTOR selected[ MGS00_HEAD_MAX_RIBBONS ] ;
	FVECTOR upper, lower ;
	int i, ribbonCount ;

	if( work->vertexCount < 64 ) return ;
	head_transform_point( &upper, &work->model->local, &work->maximum ) ;
	head_transform_point( &lower, &work->model->local, &work->minimum ) ;
	ribbonCount = 0 ;
	for( i = 0 ; i < work->vertexCount - 2 ; i += 2 ){
		FVECTOR first, second ;
		FMATRIX *firstMatrix, *secondMatrix ;
		int joint0, joint1, previous, duplicate ;
		u_long handle ;

		if( work->unitIndex[ i ] != work->unitIndex[ i + 1 ] ) continue ;
		if( ( work->vertices[ i + 1 ]->w & ( short )0x8000 ) != 0 ) continue ;
		if( ( work->status[ i ] & 0xfU ) ==
			( work->status[ i + 1 ] & 0xfU ) ) continue ;
		joint0 = work->jointIndex[ i ] ;
		joint1 = work->jointIndex[ i + 1 ] ;
		if( ( work->partFlags[ joint0 ] & 0x30U ) != 0 ) continue ;
		first = head_vertex_world_position( work, i ) ;
		second = head_vertex_world_position( work, i + 1 ) ;
		if( upper.vy - first.vy < 25.0F ||
			first.vy - lower.vy < 75.0F ) continue ;
		duplicate = 0 ;
		for( previous = 0 ; previous < ribbonCount ; previous++ ){
			if( fabsf( selected[ previous ].vy - first.vy ) < 16.0F ||
				fabsf( selected[ previous ].vy - second.vy ) < 16.0F ){
				duplicate = 1 ;
				break ;
			}
		}
		if( duplicate ) continue ;
		selected[ ribbonCount ] = first ;
		first.vw = 1.0F ;
		second.vw = 1.0F ;
		firstMatrix = &work->vertexMatrix[ ribbonCount * 2 ] ;
		secondMatrix = firstMatrix + 1 ;
		*firstMatrix = work->model->worldMats[ joint0 ] ;
		*secondMatrix = work->model->worldMats[ joint1 ] ;
		firstMatrix->row[ 3 ] = first ;
		secondMatrix->row[ 3 ] = second ;
		handle = MGS00_NewJohnInsideChainRibbon( 480.0F,
			firstMatrix, &firstMatrix->row[ 3 ],
			secondMatrix, &secondMatrix->row[ 3 ],
			ribbonCount & 1 ) ;
		ACT_AddChildActor( work->actor.handle, handle ) ;
		work->ribbonHandle[ ribbonCount ] = handle ;
		ribbonCount++ ;
		work->status[ i ] |= 0x10U ;
		work->status[ i + 1 ] |= 0x10U ;
		if( ribbonCount >= MGS00_HEAD_MAX_RIBBONS ) break ;
	}
	DBG_Printf( "splist_mdl vertices %d\n", ribbonCount ) ;
}

static int HeadChildInit( MGS00_HEAD_CHILD *work, AN_MODEL *model,
	u_int modelId, int duration, int partIndex, FVECTOR const *direction,
	FVECTOR const *minimum, FVECTOR const *maximum, float scale, float range )

{
	AN_MDC_DEF const *file ;
	AN_CVD const *definition ;
	int entryId ;

	if( !head_tables_fit_model( model ) ) return -1 ;
	work->partIndex = partIndex ;
	work->model = model ;
	work->direction = *direction ;
	work->minimum = *minimum ;
	work->maximum = *maximum ;
	work->partFlags = HeadPartFlags ;
	work->partWeights = HeadPartWeights ;
	file = model->mdcData ;
	if( file == NULL || partIndex < 0 || partIndex >= file->n_parts ||
	    partIndex >= model->n_parts || file->partSrc == NULL ) return -1 ;
	definition = DG_GetCvd( modelId ) ;
	entryId = file->partSrc[ partIndex ].jointId ;
	work->binding = MGS00_ReactionBindingCreate( model, definition,
		entryId, 0x8001U ) ;
	if( work->binding == NULL ){
		if( head_native_trace_enabled() )
			fprintf( stderr,
				"[head-reaction] child-init binding-failed frame=%u part=%d model-id=%08x definition=%p entry=%d\n",
				ACT_FrameCount, partIndex, modelId, definition, entryId ) ;
		return -1 ;
	}
	work->scale = scale ;
	work->duration = duration ;
	work->timer = duration ;
	work->range = range ;
	if( HeadChildCollectVertices( work ) < 0 ){
		if( head_native_trace_enabled() )
			fprintf( stderr,
				"[head-reaction] child-init collect-failed frame=%u part=%d binding-part=%d units=%d\n",
				ACT_FrameCount, partIndex, work->binding->partIndex,
				model->n_units ) ;
		return -1 ;
	}
	HeadChildAttachRibbons( work ) ;
	return HeadChildBuildTopology( work ) < 0 ? -1 : 0 ;
}

static u_long HeadChildCreate( AN_MODEL *model, u_int modelId, int duration,
	int partIndex, FVECTOR const *direction, FVECTOR const *minimum,
	FVECTOR const *maximum, float scale, float range,
	u_char kind, u_char priority )
{
	MGS00_HEAD_CHILD *work ;
	u_long handle ;

	work = ( MGS00_HEAD_CHILD * )MEM_Alloc(
		MGS00_HEAD_CHILD_SIZE, 2, 0x10 ) ;
	if( work != NULL ) HeadChildConstruct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, kind, priority, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( HeadChildInit( work, model, modelId, duration, partIndex,
		direction, minimum, maximum, scale, range ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( head_native_trace_enabled() ){
		int i, ribbonCount ;

		ribbonCount = 0 ;
		for( i = 0 ; i < MGS00_HEAD_MAX_RIBBONS ; i++ )
			if( work->ribbonHandle[ i ] != 0 ) ribbonCount++ ;
		fprintf( stderr,
			"[head-reaction] child-create frame=%u handle=%llx part=%d vertices=%d ribbons=%d duration=%d\n",
			ACT_FrameCount, ( unsigned long long )handle, partIndex,
			work->vertexCount, ribbonCount, duration ) ;
	}
	return handle ;
}

static void head_child_spawn_vertex_effects( MGS00_HEAD_CHILD *work,
	int vertex, FMATRIX *matrix, FVECTOR const *position )
{
	FVECTOR localOffset, burstPosition, direction ;
	int elapsed ;

	localOffset.vx = head_random_unit() * 64.0F ;
	localOffset.vy = head_random_unit() * 64.0F ;
	localOffset.vz = 0.0F ;
	localOffset.vw = 1.0F ;
	direction.vx = head_random_signed() ;
	direction.vy = head_random_unit() - 0.7F ;
	if( direction.vy == 0.0F ) direction.vy = 0.01F ;
	direction.vz = head_random_signed() ;
	direction.vw = 0.0F ;
	elapsed = work->duration - work->timer ;
	if( ( vertex & 0xf ) == 0 &&
		( elapsed / 5 ) % 8 == ( vertex / 16 ) % 8 ){
		head_transform_point( &burstPosition, matrix, &localOffset ) ;
		MGS00_NewReactionParticle( 8.0F, NULL, &burstPosition,
			&direction, 0, 1 ) ;
		ACT_AddChildActor( work->actor.handle,
			MGS00_NewJohnAction11Debris( matrix, position, &direction ) ) ;
		direction.vx *= 64.0F ;
		direction.vy *= 64.0F ;
		direction.vz *= 64.0F ;
		ACT_AddChildActor( work->actor.handle,
			MGS00_NewJointSplatter( ( FVECTOR * )position, &direction,
				0xdc001078U, 0xdc001078U ) ) ;
	}
	if( elapsed >= 5 ) return ;
	if( ( vertex & 7 ) == 0 ){
		ACT_AddChildActor( work->actor.handle,
			MGS00_NewBurstWave( 50.0F, 150.0F, 100.0F,
				0.88F, position, &direction, 20, 16, 0 ) ) ;
	}
	if( vertex % 6 == 0 ){
		FVECTOR scaleBase, scaleRange ;
		u_int texture ;

		burstPosition = localOffset ;
		burstPosition.vx += position->vx ;
		burstPosition.vy += position->vy ;
		burstPosition.vz += position->vz ;
		if( MGS00_PlayerMatrix != NULL )
			direction = MGS00_PlayerMatrix->row[ 0 ] ;
		scaleBase = ( FVECTOR ){ 0.8F, 0.8F, 0.8F, 0.0F } ;
		scaleRange = ( FVECTOR ){ 1.2F, 1.2F, 1.2F, 0.0F } ;
		texture = STR_Strcode( ( u_char const * )"piece01" ) + ( vertex & 3 ) ;
		MGS00_NewDebrisScatter( 20.0F, 20.0F, 30.0F,
			-2.7222223F, 0.98F, &burstPosition, &direction,
			&scaleBase, &scaleRange, 0x80a0a0ffU, 0x01010101U,
			600, 300, texture, 3, 4 ) ;
		direction.vx = -direction.vx ;
		direction.vy = -direction.vy ;
		direction.vz = -direction.vz ;
		MGS00_NewDebrisScatter( 20.0F, 20.0F, 30.0F,
			-2.7222223F, 0.98F, position, &direction,
			&scaleBase, &scaleRange, 0x80a0a0ffU, 0x01010101U,
			600, 300, texture, 3, 4 ) ;
	}
}

static void HeadChildUpdate( void *object )

{
	MGS00_HEAD_CHILD *work = object ;

	int i, matrixIndex ;

	matrixIndex = 0 ;
	for( i = 0 ; i < work->vertexCount ; i++ ){
		AN_PACKED_VECTOR *vertex ;
		AN_PACKED_VECTOR const *delta ;
		FMATRIX *matrix ;

		vertex = work->vertices[ i ] ;
		delta = &work->deltas[ i ] ;
		if( ( work->status[ i ] & 0x10U ) != 0 ){
			FVECTOR position ;
			int joint ;

			matrix = &work->vertexMatrix[ matrixIndex++ ] ;
			joint = work->jointIndex[ i ] ;
			position = head_vertex_world_position( work, i ) ;
			*matrix = work->model->worldMats[ joint ] ;
			matrix->row[ 3 ] = position ;
			if( work->releasedRibbons == 0 )
				head_child_spawn_vertex_effects( work, i, matrix,
					&matrix->row[ 3 ] ) ;
		}
		if( work->timer >= 0 ){
			vertex->x = ( short )( vertex->x + delta->x ) ;
			vertex->y = ( short )( vertex->y + delta->y ) ;
			vertex->z = ( short )( vertex->z + delta->z ) ;
		}else if( work->timer < -100 && work->timer >= -499 ){
			vertex->x = ( short )( vertex->x - ( int )( ( float )delta->x / 10.0F ) ) ;
			vertex->y = ( short )( vertex->y - ( int )( ( float )delta->y / 10.0F ) ) ;
			vertex->z = ( short )( vertex->z - ( int )( ( float )delta->z / 10.0F ) ) ;
		}
	}
	MGS00_ReactionBindingUpdate( work->binding ) ;
	if( work->releasedRibbons == 0 &&
		( ( work->model->createFlags & DG_EVMOBJ_INVISIBLE ) != 0 ||
		  ( work->model->jointMask &
			( ( u_long64 )1 << work->partIndex ) ) != 0 ) ){
		for( i = 0 ; i < MGS00_HEAD_MAX_RIBBONS ; i++ ){
			if( work->ribbonHandle[ i ] != 0 ){
				ACT_DestroyActor( work->ribbonHandle[ i ] ) ;
				work->ribbonHandle[ i ] = 0 ;
			}
		}
		work->releasedRibbons = 1 ;
	}
	work->timer -= 5 ;
}

static void HeadParentDisplaceProjection( MGS00_HEAD_PARENT *work )

{
	FVECTOR *point ;
	FVECTOR axis ;
	float amplitude, upperRange, lowerRange ;
	int joint, vertex ;

	if( !head_tables_fit_model( work->model ) ) return ;
	amplitude = ( ( float )( work->duration / 5 - 1 ) * work->scale ) -
		( work->scale / 10.0F ) * 80.0F ;
	upperRange = work->maximum.vy - work->direction.vy ;
	lowerRange = work->minimum.vy - work->direction.vy ;
	axis = work->model->local.row[ 0 ] ;
	point = work->projectionData ;
	for( joint = 0 ; joint < work->model->matrixCount ; joint++ ){
		u_short flags ;

		flags = work->partFlags[ joint ] ;
		if( ( flags & 0x30U ) == 0 ){
			FMATRIX inverse ;

			MT_InversMatrix( &inverse,
				&work->model->worldMats[ joint ] ) ;
			for( vertex = 0 ; vertex < work->projectionCount[ joint ] ;
				vertex++, point++ ){
				FVECTOR local, offset ;
				float factor ;

				head_transform_point( &local, &inverse, point ) ;
				local.vx += work->model->skeleton[ joint ].boundOffset.vx ;
				local.vy += work->model->skeleton[ joint ].boundOffset.vy ;
				local.vz += work->model->skeleton[ joint ].boundOffset.vz ;
				if( work->direction.vy < local.vy )
					factor = ( local.vy - work->direction.vy ) / upperRange ;
				else factor = ( local.vy - work->direction.vy ) / lowerRange ;
				if( factor < 0.0F || 1.0F < factor ) continue ;
				factor = 1.0F - factor ;
				factor *= factor ;
				if( local.vx < 0.0F ) factor = -factor ;
				offset = axis ;
				offset.vx *= amplitude * factor ;
				offset.vy *= amplitude * factor ;
				offset.vz *= amplitude * factor ;
				point->vx += offset.vx ;
				point->vy += offset.vy ;
				point->vz += offset.vz ;
			}
		}else{
			FVECTOR offset ;
			float factor ;

			factor = amplitude * work->partWeights[ joint ] ;
			if( ( flags & 0x20U ) == 0 ) factor = -factor ;
			offset = axis ;
			offset.vx *= factor ;
			offset.vy *= factor ;
			offset.vz *= factor ;
			for( vertex = 0 ; vertex < work->projectionCount[ joint ] ;
				vertex++, point++ ){
				point->vx += offset.vx ;
				point->vy += offset.vy ;
				point->vz += offset.vz ;
			}
		}
	}
}

static void head_parent_spawn_scatter( MGS00_HEAD_PARENT *work,
	int countMask, int enabled )
{
	int iterations, i ;

	iterations = ( int )( head_random() & 3U ) + 4 ;
	for( i = 0 ; i < iterations ; i++ ){
		FVECTOR direction ;
		int count, index ;

		if( MGS00_PlayerMatrix != NULL )
			direction = MGS00_PlayerMatrix->row[ 0 ] ;
		else direction = work->model->local.row[ 0 ] ;
		if( ( head_random() & 0x10000U ) != 0 ){
			direction.vx *= 128.0F ;
			direction.vy *= 128.0F ;
			direction.vz *= 128.0F ;
		}else{
			direction.vx *= -128.0F ;
			direction.vy *= -128.0F ;
			direction.vz *= -128.0F ;
		}
		direction.vy += head_random_unit() * 48.0F + 96.0F ;
		count = ( int )( head_random() & ( u_int )countMask ) +
			( countMask == 3 ? 4 : 8 ) ;
		index = ( int )( head_random() % ( u_int )count ) ;
		MGS00_NewJohnReactionScatter( 64.0F, 120.0F,
			&work->model->worldMats[ 1 ].row[ 3 ],
			count, NULL, NULL, &direction, index, enabled ) ;
	}
}

static float head_parent_displacement( MGS00_HEAD_PARENT const *work )
{
	if( work->timer >= 0 )
		return ( float )( ( work->duration - work->timer ) / 5 ) * work->scale ;
	if( work->timer >= -100 )
		return ( float )( work->duration / 5 ) * work->scale ;
	if( work->timer >= -500 )
		return ( float )( work->duration / 5 ) * work->scale -
			( float )( ( -100 - work->timer ) / 5 ) *
			( work->scale / 10.0F ) ;
	return ( float )( work->duration / 5 ) * work->scale -
		( work->scale / 10.0F ) * 80.0F ;
}

static void HeadParentUpdate( void *object )

{
	MGS00_HEAD_PARENT *work = object ;

	FVECTOR displacement ;
	float displacementScale ;
	int previousTimer, joint ;

	if( !head_tables_fit_model( work->model ) ) return ;
	previousTimer = work->timer ;
	work->timer -= 5 ;
	if( previousTimer >= -500 && work->timer < -500 ){
		work->projectionData = MGS00_CreateJohnReactionProjectionData( work->model,
				work->modelId, work->projectionCount, 0 ) ;
		if( work->projectionData != NULL ){
			u_long handle ;

			HeadParentDisplaceProjection( work ) ;
			handle = MGS00_NewJohnReactionProjection( work->model,
				work->modelId, work->projectionData, work->projectionCount,
				STR_Strcode( ( u_char const * )"ash02_alpx2" ), 0x202020U ) ;
			ACT_AddChildActor( work->actor.handle, handle ) ;
		}
	}
	displacementScale = head_parent_displacement( work ) ;
	displacement = work->model->local.row[ 0 ] ;
	displacement.vx *= displacementScale ;
	displacement.vy *= displacementScale ;
	displacement.vz *= displacementScale ;
	for( joint = 0 ; joint < work->model->matrixCount ; joint++ ){
		u_short flags ;
		float factor ;

		flags = work->partFlags[ joint ] ;
		if( ( flags & 0x30U ) == 0 ) continue ;
		factor = work->partWeights[ joint ] ;
		if( ( flags & 0x10U ) != 0 ) factor = -factor ;
		work->model->worldMats[ joint ].m[ 3 ][ 0 ] += displacement.vx * factor ;
		work->model->worldMats[ joint ].m[ 3 ][ 1 ] += displacement.vy * factor ;
		work->model->worldMats[ joint ].m[ 3 ][ 2 ] += displacement.vz * factor ;
	}

	if( previousTimer * work->timer <= 0 ){
		if( head_native_trace_enabled() )
			fprintf( stderr,
				"[head-reaction] zero-cross frame=%u handle=%llx timer=%d->%d\n",
				ACT_FrameCount,
				( unsigned long long )work->actor.handle,
				previousTimer, work->timer ) ;
		head_parent_spawn_scatter( work, 3, 1 ) ;
		if( work->selectedPart >= 0 ){
			work->model->jointMask &=
				~( ( u_long64 )1 << work->selectedPart ) ;
			work->model->parts[ work->selectedPart ].flags = 0 ;
		}
		SD_Play3DObject( 4102, NULL, NULL,
			&work->model->local.row[ 3 ], NULL ) ;
	}
	if( work->timer < -3000 ) ACT_DestroyNode( &work->actor ) ;
}

static int HeadParentInit( MGS00_HEAD_PARENT *work, AN_MODEL *model,
	u_int modelId, int duration, u_int targetPartCode,
	FVECTOR const *direction, FVECTOR const *minimum,
	FVECTOR const *maximum, float scale, float range )

{
	FVECTOR line[ 3 ], hit, vertical ;
	COL_POLY *polygon ;
	int part ;

	if( !head_tables_fit_model( model ) ) return -1 ;
	work->model = model ;
	work->modelId = modelId ;
	work->timer = duration ;
	work->duration = duration ;
	work->direction = *direction ;
	work->minimum = *minimum ;
	work->maximum = *maximum ;
	work->partFlags = HeadPartFlags ;
	work->partWeights = HeadPartWeights ;
	work->scale = scale ;
	for( part = 0 ; part < model->n_parts ; part++ ){
		u_long handle ;

		if( ( u_int )model->parts[ part ].jointId == targetPartCode ){
			work->selectedPart = part ;
			break ;
		}
		if( ( model->jointMask & ( ( u_long64 )1 << part ) ) != 0 ) continue ;
		handle = HeadChildCreate( model, modelId, duration, part,
			direction, minimum, maximum, scale, range,
			HeadChildKind, HeadChildPriority ) ;
		if( handle != 0 ) ACT_AddChildActor( work->actor.handle, handle ) ;
	}
	head_parent_spawn_scatter( work, 7, 0 ) ;
	vertical = ( FVECTOR ){ 0.0F, -1.0F, 0.0F, 1.0F } ;
	line[ 0 ] = model->local.row[ 3 ] ;
	line[ 1 ] = line[ 0 ] ;
	line[ 1 ].vy -= 3000.0F ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	polygon = COL_LineCheck( line, &hit, 0 ) ;
	if( polygon != NULL ){
		MGS00_NewBloodDecal( 500.0F, &hit, &vertical, polygon,
			1, 4, 4, 1, STR_Strcode( ( u_char const * )"ash02_alpx2" ) ) ;
	}
	SD_Play3DObject( 4102, NULL, NULL,
		&model->local.row[ 3 ], NULL ) ;
	SD_Play3DObject( 4114, NULL, NULL,
		&model->local.row[ 3 ], NULL ) ;
	return 0 ;
}

static void HeadParentDestroy( void *object, u_long flags )

{
	MGS00_HEAD_PARENT *work = object ;

	if( head_native_trace_enabled() )
		fprintf( stderr,
			"[head-reaction] parent-destroy frame=%u handle=%llx selected=%d timer=%d\n",
			ACT_FrameCount, ( unsigned long long )work->actor.handle,
			work->selectedPart, work->timer ) ;
	work->actor.vtable = &HeadParentVtable ;
	if( work->projectionData != NULL )
		MGS00_JohnReleaseReactionProjectionData( work->projectionData ) ;
	if( work->selectedPart >= 0 ){
		work->model->jointMask |=
			( ( u_long64 )1 << work->selectedPart ) ;
		work->model->parts[ work->selectedPart ].flags = 1 ;
	}
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

u_long MGS00_NewJohnHeadEffect( AN_MODEL *model, u_int modelId,
	int duration, u_int targetPartCode, FVECTOR const *direction,
	FVECTOR const *minimum, FVECTOR const *maximum, float scale, float range,
	u_char kind, u_char priority )
{
	MGS00_HEAD_PARENT *work ;
	u_long handle ;

	if( !head_tables_fit_model( model ) ) return 0 ;
	HeadChildKind = kind ;
	HeadChildPriority = priority ;
	work = ( MGS00_HEAD_PARENT * )MEM_Alloc(
		MGS00_HEAD_PARENT_SIZE, 2, 0x10 ) ;
	if( work != NULL ) HeadParentConstruct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, kind, priority, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( HeadParentInit( work, model, modelId, duration, targetPartCode,
		direction, minimum, maximum, scale, range ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( head_native_trace_enabled() )
		fprintf( stderr,
			"[head-reaction] parent-create frame=%u handle=%llx target=%08x selected=%d duration=%d parts=%d mask=%016llx\n",
			ACT_FrameCount, ( unsigned long long )handle, targetPartCode,
			work->selectedPart, duration, model->n_parts,
			( unsigned long long )model->jointMask ) ;
	return handle ;
}
