#include "mgs_type.h"
#include "game.h"
#include "../system/libfs/libfs.h"
#include "../system/libgcl/libgcl.h"
#include "stage_registry.h"
#include "stage_image.h"
#include "pc_startup.h"
#include <stdlib.h>
#include <string.h>
#include "libgv.h"
#include "chara.h"

static GM_CHARA *GM_StageCharacterEntries ;
static int GM_StageCharacterNum ;
static u_int *GM_StageCharacterAddresses ;
static u_int GM_StageCharacterOffset ;

void GM_InitChara( void )
{
	free( GM_StageCharacterEntries ) ;
	GM_StageCharacterEntries = NULL ;
	GM_StageCharacterAddresses = NULL ;
	GM_StageCharacterOffset = 0 ;
	GM_StageCharacterNum = 0 ;
	FS_RegisterLoader( 1, GM_LoadInitBin, 0 ) ;
}

void GM_ResetChara( void )
{
	GM_ResetStageConstructor( GM_StageCharacterOffset ) ;
	if( GM_StageCharacterEntries != NULL ){
		GM_StageCharacterEntries[0].constructor = NULL ;
		GM_StageCharacterAddresses[0] = 0 ;
	}
	GM_StageCharacterNum = 0 ;
}

void GM_SetupChara( void )
{
	GM_CHARA *entries ;
	u_int *addresses, offset ;
	int count, i ;
	if( !GM_ClearStageBss() ){
		GM_StageCharacterNum = 0;
		GS_StartupFailGame( "Invalid stage image" );
		return;
	}
	GM_StageCharacterNum = 0 ;
	if( !GM_StageConstructors( &count, &offset ) ){
		GS_StartupFailGame( "Invalid stage constructors" ) ;
		return ;
	}
	entries = calloc( (size_t)count + 1, sizeof(*entries) + sizeof(*addresses) ) ;
	if( entries == NULL ){
		GS_StartupFailGame( "Stage constructor allocation failed" ) ;
		return ;
	}
	addresses = (u_int *)(entries + count + 1) ;
	for( i = 0; i <= count; ++i ){
		if( !GM_ReadStageConstructor( offset + (u_int)i * 8,
			&entries[i].class_id, &addresses[i] ) ){
			free( entries ) ;
			GS_StartupFailGame( "Invalid stage constructors" ) ;
			return ;
		}
	}
	free( GM_StageCharacterEntries ) ;
	GM_StageCharacterEntries = entries ;
	GM_StageCharacterAddresses = addresses ;
	GM_StageCharacterOffset = offset ;
	GM_StageCharacterNum = count ;
}

GM_NEWCHARA *GM_GetCharaID( u_int id )
{
	int low = 0, high = GM_StageCharacterNum - 1 ;
	GM_CHARA *chara ;
	if( GM_StageCharacterNum == 0 ) return NULL ;
	while( low < high ){
		int mid = (low + high) / 2 ;
		if( GM_StageCharacterEntries[mid].class_id < id ) low = mid + 1 ;
		else high = mid ;
	}
	chara = &GM_StageCharacterEntries[low] ;
	if( chara->class_id == id && GM_StageCharacterAddresses[low] != 0 ){
		if( chara->constructor == NULL ){
			chara->constructor = GS_NativeStageFunction( id, GM_StageCharacterAddresses[low] ) ;
		}
		return chara->constructor ;
	}
	return NULL ;
}
