#ifndef __MGS00_ECOM_JUMP_H__
#define __MGS00_ECOM_JUMP_H__

#include "John.h"

int MGS00_ECOM_GetJumpVectors( float speed, float gravity,
	FVECTOR const *start, FVECTOR const *target,
	FVECTOR *lowVector, FVECTOR *highVector, u_int *valid ) ;

int MGS00_ECOM_MakeJumpVector( float speed, float angle, float gravity,
	FVECTOR const *start, FVECTOR const *target, FVECTOR *vector ) ;

int MGS00_ECOM_GetJumpRad( float speed, float gravity, float minimumDistance,
	FVECTOR const *start, FVECTOR const *target,
	float *lowAngle, float *highAngle ) ;
float MGS00_ECOM_GetJumpPeak( float angle, float speed, float gravity,
	FVECTOR const *start ) ;
float MGS00_ECOM_GetJumpTime( float speed, float angle,
	FVECTOR const *start, FVECTOR const *target ) ;

float MGS00_ECOM_GetJumpHeight( float speed, float angle, float gravity,
	float time, FVECTOR const *start ) ;
float MGS00_ECOM_GetJumpSpeed( float angle, float gravity,
	FVECTOR const *start, FVECTOR const *target ) ;

float MGS00_ECOM_GetTargetAngle( float adjustment,
	FVECTOR const *start, FVECTOR const *target ) ;

int MGS00_ECOM_FindJumpVectorForHeight( float height, float gravity,
	FVECTOR const *start, FVECTOR const *target, FVECTOR *vector ) ;

#endif
