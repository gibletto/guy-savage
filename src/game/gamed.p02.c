#include <string.h>

#include "mgs_type.h"
#include "game.h"
#include "../system/libgcl/libgcl.h"

char const STG_DefaultNameByte = '\0' ;

void ACT_FontLifecycleEvent( int enter, long fromState )
{
	if( fromState == 0xffff ){
		if( enter == 1 ){
			CAM_Init( &STG_LoadManager ) ;
		}
		if( enter == 0 ){
			STG_LoadManager.actor.vtable = &STG_LoadManagerVtable ;
			ACT_ReleaseNode( &STG_LoadManager.actor, 0 ) ;
		}
	}
}

void ACT_FontOnEnter( void )
{
	ACT_FontLifecycleEvent( 1, 0xffff ) ;
}

void ACT_FontOnExit( void )
{
	ACT_FontLifecycleEvent( 0, 0xffff ) ;
}

void STG_SetCurrentName( char const *name )
{
	strcpy( GM_GameState.currentName, name ) ;
}

char *STG_GetCurrentName( void )
{
	return GM_GameState.currentName ;
}

void STG_SetResidentName( char const *name )
{
	strcpy( GM_GameState.residentName, name ) ;
}

char *STG_GetResidentName( void )
{
	return GM_GameState.residentName ;
}

void STG_CommitResidentName( void )
{
	GM_GAME_INFO	*gameInfo ;

	gameInfo = ( GM_GAME_INFO * )linkvarbuf ;
	strcpy( gameInfo->residentStageName, GM_GameState.residentName ) ;
}

void STG_CommitCurrentName( void )
{
	GM_GAME_INFO	*gameInfo ;

	gameInfo = ( GM_GAME_INFO * )linkvarbuf ;
	strcpy( GM_GameState.committedName, GM_GameState.currentName ) ;
	GM_CurrentStageHash = STR_Strcode( ( u_char const * )GM_GameState.currentName ) ;
	gameInfo->currentStageHash = STR_Strcode( ( u_char const * )GM_GameState.currentName ) ;
	strcpy( gameInfo->currentStageName, GM_GameState.currentName ) ;
	DBG_Printf( "stage %s\n", gameInfo->currentStageName ) ;
}
