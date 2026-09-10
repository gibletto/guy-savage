#ifndef __MGS00_FRAME_FEEDBACK_ASH_H__
#define __MGS00_FRAME_FEEDBACK_ASH_H__

#include "../../system/libdg/libdg.h"

u_long MGS00_NewModelAsh( AN_MODEL *model, u_int modelId,
	u_int textureId, u_int color ) ;
u_long MGS00_NewPlayerModelAsh( void ) ;
u_long MGS00_NewAshFire( FVECTOR const *position ) ;

#endif
