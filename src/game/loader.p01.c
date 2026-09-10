#include <string.h>

#include "mgs_type.h"
#include "game.h"
#include "../system/libfs/libfs.h"
#include "../system/libgcl/libgcl.h"
#include "pc_startup.h"

STG_LOAD_REQUEST STG_LoadRequestWork ;
int STG_HandleTable[ STG_HANDLE_MAX ] ;

static void destroy_load_request( void *object, u_long flags )
{
	STG_LOAD_REQUEST *request = object ;
	STG_RequestFinalize( request, flags ) ;
}

static void update_load_request( void *object )
{
	STG_LOAD_REQUEST *request = object ;
	STG_RequestPoll( request ) ;
}

ACT_VTABLE const STG_LoadRequestVtable = {
	.destroy = destroy_load_request,
	.update = update_load_request
} ;

int STG_StartLoadRequest( STG_LOAD_REQUEST *request, char const *name )
{
	DBG_Printf( "__LoadRequest %s\n", name ) ;
	GM_LoadComplete = 0 ;
	if( name == NULL || strlen( name ) >= sizeof( request->name ) ){
		request->complete = STG_ERROR_STAGE ;
		return -1 ;
	}
	strcpy( request->name, name ) ;
	request->state = 0 ;
	return 0 ;
}

void STG_RequestReset( STG_LOAD_REQUEST *request )
{
	STG_LoadFinish( request->handle ) ;
	request->handle = NULL ;
	request->state = 0 ;
	request->complete = 0 ;
	ACT_InitNodeBase( &request->actor ) ;
	request->actor.vtable = &STG_LoadRequestVtable ;
}

void STG_RequestFinalize( STG_LOAD_REQUEST *request, u_long flags )
{
	STG_LOAD_INFO *load ;
	int result ;
	if( request->state == 2 ) return ;
	load = request->handle ;
	request->handle = NULL ;
	request->state = 2 ;
	request->actor.vtable = &STG_LoadRequestVtable ;
	result = STG_LoadFinish( load ) ;
	if( request->complete < 0 ) result = request->complete ;
	GM_LoadComplete = result < 0 ? result : 1 ;
	ACT_ReleaseNode( &request->actor, 0 ) ;

	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( request->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( request ) ;
	}
	if( result < 0 ){
		GS_StartupFailGame( STG_LoadErrorString( result ) ) ;
		GS_StartupExitGame() ;
	}
}

void STG_RequestPoll( STG_LOAD_REQUEST *request )
{
	if( request->state == 0 ){
		request->handle = STG_LoadInit( request->name ) ;
		if( request->handle == NULL ){
			request->complete = STG_GetLoadError() ;
		}else{
			request->complete = 0 ;
		}
		request->state = 1 ;
	}else if( request->state == 1 ){
		if( request->complete == 0 ){
			int result = STG_LoadUpdate( request->handle ) ;
			if( result <= 0 ) request->complete = result < 0 ? result : 1 ;
		}else{
			ACT_DestroyNode( &request->actor ) ;
		}
	}
}

void STG_BeginLoadRequest( char const *name )
{
	STG_LOAD_REQUEST	*request ;
	u_long			handle ;

	request = &STG_LoadRequestWork ;
	if( request != NULL ){
		STG_RequestReset( request ) ;
	}

	handle = ACT_CreateNode( request, 1, 0x80, 1 ) ;
	if( handle == 0 ){
		request->complete = STG_ERROR_RESOURCE ;
		ACT_DestroyNode( &request->actor ) ;
	}else if( STG_StartLoadRequest( request, name ) < 0 ){
		ACT_DestroyNode( &request->actor ) ;
	}
}

void STG_RequestLifecycleEvent( int enter, long fromState )
{
	if( fromState == 0xffff ){
		if( enter == 1 ){
			STG_RequestReset( &STG_LoadRequestWork ) ;
		}
		if( enter == 0 ){
			STG_RequestFinalize( &STG_LoadRequestWork, 2 ) ;
		}
	}
}

void STG_RequestOnEnter( void )
{
	STG_RequestLifecycleEvent( 1, 0xffff ) ;
}

void STG_RequestOnExit( void )
{
	STG_RequestLifecycleEvent( 0, 0xffff ) ;
}

void STG_ResetHandleTable( void )
{
	int	i ;

	for( i = STG_HANDLE_MAX - 1 ; i >= 0 ; i-- ){
		STG_HandleTable[ i ] = 0 ;
	}
}

void STG_ReleaseHandle( int index, void *args )
{
	if( STG_HandleTable[ index ] > 0 ){
		GCL_ExecProc( STG_HandleTable[ index ], args ) ;
	}
}

int DBG_ParseHandleTable( void )
{
	char	tags[ STG_HANDLE_MAX ] = "lrgciweda" ;
	int	i ;

	for( i = 0 ; i < STG_HANDLE_MAX ; i++ ){
		if( GCL_GetOption( tags[ i ] ) != NULL ){
			STG_HandleTable[ i ] = GCL_GetNextInt() ;
		}
	}
	return 1 ;
}
