#include "mgs_type.h"
#include "libfs.h"
#include "../../game/game.h"
#include "../libdg/libdg.h"
#include "../libgcl/libgcl.h"
#include "../libhzx/libhzx.h"
#include "../libmt/libmt.h"
#include "pc_graphics.h"
#include "pc_startup.h"
#include "native_game_state.h"

void GameMainThread( void *arg )
{
	( void )arg ;
	GS_StartupSetGameCleanup( STG_CancelActiveLoad ) ;

	GS_NativeGraphicsReset() ;
	DG_VramClear() ;
	GV_InitSystem() ;
	FS_StartDaemon() ;
	CAM_InitRenderSystem() ;
	ACT_InitFrameTasks() ;
	MT_Initialize() ;
	COL_HzdInit() ;
	GM_InitTaskSystems() ;
	GCL_InitScenario() ;
	JSIFMAN_ProcessCmd( 0x1000000, 0, 0, 0 ) ;
	GM_InitSystem() ;

	for( ;; ){
		GS_NativeApplyGameRequests() ;
		ACT_UpdateAll() ;
	}
}
