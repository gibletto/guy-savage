#include <limits.h>
#include <stdint.h>
#include <string.h>
#include "mgs_type.h"
#include "libsnd.h"
#include "../libfs/libfs.h"
#include "native_thread.h"
#include "pc_memory.h"
#include "pc_io.h"

static SD_QUEUE SD_QueuePool[ SD_QUEUE_POOL_SIZE ] ;
static SD_QUEUE *SD_ActiveQueue ;

#define Kprintf	kprintf

#define SD_QTAG_CLAIMED		0x80

#define SD_SECTOR_SIZE		0x800

static int QueueBufferValid( void const *base, u_int size )
{
	return base != NULL && (uintptr_t)base % sizeof(SD_QUEUE_MSG) == 0 &&
		size >= sizeof(SD_QUEUE_MSG) && size <= INT_MAX &&
		size % sizeof(SD_QUEUE_MSG) == 0 && (uintptr_t)base <= UINTPTR_MAX - size;
}

static int QueueOffset( SD_QUEUE const *queue, void const *pointer, u_int *offset )
{
	uintptr_t base, address;
	if( queue == NULL || !QueueBufferValid( queue->base, queue->size ) ) return 0;
	base = (uintptr_t)queue->base;
	address = (uintptr_t)pointer;
	if( address < base || address - base > queue->size ||
		(address - base) % sizeof(SD_QUEUE_MSG) != 0 ) return 0;
	*offset = (u_int)(address - base);
	return 1;
}

static SD_QUEUE_MSG *QueueMessage( SD_QUEUE *queue, u_int offset, u_int limit )
{
	if( limit > queue->size || offset > limit || sizeof(SD_QUEUE_MSG) > limit - offset ) return NULL;
	return (SD_QUEUE_MSG *)(queue->base + offset);
}

static int QueueMessageSizeValid( SD_QUEUE const *queue, SD_QUEUE_MSG const *message )
{
	return message->size >= sizeof(*message) && message->size <= queue->size &&
		message->size % sizeof(*message) == 0;
}

static int QueueDistance( SD_QUEUE const *queue, u_int begin, u_int end )
{
	int distance = (int)end - (int)begin;
	if( distance <= 0 ) distance += queue->size;
	return distance;
}

static int QueueMoveExtent( SD_QUEUE const *queue, u_int offset, u_int size )
{
	int extent = (int)size - (int)offset;
	if( extent < 0 ) extent += queue->size;
	return extent;
}

static int QueueSectorFloor( int size )
{
	return size / SD_SECTOR_SIZE * SD_SECTOR_SIZE;
}

static void QueueStopRead( SD_QUEUE *queue, GMD_READ_STATUS *message, int invalid )
{
	message->total_size = message->read_size;
	if( queue != NULL ){
		queue->busy = 0;
		if( invalid ) queue->closing = 1;
	}
	SD_ActiveQueue = NULL;
}

static void QueueMovePending( SD_QUEUE *queue, u_int offset, u_int write )
{
	u_int copied = write - offset;
	memmove( queue->base, queue->base + offset, copied );
	((SD_QUEUE_MSG *)(queue->base + offset))->tag = SD_QTAG_EMPTY;
	queue->write = queue->base + copied;
	queue->commit = queue->base;
	queue->end = queue->write + QueueSectorFloor( (int)(queue->size - copied) );
}

int SD_FindPackOffset( u_int code )
{
	STG_STAGE_DATA const *stage = STG_GetStageData() ;
	STG_TAG const	*entry ;
	STG_TAG const	*member ;
	STG_TAG const	*end ;
	u_int				id ;
	long64				offset ;

	if( stage->directory == NULL || stage->directory_size < ( int )sizeof( STG_DATACNF ) ||
		stage->directory->tagnum <= 0 || stage->directory->tagnum >
		( stage->directory_size - ( int )sizeof( STG_DATACNF ) ) / ( int )sizeof( STG_TAG ) ){
		return 0 ;
	}
	entry = stage->directory->tags ;
	end = entry + stage->directory->tagnum ;
	id = entry->id ;
	offset = 0 ;

	while( id != 0 ){
		if( id == STG_ID_SOUND ){
			do {
				member = entry ;
				if( code == id ){
					offset += FS_SECTOR_ALIGN( ( long64 )stage->directory_size ) + member->offset ;
					offset /= FS_SECTOR_SIZE ;
					if( offset < INT_MIN || offset > INT_MAX ) return 0 ;
					return ( int )offset ;
				}
				entry++ ;
				if( entry == end || STG_IS_END_TAG( entry->id ) ) return 0 ;
				id = entry->id ;
			} while( !STG_IS_SECTION_END( id ) ) ;
			entry++ ;
		}
		else if( STG_IS_SECTION_TAG( id ) ){
			if( STG_IS_SECTION_END( id ) ){
				entry = entry + 1 ;
			}
			else {
				if( entry + 1 == end ) return 0 ;
				if( STG_IS_COMPRESSED_TAG( ( entry + 1 )->id ) ){
					member = entry + 1 ;
					offset = ( long64 )member->offset + FS_SECTOR_ALIGN( STG_COMPRESSED_SIZE( member->id ) ) ;
				}
				else {
					offset += FS_SECTOR_ALIGN( ( long64 )entry->offset ) ;
					member = entry ;
				}
				entry = member + 1 ;
			}
		}
		else {
			entry = entry + 1 ;
		}
		if( entry == end ) return 0 ;
		id = entry->id ;
	}
	return 0 ;
}

void SD_RequestPack( u_int code )
{
	STG_STAGE_DATA const *stage = STG_GetStageData() ;
	int		offset ;

	offset = SD_FindPackOffset( code ) ;
	DBG_Printf( "READ SOUND PACK %X", offset + stage->start_sector ) ;
	if( 0 < offset ){
		JSIFMAN_SendCmd( SD_CMD_PACK_READ, ( u_int )( offset + stage->start_sector ), 0, 0 ) ;
		return ;
	}
	DBG_Printf( "SOUND CODE ERROR %d!!", code, 0, 0 ) ;
}

void SD_QueueCallback( GMD_READ_STATUS *msg )
{
	SD_QUEUE *queue = SD_ActiveQueue;
	SD_QUEUE_MSG *scan, *next;
	u_int offset, write, read, end, nextOffset;
	int used, need;
	long64 remaining;

	if( queue == NULL || !QueueOffset( queue, msg->buffer, &write ) ){
		QueueStopRead( queue, msg, 1 );
		return;
	}
	queue->write = msg->buffer;
	queue->tag = msg->pos;
	if( queue->stop_wait != 0 || queue->closing != 0 ){
		QueueStopRead( queue, msg, 0 );
		return;
	}
	if( !QueueOffset( queue, queue->commit, &offset ) ||
		!QueueOffset( queue, queue->read, &read ) ||
		!QueueOffset( queue, queue->end, &end ) ) goto INVALID;
	for( ;; ){
		scan = QueueMessage( queue, offset, write );
		if( scan == NULL ) goto INVALID;
		if( !QueueMessageSizeValid( queue, scan ) &&
			!(scan->tag == SD_QTAG_CONTROL && scan->size == 0) ) goto INVALID;
		nextOffset = offset + scan->size;
		if( write - sizeof(*scan) < nextOffset ) break;
		next = QueueMessage( queue, nextOffset, write );
		if( next == NULL ) goto INVALID;
		if( next->tag == SD_QTAG_CONTROL ){
			if( next->value == 0 ){
				queue->commit = (u_char *)next;
				queue->closing = 1;
				QueueStopRead( queue, msg, 0 );
				return;
			}
			queue->write = (u_char *)next;
			queue->tag = (int)((u_int)queue->channel + next->value);
			msg->read_size = msg->total_size;
			Kprintf( "Loop %x %x!!", next, queue->end );
			goto CHECK_DONE;
		}
		queue->commit = (u_char *)next;
		offset = nextOffset;
	}
	if( nextOffset <= end && (u_long64)write + SD_SECTOR_SIZE <= end ) goto CHECK_DONE;
	used = QueueDistance( queue, offset, read );
	need = QueueMoveExtent( queue, offset, scan->size );
	if( need <= used ){
		QueueMovePending( queue, offset, write );
		iInvalidDCache( queue->base, queue->write );
		msg->buffer = queue->write;
		remaining = (long64)msg->total_size -
			((long64)(write - offset) + SD_SECTOR_SIZE - 1) / SD_SECTOR_SIZE * SD_SECTOR_SIZE;
		msg->total_size = remaining < msg->read_size ? msg->read_size : (int)remaining;
		goto CHECK_DONE;
	}
	queue->pending = (u_char *)scan;
	QueueStopRead( queue, msg, 0 );
	return;
INVALID:
	QueueStopRead( queue, msg, 1 );
	return;
CHECK_DONE:
	if( msg->total_size <= msg->read_size ){
		queue->busy = 0;
		SD_ActiveQueue = NULL;
		return;
	}
	iInvalidDCache( msg->buffer, (u_char *)msg->buffer + 0x40 );
}

int SD_QueueRefill( SD_QUEUE *queue )
{
	SD_QUEUE_MSG *pending;
	u_int read, write, offset, end;
	int used, need, gap, chunk;

	if( GMD_GetStat() != 0 ) return 0;
	if( queue == NULL || !QueueOffset( queue, queue->read, &read ) ||
		!QueueOffset( queue, queue->write, &write ) ||
		!QueueOffset( queue, queue->end, &end ) ) return -1;
	if( queue->pending != NULL ){
		if( !QueueOffset( queue, queue->pending, &offset ) || offset > write ) return -1;
		pending = QueueMessage( queue, offset, write );
		if( pending == NULL || !QueueMessageSizeValid( queue, pending ) ) return -1;
		used = QueueDistance( queue, offset, read );
		need = QueueMoveExtent( queue, offset, pending->size );
		if( need > used ) return -1;
		QueueMovePending( queue, offset, write );
		InvalidDCache( queue->base, queue->write );
		queue->pending = NULL;
		write -= offset;
		end = write + QueueSectorFloor( (int)(queue->size - write) );
	}
	if( write > end ) return -1;
	gap = (int)read - (int)write;
	if( gap < 0 ) gap += (int)end;
	chunk = QueueSectorFloor( gap );
	if( chunk < 0 ) return -1;
	if( (u_int)chunk < end - write ){
		need = -1;
		InvalidDCache( queue->write, queue->write + chunk );
	}else{
		need = (int)(end - write);
		gap = QueueSectorFloor( need );
		if( need > gap ){
			queue->end = queue->write + gap;
			need = gap;
		}
		InvalidDCache( queue->write, queue->write + need );
	}
	SD_ActiveQueue = queue;
	queue->busy = 1;
	GMD_SendCmd10( queue->write, queue->tag, chunk, SD_QueueCallback, need );
	return 0;
}

void SD_QueueSetBuffer( SD_QUEUE *queue, void *base, u_int size )
{
	if( queue == NULL || !QueueBufferValid( base, size ) ) return;
	queue->size = size ;
	queue->base = ( u_char * )base ;
}

void SD_QueueStart( SD_QUEUE *queue, int tag )
{
	u_char	*base ;
	if( queue == NULL || !QueueBufferValid( queue->base, queue->size ) ) return;

	queue->channel = tag ;
	base = queue->base ;
	queue->write = base ;
	queue->armed = -1 ;
	queue->end = base + queue->size ;
	queue->read = base ;
	queue->commit = base ;
	queue->tag = tag ;
	queue->closing = 0 ;
	queue->stop_wait = 0 ;
	queue->pending = NULL ;
	queue->has_children = 0 ;
	queue->refcount = 0 ;
	SD_ActiveQueue = queue ;
	queue->busy = 1 ;
	InvalidDCache( base, base + queue->size ) ;
	GMD_SendCmd10( base, tag, queue->size, SD_QueueCallback, -1 ) ;
}

int SD_QueueAdvance( SD_QUEUE *queue )
{
	SD_QUEUE_MSG *scan;
	u_int offset, commit, write, steps;
	int busy, occupied;
	if( queue == NULL ) return 0;
	if( queue->has_children != 0 ) return 1;
	busy = GMD_GetStat();
	if( queue->closing != 0 || queue->stop_wait != 0 ){
		queue->armed = 0;
		return 0;
	}
	if( queue->armed == -1 ){
		if( busy != 0 ) return 1;
		queue->armed = 1;
		queue->read_mark = queue->base;
	}
	if( !QueueOffset( queue, queue->read, &offset ) ||
		!QueueOffset( queue, queue->commit, &commit ) ||
		!QueueOffset( queue, queue->write, &write ) ) goto INVALID;
	steps = queue->size / sizeof(*scan) + 1;
	while( offset != commit ){
		if( steps-- == 0 ) goto INVALID;
		scan = QueueMessage( queue, offset, queue->size );
		if( scan == NULL ) goto INVALID;
		if( scan->tag == SD_QTAG_EMPTY ){
			offset = 0;
			continue;
		}
		if( !QueueMessageSizeValid( queue, scan ) || scan->size > queue->size - offset ) goto INVALID;
		if( scan->tag != 0 ) break;
		offset += scan->size;
		if( offset == queue->size ) offset = 0;
	}
	queue->read = queue->base + offset;
	if( busy != 0 ) return 1;
	occupied = (int)write - (int)offset;
	if( occupied < 0 ) occupied += (int)queue->size;
	if( queue->size - (u_int)occupied <= queue->size / 3 ) return 1;
	SD_QueueRefill( queue );
	return 1;
INVALID:
	queue->closing = 1;
	queue->armed = 0;
	return 0;
}

SD_QUEUE *SD_QueuePoolAlloc( void )
{
	SD_QUEUE	*queue ;
	int			i ;

	queue = SD_QueuePool ;
	for( i = 0 ; i < SD_QUEUE_POOL_SIZE ; i++ ){
		if( queue->base == NULL ) return queue ;
		queue++ ;
	}
	return NULL ;
}

SD_QUEUE *SD_QueueOpen( int tag, void *base, u_int size, u_long flags )
{
	SD_QUEUE	*queue ;

	( void )flags ;
	if( !QueueBufferValid( base, size ) ) return NULL;
	queue = SD_QueuePoolAlloc() ;
	if( queue == NULL ) return NULL;
	SD_QueueSetBuffer( queue, base, size ) ;
	SD_QueueStart( queue, tag ) ;
	return queue ;
}

void SD_QueueClearBase( SD_QUEUE *queue )
{
	queue->base = NULL ;
}

int SD_QueueAdvanceSafe( SD_QUEUE *queue )
{
	int		result ;

	GS_NativeLock() ;
	result = SD_QueueAdvance( queue ) ;
	GS_NativeUnlock() ;
	return result ;
}

u_int *SD_QueueFindTag( SD_QUEUE *queue, u_int tag )
{
	SD_QUEUE_MSG *scan;
	u_int offset, end, steps;
	u_int *payload = NULL;
	int saved;
	if( queue == NULL ) return NULL;
	GS_NativeLock();
	if( queue->stop_wait == 0 ){
		saved = queue->has_children;
		queue->has_children = 1;
		if( !QueueOffset( queue, queue->read, &offset ) ||
			!QueueOffset( queue, queue->commit, &end ) ) goto DONE;
		steps = queue->size / sizeof(*scan) + 1;
		while( offset != end ){
			if( steps-- == 0 ) break;
			scan = QueueMessage( queue, offset, queue->size );
			if( scan == NULL ) break;
			if( scan->tag == SD_QTAG_EMPTY ){
				offset = 0;
				continue;
			}
			if( !QueueMessageSizeValid( queue, scan ) || scan->size > queue->size - offset ) break;
			if( scan->tag == tag ){
				payload = (u_int *)(scan + 1);
				scan->tag |= SD_QTAG_CLAIMED;
				break;
			}
			offset += scan->size;
			if( offset == queue->size ) offset = 0;
		}
DONE:
		queue->has_children = saved;
	}
	GS_NativeUnlock();
	return payload;
}

static SD_QUEUE_MSG *QueuePayloadHeader( SD_QUEUE *queue, void *payload )
{
	u_int offset;
	SD_QUEUE_MSG *message;
	if( !QueueOffset( queue, payload, &offset ) || offset < sizeof(*message) ) return NULL;
	offset -= sizeof(*message);
	message = QueueMessage( queue, offset, queue->size );
	if( message == NULL || !QueueMessageSizeValid( queue, message ) ||
		message->size > queue->size - offset ) return NULL;
	return message;
}

void SD_QueueReleaseTag( SD_QUEUE *queue, void *payload )
{
	SD_QUEUE_MSG	*msg ;

	GS_NativeLock() ;
	msg = QueuePayloadHeader( queue, payload );
	if( msg != NULL ) msg->tag &= ~SD_QTAG_CLAIMED ;
	GS_NativeUnlock() ;
}

void SD_QueueFreeTag( SD_QUEUE *queue, void *payload )
{
	SD_QUEUE_MSG	*msg ;

	GS_NativeLock() ;
	msg = QueuePayloadHeader( queue, payload );
	if( msg != NULL ) msg->tag = 0 ;
	GS_NativeUnlock() ;
}

int SD_QueuePopTag( SD_QUEUE *queue )
{
	SD_QUEUE_MSG	*msg ;
	void			*payload ;
	int				value ;

	value = 0 ;
	payload = SD_QueueFindTag( queue, SD_QTAG_LOAD_REPLY ) ;
	if( payload != NULL ){
		msg = ( SD_QUEUE_MSG * )( ( u_char * )payload - sizeof( SD_QUEUE_MSG ) ) ;
		value = msg->value ;
		SD_QueueFreeTag( queue, payload ) ;
	}
	return value ;
}

int SD_QueueTagValue( SD_QUEUE *queue, void *payload )
{
	SD_QUEUE_MSG	*msg ;

	msg = QueuePayloadHeader( queue, payload );
	return msg == NULL ? 0 : (int)(msg->size - sizeof(*msg));
}

void SD_QueueClose( SD_QUEUE *queue )
{
	int		busy ;

	if( queue != NULL ){
		GS_NativeLock() ;
		busy = queue->busy ;
		queue->closing = 1 ;
		queue->stop_wait = 1 ;
		queue->armed = 0 ;
		if( busy != 0 && GMD_GetStat() != 0 ){
			GMD_SendCmd4() ;
		}
		GS_NativeUnlock() ;
	}
}

int SD_QueueGetState( SD_QUEUE *queue )
{
	int		state ;

	state = 0 ;
	if( queue != NULL ){
		state = queue->armed ;
	}
	return state ;
}

int SD_QueueIsActive( void )
{
	int		active ;

	active = 0 ;
	if( GMD_GetStat() != 0 || SD_ActiveQueue != NULL ){
		active = 1 ;
	}
	return active ;
}

int SD_QueueStop( SD_QUEUE *queue )
{
	if( GMD_GetStat() == 0 ){
		queue->busy = 0 ;
		SD_ActiveQueue = NULL ;
	}
	return queue->busy ;
}

void SD_AddRef( SD_QUEUE *queue )
{
	GS_NativeLock() ;
	queue->refcount++ ;
	GS_NativeUnlock() ;
}

void SD_Release( SD_QUEUE *queue )
{
	GS_NativeLock() ;
	queue->refcount-- ;
	GS_NativeUnlock() ;
}

int SD_GetRefCount( SD_QUEUE *queue )
{
	return queue->refcount ;
}
