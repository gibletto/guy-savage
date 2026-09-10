#ifndef __MGS00_BREAK_CALLBACK_SPLATTER_H__
#define __MGS00_BREAK_CALLBACK_SPLATTER_H__

#include "../../include/mgs_type.h"

u_long MGS00_NewBreakSplatter( FVECTOR *position,
	FVECTOR *velocity, u_int color0, u_int color1, int size,
	u_int texture0, u_int texture1 ) ;
u_long MGS00_NewAttachBurstParticle( FVECTOR *position,
	FVECTOR *velocity ) ;
u_long MGS00_NewJointSplatter( FVECTOR *position, FVECTOR *velocity,
	u_int color0, u_int color1 ) ;
u_long MGS00_NewSplatter( FVECTOR *position, FVECTOR *velocity,
	u_int color0, u_int color1, int size ) ;

#endif
