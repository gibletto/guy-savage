#include <string.h>

#include "mgs_type.h"
#include "game.h"
#include "../system/libfs/libfs.h"
#include "../system/libgcl/libgcl.h"

#define STG_LOAD_DEFAULT_FLAGS	0x0011
#define STG_LOAD_NORMAL_FLAGS	0x0001

int LoadCmd( char *top )
{
	char	*stage ;
	int	flags ;

	( void )top ;
	stage = GCL_GetNextString() ;
	if( GCL_GetOptionValue( 'n', 0 ) == 0 ){
		flags = STG_LOAD_DEFAULT_FLAGS ;
	}else{
		flags = STG_LOAD_NORMAL_FLAGS ;
	}

	if( GCL_GetOption( 'r' ) != NULL ){
		GM_ChangeResidentArea( GCL_GetNextString() ) ;
	}

	if( strcmp( stage, "" ) == 0 ){
		DBG_Printf( "empty stage load\n" ) ;
	}else{
		GM_SetArea( stage, flags ) ;
	}
	return 0 ;
}

int PreseekCmd( char *top )
{
	( void )top ;
	FS_LoadStagePreseek( GCL_GetNextString() ) ;
	return 0 ;
}

int RestartCmd( char *top )
{
	u_int	request ;

	( void )top ;
	if( GM_LoadRequest != 0 ){
		DBG_Printf( "restart cancel!\n" ) ;
	}else{
		request = GM_REQ_DEBUG_RESET ;
		if( GCL_GetOptionValue( 'n', 0 ) == 0 ){
			request |= GM_REQ_SAVE_VAR ;
		}
		GM_LoadRequest |= request ;
	}
	return 0 ;
}

void GM_ResetScript( void )
{
}
