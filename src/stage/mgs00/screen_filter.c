#include "pc_runtime.h"
#include "screen_filter.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libdg/libdg.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "pc_memory.h"

#define MGS00_SCREEN_WIDTH		512
#define MGS00_SCREEN_HEIGHT		448
#define MGS00_FILTER_WIDTH		256
#define MGS00_FILTER_HEIGHT		224
#define MGS00_GS_CENTER			2048
#define MGS00_GS_SUBPIXEL		16
#define MGS00_GS_DEPTH			0x00fff000

#define MGS00_FRAME_PAGE_0		0x000
#define MGS00_FRAME_PAGE_1		0x080
#define MGS00_FILTER_PAGE_0		0x100
#define MGS00_FILTER_PAGE_1		0x1c0
#define MGS00_FILTER_PAGE_2		0x1e0

#define MGS00_FILTER_DIRTY_BOTH		0x03
#define MGS00_FILTER_PACKET_COUNT	2
#define MGS00_FILTER_TAP_COUNT		4
#define MGS00_WIDE_TILE_COUNT		8
#define MGS00_FILTER_HIDE_MASK		DG_DMAPACK_INVISIBLE

#define MGS00_TEXTURE_TILE_WIDTH	64
#define MGS00_TEXTURE_U_TILE		0x400
#define MGS00_DRAWENV_DIMX		0x4253061753421706ULL
#define MGS00_DRAWENV_TEXA		0x0000008000008080ULL
#define MGS00_TEXTURE_LINEAR		SCE_GS_SET_TEX1( 1, 0, 1, 1, 0, 0, 0 )
#define MGS00_TEXTURE_NEAREST		SCE_GS_SET_TEX1( 1, 0, 0, 0, 0, 0, 0 )
#define MGS00_SPRITE_PRIM		SCE_GS_SET_PRIM( SCE_GS_PRIM_SPRITE, 0, 1, 0, 1, 0, 1, 0, 0 )
#define MGS00_COPY_ALPHA		SCE_GS_SET_ALPHA( 0, 2, 2, 1, 32 )
#define MGS00_RGBA_GREY			0x80808080ULL
#define MGS00_RGBA_BLUR			0x80606060ULL

#define MGS00_PACKET_190_SIZE		0x190
#define MGS00_PACKET_2E0_SIZE		0x2e0
#define MGS00_PACKET_3D0_SIZE		0x3d0
#define MGS00_PACKET_560_SIZE		0x560
#define MGS00_PACKET_650_SIZE		0x650
#define MGS00_PACKET_910_SIZE		0x910

#define MGS00_TEXTURE_UPLOAD_SOURCE	0x06100000u
#define MGS00_TEXTURE_UPLOAD_DEST	0x000e0000u

typedef struct _MGS00_SCREEN_STATE {
	int		initialized ;
	u_int		dirty ;
	float		blurColor[ 4 ] ;
	float		screenColor[ 4 ] ;
} MGS00_SCREEN_STATE ;

typedef struct _MGS00_SCREEN_PACKS {
	DG_DMAPACK	*fallback ;
	DG_DMAPACK	*blur ;
	DG_DMAPACK	*depth ;
	DG_DMAPACK	*upload ;
	DG_DMAPACK	*final ;
} MGS00_SCREEN_PACKS ;

typedef struct _MGS00_TEXTURE_STATE_PACKET {
	GS_DMATAG	dmatag ;
	GS_GIFTAG	giftag ;
	GS_GSREG	texflush ;
	GS_GSREG	tex1 ;
	GS_GSREG	tex0 ;
	GS_GSREG	clamp ;
} MGS00_TEXTURE_STATE_PACKET ;

typedef struct _MGS00_SPRITE_PACKET {
	GS_DMATAG	dmatag ;
	GS_GIFTAG	giftag ;
	GS_GSREG	alpha ;
	GS_GSREG	prim ;
	GS_GSREG	uv0 ;
	GS_GSREG	rgba0 ;
	GS_GSREG	xyz0 ;
	GS_GSREG	uv1 ;
	GS_GSREG	rgba1 ;
	GS_GSREG	xyz1 ;
} MGS00_SPRITE_PACKET ;

typedef struct _MGS00_END_PACKET {
	GS_DMATAG	dmatag ;
} MGS00_END_PACKET ;

typedef struct _MGS00_CLEAR_PACKET {
	GS_DMATAG	dmatag ;
	GS_GIFTAG	giftag ;
	sceGsClear	clear ;
} MGS00_CLEAR_PACKET ;

typedef char mgs00_clear_packet_size_check[
	sizeof( MGS00_CLEAR_PACKET ) == 0x80 ? 1 : -1 ] ;

typedef struct _MGS00_DRAW_ENV_PACKET {
	GS_DMATAG	dmatag ;
	GS_GIFTAG	giftag ;
	GS_GSREG	frame ;
	GS_GSREG	zbuf ;
	GS_GSREG	xyoffset ;
	GS_GSREG	scissor ;
	GS_GSREG	prmodecont ;
	GS_GSREG	colclamp ;
	GS_GSREG	test ;
	GS_GSREG	pabe ;
	GS_GSREG	texa ;
	GS_GSREG	dthe ;
	GS_GSREG	dimx ;
	GS_GSREG	clamp ;
} MGS00_DRAW_ENV_PACKET ;

typedef struct _MGS00_TEXTURE_STRIP_PACKET {
	MGS00_TEXTURE_STATE_PACKET	state ;
	MGS00_SPRITE_PACKET		sprite[ MGS00_FILTER_TAP_COUNT ] ;
} MGS00_TEXTURE_STRIP_PACKET ;

typedef struct _MGS00_WIDE_TEXTURE_STRIP_PACKET {
	MGS00_TEXTURE_STATE_PACKET	state ;
	MGS00_SPRITE_PACKET		sprite[ MGS00_WIDE_TILE_COUNT ] ;
} MGS00_WIDE_TEXTURE_STRIP_PACKET ;

typedef struct _MGS00_PACKET_650 {
	MGS00_DRAW_ENV_PACKET		drawEnv ;
	MGS00_WIDE_TEXTURE_STRIP_PACKET	strip ;
	MGS00_END_PACKET		end ;
} MGS00_PACKET_650 ;

typedef struct _MGS00_PACKET_3D0 {
	MGS00_DRAW_ENV_PACKET		drawEnv ;
	MGS00_TEXTURE_STRIP_PACKET	strip ;
	MGS00_END_PACKET		end ;
} MGS00_PACKET_3D0 ;

typedef struct _MGS00_PACKET_190 {
	MGS00_DRAW_ENV_PACKET	drawEnv ;
	MGS00_SPRITE_PACKET	sprite ;
	MGS00_END_PACKET	end ;
} MGS00_PACKET_190 ;

typedef struct _MGS00_PACKET_910 {
	MGS00_DRAW_ENV_PACKET		captureEnv ;
	MGS00_TEXTURE_STRIP_PACKET	captureStrip ;
	MGS00_DRAW_ENV_PACKET		compositeEnv ;
	MGS00_SPRITE_PACKET		copySprite ;
	MGS00_TEXTURE_STATE_PACKET	tapState ;
	MGS00_SPRITE_PACKET		tap[ MGS00_FILTER_TAP_COUNT ] ;
	MGS00_DRAW_ENV_PACKET		outputEnv ;
	MGS00_END_PACKET		end ;
} MGS00_PACKET_910 ;

typedef struct _MGS00_SCREEN_BACKUP {
	MGS00_END_PACKET	blurHeader[ MGS00_FILTER_PACKET_COUNT ] ;
	MGS00_PACKET_650	upload[ MGS00_FILTER_PACKET_COUNT ] ;
	MGS00_END_PACKET	depthHeader[ MGS00_FILTER_PACKET_COUNT ] ;
} MGS00_SCREEN_BACKUP ;

typedef struct _MGS00_SCREEN_FILTER {
	ACT_NODE	actor ;
} MGS00_SCREEN_FILTER ;

typedef char mgs00_screen_state_size_check[
	sizeof( MGS00_SCREEN_STATE ) == 0x28 ? 1 : -1 ] ;
typedef char mgs00_texture_state_size_check[
	sizeof( MGS00_TEXTURE_STATE_PACKET ) == 0x60 ? 1 : -1 ] ;
typedef char mgs00_sprite_packet_size_check[
	sizeof( MGS00_SPRITE_PACKET ) == 0xa0 ? 1 : -1 ] ;
typedef char mgs00_draw_env_size_check[
	sizeof( MGS00_DRAW_ENV_PACKET ) == 0xe0 ? 1 : -1 ] ;
typedef char mgs00_texture_strip_size_check[
	sizeof( MGS00_TEXTURE_STRIP_PACKET ) == MGS00_PACKET_2E0_SIZE ? 1 : -1 ] ;
typedef char mgs00_wide_texture_strip_size_check[
	sizeof( MGS00_WIDE_TEXTURE_STRIP_PACKET ) == MGS00_PACKET_560_SIZE ? 1 : -1 ] ;
typedef char mgs00_packet_650_size_check[
	sizeof( MGS00_PACKET_650 ) == MGS00_PACKET_650_SIZE ? 1 : -1 ] ;
typedef char mgs00_packet_3d0_size_check[
	sizeof( MGS00_PACKET_3D0 ) == MGS00_PACKET_3D0_SIZE ? 1 : -1 ] ;
typedef char mgs00_packet_190_size_check[
	sizeof( MGS00_PACKET_190 ) == MGS00_PACKET_190_SIZE ? 1 : -1 ] ;
typedef char mgs00_packet_910_size_check[
	sizeof( MGS00_PACKET_910 ) == MGS00_PACKET_910_SIZE ? 1 : -1 ] ;
typedef char mgs00_backup_size_check[
	sizeof( MGS00_SCREEN_BACKUP ) == 0xce0 ? 1 : -1 ] ;
typedef char mgs00_screen_filter_size_check[
	sizeof( MGS00_SCREEN_FILTER ) == 0x18 + 10 * sizeof( void * ) ? 1 : -1 ] ;

static MGS00_SCREEN_STATE ScreenFilterState = {
	0, 0,
	{ 96.0f, 96.0f, 96.0f, 128.0f },
	{ 128.0f, 128.0f, 128.0f, 128.0f }
} ;
static MGS00_SCREEN_PACKS ScreenFilterPacks ;
static MGS00_SCREEN_BACKUP ScreenFilterBackup ;

static MGS00_SCREEN_STATE *screen_filter_state( void )
{
	return &ScreenFilterState ;
}

static MGS00_SCREEN_PACKS *screen_filter_packs( void )
{
	return &ScreenFilterPacks ;
}

static MGS00_SCREEN_BACKUP *screen_filter_backup( void )
{
	return &ScreenFilterBackup ;
}

void MGS00_ResetScreenFilterData( void )
{
	ScreenFilterState = ( MGS00_SCREEN_STATE ){
		0, 0,
		{ 96.0f, 96.0f, 96.0f, 128.0f },
		{ 128.0f, 128.0f, 128.0f, 128.0f }
	} ;
}

void MGS00_ResetScreenFilterBackup( void )
{
	memset( &ScreenFilterBackup, 0, sizeof( ScreenFilterBackup ) ) ;
}

void MGS00_ResetScreenFilterPacks( void )
{
	ScreenFilterPacks = ( MGS00_SCREEN_PACKS ){ 0 } ;
}

static MGS00_TEXTURE_STATE_PACKET const TextureStateTemplate = {
	{ DMATAG_SET_QWC( DMATAG_ID_CNT, 5 ), 0,
		{ SCE_VIF1_SET_NOP( 0 ), SCE_VIF1_SET_DIRECT( 5, 0 ) } },
	{ SCE_GIF_SET_TAG( 4, 1, 0, 0, SCE_GIF_PACKED, 1 ), GS_GIF_REG_AD },
	{ 0, GS_REG_TEXFLUSH },
	{ MGS00_TEXTURE_LINEAR, GS_REG_TEX1_1 },
	{ 0, GS_GIF_REG_TEX0_1 },
	{ 0, GS_GIF_REG_CLAMP_1 }
} ;

static MGS00_SPRITE_PACKET const SpriteTemplate = {
	{ DMATAG_SET_QWC( DMATAG_ID_CNT, 9 ), 0,
		{ SCE_VIF1_SET_NOP( 0 ), SCE_VIF1_SET_DIRECT( 9, 0 ) } },
	{ SCE_GIF_SET_TAG( 8, 1, 0, 0, SCE_GIF_PACKED, 1 ), GS_GIF_REG_AD },
	{ 0, GS_REG_ALPHA_1 },
	{ SCE_GS_PRIM_SPRITE, GS_GIF_REG_PRIM },
	{ 0, GS_GIF_REG_ST },
	{ MGS00_RGBA_GREY, GS_GIF_REG_RGBAQ },
	{ 0, GS_GIF_REG_XYZ2 },
	{ 0, GS_GIF_REG_ST },
	{ MGS00_RGBA_GREY, GS_REG_NOP },
	{ 0, GS_GIF_REG_XYZ2 }
} ;

static MGS00_END_PACKET const EndPacketTemplate = {
	{ DMATAG_SET_QWC( DMATAG_ID_RET, 0 ), 0,
		{ SCE_VIF1_SET_NOP( 0 ), SCE_VIF1_SET_FLUSHA( 0 ) } }
} ;

static float const BlurTapX[ MGS00_FILTER_TAP_COUNT ] = {
	1.5f, -1.5f, 1.5f, -1.5f
} ;
static float const BlurTapY[ MGS00_FILTER_TAP_COUNT ] = {
	1.5f, -1.5f, -1.5f, 1.5f
} ;

static void ScreenFilterAct( void *actorContext ) ;
static void ScreenFilterDie( void *actorContext, u_long flags ) ;
static void screen_filter_construct( MGS00_SCREEN_FILTER *work ) ;
static int screen_filter_init( MGS00_SCREEN_FILTER *work ) ;
static int screen_filter_create_upload( void ) ;
static int screen_filter_create_depth( void ) ;
static int screen_filter_create_final( void ) ;
static int screen_filter_create_blur( void ) ;
static int screen_filter_create_fallback( void ) ;
static MGS00_END_PACKET *screen_filter_make_end( MGS00_END_PACKET *packet ) ;
static MGS00_SPRITE_PACKET *screen_filter_make_sprite(
	MGS00_SPRITE_PACKET *packet ) ;
static MGS00_TEXTURE_STATE_PACKET *screen_filter_make_texture_state(
	MGS00_TEXTURE_STATE_PACKET *packet ) ;
static DG_LOADIMAGE *screen_filter_make_load_image( DG_LOADIMAGE *packet,
	int format, int width, int height, int vramAddress, int vramWidth,
	u_int sourceAddress ) ;
static MGS00_DRAW_ENV_PACKET *screen_filter_make_draw_env(
	MGS00_DRAW_ENV_PACKET *packet, int frameBase, int depthBase,
	int frameWidth, int frameHeight, int centerX, int centerY,
	int viewportWidth, int viewportHeight, int offsetX, int offsetY ) ;
static MGS00_TEXTURE_STRIP_PACKET *screen_filter_make_texture_strip(
	MGS00_TEXTURE_STRIP_PACKET *packet, DG_TEX *texture,
	u_int textureWidth, int textureHeight, u_int drawWidth, int drawHeight,
	u_long64 alpha, u_long64 color, u_long64 tex1 ) ;
static MGS00_WIDE_TEXTURE_STRIP_PACKET *screen_filter_make_wide_texture_strip(
	MGS00_WIDE_TEXTURE_STRIP_PACKET *packet, DG_TEX *texture,
	u_int textureWidth, int textureHeight, u_int drawWidth, int drawHeight,
	u_long64 alpha, u_long64 color, u_long64 tex1 ) ;

static ACT_VTABLE const ScreenFilterVtable = {
	.destroy = ScreenFilterDie,
	.update = ScreenFilterAct
} ;

u_long MGS00_NewScreenFilter( void )
{
	MGS00_SCREEN_STATE	*state ;
	MGS00_SCREEN_FILTER	*work ;
	u_long			handle ;

	state = screen_filter_state() ;
	if( state->initialized != 0 ){
		DBG_Printf( "ScreenFilter Already Exists\n" ) ;
		return 0 ;
	}

	handle = 0 ;
	work = ( MGS00_SCREEN_FILTER * )MEM_Alloc(
		sizeof( MGS00_SCREEN_FILTER ), 2, 0x10 ) ;
	if( work != NULL ){
		screen_filter_construct( work ) ;
		handle = ACT_CreateNode( work, 7, 0x80, 0 ) ;
		if( handle == 0 ){
			ACT_DestroyNode( &work->actor ) ;
		}else if( screen_filter_init( work ) < 0 ){
			ACT_DestroyNode( &work->actor ) ;
			handle = 0 ;
		}
	}

	DBG_Printf( "NewScreenFilter Execute Success !!\n" ) ;
	MGS00_ScreenFilterShow() ;
	return handle ;
}

/* This is the glow layer effects draw through, not the nightmare tone
   (that is the effect palette). Hide it and the tornado rings go too. */
static void screen_filter_set_visibility( int enabled )
{
	MGS00_SCREEN_PACKS	*packs ;

	if( screen_filter_state()->initialized != 0 ){
		packs = screen_filter_packs() ;
		if( !enabled ){
			packs->blur->flag |= MGS00_FILTER_HIDE_MASK ;
			packs->upload->flag |= MGS00_FILTER_HIDE_MASK ;
			packs->depth->flag |= MGS00_FILTER_HIDE_MASK ;
			packs->final->flag |= MGS00_FILTER_HIDE_MASK ;
			packs->fallback->flag &= ~MGS00_FILTER_HIDE_MASK ;
			return ;
		}
		packs->blur->flag &= ~MGS00_FILTER_HIDE_MASK ;
		packs->upload->flag &= ~MGS00_FILTER_HIDE_MASK ;
		packs->depth->flag &= ~MGS00_FILTER_HIDE_MASK ;
		packs->final->flag &= ~MGS00_FILTER_HIDE_MASK ;
		packs->fallback->flag |= MGS00_FILTER_HIDE_MASK ;
	}
}

void MGS00_ScreenFilterShow( void )
{
	screen_filter_set_visibility( 1 ) ;
}

void MGS00_ScreenFilterShowFallback( void )
{
	screen_filter_set_visibility( 0 ) ;
}

void MGS00_SetScreenFilterColor( int r, int g, int b, int a )
{
	MGS00_SCREEN_STATE	*state ;

	state = screen_filter_state() ;
	if( state->initialized == 0 ){
		DBG_Printf( "Character not initialized\n" ) ;
		return ;
	}
	state->dirty = MGS00_FILTER_DIRTY_BOTH ;
	state->screenColor[ 0 ] = ( float )( r & 0xff ) ;
	state->screenColor[ 1 ] = ( float )( g & 0xff ) ;
	state->screenColor[ 2 ] = ( float )( b & 0xff ) ;
	state->screenColor[ 3 ] = ( float )( a & 0xff ) ;
}

void MGS00_SetScreenFilterBlurColor( int r, int g, int b, int a )
{
	MGS00_SCREEN_STATE	*state ;

	state = screen_filter_state() ;
	if( state->initialized == 0 ){
		DBG_Printf( "Character not initialized\n" ) ;
		return ;
	}
	state->dirty = MGS00_FILTER_DIRTY_BOTH ;
	state->blurColor[ 0 ] = ( float )( r & 0xff ) ;
	state->blurColor[ 1 ] = ( float )( g & 0xff ) ;
	state->blurColor[ 2 ] = ( float )( b & 0xff ) ;
	state->blurColor[ 3 ] = ( float )( a & 0xff ) ;
}

void MGS00_ScreenFilterNewCommand( void )
{
	MGS00_NewScreenFilter() ;
}

void MGS00_ScreenFilterColorCommand( void )
{
	DBG_Printf( "SetScreenFilterColor\n" ) ;
}

void MGS00_ScreenFilterBlurColorCommand( void )
{
	DBG_Printf( "SetScreenFilterBlurColor\n" ) ;
}

void MGS00_ScreenFilterResetColor( void )
{
	MGS00_SetScreenFilterColor( 128, 128, 128, 128 ) ;
}

void MGS00_ScreenFilterResetBlurColor( void )
{
	MGS00_SetScreenFilterBlurColor( 96, 96, 96, 128 ) ;
}

void MGS00_ScreenFilterShowCommand( void )
{
	MGS00_ScreenFilterShow() ;
}

void MGS00_ScreenFilterFallbackCommand( void )
{
	MGS00_ScreenFilterShowFallback() ;
}

static int screen_filter_create_upload( void )
{
	MGS00_SCREEN_PACKS	*packs ;
	MGS00_PACKET_650	*packet ;
	DG_DMAPACK		*dmapack ;
	DG_TEX			*texture ;

	dmapack = DG_MakeDmapack2( DG_DMAPACK_NORMAL, 2, 0x80 ) ;
	if( dmapack != NULL ) DG_QueueDmapack( dmapack, 0 ) ;
	if( dmapack == NULL ) return 0 ;
	packs = screen_filter_packs() ;
	packs->upload = dmapack ;
	packet = ( MGS00_PACKET_650 * )MEM_Alloc(
		2 * sizeof( MGS00_PACKET_650 ), 2, 0x10 ) ;
	if( packet == NULL ) return 0 ;
	dmapack->packet[ 0 ] = packet ;
	dmapack->packet[ 1 ] = &packet[ 1 ] ;

	screen_filter_make_draw_env( &packet[ 0 ].drawEnv,
		MGS00_FILTER_PAGE_1, MGS00_FILTER_PAGE_2,
		MGS00_FILTER_WIDTH, MGS00_FILTER_HEIGHT, 0, 0,
		MGS00_FILTER_WIDTH, MGS00_FILTER_HEIGHT, 0, 0 ) ;
	packet[ 0 ].drawEnv.frame.data = SCE_GS_SET_FRAME(
		MGS00_FILTER_PAGE_1, 4, SCE_GS_PSMZ24, 0 ) ;
	packet[ 0 ].drawEnv.zbuf.data = SCE_GS_SET_ZBUF(
		MGS00_FILTER_PAGE_2, SCE_GS_PSMZ24, 1 ) ;
	packet[ 0 ].drawEnv.test.data = SCE_GS_SET_TEST(
		0, 0, 0, 0, 0, 0, 1, 1 ) ;
	texture = DG_GetSystemTexture( 9 ) ;
	screen_filter_make_wide_texture_strip( &packet[ 0 ].strip, texture,
		512, 448, 256, 224, 0, MGS00_RGBA_GREY,
		MGS00_TEXTURE_NEAREST ) ;
	screen_filter_make_end( &packet[ 0 ].end ) ;
	memcpy( &packet[ 1 ], &packet[ 0 ], sizeof( packet[ 0 ] ) ) ;
	return 1 ;
}

static int screen_filter_create_depth( void )
{
	MGS00_SCREEN_PACKS	*packs ;
	MGS00_PACKET_650	*packet ;
	DG_DMAPACK		*dmapack ;
	DG_TEX			*texture ;

	dmapack = DG_MakeDmapack2( DG_DMAPACK_NORMAL, 2, 0xc0 ) ;
	if( dmapack != NULL ) DG_QueueDmapack( dmapack, 0 ) ;
	if( dmapack == NULL ) return 0 ;
	packs = screen_filter_packs() ;
	packs->depth = dmapack ;
	packet = ( MGS00_PACKET_650 * )MEM_Alloc(
		2 * sizeof( MGS00_PACKET_650 ), 2, 0x10 ) ;
	if( packet == NULL ) return 0 ;
	dmapack->packet[ 0 ] = packet ;
	dmapack->packet[ 1 ] = &packet[ 1 ] ;

	screen_filter_make_draw_env( &packet[ 0 ].drawEnv,
		MGS00_FILTER_PAGE_2, MGS00_FILTER_PAGE_1,
		MGS00_FILTER_WIDTH, MGS00_FILTER_HEIGHT, 0, 0,
		MGS00_FILTER_WIDTH, MGS00_FILTER_HEIGHT, 0, 0 ) ;
	packet[ 0 ].drawEnv.zbuf.data = SCE_GS_SET_ZBUF(
		MGS00_FILTER_PAGE_2, SCE_GS_PSMZ24, 1 ) ;
	packet[ 0 ].drawEnv.test.data = SCE_GS_SET_TEST(
		1, 5, 0xa0, 0, 0, 0, 1, 1 ) ;
	texture = DG_GetSystemTexture( 4 ) ;
	screen_filter_make_wide_texture_strip( &packet[ 0 ].strip, texture,
		512, 448, 256, 224, 0x48, MGS00_RGBA_GREY,
		MGS00_TEXTURE_LINEAR ) ;
	screen_filter_make_end( &packet[ 0 ].end ) ;
	memcpy( &packet[ 1 ], &packet[ 0 ], sizeof( packet[ 0 ] ) ) ;
	texture = DG_GetSystemTexture( 5 ) ;
	packet[ 1 ].strip.state.tex0.data = texture->tex_trans.tex0.data ;
	packet[ 1 ].strip.state.clamp.data = texture->tex_trans.clamp.data ;
	return 1 ;
}

static int screen_filter_create_final( void )
{
	MGS00_SCREEN_PACKS	*packs ;
	MGS00_PACKET_3D0	*packet ;
	DG_DMAPACK		*dmapack ;
	DG_TEX			*texture ;

	dmapack = DG_MakeDmapack2( DG_DMAPACK_NORMAL, 3, 0x40 ) ;
	if( dmapack != NULL ) DG_QueueDmapack( dmapack, 0 ) ;
	if( dmapack == NULL ) return 0 ;
	packs = screen_filter_packs() ;
	packs->final = dmapack ;
	packet = ( MGS00_PACKET_3D0 * )MEM_Alloc(
		2 * sizeof( MGS00_PACKET_3D0 ), 2, 0x10 ) ;
	if( packet == NULL ) return 0 ;
	dmapack->packet[ 0 ] = packet ;
	dmapack->packet[ 1 ] = &packet[ 1 ] ;

	screen_filter_make_draw_env( &packet[ 0 ].drawEnv,
		MGS00_FRAME_PAGE_0, MGS00_FILTER_PAGE_0,
		MGS00_SCREEN_WIDTH, MGS00_SCREEN_HEIGHT, 0, 0,
		MGS00_SCREEN_WIDTH, MGS00_SCREEN_HEIGHT, 0, 0 ) ;
	packet[ 0 ].drawEnv.zbuf.data = SCE_GS_SET_ZBUF(
		MGS00_FILTER_PAGE_0, SCE_GS_PSMZ24, 1 ) ;
	packet[ 0 ].drawEnv.test.data = SCE_GS_SET_TEST(
		0, 0, 0, 0, 0, 0, 1, 1 ) ;
	texture = DG_GetSystemTexture( 7 ) ;
	screen_filter_make_texture_strip( &packet[ 0 ].strip, texture,
		256, 224, 512, 448, 0x48, MGS00_RGBA_GREY,
		MGS00_TEXTURE_LINEAR ) ;
	screen_filter_make_end( &packet[ 0 ].end ) ;
	memcpy( &packet[ 1 ], &packet[ 0 ], sizeof( packet[ 0 ] ) ) ;
	screen_filter_make_draw_env( &packet[ 1 ].drawEnv,
		MGS00_FRAME_PAGE_1, MGS00_FILTER_PAGE_0,
		MGS00_SCREEN_WIDTH, MGS00_SCREEN_HEIGHT, 0, 0,
		MGS00_SCREEN_WIDTH, MGS00_SCREEN_HEIGHT, 0, 0 ) ;
	packet[ 1 ].drawEnv.zbuf.data = SCE_GS_SET_ZBUF(
		MGS00_FILTER_PAGE_0, SCE_GS_PSMZ24, 1 ) ;
	packet[ 1 ].drawEnv.test.data = SCE_GS_SET_TEST(
		0, 0, 0, 0, 0, 0, 1, 1 ) ;
	return 1 ;
}

static int screen_filter_create_blur( void )
{
	MGS00_SCREEN_PACKS	*packs ;
	MGS00_PACKET_910	*packet ;
	MGS00_SPRITE_PACKET	*sprite ;
	DG_DMAPACK		*dmapack ;
	DG_TEX			*texture ;
	float			x, y ;
	u_int			i ;

	dmapack = DG_MakeDmapack2( DG_DMAPACK_NORMAL, 0, 0x40 ) ;
	if( dmapack != NULL ) DG_QueueDmapack( dmapack, 0 ) ;
	if( dmapack == NULL ) return 0 ;
	packs = screen_filter_packs() ;
	packs->blur = dmapack ;
	packet = ( MGS00_PACKET_910 * )MEM_Alloc(
		2 * sizeof( MGS00_PACKET_910 ), 2, 0x10 ) ;
	if( packet == NULL ) return 0 ;
	dmapack->packet[ 0 ] = packet ;
	dmapack->packet[ 1 ] = &packet[ 1 ] ;

	screen_filter_make_draw_env( &packet[ 0 ].captureEnv,
		MGS00_FILTER_PAGE_1, MGS00_FILTER_PAGE_2,
		MGS00_FILTER_WIDTH, MGS00_FILTER_HEIGHT, 0, 0,
		MGS00_FILTER_WIDTH, MGS00_FILTER_HEIGHT, 0, 0 ) ;
	packet[ 0 ].captureEnv.zbuf.data = SCE_GS_SET_ZBUF(
		MGS00_FILTER_PAGE_0, SCE_GS_PSMZ24, 1 ) ;
	packet[ 0 ].captureEnv.test.data = SCE_GS_SET_TEST(
		0, 0, 0, 0, 0, 0, 1, 1 ) ;
	texture = DG_GetSystemTexture( 7 ) ;
	screen_filter_make_texture_strip( &packet[ 0 ].captureStrip, texture,
		256, 224, 256, 224, 0, MGS00_RGBA_BLUR,
		MGS00_TEXTURE_LINEAR ) ;

	screen_filter_make_draw_env( &packet[ 0 ].compositeEnv,
		MGS00_FILTER_PAGE_2, MGS00_FILTER_PAGE_1,
		MGS00_FILTER_WIDTH, MGS00_FILTER_HEIGHT, 0, 0,
		MGS00_FILTER_WIDTH, MGS00_FILTER_HEIGHT, 0, 0 ) ;
	packet[ 0 ].compositeEnv.zbuf.data = SCE_GS_SET_ZBUF(
		MGS00_FRAME_PAGE_0, SCE_GS_PSMZ24, 1 ) ;
	packet[ 0 ].compositeEnv.test.data = SCE_GS_SET_TEST(
		0, 0, 0, 0, 0, 0, 1, 1 ) ;
	screen_filter_make_sprite( &packet[ 0 ].copySprite ) ;
	packet[ 0 ].copySprite.alpha.data = 0 ;
	packet[ 0 ].copySprite.prim.data = SCE_GS_PRIM_SPRITE ;
	packet[ 0 ].copySprite.rgba0.data = 0 ;
	packet[ 0 ].copySprite.xyz0.data = SCE_GS_SET_XYZ2(
		0x7800, 0x7800, MGS00_GS_DEPTH ) ;
	packet[ 0 ].copySprite.rgba1.data = 0 ;
	packet[ 0 ].copySprite.xyz1.data = SCE_GS_SET_XYZ2(
		0x8800, 0x8800, MGS00_GS_DEPTH ) ;

	screen_filter_make_texture_state( &packet[ 0 ].tapState ) ;
	texture = DG_GetSystemTexture( 8 ) ;
	packet[ 0 ].tapState.tex0.data = texture->tex_trans.tex0.data ;
	packet[ 0 ].tapState.clamp.data = texture->tex_trans.clamp.data ;
	for( i = 0 ; i < MGS00_FILTER_TAP_COUNT ; i++ ){
		sprite = &packet[ 0 ].tap[ i ] ;
		screen_filter_make_sprite( sprite ) ;
		sprite->alpha.data = MGS00_COPY_ALPHA ;
		sprite->prim.data = MGS00_SPRITE_PRIM ;
		sprite->uv0.data = 0 ;
		sprite->uv0.reg = GS_GIF_REG_UV ;
		sprite->rgba0.data = MGS00_RGBA_GREY ;
		x = ( ( BlurTapX[ i ] - 1.0f ) - 128.0f +
			( float )MGS00_GS_CENTER ) * ( float )MGS00_GS_SUBPIXEL ;
		y = ( ( BlurTapY[ i ] - 1.0f ) - 112.0f +
			( float )MGS00_GS_CENTER ) * ( float )MGS00_GS_SUBPIXEL ;
		sprite->xyz0.data = SCE_GS_SET_XYZ2(
			( u_int )x, ( u_int )y, MGS00_GS_DEPTH ) ;
		sprite->uv1.data = SCE_GS_SET_UV( 0x1000, 0x0e00 ) ;
		sprite->uv1.reg = GS_GIF_REG_UV ;
		sprite->rgba1.data = MGS00_RGBA_GREY ;
		x = ( BlurTapX[ i ] - 1.0f + 128.0f +
			( float )MGS00_GS_CENTER ) * ( float )MGS00_GS_SUBPIXEL ;
		y = ( BlurTapY[ i ] - 1.0f + 112.0f +
			( float )MGS00_GS_CENTER ) * ( float )MGS00_GS_SUBPIXEL ;
		sprite->xyz1.data = SCE_GS_SET_XYZ2(
			( u_int )x, ( u_int )y, MGS00_GS_DEPTH ) ;
	}

	screen_filter_make_draw_env( &packet[ 0 ].outputEnv,
		MGS00_FRAME_PAGE_0, MGS00_FILTER_PAGE_0,
		MGS00_SCREEN_WIDTH, MGS00_SCREEN_HEIGHT, 0, 0,
		MGS00_SCREEN_WIDTH, MGS00_SCREEN_HEIGHT, 0, 0 ) ;
	screen_filter_make_end( &packet[ 0 ].end ) ;
	memcpy( &packet[ 1 ], &packet[ 0 ], sizeof( packet[ 0 ] ) ) ;
	screen_filter_make_draw_env( &packet[ 1 ].outputEnv,
		MGS00_FRAME_PAGE_1, MGS00_FILTER_PAGE_0,
		MGS00_SCREEN_WIDTH, MGS00_SCREEN_HEIGHT, 0, 0,
		MGS00_SCREEN_WIDTH, MGS00_SCREEN_HEIGHT, 0, 0 ) ;
	return 1 ;
}

static int screen_filter_create_fallback( void )
{
	MGS00_SCREEN_PACKS	*packs ;
	MGS00_PACKET_190	*packet ;
	DG_DMAPACK		*dmapack ;

	dmapack = DG_MakeDmapack2( DG_DMAPACK_NORMAL, 3, 0x30 ) ;
	if( dmapack != NULL ) DG_QueueDmapack( dmapack, 0 ) ;
	if( dmapack == NULL ) return 0 ;
	packs = screen_filter_packs() ;
	packs->fallback = dmapack ;
	packet = ( MGS00_PACKET_190 * )MEM_Alloc(
		2 * sizeof( MGS00_PACKET_190 ), 2, 0x10 ) ;
	if( packet == NULL ) return 0 ;
	dmapack->packet[ 0 ] = packet ;
	dmapack->packet[ 1 ] = &packet[ 1 ] ;

	screen_filter_make_draw_env( &packet[ 0 ].drawEnv,
		MGS00_FILTER_PAGE_2, MGS00_FILTER_PAGE_1,
		MGS00_FILTER_WIDTH, MGS00_FILTER_HEIGHT, 0, 0,
		MGS00_FILTER_WIDTH, MGS00_FILTER_HEIGHT, 0, 0 ) ;
	packet[ 0 ].drawEnv.zbuf.data = SCE_GS_SET_ZBUF(
		MGS00_FRAME_PAGE_0, SCE_GS_PSMZ24, 1 ) ;
	packet[ 0 ].drawEnv.test.data = SCE_GS_SET_TEST(
		0, 0, 0, 0, 0, 0, 1, 1 ) ;
	screen_filter_make_sprite( &packet[ 0 ].sprite ) ;
	packet[ 0 ].sprite.alpha.data = 0 ;
	packet[ 0 ].sprite.prim.data = SCE_GS_PRIM_SPRITE ;
	packet[ 0 ].sprite.rgba0.data = 0 ;
	packet[ 0 ].sprite.xyz0.data = SCE_GS_SET_XYZ2(
		0x7800, 0x7800, MGS00_GS_DEPTH ) ;
	packet[ 0 ].sprite.rgba1.data = 0 ;
	packet[ 0 ].sprite.xyz1.data = SCE_GS_SET_XYZ2(
		0x8800, 0x8800, MGS00_GS_DEPTH ) ;
	screen_filter_make_end( &packet[ 0 ].end ) ;
	memcpy( &packet[ 1 ], &packet[ 0 ], sizeof( packet[ 0 ] ) ) ;
	dmapack->flag |= MGS00_FILTER_HIDE_MASK ;
	return 1 ;
}

static void screen_filter_construct( MGS00_SCREEN_FILTER *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &ScreenFilterVtable ;
}

static void ScreenFilterDie( void *actorContext,
	u_long flags )
{
	MGS00_SCREEN_FILTER *work = actorContext ;

	MGS00_SCREEN_STATE	*state ;
	MGS00_SCREEN_PACKS	*packs ;

	work->actor.vtable = &ScreenFilterVtable ;
	state = screen_filter_state() ;
	state->initialized = 0 ;
	packs = screen_filter_packs() ;
	if( packs->blur != NULL ){
		DG_DequeueDmapack( packs->blur ) ;
		MEM_Free( packs->blur->packet[ 0 ] ) ;
		DG_FreeDmapack( packs->blur ) ;
		packs->blur = NULL ;
	}
	if( packs->upload != NULL ){
		DG_DequeueDmapack( packs->upload ) ;
		MEM_Free( packs->upload->packet[ 0 ] ) ;
		DG_FreeDmapack( packs->upload ) ;
		packs->upload = NULL ;
	}
	if( packs->depth != NULL ){
		DG_DequeueDmapack( packs->depth ) ;
		MEM_Free( packs->depth->packet[ 0 ] ) ;
		DG_FreeDmapack( packs->depth ) ;
		packs->depth = NULL ;
	}
	if( packs->final != NULL ){
		DG_DequeueDmapack( packs->final ) ;
		MEM_Free( packs->final->packet[ 0 ] ) ;
		DG_FreeDmapack( packs->final ) ;
		packs->final = NULL ;
	}
	if( packs->fallback != NULL ){
		DG_DequeueDmapack( packs->fallback ) ;
		MEM_Free( packs->fallback->packet[ 0 ] ) ;
		DG_FreeDmapack( packs->fallback ) ;
		packs->fallback = NULL ;
	}
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

static int screen_filter_init( MGS00_SCREEN_FILTER *work )
{
	MGS00_SCREEN_STATE	*state ;

	( void )work ;
	state = screen_filter_state() ;
	if( state->initialized != 0 ) return -1 ;
	if( screen_filter_create_blur() == 0 ) return -1 ;
	if( screen_filter_create_depth() == 0 ) return -1 ;
	if( screen_filter_create_upload() == 0 ) return -1 ;
	if( screen_filter_create_final() == 0 ) return -1 ;
	if( screen_filter_create_fallback() == 0 ) return -1 ;
	state->initialized = 1 ;
	return 0 ;
}

void MGS00_ScreenFilterSuspendPackets( void )
{
	MGS00_SCREEN_BACKUP	*backup ;
	MGS00_SCREEN_PACKS	*packs ;
	DG_LOADIMAGE		*loadImage ;
	MGS00_END_PACKET	*packet ;
	int			i ;

	if( screen_filter_state()->initialized == 0 ) return ;
	backup = screen_filter_backup() ;
	packs = screen_filter_packs() ;
	for( i = 0 ; i < MGS00_FILTER_PACKET_COUNT ; i++ ){
		packet = ( MGS00_END_PACKET * )packs->blur->packet[ i ] ;
		memcpy( &backup->blurHeader[ i ], packet,
			sizeof( MGS00_END_PACKET ) ) ;
		screen_filter_make_end( packet ) ;
	}
	for( i = 0 ; i < MGS00_FILTER_PACKET_COUNT ; i++ ){
		packet = ( MGS00_END_PACKET * )packs->depth->packet[ i ] ;
		memcpy( &backup->depthHeader[ i ], packet,
			sizeof( MGS00_END_PACKET ) ) ;
		screen_filter_make_end( packet ) ;
	}
	for( i = 0 ; i < MGS00_FILTER_PACKET_COUNT ; i++ ){
		memcpy( &backup->upload[ i ], packs->upload->packet[ i ],
			sizeof( MGS00_PACKET_650 ) ) ;
		loadImage = ( DG_LOADIMAGE * )packs->upload->packet[ i ] ;
		loadImage = screen_filter_make_load_image( loadImage,
			SCE_GS_PSMZ24, 256, 256, MGS00_TEXTURE_UPLOAD_DEST,
			256, MGS00_TEXTURE_UPLOAD_SOURCE ) ;
		screen_filter_make_end( ( MGS00_END_PACKET * )loadImage ) ;
	}
	FlushCache( 0 ) ;
}

void MGS00_ScreenFilterResumePackets( void )
{
	MGS00_SCREEN_BACKUP	*backup ;
	MGS00_SCREEN_PACKS	*packs ;
	int			i ;

	if( screen_filter_state()->initialized == 0 ) return ;
	backup = screen_filter_backup() ;
	packs = screen_filter_packs() ;
	for( i = 0 ; i < MGS00_FILTER_PACKET_COUNT ; i++ ){
		memcpy( packs->blur->packet[ i ], &backup->blurHeader[ i ],
			sizeof( MGS00_END_PACKET ) ) ;
	}
	for( i = 0 ; i < MGS00_FILTER_PACKET_COUNT ; i++ ){
		memcpy( packs->upload->packet[ i ], &backup->upload[ i ],
			sizeof( MGS00_PACKET_650 ) ) ;
	}
	for( i = 0 ; i < MGS00_FILTER_PACKET_COUNT ; i++ ){
		memcpy( packs->depth->packet[ i ], &backup->depthHeader[ i ],
			sizeof( MGS00_END_PACKET ) ) ;
	}
	FlushCache( 0 ) ;
}

static void ScreenFilterAct( void *actorContext )
{
	MGS00_SCREEN_FILTER *work = actorContext ;

	MGS00_SCREEN_STATE	*state ;
	MGS00_SCREEN_PACKS	*packs ;
	MGS00_PACKET_910	*blurPacket ;
	MGS00_PACKET_3D0	*finalPacket ;
	u_long64		color ;
	u_int			i ;

	( void )work ;
	state = screen_filter_state() ;
	if( GS_Environment( "GS_TRACE_SCREEN_EFFECTS" ) != NULL &&
	    state->initialized != 0 && ACT_FrameCount % 30 == 0 ){
		packs = screen_filter_packs() ;
		fprintf( stderr, "[screen-filter] frame=%u dirty=%x "
			"flags=%x,%x,%x,%x,%x color=%g,%g,%g,%g blur=%g,%g,%g,%g\n",
			ACT_FrameCount, state->dirty, packs->blur->flag, packs->depth->flag,
			packs->upload->flag, packs->final->flag, packs->fallback->flag,
			state->screenColor[ 0 ], state->screenColor[ 1 ],
			state->screenColor[ 2 ], state->screenColor[ 3 ],
			state->blurColor[ 0 ], state->blurColor[ 1 ],
			state->blurColor[ 2 ], state->blurColor[ 3 ] ) ;
	}
	if( state->dirty == 0 ) return ;
	packs = screen_filter_packs() ;
	blurPacket = ( MGS00_PACKET_910 * )
		packs->blur->packet[ packs->blur->packetSelect ] ;
	color = ( u_long64 )state->blurColor[ 0 ] |
		( ( u_long64 )state->blurColor[ 1 ] << 8 ) |
		( ( u_long64 )state->blurColor[ 2 ] << 16 ) |
		( ( u_long64 )state->blurColor[ 3 ] << 24 ) ;
	for( i = 0 ; i < MGS00_FILTER_TAP_COUNT ; i++ ){
		blurPacket->captureStrip.sprite[ i ].rgba0.data = color ;
		blurPacket->captureStrip.sprite[ i ].rgba1.data = color ;
	}

	finalPacket = ( MGS00_PACKET_3D0 * )
		packs->final->packet[ packs->final->packetSelect ] ;
	color = ( u_long64 )state->screenColor[ 0 ] |
		( ( u_long64 )state->screenColor[ 1 ] << 8 ) |
		( ( u_long64 )state->screenColor[ 2 ] << 16 ) |
		( ( u_long64 )state->screenColor[ 3 ] << 24 ) ;
	for( i = 0 ; i < MGS00_FILTER_TAP_COUNT ; i++ ){
		finalPacket->strip.sprite[ i ].rgba0.data = color ;
		finalPacket->strip.sprite[ i ].rgba1.data = color ;
	}
	state->dirty &= ~( 1u << ( DG_Clock & 31 ) ) ;
}

static MGS00_END_PACKET *screen_filter_make_end(
	MGS00_END_PACKET *packet )
{
	*packet = EndPacketTemplate ;
	return &packet[ 1 ] ;
}

static MGS00_SPRITE_PACKET *screen_filter_make_sprite(
	MGS00_SPRITE_PACKET *packet )
{
	*packet = SpriteTemplate ;
	return &packet[ 1 ] ;
}

static MGS00_TEXTURE_STATE_PACKET *screen_filter_make_texture_state(
	MGS00_TEXTURE_STATE_PACKET *packet )
{
	*packet = TextureStateTemplate ;
	return &packet[ 1 ] ;
}

static DG_LOADIMAGE *screen_filter_make_load_image( DG_LOADIMAGE *packet,
	int format, int width, int height, int vramAddress, int vramWidth,
	u_int sourceAddress )
{
	int		offsetX, offsetY, dmaSize, area ;

	offsetX = ( u_int )width >> 16 ;
	offsetY = ( u_int )height >> 16 ;
	width &= 0xffff ;
	height &= 0xffff ;
	area = width * height ;

	switch( format ){
	case SCE_GS_PSMCT16:
	case SCE_GS_PSMCT16S:
		dmaSize = area / 8 ;
		break ;
	case SCE_GS_PSMT8:
	case SCE_GS_PSMT8H:
		dmaSize = area / 16 ;
		break ;
	case SCE_GS_PSMT4:
	case SCE_GS_PSMT4HL:
	case SCE_GS_PSMT4HH:
		dmaSize = area / 32 ;
		break ;
	default:
		dmaSize = area / 4 ;
		break ;
	}

	packet->dmatag0.qwcTag = DMATAG_SET_QWC( DMATAG_ID_CNT, 6 ) ;
	packet->dmatag0.addr = 0 ;
	packet->dmatag0.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->dmatag0.vif[ 1 ] = SCE_VIF1_SET_DIRECT( 6, 0 ) ;
	packet->giftag0.tag = SCE_GIF_SET_TAG( 4, 0, 0, 0,
		SCE_GIF_PACKED, 1 ) ;
	packet->giftag0.regs = GS_GIF_REG_AD ;
	packet->bitbltbuf.data = SCE_GS_SET_BITBLTBUF( 0, 0, 0,
		vramAddress / 64, vramWidth / 64, format ) ;
	packet->bitbltbuf.reg = GS_REG_BITBLTBUF ;
	packet->trxpos.data = SCE_GS_SET_TRXPOS( 0, 0,
		offsetX, offsetY, 0 ) ;
	packet->trxpos.reg = GS_REG_TRXPOS ;
	packet->trxreg.data = SCE_GS_SET_TRXREG( width, height ) ;
	packet->trxreg.reg = GS_REG_TRXREG ;
	packet->trxdir.data = SCE_GS_SET_TRXDIR( 0 ) ;
	packet->trxdir.reg = GS_REG_TRXDIR ;
	packet->giftag1.tag = SCE_GIF_SET_TAG( dmaSize, 1, 0, 0,
		SCE_GIF_IMAGE, 0 ) ;
	packet->giftag1.regs = 0 ;
	packet->dmatag1.qwcTag = DMATAG_SET_QWC( DMATAG_ID_REF, dmaSize ) ;
	packet->dmatag1.addr = sourceAddress ;
	packet->dmatag1.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	if( dmaSize != 0 ){
		packet->dmatag1.vif[ 1 ] = SCE_VIF1_SET_DIRECT( dmaSize, 0 ) ;
	}else{
		packet->dmatag1.vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;
	}
	return &packet[ 1 ] ;
}

MGS00_CLEAR_PACKET *MGS00_ScreenFilterMakeClearPacket(
	MGS00_CLEAR_PACKET *packet, short x, short y, short width, short height,
	u_char red, u_char green, u_char blue, u_char alpha,
	u_int depth )
{
	packet->dmatag.qwcTag = DMATAG_SET_QWC( DMATAG_ID_CNT, 7 ) ;
	packet->dmatag.addr = 0 ;
	packet->dmatag.vif[ 0 ] = 0 ;
	packet->dmatag.vif[ 1 ] = 0 ;
	packet->giftag.tag = SCE_GIF_SET_TAG( 6, 1, 0, 0,
		SCE_GIF_PACKED, 1 ) ;
	packet->giftag.regs = GS_GIF_REG_AD ;
	sceGsSetDefClear( &packet->clear, 2, x, y, width, height,
		red, green, blue, alpha, depth ) ;
	return &packet[ 1 ] ;
}

static void screen_filter_poison_giftag(
	MGS00_DRAW_ENV_PACKET *packet )
{
	packet->giftag.regs = 0xeeeeeeeeeeeeeeeeULL ;
}

static MGS00_DRAW_ENV_PACKET *screen_filter_make_draw_env(
	MGS00_DRAW_ENV_PACKET *packet, int frameBase, int depthBase,
	int frameWidth, int frameHeight, int centerX, int centerY,
	int viewportWidth, int viewportHeight, int offsetX,
	int offsetY )
{
	int	left, top, right, bottom, frameBufferWidth ;

	left = frameWidth / 2 - viewportWidth / 2 + centerX ;
	top = frameHeight / 2 - viewportHeight / 2 + centerY ;
	right = left + viewportWidth - 1 ;
	bottom = top + viewportHeight - 1 ;
	if( right > frameWidth - 1 ) right = frameWidth - 1 ;
	if( bottom > frameHeight - 1 ) bottom = frameHeight - 1 ;
	if( left < 0 ) left = 0 ;
	if( top < 0 ) top = 0 ;

	packet->dmatag.qwcTag = DMATAG_SET_QWC( DMATAG_ID_CNT, 13 ) ;
	packet->dmatag.addr = 0 ;
	packet->dmatag.vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	packet->dmatag.vif[ 1 ] = SCE_VIF1_SET_DIRECT( 13, 0 ) ;
	packet->giftag.tag = SCE_GIF_SET_TAG( 1, 1, 0, 0,
		SCE_GIF_PACKED, 12 ) ;
	screen_filter_poison_giftag( packet ) ;

	frameBufferWidth = frameWidth ;
	if( frameBufferWidth < 0 ) frameBufferWidth += 63 ;
	packet->frame.data = SCE_GS_SET_FRAME( frameBase,
		frameBufferWidth >> 6, SCE_GS_PSMCT32, 0 ) ;
	packet->frame.reg = GS_REG_FRAME_1 ;
	packet->zbuf.data = SCE_GS_SET_ZBUF( depthBase,
		SCE_GS_PSMZ24, 0 ) ;
	packet->zbuf.reg = GS_REG_ZBUF_1 ;
	packet->xyoffset.data = SCE_GS_SET_XYOFFSET(
		( ( -centerX - frameWidth / 2 ) + MGS00_GS_CENTER ) *
			MGS00_GS_SUBPIXEL + offsetX,
		( ( -centerY - frameHeight / 2 ) + MGS00_GS_CENTER ) *
			MGS00_GS_SUBPIXEL + offsetY ) ;
	packet->xyoffset.reg = GS_REG_XYOFFSET_1 ;
	packet->scissor.data = SCE_GS_SET_SCISSOR( left, right, top, bottom ) ;
	packet->scissor.reg = GS_REG_SCISSOR_1 ;
	packet->prmodecont.data = 1 ;
	packet->prmodecont.reg = GS_REG_PRMODECONT ;
	packet->colclamp.data = 1 ;
	packet->colclamp.reg = GS_REG_COLCLAMP ;
	packet->test.data = SCE_GS_SET_TEST( 1, 5, 64, 1, 0, 0, 1, 2 ) ;
	packet->test.reg = GS_REG_TEST_1 ;
	packet->pabe.data = 0 ;
	packet->pabe.reg = GS_REG_PABE ;
	packet->texa.data = MGS00_DRAWENV_TEXA ;
	packet->texa.reg = GS_REG_TEXA ;
	packet->dthe.data = 0 ;
	packet->dthe.reg = GS_REG_DTHE ;
	packet->dimx.data = MGS00_DRAWENV_DIMX ;
	packet->dimx.reg = GS_REG_DIMX ;
	packet->clamp.data = SCE_GS_SET_CLAMP( 1, 1, 0, 0, 0, 0 ) ;
	packet->clamp.reg = GS_REG_CLAMP_1 ;
	return &packet[ 1 ] ;
}

static MGS00_TEXTURE_STRIP_PACKET *screen_filter_make_texture_strip(
	MGS00_TEXTURE_STRIP_PACKET *packet, DG_TEX *texture,
	u_int textureWidth, int textureHeight, u_int drawWidth, int drawHeight,
	u_long64 alpha, u_long64 color, u_long64 tex1 )
{
	MGS00_SPRITE_PACKET	*sprite ;
	int			tileStep, halfStep, left, x1 ;
	u_int			tileCount, tile, uv, x0, y0, y1 ;
	float			coord ;

	screen_filter_make_texture_state( &packet->state ) ;
	packet->state.tex1.data = tex1 ;
	packet->state.tex0.data = texture->tex_trans.tex0.data ;
	packet->state.clamp.data = texture->tex_trans.clamp.data ;
	tileStep = ( int )( drawWidth << 6 ) / ( int )textureWidth ;
	halfStep = tileStep / 2 ;
	left = halfStep - ( int )( drawWidth >> 1 ) ;
	tileCount = textureWidth >> 6 ;

	for( tile = 0 ; tile < tileCount ; tile++ ){
		coord = ( float )( left - halfStep ) + ( float )MGS00_GS_CENTER ;
		x0 = ( u_int )coord << 4 ;
		x1 = left + halfStep ;
		left += tileStep ;
		coord = ( float )x1 + ( float )MGS00_GS_CENTER ;
		x1 = ( int )( ( u_int )coord << 4 ) ;
		coord = ( float )( -( drawHeight / 2 ) ) +
			( float )MGS00_GS_CENTER ;
		y0 = ( u_int )coord << 4 ;
		coord = ( float )( drawHeight / 2 ) +
			( float )MGS00_GS_CENTER ;
		y1 = ( u_int )coord << 4 ;

		sprite = &packet->sprite[ tile ] ;
		screen_filter_make_sprite( sprite ) ;
		uv = tile * MGS00_TEXTURE_U_TILE ;
		sprite->alpha.data = alpha ;
		sprite->prim.data = MGS00_SPRITE_PRIM ;
		sprite->uv0.data = uv ;
		sprite->uv0.reg = GS_GIF_REG_UV ;
		sprite->rgba0.data = color ;
		sprite->xyz0.data = SCE_GS_SET_XYZ2( x0, y0, MGS00_GS_DEPTH ) ;
		sprite->uv1.data = SCE_GS_SET_UV(
			uv + MGS00_TEXTURE_U_TILE, textureHeight << 4 ) ;
		sprite->uv1.reg = GS_GIF_REG_UV ;
		sprite->rgba1.data = color ;
		sprite->xyz1.data = SCE_GS_SET_XYZ2(
			( u_int )x1, y1, MGS00_GS_DEPTH ) ;
	}
	return &packet[ 1 ] ;
}

static MGS00_WIDE_TEXTURE_STRIP_PACKET *screen_filter_make_wide_texture_strip(
	MGS00_WIDE_TEXTURE_STRIP_PACKET *packet, DG_TEX *texture,
	u_int textureWidth, int textureHeight, u_int drawWidth, int drawHeight,
	u_long64 alpha, u_long64 color, u_long64 tex1 )
{
	MGS00_SPRITE_PACKET	*sprite ;
	int			tileStep, halfStep, left, x1 ;
	u_int			tileCount, tile, uv, x0, y0, y1 ;
	float			coord ;

	screen_filter_make_texture_state( &packet->state ) ;
	packet->state.tex1.data = tex1 ;
	packet->state.tex0.data = texture->tex_trans.tex0.data ;
	packet->state.clamp.data = texture->tex_trans.clamp.data ;
	tileStep = ( int )( drawWidth << 6 ) / ( int )textureWidth ;
	halfStep = tileStep / 2 ;
	left = halfStep - ( int )( drawWidth >> 1 ) ;
	tileCount = textureWidth >> 6 ;

	for( tile = 0 ; tile < tileCount ; tile++ ){
		coord = ( float )( left - halfStep ) + ( float )MGS00_GS_CENTER ;
		x0 = ( u_int )coord << 4 ;
		x1 = left + halfStep ;
		left += tileStep ;
		coord = ( float )x1 + ( float )MGS00_GS_CENTER ;
		x1 = ( int )( ( u_int )coord << 4 ) ;
		coord = ( float )( -( drawHeight / 2 ) ) +
			( float )MGS00_GS_CENTER ;
		y0 = ( u_int )coord << 4 ;
		coord = ( float )( drawHeight / 2 ) +
			( float )MGS00_GS_CENTER ;
		y1 = ( u_int )coord << 4 ;

		sprite = &packet->sprite[ tile ] ;
		screen_filter_make_sprite( sprite ) ;
		uv = tile * MGS00_TEXTURE_U_TILE ;
		sprite->alpha.data = alpha ;
		sprite->prim.data = MGS00_SPRITE_PRIM ;
		sprite->uv0.data = uv ;
		sprite->uv0.reg = GS_GIF_REG_UV ;
		sprite->rgba0.data = color ;
		sprite->xyz0.data = SCE_GS_SET_XYZ2( x0, y0, MGS00_GS_DEPTH ) ;
		sprite->uv1.data = SCE_GS_SET_UV(
			uv + MGS00_TEXTURE_U_TILE, textureHeight << 4 ) ;
		sprite->uv1.reg = GS_GIF_REG_UV ;
		sprite->rgba1.data = color ;
		sprite->xyz1.data = SCE_GS_SET_XYZ2(
			( u_int )x1, y1, MGS00_GS_DEPTH ) ;
	}
	return &packet[ 1 ] ;
}
