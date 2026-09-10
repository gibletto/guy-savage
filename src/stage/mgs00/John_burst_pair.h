#ifndef __MGS00_JOHN_BURST_PAIR_H__
#define __MGS00_JOHN_BURST_PAIR_H__

#include "mgs_type.h"

u_long MGS00_NewBurstRing( float angle, float radius, float extent,
	FVECTOR const *position, int life, int count, u_int color ) ;
u_long MGS00_NewBurstFlash( float radius, FMATRIX const *matrix,
	int life, int count, int width, u_int color ) ;

#endif
