#include <string.h>

#include "mgs_type.h"
#include "game.h"
#include "../system/libfs/libfs.h"
#include "../system/libgcl/libgcl.h"
#include "../system/libhzx/libhzx.h"
#include "../system/libsnd/libsnd.h"
#include "pc_startup.h"

#define GM_STATUS_TRANSIENT_MASK	0x00010010
#define GM_STATUS_READY_BLOCK		0x000003f3
#define GM_GAMEOVER_WAIT_FRAMES		1200
#define STG_HANDLE_GAMEOVER		2
#define STG_HANDLE_CONTINUE		3
#define PAD_START			0x0008

static void update_bgm_task( void *object )
{
	STG_NOTIFY_WORK *work = object ;
	STG_NotifyLoadOnce( work ) ;
}

ACT_VTABLE const SD_BgmPlayTaskVtable = {
	.destroy = ACT_ConstructType_CF58,
	.update = update_bgm_task
} ;

void STG_PushLoadState( char const *name )
{
	strcpy( STG_LoadStateQueue->name[ STG_LoadStateDepth ], name ) ;
	STG_LoadStateDepth++ ;
}

void STG_PopLoadState( void )
{
	int	i ;

	if( STG_LoadStateDepth != 0 ){
		for( i = 0 ; i < STG_LoadStateDepth - 1 ; i++ ){
			strcpy( STG_LoadStateQueue->name[ i ],
				STG_LoadStateQueue->name[ i + 1 ] ) ;
		}
		STG_LoadStateDepth-- ;
	}
}

int STG_UpdateLoadTick( void )
{
	GM_GAME_INFO	*gameInfo ;
	int		load ;
	char		loadName[ STG_STAGE_NAME_LEN ] ;

	if( SD_CountActiveStreams() > 0 ){
		return 0 ;
	}

	while( SD_BgmStreamGetStatus() != 0 ){
	}

	ACT_MsgInit() ;
	GCL_ResetSysVars() ;
	load = 0 ;

	if( ( GM_LoadRequest & 1 ) != 0 ){
		load = 1 ;
		if( ( GM_LoadRequest & STG_REQ_RESIDENT ) != 0 ){
			strcpy( loadName, STG_GetResidentName() ) ;
			DBG_Printf( "resident stage load : %s\n", loadName ) ;
		}else if( STG_LoadStateDepth != 0 ){
			strcpy( loadName, STG_LoadStateQueue->name[ 0 ] ) ;
			DBG_Printf( "consecutive stage load stage : %s\n", loadName ) ;
		}else{
			strcpy( loadName, STG_GetCurrentName() ) ;
			DBG_Printf( "stage load : %s\n", loadName ) ;
		}
	}

	if( ( GM_LoadRequest & GM_REQ_SAVE_VAR ) != 0 ){
		GCL_SaveVar() ;
	}else if( ( GM_LoadRequest & GM_REQ_RESTORE_VAR ) != 0 ){
		GCL_RestoreVar() ;
	}

	gameInfo = ( GM_GAME_INFO * )linkvarbuf ;
	GCL_SaveLinkVar( &gameInfo->flags, sizeof( gameInfo->flags ) ) ;

	if( ( GM_LoadRequest & GM_REQ_CONTINUE ) != 0 ){
		gameInfo->field104a = gameInfo->field104c ;
		STG_ReleaseHandle( STG_HANDLE_CONTINUE, NULL ) ;
	}

	if( load == 1 ){
		if( ( GM_LoadRequest & STG_REQ_DEFER_RETRY ) == 0 ||
			STG_ResidentLoadReady == 1 ){
			if( FS_RetryPendingLoads() < 0 ){
				GS_StartupFailGame( STG_LoadErrorString( STG_ERROR_RESOURCE ) ) ;
				GS_StartupExitGame() ;
				return -1 ;
			}
		}else{
			FS_ClearLoadResult( STR_Strcode( ( u_char const * )"data.cnf" ) ) ;
		}
		COL_HzdReset() ;
		STG_BeginLoadRequest( loadName ) ;
	}

	STG_InitOrReset( load ) ;
	COL_HzdResetDefault() ;
	return 1 ;
}

int STG_ChangeStage( STG_LOAD_MANAGER_WORK *work )
{
	GM_GAME_INFO	*gameInfo ;
	u_int		loadRequest ;
	int		saveVariables ;

	if( GM_LoadComplete == 0 ){
		return 1 ;
	}
	if( GM_LoadComplete < 0 ){
		GS_StartupFailGame( STG_LoadErrorString( GM_LoadComplete ) ) ;
		GS_StartupExitGame() ;
		return -1 ;
	}

	GM_ChangeResident = 0 ;
	work->killing_count = 0 ;
	STG_ResidentLoadReady = 0 ;
	loadRequest = GM_LoadRequest ;
	saveVariables = ( loadRequest & GM_REQ_SAVE_VAR ) != 0 ;

	if( ( loadRequest & STG_REQ_RESIDENT ) != 0 ){
		STG_CommitResidentName() ;
		GM_LoadRequest = 0 ;
		if( STG_ProcessLoadQueue( STG_REQ_RESIDENT, saveVariables ) == 0 ){
			GM_SetArea( STG_GetCurrentName(),
				loadRequest & ~STG_REQ_RESIDENT ) ;
		}
		STG_ResidentLoadReady = 1 ;
	}else{
		GM_LoadRequest = 0 ;
		if( STG_ProcessLoadQueue( 0, saveVariables ) == 0 ){
			STG_CommitCurrentName() ;
		}
	}

	gameInfo = ( GM_GAME_INFO * )linkvarbuf ;
	if( saveVariables ){
		GCL_SaveLinkVar( gameInfo->residentStageName, sizeof( u_int ) ) ;
		GCL_SaveLinkVar( gameInfo->currentStageName, sizeof( u_int ) ) ;
		GCL_SaveLinkVar( &gameInfo->currentStageHash,
			sizeof( gameInfo->currentStageHash ) ) ;
	}

	DG_FrameSkipCount = 1 ;
	gameInfo->stagePlayTime = 0 ;
	PAD_ClearConfigFlag1( 0 ) ;
	PAD_ClearConfigFlag1( 1 ) ;
	GM_ResetSubsystemsForStage() ;

	DBG_Printf( "-- exec gcl script --\n" ) ;
	GCL_ExecScript() ;
	DBG_Printf( "-- end gcl script --\n" ) ;
	return 0 ;
}

int GM_UpdateGameOver( void )
{
	int	timer ;

	if( ( ( GM_GameStatus | GM_GameStatusScn ) & 0x10000 ) != 0 ){
		GM_GameStatus &= ~GM_STATUS_TRANSIENT_MASK ;
	}
	STG_ReleaseOldData() ;

	if( GM_GameOverTimer != 0 ){
		timer = GM_GameOverTimer ;
		if( timer > 0 ){
			ACT_NextPauseMask &= ~ACT_PAUSE_GAME ;
		}
		GM_LoadRequest = 0 ;

		if( timer > 0 ){
			timer-- ;
			if( timer == 0 ){
				ACT_NextPauseMask = ACT_PAUSE_GAME ;
				if( ( GM_GameOverFlag & GM_OVERFLAG_EXEC_CALLBACK ) == 0 ){
					STG_ReleaseHandle( STG_HANDLE_GAMEOVER, NULL ) ;
					GM_GameOverFlag |= GM_OVERFLAG_EXEC_CALLBACK ;
				}

				if( ( GM_GameOverFlag & GM_OVERFLAG_LOGO_START ) == 0 ){
					timer = -1 ;
					if( STG_TickCallback == NULL ){
						STG_RequestRestart() ;
						STG_FinalizeTransition( 0 ) ;
						return 1 ;
					}

					if( STG_TickCallback() == 0 ){
						timer = 1 ;
						DBG_Printf( "gameover no memory : wait\n" ) ;
						ACT_NextPauseMask &= ~ACT_PAUSE_GAME ;
					}else{
						GM_GameOverFlag |= GM_OVERFLAG_LOGO_START ;
					}
				}
			}
		}else if( ( GM_GameOverFlag & GM_OVERFLAG_LOGO_START ) == 0 &&
			( u_int )( ACT_TimerFrameCount - GM_GameOverStartTime ) >
			GM_GAMEOVER_WAIT_FRAMES ){
		DBG_Printf( "warning : gameover logo wait time over\n" ) ;
		GM_GameOverEnd( 0 ) ;
		timer = 2 ;
		}

		GM_GameOverTimer = timer ;
		return 1 ;
	}

	if( GM_LoadRequest != 0 &&
		( STG_IsLoadBusy() == 0 ||
		( STG_IsLoadBusy() == 1 &&
		( GM_GameOverFlag & GM_OVERFLAG_CLEARED ) != 0 ) ) ){
		ACT_NextPauseMask = 0 ;
		GM_GameStatus |= 1 ;
		PAD_SetConfigFlag1( 0 ) ;
		PAD_SetConfigFlag1( 1 ) ;
		DBG_Printf( "[%d] load request!\n", ACT_TimerFrameCount ) ;
		return 0 ;
	}

	if( ( ACT_PauseMask & 0xfe ) == 0 &&
		( ( GM_GameStatus | GM_GameStatusScn ) & GM_STATUS_READY_BLOCK ) == 0 &&
		GM_LoadRequest == 0 && DG_FrameSkipCount == 0 &&
		( GV_PadData[ GV_PAD_1 ].digitalPress & PAD_START ) != 0 ){
		CAM_UpdateReadyState() ;
	}
	CAM_NullHookA() ;
	return 1 ;
}

void STG_NotifyLoadOnce( STG_NOTIFY_WORK *work )
{
	int	status ;

	if( work->notified == 0 ){
		status = SD_BgmStreamGetStatus() ;
		if( status == 1 ){
			SD_BgmStreamSetAT( work->value, 0 ) ;
			work->notified = status ;
		}
	}
}

int COL_HzdTrapLoadCallback( void const *data, u_int id, int mode, u_int size,
	FS_RESOURCE_OWNER *owner )
{
	DBG_Printf( "TRAP LOAD ... (%x)\n", id ) ;
	return HZD_LoadTrapResource( data, id, mode, size, owner ) ;
}
