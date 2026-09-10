#ifndef __MGS00_BREAK_CALLBACK_H__
#define __MGS00_BREAK_CALLBACK_H__

#include "../../include/mgs_type.h"

void MGS00_RegisterBreakCallback( void ) ;
u_long MGS00_NewBreakFragments( FMATRIX const *world,
	FMATRIX const *light,
	u_int modelCode, u_int effectFlags, float gravity ) ;
int MGS00_EmitFragmentMark( FVECTOR const *position, u_int color ) ;

#endif
