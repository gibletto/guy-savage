#include "script_lists.h"
#include "../../system/libgcl/libgcl.h"
#include "../../game/game.h"

#include <string.h>

#define MGS00_SCRIPT_LIST_MAX		16
#define MGS00_SCRIPT_LIST_B_MAX		5
#define MGS00_SCRIPT_LIST_H_MAX		4

typedef struct _MGS00_SCRIPT_LIST {
	int key ;
	int bCount ;
	int b[ MGS00_SCRIPT_LIST_B_MAX ] ;
	int hCount ;
	int h[ MGS00_SCRIPT_LIST_H_MAX ] ;
} MGS00_SCRIPT_LIST ;

typedef struct _MGS00_SCRIPT_LIST_STATE {
	MGS00_SCRIPT_LIST list[ MGS00_SCRIPT_LIST_MAX ] ;
	int count ;
	int stage ;
	MGS00_SCRIPT_LIST *cached ;
} MGS00_SCRIPT_LIST_STATE ;

typedef char mgs00_script_list_size_check[
	sizeof( MGS00_SCRIPT_LIST ) == 0x30 ? 1 : -1 ] ;
typedef char mgs00_script_list_offset_check[
	offsetof( MGS00_SCRIPT_LIST, bCount ) == 0x04 &&
	offsetof( MGS00_SCRIPT_LIST, b ) == 0x08 &&
	offsetof( MGS00_SCRIPT_LIST, hCount ) == 0x1c &&
	offsetof( MGS00_SCRIPT_LIST, h ) == 0x20 ? 1 : -1 ] ;
typedef char mgs00_script_list_state_offset_check[
	offsetof( MGS00_SCRIPT_LIST_STATE, count ) == 0x300 &&
	offsetof( MGS00_SCRIPT_LIST_STATE, stage ) == 0x304 &&
	offsetof( MGS00_SCRIPT_LIST_STATE, cached ) == 0x308 ? 1 : -1 ] ;

static MGS00_SCRIPT_LIST_STATE ScriptLists ;

void MGS00_ResetScriptLists( void )
{
	memset( &ScriptLists, 0, sizeof( ScriptLists ) ) ;
}

static MGS00_SCRIPT_LIST_STATE *script_list_state( void )
{
	return &ScriptLists ;
}

static MGS00_SCRIPT_LIST *script_list_find( int key )
{
	MGS00_SCRIPT_LIST_STATE	*state ;
	MGS00_SCRIPT_LIST		*list ;
	int				i ;

	state = script_list_state() ;
	list = state->cached ;
	if( list != NULL && list->key == key ) return list ;
	list = state->list ;
	for( i = 0 ; i < state->count ; i++, list++ ){
		if( list->key == key ){
			state->cached = list ;
			return list ;
		}
	}
	return NULL ;
}

int MGS00_GetScriptListCount( int key )
{
	MGS00_SCRIPT_LIST	*list ;

	list = script_list_find( key ) ;
	if( list == NULL ) return 0 ;
	return list->bCount ;
}

int MGS00_GetScriptListItem( int key, int index )
{
	MGS00_SCRIPT_LIST	*list ;

	list = script_list_find( key ) ;
	if( list == NULL ) return 0 ;
	return list->b[ index ] ;
}

int MGS00_GetScriptListDebrisCount( int key )
{
	MGS00_SCRIPT_LIST *list = script_list_find( key ) ;
	return list != NULL ? list->hCount : 0 ;
}

int MGS00_GetScriptListDebrisItem( int key, int index )
{
	MGS00_SCRIPT_LIST *list = script_list_find( key ) ;
	return list != NULL ? list->h[ index ] : 0 ;
}

void MGS00_LoadScriptLists( void )
{
	MGS00_SCRIPT_LIST_STATE	*state ;
	MGS00_SCRIPT_LIST	*list ;
	GM_GAME_INFO		*gameInfo ;
	int			key ;
	int			count ;
	int			i ;

	state = script_list_state() ;
	gameInfo = ( GM_GAME_INFO * )linkvarbuf ;
	if( state->stage != ( int )gameInfo->currentStageHash ){
		state->count = 0 ;
		state->cached = NULL ;
		state->stage = ( int )gameInfo->currentStageHash ;
	}

	key = GCL_GetOptionValue( 'p', 0 ) ;
	list = state->list ;
	for( i = 0 ; i < state->count ; i++, list++ ){
		if( list->key == key ) break ;
	}
	if( i == state->count ) state->count++ ;
	list->key = key ;

	GCL_GetOption( 'b' ) ;
	count = 0 ;
	while( GCL_NextStr() != NULL ){
		list->b[ count++ ] = GCL_GetNextInt() ;
	}
	list->bCount = count ;

	GCL_GetOption( 'h' ) ;
	count = 0 ;
	while( GCL_NextStr() != NULL ){
		list->h[ count++ ] = GCL_GetNextInt() ;
	}
	list->hCount = count ;
}
