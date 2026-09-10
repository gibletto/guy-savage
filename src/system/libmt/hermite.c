#include "mgs_type.h"
#include "libmt.h"

static const FMATRIX c_mat2 = {{
	{  2.0f, -2.0f,  1.0f,  1.0f },
	{ -3.0f,  3.0f, -2.0f, -1.0f },
	{  0.0f,  0.0f,  1.0f,  0.0f },
	{  1.0f,  0.0f,  0.0f,  0.0f }
}} ;

void MT_LoadHermiteCoefficients( void )
{
}

void MT_HermiteLerpVec( FVECTOR *res, FVECTOR *q0, FVECTOR *q1,
	FVECTOR *d0, FVECTOR *d1, float t )
{

	float t2, t3, h0, h1, h2, h3 ;
	float *dst, *src0, *src1, *tan0, *tan1 ;
	int i ;

	t2 = t * t ;
	t3 = t2 * t ;
	h0 = 2.0f * t3 - 3.0f * t2 + 1.0f ;
	h1 = -2.0f * t3 + 3.0f * t2 ;
	h2 = t3 - 2.0f * t2 + t ;
	h3 = t3 - t2 ;
	dst = (float *)res ;
	src0 = (float *)q0 ;
	src1 = (float *)q1 ;
	tan0 = (float *)d0 ;
	tan1 = (float *)d1 ;
	for( i = 0 ; i < 4 ; i++ ){
		dst[i] = src0[i] * h0 + src1[i] * h1 +
			tan0[i] * h2 + tan1[i] * h3 ;
	}
}
