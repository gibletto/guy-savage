#include "wind_manager.h"
#include "stage_math.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libmt/libmt.h"
#include <math.h>
#include <string.h>
#include "libsnd.h"

#define MGS00_WIND_ACTOR_KIND		4
#define MGS00_WIND_ACTOR_PRIORITY	0x80
#define MGS00_WIND_VECTOR_EPSILON	1.0e-12F
#define MGS00_WIND_RANDOM_TIME_BASE	30
#define MGS00_WIND_RANDOM_TIME_RANGE	60
#define MGS00_WIND_INITIAL_TIME		60
#define MGS00_WIND_ROTATION_SCALE	9.58738E-05F
#define MGS00_WIND_SMOOTH_RATE		0.01F
#define MGS00_WIND_RETAIN_RATE		0.99F

static u_long WindHandle ;
static char const WindExistsText[] =
	"wind already exists.\n" ;

typedef struct _MGS00_WIND_WORK {
	ACT_NODE actor ;
	FVECTOR orientation ;
	FVECTOR targetOrientation ;
	FVECTOR baseOrientation ;
	FVECTOR vector ;
	float baseStrength ;
	float strengthVariation ;
	float maximumStrength ;
	float targetStrength ;
	float strength ;
	float directionVariation ;
	float maximumDirectionVariation ;
	int minimumDirectionTime ;
	int directionTimeRange ;
	int maximumDirectionTime ;
	int directionTime ;
	int strengthTime ;
	int flags ;
	u_int reservedb4[ 3 ] ;
} MGS00_WIND_WORK ;

typedef char mgs00_wind_work_size_check[
	sizeof( MGS00_WIND_WORK ) == 0x90 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_wind_work_offset_check[
	offsetof( MGS00_WIND_WORK, orientation ) == 0x10 + 12 * sizeof( void * ) &&
	offsetof( MGS00_WIND_WORK, targetOrientation ) == 0x20 + 12 * sizeof( void * ) &&
	offsetof( MGS00_WIND_WORK, baseOrientation ) == 0x30 + 12 * sizeof( void * ) &&
	offsetof( MGS00_WIND_WORK, vector ) == 0x40 + 12 * sizeof( void * ) &&
	offsetof( MGS00_WIND_WORK, baseStrength ) == 0x50 + 12 * sizeof( void * ) &&
	offsetof( MGS00_WIND_WORK, directionTime ) == 0x78 + 12 * sizeof( void * ) &&
	offsetof( MGS00_WIND_WORK, strengthTime ) == 0x7c + 12 * sizeof( void * ) &&
	offsetof( MGS00_WIND_WORK, flags ) == 0x80 + 12 * sizeof( void * ) ? 1 : -1 ] ;

static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;

static ACT_VTABLE const WindVtable = {
	.destroy = Die,
	.update = Act
} ;

static void WindConstruct( MGS00_WIND_WORK *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &WindVtable ;
}

void MGS00_ResetWindData( void )
{
	WindHandle = 0 ;
}

static u_int wind_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float wind_random_signed( void )
{
	union {
		u_int bits ;
		float value ;
	} random ;

	random.bits = ( wind_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static int wind_random_time( void )
{
	return MGS00_WIND_RANDOM_TIME_BASE +
		( int )( ( wind_random() >> 8 ) % MGS00_WIND_RANDOM_TIME_RANGE ) ;
}

static float wind_rsqrt( float value )
{
	return 1.0F / sqrtf( value ) ;
}

static void Act( void *actorContext )
{
	MGS00_WIND_WORK *work = actorContext ;

	FMATRIX matrix ;
	FVECTOR axisAngle ;
	FVECTOR rotation ;
	FVECTOR const *forward ;
	float lengthSq ;
	float scale ;

	if( ( work->flags & 1 ) == 0 ){
		work->strengthTime-- ;
		if( work->strengthTime < 0 ){
			work->strengthTime = wind_random_time() ;
			work->targetStrength = work->baseStrength +
				wind_random_signed() * work->strengthVariation ;
		}

		work->directionTime-- ;
		if( work->directionTime < 0 ){
			work->directionTime = wind_random_time() ;
			axisAngle.vx = wind_random_signed() ;
			axisAngle.vy = wind_random_signed() ;
			axisAngle.vz = wind_random_signed() ;
			if( axisAngle.vx == 0.0F && axisAngle.vy == 0.0F &&
				axisAngle.vz == 0.0F ){
				axisAngle.vz = 1.0F ;
			}

			lengthSq = axisAngle.vx * axisAngle.vx +
				axisAngle.vy * axisAngle.vy +
				axisAngle.vz * axisAngle.vz ;
			if( lengthSq > MGS00_WIND_VECTOR_EPSILON ){
				scale = wind_rsqrt( lengthSq ) ;
				axisAngle.vx *= scale ;
				axisAngle.vy *= scale ;
				axisAngle.vz *= scale ;
			}
			axisAngle.vw = wind_random_signed() *
				work->directionVariation ;
			MGS00_QuatSetValue( &rotation, &axisAngle ) ;
			MT_QuatFromVectors( &work->targetOrientation,
				&work->baseOrientation, &rotation ) ;
		}
	}

	work->strength = work->strength * MGS00_WIND_RETAIN_RATE +
		work->targetStrength * MGS00_WIND_SMOOTH_RATE ;
	MT_QuatSlerp( MGS00_WIND_SMOOTH_RATE, &work->orientation,
		&work->orientation, &work->targetOrientation ) ;
	MT_QuatNormalize( &work->orientation, &work->orientation ) ;
	MT_QuatToMatrix( &matrix, &work->orientation ) ;
	forward = ( FVECTOR const * )matrix.m[ 2 ] ;
	work->vector.vx = forward->vx * work->strength ;
	work->vector.vy = forward->vy * work->strength ;
	work->vector.vz = forward->vz * work->strength ;
	work->vector.vw = forward->vw * work->strength ;
}

static void clear_handle( void )
{
	WindHandle = 0 ;
}

static int initialize( MGS00_WIND_WORK *work, SVECTOR const *rotation,
	int minimumDirectionTime, int maximumDirectionTime,
	float strength, float strengthVariation, float maximumStrength,
	float directionVariation,
	float maximumDirectionVariation )
{
	FMATRIX matrix ;
	FVECTOR radians ;
	FVECTOR const *forward ;

	radians.vx = ( float )rotation->vx * MGS00_WIND_ROTATION_SCALE ;
	radians.vy = ( float )rotation->vy * MGS00_WIND_ROTATION_SCALE ;
	radians.vz = ( float )rotation->vz * MGS00_WIND_ROTATION_SCALE ;
	radians.vw = ( float )rotation->pad * MGS00_WIND_ROTATION_SCALE ;

	memset( &matrix, 0, sizeof( matrix ) ) ;
	matrix.m[ 0 ][ 0 ] = 1.0F ;
	matrix.m[ 1 ][ 1 ] = 1.0F ;
	matrix.m[ 2 ][ 2 ] = 1.0F ;
	matrix.m[ 3 ][ 3 ] = 1.0F ;
	MT_RotMatrixZ( &matrix, &matrix, radians.vz ) ;
	MT_RotMatrixX( &matrix, &matrix, radians.vx ) ;
	MT_RotMatrixY( &matrix, &matrix, radians.vy ) ;
	MT_MatrixToQuat( &work->orientation, &matrix ) ;
	work->targetOrientation = work->orientation ;
	work->baseOrientation = work->orientation ;
	forward = ( FVECTOR const * )matrix.m[ 2 ] ;
	work->vector.vx = forward->vx * strength ;
	work->vector.vy = forward->vy * strength ;
	work->vector.vz = forward->vz * strength ;
	work->vector.vw = forward->vw * strength ;

	work->baseStrength = strength ;
	work->strengthVariation = strengthVariation ;
	work->maximumStrength = maximumStrength ;
	work->targetStrength = strength ;
	work->strength = strength ;
	work->directionVariation = directionVariation ;
	work->maximumDirectionVariation = maximumDirectionVariation ;
	work->minimumDirectionTime = minimumDirectionTime ;
	work->directionTimeRange = maximumDirectionTime ;
	work->maximumDirectionTime = maximumDirectionTime ;
	work->directionTime = MGS00_WIND_INITIAL_TIME ;
	work->strengthTime = MGS00_WIND_INITIAL_TIME ;
	work->flags = 0 ;
	return 0 ;
}

static u_long new_wind( SVECTOR const *rotation,
	int minimumDirectionTime, int maximumDirectionTime,
	float strength, float strengthVariation, float maximumStrength,
	float directionVariation,
	float maximumDirectionVariation )
{
	MGS00_WIND_WORK *work ;
	u_long handle ;

	work = ( MGS00_WIND_WORK * )MEM_Alloc(
		sizeof( MGS00_WIND_WORK ), 2, 0x10 ) ;
	if( work != NULL ) WindConstruct( work ) ;
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, MGS00_WIND_ACTOR_KIND,
		MGS00_WIND_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}

	if( initialize( work, rotation, minimumDirectionTime,
		maximumDirectionTime, strength, strengthVariation,
		maximumStrength, directionVariation,
		maximumDirectionVariation ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

int MGS00_NewWindManager( void )
{
	SVECTOR rotation ;

	if( WindHandle != 0 ){
		DBG_Printf( WindExistsText ) ;
		return 0 ;
	}

	memset( &rotation, 0, sizeof( rotation ) ) ;
	WindHandle = new_wind( &rotation, 1800, 3600,
		80.0F, 40.0F, 160.0F, 0.785398185F, 1.3962635F ) ;
	return 0 ;
}

void MGS00_CopyWindVector( FVECTOR *vector )
{
	MGS00_WIND_WORK *work ;

	work = ( MGS00_WIND_WORK * )ACT_ResolveHandle(
		WindHandle ) ;
	if( work == NULL ){
		memset( vector, 0, sizeof( FVECTOR ) ) ;
		return ;
	}
	*vector = work->vector ;
}

static void Die( void *actorContext,
	u_long flags )
{
	MGS00_WIND_WORK *work = actorContext ;

	work->actor.vtable = &WindVtable ;
	clear_handle() ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}
