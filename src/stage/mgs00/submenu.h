#ifndef __MGS00_SUBMENU_H__
#define __MGS00_SUBMENU_H__

#include "character_common.h"

#define MGS00_SUBMENU_PAD_UP		0x00000010
#define MGS00_SUBMENU_PAD_RIGHT		0x00000020
#define MGS00_SUBMENU_PAD_DOWN		0x00000040
#define MGS00_SUBMENU_PAD_LEFT		0x00000080
#define MGS00_SUBMENU_MOTION		0x00000100

typedef struct _MGS00_SUBMENU_ITEM {
	int			current ;
	int			count ;
	char const		*name ;
	char const		**items ;
	int const		*values ;
	u_int			*target ;
	u_int			mask ;
} MGS00_SUBMENU_ITEM ;

typedef struct _MGS00_SUBMENU_FRAME {
	int			currentInput ;
	int			previousInput ;
	int			pressed ;
	int			counter ;
	int			interval ;
	GV_PAD			*pad ;
	u_char			reserved18[ 8 ] ;
} MGS00_SUBMENU_FRAME ;

typedef struct _MGS00_SUBMENU {
	u_int			state00 ;
	u_int			options ;
	u_char			state08 ;
	u_char			reserved09[ 3 ] ;
	int				itemCount ;
	MGS00_SUBMENU_ITEM	items[ 4 ] ;
	MGS00_SUBMENU_FRAME	frame[ 2 ] ;
	u_int			reservedc0[ 4 ] ;
	int				motionState ;
	int				motionTimer ;
	int				selection ;
	int				motionReturn ;
	int				motionStart ;
	float				fade ;
	u_char				reservede8[ 8 ] ;
	FMATRIX			savedWorldMatrix ;
} MGS00_SUBMENU ;

void MGS00_SubMenuInit( MGS00_SUBMENU *submenu ) ;
void MGS00_SubMenuResetItem( MGS00_SUBMENU *submenu,
	MGS00_SUBMENU_ITEM *item ) ;
void MGS00_SubMenuInitItem( MGS00_SUBMENU *submenu,
	MGS00_SUBMENU_ITEM *item, char const *name, int count,
	char const **items, int const *values, u_int *target, u_int mask ) ;
u_int MGS00_SubMenuWalkItems( MGS00_SUBMENU *submenu ) ;
void MGS00_SubMenuItemNoOp( MGS00_SUBMENU *submenu,
	MGS00_SUBMENU_ITEM *item, int itemNo, int value ) ;
void MGS00_SubMenuUpdate( MGS00_SUBMENU *submenu,
	MGS00_CHARACTER *character, void *unusedArg, int itemCount ) ;
void MGS00_SubMenuUpdateFade( MGS00_SUBMENU *submenu ) ;

#endif
