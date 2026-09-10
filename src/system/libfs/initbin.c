#include "mgs_type.h"
#include "libfs.h"
#include "../libgcl/libgcl.h"
#include "../libmt/libmt.h"
#include "../../game/game.h"
#include "../../game/stage_image.h"
#include "../../stage/mgs00/character_common.h"
#include "../../stage/mgs00/area_layout.h"
#include <string.h>
#include "libgv.h"
#include "libsnd.h"
#include "libhzx.h"
#include "libeft.h"

static int script_exec_by_hash( char *top )
{
	( void )top ;
	return ACT_ScriptExecByHash() ;
}

static int script_call_by_hash( char *top )
{
	( void )top ;
	return ACT_ScriptCallByHash() ;
}

static int script_print_args( char *top )
{
	( void )top ;
	return DBG_ScriptPrintArgs() ;
}

static int script_register_entity_event( char *top )
{
	( void )top ;
	return ACT_RegisterEntityEventCmd() ;
}

static GCL_COMMANDLIST GM_ScriptCommands[] = {
	{ 0x0037c884, LoadCmd },
	{ 0x008b3df5, PreseekCmd },
	{ 0x00082bc9, script_exec_by_hash },
	{ 0x006592a7, script_call_by_hash },
	{ 0x003822c7, script_print_args },
	{ 0x006bb005, RestartCmd },
	{ 0x003bd490, script_register_entity_event }
} ;

static GCL_COMMANDDEF GM_ScriptCmdScope = GCL_COMMANDS( GM_ScriptCommands ) ;

int GM_InitScript( void )
{
	DBG_Printf( "----- GM_InitScript ----" ) ;
	GM_ResetScript() ;
	return GCL_AddCommMulti( &GM_ScriptCmdScope ) ;
}

int GM_LoadInitBin( void *data, u_int id, int mode, u_int size )
{
	DBG_Printf( "GM_LoadInitBin %p %X %d %u", data, id, mode, size ) ;
	if( !GM_LoadStageImage( data, size ) ) return -1;
	return 2 ;
}

void GM_ResetAllSystems( void )
{
	MGS00_ResetCharacterLists() ;
	FX_ResetIterator() ;
	FX_ResetLevels() ;
	GM_ResetTaskSystems() ;
	MT_ResetExchangeSeWork() ;
	EFT_ResetSystem() ;
}

void GM_InitAVSystems( void )
{
	SD_StartSoundDaemon() ;
	COL_InitLevelFixupCallback() ;
	EFT_InitSystem() ;
	FS_RegisterOwnedLoader( 0x24, MGS00_LoadAreaResource ) ;
}
