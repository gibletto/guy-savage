#include "mgs_type.h"

#include <math.h>

#include "mgs_mathf.h"
#include "libmt.h"
#include <string.h>

static void mt_mul_matrix( FMATRIX *dst, FMATRIX const *m1,
	FMATRIX const *m2 )
{
	FMATRIX result ;
	int row, column ;

	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			result.m[ row ][ column ] =
				m2->m[ row ][ 0 ] * m1->m[ 0 ][ column ] +
				m2->m[ row ][ 1 ] * m1->m[ 1 ][ column ] +
				m2->m[ row ][ 2 ] * m1->m[ 2 ][ column ] +
				m2->m[ row ][ 3 ] * m1->m[ 3 ][ column ] ;
		}
	}
	*dst = result ;
}

void MT_MulMatrix( FMATRIX *dst, FMATRIX const *m1, FMATRIX const *m2 )
{
	mt_mul_matrix( dst, m1, m2 ) ;
}

void MT_UnitMatrix( FMATRIX *dst )
{
	memset( dst, 0, sizeof( *dst ) ) ;
	dst->m[ 0 ][ 0 ] = 1.0f ;
	dst->m[ 1 ][ 1 ] = 1.0f ;
	dst->m[ 2 ][ 2 ] = 1.0f ;
	dst->m[ 3 ][ 3 ] = 1.0f ;
}

void MT_TransposeMatrix( FMATRIX *dst, FMATRIX const *src )
{
	FMATRIX input, result ;
	int row, column ;

	input = *src ;
	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			result.m[ row ][ column ] = input.m[ column ][ row ] ;
		}
	}
	*dst = result ;
}

void MT_InversMatrix( FMATRIX *dst, FMATRIX const *src )
{
	FMATRIX input, result ;
	float tx, ty, tz ;
	int row, column ;

	input = *src ;
	memset( &result, 0, sizeof( result ) ) ;
	for( row = 0 ; row < 3 ; row++ ){
		for( column = 0 ; column < 3 ; column++ ){
			result.m[ row ][ column ] = input.m[ column ][ row ] ;
		}
	}
	result.m[ 3 ][ 3 ] = input.m[ 3 ][ 3 ] ;
	tx = input.m[ 3 ][ 0 ] ;
	ty = input.m[ 3 ][ 1 ] ;
	tz = input.m[ 3 ][ 2 ] ;
	for( column = 0 ; column < 3 ; column++ ){
		result.m[ 3 ][ column ] = -( tx * result.m[ 0 ][ column ] +
			ty * result.m[ 1 ][ column ] + tz * result.m[ 2 ][ column ] ) ;
	}
	*dst = result ;
}

void MT_OuterProduct( FVECTOR *dst, FVECTOR const *a, FVECTOR const *b )
{
	FVECTOR result ;

	result.vx = a->vy * b->vz - a->vz * b->vy ;
	result.vy = a->vz * b->vx - a->vx * b->vz ;
	result.vz = a->vx * b->vy - a->vy * b->vx ;
	result.vw = 0.0f ;
	*dst = result ;
}

void MT_Normalize( FVECTOR *dst, FVECTOR const *src )
{
	FVECTOR input, result ;
	float lengthSq, reciprocal ;

	input = *src ;
	lengthSq = input.vx * input.vx + input.vy * input.vy +
		input.vz * input.vz ;
	result.vx = 0.0f ;
	result.vy = 0.0f ;
	result.vz = 0.0f ;
	result.vw = 0.0f ;
	if( lengthSq > 0.0f ){
		reciprocal = 1.0f / sqrtf( lengthSq ) ;
		result.vx = input.vx * reciprocal ;
		result.vy = input.vy * reciprocal ;
		result.vz = input.vz * reciprocal ;
	}
	*dst = result ;
}

void MT_ScaleVector( FVECTOR *dst, float scale, FVECTOR const *src )
{
	FVECTOR input ;

	input = *src ;
	dst->vx = input.vx * scale ;
	dst->vy = input.vy * scale ;
	dst->vz = input.vz * scale ;
	dst->vw = input.vw * scale ;
}

void MT_TransMatrix( FMATRIX *dst, FMATRIX const *src, FVECTOR const *translation )
{
	FMATRIX result ;

	result = *src ;
	result.m[ 3 ][ 0 ] += translation->vx ;
	result.m[ 3 ][ 1 ] += translation->vy ;
	result.m[ 3 ][ 2 ] += translation->vz ;
	*dst = result ;
}

static void mt_rot_matrix( FMATRIX *dst, FMATRIX const *src,
	float sine, float cosine, int axis )
{
	FMATRIX rotation ;

	MT_UnitMatrix( &rotation ) ;
	switch( axis ){
	  case 0:
		rotation.m[ 1 ][ 1 ] = cosine ;
		rotation.m[ 2 ][ 1 ] = -sine ;
		rotation.m[ 1 ][ 2 ] = sine ;
		rotation.m[ 2 ][ 2 ] = cosine ;
		break ;
	  case 1:
		rotation.m[ 2 ][ 2 ] = cosine ;
		rotation.m[ 0 ][ 2 ] = -sine ;
		rotation.m[ 2 ][ 0 ] = sine ;
		rotation.m[ 0 ][ 0 ] = cosine ;
		break ;
	  default:
		rotation.m[ 0 ][ 0 ] = cosine ;
		rotation.m[ 1 ][ 0 ] = -sine ;
		rotation.m[ 0 ][ 1 ] = sine ;
		rotation.m[ 1 ][ 1 ] = cosine ;
		break ;
	}
	mt_mul_matrix( dst, &rotation, src ) ;
}

void MT_RotMatrixX( FMATRIX *dst, FMATRIX const *src, float angle )
{
	mt_rot_matrix( dst, src, GS_Sinf( angle ), GS_Cosf( angle ), 0 ) ;
}

void MT_RotMatrixY( FMATRIX *dst, FMATRIX const *src, float angle )
{
	mt_rot_matrix( dst, src, GS_Sinf( angle ), GS_Cosf( angle ), 1 ) ;
}

void MT_RotMatrixZ( FMATRIX *dst, FMATRIX const *src, float angle )
{
	mt_rot_matrix( dst, src, GS_Sinf( angle ), GS_Cosf( angle ), 2 ) ;
}
