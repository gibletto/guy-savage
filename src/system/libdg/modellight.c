#include "mgs_type.h"
#include "libdg.h"

#include <math.h>

#define DG_LIGHT_DIRECTION_EPSILON	1e-12F

static inline __attribute__(( always_inline )) void TransformDirection(
		FVECTOR *out, FMATRIX const *basis, FVECTOR const *direction )
{
	out->vx = basis->m[ 0 ][ 0 ] * direction->vx +
		basis->m[ 1 ][ 0 ] * direction->vy +
		basis->m[ 2 ][ 0 ] * direction->vz ;
	out->vy = basis->m[ 0 ][ 1 ] * direction->vx +
		basis->m[ 1 ][ 1 ] * direction->vy +
		basis->m[ 2 ][ 1 ] * direction->vz ;
	out->vz = basis->m[ 0 ][ 2 ] * direction->vx +
		basis->m[ 1 ][ 2 ] * direction->vy +
		basis->m[ 2 ][ 2 ] * direction->vz ;
}

static inline __attribute__(( always_inline )) void NormalizeDirection( FVECTOR *direction )
{
	float	lengthSq ;
	float	invLength ;
	lengthSq = direction->vx * direction->vx +
		direction->vy * direction->vy + direction->vz * direction->vz ;
	if( DG_LIGHT_DIRECTION_EPSILON < lengthSq ){
		invLength = 1.0F / sqrtf( lengthSq ) ;
		direction->vx *= invLength ;
		direction->vy *= invLength ;
		direction->vz *= invLength ;
		direction->vw *= invLength ;
	}
}

void DG_SetLightMatrix( AN_MODEL *model, FMATRIX *light )
{
	model->light = light ;
}

__attribute__(( noinline, noclone, noipa ))

void DG_SetModelLightDirection( AN_MODEL *model, FVECTOR const *direction )
{
	FMATRIX	*light ;

	light = model->light ;
	if( light != NULL ){
		light->m[ 0 ][ 3 ] = direction->vx ;
		light->m[ 1 ][ 3 ] = direction->vy ;
		light->m[ 2 ][ 3 ] = direction->vz ;
	}
}

static __attribute__(( noinline, noclone, noipa )) void TransformLightDirection( AN_MODEL *model, FVECTOR *out,
		FMATRIX const *basis, FVECTOR const *direction )
{
	( void )model ;
	TransformDirection( out, basis, direction ) ;
}

void DG_SetModelLightDirectionTransformed( AN_MODEL *model,
		FMATRIX const *basis, FVECTOR const *direction )
{
	FVECTOR	transformed ;

	TransformLightDirection( model, &transformed, basis, direction ) ;
	DG_SetModelLightDirection( model, &transformed ) ;
}

void DG_SetDefaultLightColor( int r, int g, int b )
{
	DG_DefaultLightColor.vx = ( float )r ;
	DG_DefaultLightColor.vy = ( float )g ;
	DG_DefaultLightColor.vz = ( float )b ;
}

void DG_ApplyDefaultLightAmbient( FMATRIX light[ 2 ] )
{
	light[ 1 ].m[ 3 ][ 0 ] = DG_DefaultLightColor.vx ;
	light[ 1 ].m[ 3 ][ 1 ] = DG_DefaultLightColor.vy ;
	light[ 1 ].m[ 3 ][ 2 ] = DG_DefaultLightColor.vz ;
}

u_int DG_GetDefaultLightColor( void )
{
	int	r, g, b ;

	r = ( int )DG_DefaultLightColor.vx ;
	g = ( int )DG_DefaultLightColor.vy ;
	b = ( int )DG_DefaultLightColor.vz ;
	return 0x80000000u | ( u_int )r | ( ( u_int )g << 8 ) | ( ( u_int )b << 16 ) ;
}

void DG_SetDefaultLightAmbient( int r, int g, int b )
{
	DG_DefaultLightAmbient.vx = ( float )r ;
	DG_DefaultLightAmbient.vy = ( float )g ;
	DG_DefaultLightAmbient.vz = ( float )b ;
}

void DG_SetDefaultLightDirection( float x, float y, float z )
{
	FVECTOR	direction ;

	direction.vx = x ;
	direction.vy = y ;
	direction.vz = z ;
	NormalizeDirection( &direction ) ;
	DG_DefaultLightDirection.vx = direction.vx ;
	DG_DefaultLightDirection.vy = direction.vy ;
	DG_DefaultLightDirection.vz = direction.vz ;
}

void DG_GetDefaultLightDirection( FVECTOR *out )
{
	*out = DG_DefaultLightDirection ;
	out->vw = 0.0F ;
}

int DG_GetModelLightMatrix( FVECTOR *pos, FMATRIX light[ 2 ],
		FMATRIX const *basis, FVECTOR const *direction )
{
	FVECTOR	transformed ;

	light[ 0 ] = DG_LightMatrix ;

	TransformDirection( &transformed, basis, direction ) ;
	NormalizeDirection( &transformed ) ;
	light[ 0 ].m[ 0 ][ 3 ] = transformed.vx ;
	light[ 0 ].m[ 1 ][ 3 ] = transformed.vy ;
	light[ 0 ].m[ 2 ][ 3 ] = transformed.vz ;

	TransformDirection( &transformed, basis, &DG_DefaultLightDirection ) ;
	NormalizeDirection( &transformed ) ;
	light[ 0 ].m[ 0 ][ 0 ] = transformed.vx ;
	light[ 0 ].m[ 1 ][ 0 ] = transformed.vy ;
	light[ 0 ].m[ 2 ][ 0 ] = transformed.vz ;

	return GetLightMatrix( pos, light, 2 ) ;
}

int DG_GetModelLightMatrixFix( FVECTOR *pos, FMATRIX light[ 2 ] )
{
	return GetLightMatrix( pos, light, 3 ) ;
}
