#include <string.h>

#include "mgs_type.h"
#include "game.h"
#include "stage_image.h"
#include "../system/libfs/libfs.h"
#include "../system/libgcl/libgcl.h"
#include "../system/libsnd/libsnd.h"
#include "../system/libdg/libdg.h"
#include "pc_startup.h"
#include "libhzx.h"

static int STG_LoadLastTick ;
int STG_ResidentLoadReady ;
STG_LOAD_MANAGER_WORK STG_LoadManager ;
int ( *STG_TickCallback )( void ) ;

static void update_load_manager( void *object )
{
	STG_LOAD_MANAGER_WORK *work = object ;
	STG_LoadManagerTick( work ) ;
}

ACT_VTABLE const STG_LoadManagerVtable = {
	.destroy = ACT_ConstructType_CE78,
	.update = update_load_manager
} ;

#define GM_REQ_LOAD_STAGE		0x0001
#define GM_STATUS_VIBRATION_OFF		0x00000100
#define GM_STATUS_GAMEOVER_BLOCK	0x10000000
#define GM_STATUS_GAMEOVER_ACTIVE 0x00000003
#define GM_STATUS_TRANSIENT_MASK	0x00010010
#define GM_STATUS_READY_BLOCK		0x000003f3

#define GM_GAMEOVER_READY_MASK		0xfa
#define GM_GAMEOVER_WAIT_FRAMES		1200

#define STG_DESTROY_WAIT_COUNT		6
#define STG_DRAW_INHIBIT_COUNT		0x7fff0000
#define STG_CAM_MODE_LOAD		0x2001
#define STG_CAM_MODE_QUEUED		0x6001
#define STG_CAM_MODE_ALT			0x0010

#define STG_HANDLE_GAMEOVER		2
#define STG_HANDLE_CONTINUE		3
#define STG_HEAP_RESIDENT		1
#define STG_HEAP_NORMAL			2

#define PAD_START			0x0008

void STG_ReleaseOldData( void )
{
	GM_GAME_INFO	*gameInfo ;
	GV_PAD		*pad ;
	int		i ;

	gameInfo = ( GM_GAME_INFO * )linkvarbuf ;
	if( ( gameInfo->flags & 2 ) == 0 &&
		( ( GM_GameStatus | GM_GameStatusScn ) & GM_STATUS_VIBRATION_OFF ) == 0 ){
		for( i = 0 ; i < 2 ; i++ ){
			pad = &GV_PadData[ i * 2 ] ;
			if( GM_PadVibrations2[ i ] != 0 ){
				PAD_SetVibrationMotor( pad, GM_PadVibrations2[ i ] ) ;
			}
			if( GM_PadVibrations1[ i ] != 0 ){
				PAD_SetVibrationTime( pad, GM_PadVibrations1[ i ] ) ;
			}
		}
	}

	GM_PadVibrations2[ 1 ] = 0 ;
	GM_PadVibrations1[ 1 ] = 0 ;
	GM_PadVibrations2[ 0 ] = 0 ;
	GM_PadVibrations1[ 0 ] = 0 ;
}

int STG_IsLoadBusy( void )
{
	if( ( GM_GameStatus & GM_REQ_DEBUG_RESET ) != 0 ){
		return 1 ;
	}
	if( GM_GameOverFlag != 0 ){
		return 1 ;
	}
	if( GM_GameOverTimer != 0 ){
		return 1 ;
	}
	return 0 ;
}

int GM_GameOverStart( ACT_NODE *actor )
{
	if( GM_LoadRequest == 0 &&
		( GM_GameOverFlag & GM_OVERFLAG_START ) == 0 &&
		( ( GM_GameStatus | GM_GameStatusScn ) & GM_STATUS_GAMEOVER_BLOCK ) == 0 ){
		GM_GameStatus |= GM_STATUS_GAMEOVER_ACTIVE ;
		GM_GameOverFlag |= GM_OVERFLAG_START ;
		GM_GameOverTimer = -1 ;
		GM_GameOverStartTime = ACT_TimerFrameCount ;
		GM_GameOverActor = actor ;
		SD_StopAllStreamsInternal() ;
		PAD_SetConfigFlag1( 0 ) ;
		ACT_NextPauseMask &= GM_GAMEOVER_READY_MASK ;
		DBG_Printf( "gameover start by %p\n", (void *)GM_GameOverActor ) ;
		return 1 ;
	}

	DBG_Printf( "gameover start : cancel!\n" ) ;
	return 0 ;
}

void GM_GameOverEnd( ACT_NODE *actor )
{
	if( ( GM_GameOverFlag & 7 ) == GM_OVERFLAG_START ){
		if( GM_GameOverActor != actor ){
			DBG_Printf( "warning : gameover_end_actor is not same : %p %p\n",
				(void *)GM_GameOverActor, (void *)actor ) ;
		}
		GM_GameOverFlag |= GM_OVERFLAG_END_BY_ACTOR ;
		GM_GameOverTimer = 2 ;
		DBG_Printf( "gameover end\n" ) ;
		return ;
	}

	DBG_Printf( "gameover end : cancel!\n" ) ;
}

void STG_RequestRestart( void )
{
	GM_GameOverTimer = 0 ;
	GM_GameOverFlag |= GM_OVERFLAG_CLEARED ;
	PAD_ClearConfigFlag1( 0 ) ;
}

void STG_FinalizeTransition( int mode )
{
	GM_GAME_INFO	*gameInfo ;

	gameInfo = ( GM_GAME_INFO * )linkvarbuf ;
	if( mode == 0 ){
		gameInfo->continueCount++ ;
		GCL_SaveLinkVar( &gameInfo->continueCount, sizeof( gameInfo->continueCount ) ) ;
		GCL_SaveLinkVar( &gameInfo->totalPlayTime, sizeof( gameInfo->totalPlayTime ) ) ;
		GCL_SaveLinkVar( &gameInfo->field3e, sizeof( gameInfo->field3e ) ) ;
		if( gameInfo->field06 < 3 ){
			gameInfo->field104a = gameInfo->field104c ;
		}
	}
	GM_LoadRequest |= GM_REQ_DEBUG_RESET | GM_REQ_RESTORE_VAR | GM_REQ_CONTINUE ;
	DG_FrameSkipCount = STG_DRAW_INHIBIT_COUNT ;
}

void STG_ClearBuffer( void )
{
	if( !GM_ClearStageBss() ) GS_StartupFailGame( "Invalid stage image" );
}

int STG_ProcessLoadQueue( u_int flags, int mode )
{
	char	*next ;
	u_int	cameraFlags ;
	int	i ;

	next = NULL ;
	cameraFlags = ( mode == 1 ) ? STG_CAM_MODE_ALT : 0 ;
	if( STG_LoadStateDepth != 0 ){
		next = STG_LoadStateQueue->name[ 0 ] ;
	}
	if( next == NULL ){
		return 0 ;
	}

	if( ( flags & STG_REQ_RESIDENT ) == 0 ){
		for( i = 0 ; i < STG_LoadStateDepth - 1 ; i++ ){
			strcpy( STG_LoadStateQueue->name[ i ], STG_LoadStateQueue->name[ i + 1 ] ) ;
		}
		STG_LoadStateDepth-- ;
	}

	if( STG_LoadStateDepth != 0 ){
		next = STG_LoadStateQueue->name[ 0 ] ;
	}else{
		next = NULL ;
	}

	if( next != NULL ){
		GM_SetArea( next, cameraFlags | STG_CAM_MODE_QUEUED ) ;
	}else{
		GM_SetArea( STG_GetCurrentName(), cameraFlags | STG_CAM_MODE_LOAD ) ;
	}
	return 1 ;
}

void STG_LoadManagerTick( STG_LOAD_MANAGER_WORK *work )
{
	GM_GAME_INFO	*gameInfo ;
	u_int		loadRequest ;
	FS_RESOURCE font ;
	int		status ;
	int		load ;
	int		nextTimer ;
	int		streamCount ;
	int		delta ;
	int		justStarted ;
	int		keepWorking ;
	int		saveVariables ;
	char		loadName[ STG_STAGE_NAME_LEN ] ;

	gameInfo = ( GM_GAME_INFO * )linkvarbuf ;
	status = work->status ;
	justStarted = FALSE ;

	switch( status ){
	case STG_WAIT_LOAD:
		if( GM_LoadComplete < 0 ){
			GS_StartupFailGame( STG_LoadErrorString( GM_LoadComplete ) ) ;
			GS_StartupExitGame() ;
			return ;
		}
		if( GM_LoadComplete > 0 ){
			GM_ChangeResident = 0 ;
			work->killing_count = 0 ;
			loadRequest = GM_LoadRequest ;
			STG_ResidentLoadReady = 0 ;
			saveVariables = ( GM_LoadRequest & GM_REQ_SAVE_VAR ) != 0 ;

			if( ( GM_LoadRequest & STG_REQ_RESIDENT ) == 0 ){
				GM_LoadRequest = 0 ;
				if( STG_ProcessLoadQueue( 0, saveVariables ) == 0 ){
					STG_CommitCurrentName() ;
				}
			}else{
				STG_CommitResidentName() ;
				GM_LoadRequest = 0 ;
				if( STG_ProcessLoadQueue( STG_REQ_RESIDENT, saveVariables ) == 0 ){
					GM_SetArea( STG_GetCurrentName(), loadRequest & ~STG_REQ_RESIDENT ) ;
				}
				STG_ResidentLoadReady = 1 ;
			}

			if( saveVariables ){
				GCL_SaveLinkVar( gameInfo->residentStageName, sizeof( u_int ) ) ;
				GCL_SaveLinkVar( gameInfo->currentStageName, sizeof( u_int ) ) ;
				GCL_SaveLinkVar( &gameInfo->currentStageHash, sizeof( gameInfo->currentStageHash ) ) ;
			}

			DG_FrameSkipCount = 1 ;
			gameInfo->stagePlayTime = 0 ;
			PAD_ClearConfigFlag1( 0 ) ;
			PAD_ClearConfigFlag1( 1 ) ;
			GM_SetupChara() ;
			STG_ClearBuffer() ;
			CAM_ResetPartial() ;
			CAM_RequestUpdate() ;
			GV_PadData[ GV_PAD_1 ].overrideMask = 0 ;
			GV_PadData[ GV_PAD_2 ].overrideMask = 0 ;
			GV_PadData[ GV_PAD_1 ].configFlags = 0 ;
			GV_PadData[ GV_PAD_1 ].neutralMask = 0 ;
			GV_PadData[ GV_PAD_2 ].configFlags = 0 ;
			GV_PadData[ GV_PAD_2 ].neutralMask = 0 ;
			STG_ResetHandleTable() ;

			font = FS_GetResource( STR_StrcodeExt( "keepfont.row" ) ) ;
			if( font.data != NULL && HUD_FontInit( font.data, font.size ) < 0 ){
				GS_StartupFailGame( STG_LoadErrorString( STG_ERROR_FORMAT ) ) ;
				GS_StartupExitGame() ;
				return ;
			}

			SD_InitStreamSystem() ;
			CAM_NullHookB() ;
			CAM_SetClearColor() ;
			GM_ResetAllSystems() ;
			MEM_SetDebugTag( 0x1.99999ap-4f ) ;
			MEM_SetDebugInfo( 0.02f ) ;
			DG_SetDisplayOffset( GM_ScrAdjX, GM_ScrAdjY, 0 ) ;
			STG_TickCallback = NULL ;
			DBG_Printf( "-- exec gcl script --\n" ) ;
			GCL_ExecScript() ;
			DBG_Printf( "-- end gcl script --\n" ) ;

			justStarted = TRUE ;
			work->status = STG_WORKING ;
			status = STG_WORKING ;
		}
		break ;

	case STG_WORKING:
		if( ( ( GM_GameStatus | GM_GameStatusScn ) & 0x10000 ) != 0 ){
			GM_GameStatus &= ~GM_STATUS_TRANSIENT_MASK ;
		}
		STG_ReleaseOldData() ;
		keepWorking = TRUE ;

		if( GM_GameOverTimer == 0 ){
			if( GM_LoadRequest != 0 &&
				( STG_IsLoadBusy() == 0 ||
				( STG_IsLoadBusy() == 1 &&
				( GM_GameOverFlag & GM_OVERFLAG_CLEARED ) != 0 ) ) ){
				ACT_NextPauseMask = 0 ;
				GM_GameStatus |= GM_REQ_LOAD_STAGE ;
				PAD_SetConfigFlag1( 0 ) ;
				PAD_SetConfigFlag1( 1 ) ;
				DBG_Printf( "[%d] load request!\n", ACT_TimerFrameCount ) ;
				keepWorking = FALSE ;
			}else{
				if( ( ACT_PauseMask & 0xfe ) == 0 &&
					( ( GM_GameStatus | GM_GameStatusScn ) & GM_STATUS_READY_BLOCK ) == 0 &&
					GM_LoadRequest == 0 && DG_FrameSkipCount == 0 &&
					( GV_PadData[ GV_PAD_1 ].digitalPress & PAD_START ) != 0 ){
					CAM_UpdateReadyState() ;
				}
				CAM_NullHookA() ;
			}
		}else{
			nextTimer = ( int )GM_GameOverTimer ;
			if( nextTimer > 0 ){
				ACT_NextPauseMask &= ~ACT_PAUSE_GAME ;
			}
			GM_LoadRequest = 0 ;

			if( nextTimer > 0 ){
				nextTimer-- ;
				if( nextTimer == 0 ){
					ACT_NextPauseMask = ACT_PAUSE_GAME ;
					if( ( GM_GameOverFlag & GM_OVERFLAG_EXEC_CALLBACK ) == 0 ){
						STG_ReleaseHandle( STG_HANDLE_GAMEOVER, NULL ) ;
						GM_GameOverFlag |= GM_OVERFLAG_EXEC_CALLBACK ;
					}
					if( ( GM_GameOverFlag & GM_OVERFLAG_LOGO_START ) == 0 ){
						nextTimer = -1 ;
						if( STG_TickCallback == NULL ){
							STG_RequestRestart() ;
							STG_FinalizeTransition( 0 ) ;
							nextTimer = GM_GameOverTimer ;
						}else if( STG_TickCallback() == 0 ){
							DBG_Printf( "gameover no memory : wait\n" ) ;
							ACT_NextPauseMask &= ~ACT_PAUSE_GAME ;
							nextTimer = 1 ;
						}else{
							GM_GameOverFlag |= GM_OVERFLAG_LOGO_START ;
						}
					}
				}
			}else if( nextTimer < 0 &&
				( GM_GameOverFlag & GM_OVERFLAG_LOGO_START ) == 0 &&
				( u_int )( ACT_TimerFrameCount - GM_GameOverStartTime ) > GM_GAMEOVER_WAIT_FRAMES ){
				DBG_Printf( "warning : gameover logo wait time over\n" ) ;
				GM_GameOverEnd( 0 ) ;
				nextTimer = 2 ;
			}

			GM_GameOverTimer = nextTimer ;
		}

		if( !keepWorking ){
			DBG_Printf( "---- destroy stage ----\n" ) ;
			ACT_PendingKillMask |= ACT_KILLMASK_AUTO ;
			GM_ChangeResident = 1 ;
			DG_FrameSkipCount = STG_DRAW_INHIBIT_COUNT ;
			work->killing_count = STG_DESTROY_WAIT_COUNT ;
			work->status = STG_DESTROY_WAIT ;
			if( SD_CountActiveStreams() > 0 ){
				SD_StopAllStreamsInternal() ;
			}
			SD_BgmStreamStop() ;
		}
		status = work->status ;
		break ;

	case STG_DESTROY_WAIT:
		work->killing_count-- ;
		if( work->killing_count == 1 && ( GM_LoadRequest & GM_REQ_LOAD_STAGE ) != 0 ){
			if( ( GM_LoadRequest & STG_REQ_DEFER_RETRY ) == 0 || STG_ResidentLoadReady == 1 ){
				DBG_Printf( "---- request free normal ----\n" ) ;
				FS_LoaderTableShutdown() ;
				DG_InitTextureCache() ;
				MEM_RequestFreeFlush( STG_HEAP_NORMAL ) ;
			}
			if( ( GM_LoadRequest & STG_REQ_RESIDENT ) != 0 ){
				FS_PendingListClear() ;
				MEM_RequestFreeFlush( STG_HEAP_RESIDENT ) ;
				GM_InitResource() ;
				GM_NullStub2() ;
			}
		}

		if( work->killing_count == 0 ){
			streamCount = SD_CountActiveStreams() ;
			if( streamCount < 1 ){
				while( SD_BgmStreamGetStatus() != 0 ){
				}
				ACT_MsgInit() ;
				GCL_ResetSysVars() ;
				load = 0 ;

				if( ( GM_LoadRequest & GM_REQ_LOAD_STAGE ) != 0 ){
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
				GCL_SaveLinkVar( &gameInfo->flags, sizeof( gameInfo->flags ) ) ;

				if( ( GM_LoadRequest & GM_REQ_CONTINUE ) != 0 ){
					gameInfo->field104a = gameInfo->field104c ;
					STG_ReleaseHandle( STG_HANDLE_CONTINUE, NULL ) ;
				}

				if( load == 1 ){
					if( ( GM_LoadRequest & STG_REQ_DEFER_RETRY ) == 0 || STG_ResidentLoadReady == 1 ){
						if( FS_RetryPendingLoads() < 0 ){
							GS_StartupFailGame( STG_LoadErrorString( STG_ERROR_RESOURCE ) ) ;
							GS_StartupExitGame() ;
							return ;
						}
					}else{
						FS_ClearLoadResult( STR_Strcode( ( u_char const * )"data.cnf" ) ) ;
					}
					COL_HzdReset() ;
					STG_BeginLoadRequest( loadName ) ;
				}

				STG_InitOrReset( load ) ;
				COL_HzdResetDefault() ;
				work->status = STG_WAIT_LOAD ;
				status = STG_WAIT_LOAD ;
			}else{
				work->killing_count = 1 ;
			}
		}
		break ;
	}

	delta = DG_TickCount - STG_LoadLastTick ;
	if( status == STG_WORKING && ( ACT_PauseMask & 3 ) == 0 && !justStarted &&
		( ( GM_GameStatus | GM_GameStatusScn ) & GM_STATUS_GNO ) == 0 ){
		gameInfo->totalPlayTime += delta ;
		gameInfo->stagePlayTime += delta ;
	}
	STG_LoadLastTick += delta ;
}

void GM_InitSystem( void )
{
	STG_LOAD_MANAGER_WORK	*work ;
	u_long			handle ;

	DBG_Printf( "GM_InitSystem\n" ) ;
	GM_InitChara() ;
	GM_InitScript() ;
	GM_InitResource() ;
	FS_RegisterLoader( 1, GM_LoadInitBin, 0 ) ;
	ACT_MsgInit() ;
	GM_InitAVSystems() ;
	STG_LoadLastTick = DG_TickCount ;

	work = &STG_LoadManager ;
	if( work != NULL ){
		CAM_Init( work ) ;
	}
	handle = ACT_CreateNode( work, 0, 0x80, 1 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
	}else if( CAM_Shutdown( work ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
	}

	SD_InitStreamHeap() ;
}

void STG_MarkTransitionFlags( void )
{
	GM_GAME_INFO	*gameInfo ;

	gameInfo = ( GM_GAME_INFO * )linkvarbuf ;
	GCL_SaveLinkVar( &gameInfo->totalPlayTime, sizeof( gameInfo->totalPlayTime ) ) ;
	GCL_SaveLinkVar( &gameInfo->field3e, sizeof( gameInfo->field3e ) ) ;
	GM_LoadRequest |= GM_REQ_DEBUG_RESET | GM_REQ_RESTORE_VAR ;
}
