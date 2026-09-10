#include "mgs_type.h"
#include "libdg.h"
#include "native_dma_bridge.h"
#include <string.h>
#include "pc_memory.h"

#define GS_BORDER_PACKET_QWC		9
#define GS_BORDER_GIF_NLOOP		6
#define GS_BORDER_CENTER		2048u

typedef struct _GS_BORDER_PACKET {
	DG_DMATAG	call ;
	DG_DMATAG	direct ;
	DG_GIFTAG	giftag ;
	DG_GSREG	test ;
	DG_GSREG	prim ;
	DG_GSREG	rgbaq ;
	DG_GSREG	xyz0 ;
	DG_GSREG	xyz1 ;
	DG_GSREG	restoreTest ;
} GS_BORDER_PACKET ;

typedef char GS_BORDER_PACKET_size_check[
	sizeof( GS_BORDER_PACKET ) == GS_BORDER_PACKET_QWC * sizeof( GS_QWORD ) ? 1 : -1 ] ;

static u_int BorderToGsFixed( u_int value )
{
	return ( u_int )value << 4 ;
}

void GS_BuildBorderPacket( GS_RENDER_CONTEXT *ctx, int pass )
{
	GS_BORDER_PACKET	storage = { 0 }, *packet = &storage ;
	GS_QWORD		*payloadEnd ;
	int			halfWidth ;
	int			halfHeight ;
	int			failed ;

	if( ctx == NULL || pass < 0 || pass >= 2 ) return ;
	if( !DG_OpenDmaTaskBounded( DG_DMA_VIF1, NULL, 0, &payloadEnd ) ) return ;
	if( payloadEnd - DG_CurrentDmaAddr < GS_BORDER_PACKET_QWC ){
		DG_CloseDmaTaskBounded( 1 ) ;
		return ;
	}
	FlushCache( 0 ) ;

	packet->call.qwcTag = GS_DMA_TAG( GS_DMA_ID_CALL, 0 ) ;
	packet->call.addr = GS_NativeDmaAddress( ctx->packet[ pass ] ) ;
	packet->call.vif[ 0 ] = SCE_VIF1_SET_FLUSHE( 0 ) ;
	packet->call.vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;

	packet->direct.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 7 ) ;
	packet->direct.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->direct.vif[ 1 ] = SCE_VIF1_SET_DIRECT( 7, 0 ) ;
	packet->giftag.tag = SCE_GIF_SET_TAG( GS_BORDER_GIF_NLOOP, 1, 0, 0,
							 SCE_GIF_PACKED, 1 ) ;
	packet->giftag.regs = GS_GIF_REG_AD ;

	packet->prim.data = SCE_GS_SET_PRIM( SCE_GS_PRIM_SPRITE,
						 0, 0, 0, 0, 0, 0, 0, 0 ) ;
	packet->prim.reg = GS_GIF_REG_PRIM ;
	packet->rgbaq.data = ctx->borderColor ;
	packet->rgbaq.reg = GS_GIF_REG_RGBAQ ;

	halfWidth = ctx->width / 2 ;
	halfHeight = ctx->height / 2 ;
	packet->xyz0.data = SCE_GS_SET_XYZ2(
		BorderToGsFixed( GS_BORDER_CENTER - ( u_int )halfWidth ),
		BorderToGsFixed( GS_BORDER_CENTER - ( u_int )halfHeight ), 0 ) ;
	packet->xyz0.reg = GS_GIF_REG_XYZF2 ;
	packet->xyz1.data = SCE_GS_SET_XYZ2(
		BorderToGsFixed( GS_BORDER_CENTER + ( u_int )halfWidth ),
		BorderToGsFixed( GS_BORDER_CENTER + ( u_int )halfHeight ), 0 ) ;
	packet->xyz1.reg = GS_GIF_REG_XYZF2 ;
	packet->restoreTest.data = SCE_GS_SET_TEST( 1, 5, 64, 1, 0, 0, 1, 2 ) ;
	packet->restoreTest.reg = GS_REG_TEST_1 ;

	switch( ctx->flags & 6 ){
	case 2:
		packet->test.data = SCE_GS_SET_TEST( 1, 0, 0, 1, 0, 0, 1, 1 ) ;
		break ;
	case 4:
		packet->test.data = SCE_GS_SET_TEST( 1, 0, 0, 2, 0, 0, 1, 1 ) ;
		break ;
	case 6:
		packet->test.data = SCE_GS_SET_TEST( 0, 1, 0, 0, 0, 0, 1, 1 ) ;
		break ;
	default:
		packet->test.data = SCE_GS_SET_TEST( 0, 1, 0, 0, 0, 0, 1, 1 ) ;
		packet->xyz0.data = packet->xyz1.data ;
		break ;
	}
	packet->test.reg = GS_REG_TEST_1 ;

	failed = !GS_NativeRenderQueueClearViewport( ctx->borderColor, ctx->flags & 6 ) ;

	if( !GS_NativeRenderQueueFrameInit( packet->restoreTest.data,
		ctx->drawEnv.tex1.data, ctx->drawEnv.zbuf.data, ctx->drawColor ) ) failed = 1 ;

	memcpy( DG_CurrentDmaAddr, packet, sizeof( *packet ) ) ;
	DG_CurrentDmaAddr += GS_BORDER_PACKET_QWC ;
	DG_CloseDmaTaskBounded( failed ) ;
}
