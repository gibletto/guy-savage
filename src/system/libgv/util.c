#include "mgs_type.h"
#include "libgv.h"

#include <math.h>

#define GV_LENSQ_EPSILON	1e-12f

void GV_LenVec3( SVECTOR *vec1, SVECTOR *vec2, int len1, int len2 )
{
	FVECTOR	tmp ;
	float	lensq ;
	float	rlen ;
	float	flen2 ;

	( void )len1 ;
	tmp.vx = ( float )vec1->vx ;
	tmp.vy = ( float )vec1->vy ;
	tmp.vz = ( float )vec1->vz ;
	tmp.vw = 0.0f ;

	lensq = tmp.vx * tmp.vx + tmp.vy * tmp.vy + tmp.vz * tmp.vz ;
	if( GV_LENSQ_EPSILON < lensq ){
		rlen = 1.0f / sqrtf( lensq ) ;
		tmp.vx *= rlen ;
		tmp.vy *= rlen ;
		tmp.vz *= rlen ;
	}

	flen2 = ( float )len2 ;
	vec2->vx = ( short )( int )( tmp.vx * flen2 ) ;
	vec2->vy = ( short )( int )( tmp.vy * flen2 ) ;
	vec2->vz = ( short )( int )( tmp.vz * flen2 ) ;
	vec2->pad = 0 ;
}

int GV_DiffDirU( int from, int to )
{
	u_int	word ;
	int		diff ;

	word = ( u_int )to - ( u_int )from ;
	diff = ( int )( word & 0xffffu ) ;
	return ( diff ^ 0x8000 ) - 0x8000 ;
}

int GV_DiffDirS( int from, int to )
{
	u_int	word ;
	int		diff ;
	float	value ;

	word = ( u_int )to - ( u_int )from ;
	diff = ( int )( word & 0xffffu ) ;
	diff = ( diff ^ 0x8000 ) - 0x8000 ;
	value = ( float )diff ;

	if( value <= 32768.0f ) return ( int )value ;
	return ( int )( value - 65536.0f ) ;
}

int GV_DiffDirAbs( int from, int to )
{
	u_int	word ;
	int		diff ;
	float	value ;

	word = ( u_int )to - ( u_int )from ;
	diff = ( int )( word & 0xffffu ) ;
	diff = ( diff ^ 0x8000 ) - 0x8000 ;
	value = ( float )diff ;

	if( value <= 32768.0f ) return ( int )value ;
	return ( int )( 65536.0f - value ) ;
}
