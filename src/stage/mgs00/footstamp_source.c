#include "footstamp_source.h"
#include "stage_math.h"
#include "../../game/camera.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libhzx/libhzx.h"
#include "../../system/libmt/libmt.h"

#include <math.h>
#include <string.h>
#include "libsnd.h"

#define MGS00_STAMP_NODE_COUNT		512
#define MGS00_STAMP_PENDING_COUNT	16
#define MGS00_STAMP_LAYER_COUNT		3
#define MGS00_STAMP_VERTICES_PER_NODE	4
#define MGS00_STAMP_VERTEX_COUNT		2048
#define MGS00_STAMP_RECYCLE_FLOOR	385
#define MGS00_STAMP_LIFE		600

#define MGS00_STAMP_ACTOR_KIND		6
#define MGS00_STAMP_ACTOR_PRIORITY	0xc0
#define MGS00_STAMP_BASE_FLAGS		0x000b0002
#define MGS00_STAMP_LAYER_FLAGS		0x002b0002

#define MGS00_STAMP_SURFACE_DEAD		0x08000000
#define MGS00_STAMP_SURFACE_STATIC	0x10000000
#define MGS00_STAMP_SURFACE_DYNAMIC	0x20000000
#define MGS00_STAMP_NODE_COPY		0x01
#define MGS00_STAMP_NODE_RECYCLED	0x02

#define MGS00_STAMP_CULL_SCALE		1.2F
#define MGS00_STAMP_CULL_DISTANCE_SQ	4000000.0F
#define MGS00_STAMP_NORMAL_EPSILON	1.0e-12F
#define MGS00_STAMP_UV_SCALE		4096.0F
#define MGS00_STAMP_HALF_TURN_SCALE	( 1.0F / 2048.0F )
#define MGS00_STAMP_PI			3.14159265358979323846F
#define MGS00_STAMP_HALF_PI		1.57079632679489661923F

typedef struct _MGS00_STAMP_ATTRIBUTE {
	short	r ;
	short	g ;
	short	b ;
	short	a ;
	short	u ;
	short	v ;
	short	q ;
	short	flags ;
} MGS00_STAMP_ATTRIBUTE ;

typedef struct _MGS00_STAMP_SURFACE {
	u_int	flags ;
	HZD_PLANE	*state ;
	u_char	reserved08[ 8 ] ;
	FVECTOR	position ;
	u_char	reserved20[ 0x30 ] ;
	FVECTOR	normal ;
} MGS00_STAMP_SURFACE ;

typedef struct _MGS00_STAMP_NODE {
	FVECTOR	position ;
	MGS00_STAMP_SURFACE	*surface ;
	struct _MGS00_STAMP_NODE	*next ;
	u_char	flags ;
	signed char	variant ;
	short	angle ;
	int	life ;
} MGS00_STAMP_NODE ;

typedef struct _MGS00_STAMP_PENDING {
	FVECTOR	corner[ MGS00_STAMP_VERTICES_PER_NODE ] ;
	MGS00_STAMP_SURFACE	*surface ;
	u_char	flags ;
	signed char	variant ;
	short	angle ;
	u_char	reserved48[ 8 ] ;
} MGS00_STAMP_PENDING ;

typedef struct _MGS00_STAMP_PATTERN {
	float	u ;
	float	v ;
	float	parallax ;
	float	halfSize ;
} MGS00_STAMP_PATTERN ;

typedef struct _MGS00_STAMP_SOURCE_WORK {
	  ACT_NODE	actor ;
	  MGS00_STAMP_NODE	nodes[ MGS00_STAMP_NODE_COUNT ] ;
	  MGS00_STAMP_PENDING	pending[ MGS00_STAMP_PENDING_COUNT ] ;
	  MGS00_STAMP_ATTRIBUTE	layerAttributes[ 4 ][ MGS00_STAMP_VERTEX_COUNT ] ;
	  GS_MESH_PART	*parts[ MGS00_STAMP_LAYER_COUNT ] ;
	  DG_TEX	*textures[ MGS00_STAMP_LAYER_COUNT ] ;
	  MGS00_STAMP_NODE	*active ;
	  MGS00_STAMP_NODE	*free ;
	  int	pendingCount ;
	  int	reserved24564 ;
	  int	activeCount ;
	  int	reserved2456c ;
} MGS00_STAMP_SOURCE_WORK ;

typedef char mgs00_stamp_attribute_size_check[
	sizeof( MGS00_STAMP_ATTRIBUTE ) == 0x10 ? 1 : -1 ] ;
typedef char mgs00_stamp_surface_offset_check[
	offsetof( MGS00_STAMP_SURFACE, normal ) == 0x40 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_stamp_node_size_check[
	sizeof( MGS00_STAMP_NODE ) == 0x10 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_stamp_pending_size_check[
	sizeof( MGS00_STAMP_PENDING ) == 0x40 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_stamp_work_size_check[
	sizeof( MGS00_STAMP_SOURCE_WORK ) == 0x22420 + 2132 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_stamp_work_offset_check[
	offsetof( MGS00_STAMP_SOURCE_WORK, pending ) == 0x2010 + 2060 * sizeof( void * ) &&
	offsetof( MGS00_STAMP_SOURCE_WORK, layerAttributes ) == 0x2410 + 2124 * sizeof( void * ) &&
	offsetof( MGS00_STAMP_SOURCE_WORK, parts ) == 0x22410 + 2124 * sizeof( void * ) &&
	offsetof( MGS00_STAMP_SOURCE_WORK, active ) == 0x22410 + 2130 * sizeof( void * ) &&
	offsetof( MGS00_STAMP_SOURCE_WORK, pendingCount ) == 0x22410 + 2132 * sizeof( void * ) &&
	offsetof( MGS00_STAMP_SOURCE_WORK, activeCount ) == 0x22418 + 2132 * sizeof( void * ) ? 1 : -1 ] ;

static MGS00_STAMP_PATTERN const StampPatterns[ 7 ] = {
	{ 0.25F,  0.25F,  0.03125F,  0.21875F  },
	{ 0.25F,  0.75F,  0.03125F,  0.21875F  },
	{ 0.75F,  0.25F,  0.03125F,  0.21875F  },
	{ 0.625F, 0.625F, 0.015625F, 0.109375F },
	{ 0.625F, 0.875F, 0.015625F, 0.109375F },
	{ 0.875F, 0.625F, 0.015625F, 0.109375F },
	{ 0.875F, 0.875F, 0.015625F, 0.109375F }
} ;

static u_int const StampColors[ MGS00_STAMP_LAYER_COUNT ] = {
	0x002f2f0c, 0x8028283c, 0x80282828
} ;

static u_long64 const StampAlphaState[ MGS00_STAMP_LAYER_COUNT ] = {
	0x42, 0x48, 0x42
} ;

static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;

static ACT_VTABLE const FootstampSourceVtable = {
	.destroy = Die,
	.update = Act
} ;

static void FootstampSourceConstruct( MGS00_STAMP_SOURCE_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &FootstampSourceVtable ;
	memset( work->parts, 0, sizeof( work->parts ) ) ;
}

static u_long *source_handle( void )
{
	static u_long handle ;
	return &handle ;
}

void MGS00_ResetFootstampSourceData( void )
{
	*source_handle() = 0 ;
}

static void vector_add( FVECTOR *out, FVECTOR const *a,
	FVECTOR const *b )
{
	out->vx = a->vx + b->vx ;
	out->vy = a->vy + b->vy ;
	out->vz = a->vz + b->vz ;
	out->vw = a->vw + b->vw ;
}

static void vector_subtract( FVECTOR *out, FVECTOR const *a,
	FVECTOR const *b )
{
	out->vx = a->vx - b->vx ;
	out->vy = a->vy - b->vy ;
	out->vz = a->vz - b->vz ;
	out->vw = a->vw - b->vw ;
}

static void vector_cross( FVECTOR *out, FVECTOR const *a,
	FVECTOR const *b )
{
	FVECTOR result ;

	result.vx = a->vy * b->vz - a->vz * b->vy ;
	result.vy = a->vz * b->vx - a->vx * b->vz ;
	result.vz = a->vx * b->vy - a->vy * b->vx ;
	result.vw = a->vw ;
	*out = result ;
}

static float vector_length_squared( FVECTOR const *vector )
{
	return vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
}

static void vector_normalize( FVECTOR *vector )
{
	float lengthSquared ;
	float reciprocal ;

	lengthSquared = vector_length_squared( vector ) ;
	if( lengthSquared > MGS00_STAMP_NORMAL_EPSILON ){
		reciprocal = 1.0F / sqrtf( lengthSquared ) ;
		vector->vx *= reciprocal ;
		vector->vy *= reciprocal ;
		vector->vz *= reciprocal ;
		vector->vw *= reciprocal ;
	}
}

static void transform_vector( FVECTOR *out, FMATRIX const *matrix,
	FVECTOR const *vector )
{
	FVECTOR result ;

	result.vx = matrix->m[ 0 ][ 0 ] * vector->vx +
		matrix->m[ 1 ][ 0 ] * vector->vy +
		matrix->m[ 2 ][ 0 ] * vector->vz +
		matrix->m[ 3 ][ 0 ] * vector->vw ;
	result.vy = matrix->m[ 0 ][ 1 ] * vector->vx +
		matrix->m[ 1 ][ 1 ] * vector->vy +
		matrix->m[ 2 ][ 1 ] * vector->vz +
		matrix->m[ 3 ][ 1 ] * vector->vw ;
	result.vz = matrix->m[ 0 ][ 2 ] * vector->vx +
		matrix->m[ 1 ][ 2 ] * vector->vy +
		matrix->m[ 2 ][ 2 ] * vector->vz +
		matrix->m[ 3 ][ 2 ] * vector->vw ;
	result.vw = matrix->m[ 0 ][ 3 ] * vector->vx +
		matrix->m[ 1 ][ 3 ] * vector->vy +
		matrix->m[ 2 ][ 3 ] * vector->vz +
		matrix->m[ 3 ][ 3 ] * vector->vw ;
	*out = result ;
}

static int mesh_buffer_index( GS_MESH_PART *part )
{
	return ( int )part->bufferClock ;
}

static void mesh_set_buffer_index( GS_MESH_PART *part, int index )
{
	part->bufferClock = ( u_int )index ;
}

static MGS00_STAMP_NODE *pop_free_node(
	MGS00_STAMP_SOURCE_WORK *work )
{
	MGS00_STAMP_NODE *node ;

	node = work->free ;
	if( node != NULL ) work->free = node->next ;
	return node ;
}

static void push_free_node( MGS00_STAMP_SOURCE_WORK *work,
	MGS00_STAMP_NODE *node )
{
	if( node == NULL ) return ;
	node->next = work->free ;
	work->free = node ;
}

static void append_active_node( MGS00_STAMP_SOURCE_WORK *work,
	MGS00_STAMP_NODE *node )
{
	MGS00_STAMP_NODE *tail ;

	node->next = NULL ;
	if( work->active == NULL ){
		work->active = node ;
		return ;
	}

	tail = work->active ;
	while( tail->next != NULL ) tail = tail->next ;
	tail->next = node ;
}

static float stamp_sine_polynomial( float angle )
{
	float angle2 ;

	angle2 = angle * angle ;
	return angle * ( 1.0F + angle2 * ( -0.16666657F +
		angle2 * ( 0.0083330255F + angle2 * ( -0.00019807414F +
		angle2 * 0.000002601887F ) ) ) ) ;
}

static void stamp_sine_cosine( short rotation, float *sine,
	float *cosine )
{
	float angle ;
	float folded ;

	angle = ( ( float )rotation * MGS00_STAMP_HALF_TURN_SCALE -
		1.0F ) * MGS00_STAMP_PI ;
	folded = angle < 0.0F ? MGS00_STAMP_HALF_PI + angle :
		MGS00_STAMP_HALF_PI - angle ;
	*cosine = stamp_sine_polynomial( folded ) ;

	if( fabsf( angle ) > MGS00_STAMP_HALF_PI ){
		folded = angle < 0.0F ? -angle - MGS00_STAMP_PI :
			MGS00_STAMP_PI - angle ;
	}else{
		folded = angle ;
	}
	*sine = stamp_sine_polynomial( folded ) ;
}

static short texture_coordinate( float coordinate, float scale,
	float offset )
{
	return ( short )( ( coordinate * scale + offset ) *
		MGS00_STAMP_UV_SCALE ) ;
}

static void set_node_layer_uv( MGS00_STAMP_ATTRIBUTE *attributes,
	DG_TEX const *texture, float const u[ 4 ], float const v[ 4 ],
	float offsetU, float offsetV )
{
	int i ;

	for( i = 0 ; i < MGS00_STAMP_VERTICES_PER_NODE ; i++ ){
		attributes[ i ].u = texture_coordinate( u[ i ] + offsetU,
			texture->u_scale, texture->u_offset ) ;
		attributes[ i ].v = texture_coordinate( v[ i ] + offsetV,
			texture->v_scale, texture->v_offset ) ;
	}
}

static int stamp_surface_valid( MGS00_STAMP_SURFACE *surface )
{
	if( surface->flags & MGS00_STAMP_SURFACE_DEAD ) return 0 ;
	if( surface->flags & MGS00_STAMP_SURFACE_STATIC ) return 1 ;
	if( ( surface->flags & MGS00_STAMP_SURFACE_DYNAMIC ) == 0 ) return 0 ;
	return HZD_IsPlaneMaterialIdle( surface->state ) ;
}

static int stamp_node_far_outside( MGS00_STAMP_NODE *node,
	FVECTOR const *cameraPosition, FMATRIX const *projection )
{
	FVECTOR difference ;
	FVECTOR clip ;
	int outside ;

	vector_subtract( &difference, &node->position, cameraPosition ) ;
	transform_vector( &clip, projection, &node->position ) ;
	outside = clip.vw <= clip.vz ;
	if( !outside ){
		outside = fabsf( clip.vx / clip.vw ) > MGS00_STAMP_CULL_SCALE ||
			fabsf( clip.vy / clip.vw ) > MGS00_STAMP_CULL_SCALE ;
	}
	return outside && vector_length_squared( &difference ) >
		MGS00_STAMP_CULL_DISTANCE_SQ ;
}

static void build_pending_uv( MGS00_STAMP_SOURCE_WORK *work,
	MGS00_STAMP_NODE *node, MGS00_STAMP_ATTRIBUTE *attribute[ 3 ],
	FVECTOR const *cameraPosition )
{
	MGS00_STAMP_PATTERN const *pattern ;
	FVECTOR direction ;
	float sine ;
	float cosine ;
	float sineSize ;
	float cosineSize ;
	float parallaxX ;
	float parallaxZ ;
	float u[ 4 ] ;
	float v[ 4 ] ;

	pattern = &StampPatterns[ node->variant ] ;
	stamp_sine_cosine( node->angle, &sine, &cosine ) ;
	sineSize = sine * pattern->halfSize ;
	cosineSize = cosine * pattern->halfSize ;

	u[ 0 ] = pattern->u + cosineSize ;
	u[ 1 ] = pattern->u + sineSize ;
	u[ 2 ] = pattern->u - sineSize ;
	u[ 3 ] = pattern->u - cosineSize ;
	v[ 0 ] = pattern->v + sineSize ;
	v[ 1 ] = pattern->v - cosineSize ;
	v[ 2 ] = pattern->v + cosineSize ;
	v[ 3 ] = pattern->v - sineSize ;

	set_node_layer_uv( attribute[ 0 ], work->textures[ 0 ], u, v,
		0.0F, 0.0F ) ;

	vector_subtract( &direction, &node->position, cameraPosition ) ;
	vector_normalize( &direction ) ;
	parallaxX = direction.vx * pattern->parallax ;
	parallaxZ = direction.vz * pattern->parallax ;
	set_node_layer_uv( attribute[ 1 ], work->textures[ 1 ], u, v,
		-parallaxZ, -parallaxX ) ;
	set_node_layer_uv( attribute[ 2 ], work->textures[ 2 ], u, v,
		parallaxZ, parallaxX ) ;
}

static void update_meshes( MGS00_STAMP_SOURCE_WORK *work )

{
	MGS00_STAMP_NODE *node ;
	MGS00_STAMP_NODE *next ;
	MGS00_STAMP_NODE *previous ;
	MGS00_STAMP_PENDING *pending ;
	MGS00_STAMP_ATTRIBUTE *attributeWrite[ 3 ] ;
	MGS00_STAMP_ATTRIBUTE *attributeRead[ 3 ] ;
	FVECTOR *vertexWrite ;
	FVECTOR *vertexRead ;
	FVECTOR const *cameraPosition ;
	FMATRIX const *projection ;
	int writeIndex ;
	int readIndex ;
	int processedVertices ;
	int shifted ;
	int remove ;
	int layer ;
	int i ;

	processedVertices = 0 ;
	shifted = 0 ;
	previous = NULL ;
	node = work->active ;
	cameraPosition = ( FVECTOR const * )( CAM_GetMatrixPtr() + 12 ) ;
	projection = ( FMATRIX const * )CAM_GetProjMatrixPtr() ;

	vertexWrite = NULL ;
	vertexRead = NULL ;
	for( layer = 0 ; layer < MGS00_STAMP_LAYER_COUNT ; layer++ ){
		writeIndex = 1 - mesh_buffer_index( work->parts[ layer ] ) ;
		mesh_set_buffer_index( work->parts[ layer ], writeIndex ) ;
		readIndex = 1 - writeIndex ;
		attributeWrite[ layer ] = ( MGS00_STAMP_ATTRIBUTE * )
			work->parts[ layer ]->attributeBuf[ writeIndex ] ;
		attributeRead[ layer ] = ( MGS00_STAMP_ATTRIBUTE * )
			work->parts[ layer ]->attributeBuf[ readIndex ] ;
		if( layer == 0 ){
			vertexWrite = work->parts[ layer ]->vertexBuf[
				writeIndex ] ;
			vertexRead = work->parts[ layer ]->vertexBuf[
				readIndex ] ;
		}
	}

	while( node != NULL ){
		next = node->next ;
		if( shifted || ( node->flags & MGS00_STAMP_NODE_COPY ) ){
			memcpy( vertexWrite, vertexRead,
				sizeof( FVECTOR ) * MGS00_STAMP_VERTICES_PER_NODE ) ;
			for( layer = 0 ; layer < MGS00_STAMP_LAYER_COUNT ; layer++ ){
				memcpy( attributeWrite[ layer ], attributeRead[ layer ],
					sizeof( MGS00_STAMP_ATTRIBUTE ) *
					MGS00_STAMP_VERTICES_PER_NODE ) ;
			}
			node->flags &= ~MGS00_STAMP_NODE_COPY ;
		}

		vertexWrite += MGS00_STAMP_VERTICES_PER_NODE ;
		vertexRead += MGS00_STAMP_VERTICES_PER_NODE ;
		for( layer = 0 ; layer < MGS00_STAMP_LAYER_COUNT ; layer++ ){
			attributeWrite[ layer ] += MGS00_STAMP_VERTICES_PER_NODE ;
			attributeRead[ layer ] += MGS00_STAMP_VERTICES_PER_NODE ;
		}

		node->life-- ;
		remove = node->life < 0 &&
			work->activeCount >= MGS00_STAMP_RECYCLE_FLOOR &&
			stamp_node_far_outside( node, cameraPosition, projection ) ;
		if( !remove ) remove = !stamp_surface_valid( node->surface ) ;
		if( remove ){
			vertexWrite -= MGS00_STAMP_VERTICES_PER_NODE ;
			for( layer = 0 ; layer < MGS00_STAMP_LAYER_COUNT ; layer++ ){
				attributeWrite[ layer ] -= MGS00_STAMP_VERTICES_PER_NODE ;
			}
			node->flags |= MGS00_STAMP_NODE_RECYCLED ;
			if( previous == NULL ) work->active = next ;
			else previous->next = next ;
			push_free_node( work, node ) ;
			work->activeCount-- ;
			shifted = 1 ;
		}else{
			previous = node ;
		}
		node = next ;
		processedVertices += MGS00_STAMP_VERTICES_PER_NODE ;
	}

	pending = work->pending ;
	for( i = 0 ; i < work->pendingCount ; i++, pending++ ){
		node = pop_free_node( work ) ;
		if( node == NULL ) break ;
		append_active_node( work, node ) ;
		AN_VecLerp( 0.5F, &node->position, &pending->corner[ 0 ],
			&pending->corner[ 3 ] ) ;
		node->surface = pending->surface ;
		node->flags = MGS00_STAMP_NODE_COPY ;
		node->variant = pending->variant ;
		node->angle = pending->angle ;
		node->life = MGS00_STAMP_LIFE ;
		work->activeCount++ ;

		memcpy( vertexWrite, pending->corner,
			sizeof( pending->corner ) ) ;
		build_pending_uv( work, node, attributeWrite, cameraPosition ) ;
		vertexWrite += MGS00_STAMP_VERTICES_PER_NODE ;
		for( layer = 0 ; layer < MGS00_STAMP_LAYER_COUNT ; layer++ ){
			attributeWrite[ layer ] += MGS00_STAMP_VERTICES_PER_NODE ;
		}
		processedVertices += MGS00_STAMP_VERTICES_PER_NODE ;
	}

	for( i = processedVertices ; i < MGS00_STAMP_VERTEX_COUNT ; i++ ){
		memset( vertexWrite++, 0, sizeof( FVECTOR ) ) ;
	}
	work->pendingCount = 0 ;
}

static void release_resources( MGS00_STAMP_SOURCE_WORK *work )

{
	int i ;

	for( i = 0 ; i < MGS00_STAMP_LAYER_COUNT ; i++ ){
		if( work->parts[ i ] != NULL ){
			TEX_ReleaseTexturePage( work->parts[ i ] ) ;
			GS_FreeMeshPart( work->parts[ i ] ) ;
			work->parts[ i ] = NULL ;
		}
	}
	*source_handle() = 0 ;
}

static void init_layer_attributes( GS_MESH_PART *part, u_int color,
	int count )
{
	MGS00_STAMP_ATTRIBUTE *attribute[ 2 ] ;
	MGS00_STAMP_ATTRIBUTE value ;
	int buffer ;
	int vertex ;
	int i ;

	attribute[ 0 ] = ( MGS00_STAMP_ATTRIBUTE * )part->attributeBuf[ 0 ] ;
	attribute[ 1 ] = ( MGS00_STAMP_ATTRIBUTE * )part->attributeBuf[ 1 ] ;
	memset( &value, 0, sizeof( value ) ) ;
	value.r = ( short )( color & 0xff ) ;
	value.g = ( short )( ( color >> 8 ) & 0xff ) ;
	value.b = ( short )( ( color >> 16 ) & 0xff ) ;
	value.a = 63 ;
	value.q = 4096 ;

	for( i = 0 ; i < count ; i++ ){
		for( vertex = 0 ; vertex < MGS00_STAMP_VERTICES_PER_NODE ; vertex++ ){
			value.flags = vertex < 2 ? -28673 : 4095 ;
			for( buffer = 0 ; buffer < 2 ; buffer++ ){
				*attribute[ buffer ]++ = value ;
			}
		}
	}
}

static void init_base_mesh( GS_MESH_PART *part, u_int color,
	int count )
{
	FVECTOR *vertex[ 2 ] ;
	int buffer ;
	int i ;

	vertex[ 0 ] = part->vertexBuf[ 0 ] ;
	vertex[ 1 ] = part->vertexBuf[ 1 ] ;
	for( i = 0 ; i < count * MGS00_STAMP_VERTICES_PER_NODE ; i++ ){
		for( buffer = 0 ; buffer < 2 ; buffer++ ){
			memset( vertex[ buffer ]++, 0, sizeof( FVECTOR ) ) ;
		}
	}
	init_layer_attributes( part, color, count ) ;
}

static void set_mesh_alpha_state( GS_MESH_PART *part, u_long64 state )
{
	part->texture.alpha.data = state ;
}

static int get_resources( MGS00_STAMP_SOURCE_WORK *work )

{
	static u_char const TextureName0[] = "blood_tbl05_alp" ;
	static u_char const TextureName1[] = "blood_tbl06_alp" ;
	static u_char const TextureName2[] = "blood_tbl06_alp" ;
	static u_char const *const TextureNames[ 3 ] = {
		TextureName0, TextureName1, TextureName2
	} ;
	MGS00_STAMP_NODE *node ;
	GS_MESH_PART *part ;
	u_int flags ;
	int i ;

	memset( work->parts, 0, sizeof( work->parts ) ) ;
	memset( work->textures, 0, sizeof( work->textures ) ) ;
	work->active = NULL ;
	work->free = NULL ;
	work->pendingCount = 0 ;
	work->reserved24564 = -1 ;
	work->activeCount = 0 ;

	for( i = 0 ; i < MGS00_STAMP_LAYER_COUNT ; i++ ){
		work->textures[ i ] = DG_GetTexture( STR_Strcode(
			TextureNames[ i ] ) ) ;
		flags = i == 0 ? MGS00_STAMP_BASE_FLAGS :
			MGS00_STAMP_LAYER_FLAGS ;
		part = GS_CreateMeshPart( flags, 32, 64 ) ;
		if( part != NULL ) TEX_AcquireTexturePage( part, 0 ) ;
		work->parts[ i ] = part ;
		if( part == NULL ) return -1 ;
		TEX_BindMeshTexture( part, work->textures[ i ] ) ;
		set_mesh_alpha_state( part, StampAlphaState[ i ] ) ;

		if( i == 0 ){
			init_base_mesh( part, StampColors[ i ],
				MGS00_STAMP_NODE_COUNT ) ;
		}else{
			GS_InitMeshPartRows( part,
				work->parts[ 0 ]->vertexBuf[ 0 ],
				work->parts[ 0 ]->vertexBuf[ 1 ],
				work->layerAttributes[ ( i - 1 ) * 2 ],
				work->layerAttributes[ ( i - 1 ) * 2 + 1 ] ) ;
			init_layer_attributes( part, StampColors[ i ],
				MGS00_STAMP_NODE_COUNT ) ;
		}
	}

	for( i = 0 ; i < MGS00_STAMP_PENDING_COUNT ; i++ ){
		work->pending[ i ].flags = 0 ;
	}
	for( i = 0 ; i < MGS00_STAMP_NODE_COUNT ; i++ ){
		node = &work->nodes[ i ] ;
		push_free_node( work, node ) ;
		node->flags = 0 ;
	}
	*source_handle() = work->actor.handle ;
	return 0 ;
}

static void Act( void *actorContext )
{
	MGS00_STAMP_SOURCE_WORK *work = actorContext ;

	update_meshes( work ) ;
}

static void Die( void *actorContext, u_long flags )

{
	MGS00_STAMP_SOURCE_WORK *work = actorContext ;

	work->actor.vtable = &FootstampSourceVtable ;
	release_resources( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
	    ( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( work ) ;
	}
}

static MGS00_STAMP_SOURCE_WORK *resolve_source( void )
{
	u_long handle ;

	handle = *source_handle() ;
	if( handle == 0 ) return NULL ;
	return ( MGS00_STAMP_SOURCE_WORK * )ACT_ResolveHandle( handle ) ;
}

static void seed_pending_stamp( MGS00_STAMP_PENDING *pending,
	MGS00_STAMP_SURFACE *surface )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	pending->surface = surface ;
	pending->flags = 0 ;
	pending->variant = ( signed char )( ( random_seed >> 4 ) % 7 ) ;
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	pending->angle = ( short )( ( random_seed >> 4 ) & 0x0fff ) ;
}

void MGS00_QueueFootstampBasis( FVECTOR const *center,
	FVECTOR const *axis, void *surfacePtr )
{
	MGS00_STAMP_SOURCE_WORK *work ;
	MGS00_STAMP_PENDING *pending ;
	MGS00_STAMP_SURFACE *surface ;
	FVECTOR side ;

	work = resolve_source() ;
	if( work == NULL || work->pendingCount >= MGS00_STAMP_PENDING_COUNT ){
		return ;
	}
	surface = ( MGS00_STAMP_SURFACE * )surfacePtr ;
	pending = &work->pending[ work->pendingCount ] ;
	vector_cross( &side, axis, &surface->normal ) ;
	vector_add( &pending->corner[ 0 ], center, axis ) ;
	vector_add( &pending->corner[ 1 ], center, &side ) ;
	vector_subtract( &pending->corner[ 2 ], center, &side ) ;
	vector_subtract( &pending->corner[ 3 ], center, axis ) ;
	seed_pending_stamp( pending, surface ) ;
	work->pendingCount++ ;
}

void MGS00_QueueFootstampQuad( FVECTOR const corners[ 4 ],
	void *surfacePtr )
{
	MGS00_STAMP_SOURCE_WORK *work ;
	MGS00_STAMP_PENDING *pending ;

	work = resolve_source() ;
	if( work == NULL || work->pendingCount >= MGS00_STAMP_PENDING_COUNT ){
		return ;
	}
	pending = &work->pending[ work->pendingCount ] ;
	memcpy( pending->corner, corners, sizeof( pending->corner ) ) ;
	seed_pending_stamp( pending, ( MGS00_STAMP_SURFACE * )surfacePtr ) ;
	work->pendingCount++ ;
}

u_long MGS00_NewFootstampSource( void )
{
	MGS00_STAMP_SOURCE_WORK *work ;
	u_long handle ;

	work = ( MGS00_STAMP_SOURCE_WORK * )MEM_Alloc(
		sizeof( MGS00_STAMP_SOURCE_WORK ), 2, 16 ) ;
	if( work == NULL ) return 0 ;
	FootstampSourceConstruct( work ) ;
	handle = ACT_CreateNode( &work->actor, MGS00_STAMP_ACTOR_KIND,
		MGS00_STAMP_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( get_resources( work ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}
