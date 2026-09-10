#include "mgs_type.h"
#include "libgv.h"
#include "native_handle.h"
#include "../libdg/libdg.h"
#include <limits.h>
#include <stdint.h>

MEM_BLOCK MEM_BlockPool[ 16 ] ;
MEM_HEAP MEM_ActiveHeap[ MEM_NUM_HEAPS ] ;
MEM_HEAP MEM_ShadowHeap[ MEM_NUM_HEAPS ] ;
u_char MEM_PendingFreeMask ;
u_char MEM_PendingGrowMask ;
u_int MEM_AllocFlags ;
float MEM_DebugTag ;
float MEM_DebugInfo ;

#define MEM_ALLOC_HEAP1_OVERRIDE	0x01
#define MEM_ALLOC_PACKET_MODE		0x02
#define MEM_ALLOC_PACKET_ARMED		0x10
#define MEM_ALLOC_PACKET_END		0x20

int MEM_AllocBitmapSlot( u_char *bitmap, int bitCount, int baseIndex )
{
	u_char	*bytePtr ;
	u_char	mask ;
	int		byteIndex ;
	int		bit ;
	int		slot ;

	for( byteIndex = 0; byteIndex < ( bitCount >> 3 ); byteIndex++ ){
		bytePtr = bitmap + byteIndex ;
		if( *bytePtr != 0xff ){
			slot = byteIndex * 8 + baseIndex ;
			for( bit = 0; bit < 8; bit++ ){
				mask = 1 << bit ;
				if( ( *bytePtr & mask ) == 0 ){
					*bytePtr |= mask ;
					return slot ;
				}
				slot++ ;
			}
		}
	}
	return -1 ;
}

void MEM_FreeBitmapSlot( u_char *bitmap, int index )
{
	bitmap[ index >> 3 ] &= ~( 1 << ( index & 7 ) ) ;
}

void DG_FreeMoveReplacePacket( void *ptr )
{
	MEM_Free( ptr ) ;
}

void DG_FreeLoadReplacePacket( void *ptr )
{
	MEM_Free( ptr ) ;
}

static MEM_BLOCK *get_block( void *ptr )
{
	u_char *data = ptr ;

	if( data == NULL ) return NULL ;
	return ( MEM_BLOCK * )( data - data[ -1 ] ) - 1 ;
}

void MEM_LockBlock( void *ptr )
{
	MEM_BLOCK *block = get_block( ptr ) ;

	if( block != NULL ) block->state = MEM_BLOCK_LOCKED ;
}

void MEM_UnlockBlock( void *ptr )
{
	MEM_BLOCK *block = get_block( ptr ) ;

	if( block != NULL && block->state == MEM_BLOCK_LOCKED ){
		block->state = MEM_BLOCK_USED ;
	}
}

void MEM_RequestFreeFlush( u_int heapId )
{
	MEM_PendingFreeMask |= ( u_char )( 1 << heapId ) ;
}

u_int MEM_GetTotalMemorySize( u_int heapId )
{
	return MEM_ActiveHeap[ heapId & 0xff ].total_size ;
}

int GV_GetFreeMemorySize( int heapId )
{
	return MEM_ActiveHeap[ heapId & 0xff ].free_size ;
}

void MEM_EnableHeap1Override( void )
{
	MEM_AllocFlags |= MEM_ALLOC_HEAP1_OVERRIDE ;
}

void MEM_DisableHeap1Override( void )
{
	MEM_AllocFlags &= ~MEM_ALLOC_HEAP1_OVERRIDE ;
}

u_int MEM_GetPacketMode( void )
{
	return MEM_AllocFlags & MEM_ALLOC_PACKET_MODE ;
}

void MEM_EnablePacketMode( void )
{
	u_int	flags ;

	flags = MEM_AllocFlags ;
	if( flags & MEM_ALLOC_PACKET_ARMED ){
		MEM_AllocFlags = flags | MEM_ALLOC_PACKET_MODE ;
	}
}

void MEM_DisablePacketMode( void )
{
	MEM_AllocFlags &= ~MEM_ALLOC_PACKET_MODE ;
}

void MEM_EndPacketMode( void )
{
	u_int	flags ;

	flags = MEM_AllocFlags ;
	if( flags & MEM_ALLOC_PACKET_ARMED ){
		flags |= MEM_ALLOC_PACKET_END ;
		flags &= ~( MEM_ALLOC_PACKET_MODE | MEM_ALLOC_PACKET_ARMED ) ;
		MEM_AllocFlags = flags ;
	}
}

void MEM_SetDebugTag( float value )
{
	MEM_DebugTag = value ;
}

void MEM_SetDebugInfo( float value )
{
	MEM_DebugInfo = value ;
}

float MEM_GetDebugTag( void )
{
	return MEM_DebugTag ;
}

float MEM_GetDebugInfo( void )
{
	return MEM_DebugInfo ;
}

int MEM_IsPoolEmpty( MEM_HEAP *heap )
{
	return heap->total_size == heap->free_size ;
}

void MEM_InitPools( void )
{
	MEM_BLOCK	*block ;
	MEM_HEAP	*active ;
	MEM_HEAP	*shadow ;
	u_int			i ;

	for( i = 0; i < MEM_NUM_HEAPS; i++ ){
		active = &MEM_ActiveHeap[ i ] ;
		if( active->block != NULL ){
			GS_HandleRetireRange( active->block->addr_next, active->total_size ) ;
		}
	}
	block = MEM_BlockPool ;
	for( i = 0; i < NELEMS( MEM_BlockPool ); i++, block++ ){
		block->addr_prev = NULL ;
		block->addr_next = NULL ;
		block->free_prev = NULL ;
		block->free_next = NULL ;
		block->size = 0 ;
		block->state = MEM_BLOCK_FREE ;
		block->align_shift = 0 ;
		block->heap_id = 2 ;
	}

	block = MEM_BlockPool ;
	for( i = 0; i < MEM_NUM_HEAPS; i++ ){
		active = &MEM_ActiveHeap[ i ] ;
		active->block = block++ ;
		active->block_alt = block++ ;
		active->total_size = 0 ;
		active->free_size = 0 ;
		active->pending_free = NULL ;
		active->block->state = MEM_BLOCK_USED ;
		active->block->size = 0 ;
		active->block->addr_prev = NULL ;
		active->block->addr_next = NULL ;
		active->block->free_prev = NULL ;
		active->block->free_next = NULL ;
		active->block_alt->state = MEM_BLOCK_USED ;
		active->block_alt->size = 0 ;
		active->block_alt->addr_prev = NULL ;
		active->block_alt->addr_next = NULL ;
		active->block_alt->free_prev = NULL ;
		active->block_alt->free_next = NULL ;

		shadow = &MEM_ShadowHeap[ i ] ;
		shadow->block = block++ ;
		shadow->block_alt = block++ ;
		shadow->total_size = 0 ;
		shadow->free_size = 0 ;
		shadow->pending_free = NULL ;
		shadow->block->state = MEM_BLOCK_USED ;
		shadow->block->size = 0 ;
		shadow->block->addr_prev = NULL ;
		shadow->block->addr_next = NULL ;
		shadow->block->free_prev = NULL ;
		shadow->block->free_next = NULL ;
		shadow->block_alt->state = MEM_BLOCK_USED ;
		shadow->block_alt->size = 0 ;
		shadow->block_alt->addr_prev = NULL ;
		shadow->block_alt->addr_next = NULL ;
		shadow->block_alt->free_prev = NULL ;
		shadow->block_alt->free_next = NULL ;
	}

	MEM_PendingFreeMask = 0 ;
	MEM_PendingGrowMask = 0 ;
	MEM_AllocFlags = 0 ;
	MEM_DebugTag = 0.0f ;
	MEM_DebugInfo = 0.0f ;
}

void MEM_SetPoolRegion( u_int heapId, void *baseAddr, u_int size )
{
	MEM_HEAP	*shadow ;

	heapId &= 0xff ;
	DBG_Printf( "set memory block %d : addr %p, size %x", heapId, baseAddr, size ) ;

	shadow = &MEM_ShadowHeap[ heapId ] ;
	shadow->total_size = size ;
	shadow->free_size = size ;
	shadow->pending_free = NULL ;
	shadow->block->addr_next = baseAddr ;
	shadow->block->free_next = baseAddr ;
	shadow->block_alt->addr_prev = baseAddr ;
	shadow->block_alt->free_prev = baseAddr ;

	if( !MEM_IsPoolEmpty( shadow ) ){
		MEM_PendingGrowMask |= ( u_char )( 1 << heapId ) ;
	} else if( baseAddr != NULL ){
		MEM_GrowPool( heapId ) ;
	}
}

void MEM_GrowPool( u_int heapId )
{
	MEM_HEAP	*active ;
	MEM_HEAP	*shadow ;
	MEM_BLOCK	*newBlock ;

	heapId &= 0xff ;
	active = &MEM_ActiveHeap[ heapId ] ;
	shadow = &MEM_ShadowHeap[ heapId ] ;
	GS_HandleRetireRange( active->block->addr_next, active->total_size ) ;

	*active->block     = *shadow->block ;
	*active->block_alt = *shadow->block_alt ;

	active->pending_free = NULL ;
	active->total_size = shadow->total_size ;
	active->free_size = shadow->free_size ;

	newBlock = active->block->addr_next ;
	newBlock->addr_prev = active->block ;
	newBlock->addr_next = active->block_alt ;
	newBlock->free_prev = active->block ;
	newBlock->free_next = active->block_alt ;
	newBlock->size = active->total_size ;
	newBlock->heap_id = ( short )heapId ;
	newBlock->state = MEM_BLOCK_FREE ;

	DBG_Printf( "memory block change %d : %p, %x %p",
		heapId, newBlock, active->total_size, active->block->free_next ) ;
}

void *MEM_Alloc( u_int size, u_int heapId, u_int align )
{
	MEM_HEAP	*heap;
	MEM_BLOCK	*block, *rest;
	u_int		need, alloc_size;
	u_char		shift;
	u_char		*data;
	uintptr_t	address;

	heapId &= 0xff;
	if( MEM_AllocFlags & MEM_ALLOC_PACKET_MODE ) heapId = 3;
	if( MEM_AllocFlags & MEM_ALLOC_HEAP1_OVERRIDE ) heapId = 1;
	align &= 0xff;

	if( heapId >= MEM_NUM_HEAPS || size > UINT_MAX - 15 - MEM_BLOCK_HDR_SIZE ) return NULL;
	need = NORM16( size ) + MEM_BLOCK_HDR_SIZE;
	heap = &MEM_ActiveHeap[ heapId ];
	if( heap->block == NULL ) return NULL;

	for( block = heap->block->free_next ; block != NULL ; block = block->free_next ){
		if( block->size < need ) continue;

		if( align <= 16 ){
			shift = 0;
			data = ( u_char * )( block + 1 );
			alloc_size = need;
		} else {

			address = ( uintptr_t )( block + 1 );
			if( address > UINTPTR_MAX - ( align - 1 ) ) continue;
			address = ( address + align - 1 ) & ~( ( uintptr_t )align - 1 );
			data = ( u_char * )address;
			shift = ( u_char )( data - ( u_char * )( block + 1 ) );
			if( shift > UINT_MAX - need ) continue;
			alloc_size = need + shift;
			if( block->size < alloc_size ) continue;
		}
		break;
	}
	if( block == NULL ) return NULL;

	block->align_shift = shift;
	if( shift != 0 ) *( data - 1 ) = shift;

	if( block->size - alloc_size > MEM_BLOCK_HDR_SIZE ){

		rest = ( MEM_BLOCK * )( ( u_char * )block + alloc_size );
		rest->size = block->size - alloc_size;
		rest->free_prev = block->free_prev;
		rest->addr_prev = block;
		rest->addr_next = block->addr_next;
		rest->free_next = block->free_next;
		rest->state = MEM_BLOCK_FREE;
		rest->heap_id = ( short )heapId;

		block->addr_next->addr_prev = rest;
		block->free_next->free_prev = rest;
		block->free_prev->free_next = rest;
		block->addr_next = rest;

		block->state = MEM_BLOCK_USED;
		block->size = alloc_size;
	} else {

		block->state = MEM_BLOCK_USED;
		block->free_prev->free_next = block->free_next;
		block->free_next->free_prev = block->free_prev;
	}

	block->heap_id = ( short )heapId;
	heap->free_size -= block->size;

	return data;
}

void MEM_Free( void *ptr )
{
	MEM_BLOCK	*block;

	block = get_block( ptr );
	if( block != NULL && block->state == MEM_BLOCK_USED ){
		block->free_next = MEM_ActiveHeap[ block->heap_id ].pending_free;
		MEM_ActiveHeap[ block->heap_id ].pending_free = block;
		block->state = MEM_BLOCK_PENDING_FREE;
	}
}

void MEM_FlushPendingFrees( u_int heapMask )
{
	MEM_HEAP	*heap;
	MEM_BLOCK	*block, *next, *end;
	u_int		mask;
	int			i;

	mask = heapMask & 0xff;
	heap = MEM_ActiveHeap;

	for( i = 0 ; i < MEM_NUM_HEAPS ; i++, heap++, mask >>= 1 ){
		if( ( mask & 1 ) == 0 ) continue;

		end = heap->block_alt;
		block = heap->block->addr_next;
		while( block != end ){
			next = block->addr_next;
			if( block->state == MEM_BLOCK_USED ){
				block->free_next = heap->pending_free;
				heap->pending_free = block;
				block->state = MEM_BLOCK_PENDING_FREE;
			}
			block = next;
		}
	}
}

void MEM_MergeFreeBlock( MEM_BLOCK *block )
{
	MEM_HEAP	*heap;
	MEM_BLOCK	*prev, *next;

	GS_HandleRetireRange( block, block->size );
	heap = &MEM_ActiveHeap[ block->heap_id ];
	heap->free_size += block->size;
	block->state = MEM_BLOCK_FREE;

	prev = block->addr_prev;
	if( prev->state == MEM_BLOCK_FREE ){

		prev->size += block->size;
		prev->addr_next = block->addr_next;
		block->addr_next->addr_prev = prev;

		next = block->addr_next;
		if( next->state == MEM_BLOCK_FREE ){

			next->free_prev->free_next = next->free_next;
			next->free_next->free_prev = next->free_prev;
			prev->size += next->size;
			prev->addr_next = next->addr_next;
			next->addr_next->addr_prev = prev;
		}
		return;
	}

	next = block->addr_next;
	if( next->state == MEM_BLOCK_FREE ){

		block->size += next->size;
		block->free_prev = next->free_prev;
		block->free_next = next->free_next;
		block->free_prev->free_next = block;
		block->free_next->free_prev = block;
		block->addr_next = next->addr_next;
		next->addr_next->addr_prev = block;
		return;
	}

	block->free_prev = heap->block;
	block->free_next = heap->block->free_next;
	heap->block->free_next->free_prev = block;
	heap->block->free_next = block;
}

void MEM_Update( void )
{
	MEM_HEAP	*heap;
	MEM_BLOCK	*block, *next;
	int			i;

	heap = MEM_ActiveHeap;
	for( i = 0 ; i < MEM_NUM_HEAPS ; i++, heap++ ){
		block = heap->pending_free;
		while( block != NULL ){
			next = block->free_next;
			MEM_MergeFreeBlock( block );
			block = next;
		}
		heap->pending_free = NULL;
	}

	if( MEM_AllocFlags & MEM_ALLOC_PACKET_END ){
		if( MEM_IsPoolEmpty( &MEM_ActiveHeap[ MEM_NUM_HEAPS - 1 ] ) ){
			DG_ResizePacketMemory( 0 );
			DBG_Printf( "---- packet mem system end ----" );
			MEM_AllocFlags &= ~MEM_ALLOC_PACKET_END;
		} else {
			if( DG_FrameSkipCount < 2 ) DG_FrameSkipCount = 2;
		}
	}

	if( MEM_PendingGrowMask != 0 ){
		heap = MEM_ActiveHeap;
		for( i = 0 ; i < MEM_NUM_HEAPS ; i++, heap++ ){
			if( ( MEM_PendingGrowMask & ( 1 << i ) ) == 0 ) continue;
			if( MEM_IsPoolEmpty( heap ) ){
				MEM_PendingGrowMask &= ~( 1 << i );
				MEM_GrowPool( i );
			}
		}
	}

	if( MEM_PendingFreeMask != 0 ){
		MEM_FlushPendingFrees( MEM_PendingFreeMask );
		MEM_PendingFreeMask = 0;
	}
}

u_int MEM_GetLargestFreeSize( u_int heapId )
{
	MEM_HEAP	*heap;
	MEM_BLOCK	*block;
	u_int		largest;

	heapId &= 0xff;
	if( heapId >= MEM_NUM_HEAPS ) return 0;
	heap = &MEM_ActiveHeap[ heapId ];
	if( heap->block == NULL ) return 0;
	largest = 0;
	for( block = heap->block->free_next ; block != NULL ; block = block->free_next ){
		if( largest < block->size ) largest = block->size;
	}

	return largest > MEM_BLOCK_HDR_SIZE ? largest - MEM_BLOCK_HDR_SIZE : 0;
}

void MEM_ShrinkBlock( void *ptr, u_int newSize )
{
	MEM_BLOCK	*block, *rest;
	u_int		new_total, rest_size, prefix, rounded;

	if( newSize > UINT_MAX - 15 ) return;
	block = get_block( ptr );
	if( block == NULL || ( block->state != MEM_BLOCK_USED && block->state != MEM_BLOCK_LOCKED ) ) return;
	prefix = ( u_int )( ( u_char * )ptr - ( u_char * )block );
	rounded = NORM16( newSize );
	if( prefix > block->size || rounded > block->size - prefix ) return;

	new_total = prefix + rounded;
	rest_size = block->size - new_total;

	if( rest_size <= MEM_BLOCK_HDR_SIZE ) return;
	rest = ( MEM_BLOCK * )( ( u_char * )block + new_total );
	GS_HandleRetireRange( rest, rest_size );

	rest->size = rest_size;
	rest->state = MEM_BLOCK_USED;
	rest->heap_id = block->heap_id;
	rest->align_shift = 0;
	rest->reserved14[ 0 ] = 0;
	rest->addr_prev = block;
	rest->addr_next = block->addr_next;
	if( block->addr_next != NULL ) block->addr_next->addr_prev = rest;

	block->size = new_total;
	block->addr_next = rest;

	MEM_MergeFreeBlock( rest );
}
