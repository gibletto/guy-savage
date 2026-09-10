#ifndef __MGS00_JOHN_GEOMETRY_H__
#define __MGS00_JOHN_GEOMETRY_H__

#include "John.h"

int MGS00_IsReactionBoxRejected( FMATRIX const *matrix,
	FVECTOR const *maximum, FVECTOR const *minimum ) ;
void MGS00_JohnBuildPlacement( float angle, FMATRIX *matrix,
	MGS00_ENEMY_PLACEMENT *param ) ;
int MGS00_JohnFindRecoveryPosition( float distance, float height,
	float limit, float *state, FMATRIX *source, FMATRIX *destination,
	FVECTOR const *maximum, FVECTOR const *minimum, u_int extent ) ;

#endif
