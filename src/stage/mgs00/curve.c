#include "curve.h"

#include <math.h>
#include <string.h>
#include "libgv.h"

#define MGS00_CURVE_DEBUG_SCALE		200.0F
#define MGS00_CURVE_DEBUG_RATE		0.65F
#define MGS00_CURVE_TEST_TIME_A		50.88F
#define MGS00_CURVE_TEST_TIME_B		50.1F
#define MGS00_CURVE_TEST_TIME_C		50.54F
#define MGS00_CURVE_TEST_TIME_D		79.0F

typedef struct _MGS00_CURVE_DEBUG_WORK {
	float	level ;
	float	parameter ;
	float	position ;
	float	weight ;
	FVECTOR	reserved[ 6 ] ;
} MGS00_CURVE_DEBUG_WORK ;

typedef char mgs00_curve_size_check[
	sizeof( MGS00_CURVE ) == 0x10 ? 1 : -1 ] ;
typedef char mgs00_curve_debug_work_size_check[
	sizeof( MGS00_CURVE_DEBUG_WORK ) == 0x70 ? 1 : -1 ] ;

float MGS00_CurveValue( MGS00_CURVE const *curve,
	float position )
{
	float difference ;

	if( position < curve->start ) return 0.0F ;
	if( curve->end < position ) return 0.0F ;
	if( curve->full_start <= position && position <= curve->full_end ){
		return 1.0F ;
	}
	if( curve->start <= position && position <= curve->full_start ){
		difference = fabsf( curve->start - curve->full_start ) ;
		return fabsf( ( position - curve->start ) / difference ) ;
	}
	if( curve->full_end <= position && position <= curve->end ){
		difference = fabsf( curve->end - curve->full_end ) ;
		return fabsf( ( position - curve->end ) / difference ) ;
	}
	return 0.0F ;
}

float MGS00_CurvePairMin( MGS00_CURVE const *left,
	MGS00_CURVE const *right, float leftPosition,
	float rightPosition )
{
	float value ;
	float other ;

	value = MGS00_CurveValue( left, leftPosition ) ;
	other = MGS00_CurveValue( right, rightPosition ) ;
	if( other < value ) value = other ;

	return value ;
}

void MGS00_CurveDebugInit( float position, int level,
	int parameter )
{
	MGS00_CURVE_DEBUG_WORK	work ;

	work.level = ( float )level ;
	work.parameter = ( float )parameter ;
	work.position = position * MGS00_CURVE_DEBUG_SCALE ;
	work.weight = work.position * MGS00_CURVE_DEBUG_RATE ;
	memset( work.reserved, 0, sizeof( work.reserved ) ) ;
	work.reserved[ 0 ].vw = 1.0F ;
	work.reserved[ 1 ].vw = 1.0F ;
	work.reserved[ 2 ].vw = 1.0F ;
	work.reserved[ 3 ].vw = 1.0F ;
	work.reserved[ 4 ].vw = 1.0F ;
	work.reserved[ 5 ].vw = 1.0F ;
}

float MGS00_CurveMaximum( float const *values,
	int count )
{
	float maximum ;
	int i ;

	maximum = values[ 0 ] ;
	for( i = 1 ; i < count ; i++ ){
		if( maximum < values[ i ] ) maximum = values[ i ] ;
	}

	return maximum ;
}

void MGS00_CurveTest( void )
{
	MGS00_CURVE	curve[ 6 ] ;
	float		level[ 4 ][ 3 ] ;
	float		parameter[ 3 ] ;
	float		value[ 4 ] ;
	float		weighted ;
	float		total ;
	float		weight ;
	int		i ;
	int		j ;

	curve[ 0 ].full_start = 100.0F ;
	curve[ 0 ].full_end = 100.0F ;
	curve[ 0 ].start = 50.0F ;
	curve[ 0 ].end = 100.0F ;
	curve[ 1 ].full_start = 50.0F ;
	curve[ 1 ].full_end = 50.0F ;
	curve[ 1 ].start = 12.0F ;
	curve[ 1 ].end = 83.0F ;
	curve[ 2 ].full_start = 0.0F ;
	curve[ 2 ].full_end = 0.0F ;
	curve[ 2 ].start = 0.0F ;
	curve[ 2 ].end = 50.0F ;
	curve[ 3 ].full_start = 100.0F ;
	curve[ 3 ].full_end = 100.0F ;
	curve[ 3 ].start = 40.0F ;
	curve[ 3 ].end = 100.0F ;
	curve[ 4 ].full_start = 70.0F ;
	curve[ 4 ].full_end = 70.0F ;
	curve[ 4 ].start = 0.0F ;
	curve[ 4 ].end = 100.0F ;
	curve[ 5 ].full_start = 0.0F ;
	curve[ 5 ].full_end = 0.0F ;
	curve[ 5 ].start = 0.0F ;
	curve[ 5 ].end = 60.0F ;

	level[ 0 ][ 0 ] = MGS00_CurveValue( &curve[ 0 ],
		MGS00_CURVE_TEST_TIME_A ) ;
	level[ 0 ][ 1 ] = MGS00_CurveValue( &curve[ 1 ],
		MGS00_CURVE_TEST_TIME_A ) ;
	level[ 0 ][ 2 ] = MGS00_CurveValue( &curve[ 2 ],
		MGS00_CURVE_TEST_TIME_A ) ;
	level[ 1 ][ 0 ] = MGS00_CurveValue( &curve[ 0 ],
		MGS00_CURVE_TEST_TIME_B ) ;
	level[ 1 ][ 1 ] = MGS00_CurveValue( &curve[ 1 ],
		MGS00_CURVE_TEST_TIME_B ) ;
	level[ 1 ][ 2 ] = MGS00_CurveValue( &curve[ 2 ],
		MGS00_CURVE_TEST_TIME_B ) ;
	level[ 2 ][ 0 ] = MGS00_CurveValue( &curve[ 0 ],
		MGS00_CURVE_TEST_TIME_C ) ;
	level[ 2 ][ 1 ] = MGS00_CurveValue( &curve[ 1 ],
		MGS00_CURVE_TEST_TIME_C ) ;
	level[ 2 ][ 2 ] = MGS00_CurveValue( &curve[ 2 ],
		MGS00_CURVE_TEST_TIME_C ) ;
	level[ 3 ][ 0 ] = MGS00_CurveValue( &curve[ 3 ],
		MGS00_CURVE_TEST_TIME_D ) ;
	level[ 3 ][ 1 ] = MGS00_CurveValue( &curve[ 4 ],
		MGS00_CURVE_TEST_TIME_D ) ;
	level[ 3 ][ 2 ] = MGS00_CurveValue( &curve[ 5 ],
		MGS00_CURVE_TEST_TIME_D ) ;

	for( i = 0 ; i < 4 ; i++ ){
		DBG_Printf( "dat[%d][LVL_0]:%f\n", i, level[ i ][ 0 ] ) ;
		DBG_Printf( "dat[%d][LVL_1]:%f\n", i, level[ i ][ 1 ] ) ;
		DBG_Printf( "dat[%d][LVL_2]:%f\n", i, level[ i ][ 2 ] ) ;
		DBG_Printf( "\n" ) ;
	}

	value[ 0 ] = level[ 1 ][ 2 ] ;
	value[ 1 ] = level[ 2 ][ 0 ] ;
	value[ 2 ] = level[ 0 ][ 0 ] ;
	value[ 3 ] = level[ 3 ][ 0 ] ;
	parameter[ 2 ] = MGS00_CurveMaximum( value, 4 ) ;
	value[ 0 ] = level[ 0 ][ 1 ] ;
	value[ 1 ] = level[ 1 ][ 1 ] ;
	value[ 2 ] = level[ 2 ][ 1 ] < level[ 2 ][ 2 ] ?
		level[ 2 ][ 2 ] : level[ 2 ][ 1 ] ;
	value[ 3 ] = level[ 3 ][ 1 ] ;
	parameter[ 1 ] = MGS00_CurveMaximum( value, 4 ) ;
	value[ 0 ] = level[ 0 ][ 2 ] ;
	value[ 1 ] = level[ 1 ][ 0 ] ;
	value[ 2 ] = 0.0F ;
	value[ 3 ] = level[ 3 ][ 2 ] ;
	parameter[ 0 ] = MGS00_CurveMaximum( value, 4 ) ;

	for( i = 0 ; i < 3 ; i++ ){
		DBG_Printf( "param[%d]:%f\n", i, parameter[ i ] ) ;
	}
	DBG_Printf( "\n" ) ;

	weighted = 0.0F ;
	total = 0.0F ;
	weight = 0.0F ;
	for( j = 0 ; j < 3 ; j++ ){
		weighted += parameter[ j ] * weight ;
		total += parameter[ j ] ;
		weight += 0.5F ;
	}
	if( total == 0.0F ){
		weighted = 0.0F ;
	}else{
		weighted /= total ;
	}
	DBG_Printf( "@@@@@@@@@@@@@@: data %f\n", weighted * 100.0F ) ;
}
