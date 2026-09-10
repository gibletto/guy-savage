#include "mgs_type.h"
#include "stage_math.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libdg/libdg.h"

#include <string.h>
#include "libsnd.h"

#define MGS00_FLUSH_WORK_SIZE		( 0x70 + 12 * sizeof( void * ) )
#define MGS00_FLUSH_ACTOR_KIND		4
#define MGS00_FLUSH_ACTOR_PRIORITY	0x80
#define MGS00_FLUSH_MESH_FLAGS		0x000b0002U
#define MGS00_FLUSH_VISIBLE		0x00003000U
#define MGS00_FLUSH_TEXTURED		0x10000000U
#define MGS00_FLUSH_TEXTURE_STATE	72
#define MGS00_FLUSH_PI			3.1415927F
#define MGS00_FLUSH_HALF_PI		1.5707964F
#define MGS00_FLUSH_TWO_PI		6.2831855F

typedef struct _MGS00_FLUSH_ATTRIBUTE {
	short r, g, b, a ;
	short u, v, q, adc ;
} MGS00_FLUSH_ATTRIBUTE ;

typedef struct _MGS00_FLUSH_WORK {
	ACT_NODE actor ;
	GS_MESH_PART *part ;
	u_int reserved44[ 3 ] ;
	FMATRIX matrix ;
	u_char triangleCount ;
	u_char reserved91 ;
	u_short vertexCount ;
	u_short life ;
	u_short reserved96 ;
	float alphaStep ;
	u_int reserved9c ;
} MGS00_FLUSH_WORK ;

typedef char mgs00_flush_attribute_size_check[
	sizeof( MGS00_FLUSH_ATTRIBUTE ) == 0x10 ? 1 : -1 ] ;
typedef char mgs00_flush_work_size_check[
	sizeof( MGS00_FLUSH_WORK ) == MGS00_FLUSH_WORK_SIZE ? 1 : -1 ] ;
typedef char mgs00_flush_work_offset_check[
	__builtin_offsetof( MGS00_FLUSH_WORK, part ) == 0x18 + 10 * sizeof( void * ) &&
	__builtin_offsetof( MGS00_FLUSH_WORK, matrix ) == 0x20 + 12 * sizeof( void * ) &&
	__builtin_offsetof( MGS00_FLUSH_WORK, triangleCount ) == 0x60 + 12 * sizeof( void * ) &&
	__builtin_offsetof( MGS00_FLUSH_WORK, vertexCount ) == 0x62 + 12 * sizeof( void * ) &&
	__builtin_offsetof( MGS00_FLUSH_WORK, life ) == 0x64 + 12 * sizeof( void * ) &&
	__builtin_offsetof( MGS00_FLUSH_WORK, alphaStep ) == 0x68 + 12 * sizeof( void * ) ? 1 : -1 ] ;

static void FlushParticleUpdate( void *actorContext ) ;
static void FlushParticleDestruct( void *actorContext, u_long flags ) ;

static ACT_VTABLE const FlushParticleVtable = {
	.destroy = FlushParticleDestruct,
	.update = FlushParticleUpdate
} ;

static u_int flush_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float flush_random_unit( void )
{
	union {
		u_int bits ;
		float value ;
	} random ;

	random.bits = ( flush_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float flush_sine_polynomial( float value )
{
	float square, cube, fifth, seventh, ninth ;

	square = value * value ;
	cube = square * value ;
	fifth = cube * square ;
	seventh = fifth * square ;
	ninth = seventh * square ;
	return value + cube * -0.16666657F + fifth * 0.0083330255F +
		seventh * -0.00019807414F + ninth * 2.601887E-06F ;
}

static float flush_sine( float angle )
{
	if( angle > MGS00_FLUSH_HALF_PI ) angle = MGS00_FLUSH_PI - angle ;
	else if( angle < -MGS00_FLUSH_HALF_PI ){
		angle = -MGS00_FLUSH_PI - angle ;
	}
	return flush_sine_polynomial( angle ) ;
}

static float flush_cosine( float angle )
{
	if( angle > 0.0F ) angle = MGS00_FLUSH_HALF_PI - angle ;
	else angle += MGS00_FLUSH_HALF_PI ;
	return flush_sine_polynomial( angle ) ;
}

static int flush_mesh_buffer( GS_MESH_PART *part )
{
	return ( int )part->bufferClock ;
}

static void flush_set_mesh_buffer( GS_MESH_PART *part, int buffer )
{
	part->bufferClock = ( u_int )buffer ;
}

static int flush_truncate( float value )
{
	return ( int )value ;
}

static void flush_identity( FMATRIX *matrix )
{
	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ;
	matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ;
	matrix->m[ 3 ][ 3 ] = 1.0F ;
}

static void flush_transform( FVECTOR *destination, FMATRIX const *matrix,
	FVECTOR const *source )
{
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

static void FlushParticleConstruct( MGS00_FLUSH_WORK *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &FlushParticleVtable ;
}

static void FlushParticleDestruct( void *actorContext,
	u_long flags )
{
	MGS00_FLUSH_WORK *work = actorContext ;

	work->actor.vtable = &FlushParticleVtable ;
	if( work->part != NULL ){
		TEX_ReleaseTexturePage( work->part ) ;
		GS_FreeMeshPart( work->part ) ;
	}
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( work ) ;
	}
}

static void flush_set_triangle_attributes( MGS00_FLUSH_ATTRIBUTE *attribute,
	DG_TEX const *texture, u_int color )
{
	float shade, alphaShade ;
	int r, g, b, a ;
	int u[ 3 ], v[ 3 ] ;
	int i ;

	r = ( int )( color & 0xffU ) ;
	g = ( int )( ( color >> 8 ) & 0xffU ) ;
	b = ( int )( ( color >> 16 ) & 0xffU ) ;
	a = ( int )( color >> 24 ) ;
	u[ 0 ] = flush_truncate( ( texture->u_offset +
		texture->u_scale * 0.4F ) * 4096.0F ) ;
	v[ 0 ] = flush_truncate( texture->v_offset * 4096.0F ) ;
	u[ 1 ] = flush_truncate( ( texture->u_offset +
		texture->u_scale * 0.5F ) * 4096.0F ) ;
	v[ 1 ] = flush_truncate( ( texture->v_offset +
		texture->v_scale * 0.4F ) * 4096.0F ) ;
	u[ 2 ] = flush_truncate( ( texture->u_offset +
		texture->u_scale * 0.6F ) * 4096.0F ) ;
	v[ 2 ] = v[ 0 ] ;
	shade = flush_random_unit() * 0.7F + 0.3F ;
	alphaShade = flush_random_unit() * 0.5F + 0.5F ;
	for( i = 0 ; i < 3 ; i++ ){
		attribute[ i ].r = ( short )flush_truncate( ( float )r * shade ) ;
		attribute[ i ].g = ( short )flush_truncate( ( float )g * shade ) ;
		attribute[ i ].b = ( short )b ;
		attribute[ i ].a = ( short )flush_truncate(
			( float )a * alphaShade ) ;
		attribute[ i ].u = ( short )u[ i ] ;
		attribute[ i ].v = ( short )v[ i ] ;
		attribute[ i ].q = 4096 ;
		attribute[ i ].adc = ( short )( i < 2 ? -28673 : 4095 ) ;
	}
}

static int FlushParticleInit( MGS00_FLUSH_WORK *work,
	FMATRIX const *matrix, int triangleCount, int duration,
	float scale, u_int color )
{
	GS_MESH_PART *part ;
	DG_TEX *texture ;
	FVECTOR *vertex ;
	MGS00_FLUSH_ATTRIBUTE *attribute ;
	FVECTOR local ;
	float angle[ 3 ] ;
	float halfWidth, offset, radius ;
	int buffer ;
	int i, j ;

	work->matrix = *matrix ;
	work->triangleCount = ( u_char )triangleCount ;
	work->vertexCount = ( u_short )( work->triangleCount * 3 ) ;
	work->life = ( u_short )( ( duration & 0xffff ) / 5 ) ;
	part = GS_CreateMeshPartSimple( MGS00_FLUSH_MESH_FLAGS,
		work->vertexCount ) ;
	work->part = part ;
	if( part != NULL ) TEX_AcquireTexturePage( part, 0 ) ;
	if( part == NULL ){
		DBG_Printf( "prim null\n" ) ;
		return -1 ;
	}
	texture = DG_GetTexture( STR_Strcode(
		( u_char const * )"flush_alp" ) ) ;
	TEX_BindMeshTexture( part, texture ) ;
	part->flags |= MGS00_FLUSH_VISIBLE ;
	part->texture.alpha.data = MGS00_FLUSH_TEXTURE_STATE ;
	flush_identity( &part->local ) ;
	part->flags |= MGS00_FLUSH_TEXTURED ;
	buffer = flush_mesh_buffer( part ) ;
	memcpy( &part->sortPoint, part->vertexBuf[ buffer ],
		sizeof( FVECTOR ) ) ;

	vertex = part->vertexBuf[ buffer ] ;
	for( i = 0 ; i < ( int )work->triangleCount ; i++ ){
		halfWidth = ( flush_random_unit() * 0.3F + 0.1F ) * 0.5F ;
		offset = flush_random_unit() * 0.7853982F ;
		angle[ 0 ] = ( float )i * MGS00_FLUSH_TWO_PI /
			( float )work->triangleCount ;
		angle[ 1 ] = angle[ 0 ] + offset + halfWidth ;
		angle[ 2 ] = angle[ 1 ] + halfWidth ;
		for( j = 0 ; j < 3 ; j++ ){
			radius = j == 1 ? flush_random_unit() * 60.0F : scale ;
			local.vx = flush_cosine( angle[ j ] ) * radius ;
			local.vy = flush_sine( angle[ j ] ) * radius ;
			local.vz = 0.0F ;
			local.vw = 1.0F ;
			flush_transform( &vertex[ i * 3 + j ], &work->matrix,
				&local ) ;
		}
	}

	attribute = ( MGS00_FLUSH_ATTRIBUTE * )( void * )
		part->attributeBuf[ buffer ] ;
	for( i = 0 ; i < ( int )work->triangleCount ; i++ ){
		flush_set_triangle_attributes( &attribute[ i * 3 ], texture,
			color ) ;
	}
	AN_CommitSkinBufferA( part ) ;
	work->alphaStep = ( float )( color >> 24 ) / ( float )work->life ;
	for( i = 0 ; i < ( int )work->vertexCount ; i++ ){
		attribute[ i ].a = ( short )( attribute[ i ].a -
			flush_truncate( work->alphaStep ) ) ;
	}
	work->alphaStep += work->alphaStep ;
	return 0 ;
}

static void FlushParticleUpdate( void *actorContext )
{
	MGS00_FLUSH_WORK *work = actorContext ;

	MGS00_FLUSH_ATTRIBUTE *attribute ;
	float alpha ;
	int buffer ;
	int i ;

	work->part->flags &= ~MGS00_FLUSH_VISIBLE ;
	buffer = 1 - flush_mesh_buffer( work->part ) ;
	flush_set_mesh_buffer( work->part, buffer ) ;
	attribute = ( MGS00_FLUSH_ATTRIBUTE * )( void * )
		work->part->attributeBuf[ buffer ] ;
	for( i = 0 ; i < ( int )work->vertexCount ; i++ ){
		alpha = ( float )attribute[ i ].a - work->alphaStep ;
		if( alpha < 0.0F ) alpha = 0.0F ;
		attribute[ i ].a = ( short )flush_truncate( alpha ) ;
	}
	work->life-- ;
	if( work->life == 0xffffU ) ACT_DestroyNode( &work->actor ) ;
}

u_long MGS00_NewFlushParticle( FMATRIX const *matrix, int triangleCount,
	int duration, u_int color, float scale )
{
	MGS00_FLUSH_WORK *work ;
	u_long handle ;
	float available, total ;

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) goto error ;
	work = ( MGS00_FLUSH_WORK * )MEM_Alloc( sizeof( *work ), 2, 16 ) ;
	if( work != NULL ) FlushParticleConstruct( work ) ;
	if( work == NULL ) goto error ;
	handle = ACT_CreateNode( &work->actor, MGS00_FLUSH_ACTOR_KIND,
		MGS00_FLUSH_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		goto error ;
	}
	if( FlushParticleInit( work, matrix, triangleCount, duration,
		scale, color ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		goto error ;
	}
	return handle ;

error:
	DBG_Printf( "handle == GV_HANDLE_ERROR\n" ) ;
	return 0 ;
}
