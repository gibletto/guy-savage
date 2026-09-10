#include "mgs_type.h"
#include "libsnd.h"
#include "../../game/game_state.h"
#include "libfs.h"
#include "pc_io.h"
#include "libgv.h"
#include "libdg.h"

static int SD_StreamIdSeed ;
static SD_STREAM *SD_StreamSlot[ SD_MAX_STREAM_SLOTS ] ;
static int SD_StreamSlotId[ SD_MAX_STREAM_SLOTS ] ;
static SD_STREAM_DRIVER *SD_StreamDriverList ;
static int SD_ActiveStreamId ;
static MEM_POOL SD_StreamHeap ;

static void destroy_stream( void *object, u_long flags )
{
	SD_STREAM *stream = object ;
	SD_StreamClose( stream, flags ) ;
}

static void update_stream( void *object )
{
	SD_STREAM *stream = object ;
	SD_StreamPollDispatch( stream ) ;
}

ACT_VTABLE const SD_StreamVtable = {
	.destroy = destroy_stream,
	.update = update_stream
} ;

#define SD_STREAM_TICK_SCALE	5

int SD_AcquireStreamSlot( SD_STREAM *stream, int slot )
{
	if( SD_StreamSlot[ slot ] == NULL ){
		SD_StreamSlot[ slot ] = stream ;
		SD_StreamSlotId[ slot ] = SD_StreamIdSeed ;
		stream->ctrl.slot = slot ;
		SD_StreamIdSeed ++ ;
		if( SD_StreamIdSeed < 0 ) SD_StreamIdSeed = 1 ;
		return SD_StreamSlotId[ slot ] ;
	}
	stream->ctrl.slot = -1 ;
	return -1 ;
}

int SD_AcquireAnyStreamSlot( SD_STREAM *stream )
{
	int		slot ;
	int		id ;

	for( slot = 0 ; slot < SD_MAX_STREAM_SLOTS ; slot ++ ){
		id = SD_AcquireStreamSlot( stream, slot ) ;
		if( id >= 0 ) return id ;
	}
	return -1 ;
}

SD_STREAM *SD_LookupStreamById( int id )
{
	int		i ;

	if( id < 0 ){
		DBG_Printf( "STR:WrongID\n" ) ;
		return NULL ;
	}
	for( i = 0 ; i < SD_MAX_STREAM_SLOTS ; i ++ ){
		if( SD_StreamSlotId[ i ] == id ) return SD_StreamSlot[ i ] ;
	}
	return NULL ;
}

void SD_ReleaseStreamSlotById( int id )
{
	int		i ;

	for( i = 0 ; i < SD_MAX_STREAM_SLOTS ; i ++ ){
		if( SD_StreamSlotId[ i ] == id ){
			SD_StreamSlotId[ i ] = -1 ;
			SD_StreamSlot[ i ] = NULL ;
			return ;
		}
	}
}

void SD_StreamDriverDispatch( SD_STREAM *stream, u_int tag )
{
	SD_STREAM_DRIVER	*driver ;
	u_long				child ;

	DBG_Printf( "start driver %x\n", tag ) ;
	for( driver = SD_StreamDriverList ; driver != NULL ; driver = driver->next ){
		if( driver->type == ( tag & 0xffff ) ){
			child = ( *driver->driver )( &stream->ctrl, tag ) ;
			if( child == 0 ) break ;
			if( child == SD_STREAM_NO_LINK ) return ;
			ACT_AddChildActor( stream->node.handle, child ) ;
			return ;
		}
	}
	DBG_Printf( "dummydummy %x\n", tag ) ;
	ACT_AddChildActor( stream->node.handle, SD_VoiceLinkCreate( &stream->ctrl, tag ) ) ;
}

void SD_StreamUpdateTimer( SD_STREAM *stream )
{
	int		now ;

	now = DG_TickCount ;
	if( stream->ctrl.frozen != 0 ) return ;
	if( stream->ctrl.tick_accum < 0 ) stream->ctrl.tick_accum = 0 ;
	if( stream->ctrl.last_tick < 0 ) stream->ctrl.last_tick = now ;
	if( ( stream->ctrl.mode & SD_CTRL_FLAG_NO_FREEZE ) == 0 ){
		if( stream->ctrl.mode & SD_CTRL_FLAG_PAUSED ){
			stream->ctrl.last_tick = now ;
			return ;
		}
		if( ACT_PauseMask & 1 ){
			stream->ctrl.last_tick = now ;
			return ;
		}
	}
	stream->ctrl.tick_accum += ( now - stream->ctrl.last_tick ) * SD_STREAM_TICK_SCALE ;
	stream->ctrl.last_tick = now ;
}

void SD_StreamSyncPauseFlag( SD_STREAM *stream )
{
	u_int	mode ;

	mode = stream->ctrl.mode ;
	if( ( mode & SD_CTRL_FLAG_HONOR_PAUSE ) == 0 ) return ;
	if( ( ACT_PauseMask & 1 ) == 0 ){
		if( mode & SD_CTRL_FLAG_PAUSED ){
			stream->ctrl.mode = mode & ~SD_CTRL_FLAG_PAUSED ;
		}
	} else if( ( mode & SD_CTRL_FLAG_PAUSED ) == 0 ){
		stream->ctrl.mode = mode | SD_CTRL_FLAG_PAUSED ;
	}
}

void SD_StreamClose( SD_STREAM *stream, u_long flags )
{
	void	*buf ;

	stream->node.vtable = &SD_StreamVtable ;
	SD_ReleaseStreamSlotById( stream->ctrl.id ) ;
	if( stream->ctrl.tick_state < -1 ){
		buf = stream->ctrl.decode_buf ;
	} else if( stream->ctrl.queue == NULL ){
		buf = stream->ctrl.decode_buf ;
	} else {
		SD_QueueClearBase( stream->ctrl.queue ) ;
		buf = stream->ctrl.decode_buf ;
	}
	if( buf != NULL ){
		MEM_MlFree( &SD_StreamHeap, buf, stream->ctrl.decode_buf_size ) ;
		stream->ctrl.decode_buf = NULL ;
	}
	DBG_Printf( "STREAM END lq = %d FLAG = %d ID = %d\n"
		, CAM_ViewState.flags1, stream->ctrl.mode, stream->ctrl.id ) ;
	ACT_ReleaseNode( &stream->node, 0 ) ;
	if( ( flags & 1 ) && ( ( stream->node.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( stream ) ;
	}
}

void SD_StreamIdlePoll( SD_STREAM *stream )
{
	SD_StreamUpdateTimer( stream ) ;
	SD_StreamSyncPauseFlag( stream ) ;
	if( ( ( stream->node.flags & ACT_NODE_HAS_CHILDREN ) == 0 )
		&& ( SD_QueueStop( stream->ctrl.queue ) == 0 )
		&& ( SD_GetRefCount( stream->ctrl.queue ) == 0 ) ){
		ACT_DestroyNode( &stream->node ) ;
	}
}

void SD_StreamServiceTick( SD_STREAM *stream )
{
	int				tag ;
	int				gotTag ;
	char const		*msg ;

	if( stream->ctrl.mode & SD_CTRL_FLAG_STOP ){
		stream->ctrl.tick_state = 2 ;
		stream->ctrl.tick = SD_StreamIdlePoll ;
		return ;
	}
	switch( stream->ctrl.tick_state ){
	case -1 :
		SD_QueueAdvanceSafe( stream->ctrl.queue ) ;
		if( SD_QueueGetState( stream->ctrl.queue ) == -1 ) return ;
		stream->ctrl.tick_state = 0 ;

	case 0 :
		SD_StreamSyncPauseFlag( stream ) ;
		if( stream->ctrl.mode & SD_CTRL_FLAG_READY ) return ;
		gotTag = FALSE ;
		stream->ctrl.last_dequeue_tick = DG_TickCount ;
		while( ( tag = SD_QueuePopTag( stream->ctrl.queue ) ) != 0 ){
			gotTag = TRUE ;
			SD_StreamDriverDispatch( stream, tag ) ;
		}
		if( gotTag ){
			stream->ctrl.tick_state = 1 ;
			return ;
		}
		msg = "---- stream buffer empty!\n" ;
		break ;
	case 1 :
		SD_StreamSyncPauseFlag( stream ) ;
		SD_StreamUpdateTimer( stream ) ;
		if( SD_QueueAdvanceSafe( stream->ctrl.queue ) != 0 ) return ;
		msg = "STREAM READ END\n" ;
		break ;
	default :
		return ;
	}
	DBG_Printf( msg ) ;
	stream->ctrl.tick_state = 2 ;
	stream->ctrl.tick = SD_StreamIdlePoll ;
}

void SD_StreamStartDecode( SD_STREAM *stream )
{
	if( stream->ctrl.mode & SD_CTRL_FLAG_STOP ){
		stream->ctrl.queue = NULL ;
		ACT_DestroyNode( &stream->node ) ;
		return ;
	}
	if( SD_QueueIsActive() == 0 ){
		stream->ctrl.queue = SD_QueueOpen( stream->ctrl.source
			, stream->ctrl.decode_buf, stream->ctrl.decode_buf_size, 0 ) ;
		stream->ctrl.tick_state = -1 ;
		stream->ctrl.tick = SD_StreamServiceTick ;
	}
}

void SD_StreamPollDispatch( SD_STREAM *stream )
{
	( *stream->ctrl.tick )( stream ) ;
}

int SD_StreamCreate( SD_STREAM *stream, int source, u_int bufSize, u_long mode, u_long flags )
{
	int		slotSel ;
	int		id ;
	void	*buf ;

	SD_ActiveStreamId = -1 ;
	stream->ctrl.decode_buf = NULL ;
	stream->ctrl.mode = 0 ;
	stream->ctrl.queue = NULL ;
	stream->ctrl.id = -1 ;
	stream->ctrl.tick = SD_StreamStartDecode ;

	slotSel = 0 ;
	if( ( mode & SD_STREAM_MODE_SLOT0 ) == 0 ){
		slotSel = 1 ;
		if( ( mode & SD_STREAM_MODE_SLOT1 ) == 0 ) slotSel = -1 ;
	}
	if( flags & SD_STREAM_FLAG_TYPE_MASK ){
		if( flags & 0x50000000U ) slotSel = 1 ;
		if( stream->ctrl.sd_channel < 0 ){
			DBG_Printf( "STR:SOUND USED\n" ) ;
			return -1 ;
		}
	}
	if( slotSel < 0 ){
		id = SD_AcquireAnyStreamSlot( stream ) ;
	} else {
		id = SD_AcquireStreamSlot( stream, slotSel ) ;
	}
	if( id < 0 ){
		DBG_Printf( "STR:STREAM_USED\n" ) ;
		return -1 ;
	}
	stream->ctrl.id = id ;
	buf = MEM_MlMalloc( &SD_StreamHeap, bufSize ) ;
	stream->ctrl.decode_buf_size = bufSize ;
	stream->ctrl.decode_buf = buf ;
	if( buf == NULL ){
		DBG_Printf( "STR:NO MEMORY!!\n" ) ;
		return -1 ;
	}
	stream->ctrl.tick_state = -1 ;
	if( SD_QueueIsActive() == 0 ){
		stream->ctrl.queue = SD_QueueOpen( source, buf, bufSize, 0 ) ;
		stream->ctrl.tick = SD_StreamServiceTick ;
	} else {
		stream->ctrl.source = source ;
		stream->ctrl.tick_state = -2 ;
	}
	stream->ctrl.mode = (u_int)mode ;
	stream->ctrl.last_tick = -1 ;
	stream->ctrl.param = 0x80 ;
	stream->ctrl.mode_byte = (u_int)mode & 0xff ;
	stream->ctrl.tick_accum = 0 ;
	stream->ctrl.frozen = 0 ;
	DBG_Printf( "STREAM %d BUF %X SIZE %d: ID = %d FLAG = %X\n"
		, stream->ctrl.slot, buf, bufSize, id, mode ) ;
	SD_ActiveStreamId = id ;
	stream->node.flags &= ~ACT_NODE_FLAG_KILLTAG ;
	return 0 ;
}

int SD_StreamOpen( int source, u_int bufSize, u_long mode, u_long flags )
{
	SD_STREAM	*stream ;

	if( CAM_ViewState.flags1 != 0 ){
		DBG_Printf( "load req exist : stream stop\n" ) ;
		return -1 ;
	}
	stream = ( SD_STREAM * )MEM_Alloc( sizeof( SD_STREAM ), 2, 16 ) ;
	if( stream != NULL ){
		ACT_InitNodeBase( &stream->node ) ;
		stream->node.vtable = &SD_StreamVtable ;
		if( ACT_CreateNode( stream, 1, 0xf1, 0 ) == 0 ){
			ACT_DestroyNode( &stream->node ) ;
		} else if( SD_StreamCreate( stream, source, bufSize, mode, flags ) < 0 ){
			ACT_DestroyNode( &stream->node ) ;
		}
	}
	return SD_ActiveStreamId ;
}

#define SD_STREAM_HEAP_UNIT			0x800

#define SD_VOX_STREAM_BUFFER_SIZE	0x20000

SD_STREAM *SD_GetActiveStream( int id )
{
	return SD_LookupStreamById( id ) ;
}

SD_STREAM_CTRL *BP_GetStreamControl( int id )
{
	SD_STREAM	*stream ;

	stream = SD_LookupStreamById( id ) ;
	if( stream == NULL ) return NULL ;
	return &stream->ctrl ;
}

void SD_InitStreamSystem( void )
{
	SD_StreamIdSeed = 1 ;
	SD_StreamDriverList = NULL ;
	HUD_CaptionSystemInit() ;
	SD_ActiveStreamId = -1 ;
}

void SD_InitStreamHeap( void )
{
	void	*heap ;

	heap = GS_NativeStreamHeapRegion() ;
	MEM_MlInit( &SD_StreamHeap, "STREAM", heap,
		( char * )heap + GS_NativeStreamHeapSize(),
		SD_STREAM_HEAP_UNIT ) ;
}

void *SD_AllocStreamBuffer( u_int size )
{
	return MEM_MlMalloc( &SD_StreamHeap, size ) ;
}

void SD_FreeStreamBuffer( void *ptr, u_int size )
{
	MEM_MlFree( &SD_StreamHeap, ptr, size ) ;
}

long SD_PlayVoxStream( u_long voxId, u_long flags )
{
	FS_FILE_INFO	*file ;
	int				base ;
	int				offset ;

	if( (long)voxId < 0 ){
		DBG_Printf( "Warning : Stream %x is not defined!\n", voxId ) ;
		return -1 ;
	}
	if( ( ( CAM_ViewState.flags3 | CAM_ViewState.flags2 ) & SD_VOX_CANCEL_MASK ) != 0 ){
		DBG_Printf( "vox stream cancel! :: demo play now!\n" ) ;
		return -1 ;
	}

	file = &FS_FileTable[ FS_FILE_VOX ] ;
	if( voxId & SD_VOXID_REGION_BIT ){
		file = &FS_FileTable[ FS_FileTable[ FS_FILE_VOX ].alt ] ;
	}
	FS_CurrentLayer = file->layer ;

	base = file->pos ;
	offset = -1 ;
	if( base >= 0 ){
		offset = base + ( (u_int)voxId & SD_VOXID_OFFSET_MASK ) ;
	}
	if( offset < 0 ){
		return -1 ;
	}

	DBG_Printf( "VOX %x %x %x\n", voxId, offset, flags ) ;
	return SD_StreamOpen( offset, SD_VOX_STREAM_BUFFER_SIZE, flags, voxId ) ;
}

int SD_GetStreamState( int id )
{
	SD_STREAM *stream ;

	stream = SD_LookupStreamById( id ) ;
	if( stream == NULL ) return SD_STREAM_STATE_NOT_FOUND ;
	return stream->ctrl.tick_state ;
}

void SD_SetStreamParam( int id, u_short val )
{
	SD_STREAM *stream ;

	stream = SD_LookupStreamById( id ) ;
	if( stream != NULL ){
		stream->ctrl.param = val ;
	}
}

void SD_StreamClearStopBit( int id )
{
	SD_STREAM *stream ;

	stream = SD_LookupStreamById( id ) ;
	if( stream != NULL ){
		stream->ctrl.mode &= ~SD_CTRL_FLAG_READY ;
	}
}

void SD_StopStream( int id )
{
	SD_STREAM *stream ;

	stream = SD_LookupStreamById( id ) ;
	if( stream != NULL ){
		if( stream->ctrl.tick_state >= -1 ){
			SD_QueueClose( stream->ctrl.queue ) ;
		}
		stream->ctrl.mode |= SD_CTRL_FLAG_STOP ;
		ACT_DestroyChildren( &stream->node ) ;
	}
}

void SD_StreamNopA( int id )
{
	SD_LookupStreamById( id ) ;
}

void SD_StreamNopB( int id )
{
	SD_LookupStreamById( id ) ;
}

int SD_StreamNopAck( int id )
{
	SD_LookupStreamById( id ) ;
	return 1 ;
}

void SD_StopAllStreamsInternal( void )
{
	int i ;

	for( i = 0 ; i < SD_MAX_STREAM_SLOTS ; i++ ){
		if( SD_StreamSlot[ i ] != NULL ){
			SD_StopStream( SD_StreamSlotId[ i ] ) ;
		}
	}
}

int SD_CountActiveStreams( void )
{
	int	i ;
	int	n ;

	n = 0 ;
	for( i = 0 ; i < SD_MAX_STREAM_SLOTS ; i++ ){
		if( SD_StreamSlot[ i ] != NULL ) n++ ;
	}
	return n ;
}

int SD_GetStreamChannelHandler( int channel )
{
	int	i ;

	for( i = 0 ; i < SD_MAX_STREAM_SLOTS ; i++ ){
		if( SD_StreamSlot[ i ] == NULL ) continue ;
		if( SD_StreamSlot[ i ]->ctrl.sd_channel == channel ){
			return SD_StreamSlotId[ i ] ;
		}
	}
	return -1 ;
}

void SD_StreamNopC( int id )
{
	SD_LookupStreamById( id ) ;
}

void SD_SetStreamFlagsHi( int id, int bits )
{
	SD_STREAM	*stream ;

	stream = SD_LookupStreamById( id ) ;
	if( stream != NULL ){
		stream->ctrl.mode_byte = ( stream->ctrl.mode_byte & 0xff ) | ( bits << 8 ) ;
	}
}

void SD_AddStreamDriver( SD_STREAM_DRIVER *driver, u_int type )
{
	SD_STREAM_DRIVER	*cp ;

	for( cp = SD_StreamDriverList ; cp != NULL ; cp = cp->next ){
		if( cp == driver ) return ;
	}

	DBG_Printf( "ADD DRIVER %X\n", type ) ;
	driver->type = type ;
	driver->next = SD_StreamDriverList ;
	SD_StreamDriverList = driver ;
}

void SD_RemoveStreamDriver( SD_STREAM_DRIVER *driver )
{
	SD_STREAM_DRIVER	*cp, *pre ;

	pre = NULL ;
	for( cp = SD_StreamDriverList ; cp != NULL ; cp = cp->next ){
		if( cp == driver ){
			if( pre == NULL ){
				SD_StreamDriverList = cp->next ;
			} else {
				pre->next = cp->next ;
			}
			return ;
		}
		pre = cp ;
	}
	DBG_Printf( "RmDrv: no DRV\n" ) ;
}

void SD_StopAllStreams( void )
{
	SD_StopAllStreamsInternal() ;
}

void SD_StreamQueueCheckDone( SD_CAPTION_STREAM *obj )
{
	SD_STREAM_CTRL	*ctrl ;
	u_int			*payload ;

	ctrl = obj->ctrl ;
	payload = SD_QueueFindTag( ctrl->queue, obj->tag ) ;
	if( payload == NULL ){
		if( ctrl->tick_state > 1 ){
			ACT_DestroyNode( &obj->node ) ;
		}
		return ;
	}
	SD_QueueFreeTag( ctrl->queue, payload ) ;
}
