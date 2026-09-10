/* Ballistic arc maths shared by the enemy code (ECOM): given a speed, angle
   and gravity, solve for peak, flight time, height and launch vector. */
#include "ecom_jump.h"
#include "stage_math.h"
#include "../../system/libmt/libmt.h"

#include <math.h>

#include "mgs_mathf.h"
#include <stdio.h>

#define MGS00_JUMP_ZERO_EPSILON	1.0e-6F
#define MGS00_JUMP_LENGTH_EPSILON	1.0e-12F
#define MGS00_JUMP_MINIMUM_SPEED	0.01F
#define MGS00_JUMP_MAX_ERROR	200.0F
#define MGS00_PI			3.1415927F
#define MGS00_HALF_PI		1.5707964F
#define MGS00_QUARTER_PI	0.7853982F
#define MGS00_JUMP_MINIMUM_ANGLE	0.034906585F
#define MGS00_JUMP_MAXIMUM_ANGLE	1.5358897F
#define MGS00_JUMP_SEARCH_ANGLE	0.34906587F
#define MGS00_JUMP_SEARCH_STEP	0.008726646F
#define MGS00_JUMP_SEARCH_COUNT	48

typedef union _MGS00_JUMP_FLOAT_BITS {
	float	value ;
	u_int	bits ;
} MGS00_JUMP_FLOAT_BITS ;

static float john_jump_sine( float angle )
{
	MGS00_JUMP_FLOAT_BITS sign ;
	float x, x2, x3, x5, x7, x9 ;

	sign.value = angle ;
	if( ( sign.bits & 0x7fffffffU ) > 0x3fc90fdbU ){
		if( ( int )sign.bits < 0 ){
			x = fabsf( angle ) - MGS00_PI ;
		}else{
			x = MGS00_PI - angle ;
		}
	}else{
		x = angle ;
	}
	x2 = x * x ;
	x3 = x * x2 ;
	x5 = x3 * x2 ;
	x7 = x5 * x2 ;
	x9 = x7 * x2 ;
	return x + x3 * -0.16666657F + x5 * 0.0083330255F +
		x7 * -0.00019807414F + x9 * 2.601887E-06F ;
}

static float john_jump_atan_abs( float value )
{
	MGS00_JUMP_FLOAT_BITS sign ;
	float x, x2, x3, x5, x7, x9, x11, x13, x15 ;
	float result ;
	u_int mode ;

	sign.value = value ;
	mode = 0 ;
	if( ( int )sign.bits < 0 ){
		if( value < -1.0F ){
			x = 1.0F / fabsf( value ) ;
			mode = 1 ;
		}else{
			x = fabsf( value ) ;
			mode = 2 ;
		}
	}else if( value >= 1.0F ){
		x = 1.0F / value ;
		mode = 4 ;
	}else{
		x = value ;
	}
	x = ( x - 1.0F ) / ( x + 1.0F ) ;
	x2 = x * x ;
	x3 = x * x2 ;
	x5 = x3 * x2 ;
	x7 = x5 * x2 ;
	x9 = x7 * x2 ;
	x11 = x9 * x2 ;
	x13 = x11 * x2 ;
	x15 = x13 * x2 ;
	result = x * 0.99999934F + x3 * -0.33329856F +
		x5 * 0.19946447F + x7 * -0.13908534F +
		x9 * 0.09642004F + x11 * -0.055909887F +
		x13 * 0.02186123F + x15 * -0.004054058F +
		MGS00_QUARTER_PI ;
	if( mode == 1 ){
		result -= MGS00_HALF_PI ;
	}else if( mode == 2 ){
		result = -result ;
	}else if( mode == 4 ){
		result = MGS00_HALF_PI - result ;
	}
	return fabsf( result ) ;
}

static float john_jump_length_squared( FVECTOR const *vector )
{
	return vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
}

static void john_jump_zero_vector( FVECTOR *vector )
{
	vector->vx = 0.0F ;
	vector->vy = 0.0F ;
	vector->vz = 0.0F ;
	vector->vw = 1.0F ;
}

float MGS00_ECOM_GetJumpPeak( float angle, float speed, float gravity,
	FVECTOR const *start )
{
	float sine ;
	float height ;

	if( angle <= 0.0F || angle >= MGS00_HALF_PI ) return -1.0F ;
	sine = john_jump_sine( angle ) ;
	height = speed * speed * sine * sine / ( gravity + gravity ) ;
	if( start != NULL ) height += start->vy ;
	return height ;
}

float MGS00_ECOM_GetJumpTime( float speed, float angle,
	FVECTOR const *start, FVECTOR const *target )

{
	FVECTOR delta ;
	float cosine ;

	delta.vx = target->vx - start->vx ;
	delta.vy = target->vy - start->vy ;
	delta.vz = target->vz - start->vz ;
	delta.vw = target->vw - start->vw ;
	if( speed <= 0.0F || angle <= 0.0F || angle >= MGS00_HALF_PI ){
		printf( "_fspd:%f  _frad:%f\n", ( double )speed, ( double )angle ) ;
		return start != NULL ? start->vy : 0.0F ;
	}
	cosine = john_jump_sine( MGS00_HALF_PI - angle ) ;
	return sqrtf( delta.vx * delta.vx + delta.vz * delta.vz ) /
		( speed * cosine ) ;
}

float MGS00_ECOM_GetJumpHeight( float speed, float angle, float gravity,
	float time, FVECTOR const *start )
{
	float height ;

	if( time < 0.0F || speed <= 0.0F || angle <= 0.0F ||
		angle >= MGS00_HALF_PI ){
		printf( "_ftime:%f  _fspd:%f  _frad:%f\n",
			( double )time, ( double )speed, ( double )angle ) ;
		return start != NULL ? start->vy : 0.0F ;
	}
	height = speed * time * john_jump_sine( angle ) -
		gravity * 0.5F * time * time ;
	if( start != NULL ) height += start->vy ;
	return height ;
}

int MGS00_ECOM_GetJumpRad( float speed, float gravity, float minimumDistance,
	FVECTOR const *start, FVECTOR const *target,
	float *lowAngle, float *highAngle )
{
	FVECTOR delta ;
	float horizontal ;
	float horizontalSquared ;
	float speedSquared ;
	float discriminant ;
	float root ;
	float scale ;
	float angle0 ;
	float angle1 ;

	if( speed <= MGS00_JUMP_MINIMUM_SPEED ) return 0 ;
	delta.vx = target->vx - start->vx ;
	delta.vy = target->vy - start->vy ;
	delta.vz = target->vz - start->vz ;
	delta.vw = target->vw - start->vw ;
	if( sqrtf( john_jump_length_squared( &delta ) ) <= minimumDistance ){
		return 0 ;
	}
	horizontal = sqrtf( delta.vx * delta.vx + delta.vz * delta.vz ) ;
	horizontalSquared = horizontal * horizontal ;
	speedSquared = speed * speed ;
	discriminant = horizontalSquared -
		( gravity * gravity * horizontalSquared * horizontalSquared /
			( speedSquared * speedSquared ) +
			( gravity + gravity ) * horizontalSquared * delta.vy /
			speedSquared ) ;
	root = sqrtf( discriminant ) ;
	if( root < 0.0F ){
		printf( "ECOM_GetJumpRad : \262\362\244\317\244\242\244\352"
			"\244\336\244\273\244\363(%f)\n", ( double )root ) ;
		return 0 ;
	}
	scale = speedSquared / ( gravity * horizontalSquared ) ;
	angle0 = john_jump_atan_abs( -horizontal * scale + root * scale ) ;
	angle1 = john_jump_atan_abs( -horizontal * scale - root * scale ) ;
	if( angle0 < angle1 ){
		*lowAngle = angle0 ;
		*highAngle = angle1 ;
	}else{
		*lowAngle = angle1 ;
		*highAngle = angle0 ;
	}
	return 2 ;
}

int MGS00_ECOM_MakeJumpVector( float speed, float angle, float gravity,
	FVECTOR const *start, FVECTOR const *target,
	FVECTOR *vector )
{
	static FVECTOR const up = { 0.0F, 1.0F, 0.0F, 0.0F } ;
	FVECTOR delta ;
	FVECTOR axisAngle ;
	FVECTOR quaternion ;
	FMATRIX matrix ;
	float lengthSquared ;
	float inverseLength ;
	float peak ;
	float time ;
	float height ;

	delta.vx = target->vx - start->vx ;
	delta.vy = target->vy - start->vy ;
	delta.vz = target->vz - start->vz ;
	delta.vw = target->vw - start->vw ;
	if( fabsf( delta.vx ) < MGS00_JUMP_ZERO_EPSILON &&
		fabsf( delta.vy ) < MGS00_JUMP_ZERO_EPSILON &&
		fabsf( delta.vz ) < MGS00_JUMP_ZERO_EPSILON ){
		vector->vx = 0.0F ;
		vector->vy = 0.0F ;
		vector->vz = 0.0F ;
		vector->vw = 1.0F ;
		return 1 ;
	}
	lengthSquared = john_jump_length_squared( &delta ) ;
	if( lengthSquared > MGS00_JUMP_LENGTH_EPSILON ){
		inverseLength = 1.0F / sqrtf( lengthSquared ) ;
		delta.vx *= inverseLength ;
		delta.vy *= inverseLength ;
		delta.vz *= inverseLength ;
		delta.vw *= inverseLength ;
	}
	delta.vy = 0.0F ;
	axisAngle.vx = up.vy * delta.vz - up.vz * delta.vy ;
	axisAngle.vy = up.vz * delta.vx - up.vx * delta.vz ;
	axisAngle.vz = up.vx * delta.vy - up.vy * delta.vx ;
	axisAngle.vw = -angle ;
	MGS00_QuatSetValue( &quaternion, &axisAngle ) ;
	MT_QuatToMatrix( &matrix, &quaternion ) ;
	vector->vx = matrix.m[ 0 ][ 0 ] * delta.vx +
		matrix.m[ 1 ][ 0 ] * delta.vy + matrix.m[ 2 ][ 0 ] * delta.vz ;
	vector->vy = matrix.m[ 0 ][ 1 ] * delta.vx +
		matrix.m[ 1 ][ 1 ] * delta.vy + matrix.m[ 2 ][ 1 ] * delta.vz ;
	vector->vz = matrix.m[ 0 ][ 2 ] * delta.vx +
		matrix.m[ 1 ][ 2 ] * delta.vy + matrix.m[ 2 ][ 2 ] * delta.vz ;
	vector->vw = matrix.m[ 0 ][ 3 ] ;
	lengthSquared = john_jump_length_squared( vector ) ;
	inverseLength = speed / sqrtf( lengthSquared ) ;
	vector->vx *= inverseLength ;
	vector->vy *= inverseLength ;
	vector->vz *= inverseLength ;
	vector->vw *= inverseLength ;
	peak = MGS00_ECOM_GetJumpPeak( angle, speed, gravity, start ) ;
	if( target->vy >= peak ) return 0 ;
	time = MGS00_ECOM_GetJumpTime( speed, angle, start, target ) ;
	height = MGS00_ECOM_GetJumpHeight( speed, angle, gravity, time, start ) ;
	return fabsf( target->vy - height ) < MGS00_JUMP_MAX_ERROR ;
}

int MGS00_ECOM_GetJumpVectors( float speed, float gravity,
	FVECTOR const *start, FVECTOR const *target,
	FVECTOR *lowVector, FVECTOR *highVector,
	u_int *valid )
{
	float lowAngle ;
	float highAngle ;

	*valid = 0 ;
	if( MGS00_ECOM_GetJumpRad( speed, gravity, 100.0F,
		start, target, &lowAngle, &highAngle ) != 2 ){
		return 0 ;
	}
	if( MGS00_ECOM_MakeJumpVector( speed, lowAngle, gravity,
		start, target, lowVector ) != 0 ){
		*valid |= 1 ;
	}
	if( MGS00_ECOM_MakeJumpVector( speed, highAngle, gravity,
		start, target, highVector ) != 0 ){
		*valid |= 2 ;
	}
	return 1 ;
}

float MGS00_ECOM_GetJumpSpeed( float angle, float gravity,
	FVECTOR const *start, FVECTOR const *target )
{
	FVECTOR delta ;
	float horizontal ;
	float tangent ;
	float denominator ;

	if( angle <= 0.0F || angle >= MGS00_HALF_PI ) return -1.0F ;
	delta.vx = target->vx - start->vx ;
	delta.vy = target->vy - start->vy ;
	delta.vz = target->vz - start->vz ;
	delta.vw = target->vw - start->vw ;
	horizontal = sqrtf( delta.vx * delta.vx + delta.vz * delta.vz ) ;
	tangent = GS_Tanf( angle ) ;
	denominator = horizontal * tangent - delta.vy ;
	return horizontal * sqrtf( gravity * ( tangent * tangent + 1.0F ) /
		( denominator + denominator ) ) ;
}

float MGS00_ECOM_GetTargetAngle( float adjustment,
	FVECTOR const *start, FVECTOR const *target )
{
	FVECTOR delta ;
	float horizontal ;
	float angle ;

	if( target->vy <= start->vy ) return MGS00_JUMP_MINIMUM_ANGLE ;
	delta.vx = target->vx - start->vx ;
	delta.vy = target->vy - start->vy ;
	delta.vz = target->vz - start->vz ;
	delta.vw = target->vw - start->vw ;
	if( fabsf( delta.vx ) < MGS00_JUMP_ZERO_EPSILON &&
		fabsf( delta.vy ) < MGS00_JUMP_ZERO_EPSILON &&
		fabsf( delta.vz ) < MGS00_JUMP_ZERO_EPSILON ){
		return MGS00_JUMP_MINIMUM_ANGLE ;
	}
	horizontal = sqrtf( delta.vx * delta.vx + delta.vz * delta.vz ) ;
	angle = john_jump_atan_abs( horizontal / delta.vy ) + adjustment ;
	if( angle >= MGS00_HALF_PI ) return MGS00_JUMP_MAXIMUM_ANGLE ;
	if( angle <= 0.0F ) return MGS00_JUMP_MINIMUM_ANGLE ;
	return angle ;
}

static int john_jump_build_angle( float angle, float gravity,
	FVECTOR const *start, FVECTOR const *target,
	FVECTOR *vector, int *valid, float *peak )
{
	float speed ;

	*valid = 0 ;
	if( angle >= MGS00_HALF_PI ){
		angle = MGS00_JUMP_MAXIMUM_ANGLE ;
	}else if( angle <= 0.0F ){
		angle = MGS00_JUMP_MINIMUM_ANGLE ;
	}
	speed = MGS00_ECOM_GetJumpSpeed( angle, gravity, start, target ) ;
	if( speed < 0.0F ){
		john_jump_zero_vector( vector ) ;
		return 0 ;
	}
	if( peak != NULL ){
		*peak = MGS00_ECOM_GetJumpPeak( angle, speed, gravity, start ) ;
	}
	if( MGS00_ECOM_MakeJumpVector( speed, angle, gravity,
		start, target, vector ) != 0 ){
		*valid = 1 ;
	}
	return 1 ;
}

int MGS00_ECOM_FindJumpVectorForHeight( float height, float gravity,
	FVECTOR const *start, FVECTOR const *target,
	FVECTOR *vector )
{
	static float const angleTable[] = {
		0.034906585F, 0.044879895F, 0.062831856F, 0.078539819F,
		0.104719758F, 0.157079637F, 0.174532935F, 0.209439516F,
		0.224399477F, 0.241660982F, 0.261799395F, 0.285599351F,
		0.314159274F, 0.349065870F, 0.392699093F, 0.448798955F,
		0.523598790F, 0.628318548F, -1.0F
	} ;
	FVECTOR midpoint ;
	FVECTOR direction ;
	FVECTOR origin ;
	float adjustment ;
	float angle ;
	float peak ;
	int valid ;
	int index ;

	if( height <= start->vy || height <= target->vy ) return 0 ;
	midpoint.vx = ( target->vx - start->vx ) * 0.5F + start->vx ;
	midpoint.vy = height ;
	midpoint.vz = ( target->vz - start->vz ) * 0.5F + start->vz ;
	midpoint.vw = ( target->vw - start->vw ) * 0.5F + start->vw ;
	direction.vx = midpoint.vx - start->vx ;
	direction.vy = midpoint.vy - start->vy ;
	direction.vz = midpoint.vz - start->vz ;
	direction.vw = midpoint.vw - start->vw ;
	john_jump_zero_vector( &origin ) ;
	angle = MGS00_ECOM_GetTargetAngle( 0.0F, &origin, &direction ) ;
	if( ( int )( angle * 180.0F / MGS00_PI ) > 75 ){
		adjustment = MGS00_JUMP_SEARCH_ANGLE ;
		for( index = 0 ; index < MGS00_JUMP_SEARCH_COUNT ; index++ ){
			angle = MGS00_ECOM_GetTargetAngle( adjustment,
				&origin, &direction ) ;
			if( john_jump_build_angle( angle, gravity, start, target,
				vector, &valid, &peak ) != 0 ){
				if( fabsf( peak - height ) < MGS00_JUMP_MAX_ERROR ){
					return 1 ;
				}
				if( height < peak ){
					adjustment -= MGS00_JUMP_SEARCH_STEP ;
				}else{
					adjustment += MGS00_JUMP_SEARCH_STEP ;
				}
				if( adjustment <= 0.0F || adjustment >= MGS00_HALF_PI ){
					return 0 ;
				}
			}
		}
		return 0 ;
	}
	for( index = 0 ; angleTable[ index ] > 0.0F ; index++ ){
		angle = MGS00_ECOM_GetTargetAngle( angleTable[ index ],
			&origin, &direction ) ;
		if( john_jump_build_angle( angle, gravity, start, target,
			vector, &valid, &peak ) != 0 && peak >= height ){
			return 1 ;
		}
	}
	return 0 ;
}
