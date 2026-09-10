#include "mgs_type.h"
#include "libdg.h"
#include "../../game/camera.h"

#include "native_dma_bridge.h"
#include <string.h>
#define RENDERCTX_DMA_PRODUCER( _producer ) \
	GS_NativeRenderSetDmaProducer( (_producer) )

#define GS_UNCACHED_BIT			0x20000000u
#define GS_HALF_COLOR_MASK		0xff7f7f7fu
#define GS_DEFAULT_RENDER_MASK	0x000f1fffu
#define GS_ALL_GROUPS			0x7fffffff
#define GS_CONTEXT_DEFAULT_FLAGS	7
#define GS_CONTEXT_ACTIVE		0x00000001u
#define GS_CONTEXT_STREAM_TEXTURES	0x01000000u
#define DG_DISPLAY_HALF_COLOR		0x00000001u

#define GS_UNCACHED_POINTER( a )	( ( void * )(a) )

u_int DG_CurrentGroupID;
static FVECTOR const GS_ModelViewFrom = { 0.0f, 0.0f, 0.0f, 1.0f } ;
static FVECTOR const GS_ModelViewTo = { 0.0f, 0.0f, 1.0f, 1.0f } ;

void GS_UpdateModelList( int pass )
{
	GS_RENDER_CONTEXT	*ctx ;
	DG_DRAWENV			*env ;
	u_int				mask ;
	int					packetSize ;

	ctx = GS_ActiveRenderContexts ;
	while( ctx ){
		if( ctx->flags & GS_CONTEXT_ACTIVE ){
			GS_SKIN_DRAW_QUEUE skinQueue = { 0 } ;

			CAM_BuildFrustum( ctx->projectionScale, ctx, &ctx->viewMatrix ) ;
			ctx->drawColor = ctx->clearColor ;
			if( DG_DisplayStatus & DG_DISPLAY_HALF_COLOR ){
				ctx->drawColor = ( ctx->clearColor >> 1 ) & GS_HALF_COLOR_MASK ;
			}
			GS_NativeRenderQueueViewport( ctx->rectX0, ctx->rectY0,
				ctx->width, ctx->height ) ;

			DG_CurrentGroupID = ctx->groupMask ;
			ctx->packet[ pass ] = DG_CurrentDmaAddr ;

			env = &ctx->drawEnv ;
			GS_BuildDrawEnv( env, ctx, pass ) ;
			packetSize = DG_PackDrawEnv(
				( GS_QWORD * )GS_UNCACHED_POINTER( DG_CurrentDmaAddr ), env, 1 ) ;
			DG_CurrentDmaAddr += packetSize ;
			GS_BuildBorderPacket( ctx, pass ) ;

			mask = ctx->renderMask ;
			if( mask & GS_DRAW_CULL ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_SCREEN ) ;
				DG_ScreenChanl( ctx, pass ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_DMAPACK_FIRST ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_DMAPACK_FIRST ) ;
				DG_DmapackChanl( ctx, pass, 0 ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_SKIN_SLOT0 ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_SKIN_SLOT0 ) ;
				AN_DrawSkinSlot0( ctx, pass, &skinQueue ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_LIST_B ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_LIST_B ) ;
				GS_DrawListB( ctx, pass ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_SKIN_SLOT1 ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_SKIN_SLOT1 ) ;
				AN_DrawSkinSlot1( ctx, pass, &skinQueue ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_LIST_A ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_LIST_A ) ;
				GS_DrawListA( ctx, pass ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_LIST_D ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_LIST_D ) ;
				GS_DrawListD( ctx, pass ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_SKIN_SLOT2 ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_SKIN_SLOT2 ) ;
				AN_DrawSkinSlot2( ctx, pass, &skinQueue ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_LIST_C ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_LIST_C ) ;
				GS_DrawListC( ctx, pass ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_STATIC ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_STATIC ) ;
				GS_DrawStaticObjects( ctx, pass ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_OBJECT_LIST ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_OBJECT_LIST ) ;
				DG_PatchChanl( ctx, pass ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_SKINNED_PASS ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_SKINNED_PASS ) ;
				GS_DrawSkinnedPass( ctx, pass ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_BATCHED_MODELS ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_BATCHED_MODELS ) ;
				GS_RenderModelList( ctx, pass ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_MODEL_PARTS ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_MODEL_PARTS ) ;
				DG_Prim2Chanl( ctx, pass ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_DMAPACK_NORMAL ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_DMAPACK_NORMAL ) ;
				DG_DmapackChanl( ctx, pass, 1 ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_MODEL_LIST ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_MODEL_LIST ) ;
				GS_DrawModelList( ctx, pass, &skinQueue ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_DMAPACK_AFTER ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_DMAPACK_AFTER ) ;
				DG_DmapackChanl( ctx, pass, 2 ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_SKINNED_OBJECTS ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_SKINNED_OBJECTS ) ;
				GS_DrawSkinnedObjects( ctx, pass ) ;
				mask = ctx->renderMask ;
			}
			if( mask & GS_DRAW_DMAPACK_LAST ){
				RENDERCTX_DMA_PRODUCER( GS_NATIVE_DMA_PRODUCER_DMAPACK_LAST ) ;
				DG_DmapackChanl( ctx, pass, 3 ) ;
			}
			if( ctx->flags & GS_CONTEXT_STREAM_TEXTURES ){
				TEX_ConvertAndStream( ctx, pass ) ;
			}
		}

		ctx = ctx->next ;
	}
}

GS_RENDER_CONTEXT *GS_CreateModelInstance( int x0, int y0, int x1, int y1,
									   int index, int sceneId, int layer, int renderMask )
{
	GS_RENDER_CONTEXT	*ctx ;
	FMATRIX				viewBasis ;

	ctx = ( GS_RENDER_CONTEXT * )MEM_Alloc( sizeof( GS_RENDER_CONTEXT ), 2, 0x10 ) ;
	if( ctx ){
		memset( ctx, 0, sizeof( GS_RENDER_CONTEXT ) ) ;
		CAM_InitProjection( ctx ) ;
		CAM_SetViewport( ctx, x0, y0, x1, y1 ) ;

		ctx->index = index ;
		ctx->groupMask = GS_ALL_GROUPS ;
		GS_BuildDrawEnv( &ctx->drawEnv, ctx, 0 ) ;
		ctx->layer = layer ;
		ctx->scene = CAM_FindById( sceneId ) ;
		ctx->renderMask = renderMask == -1 ? GS_DEFAULT_RENDER_MASK : ( u_int )renderMask ;
		ctx->flags = GS_CONTEXT_DEFAULT_FLAGS ;

		DG_MakeCameraMatrix( &viewBasis, &GS_ModelViewFrom, &GS_ModelViewTo ) ;
		CAM_BuildFrustum( ctx->projectionScale, ctx, &viewBasis ) ;
	}

	return ctx ;
}

void GS_FreeModelInstance( GS_RENDER_CONTEXT *ctx )
{
	MEM_Free( ctx ) ;
}

void GS_InsertModelSorted( GS_RENDER_CONTEXT *ctx )
{
	GS_RENDER_CONTEXT	*current ;
	GS_RENDER_CONTEXT	*previous ;

	previous = 0 ;
	current = GS_ActiveRenderContexts ;
	while( current && current->index <= ctx->index ){
		previous = current ;
		current = current->next ;
	}

	if( previous ){
		previous->next = ctx ;
	}else{
		GS_ActiveRenderContexts = ctx ;
	}
	ctx->next = current ;
}

void GS_RemoveModelSorted( GS_RENDER_CONTEXT *ctx )
{
	GS_RENDER_CONTEXT	*current ;
	GS_RENDER_CONTEXT	*previous ;

	previous = NULL ;
	current = GS_ActiveRenderContexts ;
	while( current != ctx ){
		previous = current ;
		current = current->next ;
	}

	if( previous == NULL ){
		GS_ActiveRenderContexts = current->next ;
	}else{
		previous->next = current->next ;
	}
}

void GS_AddCurrentGroup( GS_RENDER_CONTEXT *ctx, u_int groups )
{
	ctx->groupMask |= groups ;
}

void GS_DeleteCurrentGroup( GS_RENDER_CONTEXT *ctx, u_int groups )
{
	ctx->groupMask &= ~groups ;
}

FMATRIX *GS_GetViewMatrix( GS_RENDER_CONTEXT *ctx )
{
	return &ctx->viewMatrix ;
}

FMATRIX *GS_GetInvMatrix( GS_RENDER_CONTEXT *ctx )
{
	return &ctx->invMatrix ;
}

FMATRIX *GS_GetNearProjMatrix( GS_RENDER_CONTEXT *ctx )
{
	return &ctx->nearProjMatrix ;
}

FMATRIX *GS_GetClipTestMatrix( GS_RENDER_CONTEXT *ctx )
{
	return &ctx->clipTestMatrix ;
}

void GS_SetModelFields( GS_RENDER_CONTEXT *ctx, u_int clearColor,
						float modelFieldA, float modelFieldB )
{
	ctx->modelFieldB = modelFieldB ;
	ctx->clearColor = clearColor ;
	ctx->modelFieldA = modelFieldA ;
}

void GS_SetModelFogRange( GS_RENDER_CONTEXT *ctx, float nearValue, float farValue )
{
	union {
		float	value ;
		u_int	bits ;
	} fog ;

	ctx->farClipDistance = ( 1.0f - nearValue ) * 255.0f ;
	fog.value = ( 1.0f - farValue ) * 255.0f ;
	ctx->farClipFlag = fog.bits ;
}

void GS_SetModelExtra( GS_RENDER_CONTEXT *ctx, u_int value )
{
	ctx->borderColor = value ;
}

void GS_SubmitPackedQuad( void *loadPacket, int destBase, int destWidth, int psm,
						  int x, int y, int width, int height, void *source )
{
	u_int	xw ;
	u_int	yh ;

	xw = ( u_int )width | ( ( u_int )x << 16 ) ;
	yh = ( u_int )height | ( ( u_int )y << 16 ) ;
	DG_MakeLoadImagePacket( loadPacket, psm, xw, yh,
		destBase, destWidth, source ) ;
}
