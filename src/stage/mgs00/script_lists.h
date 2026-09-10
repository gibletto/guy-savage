#ifndef __MGS00_SCRIPT_LISTS_H__
#define __MGS00_SCRIPT_LISTS_H__

void MGS00_LoadScriptLists( void ) ;
void MGS00_ResetScriptLists( void ) ;
int MGS00_GetScriptListDebrisCount( int key ) ;
int MGS00_GetScriptListDebrisItem( int key, int index ) ;
int MGS00_GetScriptListCount( int key ) ;

int MGS00_GetScriptListItem( int key, int index ) ;

#endif
