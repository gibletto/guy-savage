#include "John_reaction_effects.h"
#include "stage_math.h"
#include "model_binding.h"
#include "overlay_helpers.h"
#include "frame_feedback_joint.h"
#include "frame_feedback_effects.h"
#include "frame_feedback_impact.h"
#include "../../game/game.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"

#include <stddef.h>
#include <math.h>
#include <string.h>

#define MGS00_REACTION_CACHE_MAX	64

typedef struct _MGS00_REACTION_JOINT_WORK {
	ACT_NODE	actor ;
	AN_MODEL	*model ;
	MGS00_REACTION_BINDING	*binding ;
	FMATRIX		*source ;
	FMATRIX		*rotation ;
	int		duration0 ;
	int		duration1 ;
	int		joint ;
	int		reserved5c ;
} MGS00_REACTION_JOINT_WORK ;

typedef struct _MGS00_REACTION_CACHE_ENTRY {
	AN_MODEL_DEFINITION const *fileData ;
	int		partIndex ;
	int		streamCount ;
	int		*unitVertexCount ;
	u_char		*stream ;
} MGS00_REACTION_CACHE_ENTRY ;

typedef char mgs00_reaction_packet_layout_check[
	sizeof( AN_MESH_PACKET ) == 0x8 + 6 * sizeof( void * ) &&
	offsetof( AN_MESH_PACKET, stream ) == 0x8 + 4 * sizeof( void * ) &&
	sizeof( AN_SKIN_PACKET ) == 0x10 + 4 * sizeof( void * ) &&
	offsetof( AN_SKIN_PACKET, stream ) == 0x10 + 3 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_reaction_joint_layout_check[
	sizeof( MGS00_REACTION_JOINT_WORK ) == 0x28 + 14 * sizeof( void * ) ? 1 : -1 ] ;

static MGS00_REACTION_CACHE_ENTRY ReactionCache[
	MGS00_REACTION_CACHE_MAX ] ;
static int ReactionCacheCount ;
static MGS00_REACTION_BINDING *ReactionBindings ;

static void ReactionJointNoOp( void *work ) ;
static void ReactionJointRelease( void *object,
	u_long flags ) ;
static void ReactionCacheNoOp( void *work ) ;
static void ReactionCacheRelease( void *object, u_long flags ) ;

static ACT_VTABLE const ReactionJointVtable = {
	.destroy = ReactionJointRelease,
	.update = ReactionJointNoOp
} ;
static ACT_VTABLE const ReactionCacheVtable = {
	.destroy = ReactionCacheRelease,
	.update = ReactionCacheNoOp
} ;

static int reaction_packet_qwords( int count, int copies )
{
	return ( count * copies + 1 ) / 2 ;
}

static AN_CVD_MODEL const *reaction_find_definition_entry(
	AN_CVD const *definition, int id )
{
	AN_CVD_MODEL const *entry ;
	int i ;

	entry = definition->models ;
	for( i = 0 ; i < definition->modelCount ; i++, entry++ ){
		if( entry->id == id ) return entry ;
	}
	return NULL ;
}

static int reaction_unit_qwords( AN_MODEL_UNIT const *unit,
	int copies, int selectFormat )
{
	int i, total, count, stride, words ;
	u_char const *stream ;

	total = 0 ;
	if( copies < 1 || copies > 2 || unit->n_packs < 0 ||
	    ( unit->n_packs != 0 && unit->packs == NULL ) ) return -1 ;
	for( i = 0 ; i < unit->n_packs ; i++ ){
		if( !selectFormat || ( unit->mdlFlags & 15 ) == 0 ){
			count = unit->meshPackets[ i ].vertexCount ;
			stride = unit->meshPackets[ i ].stride ;
			stream = unit->meshPackets[ i ].stream ;
		}else if( ( unit->mdlFlags & 15 ) == 1 ){
			count = unit->skinPackets[ i ].vertexCount ;
			stride = unit->skinPackets[ i ].stride ;
			stream = unit->skinPackets[ i ].stream ;
		}else return -1 ;
		if( count < 0 || count > ( INT_MAX - 1 ) / copies ||
		    stride < 3 || stride > INT_MAX / 8 ||
		    ( count != 0 && ( stream == NULL ||
		      count > INT_MAX / ( stride * 8 ) ) ) ) return -1 ;
		words = reaction_packet_qwords( count, copies ) ;
		if( words > INT_MAX - total ) return -1 ;
		total += words ;
	}
	return total ;
}

static void reaction_copy_packet( u_char **destination0, u_char **destination1,
	u_char const *source, int stride, int count, int phase, int copies )
{
	int i, copy ;

	for( i = 0 ; i < count ; i++ ){
		for( copy = 0 ; copy < copies ; copy++ ){
			memcpy( *destination0, source + ( phase + copy ) * 8, 8 ) ;
			memcpy( *destination1, source + ( phase + copy ) * 8, 8 ) ;
			*destination0 += 8 ;
			*destination1 += 8 ;
		}
		source += stride * 8 ;
	}
	if( ( count * copies & 1 ) != 0 ){
		*destination0 += 8 ;
		*destination1 += 8 ;
	}
}

static void reaction_copy_unit( AN_MODEL_UNIT const *unit,
	u_char **destination0, u_char **destination1, int phase, int copies,
	int selectFormat )
{
	int i ;

	if( !selectFormat || ( unit->mdlFlags & 0xfU ) == 0 ){
		for( i = 0 ; i < unit->n_packs ; i++ ){
			reaction_copy_packet( destination0, destination1,
				unit->meshPackets[ i ].stream, unit->meshPackets[ i ].stride,
				unit->meshPackets[ i ].vertexCount, phase, copies ) ;
		}
	}else if( ( unit->mdlFlags & 0xfU ) == 1 ){
		AN_SKIN_PACKET const *packet ;

		packet = unit->skinPackets ;
		for( i = 0 ; i < unit->n_packs ; i++ ){
			reaction_copy_packet( destination0, destination1,
				packet[ i ].stream, packet[ i ].stride,
				packet[ i ].vertexCount, phase, copies ) ;
		}
	}
}

MGS00_REACTION_BINDING *MGS00_ReactionBindingCreate( AN_MODEL *model,
	AN_CVD const *definition, int entryId, u_int flags )

{
	MGS00_REACTION_BINDING *binding ;
	AN_MODEL_UNIT *unit ;
	MGS00_REACTION_UNIT_BINDING *record ;
	u_char *destination0, *destination1 ;
	int copies, phase, partIndex, i, qwords, selectFormat, matches, words ;
	u_int bytes ;

	if( !MGS00_ModelCvdMapValid( model, definition ) ||
	    reaction_find_definition_entry( definition, entryId ) == NULL ||
	    model->n_parts <= 0 || model->parts == NULL ) return NULL ;
	partIndex = -1 ;
	for( i = 0 ; i < model->n_parts ; i++ ){
		if( ( u_int )model->parts[ i ].jointId == ( u_int )entryId ){
			partIndex = i ; break ;
		}
	}
	if( partIndex < 0 ) return NULL ;
	copies = ( ( flags & 2U ) != 0 ) + ( flags & 1U ) ;
	phase = ( flags & 1U ) == 0 ;
	selectFormat = ( int )model->createFlags >= 0 ;
	qwords = 0 ; matches = 0 ; unit = model->units ;
	for( i = 0 ; i < model->n_units ; i++ ){
		if( unit[ i ].matchedPart != partIndex ) continue ;
		words = reaction_unit_qwords( &unit[ i ], copies, selectFormat ) ;
		if( words < 0 || words > INT_MAX - qwords ) return NULL ;
		qwords += words ; matches++ ;
	}
	if( qwords == 0 || ( u_int )qwords > UINT_MAX / 32 ||
	    ( u_int )matches > UINT_MAX / sizeof( *record ) ) return NULL ;
	binding = MEM_Alloc( sizeof( *binding ), 2, 16 ) ;
	if( binding == NULL ) return NULL ;
	memset( binding, 0, sizeof( *binding ) ) ;
	binding->units = MEM_Alloc( matches * sizeof( *record ), 2, 16 ) ;
	if( binding->units == NULL ){
		MEM_Free( binding ) ; return NULL ;
	}
	bytes = ( u_int )qwords * 16 ;
	binding->stream[ 0 ] = MEM_Alloc( bytes *
		( ( flags & 0x8000U ) == 0 ? 2 : 1 ), 2, 16 ) ;
	if( binding->stream[ 0 ] == NULL ){
		MEM_Free( binding->units ) ; MEM_Free( binding ) ; return NULL ;
	}
	binding->stream[ 1 ] = binding->stream[ 0 ] +
		( ( flags & 0x8000U ) == 0 ? bytes : 0 ) ;
	binding->model = model ; binding->partIndex = partIndex ;
	binding->copyCount = ( u_short )copies ;
	binding->phase = ( u_short )phase ;
	binding->unitCount = matches ;
	binding->previousModelFlag = model->createFlags & 0x40U ;
	destination0 = binding->stream[ 0 ] ; destination1 = binding->stream[ 1 ] ;
	record = binding->units ;
	for( i = 0 ; i < model->n_units ; i++ ){
		if( unit[ i ].matchedPart != partIndex ) continue ;
		record->unit = &unit[ i ] ;
		record->previousStream = unit[ i ].bindingStream ;
		record->previousPhase = unit[ i ].bindingPhase ;
		record->previousCopies = unit[ i ].bindingCopies ;
		record->stream[ 0 ] = destination0 ; record->stream[ 1 ] = destination1 ;
		reaction_copy_unit( &unit[ i ], &destination0, &destination1,
			phase, copies, selectFormat ) ;
		record++ ;
	}
	for( i = 0 ; i < matches ; i++ ){
		record = &binding->units[ i ] ;
		record->unit->bindingStream = record->stream[ 1 ] ;
		record->unit->bindingPhase = binding->phase ;
		record->unit->bindingCopies = binding->copyCount ;
	}
	model->createFlags |= 0x40U ;
	binding->next = ReactionBindings ; ReactionBindings = binding ;
	return binding ;
}

void MGS00_ReactionBindingUpdate( MGS00_REACTION_BINDING *binding )

{
	MGS00_REACTION_UNIT_BINDING *record ;
	int i ;

	for( i = 0 ; i < binding->unitCount ; i++ ){
		record = &binding->units[ i ] ;
		record->unit->bindingStream = record->stream[ binding->streamIndex ] ;
		record->unit->bindingPhase = binding->phase ;
		record->unit->bindingCopies = binding->copyCount ;
	}
	binding->streamIndex = 1 - binding->streamIndex ;
}

void MGS00_ReactionBindingRefresh( MGS00_REACTION_BINDING *binding )

{
	binding->streamIndex = 1 - binding->streamIndex ;
	MGS00_ReactionBindingUpdate( binding ) ;
}

static void ReactionBindingUninstall( MGS00_REACTION_BINDING *binding )

{
	MGS00_REACTION_BINDING **link, *other ;
	MGS00_REACTION_UNIT_BINDING *record, *saved ;
	int i, j, hasBinding ;

	hasBinding = 0 ;
	for( link = &ReactionBindings ; *link != NULL ; ){
		other = *link ;
		if( other == binding ){
			*link = other->next ; continue ;
		}
		if( other->model == binding->model ){
			hasBinding = 1 ;
			other->previousModelFlag &= binding->previousModelFlag ;
			for( i = 0 ; i < binding->unitCount ; i++ ){
				record = &binding->units[ i ] ;
				for( j = 0 ; j < other->unitCount ; j++ ){
					saved = &other->units[ j ] ;
					if( saved->unit == record->unit &&
					    ( saved->previousStream == record->stream[ 0 ] ||
					      saved->previousStream == record->stream[ 1 ] ) ){
						saved->previousStream = record->previousStream ;
						saved->previousPhase = record->previousPhase ;
						saved->previousCopies = record->previousCopies ;
					}
				}
			}
		}
		link = &other->next ;
	}
	for( i = 0 ; i < binding->unitCount ; i++ ){
		record = &binding->units[ i ] ;
		if( record->unit->bindingStream == record->stream[ 0 ] ||
		    record->unit->bindingStream == record->stream[ 1 ] ){
			record->unit->bindingStream = record->previousStream ;
			record->unit->bindingPhase = record->previousPhase ;
			record->unit->bindingCopies = record->previousCopies ;
		}
	}
	if( !hasBinding ) binding->model->createFlags =
		( binding->model->createFlags & ~0x40U ) | binding->previousModelFlag ;
}

void MGS00_ReactionBindingRelease( MGS00_REACTION_BINDING *binding )

{
	if( binding == NULL ) return ;
	ReactionBindingUninstall( binding ) ;
	MEM_Free( binding->stream[ 0 ] ) ;
	MEM_Free( binding->units ) ;
	MEM_Free( binding ) ;
}

static int reaction_vertex_weight( u_char const *vertex )
{
	AN_MESH_VERTEX const *view ;

	view = ( AN_MESH_VERTEX const * )vertex ;
	return view->normalWeight.w ;
}

/* A reaction binding draws a part as rigid chunks, one per joint: a
   triangle survives only when all three vertices belong to a single joint
   and it is the same joint. Anything blended, or spanning two joints, would
   stretch between joints that the reaction moves apart. */
static void reaction_mark_type0( AN_MODEL_UNIT *unit )
{
	int packetIndex, vertexIndex, vertexNo, kind, prior1, prior2 ;
	AN_PACKED_VECTOR *output ;

	output = ( AN_PACKED_VECTOR * )unit->bindingStream ;
	vertexNo = 0 ; prior1 = -1 ; prior2 = -1 ;
	for( packetIndex = 0 ; packetIndex < unit->n_packs ; packetIndex++ ){
		AN_MESH_PACKET const *packet ;
		AN_MESH_VERTEX const *vertex ;
		u_char const *input ;

		packet = &unit->meshPackets[ packetIndex ] ; input = packet->stream ;
		for( vertexIndex = 0 ; vertexIndex < packet->vertexCount ; vertexIndex++ ){
			int weight ;

			vertex = ( AN_MESH_VERTEX const * )input ;
			weight = reaction_vertex_weight( input ) ;
			if( weight == 4096 ) kind = unit->paletteIndex[ 0 ] ;
			else if( weight == 0 ) kind = unit->paletteIndex[ vertex->textureJoint.w / 4 ] ;
			else kind = -1 ;
			if( vertexNo >= 2 && ( output->flags & 0x8000U ) == 0 &&
				( kind < 0 || kind != prior1 || kind != prior2 ) ) output->flags |= 0x8000U ;
			prior2 = prior1 ; prior1 = kind ;
			input += packet->stride * 8 ; output++ ; vertexNo++ ;
		}
		if( ( packet->vertexCount & 1 ) != 0 ){
			output++ ; vertexNo++ ;
		}
	}
}

static int ReactionJointMapStreams( MGS00_REACTION_JOINT_WORK *work )

{
	MGS00_REACTION_CACHE_ENTRY *cache ;
	AN_MODEL_UNIT *unit ;
	AN_MODEL *model ;
	u_char *destination ;
	int i, matchCount, matchIndex, totalQwords ;

	model = work->model ; cache = NULL ;
	for( i = 0 ; i < ReactionCacheCount ; i++ ){
		if( ReactionCache[ i ].fileData == model->fileData &&
			ReactionCache[ i ].partIndex == work->binding->partIndex ){
			cache = &ReactionCache[ i ] ;
			break ;
		}
	}
	unit = model->units ;
	if( cache == NULL ){
		if( ReactionCacheCount >= MGS00_REACTION_CACHE_MAX ){
			for( i = 0 ; i < ReactionCacheCount ; i++ ){
				MEM_Free( ReactionCache[ i ].unitVertexCount ) ;
				MEM_Free( ReactionCache[ i ].stream ) ;
			}
			ReactionCacheCount = 0 ;
		}
		cache = &ReactionCache[ ReactionCacheCount ] ;
		cache->fileData = model->fileData ;
		cache->partIndex = work->binding->partIndex ;
		cache->streamCount = 0 ; cache->unitVertexCount = NULL ;
		cache->stream = NULL ;
		matchCount = 0 ;
		for( i = 0 ; i < model->n_units ; i++ )
			if( unit[ i ].matchedPart == work->binding->partIndex ) matchCount++ ;
		cache->unitVertexCount = MEM_Alloc( matchCount * sizeof( *cache->unitVertexCount ),
			2, 0x10 ) ;
		if( cache->unitVertexCount == NULL ) return -1 ;
		totalQwords = 0 ; matchIndex = 0 ;
		for( i = 0 ; i < model->n_units ; i++ ){
			int qwords ;

			if( unit[ i ].matchedPart != work->binding->partIndex ) continue ;
			if( ( unit[ i ].mdlFlags & 0xfU ) == 0 ) reaction_mark_type0( &unit[ i ] ) ;
			else if( ( unit[ i ].mdlFlags & 0xfU ) == 1 ){
				int q ;
				AN_PACKED_VECTOR *vertices ;

				qwords = reaction_unit_qwords( &unit[ i ],
					work->binding->copyCount, 1 ) ;
				vertices = ( AN_PACKED_VECTOR * )
					unit[ i ].bindingStream ;
				for( q = 0 ; q < qwords * 2 ; q++ )
					vertices[ q ].flags |= 0x8000U ;
			}
			qwords = 0 ;
			if( ( unit[ i ].mdlFlags & 0xfU ) == 0 ||
				( unit[ i ].mdlFlags & 0xfU ) == 1 ) qwords =
				reaction_unit_qwords( &unit[ i ], work->binding->copyCount, 1 ) ;
			cache->unitVertexCount[ matchIndex++ ] = qwords * 2 ;
			totalQwords += qwords * 2 ;
		}
		cache->streamCount = totalQwords ;
		cache->stream = MEM_Alloc( totalQwords * 8, 2, 0x10 ) ;
		if( cache->stream == NULL ){
			MEM_Free( cache->unitVertexCount ) ; cache->unitVertexCount = NULL ;
			return -1 ;
		}
		destination = cache->stream ; matchIndex = 0 ;
		for( i = 0 ; i < model->n_units ; i++ ){
			if( unit[ i ].matchedPart != work->binding->partIndex ) continue ;
			if( cache->unitVertexCount[ matchIndex ] > 0 ){
				memcpy( destination, unit[ i ].bindingStream,
					cache->unitVertexCount[ matchIndex ] * 8 ) ;
			}
			destination += cache->unitVertexCount[ matchIndex++ ] * 8 ;
		}
		if( ReactionCacheCount == 0 ){
			ACT_NODE *owner ;

			owner = MEM_Alloc( sizeof( *owner ), 2, 0x10 ) ;
			if( owner == NULL ){
				MEM_Free( cache->stream ) ; MEM_Free( cache->unitVertexCount ) ;
				cache->stream = NULL ; cache->unitVertexCount = NULL ; return -1 ;
			}
			ACT_InitNodeBase( owner ) ; owner->vtable = &ReactionCacheVtable ;
			if( ACT_CreateNode( owner, 6, 0x80, 0 ) == 0 ){
				MEM_Free( owner ) ;
				MEM_Free( cache->stream ) ; MEM_Free( cache->unitVertexCount ) ;
				cache->stream = NULL ; cache->unitVertexCount = NULL ; return -1 ;
			}
		}
		ReactionCacheCount++ ;
	}else{
		u_char *source ;

		source = cache->stream ;
		matchIndex = 0 ;
		for( i = 0 ; i < model->n_units ; i++ ){
			if( unit[ i ].matchedPart != work->binding->partIndex ) continue ;
			if( cache->unitVertexCount[ matchIndex ] > 0 ){
				memcpy( unit[ i ].bindingStream, source,
					cache->unitVertexCount[ matchIndex ] * 8 ) ;
				source += cache->unitVertexCount[ matchIndex ] * 8 ;
			}
			matchIndex++ ;
		}
	}
	MGS00_ReactionBindingUpdate( work->binding ) ;
	return 0 ;
}

static void ReactionJointConstruct( MGS00_REACTION_JOINT_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ; work->actor.vtable = &ReactionJointVtable ;
	work->rotation = NULL ; work->model = NULL ; work->binding = NULL ;
	work->reserved5c = 0 ; work->source = NULL ; work->joint = 0 ;
}

static int ReactionJointInit( MGS00_REACTION_JOINT_WORK *work,
	AN_MODEL *model, u_int modelId, int duration, int joint,
	FMATRIX *source, FMATRIX *rotation )

{
	AN_MDC_DEF *file ;
	AN_CVD const *definition ;
	int entryId ;

	if( model == NULL || model->mdcData == NULL || joint < 0 ||
	    joint >= model->n_parts || joint >= model->mdcData->n_parts ||
	    model->mdcData->partSrc == NULL ) return -1 ;
	work->source = source ; work->rotation = rotation ; work->joint = joint ;
	work->model = model ; file = model->mdcData ;
	definition = DG_GetCvd( modelId ) ;
	entryId = file->partSrc[ joint ].jointId ;
	work->binding = MGS00_ReactionBindingCreate( model, definition, entryId, 0x8001U ) ;
	if( work->binding == NULL ) return -1 ;
	work->duration0 = duration ; work->duration1 = duration ;
	return ReactionJointMapStreams( work ) < 0 ? -1 : 0 ;
}

static void ReactionJointNoOp( void *work )

{
	( void )work ;
}

static void ReactionJointReleaseNoOp( void *work )
{
	( void )work ;
}

static void ReactionJointRelease( void *object,
	u_long flags )

{
	MGS00_REACTION_JOINT_WORK *work = object ;

	work->actor.vtable = &ReactionJointVtable ;
	ReactionJointReleaseNoOp( work ) ;
	if( work->binding != NULL ) MGS00_ReactionBindingRelease( work->binding ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

static void ReactionCacheNoOp( void *work )
{
	( void )work ;
}

static void ReactionCacheRelease( void *object, u_long flags )

{
	ACT_NODE *work = object ;

	int i ;

	work->vtable = &ReactionCacheVtable ;
	if( GM_ChangeResident != 0 ){
		for( i = 0 ; i < ReactionCacheCount ; i++ ){
			MEM_Free( ReactionCache[ i ].unitVertexCount ) ;
			MEM_Free( ReactionCache[ i ].stream ) ;
		}
		ReactionCacheCount = 0 ;
	}
	ACT_ReleaseNode( work, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( work->flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

u_long MGS00_NewJohnReactionJointModel( AN_MODEL *model, u_int modelId,
	int duration, int joint, FMATRIX *source, FMATRIX *rotation )

{
	MGS00_REACTION_JOINT_WORK *work ;
	u_long handle ;

	work = MEM_Alloc( sizeof( *work ), 2, 0x10 ) ;
	if( work != NULL ) ReactionJointConstruct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 6, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	if( ReactionJointInit( work, model, modelId, duration, joint, source,
		rotation ) < 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	return handle ;
}

typedef struct _MGS00_SEVER_JOINT_WORK {
	ACT_NODE	actor ;
	FVECTOR		start ;
	FVECTOR		end ;
	FVECTOR		direction ;
	FVECTOR		cross ;
	AN_PACKED_VECTOR	*offset ;
	AN_MODEL	*model ;
	MGS00_REACTION_BINDING	*binding ;
	u_char		*side ;
	u_char		*choice ;
	float		scale ;
	int		selectedCount ;
	int		duration ;
	int		timer ;
	int		joint ;
	int		burstCooldown ;
} MGS00_SEVER_JOINT_WORK ;

typedef char mgs00_sever_stream_unit_layout_check[
	sizeof( AN_MODEL_UNIT ) == 0x20 + 12 * sizeof( void * ) ? 1 : -1 ] ;
static void SeverJointUpdate( void *object ) ;
static void SeverJointRelease( void *object, u_long flags ) ;

static ACT_VTABLE const SeverJointVtable = {
	.destroy = SeverJointRelease,
	.update = SeverJointUpdate
} ;

static void sever_transform_direction( FVECTOR *destination,
	FMATRIX const *matrix, FVECTOR const *source )
{
	destination->vx = matrix->m[ 0 ][ 0 ] * source->vx +
		matrix->m[ 1 ][ 0 ] * source->vy + matrix->m[ 2 ][ 0 ] * source->vz ;
	destination->vy = matrix->m[ 0 ][ 1 ] * source->vx +
		matrix->m[ 1 ][ 1 ] * source->vy + matrix->m[ 2 ][ 1 ] * source->vz ;
	destination->vz = matrix->m[ 0 ][ 2 ] * source->vx +
		matrix->m[ 1 ][ 2 ] * source->vy + matrix->m[ 2 ][ 2 ] * source->vz ;
}

static void sever_transform_point( FVECTOR *destination,
	FMATRIX const *matrix, FVECTOR const *source )
{
	FVECTOR input ;

	input = *source ; source = &input ;
	destination->vx = matrix->m[ 0 ][ 0 ] * source->vx +
		matrix->m[ 1 ][ 0 ] * source->vy + matrix->m[ 2 ][ 0 ] * source->vz +
		matrix->m[ 3 ][ 0 ] * source->vw ;
	destination->vy = matrix->m[ 0 ][ 1 ] * source->vx +
		matrix->m[ 1 ][ 1 ] * source->vy + matrix->m[ 2 ][ 1 ] * source->vz +
		matrix->m[ 3 ][ 1 ] * source->vw ;
	destination->vz = matrix->m[ 0 ][ 2 ] * source->vx +
		matrix->m[ 1 ][ 2 ] * source->vy + matrix->m[ 2 ][ 2 ] * source->vz +
		matrix->m[ 3 ][ 2 ] * source->vw ;
	destination->vw = matrix->m[ 0 ][ 3 ] * source->vx +
		matrix->m[ 1 ][ 3 ] * source->vy + matrix->m[ 2 ][ 3 ] * source->vz +
		matrix->m[ 3 ][ 3 ] * source->vw ;
}

static int SeverJointClassify( FMATRIX const *matrix,
	AN_SKELETON const *vertex, AN_PACKED_VECTOR const *packed,
	FVECTOR const *dotDirection, FVECTOR const *subtractPoint )

{
	FVECTOR point ;
	float dot ;

	point.vx = ( float )packed->x / 16.0F - vertex->boundOffset.vx ;
	point.vy = ( float )packed->y / 16.0F - vertex->boundOffset.vy ;
	point.vz = ( float )packed->z / 16.0F - vertex->boundOffset.vz ;

	point.vw = 1.0F ;
	sever_transform_point( &point, matrix, &point ) ;
	point.vx -= subtractPoint->vx ; point.vy -= subtractPoint->vy ;
	point.vz -= subtractPoint->vz ;
	dot = point.vx * dotDirection->vx + point.vy * dotDirection->vy +
		point.vz * dotDirection->vz ;
	return dot >= 0.0F ? 1 : 2 ;
}

static void SeverJointBuildOffsets( MGS00_SEVER_JOINT_WORK *work )

{
	FMATRIX inverse ;
	FVECTOR offset ;
	float phase, durationLimit ;
	int i ;

	phase = ( float )( ( work->duration - work->timer ) / 5 ) ;
	durationLimit = ( float )work->duration / 5.0F ;
	if( durationLimit < phase ) phase = durationLimit ;
	for( i = 0 ; i < work->model->matrixCount ; i++ ){
		MT_InversMatrix( &inverse, &work->model->worldMats[ i ] ) ;
		sever_transform_direction( &offset, &inverse, &work->cross ) ;
		offset.vx *= phase ; offset.vy *= phase ; offset.vz *= phase ;
		work->offset[ i ].x = ( short )( offset.vx * 16.0F ) ;
		work->offset[ i ].y = ( short )( offset.vy * 16.0F ) ;
		work->offset[ i ].z = ( short )( offset.vz * 16.0F ) ;
	}
}

static int sever_packet_count( AN_MODEL_UNIT const *unit )
{
	AN_MESH_PACKET const *packet ;
	AN_SKIN_PACKET const *packet16 ;
	int i, total ;

	total = 0 ;
	if( ( unit->mdlFlags & 0xfU ) == 0 ){
		packet = unit->meshPackets ;
		for( i = 0 ; i < unit->n_packs ; i++ ) total += packet[ i ].vertexCount ;
	}else if( ( unit->mdlFlags & 0xfU ) == 1 ){
		packet16 = unit->skinPackets ;
		for( i = 0 ; i < unit->n_packs ; i++ ) total += packet16[ i ].vertexCount ;
	}
	return total ;
}

static int sever_unit_joints_valid( AN_MODEL const *model,
	AN_MODEL_UNIT const *unit )
{
	AN_MESH_PACKET const *mesh ;
	AN_SKIN_PACKET const *skin ;
	AN_MESH_VERTEX const *vertex ;
	AN_SKIN_VERTEX const *skinVertex ;
	u_char const *stream ;
	int packet, i, component, index, joint, count, stride ;
	float maximum ;

	for( packet = 0 ; packet < unit->n_packs ; packet++ ){
		if( ( unit->mdlFlags & 15 ) == 0 ){
			mesh = &unit->meshPackets[ packet ] ;
			count = mesh->vertexCount ; stride = mesh->stride ; stream = mesh->stream ;
			if( count < 3 || stride < 3 ) return 0 ;
			for( i = 0 ; i < count ; i++, stream += stride * 8 ){
				vertex = ( AN_MESH_VERTEX const * )stream ;
				index = vertex->textureJoint.w / 4 ;
				if( vertex->normalWeight.w <= 2048 && ( index < 0 || index >= 8 ) ) return 0 ;
				joint = AN_MeshVertexJoint( unit->paletteIndex, vertex ) ;
				if( joint >= model->matrixCount ) return 0 ;
			}
		}else if( ( unit->mdlFlags & 15 ) == 1 ){
			skin = &unit->skinPackets[ packet ] ;
			count = skin->vertexCount ; stride = skin->stride ; stream = skin->stream ;
			if( count < 3 || stride < 6 ) return 0 ;
			for( i = 0 ; i < count ; i++, stream += stride * 8 ){
				skinVertex = ( AN_SKIN_VERTEX const * )stream ;
				maximum = 0.0F ; component = 0 ;
				for( index = 0 ; index < 4 ; index++ ){
					if( maximum < skinVertex->weights.component[ index ] ){
						maximum = skinVertex->weights.component[ index ] ; component = index ;
					}
				}
				index = skinVertex->influence[ component ].w / 4 ;
				if( index < 0 || index >= 8 || skin->paletteIndex[ index ] >= model->matrixCount ) return 0 ;
			}
		}else return 0 ;
	}
	return 1 ;
}

static void SeverJointMarkStream( MGS00_SEVER_JOINT_WORK *work )

{
	AN_MODEL_UNIT const *unit ;
	AN_MESH_PACKET const *packet ;
	AN_SKIN_PACKET const *packet16 ;
	u_char *side ;
	int group, packetIndex, vertex, cooldown ;

	side = work->side ; cooldown = 0 ;
	for( group = 0 ; group < work->model->n_units ; group++ ){
		unit = &work->model->units[ group ] ;
		if( unit->matchedPart != work->binding->partIndex ) continue ;
		if( ( unit->mdlFlags & 0xfU ) == 0 ){
			packet = unit->meshPackets ;
			{
			u_char *destination ;
			destination = unit->bindingStream ;
			for( packetIndex = 0 ; packetIndex < unit->n_packs ; packetIndex++ ){
				AN_PACKED_VECTOR *stream = ( AN_PACKED_VECTOR * )destination ;
				for( vertex = 0 ; vertex < packet[ packetIndex ].vertexCount - 2 ; vertex++ ){
					u_short *flag = &stream[ 2 ].flags ;
					if( ( *flag & 0x8000U ) == 0 &&
						( ( side[ 0 ] & 0xfU ) != ( side[ 1 ] & 0xfU ) ||
						  ( side[ 0 ] & 0xfU ) != ( side[ 2 ] & 0xfU ) ) ){
						*flag |= 0x8000U ;
						if( cooldown == 0 ){
							cooldown = 16 ; side[ 0 ] |= 0x10U ; side[ 1 ] |= 0x10U ;
							side[ 2 ] |= 0x10U ;
						}else cooldown-- ;
					}
					stream++ ; side++ ;
				}
				side += 2 ;
				destination += ( packet[ packetIndex ].vertexCount +
					( packet[ packetIndex ].vertexCount & 1 ) ) * 8 ;
			}
			}
		}else if( ( unit->mdlFlags & 0xfU ) == 1 ){
			packet16 = unit->skinPackets ;
			{
			u_char *destination ;
			destination = unit->bindingStream ;
			for( packetIndex = 0 ; packetIndex < unit->n_packs ; packetIndex++ ){
				AN_PACKED_VECTOR *stream = ( AN_PACKED_VECTOR * )destination ;
				for( vertex = 0 ; vertex < packet16[ packetIndex ].vertexCount - 2 ; vertex++ ){
					u_short *flag = &stream[ 2 ].flags ;
					if( ( *flag & 0x8000U ) == 0 &&
						( ( side[ 0 ] & 0xfU ) != ( side[ 1 ] & 0xfU ) ||
						  ( side[ 0 ] & 0xfU ) != ( side[ 2 ] & 0xfU ) ) ){
						*flag |= 0x8000U ;
						if( cooldown == 0 ){
							cooldown = 16 ; side[ 0 ] |= 0x10U ; side[ 1 ] |= 0x10U ;
							side[ 2 ] |= 0x10U ;
						}else cooldown-- ;
					}
					stream++ ; side++ ;
				}
				side += 2 ;
				destination += ( packet16[ packetIndex ].vertexCount +
					( packet16[ packetIndex ].vertexCount & 1 ) ) * 8 ;
			}
			}
		}
	}
}

static void SeverJointSelectPacket( MGS00_SEVER_JOINT_WORK *work,
	AN_MODEL_UNIT const *unit,
	u_char const *stream, int count, int stride, int *index )
{
	int vertex ;

	for( vertex = 0 ; vertex < count ; vertex++ ){
		AN_MESH_VERTEX const *source ;
		u_char choice ;

		source = ( AN_MESH_VERTEX const * )stream ;
		choice = ( u_char )AN_MeshVertexJoint( unit->paletteIndex, source ) ;
		work->choice[ *index ] = choice ;
		work->side[ *index ] = ( u_char )SeverJointClassify(
			&work->model->worldMats[ choice ], &work->model->skeleton[ choice ],
			&source->position,
			&work->cross, &work->end ) ;
		( *index )++ ; stream += stride * 8 ;
	}
}

static void SeverJointSelectPacket16( MGS00_SEVER_JOINT_WORK *work,
	AN_SKIN_PACKET const *packet,
	u_char const *stream, int *index )
{
	int vertex ;

	for( vertex = 0 ; vertex < packet->vertexCount ; vertex++ ){
		AN_SKIN_VERTEX const *source ;
		u_char choice ;

		source = ( AN_SKIN_VERTEX const * )stream ;
		choice = ( u_char )AN_SkinVertexJoint( packet, source ) ;
		work->choice[ *index ] = choice ;
		work->side[ *index ] = ( u_char )SeverJointClassify(
			&work->model->worldMats[ choice ], &work->model->skeleton[ choice ], &source->position,
			&work->cross, &work->end ) ;
		( *index )++ ; stream += packet->stride * 8 ;
	}
}

static void SeverJointSelectVertices( MGS00_SEVER_JOINT_WORK *work )
{
	AN_MODEL_UNIT const *unit ;
	AN_MESH_PACKET const *packet ;
	AN_SKIN_PACKET const *packet16 ;
	int group, packetIndex, index ;

	index = 0 ;
	for( group = 0 ; group < work->model->n_units ; group++ ){
		unit = &work->model->units[ group ] ;
		if( unit->matchedPart != work->binding->partIndex ) continue ;
		if( ( unit->mdlFlags & 0xfU ) == 0 ){
			packet = unit->meshPackets ;
			for( packetIndex = 0 ; packetIndex < unit->n_packs ; packetIndex++ )
				SeverJointSelectPacket( work, unit, packet[ packetIndex ].stream,
					packet[ packetIndex ].vertexCount, packet[ packetIndex ].stride,
					&index ) ;
		}else if( ( unit->mdlFlags & 0xfU ) == 1 ){
			packet16 = unit->skinPackets ;
			for( packetIndex = 0 ; packetIndex < unit->n_packs ; packetIndex++ )
				SeverJointSelectPacket16( work, &packet16[ packetIndex ],
					packet16[ packetIndex ].stream, &index ) ;
		}
	}
}

static int SeverJointPrepare( MGS00_SEVER_JOINT_WORK *work )

{
	AN_MODEL_UNIT const *unit ;
	float lengthSquared ;
	int i, total ;

	work->cross.vx = ( work->start.vy - work->end.vy ) * work->direction.vz -
		( work->start.vz - work->end.vz ) * work->direction.vy ;
	work->cross.vy = ( work->start.vz - work->end.vz ) * work->direction.vx -
		( work->start.vx - work->end.vx ) * work->direction.vz ;
	work->cross.vz = ( work->start.vx - work->end.vx ) * work->direction.vy -
		( work->start.vy - work->end.vy ) * work->direction.vx ;
	if( work->cross.vx > -1e-6F && work->cross.vx < 1e-6F &&
		work->cross.vy > -1e-6F && work->cross.vy < 1e-6F &&
		work->cross.vz > -1e-6F && work->cross.vz < 1e-6F ) return -1 ;
	lengthSquared = work->cross.vx * work->cross.vx +
		work->cross.vy * work->cross.vy + work->cross.vz * work->cross.vz ;
	if( 1e-12F < lengthSquared ){
		MT_VecNormalizeScale( 1.0F, &work->cross, &work->cross ) ;
	}
	total = 0 ;
	for( i = 0 ; i < work->model->n_units ; i++ ){
		unit = &( work->model->units )[ i ] ;
		if( unit->matchedPart == work->binding->partIndex ){
			if( !sever_unit_joints_valid( work->model, unit ) ) return -1 ;
			total += sever_packet_count( unit ) ;
		}
	}
	if( total == 0 ) return -1 ;
	work->side = ( u_char * )MEM_Alloc( total, 2, 0x10 ) ;
	if( work->side == NULL ) return -1 ;
	memset( work->side, 0, total ) ;
	work->choice = ( u_char * )MEM_Alloc( total, 2, 0x10 ) ;
	if( work->choice == NULL ) return -1 ;
	work->selectedCount = total ;
	SeverJointSelectVertices( work ) ;
	SeverJointMarkStream( work ) ;
	work->cross.vx *= work->scale ; work->cross.vy *= work->scale ;
	work->cross.vz *= work->scale ;
	if( fabsf( work->cross.vy / work->scale ) > 0.5F ){
		lengthSquared = work->direction.vx * work->direction.vx +
			work->direction.vy * work->direction.vy +
			work->direction.vz * work->direction.vz ;
		if( 1e-12F < lengthSquared )
			MT_VecNormalizeScale( 1.0F, &work->direction, &work->direction ) ;
		work->cross = work->direction ;
		work->cross.vx *= work->scale ; work->cross.vy *= work->scale ;
		work->cross.vz *= work->scale ;
	}
	return 0 ;
}

static void SeverJointConstruct( MGS00_SEVER_JOINT_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ; work->actor.vtable = &SeverJointVtable ;
	work->model = NULL ; work->binding = NULL ; work->side = NULL ;
	work->offset = NULL ;
	work->choice = NULL ; work->burstCooldown = 0 ;
}

static void SeverJointRelease( void *object, u_long flags )

{
	MGS00_SEVER_JOINT_WORK *work = object ;

	work->actor.vtable = &SeverJointVtable ;
	if( work->side != NULL ) MEM_Free( work->side ) ;
	if( work->choice != NULL ) MEM_Free( work->choice ) ;
	if( work->offset != NULL ) MEM_Free( work->offset ) ;
	if( work->binding != NULL ) MGS00_ReactionBindingRelease( work->binding ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

static int SeverJointInit( MGS00_SEVER_JOINT_WORK *work, AN_MODEL *model,
	u_int modelId, FVECTOR const *start, FVECTOR const *end,
	FVECTOR const *direction, int duration, int joint, float scale )

{
	AN_MDC_DEF const *file ;
	AN_CVD const *definition ;
	int entryId ;

	if( model == NULL || model->mdcData == NULL || joint < 0 ||
	    joint >= model->n_parts || joint >= model->mdcData->n_parts ||
	    model->mdcData->partSrc == NULL || model->matrixCount <= 0 ||
	    ( u_int )model->matrixCount > UINT_MAX / sizeof( *work->offset ) ||
	    model->worldMats == NULL || model->skeleton == NULL ) return -1 ;
	work->timer = duration ; work->scale = scale ; work->duration = duration ;
	work->model = model ; work->joint = joint ;
	work->start = *start ; work->end = *end ; work->direction = *direction ;
	file = model->mdcData ;
	definition = DG_GetCvd( modelId ) ;
	entryId = file->partSrc[ joint ].jointId ;
	work->binding = MGS00_ReactionBindingCreate( model, definition, entryId,
		0x8001U ) ;
	if( work->binding == NULL ) return -1 ;
	work->offset = MEM_Alloc( model->matrixCount * sizeof( *work->offset ), 2, 16 ) ;
	if( work->offset == NULL ) return -1 ;
	return SeverJointPrepare( work ) < 0 ? -1 : 0 ;
}

static u_int sever_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float sever_random_unit( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( sever_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float sever_random_signed( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( sever_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static void SeverJointBurst( MGS00_SEVER_JOINT_WORK *work,
	AN_PACKED_VECTOR const *packed, int index )

{
	AN_SKELETON const *vertex ;
	FVECTOR position, direction ;
	u_long handle ;
	int choice ;

	choice = work->choice[ index ] ;
	vertex = &work->model->skeleton[ choice ] ;
	position.vx = ( float )packed->x / 16.0F - vertex->boundOffset.vx ;
	position.vy = ( float )packed->y / 16.0F - vertex->boundOffset.vy ;
	position.vz = ( float )packed->z / 16.0F - vertex->boundOffset.vz ;

	position.vw = 1.0F ;
	sever_transform_point( &position, &work->model->worldMats[ choice ],
		&position ) ;
	position.vw = 1.0F ;
	direction.vx = position.vx - work->start.vx ;
	direction.vy = position.vy - work->start.vy ;
	direction.vz = position.vz - work->start.vz ;
	direction.vw = 0.0F ;
	if( direction.vx > -1e-6F && direction.vx < 1e-6F &&
		direction.vy > -1e-6F && direction.vy < 1e-6F &&
		direction.vz > -1e-6F && direction.vz < 1e-6F ){
		direction.vx = sever_random_signed() * 480.0F ;
		direction.vy = sever_random_unit() * 480.0F + 0.01F ;
		direction.vz = sever_random_signed() * 480.0F ;
	}else{
		MT_VecNormalizeScale( 480.0F, &direction, &direction ) ;
	}
	if( work->timer >= -319 ){
		if( work->burstCooldown != 0 ) work->burstCooldown-- ;
		else{
			handle = MGS00_NewBurstWave( 50.0F, 150.0F, 100.0F,
				0x1.c35c8ep-1F, &position, &direction, 20, 16, 0 ) ;
			ACT_AddChildActor( work->actor.handle, handle ) ;
			work->burstCooldown = ( int )( sever_random() & 0x1fU ) + 64 ;
		}
	}
	if( work->timer < -480 ) work->side[ index ] &= ~0x10U ;
}

static void SeverJointWritePacket( MGS00_SEVER_JOINT_WORK *work,
	u_char const *source, int sourceStride, u_char *destination, int count,
	int specialGate, int *index )
{
	int vertex ;

	for( vertex = 0 ; vertex < count ; vertex++ ){
		AN_PACKED_VECTOR const *offset ;
		AN_PACKED_VECTOR const *original ;
		AN_PACKED_VECTOR *coordinate ;

		offset = &work->offset[ work->choice[ *index ] ] ;
		original = ( AN_PACKED_VECTOR const * )source ;
		coordinate = ( AN_PACKED_VECTOR * )destination ;
		if( ( work->side[ *index ] & 1U ) != 0 ){
			coordinate->x = ( short )( original->x + offset->x ) ;
			coordinate->y = ( short )( original->y + offset->y ) ;
			coordinate->z = ( short )( original->z + offset->z ) ;
		}else{
			coordinate->x = ( short )( original->x - offset->x ) ;
			coordinate->y = ( short )( original->y - offset->y ) ;
			coordinate->z = ( short )( original->z - offset->z ) ;
		}
		if( specialGate && ( work->side[ *index ] & 0x10U ) != 0 )
			SeverJointBurst( work, coordinate,
				*index ) ;
		( *index )++ ; source += sourceStride * 8 ; destination += 8 ;
	}
}

static void SeverJointUpdate( void *object )

{
	MGS00_SEVER_JOINT_WORK *work = object ;

	AN_MODEL_UNIT *unit ;
	AN_MESH_PACKET const *packet ;
	AN_SKIN_PACKET const *packet16 ;
	int group, packetIndex, index, specialGate ;

	work->timer -= 5 ;
	SeverJointBuildOffsets( work ) ;
	index = 0 ;
	specialGate = work->selectedCount >= 400 ;
	unit = work->model->units ;
	for( group = 0 ; group < work->model->n_units ; group++ ){
		if( unit[ group ].matchedPart != work->binding->partIndex ) continue ;
		if( ( unit[ group ].mdlFlags & 0xfU ) == 0 ){
			u_char *destination ;
			packet = unit[ group ].meshPackets ;
			destination = unit[ group ].bindingStream ;
			for( packetIndex = 0 ; packetIndex < unit[ group ].n_packs ; packetIndex++ ){
				SeverJointWritePacket( work, packet[ packetIndex ].stream,
					packet[ packetIndex ].stride, destination,
					packet[ packetIndex ].vertexCount, specialGate, &index ) ;
				destination +=
					( packet[ packetIndex ].vertexCount +
					( packet[ packetIndex ].vertexCount & 1 ) ) * 8 ;
			}
		}else if( ( unit[ group ].mdlFlags & 0xfU ) == 1 ){
			u_char *destination ;
			packet16 = unit[ group ].skinPackets ;
			destination = unit[ group ].bindingStream ;
			for( packetIndex = 0 ; packetIndex < unit[ group ].n_packs ; packetIndex++ ){
				SeverJointWritePacket( work, packet16[ packetIndex ].stream,
					packet16[ packetIndex ].stride, destination,
					packet16[ packetIndex ].vertexCount, specialGate, &index ) ;
				destination +=
					( packet16[ packetIndex ].vertexCount +
					( packet16[ packetIndex ].vertexCount & 1 ) ) * 8 ;
			}
		}
	}
	MGS00_ReactionBindingUpdate( work->binding ) ;
}

u_long MGS00_NewJohnSeverReactionJoint( AN_MODEL *model, u_int modelId,
	FVECTOR const *start, FVECTOR const *end, FVECTOR const *direction,
	int duration, int joint, float scale )

{
	MGS00_SEVER_JOINT_WORK *work ;
	u_long handle ;

	work = ( MGS00_SEVER_JOINT_WORK * )MEM_Alloc( sizeof( *work ), 2, 0x10 ) ;
	if( work != NULL ) SeverJointConstruct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 6, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	if( SeverJointInit( work, model, modelId, start, end, direction, duration,
		joint, scale ) < 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	return handle ;
}

typedef struct _MGS00_SEVER_OUTER_TAIL {
	FMATRIX	bladeMatrix ;
	FVECTOR	bladeOffset0 ;
	FVECTOR	bladeOffset1 ;
	FVECTOR	bladeStep ;
	float	bladeTimer ;
	u_int	padding74 ;
} MGS00_SEVER_OUTER_TAIL ;

typedef char mgs00_sever_outer_tail_layout_check[
	sizeof( MGS00_SEVER_OUTER_TAIL ) == 0x80 ? 1 : -1 ] ;

typedef struct _MGS00_SEVER_OUTER_WORK {
	ACT_NODE	actor ;
	FVECTOR		start ;
	FVECTOR		end ;
	FVECTOR		direction ;
	FVECTOR		baseline ;
	FVECTOR		cross ;
	FVECTOR		normal ;
	AN_MODEL	*model ;
	u_int		modelId ;
	int		counts[ MGS00_PROJECTION_JOINT_LIMIT ] ;
	FVECTOR		*projectionData ;
	int		count ;
	int		timer ;
	float		scale ;
	u_long		projectionHandle ;
	MGS00_SEVER_OUTER_TAIL	tail ;
} MGS00_SEVER_OUTER_WORK ;

typedef char mgs00_sever_outer_work_layout_check[
	sizeof( MGS00_SEVER_OUTER_WORK ) == 0x180 + 16 * sizeof( void * ) ? 1 : -1 ] ;

static void SeverOuterUpdate( void *object ) ;
static void SeverOuterRelease( void *object, u_long flags ) ;

static ACT_VTABLE const SeverOuterVtable = {
	.destroy = SeverOuterRelease,
	.update = SeverOuterUpdate
} ;

static void SeverOuterConstruct( MGS00_SEVER_OUTER_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ; work->actor.vtable = &SeverOuterVtable ;
	work->projectionData = NULL ; work->projectionHandle = 0 ;
}

static void SeverOuterRelease( void *object, u_long flags )

{
	MGS00_SEVER_OUTER_WORK *work = object ;

	work->actor.vtable = &SeverOuterVtable ;
	if( work->projectionData != NULL )
		MGS00_JohnReleaseReactionProjectionData( work->projectionData ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

static void SeverOuterDisplaceProjection( MGS00_SEVER_OUTER_WORK *work )

{
	FVECTOR displacement ;
	int joint, point, offset ;

	displacement = work->cross ;
	displacement.vx *= ( float )( work->count / 5 ) ;
	displacement.vy *= ( float )( work->count / 5 ) ;
	displacement.vz *= ( float )( work->count / 5 ) ;
	offset = 0 ;
	for( joint = 0 ; joint < work->model->matrixCount ; joint++ ){
		for( point = 0 ; point < work->counts[ joint ] ; point++, offset++ ){
			FVECTOR delta ;
			delta.vx = work->projectionData[ offset ].vx - work->end.vx ;
			delta.vy = work->projectionData[ offset ].vy - work->end.vy ;
			delta.vz = work->projectionData[ offset ].vz - work->end.vz ;
			if( delta.vx * work->normal.vx + delta.vy * work->normal.vy +
				delta.vz * work->normal.vz >= 0.0F ){
				work->projectionData[ offset ].vx += displacement.vx ;
				work->projectionData[ offset ].vy += displacement.vy ;
				work->projectionData[ offset ].vz += displacement.vz ;
			}else{
				work->projectionData[ offset ].vx -= displacement.vx ;
				work->projectionData[ offset ].vy -= displacement.vy ;
				work->projectionData[ offset ].vz -= displacement.vz ;
			}
		}
	}
}

static void SeverOuterUpdate( void *object )

{
	MGS00_SEVER_OUTER_WORK *work = object ;

	FVECTOR delta ;
	int previousTimer ;

	delta.vx = work->model->worldMats[ 0 ].m[ 3 ][ 0 ] - work->baseline.vx ;
	delta.vy = work->model->worldMats[ 0 ].m[ 3 ][ 1 ] - work->baseline.vy ;
	delta.vz = work->model->worldMats[ 0 ].m[ 3 ][ 2 ] - work->baseline.vz ;
	work->baseline = work->model->worldMats[ 0 ].row[ 3 ] ;
	work->end.vx += delta.vx ; work->end.vy += delta.vy ;
	work->end.vz += delta.vz ;
	previousTimer = work->timer ;
	work->timer -= 5 ;
	if( previousTimer >= -480 && work->timer < -480 ){
		work->projectionData = MGS00_CreateJohnReactionProjectionData(
			work->model, work->modelId, work->counts, 0 ) ;
		if( work->projectionData != NULL ){
			SeverOuterDisplaceProjection( work ) ;
			work->projectionHandle = MGS00_NewJohnReactionProjection( work->model,
				work->modelId, work->projectionData, work->counts,
				STR_Strcode( ( u_char const * )"ash02_alpx2" ),
				0x20202020U ) ;
			ACT_AddChildActor( work->actor.handle, work->projectionHandle ) ;
		}
	}
	if( work->tail.bladeTimer > 0.0F ){
		FVECTOR *position ;

		position = &work->tail.bladeMatrix.row[ 3 ] ;
		position->vx += work->tail.bladeStep.vx + delta.vx ;
		position->vy += work->tail.bladeStep.vy + delta.vy ;
		position->vz += work->tail.bladeStep.vz + delta.vz ;
		work->tail.bladeTimer -= 16.0F ;
	}
	if( work->projectionHandle != 0 && !ACT_IsHandleValid( work->projectionHandle ) )
		ACT_DestroyNode( &work->actor ) ;
	else if( work->timer < -1500 ) ACT_DestroyNode( &work->actor ) ;
}

static int SeverOuterInit( MGS00_SEVER_OUTER_WORK *work, AN_MODEL *model,
	u_int modelId, FVECTOR const *start, FVECTOR const *end,
	FVECTOR const *direction, int count, float scale )

{
	FMATRIX const *world ;
	FVECTOR ray[ 3 ] ;
	FVECTOR hit ;
	FVECTOR vertical ;
	FVECTOR scaleBase ;
	FVECTOR scaleRange ;
	FVECTOR normal ;
	FVECTOR offset0 ;
	COL_POLY *polygon ;
	u_int color ;
	u_long handle ;
	float lengthSquared ;
	int joint, i, scatterIterations ;

	work->model = model ; work->modelId = modelId & 0x00ffffffU ;
	work->count = count ; work->timer = count ; work->scale = scale ;
	work->start = *start ; work->end = *end ; work->direction = *direction ;
	for( joint = 0 ; joint < model->n_parts ; joint++ ){
		u_long jointHandle ;
		if( ( model->jointMask & ( ( u_long64 )1 << joint ) ) != 0 ) continue ;
		jointHandle = MGS00_NewJohnSeverReactionJoint( model, modelId, start, end,
			direction, count, joint, scale ) ;
		ACT_AddChildActor( work->actor.handle, jointHandle ) ;
	}
	work->cross.vx = ( start->vy - end->vy ) * direction->vz -
		( start->vz - end->vz ) * direction->vy ;
	work->cross.vy = ( start->vz - end->vz ) * direction->vx -
		( start->vx - end->vx ) * direction->vz ;
	work->cross.vz = ( start->vx - end->vx ) * direction->vy -
		( start->vy - end->vy ) * direction->vx ;
	if( work->cross.vx > -1e-6F && work->cross.vx < 1e-6F &&
		work->cross.vy > -1e-6F && work->cross.vy < 1e-6F &&
		work->cross.vz > -1e-6F && work->cross.vz < 1e-6F ) return -1 ;
	lengthSquared = work->cross.vx * work->cross.vx +
		work->cross.vy * work->cross.vy + work->cross.vz * work->cross.vz ;
	work->normal = work->cross ;
	if( 1e-12F < lengthSquared )
		MT_VecNormalizeScale( 1.0F, &work->normal, &work->normal ) ;
	work->cross.vx *= scale ; work->cross.vy *= scale ; work->cross.vz *= scale ;

	if( work->normal.vy < -0.5F || 0.5F < work->normal.vy ){
		lengthSquared = direction->vx * direction->vx +
			direction->vy * direction->vy + direction->vz * direction->vz ;
		if( 1e-12F < lengthSquared ){
			work->direction = *direction ;
			MT_VecNormalizeScale( 1.0F, &work->direction,
				&work->direction ) ;
		}
		work->cross.vx = work->direction.vx * scale ;
		work->cross.vy = work->direction.vy * scale ;
		work->cross.vz = work->direction.vz * scale ;
	}
	work->baseline = model->worldMats[ 0 ].row[ 3 ] ;

	world = model->worldMats ;
	vertical.vx = 0.0F ; vertical.vy = -1.0F ;
	vertical.vz = 0.0F ; vertical.vw = 1.0F ;
	ray[ 0 ] = model->local.row[ 3 ] ;
	ray[ 1 ] = ray[ 0 ] ;
	ray[ 1 ].vy -= 3000.0F ;
	ray[ 2 ].vx = ray[ 1 ].vx - ray[ 0 ].vx ;
	ray[ 2 ].vy = ray[ 1 ].vy - ray[ 0 ].vy ;
	ray[ 2 ].vz = ray[ 1 ].vz - ray[ 0 ].vz ;
	ray[ 2 ].vw = ray[ 1 ].vw - ray[ 0 ].vw ;
	polygon = COL_LineCheck( ray, &hit, 0 ) ;
	if( polygon != NULL ){
		MGS00_NewBloodDecal( 500.0F, &hit, &vertical, polygon,
			1, 4, 4, 1, STR_Strcode( ( u_char const * )"blood_03_alp" ) ) ;
	}

	scaleBase = ( FVECTOR ){ 0.8F, 0.8F, 0.8F, 0.0F } ;
	scaleRange = ( FVECTOR ){ 1.2F, 1.2F, 1.2F, 0.0F } ;
	lengthSquared = direction->vx * direction->vx +
		direction->vy * direction->vy + direction->vz * direction->vz ;
	if( 1e-12F < lengthSquared ){
		vertical = *direction ;
		MT_VecNormalizeScale( 1.0F, &vertical, &vertical ) ;
	}
	color = STR_Strcode( ( u_char const * )"piece01" ) +
		( ( sever_random() >> 16 ) & 3U ) ;
	MGS00_NewDebrisScatter( 10.0F, 20.0F, 50.0F, -2.7222223F,
		0.98F, &world[ 1 ].row[ 3 ], &vertical,
		&scaleBase, &scaleRange, 0x80505080U, 0x01010101U,
		1200, 300, color, 3, 4 ) ;
	vertical.vx = -vertical.vx ; vertical.vy = -vertical.vy ;
	vertical.vz = -vertical.vz ; vertical.vw = -vertical.vw ;
	color = STR_Strcode( ( u_char const * )"piece01" ) +
		( ( sever_random() >> 16 ) & 3U ) ;
	MGS00_NewDebrisScatter( 10.0F, 20.0F, 50.0F, -2.7222223F,
		0.98F, &world[ 1 ].row[ 3 ], &vertical,
		&scaleBase, &scaleRange, 0x80505080U, 0x01010101U,
		1200, 300, color, 3, 4 ) ;

	scatterIterations = ( int )( sever_random() & 1U ) + 2 ;
	for( i = 0 ; i < scatterIterations ; i++ ){
		int scatterCount ;
		int scatterIndex ;
		FVECTOR scatter ;

		scatter = vertical ;
		scatter.vx = sever_random_unit() * 96.0F - 48.0F ;
		scatter.vy = sever_random_unit() * 128.0F - 32.0F ;
		scatter.vz = sever_random_unit() * 96.0F - 48.0F ;
		scatterCount = ( int )( sever_random() & 7U ) + 8 ;
		scatterIndex = ( int )( sever_random() % ( u_int )scatterCount ) ;
		MGS00_NewJohnReactionScatter( 64.0F, 120.0F,
			&world[ 1 ].row[ 3 ], scatterCount,
			NULL, NULL, &scatter, scatterIndex, 0 ) ;
	}

	memset( &work->tail.bladeMatrix, 0, sizeof( work->tail.bladeMatrix ) ) ;
	work->tail.bladeMatrix.m[ 0 ][ 0 ] = 1.0F ;
	work->tail.bladeMatrix.m[ 1 ][ 1 ] = 1.0F ;
	work->tail.bladeMatrix.m[ 2 ][ 2 ] = 1.0F ;
	work->tail.bladeMatrix.m[ 3 ][ 3 ] = 1.0F ;
	normal = work->normal ;
	work->tail.bladeMatrix.m[ 1 ][ 0 ] = normal.vx ;
	work->tail.bladeMatrix.m[ 1 ][ 1 ] = normal.vy ;
	work->tail.bladeMatrix.m[ 1 ][ 2 ] = normal.vz ;
	offset0.vx = direction->vx ; offset0.vy = direction->vy ;
	offset0.vz = direction->vz ; offset0.vw = 0.0F ;
	lengthSquared = offset0.vx * offset0.vx +
		offset0.vy * offset0.vy + offset0.vz * offset0.vz ;
	if( 1e-12F < lengthSquared )
		MT_VecNormalizeScale( 1.0F, &offset0, &offset0 ) ;
	work->tail.bladeMatrix.row[ 0 ] = offset0 ;
	work->tail.bladeMatrix.m[ 2 ][ 0 ] =
		offset0.vy * normal.vz - offset0.vz * normal.vy ;
	work->tail.bladeMatrix.m[ 2 ][ 1 ] =
		offset0.vz * normal.vx - offset0.vx * normal.vz ;
	work->tail.bladeMatrix.m[ 2 ][ 2 ] =
		offset0.vx * normal.vy - offset0.vy * normal.vx ;
	work->tail.bladeMatrix.m[ 3 ][ 0 ] = end->vx ;
	work->tail.bladeMatrix.m[ 3 ][ 1 ] = end->vy ;
	work->tail.bladeMatrix.m[ 3 ][ 2 ] = end->vz ;
	work->tail.bladeOffset0.vx = -320.0F ;
	work->tail.bladeOffset0.vy = -32.0F ;
	work->tail.bladeOffset0.vz = -640.0F ;
	work->tail.bladeOffset0.vw = 1.0F ;
	work->tail.bladeOffset1.vx = -320.0F ;
	work->tail.bladeOffset1.vy = 32.0F ;
	work->tail.bladeOffset1.vz = 1280.0F ;
	work->tail.bladeOffset1.vw = 1.0F ;
	work->tail.bladeStep = *direction ;
	work->tail.bladeStep.vx *= 128.0F ;
	work->tail.bladeStep.vy *= 128.0F ;
	work->tail.bladeStep.vz *= 128.0F ;
	work->tail.bladeTimer = 128.0F ;
	handle = MGS00_PlayerBladeEffectCreate( &work->tail.bladeMatrix,
		&work->tail.bladeOffset0, &work->tail.bladeOffset1,
		10, 0xFF808080U, &work->tail.bladeTimer ) ;
	ACT_AddChildActor( work->actor.handle, handle ) ;
	MGS00_PlayerBladeEffectReset( handle ) ;
	SD_Play3DObject( 4130, NULL, NULL,
		&model->local.row[ 3 ], NULL ) ;
	return 0 ;
}

u_long MGS00_NewJohnSeverReaction( AN_MODEL *model, u_int modelId,
	FVECTOR const *start, FVECTOR const *end, FVECTOR const *direction,
	int count, float scale )

{
	MGS00_SEVER_OUTER_WORK *work ;
	u_long handle ;

	work = MEM_Alloc( sizeof( *work ), 2, 0x10 ) ;
	if( work != NULL ) SeverOuterConstruct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 6, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	if( SeverOuterInit( work, model, modelId, start, end, direction, count,
		scale ) < 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	return handle ;
}
