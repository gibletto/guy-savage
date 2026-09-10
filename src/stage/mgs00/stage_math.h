#ifndef __MGS00_STAGE_MATH_H__
#define __MGS00_STAGE_MATH_H__

#include "mgs_type.h"

/* Every stage system that needs randomness keeps its own seed and steps it
   with seed = seed * MULTIPLIER + 1, then builds a float by pasting 23 seed
   bits under a fixed exponent: ONE gives a value in [1,2) that callers turn
   into [0,1) by subtracting 1.0, TWO gives [2,4) for a signed [-1,1) after
   subtracting 3.0. The seeds stay separate on purpose -- each system's draw
   order is part of its behaviour -- but the constants are one thing. */
#define MGS00_RANDOM_MULTIPLIER	0x5d588b65U
#define MGS00_RANDOM_MANTISSA	0x007fffffU
#define MGS00_RANDOM_ONE	0x3f800000U
#define MGS00_RANDOM_TWO	0x40000000U

void MGS00_ApplyMatrix( FVECTOR *out, FMATRIX const *matrix,
	FVECTOR const *vector ) ;
void MGS00_MakeDirectionMatrix( FMATRIX *matrix,
	FVECTOR const *direction ) ;
void MGS00_QuatDiv( FVECTOR *res, FVECTOR *q1, FVECTOR *q2 ) ;
void MGS00_QuatScaleAngle( float scale, FVECTOR *quat ) ;
void MGS00_QuatAddNormalized( FVECTOR *out, FVECTOR const *left,
	FVECTOR const *right ) ;
void MGS00_QuatSubtractNormalized( FVECTOR *out, FVECTOR const *left,
	FVECTOR const *right ) ;
void MGS00_QuatNormalizedConjugate( FVECTOR *out, FVECTOR const *quat ) ;
void MGS00_QuatSetValue( FVECTOR *quat, FVECTOR const *axisAngle ) ;
void MGS00_QuatExp( FVECTOR *res, FVECTOR *quat ) ;
void MGS00_QuatLnDif( FVECTOR *res, FVECTOR *q1, FVECTOR *q2 ) ;
void MGS00_QuatSquad( float time, FVECTOR *out, FVECTOR *from,
	FVECTOR *fromControl, FVECTOR *toControl, FVECTOR *to ) ;
void MGS00_QuatQCompA( FVECTOR *res, FVECTOR *qPrev,
	FVECTOR *q, FVECTOR *qNext ) ;
void MGS00_QuatSeparate( FVECTOR *source, FVECTOR *rotation,
	FVECTOR *normal ) ;
void MGS00_QuatSeparate2( FVECTOR *source, FVECTOR *normal,
	FVECTOR *rotation ) ;
void MGS00_QuatSlerp( float time, FVECTOR *out, FVECTOR *from,
	FVECTOR *to ) ;
void MGS00_EulerToQuatZYX( FVECTOR *quat, FVECTOR const *euler ) ;
void MGS00_QuatToEulerZYX( FVECTOR *euler, FVECTOR *quat ) ;
void MGS00_QuatToEulerYZX( FVECTOR *euler, FVECTOR *quat ) ;
void MGS00_EulerToQuatYZX( FVECTOR *quat, FVECTOR const *euler ) ;
void MGS00_MakeAxisRotation( FMATRIX *matrix, FVECTOR const *axis,
	float angle ) ;
void MGS00_MakeBasis( FMATRIX *matrix, FVECTOR const *axis2,
	FVECTOR const *axis1, FVECTOR const *translation ) ;

#endif
