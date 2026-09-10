#include <stdlib.h>

#include "game/game.h"
#include "system/libdg/libdg.h"
#include "system/libeft/libeft.h"
#include "system/libgv/libgv.h"
#include "system/libhzx/libhzx.h"
#include "system/libsnd/libsnd.h"
#include "crt_init.h"

typedef void ( *STARTUP_FUNC )( void ) ;

static STARTUP_FUNC CtorList[] = {
	ACT_FontOnEnter,
	STG_RequestOnEnter,
	HUD_CaptionInitAll,
	SD_DaemonReset,
	COL_HzdResetToDefault,
	ACT_InitSyncTaskPair,
	ACT_TimerActorInit,
	ACT_ListPoolInit,
	COL_InitAll,
	COL_EnablePool,
	COL_EnableSelfCollision,
	FX_PoolsAdd,
	FX_LevelListsAdd,
	NULL
} ;

static STARTUP_FUNC DtorList[] = {
	ACT_FontOnExit,
	STG_RequestOnExit,
	HUD_CaptionShutdownAll,
	SD_DaemonDestroy,
	ACT_TermSyncTaskPair,
	ACT_TimerActorShutdown,
	ACT_ListPoolShutdown,
	COL_ShutdownAll,
	COL_DisablePool,
	COL_DisableSelfCollision,
	FX_PoolsRemove,
	FX_LevelListsRemove,
	NULL
} ;

static STARTUP_FUNC *NextDtor = DtorList ;
static int MainInitialized ;

void __do_global_dtors( void )
{
	STARTUP_FUNC	func ;

	while( ( func = *NextDtor ) != NULL ){
		NextDtor++ ;
		func() ;
	}
}

void __do_global_ctors( void )
{
	STARTUP_FUNC	*func ;

	func = &CtorList[ sizeof( CtorList ) / sizeof( CtorList[ 0 ] ) - 1 ] ;
	while( func != CtorList ){
		( *--func )() ;
	}

	atexit( __do_global_dtors ) ;
}

void __main( void )
{
	if( MainInitialized == 0 ){
		MainInitialized = 1 ;
		__do_global_ctors() ;
	}
}
