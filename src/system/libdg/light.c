#include <math.h>

#include "mgs_type.h"
#include "libdg.h"

static __attribute__(( noinline, noclone, noipa )) float DG_LightSafeSqrt( float value )
{
	value = sqrtf( value ) ;
	return value ;
}

FMATRIX DG_LightMatrices[ 2 ] = {
	{
		{
			{  0x1.7ae148p-1f, 0.0f, 0.0f, 0.0f },
			{ -0x1.7ae148p-1f, 0.0f, 0.0f, 0.0f },
			{  0x1.7ae148p-1f, 0.0f, 0.0f, 0.0f },
			{  0.0f,  0.0f, 0.0f, 0.0f }
		}
	},
	{
		{
			{ 64.0f, 64.0f, 64.0f, 0.0f },
			{  0.0f,  0.0f,  0.0f, 0.0f },
			{  0.0f,  0.0f,  0.0f, 0.0f },
			{ 64.0f, 64.0f, 64.0f, 0.0f }
		}
	}
} ;

static FVECTOR max_vec = { 99999999.0F, 99999999.0F, 99999999.0F, 0.0F } ;
static FVECTOR min_vec = { -99999999.0F, -99999999.0F, -99999999.0F, 0.0F } ;

FVECTOR	DG_DefaultLightDirection = { 1.0f, 0.0f, 0.0f, 0.0f } ;
FVECTOR	DG_DefaultLightAmbient = { 0.0f, 0.0f, 0.0f, 0.0f } ;
FVECTOR	DG_DefaultLightColor = { 128.0f, 128.0f, 128.0f, 128.0f } ;

FIXLIGHT	DG_FixedLights[ DG_MAX_FIXED_LIGHTS ] ;
DG_TLIGHT	DG_TLights[ 2 ] ;
int		DG_LightClock ;

static inline void BoundResize( FVECTOR *max, FVECTOR *min, FVECTOR *vec )
{
	max->vx = DG_MAX( max->vx, vec->vx ) ;
	max->vy = DG_MAX( max->vy, vec->vy ) ;
	max->vz = DG_MAX( max->vz, vec->vz ) ;
	min->vx = DG_MIN( min->vx, vec->vx ) ;
	min->vy = DG_MIN( min->vy, vec->vy ) ;
	min->vz = DG_MIN( min->vz, vec->vz ) ;
}

void DG_InitLightSystem( void )
{
	int	i, j ;

	DG_LightClock = 0 ;
	DG_ResetFixedLight() ;
	for( i = 0 ; i < 2 ; i++ ){
		DG_TLights[ i ].TmpLightDef.n_lit_group = 3 ;
		for( j = 0 ; j < 3 ; j++ ){
			DG_TLights[ i ].TmpLightGrp[ j ].n_lights = 0 ;
			DG_TLights[ i ].TmpLightGrp[ j ].bound_max = min_vec ;
			DG_TLights[ i ].TmpLightGrp[ j ].bound_min = max_vec ;
		}
	}
	for( i = 0 ; i < 2 ; i++ ){
		DG_TLights[ i ].TmpLightGrp[ 0 ].lit = DG_TLights[ 0 ].points ;
		DG_TLights[ i ].TmpLightGrp[ 0 ].type = LIT_TYPE_POINT ;
		DG_TLights[ i ].TmpLightGrp[ 1 ].lit = DG_TLights[ 0 ].spots ;
		DG_TLights[ i ].TmpLightGrp[ 1 ].type = LIT_TYPE_SPOT ;
		DG_TLights[ i ].TmpLightGrp[ 2 ].lit = DG_TLights[ 0 ].blacks ;
		DG_TLights[ i ].TmpLightGrp[ 2 ].type = LIT_TYPE_BLACKPOINT ;
	}
	DG_SetAmbient( 0, 0, 0 ) ;
}

void DG_SetAmbient( int r, int g, int b )
{
	DG_ColorMatrix.m[ 3 ][ 0 ] = ( float )r ;
	DG_ColorMatrix.m[ 3 ][ 1 ] = ( float )g ;
	DG_ColorMatrix.m[ 3 ][ 2 ] = ( float )b ;
}

void DG_SetMainLightDir( float x, float y, float z )
{
	FVECTOR	vec ;
	float	lenSq, invLen ;

	vec.vx = x ;
	vec.vy = y ;
	vec.vz = z ;
	lenSq = x * x + y * y + z * z ;
	if( lenSq > 1e-12f ){
		invLen = 1.0f / sqrtf( lenSq ) ;
		vec.vx *= invLen ;
		vec.vy *= invLen ;
		vec.vz *= invLen ;
	}
	DG_LightMatrix.m[ 0 ][ 0 ] = vec.vx ;
	DG_LightMatrix.m[ 1 ][ 0 ] = vec.vy ;
	DG_LightMatrix.m[ 2 ][ 0 ] = vec.vz ;
}

void DG_SetMainLightCol( int r, int g, int b )
{
	DG_ColorMatrix.m[ 0 ][ 0 ] = ( float )r ;
	DG_ColorMatrix.m[ 0 ][ 1 ] = ( float )g ;
	DG_ColorMatrix.m[ 0 ][ 2 ] = ( float )b ;
}

void DG_ResetFixedLight( void )
{
	int	i ;
	FIXLIGHT	*p ;

	p = DG_FixedLights ;
	for( i = DG_MAX_FIXED_LIGHTS ; i > 0 ; i--, p++ ){
		p->map_id = 0 ;
		p->flag = 0 ;
		p->FixedLights = NULL ;
	}
}

void DG_SetFixedLightMap( LIT_DEF *light, int map_id )
{
	int	i ;
	FIXLIGHT	*p ;

	p = DG_FixedLights ;
	for( i = DG_MAX_FIXED_LIGHTS - 1 ; i > 0 ; i--, p++ ){
		if( p->FixedLights == light ){
			p->map_id |= map_id ;
			return ;
		}
		if( p->FixedLights == NULL ){
			p->map_id = map_id ;
			p->flag = 0 ;
			p->FixedLights = light ;
			DG_LightFlagClear( light ) ;
			DG_ColorMatrix.m[ 3 ][ 0 ] = ( float )light->ambient.r ;
			DG_ColorMatrix.m[ 3 ][ 1 ] = ( float )light->ambient.g ;
			DG_ColorMatrix.m[ 3 ][ 2 ] = ( float )light->ambient.b ;
			DG_LightMatrix.m[ 0 ][ 0 ] = light->dir.vx ;
			DG_LightMatrix.m[ 1 ][ 0 ] = light->dir.vy ;
			DG_LightMatrix.m[ 2 ][ 0 ] = light->dir.vz ;
			DG_LightMatrix.m[ 3 ][ 0 ] = light->dir.vw ;
			DG_ColorMatrix.m[ 0 ][ 0 ] = ( float )light->color.r ;
			DG_ColorMatrix.m[ 0 ][ 1 ] = ( float )light->color.g ;
			DG_ColorMatrix.m[ 0 ][ 2 ] = ( float )light->color.b ;
			return ;
		}
	}
}

LIT_DEF *DG_GetFixedLight( int map_id )
{
	int	i ;
	FIXLIGHT	*p ;

	p = DG_FixedLights ;
	for( i = DG_MAX_FIXED_LIGHTS - 1 ; i > 0 ; i--, p++ ){
		if( p->map_id & map_id ){
			return p->FixedLights ;
		}
	}
	return NULL ;
}

void DG_LightFlagClear( LIT_DEF *lit_def )
{
	LIT_GRP	*lit_grp ;
	int	i, j ;

	if( lit_def == NULL ) return ;
	lit_grp = DG_LightGroups( lit_def ) ;
	for( i = lit_def->n_lit_group ; i > 0 ; i--, lit_grp++ ){

		if( lit_grp->type & LIT_TYPE_POINT ){
			LIT_POINT	*light ;
			light = lit_grp->lit ;
			for( j = lit_grp->n_lights ; j > 0 ; j--, light++ ){
				light->flag &= ~LIT_FLAG_DISABLE ;
			}
		}else if( lit_grp->type & LIT_TYPE_LINE ){
			LIT_LINE	*light ;
			light = lit_grp->lit ;
			for( j = lit_grp->n_lights ; j > 0 ; j--, light++ ){
				light->flag &= ~LIT_FLAG_DISABLE ;
			}
		}else if( lit_grp->type & LIT_TYPE_BLACKPOINT ){
			LIT_BLACKPOINT	*light ;
			light = lit_grp->lit ;
			for( j = lit_grp->n_lights ; j > 0 ; j--, light++ ){
				light->flag &= ~LIT_FLAG_DISABLE ;
			}
		}
	}
}

void DG_ClearTmpLight( void )
{
	DG_TLIGHT	*tlp ;

	DG_LightClock = 1 - DG_LightClock ;
	tlp = DG_TLights + DG_LightClock ;
	tlp->TmpLightGrp[ 0 ].n_lights = 0 ;
	tlp->TmpLightGrp[ 1 ].n_lights = 0 ;
	tlp->TmpLightGrp[ 2 ].n_lights = 0 ;
}

int DG_SetTmpLight( FVECTOR *point, float r_range, float e_range )
{
	DG_TLIGHT	*tlp ;
	LIT_GRP		*grp ;
	LIT_POINT	*lit ;
	FVECTOR		max, min ;
	int		nl ;

	tlp = DG_TLights + DG_LightClock ;
	grp = &tlp->TmpLightGrp[ 0 ] ;
	nl = grp->n_lights ;
	if( nl >= MAX_TMPLIGHTS ) return -1 ;
	grp->n_lights = nl + 1 ;
	lit = ( ( LIT_POINT * )grp->lit ) + nl ;
	lit->point = *point ;
	lit->point.vw = 1.5f ;
	lit->r_range = r_range ;
	lit->e_range = e_range ;
	lit->flag = LIT_FLAG_CHARAONLY ;
	lit->color.r = lit->color.g = lit->color.b = 0xff ;
	lit->color.cd = 0 ;
	max.vx = point->vx + e_range ;
	max.vy = point->vy + e_range ;
	max.vz = point->vz + e_range ;
	min.vx = point->vx - e_range ;
	min.vy = point->vy - e_range ;
	min.vz = point->vz - e_range ;
	BoundResize( &grp->bound_max, &grp->bound_min, &max ) ;
	BoundResize( &grp->bound_max, &grp->bound_min, &min ) ;
	return 0 ;
}

int DG_SetTmpLight2( FVECTOR *point, float r_range, float e_range, int color, int flag )
{
	DG_TLIGHT	*tlp ;
	LIT_GRP		*grp ;
	LIT_POINT	*lit ;
	FVECTOR		max, min ;
	int		nl ;

	tlp = DG_TLights + DG_LightClock ;
	grp = &tlp->TmpLightGrp[ 0 ] ;
	nl = grp->n_lights ;
	if( nl >= MAX_TMPLIGHTS ) return -1 ;
	grp->n_lights = nl + 1 ;
	lit = ( ( LIT_POINT * )grp->lit ) + nl ;
	lit->point = *point ;
	lit->point.vw = 1.5f ;
	lit->r_range = r_range ;
	lit->e_range = e_range ;
	lit->flag = flag ;
	lit->color.r = color & 0xff ;
	lit->color.g = ( color >> 8 ) & 0xff ;
	lit->color.b = ( color >> 16 ) & 0xff ;
	lit->color.cd = ( color >> 24 ) & 0xff ;
	max.vx = point->vx + e_range ;
	max.vy = point->vy + e_range ;
	max.vz = point->vz + e_range ;
	min.vx = point->vx - e_range ;
	min.vy = point->vy - e_range ;
	min.vz = point->vz - e_range ;
	BoundResize( &grp->bound_max, &grp->bound_min, &max ) ;
	BoundResize( &grp->bound_max, &grp->bound_min, &min ) ;
	return 0 ;
}

int DG_SetTmpSpotLight( FVECTOR *point, FVECTOR *dir, float range, float umbra,
		float penumbra, int color, int flag )
{
	DG_TLIGHT	*tlp ;
	LIT_GRP		*grp ;
	LIT_SPOT	*lit ;
	FVECTOR		end_pos ;
	float		lenSq, invLen, r ;
	int		nl ;

	tlp = DG_TLights + DG_LightClock ;
	grp = &tlp->TmpLightGrp[ 1 ] ;
	nl = grp->n_lights ;
	if( nl >= MAX_TMPLIGHTS ) return -1 ;
	grp->n_lights = nl + 1 ;
	lit = ( ( LIT_SPOT * )grp->lit ) + nl ;
	lit->point = *point ;
	lit->point.vw = 1.5f ;
	lenSq = dir->vx * dir->vx + dir->vy * dir->vy + dir->vz * dir->vz ;
	if( lenSq > 1e-12f ){
		invLen = 1.0f / sqrtf( lenSq ) ;
		lit->dir.vx = dir->vx * invLen ;
		lit->dir.vy = dir->vy * invLen ;
		lit->dir.vz = dir->vz * invLen ;
	}
	lit->dir.vw = range ;
	lit->umbra = umbra ;
	lit->penumbra = penumbra ;
	lit->flag = flag ;
	lit->color.r = color & 0xff ;
	lit->color.g = ( color >> 8 ) & 0xff ;
	lit->color.b = ( color >> 16 ) & 0xff ;
	lit->color.cd = ( color >> 24 ) & 0xff ;
	r = DG_LightSafeSqrt( 1.0f - penumbra * penumbra ) * range * 2.0f ;
	end_pos.vx = point->vx + lit->dir.vx * range * 2.0f ;
	end_pos.vy = point->vy + lit->dir.vy * range * 2.0f ;
	end_pos.vz = point->vz + lit->dir.vz * range * 2.0f ;
	lit->bound_max.vx = end_pos.vx + r ;
	lit->bound_max.vy = end_pos.vy + r ;
	lit->bound_max.vz = end_pos.vz + r ;
	lit->bound_min.vx = end_pos.vx - r ;
	lit->bound_min.vy = end_pos.vy - r ;
	lit->bound_min.vz = end_pos.vz - r ;
	BoundResize( &lit->bound_max, &lit->bound_min, &lit->point ) ;
	BoundResize( &grp->bound_max, &grp->bound_min, &lit->bound_max ) ;
	BoundResize( &grp->bound_max, &grp->bound_min, &lit->bound_min ) ;
	return 0 ;
}
