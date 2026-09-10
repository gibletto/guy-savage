#ifndef GUY_SAVAGE_PC_GRAPHICS_H
#define GUY_SAVAGE_PC_GRAPHICS_H

#ifdef __cplusplus
extern "C" {
#endif

/* The PS2 DMAC channel register block.  Layout is pinned by the hardware the
   game was written for: dgd.p01.c still pokes chcr directly.  This is the only
   definition - libdg.h's DG_DMA_CHANNEL is a typedef of it, so the .c and .cpp
   sides of sceDmaGetChan cannot drift apart. */
typedef struct GS_DMA_CHANNEL {
	volatile unsigned int	chcr;
	unsigned int		reserved04[ 3 ];
	volatile void		*madr;
	unsigned int		reserved14[ 3 ];
	volatile unsigned int	qwc;
	unsigned int		reserved24[ 3 ];
	volatile void		*tadr;
	unsigned int		reserved34[ 3 ];
	volatile void		*asr0;
	unsigned int		reserved44[ 3 ];
	volatile void		*asr1;
	unsigned int		reserved54[ 11 ];
	volatile unsigned int	sadr;
	unsigned int		reserved84[ 3 ];
} GS_DMA_CHANNEL;

GS_DMA_CHANNEL *sceDmaGetChan( int channel );
void sceDmaSend( GS_DMA_CHANNEL *channel, void *tag );
int sceGsResetGraph( short mode, short interlace, short outputMode, short frameMode );
unsigned int sceGsSyncPath( int mode, unsigned int timeout );

void GS_NativeGraphicsReset( void );

/* The frame gate.  The host loop opens one frame per display period and waits
   for the game thread to hand it back, so one host frame is one game frame. */
void GS_NativeGraphicsOpenFrame( void );
int GS_NativeGraphicsWaitFrameEnd( unsigned int milliseconds );
void GS_NativeGraphicsTakeFrame( void );

#ifdef __cplusplus
}
#endif

#endif
