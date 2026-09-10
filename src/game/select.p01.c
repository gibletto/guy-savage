#include <string.h>

#include "mgs_type.h"
#include "game.h"
#include "../system/libdg/libdg.h"
#include "../system/libgcl/libgcl.h"

#define GM_STRCODE_OFF		117030

#define GM_SCN_STATUS_GM_BIT	0x1000
#define GM_SCN_STATUS_P_BIT	0x0001
#define GM_SCN_STATUS_D_BIT	0x2000

#define STG_INITIAL_FLAGS	0x0011

int NewSaveVariable( void )
{
	char	*p ;

	p = GCL_NextStr() ;
	if( p == NULL ){
		GCL_SaveVar() ;
	}else{
		while( *p != GCL_END ){
			p = GCL_VarSaveBuffer( p ) ;
		}
	}

	return 0 ;
}

int NewReadSavedVariable( void )
{
	return GCL_ReadSavedVar( GCL_NextStr() ) ;
}

void NewSetMenuStatus( void )
{
	int	value ;

	if( GCL_GetOption( 'g' ) != NULL || GCL_GetOption( 'm' ) != NULL ){
		value = GCL_GetNextInt() ;
		if( value == GM_STRCODE_OFF || value == 0 ){
			GM_GameStatusScn |= GM_SCN_STATUS_GM_BIT ;
		}else{
			GM_GameStatusScn &= ~GM_SCN_STATUS_GM_BIT ;
		}
	}

	if( GCL_GetOption( 'p' ) != NULL ){
		value = GCL_GetNextInt() ;
		if( value == GM_STRCODE_OFF || value == 0 ){
			GM_GameStatusScn |= GM_SCN_STATUS_P_BIT ;
		}else{
			GM_GameStatusScn &= ~GM_SCN_STATUS_P_BIT ;
		}
	}

	if( GCL_GetOption( 'd' ) != NULL ){
		value = GCL_GetNextInt() ;
		if( value == GM_STRCODE_OFF || value == 0 ){
			GM_GameStatusScn |= GM_SCN_STATUS_D_BIT ;
		}else{
			GM_GameStatusScn &= ~GM_SCN_STATUS_D_BIT ;
		}
	}
}

int DBG_ParseWOptions( void )
{
	int	which ;
	int	value ;

	which = GCL_GetOptionValue( 'w', 0 ) ;
	if( GCL_GetOption( 'r' ) != NULL ){
		value = GCL_GetNextInt() ;
		if( value == GM_STRCODE_OFF || value == 0 ){
			PAD_ClearConfigFlag4( which ) ;
		}else{
			PAD_SetConfigFlag4( which ) ;
		}
	}

	if( GCL_GetOption( 'm' ) != NULL ){
		value = GCL_GetNextInt() ;
		if( value != 0 ){
			PAD_SetOverrideMask( which, value ) ;
		}else{
			PAD_ClearOverrideMask( which, ~0u ) ;
		}
	}

	return 0 ;
}

int GM_COM_IsGameOver( void )
{
	return STG_IsLoadBusy() ;
}

void DBG_ParseSecondaryNumericOption( void )
{
	GM_GameState.secondaryNumericOption = GCL_GetNextInt() ;
}

void DBG_ParseNumericOption( void )
{
	GM_DebugNumericOption = GCL_GetNextInt() ;
}

void STG_NullHook_00104cd8( void )
{
}

void STG_NullHook_00104ce0( void )
{
}

void STG_InitFromCmdLine( void )
{
	GM_GAME_INFO	*gameInfo ;
	char		residentName[ STG_STAGE_NAME_LEN ] ;
	int		skipStage ;

	gameInfo = ( GM_GAME_INFO * )linkvarbuf ;
	DBG_Printf( "stage %s\n", gameInfo->currentStageName ) ;
	DBG_Printf( "resident stage %s\n", gameInfo->residentStageName ) ;

	skipStage = GCL_GetOptionValue( 'm', 0 ) ;
	gameInfo->flags = 0 ;
	if( gameInfo->gameClearCount == 0 && gameInfo->tankerClearCount == 0 ){
		gameInfo->flags &= ~GM_REQ_EXEC_PROC ;
	}

	DG_SetDisplayOffset( gameInfo->screenAdjustX, gameInfo->screenAdjustY, 0 ) ;
	if( skipStage == 0 ){
		strcpy( residentName, gameInfo->residentStageName ) ;
		gameInfo->residentStageName[ 0 ] = STG_DefaultNameByte ;
		GM_ChangeResidentArea( residentName ) ;
		GM_SetArea( gameInfo->currentStageName, STG_INITIAL_FLAGS ) ;
	}
}

int GM_DebugGameOverStart( void )
{
	GM_GameOverStart( 0 ) ;
	return 0 ;
}

int GM_DebugGameOverEnd( void )
{
	GM_GameOverEnd( 0 ) ;
	return 0 ;
}
