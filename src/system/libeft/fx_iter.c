#include "libeft.h"

static u_int current_level ;

void FX_ResetIterator( void )
{
	current_level = 0 ;
}

void FX_IterRewind( void )
{
	current_level = 0 ;
	FX_SelectLevelCursor( 0 ) ;
}

FX_OBJTAG *FX_IterNext( void )
{
	while( current_level < 4 ){
		FX_LEVELNODE *node = FX_AdvanceLevelCursor( current_level ) ;
		if( node != NULL ) return node->owner ;
		if( ++current_level < 4 ) FX_SelectLevelCursor( current_level ) ;
	}
	return NULL ;
}

void FX_SelectLevel0( void )
{
	FX_SelectLevelCursor( 0 ) ;
}

FX_OBJTAG *FX_GetLevel0Next( void )
{
	FX_LEVELNODE *node = FX_AdvanceLevelCursor( 0 ) ;
	return node != NULL ? node->owner : NULL ;
}

void FX_SelectLevel1( void )
{
	FX_SelectLevelCursor( 1 ) ;
}

FX_OBJTAG *FX_GetLevel1Next( void )
{
	FX_LEVELNODE *node = FX_AdvanceLevelCursor( 1 ) ;
	return node != NULL ? node->owner : NULL ;
}

void FX_SelectLevel2( void )
{
	FX_SelectLevelCursor( 2 ) ;
}

FX_OBJTAG *FX_GetLevel2Next( void )
{
	FX_LEVELNODE *node = FX_AdvanceLevelCursor( 2 ) ;
	return node != NULL ? node->owner : NULL ;
}

void FX_IterRewindLevel0( void )
{
	FX_IterRewind() ;
}

FX_OBJTAG *FX_IterNextFallback( void )
{
	FX_LEVELNODE *node ;
	if( current_level >= 4 ) return NULL ;
	node = FX_AdvanceLevelCursor( current_level ) ;
	if( node == NULL && current_level == 0 ){
		current_level = 2 ;
		FX_SelectLevelCursor( 2 ) ;
		node = FX_AdvanceLevelCursor( 2 ) ;
	}
	if( node != NULL ) return node->owner ;
	current_level = 4 ;
	return NULL ;
}
