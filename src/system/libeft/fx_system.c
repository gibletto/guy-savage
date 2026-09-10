#include "mgs_type.h"
#include "libeft.h"
#include "game.h"

void EFT_InitSystem( void )
{
	DBG_Printf( "EFT_InitSystem\n" ) ;
	STG_RegisterEfgLoader() ;
}

void EFT_ResetSystem( void )
{
	DBG_Printf( "EFT_ResetSystem\n" ) ;
	STG_EfgResetTables() ;
}

void FX_Update( long enable )
{
	if( enable != 0 ){
		STG_EfgClearRefList() ;
	}
}

void FX_PrintNodeHeader( EFG_NODE_HEADER *header )
{
	DBG_Printf( "EFG_NODE_HEADER\n" ) ;
	DBG_Printf( "\tversion  = %d\n", header->version ) ;
	DBG_Printf( "\tflags    = %d\n", header->flags ) ;
	DBG_Printf( "\tn_types  = %d\n", header->n_types ) ;
	DBG_Printf( "\tn_blocks = %d\n", header->n_blocks ) ;
}
