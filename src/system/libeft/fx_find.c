#include "libeft.h"

FX_OBJTAG *FX_SeekById( s32 id )
{
	FX_OBJTAG *object ;
	FX_IterRewind() ;
	while( ( object = FX_IterNext() ) != NULL ){
		if( *( s32 * )object->desc == id ) return object ;
	}
	return NULL ;
}

static FX_OBJTAG *find_in_level( s32 level, s32 id )
{
	FX_LEVELNODE *node ;
	FX_SelectLevelCursor( level ) ;
	while( ( node = FX_AdvanceLevelCursor( level ) ) != NULL ){
		if( *( s32 * )node->owner->desc == id ) return node->owner ;
	}
	return NULL ;
}

FX_OBJTAG *FX_FindAcrossLevels( s32 id )
{
	FX_OBJTAG *object = find_in_level( 1, id ) ;
	return object != NULL ? object : find_in_level( 2, id ) ;
}

FX_OBJTAG *FX_FindInLevel2( s32 id )
{
	return find_in_level( 2, id ) ;
}

FX_OBJTAG *FX_FindInLevel1( s32 id )
{
	return find_in_level( 1, id ) ;
}
