#include "pc_runtime.h"
#include <limits.h>
#include <string.h>

#include "mgs_type.h"
#include "libdg.h"
#include "../libgv/libgv.h"
#include "../libmt/libmt.h"
#include <stdio.h>
#include <stdlib.h>
#include "native_clip.h"
#include "native_dma_bridge.h"
#include "pc_memory.h"

static int SkinNativeStaticTraceInitialized ;
static int SkinNativeStaticTraceEnabled ;
static u_int SkinNativeStaticTraceFrom ;
static u_int SkinNativeStaticTraceTo ;
static u_int SkinNativeStaticTraceLimit ;
static u_int SkinNativeStaticTraceCount ;

static int SkinNativeStaticTraceTake( void )
{
	char const *fromText, *toText, *limitText ;
	if( SkinNativeStaticTraceInitialized == 0 ){
		SkinNativeStaticTraceInitialized = 1 ;
		SkinNativeStaticTraceEnabled = GS_Environment(
			"GS_TRACE_STATIC_RUNTIME" ) != NULL ;
		fromText = GS_Environment( "GS_TRACE_STATIC_RUNTIME_FROM" ) ;
		toText = GS_Environment( "GS_TRACE_STATIC_RUNTIME_TO" ) ;
		limitText = GS_Environment( "GS_TRACE_STATIC_RUNTIME_LIMIT" ) ;
		SkinNativeStaticTraceFrom = fromText != NULL ?
			( u_int )strtoul( fromText, NULL, 0 ) : 0U ;
		SkinNativeStaticTraceTo = toText != NULL ?
			( u_int )strtoul( toText, NULL, 0 ) : 0xffffffffU ;
		SkinNativeStaticTraceLimit = limitText != NULL ?
			( u_int )strtoul( limitText, NULL, 0 ) : 512U ;
	}
	if( SkinNativeStaticTraceEnabled == 0 ||
		ACT_FrameCount < SkinNativeStaticTraceFrom ||
		ACT_FrameCount > SkinNativeStaticTraceTo ||
		SkinNativeStaticTraceCount >= SkinNativeStaticTraceLimit ) return 0 ;
	SkinNativeStaticTraceCount++ ;
	return 1 ;
}

#define SKIN_WORK_BASE			GS_SCRATCHPAD_BASE

#define SKIN_PRIM_INVISIBLE_BASE	0x00001000u
#define SKIN_STATIC_INVISIBLE_BASE	0x00010000u
#define SKIN_PRIM_ON_CAMERA		0x00800000u
#define SKIN_PRIM_ONE_POINT		0x08000000u

#define SKIN_PATCH_LOD_MAX		4
#define SKIN_PATCH_LEVELS		16
#define SKIN_STATIC_STREAM_MATRICES	8
#define SKIN_UNPACK_SEGMENT_QWC		254
#define SKIN_UNPACK_MATRIX_ADDR		0x02d4
#define SKIN_VIF_UNPACK_TOPS		0x8000

#define SKIN_MATERIAL_WIDTH		256
#define SKIN_MATERIAL_HEIGHT		224
#define SKIN_GS_CENTER			2048
#define SKIN_GS_SUBPIXEL		16
#define SKIN_ASPECT_SCALE		0x1.1ef9dcp+0F

#define SKIN_VIF_ITOP( _value ) \
	GS_VIF_CODE( (_value), 0, GS_VIF_CMD_ITOP, 0 )
#define SKIN_VIF_MSCAL( _addr ) \
	GS_VIF_CODE( (_addr), 0, GS_VIF_CMD_MSCAL, 0 )
#define SKIN_VIF_MSCNT \
	GS_VIF_CODE( 0, 0, GS_VIF_CMD_MSCNT, 0 )

typedef union _SKIN_QWORD {
	GS_QWORD	q ;
	FVECTOR	v ;
	u_int		w[ 4 ] ;
	u_long64	d[ 2 ] ;
	float		f[ 4 ] ;
} SKIN_QWORD TYPE_ALIGN16 ;

typedef struct _SKIN_CACHE_FIFO {
	int		clock ;
	int		count ;
	int		maxCount ;
	SKIN_QWORD	*current ;
	SKIN_QWORD	*memAddr ;
	SKIN_QWORD	*endAddr ;
	int		reserved18[ 2 ] ;
	SKIN_QWORD	dmaBuffer[ 0 ] ;
} SKIN_CACHE_FIFO ;

typedef struct _SKIN_PRIM_WORK {
	FMATRIX		eyePers ;
	FMATRIX		projection ;
	FMATRIX		world ;
	FMATRIX		screen ;
	u_char		reserved100[ 0x80 ] ;
	FVECTOR		scale ;
	FVECTOR		tmpVec ;
	GS_MESH_ROW	*sortTable[ 3 ][ 64 ] ;
	GS_QWORD	fogOffPacket[ 3 ] ;
	GS_QWORD	fogOnPacket[ 3 ] ;
	GS_QWORD	packetBuffer[ 64 ] ;
	SKIN_CACHE_FIFO	cache ;
} SKIN_PRIM_WORK ;

typedef struct _SKIN_STATIC_WORK {
	FMATRIX		clipTest ;
	u_char		reserved040[ 0x40 ] ;
	GS_QWORD	packetBuffer[ 256 ] ;
	DG_VIF_STREAM	stream ;
	u_char		reserved1094[ 0x0c ] ;
	SKIN_CACHE_FIFO	cache ;
} SKIN_STATIC_WORK ;

typedef struct _SKIN_VU1_WORK {
	FVECTOR		clampMin ;
	FVECTOR		clampMax ;
	float		fogParam[ 4 ] ;
	float		colorClip ;
	float		polyAlpha ;
	float		specularMul ;
	float		specularClip ;
	FVECTOR		scale ;
	FVECTOR		offset ;
	float		param[ 4 ] ;
	FVECTOR		pad ;
	FMATRIX		pers ;
} SKIN_VU1_WORK TYPE_ALIGN16 ;

typedef struct _SKIN_VU1_HEADER {
	GS_QWORD	vuKick ;
	DG_DMATAG	stateTag ;
	SKIN_VU1_WORK	state ;
} SKIN_VU1_HEADER TYPE_ALIGN16 ;

typedef struct _SKIN_OBJECT_MATRIX {
	FMATRIX		screen ;
	FMATRIX		localLight ;
	FMATRIX		localColor ;
	FMATRIX		option ;
} SKIN_OBJECT_MATRIX ;

typedef struct _SKIN_MATRIX_PACKET {
	DG_DMATAG	matrixTag ;
	SKIN_OBJECT_MATRIX	matrix ;
	DG_DMATAG	textureTag ;
} SKIN_MATRIX_PACKET ;

typedef struct _SKIN_PATCH_PACKET {
	DG_DMATAG	vertexTag[ 4 ] ;
	DG_DMATAG	flagTag ;
	struct {
		int	nVerts ;
		int	edgeFlags ;
		int	nSkip ;
		int	lodLevel ;
	} data ;
	GS_QWORD	program ;
} SKIN_PATCH_PACKET TYPE_ALIGN16 ;

typedef struct _SKIN_PATCH_WORK {
	FMATRIX		eyePers ;
	FMATRIX		view ;
	FMATRIX		eye ;
	FMATRIX		world ;
	FMATRIX		screen ;
	FMATRIX		light[ 2 ] ;
	FVECTOR		scale ;
	FVECTOR		tmpVec ;
	GS_QWORD	dmaBuffer[ 64 ] ;
	SKIN_MATRIX_PACKET	matrixPacket ;
	SKIN_PATCH_PACKET	patchPacket[ 2 ] ;
	int		bufferSwitch ;
	int		lastType ;
	float		camScreen ;
	float		camScreenInv ;
	u_int		fogColor ;
	u_char		reserved7f4[ 0x0c ] ;
	SKIN_CACHE_FIFO	cache ;
} SKIN_PATCH_WORK ;

typedef struct _SKIN_MATRIX_CHAIN {
	DG_DMATAG	matrixTag ;
	SKIN_OBJECT_MATRIX	matrix ;
	DG_DMATAG	textureTag ;
} SKIN_MATRIX_CHAIN ;

typedef char SKIN_cache_size_check[ sizeof( SKIN_CACHE_FIFO ) == 0x10 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char SKIN_prim_work_scale_check[
	__builtin_offsetof( SKIN_PRIM_WORK, scale ) == 0x180 ? 1 : -1 ] ;
typedef char SKIN_prim_work_table_check[
	__builtin_offsetof( SKIN_PRIM_WORK, sortTable ) == 0x1a0 ? 1 : -1 ] ;
typedef char SKIN_prim_work_cache_check[
	__builtin_offsetof( SKIN_PRIM_WORK, cache ) == 0x600 + 192 * sizeof( void * ) ? 1 : -1 ] ;
typedef char SKIN_static_work_stream_check[
	__builtin_offsetof( SKIN_STATIC_WORK, stream ) == 0x1080 ? 1 : -1 ] ;
typedef char SKIN_static_work_cache_check[
	__builtin_offsetof( SKIN_STATIC_WORK, cache ) == 0x1090 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char SKIN_vu1_work_size_check[ sizeof( SKIN_VU1_WORK ) == 0xc0 ? 1 : -1 ] ;
typedef char SKIN_vu1_header_size_check[ sizeof( SKIN_VU1_HEADER ) == 0xe0 ? 1 : -1 ] ;
typedef char SKIN_matrix_packet_size_check[ sizeof( SKIN_MATRIX_PACKET ) == 0x120 ? 1 : -1 ] ;
typedef char SKIN_patch_packet_size_check[ sizeof( SKIN_PATCH_PACKET ) == 0x70 ? 1 : -1 ] ;
typedef char SKIN_patch_work_matrix_check[
	__builtin_offsetof( SKIN_PATCH_WORK, matrixPacket ) == 0x5e0 ? 1 : -1 ] ;
typedef char SKIN_patch_work_fog_check[
	__builtin_offsetof( SKIN_PATCH_WORK, fogColor ) == 0x7f0 ? 1 : -1 ] ;
typedef char SKIN_patch_work_cache_check[
	__builtin_offsetof( SKIN_PATCH_WORK, cache ) == 0x800 ? 1 : -1 ] ;

typedef char SKIN_WORK_fits_check[
	sizeof( SKIN_PRIM_WORK ) <= GS_SCRATCHPAD_SIZE &&
	sizeof( SKIN_STATIC_WORK ) <= GS_SCRATCHPAD_SIZE &&
	sizeof( SKIN_PATCH_WORK ) <= GS_SCRATCHPAD_SIZE ? 1 : -1 ] ;

#define SKIN_PRIM_WORK_PTR	( ( SKIN_PRIM_WORK * )SKIN_WORK_BASE )
#define SKIN_STATIC_WORK_PTR	( ( SKIN_STATIC_WORK * )SKIN_WORK_BASE )
#define SKIN_PATCH_WORK_PTR	( ( SKIN_PATCH_WORK * )SKIN_WORK_BASE )

static FMATRIX SkinNativeMatrix ;
static void SkinMulMatrix( FMATRIX *dst, FMATRIX const *left,
	FMATRIX const *right ) ;

static const FMATRIX SkinNativeIdentity = {{
	{ 1.0F, 0.0F, 0.0F, 0.0F },
	{ 0.0F, 1.0F, 0.0F, 0.0F },
	{ 0.0F, 0.0F, 1.0F, 0.0F },
	{ 0.0F, 0.0F, 0.0F, 1.0F }
}} ;

static void SkinQueueNativeRow( GS_RENDER_CONTEXT *ctx, u_int pass,
	GS_MESH_ROW *row )
{
	GS_MESH_PART			*prim ;
	GS_MESH_PARAM		*param ;
	GS_NATIVE_PRIM_LOCAL_PARAM	local ;
	GS_NATIVE_PRIM_RENDER_PACKET	render ;
	DG_TEXTURE_LIST		*textureList ;
	DG_TEX			*texture ;
	int			textureIndex, ownerIndex ;
	FMATRIX			view ;
	int			vertexCount, attributeStride ;

	if( ctx == NULL || row == NULL || row->part == NULL ||
	    row->vertexStream == NULL || row->attributeStream == NULL ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	vertexCount = ( int )( u_short )row->vertexCount ;
	if( vertexCount <= 0 || row->format < 1 || row->format > 5 ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	prim = row->part ;
	param = &prim->primParam[ pass & 1U ] ;
	if( prim->flags & SKIN_PRIM_ON_CAMERA ){
		view = SkinNativeIdentity ;
	}else{
		SkinMulMatrix( &view, &ctx->invMatrix, &prim->local ) ;
	}
	memset( &local, 0, sizeof( local ) ) ;
	memcpy( local.screen, &view, sizeof( local.screen ) ) ;
	memset( &render, 0, sizeof( render ) ) ;
	render.owner = prim ;
	render.owner_packet_count = ( u_short )prim->rows ;
	if( prim->row[ prim->bufferClock ] != NULL ){
		for( ownerIndex = 0 ; ownerIndex < prim->rows ; ownerIndex++ ){
			if( &prim->row[ prim->bufferClock ][ ownerIndex ] == row ){
				render.owner_packet_index = ( u_short )ownerIndex ;
				break ;
			}
		}
	}
	render.prim_flags = prim->flags ;
	render.packet_flags = row->flags ;
	render.texture_id = prim->textureId ;
	if( prim->textureId != 0 ){
		textureList = DG_GetTextureList( prim->textureId ) ;
		if( textureList != NULL && textureList->header != NULL ){
			texture = textureList->textures ;
			for( textureIndex = textureList->header->n_textures ;
			     textureIndex > 0 ; textureIndex--, texture++ ){
				if( texture->tex_trans.tex0.data ==
				    prim->texture.tex0.data &&
				    texture->tex_trans.vec1.vx == prim->texture.vec1.vx &&
				    texture->tex_trans.vec1.vy == prim->texture.vec1.vy &&
				    texture->tex_trans.vec2.vx == prim->texture.vec2.vx &&
				    texture->tex_trans.vec2.vy == prim->texture.vec2.vy ){
					render.texture_handle = texture->texture_handle ;
					break ;
				}
			}
		}
	}
	render.position_data_size = vertexCount * sizeof( FVECTOR ) ;
	attributeStride = row->format < 4 ? 16 : 32 ;
	render.attribute_data_size = vertexCount * attributeStride ;
	render.type = ( u_short )row->format ;
	render.vertex_count = ( u_short )vertexCount ;
	render.stream_count = ( u_short )row->streamCount ;
	render.pass = ( u_short )pass ;
	memcpy( render.giftag_normal, &param->giftagNormal,
		sizeof( render.giftag_normal ) ) ;
	memcpy( render.giftag_clip, &param->giftagClip,
		sizeof( render.giftag_clip ) ) ;
	memcpy( render.texture_state, &prim->texture,
		sizeof( render.texture_state ) ) ;
	GS_NativeRenderQueuePrimLocal( &local ) ;
	GS_NativeRenderQueuePrimRender( &render, row->vertexStream,
		row->attributeStream ) ;
}

static SKIN_VU1_WORK const SkinStaticVu1Work = {
	{ 0.0F, 0.0F, 0.0F, -1.0F },
	{ 4095.0F, 4095.0F, 16777216.0F, 1.0F },
	{ 0.0F, 0.0F, 0.0F, 0.0F },
	255.0F, 128.0F, 0.0F, 0x1.99999ap-1F,
	{ 256.0F, 224.0F, 8384512.0F, 0.0F },
	{ 2048.0F, 2048.0F, 8388608.0F, 0.0F },
	{ 0.0F, 0.0F, 0.0F, 0.0F },
	{ 0.0F, 0.0F, 0.0F, 0.0F },
	{ { { 0.0F } } }
} ;

static SKIN_VU1_WORK const SkinPatchVu1Work = {
	{ 0.0F, 0.0F, 0.0F, -1.0F },
	{ 4095.0F, 4095.0F, 16777216.0F, 1.0F },
	{ 0.0F, 0.0F, 255.0F, 0.0F },
	255.0F, 128.0F, 0.0F, 0x1.99999ap-1F,
	{ 256.0F, 224.0F, 8384512.0F, 0.0F },
	{ 2048.0F, 2048.0F, 8388608.0F, 0.0F },
	{ 0.0F, 0.0F, 0.5F, 0.0F },
	{ 0.0F, 0.0F, 0.0F, 0.0F },
	{ { { 0.0F } } }
} ;

static int const SkinStaticProgramEntry[ 2 ] = { 0, 100 } ;

static GS_QWORD const SkinProgramUploadNop = {{
	GS_DMA_TAG( GS_DMA_ID_CNT, 0 ), 0, 0, 0
}} ;

static void SkinWaitFromSpr( void )
{
	GS_MEMORY_BARRIER() ;
}

static void SkinStartSprToMem( SKIN_QWORD *memAddr, SKIN_QWORD *sprAddr, int count )
{
	memcpy( memAddr, sprAddr, ( size_t )count * sizeof( *memAddr ) ) ;
	GS_MEMORY_BARRIER() ;
}

static void SkinCacheFlush( SKIN_CACHE_FIFO *work )
{
	SKIN_QWORD	*source ;

	SkinWaitFromSpr() ;
	source = work->dmaBuffer ;
	if( work->clock != 0 ){
		source += work->maxCount ;
	}
	SkinStartSprToMem( work->memAddr, source, work->count ) ;
	work->memAddr += work->count ;
	work->clock = 1 - work->clock ;
	work->count = 0 ;
	work->current = work->dmaBuffer ;
	if( work->clock != 0 ){
		work->current += work->maxCount ;
	}
}

static void SkinCacheInit( SKIN_CACHE_FIFO *work, GS_QWORD *memAddr,
			   GS_QWORD *endAddr, int maxCount )
{
	work->clock = 0 ;
	work->count = 0 ;
	work->maxCount = maxCount ;
	work->current = work->dmaBuffer ;
	work->memAddr = ( SKIN_QWORD * )memAddr ;
	work->endAddr = ( SKIN_QWORD * )endAddr ;
}

static void SkinCacheSend( SKIN_CACHE_FIFO *work, void const *dataSrc, int size )
{
	SKIN_QWORD const	*src ;
	SKIN_QWORD		*dst ;
	int			i ;

	/* count is added unscaled, as the original does; only the truncation to
	   int is fixed here, so the guard fires on exactly the same inputs. */
	if( ( uintptr_t )work->memAddr + ( uintptr_t )work->count >
		( uintptr_t )work->endAddr ){
		return ;
	}
	if( work->count + size > work->maxCount ){
		SkinCacheFlush( work ) ;
	}

	src = ( SKIN_QWORD const * )dataSrc ;
	dst = work->current ;
	for( i = size ; i > 4 ; i -= 4 ){
		dst[ 0 ] = src[ 0 ] ;
		dst[ 1 ] = src[ 1 ] ;
		dst[ 2 ] = src[ 2 ] ;
		dst[ 3 ] = src[ 3 ] ;
		dst += 4 ;
		src += 4 ;
	}
	for( ; i > 0 ; i-- ){
		*dst++ = *src++ ;
	}
	work->current += size ;
	work->count += size ;
}

static GS_QWORD *SkinCacheEnd( SKIN_CACHE_FIFO *work )
{
	if( work->count > 0 ){
		GS_MEMORY_BARRIER() ;
		SkinCacheFlush( work ) ;
	}
	GS_MEMORY_BARRIER() ;
	SkinWaitFromSpr() ;
	return ( GS_QWORD * )work->memAddr ;
}

static void SkinCopyMatrix( FMATRIX *dst, FMATRIX const *src )
{
	*dst = *src ;
}

static void SkinSetMatrix( FMATRIX const *matrix )
{
	SkinNativeMatrix = *matrix ;
}

static void SkinMulMatrix( FMATRIX *dst, FMATRIX const *left, FMATRIX const *right )
{
	GS_NativeMulMatrix( dst, left, right ) ;
}

static void SkinSetLightMatrix( FMATRIX *result, FMATRIX const *light,
				FMATRIX const *world )
{
	GS_NativeMulMatrix( result, light, world ) ;
}

int GS_BuildMaterialStatePacket( GS_QWORD *dst, GS_RENDER_CONTEXT *ctx,
				 int pass )
{
	DG_DRAWENV	env ;

	( void )ctx ;
	( void )pass ;
	DG_ResetDrawEnv( &env ) ;
	DG_SetDrawEnvFrame( &env, SCE_GS_SET_FRAME( 0x1e0, 4, SCE_GS_PSMCT32, 0 ) ) ;
	DG_SetDrawEnvZBuf( &env, SCE_GS_SET_ZBUF( 0x1c0, SCE_GS_PSMZ24, 1 ) ) ;
	DG_SetDrawEnvTest( &env, SCE_GS_SET_TEST( 1, 5, 0x64, 3, 0, 0, 1, 2 ) ) ;
	DG_SetDrawEnvScissor( &env, SCE_GS_SET_SCISSOR(
		0, SKIN_MATERIAL_WIDTH, 0, SKIN_MATERIAL_HEIGHT ) ) ;
	DG_SetDrawEnvXYOffset( &env, SCE_GS_SET_XYOFFSET(
		( SKIN_GS_CENTER - SKIN_MATERIAL_WIDTH / 2 ) * SKIN_GS_SUBPIXEL,
		( SKIN_GS_CENTER - SKIN_MATERIAL_HEIGHT / 2 ) * SKIN_GS_SUBPIXEL ) ) ;
	return DG_PackDrawEnv( dst, &env, 0 ) ;
}

void GS_DrawSkinnedObjectsTail( GS_RENDER_CONTEXT *ctx, u_int pass )
{
	SKIN_PRIM_WORK		*work ;
	GS_MESH_ROW		*group, *packet, *nextGroup ;
	DG_TEXTURE_LIST		*texture ;
	u_int			codeA, codeB, code ;
	int			i, size ;

	work = SKIN_PRIM_WORK_PTR ;
	codeA = STR_Strcode( ( u_char const * )"permeat_comb" ) ;
	codeB = STR_Strcode( ( u_char const * )"res_permeat_comb" ) ;

	DG_OpenDmaTask( DG_DMA_VIF1, NULL, 0 ) ;
	SkinCacheInit( &work->cache, DG_CurrentDmaAddr, DG_CurrentDmaEnd, 0x1b7 ) ;
	{
		GS_NATIVE_PRIM_INIT_PACKET init ;

		memset( &init, 0, sizeof( init ) ) ;
		init.aspect[ 0 ] = ctx->projectionScale ;
		init.aspect[ 1 ] = ctx->height != 0 ?
			ctx->projectionScale * SKIN_ASPECT_SCALE * ( float )ctx->width /
			( float )ctx->height : 0.0F ;
		memcpy( init.perspective, &ctx->farProjMatrix,
			sizeof( init.perspective ) ) ;
		memcpy( &init.fog_param[ 0 ], &ctx->renderParam[ 0 ], 8 ) ;
		init.fog_param[ 2 ] = ctx->farClipDistance ;
		memcpy( &init.fog_param[ 3 ], &ctx->farClipFlag, 4 ) ;
		GS_NativeRenderQueuePrimInit( &init ) ;
	}

	size = DG_WriteObjsPacketInit( work->packetBuffer, ctx, pass ) ;
	SkinCacheSend( &work->cache, work->packetBuffer, size ) ;
	size = GS_BuildMaterialStatePacket( work->packetBuffer, ctx, pass ) ;
	SkinCacheSend( &work->cache, work->packetBuffer, size ) ;

	GS_NativeRenderQueueInlineGsPacket( work->packetBuffer, ( u_int )size ) ;

	if( ctx->layer < 4 ){
		for( i = 0 ; i < DG_MaxTextures ; i++ ){
			texture = DG_TextureList[ i ] ;
			code = ( u_int )texture->code & 0x00ffffffu ;
			if( code == codeA || code == codeB ){
				size = DG_WriteTextureChangePacks2( work->packetBuffer,
					texture, pass ) ;
				SkinCacheSend( &work->cache, work->packetBuffer, size ) ;
			}
		}
	}

	for( i = 63 ; i >= 0 ; i-- ){
		group = work->sortTable[ 0 ][ i ] ;
		while( group != NULL ){
			nextGroup = group->sortNext ;
			for( packet = group ; packet != NULL ; packet = packet->next ){
				SkinQueueNativeRow( ctx, pass, packet ) ;
				size = DG_WriteSkinPrimPacks(
					packet, work->packetBuffer,
					pass, NULL, 0 ) ;
				SkinCacheSend( &work->cache, work->packetBuffer, size ) ;
			}
			group = nextGroup ;
		}
	}

	DG_CurrentDmaAddr = SkinCacheEnd( &work->cache ) ;
	GS_NativeRenderSuppressConvertedDmaTask() ;
	DG_CloseDmaTask() ;
}

void AN_JointBoundsAccumulate( GS_MESH_ROW *row )
{
	SKIN_PRIM_WORK		*work ;
	float			d ;

	work = SKIN_PRIM_WORK_PTR ;
	d = 1.0F / ( float )row->vertexCount ;
	{
		FVECTOR const *vertex ;
		FVECTOR point ;
		FVECTOR transformed ;
		int i ;

		work->tmpVec.vx = work->tmpVec.vy = work->tmpVec.vz = work->tmpVec.vw = 0.0f ;
		vertex = ( FVECTOR const * )row->vertexStream ;
		for( i = 0 ; i < ( int )( u_short )row->vertexCount ; i++, vertex++ ){
			point = *vertex ;
			point.vw = 1.0F ;
			transformed = GS_NativeTransformPoint( &SkinNativeMatrix, &point ) ;
			work->tmpVec.vx += transformed.vx ;
			work->tmpVec.vy += transformed.vy ;
			work->tmpVec.vz += transformed.vz ;
			work->tmpVec.vw += transformed.vw ;
		}
	}
	d *= work->tmpVec.vw ;
	row->sortZ = ( int )d ;
}

void AN_JointBoundsAccumulateOne( GS_MESH_ROW *row )
{
	SKIN_PRIM_WORK		*work ;

	work = SKIN_PRIM_WORK_PTR ;
	{
		FVECTOR point = *( FVECTOR const * )row->vertexStream ;

		point.vw = 1.0F ;
		work->tmpVec = GS_NativeTransformPoint( &SkinNativeMatrix, &point ) ;
	}
	row->sortZ = ( int )work->tmpVec.vw ;
}

int COL_ClipBoundsFast( FMATRIX const *matrix, FVECTOR const *bounds )
{
	SKIN_PRIM_WORK	*work ;
	int		andFlags ;

	work = SKIN_PRIM_WORK_PTR ;
	{
		GS_NATIVE_CLIP_FLAGS flags ;

		flags = GS_NativeClassifyAabb( matrix, &bounds[ 0 ], &bounds[ 1 ],
			&work->scale ) ;
		andFlags = ( int )flags.andFlags ;
	}
	if( andFlags & 0x3f ){
		return 2 ;
	}
	return 0 ;
}

void GS_DrawSkinnedObjects( GS_RENDER_CONTEXT *ctx, int pass )
{
	SKIN_PRIM_WORK		*work ;
	GS_SCENE_LISTS		*scene ;
	GS_SCENE_BUCKET		*bucket ;
	GS_MESH_PART		*prim ;
	GS_MESH_ROW		*packet ;
	u_int			layerMask, groupId ;
	float			aspect ;
	int			i, count ;

	work = SKIN_PRIM_WORK_PTR ;
	scene = ctx->scene ;
	bucket = &scene->lists[ GS_SCENE_LIST_TEXTURE_BOUND ] ;
	memset( DG_SkinPrim2OT, 0, sizeof( DG_SkinPrim2OT ) ) ;
	if( bucket->count == 0 ){
		return ;
	}

	memset( work->sortTable, 0, sizeof( work->sortTable ) ) ;
	aspect = ( ( float )ctx->width * -0x1.1ef9dcp+0F /
		   ( float )ctx->height ) * 0.5F ;
	MT_BuildProjection( ctx->projectionScale, -0.5F, aspect, 0.0F, 0.0F,
		-1.0F, 1.0F, ctx->nearF + 0x1.99999ap-5f, ctx->farF, &work->projection ) ;
	SkinMulMatrix( &work->eyePers, &work->projection, &ctx->invMatrix ) ;
	work->scale.vx = ( float )( ctx->width / 2 ) ;
	work->scale.vy = ( float )( ctx->height / 2 ) ;

	layerMask = SKIN_PRIM_INVISIBLE_BASE << ctx->layer ;
	groupId = DG_CurrentGroupID ;
	DG_WriteFogChangePacks( work->fogOffPacket, 0 ) ;
	DG_WriteFogChangePacks( work->fogOnPacket, ctx->clearColor ) ;

	count = bucket->count ;
	prim = ( GS_MESH_PART * )bucket->head.next ;
	while( count-- > 0 ){
		if( ( prim->flags & layerMask ) == 0 &&
		    ( prim->groupMask == 0 || ( prim->groupMask & groupId ) != 0 ) ){

			if( prim->root != NULL ){
				SkinCopyMatrix( &prim->local, prim->root ) ;
			}
			SkinCopyMatrix( &work->world, &prim->local ) ;

			if( prim->flags & SKIN_PRIM_ON_CAMERA ){
				SkinCopyMatrix( &work->screen, &work->projection ) ;
			} else {
				SkinMulMatrix( &work->screen, &work->eyePers, &work->world ) ;
			}
			SkinCopyMatrix( &prim->screen, &work->screen ) ;
			SkinCopyMatrix( &prim->primParam[ pass ].screen, &work->screen ) ;
			SkinSetMatrix( &work->screen ) ;

			if( prim->bound == NULL || ( prim->bound->result & 0x0c ) == 0 ){
				packet = prim->row[ prim->bufferClock ] ;
				for( i = prim->rows ; i > 0 ; i--, packet++ ){
					if( ( packet->flags & layerMask ) == 0 ){
						if( prim->flags & SKIN_PRIM_ONE_POINT ){
							AN_JointBoundsAccumulateOne( packet ) ;
						} else {
							AN_JointBoundsAccumulate( packet ) ;
						}
						DG_MakeSkinSortListPrim( packet, prim->raise ) ;
					}
				}
			}
		}
		prim = ( GS_MESH_PART * )prim->node.next ;
	}

	DG_SortSkinListPrims() ;
	GS_DrawSkinnedObjectsTail( ctx, pass ) ;
}

int VIF_BuildHeaderA( GS_QWORD *out, GS_RENDER_CONTEXT *ctx )
{
	SKIN_VU1_HEADER	*header ;

	header = ( SKIN_VU1_HEADER * )out ;

	header->vuKick = SkinProgramUploadNop ;
	header->stateTag.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 12 ) ;
	header->stateTag.vif[ 0 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	header->stateTag.vif[ 1 ] = SCE_VIF1_SET_UNPACK( 0, 12, VIF_DATA128, 0 ) ;
	memcpy( &header->state, &SkinStaticVu1Work, sizeof( header->state ) ) ;

	memcpy( &header->state.scale, &ctx->halfWidth, sizeof( FVECTOR ) * 2 ) ;
	header->state.scale.vw = 255.0F ;
	memcpy( &header->state.pers, &ctx->clipTestMatrix, sizeof( FMATRIX ) ) ;
	memcpy( &header->state.fogParam[ 0 ], &ctx->renderParam[ 0 ], 8 ) ;
	header->state.fogParam[ 2 ] = ctx->farClipDistance ;
	memcpy( &header->state.fogParam[ 3 ], &ctx->farClipFlag, 4 ) ;
	return sizeof( *header ) / sizeof( GS_QWORD ) ;
}

int VIF_BuildUnpackChain( GS_QWORD *out, GS_STATIC_OBJECT const *object )
{
	DG_DMATAG		*tag ;
	GS_QWORD		*dst ;
	u_int			vuAddr ;
	int			remaining, program ;

	tag = ( DG_DMATAG * )out ;
	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 8 ) ;
	tag->vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	tag->vif[ 1 ] = SCE_VIF1_SET_DIRECT( 8, 0 ) ;
	dst = ( GS_QWORD * )( tag + 1 ) ;
	memcpy( dst, object->packetA, sizeof( object->packetA ) ) ;
	tag = ( DG_DMATAG * )( dst + 8 ) ;

	remaining = object->matrixUploadQwc ;
	dst = object->matrixUpload ;
	vuAddr = SKIN_UNPACK_MATRIX_ADDR ;
	while( remaining >= 255 ){
		tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, SKIN_UNPACK_SEGMENT_QWC ) ;
		tag->addr = GS_NativeDmaAddress( dst ) ;
		tag->vif[ 0 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
		tag->vif[ 1 ] = SCE_VIF1_SET_UNPACK( vuAddr,
			SKIN_UNPACK_SEGMENT_QWC, VIF_DATA128, 0 ) ;
		tag++ ;
		dst += SKIN_UNPACK_SEGMENT_QWC ;
		remaining -= SKIN_UNPACK_SEGMENT_QWC ;
		vuAddr += SKIN_UNPACK_SEGMENT_QWC ;
	}
	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, remaining ) ;
	tag->addr = GS_NativeDmaAddress( dst ) ;
	tag->vif[ 0 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	tag->vif[ 1 ] = SCE_VIF1_SET_UNPACK( vuAddr, remaining, VIF_DATA128, 0 ) ;
	tag++ ;

	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 8 ) ;
	tag->vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	tag->vif[ 1 ] = SCE_VIF1_SET_UNPACK( 12, 8, VIF_DATA128, 0 ) ;
	dst = ( GS_QWORD * )( tag + 1 ) ;
	memcpy( dst, object->packetB, sizeof( object->packetB ) ) ;
	tag = ( DG_DMATAG * )( dst + 8 ) ;

	program = SkinStaticProgramEntry[ ( object->flags & 8 ) != 0 ] ;
	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
	tag->vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	tag->vif[ 1 ] = SKIN_VIF_MSCAL( program ) ;
	return GS_PacketQwc( ( GS_QWORD * )( tag + 1 ) - out ) ;
}

u_int VIF_BuildUnpackBlock( GS_QWORD *out, void const *src,
			    u_int matrixCount )
{
	DG_DMATAG	*tag, *tail ;
	u_int		qwc ;

	( void )src ;
	if( matrixCount > INT_MAX / 4 ) return 0 ;
	qwc = matrixCount * 4 ;
	qwc = VIF_StreamReadQwc( &SKIN_STATIC_WORK_PTR->stream, out + 1, qwc ) ;
	matrixCount = qwc / 4 ;
	tag = ( DG_DMATAG * )out ;
	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, qwc ) ;
	tag->vif[ 0 ] = SKIN_VIF_ITOP( matrixCount ) ;
	tag->vif[ 1 ] = SCE_VIF1_SET_UNPACK( SKIN_VIF_UNPACK_TOPS,
		qwc, VIF_DATA128, 0 ) ;
	tail = ( DG_DMATAG * )( out + qwc + 1 ) ;
	tail->qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
	tail->vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	tail->vif[ 1 ] = SKIN_VIF_MSCNT ;
	return qwc + 2 ;
}

void GS_DrawStaticObjects( GS_RENDER_CONTEXT *ctx, u_int pass )
{
	SKIN_STATIC_WORK	*work ;
	GS_SCENE_LISTS		*scene ;
	GS_SCENE_BUCKET		*bucket ;
	GS_STATIC_OBJECT	*object ;
	DG_TEXTURE_LIST		*texture ;
	FMATRIX			*stream ;
	u_int			layerMask ;
	int			count, matrixCount, chunk, oldTexture, size ;

	work = SKIN_STATIC_WORK_PTR ;
	scene = ctx->scene ;
	bucket = &scene->lists[ GS_SCENE_LIST_STATIC ] ;
	count = bucket->count ;
	if( SkinNativeStaticTraceTake() ){
		fprintf( stderr,
			"[static] frame=%u event=bucket scene=%p count=%d pass=%u\n",
			ACT_FrameCount, scene, count, pass ) ;
	}
	if( count == 0 ){
		return ;
	}
	SkinCopyMatrix( &work->clipTest, &ctx->clipTestMatrix ) ;
	layerMask = SKIN_STATIC_INVISIBLE_BASE << ctx->layer ;

	DG_OpenDmaTask( DG_DMA_VIF1, NULL, 0 ) ;
	FlushCache( 0 ) ;
	SkinCacheInit( &work->cache, DG_CurrentDmaAddr, DG_CurrentDmaEnd, 0x17a ) ;
	size = VIF_BuildHeaderA( work->packetBuffer, ctx ) ;
	SkinCacheSend( &work->cache, work->packetBuffer, size ) ;

	if( GS_NativeRenderQueueObjInit(
		( GS_NATIVE_OBJ_INIT_PACKET const * )( void const * )
		&(( SKIN_VU1_HEADER * )work->packetBuffer)->state ) == 0 ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
	}

	oldTexture = -1 ;
	object = ( GS_STATIC_OBJECT * )bucket->head.next ;
	while( count-- > 0 ){
		if( ( object->flags & layerMask ) == 0 &&
		    ( object->groupMask & DG_CurrentGroupID ) != 0 &&
		    ( object->bound == NULL ||
		      ( object->bound->result & 0x0c ) == 0 ) ){
			if( SkinNativeStaticTraceTake() ){
				fprintf( stderr,
					"[static] frame=%u event=object decision=accept "
					"object=%p tex=%d flags=%08x group=%08x qwc=%d matrices=%d\n",
					ACT_FrameCount, object, object->textureId, object->flags,
					object->groupMask, object->matrixUploadQwc,
					object->matrixCount ) ;
			}
			if( object->textureId != oldTexture ){
				oldTexture = object->textureId ;
				texture = DG_GetTextureList( oldTexture ) ;
				texture->texture_dirty = 1 ;
				size = DG_WriteTextureChangePacks2( work->packetBuffer,
					texture, pass ) ;
				SkinCacheSend( &work->cache, work->packetBuffer, size ) ;
			}

			{
				GS_NATIVE_STATIC_OBJECT_SOURCE source ;

				memset( &source, 0, sizeof( source ) ) ;
				source.flags = object->flags ;
				source.texture_id = object->textureId ;

				if( object->textureId != 0 && object->textureId != -1 &&
				    texture != NULL && texture->header != NULL ){
					source.texture_handle = GS_NativeStaticObjectResolveTextureHandle(
						texture->textures, ( u_int )texture->header->n_textures,
						( DG_TEX_TRANS const * )( void const * )object->packetA ) ;
				}
				source.pass = pass ;
				source.texture_state = object->packetA ;
				source.vu_packet = object->packetB ;
				if( object->matrixUploadQwc < 0 || object->matrixCount < 0 ){
					GS_NativeRenderMarkDmaTaskConversionFailure() ;
				}else{
					source.matrix_upload_qwc = ( u_int )object->matrixUploadQwc ;
					source.matrix_upload = object->matrixUpload ;
					source.matrix_count = ( u_int )object->matrixCount ;
					source.matrix_stream = object->matrixStream ;
					if( GS_NativeRenderQueueStaticObject( &source ) == 0 ){
						GS_NativeRenderMarkDmaTaskConversionFailure() ;
					}
				}
			}

			size = VIF_BuildUnpackChain( work->packetBuffer, object ) ;
			SkinCacheSend( &work->cache, work->packetBuffer, size ) ;
			matrixCount = object->matrixCount ;
			stream = object->matrixStream ;
			VIF_StreamInit( &work->stream, stream, matrixCount * 4 ) ;
			while( matrixCount > 0 ){
				chunk = matrixCount ;
				if( chunk > SKIN_STATIC_STREAM_MATRICES ){
					chunk = SKIN_STATIC_STREAM_MATRICES ;
				}
				size = VIF_BuildUnpackBlock( work->packetBuffer, stream, chunk ) ;
				SkinCacheSend( &work->cache, work->packetBuffer, size ) ;
				stream += chunk ;
				matrixCount -= chunk ;
			}
			VIF_WaitStreamDma( &work->stream ) ;
		}else{
			if( SkinNativeStaticTraceTake() ){
				fprintf( stderr,
					"[static] frame=%u event=object decision=reject "
					"object=%p tex=%d flags=%08x group=%08x layer_hidden=%u "
					"group_miss=%u bound_blocked=%u\n",
					ACT_FrameCount, object, object->textureId, object->flags,
					object->groupMask,
					( object->flags & layerMask ) != 0 ? 1U : 0U,
					( object->groupMask & DG_CurrentGroupID ) == 0 ? 1U : 0U,
					object->bound != NULL &&
						( object->bound->result & 0x0c ) != 0 ?
						1U : 0U ) ;
			}
		}
		object = ( GS_STATIC_OBJECT * )object->node.next ;
	}

	size = DG_WriteObjsPacketEnd( work->packetBuffer ) ;
	SkinCacheSend( &work->cache, work->packetBuffer, size ) ;
	DG_CurrentDmaAddr = SkinCacheEnd( &work->cache ) ;
	DG_CloseDmaTask() ;
}

int COL_ClipJudge( FMATRIX const *matrix, FVECTOR const *bounds,
		   FVECTOR const *scale, int checkFlag )
{
	SKIN_PATCH_WORK	*work ;
	float		midX, midY, midZ ;
	int		andFlags, orFlags ;

	( void )checkFlag ;
	work = SKIN_PATCH_WORK_PTR ;

	{
		GS_NATIVE_CLIP_FLAGS flags ;

		flags = GS_NativeClassifyAabb( matrix, &bounds[ 0 ], &bounds[ 1 ], scale ) ;
		andFlags = ( int )flags.andFlags ;
		orFlags = ( int )flags.orFlags ;
	}

	midX = bounds[ 0 ].vx * 0.5F + bounds[ 1 ].vx * 0.5F ;
	midY = bounds[ 0 ].vy * 0.5F + bounds[ 1 ].vy * 0.5F ;
	midZ = bounds[ 0 ].vz * 0.5F + bounds[ 1 ].vz * 0.5F ;
	work->scale.vw = matrix->m[ 0 ][ 3 ] * midX +
		matrix->m[ 1 ][ 3 ] * midY +
		matrix->m[ 2 ][ 3 ] * midZ + matrix->m[ 3 ][ 3 ] ;

	if( ( andFlags & 0x03c0 ) != 0 || ( andFlags & 0x0c0f ) != 0 ){
		return 2 ;
	}
	return ( orFlags & 0x0c0f ) != 0 ;
}

int VIF_BuildHeaderB( GS_QWORD *out, GS_RENDER_CONTEXT *ctx )
{
	SKIN_VU1_HEADER	*header ;

	header = ( SKIN_VU1_HEADER * )out ;

	header->vuKick = SkinProgramUploadNop ;
	header->stateTag.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 12 ) ;
	header->stateTag.vif[ 0 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	header->stateTag.vif[ 1 ] = SCE_VIF1_SET_UNPACK( 0, 12, VIF_DATA128, 0 ) ;
	memcpy( &header->state, &SkinPatchVu1Work, sizeof( header->state ) ) ;

	memcpy( &header->state.scale, &ctx->halfWidth, sizeof( FVECTOR ) * 2 ) ;
	memcpy( &header->state.pers, &ctx->clipTestMatrix, sizeof( FMATRIX ) ) ;
	memcpy( &header->state.fogParam[ 0 ], &ctx->renderParam[ 0 ], 8 ) ;
	return sizeof( *header ) / sizeof( GS_QWORD ) ;
}

void VIF_PatchChainTail( GS_QWORD *chain )
{
	SKIN_MATRIX_CHAIN	*packet ;

	packet = ( SKIN_MATRIX_CHAIN * )chain ;
	packet->matrixTag.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 16 ) ;
	packet->matrixTag.vif[ 0 ] = SCE_VIF1_SET_FLUSHE( 0 ) ;
	packet->matrixTag.vif[ 1 ] = SCE_VIF1_SET_UNPACK( 104, 16, VIF_DATA128, 0 ) ;
	packet->textureTag.qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, 8 ) ;
	packet->textureTag.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->textureTag.vif[ 1 ] = SCE_VIF1_SET_UNPACK( 120, 8, VIF_DATA128, 0 ) ;
}

void VIF_InitHeaderTemplate( GS_QWORD *chain )
{
	SKIN_PATCH_PACKET	*packet ;
	int			i ;

	packet = ( SKIN_PATCH_PACKET * )chain ;
	for( i = 0 ; i < 4 ; i++ ){
		packet->vertexTag[ i ].qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, 4 ) ;
		packet->vertexTag[ i ].vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
		packet->vertexTag[ i ].vif[ 1 ] = SCE_VIF1_SET_UNPACK(
			SKIN_VIF_UNPACK_TOPS + i * 4, 4, VIF_DATA128, 0 ) ;
	}
	packet->flagTag.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 2 ) ;
	packet->flagTag.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->flagTag.vif[ 1 ] = SCE_VIF1_SET_UNPACK(
		SKIN_VIF_UNPACK_TOPS + 16, 1, VIF_DATA128, 0 ) ;
	packet->program.w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
	packet->program.w[ 1 ] = SKIN_VIF_MSCAL( 0 ) ;
	packet->program.w[ 2 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->program.w[ 3 ] = SCE_VIF1_SET_NOP( 0 ) ;
}

void GS_DrawSkinnedObject( GS_RENDER_OBJECT *object )
{
	GS_RENDER_OBJECT	*patch ;
	SKIN_PATCH_WORK		*scrpad ;
	SKIN_PATCH_PACKET	*packet ;
	DG_PATCH_PARTS		*parts ;
	DG_PATCH_VERT		*verts ;
	u_int			type ;
	int			i ;

	patch = object ;
	scrpad = SKIN_PATCH_WORK_PTR ;

	type = patch->flags & DG_PATCH_TYPEMASK ;
	if( scrpad->lastType != ( int )type ){
		scrpad->lastType = type ;
		switch( type ){
		case DG_PATCH_NORMAL:
			SkinCacheSend( &scrpad->cache, &SkinProgramUploadNop, 1 ) ;
			break ;
		case DG_PATCH_REFLECTPLANE:
			SkinCacheSend( &scrpad->cache, &SkinProgramUploadNop, 1 ) ;
			break ;
		case DG_PATCH_BUMPMAP:
			SkinCacheSend( &scrpad->cache, &SkinProgramUploadNop, 1 ) ;
			break ;
		}
	}

	SkinCopyMatrix( &scrpad->world, &patch->world ) ;
	if( patch->root != NULL ){
		SkinCopyMatrix( &scrpad->world, patch->root ) ;
		SkinCopyMatrix( &patch->world, &scrpad->world ) ;
	}
	SkinSetLightMatrix( &scrpad->light[ 0 ], &patch->light[ 0 ], &scrpad->world ) ;
	SkinCopyMatrix( &scrpad->light[ 1 ], &patch->light[ 1 ] ) ;
	SkinMulMatrix( &scrpad->screen, &scrpad->eyePers, &scrpad->world ) ;

	if( COL_ClipJudge( &scrpad->screen, &patch->max, &scrpad->scale, 1 ) == 2 ){
		return ;
	}

	SkinCopyMatrix( &scrpad->matrixPacket.matrix.screen, &scrpad->screen ) ;
	SkinCopyMatrix( &scrpad->matrixPacket.matrix.localLight, &scrpad->light[ 0 ] ) ;
	SkinCopyMatrix( &scrpad->matrixPacket.matrix.localColor, &scrpad->light[ 1 ] ) ;
	SkinMulMatrix( &scrpad->matrixPacket.matrix.option, &scrpad->view, &scrpad->world ) ;

	SkinMulMatrix( &scrpad->matrixPacket.matrix.option, &patch->envmapCorrect,
		&scrpad->matrixPacket.matrix.option ) ;
	scrpad->matrixPacket.textureTag.addr = GS_NativeDmaAddress( &patch->texture->tex_trans ) ;
	SkinCacheSend( &scrpad->cache, &scrpad->matrixPacket,
		sizeof( SKIN_MATRIX_PACKET ) / sizeof( GS_QWORD ) ) ;

	if( patch->flags & DG_PATCH_FOGBLACK ){
		int	size ;
		size = DG_WriteFogChangePacks( scrpad->dmaBuffer, 0 ) ;
		SkinCacheSend( &scrpad->cache, scrpad->dmaBuffer, size ) ;
	}

	if( patch->mipmap == NULL ){
		int	size ;
		size = DG_WriteMipmapSettingPacks( scrpad->dmaBuffer, NULL ) ;
		SkinCacheSend( &scrpad->cache, scrpad->dmaBuffer, size ) ;
	} else {
		int	size ;
		DG_SetMipmapLodParam( patch->mipmap, scrpad->camScreen ) ;
		size = DG_WriteMipmapSettingPacks( scrpad->dmaBuffer, patch->mipmap ) ;
		SkinCacheSend( &scrpad->cache, scrpad->dmaBuffer, size ) ;
	}

	if( !( patch->flags & DG_PATCH_NOCHECK ) ){

		parts = patch->parts ;
		for( i = patch->nPatch ; i > 0 ; parts++, i-- ){
			float	f ;
			int	z, level ;

			parts->flags &= ~0x000f ;
			if( COL_ClipJudge( &scrpad->screen, &parts->max,
				&scrpad->scale, 1 ) == 2 ){
				parts->flags |= 2 ;
			}

			f = scrpad->scale.vw * scrpad->scale.vz + patch->lodZBias ;
			f = DG_MAX( f, 0.0F ) ;
			f = DG_MIN( f, 999999.0F ) ;
			z = ( int )f ;

			level = 0 ;
			while( z > 1 ){
				z >>= 1 ;
				level++ ;
			}

			level -= patch->lodLevelBias ;
			if( level > SKIN_PATCH_LOD_MAX ){
				level = SKIN_PATCH_LOD_MAX ;
			}
			if( level < 0 ){
				level = 0 ;
			}
			parts->lodLevel = level ;
		}

		parts = patch->parts ;
		for( i = patch->nPatch ; i > 0 ; parts++, i-- ){
			int	index ;

			parts->edgeFlags = 0 ;
			index = parts->partsIndex[ 0 ] ;
			if( index != -1 &&
			    parts->lodLevel < patch->parts[ index ].lodLevel ){
				parts->edgeFlags |= 0x0001 ;
			}
			index = parts->partsIndex[ 1 ] ;
			if( index != -1 &&
			    parts->lodLevel < patch->parts[ index ].lodLevel ){
				parts->edgeFlags |= 0x0002 ;
			}
			index = parts->partsIndex[ 2 ] ;
			if( index != -1 &&
			    parts->lodLevel < patch->parts[ index ].lodLevel ){
				parts->edgeFlags |= 0x0004 ;
			}
			index = parts->partsIndex[ 3 ] ;
			if( index != -1 &&
			    parts->lodLevel < patch->parts[ index ].lodLevel ){
				parts->edgeFlags |= 0x0008 ;
			}
		}
	}

	parts = patch->parts ;
	verts = patch->verts[ patch->bufferClock ] ;
	for( i = patch->nPatch ; i > 0 ; parts++, i-- ){
		int	div ;

		packet = &scrpad->patchPacket[ scrpad->bufferSwitch ] ;
		if( parts->flags != 0 ){
			continue ;
		}
		packet->vertexTag[ 0 ].addr = GS_NativeDmaAddress( &verts[ parts->vertexIndex[ 0 ] ] ) ;
		packet->vertexTag[ 1 ].addr = GS_NativeDmaAddress( &verts[ parts->vertexIndex[ 1 ] ] ) ;
		packet->vertexTag[ 2 ].addr = GS_NativeDmaAddress( &verts[ parts->vertexIndex[ 2 ] ] ) ;
		packet->vertexTag[ 3 ].addr = GS_NativeDmaAddress( &verts[ parts->vertexIndex[ 3 ] ] ) ;
		packet->data.edgeFlags = parts->edgeFlags ;
		div = 1 << ( SKIN_PATCH_LOD_MAX - parts->lodLevel ) ;
		packet->data.nVerts = div * 2 + 2 ;
		packet->data.nSkip = SKIN_PATCH_LEVELS / div ;

		packet->program.w[ 1 ] = SKIN_VIF_MSCAL( 0 ) ;
		SkinCacheSend( &scrpad->cache, packet,
			sizeof( SKIN_PATCH_PACKET ) / sizeof( GS_QWORD ) ) ;
		scrpad->bufferSwitch = 1 - scrpad->bufferSwitch ;
	}

	if( patch->flags & DG_PATCH_FOGBLACK ){
		int	size ;
		size = DG_WriteFogChangePacks( scrpad->dmaBuffer, scrpad->fogColor ) ;
		SkinCacheSend( &scrpad->cache, scrpad->dmaBuffer, size ) ;
	}
}
