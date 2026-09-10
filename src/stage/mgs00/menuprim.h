#ifndef __MGS00_MENUPRIM_H__
#define __MGS00_MENUPRIM_H__

#include "../../include/mgs_type.h"

typedef struct _DG_TEX DG_TEX ;

typedef struct _MGS00_MENU_STRIP_VERTEX {
	short	x ;
	short	y ;
	short	u ;
	short	v ;
	u_int	rgba ;
	u_int	reserved0c ;
} MGS00_MENU_STRIP_VERTEX ;

typedef struct _MGS00_MENU_RECT_VERTEX {
	short	x ;
	short	y ;
	short	width ;
	short	height ;
	short	u0 ;
	short	u1 ;
	short	v0 ;
	short	v1 ;
	u_int	rgba ;
	u_short	anchor ;
	u_short	reserved16 ;
	u_int	reserved18[ 2 ] ;
} MGS00_MENU_RECT_VERTEX ;

typedef struct _MGS00_MENU_PRIM {
	struct _MGS00_MENU_PRIM	*next ;
	u_int	flags ;
	short	priority ;
	short	count ;
	DG_TEX	*texture ;
	u_long64	alpha ;
	u_int	reserved18[ 2 ] ;
	u_int	textureId ;
	CVECTOR	color ;
	u_int	packetSize ;
	u_char	vertices[] ;
} MGS00_MENU_PRIM ;

u_long GM_StartMenuPrimManager( void ) ;
void MGS00_ResetMenuPrimData( void ) ;
MGS00_MENU_PRIM *MGS00_MenuPrimCreate( int flags, int count, int priority ) ;
void MGS00_MenuPrimDestroy( MGS00_MENU_PRIM *prim ) ;
void MGS00_MenuPrimSetTexture( MGS00_MENU_PRIM *prim, DG_TEX *texture ) ;
void MGS00_MenuPrimSetTexel( MGS00_MENU_RECT_VERTEX *vertex, DG_TEX *texture ) ;

#endif
