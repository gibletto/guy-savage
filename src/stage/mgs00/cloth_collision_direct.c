#include <math.h>
#include "cloth_collision_direct.h"

static void cloth_direct_inverse( FMATRIX *inverse,
	FMATRIX const *world )
{
	inverse->m[ 0 ][ 0 ] = world->m[ 0 ][ 0 ] ;
	inverse->m[ 0 ][ 1 ] = world->m[ 1 ][ 0 ] ;
	inverse->m[ 0 ][ 2 ] = world->m[ 2 ][ 0 ] ;
	inverse->m[ 0 ][ 3 ] = 0.0F ;
	inverse->m[ 1 ][ 0 ] = world->m[ 0 ][ 1 ] ;
	inverse->m[ 1 ][ 1 ] = world->m[ 1 ][ 1 ] ;
	inverse->m[ 1 ][ 2 ] = world->m[ 2 ][ 1 ] ;
	inverse->m[ 1 ][ 3 ] = 0.0F ;
	inverse->m[ 2 ][ 0 ] = world->m[ 0 ][ 2 ] ;
	inverse->m[ 2 ][ 1 ] = world->m[ 1 ][ 2 ] ;
	inverse->m[ 2 ][ 2 ] = world->m[ 2 ][ 2 ] ;
	inverse->m[ 2 ][ 3 ] = 0.0F ;
	inverse->m[ 3 ][ 0 ] = -( world->m[ 0 ][ 0 ] * world->m[ 3 ][ 0 ] +
		world->m[ 1 ][ 0 ] * world->m[ 3 ][ 1 ] +
		world->m[ 2 ][ 0 ] * world->m[ 3 ][ 2 ] ) ;
	inverse->m[ 3 ][ 1 ] = -( world->m[ 0 ][ 1 ] * world->m[ 3 ][ 0 ] +
		world->m[ 1 ][ 1 ] * world->m[ 3 ][ 1 ] +
		world->m[ 2 ][ 1 ] * world->m[ 3 ][ 2 ] ) ;
	inverse->m[ 3 ][ 2 ] = -( world->m[ 0 ][ 2 ] * world->m[ 3 ][ 0 ] +
		world->m[ 1 ][ 2 ] * world->m[ 3 ][ 1 ] +
		world->m[ 2 ][ 2 ] * world->m[ 3 ][ 2 ] ) ;
	inverse->m[ 3 ][ 3 ] = world->m[ 3 ][ 3 ] ;
}

static void cloth_direct_apply_matrix( FVECTOR *out,
	FMATRIX const *matrix, FVECTOR const *vector )
{
	FVECTOR result ;

	result.vx = matrix->m[ 0 ][ 0 ] * vector->vx +
		matrix->m[ 1 ][ 0 ] * vector->vy +
		matrix->m[ 2 ][ 0 ] * vector->vz +
		matrix->m[ 3 ][ 0 ] * 1.0F ;
	result.vy = matrix->m[ 0 ][ 1 ] * vector->vx +
		matrix->m[ 1 ][ 1 ] * vector->vy +
		matrix->m[ 2 ][ 1 ] * vector->vz +
		matrix->m[ 3 ][ 1 ] * 1.0F ;
	result.vz = matrix->m[ 0 ][ 2 ] * vector->vx +
		matrix->m[ 1 ][ 2 ] * vector->vy +
		matrix->m[ 2 ][ 2 ] * vector->vz +
		matrix->m[ 3 ][ 2 ] * 1.0F ;
	result.vw = matrix->m[ 0 ][ 3 ] * vector->vx +
		matrix->m[ 1 ][ 3 ] * vector->vy +
		matrix->m[ 2 ][ 3 ] * vector->vz +
		matrix->m[ 3 ][ 3 ] * 1.0F ;
	*out = result ;
}

static int cloth_direct_collide( FVECTOR *result,
	AN_SKELETON const *bound, FMATRIX const *inverse,
	FMATRIX const *world, float ovalParameter )
{
	FVECTOR upper, lower, center, extent, local, radial ;
	FVECTOR extentSquared, radialSquared ;
	float product, distance, scale ;

	upper.vx = bound->boundMax.vx - bound->boundOffset.vx ;
	upper.vy = bound->boundMax.vy - bound->boundOffset.vy ;
	upper.vz = bound->boundMax.vz - bound->boundOffset.vz ;
	upper.vw = bound->boundMax.vw ;
	lower.vx = bound->boundMin.vx - bound->boundOffset.vx ;
	lower.vy = bound->boundMin.vy - bound->boundOffset.vy ;
	lower.vz = bound->boundMin.vz - bound->boundOffset.vz ;
	lower.vw = bound->boundMin.vw ;
	center.vx = ( upper.vx + lower.vx ) * 0.5F ;
	center.vy = ( upper.vy + lower.vy ) * 0.5F ;
	center.vz = ( upper.vz + lower.vz ) * 0.5F ;
	center.vw = upper.vw ;
	extent.vx = ( lower.vx - upper.vx ) * ( 0.5F * ovalParameter ) ;
	extent.vy = ( lower.vy - upper.vy ) * ( 0.5F * ovalParameter ) ;
	extent.vz = ( lower.vz - upper.vz ) * ( 0.5F * ovalParameter ) ;
	extent.vw = lower.vw ;
	cloth_direct_apply_matrix( &local, inverse, result ) ;
	radial.vx = local.vx - center.vx ;
	radial.vy = local.vy - center.vy ;
	radial.vz = local.vz - center.vz ;
	radial.vw = local.vw ;
	extentSquared.vx = extent.vx * extent.vx ;
	extentSquared.vy = extent.vy * extent.vy ;
	extentSquared.vz = extent.vz * extent.vz ;
	radialSquared.vx = radial.vx * radial.vx ;
	radialSquared.vy = radial.vy * radial.vy ;
	radialSquared.vz = radial.vz * radial.vz ;
	product = extentSquared.vx * extentSquared.vy * extentSquared.vz ;
	distance = extentSquared.vy * extentSquared.vz * radialSquared.vx +
		extentSquared.vz * extentSquared.vx * radialSquared.vy +
		extentSquared.vx * extentSquared.vy * radialSquared.vz ;
	if( product <= distance ) return 0 ;

	if( distance != 0.0F ){
		scale = sqrtf( product / distance ) ;
		radial.vx *= scale ;
		radial.vy *= scale ;
		radial.vz *= scale ;
	}
	local.vx = radial.vx + center.vx ;
	local.vy = radial.vy + center.vy ;
	local.vz = radial.vz + center.vz ;
	local.vw = 1.0F ;
	cloth_direct_apply_matrix( result, world, &local ) ;
	return 1 ;
}

int MGS00_WavingClothCollideAllDirect( FVECTOR *result,
	FVECTOR const *position, AN_MODEL *target,
	float ovalParameter )
{
	FMATRIX inverse ;
	int collided, i ;

	*result = *position ;
	collided = 0 ;
	for( i = 0 ; i < target->matrixCount ; i++ ){
		cloth_direct_inverse( &inverse, &target->worldMats[ i ] ) ;
		collided |= cloth_direct_collide( result,
			&target->skeleton[ i ], &inverse,
			&target->worldMats[ i ], ovalParameter ) ;
	}
	return collided ;
}

int MGS00_WavingClothCollideJointDirect( FVECTOR *result,
	FVECTOR const *position, AN_MODEL *target, int joint,
	float ovalParameter )
{
	FMATRIX inverse ;

	*result = *position ;
	cloth_direct_inverse( &inverse, &target->worldMats[ joint ] ) ;
	return cloth_direct_collide( result,
		&target->skeleton[ joint ], &inverse,
		&target->worldMats[ joint ], ovalParameter ) ;
}
