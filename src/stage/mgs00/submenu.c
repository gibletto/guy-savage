#include <string.h>
#include "submenu.h"
#include "player.h"

#define MGS00_SUBMENU_ITEM_MAX		4
#define MGS00_SUBMENU_TEXT_MAX		12
#define MGS00_SUBMENU_TEXT_LIMIT	100
#define MGS00_SUBMENU_FADE_STEP		0.01F
#define MGS00_SUBMENU_FADE_READY	0.9999999F

static char const *pad_items[] = { "CPU", "HUMAN" } ;
static int const pad_values[] = { 0, 1 } ;
static char const *switch_items[] = { "OFF", "ON" } ;
static int const cross_display_values[] = { 0, 8 } ;
static int const motion_values[] = { 0, 1 } ;

static void submenu_frame_init( MGS00_SUBMENU_FRAME *frame, GV_PAD *pad )
{
	frame->pad = pad ;
	frame->currentInput = 0 ;
	frame->previousInput = 0 ;
	frame->pressed = 0 ;
	frame->counter = 0 ;
}

void MGS00_SubMenuResetItem( MGS00_SUBMENU *submenu,
	MGS00_SUBMENU_ITEM *item )
{
	( void )submenu ;
	item->mask = 0 ;
	item->current = 0 ;
	item->count = 0 ;
	item->name = NULL ;
	item->items = NULL ;
	item->values = NULL ;
	item->target = NULL ;
}

void MGS00_SubMenuInit( MGS00_SUBMENU *submenu )
{
	int			i ;

	submenu->state00 = 0 ;
	submenu->options = 0 ;
	submenu->state08 = 0 ;
	submenu->itemCount = 0 ;

	for( i = 0 ; i < MGS00_SUBMENU_ITEM_MAX ; i++ ){
		MGS00_SubMenuResetItem( submenu, &submenu->items[ i ] ) ;
	}

	memset( submenu->reservedc0, 0, sizeof( submenu->reservedc0 ) ) ;
	submenu->motionState = 0 ;
	submenu->motionTimer = 0 ;
	submenu->selection = 0 ;
	submenu->motionReturn = 0 ;
	submenu->motionStart = 1 ;
	submenu->fade = 0.99F ;
	memset( &submenu->savedWorldMatrix, 0,
		sizeof( submenu->savedWorldMatrix ) ) ;
	submenu->savedWorldMatrix.m[ 0 ][ 0 ] = 1.0F ;
	submenu->savedWorldMatrix.m[ 1 ][ 1 ] = 1.0F ;
	submenu->savedWorldMatrix.m[ 2 ][ 2 ] = 1.0F ;
	submenu->savedWorldMatrix.m[ 3 ][ 3 ] = 1.0F ;

	MGS00_SubMenuInitItem( submenu, &submenu->items[ 0 ], "PAD", 2,
		pad_items, pad_values, &submenu->options, 1 ) ;
	MGS00_SubMenuInitItem( submenu, &submenu->items[ 1 ], "CROSS DISP",
		2, switch_items, cross_display_values, &submenu->options, 8 ) ;
	MGS00_SubMenuInitItem( submenu, &submenu->items[ 2 ], "MOTION", 2,
		switch_items, motion_values, &submenu->options,
		MGS00_SUBMENU_MOTION ) ;

	submenu_frame_init( &submenu->frame[ 0 ], &GV_PadData[ GV_PAD_1 ] ) ;
	submenu_frame_init( &submenu->frame[ 1 ], &GV_PadData[ GV_PAD_2 ] ) ;
}

void MGS00_SubMenuInitItem( MGS00_SUBMENU *submenu,
	MGS00_SUBMENU_ITEM *item, char const *name, int count,
	char const **items, int const *values, u_int *target,
	u_int mask )
{
	int				length ;

	submenu->itemCount++ ;
	if( submenu->itemCount > MGS00_SUBMENU_ITEM_MAX ){
		DBG_Printf( "SubMenuOver\n" ) ;
	}

	item->count = count ;
	item->current = 0 ;
	item->name = name ;
	length = ( int )strlen( name ) ;
	if( length > MGS00_SUBMENU_TEXT_MAX ){
		if( length > MGS00_SUBMENU_TEXT_LIMIT ){
			DBG_Printf( "Menu strlen over!!!\n" ) ;
		}
		DBG_Printf( "Menu strlen over(MAX:%d  STR:%d)\n",
			MGS00_SUBMENU_TEXT_MAX, length ) ;
	}
	item->mask = mask ;
	item->items = items ;
	item->values = values ;
	item->target = target ;
}

u_int MGS00_SubMenuWalkItems( MGS00_SUBMENU *submenu )
{
	u_int	options ;
	int		i ;

	options = submenu->options ;
	for( i = 0 ; i < 4 ; i++ ){
		MGS00_SubMenuItemNoOp( submenu, &submenu->items[ i ], i, -1 ) ;
	}
	return options ^ submenu->options ;
}

void MGS00_SubMenuItemNoOp( MGS00_SUBMENU *submenu,
	MGS00_SUBMENU_ITEM *item, int itemNo,
	int value )
{
	( void )submenu ;
	( void )item ;
	( void )itemNo ;
	( void )value ;
}

void MGS00_SubMenuUpdate( MGS00_SUBMENU *submenu,
	MGS00_CHARACTER *character, void *unusedArg,
	int itemCount )
{
	MGS00_MOTION_CHANNEL	*state ;
	u_int				input ;
	float				progress ;

	( void )unusedArg ;
	if( ( submenu->options & MGS00_SUBMENU_MOTION ) == 0 ){
		submenu->motionState = 0 ;
		return ;
	}

	if( submenu->motionState == 0 ){
		submenu->motionTimer = 0 ;
		submenu->motionState = 1 ;
		character->flags |= MGS00_CHAR_ROOT_MOTION_LOCK ;
		submenu->savedWorldMatrix = character->worldMatrix ;
		return ;
	}

	if( submenu->motionState == 1 ){
		input = submenu->frame[ 0 ].previousInput |
			submenu->frame[ 1 ].previousInput ;
		if( input & MGS00_SUBMENU_PAD_LEFT ){
			submenu->selection-- ;
			if( submenu->selection < 0 ){
				submenu->selection = itemCount - 1 ;
			}
		}else if( input & MGS00_SUBMENU_PAD_RIGHT ){
			submenu->selection++ ;
			if( submenu->selection >= itemCount ){
				submenu->selection = 0 ;
			}
		}
		MGS00_SubMenuUpdateFade( submenu ) ;
		return ;
	}

	if( submenu->motionState != 2 && submenu->motionState != 3 ) return ;
	state = ( character->motion == NULL ) ? NULL :
		character->motion->channels ;
	progress = ( state == NULL ) ? 1.0F : state->playTime / state->totalTime ;
	if( submenu->motionState == 2 ){
		if( submenu->fade <= progress ){
			MGS00_CharacterConfigureMotion( character,
				submenu->motionStart, 0, 30, 0, 0, -1 ) ;
			submenu->motionState = 3 ;
		}
		MGS00_SubMenuUpdateFade( submenu ) ;
		return ;
	}

	if( submenu->motionState == 3 ){
		if( MGS00_SUBMENU_FADE_READY <= progress ){
			MGS00_CharacterConfigureMotion( character,
				submenu->motionReturn, 0, 30, 0, 0, -1 ) ;
			submenu->motionState = 2 ;
		}
		MGS00_SubMenuUpdateFade( submenu ) ;
	}
}

void MGS00_SubMenuUpdateFade( MGS00_SUBMENU *submenu )
{
	u_int	input ;
	float	fade ;

	input = submenu->frame[ 0 ].previousInput |
		submenu->frame[ 1 ].previousInput ;
	if( input & MGS00_SUBMENU_PAD_UP ){
		fade = submenu->fade + MGS00_SUBMENU_FADE_STEP ;
		if( fade > 1.0F ) fade = 1.0F ;
	}else{
		if( ( input & MGS00_SUBMENU_PAD_DOWN ) == 0 ) return ;
		fade = submenu->fade - MGS00_SUBMENU_FADE_STEP ;
		if( fade < 0.0F ) fade = 0.0F ;
	}
	submenu->fade = fade ;
}
