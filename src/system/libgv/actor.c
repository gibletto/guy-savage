#include "mgs_type.h"
#include "libgv.h"
#include "native_handle.h"

u_int ACT_CreateModeFlags ;
DECL_ALIGN16 ACT_BUCKET ACT_BucketTable[ ACT_NUM_KINDS ] ALIGN16 ;
DECL_ALIGN16 ACT_NODE ACT_FreeListSentinel ALIGN16 ;
ACT_NODE *ACT_UpdateCursor ;
ACT_NODE *ACT_UpdateCursorNext ;
u_int ACT_KillSweepActive ;
u_int ACT_FrameCount ;
u_char ACT_PauseMask ;
u_char ACT_NextPauseMask ;
u_char ACT_PendingKillMask ;

DECL_ALIGN16 static u_char const kindPauseMasks[ ACT_NUM_KINDS ] ALIGN16 = {
	0, 0, 2, 7, 7, 7, 7, 2, 0
} ;
DECL_ALIGN16 static u_char const kindAutoKillMasks[ ACT_NUM_KINDS ] ALIGN16 = {
	5, 5, 6, 6, 6, 6, 6, 6, 5
} ;

static void release_actor( void *object, u_long flags )
{
	ACT_NODE *node ;

	node = object ;
	ACT_ReleaseNode( node, flags ) ;
}

ACT_VTABLE const ACT_NullVTable = {
	.destroy = release_actor,
	.update = ACT_NullUpdate
} ;

void ACT_PoolInit( void )
{
	ACT_BUCKET	*bucket ;
	int			kind ;

	for( kind = 0; kind < ACT_NUM_KINDS; kind++ ){
		bucket = &ACT_BucketTable[ kind ] ;

		bucket->active.listPrev = bucket->active.listNext = &bucket->active ;
		bucket->active.flags = 0 ;
		bucket->active.priority = 0 ;
		bucket->active.parent = NULL ;
		bucket->active.childHead = NULL ;
		bucket->active.childNext = NULL ;

		bucket->pending.listPrev = bucket->pending.listNext = &bucket->pending ;
		bucket->pending.flags = 0 ;
		bucket->pending.priority = 0xff ;
		bucket->pending.parent = NULL ;
		bucket->pending.childHead = NULL ;
		bucket->pending.childNext = NULL ;

		bucket->pauseMask = kindPauseMasks[ kind ] ;
		bucket->autoKillMask = kindAutoKillMasks[ kind ] ;
	}

	ACT_FreeListSentinel.priority = 0xff ;
	ACT_FreeListSentinel.childNext = NULL ;
	ACT_CreateModeFlags = 0 ;
	ACT_UpdateCursor = NULL ;
	ACT_UpdateCursorNext = NULL ;
	ACT_FrameCount = 0 ;
	ACT_PauseMask = 0 ;
	ACT_NextPauseMask = 0 ;
	ACT_PendingKillMask = 0 ;
	ACT_KillSweepActive = 0 ;
	ACT_FreeListSentinel.listPrev = ACT_FreeListSentinel.listNext = &ACT_FreeListSentinel ;
	ACT_FreeListSentinel.flags = 0 ;
	ACT_FreeListSentinel.parent = NULL ;
	ACT_FreeListSentinel.childHead = NULL ;

	ACT_TimerActorRegister() ;
}

u_long ACT_CreateNode( void *node, u_char kind, u_char priority, long staticFlag )
{
	ACT_NODE	*n ;
	u_long handle ;

	ACT_CreateNodeHook() ;

	n = ( ACT_NODE * )node ;
	handle = GS_HandleRegisterActor( n ) ;
	n->kind = kind ;
	n->handle = handle ;
	n->priority = priority ;
	n->flags = 0 ;
	n->reserved08 = 0 ;

	ACT_ListInsertTail( &ACT_BucketTable[ kind ].pending, node ) ;

	if( staticFlag == 1 ){
		n->flags |= ACT_NODE_STATIC ;
	}else{
		MEM_LockBlock( node ) ;
	}

	if( ACT_CreateModeFlags & ACT_CREATE_F_KILLTAG ){
		n->flags |= ACT_NODE_FLAG_KILLTAG ;
	}

	return n->handle ;
}

void ACT_DestroyNode( ACT_NODE *node )
{
	if( ACT_ValidateNode( node ) == 1 ){
		ACT_Unlink( node ) ;
		ACT_ListInsertTail( &ACT_FreeListSentinel, node ) ;
		ACT_DestroyChildren( node ) ;
	}
}

void ACT_ListInsertTail( ACT_NODE *listHead, ACT_NODE *node )
{
	ACT_NODE	*tail ;

	tail = listHead->listPrev ;

	tail->listNext = node ;
	node->listNext = listHead ;
	node->listPrev = tail ;
	listHead->listPrev = node ;
}

void ACT_ListInsertSorted( ACT_NODE *node )
{
	ACT_BUCKET	*bucket ;
	ACT_NODE	*sentinel, *prev, *next ;

	bucket = &ACT_BucketTable[ node->kind ] ;
	sentinel = &bucket->active ;
	prev = sentinel->listPrev ;

	if( ACT_ValidateNode( node ) == 0 ) return ;

	next = sentinel ;
	while( ( prev != sentinel ) && ( node->priority < prev->priority ) ){
		next = prev ;
		prev = prev->listPrev ;
	}

	node->listPrev = prev ;
	node->listNext = next ;
	prev->listNext = node ;
	next->listPrev = node ;
}

void ACT_CreateNodeHook( void )
{
}

void ACT_InitNodeBase( ACT_NODE *node )
{
	node->handle = 0 ;
	node->vtable = &ACT_NullVTable ;
	node->killMask = 0x7fffffff ;
	node->flags = 0 ;
	node->sigfunc = NULL ;
	node->parent = NULL ;
	node->childHead = NULL ;
	node->childNext = NULL ;
}

void ACT_ReleaseNode( ACT_NODE *node, u_long flags )
{
	GS_HandleRetire( node->handle, node ) ;
	node->vtable = &ACT_NullVTable ;

	if( ( node->flags & ACT_NODE_STATIC ) == 0 ){
		MEM_UnlockBlock( node ) ;
	}

	if( ( flags & ACT_RELEASE_FREEMEM ) && ( ( node->flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( node ) ;
	}
}

int ACT_ValidateNode( ACT_NODE *node )
{
	return GS_HandleHasActor( node ) ;
}

void ACT_ListPoolInit( void )
{
	int	kind ;

	for( kind = 0; kind < ACT_NUM_KINDS; kind++ ){
		ACT_InitNodeBase( &ACT_BucketTable[ kind ].active ) ;
		ACT_InitNodeBase( &ACT_BucketTable[ kind ].pending ) ;
	}
	ACT_InitNodeBase( &ACT_FreeListSentinel ) ;
}

void ACT_ListPoolShutdown( void )
{
	int	kind ;

	ACT_ReleaseNode( &ACT_FreeListSentinel, ACT_RELEASE_KEEPMEM ) ;
	for( kind = ACT_NUM_KINDS - 1; kind >= 0; kind-- ){
		ACT_ReleaseNode( &ACT_BucketTable[ kind ].pending, ACT_RELEASE_KEEPMEM ) ;
		ACT_ReleaseNode( &ACT_BucketTable[ kind ].active, ACT_RELEASE_KEEPMEM ) ;
	}
}

void ACT_Unlink( ACT_NODE *node )
{
	ACT_NODE	*prev, *next ;

	if( ( ACT_KillSweepActive == 1 ) && ( ACT_ValidateNode( node ) == 0 ) ) return ;

	next = node->listNext ;
	if( node == ACT_UpdateCursorNext ){
		ACT_UpdateCursorNext = next ;
	}

	prev = node->listPrev ;
	prev->listNext = next ;
	next->listPrev = prev ;

	ACT_DetachFromParent( node ) ;
	GS_HandleRetire( node->handle, node ) ;
	node->handle = 0 ;
}
