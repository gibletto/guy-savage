#include "stage_registry.h"

#include "../../src/game/game.h"
#include "../../src/system/libfs/libfs.h"
#include "../../src/stage/mgs00/area.h"
#include "../../src/stage/mgs00/bgm_watcher.h"
#include "../../src/stage/mgs00/break_callback.h"
#include "../../src/stage/mgs00/color_fade.h"
#include "../../src/stage/mgs00/delay.h"
#include "../../src/stage/mgs00/effect_palette.h"
#include "../../src/stage/mgs00/effect_pool.h"
#include "../../src/stage/mgs00/enemy_manager.h"
#include "../../src/stage/mgs00/flow_smoke.h"
#include "../../src/stage/mgs00/fog.h"
#include "../../src/stage/mgs00/footstamp.h"
#include "../../src/stage/mgs00/footstamp_source.h"
#include "../../src/stage/mgs00/frame_feedback.h"
#include "../../src/stage/mgs00/John.h"
#include "../../src/stage/mgs00/loop_texture.h"
#include "../../src/stage/mgs00/menuprim.h"
#include "../../src/stage/mgs00/player.h"
#include "../../src/stage/mgs00/player_frame_proc.h"
#include "../../src/stage/mgs00/screen_filter.h"
#include "../../src/stage/mgs00/script_lists.h"
#include "../../src/stage/mgs00/sound_script.h"
#include "../../src/stage/mgs00/stage_config.h"
#include "../../src/stage/mgs00/stage_params.h"
#include "../../src/stage/mgs00/stage_tick.h"
#include "../../src/stage/mgs00/wind_manager.h"
#include <stdio.h>
#include <stdlib.h>

typedef struct _NATIVE_STAGE_FUNCTION {
	unsigned int original_address;
	GS_NATIVE_STAGE_FUNCTION *function;
} NATIVE_STAGE_FUNCTION;

#define STAGE_VALUE( function ) \
	static u_long call_ ## function( void ) { return function(); }
#define STAGE_VOID( function ) \
	static u_long call_ ## function( void ) { function(); return 0; }

STAGE_VALUE( GM_RebootFromMainArgs )
STAGE_VOID( NewSetMenuStatus )
STAGE_VALUE( GM_COM_IsGameOver )
STAGE_VALUE( GM_DebugGameOverStart )
STAGE_VALUE( GM_DebugGameOverEnd )
STAGE_VALUE( DBG_ParseAtrociousFlag )
STAGE_VALUE( DBG_ParseBloodLevel )
STAGE_VALUE( DBG_ParseHandleTable )
STAGE_VALUE( MGS00_NewFlowSmoke )
STAGE_VALUE( MGS00_NewFootstampSource )
STAGE_VALUE( MGS00_NewFootstamp )
STAGE_VALUE( MGS00_NewFrameFeedback )
STAGE_VOID( MGS00_RegisterBreakCallback )
STAGE_VALUE( MGS00_NewEffectPalette )
STAGE_VALUE( MGS00_NewColorFade )
STAGE_VALUE( MGS00_NewScreenFilter )
STAGE_VALUE( MGS00_NewAreaManager )
STAGE_VALUE( MGS00_NewFogSet )
STAGE_VALUE( MGS00_SetCameraClearColor )
STAGE_VALUE( MGS00_SetDefaultLightAmbient )
STAGE_VALUE( MGS00_SetEfgVector )
STAGE_VALUE( MGS00_SetDefaultLightDirection )
STAGE_VALUE( MGS00_SetEfgRange )
STAGE_VALUE( MGS00_SetDefaultLightColor )
STAGE_VALUE( MGS00_NewPlayer )
STAGE_VALUE( MGS00_ConfigurePlayerStatus )
STAGE_VALUE( MGS00_LoadPlayerDamageLevels )
STAGE_VALUE( MGS00_LoadPlayerBladeResources )
STAGE_VALUE( MGS00_LoadPlayerDamageModes )
static u_long call_MGS00_NewDelay( void )
{
	return MGS00_NewDelay( 0, 0 );
}
STAGE_VALUE( MGS00_NewEffectPool )
STAGE_VOID( MGS00_LoadScriptLists )
STAGE_VALUE( MGS00_NewLoopTexture )
STAGE_VALUE( MGS00_NewPlayerFrameProc )
STAGE_VALUE( MGS00_NewBgmStateWatcher )
STAGE_VALUE( MGS00_NewEnemyManager )
STAGE_VALUE( MGS00_SetJohnOrders )
STAGE_VALUE( MGS00_EnableEnemyManager )
STAGE_VALUE( MGS00_NewJohn )
STAGE_VALUE( MGS00_NewWindManager )
STAGE_VALUE( GM_StartMenuPrimManager )
STAGE_VOID( MGS00_RegisterStageTick )
STAGE_VALUE( MGS00_LoadSoundPack )
STAGE_VALUE( MGS00_SetSoundDaemonMode )
STAGE_VALUE( MGS00_ParseSoundDefs )
STAGE_VALUE( MGS00_SetDefaultTrapVerticalRange )

#undef STAGE_VALUE
#undef STAGE_VOID

static NATIVE_STAGE_FUNCTION const functions[] = {
	{ 0x00103910, call_GM_RebootFromMainArgs },
	{ 0x00104a70, call_NewSetMenuStatus },
	{ 0x00104c70, call_GM_COM_IsGameOver },
	{ 0x00104de0, call_GM_DebugGameOverStart },
	{ 0x00104e00, call_GM_DebugGameOverEnd },
	{ 0x00105000, call_DBG_ParseAtrociousFlag },
	{ 0x00105068, call_DBG_ParseBloodLevel },
	{ 0x00105608, call_DBG_ParseHandleTable },
	{ 0x0021d510, call_MGS00_NewFlowSmoke },
	{ 0x0021e910, call_MGS00_NewFootstampSource },
	{ 0x002200b0, call_MGS00_NewFootstamp },
	{ 0x002220d0, call_MGS00_NewFrameFeedback },
	{ 0x00222598, call_MGS00_RegisterBreakCallback },
	{ 0x0022a860, call_MGS00_NewEffectPalette },
	{ 0x00237020, call_MGS00_NewColorFade },
	{ 0x0023fed0, call_MGS00_NewScreenFilter },
	{ 0x00242708, call_MGS00_NewAreaManager },
	{ 0x00244688, call_MGS00_NewFogSet },
	{ 0x00244808, call_MGS00_SetCameraClearColor },
	{ 0x00244848, call_MGS00_SetDefaultLightAmbient },
	{ 0x00244888, call_MGS00_SetEfgVector },
	{ 0x00244908, call_MGS00_SetDefaultLightDirection },
	{ 0x00244948, call_MGS00_SetEfgRange },
	{ 0x002449f0, call_MGS00_SetDefaultLightColor },
	{ 0x00244d60, call_MGS00_NewPlayer },
	{ 0x00244e08, call_MGS00_ConfigurePlayerStatus },
	{ 0x0024ef58, call_MGS00_LoadPlayerDamageLevels },
	{ 0x0024f018, call_MGS00_LoadPlayerBladeResources },
	{ 0x0024f0a8, call_MGS00_LoadPlayerDamageModes },
	{ 0x00262c70, call_MGS00_NewDelay },
	{ 0x00263548, call_MGS00_NewEffectPool },
	{ 0x00264e00, call_MGS00_LoadScriptLists },
	{ 0x0026b5b8, call_MGS00_NewLoopTexture },
	{ 0x0026b760, call_MGS00_NewPlayerFrameProc },
	{ 0x0026b9d8, call_MGS00_NewBgmStateWatcher },
	{ 0x0026baa8, call_MGS00_NewEnemyManager },
	{ 0x0026bd58, call_MGS00_SetJohnOrders },
	{ 0x0026c6c0, call_MGS00_EnableEnemyManager },
	{ 0x0026d9b0, call_MGS00_NewJohn },
	{ 0x0028ab20, call_MGS00_NewWindManager },
	{ 0x0028b768, call_GM_StartMenuPrimManager },
	{ 0x0028cc28, call_MGS00_RegisterStageTick },
	{ 0x0028cc48, call_MGS00_LoadSoundPack },
	{ 0x0028cc60, call_MGS00_SetSoundDaemonMode },
	{ 0x0028cca8, call_MGS00_ParseSoundDefs },
	{ 0x00292040, call_MGS00_SetDefaultTrapVerticalRange },
};

GS_NATIVE_STAGE_FUNCTION *GS_NativeStageFunction( unsigned int class_id,
	unsigned int original_address )
{
	size_t index;

	for( index = 0; index < NELEMS( functions ); index++ ){
		if( functions[ index ].original_address == original_address ){
			return functions[ index ].function;
		}
	}
	fprintf( stderr, "[game] unknown stage function: class=%08X archive_address=%08X\n",
		class_id, original_address );
	fflush( stderr );
	abort();
}
