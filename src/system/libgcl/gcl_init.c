#include "mgs_type.h"
#include "libgcl.h"
#include "../libfs/loader_types.h"
#include "libgv.h"

static STRCODE scenario_handle;

static int GCL_InitFunc( void *top, u_int id, int mode, u_int size )
{
	( void )mode;
	if( ( id & 0x00ffffff ) == scenario_handle ){
		DBG_Printf( "LOAD SCRIPT %d\n", id & 0x00ffffff );
		if( GCL_LoadScriptHeader( top, size ) < 0 ) return -1;
	}
	return 1;
}

void GCL_SetScenarioHandle( STRCODE handle )
{
	scenario_handle = handle;
}

void GCL_InitScenario( void )
{
	GCL_ParseInit();
	GCL_InitVar();
	GCL_ClearCmdScopeStack();
	ACT_RegisterProc();
	FS_RegisterLoader( 2, GCL_InitFunc, 0 );
	GCL_SetScenarioHandle( STR_Strcode( ( u_char const * )"scenerio" ) );
}

void GCL_ResetSysVars( void )
{
	GCL_ClearSysVarPool();
}
