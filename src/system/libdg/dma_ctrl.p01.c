#include "mgs_type.h"
#include "libdg.h"
#include "native_dma_bridge.h"
#include "pc_graphics.h"
#include <malloc.h>
#include <stdint.h>
#include <limits.h>

#define DG_PACKET_BASE			0x01b00000u
#define DG_PACKET_END			0x01f00000u
#define DG_PACKET_TOTAL_SIZE		0x00400000
#define DG_PACKET_DEFAULT_HALF		0x00200000
#define DG_PACKET_MARGIN_QWC		0x1000

GS_QWORD		*DG_DmaBuffer[ 2 ] ;
GS_QWORD		*DG_DmaBufferEnd[ 2 ] ;
DG_DMATASK_SCHEDULE	DG_DmaTaskSchedule[ 2 ] ;
DG_DMATASK_SCHEDULE	*DG_CurrentSchedule ;
DG_DMATASK_SCHEDULE	*DG_ExecSchedule ;
volatile int		DG_GsFinishFlag ;
u_int			DG_DmaStartTime ;
int			DG_Vif1DmaActive ;
int			DG_GifDmaActive ;
GS_QWORD		*DG_LastDmaAddr ;
GS_QWORD		*DG_CurrentDmaEnd ;
GS_QWORD		*DG_CurrentDmaAddr ;

static int		DG_PacketBufferSize = DG_PACKET_DEFAULT_HALF ;

typedef struct _DG_BOUNDED_TASK {
	DG_DMATASK_SCHEDULE *schedule ;
	DG_DMATASK previousTask ;
	GS_QWORD *start ;
	GS_QWORD *end ;
	GS_QWORD *payloadEnd ;
	int taskIndex ;
	u_long64 nativeOwner ;
} DG_BOUNDED_TASK ;

static DG_BOUNDED_TASK DG_BoundedTask ;

static u_char		*DG_NativePacketMemory ;
static DECL_ALIGN16 u_char DG_NativeScratchpadStorage[ GS_SCRATCHPAD_SIZE ] ;
u_char			*GS_NativeScratchpad = DG_NativeScratchpadStorage ;

typedef struct _DG_CLOSE_PACKET {
	DG_DMATAG	cnt ;
	DG_GIFTAG	giftag ;
	DG_GSREG	signal ;
	DG_GSREG	finish ;
	DG_DMATAG	end ;
	GS_QWORD	reserved[ 7 ] ;
} DG_CLOSE_PACKET ;

typedef struct _DG_CLOSE_STORE_PACKET {
	DG_DMATAG	cnt ;
	DG_GIFTAG	giftag ;
	DG_GSREG	signal ;
	DG_GSREG	finish ;
	DG_GSREG	busdir ;
	DG_DMATAG	end ;
	GS_QWORD	reserved[ 7 ] ;
} DG_CLOSE_STORE_PACKET ;

typedef struct _DG_FINISH_PACKET {
	DG_DMATAG	cnt ;
	DG_GIFTAG	giftag ;
	DG_GSREG	finish ;
} DG_FINISH_PACKET ;

typedef char DG_CLOSE_PACKET_size_check[ sizeof( DG_CLOSE_PACKET ) == 0xc0 ? 1 : -1 ] ;
typedef char DG_CLOSE_STORE_PACKET_size_check[ sizeof( DG_CLOSE_STORE_PACKET ) == 0xd0 ? 1 : -1 ] ;
typedef char DG_FINISH_PACKET_size_check[ sizeof( DG_FINISH_PACKET ) == 0x30 ? 1 : -1 ] ;

static void DG_WriteDmaTaskTrailer( DG_DMATASK const *task ) ;

static void DG_WriteFinishPacket( void ) __attribute__(( used )) ;

int DG_IsPacketMemoryResized( void )
{
	return DG_PacketBufferSize != DG_PACKET_DEFAULT_HALF ;
}

int DG_CheckPacketMemoryUsage( int percent )
{
	int	freeSize ;
	int	usedLimit ;

	if( ( uintptr_t )DG_CurrentDmaEnd < ( uintptr_t )DG_CurrentDmaAddr ){
		return 0 ;
	}

	freeSize = ( int )( ( uintptr_t )DG_CurrentDmaEnd -
		( uintptr_t )DG_CurrentDmaAddr ) ;
	usedLimit = ( int )( ( float )( DG_PacketBufferSize * percent ) * 0.01f ) ;
	return freeSize >= DG_PacketBufferSize - usedLimit ;
}

void DG_DmaReset( void )
{
	GS_NativeRenderCancelDmaTaskConversion() ;
	DG_BoundedTask.schedule = NULL ;
	if( DG_NativePacketMemory == NULL ){
		DG_NativePacketMemory = ( u_char * )_aligned_malloc(
			DG_PACKET_TOTAL_SIZE, 128 ) ;
	}
	DG_DmaBuffer[ 0 ] = ( GS_QWORD * )DG_NativePacketMemory ;
	DG_DmaBuffer[ 1 ] = ( GS_QWORD * )(
		DG_NativePacketMemory + DG_PACKET_DEFAULT_HALF ) ;
	DG_DmaBufferEnd[ 0 ] = DG_DmaBuffer[ 1 ] ;
	DG_DmaBufferEnd[ 1 ] = ( GS_QWORD * )(
		DG_NativePacketMemory + DG_PACKET_TOTAL_SIZE ) ;
	DG_CurrentDmaAddr = DG_DmaBuffer[ 0 ] ;
	DG_CurrentDmaEnd = ( GS_QWORD * )(
		( u_char * )DG_DmaBufferEnd[ 0 ] - 0x10000 ) ;

	DG_CurrentSchedule = &DG_DmaTaskSchedule[ 0 ] ;
	DG_ExecSchedule = &DG_DmaTaskSchedule[ 1 ] ;
	DG_GsFinishFlag = 1 ;
	DG_Vif1DmaActive = 0 ;
	DG_GifDmaActive = 0 ;

	DG_DmaTaskSchedule[ 0 ].n_task = 0 ;
	DG_DmaTaskSchedule[ 0 ].next_task = 0 ;
	DG_DmaTaskSchedule[ 0 ].completed_task = 0 ;
	DG_DmaTaskSchedule[ 0 ].terminate_flag = 0 ;
	DG_DmaTaskSchedule[ 1 ].n_task = 0 ;
	DG_DmaTaskSchedule[ 1 ].next_task = 0 ;
	DG_DmaTaskSchedule[ 1 ].completed_task = 0 ;
	DG_DmaTaskSchedule[ 1 ].terminate_flag = 0 ;
}

void DG_DmaClearBuffer( int which )
{
	DG_BoundedTask.schedule = NULL ;
	DG_LastDmaAddr = DG_CurrentDmaAddr ;
	DG_CurrentDmaAddr = DG_DmaBuffer[ which ] ;
	DG_CurrentDmaEnd = DG_DmaBufferEnd[ which ] - DG_PACKET_MARGIN_QWC ;
	DG_CurrentSchedule = &DG_DmaTaskSchedule[ which ] ;
	DG_CurrentSchedule->terminate_flag = 0 ;
	DG_CurrentSchedule->n_task = 0 ;
	DG_CurrentSchedule->next_task = 0 ;
	DG_CurrentSchedule->completed_task = 0 ;
	GS_NativeRenderBeginDmaFrame( which ) ;
}

void DG_DmaStartChain( int which )
{
	DG_ExecSchedule = &DG_DmaTaskSchedule[ which ] ;
	GS_NativeRenderPublishDmaFrame( which ) ;
	DG_ExecSchedule->next_task = DG_ExecSchedule->n_task ;
	DG_ExecSchedule->completed_task = DG_ExecSchedule->n_task ;
	DG_GsFinishFlag = 1 ;
	DG_Vif1DmaActive = 0 ;
	DG_GifDmaActive = 0 ;
}

void DG_DmaSkipBuffer( int which )
{
	DG_DMATASK_SCHEDULE	*schedule ;

	schedule = &DG_DmaTaskSchedule[ which ] ;
	DG_DmaStartTime = DG_TickCount ;
	schedule->next_task = schedule->n_task ;
	DG_GsFinishFlag = 1 ;
	DG_ExecSchedule = schedule ;
}

int DG_DmaCheckEnd( void )
{
	if( DG_GsFinishFlag != 0 && DG_GifDmaActive == 0 && DG_Vif1DmaActive == 0 ){
		return 1 ;
	}

	if( ( int )( DG_TickCount - DG_DmaStartTime ) >= 61 ){
		DG_DumpDmaStatus() ;
	}
	return 0 ;
}

void *DG_OpenDmaTask( int type, void *addr, int size )
{
	DG_DMATASK	*task ;

	task = &DG_CurrentSchedule->task_list[ DG_CurrentSchedule->n_task ] ;
	task->dma_type = type ;
	task->dma_ptr = DG_CurrentDmaAddr ;
	task->store_addr = addr ;
	task->store_qwc = size ;
	DG_CurrentSchedule->n_task++ ;
	GS_NativeRenderSetDmaTraceFrame( ACT_FrameCount ) ;
	GS_NativeRenderBeginDmaTaskConversion() ;
	return task->dma_ptr ;
}

int DG_OpenDmaTaskBounded( int type, void *addr, int size, GS_QWORD **payloadEnd )
{
	uintptr_t start = ( uintptr_t )DG_CurrentDmaAddr ;
	uintptr_t end = ( uintptr_t )DG_CurrentDmaEnd ;
	size_t trailerSize = type == DG_DMA_STORE ?
		sizeof( DG_CLOSE_STORE_PACKET ) : sizeof( DG_CLOSE_PACKET ) ;
	int index ;
	DG_DMATASK previous ;

	if( payloadEnd == NULL || DG_BoundedTask.schedule != NULL ||
		( DG_CurrentSchedule != &DG_DmaTaskSchedule[ 0 ] &&
		DG_CurrentSchedule != &DG_DmaTaskSchedule[ 1 ] ) ||
		type < DG_DMA_VIF1 || type > DG_DMA_STORE || size < 0 ||
		size > INT_MAX / ( int )sizeof( GS_QWORD ) || start == 0 ||
		( start & 15 ) != 0 || ( end & 15 ) != 0 || end < start ||
		end - start < trailerSize || end - start > INT_MAX ) return 0 ;
	index = DG_CurrentSchedule->n_task ;
	if( index < 0 || index >= DG_MAX_DMATASK ) return 0 ;
	previous = DG_CurrentSchedule->task_list[ index ] ;
	DG_OpenDmaTask( type, addr, size ) ;
	if( !GS_NativeRenderBeginDmaTaskTransaction( &DG_BoundedTask.nativeOwner ) ){
		GS_NativeRenderCancelDmaTaskConversion() ;
		DG_CurrentSchedule->n_task = index ;
		DG_CurrentSchedule->task_list[ index ] = previous ;
		return 0 ;
	}
	DG_BoundedTask.schedule = DG_CurrentSchedule ;
	DG_BoundedTask.previousTask = previous ;
	DG_BoundedTask.taskIndex = index ;
	DG_BoundedTask.start = DG_CurrentDmaAddr ;
	DG_BoundedTask.end = DG_CurrentDmaEnd ;
	DG_BoundedTask.payloadEnd = DG_CurrentDmaEnd - trailerSize / sizeof( GS_QWORD ) ;
	*payloadEnd = DG_BoundedTask.payloadEnd ;
	return 1 ;
}

int DG_CloseDmaTaskBounded( int failed )
{
	uintptr_t current = ( uintptr_t )DG_CurrentDmaAddr ;

	if( !GS_NativeRenderOwnsDmaTaskTransaction( DG_BoundedTask.nativeOwner ) ||
		DG_BoundedTask.schedule == NULL || DG_CurrentSchedule != DG_BoundedTask.schedule ||
		DG_CurrentSchedule->n_task != DG_BoundedTask.taskIndex + 1 ||
		DG_CurrentSchedule->task_list[ DG_BoundedTask.taskIndex ].dma_ptr != DG_BoundedTask.start ||
		DG_CurrentDmaEnd != DG_BoundedTask.end ) return 0 ;
	if( ( current & 15 ) != 0 || current < ( uintptr_t )DG_BoundedTask.start ||
		current > ( uintptr_t )DG_BoundedTask.payloadEnd ) failed = 1 ;
	if( !failed && GS_NativeRenderCommitDmaTaskTransaction() ){
		DG_BoundedTask.schedule = NULL ;
		DG_CloseDmaTask() ;
		return 1 ;
	}
	if( !GS_NativeRenderAbortDmaTaskTransaction() ){
		GS_NativeRenderCancelDmaTaskConversion() ;
	}
	DG_CurrentSchedule->task_list[ DG_BoundedTask.taskIndex ] = DG_BoundedTask.previousTask ;
	DG_CurrentSchedule->n_task = DG_BoundedTask.taskIndex ;
	DG_CurrentDmaAddr = DG_BoundedTask.start ;
	DG_BoundedTask.schedule = NULL ;
	return 0 ;
}

int DG_CloseRawDmaTaskBounded( int failed )
{
	uintptr_t current = ( uintptr_t )DG_CurrentDmaAddr ;
	DG_DMATASK const *task ;

	if( !GS_NativeRenderOwnsDmaTaskTransaction( DG_BoundedTask.nativeOwner ) ||
		DG_BoundedTask.schedule == NULL || DG_CurrentSchedule != DG_BoundedTask.schedule ||
		DG_CurrentSchedule->n_task != DG_BoundedTask.taskIndex + 1 ||
		DG_CurrentSchedule->task_list[ DG_BoundedTask.taskIndex ].dma_ptr != DG_BoundedTask.start ||
		DG_CurrentDmaEnd != DG_BoundedTask.end ) return 0 ;
	if( ( current & 15 ) != 0 || current < ( uintptr_t )DG_BoundedTask.start ||
		current > ( uintptr_t )DG_BoundedTask.payloadEnd ) failed = 1 ;
	if( !failed ){
		task = &DG_CurrentSchedule->task_list[ DG_BoundedTask.taskIndex ] ;
		DG_WriteDmaTaskTrailer( task ) ;
		if( GS_NativeRenderQueueRawDmaTaskTransaction( DG_BoundedTask.nativeOwner,
			task->dma_type, task->dma_ptr,
			( int )( ( u_char * )DG_CurrentDmaAddr - ( u_char * )task->dma_ptr ),
			task->store_addr, task->store_qwc ) &&
			GS_NativeRenderCommitRawDmaTaskTransaction( DG_BoundedTask.nativeOwner ) ){
			DG_BoundedTask.schedule = NULL ;
			return 1 ;
		}
	}
	if( !GS_NativeRenderAbortDmaTaskTransaction() ){
		GS_NativeRenderCancelDmaTaskConversion() ;
	}
	DG_CurrentSchedule->task_list[ DG_BoundedTask.taskIndex ] = DG_BoundedTask.previousTask ;
	DG_CurrentSchedule->n_task = DG_BoundedTask.taskIndex ;
	DG_CurrentDmaAddr = DG_BoundedTask.start ;
	DG_BoundedTask.schedule = NULL ;
	return 0 ;
}

static void DG_WriteDmaTaskTrailer( DG_DMATASK const *task )
{
	if( task->dma_type == DG_DMA_STORE ){
		DG_CLOSE_STORE_PACKET	*packet ;

		packet = ( DG_CLOSE_STORE_PACKET * )DG_CurrentDmaAddr ;
		packet->cnt.qwcTag = 0x10000004 ;
		packet->cnt.vif[ 0 ] = 0x11000000 ;
		packet->cnt.vif[ 1 ] = 0x50000004 ;
		packet->giftag.tag = 0x1000000000008003ULL ;
		packet->giftag.regs = 0x0e ;
		packet->signal.data = 0 ;
		packet->signal.reg = GS_REG_SIGNAL ;
		packet->finish.data = 0 ;
		packet->finish.reg = GS_REG_FINISH ;
		packet->busdir.data = 1 ;
		packet->busdir.reg = GS_REG_TRXDIR ;
		packet->end.qwcTag = 0x70000000 ;
		packet->end.vif[ 0 ] = 0 ;
		packet->end.vif[ 1 ] = 0 ;
		DG_CurrentDmaAddr = ( GS_QWORD * )( packet + 1 ) ;
	}else{
		DG_CLOSE_PACKET	*packet ;

		packet = ( DG_CLOSE_PACKET * )DG_CurrentDmaAddr ;
		packet->cnt.qwcTag = 0x10000003 ;
		packet->cnt.vif[ 0 ] = 0x11000000 ;
		packet->cnt.vif[ 1 ] = 0x50000003 ;
		packet->giftag.tag = 0x1000000000008002ULL ;
		packet->giftag.regs = 0x0e ;
		packet->signal.data = 0 ;
		packet->signal.reg = GS_REG_SIGNAL ;
		packet->finish.data = 0 ;
		packet->finish.reg = GS_REG_FINISH ;
		packet->end.qwcTag = 0x70000000 ;
		packet->end.vif[ 0 ] = 0 ;
		packet->end.vif[ 1 ] = 0 ;
		DG_CurrentDmaAddr = ( GS_QWORD * )( packet + 1 ) ;
	}
}

void DG_CloseDmaTask( void )
{
	DG_DMATASK	*task ;

	task = &DG_CurrentSchedule->task_list[ DG_CurrentSchedule->n_task - 1 ] ;
	DG_WriteDmaTaskTrailer( task ) ;
	GS_NativeRenderQueueDmaTask( task->dma_type, task->dma_ptr,
		( int )( ( u_char * )DG_CurrentDmaAddr - ( u_char * )task->dma_ptr ),
		task->store_addr, task->store_qwc ) ;
}

void *DG_ResizePacketMemory( int size )
{
	void	*result ;
	int	partSize ;

	while( DG_DmaCheckEnd() == 0 ){
	}
	sceGsSyncPath( 0, 0 ) ;

	if( size == 0 ){
		DG_DmaBuffer[ 0 ] = ( GS_QWORD * )DG_NativePacketMemory ;
		DG_DmaBuffer[ 1 ] = ( GS_QWORD * )(
			DG_NativePacketMemory + DG_PACKET_DEFAULT_HALF ) ;
		DG_DmaBufferEnd[ 0 ] = DG_DmaBuffer[ 1 ] ;
		DG_DmaBufferEnd[ 1 ] = ( GS_QWORD * )(
			DG_NativePacketMemory + DG_PACKET_TOTAL_SIZE ) ;
		DG_PacketBufferSize = DG_PACKET_DEFAULT_HALF ;
		result = NULL ;
	}else{
		partSize = ( DG_PACKET_TOTAL_SIZE - size ) / 2 ;
		DG_PacketBufferSize = partSize ;
		DG_DmaBuffer[ 0 ] = ( GS_QWORD * )DG_NativePacketMemory ;
		DG_DmaBuffer[ 1 ] = ( GS_QWORD * )(
			DG_NativePacketMemory + partSize ) ;
		DG_DmaBufferEnd[ 0 ] = DG_DmaBuffer[ 1 ] ;
		DG_DmaBufferEnd[ 1 ] = ( GS_QWORD * )(
			DG_NativePacketMemory + partSize * 2 ) ;
		result = DG_NativePacketMemory + partSize * 2 ;
	}

	DG_DmaClearBuffer( DG_Clock ) ;
	return result ;
}

static void DG_WriteFinishPacket( void )
{
	DG_FINISH_PACKET	*packet ;

	if( DG_CurrentSchedule->terminate_flag != 0 ){
		return ;
	}

	DG_OpenDmaTask( DG_DMA_VIF1, NULL, 0 ) ;
	packet = ( DG_FINISH_PACKET * )DG_CurrentDmaAddr ;
	packet->cnt.qwcTag = 0x10000002 ;
	packet->cnt.vif[ 0 ] = 0x13000000 ;
	packet->cnt.vif[ 1 ] = 0x50000002 ;
	packet->giftag.tag = 0x1000000000008001ULL ;
	packet->giftag.regs = 0x0e ;
	packet->finish.data = 0 ;
	packet->finish.reg = GS_REG_FINISH ;
	DG_CurrentDmaAddr = ( GS_QWORD * )( packet + 1 ) ;
	DG_CloseDmaTask() ;
	DG_CurrentSchedule->terminate_flag = 1 ;
}

void *DG_OpenDmaPacketArea( void )
{
	return DG_CurrentDmaAddr ;
}

void DG_CloseDmaPacketArea( void *addr )
{
	DG_CurrentDmaAddr = addr ;
}
