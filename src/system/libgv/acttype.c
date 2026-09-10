#include "mgs_type.h"
#include "libgv.h"
#include "native_handle.h"
#include "../libeft/libeft.h"
#include "../../game/camera.h"

void ACT_ConstructType_CE78( void *obj, u_long flags )
{
	ACT_NODE	*node ;

	node = ( ACT_NODE * )obj ;
	node->vtable = &STG_LoadManagerVtable ;
	ACT_ReleaseNode( node, 0 ) ;
	if( ( flags & 1 ) != 0 && ( node->flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( obj ) ;
	}
}

void ACT_MorphToType_CEB8( ACT_NODE *obj )
{
	ACT_InitNodeBase( obj ) ;
	obj->vtable = &SD_StreamVtable ;
}

void ACT_ConstructType_CEF8( void *obj, u_long flags )
{
	ACT_NODE	*node ;

	node = ( ACT_NODE * )obj ;
	node->vtable = &SD_VoiceLinkVtable ;
	ACT_ReleaseNode( node, 0 ) ;
	if( ( flags & 1 ) != 0 && ( node->flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( obj ) ;
	}
}

void ACT_ConstructType_CF58( void *obj, u_long flags )
{
	ACT_NODE	*node ;

	node = ( ACT_NODE * )obj ;
	node->vtable = &SD_BgmPlayTaskVtable ;
	ACT_ReleaseNode( node, 0 ) ;
	if( ( flags & 1 ) != 0 && ( node->flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( obj ) ;
	}
}

void ACT_DestructSyncFrameTask( void *obj, u_long flags )
{
	ACT_NODE	*node ;

	node = ( ACT_NODE * )obj ;
	node->vtable = &ACT_SyncFrameVtable ;
	ACT_ReleaseNode( node, 0 ) ;
	if( ( flags & 1 ) != 0 && ( node->flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( obj ) ;
	}
}

void ACT_ConstructType_1B70( void *obj, u_long flags )
{
	ACT_NODE	*node ;

	node = ( ACT_NODE * )obj ;
	node->vtable = &ACT_UpdateHookVtable ;
	ACT_ReleaseNode( node, 0 ) ;
	if( ( flags & 1 ) != 0 && ( node->flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( obj ) ;
	}
}

void ACT_ConstructType_1BB0( void *obj, u_long flags )
{
	ACT_NODE	*node ;

	node = ( ACT_NODE * )obj ;
	node->vtable = &ACT_TimerVtable ;
	ACT_ReleaseNode( node, 0 ) ;
	if( ( flags & 1 ) != 0 && ( node->flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( obj ) ;
	}
}

void ACT_NullUpdate( void *thisAdj )
{
	( void )thisAdj ;
}

void *ACT_CreateType2( u_int size )
{
	return MEM_Alloc( size, 2, 16 ) ;
}

void *ACT_CreateSized16( u_int size, u_char heapId )
{
	return MEM_Alloc( size, heapId, 16 ) ;
}

void ACT_RegisterIfNeeded( ACT_NODE *obj )
{
	if( ( obj->flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( obj ) ;
	}
}

void ACT_FreeCurrent( ACT_NODE *node )
{
	ACT_DetachFromParent( node ) ;
}

void ACT_DispatchA( u_long *handle, u_long childHandle )
{
	ACT_AddChildActor( *handle, childHandle ) ;
}

long ACT_DispatchB( u_long *handle, int signal, ACT_SIGNAL_VALUE value )
{
	return ACT_SignalParent( *handle, signal, value ) ;
}

void ACT_DispatchC( u_long *handle, int signal, ACT_SIGNAL_VALUE value )
{
	ACT_SignalChildren( *handle, signal, value ) ;
}

#define ACT_CLASS_HIER_MASK		0x7e00000000ULL
#define ACT_CLASS_HIER_ACTOR	0x0200000000ULL

void ACT_DispatchD( void )
{
	ACT_NullCallback() ;
}

void ACT_DispatchE( u_long handle )
{
	ACT_DestroyActor( handle ) ;
}

ACT_NODE *ACT_ResolveHandle( u_long handle )
{
	return GS_HandleResolveActor( handle ) ;
}

void ACT_MorphToType_1BF0( void *obj )
{
	ACT_NODE	*node ;

	node = ( ACT_NODE * )obj ;
	ACT_InitNodeBase( node ) ;
	node->vtable = &COL_UpdateVtable ;
}

void ACT_ConstructType_1BF0( void *obj, u_long flags )
{
	ACT_NODE	*node ;

	node = ( ACT_NODE * )obj ;
	node->vtable = &COL_UpdateVtable ;
	ACT_ReleaseNode( node, 0 ) ;
	if( ( flags & 1 ) != 0 && ( node->flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( node ) ;
	}
}

int ACT_IsQueueEmpty( CAM_ATTACH_CLIENT *handleHolder )
{
	return CAM_AttachIsValid( handleHolder ) == 0 ;
}

int ACT_IsFlagSet( CAM_ATTACH_TARGET *handleHolder )
{
	return CAM_TargetFind( handleHolder ) != 0 ;
}

int ACT_IsClassLookupMiss( CAM_ATTACH_TARGET *handleHolder )
{
	return CAM_TargetFind( handleHolder ) == 0 ;
}

int ACT_IsKindOfClass( CAM_ATTACH_TARGET *obj )
{
	CAM_ATTACH_CLIENT *found ;
	int		result ;

	found = CAM_TargetFind( obj ) ;
	result = 0 ;
	if( found != 0 ){
		result = 1 ;
		if( ( obj->flags & ACT_CLASS_HIER_MASK ) != ACT_CLASS_HIER_ACTOR ){
			result = 0 ;
		}
	}

	return result ;
}

void CAM_TargetNullMethod3( CAM_ATTACH_TARGET *target, int side )
{
	( void )target ;
	( void )side ;
}

void CAM_TargetNullMethod4( CAM_ATTACH_TARGET *target, FMATRIX *matrix )
{
	( void )target ;
	( void )matrix ;
}

void ACT_ConstructObjectA( ACT_NODE *obj )
{
	ACT_InitNodeBase( obj ) ;
	obj->vtable = &FX_PoolsVtable ;
}

void ACT_DestructObjectA( void *obj, u_long flags )
{
	ACT_NODE	*node ;

	node = ( ACT_NODE * )obj ;
	node->vtable = &FX_PoolsVtable ;
	ACT_ReleaseNode( node, 0 ) ;
	if( ( flags & 1 ) != 0 && ( node->flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( node ) ;
	}
}

void ACT_DestructObjectB( void *obj, u_long flags )
{
	SD_PCM_DRIVER	*self ;

	self = obj ;
	self->node.vtable = &SD_PcmDriverVtable ;
	SD_StreamDeadState( &self->ctrl ) ;
	ACT_ReleaseNode( &self->node, 0 ) ;
	if( ( flags & 1 ) != 0 && ( self->node.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( self ) ;
	}
}

void ACT_InvokeMemberVirtual( void *obj )
{
	SD_PCM_DRIVER	*self ;

	self = obj ;
	self->ctrl.tick( &self->ctrl ) ;
}
