#include "mgs_type.h"
#include "libgv.h"
#include "jsifman.h"
#include "native_thread.h"
#include "pc_io.h"
#include <string.h>

GMD_STATE *GMD_StatePtr ;
#if defined( _MSC_VER )
static __declspec( align( 64 ) ) GMD_STATE GMD_State = { 0 } ;
__declspec( align( 64 ) ) GMD_INIT_REQ_STORAGE GMD_InitReq = { 0 } ;
#else
static _Alignas( 64 ) GMD_STATE GMD_State = { 0 } ;
_Alignas( 64 ) GMD_INIT_REQ_STORAGE GMD_InitReq = { 0 } ;
#endif

#define GMD_SECTOR_SIZE		2048
#define GMD_READ_CHUNK		0x8000
#define GMD_STATE_IDLE		0x00000000U
#define GMD_STATE_READING	0x00040000U
#define GMD_STATE_ERROR		0x00010000U
#define GMD_COMMAND_NONE	0
#define GMD_COMMAND_READ	1

/* area.c hands its next read to the frame pump so a stage load still spans
   several frames; its read state machine only ever has one read in flight. */
static GMD_READ_STATUS		GMD_DeferredRead ;
static GMD_READ_CALLBACK	GMD_DeferredCallback ;
static int					GMD_DeferredPending ;

/* The game thread and STGDEC share this one reader, and the read now runs in
   the calling thread, so their "while( GMD_GetStat() != 0 )" polls no longer
   keep them apart on their own.  Callers take this before touching the state. */
static GS_SEMAPHORE			*GMD_ReadLock ;

static void lock_reader( void )
{
	if( GMD_ReadLock != NULL ) GS_NativeWaitSema( GMD_ReadLock ) ;
}

static void unlock_reader( void )
{
	if( GMD_ReadLock != NULL ) GS_NativeSignalSema( GMD_ReadLock ) ;
}

void GMD_Open( void )
{
	if( GMD_ReadLock == NULL ) GMD_ReadLock = GS_NativeCreateSema( 1, 1 ) ;
	GMD_StatePtr = &GMD_State ;
	GMD_StatePtr->common.status = GMD_STATE_IDLE ;
}

u_int GMD_GetStat( void )
{
	return GMD_StatePtr->common.status ;
}

u_int GMD_GetReqState( void )
{
	return GMD_StatePtr->common.read.read_size ;
}

/* Reads common.read to completion, raising the user callback once per
   interrupt-sized chunk; the callback may retarget or shorten the read. */
static void run_read( void )
{
	GMD_READ_STATUS	*read ;
	int				chunk ;
	int				interrupt ;

	read = &GMD_StatePtr->common.read ;
	GMD_StatePtr->common.status = GMD_STATE_READING ;
	GMD_StatePtr->common.executing_command = GMD_COMMAND_READ ;

	while( read->read_size < read->total_size ){
		interrupt = read->intr_size > 0 && read->intr_size <= GMD_READ_CHUNK ;
		chunk = interrupt ? read->intr_size : read->total_size - read->read_size ;
		if( chunk > GMD_READ_CHUNK ) chunk = GMD_READ_CHUNK ;
		if( chunk <= 0 ||
			!GS_NativeDiscRead( ( u_int )read->pos, read->buffer, ( u_int )chunk ) ){
			GMD_StatePtr->common.status = GMD_STATE_ERROR ;
			return ;
		}

		read->buffer = ( u_char * )read->buffer + chunk ;
		read->read_size += chunk ;
		if( read->intr_size > 0 ) read->intr_size -= chunk ;
		read->pos += ( chunk + GMD_SECTOR_SIZE - 1 ) / GMD_SECTOR_SIZE ;

		if( ( interrupt || read->read_size == read->total_size ) &&
			GMD_StatePtr->callback != NULL ){
			GMD_StatePtr->callback( read ) ;
		}
	}

	GMD_StatePtr->common.status = GMD_STATE_IDLE ;
	GMD_StatePtr->common.executing_command = GMD_COMMAND_NONE ;
}

static void begin_read( void *buffer, int sector, int size,
	GMD_READ_CALLBACK callback, int interrupt_size )
{
	lock_reader() ;
	GMD_StatePtr->callback = callback ;
	GMD_StatePtr->common.read.pos = sector ;
	GMD_StatePtr->common.read.buffer = buffer ;
	GMD_StatePtr->common.read.read_size = 0 ;
	GMD_StatePtr->common.read.intr_size = interrupt_size ;
	GMD_StatePtr->common.read.total_size = size ;
	GMD_StatePtr->common.status |= GMD_BUSY ;
	run_read() ;
	unlock_reader() ;
}

void GMD_SendCmd1( void *buffer, int sector, int size,
	GMD_READ_CALLBACK callback, int interrupt_size )
{
	begin_read( buffer, sector, size, callback, interrupt_size ) ;
}

void GMD_SendCmd10( void *buffer, int sector, int size,
	GMD_READ_CALLBACK callback, int interrupt_size )
{
	begin_read( buffer, sector, size, callback, interrupt_size ) ;
}

void GMD_SendCmd1Default( void *buffer, int sector, int size )
{
	GMD_SendCmd1( buffer, sector, size, NULL, -1 ) ;
}

static void pump_deferred( void )
{
	if( !GMD_DeferredPending ) return ;

	GMD_DeferredPending = 0 ;
	GMD_StatePtr->callback = GMD_DeferredCallback ;
	GMD_StatePtr->common.read = GMD_DeferredRead ;
	run_read() ;
}

void GMD_SendCmd1Deferred( void *buffer, int sector, int size,
	GMD_READ_CALLBACK callback, int interrupt_size )
{
	lock_reader() ;
	pump_deferred() ;

	GMD_DeferredRead.pos = sector ;
	GMD_DeferredRead.buffer = buffer ;
	GMD_DeferredRead.read_size = 0 ;
	GMD_DeferredRead.intr_size = interrupt_size ;
	GMD_DeferredRead.total_size = size ;
	GMD_DeferredCallback = callback ;
	GMD_DeferredPending = 1 ;

	GMD_StatePtr->callback = callback ;
	GMD_StatePtr->common.read.read_size = 0 ;
	GMD_StatePtr->common.status |= GMD_BUSY ;
	unlock_reader() ;
}

void GMD_PumpDeferredRead( void )
{
	if( !GMD_DeferredPending ) return ;

	lock_reader() ;
	pump_deferred() ;
	unlock_reader() ;
}

void GMD_SendCmd4( void )
{
	lock_reader() ;
	GMD_StatePtr->common.status = GMD_STATE_IDLE ;
	unlock_reader() ;
}

void GMD_SendCmd3( u_int mode )
{
	( void )mode ;

	lock_reader() ;
	GMD_StatePtr->common.status = GMD_STATE_IDLE ;
	unlock_reader() ;
}

u_int GMD_SearchFile( void *buf )
{
	u_int	lsn ;

	lock_reader() ;
	lsn = GS_NativeDiscSearchFile( ( char const * )buf ) ;
	GMD_StatePtr->common.status = GMD_STATE_IDLE ;
	unlock_reader() ;

	return lsn ;
}

int GMD_Init( int moduleId )
{
	( void )moduleId ;

	memset( &GMD_InitReq.request, 0, sizeof( GMD_InitReq.request ) ) ;
	GMD_InitReq.request.statusBuffer = &JSIFMAN_SoundStatus ;
	GMD_InitReq.request.statusSize = sizeof( JSIFMAN_SoundStatus ) ;
	GMD_InitReq.request.status = &JSIFMAN_SoundStatus ;
	GMD_InitReq.ready |= 1ULL ;
	GS_NativeSoundDriverLoaded() ;

	return 0 ;
}
