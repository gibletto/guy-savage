#include "stage_params.h"
#include "character_skin.h"
#include "../../system/libgcl/libgcl.h"

#include <string.h>
#include "libgv.h"

MGS00_PLAYER_DAMAGE_LEVEL
	MGS00_PlayerDamageLevels[ MGS00_PLAYER_DAMAGE_LEVEL_COUNT ] ;
MGS00_PLAYER_DAMAGE_MODE
	MGS00_PlayerDamageModes[ MGS00_PLAYER_DAMAGE_MODE_COUNT ] ;
MGS00_PLAYER_BLADE_RESOURCES MGS00_PlayerBladeResources ;

int MGS00_LoadPlayerDamageLevels( void )
{
	int count ;

	memset( MGS00_PlayerDamageLevels, 0, sizeof( MGS00_PlayerDamageLevels ) ) ;
	count = 0 ;
	while( GCL_GetNextOption() == 'p' ){
		MGS00_PLAYER_DAMAGE_LEVEL *entry ;

		if( count >= MGS00_PLAYER_DAMAGE_LEVEL_COUNT ){
			DBG_Printf( "Player damage level overflow: %d\n", count ) ;
			break ;
		}
		entry = &MGS00_PlayerDamageLevels[ count++ ] ;
		entry->value = GCL_GetNextInt() ;
		entry->currentAdd = GCL_GetNextInt() ;
		entry->attackDamageAdd = GCL_GetNextInt() ;
		entry->defenseAdd = GCL_GetNextInt() ;
	}
	return 1 ;
}

int MGS00_LoadPlayerBladeResources( void )
{
	memset( &MGS00_PlayerBladeResources, 0, sizeof( MGS00_PlayerBladeResources ) ) ;
	if( GCL_GetNextOption() == 'n' ){
		MGS00_PlayerBladeResources.modelId[ 0 ] = ( u_int )GCL_GetNextInt() ;
		MGS00_PlayerBladeResources.modelId[ 1 ] = ( u_int )GCL_GetNextInt() ;
		GCL_GetNextOption() ;
	}
	GS_CharacterSkinSetWeapons( MGS00_PlayerBladeResources.modelId[0],
		MGS00_PlayerBladeResources.modelId[1] ) ;
	return 1 ;
}

int MGS00_LoadPlayerDamageModes( void )
{
	int count ;

	if( GCL_GetOption( 'e' ) != NULL && GCL_GetNextInt() != 0 ) return -1 ;
	memset( MGS00_PlayerDamageModes, 0, sizeof( MGS00_PlayerDamageModes ) ) ;
	count = 0 ;
	while( GCL_GetNextOption() == 'a' ){
		if( count >= MGS00_PLAYER_DAMAGE_MODE_COUNT ) break ;
		MGS00_PlayerDamageModes[ count++ ].damage = ( u_int )GCL_GetNextInt() ;
	}
	return 1 ;
}
