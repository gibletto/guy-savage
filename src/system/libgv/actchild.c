#include "mgs_type.h"
#include "libgv.h"
#include "../libhzx/libhzx.h"
#include "native_callback.h"
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

static void act_native_signal_callback_failure( char const *operation,
	ACT_NODE const *node, void const *callback )
{
	void *imageHandle ;
	void *stack[ 8 ] ;
	USHORT stackCount ;
	USHORT stackIndex ;

	imageHandle = ( void * )GetModuleHandleA( NULL ) ;

	fprintf( stderr,
		"[game] fatal ACT %s signal callback: node=%p callback=%p"
		" kind=%u priority=%u flags=%04X vtable=%p update=%p image=%p\n",
		operation, ( void const * )node, callback,
		node != NULL ? ( unsigned int )node->kind : 0U,
		node != NULL ? ( unsigned int )node->priority : 0U,
		node != NULL ? ( unsigned int )node->flags : 0U,
		node != NULL ? ( void const * )node->vtable : NULL,
		node != NULL && node->vtable != NULL ?
			( void const * )node->vtable->update : NULL,
		imageHandle ) ;
	stackCount = CaptureStackBackTrace( 0, 8, stack, NULL ) ;
	for( stackIndex = 0 ; stackIndex < stackCount ; stackIndex++ ){
		fprintf( stderr, "[game]   signal-stack[%u]=%p\n",
			( unsigned int )stackIndex, stack[ stackIndex ] ) ;
	}
	fflush( stderr ) ;
	abort() ;
}

static long act_native_invoke_signal( char const *operation, ACT_NODE *node,
	int signal, ACT_SIGNAL_VALUE value )
{
	void const *callback ;

	callback = ( void const * )node->sigfunc ;
	if( !GS_NativeCallbackIsExecutable( callback ) ){
		act_native_signal_callback_failure( operation, node, callback ) ;
	}
	return ( *node->sigfunc )( node, signal, value ) ;
}

void ACT_DetachFromParent( ACT_NODE *node )
{
	ACT_NODE	*parent, *child, *prev ;

	if( ( node->flags & ACT_NODE_HAS_PARENT ) == 0 ) return ;

	parent = node->parent ;
	if( parent->childHead == node ){
		parent->childHead = node->childNext ;
		if( node->childNext == NULL ){
			parent->flags &= ~ACT_NODE_HAS_CHILDREN ;
		}
	} else {
		prev = parent->childHead ;
		child = prev->childNext ;
		while( child != node ){
			prev = child ;
			child = prev->childNext ;
		}
		prev->childNext = node->childNext ;
	}
	node->parent = NULL ;
	node->flags &= ~ACT_NODE_HAS_PARENT ;
}

void ACT_ChildHookA( void )
{
}

void ACT_DestroyChildren( ACT_NODE *node )
{
	ACT_NODE	*child, *next ;

	if( ( node->flags & ACT_NODE_HAS_CHILDREN ) == 0 ) return ;

	child = node->childHead ;
	while( child != NULL ){
		next = child->childNext ;
		ACT_DestroyNode( child ) ;
		child = next ;
	}
}

int ACT_IsChildNode( ACT_NODE *parent, ACT_NODE *child )
{
	ACT_NODE	*node ;

	if( child == NULL ) return 0 ;
	if( ( parent->flags & ACT_NODE_HAS_CHILDREN ) == 0 ) return 0 ;

	for( node = parent->childHead; node != NULL; node = node->childNext ){
		if( node == child ) return 1 ;
	}
	return 0 ;
}

void ACT_ChildHookB( void )
{
}

void ACT_DestroyActor( u_long handle )
{
	ACT_NODE	*node ;

	node = ACT_ResolveHandle( handle ) ;
	ACT_DestroyNode( node ) ;
}

u_int ACT_IsHandleValid( u_long handle )
{
	ACT_NODE	*node ;

	node = ACT_ResolveHandle( handle ) ;
	return node != NULL ;
}

void ACT_AddChildActor( u_long parentHandle, u_long childHandle )
{
	ACT_NODE			*parent, *child, *tail ;

	parent = ACT_ResolveHandle( parentHandle ) ;

	child = ACT_ResolveHandle( childHandle ) ;

	if( parent == NULL || child == NULL ) return ;

	if( child->flags & ACT_NODE_HAS_PARENT ){
		DBG_Printf( "---- already someone's child" ) ;
		return ;
	}

	parent->flags |= ACT_NODE_HAS_CHILDREN ;
	child->parent = parent ;
	child->flags |= ACT_NODE_HAS_PARENT ;

	if( parent->childHead == NULL ){
		parent->childHead = child ;
	} else {
		tail = parent->childHead ;
		while( tail->childNext != NULL ) tail = tail->childNext ;
		tail->childNext = child ;
	}
}

void GV_SetActorSignalFunc( ACT_NODE *node, ACT_SIGNAL_CALLBACK callback )
{
	if( callback != NULL &&
		!GS_NativeCallbackIsExecutable( ( void const * )callback ) ){
		act_native_signal_callback_failure( "register", node,
			( void const * )callback ) ;
	}
	node->sigfunc = callback ;
}

void ACT_SignalChildren( u_long handle, int signal, ACT_SIGNAL_VALUE value )
{
	ACT_NODE	*node, *child ;

	node = ACT_ResolveHandle( handle ) ;
	if( node == NULL ) return ;

	child = node->childHead ;
	if( child == NULL ) return ;

	do {
		if( child->sigfunc != NULL ){
			( void )act_native_invoke_signal( "child", child, signal, value ) ;
		}
		child = child->childNext ;
	} while( child != NULL ) ;
}

long ACT_SignalParent( u_long handle, int signal, ACT_SIGNAL_VALUE value )
{
	ACT_NODE	*node, *parent ;

	node = ACT_ResolveHandle( handle ) ;
	if( node == NULL ) return -1 ;

	parent = node->parent ;
	if( parent == NULL ) return -1 ;
	if( parent->sigfunc == NULL ) return -1 ;

	return act_native_invoke_signal( "parent", parent, signal, value ) ;
}

long ACT_SignalActor( u_long handle, int signal, ACT_SIGNAL_VALUE value )
{
	ACT_NODE	*node ;

	node = ACT_ResolveHandle( handle ) ;
	if( node == NULL || node->sigfunc == NULL ) return 0 ;

	return act_native_invoke_signal( "actor", node, signal, value ) ;
}
