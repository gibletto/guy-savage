#include "mgs_type.h"
#include "libeft.h"
#include "../libgv/libgv.h"
#include "../../game/camera.h"

ACT_VTABLE const FX_PoolsVtable = {
	.destroy = ACT_DestructObjectA,
	.update = FX_PoolsUpdate
} ;

static CAM_ATTACH_CLIENT FX_SmallListSentinel ;
static CAM_ATTACH_TARGET FX_LargeListSentinel ;
static ACT_NODE FX_PoolsActor ;

void FX_InitPools( void )
{
	u_long	created ;

	COL_ClearPendingFlag() ;
	FX_SmallListSentinel.next = NULL ;
	FX_LargeListSentinel.next = NULL ;
	ACT_InitNodeBase( &FX_PoolsActor ) ;
	FX_PoolsActor.vtable = &FX_PoolsVtable ;
	created = ACT_CreateNode( &FX_PoolsActor, 0, 0x7f, 1 ) ;
	if( created == 0 ){
		ACT_DestroyNode( &FX_PoolsActor ) ;
	}
	else{
		FX_SmallListSentinel.next = NULL ;
		FX_LargeListSentinel.next = NULL ;
	}
}

void FX_ResetPools( void )
{
	COL_ClearPendingFlag() ;
	FX_SmallListSentinel.next = NULL ;
	FX_LargeListSentinel.next = NULL ;
}

void FX_PoolsUpdate( void *work )
{
	CAM_ATTACH_TARGET	*large ;
	CAM_ATTACH_CLIENT	*small ;

	( void )work ;
	if( ( ACT_PauseMask & 5 ) != 0 ) return ;

	large = FX_LargeListSentinel.next ;
	while( large != NULL ){
		large->flags &= 0xffff ;
		large = large->next ;
	}

	small = FX_SmallListSentinel.next ;
	while( small != NULL ){
		small->flags &= 0xffff ;
		small = small->next ;
	}
}

void FX_SmallListInsert( CAM_ATTACH_CLIENT *obj )
{
	CAM_ATTACH_CLIENT	*node ;

	node = obj ;
	node->next = FX_SmallListSentinel.next ;
	FX_SmallListSentinel.next = node ;
}

void FX_SmallListRemove( CAM_ATTACH_CLIENT *obj )
{
	CAM_ATTACH_CLIENT **link ;
	CAM_ATTACH_CLIENT	*cur ;

	link = &FX_SmallListSentinel.next ;
	cur = *link ;
	while( cur != NULL ){
		if( cur == obj ) break ;
		link = &cur->next ;
		cur = cur->next ;
	}
	if( cur != NULL ) *link = cur->next ;
}

void FX_LargeListInsert( CAM_ATTACH_TARGET *obj )
{
	CAM_ATTACH_TARGET	*node ;

	node = obj ;
	node->next = FX_LargeListSentinel.next ;
	FX_LargeListSentinel.next = node ;
}

void FX_LargeListRemove( CAM_ATTACH_TARGET *obj )
{
	CAM_ATTACH_TARGET **link ;
	CAM_ATTACH_TARGET	*cur ;

	link = &FX_LargeListSentinel.next ;
	cur = *link ;
	while( cur != NULL ){
		if( cur == obj ) break ;
		link = &cur->next ;
		cur = cur->next ;
	}
	if( cur != NULL ) *link = cur->next ;
}

void FX_PoolsRegister( s32 mode, s64 magic )
{
	if( magic == 0xffff ){
		if( mode == 1 ){
			CAM_AttachCreate( &FX_SmallListSentinel ) ;
			CAM_TargetCreate( &FX_LargeListSentinel ) ;
			ACT_InitNodeBase( &FX_PoolsActor ) ;
			FX_PoolsActor.vtable = &FX_PoolsVtable ;
		}
		if( mode == 0 ){
			FX_PoolsActor.vtable = &FX_PoolsVtable ;
			ACT_ReleaseNode( &FX_PoolsActor, 0 ) ;
			CAM_TargetDestroy( &FX_LargeListSentinel, 2 ) ;
			CAM_AttachDestroy( &FX_SmallListSentinel, 2 ) ;
		}
	}
}

void FX_PoolsAdd( void )
{
	FX_PoolsRegister( 1, 0xffff ) ;
}

void FX_PoolsRemove( void )
{
	FX_PoolsRegister( 0, 0xffff ) ;
}
