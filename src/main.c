#include "native_thread.h"
#include "mgs_type.h"
#include "system/libfs/libfs.h"
#include "system/libgv/libgv.h"
#include "pc_startup.h"
#include "pc_runtime.h"
#include <stdio.h>
#include <stdlib.h>
#include "crt_init.h"
#include "pc_renderer.h"

short	GM_ScrAdjX = 0 ;
short	GM_ScrAdjY = 0 ;
int	GM_Configuration = 0 ;
int	GM_Language = 0 ;

int main( int argc, char **argv )
{
	GS_LAUNCH_OPTIONS const *options ;

	GS_PC_RuntimeInitialize() ;

	if( !GS_StartupInitialize( argc, argv ) ){
		return 2 ;
	}
	__main() ;

	options = GS_StartupOptions() ;
	GM_Configuration = options->configuration ;
	GM_Language = options->language ;
	GM_ScrAdjX = options->screenX ;
	GM_ScrAdjY = options->screenY ;
	if( !GS_StartupExpectGameThread() ) return 1 ;

	if( !GS_RendererInitialize() ){
		GS_StartupGameThreadStartFailed() ;
		GS_StartupFailGame( "Unable to initialize the game window or graphics device." ) ;
		if( !options->child ) GS_PC_StartupError() ;
		return 1 ;
	}

	if( GS_NativeStartThread( "ZOE3MAIN", GameMainThread, NULL ) < 0 ){
		GS_StartupFailGame( "Unable to create the game thread." ) ;
		GS_StartupGameThreadStartFailed() ;
	}

	/* Game logic and rendering own a thread each; this one only waits for the
	   host loop to finish so main() can return the real exit code. */
	return GS_RendererRun() ;
}
