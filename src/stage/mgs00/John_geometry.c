#include "John_geometry.h"
#include "stage_math.h"
#include "overlay_collision.h"
#include "../../game/camera.h"
#include "../../system/libhzx/libhzx.h"

#include <math.h>
#include <stddef.h>
#include <string.h>
#include "libmt.h"
#include "libsnd.h"

#define JOHN_GEOMETRY_EPSILON	0.000001F

static float john_geometry_random_signed( void )
{
	union { u_int bits ; float value ; } random ;

	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1U ;
	random.bits = ( random_seed & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static void john_geometry_identity( FMATRIX *matrix )
{
	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ;
	matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ;
	matrix->m[ 3 ][ 3 ] = 1.0F ;
}

static void john_geometry_transform( FVECTOR *destination,
	FMATRIX const *matrix, FVECTOR const *source )
{
	destination->vx = matrix->m[ 0 ][ 0 ] * source->vx +
		matrix->m[ 1 ][ 0 ] * source->vy +
		matrix->m[ 2 ][ 0 ] * source->vz +
		matrix->m[ 3 ][ 0 ] * source->vw ;
	destination->vy = matrix->m[ 0 ][ 1 ] * source->vx +
		matrix->m[ 1 ][ 1 ] * source->vy +
		matrix->m[ 2 ][ 1 ] * source->vz +
		matrix->m[ 3 ][ 1 ] * source->vw ;
	destination->vz = matrix->m[ 0 ][ 2 ] * source->vx +
		matrix->m[ 1 ][ 2 ] * source->vy +
		matrix->m[ 2 ][ 2 ] * source->vz +
		matrix->m[ 3 ][ 2 ] * source->vw ;
	destination->vw = matrix->m[ 0 ][ 3 ] * source->vx +
		matrix->m[ 1 ][ 3 ] * source->vy +
		matrix->m[ 2 ][ 3 ] * source->vz +
		matrix->m[ 3 ][ 3 ] * source->vw ;
}

static void john_geometry_mul( FMATRIX *destination, FMATRIX const *left,
	FMATRIX const *right )
{
	FMATRIX result ;
	int column ;

	for( column = 0 ; column != 4 ; column++ )
		john_geometry_transform( &result.row[ column ], left,
			&right->row[ column ] ) ;
	*destination = result ;
}

static u_int john_geometry_clip( FVECTOR const *point )
{
	u_int result ;

	result = 0 ;
	if( point->vx > point->vw ) result |= 0x01U ;
	if( point->vx < -point->vw ) result |= 0x02U ;
	if( point->vy > point->vw ) result |= 0x04U ;
	if( point->vy < -point->vw ) result |= 0x08U ;
	if( point->vz > point->vw ) result |= 0x10U ;
	if( point->vz < -point->vw ) result |= 0x20U ;
	return result ;
}

int MGS00_IsReactionBoxRejected( FMATRIX const *matrix,
	FVECTOR const *maximum, FVECTOR const *minimum )
{
	FMATRIX projected ;
	FVECTOR corner, clip ;
	u_int rejected ;
	int x, y, z ;

	john_geometry_mul( &projected, ( FMATRIX const * )CAM_GetProjMatrix(
		NULL ), matrix ) ;
	rejected = 0x3fU ;
	for( x = 0 ; x != 2 ; x++ ){
		for( y = 0 ; y != 2 ; y++ ){
			for( z = 0 ; z != 2 ; z++ ){
				corner.vx = x != 0 ? maximum->vx : minimum->vx ;
				corner.vy = y != 0 ? maximum->vy : minimum->vy ;
				corner.vz = z != 0 ? maximum->vz : minimum->vz ;
				corner.vw = 1.0F ;
				john_geometry_transform( &clip, &projected, &corner ) ;
				rejected &= john_geometry_clip( &clip ) ;
			}
		}
	}
	return ( int )rejected ;
}

void MGS00_JohnBuildPlacement( float angle, FMATRIX *matrix,
	MGS00_ENEMY_PLACEMENT *param )
{
	FVECTOR direction, side, up, position ;
	float length ;

	position = matrix->row[ 3 ] ;
	switch( param->mode ){
	case 0:
		john_geometry_identity( matrix ) ;
		MT_RotMatrixZ( matrix, matrix,
			( float )param->roll * 0.017453292F ) ;
		MT_RotMatrixX( matrix, matrix,
			( float )param->pitch * 0.017453292F ) ;
		MT_RotMatrixY( matrix, matrix,
			( float )param->yaw * 0.017453292F ) ;
		break ;
	case 1:
		john_geometry_identity( matrix ) ;
		direction.vx = MGS00_PlayerPosition->vx - position.vx ;
		direction.vy = MGS00_PlayerPosition->vy - position.vy ;
		direction.vz = MGS00_PlayerPosition->vz - position.vz ;
		direction.vw = 0.0F ;
		length = sqrtf( direction.vx * direction.vx +
			direction.vy * direction.vy + direction.vz * direction.vz ) ;
		if( length >= JOHN_GEOMETRY_EPSILON ){
			direction.vx /= length ; direction.vy /= length ;
			direction.vz /= length ; direction.vw = 0.0F ;
			side.vx = direction.vz ; side.vy = 0.0F ;
			side.vz = -direction.vx ; side.vw = 0.0F ;
			length = sqrtf( side.vx * side.vx + side.vz * side.vz ) ;
			if( length >= JOHN_GEOMETRY_EPSILON ){
				side.vx /= length ; side.vz /= length ;
				up.vx = direction.vy * side.vz ;
				up.vy = direction.vz * side.vx - direction.vx * side.vz ;
				up.vz = -direction.vy * side.vx ; up.vw = 0.0F ;
				matrix->row[ 0 ] = side ;
				matrix->row[ 1 ] = up ;
				matrix->row[ 2 ] = direction ;
			}
		}
		break ;
	case 2:
		john_geometry_identity( matrix ) ;
		MT_RotMatrixY( matrix, matrix, angle * 3.1415927F ) ;
		break ;
	default:
		break ;
	}
	matrix->row[ 3 ] = position ;
}

int MGS00_JohnFindRecoveryPosition( float distance, float height,
	float limit, float *state, FMATRIX *source, FMATRIX *destination,
	FVECTOR const *maximum, FVECTOR const *minimum, u_int extent )
{
	FMATRIX base ;
	FMATRIX candidate ;
	FMATRIX const *camera ;
	MGS00_COLLISION_QUERY query ;
	FVECTOR line[ 3 ] ;
	FVECTOR cameraRow ;
	FVECTOR hit ;
	FVECTOR offset ;
	int attempt ;

	if( source != NULL ) base = *source ;
	else john_geometry_identity( &base ) ;
	camera = ( FMATRIX const * )CAM_GetMatrixPtr() ;
	cameraRow = camera->row[ 0 ] ;
	for( attempt = 0 ; attempt != 4 ; attempt++ ){
		if( state != NULL ) ( void )john_geometry_random_signed() ;
		offset.vx = john_geometry_random_signed() * 1800.0F ;
		offset.vy = 0.0F ;
		offset.vz = -800.0F - john_geometry_random_signed() * 500.0F ;
		offset.vw = 1.0F ;
		john_geometry_transform( &offset, camera, &offset ) ;
		offset.vy = cameraRow.vy + height ;
		candidate = base ;
		candidate.row[ 3 ] = offset ;
		if( MGS00_IsReactionBoxRejected( &candidate,
			maximum, minimum ) != 0 )
			continue ;
		line[ 0 ] = offset ;
		line[ 1 ] = offset ;
		line[ 1 ].vy -= limit ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		if( COL_LineCheck( line, &hit, extent ) == 0 ) continue ;
		offset = hit ;
		offset.vy += distance ;
		line[ 0 ] = cameraRow ;
		line[ 1 ] = offset ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		if( COL_LineCheck( line, &hit, extent ) != 0 ) continue ;
		query.radius = 500.0F ;
		query.position = offset ;
		if( MGS00_CollisionTestRadius( &query, extent | 0x00080c00U ) != 0 )
			continue ;
		*destination = candidate ;
		DBG_Printf( "no wall in between. spawn OK (%d)\n",
			ACT_TimerFrameCount ) ;
		return 1 ;
	}
	return 0 ;
}
