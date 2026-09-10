#include "mgs_type.h"
#include "libgv.h"
#include "../libfs/loader_types.h"
#include "../libdg/libdg.h"
#include "pc_io.h"
#include "pc_startup.h"
#include <stdio.h>
#include <stdlib.h>

#include <string.h>

static void act_native_callback_failure( char const *operation,
	ACT_NODE const *node, ACT_VTABLE const *vtable, size_t callback )
{
	fprintf( stderr,
		"[game] fatal ACT %s callback: node=%p vtable=%p callback=%08llX\n",
		operation, ( void const * )node, ( void const * )vtable,
		( unsigned long long )callback ) ;
	fflush( stderr ) ;
	abort() ;
}

static ACT_VTABLE const *act_native_checked_vtable( char const *operation,
	ACT_NODE *node, int updateSlot )
{
	ACT_VTABLE const *vtable ;
	size_t callback ;

	vtable = node->vtable ;
	if( vtable == NULL ){
		act_native_callback_failure( operation, node, vtable, 0 ) ;
	}
	if( GS_NativeIsStageOverlayPointer( vtable ) ){
		callback = 0 ;
		if( updateSlot != 0 ){
			memcpy( &callback, &vtable->update, sizeof( vtable->update ) ) ;
		}else{
			memcpy( &callback, &vtable->destroy, sizeof( vtable->destroy ) ) ;
		}
		act_native_callback_failure( operation, node, vtable, callback ) ;
	}
	return vtable ;
}

static void act_native_update( ACT_NODE *node )
{
	ACT_VTABLE const *vtable ;

	vtable = act_native_checked_vtable( "update", node, 1 ) ;
	if( vtable->update == NULL ){
		act_native_callback_failure( "update", node, vtable, 0 ) ;
	}
	vtable->update( node ) ;
}

static void act_native_destroy( ACT_NODE *node )
{
	ACT_VTABLE const *vtable ;

	vtable = act_native_checked_vtable( "destroy", node, 0 ) ;
	if( vtable->destroy == NULL ){
		act_native_callback_failure( "destroy", node, vtable, 0 ) ;
	}
	vtable->destroy( node, 3 ) ;
}

void ACT_NullCallback( void )
{
	return ;
}

void ACT_UpdateAll( void )
{
	ACT_BUCKET	*bucket ;
	ACT_NODE	*node, *next ;
	u_int		killLevelMask ;
	int			kind ;
	GS_StartupQuiesceGameThread() ;
	GMD_PumpDeferredRead() ;
	ACT_FrameCount++ ;

	ACT_PauseMask = ACT_NextPauseMask ;

	if( ACT_PendingKillMask != 0 ){
		ACT_KillActorsByMask( ACT_PendingKillMask ) ;
		ACT_KillFlaggedActors( ACT_PendingKillMask ) ;
		ACT_PendingKillMask = 0 ;
	}

	bucket = ACT_BucketTable ;
	for( kind = ACT_NUM_KINDS ; kind > 0 ; kind-- ){
		node = bucket->pending.listNext ;
		while( node != &bucket->pending ){
			next = node->listNext ;
			ACT_ListInsertSorted( node ) ;
			node = next ;
		}
		bucket->pending.listPrev = &bucket->pending ;
		bucket->pending.listNext = &bucket->pending ;
		bucket++ ;
	}

	killLevelMask = CAM_Cameras[ 0 ].groupMask ;
	bucket = ACT_BucketTable ;
	for( kind = 0 ; kind < ACT_NUM_KINDS ; kind++ ){
		if( ( bucket->pauseMask & ACT_PauseMask ) == 0 ){
			node = bucket->active.listNext ;
			while( ( ACT_UpdateCursor = node ) != &bucket->active ){
				ACT_UpdateCursorNext = node->listNext ;
				act_native_update( node ) ;

				node = ACT_UpdateCursor ;
				next = ACT_UpdateCursorNext ;
				if( ( node->flags & ACT_NODE_KILL_PENDING ) && ( ( node->killMask & killLevelMask ) == 0 ) ){
					ACT_DestroyNode( node ) ;
					next = ACT_UpdateCursorNext ;
				}
				node = next ;
			}
		}
		bucket++ ;
	}

	if( ACT_FreeListSentinel.listNext != &ACT_FreeListSentinel ){
		node = ACT_FreeListSentinel.listNext ;
		do {
			next = node->listNext ;
			if( ( node->flags & ACT_NODE_HAS_CHILDREN ) == 0 ){
				node->listPrev->listNext = next ;
				next->listPrev = node->listPrev ;
				if( node != NULL ){
					act_native_destroy( node ) ;
				}
			}
			node = next ;
		} while( node != &ACT_FreeListSentinel ) ;
	}
}

void ACT_KillFlaggedActors( u_char flagMask )
{
	ACT_BUCKET	*bucket ;
	ACT_NODE	*node ;
	int			kind ;

	bucket = ACT_BucketTable ;
	for( kind = ACT_NUM_KINDS ; kind > 0 ; kind-- ){
		node = bucket->pending.listNext ;
		while( node != &bucket->pending ){
			if( flagMask & ACT_KILLMASK_AUTO ){
				if( ( bucket->autoKillMask & flagMask ) == 0 && ( node->flags & ACT_NODE_AUTOKILL ) == 0 ){
					node = node->listNext ;
					continue ;
				}
			} else if( flagMask & ACT_KILLMASK_TAG ){
				if( ( node->flags & ACT_NODE_FLAG_KILLTAG ) == 0 ){
					node = node->listNext ;
					continue ;
				}
			} else {
				node = node->listNext ;
				continue ;
			}
			ACT_DestroyNode( node ) ;
			node = bucket->pending.listNext ;
		}
		bucket++ ;
	}
}

void ACT_KillActorsByMask( u_char mask )
{
	ACT_BUCKET	*bucket ;
	ACT_NODE	*node, *next ;
	int			candidate, shouldKill ;
	int			kind ;

	DBG_Printf( "---- actor kill start ----\n" ) ;
	ACT_KillSweepActive = 1 ;

	bucket = ACT_BucketTable ;
	for( kind = 0 ; kind < ACT_NUM_KINDS ; kind++ ){
		node = bucket->active.listPrev ;
		while( node != &bucket->active ){
			next = node->listPrev ;

			candidate = ( bucket->autoKillMask & mask ) != 0
					|| ( ( mask & ACT_KILLMASK_AUTO ) && ( node->flags & ACT_NODE_AUTOKILL ) ) ;
			if( candidate ){
				if( mask & ACT_KILLMASK_AUTO ){
					shouldKill = 1 ;
				} else if( mask & ACT_KILLMASK_TAG ){
					shouldKill = ( node->flags & ACT_NODE_FLAG_KILLTAG ) != 0 ;
				} else {
					shouldKill = 0 ;
				}
				if( shouldKill && ( node->flags & ACT_NODE_HAS_PARENT ) == 0 ){
					ACT_DestroyNode( node ) ;
				}
			}
			node = next ;
		}
		bucket++ ;
	}

	ACT_KillSweepActive = 0 ;
	DBG_Printf( "---- actor kill end ----\n" ) ;
}

void ACT_InitAuxList( void )
{
	FS_InitLoaders() ;
}

void ACT_ClearAllLists( void )
{
	ACT_BUCKET	*bucket ;
	ACT_NODE	*node, *next ;
	int			kind ;

	bucket = ACT_BucketTable ;
	for( kind = ACT_NUM_KINDS ; kind > 0 ; kind-- ){
		node = bucket->pending.listNext ;
		while( node != &bucket->pending ){
			next = node->listNext ;
			ACT_ListInsertSorted( node ) ;
			node = next ;
		}
		bucket->pending.listPrev = &bucket->pending ;
		bucket->pending.listNext = &bucket->pending ;
		bucket++ ;
	}
}

void ACT_UpdateBuckets( void )
{
	ACT_BUCKET	*bucket ;
	ACT_NODE	*node, *next ;
	u_int		killLevelMask ;
	int			kind ;

	killLevelMask = CAM_Cameras[ 0 ].groupMask ;
	bucket = ACT_BucketTable ;
	for( kind = 0 ; kind < ACT_NUM_KINDS ; kind++ ){
		if( ( bucket->pauseMask & ACT_PauseMask ) == 0 ){
			node = bucket->active.listNext ;
			while( ( ACT_UpdateCursor = node ) != &bucket->active ){
				ACT_UpdateCursorNext = node->listNext ;
				act_native_update( node ) ;

				node = ACT_UpdateCursor ;
				next = ACT_UpdateCursorNext ;
				if( ( node->flags & ACT_NODE_KILL_PENDING ) && ( ( node->killMask & killLevelMask ) == 0 ) ){
					ACT_DestroyNode( node ) ;
					next = ACT_UpdateCursorNext ;
				}
				node = next ;
			}
		}
		bucket++ ;
	}
}

void ACT_DestroyList( void )
{
	ACT_NODE	*node, *next ;

	if( ACT_FreeListSentinel.listNext == &ACT_FreeListSentinel ) return ;

	node = ACT_FreeListSentinel.listNext ;
	do {
		next = node->listNext ;
		if( ( node->flags & ACT_NODE_HAS_CHILDREN ) == 0 ){
			node->listPrev->listNext = next ;
			next->listPrev = node->listPrev ;
			if( node != NULL ){
				act_native_destroy( node ) ;
			}
		}
		node = next ;
	} while( node != &ACT_FreeListSentinel ) ;
}
