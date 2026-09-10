#ifndef __CHARA_H__
#define __CHARA_H__

#include "../include/mgs_type.h"
#include "stage_registry.h"

typedef GS_NATIVE_STAGE_FUNCTION GM_NEWCHARA ;

typedef struct _GM_CHARA {
	u_int class_id ;
	GM_NEWCHARA *constructor ;
} GM_CHARA ;

void GM_InitChara( void ) ;
void GM_ResetChara( void ) ;
void GM_SetupChara( void ) ;
GM_NEWCHARA *GM_GetCharaID( u_int id ) ;

#endif
