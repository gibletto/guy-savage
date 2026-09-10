#include "effect_palette.h"
#include "pc_startup.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libgcl/libgcl.h"

#include <string.h>

#include "native_dma_bridge.h"

#define MGS00_EFFECT_PALETTE_FILE_TYPE	0x14000000

#define MGS00_EFFECT_DRAW_Z_MAX		0xfff00000U
#define MGS00_EFFECT_BUFFER_WIDTH	512
#define MGS00_EFFECT_BUFFER_PAGE( _page )	( ( _page ) * 0x40000 )

#define MGS00_EFFECT_CLUT_SIZE		256
#define MGS00_EFFECT_PACKET_COUNT	2
#define MGS00_EFFECT_PACKET_ALLOC_SIZE	( MGS00_EFFECT_PACKET_SIZE * 2 )
#define MGS00_EFFECT_QWC( _packet )	( sizeof( _packet ) / 16 )
#define MGS00_EFFECT_VU_VERTEX_REGS	0x5353
#define MGS00_EFFECT_FRAME_DELTA_FLAG	0x40000000
#define MGS00_EFFECT_WORD_MASK		0xffffffffU

#define MGS00_EFFECT_DMAPACK_FLAGS	( DG_DMAPACK_NORMAL | \
	DG_DMAPACK_INVISIBLE1 | DG_DMAPACK_INVISIBLE2 | \
	DG_DMAPACK_INVISIBLE3 )

#define MGS00_EFFECT_ACTOR_KIND		7
#define MGS00_EFFECT_ACTOR_PRIORITY	0x80
#define MGS00_EFFECT_PHASE		3
#define MGS00_EFFECT_PRIORITY		0x80

#define MGS00_EFFECT_GS_SET_TEXA( _ta0, _aem, _ta1 ) \
	( ( u_long64 )( _ta0 ) | ( ( u_long64 )( _aem ) << 15 ) | \
	  ( ( u_long64 )( _ta1 ) << 32 ) )


static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;

static ACT_VTABLE const EffectPaletteVtable = {
	.destroy = Die,
	.update = Act
} ;

static DECL_ALIGN16 u_char GreenPalette[ MGS00_EFFECT_CLUT_SIZE ][ 3 ] ALIGN16 ;
static DECL_ALIGN16 u_char EffectPalette[ MGS00_EFFECT_CLUT_SIZE ][ 3 ] ALIGN16 ;
static DG_DMATAG const PaletteUploadSlot = {
	DMATAG_SET_QWC( DMATAG_ID_CNT, 0 ), 0, { 0, 0 }
} ;

void MGS00_ResetEffectPalettes( void )
{
	memset( GreenPalette, 0, sizeof( GreenPalette ) ) ;
	memset( EffectPalette, 0, sizeof( EffectPalette ) ) ;
}


static int NativeMonoScnCallback( void *parameter )
{
	u_char ( *effectClut )[ 3 ] ;
	GS_NATIVE_POSTFX_MONO packet ;
	u_int i ;

	/* Nightmare is this tone pass alone; the screen filter stays live. */
	if( !GS_NightmareEnabled() ) return 1 ;
	effectClut = ( u_char ( * )[ 3 ] )parameter ;
	if( effectClut == NULL ) return 0 ;
	packet.color_weighting[ 0 ] = 0x26 / 128.0f ;
	packet.color_weighting[ 1 ] = 0x4b / 128.0f ;
	packet.color_weighting[ 2 ] = 0x0e / 128.0f ;
	packet.color_weighting[ 3 ] = 0.0f ;
	packet.mono_type = GS_NATIVE_MONO_SCENE ;
	for( i = 0 ; i < MGS00_EFFECT_CLUT_SIZE ; i++ ){
		packet.palette[ i ] = ( u_int )effectClut[ i ][ 0 ] |
			( ( u_int )effectClut[ i ][ 1 ] << 8 ) |
			( ( u_int )effectClut[ i ][ 2 ] << 16 ) | 0x80000000U ;
	}
	return GS_NativeRenderQueuePostFxMono( &packet ) ;
}

static void SetGifPacket( DG_GIFTAG *giftag, int num )
{
	giftag->tag = SCE_GIF_SET_TAG( num, 1, 0, 0,
		GS_GIF_FLG_PACKED, 1 ) ;
	giftag->regs = GS_GIF_REG_AD ;
}

static void SetGSREG( DG_GSREG *reg, int regNum,
	u_long64 data )
{
	reg->reg = regNum ;
	reg->data = data ;
}

static void InitVu1SetupPacket( MGS00_EFFECT_VU1_SETUP_PACKET *packet,
	int which )
{
	int j ;
	int x ;
	int y ;
	int vuMemOffset ;
	union { int i ; float f ; } varMem0, varMem1 ;

	vuMemOffset = 0 ;
	packet->dmatag0.qwcTag = DMATAG_SET_QWC( DMATAG_ID_CNT,
		MGS00_EFFECT_QWC( packet->initData ) ) ;
	packet->dmatag0.vif[ 0 ] = SCE_VIF1_SET_FLUSHE( 0 ) ;
	packet->dmatag0.vif[ 1 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;

	packet->initData.vifcode0.vifcode[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->initData.vifcode0.vifcode[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->initData.vifcode0.vifcode[ 2 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->initData.vifcode0.vifcode[ 3 ] = SCE_VIF1_SET_UNPACK(
		vuMemOffset, MGS00_EFFECT_QWC( packet->initData.pack0 ),
		VIF_DATA128, 0 ) ;
	vuMemOffset += MGS00_EFFECT_QWC( packet->initData.pack0 ) ;

	SetGifPacket( &packet->initData.pack0.giftag0,
		MGS00_EFFECT_QWC( packet->initData.pack0.data0 ) ) ;
	SetGSREG( &packet->initData.pack0.data0.frame, GS_REG_FRAME_1,
		SCE_GS_SET_FRAME( MGS00_EFFECT_BUFFER_PAGE( which ) / 2048,
			MGS00_EFFECT_BUFFER_WIDTH / 64, SCE_GS_PSMCT32, 0 ) ) ;
	SetGSREG( &packet->initData.pack0.data0.tex0, GS_GIF_REG_TEX0_1,
		SCE_GS_SET_TEX0( MGS00_EFFECT_BUFFER_PAGE( 2 ) / 64,
			MGS00_EFFECT_DRAW_WIDTH * 2 / 64, SCE_GS_PSMT8,
			10, 10, 0, 1,
			( MGS00_EFFECT_BUFFER_PAGE( 3 ) + 256 ) / 64,
			1, SCE_GS_PSMCT32, 0, 1 ) ) ;
	SetGSREG( &packet->initData.pack0.data0.prim, GS_GIF_REG_PRIM,
		SCE_GS_SET_PRIM( SCE_GS_PRIM_SPRITE,
			0, 1, 0, 0, 0, 1, 0, 0 ) ) ;

	packet->initData.pack0.giftag1.tag = SCE_GIF_SET_TAG(
		MGS00_EFFECT_VU_SPRITE_COUNT, 1, 0, 0,
		GS_GIF_FLG_REGLIST, 4 ) ;
	packet->initData.pack0.giftag1.regs = MGS00_EFFECT_VU_VERTEX_REGS ;

	packet->initData.vifcode1.vifcode[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->initData.vifcode1.vifcode[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->initData.vifcode1.vifcode[ 2 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->initData.vifcode1.vifcode[ 3 ] = SCE_VIF1_SET_UNPACK(
		vuMemOffset, MGS00_EFFECT_QWC( packet->initData.pack1 ) & 0xff,
		VIF_DATA128, 0 ) ;
	vuMemOffset += MGS00_EFFECT_QWC( packet->initData.pack1 ) ;

	for( j = 0, y = 0 ; y < 32 ; y += 2 ){
		for( x = 0 ; x < 64 ; x += 8, j++ ){
			int u0 ;
			int v0 ;
			int u1 ;
			int v1 ;

			u0 = x * 2 + 8 ;
			if( y & 2 ) u0 -= 4 ;
			u1 = u0 + 8 ;
			v0 = y * 2 ;
			v1 = v0 + 2 ;
			packet->initData.pack1.sprt[ j ].uv0 =
				SCE_GS_SET_UV( u0 * 16 + 8, v0 * 16 + 8 ) ;
			packet->initData.pack1.sprt[ j ].uv1 =
				SCE_GS_SET_UV( u1 * 16 + 8, v1 * 16 + 8 ) ;
			packet->initData.pack1.sprt[ j ].xyz0 =
				SCE_GS_SET_XYZ2( x * 16, y * 16,
					MGS00_EFFECT_DRAW_Z_MAX ) ;
			packet->initData.pack1.sprt[ j ].xyz1 =
				SCE_GS_SET_XYZ2( ( x + 8 ) * 16, ( y + 2 ) * 16,
					MGS00_EFFECT_DRAW_Z_MAX ) ;
		}
	}

	packet->initData.vifcode2.vifcode[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->initData.vifcode2.vifcode[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->initData.vifcode2.vifcode[ 2 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->initData.vifcode2.vifcode[ 3 ] = SCE_VIF1_SET_UNPACK(
		vuMemOffset, MGS00_EFFECT_QWC( packet->initData.pack2 ),
		VIF_DATA128, 0 ) ;

	SetGifPacket( &packet->initData.pack2.giftag2,
		MGS00_EFFECT_QWC( packet->initData.pack2.data2 ) ) ;
	SetGSREG( &packet->initData.pack2.data2.scissor, GS_REG_SCISSOR_1,
		SCE_GS_SET_SCISSOR( 0, 64, 0, 32 ) ) ;
	SetGSREG( &packet->initData.pack2.data2.offset, GS_REG_XYOFFSET_1,
		SCE_GS_SET_XYOFFSET( 0, 0 ) ) ;
	SetGSREG( &packet->initData.pack2.data2.texflush, GS_REG_TEXFLUSH, 0 ) ;
	SetGSREG( &packet->initData.pack2.data2.clamp, GS_REG_CLAMP_1,
		SCE_GS_SET_CLAMP( 3, 0, 0x3f7, 0x08, 0, 0 ) ) ;
	SetGSREG( &packet->initData.pack2.data2.tex1, GS_REG_TEX1_1,
		SCE_GS_SET_TEX1( 1, 0, 1, 1, 0, 0, 0 ) ) ;
	SetGSREG( &packet->initData.pack2.data2.alpha, GS_REG_ALPHA_1,
		SCE_GS_SET_ALPHA( 2, 2, 2, 0, 128 ) ) ;
	SetGSREG( &packet->initData.pack2.data2.rgba, GS_GIF_REG_RGBAQ,
		SCE_GS_SET_RGBAQ( 128, 128, 128, 128, 0 ) ) ;

	packet->initData.pack0.param[ 0 ] = MGS00_EFFECT_DRAW_WIDTH *
		MGS00_EFFECT_DRAW_HEIGHT / ( 64 * 32 ) ;
	packet->initData.pack0.data0.frame.data |= MGS00_EFFECT_FRAME_DELTA_FLAG ;
	varMem0.i = ( int )( packet->initData.pack0.data0.frame.data &
		MGS00_EFFECT_WORD_MASK ) ;
	varMem1.i = varMem0.i + 1 ;
	varMem1.f = varMem1.f - varMem0.f ;
	packet->initData.pack0.param[ 1 ] = ( u_int )varMem1.i ;
	varMem0.i = ( int )( packet->initData.pack0.data0.tex0.data &
		MGS00_EFFECT_WORD_MASK ) ;
	varMem1.i = varMem0.i + 32 ;
	varMem1.f = varMem1.f - varMem0.f ;
	packet->initData.pack0.param[ 2 ] = ( u_int )varMem1.i ;
	packet->initData.pack0.param[ 3 ] = 0 ;
	packet->dmatag1 = PaletteUploadSlot ;
}

static void InitDmaPacket( MGS00_EFFECT_ALL_PACKET *packet,
	int which )
{
	( void )which ;

	packet->dmatagWait.qwcTag = DMATAG_SET_QWC( DMATAG_ID_CNT, 0 ) ;
	packet->dmatagWait.vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	packet->dmatagWait.vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->dmatagInit.qwcTag = DMATAG_SET_QWC( DMATAG_ID_CNT,
		MGS00_EFFECT_QWC( packet->initPacket ) ) ;
	packet->dmatagInit.vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	packet->dmatagInit.vif[ 1 ] = SCE_VIF1_SET_DIRECT(
		MGS00_EFFECT_QWC( packet->initPacket ), 0 ) ;
	packet->dmatag0.qwcTag = DMATAG_SET_QWC( DMATAG_ID_CNT,
		MGS00_EFFECT_QWC( packet->gifPacket0 ) ) ;
	packet->dmatag0.vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	packet->dmatag0.vif[ 1 ] = SCE_VIF1_SET_DIRECT(
		MGS00_EFFECT_QWC( packet->gifPacket0 ), 0 ) ;
	packet->dmatag1.qwcTag = DMATAG_SET_QWC( DMATAG_ID_CNT,
		MGS00_EFFECT_QWC( packet->gifPacket1 ) ) ;
	packet->dmatag1.vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	packet->dmatag1.vif[ 1 ] = SCE_VIF1_SET_DIRECT(
		MGS00_EFFECT_QWC( packet->gifPacket1 ), 0 ) ;
	packet->dmatag2.qwcTag = DMATAG_SET_QWC( DMATAG_ID_CNT,
		MGS00_EFFECT_QWC( packet->gifPacket2 ) ) ;
	packet->dmatag2.vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	packet->dmatag2.vif[ 1 ] = SCE_VIF1_SET_DIRECT(
		MGS00_EFFECT_QWC( packet->gifPacket2 ), 0 ) ;
	packet->dmatag3.qwcTag = DMATAG_SET_QWC( DMATAG_ID_CNT,
		MGS00_EFFECT_QWC( packet->gifPacket3 ) ) ;
	packet->dmatag3.vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	packet->dmatag3.vif[ 1 ] = SCE_VIF1_SET_DIRECT(
		MGS00_EFFECT_QWC( packet->gifPacket3 ), 0 ) ;
	packet->dmatagReset.qwcTag = DMATAG_SET_QWC( DMATAG_ID_CNT,
		MGS00_EFFECT_QWC( packet->resetPacket ) ) ;
	packet->dmatagReset.vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	packet->dmatagReset.vif[ 1 ] = SCE_VIF1_SET_DIRECT(
		MGS00_EFFECT_QWC( packet->resetPacket ), 0 ) ;
	packet->dmatagEnd.qwcTag = DMATAG_SET_QWC( DMATAG_ID_RET, 0 ) ;
	packet->dmatagEnd.vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	packet->dmatagEnd.vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;

	SetGifPacket( &packet->initPacket.giftag,
		MGS00_EFFECT_QWC( packet->initPacket.data ) ) ;
	SetGSREG( &packet->initPacket.data.clamp, GS_REG_CLAMP_1,
		SCE_GS_SET_CLAMP( 2, 2, 1, MGS00_EFFECT_DRAW_WIDTH - 1,
			1, MGS00_EFFECT_DRAW_HEIGHT - 2 ) ) ;
	SetGSREG( &packet->initPacket.data.texflush, GS_REG_TEXFLUSH, 0 ) ;
	SetGSREG( &packet->initPacket.data.texa, GS_REG_TEXA,
		MGS00_EFFECT_GS_SET_TEXA( 0, 0, 128 ) ) ;
	SetGSREG( &packet->initPacket.data.tex1, GS_REG_TEX1_1,
		SCE_GS_SET_TEX1( 1, 0, 0, 0, 0, 0, 0 ) ) ;
	SetGSREG( &packet->initPacket.data.test, GS_REG_TEST_1,
		SCE_GS_SET_TEST( 1, 0, 64, 1, 0, 0, 1, 1 ) ) ;

	SetGifPacket( &packet->resetPacket.giftag,
		MGS00_EFFECT_QWC( packet->resetPacket.data ) ) ;
	SetGSREG( &packet->resetPacket.data.scissor, GS_REG_SCISSOR_1,
		SCE_GS_SET_SCISSOR( 0, MGS00_EFFECT_DRAW_WIDTH,
			0, MGS00_EFFECT_DRAW_HEIGHT ) ) ;
	SetGSREG( &packet->resetPacket.data.offset, GS_REG_XYOFFSET_1,
		SCE_GS_SET_XYOFFSET( 2048 * 16, 2048 * 16 ) ) ;
	SetGSREG( &packet->resetPacket.data.tex1, GS_REG_TEX1_1,
		SCE_GS_SET_TEX1( 1, 0, 1, 1, 0, 0, 0 ) ) ;
	SetGSREG( &packet->resetPacket.data.test, GS_REG_TEST_1,
		SCE_GS_SET_TEST( 1, 7, 0, 0, 0, 0, 1, 1 ) ) ;
	SetGSREG( &packet->resetPacket.data.texflush, GS_REG_TEXFLUSH, 0 ) ;
}

static void make_pass0( MGS00_EFFECT_ALL_PACKET *pack,
	int frame )
{
	int j ;
	int x ;

	SetGifPacket( &pack->gifPacket0.giftag,
		MGS00_EFFECT_QWC( pack->gifPacket0.data ) ) ;
	SetGSREG( &pack->gifPacket0.data.frame, GS_REG_FRAME_1,
		SCE_GS_SET_FRAME( MGS00_EFFECT_BUFFER_PAGE( frame ) / 2048,
			MGS00_EFFECT_BUFFER_WIDTH / 64, SCE_GS_PSMCT24, 0 ) ) ;
	SetGSREG( &pack->gifPacket0.data.scissor, GS_REG_SCISSOR_1,
		SCE_GS_SET_SCISSOR( 0, MGS00_EFFECT_DRAW_WIDTH,
			0, MGS00_EFFECT_DRAW_HEIGHT ) ) ;
	SetGSREG( &pack->gifPacket0.data.offset, GS_REG_XYOFFSET_1,
		SCE_GS_SET_XYOFFSET( 0, 0 ) ) ;
	SetGSREG( &pack->gifPacket0.data.clamp, GS_REG_CLAMP_1,
		SCE_GS_SET_CLAMP( 0, 0, 0, 0, 0, 0 ) ) ;
	SetGSREG( &pack->gifPacket0.data.tex0, GS_GIF_REG_TEX0_1,
		SCE_GS_SET_TEX0( MGS00_EFFECT_BUFFER_PAGE( frame ) / 64,
			MGS00_EFFECT_DRAW_WIDTH / 64, SCE_GS_PSMCT32,
			9, 9, 1, 0, 0, 0, 0, 0, 0 ) ) ;
	SetGSREG( &pack->gifPacket0.data.texflush, GS_REG_TEXFLUSH, 0 ) ;
	SetGSREG( &pack->gifPacket0.data.alpha, GS_REG_ALPHA_1,
		SCE_GS_SET_ALPHA( 2, 2, 2, 0, 128 ) ) ;
	SetGSREG( &pack->gifPacket0.data.prim, GS_GIF_REG_PRIM,
		SCE_GS_SET_PRIM( SCE_GS_PRIM_SPRITE,
			0, 1, 0, 0, 0, 1, 0, 0 ) ) ;
	SetGSREG( &pack->gifPacket0.data.rgbq, GS_GIF_REG_RGBAQ,
		SCE_GS_SET_RGBAQ( 0x26, 0x4b, 0x0e, 128, 0 ) ) ;
	for( j = 0, x = 0 ; x < MGS00_EFFECT_DRAW_WIDTH ; x += 64, j++ ){
		SetGSREG( &pack->gifPacket0.data.sprt[ j ].uv0, GS_GIF_REG_UV,
			SCE_GS_SET_UV( x * 16 + 8, 8 ) ) ;
		SetGSREG( &pack->gifPacket0.data.sprt[ j ].uv1, GS_GIF_REG_UV,
			SCE_GS_SET_UV( ( x + 64 ) * 16 + 8,
				MGS00_EFFECT_DRAW_HEIGHT * 16 + 8 ) ) ;
		SetGSREG( &pack->gifPacket0.data.sprt[ j ].xyz0, GS_GIF_REG_XYZ2,
			SCE_GS_SET_XYZ2( x * 16, 0, MGS00_EFFECT_DRAW_Z_MAX ) ) ;
		SetGSREG( &pack->gifPacket0.data.sprt[ j ].xyz1, GS_GIF_REG_XYZ2,
			SCE_GS_SET_XYZ2( ( x + 64 ) * 16,
				MGS00_EFFECT_DRAW_HEIGHT * 16,
				MGS00_EFFECT_DRAW_Z_MAX ) ) ;
	}
}

static void make_pass1( MGS00_EFFECT_ALL_PACKET *pack,
	int frame )
{
	int j ;
	int x ;
	int y ;

	SetGifPacket( &pack->gifPacket1.giftag,
		MGS00_EFFECT_QWC( pack->gifPacket1.data ) ) ;
	SetGSREG( &pack->gifPacket1.data.frame, GS_REG_FRAME_1,
		SCE_GS_SET_FRAME( MGS00_EFFECT_BUFFER_PAGE( 2 ) / 2048,
			MGS00_EFFECT_BUFFER_WIDTH / 64, SCE_GS_PSMCT16, 0 ) ) ;
	SetGSREG( &pack->gifPacket1.data.scissor, GS_REG_SCISSOR_1,
		SCE_GS_SET_SCISSOR( 0, MGS00_EFFECT_DRAW_WIDTH,
			0, MGS00_EFFECT_DRAW_HEIGHT * 2 ) ) ;
	SetGSREG( &pack->gifPacket1.data.offset, GS_REG_XYOFFSET_1,
		SCE_GS_SET_XYOFFSET( 0, 0 ) ) ;
	SetGSREG( &pack->gifPacket1.data.clamp, GS_REG_CLAMP_1,
		SCE_GS_SET_CLAMP( 0, 0, 0, 0, 0, 0 ) ) ;
	SetGSREG( &pack->gifPacket1.data.tex0, GS_GIF_REG_TEX0_1,
		SCE_GS_SET_TEX0( MGS00_EFFECT_BUFFER_PAGE( frame ) / 64,
			MGS00_EFFECT_DRAW_WIDTH / 64, SCE_GS_PSMCT16,
			9, 10, 1, 1, 0, 0, 0, 0, 0 ) ) ;
	SetGSREG( &pack->gifPacket1.data.texflush, GS_REG_TEXFLUSH, 0 ) ;
	SetGSREG( &pack->gifPacket1.data.alpha, GS_REG_ALPHA_1,
		SCE_GS_SET_ALPHA( 0, 1, 0, 1, 0 ) ) ;
	SetGSREG( &pack->gifPacket1.data.prim, GS_GIF_REG_PRIM,
		SCE_GS_SET_PRIM( SCE_GS_PRIM_SPRITE,
			0, 1, 0, 0, 0, 1, 0, 0 ) ) ;
	SetGSREG( &pack->gifPacket1.data.rgbq, GS_GIF_REG_RGBAQ,
		SCE_GS_SET_RGBAQ( 128, 128, 128, 128, 0 ) ) ;

	x = 0 ;
	y = 0 ;
	for( j = 0 ; j < MGS00_EFFECT_DRAW_WIDTH ; j += 16 ){
		SetGSREG( &pack->gifPacket1.data.sprt[ j / 16 ].uv0,
			GS_GIF_REG_UV, SCE_GS_SET_UV( j * 16 + 8, 8 ) ) ;
		SetGSREG( &pack->gifPacket1.data.sprt[ j / 16 ].uv1,
			GS_GIF_REG_UV, SCE_GS_SET_UV( ( j + 8 ) * 16 + 8,
				MGS00_EFFECT_DRAW_HEIGHT * 2 * 16 + 8 ) ) ;
		SetGSREG( &pack->gifPacket1.data.sprt[ j / 16 ].xyz0,
			GS_GIF_REG_XYZ2, SCE_GS_SET_XYZ2( x + 8 * 16,
				y, MGS00_EFFECT_DRAW_Z_MAX ) ) ;
		SetGSREG( &pack->gifPacket1.data.sprt[ j / 16 ].xyz1,
			GS_GIF_REG_XYZ2, SCE_GS_SET_XYZ2( x + 16 * 16,
				y + MGS00_EFFECT_DRAW_HEIGHT * 2 * 16,
				MGS00_EFFECT_DRAW_Z_MAX ) ) ;
		x += 16 * 16 ;
	}
}

static void make_pass2( MGS00_EFFECT_ALL_PACKET *pack,
	int frame )
{
	int j ;
	int x ;
	int y ;

	SetGifPacket( &pack->gifPacket2.giftag,
		MGS00_EFFECT_QWC( pack->gifPacket2.data ) ) ;
	SetGSREG( &pack->gifPacket2.data.frame, GS_REG_FRAME_1,
		SCE_GS_SET_FRAME( MGS00_EFFECT_BUFFER_PAGE( 2 ) / 2048,
			MGS00_EFFECT_BUFFER_WIDTH / 64, SCE_GS_PSMCT24, 0 ) ) ;
	SetGSREG( &pack->gifPacket2.data.scissor, GS_REG_SCISSOR_1,
		SCE_GS_SET_SCISSOR( 0, MGS00_EFFECT_DRAW_WIDTH,
			0, MGS00_EFFECT_DRAW_HEIGHT ) ) ;
	SetGSREG( &pack->gifPacket2.data.offset, GS_REG_XYOFFSET_1,
		SCE_GS_SET_XYOFFSET( 0, 0 ) ) ;
	SetGSREG( &pack->gifPacket2.data.clamp, GS_REG_CLAMP_1,
		SCE_GS_SET_CLAMP( 0, 0, 0, 0, 0, 0 ) ) ;
	SetGSREG( &pack->gifPacket2.data.tex0, GS_GIF_REG_TEX0_1,
		SCE_GS_SET_TEX0( MGS00_EFFECT_BUFFER_PAGE( frame ) / 64,
			MGS00_EFFECT_DRAW_WIDTH / 64, SCE_GS_PSMCT32,
			9, 9, 1, 0, 0, 0, 0, 0, 0 ) ) ;
	SetGSREG( &pack->gifPacket2.data.texflush, GS_REG_TEXFLUSH, 0 ) ;
	SetGSREG( &pack->gifPacket2.data.alpha, GS_REG_ALPHA_1,
		SCE_GS_SET_ALPHA( 0, 2, 2, 1, 128 ) ) ;
	SetGSREG( &pack->gifPacket2.data.prim, GS_GIF_REG_PRIM,
		SCE_GS_SET_PRIM( SCE_GS_PRIM_SPRITE,
			0, 1, 0, 1, 0, 1, 0, 0 ) ) ;
	SetGSREG( &pack->gifPacket2.data.rgbq, GS_GIF_REG_RGBAQ,
		SCE_GS_SET_RGBAQ( 0, 0, 128, 0, 0 ) ) ;

	x = 0 ;
	y = 0 ;
	for( j = 0 ; j < MGS00_EFFECT_DRAW_WIDTH ; j += 64 ){
		SetGSREG( &pack->gifPacket2.data.sprt[ j / 64 ].uv0,
			GS_GIF_REG_UV, SCE_GS_SET_UV( j * 16 + 8, 8 ) ) ;
		SetGSREG( &pack->gifPacket2.data.sprt[ j / 64 ].uv1,
			GS_GIF_REG_UV, SCE_GS_SET_UV( ( j + 64 ) * 16 + 8,
				MGS00_EFFECT_DRAW_HEIGHT * 16 + 8 ) ) ;
		SetGSREG( &pack->gifPacket2.data.sprt[ j / 64 ].xyz0,
			GS_GIF_REG_XYZ2, SCE_GS_SET_XYZ2( x,
				y, MGS00_EFFECT_DRAW_Z_MAX ) ) ;
		SetGSREG( &pack->gifPacket2.data.sprt[ j / 64 ].xyz1,
			GS_GIF_REG_XYZ2, SCE_GS_SET_XYZ2( x + 64 * 16,
				y + MGS00_EFFECT_DRAW_HEIGHT * 16,
				MGS00_EFFECT_DRAW_Z_MAX ) ) ;
		x += 64 * 16 ;
	}
}

static void make_pass3( MGS00_EFFECT_ALL_PACKET *pack )
{
	int j ;
	int x ;
	int y ;

	SetGifPacket( &pack->gifPacket3.giftag,
		MGS00_EFFECT_QWC( pack->gifPacket3.data ) ) ;
	SetGSREG( &pack->gifPacket3.data.frame, GS_REG_FRAME_1,
		SCE_GS_SET_FRAME( MGS00_EFFECT_BUFFER_PAGE( 2 ) / 2048,
			MGS00_EFFECT_BUFFER_WIDTH / 64, SCE_GS_PSMCT24, 0 ) ) ;
	SetGSREG( &pack->gifPacket3.data.scissor, GS_REG_SCISSOR_1,
		SCE_GS_SET_SCISSOR( 0, MGS00_EFFECT_DRAW_WIDTH,
			0, MGS00_EFFECT_DRAW_HEIGHT ) ) ;
	SetGSREG( &pack->gifPacket3.data.offset, GS_REG_XYOFFSET_1,
		SCE_GS_SET_XYOFFSET( 0, 0 ) ) ;
	SetGSREG( &pack->gifPacket3.data.clamp, GS_REG_CLAMP_1,
		SCE_GS_SET_CLAMP( 0, 0, 0, 0, 0, 0 ) ) ;
	SetGSREG( &pack->gifPacket3.data.tex0, GS_GIF_REG_TEX0_1,
		SCE_GS_SET_TEX0( MGS00_EFFECT_BUFFER_PAGE( 2 ) / 64,
			MGS00_EFFECT_DRAW_WIDTH / 64, SCE_GS_PSMT8H,
			9, 9, 0, 0, MGS00_EFFECT_BUFFER_PAGE( 3 ) / 64,
			1, SCE_GS_PSMCT32, 0, 1 ) ) ;
	SetGSREG( &pack->gifPacket3.data.texflush, GS_REG_TEXFLUSH, 0 ) ;
	SetGSREG( &pack->gifPacket3.data.alpha, GS_REG_ALPHA_1,
		SCE_GS_SET_ALPHA( 0, 2, 2, 1, 128 ) ) ;
	SetGSREG( &pack->gifPacket3.data.prim, GS_GIF_REG_PRIM,
		SCE_GS_SET_PRIM( SCE_GS_PRIM_SPRITE,
			0, 1, 0, 1, 0, 1, 0, 0 ) ) ;
	SetGSREG( &pack->gifPacket3.data.rgbq, GS_GIF_REG_RGBAQ,
		SCE_GS_SET_RGBAQ( 128, 128, 128, 0, 0 ) ) ;

	x = 0 ;
	y = 0 ;
	for( j = 0 ; j < MGS00_EFFECT_DRAW_WIDTH ; j += 64 ){
		SetGSREG( &pack->gifPacket3.data.sprt[ j / 64 ].uv0,
			GS_GIF_REG_UV, SCE_GS_SET_UV( j * 16 + 8, 8 ) ) ;
		SetGSREG( &pack->gifPacket3.data.sprt[ j / 64 ].uv1,
			GS_GIF_REG_UV, SCE_GS_SET_UV( ( j + 64 ) * 16 + 8,
				MGS00_EFFECT_DRAW_HEIGHT * 16 + 8 ) ) ;
		SetGSREG( &pack->gifPacket3.data.sprt[ j / 64 ].xyz0,
			GS_GIF_REG_XYZ2, SCE_GS_SET_XYZ2( x,
				y, MGS00_EFFECT_DRAW_Z_MAX ) ) ;
		SetGSREG( &pack->gifPacket3.data.sprt[ j / 64 ].xyz1,
			GS_GIF_REG_XYZ2, SCE_GS_SET_XYZ2( x + 64 * 16,
				y + MGS00_EFFECT_DRAW_HEIGHT * 16,
				MGS00_EFFECT_DRAW_Z_MAX ) ) ;
		x += 64 * 16 ;
	}
}

static int GetResources( MGS00_EFFECT_PALETTE_MANAGER *manager,
	int phase, int priority, u_int *palette )
{
	u_char ( *greenClut )[ 3 ] ;
	u_char ( *effectClut )[ 3 ] ;
	MGS00_EFFECT_ALL_PACKET *packet ;
	DG_DMAPACK *dmapack ;
	u_int i ;

	dmapack = DG_MakeDmapack2( MGS00_EFFECT_DMAPACK_FLAGS,
		phase, priority ) ;
	manager->dmapack = dmapack ;
	if( dmapack == NULL ) return -1 ;
	DG_QueueDmapack( dmapack, 0 ) ;
	manager->self = manager ;

	packet = ( MGS00_EFFECT_ALL_PACKET * )MEM_Alloc(
		MGS00_EFFECT_PACKET_ALLOC_SIZE, 2, 0x10 ) ;
	manager->allocAddr = packet ;
	if( packet == NULL ) return -1 ;
	memset( packet, 0, MGS00_EFFECT_PACKET_ALLOC_SIZE ) ;
	dmapack->packet[ 0 ] = &packet[ 0 ] ;
	dmapack->packet[ 1 ] = &packet[ 1 ] ;

	greenClut = GreenPalette ;
	effectClut = EffectPalette ;
	for( i = 0 ; i < MGS00_EFFECT_CLUT_SIZE ; i++ ){
		int index ;

		index = ( ( i & 0x08 ) << 1 ) | ( ( i & 0x10 ) >> 1 ) |
			( i & 0xe7 ) ;
		greenClut[ index ][ 0 ] = 0 ;
		greenClut[ index ][ 1 ] = 0 ;
		greenClut[ index ][ 2 ] = ( u_char )i ;
		effectClut[ index ][ 0 ] = ( u_char )( palette[ i ] & 0xff ) ;
		effectClut[ index ][ 1 ] =
			( u_char )( ( palette[ i ] >> 8 ) & 0xff ) ;
		effectClut[ index ][ 2 ] =
			( u_char )( ( palette[ i ] >> 16 ) & 0xff ) ;
	}
	if( !GS_NativeRenderSetDmapackCallback( dmapack,
		NativeMonoScnCallback, effectClut ) ) return -1 ;

	for( i = 0 ; i < MGS00_EFFECT_PACKET_COUNT ; i++ ){
		MGS00_EFFECT_ALL_PACKET *pack ;

		pack = &packet[ i ] ;
		InitDmaPacket( pack, ( int )i ) ;
		DG_MakeLoadImagePacket( &pack->loadGreenClut,
			SCE_GS_PSMCT24, 16, 16,
			MGS00_EFFECT_BUFFER_PAGE( 3 ), 64, greenClut ) ;
		DG_MakeLoadImagePacket( &pack->loadEffectClut,
			SCE_GS_PSMCT24, 16, 16,
			MGS00_EFFECT_BUFFER_PAGE( 3 ) + 256, 64, effectClut ) ;
		make_pass0( pack, ( int )i ) ;
		make_pass1( pack, ( int )i ) ;
		make_pass2( pack, ( int )i ) ;
		make_pass3( pack ) ;
		InitVu1SetupPacket( &pack->vu1Setup, ( int )i ) ;
	}

	return 0 ;
}

static void ManagerCoreAct( MGS00_EFFECT_PALETTE_MANAGER *manager )
{
	( void )manager ;
}

static void ManagerReleaseResources(
	MGS00_EFFECT_PALETTE_MANAGER *manager )
{
	if( manager->allocAddr != NULL ) MEM_Free( manager->allocAddr ) ;
	if( manager->dmapack != NULL ){
		DG_DequeueDmapack( manager->dmapack ) ;
		DG_FreeDmapack( manager->dmapack ) ;
	}
}

static void ManagerAct( MGS00_EFFECT_PALETTE_MANAGER *manager )
{
	ManagerCoreAct( manager ) ;
}

static void ManagerDie( MGS00_EFFECT_PALETTE_MANAGER *manager )
{
	if( manager == NULL ) return ;
	ManagerReleaseResources( manager ) ;
	MEM_Free( manager ) ;
}

static MGS00_EFFECT_PALETTE_MANAGER *NewManager( int phase,
	int priority, u_int *palette )
{
	MGS00_EFFECT_PALETTE_MANAGER *manager ;

	manager = ( MGS00_EFFECT_PALETTE_MANAGER * )MEM_Alloc(
		sizeof( MGS00_EFFECT_PALETTE_MANAGER ), 2, 0x10 ) ;
	if( manager != NULL ){
		*manager = ( MGS00_EFFECT_PALETTE_MANAGER ){ 0 } ;
		if( GetResources( manager, phase, priority, palette ) < 0 ){
			ManagerDie( manager ) ;
			manager = NULL ;
		}
	}
	return manager ;
}

static void Act( void *actorContext )
{
	MGS00_EFFECT_PALETTE_WORK *work = actorContext ;

	ManagerAct( work->manager ) ;
}

static void Die( void *actorContext,
	u_long flags )
{
	MGS00_EFFECT_PALETTE_WORK *work = actorContext ;

	work->actor.vtable = &EffectPaletteVtable ;
	ManagerDie( work->manager ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

static u_long new_effect_palette( int phase, int priority,
	u_int *palette )
{
	MGS00_EFFECT_PALETTE_WORK *work ;
	u_long handle ;

	work = ( MGS00_EFFECT_PALETTE_WORK * )MEM_Alloc(
		sizeof( MGS00_EFFECT_PALETTE_WORK ), 2, 0x10 ) ;
	if( work != NULL ){
		work->manager = NULL ;
		ACT_InitNodeBase( &work->actor ) ;
		work->actor.vtable = &EffectPaletteVtable ;
	}
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, MGS00_EFFECT_ACTOR_KIND,
		MGS00_EFFECT_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}

	work->manager = NewManager( phase, priority, palette ) ;
	if( work->manager == NULL ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

u_long MGS00_NewMonochrome( void )
{
	u_int palette[ MGS00_EFFECT_CLUT_SIZE ] ;
	int i ;

	for( i = 0 ; i < MGS00_EFFECT_CLUT_SIZE ; i++ ){
		palette[ i ] = i | ( i << 8 ) | ( i << 16 ) ;
	}
	return new_effect_palette( MGS00_EFFECT_PHASE,
		MGS00_EFFECT_PRIORITY, palette ) ;
}

u_long MGS00_NewEffectPalette( void )
{
	FS_RESOURCE palette ;
	u_int resource ;

	resource = 0 ;
	if( GCL_GetOption( 'p' ) != NULL ) resource = GCL_GetNextInt() ;
	palette = FS_GetResource( MGS00_EFFECT_PALETTE_FILE_TYPE |
		( resource & FS_RESID_MASK ) ) ;
	if( palette.data == NULL || palette.size < MGS00_EFFECT_CLUT_SIZE * sizeof( u_int ) ) return 0 ;
	return new_effect_palette( MGS00_EFFECT_PHASE,
		MGS00_EFFECT_PRIORITY, palette.data ) ;
}
