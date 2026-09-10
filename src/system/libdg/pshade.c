#include "libdg.h"
#include <limits.h>
#include <malloc.h>
#include <math.h>
#include <string.h>
#include "native_clip.h"
#include "pc_memory.h"

#define FABS( _x )	( ( _x ) < 0.0f ? -( _x ) : ( _x ) )
typedef struct _PSHADE_WORKSPACE {
	FMATRIX			matrix ;
	FVECTOR			boundMax ;
	FVECTOR			boundMin ;
	int				n_point ;
	int				n_spot ;
	int				n_line ;
	int				n_black ;
	int				n_parallel ;
	int				hit_flag ;
	LIT_POINT		*points ;
	LIT_SPOT		*spot ;
	LIT_LINE		*line ;
	LIT_BLACKPOINT	*blackpoints ;
	LIT_PARALLEL	*parallel ;
} PSHADE_WORKSPACE ;

static void PSHADE_FreeWorkspace( PSHADE_WORKSPACE *work )
{
	_aligned_free( work->points ) ;
	_aligned_free( work->spot ) ;
	_aligned_free( work->line ) ;
	_aligned_free( work->blackpoints ) ;
	_aligned_free( work->parallel ) ;
	memset( work, 0, sizeof( *work ) ) ;
}

static int PSHADE_LightCapacity( LIT_DEF const *definition,
	u_int type, u_int stride, u_int *bytes )
{
	LIT_GRP const *group ;
	u_int count, limit ;
	int i ;

	if( definition == NULL ) return 0 ;
	count = 0 ;
	limit = UINT_MAX / stride ;
	for( i = 0 ; i < definition->n_lit_group ; i++ ){
		group = &DG_LightGroupsConst( definition )[ i ] ;
		if( ( group->type & LIT_TYPE_DISABLE ) ||
		    !( group->type & type ) || group->n_lights <= 0 ) continue ;
		if( group->lit == NULL || ( u_int )group->n_lights > limit - count ) return 0 ;
		count += group->n_lights ;
	}
	*bytes = count * stride ;
	return 1 ;
}

static int PSHADE_InitWorkspace( PSHADE_WORKSPACE *work,
	LIT_DEF const *definition )
{
	u_int points, spots, lines, blacks, parallel ;

	memset( work, 0, sizeof( *work ) ) ;
	if( !PSHADE_LightCapacity( definition, LIT_TYPE_POINT, sizeof( LIT_POINT ), &points ) ||
	    !PSHADE_LightCapacity( definition, LIT_TYPE_SPOT, sizeof( LIT_SPOT ), &spots ) ||
	    !PSHADE_LightCapacity( definition, LIT_TYPE_LINE, sizeof( LIT_LINE ), &lines ) ||
	    !PSHADE_LightCapacity( definition, LIT_TYPE_BLACKPOINT, sizeof( LIT_BLACKPOINT ), &blacks ) ||
	    !PSHADE_LightCapacity( definition, LIT_TYPE_PARALLEL, sizeof( LIT_PARALLEL ), &parallel ) ) return 0 ;
	if( points != 0 ){
		work->points = _aligned_malloc( points, 16 ) ;
		if( work->points == NULL ) goto failed ;
	}
	if( spots != 0 ){
		work->spot = _aligned_malloc( spots, 16 ) ;
		if( work->spot == NULL ) goto failed ;
	}
	if( lines != 0 ){
		work->line = _aligned_malloc( lines, 16 ) ;
		if( work->line == NULL ) goto failed ;
	}
	if( blacks != 0 ){
		work->blackpoints = _aligned_malloc( blacks, 16 ) ;
		if( work->blackpoints == NULL ) goto failed ;
	}
	if( parallel != 0 ){
		work->parallel = _aligned_malloc( parallel, 16 ) ;
		if( work->parallel == NULL ) goto failed ;
	}
	return 1 ;

failed:
	PSHADE_FreeWorkspace( work ) ;
	return 0 ;
}

static inline void PSHADE_SetMatrix( PSHADE_WORKSPACE *work, FMATRIX const *matrix )
{
	work->matrix = *matrix ;
}

static inline void PSHADE_SetOffsetMatrix( PSHADE_WORKSPACE *work, FMATRIX const *matrix,
	FVECTOR const *offset )
{
	FVECTOR point ;

	work->matrix = *matrix ;
	point = *offset ;
	point.vw = 1.0f ;
	point = GS_NativeTransformPoint( matrix, &point ) ;
	work->matrix.m[ 3 ][ 0 ] = point.vx ;
	work->matrix.m[ 3 ][ 1 ] = point.vy ;
	work->matrix.m[ 3 ][ 2 ] = point.vz ;
	work->matrix.m[ 3 ][ 3 ] = point.vw ;
}

static void _RotTransBoundCheck( PSHADE_WORKSPACE *work, FVECTOR *corner )
{
	FVECTOR transformed ;

	transformed = GS_NativeTransformPoint( &work->matrix, corner ) ;
	work->boundMax.vx = DG_MAX( work->boundMax.vx, transformed.vx ) ;
	work->boundMax.vy = DG_MAX( work->boundMax.vy, transformed.vy ) ;
	work->boundMax.vz = DG_MAX( work->boundMax.vz, transformed.vz ) ;
	work->boundMin.vx = DG_MIN( work->boundMin.vx, transformed.vx ) ;
	work->boundMin.vy = DG_MIN( work->boundMin.vy, transformed.vy ) ;
	work->boundMin.vz = DG_MIN( work->boundMin.vz, transformed.vz ) ;
}

static inline void _GetBound( PSHADE_WORKSPACE *work, FVECTOR *box_max, FVECTOR *box_min )
{
	*box_max = work->boundMax ;
	*box_min = work->boundMin ;
}

static inline void _SetDefaultBound( PSHADE_WORKSPACE *work )
{
	work->boundMax.vx = -FLOAT_MAX ;
	work->boundMax.vy = -FLOAT_MAX ;
	work->boundMax.vz = -FLOAT_MAX ;
	work->boundMax.vw = 0.0f ;
	work->boundMin.vx = FLOAT_MAX ;
	work->boundMin.vy = FLOAT_MAX ;
	work->boundMin.vz = FLOAT_MAX ;
	work->boundMin.vw = 0.0f ;
}

static float PSHADE_Dot3( FVECTOR const *left, FVECTOR const *right )
{
	return left->vx * right->vx + left->vy * right->vy + left->vz * right->vz ;
}

static float PSHADE_Length3( FVECTOR const *vector )
{
	return sqrtf( PSHADE_Dot3( vector, vector ) ) ;
}

static void PSHADE_LoadVertex( PSHADE_WORKSPACE *work, SVECTOR const *source, FVECTOR *position,
	FVECTOR *normal )
{
	FVECTOR input ;

	input.vx = ( float )source[ 0 ].vx ;
	input.vy = ( float )source[ 0 ].vy ;
	input.vz = ( float )source[ 0 ].vz ;
	input.vw = 1.0f ;
	*position = GS_NativeTransformPoint( &work->matrix, &input ) ;

	input.vx = ( float )source[ 1 ].vx * ( 1.0f / 4096.0f ) ;
	input.vy = ( float )source[ 1 ].vy * ( 1.0f / 4096.0f ) ;
	input.vz = ( float )source[ 1 ].vz * ( 1.0f / 4096.0f ) ;
	input.vw = 0.0f ;
	*normal = GS_NativeTransformPoint( &work->matrix, &input ) ;
}

static void PSHADE_GlobalLight( FVECTOR const *normal, FVECTOR *color )
{
	float force ;

	force = normal->vx * DG_LightMatrix.m[ 0 ][ 0 ] +
		normal->vy * DG_LightMatrix.m[ 1 ][ 0 ] +
		normal->vz * DG_LightMatrix.m[ 2 ][ 0 ] ;
	force = DG_MAX( force, 0.0f ) ;
	color->vx = DG_ColorMatrix.m[ 3 ][ 0 ] + DG_ColorMatrix.m[ 0 ][ 0 ] * force ;
	color->vy = DG_ColorMatrix.m[ 3 ][ 1 ] + DG_ColorMatrix.m[ 0 ][ 1 ] * force ;
	color->vz = DG_ColorMatrix.m[ 3 ][ 2 ] + DG_ColorMatrix.m[ 0 ][ 2 ] * force ;
	color->vw = 128.0f ;
}

static int PSHADE_InBound( FVECTOR const *position, FVECTOR const *minimum,
	FVECTOR const *maximum )
{
	return position->vx >= minimum->vx && position->vx <= maximum->vx &&
		position->vy >= minimum->vy && position->vy <= maximum->vy &&
		position->vz >= minimum->vz && position->vz <= maximum->vz ;
}

static void PSHADE_ParallelLight( FVECTOR const *position,
	FVECTOR const *normal, LIT_PARALLEL const *light, FVECTOR *color )
{
	float force ;

	if( !PSHADE_InBound( position, &light->bound_min, &light->bound_max ) ) return ;
	force = normal->vx * light->dir.vx + normal->vy * light->dir.vy +
		normal->vz * light->dir.vz ;
	force = DG_MAX( force, 0.0f ) ;
	color->vx = ( float )light->ambient.r + ( float )light->color.r * force ;
	color->vy = ( float )light->ambient.g + ( float )light->color.g * force ;
	color->vz = ( float )light->ambient.b + ( float )light->color.b * force ;
}

static void PSHADE_PointDelta( FVECTOR const *delta, FVECTOR const *normal,
	float range, CVECTOR colorValue, FVECTOR *color )
{
	FVECTOR direction ;
	float length, force ;

	length = PSHADE_Length3( delta ) ;
	if( length >= range || range <= 0.0f ) return ;
	if( length > 0.000001f ){
		direction.vx = delta->vx / length ;
		direction.vy = delta->vy / length ;
		direction.vz = delta->vz / length ;
	}else{
		direction.vx = direction.vy = direction.vz = 0.0f ;
	}
	force = PSHADE_Dot3( normal, &direction ) ;
	if( force < 0.0f ) return ;
	force *= 1.5f * ( range - length ) / range ;
	color->vx += ( float )colorValue.r * force ;
	color->vy += ( float )colorValue.g * force ;
	color->vz += ( float )colorValue.b * force ;
}

static void PSHADE_PointLight( FVECTOR const *position, FVECTOR const *normal,
	LIT_POINT const *light, FVECTOR *color )
{
	FVECTOR delta ;

	delta.vx = position->vx - light->point.vx ;
	delta.vy = position->vy - light->point.vy ;
	delta.vz = position->vz - light->point.vz ;
	delta.vw = 0.0f ;
	if( FABS( delta.vx ) > light->e_range || FABS( delta.vy ) > light->e_range ||
		FABS( delta.vz ) > light->e_range ) return ;
	PSHADE_PointDelta( &delta, normal, light->r_range * 2.0f, light->color, color ) ;
}

static void PSHADE_SpotLight( FVECTOR const *position, FVECTOR const *normal,
	LIT_SPOT const *light, FVECTOR *color )
{
	FVECTOR delta, direction ;
	float length, range, force, angle ;

	if( !PSHADE_InBound( position, &light->bound_min, &light->bound_max ) ) return ;
	delta.vx = position->vx - light->point.vx ;
	delta.vy = position->vy - light->point.vy ;
	delta.vz = position->vz - light->point.vz ;
	delta.vw = 0.0f ;
	length = PSHADE_Length3( &delta ) ;
	range = light->dir.vw * 2.0f ;
	if( length >= range || range <= 0.0f ) return ;
	if( length > 0.000001f ){
		direction.vx = delta.vx / length ;
		direction.vy = delta.vy / length ;
		direction.vz = delta.vz / length ;
	}else{
		direction.vx = direction.vy = direction.vz = 0.0f ;
	}
	force = PSHADE_Dot3( normal, &direction ) ;
	if( force < 0.0f ) return ;
	angle = PSHADE_Dot3( &direction, &light->dir ) ;
	if( angle < light->penumbra ) return ;
	if( angle < light->umbra ){
		force *= ( light->penumbra - angle ) /
			( light->penumbra - light->umbra ) ;
	}
	force *= 1.5f * ( range - length ) / range ;
	color->vx += ( float )light->color.r * force ;
	color->vy += ( float )light->color.g * force ;
	color->vz += ( float )light->color.b * force ;
}

static void PSHADE_LineLight( FVECTOR const *position, FVECTOR const *normal,
	LIT_LINE const *light, FVECTOR *color )
{
	FVECTOR end, nearest, delta ;
	float startDot, endDot, pointDot ;

	if( !PSHADE_InBound( position, &light->bound_min, &light->bound_max ) ) return ;
	end.vx = light->point.vx + light->dir.vx * light->dir.vw ;
	end.vy = light->point.vy + light->dir.vy * light->dir.vw ;
	end.vz = light->point.vz + light->dir.vz * light->dir.vw ;
	end.vw = 1.0f ;
	startDot = PSHADE_Dot3( &light->point, &light->dir ) ;
	endDot = PSHADE_Dot3( &end, &light->dir ) ;
	pointDot = PSHADE_Dot3( position, &light->dir ) ;
	if( pointDot < startDot ){
		nearest = light->point ;
	}else if( pointDot > endDot ){
		nearest = end ;
	}else{
		nearest.vx = light->point.vx + light->dir.vx * ( pointDot - startDot ) ;
		nearest.vy = light->point.vy + light->dir.vy * ( pointDot - startDot ) ;
		nearest.vz = light->point.vz + light->dir.vz * ( pointDot - startDot ) ;
		nearest.vw = 1.0f ;
	}
	delta.vx = position->vx - nearest.vx ;
	delta.vy = position->vy - nearest.vy ;
	delta.vz = position->vz - nearest.vz ;
	delta.vw = 0.0f ;
	PSHADE_PointDelta( &delta, normal, light->r_range * 2.0f, light->color, color ) ;
}

static int PSHADE_BlackLight( FVECTOR const *position,
	LIT_BLACKPOINT const *light, FVECTOR *color )
{
	FVECTOR delta ;
	float length, range, force ;

	if( position->vx >= light->bound_max.vx || position->vx <= light->bound_min.vx ||
		position->vy >= light->bound_max.vy || position->vy <= light->bound_min.vy ||
		position->vz >= light->bound_max.vz || position->vz <= light->bound_min.vz ) return 0 ;
	delta.vx = position->vx - light->point.vx ;
	delta.vy = position->vy - light->point.vy ;
	delta.vz = position->vz - light->point.vz ;
	delta.vw = 0.0f ;
	length = PSHADE_Length3( &delta ) ;
	range = light->r_range * 2.0f ;
	if( length < range && range > 0.0f ){
		force = 1.0f - length / range ;

		color->vx -= color->vx * force ;
		color->vy -= color->vy * force ;
		color->vz -= color->vz * force ;
	}
	return 1 ;
}

static u_int PSHADE_PackColor( FVECTOR const *color, u_int alpha )
{
	u_int red, green, blue ;

	red = ( u_int )DG_MAX( 0.0f, DG_MIN( color->vx, 255.0f ) ) ;
	green = ( u_int )DG_MAX( 0.0f, DG_MIN( color->vy, 255.0f ) ) ;
	blue = ( u_int )DG_MAX( 0.0f, DG_MIN( color->vz, 255.0f ) ) ;
	return ( alpha & 0xff000000 ) | red | ( green << 8 ) | ( blue << 16 ) ;
}

static void MakeLight( PSHADE_WORKSPACE *work, u_int *out_colors, void *verts, int count, int stride, u_int *alpha_src )
{
	SVECTOR *vertex ;
	FVECTOR position, normal, color ;
	LIT_PARALLEL *parallel ;
	LIT_POINT *point ;
	LIT_SPOT *spot ;
	LIT_LINE *line ;
	LIT_BLACKPOINT *black ;
	u_int alpha ;
	int i ;

	vertex = ( SVECTOR * )verts ;
	while( --count >= 0 ){
		PSHADE_LoadVertex( work, vertex, &position, &normal ) ;
		PSHADE_GlobalLight( &normal, &color ) ;

		parallel = work->parallel ;
		for( i = work->n_parallel ; i > 0 ; --i, parallel++ ){
			if( PSHADE_InBound( &position, &parallel->bound_min,
				&parallel->bound_max ) ){
				PSHADE_ParallelLight( &position, &normal, parallel, &color ) ;
				break ;
			}
		}
		point = work->points ;
		for( i = work->n_point ; i > 0 ; --i, point++ ){
			PSHADE_PointLight( &position, &normal, point, &color ) ;
		}
		spot = work->spot ;
		for( i = work->n_spot ; i > 0 ; --i, spot++ ){
			PSHADE_SpotLight( &position, &normal, spot, &color ) ;
		}
		line = work->line ;
		for( i = work->n_line ; i > 0 ; --i, line++ ){
			PSHADE_LineLight( &position, &normal, line, &color ) ;
		}
		black = work->blackpoints ;
		for( i = work->n_black ; i > 0 ; --i, black++ ){
			if( PSHADE_BlackLight( &position, black, &color ) ) break ;
		}

		alpha = alpha_src == NULL ? 0x80000000u : *alpha_src++ ;
		*out_colors++ = PSHADE_PackColor( &color, alpha ) ;
		vertex = ( SVECTOR * )( ( u_char * )vertex + stride * 8 ) ;
	}
}

static void CreateLightBuffer( PSHADE_WORKSPACE *work, DG_MDL *mdl, LIT_DEF *lit_def )
{
	FVECTOR			corner ;
	FVECTOR			mdl_max, mdl_min ;
	LIT_GRP			*grp ;
	LIT_POINT		*point_src, *point_dst ;
	LIT_SPOT		*spot_src, *spot_dst ;
	LIT_LINE		*line_src, *line_dst ;
	LIT_BLACKPOINT	*black_src, *black_dst ;
	LIT_PARALLEL	*parallel_src, *parallel_dst ;
	int				i, j ;

	_SetDefaultBound( work ) ;
	for( i = 8 ; i > 0 ; ){
		for( j = 4 ; j > 0 ; j--, i-- ){
			corner.vx = ( i & 1 ) ? mdl->ux : mdl->lx ;
			corner.vy = ( i & 2 ) ? mdl->uy : mdl->ly ;
			corner.vz = ( i & 4 ) ? mdl->uz : mdl->lz ;
			corner.vw = 1.0f ;
			_RotTransBoundCheck( work, &corner ) ;
		}
	}
	_GetBound( work, &mdl_max, &mdl_min ) ;

	work->hit_flag = 0 ;

	work->n_point = 0 ;
	point_dst = work->points ;
	for( grp = DG_LightGroups( lit_def ), i = lit_def->n_lit_group ; i > 0 ; grp++, i-- ){
		if( grp->type & LIT_TYPE_DISABLE ) continue ;
		if( !( grp->type & LIT_TYPE_POINT ) ) continue ;
		if( grp->bound_max.vx < mdl_min.vx || grp->bound_min.vx > mdl_max.vx ||
		    grp->bound_max.vy < mdl_min.vy || grp->bound_min.vy > mdl_max.vy ||
		    grp->bound_max.vz < mdl_min.vz || grp->bound_min.vz > mdl_max.vz ) continue ;
		if( grp->type & LIT_TYPE_CHANGE ) work->hit_flag = 1 ;
		point_src = grp->lit ;
		for( j = grp->n_lights ; j > 0 ; --j, point_src++ ){
			if( point_src->flag & LIT_FLAG_DISABLE ) continue ;
			if( !( point_src->flag & LIT_FLAG_BGONLY ) ) continue ;
			if( point_src->point.vx + point_src->e_range < mdl_min.vx || point_src->point.vx - point_src->e_range > mdl_max.vx ||
			    point_src->point.vy + point_src->e_range < mdl_min.vy || point_src->point.vy - point_src->e_range > mdl_max.vy ||
			    point_src->point.vz + point_src->e_range < mdl_min.vz || point_src->point.vz - point_src->e_range > mdl_max.vz ) continue ;
			*point_dst++ = *point_src ;
			work->n_point++ ;
		}
	}

	work->n_spot = 0 ;
	spot_dst = work->spot ;
	for( grp = DG_LightGroups( lit_def ), i = lit_def->n_lit_group ; i > 0 ; grp++, i-- ){
		if( grp->type & LIT_TYPE_DISABLE ) continue ;
		if( !( grp->type & LIT_TYPE_SPOT ) ) continue ;
		if( grp->bound_max.vx < mdl_min.vx || grp->bound_min.vx > mdl_max.vx ||
		    grp->bound_max.vy < mdl_min.vy || grp->bound_min.vy > mdl_max.vy ||
		    grp->bound_max.vz < mdl_min.vz || grp->bound_min.vz > mdl_max.vz ) continue ;
		if( grp->type & LIT_TYPE_CHANGE ) work->hit_flag = 1 ;
		spot_src = grp->lit ;
		for( j = grp->n_lights ; j > 0 ; --j, spot_src++ ){
			if( spot_src->flag & LIT_FLAG_DISABLE ) continue ;
			if( !( spot_src->flag & LIT_FLAG_BGONLY ) ) continue ;
			if( spot_src->bound_max.vx < mdl_min.vx || spot_src->bound_min.vx > mdl_max.vx ||
			    spot_src->bound_max.vy < mdl_min.vy || spot_src->bound_min.vy > mdl_max.vy ||
			    spot_src->bound_max.vz < mdl_min.vz || spot_src->bound_min.vz > mdl_max.vz ) continue ;
			*spot_dst++ = *spot_src ;
			work->n_spot++ ;
		}
	}

	work->n_line = 0 ;
	line_dst = work->line ;
	for( grp = DG_LightGroups( lit_def ), i = lit_def->n_lit_group ; i > 0 ; grp++, i-- ){
		if( grp->type & LIT_TYPE_DISABLE ) continue ;
		if( !( grp->type & LIT_TYPE_LINE ) ) continue ;
		if( grp->bound_max.vx < mdl_min.vx || grp->bound_min.vx > mdl_max.vx ||
		    grp->bound_max.vy < mdl_min.vy || grp->bound_min.vy > mdl_max.vy ||
		    grp->bound_max.vz < mdl_min.vz || grp->bound_min.vz > mdl_max.vz ) continue ;
		if( grp->type & LIT_TYPE_CHANGE ) work->hit_flag = 1 ;
		line_src = grp->lit ;
		for( j = grp->n_lights ; j > 0 ; --j, line_src++ ){
			if( line_src->flag & LIT_FLAG_DISABLE ) continue ;
			if( !( line_src->flag & LIT_FLAG_BGONLY ) ) continue ;
			if( line_src->bound_max.vx < mdl_min.vx || line_src->bound_min.vx > mdl_max.vx ||
			    line_src->bound_max.vy < mdl_min.vy || line_src->bound_min.vy > mdl_max.vy ||
			    line_src->bound_max.vz < mdl_min.vz || line_src->bound_min.vz > mdl_max.vz ) continue ;
			*line_dst++ = *line_src ;
			work->n_line++ ;
		}
	}

	work->n_black = 0 ;
	black_dst = work->blackpoints ;
	for( grp = DG_LightGroups( lit_def ), i = lit_def->n_lit_group ; i > 0 ; grp++, i-- ){
		if( grp->type & LIT_TYPE_DISABLE ) continue ;
		if( !( grp->type & LIT_TYPE_BLACKPOINT ) ) continue ;
		if( grp->bound_max.vx < mdl_min.vx || grp->bound_min.vx > mdl_max.vx ||
		    grp->bound_max.vy < mdl_min.vy || grp->bound_min.vy > mdl_max.vy ||
		    grp->bound_max.vz < mdl_min.vz || grp->bound_min.vz > mdl_max.vz ) continue ;
		if( grp->type & LIT_TYPE_CHANGE ) work->hit_flag = 1 ;
		black_src = grp->lit ;
		for( j = grp->n_lights ; j > 0 ; --j, black_src++ ){
			if( black_src->flag & LIT_FLAG_DISABLE ) continue ;
			if( !( black_src->flag & LIT_FLAG_BGONLY ) ) continue ;
			if( black_src->bound_max.vx < mdl_min.vx || black_src->bound_min.vx > mdl_max.vx ||
			    black_src->bound_max.vy < mdl_min.vy || black_src->bound_min.vy > mdl_max.vy ||
			    black_src->bound_max.vz < mdl_min.vz || black_src->bound_min.vz > mdl_max.vz ) continue ;
			*black_dst++ = *black_src ;
			work->n_black++ ;
		}
	}

	work->n_parallel = 0 ;
	parallel_dst = work->parallel ;
	for( grp = DG_LightGroups( lit_def ), i = lit_def->n_lit_group ; i > 0 ; grp++, i-- ){
		if( grp->type & LIT_TYPE_DISABLE ) continue ;
		if( !( grp->type & LIT_TYPE_PARALLEL ) ) continue ;
		if( grp->bound_max.vx < mdl_min.vx || grp->bound_min.vx > mdl_max.vx ||
		    grp->bound_max.vy < mdl_min.vy || grp->bound_min.vy > mdl_max.vy ||
		    grp->bound_max.vz < mdl_min.vz || grp->bound_min.vz > mdl_max.vz ) continue ;
		if( grp->type & LIT_TYPE_CHANGE ) work->hit_flag = 1 ;
		parallel_src = grp->lit ;
		for( j = grp->n_lights ; j > 0 ; --j, parallel_src++ ){
			if( parallel_src->flag & LIT_FLAG_DISABLE ) continue ;
			if( !( parallel_src->flag & LIT_FLAG_BGONLY ) ) continue ;
			if( parallel_src->bound_max.vx < mdl_min.vx || parallel_src->bound_min.vx > mdl_max.vx ||
			    parallel_src->bound_max.vy < mdl_min.vy || parallel_src->bound_min.vy > mdl_max.vy ||
			    parallel_src->bound_max.vz < mdl_min.vz || parallel_src->bound_min.vz > mdl_max.vz ) continue ;
			*parallel_dst++ = *parallel_src ;
			work->n_parallel++ ;
		}
	}
}

static u_int *NoShadeRGB( DG_OBJ *obj, u_int *rgbs )
{
	AN_MESH_PACKET	*pack ;
	u_int		*src ;
	u_int		n ;
	int		count ;

	pack = obj->meshPackets ;
	for( count = obj->n_packs ; count > 0 ; --count, pack++ ){
		n = ( pack->vertexCount + 3 ) & ~3 ;
		if( !( pack->flags & DG_MDLPACK_PRELIT ) ){
			while( n != 0 ){
				n -= 4 ;
				rgbs[ 0 ] = 0x80808080 ;
				rgbs[ 1 ] = 0x80808080 ;
				rgbs[ 2 ] = 0x80808080 ;
				rgbs[ 3 ] = 0x80808080 ;
				rgbs += 4 ;
			}
		} else {
			src = pack->colors ;
			while( n != 0 ){
				n -= 4 ;
				rgbs[ 0 ] = src[ 0 ] ;
				rgbs[ 1 ] = src[ 1 ] ;
				rgbs[ 2 ] = src[ 2 ] ;
				rgbs[ 3 ] = src[ 3 ] ;
				src += 4 ;
				rgbs += 4 ;
			}
		}
	}
	return rgbs ;
}

static u_int *ShadeRGB( PSHADE_WORKSPACE *work, DG_OBJ *obj, u_int *rgbs )
{
	AN_MESH_PACKET	*pack ;
	int		n ;

	pack = obj->meshPackets ;
	for( n = obj->n_packs ; n > 0 ; --n, pack++ ){
		MakeLight( work, rgbs, pack->stream, pack->vertexCount, pack->stride, pack->colors ) ;
		rgbs += ( pack->vertexCount + 3 ) & ~3 ;
	}
	return rgbs ;
}

static int SizeofRGB( DG_MDL *mdl )
{
	AN_MESH_PACKET	*pack ;
	int		n, count ;

	pack = mdl->meshPackets ;
	count = 0 ;
	for( n = mdl->n_packs ; n > 0 ; --n, pack++ ){
		count += ( pack->vertexCount + 3 ) & ~3 ;
	}
	return count << 2 ;
}

static int SizeofPreshade( DG_OBJS *objs )
{
	DG_DEF		*def ;
	DG_MDL	*unit ;
	int				i, size ;

	def = ( DG_DEF * )objs->fileData ;
	unit = def->models ;
	size = 0 ;
	for( i = def->n_models ; i > 0 ; --i, unit++ ){
		size += SizeofRGB( unit ) ;
	}

	return size << 2 ;
}

int DG_MakePreshade( DG_OBJS *objs, LIT_DEF *lit_def )
{
	PSHADE_WORKSPACE work ;
	DG_DEF		*def ;
	DG_MDL	*part ;
	DG_OBJ	*unit ;
	u_int			*rgbs ;
	int				i ;

	if( ( int )objs->createFlags >= 0 ) return -1 ;

	if( !PSHADE_InitWorkspace( &work, lit_def ) ) return -1 ;
	rgbs = objs->rgb_buff ;
	if( rgbs == NULL ){
		rgbs = ( u_int * )MEM_Alloc( SizeofPreshade( objs ), 2, 16 ) ;
		if( rgbs == NULL ){
			PSHADE_FreeWorkspace( &work ) ;
			return -1 ;
		}
		objs->rgb_buff = rgbs ;
	}
	objs->createFlags |= DG_FLAG_PAINT ;

	def = ( DG_DEF * )objs->fileData ;
	part = def->models ;
	unit = objs->units ;
	for( i = objs->n_units ; i > 0 ; --i, unit++, part++ ){
		unit->colorStart = rgbs ;
		unit->activeColors = rgbs ;
		if( !( part->mdlFlags & DG_TYPE_NOSHADE ) ){
			PSHADE_SetMatrix( &work, &objs->local ) ;
			CreateLightBuffer( &work, part, lit_def ) ;

			PSHADE_SetOffsetMatrix( &work, &objs->local, &part->normalScale ) ;
			rgbs = ShadeRGB( &work, unit, rgbs ) ;
		} else {
			rgbs = NoShadeRGB( unit, rgbs ) ;
		}
	}

	objs->fix_light = lit_def ;
	PSHADE_FreeWorkspace( &work ) ;
	return 0 ;
}

int DG_MakePreshadeParts( DG_OBJS *objs, LIT_DEF *lit_def )
{
	PSHADE_WORKSPACE work ;
	DG_DEF		*def ;
	DG_MDL	*part ;
	DG_OBJ	*unit ;
	int				i, time ;

	if( !PSHADE_InitWorkspace( &work, lit_def ) ) return -1 ;
	GV_SET_PRFC_CLOCK() ;

	def = ( DG_DEF * )objs->fileData ;

	part = def->models ;
	unit = objs->units ;
	for( i = objs->n_units ; i > 0 ; --i, unit++, part++ ){
		if( part->mdlFlags & DG_TYPE_NOSHADE ) continue ;

		PSHADE_SetMatrix( &work, &objs->local ) ;
		CreateLightBuffer( &work, part, lit_def ) ;
		if( work.hit_flag != 0 ){
			PSHADE_SetOffsetMatrix( &work, &objs->local, &part->normalScale ) ;
			ShadeRGB( &work, unit, unit->colorStart ) ;
		}
	}

	time = GV_GET_PRFC_CLOCK() ;

	( void )time ;

	PSHADE_FreeWorkspace( &work ) ;
	return 0 ;
}

void DG_FreePreshade( DG_OBJS *objs )
{
	DG_OBJ	*unit ;
	int				i ;

	if( ( int )objs->createFlags >= 0 ) return ;
	if( objs->rgb_buff == NULL ) return ;

	MEM_Free( objs->rgb_buff ) ;
	objs->rgb_buff = NULL ;

	unit = objs->units ;
	for( i = objs->n_units ; i > 0 ; --i, unit++ ){
		unit->colorStart = NULL ;
		unit->activeColors = unit->n_packs > 0 ? unit->meshPackets->colors : NULL ;
	}

	objs->createFlags &= ~DG_FLAG_PAINT ;
}

static void MakeLight2( PSHADE_WORKSPACE *work, u_int *out, void *verts, int count, int stride, u_int *base )
{
	SVECTOR *vertex ;
	FVECTOR position, normal, color, delta ;
	LIT_POINT *point ;
	LIT_SPOT *spot ;
	u_int source ;
	int i ;

	vertex = ( SVECTOR * )verts ;
	while( --count >= 0 ){
		PSHADE_LoadVertex( work, vertex, &position, &normal ) ;
		source = *base++ ;
		color.vx = ( float )( source & 0xff ) ;
		color.vy = ( float )( ( source >> 8 ) & 0xff ) ;
		color.vz = ( float )( ( source >> 16 ) & 0xff ) ;
		color.vw = ( float )( source >> 24 ) ;

		point = work->points ;
		for( i = work->n_point ; i > 0 ; --i, point++ ){
			delta.vx = position.vx - point->point.vx ;
			delta.vy = position.vy - point->point.vy ;
			delta.vz = position.vz - point->point.vz ;
			delta.vw = 0.0f ;
			if( FABS( delta.vx ) <= point->e_range &&
				FABS( delta.vy ) <= point->e_range &&
				FABS( delta.vz ) <= point->e_range ){
				PSHADE_PointDelta( &delta, &normal,
					point->r_range * 2.0f, point->color, &color ) ;
			}
		}
		spot = work->spot ;
		for( i = work->n_spot ; i > 0 ; --i, spot++ ){
			if( PSHADE_InBound( &position, &spot->bound_min,
				&spot->bound_max ) ){
				PSHADE_SpotLight( &position, &normal, spot, &color ) ;
			}
		}

		*out++ = PSHADE_PackColor( &color, source ) ;
		vertex = ( SVECTOR * )( ( u_char * )vertex + stride * 8 ) ;
	}
}

static void _DG_TempPreshadeRGB( PSHADE_WORKSPACE *work, DG_OBJ *obj, DG_MDL *mdl )
{
	AN_MESH_PACKET	*pack ;
	u_int		*tmp_color, *org_rgbs ;
	int		n, bytes ;

	n = SizeofRGB( mdl ) ;
	tmp_color = ( u_int * )DG_CurrentDmaAddr ;
	DG_CurrentDmaAddr = ( GS_QWORD * )( ( u_int * )DG_CurrentDmaAddr + n ) ;

	obj->activeColors = tmp_color ;
	org_rgbs = obj->colorStart ;
	pack = obj->meshPackets ;
	for( n = obj->n_packs ; n > 0 ; --n, pack++ ){
		MakeLight2( work, tmp_color, pack->stream, pack->vertexCount, pack->stride, org_rgbs ) ;
		bytes = ( ( pack->vertexCount + 3 ) & ~3 ) * 4 ;
		org_rgbs = ( u_int * )( ( u_char * )org_rgbs + bytes ) ;
		tmp_color = ( u_int * )( ( u_char * )tmp_color + bytes ) ;
	}

	FlushCache( 0 ) ;
}

void DG_TmpLightPreshadeChanl( int which )
{
	PSHADE_WORKSPACE work ;
	LIT_DEF			*lit_def ;
	DG_TLIGHT		*flp ;
	GS_SCENE_BUCKET	*list ;
	DG_OBJS			*objs, *next ;
	DG_DEF			*def ;
	DG_MDL			*mdl ;
	DG_OBJ			*obj ;
	int				pass, n, i ;

	( void )which ;
	flp = &DG_TLights[ 1 - DG_LightClock ] ;
	lit_def = &flp->TmpLightDef ;
	if( flp->TmpLightGrp[ 0 ].n_lights + flp->TmpLightGrp[ 1 ].n_lights +
		flp->TmpLightGrp[ 2 ].n_lights == 0 ) return ;
	if( !PSHADE_InitWorkspace( &work, lit_def ) ) return ;

	for( pass = 0 ; pass < 2 ; pass++ ){
		list = &CAM_DefaultScenes[ 0 ].lists[
			pass == 0 ? GS_SCENE_LIST_SKIN_1 : GS_SCENE_LIST_SKIN_0 ] ;
		if( list->count <= 0 ) continue ;

		objs = ( DG_OBJS * )list->head.next ;
		for( n = list->count ; n > 0 ; n--, objs = next ){
			next = ( DG_OBJS * )objs->node.next ;
			if( next != NULL ) __builtin_prefetch( next, 0 ) ;
			if( !( objs->createFlags & DG_FLAG_PAINT ) ) continue ;
			if( !( objs->createFlags & DG_FLAG_AUTOREPAINT ) ) continue ;

			def = ( DG_DEF * )objs->fileData ;
			mdl = def->models ;
			obj = objs->units ;
			for( i = objs->n_units ; i > 0 ; --i, obj++, mdl++ ){
				if( mdl->mdlFlags & DG_TYPE_NOSHADE ) continue ;

				PSHADE_SetMatrix( &work, &objs->local ) ;
				CreateLightBuffer( &work, mdl, lit_def ) ;
				if( work.n_point + work.n_spot + work.n_black != 0 ){
					PSHADE_SetOffsetMatrix( &work, &objs->local, &mdl->normalScale ) ;
					_DG_TempPreshadeRGB( &work, obj, mdl ) ;
					objs->createFlags |= DG_FLAG_TEMP_PRESHADE ;
				}
			}
		}
	}

	PSHADE_FreeWorkspace( &work ) ;
}

static void FreeVanimeObjs( DG_OBJS *objs, int which )
{
	DG_OBJ	*unit ;
	int		i ;

	( void )which ;
	unit = objs->units ;
	for( i = 0 ; i < objs->n_units ; i++, unit++ ){
		__builtin_prefetch( unit + 1, 0 ) ;
		unit->activeColors = unit->colorStart ;
	}
}

void DG_RefreshVAnimeChanl( int which )
{
	GS_SCENE_BUCKET	*list ;
	DG_OBJS			*objs, *next ;
	int				pass, n ;

	for( pass = 0 ; pass < 2 ; pass++ ){
		list = &CAM_DefaultScenes[ 0 ].lists[
			pass == 0 ? GS_SCENE_LIST_SKIN_1 : GS_SCENE_LIST_SKIN_0 ] ;
		if( list->count == 0 ) continue ;

		objs = ( DG_OBJS * )list->head.next ;
		for( n = list->count ; n > 0 ; n--, objs = next ){
			next = ( DG_OBJS * )objs->node.next ;
			if( next != NULL ) __builtin_prefetch( next, 0 ) ;
			if( ( objs->createFlags & DG_FLAG_PAINT ) && ( objs->createFlags & DG_FLAG_AUTOREPAINT ) &&
			    ( objs->createFlags & DG_FLAG_TEMP_PRESHADE ) ){
				FreeVanimeObjs( objs, which ) ;
				objs->createFlags &= ~DG_FLAG_TEMP_PRESHADE ;
			}
		}
	}
}
