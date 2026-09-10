#include "overlay_helpers.h"

#include <string.h>

#define MGS00_BEZIER6_CONTROL_COUNT	7

static FVECTOR const *Bezier6Control ;

void MGS00_CopyQwords( void *dst, void const *src,
	int qwordCount )
{
	memcpy( dst, src, qwordCount * 16 ) ;
}

void MGS00_FinishMeshCopy( void )
{
}

void MGS00_CopyMeshStream( void *dst, void const *src, int stride,
	int count )
{
	MGS00_CopyQwords( dst, src, ( stride * count ) >> 4 ) ;
	MGS00_FinishMeshCopy() ;
}

void MGS00_LoadBezier6(
	FVECTOR const *control )
{
	Bezier6Control = control ;
}

void MGS00_EvaluateBezier6( FVECTOR *result,
	float rate )
{
	FVECTOR const *control ;
	float inverse ;
	float rate2, rate3, rate4, rate5, rate6 ;
	float inverse2, inverse3, inverse4, inverse5, inverse6 ;
	float weight[ MGS00_BEZIER6_CONTROL_COUNT ] ;
	int i ;

	control = Bezier6Control ;
	inverse = 1.0F - rate ;
	rate2 = rate * rate ;
	rate3 = rate2 * rate ;
	rate4 = rate2 * rate2 ;
	rate5 = rate4 * rate ;
	rate6 = rate4 * rate2 ;
	inverse2 = inverse * inverse ;
	inverse3 = inverse2 * inverse ;
	inverse4 = inverse2 * inverse2 ;
	inverse5 = inverse4 * inverse ;
	inverse6 = inverse4 * inverse2 ;

	weight[ 0 ] = inverse6 ;
	weight[ 1 ] = 6.0F * rate * inverse5 ;
	weight[ 2 ] = 15.0F * rate2 * inverse4 ;
	weight[ 3 ] = 20.0F * rate3 * inverse3 ;
	weight[ 4 ] = 15.0F * rate4 * inverse2 ;
	weight[ 5 ] = 6.0F * rate5 * inverse ;
	weight[ 6 ] = rate6 ;

	result->vx = 0.0F ;
	result->vy = 0.0F ;
	result->vz = 0.0F ;
	result->vw = 0.0F ;
	for( i = 0 ; i < MGS00_BEZIER6_CONTROL_COUNT ; i++ ){
		result->vx += control[ i ].vx * weight[ i ] ;
		result->vy += control[ i ].vy * weight[ i ] ;
		result->vz += control[ i ].vz * weight[ i ] ;
		result->vw += control[ i ].vw * weight[ i ] ;
	}
}
