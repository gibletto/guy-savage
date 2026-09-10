#include <string.h>

#include "mgs_type.h"
#include "libdg.h"
#include "draw_workspace.h"
#include "../libeft/fx_draw.h"

#include "native_dma_bridge.h"
#include "native_model_registry.h"
#include "pc_model.h"
#include "libmt.h"
#include "pc_memory.h"
#include "skin_draw.h"

static DECL_ALIGN16 DG_TEX const ModelDrawShadowDepthBlendTexture = {
	.u_scale = 1.0f, .v_scale = 1.0f,
	.tex_trans = {
		.giftag = { 0x7000000000008001ULL, 0x0fffeeeeULL },
		.sampler_or_test = { 0x3f4013f801aULL, GS_REG_CLAMP_1 },
		.tex2 = { 0, 0x7f },
		.tex0 = { 0x620022800ULL, 0x06 },
		.alpha = { 0x44, GS_REG_ALPHA_1 },
		.clamp = { 0, 0x7f },
	},
} ;

static DECL_ALIGN16 DG_TEX const ModelDrawShadowDepthAddTexture = {
	.u_scale = 1.0f, .v_scale = 1.0f,
	.tex_trans = {
		.giftag = { 0x7000000000008001ULL, 0x0fffeeeeULL },
		.sampler_or_test = { 0x3f8013f801aULL, GS_REG_CLAMP_1 },
		.tex2 = { 0, 0x7f },
		.tex0 = { 0x620022800ULL, 0x06 },
		.alpha = { 0x48, GS_REG_ALPHA_1 },
		.clamp = { 0, 0x7f },
	},
} ;

#define MODELDRAW_LAYER_BASE		0x00000100u
#define MODELDRAW_TEXTURE_NONE		(-1)
#define MODELDRAW_TEXTURE_DIRTY		1
#define MODELDRAW_CLIPPED		0x0000c000u
#define MODELDRAW_UNIT_SKIP		0x00000001u
#define MODELDRAW_DRAW_UV2		0x00000004u
#define MODELDRAW_PRIM_FOG_OFF		0x0010u
#define MODELDRAW_PRIM_NORMAL		0x78
#define MODELDRAW_PRIM_IR		0x28

#define MODELDRAW_VU_CLIP_MATRIX	0x0008
#define MODELDRAW_VU_INVERSE_MATRIX	0x0010
#define MODELDRAW_VU_LIGHT_BLOCK	0x0018
#define MODELDRAW_VU_MATRIX_BLOCK	0x0020
#define MODELDRAW_VU_GIF_TAGS		0x0040
#define MODELDRAW_VU_DRAW_PARAM		0x8000
#define MODELDRAW_VU_TEXTURE		0x80c8
#define MODELDRAW_VU_POSITION		0x80d8
#define MODELDRAW_VU_ATTRIBUTE		0xc0d9
#define MODELDRAW_VU_STREAM_BASE	0x00d8
#define MODELDRAW_VU_UNSIGNED		0x8000
#define MODELDRAW_VIF_MASKED		0x10
#define MODELDRAW_VIF_VERTEX_MASK	0xffffc0c0u
#define MODELDRAW_VIF_STMASK \
	GS_VIF_CODE( 0, 0, GS_VIF_CMD_STMASK, 0 )
#define MODELDRAW_VIF_UNPACK_MASKED( _addr, _num, _fmt ) \
	GS_VIF_CODE( (_addr), (_num), \
		GS_VIF_CMD_UNPACK | (_fmt) | MODELDRAW_VIF_MASKED, 0 )

#define MODELDRAW_DEPTH_BUCKETS		64
#define MODELDRAW_TEXTURE_BUCKET_SHIFT	6
#define MODELDRAW_DEPTH_BUCKET_SHIFT	12
#define MODELDRAW_BUCKET_MASK		0x3f

typedef union __attribute__(( may_alias )) _MODELDRAW_QWORD {
	GS_QWORD	q ;
	FVECTOR		v ;
	u_int		w[ 4 ] ;
	u_long64	d[ 2 ] ;
	float		f[ 4 ] ;
} MODELDRAW_QWORD TYPE_ALIGN16 ;

typedef struct _AN_MODELDRAW_NODE {
	GS_SCENE_LINK	link ;
	FMATRIX		local ;
	FMATRIX		inverse ;
	FMATRIX		screen ;
	FVECTOR		originBasis ;
	u_int		layerMask ;
	u_char		reserved0e4[ 0x0c ] ;
	u_int		textureId ;
	u_int		reserved0f4 ;
	void		*packetOverride ;
	AN_MODEL	*system0 ;
	AN_MODEL	*system1 ;
	float		rangeX0, rangeY0, rangeX1, rangeY1 ;
} AN_MODELDRAW_NODE ;

typedef struct _MODELDRAW_LIST_WORK {
	FMATRIX farProj, invContext ;
	FX_DRAW_WORK draw ;
	int texInitPending ;
} MODELDRAW_LIST_WORK ;

typedef struct _MODELDRAW_MODEL_WORK {
	FMATRIX		clipTest ;
	FMATRIX		inverse ;
	FMATRIX		view ;
	FMATRIX		modelMatrix ;
	FMATRIX		light[ 2 ] ;
	MODELDRAW_QWORD	packet[ 64 ] ;
	int		fogState ;
	short		vuProgram[ 10 ] ;
	AN_MODEL_UNIT	*radixA[ MODELDRAW_DEPTH_BUCKETS ] ;
	AN_MODEL_UNIT	*radixB[ MODELDRAW_DEPTH_BUCKETS ] ;
	MODELDRAW_QWORD	fogOff[ 3 ] ;
	MODELDRAW_QWORD	fogOn[ 3 ] ;
	GS_PACKET_OUTPUT	output ;
} MODELDRAW_MODEL_WORK ;

typedef char AN_MODELDRAW_NODE_layer_check[
	__builtin_offsetof( AN_MODELDRAW_NODE, layerMask ) == 0xd0 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODELDRAW_NODE_system_check[
	__builtin_offsetof( AN_MODELDRAW_NODE, system0 ) == 0xe8 + 5 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODELDRAW_NODE_range_check[
	__builtin_offsetof( AN_MODELDRAW_NODE, rangeX0 ) == 0xe8 + 7 * sizeof( void * ) ? 1 : -1 ] ;

static void ModelDrawQueueNativeMdbLocal( MODELDRAW_MODEL_WORK const *work,
	AN_MODEL const *model )
{
	AN_MDL_DEF const		*definition ;
	GS_NATIVE_MDB_LOCAL_PARAM	packet ;
	int				i ;

	definition = ( AN_MDL_DEF const * )model->fileData ;
	if( definition == 0 || AN_ModelFormat( model->resource ) != AN_MAGIC_MDB ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	memset( &packet, 0, sizeof( packet ) ) ;
	memcpy( packet.model, &model->local, sizeof( packet.model ) ) ;
	for( i = 0 ; i < 4 ; i++ ) packet.world[ i ][ i ] = 1.0f ;
	memcpy( packet.perspective, &work->clipTest,
		sizeof( packet.perspective ) ) ;
	memcpy( packet.opt0, &work->inverse, sizeof( packet.opt0 ) ) ;
	memcpy( packet.light_dir, &work->light[ 0 ],
		sizeof( packet.light_dir ) ) ;
	memcpy( packet.light_col, &work->light[ 1 ],
		sizeof( packet.light_col ) ) ;
	packet.primary_tri_id = AN_ModelTextureId( model->resource ) ;
	packet.model_flags = model->createFlags ;
	packet.poly_alpha = model->poly_alpha ;
	GS_NativeRenderQueueMdbLocal( &packet ) ;
}

static void ModelDrawQueueNativeMdbRender(
	MODELDRAW_MODEL_WORK const *work, AN_MODEL_UNIT const *unit,
	AN_MESH_PACKET const *record, u_char const *stream,
	u_char const *colors, u_int drawFlags )
{
	AN_MODEL const		*model ;
	AN_MDL_DEF const		*definition ;
	GS_NATIVE_MDB_RENDER	packet ;
	DG_TEX const		*texture ;
	u_int			bytes ;

	model = unit->ownerModel ;
	if( model == 0 || model->fileData == 0 || stream == 0 ||
		record->vertexCount <= 0 || record->stride <= 0 ||
		drawFlags == 0 ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	definition = ( AN_MDL_DEF const * )model->fileData ;
	if( AN_ModelFormat( model->resource ) != AN_MAGIC_MDB ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	if( ( u_int )record->stride > 0xffffffffu / 8u ||
		( u_int )record->vertexCount >
		0xffffffffu / ( ( u_int )record->stride << 3 ) ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	bytes = ( u_int )record->vertexCount *
		( ( u_int )record->stride << 3 ) ;
	memset( &packet, 0, sizeof( packet ) ) ;
	packet.model_handle = AN_ModelResourceHandle( model->resource ) ;
	packet.unit_index = ( u_int )( unit -
		model->units ) ;
	packet.packet_index = ( u_int )( record -
		unit->meshPackets ) ;
	packet.packet_flags = drawFlags ;
	packet.vertex_count = ( u_int )record->vertexCount ;
	packet.stride_qwords = ( u_int )record->stride ;
	packet.vertex_data_size = bytes ;
	packet.mesh_handle = GS_NativeModelMeshRegister( stream, bytes ) ;
	if( packet.mesh_handle == 0 ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	packet.unit_flags = unit->mdlFlags ;
	packet.draw_flags = drawFlags ;
	if( unit->source.mdl != 0 ){
		memcpy( packet.normal_scale, &unit->source.mdl->normalScale,
			sizeof( packet.normal_scale ) ) ;
	}
	memcpy( packet.part_matrix, &work->modelMatrix,
		sizeof( packet.part_matrix ) ) ;
	texture = record->textures[ 0 ].texture ;
	if( record->textures[ 0 ].marker == AN_MODEL_TEXTURE_DEFAULT ){
		packet.texture_ids[ 0 ] = AN_MODEL_TEXTURE_DEFAULT ;
	}else if( texture != 0 ){
		packet.texture_ids[ 0 ] = texture->tex_id ;
		packet.texture_handles[ 0 ] = texture->texture_handle ;
		memcpy( &packet.textures[ 0 ], texture,
			sizeof( packet.textures[ 0 ] ) ) ;
	}
	packet.color_data_size = colors != 0 ? packet.vertex_count * 4u : 0u ;
	GS_NativeRenderQueueMdbRenderColors( &packet, 0, colors ) ;
}

static FMATRIX ModelDrawIrLight[ 2 ] = {
	{{{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}},
	{{{255, 255, 255, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {128, 128, 128, 128}}}
} ;

static inline __attribute__(( always_inline )) void ModelDrawMultiplyMatrix(
	FMATRIX *out, FMATRIX const *left, FMATRIX const *right )
{
	FMATRIX result ;
	int row, lane ;

	for( row = 0 ; row < 4 ; row++ ){
		for( lane = 0 ; lane < 4 ; lane++ ){
			result.m[ row ][ lane ] =
				left->m[ 0 ][ lane ] * right->m[ row ][ 0 ] +
				left->m[ 1 ][ lane ] * right->m[ row ][ 1 ] +
				left->m[ 2 ][ lane ] * right->m[ row ][ 2 ] +
				left->m[ 3 ][ lane ] * right->m[ row ][ 3 ] ;
		}
	}
	*out = result ;
}

static inline __attribute__(( always_inline )) void ModelDrawTransformNormal(
	FVECTOR *out, FMATRIX const *matrix, FVECTOR const *vector )
{
	FVECTOR result ;
	float const *value ;
	int lane ;

	value = &vector->vx ;
	for( lane = 0 ; lane < 4 ; lane++ ){
		( &result.vx )[ lane ] =
			matrix->m[ 0 ][ lane ] * value[ 0 ] +
			matrix->m[ 1 ][ lane ] * value[ 1 ] +
			matrix->m[ 2 ][ lane ] * value[ 2 ] +
			matrix->m[ 3 ][ lane ] * value[ 3 ] ;
	}
	*out = result ;
}

static int ModelDrawStartList( MODELDRAW_LIST_WORK *work, GS_RENDER_CONTEXT *ctx )
{
	GS_QWORD *payloadEnd ;
	int size ;

	GS_MEMORY_BARRIER() ;
	if( !DG_OpenDmaTaskBounded( DG_DMA_VIF1, NULL, 0, &payloadEnd ) ) return 0 ;
	FX_InitDrawWork( &work->draw, ctx, DG_CurrentDmaAddr, payloadEnd ) ;
	work->farProj = ctx->farProjMatrix ;
	work->invContext = ctx->invMatrix ;
	work->texInitPending = MODELDRAW_TEXTURE_NONE ;
	size = FX_InitDrawTemplate( &work->draw, &work->draw.packet.drawTemplate, ctx ) ;
	if( !GS_WritePacketOutput( &work->draw.output, work->draw.packet.qwords, size ) ){
		DG_CloseDmaTaskBounded( 1 ) ;
		return 0 ;
	}
	return 1 ;
}

static inline __attribute__(( always_inline )) void ModelDrawFinishList(
	MODELDRAW_LIST_WORK *work )
{
	int size ;

	size = DG_WriteObjsPacketEnd( work->draw.packet.qwords ) ;
	GS_WritePacketOutput( &work->draw.output, work->draw.packet.qwords, size ) ;
	DG_CurrentDmaAddr = work->draw.output.current ;
	DG_CloseDmaTaskBounded( work->draw.output.failed ) ;
}

static inline __attribute__(( always_inline )) void ModelDrawSendPacket(
	MODELDRAW_LIST_WORK *work, int size )
{
	GS_WritePacketOutput( &work->draw.output, work->draw.packet.qwords, size ) ;
}

static inline __attribute__(( always_inline )) void ModelDrawInitTextures(
	MODELDRAW_LIST_WORK *work )
{
	int size ;

	if( work->texInitPending != 0 ){
		size = FX_InitTexIndexTable( &work->draw, work->draw.packet.qwords, 0 ) ;
		ModelDrawSendPacket( work, size ) ;
		work->texInitPending = 0 ;
	}
}

static inline __attribute__(( always_inline )) void ModelDrawSetTranslation(
	MODELDRAW_LIST_WORK *work, AN_MODELDRAW_NODE const *node )
{
	work->draw.translation.vx = node->local.m[ 3 ][ 0 ] ;
	work->draw.translation.vy = node->local.m[ 3 ][ 1 ] ;
	work->draw.translation.vz = node->local.m[ 3 ][ 2 ] ;
}

static inline __attribute__(( always_inline )) void ModelDrawSetNodeMatrix(
	MODELDRAW_LIST_WORK *work, AN_MODELDRAW_NODE *node, int duplicate )
{
	MT_InversMatrix( &node->inverse, &node->local ) ;
	ModelDrawMultiplyMatrix( &work->draw.drawMatrix, &node->screen,
		&node->inverse ) ;
	if( duplicate ){
		ModelDrawMultiplyMatrix( &work->draw.farClip, &node->screen,
			&node->inverse ) ;
	}
}

static inline __attribute__(( always_inline )) int ModelDrawPrepareSystem(
	MODELDRAW_LIST_WORK *work, AN_MODEL *system,
	FMATRIX *basis, int mode, FMATRIX *alternate )
{
	if( ( s32 )system->createFlags < 0 ){
		return FX_ClipTestAll( &work->draw, system, basis, mode ) != 0 ;
	}
	return FX_PrepareVertexTransform( &work->draw, system, alternate ) != 0 ;
}

static void ModelDrawEmitSystem( MODELDRAW_LIST_WORK *work,
	AN_MODEL *system, AN_MODELDRAW_NODE const *node )
{
	FX_DRAW_PARAMS params ;

	params.originBasis = node->originBasis ;
	params.rangeX0 = node->rangeX0 ;
	params.rangeY0 = node->rangeY0 ;
	params.rangeX1 = node->rangeX1 ;
	params.rangeY1 = node->rangeY1 ;
	if( ( s32 )system->createFlags < 0 ){
		FX_DrawBillboardList( &work->draw, system, &params ) ;
	}else{
		FX_DrawSpriteList( &work->draw, system, &params ) ;
	}
}

static inline __attribute__(( always_inline )) void ModelDrawChangeTexture(
	MODELDRAW_LIST_WORK *work, u_int textureId, int pass, int *current )
{
	DG_TEXTURE_LIST *texture ;
	int size ;

	if( ( int )textureId != *current ){
		*current = textureId ;
		texture = DG_GetTextureList( textureId ) ;
		if( texture == NULL ||
			!GS_TextureChangePacketFits( texture, FX_DRAW_PACKET_CAPACITY ) ){
			FX_FailDraw( &work->draw ) ;
			return ;
		}
		texture->texture_dirty = MODELDRAW_TEXTURE_DIRTY ;
		size = DG_WriteTextureChangePacks2( work->draw.packet.qwords, texture, pass ) ;
		ModelDrawSendPacket( work, size ) ;
	}
}

void AN_DrawBoneChainList( GS_RENDER_CONTEXT *ctx, u_int pass )
{
	MODELDRAW_LIST_WORK storage ;
	MODELDRAW_LIST_WORK *work = &storage ;
	GS_SCENE_BUCKET		*bucket ;
	AN_MODELDRAW_NODE	*node ;
	AN_MODEL		*system0, *system1 ;
	u_int			layerBit ;
	int			count, size ;

	bucket = &ctx->scene->lists[ GS_SCENE_LIST_BONE_CHAIN ] ;
	count = bucket->count ;
	if( count == 0 ) return ;

	layerBit = MODELDRAW_LAYER_BASE << ( ctx->layer & 31 ) ;
	if( !ModelDrawStartList( work, ctx ) ) return ;

	node = ( AN_MODELDRAW_NODE * )bucket->head.next ;
	while( count-- > 0 && !work->draw.output.failed ){
		system0 = node->system0 ;
		system1 = node->system1 ;
		if( ( ( node->layerMask >> ( ctx->layer & 31 ) ) & 1 ) == 0 &&
			( system0->createFlags & layerBit ) == 0 &&
			( system0->groupMask & DG_CurrentGroupID ) != 0 &&
			( system1->groupMask & DG_CurrentGroupID ) != 0 ){
			ModelDrawInitTextures( work ) ;
			ModelDrawSetNodeMatrix( work, node, 1 ) ;
			ModelDrawSetTranslation( work, node ) ;
			work->draw.animTexture = &ModelDrawShadowDepthBlendTexture ;
			size = DG_WriteObjsPacketInit_MakeSpot(
				work->draw.packet.qwords, ctx ) ;
			ModelDrawSendPacket( work, size ) ;
			work->draw.resetMode = 1 ;

			if( ModelDrawPrepareSystem( work, system0, &work->draw.drawMatrix,
				1, &work->draw.drawMatrix ) ){
				ModelDrawEmitSystem( work, system0, node ) ;
				size = DG_WriteObjsPacketInit_WriteShadow(
					work->draw.packet.qwords ) ;
				ModelDrawSendPacket( work, size ) ;

				if( ModelDrawPrepareSystem( work, system1, &work->draw.drawMatrix,
					1, &work->draw.drawMatrix ) ){
					ModelDrawEmitSystem( work, system1, node ) ;
					ModelDrawSetNodeMatrix( work, node, 0 ) ;
					ModelDrawMultiplyMatrix( &work->draw.farClip,
						&work->farProj, &work->invContext ) ;
					ModelDrawSetTranslation( work, node ) ;
					work->draw.animTexture = &ModelDrawShadowDepthBlendTexture ;
					size = DG_WriteObjsPacketInit_CoverShadow(
						work->draw.packet.qwords, ctx, pass ) ;
					ModelDrawSendPacket( work, size ) ;
					work->draw.resetMode = 0 ;
					ModelDrawInitTextures( work ) ;

					if( ModelDrawPrepareSystem( work, system0,
						&work->draw.drawMatrix, 0, 0 ) ){
						ModelDrawEmitSystem( work, system0, node ) ;
					}
				}
			}
		}
		node = ( AN_MODELDRAW_NODE * )node->link.next ;
	}

	ModelDrawFinishList( work ) ;
}

void AN_DrawSharedBoneList( GS_RENDER_CONTEXT *ctx, u_int pass )
{
	MODELDRAW_LIST_WORK storage ;
	MODELDRAW_LIST_WORK *work = &storage ;
	GS_SCENE_BUCKET		*bucket ;
	AN_MODELDRAW_NODE	*node ;
	AN_MODEL		*system ;
	u_int			layerBit ;
	int			count, size, textureId ;

	bucket = &ctx->scene->lists[ GS_SCENE_LIST_SHARED_BONE ] ;
	count = bucket->count ;
	if( count == 0 ) return ;

	layerBit = MODELDRAW_LAYER_BASE << ( ctx->layer & 31 ) ;
	if( !ModelDrawStartList( work, ctx ) ) return ;

	textureId = MODELDRAW_TEXTURE_NONE ;
	node = ( AN_MODELDRAW_NODE * )bucket->head.next ;
	while( count-- > 0 && !work->draw.output.failed ){
		system = node->system0 ;
		if( ( ( node->layerMask >> ( ctx->layer & 31 ) ) & 1 ) == 0 &&
			( system->createFlags & layerBit ) == 0 &&
			( system->groupMask & DG_CurrentGroupID ) != 0 ){
			ModelDrawChangeTexture( work, node->textureId, pass,
				&textureId ) ;
			ModelDrawInitTextures( work ) ;
			ModelDrawSetNodeMatrix( work, node, 1 ) ;
			ModelDrawSetTranslation( work, node ) ;
			work->draw.animTexture = &ModelDrawShadowDepthBlendTexture ;
			size = DG_WriteObjsPacketInit_MakeSpot(
				work->draw.packet.qwords, ctx ) ;
			ModelDrawSendPacket( work, size ) ;
			work->draw.resetMode = 1 ;

			if( ModelDrawPrepareSystem( work, system, &work->draw.drawMatrix,
				1, &work->draw.drawMatrix ) ){
				ModelDrawEmitSystem( work, system, node ) ;
				size = DG_WriteObjsPacketInit_MakeShadowMask(
					work->draw.packet.qwords,
					( GS_QWORD const * )node->packetOverride ) ;
				ModelDrawSendPacket( work, size ) ;
				ModelDrawSetNodeMatrix( work, node, 0 ) ;
				ModelDrawMultiplyMatrix( &work->draw.farClip,
					&work->farProj, &work->invContext ) ;
				ModelDrawSetTranslation( work, node ) ;
				work->draw.animTexture = &ModelDrawShadowDepthAddTexture ;
				size = DG_WriteObjsPacketInit_CoverShadow(
					work->draw.packet.qwords, ctx, pass ) ;
				ModelDrawSendPacket( work, size ) ;
				work->draw.resetMode = 0 ;
				ModelDrawInitTextures( work ) ;

				if( ModelDrawPrepareSystem( work, system,
					&work->draw.drawMatrix, 0, 0 ) ){
					ModelDrawEmitSystem( work, system, node ) ;
				}
			}
		}
		node = ( AN_MODELDRAW_NODE * )node->link.next ;
	}

	ModelDrawFinishList( work ) ;
}

void GS_DrawSkinnedModels( GS_RENDER_CONTEXT *ctx, u_int pass )
{
	MODELDRAW_LIST_WORK storage ;
	MODELDRAW_LIST_WORK *work = &storage ;
	GS_SCENE_BUCKET		*bucket ;
	AN_MODELDRAW_NODE	*node ;
	AN_MODEL		*system ;
	u_int			layerBit ;
	int			count, textureId ;

	bucket = &ctx->scene->lists[ GS_SCENE_LIST_SKINNED_MODELS ] ;
	count = bucket->count ;
	if( count == 0 ) return ;

	layerBit = MODELDRAW_LAYER_BASE << ( ctx->layer & 31 ) ;
	if( !ModelDrawStartList( work, ctx ) ) return ;

	textureId = MODELDRAW_TEXTURE_NONE ;
	node = ( AN_MODELDRAW_NODE * )bucket->head.next ;
	while( count-- > 0 && !work->draw.output.failed ){
		system = node->system0 ;
		if( ( ( node->layerMask >> ( ctx->layer & 31 ) ) & 1 ) == 0 &&
			( system->createFlags & layerBit ) == 0 &&
			( system->groupMask & DG_CurrentGroupID ) != 0 ){
			ModelDrawSetNodeMatrix( work, node, 0 ) ;
			if( ModelDrawPrepareSystem( work, system, &work->draw.drawMatrix, 2, 0 ) ){
				ModelDrawChangeTexture( work, node->textureId, pass,
					&textureId ) ;
				ModelDrawInitTextures( work ) ;
				work->draw.resetMode = 0 ;
				ModelDrawSetTranslation( work, node ) ;
				work->draw.animTexture = node->packetOverride ;
				ModelDrawEmitSystem( work, system, node ) ;
			}
		}
		node = ( AN_MODELDRAW_NODE * )node->link.next ;
	}

	ModelDrawFinishList( work ) ;
}

void GS_DrawSkinnedPass( GS_RENDER_CONTEXT *ctx, u_int pass )
{
	AN_DrawBoneChainList( ctx, pass ) ;
	AN_DrawSharedBoneList( ctx, pass ) ;
	GS_DrawSkinnedModels( ctx, pass ) ;
}

static void GS_BuildModelTexPacket( MODELDRAW_MODEL_WORK *work, AN_MODEL *model )
{
	MODELDRAW_QWORD	*packet, *matrix, *light ;
	u_long64		prim ;
	int			i ;

	packet = work->packet ;

	packet[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
	packet[ 0 ].w[ 2 ] = 0 ;
	packet[ 0 ].w[ 3 ] = SCE_VIF1_SET_FLUSHE( 0 ) ;
	packet[ 1 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
	packet[ 1 ].w[ 2 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	packet[ 1 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
		MODELDRAW_VU_CLIP_MATRIX, 4, GS_VIF_UNPACK_V4_32, 0 ) ;
	matrix = ( MODELDRAW_QWORD * )&work->clipTest ;
	for( i = 0 ; i < 4 ; i++ ) packet[ i + 2 ] = matrix[ i ] ;

	packet[ 6 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
	packet[ 6 ].w[ 2 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	packet[ 6 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
		MODELDRAW_VU_INVERSE_MATRIX, 4, GS_VIF_UNPACK_V4_32, 0 ) ;
	matrix = ( MODELDRAW_QWORD * )&work->inverse ;
	for( i = 0 ; i < 4 ; i++ ) packet[ i + 7 ] = matrix[ i ] ;

	packet[ 11 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
	packet[ 11 ].w[ 2 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	packet[ 11 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
		MODELDRAW_VU_GIF_TAGS, 4, GS_VIF_UNPACK_V4_32, 0 ) ;
	packet[ 16 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 8 ) ;
	packet[ 16 ].w[ 2 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	packet[ 16 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
		MODELDRAW_VU_LIGHT_BLOCK, 8, GS_VIF_UNPACK_V4_32, 0 ) ;

	light = ( MODELDRAW_QWORD * )work->light ;
	matrix = ( MODELDRAW_QWORD * )model->light ;
	for( i = 0 ; i < 8 ; i++ ) light[ i ] = matrix[ i ] ;
	prim = MODELDRAW_PRIM_NORMAL ;
	if( ( DG_DisplayStatus & DG_STATE_IR_MODE ) &&
		( model->createFlags & DG_EVMOBJ_IRREACTION ) ){
		matrix = ( MODELDRAW_QWORD * )ModelDrawIrLight ;
		for( i = 0 ; i < 8 ; i++ ) light[ i ] = matrix[ i ] ;
		work->light[ 0 ].m[ 0 ][ 0 ] = work->view.m[ 2 ][ 0 ] ;
		work->light[ 0 ].m[ 1 ][ 0 ] = work->view.m[ 2 ][ 1 ] ;
		work->light[ 0 ].m[ 2 ][ 0 ] = work->view.m[ 2 ][ 2 ] ;
		prim = MODELDRAW_PRIM_IR ;
	}
	work->light[ 1 ].m[ 3 ][ 3 ] = ( float )model->poly_alpha ;
	ModelDrawQueueNativeMdbLocal( work, model ) ;

	packet[ 12 ].d[ 0 ] = GS_GIF_TAG( 0, 1, 1,
		prim | GS_PRIM_TRISTRIP, GS_GIF_FLG_PACKED, 3 ) ;
	packet[ 12 ].d[ 1 ] = GS_GIF_REGS_3(
		GS_GIF_REG_ST, GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;
	packet[ 13 ].d[ 0 ] = GS_GIF_TAG( 0, 1, 1,
		prim | GS_PRIM_TRISTRIP, GS_GIF_FLG_PACKED, 5 ) ;
	packet[ 13 ].d[ 1 ] = GS_GIF_REGS_5( GS_GIF_REG_ST,
		GS_GIF_REG_NOP, GS_GIF_REG_NOP, GS_GIF_REG_RGBAQ,
		GS_GIF_REG_XYZF2 ) ;
	packet[ 14 ].d[ 0 ] = GS_GIF_TAG( 0, 1, 1,
		prim | GS_PRIM_TRIFAN, GS_GIF_FLG_PACKED, 5 ) ;
	packet[ 14 ].d[ 1 ] = packet[ 13 ].d[ 1 ] ;
	packet[ 15 ].w[ 0 ] = 0 ;
	packet[ 15 ].w[ 1 ] = GS_GIF_REGS_5( GS_GIF_REG_ST,
		GS_GIF_REG_NOP, GS_GIF_REG_NOP, GS_GIF_REG_RGBAQ,
		GS_GIF_REG_XYZF2 ) ;
	packet[ 15 ].w[ 2 ] = GS_GIF_REGS_5( GS_GIF_REG_NOP,
		GS_GIF_REG_ST, GS_GIF_REG_NOP, GS_GIF_REG_RGBAQ,
		GS_GIF_REG_XYZF2 ) ;
	packet[ 15 ].w[ 3 ] = GS_GIF_REGS_5( GS_GIF_REG_NOP,
		GS_GIF_REG_NOP, GS_GIF_REG_ST, GS_GIF_REG_RGBAQ,
		GS_GIF_REG_XYZF2 ) ;
	for( i = 0 ; i < 8 ; i++ ) packet[ i + 17 ] = light[ i ] ;

	GS_WritePacketOutput( &work->output, packet, 25 ) ;
}

static void GS_BuildModelGeomPacket( MODELDRAW_MODEL_WORK *work,
	AN_MODEL_UNIT *unit, int clipped )
{
	AN_MESH_PACKET	*record ;
	MODELDRAW_QWORD	*packet, *cursor, *source ;
	u_char			*streamA, *streamB, *streamC ;
	u_int			drawFlags, clipFlags ;
	int			count, qwc, packetSize, first, program, i ;

	packet = work->packet ;
	clipFlags = clipped ? MODELDRAW_CLIPPED : 0 ;
	first = 1 ;
	streamA = unit->vertexStream ;
	streamB = ( u_char * )unit->activeColors ;
	streamC = unit->bindingStream ;
	record = unit->meshPackets ;
	count = unit->n_packs ;

	while( count-- > 0 ){
		ModelDrawQueueNativeMdbRender( work, unit, record, streamA,
			streamB, record->flags ) ;
		cursor = packet ;
		packetSize = 0 ;
		if( record->textures[ 0 ].texture &&
			record->textures[ 0 ].marker != AN_MODEL_TEXTURE_DEFAULT ){
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_REF, 8 ) ;
			cursor[ 0 ].w[ 1 ] = GS_NativeDmaAddress(
				&record->textures[ 0 ].texture->tex_trans ) ;
			cursor[ 0 ].w[ 2 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
			cursor[ 0 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
				MODELDRAW_VU_TEXTURE, 8, GS_VIF_UNPACK_V4_32, 0 ) ;
			cursor++ ;
			packetSize++ ;
		}
		if( streamA ){
			qwc = ( record->vertexCount * record->stride * 8 + 15 ) >> 4 ;
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_REF, qwc ) ;
			cursor[ 0 ].w[ 1 ] = GS_NativeDmaAddress( streamA ) ;
			cursor[ 0 ].w[ 2 ] = SCE_VIF1_SET_STCYCL(
				record->stride, 3, 0 ) ;
			cursor[ 0 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
				MODELDRAW_VU_POSITION, qwc * 2,
				GS_VIF_UNPACK_V4_16, 0 ) ;
			streamA += qwc * 16 ;
			cursor++ ;
			packetSize++ ;
		}
		if( streamB ){
			qwc = ( record->vertexCount + 3 ) / 4 ;
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_REF, qwc ) ;
			cursor[ 0 ].w[ 1 ] = GS_NativeDmaAddress( streamB ) ;
			cursor[ 0 ].w[ 2 ] = SCE_VIF1_SET_STCYCL( 1, 3, 0 ) ;
			cursor[ 0 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
				MODELDRAW_VU_ATTRIBUTE, qwc * 4,
				GS_VIF_UNPACK_V4_8, 0 ) ;
			streamB += qwc * 16 ;
			cursor++ ;
			packetSize++ ;
		}
		if( streamC ){
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
			cursor[ 0 ].w[ 2 ] = MODELDRAW_VIF_STMASK ;
			cursor[ 0 ].w[ 3 ] = MODELDRAW_VIF_VERTEX_MASK ;
			qwc = ( record->vertexCount * unit->bindingCopies + 1 ) / 2 ;
			cursor[ 1 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_REF, qwc ) ;
			cursor[ 1 ].w[ 1 ] = GS_NativeDmaAddress( streamC ) ;
			cursor[ 1 ].w[ 2 ] = SCE_VIF1_SET_STCYCL(
				unit->bindingCopies, 3, 0 ) ;
			cursor[ 1 ].w[ 3 ] = MODELDRAW_VIF_UNPACK_MASKED(
				( unit->bindingPhase + MODELDRAW_VU_STREAM_BASE ) |
					MODELDRAW_VU_UNSIGNED,
				qwc * 2, GS_VIF_UNPACK_V4_16 ) ;
			streamC += qwc * 16 ;
			cursor += 2 ;
			packetSize += 2 ;
		}

		drawFlags = record->flags ;
		cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 1 ) ;
		cursor[ 0 ].w[ 2 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
		cursor[ 0 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
			MODELDRAW_VU_DRAW_PARAM, 1, GS_VIF_UNPACK_V4_32, 0 ) ;
		cursor[ 1 ].w[ 0 ] = record->vertexCount ;
		cursor[ 1 ].w[ 1 ] = drawFlags ;
		cursor[ 1 ].w[ 2 ] = clipFlags ;
		cursor += 2 ;
		packetSize += 2 ;

		if( first ){
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
			cursor[ 0 ].w[ 2 ] = SCE_VIF1_SET_FLUSHE( 0 ) ;
			cursor[ 0 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
				MODELDRAW_VU_MATRIX_BLOCK, 4,
				GS_VIF_UNPACK_V4_32, 0 ) ;
			source = ( MODELDRAW_QWORD * )&work->modelMatrix ;
			for( i = 0 ; i < 4 ; i++ ) cursor[ i + 1 ] = source[ i ] ;
			cursor += 5 ;
			packetSize += 5 ;
			first = 0 ;
		}

		program = streamB != 0 ;
		if( drawFlags & MODELDRAW_DRAW_UV2 ) program += 2 ;
		cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
		cursor[ 0 ].w[ 2 ] = GS_VIF_CODE(
			( int )work->vuProgram[ program ], 0, GS_VIF_CMD_MSCAL, 0 ) ;
		cursor[ 0 ].w[ 3 ] = 0 ;
		packetSize++ ;
		GS_WritePacketOutput( &work->output, packet, packetSize ) ;
		record++ ;
	}
}

static void ModelDrawSortByDepth( MODELDRAW_MODEL_WORK *work,
	GS_SKIN_DRAW_QUEUE *queue )
{
	AN_MODEL_UNIT		*unit, *next ;
	int			i, bucket ;

	memset( work->radixA, 0, sizeof( work->radixA ) ) ;
	memset( work->radixB, 0, sizeof( work->radixB ) ) ;

	for( i = MODELDRAW_DEPTH_BUCKETS - 1 ; i >= 0 ; i-- ){
		unit = queue->buckets[ i ] ;
		while( unit ){
			next = unit->sortNext ;
			bucket = ( unit->sortDepth >>
				MODELDRAW_TEXTURE_BUCKET_SHIFT ) & MODELDRAW_BUCKET_MASK ;
			unit->sortNext = work->radixA[ bucket ] ;
			work->radixA[ bucket ] = unit ;
			unit = next ;
		}
	}

	for( i = 0 ; i < MODELDRAW_DEPTH_BUCKETS ; i++ ){
		unit = work->radixA[ i ] ;
		while( unit ){
			next = unit->sortNext ;
			bucket = ( unit->sortDepth >>
				MODELDRAW_DEPTH_BUCKET_SHIFT ) & MODELDRAW_BUCKET_MASK ;
			unit->sortNext = work->radixB[ bucket ] ;
			work->radixB[ bucket ] = unit ;
			unit = next ;
		}
	}

	memset( queue, 0, sizeof( *queue ) ) ;
}

void GS_DrawModelList( GS_RENDER_CONTEXT *ctx, u_int pass,
	GS_SKIN_DRAW_QUEUE *queue )
{
	MODELDRAW_MODEL_WORK	storage = { 0 }, *work = &storage ;
	GS_QWORD		*payloadEnd ;
	AN_MODEL_UNIT		*unit, *drawUnit ;
	AN_MODEL		*model ;
	GS_MESH_ROW		*packet, *drawPacket, *nextPacket ;
	DG_TEXTURE_LIST		*texture ;
	GS_QWORD const		*extra ;
	int			i, size, extraCount ;

	work->inverse = ctx->invMatrix ;
	work->view = ctx->viewMatrix ;
	work->clipTest = ctx->clipTestMatrix ;
	work->fogState = 0 ;
	for( i = 0 ; i < 10 ; i++ ){
		work->vuProgram[ i ] = ( short )Vu1DrawPrim2_Func[ i ] ;
	}
	DG_WriteFogChangePacks( work->fogOff, 0 ) ;
	DG_WriteFogChangePacks( work->fogOn, ctx->clearColor ) ;

	GS_MEMORY_BARRIER() ;
	if( !DG_OpenDmaTaskBounded( DG_DMA_VIF1, NULL, 0, &payloadEnd ) ){
		memset( queue, 0, sizeof( *queue ) ) ;
		return ;
	}
	FlushCache( 0 ) ;
	GS_InitPacketOutput( &work->output, DG_CurrentDmaAddr, payloadEnd ) ;
	size = DG_WriteObjsPacketInit_MakeShadow(
		&work->packet[ 0 ].q, ctx, pass ) ;
	GS_WritePacketOutput( &work->output, work->packet, size ) ;

	if( ctx->layer < 4 ){
		for( i = 0 ; i < DG_MaxTextures ; i++ ){
			texture = DG_TextureList[ i ] ;
			if( texture->header->compress_flag & TRI_FLAG_TRANS ){
				if( !GS_TextureChangePacketFits( texture,
					sizeof( work->packet ) / sizeof( work->packet[ 0 ] ) ) ){
					work->output.failed = 1 ;
					break ;
				}
				size = DG_WriteTextureChangePacks2(
					work->packet, texture, pass ) ;
				GS_WritePacketOutput( &work->output, work->packet, size ) ;
			}
		}
	}

	ModelDrawSortByDepth( work, queue ) ;
	for( i = MODELDRAW_DEPTH_BUCKETS - 1 ; i >= 0 ; i-- ){
		unit = work->radixB[ i ] ;
		packet = DG_Prim2OT[ i ] ;
		while( unit || packet ){
			if( unit && ( packet == 0 ||
				packet->sortZ < ( int )unit->sortDepth ) ){
				drawUnit = unit ;
				unit = drawUnit->sortNext ;
				model = drawUnit->ownerModel ;
				work->modelMatrix = model->local ;
				ModelDrawTransformNormal( &work->modelMatrix.row[ 3 ],
					&model->local, &drawUnit->source.mdl->normalScale ) ;

				if( ( drawUnit->mdlFlags & MODELDRAW_UNIT_SKIP ) == 0 ){
					GS_BuildModelTexPacket( work, model ) ;
					if( work->fogState != 0 ){
						GS_WritePacketOutput( &work->output,
							work->fogOn, 3 ) ;
						work->fogState = 0 ;
					}
					GS_BuildModelGeomPacket( work, drawUnit, 1 ) ;
				}
			}else{
				drawPacket = packet ;
				packet = drawPacket->sortNext ;
				while( drawPacket ){
					nextPacket = drawPacket->next ;
					extra = 0 ;
					extraCount = 0 ;
					if( drawPacket->flags & MODELDRAW_PRIM_FOG_OFF ){
						if( work->fogState == 0 ){
							work->fogState = 1 ;
							extra = &work->fogOff[ 0 ].q ;
							extraCount = 3 ;
						}
					}else if( work->fogState != 0 ){
						work->fogState = 0 ;
						extra = &work->fogOn[ 0 ].q ;
						extraCount = 3 ;
					}
					size = DG_WritePrimPacks( drawPacket, work->packet,
						pass, extra, extraCount ) ;
					GS_WritePacketOutput( &work->output, work->packet, size ) ;
					drawPacket = nextPacket ;
				}
			}
		}
	}

	size = DG_WriteObjsPacketEnd( work->packet ) ;
	GS_WritePacketOutput( &work->output, work->packet, size ) ;
	DG_CurrentDmaAddr = work->output.current ;
	DG_CloseDmaTaskBounded( work->output.failed ) ;
}
