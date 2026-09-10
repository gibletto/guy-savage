#include "color_fade.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libgcl/libgcl.h"
#include "libgv.h"

#define MGS00_FADE_COUNT		2
#define MGS00_FADE_PACKET_COUNT		2
#define MGS00_FADE_STRIP_COUNT		16
#define MGS00_FADE_STRIP_REG_COUNT	4
#define MGS00_FADE_STATE_REG_COUNT	6
#define MGS00_FADE_GIF_LOOP_COUNT	( MGS00_FADE_STATE_REG_COUNT + \
	MGS00_FADE_STRIP_COUNT * MGS00_FADE_STRIP_REG_COUNT )
#define MGS00_FADE_DIRECT_QWC		( MGS00_FADE_GIF_LOOP_COUNT + 1 )

#define MGS00_FADE_ACTOR_KIND		2
#define MGS00_FADE_ACTOR_PRIORITY	0x80
#define MGS00_FADE_DMAPACK_FLAG		2
#define MGS00_FADE_DMAPACK_PHASE	3
#define MGS00_FADE_DMAPACK_PRIORITY	255
#define MGS00_FADE_CAMERA_ID		1

#define MGS00_FADE_COMPLETE		0x1000
#define MGS00_FADE_EXEC_PROC		0x0001

#define MGS00_FADE_MAX_RGB		255.0F
#define MGS00_FADE_MAX_ALPHA		128.0F
#define MGS00_FADE_COLOR_Q		0xfe000000U
#define MGS00_FADE_RGBAQ( _color ) \
	SCE_GS_SET_RGBAQ( \
		( u_long64 )( _color )->vx, ( u_long64 )( _color )->vy, \
		( u_long64 )( _color )->vz, ( u_long64 )( _color )->vw, \
		MGS00_FADE_COLOR_Q )

#define MGS00_FADE_TEXTURE_WIDTH	8
#define MGS00_FADE_TEXTURE_LOG2_WIDTH	10
#define MGS00_FADE_TEXTURE_LOG2_HEIGHT	10
#define MGS00_FADE_FRAME_TBP		0x1000
#define MGS00_FADE_RECT_DIRECT_QWC	8

#define MGS00_FADE_UV_LEFT		8
#define MGS00_FADE_UV_TOP		8
#define MGS00_FADE_UV_BOTTOM		0x1c00
#define MGS00_FADE_X_LEFT		0x7000
#define MGS00_FADE_Y_TOP		0x7200
#define MGS00_FADE_Y_BOTTOM		0x8e00
#define MGS00_FADE_STRIP_WIDTH		0x0200

static u_long ColorFadeHandle ;

typedef struct _MGS00_FADE_SLOT {
	FVECTOR color ;
	FVECTOR delta ;
	u_long64 *packet[ MGS00_FADE_PACKET_COUNT ] ;
	int time ;
	int done ;
} MGS00_FADE_SLOT ;

typedef struct _MGS00_FADE_DRAW_PACKET {
	GS_GIFTAG giftag ;
	GS_GSREG state[ MGS00_FADE_STATE_REG_COUNT ] ;
	GS_GSREG strip[ MGS00_FADE_STRIP_COUNT ][
		MGS00_FADE_STRIP_REG_COUNT ] ;
} MGS00_FADE_DRAW_PACKET ;

typedef struct _MGS00_FADE_SCREEN_DRAW {
	GS_DMATAG direct ;
	MGS00_FADE_DRAW_PACKET draw ;
	GS_DMATAG end ;
} MGS00_FADE_SCREEN_DRAW ;

typedef struct _MGS00_FADE_RECT_DRAW_PACKET {
	GS_GIFTAG	giftag ;
	GS_GSREG	state[ 7 ] ;
} MGS00_FADE_RECT_DRAW_PACKET ;

typedef struct _MGS00_FADE_RECT_SCREEN_DRAW {
	GS_DMATAG			direct ;
	MGS00_FADE_RECT_DRAW_PACKET	draw ;
} MGS00_FADE_RECT_SCREEN_DRAW ;

typedef struct _MGS00_FADE_WORK {
	ACT_NODE actor ;
	MGS00_FADE_SLOT fade[ MGS00_FADE_COUNT ] ;
	DG_DMAPACK *dmapack[ MGS00_FADE_COUNT ] ;
	MGS00_FADE_SCREEN_DRAW *packetMem[ MGS00_FADE_COUNT ] ;
	int flags ;
	int proc ;
	int reservedb8[ 2 ] ;
} MGS00_FADE_WORK ;

typedef char mgs00_fade_slot_size_check[
	sizeof( MGS00_FADE_SLOT ) == 0x20 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_fade_draw_packet_size_check[
	sizeof( MGS00_FADE_DRAW_PACKET ) == 0x470 ? 1 : -1 ] ;
typedef char mgs00_fade_screen_draw_size_check[
	sizeof( MGS00_FADE_SCREEN_DRAW ) == 0x490 ? 1 : -1 ] ;
typedef char mgs00_fade_rect_size_check[
	sizeof( MGS00_FADE_RECT_DRAW_PACKET ) == 0x80 &&
	sizeof( MGS00_FADE_RECT_SCREEN_DRAW ) == 0x90 ? 1 : -1 ] ;
typedef char mgs00_fade_work_size_check[
	sizeof( MGS00_FADE_WORK ) == 0x60 + 24 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_fade_work_offset_check[
	offsetof( MGS00_FADE_WORK, fade ) == 0x10 + 12 * sizeof( void * ) &&
	offsetof( MGS00_FADE_WORK, dmapack ) == 0x50 + 20 * sizeof( void * ) &&
	offsetof( MGS00_FADE_WORK, packetMem ) == 0x50 + 22 * sizeof( void * ) &&
	offsetof( MGS00_FADE_WORK, flags ) == 0x50 + 24 * sizeof( void * ) &&
	offsetof( MGS00_FADE_WORK, proc ) == 0x54 + 24 * sizeof( void * ) ? 1 : -1 ] ;

static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;

static ACT_VTABLE const ColorFadeVtable = {
	.destroy = Die,
	.update = Act
} ;

static void ColorFadeConstruct( MGS00_FADE_WORK *work )
{
	int i ;

	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &ColorFadeVtable ;
	for( i = 0 ; i < MGS00_FADE_COUNT ; i++ ){
		work->packetMem[ i ] = NULL ;
		work->dmapack[ i ] = NULL ;
	}
}

void MGS00_ResetColorFadeData( void )
{
	ColorFadeHandle = 0 ;
}

static void make_screen_strips( GS_GSREG *packet,
	u_int depth )
{
	int i ;
	u_int u ;
	u_int x ;

	u = MGS00_FADE_UV_LEFT ;
	x = MGS00_FADE_X_LEFT ;
	for( i = 0 ; i < MGS00_FADE_STRIP_COUNT ; i++ ){
		packet[ 0 ].data = SCE_GS_SET_UV( u, MGS00_FADE_UV_TOP ) ;
		packet[ 0 ].reg = GS_GIF_REG_UV ;
		packet[ 1 ].data = SCE_GS_SET_XYZ2(
			x, MGS00_FADE_Y_TOP, depth ) ;
		packet[ 1 ].reg = GS_GIF_REG_XYZ3 ;

		u += MGS00_FADE_STRIP_WIDTH ;
		x += MGS00_FADE_STRIP_WIDTH ;
		packet[ 2 ].data = SCE_GS_SET_UV( u, MGS00_FADE_UV_BOTTOM ) ;
		packet[ 2 ].reg = GS_GIF_REG_UV ;
		packet[ 3 ].data = SCE_GS_SET_XYZ2(
			x, MGS00_FADE_Y_BOTTOM, depth ) ;
		packet[ 3 ].reg = GS_GIF_REG_XYZ2 ;
		packet += MGS00_FADE_STRIP_REG_COUNT ;
	}
}

static GS_DMATAG *make_screen_draw( MGS00_FADE_DRAW_PACKET *packet,
	u_long64 prim, u_long64 alpha, u_long64 rgbaq, u_long64 tex0,
	u_long64 test, u_long64 clamp, u_int depth )
{
	packet->giftag.tag = SCE_GIF_SET_TAG( MGS00_FADE_GIF_LOOP_COUNT,
		1, 0, 0, SCE_GIF_PACKED, 1 ) ;
	packet->giftag.regs = GS_GIF_REG_AD ;

	packet->state[ 0 ].data = alpha ;
	packet->state[ 0 ].reg = GS_REG_ALPHA_1 ;
	packet->state[ 1 ].data = tex0 ;
	packet->state[ 1 ].reg = GS_GIF_REG_TEX0_1 ;
	packet->state[ 2 ].data = test ;
	packet->state[ 2 ].reg = GS_REG_TEST_1 ;
	packet->state[ 3 ].data = clamp ;
	packet->state[ 3 ].reg = GS_REG_CLAMP_1 ;
	packet->state[ 4 ].data = prim ;
	packet->state[ 4 ].reg = GS_GIF_REG_PRIM ;
	packet->state[ 5 ].data = rgbaq ;
	packet->state[ 5 ].reg = GS_GIF_REG_RGBAQ ;

	make_screen_strips( &packet->strip[ 0 ][ 0 ], depth ) ;
	return ( GS_DMATAG * )( packet + 1 ) ;
}

static void Act( void *actorContext )
{
	MGS00_FADE_WORK *work = actorContext ;

	MGS00_FADE_SLOT *fade ;
	u_long64 *rgbaq ;
	int done ;
	int i ;

	if( work->flags & MGS00_FADE_COMPLETE ){
		if( ( work->flags & MGS00_FADE_EXEC_PROC ) == 0 ) return ;

		work->flags &= ~MGS00_FADE_EXEC_PROC ;
		if( work->proc == 0 ) return ;
		GCL_ExecProc( work->proc, NULL ) ;
		DBG_Printf( "~~~~~ exec & reset." ) ;
		return ;
	}

	done = 0 ;
	for( i = 0 ; i < MGS00_FADE_COUNT ; i++ ){
		fade = &work->fade[ i ] ;
		if( fade->done ){
			done++ ;
			continue ;
		}

		fade->color.vx += fade->delta.vx ;
		fade->color.vy += fade->delta.vy ;
		fade->color.vz += fade->delta.vz ;
		fade->color.vw += fade->delta.vw ;

		if( fade->color.vx < 0.0F ) fade->color.vx = 0.0F ;
		if( fade->color.vy < 0.0F ) fade->color.vy = 0.0F ;
		if( fade->color.vz < 0.0F ) fade->color.vz = 0.0F ;
		if( fade->color.vw < 0.0F ) fade->color.vw = 0.0F ;
		if( fade->color.vx > MGS00_FADE_MAX_RGB )
			fade->color.vx = MGS00_FADE_MAX_RGB ;
		if( fade->color.vy > MGS00_FADE_MAX_RGB )
			fade->color.vy = MGS00_FADE_MAX_RGB ;
		if( fade->color.vz > MGS00_FADE_MAX_RGB )
			fade->color.vz = MGS00_FADE_MAX_RGB ;
		if( fade->color.vw > MGS00_FADE_MAX_ALPHA )
			fade->color.vw = MGS00_FADE_MAX_ALPHA ;

		rgbaq = fade->packet[ DG_Clock ] ;
		*rgbaq = MGS00_FADE_RGBAQ( &fade->color ) ;
		fade->time-- ;
		if( fade->time <= 0 ) fade->done = 1 ;
	}

	if( done >= MGS00_FADE_COUNT ) work->flags |= MGS00_FADE_COMPLETE ;
}

static void free_packets( MGS00_FADE_WORK *work )
{
	int i ;

	for( i = 0 ; i < MGS00_FADE_COUNT ; i++ ){
		if( work->packetMem[ i ] != NULL ) MEM_Free( work->packetMem[ i ] ) ;
		if( work->dmapack[ i ] != NULL ){
			DG_DequeueDmapack( work->dmapack[ i ] ) ;
			DG_FreeDmapack( work->dmapack[ i ] ) ;
		}
	}
	ColorFadeHandle = 0 ;
}

static int initialize( MGS00_FADE_WORK *work )
{
	MGS00_FADE_SCREEN_DRAW *packet ;
	MGS00_FADE_SLOT *fade ;
	DG_DMAPACK *dmapack ;
	u_long64 color ;
	u_long64 tex0 ;
	int frame ;
	int i ;

	for( i = 0 ; i < MGS00_FADE_COUNT ; i++ ){
		fade = &work->fade[ i ] ;
		fade->color.vx = 0.0F ;
		fade->color.vy = 0.0F ;
		fade->color.vz = 0.0F ;
		fade->color.vw = 0.0F ;
		fade->delta.vx = 0.0F ;
		fade->delta.vy = 0.0F ;
		fade->delta.vz = 0.0F ;
		fade->delta.vw = 0.0F ;
		fade->time = 0 ;
		fade->done = 1 ;

		packet = ( MGS00_FADE_SCREEN_DRAW * )MEM_Alloc(
			sizeof( MGS00_FADE_SCREEN_DRAW ) * MGS00_FADE_PACKET_COUNT,
			2, 0x10 ) ;
		work->packetMem[ i ] = packet ;
		if( packet == NULL ) return -1 ;

		dmapack = DG_MakeDmapack2( MGS00_FADE_DMAPACK_FLAG,
			MGS00_FADE_DMAPACK_PHASE, MGS00_FADE_DMAPACK_PRIORITY ) ;
		work->dmapack[ i ] = dmapack ;
		if( dmapack == NULL ){
			DBG_Printf( "ERR!! MAKE DMAPACK!!\n" ) ;
			return -1 ;
		}
		DG_QueueDmapack( dmapack, MGS00_FADE_CAMERA_ID ) ;
		dmapack->packet[ 1 ] = &packet[ 1 ] ;
		dmapack->packet[ 0 ] = &packet[ 0 ] ;

		for( frame = 0 ; frame < MGS00_FADE_PACKET_COUNT ; frame++ ){
			packet[ frame ].direct.qwcTag = GS_DMA_TAG(
				GS_DMA_ID_CNT, MGS00_FADE_DIRECT_QWC ) ;
			packet[ frame ].direct.addr = 0 ;
			packet[ frame ].direct.vif[ 0 ] = 0 ;
			packet[ frame ].direct.vif[ 1 ] = SCE_VIF1_SET_DIRECT(
				MGS00_FADE_DIRECT_QWC, 0 ) ;

			fade->packet[ frame ] =
				&packet[ frame ].draw.state[ 5 ].data ;
			color = MGS00_FADE_RGBAQ( &fade->color ) ;
			tex0 = SCE_GS_SET_TEX0(
				frame == 0 ? MGS00_FADE_FRAME_TBP : 0,
				MGS00_FADE_TEXTURE_WIDTH, SCE_GS_PSMCT32,
				MGS00_FADE_TEXTURE_LOG2_WIDTH,
				MGS00_FADE_TEXTURE_LOG2_HEIGHT,
				0, 0, 0, 0, 0, 0, 0 ) ;
			make_screen_draw( &packet[ frame ].draw,
				SCE_GS_SET_PRIM( SCE_GS_PRIM_SPRITE,
					0, 0, 0, 1, 0, 1, 0, 0 ),
				SCE_GS_SET_ALPHA( 0, 1, 0, 1, 0xff ),
				color, tex0,
				SCE_GS_SET_TEST( 0, 0, 0, 0, 0, 0, 1, 1 ),
				SCE_GS_SET_CLAMP( 0, 0, 0, 0x200, 0, 0x1c0 ),
				0 ) ;

			packet[ frame ].end.qwcTag = GS_DMA_TAG( GS_DMA_ID_END, 0 ) ;
			packet[ frame ].end.addr = 0 ;
			packet[ frame ].end.vif[ 0 ] = 0 ;
			packet[ frame ].end.vif[ 1 ] = 0 ;
		}
	}

	work->proc = 0 ;
	work->flags = MGS00_FADE_COMPLETE ;
	return 0 ;
}

static u_long new_color_fade( void )
{
	MGS00_FADE_WORK *work ;
	u_long handle ;

	if( ColorFadeHandle != 0 ) return ColorFadeHandle ;

	work = ( MGS00_FADE_WORK * )MEM_Alloc(
		sizeof( MGS00_FADE_WORK ), 2, 0x10 ) ;
	if( work != NULL ){
		ColorFadeConstruct( work ) ;
	}
	if( work == NULL ){
		ColorFadeHandle = 0 ;
		return ColorFadeHandle ;
	}

	handle = ACT_CreateNode( &work->actor, MGS00_FADE_ACTOR_KIND,
		MGS00_FADE_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
	}else if( initialize( work ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		handle = 0 ;
	}

	ColorFadeHandle = handle ;
	return ColorFadeHandle ;
}

static void set_color_fade( int index, u_int start, u_int target,
	int alpha, int time, int proc )
{
	MGS00_FADE_WORK *work ;
	MGS00_FADE_SLOT *fade ;
	float scale ;

	if( ColorFadeHandle == 0 ) new_color_fade() ;
	work = ( MGS00_FADE_WORK * )ACT_ResolveHandle( ColorFadeHandle ) ;
	if( work == NULL ){
		DBG_Printf( "fade char null...\n" ) ;
		return ;
	}

	fade = &work->fade[ index ] ;
	fade->color.vx = ( float )( start & 0xff ) ;
	fade->color.vy = ( float )( ( start >> 8 ) & 0xff ) ;
	fade->color.vz = ( float )( ( start >> 16 ) & 0xff ) ;
	fade->color.vw = ( float )( start >> 24 ) ;
	fade->time = time ;
	fade->done = 0 ;

	fade->delta.vx = ( float )( target & 0xff ) ;
	fade->delta.vy = ( float )( ( target >> 8 ) & 0xff ) ;
	fade->delta.vz = ( float )( ( target >> 16 ) & 0xff ) ;
	fade->delta.vw = ( float )alpha ;
	fade->delta.vx -= fade->color.vx ;
	fade->delta.vy -= fade->color.vy ;
	fade->delta.vz -= fade->color.vz ;
	fade->delta.vw -= fade->color.vw ;
	scale = 1.0F / ( float )time ;
	fade->delta.vx *= scale ;
	fade->delta.vy *= scale ;
	fade->delta.vz *= scale ;
	fade->delta.vw *= scale ;

	work->flags &= ~MGS00_FADE_COMPLETE ;
	work->proc = proc ;
	work->flags &= ~MGS00_FADE_EXEC_PROC ;
	if( proc != 0 ) work->flags |= MGS00_FADE_EXEC_PROC ;
}

int MGS00_NewColorFade( void )
{
	MGS00_FADE_WORK *work ;
	MGS00_FADE_SLOT *fade ;
	u_int start ;
	u_int target ;
	int index ;
	int red ;
	int green ;
	int blue ;
	int alpha ;
	int time ;
	int proc ;

	index = GCL_GetOptionValue( 'p', -1 ) ;
	start = 0 ;
	target = 0 ;
	if( ColorFadeHandle != 0 ){
		work = ( MGS00_FADE_WORK * )ACT_ResolveHandle( ColorFadeHandle ) ;
		if( work == NULL ){
			DBG_Printf( "fade char null...\n" ) ;
			return -1 ;
		}
		fade = &work->fade[ index ] ;
		start = ( ( u_int )( int )fade->color.vx & 0xff ) |
			( ( ( u_int )( int )fade->color.vy & 0xff ) << 8 ) |
			( ( ( u_int )( int )fade->color.vz & 0xff ) << 16 ) |
			( ( u_int )( int )fade->color.vw << 24 ) ;
		target = start ;
	}

	if( GCL_GetOption( 's' ) != NULL ){
		red = GCL_GetNextInt() ;
		green = GCL_GetNextInt() ;
		blue = GCL_GetNextInt() ;
		alpha = GCL_GetNextInt() ;
		start = ( ( u_int )red & 0xff ) |
			( ( ( u_int )green & 0xff ) << 8 ) |
			( ( ( u_int )blue & 0xff ) << 16 ) |
			( ( u_int )alpha << 24 ) ;
	}
	if( GCL_GetOption( 'c' ) != NULL ){
		red = GCL_GetNextInt() ;
		green = GCL_GetNextInt() ;
		blue = GCL_GetNextInt() ;
		target = ( ( u_int )red & 0xff ) |
			( ( ( u_int )green & 0xff ) << 8 ) |
			( ( ( u_int )blue & 0xff ) << 16 ) ;
	}

	alpha = GCL_GetOptionValue( 'a', 0 ) ;
	time = GCL_GetOptionValue( 't', 300 ) / 5 ;
	proc = GCL_GetOptionValue( 'e', 0 ) ;
	set_color_fade( index, start, target, alpha, time, proc ) ;
	return 0 ;
}

static void Die( void *actorContext,
	u_long flags )
{
	MGS00_FADE_WORK *work = actorContext ;

	work->actor.vtable = &ColorFadeVtable ;
	free_packets( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}
