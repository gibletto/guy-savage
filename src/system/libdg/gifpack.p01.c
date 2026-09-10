#include "mgs_type.h"
#include "libdg.h"

#define GS_SIGN_EXTEND_WORD( _value ) \
	( ( (u_int)(_value) & 0x80000000u ) ? \
		( (long64)(u_int)(_value) - 0x100000000LL ) : \
		(long64)(u_int)(_value) )
#define GS_WORD_SLL4( _value ) \
	GS_SIGN_EXTEND_WORD( (u_int)(_value) << 4 )
#define GS_WORD_ADDU( _left, _right ) \
	GS_SIGN_EXTEND_WORD( (u_int)(_left) + (u_int)(_right) )

#define GS_CONVERT_TEX0 \
	SCE_GS_SET_TEX0( DG_Clock << 12, 8, SCE_GS_PSMCT32, 9, 9, 1, 0, \
		0, SCE_GS_PSMCT32, 0, 0, 0 )
#define GS_CONVERT_TEST \
	SCE_GS_SET_TEST( 1, 0, 0, 1, 0, 0, 1, 1 )
#define GS_CONVERT_PRIM \
	SCE_GS_SET_PRIM( SCE_GS_PRIM_SPRITE, 0, 1, 0, 0, 0, 1, 1, 0 )
#define GS_DITHER_MATRIX		0x4253061753421706ULL

typedef struct _GS_SPRITE_BATCH_DATA {
	GS_GIFTAG	giftag ;
	GS_GSREG	regs[ 14 ] ;
} GS_SPRITE_BATCH_DATA ;

typedef struct _GS_IMAGE_XFER_PACKET {
	GS_DMATAG	dmatag ;
	GS_GIFTAG	giftag ;
	GS_GSREG	bitbltbuf ;
	GS_GSREG	trxpos ;
	GS_GSREG	trxreg ;
} GS_IMAGE_XFER_PACKET ;

typedef char GS_SPRITE_BATCH_DATA_size_check[
	sizeof( GS_SPRITE_BATCH_DATA ) == 0xf0 ? 1 : -1 ] ;
typedef char GS_IMAGE_XFER_PACKET_size_check[
	sizeof( GS_IMAGE_XFER_PACKET ) == 0x50 ? 1 : -1 ] ;

static int		GS_PacketDataCount ;
static u_int		GS_PacketDmaTag ;
static GS_QWORD		*GS_PacketBase ;

DECL_ALIGN16 static GS_SPRITE_BATCH_DATA GS_SpriteBatchData ALIGN16 = {
	{
		SCE_GIF_SET_TAG( 14, 1, 0, 0, GS_GIF_FLG_PACKED, 1 ),
		GS_GIF_REG_AD
	},
	{
		{ 0, GS_REG_TEXFLUSH },
		{ SCE_GS_SET_FRAME( 0x140, 8, SCE_GS_PSMCT32, 0 ), GS_REG_FRAME_1 },
		{ SCE_GS_SET_SCISSOR( 0, 255, 0, 255 ), GS_REG_SCISSOR_1 },
		{ SCE_GS_SET_XYOFFSET( 0x7800, 0x7800 ), GS_REG_XYOFFSET_1 },
		{ SCE_GS_SET_TEX0( 0x2880, 8, SCE_GS_PSMCT32, 8, 8, 1, 0,
			0, SCE_GS_PSMCT32, 0, 0, 0 ), GS_GIF_REG_TEX0_1 },
		{ SCE_GS_SET_CLAMP( 1, 1, 0, 0, 0, 0 ), GS_GIF_REG_CLAMP_1 },
		{ GS_CONVERT_TEST, GS_REG_TEST_1 },
		{ SCE_GS_SET_PRIM( SCE_GS_PRIM_SPRITE, 0, 1, 0, 0, 0, 1, 0, 0 ),
			GS_GIF_REG_PRIM },
		{ SCE_GS_SET_RGBAQ( 0x80, 0x80, 0x80, 0x80, 0 ), GS_GIF_REG_RGBAQ },
		{ SCE_GS_SET_UV( 0x10, 0x10 ), GS_GIF_REG_UV },
		{ SCE_GS_SET_XYZ2( 0x7800, 0x7800, 0 ), GS_GIF_REG_XYZ2 },
		{ SCE_GS_SET_UV( 0x1010, 0x1010 ), GS_GIF_REG_UV },
		{ SCE_GS_SET_XYZ2( 0x8800, 0x8800, 0 ), GS_GIF_REG_XYZ2 },
		{ 0, GS_REG_TEXFLUSH }
	}
} ;

void GS_BeginPacket( GS_QWORD *base, u_int flags )
{
	GS_PacketDmaTag = flags ;
	GS_PacketBase = base ;
	GS_PacketDataCount = 0 ;
}

GS_QWORD *GS_EndPacket( void )
{
	GS_DMATAG	*dmatag ;
	GS_GIFTAG	*giftag ;
	int		qwc ;

	giftag = ( GS_GIFTAG * )( GS_PacketBase + 1 ) ;
	giftag->tag = SCE_GIF_SET_TAG( GS_PacketDataCount, 1, 0, 0,
		GS_GIF_FLG_PACKED, 1 ) ;
	giftag->regs = GS_GIF_REG_AD ;

	qwc = GS_PacketDataCount + 1 ;
	dmatag = ( GS_DMATAG * )GS_PacketBase ;
	dmatag->qwcTag = GS_DMA_ID_CNT | (u_int)qwc ;
	dmatag->vif[ 0 ] = SCE_VIF1_SET_FLUSHE( 0 ) ;
	dmatag->vif[ 1 ] = SCE_VIF1_SET_DIRECT( qwc, 0 ) ;

	return ( GS_PacketBase + GS_PacketDataCount + 2 ) ;
}

void GS_AddPacketData( u_long64 reg, u_long64 value )
{
	GS_GSREG	*gsreg ;

	gsreg = ( GS_GSREG * )( GS_PacketBase + GS_PacketDataCount + 2 ) ;
	gsreg->reg = reg ;
	gsreg->data = value ;
	GS_PacketDataCount++ ;
}

GS_QWORD *GS_BuildSpriteBatchHeader( GS_QWORD *packet )
{
	GS_DMATAG	*tag ;

	tag = ( GS_DMATAG * )packet ;
	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, 15 ) ;
	tag->addr = GS_NativeDmaAddress( &GS_SpriteBatchData ) ;
	tag->vif[ 0 ] = SCE_VIF1_SET_FLUSHE( 0 ) ;
	tag->vif[ 1 ] = SCE_VIF1_SET_DIRECT( 15, 0 ) ;
	return ( packet + 1 ) ;
}

GS_QWORD *GS_DrawFilterQuad( GS_QWORD *base,
	GS_RENDER_CONTEXT const *ctx )
{
	GS_BeginPacket( base, GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ) ;
	GS_AddPacketData( GS_REG_FRAME_2,
		SCE_GS_SET_FRAME( 0x170, 4, SCE_GS_PSMCT16, 0 ) ) ;
	GS_AddPacketData( GS_REG_SCISSOR_2,
		SCE_GS_SET_SCISSOR( 0, 255, 0, 255 ) ) ;
	GS_AddPacketData( GS_REG_XYOFFSET_2, SCE_GS_SET_XYOFFSET( 0, 0 ) ) ;
	GS_AddPacketData( GS_GIF_REG_TEX0_2, GS_CONVERT_TEX0 ) ;
	GS_AddPacketData( GS_REG_TEX1_2,
		SCE_GS_SET_TEX1( 1, 0, SCE_GS_LINEAR, SCE_GS_LINEAR, 0, 0, 0 ) ) ;
	GS_AddPacketData( GS_GIF_REG_CLAMP_2,
		SCE_GS_SET_CLAMP( 1, 1, 0, 0, 0, 0 ) ) ;
	GS_AddPacketData( GS_REG_TEST_2, GS_CONVERT_TEST ) ;
	GS_AddPacketData( GS_REG_TEXFLUSH, 0 ) ;
	GS_AddPacketData( GS_GIF_REG_PRIM, GS_CONVERT_PRIM ) ;
	GS_AddPacketData( GS_GIF_REG_RGBAQ,
		SCE_GS_SET_RGBAQ( 0x80, 0x80, 0x80, 0x80, 0 ) ) ;
	GS_AddPacketData( GS_REG_DTHE, 1 ) ;
	GS_AddPacketData( GS_REG_DIMX, GS_DITHER_MATRIX ) ;
	GS_AddPacketData( GS_GIF_REG_UV,
		SCE_GS_SET_UV( GS_WORD_SLL4( ctx->rectX0 ),
			GS_WORD_SLL4( ctx->rectY0 ) ) ) ;
	GS_AddPacketData( GS_GIF_REG_XYZ2, SCE_GS_SET_XYZ2( 0, 0, 0 ) ) ;
	GS_AddPacketData( GS_GIF_REG_UV,
		SCE_GS_SET_UV( GS_WORD_SLL4( ctx->rectX1 ),
			GS_WORD_SLL4( ctx->rectY1 ) ) ) ;
	GS_AddPacketData( GS_GIF_REG_XYZ2,
		SCE_GS_SET_XYZ2( 0x1000, 0x1000, 0 ) ) ;
	GS_AddPacketData( GS_REG_DTHE, 0 ) ;
	return GS_EndPacket() ;
}

#define GS_DRAW_QUAD_BODY( _size, _fbw, _psm, _dthe, _uv_bias ) \
	GS_BeginPacket( base, GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ) ; \
	GS_AddPacketData( GS_REG_FRAME_2, \
		SCE_GS_SET_FRAME( 0x100, (_fbw), (_psm), 0 ) ) ; \
	GS_AddPacketData( GS_REG_SCISSOR_2, \
		SCE_GS_SET_SCISSOR( 0, (_size) - 1, 0, (_size) - 1 ) ) ; \
	GS_AddPacketData( GS_REG_XYOFFSET_2, SCE_GS_SET_XYOFFSET( 0, 0 ) ) ; \
	GS_AddPacketData( GS_GIF_REG_TEX0_2, GS_CONVERT_TEX0 ) ; \
	GS_AddPacketData( GS_REG_TEX1_2, \
		SCE_GS_SET_TEX1( 1, 0, SCE_GS_LINEAR, SCE_GS_LINEAR, 0, 0, 0 ) ) ; \
	GS_AddPacketData( GS_GIF_REG_CLAMP_2, \
		SCE_GS_SET_CLAMP( 1, 1, 0, 0, 0, 0 ) ) ; \
	GS_AddPacketData( GS_REG_TEST_2, GS_CONVERT_TEST ) ; \
	GS_AddPacketData( GS_REG_TEXFLUSH, 0 ) ; \
	GS_AddPacketData( GS_GIF_REG_PRIM, GS_CONVERT_PRIM ) ; \
	GS_AddPacketData( GS_GIF_REG_RGBAQ, \
		SCE_GS_SET_RGBAQ( 0x80, 0x80, 0x80, 0x80, 0 ) ) ; \
	GS_AddPacketData( GS_REG_DTHE, (_dthe) ) ; \
	GS_AddPacketData( GS_REG_DIMX, GS_DITHER_MATRIX ) ; \
	GS_AddPacketData( GS_GIF_REG_UV, \
		SCE_GS_SET_UV( GS_WORD_ADDU( u, (_uv_bias) ), \
			GS_WORD_ADDU( v, (_uv_bias) ) ) ) ; \
	GS_AddPacketData( GS_GIF_REG_XYZ2, SCE_GS_SET_XYZ2( x, y, 0 ) ) ; \
	GS_AddPacketData( GS_GIF_REG_UV, \
		SCE_GS_SET_UV( GS_WORD_ADDU( GS_WORD_ADDU( u, uWidth ), (_uv_bias) ), \
			GS_WORD_ADDU( GS_WORD_ADDU( v, vHeight ), (_uv_bias) ) ) ) ; \
	GS_AddPacketData( GS_GIF_REG_XYZ2, \
		SCE_GS_SET_XYZ2( GS_WORD_ADDU( x, width ), \
			GS_WORD_ADDU( y, height ), 0 ) ) ; \
	GS_AddPacketData( GS_REG_DTHE, 0 ) ; \
	return GS_EndPacket()

GS_QWORD *GS_DrawQuad512( GS_QWORD *base, int x, int y, int width,
	int height, int u, int v, int uWidth, int vHeight )
{
	GS_DRAW_QUAD_BODY( 512, 8, SCE_GS_PSMCT32, 0, 8 ) ;
}

GS_QWORD *GS_DrawQuad512Dither( GS_QWORD *base, int x, int y, int width,
	int height, int u, int v, int uWidth, int vHeight )
{
	GS_DRAW_QUAD_BODY( 512, 8, SCE_GS_PSMCT16, 1, 8 ) ;
}

GS_QWORD *GS_DrawQuad256( GS_QWORD *base, int x, int y, int width,
	int height, int u, int v, int uWidth, int vHeight )
{
	GS_DRAW_QUAD_BODY( 256, 4, SCE_GS_PSMCT32, 0, 16 ) ;
}

GS_QWORD *GS_DrawQuad256Dither( GS_QWORD *base, int x, int y, int width,
	int height, int u, int v, int uWidth, int vHeight )
{
	GS_DRAW_QUAD_BODY( 256, 4, SCE_GS_PSMCT16, 1, 16 ) ;
}

GS_QWORD *GS_DrawQuad128( GS_QWORD *base, int x, int y, int width,
	int height, int u, int v, int uWidth, int vHeight )
{
	GS_DRAW_QUAD_BODY( 128, 2, SCE_GS_PSMCT32, 0, 32 ) ;
}

GS_QWORD *GS_DrawQuad128Dither( GS_QWORD *base, int x, int y, int width,
	int height, int u, int v, int uWidth, int vHeight )
{
	GS_DRAW_QUAD_BODY( 128, 2, SCE_GS_PSMCT16, 1, 32 ) ;
}

#undef GS_DRAW_QUAD_BODY

GS_QWORD *GS_BuildImageXferTag( GS_QWORD *packet, int srcAddr,
	int srcWidth, int srcPsm, int srcX, int srcY, int width,
	int height, int direction )
{
	GS_IMAGE_XFER_PACKET	*xfer ;

	xfer = ( GS_IMAGE_XFER_PACKET * )packet ;
	xfer->dmatag.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
	xfer->dmatag.addr = 0 ;
	xfer->dmatag.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	xfer->dmatag.vif[ 1 ] = SCE_VIF1_SET_DIRECT( 4, 0 ) ;
	xfer->giftag.tag = SCE_GIF_SET_TAG( 3, 1, 0, 0, GS_GIF_FLG_PACKED, 1 ) ;
	xfer->giftag.regs = GS_GIF_REG_AD ;
	xfer->bitbltbuf.data = SCE_GS_SET_BITBLTBUF(
		srcAddr / 64, srcWidth / 64, srcPsm, 0, 0, 0 ) ;
	xfer->bitbltbuf.reg = GS_REG_BITBLTBUF ;
	xfer->trxpos.data = SCE_GS_SET_TRXPOS( srcX, srcY, 0, 0, direction ) ;
	xfer->trxpos.reg = GS_REG_TRXPOS ;
	xfer->trxreg.data = SCE_GS_SET_TRXREG( width, height ) ;
	xfer->trxreg.reg = GS_REG_TRXREG ;
	return ( packet + 5 ) ;
}
