#ifndef __MGS00_CURVE_H__
#define __MGS00_CURVE_H__

#include "mgs_type.h"

typedef struct _MGS00_CURVE {
	float	full_start ;
	float	full_end ;
	float	start ;
	float	end ;
} MGS00_CURVE ;

float	MGS00_CurveValue( MGS00_CURVE const *curve, float position ) ;
float	MGS00_CurvePairMin( MGS00_CURVE const *left,
	MGS00_CURVE const *right, float leftPosition, float rightPosition ) ;
void	MGS00_CurveDebugInit( float position, int level, int parameter ) ;
float	MGS00_CurveMaximum( float const *values, int count ) ;
void	MGS00_CurveTest( void ) ;

#endif
