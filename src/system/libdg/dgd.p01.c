#include "mgs_type.h"
#include "libdg.h"
#include "pc_graphics.h"
#include "camera.h"
#include "pc_memory.h"
#include <string.h>

#define DG_DISPLAY_BASE			0x001bf9ff02000000ULL
#define DG_DISPLAY_X_OFFSET		0x27c
#define DG_DISPLAY_X_SCALE		5
#define DG_DISPLAY_Y_OFFSET		50
#define DG_GIF_DMA_CHANNEL		2
#define DG_VRAM_CLEAR_WIDTH		512
#define DG_VRAM_CLEAR_HEIGHT		128
#define DG_VRAM_CLEAR_PASSES		16
#define DG_VRAM_CLEAR_WORK_ADDR		0x00801000u
#define DG_VRAM_CLEAR_WORK_SIZE		0x00040000u

typedef union _DG_VRAM_CLEAR_WORK {
	GS_QWORD	raw[ 128 ] ;
	struct {
		DG_LOADIMAGE	image ;
		DG_DMATAG	end ;
	} chain ;
} DG_VRAM_CLEAR_WORK ;

typedef char DG_VRAM_CLEAR_WORK_size_check[
	sizeof( DG_VRAM_CLEAR_WORK ) == 0x800 ? 1 : -1 ] ;

static DECL_ALIGN16 u_char DG_NativeVramClearMemory[ DG_VRAM_CLEAR_WORK_SIZE ] ;

int		DG_TickCount ;
u_long64	DG_GSDisplay1 ;
u_long64	DG_GSDisplay2 ;

void DG_FrameEndAct( void *work )
{
	( void )work ;
	DG_EndFrame() ;
}

void DG_FrameStartAct( void *work )
{
	( void )work ;

	/* The frame boundary the PS2 took as a vblank interrupt: the host loop
	   opens one per display period and the game takes exactly one. */
	GS_NativeGraphicsTakeFrame() ;
	DG_TickCount++ ;
	DG_StartFrame() ;
}

void DG_ResetChanlSystem( int mode )
{
	( void )mode ;
}

void DG_ResetSystem( void )
{
	while( DG_DmaCheckEnd() == 0 ) ;
	DG_InitLightSystem() ;
	DG_InitFrameSystem() ;
	CAM_Renumber() ;
	CAM_ClearDirtyFlags() ;
	DG_InitFrameHook( 0 ) ;
	DG_FrameSkipCount = 1 ;
	DG_ResetChanlSystem( 0 ) ;
}

void DG_StartDaemon( void )
{
	sceGsResetGraph( 0, 1, 2, 0 ) ;
	DG_SetDisplayOffset( 0, 0, 0 ) ;
	DG_DmaReset() ;
	CAM_InitDefaults() ;
	DG_InitFrameSystem() ;
	DG_ResetSystem() ;
}

void DG_VramClear( void )
{
	DG_VRAM_CLEAR_WORK	dma_buffer ;
	DG_DMATAG		*tag ;
	void		*mem_addr ;
	int		i ;

	DBG_Printf( "vram clear start!!\n" ) ;
	while( sceGsSyncPath( 0, 0 ) ) ;
	sceDmaGetChan( DG_GIF_DMA_CHANNEL )->chcr &= ~GS_DMAC_CHCR_TTE ;

	mem_addr = DG_NativeVramClearMemory ;
	memset( mem_addr, 0, DG_VRAM_CLEAR_WORK_SIZE ) ;

	for( i = 0 ; i < DG_VRAM_CLEAR_PASSES ; i++ ){

		tag = DG_MakeLoadImagePacket( &dma_buffer.chain.image, SCE_GS_PSMCT32,
			DG_VRAM_CLEAR_WIDTH,
			DG_VRAM_CLEAR_HEIGHT, DG_VRAM_CLEAR_WIDTH * DG_VRAM_CLEAR_HEIGHT * i,
			DG_VRAM_CLEAR_WIDTH, mem_addr ) ;

		tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_END, 0 ) ;
		tag->vif[ 0 ] = GS_VIF_CODE( 0, 0, GS_VIF_CMD_NOP, 0 ) ;
		tag->vif[ 1 ] = GS_VIF_CODE( 0, 0, GS_VIF_CMD_NOP, 0 ) ;

		FlushCache( 0 ) ;
		sceDmaSend( sceDmaGetChan( DG_GIF_DMA_CHANNEL ),
			&dma_buffer.chain.image ) ;
		while( sceGsSyncPath( 0, 0 ) ) ;
	}
	DBG_Printf( "vram clear end!!\n" ) ;
}

void DG_SetDisplayOffset( int x, int y, int flag )
{
	u_long64	displayX ;

	displayX = DG_DISPLAY_X_OFFSET + x * DG_DISPLAY_X_SCALE ;
	DG_GSDisplay1 = DG_DISPLAY_BASE |
		( ( u_long64 )( y + DG_DISPLAY_Y_OFFSET ) << 12 ) | displayX ;
	DG_GSDisplay2 = DG_DISPLAY_BASE |
		( ( u_long64 )( y + DG_DISPLAY_Y_OFFSET + 1 ) << 12 ) | displayX ;

	if( flag & 1 ){
		DG_GSDisplay2 = DG_GSDisplay1 ;
	}
}

void DG_SyncFrame( void *work )
{
	DG_FrameStartAct( work ) ;
	CAM_ResetPriority() ;
}
