#include "mgs_type.h"
#include "libfs.h"
#include "../libdg/libdg.h"
#include "pc_startup.h"
#include "chara.h"
#include "libhzx.h"
#include "libeft.h"
#include "camera.h"
#include "libsnd.h"
#include "game.h"

void GM_NullStub( void )
{
}

void GM_NullStub2( void )
{
}

void GM_InitTaskSystems( void )
{
	COL_Init();
	COL_InitPool();
	COL_ResetCandidateList();
	FX_InitPools();
}

void GM_ResetTaskSystems( void )
{
	COL_ResetCandidateList();
	FX_ResetPools();
	COL_Init();
}

void GM_ResetSubsystemsForStage( void )
{
	FS_RESOURCE font;

	GM_SetupChara();
	STG_ClearBuffer();
	CAM_ResetPartial();
	CAM_RequestUpdate();

	GV_PadData[ GV_PAD_1 ].overrideMask = 0;
	GV_PadData[ GV_PAD_2 ].overrideMask = 0;
	GV_PadData[ GV_PAD_1 ].configFlags = 0;
	GV_PadData[ GV_PAD_1 ].neutralMask = 0;
	GV_PadData[ GV_PAD_2 ].configFlags = 0;
	GV_PadData[ GV_PAD_2 ].neutralMask = 0;

	STG_ResetHandleTable();

	font = FS_GetResource( STR_StrcodeExt( "keepfont.row" ) );
	if( font.data != NULL && HUD_FontInit( font.data, font.size ) < 0 ){
		GS_StartupFailGame( STG_LoadErrorString( STG_ERROR_FORMAT ) );
		GS_StartupExitGame();
		return;
	}

	SD_InitStreamSystem();
	CAM_NullHookB();
	CAM_SetClearColor();
	GM_ResetAllSystems();

	MEM_SetDebugTag( 0x1.99999ap-4f );
	MEM_SetDebugInfo( 0.02f );

	DG_SetDisplayOffset( GM_ScrAdjX, GM_ScrAdjY, 0 );

	STG_TickCallback = 0;
}
