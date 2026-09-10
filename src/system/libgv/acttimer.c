#include "mgs_type.h"
#include "libgv.h"
#include "../libfs/loader_types.h"
#include "../libdg/libdg.h"
#include "pc_io.h"
#include "pc_model.h"

DECL_ALIGN16 ACT_NODE ACT_SyncFrameTask ALIGN16 ;
DECL_ALIGN16 ACT_NODE ACT_UpdateHookTask ALIGN16 ;
DECL_ALIGN16 ACT_NODE ACT_TimerActor ALIGN16 ;
u_int ACT_TimerFrameCount ;

static void timer_update( void *work )
{
	( void )work ;
	ACT_TimerActorTick() ;
}

ACT_VTABLE const ACT_UpdateHookVtable = {
	.destroy = ACT_ConstructType_1B70,
	.update = ACT_FrameUpdateEntry
} ;

ACT_VTABLE const ACT_SyncFrameVtable = {
	.destroy = ACT_DestructSyncFrameTask,
	.update = DG_SyncFrame
} ;

ACT_VTABLE const ACT_TimerVtable = {
	.destroy = ACT_ConstructType_1BB0,
	.update = timer_update
} ;

void ACT_InvokeVtableSlot( void *obj )
{
	HUD_CAPTION_SLOT *slot ;

	slot = obj ;
	slot->tick( slot ) ;
}

void ACT_CreateSyncFrameTask( ACT_NODE *obj )
{
	ACT_InitNodeBase( obj );
	obj->vtable = &ACT_SyncFrameVtable ;
}

void ACT_FrameUpdateEntry( void *thisAdj )
{
	DG_FrameEndAct( thisAdj ) ;
}

void ACT_CreateUpdateHookTask( ACT_NODE *obj )
{
	ACT_InitNodeBase( obj );
	obj->vtable = &ACT_UpdateHookVtable ;
}

static int load_texture( void *data, u_int id, int mode, u_int size )
{
	( void )id ;
	( void )mode ;
	return DG_LoadInitTri( data, ( int )id, size ) ;
}

void ACT_InitFrameTasks( void )
{
	ACT_NODE	*task ;
	u_long		handle ;

	FS_RegisterOwnedLoader( 0x0d, AN_LoadModelResource );
	FS_RegisterOwnedLoader( 0x0e, AN_LoadModelResource );
	FS_RegisterLoader( 0x1d, FS_LoadCvd, 0 );
	FS_RegisterLoader( 0x03, load_texture, 0 );
	FS_RegisterLoader( 0x06, FS_LoadLight, 0 );
	FS_RegisterLoader( 0x20, FS_LoadCvg, 0 );

	task = &ACT_SyncFrameTask ;
	if( task ){
		ACT_CreateSyncFrameTask( task );
	}
	handle = ACT_CreateNode( task, 0, 1, 1 );
	if( handle == 0 ){
		ACT_DestroyNode( task );
	}

	task = &ACT_UpdateHookTask ;
	if( task ){
		ACT_CreateUpdateHookTask( task );
	}
	handle = ACT_CreateNode( task, 0, 0, 1 );
	if( handle == 0 ){
		ACT_DestroyNode( task );
	}
}

void ACT_ResetOrDestroySyncTasks( int mode, long sentinel )
{
	if( sentinel == 0xffff ){
		if( mode == 1 ){
			ACT_CreateSyncFrameTask( &ACT_SyncFrameTask );
			ACT_CreateUpdateHookTask( &ACT_UpdateHookTask );
		}
		if( mode == 0 ){
			ACT_UpdateHookTask.vtable = &ACT_UpdateHookVtable ;
			ACT_ReleaseNode( &ACT_UpdateHookTask, 0 );
			ACT_SyncFrameTask.vtable = &ACT_SyncFrameVtable ;
			ACT_ReleaseNode( &ACT_SyncFrameTask, 0 );
		}
	}
}

void ACT_InitSyncTaskPair( void )
{
	ACT_ResetOrDestroySyncTasks( 1, 0xffff );
}

void ACT_TermSyncTaskPair( void )
{
	ACT_ResetOrDestroySyncTasks( 0, 0xffff );
}

void ACT_TimerActorRegister( void )
{
	ACT_NODE	*actor ;
	u_long		handle ;

	actor = &ACT_TimerActor ;
	if( actor ){
		ACT_InitTimerHardware( actor );
	}
	handle = ACT_CreateNode( actor, 0, 0x80, 1 );
	if( handle == 0 ){
		ACT_DestroyNode( actor );
	}
	PAD_InitPad();
	ACT_TimerFrameCount = 0 ;
}

void ACT_InitTimerHardware( ACT_NODE *actor )
{
	ACT_InitNodeBase( actor );
	actor->vtable = &ACT_TimerVtable ;
}

void ACT_TimerActorTick( void )
{
	if( ACT_PauseMask == 0 ){
		ACT_MsgSwapBuffers();
	}
	PAD_Update();
	MEM_Update();
	ACT_TimerFrameCount++ ;
}

void GV_InitSystem( void )
{
	u_int	heapId ;

	DBG_Printf( "\nGV_InitSystem\n\n" ) ;
	MEM_InitPools() ;
	for( heapId = 0 ; heapId < MEM_NUM_HEAPS ; heapId++ ){
		MEM_SetPoolRegion( heapId, GS_NativeMemoryPoolRegion( heapId ),
			GS_NativeMemoryPoolSize( heapId ) ) ;
	}
	ACT_InitAuxList() ;
	FS_LoaderTableInit() ;
	ACT_PoolInit() ;
}

void ACT_TimerActorInitShutdown( int mode, long sentinel )
{
	if( sentinel == 0xffff ){
		if( mode == 1 ){
			ACT_InitTimerHardware( &ACT_TimerActor );
		}
		if( mode == 0 ){
			ACT_TimerActor.vtable = &ACT_TimerVtable ;
			ACT_ReleaseNode( &ACT_TimerActor, 0 );
		}
	}
}

void ACT_TimerActorInit( void )
{
	ACT_TimerActorInitShutdown( 1, 0xffff );
}

void ACT_TimerActorShutdown( void )
{
	ACT_TimerActorInitShutdown( 0, 0xffff );
}
