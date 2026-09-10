#include "footstamp.h"
#include "frame_feedback_effects.h"
#include "player.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libmt/libmt.h"

#include <math.h>
#include <string.h>
#include "libgv.h"

#define MGS00_FOOTSTAMP_ACTOR_KIND	6
#define MGS00_FOOTSTAMP_ACTOR_PRIORITY	0x80
#define MGS00_FOOTSTAMP_MESH_FLAGS	0x000b0002
#define MGS00_FOOTSTAMP_ALPHA_STATE	0x0000008000000042ULL

#define MGS00_FOOTSTAMP_DEFAULT_COLOR	0x006f6f19
#define MGS00_FOOTSTAMP_PLAYER_FLAG	0x00010000
#define MGS00_FOOTSTAMP_TARGET_ACTIVE	0x00010000
#define MGS00_FOOTSTAMP_TARGET_STATE_MASK	0x00030000
#define MGS00_FOOTSTAMP_TARGET_PLAYER	0x00040000
#define MGS00_FOOTSTAMP_FOOT_ACTIVE	0x00000001
#define MGS00_FOOTSTAMP_CONTACT		0x00000010
#define MGS00_FOOTSTAMP_CONTACT_ARMED	0x00000100
#define MGS00_FOOTSTAMP_NEW_GEOMETRY	0x00100000
#define MGS00_FOOTSTAMP_POSITION_VALID	0x00400000
#define MGS00_FOOTSTAMP_CLEAR_FRAME	0x00080000

/* Contact is detected with the sole within 140 of the plane, but the print
   itself is laid 50 above it; the segment trail uses its own 40.  All three
   read off the PS2 build (ABC 0x0021F114, 0x0021F208, 0x0021ED6C). */
#define MGS00_FOOTSTAMP_CONTACT_HEIGHT	140.0F
#define MGS00_FOOTSTAMP_PRINT_HEIGHT	50.0F
#define MGS00_FOOTSTAMP_SEGMENT_HEIGHT	40.0F
/* Re-lay the print once it has slid more than 250 units (ABC 0x0021F2CC). */
#define MGS00_FOOTSTAMP_MOVE_SQUARED	62500.0F
#define MGS00_FOOTSTAMP_NORMAL_EPSILON	1.0e-12F
#define MGS00_FOOTSTAMP_PLAYER_SIZE	90.0F
#define MGS00_FOOTSTAMP_CONTACT_TIME	16
#define MGS00_FOOTSTAMP_SEGMENT_LIFE	128

#define MGS00_FOOTSTAMP_VERTICES_PER_FOOT \
	( MGS00_FOOTSTAMP_VERTICES / MGS00_FOOTSTAMP_FEET )

static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;

static ACT_VTABLE const FootstampVtable = {
	.destroy = Die,
	.update = Act
} ;

static void FootstampConstruct( MGS00_FOOTSTAMP_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &FootstampVtable ;
	work->segmentMemory = NULL ;
	work->targets = NULL ;
	work->segmentMesh = NULL ;
	work->footMesh = NULL ;
}

static u_long *footstamp_handle( void )
{
	static u_long handle ;
	return &handle ;
}

void MGS00_ResetFootstampData( void )
{
	*footstamp_handle() = 0 ;
}

static void vector_subtract( FVECTOR *out, FVECTOR const *a,
	FVECTOR const *b )
{
	out->vx = a->vx - b->vx ;
	out->vy = a->vy - b->vy ;
	out->vz = a->vz - b->vz ;
	out->vw = a->vw - b->vw ;
}

static void vector_add( FVECTOR *out, FVECTOR const *a,
	FVECTOR const *b )
{
	out->vx = a->vx + b->vx ;
	out->vy = a->vy + b->vy ;
	out->vz = a->vz + b->vz ;
	out->vw = a->vw + b->vw ;
}

static void vector_scale( FVECTOR *out, FVECTOR const *in, float scale )
{
	out->vx = in->vx * scale ;
	out->vy = in->vy * scale ;
	out->vz = in->vz * scale ;
	out->vw = in->vw * scale ;
}

static void vector_cross( FVECTOR *out, FVECTOR const *a,
	FVECTOR const *b )
{
	FVECTOR value ;

	value.vx = a->vy * b->vz - a->vz * b->vy ;
	value.vy = a->vz * b->vx - a->vx * b->vz ;
	value.vz = a->vx * b->vy - a->vy * b->vx ;
	value.vw = a->vw ;
	*out = value ;
}

static float vector_dot( FVECTOR const *a, FVECTOR const *b )
{
	return a->vx * b->vx + a->vy * b->vy + a->vz * b->vz ;
}

static void vector_normalize_scale( FVECTOR *vector, float scale )
{
	float lengthSquared ;
	float factor ;

	lengthSquared = vector_dot( vector, vector ) ;
	if( lengthSquared > MGS00_FOOTSTAMP_NORMAL_EPSILON ){
		factor = 1.0F / sqrtf( lengthSquared ) ;
		vector_scale( vector, vector, factor ) ;
	}
	vector_scale( vector, vector, scale ) ;
}

static void transform_vector( FVECTOR *out, FMATRIX const *matrix,
	FVECTOR const *vector )
{
	FVECTOR value ;

	value.vx = matrix->m[ 0 ][ 0 ] * vector->vx +
		matrix->m[ 1 ][ 0 ] * vector->vy +
		matrix->m[ 2 ][ 0 ] * vector->vz +
		matrix->m[ 3 ][ 0 ] * vector->vw ;
	value.vy = matrix->m[ 0 ][ 1 ] * vector->vx +
		matrix->m[ 1 ][ 1 ] * vector->vy +
		matrix->m[ 2 ][ 1 ] * vector->vz +
		matrix->m[ 3 ][ 1 ] * vector->vw ;
	value.vz = matrix->m[ 0 ][ 2 ] * vector->vx +
		matrix->m[ 1 ][ 2 ] * vector->vy +
		matrix->m[ 2 ][ 2 ] * vector->vz +
		matrix->m[ 3 ][ 2 ] * vector->vw ;
	value.vw = matrix->m[ 0 ][ 3 ] * vector->vx +
		matrix->m[ 1 ][ 3 ] * vector->vy +
		matrix->m[ 2 ][ 3 ] * vector->vz +
		matrix->m[ 3 ][ 3 ] * vector->vw ;
	*out = value ;
}

static void copy_stream( void *dst, void const *src, int stride,
	int count )
{
	memcpy( dst, src, ( size_t )stride * ( size_t )count ) ;
}

static int mesh_buffer_index( GS_MESH_PART *part )
{
	return ( int )part->bufferClock ;
}

static void mesh_set_buffer_index( GS_MESH_PART *part, int index )
{
	part->bufferClock = ( u_int )index ;
}

static MGS00_FOOTSTAMP_SEGMENT *pop_free_segment(
	MGS00_FOOTSTAMP_WORK *work )
{
	MGS00_FOOTSTAMP_SEGMENT *segment ;

	segment = work->freeSegments ;
	if( segment != NULL ) work->freeSegments = segment->next ;
	return segment ;
}

static void push_free_segment( MGS00_FOOTSTAMP_WORK *work,
	MGS00_FOOTSTAMP_SEGMENT *segment )
{
	if( segment == NULL ) return ;
	segment->next = work->freeSegments ;
	work->freeSegments = segment ;
}

static void push_active_segment( MGS00_FOOTSTAMP_WORK *work,
	MGS00_FOOTSTAMP_SEGMENT *segment )
{
	if( segment == NULL ) return ;
	segment->next = work->activeSegments ;
	work->activeSegments = segment ;
}

static void insert_after_segment( MGS00_FOOTSTAMP_SEGMENT *previous,
	MGS00_FOOTSTAMP_SEGMENT *segment )
{
	if( segment == NULL ) return ;
	segment->next = previous->next ;
	previous->next = segment ;
}

static MGS00_FOOTSTAMP_SEGMENT *make_segment_pair(
	MGS00_FOOTSTAMP_WORK *work, FMATRIX const *jointMatrix,
	FVECTOR const *normal, MGS00_FOOTSTAMP_TARGET *target,
	float distance )
{
	MGS00_FOOTSTAMP_SEGMENT *first ;
	MGS00_FOOTSTAMP_SEGMENT *second ;
	FVECTOR center ;
	FVECTOR offset ;
	FVECTOR side ;
	FVECTOR forward ;
	FVECTOR scaled ;

	first = pop_free_segment( work ) ;
	second = pop_free_segment( work ) ;
	if( first == NULL || second == NULL ){
		push_free_segment( work, first ) ;
		push_free_segment( work, second ) ;
		return NULL ;
	}

	first->life = MGS00_FOOTSTAMP_SEGMENT_LIFE ;
	first->flags = 2 ;
	second->life = MGS00_FOOTSTAMP_SEGMENT_LIFE ;
	second->flags = 12 ;

	vector_scale( &offset, normal,
		-( distance - MGS00_FOOTSTAMP_SEGMENT_HEIGHT ) ) ;
	vector_add( &center, ( FVECTOR const * )jointMatrix->m[ 3 ], &offset ) ;

	vector_cross( &side, normal,
		( FVECTOR const * )jointMatrix->m[ 2 ] ) ;
	vector_normalize_scale( &side, target->halfWidth ) ;
	vector_add( &first->point1, &center, &side ) ;
	vector_subtract( &second->point0, &center, &side ) ;

	vector_cross( &forward, &side, normal ) ;
	vector_normalize_scale( &forward, 1.0F ) ;
	vector_scale( &scaled, &forward, target->forwardSize0 ) ;
	vector_add( &first->point0, &center, &scaled ) ;
	vector_scale( &scaled, &forward, target->forwardSize1 ) ;
	vector_subtract( &second->point1, &center, &scaled ) ;

	push_active_segment( work, first ) ;
	insert_after_segment( first, second ) ;
	return first ;
}

static int test_contact_guard( FVECTOR const *position,
	COL_POLY const *surface )
{
	return MGS00_TestBloodImpactContact( position, surface ) ;
}

static void update_targets( MGS00_FOOTSTAMP_WORK *work )

{
	MGS00_FOOTSTAMP_TARGET *target ;
	MGS00_CHARACTER *character ;
	COL_POLY *surface ;
	FMATRIX *jointMatrix ;
	FVECTOR difference ;
	FVECTOR projected ;
	FVECTOR offset ;
	FVECTOR const *bonePosition ;
	FVECTOR const *normal ;
	u_int activeBit ;
	u_int contactBit ;
	u_int armedBit ;
	u_int geometryBit ;
	u_int positionBit ;
	u_int previousFlags ;
	float distance ;
	int foot ;
	int i ;

	target = work->targets ;
	for( i = 0 ; i < work->targetCount ; i++, target++ ){
		if( ( target->flags & MGS00_FOOTSTAMP_TARGET_STATE_MASK ) !=
		    MGS00_FOOTSTAMP_TARGET_ACTIVE ) continue ;

		character = ( MGS00_CHARACTER * )ACT_ResolveHandle(
			target->handle ) ;
		surface = character->groundNode ;
		target->flags &= ~MGS00_FOOTSTAMP_CLEAR_FRAME ;
		if( surface == NULL ){
			target->reserved90[ 0 ] = 0 ;
			target->reserved90[ 1 ] = 0 ;
			target->reserved90[ 2 ] = 0 ;
			target->reserved90[ 3 ] = 0 ;
			target->flags &= ~0x000000f0 ;
			continue ;
		}

		for( foot = 0 ; foot < MGS00_FOOTSTAMP_FEET ; foot++ ){
			activeBit = MGS00_FOOTSTAMP_FOOT_ACTIVE << foot ;
			contactBit = MGS00_FOOTSTAMP_CONTACT << foot ;
			armedBit = MGS00_FOOTSTAMP_CONTACT_ARMED << foot ;
			geometryBit = MGS00_FOOTSTAMP_NEW_GEOMETRY << foot ;
			positionBit = MGS00_FOOTSTAMP_POSITION_VALID << foot ;
			previousFlags = target->flags ;
			if( ( previousFlags & activeBit ) == 0 ||
			    target->joint[ foot ] == -1 ) continue ;

			target->flags &= ~contactBit ;
			jointMatrix = &character->model->worldMats[
				target->joint[ foot ] ] ;
			bonePosition = ( FVECTOR const * )jointMatrix->m[ 3 ] ;
			normal = &surface->normal ;
			vector_subtract( &difference, bonePosition,
				&surface->vertices[ 0 ] ) ;
			distance = vector_dot( normal, &difference ) ;
			if( distance < MGS00_FOOTSTAMP_CONTACT_HEIGHT ){
				target->flags |= contactBit ;
			}

			if( target->flags & armedBit ){
				MGS00_FOOTSTAMP_SEGMENT *segment ;

				if( ( previousFlags & contactBit ) == 0 ||
				    ( target->flags & contactBit ) != 0 ) continue ;
				segment = make_segment_pair( work, jointMatrix,
					normal, target, distance ) ;
				if( segment != NULL ) segment->flags |= 1 ;
				continue ;
			}

			/* Not negated: the PS2 build drops the contact for a hazard
			   surface and keeps it for the static world (ABC 0x0021F1E4). */
			if( target->contactTime[ foot ] <= 0 ||
			    HZD_PolyIsDynamicHazard( surface ) ){
				target->flags &= ~contactBit ;
			}

			if( ( previousFlags & contactBit ) == 0 ){
				if( ( target->flags & contactBit ) == 0 ) goto guard_test ;
				vector_scale( &offset, normal,
					-( distance - MGS00_FOOTSTAMP_PRINT_HEIGHT ) ) ;
				vector_add( &target->position[ foot ], bonePosition,
					&offset ) ;
				target->flags |= positionBit ;
			}else if( target->flags & contactBit ){
				vector_scale( &offset, normal,
					-( distance - MGS00_FOOTSTAMP_PRINT_HEIGHT ) ) ;
				vector_add( &projected, bonePosition, &offset ) ;

				if( ( target->flags & positionBit ) == 0 ){

				}else{
					vector_subtract( &difference, &projected,
						&target->position[ foot ] ) ;
					if( vector_dot( &difference, &difference ) <=
					    MGS00_FOOTSTAMP_MOVE_SQUARED ) goto guard_test ;
				}

				target->normal[ foot ] = *normal ;
				target->basis[ foot ] =
					*( FVECTOR const * )jointMatrix->m[ 2 ] ;
				target->previousPosition[ foot ] =
					target->position[ foot ] ;
				target->position[ foot ] = projected ;
				target->flags |= geometryBit ;
				target->contactTime[ foot ]-- ;
			}

guard_test:
			if( test_contact_guard( bonePosition, surface ) ){
				target->contactTime[ foot ] =
					MGS00_FOOTSTAMP_CONTACT_TIME ;
			}
		}
	}
}

static void init_mesh_streams( GS_MESH_PART *part, DG_TEX *texture,
	u_int color, int passes, int count )
{
	FVECTOR *vertex0 ;
	FVECTOR *vertex1 ;
	MGS00_FOOTSTAMP_ATTRIBUTE *attribute0 ;
	MGS00_FOOTSTAMP_ATTRIBUTE *attribute1 ;
	MGS00_FOOTSTAMP_ATTRIBUTE attribute ;
	int iterations ;
	int pass ;
	int i ;

	( void )texture ;
	( void )color ;
	vertex0 = part->vertexBuf[ 0 ] ;
	vertex1 = part->vertexBuf[ 1 ] ;
	attribute0 = ( MGS00_FOOTSTAMP_ATTRIBUTE * )part->attributeBuf[ 0 ] ;
	attribute1 = ( MGS00_FOOTSTAMP_ATTRIBUTE * )part->attributeBuf[ 1 ] ;
	iterations = ( count + ( ( u_int )count >> 31 ) ) / 2 ;

	memset( &attribute, 0, sizeof( attribute ) ) ;
	attribute.q = 4096 ;
	for( pass = 0 ; pass < passes ; pass++ ){
		for( i = 0 ; i < iterations ; i++ ){
			memset( &vertex0[ 0 ], 0, sizeof( FVECTOR ) * 2 ) ;
			memset( &vertex1[ 0 ], 0, sizeof( FVECTOR ) * 2 ) ;
			vertex0 += 2 ;
			vertex1 += 2 ;

			attribute.flags = i < 2 ? -28673 : 4095 ;
			attribute0[ 0 ] = attribute ;
			attribute0[ 1 ] = attribute ;
			attribute1[ 0 ] = attribute ;
			attribute1[ 1 ] = attribute ;
			attribute0 += 2 ;
			attribute1 += 2 ;
		}
	}
}

static void update_foot_mesh( GS_MESH_PART *part, DG_TEX *texture,
	MGS00_FOOTSTAMP_TARGET *target, u_int color )

{
	FVECTOR vertices[ MGS00_FOOTSTAMP_VERTICES ] ;
	MGS00_FOOTSTAMP_ATTRIBUTE attributes[ MGS00_FOOTSTAMP_VERTICES ] ;
	FVECTOR *scratchVertex ;
	MGS00_FOOTSTAMP_ATTRIBUTE *scratchAttribute ;
	FVECTOR *sourceVertex ;
	MGS00_FOOTSTAMP_ATTRIBUTE *sourceAttribute ;
	FVECTOR difference ;
	FVECTOR side ;
	FVECTOR basis0 ;
	FVECTOR basis2 ;
	FVECTOR direction ;
	FMATRIX inverse ;
	u_int geometryBit ;
	u_int positionBit ;
	float uFactor ;
	float vFactor ;
	float colorFactor ;
	float alphaFactor ;
	int sourceIndex ;
	int targetIndex ;
	int foot ;
	int i ;

	if( ( target->flags & ( MGS00_FOOTSTAMP_NEW_GEOMETRY |
	      ( MGS00_FOOTSTAMP_NEW_GEOMETRY << 1 ) ) ) == 0 ) return ;

	scratchVertex = vertices ;
	scratchAttribute = attributes ;

	targetIndex = 1 - mesh_buffer_index( part ) ;
	mesh_set_buffer_index( part, targetIndex ) ;
	sourceIndex = 1 - targetIndex ;
	sourceVertex = part->vertexBuf[ sourceIndex ] ;
	sourceAttribute = ( MGS00_FOOTSTAMP_ATTRIBUTE * )
		part->attributeBuf[ sourceIndex ] ;

	for( foot = 0 ; foot < MGS00_FOOTSTAMP_FEET ; foot++ ){
		geometryBit = MGS00_FOOTSTAMP_NEW_GEOMETRY << foot ;
		positionBit = MGS00_FOOTSTAMP_POSITION_VALID << foot ;
		if( target->flags & geometryBit ){
			copy_stream( &scratchVertex[ 2 ], sourceVertex,
				sizeof( FVECTOR ), 254 ) ;
			copy_stream( &scratchAttribute[ 2 ], sourceAttribute,
				sizeof( MGS00_FOOTSTAMP_ATTRIBUTE ), 254 ) ;
			copy_stream( scratchAttribute, sourceAttribute,
				sizeof( MGS00_FOOTSTAMP_ATTRIBUTE ), 2 ) ;

			if( ( target->flags & positionBit ) == 0 ){
				scratchAttribute[ 2 ].flags = 0x0fff ;
				scratchAttribute[ 3 ].flags = 0x0fff ;
			}

			vector_subtract( &difference, &target->position[ foot ],
				&target->previousPosition[ foot ] ) ;
			vector_cross( &side, &target->normal[ foot ], &difference ) ;
			vector_normalize_scale( &side, target->halfWidth ) ;
			vector_add( &scratchVertex[ 0 ], &target->position[ foot ],
				&side ) ;
			vector_subtract( &scratchVertex[ 1 ], &target->position[ foot ],
				&side ) ;
			target->flags &= ~( geometryBit | positionBit ) ;

			vector_cross( &basis0, &target->basis[ foot ],
				&target->normal[ foot ] ) ;
			vector_cross( &basis2, &target->normal[ foot ], &basis0 ) ;
			memset( &inverse, 0, sizeof( inverse ) ) ;
			*( FVECTOR * )inverse.m[ 0 ] = basis0 ;
			*( FVECTOR * )inverse.m[ 1 ] = target->normal[ foot ] ;
			*( FVECTOR * )inverse.m[ 2 ] = basis2 ;
			MT_InversMatrix( &inverse, &inverse ) ;
			transform_vector( &direction, &inverse, &difference ) ;
			direction.vy = 0.0F ;
			vector_normalize_scale( &direction, 1.0F ) ;
			uFactor = direction.vx * 0.5F + 0.5F ;
			vFactor = direction.vz * 0.5F + 0.5F ;

			scratchAttribute[ 0 ].u = ( short )(
				( uFactor * texture->u_scale + texture->u_offset ) *
				4096.0F ) ;
			scratchAttribute[ 1 ].v = ( short )(
				( vFactor * texture->v_scale + texture->v_offset ) *
				4096.0F ) ;
			scratchAttribute[ 1 ].u = ( short )(
				( ( 1.0F - uFactor ) * texture->u_scale +
				  texture->u_offset ) * 4096.0F ) ;
			scratchAttribute[ 0 ].v = ( short )(
				( ( 1.0F - vFactor ) * texture->v_scale +
				  texture->v_offset ) * 4096.0F ) ;

			colorFactor = ( float )target->contactTime[ foot ] * 0.0625F ;
			scratchAttribute[ 0 ].r = scratchAttribute[ 1 ].r =
				( short )( ( float )( color & 0xff ) * colorFactor ) ;
			scratchAttribute[ 0 ].g = scratchAttribute[ 1 ].g =
				( short )( ( float )( ( color >> 8 ) & 0xff ) *
				colorFactor ) ;
			scratchAttribute[ 0 ].b = scratchAttribute[ 1 ].b =
				( short )( ( float )( ( color >> 16 ) & 0xff ) *
				colorFactor ) ;
			scratchAttribute[ 0 ].a = 63 ;
			scratchAttribute[ 1 ].a = 63 ;

			for( i = 1 ; i < 128 ; i++ ){
				alphaFactor = ( 1.0F - ( float )i / 127.0F ) * 63.0F ;
				scratchAttribute[ i * 2 ].a = ( short )alphaFactor ;
				scratchAttribute[ i * 2 + 1 ].a = ( short )alphaFactor ;
			}
		}else{
			copy_stream( scratchVertex, sourceVertex,
				sizeof( FVECTOR ), 256 ) ;
			copy_stream( scratchAttribute, sourceAttribute,
				sizeof( MGS00_FOOTSTAMP_ATTRIBUTE ), 256 ) ;
		}

		scratchVertex += MGS00_FOOTSTAMP_VERTICES_PER_FOOT ;
		scratchAttribute += MGS00_FOOTSTAMP_VERTICES_PER_FOOT ;
		sourceVertex += MGS00_FOOTSTAMP_VERTICES_PER_FOOT ;
		sourceAttribute += MGS00_FOOTSTAMP_VERTICES_PER_FOOT ;
	}

	copy_stream( part->vertexBuf[ targetIndex ],
		vertices,
		sizeof( FVECTOR ), MGS00_FOOTSTAMP_VERTICES ) ;
	copy_stream( part->attributeBuf[ targetIndex ],
		attributes,
		sizeof( MGS00_FOOTSTAMP_ATTRIBUTE ),
		MGS00_FOOTSTAMP_VERTICES ) ;
}

static void Act( void *actorContext )
{
	MGS00_FOOTSTAMP_WORK *work = actorContext ;

	update_targets( work ) ;
	update_foot_mesh( work->footMesh, work->texture,
		work->playerTarget, work->color ) ;
}

static void release_resources( MGS00_FOOTSTAMP_WORK *work )

{
	*footstamp_handle() = 0 ;
	if( work->segmentMemory != NULL ) MEM_Free( work->segmentMemory ) ;
	if( work->targets != NULL ) MEM_Free( work->targets ) ;
	if( work->segmentMesh != NULL ){
		TEX_ReleaseTexturePage( work->segmentMesh ) ;
		GS_FreeMeshPart( work->segmentMesh ) ;
	}
	if( work->footMesh != NULL ){
		TEX_ReleaseTexturePage( work->footMesh ) ;
		GS_FreeMeshPart( work->footMesh ) ;
	}
}

static int get_resources( MGS00_FOOTSTAMP_WORK *work, int targetCount,
	int segmentCount, u_int textureId, u_int color,
	u_int flags )
{
	MGS00_FOOTSTAMP_TARGET *target ;
	DG_TEX *texture ;
	GS_MESH_PART *part ;
	int i ;

	work->segmentCount = segmentCount * 2 ;
	work->targetCount = targetCount ;
	work->color = color ;
	work->segmentMesh = NULL ;
	work->segmentMemory = NULL ;
	work->activeSegments = NULL ;
	work->freeSegments = NULL ;
	work->targets = ( MGS00_FOOTSTAMP_TARGET * )MEM_Alloc(
		targetCount * sizeof( MGS00_FOOTSTAMP_TARGET ), 2, 0x10 ) ;
	if( work->targets == NULL ){
		DBG_Printf( "ERR!! NO MEMORY<eft_footstamp.cc>\n" ) ;
		return -1 ;
	}

	texture = DG_GetTexture( textureId ) ;
	work->texture = texture ;
	part = GS_CreateMeshPartSimple( MGS00_FOOTSTAMP_MESH_FLAGS,
		MGS00_FOOTSTAMP_VERTICES ) ;
	if( part != NULL ) TEX_BindMeshTexture( part, texture ) ;
	work->footMesh = part ;
	if( part == NULL ) return -1 ;
	part->texture.alpha.data = MGS00_FOOTSTAMP_ALPHA_STATE ;
	init_mesh_streams( part, texture, color,
		MGS00_FOOTSTAMP_FEET, 256 ) ;

	target = work->targets ;
	for( i = 0 ; i < targetCount ; i++, target++ ){
		target->flags = 0 ;
	}

	if( flags & MGS00_FOOTSTAMP_PLAYER_FLAG ){
		target = work->targets ;
		work->playerTarget = target ;
		target->handle = MGS00_PlayerWork->character.actor.handle ;
		target->halfWidth = MGS00_FOOTSTAMP_PLAYER_SIZE ;
		target->flags = MGS00_FOOTSTAMP_TARGET_ACTIVE |
			MGS00_FOOTSTAMP_TARGET_PLAYER |
			( MGS00_FOOTSTAMP_FOOT_ACTIVE << 0 ) |
			( MGS00_FOOTSTAMP_FOOT_ACTIVE << 1 ) ;
		target->contactTime[ 0 ] = -1 ;
		target->contactTime[ 1 ] = -1 ;
		target->joint[ 0 ] = 22 ;
		target->joint[ 1 ] = 18 ;
		target->variant[ 0 ] = 14 ;
		target->variant[ 1 ] = 9 ;
		target->reserved90[ 0 ] = 0 ;
		target->reserved90[ 1 ] = 0 ;
		target->reserved90[ 2 ] = 0 ;
		target->reserved90[ 3 ] = 0 ;
		target->forwardSize0 = MGS00_FOOTSTAMP_PLAYER_SIZE ;
		target->forwardSize1 = MGS00_FOOTSTAMP_PLAYER_SIZE ;
	}

	*footstamp_handle() = work->actor.handle ;
	return 0 ;
}

u_long MGS00_NewFootstamp( void )
{
	MGS00_FOOTSTAMP_WORK *work ;
	u_long handle ;
	u_int color ;
	u_int flags ;
	u_int textureId ;
	int targetCount ;
	int segmentCount ;
	int red ;
	int green ;
	int blue ;

	if( *footstamp_handle() != 0 ) return 0 ;
	targetCount = GCL_GetOptionValue( 'n', 0 ) ;
	segmentCount = GCL_GetOptionValue( 'b', 0 ) ;
	textureId = ( u_int )GCL_GetOptionValue( 't', 0 ) ;
	color = MGS00_FOOTSTAMP_DEFAULT_COLOR ;
	if( GCL_GetOption( 'c' ) != NULL ){
		red = GCL_GetNextInt() ;
		green = GCL_GetNextInt() ;
		blue = GCL_GetNextInt() ;
		color = ( ( u_int )red & 0xff ) |
			( ( ( u_int )green & 0xff ) << 8 ) |
			( ( ( u_int )blue & 0xff ) << 16 ) ;
	}
	flags = GCL_GetOption( 'p' ) != NULL ?
		MGS00_FOOTSTAMP_PLAYER_FLAG : 0 ;

	work = ( MGS00_FOOTSTAMP_WORK * )MEM_Alloc(
		sizeof( MGS00_FOOTSTAMP_WORK ), 2, 0x10 ) ;
	if( work != NULL ){
		FootstampConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, MGS00_FOOTSTAMP_ACTOR_KIND,
		MGS00_FOOTSTAMP_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}

	if( get_resources( work, targetCount, segmentCount, textureId,
		color, flags ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void Die( void *actorContext,
	u_long flags )
{
	MGS00_FOOTSTAMP_WORK *work = actorContext ;

	work->actor.vtable = &FootstampVtable ;
	release_resources( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
	    ( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}
