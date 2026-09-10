#include "John_burst_pair.h"
#include "overlay_helpers.h"
#include "stage_math.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libmt/libmt.h"

#include <math.h>
#include <stddef.h>
#include <string.h>
#include "libsnd.h"

#define BURST_RING_WORK_SIZE	( 0x80 + 12 * sizeof( void * ) )
#define BURST_FLASH_WORK_SIZE	( 0x28 + 14 * sizeof( void * ) )
#define BURST_PARTICLE_KIND	4
#define BURST_PARTICLE_PRIORITY	0x80

typedef struct _BURST_ATTRIBUTE {
	short r, g, b, a ;
	short u, v, q, adc ;
} BURST_ATTRIBUTE ;

typedef struct _BURST_RING {
	ACT_NODE actor ;
	GS_MESH_PART *part ;
	u_char segmentCount ;
	u_short vertexCount ;
	short life ;
	u_short reserved4a ;
	float *radius ;
	FMATRIX *segmentMatrix ;
	FVECTOR expand[ 4 ] ;
	float alphaStep ;
	float expandStep ;
	u_int reserveda8[ 2 ] ;
} BURST_RING ;

typedef struct _BURST_FLASH {
	ACT_NODE actor ;
	GS_MESH_PART *frontPart ;
	GS_MESH_PART *backPart ;
	u_char segmentCount ;
	u_char particleCount ;
	u_short vertexCount ;
	u_short life ;
	u_short halfLife ;
	u_short fadeLife ;
	FVECTOR *position ;
	float alphaStep ;
	u_int reserved5c ;
} BURST_FLASH ;

typedef char burst_ring_layout_check[
	sizeof( BURST_RING ) == BURST_RING_WORK_SIZE ? 1 : -1 ] ;
typedef char burst_flash_layout_check[
	sizeof( BURST_FLASH ) == BURST_FLASH_WORK_SIZE ? 1 : -1 ] ;

static void BurstRingAct( void *object ) ;
static void BurstRingDie( BURST_RING *work, u_long flags ) ;
static void BurstRingReleasePart( BURST_RING *work ) ;
static void BurstFlashAct( void *object ) ;
static void BurstFlashDie( BURST_FLASH *work, u_long flags ) ;
static void BurstRingDeletingDestructor( void *object,
	u_long flags ) ;
static void BurstFlashDeletingDestructor( void *object,
	u_long flags ) ;

static ACT_VTABLE const BurstRingVtable = {
	.destroy = BurstRingDeletingDestructor,
	.update = BurstRingAct
} ;

static ACT_VTABLE const BurstFlashVtable = {
	.destroy = BurstFlashDeletingDestructor,
	.update = BurstFlashAct
} ;

static void BurstRingDeletingDestructor( void *object,
	u_long flags )
{
	BURST_RING *work = object ;

	BurstRingDie( work, flags ) ;
}

static void BurstFlashDeletingDestructor( void *object,
	u_long flags )
{
	BURST_FLASH *work = object ;

	BurstFlashDie( work, flags ) ;
}

static void BurstRingConstruct( BURST_RING *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &BurstRingVtable ;
}

static void BurstFlashConstruct( BURST_FLASH *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &BurstFlashVtable ;
}

static u_int burst_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float burst_random_signed( void )
{
	union {
		u_int bits ;
		float value ;
	} random ;

	random.bits = ( burst_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static float burst_random_unit( void )
{
	union {
		u_int bits ;
		float value ;
	} random ;

	random.bits = ( burst_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static short burst_short( float value )
{
	return ( short )( int )value ;
}

static int burst_mesh_buffer( GS_MESH_PART *part )
{
	return ( int )part->bufferClock ;
}

static void burst_set_mesh_buffer( GS_MESH_PART *part, int index )
{
	part->bufferClock = ( u_int )index ;
}

static void burst_free_part( GS_MESH_PART *part, int releaseTexture )
{
	if( part == NULL ) return ;
	if( releaseTexture ) TEX_ReleaseTexturePage( part ) ;
	GS_FreeMeshPart( part ) ;
}

static void BurstRingReleasePart( BURST_RING *work )
{
	if( work->part != NULL ){
		TEX_ReleaseTexturePage( work->part ) ;
		GS_FreeMeshPart( work->part ) ;
	}
}

static void burst_matrix_identity( FMATRIX *matrix )
{
	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ; matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ; matrix->m[ 3 ][ 3 ] = 1.0F ;
}

static void burst_matrix_euler( FMATRIX *matrix, float x, float y,
	float z )
{
	burst_matrix_identity( matrix ) ;
	MT_RotMatrixX( matrix, matrix, x ) ;
	MT_RotMatrixY( matrix, matrix, y ) ;
	MT_RotMatrixZ( matrix, matrix, z ) ;
}

static void burst_transform( FVECTOR *out, FMATRIX const *matrix,
	FVECTOR const *in )
{
	FVECTOR source ;

	source = *in ;
	out->vx = matrix->m[ 0 ][ 0 ] * source.vx +
		matrix->m[ 1 ][ 0 ] * source.vy +
		matrix->m[ 2 ][ 0 ] * source.vz + matrix->m[ 3 ][ 0 ] ;
	out->vy = matrix->m[ 0 ][ 1 ] * source.vx +
		matrix->m[ 1 ][ 1 ] * source.vy +
		matrix->m[ 2 ][ 1 ] * source.vz + matrix->m[ 3 ][ 1 ] ;
	out->vz = matrix->m[ 0 ][ 2 ] * source.vx +
		matrix->m[ 1 ][ 2 ] * source.vy +
		matrix->m[ 2 ][ 2 ] * source.vz + matrix->m[ 3 ][ 2 ] ;
	out->vw = matrix->m[ 0 ][ 3 ] * source.vx +
		matrix->m[ 1 ][ 3 ] * source.vy +
		matrix->m[ 2 ][ 3 ] * source.vz + matrix->m[ 3 ][ 3 ] ;
}

static void burst_build_ring( BURST_RING *work, DG_TEX *texture,
	FVECTOR const *position, u_int color )
{
	FVECTOR *vertex ;
	BURST_ATTRIBUTE *attribute ;
	short u0, u1, v0, v1 ;
	int i, j ;

	TEX_BindMeshTexture( work->part, texture ) ;
	work->part->texture.alpha.data = 0x48 ;
	vertex = work->part->vertexBuf[ 0 ] ;
	attribute = ( BURST_ATTRIBUTE * )( void * )work->part->attributeBuf[ 0 ] ;
	u0 = burst_short( texture->u_offset * 4096.0F ) ;
	u1 = burst_short( ( texture->u_offset + texture->u_scale ) * 4096.0F ) ;
	v0 = burst_short( texture->v_offset * 4096.0F ) ;
	v1 = burst_short( ( texture->v_offset + texture->v_scale ) * 4096.0F ) ;
	for( i = 0 ; i < ( int )work->segmentCount ; i++ ){
		for( j = 0 ; j < 4 ; j++ ){
			vertex[ i * 4 + j ] = *position ;
			attribute[ i * 4 + j ].r = ( short )( color & 0xffU ) ;
			attribute[ i * 4 + j ].g = ( short )( color >> 8 & 0xffU ) ;
			attribute[ i * 4 + j ].b = ( short )( color >> 16 & 0xffU ) ;
			attribute[ i * 4 + j ].a = ( short )( color >> 24 & 0xffU ) ;
			attribute[ i * 4 + j ].u = j & 1 ? u1 : u0 ;
			attribute[ i * 4 + j ].v = j < 2 ? v0 : v1 ;
			attribute[ i * 4 + j ].q = 0x1000 ;
			attribute[ i * 4 + j ].adc = j < 2 ?
				( short )( u_short )0x8fff : 0x0fff ;
		}
	}
	MGS00_CopyMeshStream( work->part->vertexBuf[ 1 ], vertex, 0x10,
		work->vertexCount ) ;
	MGS00_CopyMeshStream( work->part->attributeBuf[ 1 ], attribute, 0x10,
		work->vertexCount ) ;
}

static int BurstRingInit( BURST_RING *work, float angle, float radius,
	float extent, FVECTOR const *position, int life, int count,
	u_int color )
{
	DG_TEX *texture ;
	BURST_ATTRIBUTE *attribute ;
	FVECTOR local, transformed ;
	float randomAngle ;
	float scaleX, scaleY, segmentAlpha ;
	int i, j ;

	work->segmentCount = ( u_char )life ;
	work->vertexCount = ( u_short )( work->segmentCount * 4 ) ;
	work->life = ( short )( ( count & 0xffff ) / 5 ) ;
	work->radius = ( float * )MEM_Alloc( work->segmentCount * 4, 2, 0x10 ) ;
	work->segmentMatrix = ( FMATRIX * )MEM_Alloc(
		work->segmentCount * sizeof( FMATRIX ), 2, 0x10 ) ;
	work->part = GS_CreateMeshPartSimple( 0x400a0002U, work->vertexCount ) ;
	if( work->part != NULL ) TEX_AcquireTexturePage( work->part, 0 ) ;
	if( work->radius == NULL || work->segmentMatrix == NULL ||
		work->part == NULL ){
		DBG_Printf( "prim == null" ) ;
		return -1 ;
	}
	texture = DG_GetTexture( STR_Strcode( ( u_char const * )"swd_imp_alp" ) ) ;
	burst_build_ring( work, texture, position, color ) ;
	work->part->flags |= DG_PRIM2_INVISIBLE ;
	work->expand[ 0 ] = ( FVECTOR ){ -1.0F, -1.0F, 0.0F, 1.0F } ;
	work->expand[ 1 ] = ( FVECTOR ){ 1.0F, -1.0F, 0.0F, 1.0F } ;
	work->expand[ 2 ] = ( FVECTOR ){ -1.0F, 1.0F, 0.0F, 1.0F } ;
	work->expand[ 3 ] = ( FVECTOR ){ 1.0F, 1.0F, 0.0F, 1.0F } ;
	attribute = ( BURST_ATTRIBUTE * )( void * )work->part->attributeBuf[ 0 ] ;
	for( i = 0 ; i < ( int )work->segmentCount ; i++ ){
		work->radius[ i ] = angle * burst_random_signed() ;
		randomAngle = burst_random_signed() * 3.1415927F ;
		burst_matrix_euler( &work->segmentMatrix[ i ], randomAngle,
			burst_random_signed() * 3.1415927F,
			burst_random_signed() * 3.1415927F ) ;
		scaleX = radius * ( burst_random_unit() ) ;
		scaleY = extent * ( burst_random_unit() ) ;
		work->segmentMatrix[ i ].m[ 0 ][ 0 ] *= scaleX ;
		work->segmentMatrix[ i ].m[ 0 ][ 1 ] *= scaleX ;
		work->segmentMatrix[ i ].m[ 0 ][ 2 ] *= scaleX ;
		work->segmentMatrix[ i ].m[ 1 ][ 0 ] *= scaleY ;
		work->segmentMatrix[ i ].m[ 1 ][ 1 ] *= scaleY ;
		work->segmentMatrix[ i ].m[ 1 ][ 2 ] *= scaleY ;
		work->segmentMatrix[ i ].m[ 3 ][ 0 ] = position->vx ;
		work->segmentMatrix[ i ].m[ 3 ][ 1 ] = position->vy ;
		work->segmentMatrix[ i ].m[ 3 ][ 2 ] = position->vz ;
		work->segmentMatrix[ i ].m[ 3 ][ 3 ] = 1.0F ;
		segmentAlpha = ( float )( color >> 24 ) *
			( burst_random_unit() * 0.3F + 0.7F ) ;
		for( j = 0 ; j < 4 ; j++ ){
			local = work->expand[ j ] ;
			burst_transform( &transformed, &work->segmentMatrix[ i ], &local ) ;
			( work->part->vertexBuf[ 0 ] )[
				i * 4 + j ] = transformed ;
			attribute[ i * 4 + j ].a = burst_short( segmentAlpha ) ;
		}
	}
	MGS00_CopyMeshStream( work->part->vertexBuf[ 1 ],
		work->part->vertexBuf[ 0 ], 0x10, work->vertexCount ) ;
	MGS00_CopyMeshStream( work->part->attributeBuf[ 1 ],
		work->part->attributeBuf[ 0 ], 0x10, work->vertexCount ) ;
	work->alphaStep = ( float )( color >> 24 ) / ( float )work->life ;
	work->expandStep = 1.0F / ( float )work->life ;
	return 0 ;
}

static void BurstRingAct( void *object )
{
	BURST_RING *work = object ;

	FVECTOR *vertex ;
	BURST_ATTRIBUTE *attribute ;
	FVECTOR local, transformed ;
	int i, j, buffer ;

	buffer = 1 - burst_mesh_buffer( work->part ) ;
	burst_set_mesh_buffer( work->part, buffer ) ;
	vertex = work->part->vertexBuf[ buffer ] ;
	attribute = ( BURST_ATTRIBUTE * )( void * )work->part->attributeBuf[ buffer ] ;
	for( j = 0 ; j < 4 ; j++ ){
		if( work->expand[ j ].vx >= 0.0F ) work->expand[ j ].vx -= work->expandStep ;
		else work->expand[ j ].vx += work->expandStep ;
		if( work->expand[ j ].vy >= 0.0F ) work->expand[ j ].vy -= work->expandStep ;
		else work->expand[ j ].vy += work->expandStep ;
		if( work->expand[ j ].vz >= 0.0F ) work->expand[ j ].vz -= work->expandStep ;
		else work->expand[ j ].vz += work->expandStep ;
		if( work->expand[ j ].vw >= 0.0F ) work->expand[ j ].vw -= work->expandStep ;
		else work->expand[ j ].vw += work->expandStep ;
	}
	for( i = 0 ; i < ( int )work->segmentCount ; i++ ){
		for( j = 0 ; j < 4 ; j++ ){
			local = work->expand[ j ] ;
			burst_transform( &transformed, &work->segmentMatrix[ i ], &local ) ;
			vertex[ i * 4 + j ] = transformed ;
			attribute[ i * 4 + j ].a = burst_short(
				( float )attribute[ i * 4 + j ].a - work->alphaStep ) ;
		}
	}
	work->life-- ;
	if( work->life == 0 ) ACT_DestroyNode( &work->actor ) ;
}

static void BurstRingDie( BURST_RING *work, u_long flags )
{
	work->actor.vtable = &BurstRingVtable ;
	BurstRingReleasePart( work ) ;
	if( work->radius != NULL ) MEM_Free( work->radius ) ;
	if( work->segmentMatrix != NULL ) MEM_Free( work->segmentMatrix ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

static void burst_build_flash_part( GS_MESH_PART *part, DG_TEX *texture,
	FVECTOR const *position, u_int color, int count, int twoSided )
{
	FVECTOR *vertex ;
	BURST_ATTRIBUTE *attribute ;
	short u0, u1, v0, v1 ;
	int i, j ;

	TEX_BindMeshTexture( part, texture ) ;
	part->texture.alpha.data = 0x48 ;
	vertex = part->vertexBuf[ 0 ] ;
	attribute = ( BURST_ATTRIBUTE * )( void * )part->attributeBuf[ 0 ] ;
	u0 = burst_short( texture->u_offset * 4096.0F ) ;
	u1 = burst_short( ( texture->u_offset + texture->u_scale ) * 4096.0F ) ;
	v0 = burst_short( texture->v_offset * 4096.0F ) ;
	v1 = burst_short( ( texture->v_offset + texture->v_scale ) * 4096.0F ) ;
	for( i = 0 ; i < count ; i++ ){
		for( j = 0 ; j < 2 ; j++ ){
			vertex[ i * 2 + j ] = *position ;
			attribute[ i * 2 + j ].r = ( short )( color & 0xffU ) ;
			attribute[ i * 2 + j ].g = ( short )( color >> 8 & 0xffU ) ;
			attribute[ i * 2 + j ].b = ( short )( color >> 16 & 0xffU ) ;
			attribute[ i * 2 + j ].a = ( short )( color >> 24 & 0xffU ) ;
			attribute[ i * 2 + j ].u = j ? u1 : u0 ;
			attribute[ i * 2 + j ].v = j ? v1 : v0 ;
			attribute[ i * 2 + j ].q = 0x1000 ;
			attribute[ i * 2 + j ].adc = j == 0 && twoSided ?
				( short )( u_short )0x8fff : 0x0fff ;
		}
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertex, 0x10, count * 2 ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 0x10,
		count * 2 ) ;
}

static int BurstFlashInit( BURST_FLASH *work, float radius,
	FMATRIX const *matrix, int life, int count, int width, u_int color )

{
	DG_TEX *texture ;
	FVECTOR *vertex ;
	BURST_ATTRIBUTE *attribute ;
	FVECTOR local, transformed, origin ;
	int i, j ;

	work->segmentCount = ( u_char )life ;
	work->particleCount = ( u_char )count ;
	work->vertexCount = ( u_short )( work->segmentCount * work->particleCount ) ;
	work->life = ( u_short )( ( color & 0xffffU ) / 5 ) ;
	work->halfLife = ( u_short )( work->life / 2 ) ;
	work->fadeLife = ( u_short )( work->life - 5 ) ;
	work->frontPart = GS_CreateMeshPartSimple( 0x000a0004U,
		work->vertexCount ) ;
	work->backPart = GS_CreateMeshPartSimple( 0x00090001U,
		work->vertexCount * 2 ) ;
	if( work->frontPart != NULL ) TEX_AcquireTexturePage( work->frontPart, 0 ) ;
	if( work->backPart != NULL ) TEX_AcquireTexturePage( work->backPart, 0 ) ;
	work->position = ( FVECTOR * )MEM_Alloc( work->vertexCount * 16, 2, 0x10 ) ;
	if( work->frontPart == NULL || work->backPart == NULL ||
		work->position == NULL ){
		DBG_Printf( "prim null." ) ;
		return -1 ;
	}
	texture = DG_GetTexture( STR_Strcode( ( u_char const * )"smoke_toon_alp" ) ) ;
	origin = matrix->row[ 3 ] ;
	burst_build_flash_part( work->frontPart, texture, &origin, color,
		work->vertexCount / 2, 1 ) ;
	burst_build_flash_part( work->backPart, texture, &origin, color,
		work->vertexCount, 0 ) ;
	vertex = work->frontPart->vertexBuf[ 0 ] ;
	attribute = ( BURST_ATTRIBUTE * )( void * )work->frontPart->attributeBuf[ 0 ] ;
	for( i = 0 ; i < ( int )work->vertexCount ; i++ ){
		local.vx = burst_random_signed() * radius ;
		local.vy = burst_random_signed() * radius ;
		local.vz = burst_random_signed() * radius ;
		local.vw = 1.0F ;
		burst_transform( &transformed, matrix, &local ) ;
		work->position[ i ] = transformed ;
		vertex[ i ] = transformed ;
		attribute[ i ].a = ( short )( color >> 24 & 0xffU ) ;
		for( j = 0 ; j < 4 ; j++ ){
			( work->backPart->vertexBuf[ 0 ] )[
				i * 2 + j % 2 ] = transformed ;
		}
	}
	MGS00_CopyMeshStream( work->frontPart->vertexBuf[ 1 ], vertex, 0x10,
		work->vertexCount ) ;
	MGS00_CopyMeshStream( work->frontPart->attributeBuf[ 1 ], attribute,
		0x10, work->vertexCount ) ;
	work->frontPart->flags |= DG_PRIM2_INVISIBLE ;
	work->backPart->flags |= DG_PRIM2_INVISIBLE ;
	GS_AttachMeshPart( work->frontPart, work->backPart ) ;
	work->alphaStep = ( float )( color >> 24 ) / ( float )work->halfLife ;
	( void )width ;
	return 0 ;
}

static void BurstFlashAct( void *object )
{
	BURST_FLASH *work = object ;

	FVECTOR *front, *back, *offset ;
	BURST_ATTRIBUTE *frontAttribute, *backAttribute ;
	float alpha ;
	int i, buffer ;

	work->frontPart->flags &= ~DG_PRIM2_INVISIBLE ;
	work->backPart->flags &= ~DG_PRIM2_INVISIBLE ;
	buffer = 1 - burst_mesh_buffer( work->frontPart ) ;
	burst_set_mesh_buffer( work->frontPart, buffer ) ;
	front = work->frontPart->vertexBuf[ buffer ] ;
	frontAttribute = ( BURST_ATTRIBUTE * )( void * )
		work->frontPart->attributeBuf[ buffer ] ;
	buffer = 1 - burst_mesh_buffer( work->backPart ) ;
	burst_set_mesh_buffer( work->backPart, buffer ) ;
	back = work->backPart->vertexBuf[ buffer ] ;
	backAttribute = ( BURST_ATTRIBUTE * )( void * )
		work->backPart->attributeBuf[ buffer ] ;
	work->frontPart->flags |= DG_PRIM2_INVISIBLE ;
	work->backPart->flags |= DG_PRIM2_INVISIBLE ;
	for( i = 0 ; i < ( int )work->vertexCount ; i++ ){
		offset = &work->position[ i ] ;
		front[ i ].vx += offset->vx ; front[ i ].vy += offset->vy ;
		front[ i ].vz += offset->vz ; front[ i ].vw += offset->vw ;
		if( work->life < work->halfLife ){
			back[ i ].vx += offset->vx ; back[ i ].vy += offset->vy ;
			back[ i ].vz += offset->vz ; back[ i ].vw += offset->vw ;
		}
		alpha = ( float )frontAttribute[ i ].a - work->alphaStep ;
		if( alpha < 0.0F ) alpha = 0.0F ;
		frontAttribute[ i ].a = burst_short( alpha ) ;
		backAttribute[ i ].a = burst_short( alpha ) ;
	}
	work->life-- ;
	if( work->life == 0 ) ACT_DestroyNode( &work->actor ) ;
}

static void BurstFlashDie( BURST_FLASH *work, u_long flags )
{
	work->actor.vtable = &BurstFlashVtable ;
	if( work->position != NULL ) MEM_Free( work->position ) ;
	burst_free_part( work->frontPart, 1 ) ;
	burst_free_part( work->backPart, 1 ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

u_long MGS00_NewBurstRing( float angle, float radius, float extent,
	FVECTOR const *position, int life, int count, u_int color )

{
	BURST_RING *work ;
	u_long handle ;
	float available, total ;

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;
	work = ( BURST_RING * )MEM_Alloc( sizeof( *work ), 2, 0x10 ) ;
	if( work != NULL ) BurstRingConstruct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, BURST_PARTICLE_KIND,
		BURST_PARTICLE_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	if( BurstRingInit( work, angle, radius, extent, position, life, count,
		color ) < 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	return handle ;
}

u_long MGS00_NewBurstFlash( float radius, FMATRIX const *matrix,
	int life, int count, int width, u_int color )

{
	BURST_FLASH *work ;
	u_long handle ;
	float available, total ;

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;
	work = ( BURST_FLASH * )MEM_Alloc( sizeof( *work ), 2, 0x10 ) ;
	if( work != NULL ) BurstFlashConstruct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, BURST_PARTICLE_KIND,
		BURST_PARTICLE_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	if( BurstFlashInit( work, radius, matrix, life, count, width, color ) < 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	return handle ;
}
