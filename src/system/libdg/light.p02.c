#include "mgs_type.h"
#include "libdg.h"

#include <math.h>

static __attribute__(( noinline, noclone, noipa )) float DG_LocalLightSafeSqrt( float value )
{
	value = sqrtf( value ) ;
	return value ;
}

static inline __attribute__(( always_inline )) float DG_LocalLightSafeDiv( float numerator, float denominator )
{
	return numerator / denominator ;
}

static inline __attribute__(( always_inline )) void InsertLight( FMATRIX *light, int *n_lights,
		FVECTOR *vec, float power, CVECTOR *color )
{
	int	offset, i ;

	for( offset = 0 ; offset < *n_lights ; offset++ ){
		if( light[ 0 ].m[ 3 ][ offset ] < power ) break ;
	}
	if( offset == 2 ) return ;

	i = ( *n_lights != 2 ) ? 2 : 1 ;
	for( ; i > offset ; i-- ){
		light[ 0 ].m[ 0 ][ i ] = light[ 0 ].m[ 0 ][ i - 1 ] ;
		light[ 0 ].m[ 1 ][ i ] = light[ 0 ].m[ 1 ][ i - 1 ] ;
		light[ 0 ].m[ 2 ][ i ] = light[ 0 ].m[ 2 ][ i - 1 ] ;
		light[ 0 ].m[ 3 ][ i ] = light[ 0 ].m[ 3 ][ i - 1 ] ;
		light[ 1 ].m[ i ][ 0 ] = light[ 1 ].m[ i - 1 ][ 0 ] ;
		light[ 1 ].m[ i ][ 1 ] = light[ 1 ].m[ i - 1 ][ 1 ] ;
		light[ 1 ].m[ i ][ 2 ] = light[ 1 ].m[ i - 1 ][ 2 ] ;
		light[ 1 ].m[ i ][ 3 ] = light[ 1 ].m[ i - 1 ][ 3 ] ;
	}
	if( *n_lights < 2 ) ( *n_lights )++ ;

	light[ 0 ].m[ 0 ][ offset ] = vec->vx ;
	light[ 0 ].m[ 1 ][ offset ] = vec->vy ;
	light[ 0 ].m[ 2 ][ offset ] = vec->vz ;
	light[ 0 ].m[ 3 ][ offset ] = power ;
	light[ 1 ].m[ offset ][ 0 ] = ( float )color->r ;
	light[ 1 ].m[ offset ][ 1 ] = ( float )color->g ;
	light[ 1 ].m[ offset ][ 2 ] = ( float )color->b ;
}

static inline __attribute__(( always_inline )) float GetLightVector( FVECTOR *vec,
		float r_range, FVECTOR *light )
{
	float	sq, sq2, pw, rr, rrrr ;

	rr = vec->vx * vec->vx + vec->vy * vec->vy + vec->vz * vec->vz ;
	rrrr = r_range * r_range ;
	if( rr >= rrrr ) return 0.0f ;
	sq = DG_LocalLightSafeSqrt( rr ) ;
	if( sq < 1.0f ) sq = 1.0f ;
	sq2 = r_range - sq ;
	if( sq2 < 0.0f ) return 0.0f ;
	pw = DG_LocalLightSafeDiv( sq2, r_range ) ;
	rrrr = DG_LocalLightSafeDiv( 1.0f, sq ) ;
	light->vx = vec->vx * rrrr ;
	light->vy = vec->vy * rrrr ;
	light->vz = vec->vz * rrrr ;
	return pw ;
}

static inline __attribute__(( always_inline )) void ClosestPointOnLine( FVECTOR *out,
		FVECTOR *v0, FVECTOR *dir, float length, FVECTOR *query )
{
	FVECTOR	end ;
	float	dA, dB, dQ ;

	end.vx = v0->vx + dir->vx * length ;
	end.vy = v0->vy + dir->vy * length ;
	end.vz = v0->vz + dir->vz * length ;

	dA = dir->vx * v0->vx    + dir->vy * v0->vy    + dir->vz * v0->vz ;
	dB = dir->vx * end.vx    + dir->vy * end.vy    + dir->vz * end.vz ;
	dQ = dir->vx * query->vx + dir->vy * query->vy + dir->vz * query->vz ;

	if( dQ <= dA ){
		*out = *v0 ;
	} else if( dB <= dQ ){
		*out = end ;
	} else {
		out->vx = v0->vx + dir->vx * ( dQ - dA ) ;
		out->vy = v0->vy + dir->vy * ( dQ - dA ) ;
		out->vz = v0->vz + dir->vz * ( dQ - dA ) ;
	}
}

static inline __attribute__(( always_inline )) LIT_DEF *GetLightDef( int pass )
{
	if( pass < 0 ){
		return &DG_TLights[ 1 - DG_LightClock ].TmpLightDef ;
	}
	return DG_FixedLights[ pass ].FixedLights ;
}

int GetLightMatrix( FVECTOR *pos, FMATRIX *light, int flags )
{
	LIT_DEF			*def ;
	LIT_GRP			*grp ;
	LIT_POINT		*points ;
	LIT_SPOT		*spots ;
	LIT_LINE		*lines ;
	LIT_BLACKPOINT		*blacks, *black ;
	LIT_PARALLEL		*parallels, *parallel ;
	FVECTOR			dir, closest ;
	float			t, dot, clamped, amount, blend, scale ;
	int			max_lit ;
	int			pass, i, k ;

	parallel = NULL ;
	black = NULL ;
	max_lit = 0 ;

	if( ( flags & 2 ) == 0 ){
		light[ 0 ] = DG_LightMatrix ;
		light[ 1 ] = DG_ColorMatrix ;
	} else {
		light[ 1 ].m[ 3 ][ 0 ] = DG_DefaultLightAmbient.vx ;
		light[ 1 ].m[ 3 ][ 1 ] = DG_DefaultLightAmbient.vy ;
		light[ 1 ].m[ 3 ][ 2 ] = DG_DefaultLightAmbient.vz ;
		light[ 1 ].m[ 0 ][ 0 ] = DG_DefaultLightColor.vx - DG_DefaultLightAmbient.vx ;
		light[ 1 ].m[ 0 ][ 1 ] = DG_DefaultLightColor.vy - DG_DefaultLightAmbient.vy ;
		light[ 1 ].m[ 0 ][ 2 ] = DG_DefaultLightColor.vz - DG_DefaultLightAmbient.vz ;
	}

	for( pass = ( flags & 1 ) ? 0 : -1 ; pass < DG_MAX_FIXED_LIGHTS ; pass++ ){
		def = GetLightDef( pass ) ;
		if( def == NULL ) break ;

		grp = DG_LightGroups( def ) ;
		for( i = def->n_lit_group ; i > 0 ; i--, grp++ ){

			if( !( grp->bound_min.vx < pos->vx && pos->vx < grp->bound_max.vx &&
			       grp->bound_min.vy < pos->vy && pos->vy < grp->bound_max.vy &&
			       grp->bound_min.vz < pos->vz && pos->vz < grp->bound_max.vz ) ) continue ;

			if( grp->type & LIT_TYPE_POINT ){
				points = grp->lit ;
				for( k = grp->n_lights ; k > 0 ; k--, points++ ){
					if( !( points->flag & LIT_FLAG_CHARAONLY ) ) continue ;
					if( points->flag & LIT_FLAG_DISABLE ) continue ;

					dir.vx = pos->vx - points->point.vx ;
					dir.vy = pos->vy - points->point.vy ;
					dir.vz = pos->vz - points->point.vz ;
					if( fabsf( dir.vx ) > points->e_range || fabsf( dir.vy ) > points->e_range ||
					    fabsf( dir.vz ) > points->e_range ) continue ;

					t = GetLightVector( &dir, points->r_range * 2.0f, &dir ) ;
					amount = t * 1.5f * points->point.vw ;
					if( amount > 0.0f ){
						scale = amount * 1.5f ;
						dir.vx *= scale ; dir.vy *= scale ; dir.vz *= scale ;
						InsertLight( light, &max_lit, &dir, amount, &points->color ) ;
					}
				}

			} else if( grp->type & LIT_TYPE_SPOT ){
				spots = grp->lit ;
				for( k = grp->n_lights ; k > 0 ; k--, spots++ ){
					if( !( spots->flag & LIT_FLAG_CHARAONLY ) ) continue ;
					if( spots->flag & LIT_FLAG_DISABLE ) continue ;
					if( !( pos->vx <= spots->bound_max.vx && spots->bound_min.vx <= pos->vx &&
					       pos->vy <= spots->bound_max.vy && spots->bound_min.vy <= pos->vy &&
					       pos->vz <= spots->bound_max.vz && spots->bound_min.vz <= pos->vz ) ) continue ;

					dir.vx = pos->vx - spots->point.vx ;
					dir.vy = pos->vy - spots->point.vy ;
					dir.vz = pos->vz - spots->point.vz ;
					t = GetLightVector( &dir, spots->dir.vw * 2.0f, &dir ) ;
					if( t <= 0.0f ) continue ;

					dot = spots->dir.vx * dir.vx + spots->dir.vy * dir.vy + spots->dir.vz * dir.vz ;
					if( dot >= spots->umbra ){
						clamped = 1.0f ;
					} else if( dot < spots->penumbra ){
						continue ;
					} else {
						clamped = DG_LocalLightSafeDiv( dot - spots->penumbra,
							spots->umbra - spots->penumbra ) ;
					}

					amount = t * clamped * 1.5f * spots->point.vw ;
					if( amount > 0.0f ){
						dir.vx *= amount ; dir.vy *= amount ; dir.vz *= amount ;
						InsertLight( light, &max_lit, &dir, amount, &spots->color ) ;
					}
				}

			} else if( grp->type & LIT_TYPE_LINE ){
				lines = grp->lit ;
				for( k = grp->n_lights ; k > 0 ; k--, lines++ ){
					if( !( lines->flag & LIT_FLAG_CHARAONLY ) ) continue ;
					if( lines->flag & LIT_FLAG_DISABLE ) continue ;
					if( !( pos->vx <= lines->bound_max.vx && lines->bound_min.vx <= pos->vx &&
					       pos->vy <= lines->bound_max.vy && lines->bound_min.vy <= pos->vy &&
					       pos->vz <= lines->bound_max.vz && lines->bound_min.vz <= pos->vz ) ) continue ;

					ClosestPointOnLine( &closest, &lines->point, &lines->dir, lines->dir.vw, pos ) ;
					dir.vx = pos->vx - closest.vx ;
					dir.vy = pos->vy - closest.vy ;
					dir.vz = pos->vz - closest.vz ;
					t = GetLightVector( &dir, lines->r_range * 2.0f, &dir ) ;
					amount = t * 1.5f * lines->point.vw ;
					if( amount > 0.0f ){
						scale = amount * 1.5f ;
						dir.vx *= scale ; dir.vy *= scale ; dir.vz *= scale ;
						InsertLight( light, &max_lit, &dir, amount, &lines->color ) ;
					}
				}

			} else if( grp->type & LIT_TYPE_BLACKPOINT ){
				if( black != NULL ) continue ;
				blacks = grp->lit ;
				for( k = grp->n_lights ; k > 0 ; k--, blacks++ ){
					if( !( blacks->flag & LIT_FLAG_CHARAONLY ) ) continue ;
					if( blacks->flag & LIT_FLAG_DISABLE ) continue ;
					if( !( blacks->bound_min.vx <= pos->vx && pos->vx <= blacks->bound_max.vx &&
					       blacks->bound_min.vy <= pos->vy && pos->vy <= blacks->bound_max.vy &&
					       blacks->bound_min.vz <= pos->vz && pos->vz <= blacks->bound_max.vz ) ) continue ;
					black = blacks ;
					break ;
				}

			} else if( grp->type & LIT_TYPE_PARALLEL ){
				if( parallel != NULL ) continue ;
				parallels = grp->lit ;
				for( k = grp->n_lights ; k > 0 ; k--, parallels++ ){
					if( !( parallels->flag & LIT_FLAG_CHARAONLY ) ) continue ;
					if( parallels->flag & LIT_FLAG_DISABLE ) continue ;
					if( !( parallels->bound_min.vx <= pos->vx && pos->vx <= parallels->bound_max.vx &&
					       parallels->bound_min.vy <= pos->vy && pos->vy <= parallels->bound_max.vy &&
					       parallels->bound_min.vz <= pos->vz && pos->vz <= parallels->bound_max.vz ) ) continue ;
					parallel = parallels ;
					break ;
				}
			}
		}
	}

	if( ( flags & 2 ) == 0 && parallel != NULL ){
		light[ 0 ].m[ 0 ][ max_lit ] = parallel->dir.vx ;
		light[ 0 ].m[ 1 ][ max_lit ] = parallel->dir.vy ;
		light[ 0 ].m[ 2 ][ max_lit ] = parallel->dir.vz ;
		light[ 1 ].m[ max_lit ][ 0 ] = ( float )parallel->color.r ;
		light[ 1 ].m[ max_lit ][ 1 ] = ( float )parallel->color.g ;
		light[ 1 ].m[ max_lit ][ 2 ] = ( float )parallel->color.b ;
		light[ 1 ].m[ 3 ][ 0 ] = ( float )parallel->ambient.r ;
		light[ 1 ].m[ 3 ][ 1 ] = ( float )parallel->ambient.g ;
		light[ 1 ].m[ 3 ][ 2 ] = ( float )parallel->ambient.b ;
	}

	if( black != NULL ){
		dir.vx = pos->vx - black->point.vx ;
		dir.vy = pos->vy - black->point.vy ;
		dir.vz = pos->vz - black->point.vz ;
		t = GetLightVector( &dir, black->r_range * 2.0f, &dir ) ;
		blend = 1.0f - t ;

		for( i = 0 ; i < 4 ; i++ ){
			for( k = 0 ; k < 4 ; k++ ){
				light[ 1 ].m[ i ][ k ] *= blend ;
			}
		}
	}

	return 2 ;
}

int DG_GetLightMatrix( FVECTOR *pos, FMATRIX *light )
{
	return GetLightMatrix( pos, light, 0 ) ;
}

int DG_GetLightMatrixFix( FVECTOR *pos, FMATRIX *light )
{
	return GetLightMatrix( pos, light, 1 ) ;
}

int DG_GetShadowLight( FVECTOR *lit_pos, FVECTOR *lit_dir, float *lit_power,
		FVECTOR *pos, int fix_flag )
{
	LIT_DEF			*def ;
	LIT_GRP			*grp ;
	LIT_POINT		*points ;
	LIT_SPOT		*spots ;
	LIT_LINE		*lines ;
	FVECTOR			dir, closest ;
	float			t, dot, clamped, amount, best ;
	void			*best_item ;
	int			pass, i, k ;

	best = 0.0f ;
	best_item = NULL ;

	for( pass = fix_flag ? 0 : -1 ; pass < DG_MAX_FIXED_LIGHTS ; pass++ ){
		def = GetLightDef( pass ) ;
		if( def == NULL ) break ;

		grp = DG_LightGroups( def ) ;
		for( i = def->n_lit_group ; i > 0 ; i--, grp++ ){

			if( !( grp->bound_min.vx < pos->vx && pos->vx < grp->bound_max.vx &&
			       grp->bound_min.vy < pos->vy && pos->vy < grp->bound_max.vy &&
			       grp->bound_min.vz < pos->vz && pos->vz < grp->bound_max.vz ) ) continue ;

			if( grp->type & LIT_TYPE_POINT ){
				points = grp->lit ;
				for( k = grp->n_lights ; k > 0 ; k--, points++ ){
					if( !( points->flag & LIT_FLAG_SHADOW ) ) continue ;
					if( points->flag & LIT_FLAG_DISABLE ) continue ;

					dir.vx = pos->vx - points->point.vx ;
					dir.vy = pos->vy - points->point.vy ;
					dir.vz = pos->vz - points->point.vz ;
					if( fabsf( dir.vx ) > points->e_range || fabsf( dir.vy ) > points->e_range ||
					    fabsf( dir.vz ) > points->e_range ) continue ;

					t = GetLightVector( &dir, points->r_range * 2.0f, &dir ) ;
					amount = t * 1.5f * points->point.vw ;
					if( best <= amount ){
						*lit_pos = points->point ;
						*lit_dir = dir ;
						*lit_power = amount ;
						best = amount ;
						best_item = points ;
					}
				}

			} else if( grp->type & LIT_TYPE_SPOT ){
				spots = grp->lit ;
				for( k = grp->n_lights ; k > 0 ; k--, spots++ ){
					if( !( spots->flag & LIT_FLAG_SHADOW ) ) continue ;
					if( spots->flag & LIT_FLAG_DISABLE ) continue ;
					if( !( pos->vx <= spots->bound_max.vx && spots->bound_min.vx <= pos->vx &&
					       pos->vy <= spots->bound_max.vy && spots->bound_min.vy <= pos->vy &&
					       pos->vz <= spots->bound_max.vz && spots->bound_min.vz <= pos->vz ) ) continue ;

					dir.vx = pos->vx - spots->point.vx ;
					dir.vy = pos->vy - spots->point.vy ;
					dir.vz = pos->vz - spots->point.vz ;
					t = GetLightVector( &dir, spots->dir.vw * 2.0f, &dir ) ;
					if( t <= 0.0f ) continue ;

					dot = spots->dir.vx * dir.vx + spots->dir.vy * dir.vy + spots->dir.vz * dir.vz ;
					if( dot >= spots->umbra ){
						clamped = 1.0f ;
					} else if( dot < spots->penumbra ){
						continue ;
					} else {
						clamped = DG_LocalLightSafeDiv( dot - spots->penumbra,
							spots->umbra - spots->penumbra ) ;
					}

					amount = t * clamped * 1.5f * spots->point.vw ;
					if( best <= amount ){
						*lit_pos = spots->point ;
						*lit_dir = dir ;
						*lit_power = amount ;
						best = amount ;
						best_item = spots ;
					}
				}

			} else if( grp->type & LIT_TYPE_LINE ){
				lines = grp->lit ;
				for( k = grp->n_lights ; k > 0 ; k--, lines++ ){
					if( !( lines->flag & LIT_FLAG_SHADOW ) ) continue ;
					if( lines->flag & LIT_FLAG_DISABLE ) continue ;
					if( !( pos->vx <= lines->bound_max.vx && lines->bound_min.vx <= pos->vx &&
					       pos->vy <= lines->bound_max.vy && lines->bound_min.vy <= pos->vy &&
					       pos->vz <= lines->bound_max.vz && lines->bound_min.vz <= pos->vz ) ) continue ;

					ClosestPointOnLine( &closest, &lines->point, &lines->dir, lines->dir.vw, pos ) ;
					dir.vx = pos->vx - closest.vx ;
					dir.vy = pos->vy - closest.vy ;
					dir.vz = pos->vz - closest.vz ;
					t = GetLightVector( &dir, lines->r_range * 2.0f, &dir ) ;
					amount = t * 1.5f * lines->point.vw ;
					if( best <= amount ){
						*lit_pos = closest ;
						*lit_dir = dir ;
						*lit_power = amount ;
						best = amount ;
						best_item = lines ;
					}
				}
			}
		}
	}

	/* Nothing reads more than found-or-not out of this, and the pointer was
	   never a meaningful int. */
	return best_item != NULL ;
}

void DG_SwitchLightSphere( FVECTOR *pos, float r_range, int flag )
{
	FIXLIGHT		*lits ;
	LIT_DEF			*lit_def ;
	LIT_GRP			*lit_grp ;
	LIT_POINT		*points ;
	LIT_SPOT		*spots ;
	LIT_LINE		*lines ;
	LIT_BLACKPOINT		*blacks ;
	FVECTOR			diff ;
	u_int			old ;
	float			range2 ;
	int			check_flag ;
	int			i, n, k ;

	range2 = r_range * r_range ;
	check_flag = flag ? 0 : LIT_FLAG_DISABLE ;

	lits = DG_FixedLights ;
	for( i = DG_MAX_FIXED_LIGHTS ; i > 0 ; i--, lits++ ){
		lit_def = lits->FixedLights ;
		if( lit_def == NULL ) continue ;

		lit_grp = DG_LightGroups( lit_def ) ;
		for( n = lit_def->n_lit_group ; n > 0 ; n--, lit_grp++ ){

			if( !( pos->vx - range2 <= lit_grp->bound_max.vx && lit_grp->bound_min.vx <= pos->vx + range2 &&
			       pos->vy - range2 <= lit_grp->bound_max.vy && lit_grp->bound_min.vy <= pos->vy + range2 &&
			       pos->vz - range2 <= lit_grp->bound_max.vz && lit_grp->bound_min.vz <= pos->vz + range2 ) ) continue ;

			if( lit_grp->type & LIT_TYPE_POINT ){
				points = lit_grp->lit ;
				for( k = lit_grp->n_lights ; k > 0 ; k--, points++ ){
					if( ( points->flag & LIT_FLAG_DISABLE ) == check_flag ) continue ;
					diff.vx = points->point.vx - pos->vx ;
					diff.vy = points->point.vy - pos->vy ;
					diff.vz = points->point.vz - pos->vz ;
					if( diff.vx * diff.vx + diff.vy * diff.vy + diff.vz * diff.vz >= range2 ) continue ;

					old = points->flag ;
					points->flag = ( old & ~LIT_FLAG_DISABLE ) | check_flag ;
					if( old & LIT_FLAG_BGONLY ){
						lit_grp->type |= LIT_TYPE_CHANGE ;
						lits->flag |= FIXLIGHT_CHANGE ;
					}
				}

			} else if( lit_grp->type & LIT_TYPE_SPOT ){
				spots = lit_grp->lit ;
				for( k = lit_grp->n_lights ; k > 0 ; k--, spots++ ){
					if( ( spots->flag & LIT_FLAG_DISABLE ) == check_flag ) continue ;
					diff.vx = spots->point.vx - pos->vx ;
					diff.vy = spots->point.vy - pos->vy ;
					diff.vz = spots->point.vz - pos->vz ;
					if( diff.vx * diff.vx + diff.vy * diff.vy + diff.vz * diff.vz >= range2 ) continue ;

					old = spots->flag ;
					spots->flag = ( old & ~LIT_FLAG_DISABLE ) | check_flag ;
					if( old & LIT_FLAG_BGONLY ){
						lit_grp->type |= LIT_TYPE_CHANGE ;
						lits->flag |= FIXLIGHT_CHANGE ;
					}
				}

			} else if( lit_grp->type & LIT_TYPE_LINE ){
				lines = lit_grp->lit ;
				for( k = lit_grp->n_lights ; k > 0 ; k--, lines++ ){
					if( ( lines->flag & LIT_FLAG_DISABLE ) == check_flag ) continue ;
					diff.vx = lines->point.vx - pos->vx ;
					diff.vy = lines->point.vy - pos->vy ;
					diff.vz = lines->point.vz - pos->vz ;
					if( diff.vx * diff.vx + diff.vy * diff.vy + diff.vz * diff.vz >= range2 ) continue ;

					old = lines->flag ;
					lines->flag = ( old & ~LIT_FLAG_DISABLE ) | check_flag ;
					if( old & LIT_FLAG_BGONLY ){
						lit_grp->type |= LIT_TYPE_CHANGE ;
						lits->flag |= FIXLIGHT_CHANGE ;
					}
				}

			} else if( lit_grp->type & LIT_TYPE_BLACKPOINT ){
				blacks = lit_grp->lit ;
				for( k = lit_grp->n_lights ; k > 0 ; k--, blacks++ ){
					if( ( blacks->flag & LIT_FLAG_DISABLE ) == check_flag ) continue ;
					diff.vx = blacks->point.vx - pos->vx ;
					diff.vy = blacks->point.vy - pos->vy ;
					diff.vz = blacks->point.vz - pos->vz ;
					if( diff.vx * diff.vx + diff.vy * diff.vy + diff.vz * diff.vz >= range2 ) continue ;

					old = blacks->flag ;
					blacks->flag = ( old & ~LIT_FLAG_DISABLE ) | check_flag ;
					if( old & LIT_FLAG_BGONLY ){
						lit_grp->type |= LIT_TYPE_CHANGE ;
						lits->flag |= FIXLIGHT_CHANGE ;
					}
				}
			}
		}
	}
}

void DG_SwitchLightBound( FVECTOR *max, FVECTOR *min, int flag )
{
	FIXLIGHT		*lits ;
	LIT_DEF			*lit_def ;
	LIT_GRP			*lit_grp ;
	LIT_POINT		*points ;
	LIT_SPOT		*spots ;
	LIT_LINE		*lines ;
	LIT_BLACKPOINT		*blacks ;
	u_int			old ;
	int			check_flag ;
	int			i, n, k ;

	check_flag = flag ? 0 : LIT_FLAG_DISABLE ;

	lits = DG_FixedLights ;
	for( i = DG_MAX_FIXED_LIGHTS ; i > 0 ; i--, lits++ ){
		lit_def = lits->FixedLights ;
		if( lit_def == NULL ) continue ;
		lit_grp = DG_LightGroups( lit_def ) ;
		for( n = lit_def->n_lit_group ; n > 0 ; n--, lit_grp++ ){

			if( !( min->vx <= lit_grp->bound_max.vx && lit_grp->bound_min.vx <= max->vx &&
			       min->vy <= lit_grp->bound_max.vy && lit_grp->bound_min.vy <= max->vy &&
			       min->vz <= lit_grp->bound_max.vz && lit_grp->bound_min.vz <= max->vz ) ) continue ;

			if( lit_grp->type & LIT_TYPE_POINT ){
				points = lit_grp->lit ;
				for( k = lit_grp->n_lights ; k > 0 ; k--, points++ ){
					if( ( points->flag & LIT_FLAG_DISABLE ) == check_flag ) continue ;
					if( !( points->point.vx < max->vx && min->vx < points->point.vx &&
					       points->point.vy < max->vy && min->vy < points->point.vy &&
					       points->point.vz < max->vz && min->vz < points->point.vz ) ) continue ;

					old = points->flag ;
					points->flag = ( old & ~LIT_FLAG_DISABLE ) | check_flag ;
					if( old & LIT_FLAG_BGONLY ){
						lit_grp->type |= LIT_TYPE_CHANGE ;
						lits->flag |= FIXLIGHT_CHANGE ;
					}
				}

			} else if( lit_grp->type & LIT_TYPE_SPOT ){
				spots = lit_grp->lit ;
				for( k = lit_grp->n_lights ; k > 0 ; k--, spots++ ){
					if( ( spots->flag & LIT_FLAG_DISABLE ) == check_flag ) continue ;
					if( !( spots->point.vx < max->vx && min->vx < spots->point.vx &&
					       spots->point.vy < max->vy && min->vy < spots->point.vy &&
					       spots->point.vz < max->vz && min->vz < spots->point.vz ) ) continue ;

					old = spots->flag ;
					spots->flag = ( old & ~LIT_FLAG_DISABLE ) | check_flag ;
					if( old & LIT_FLAG_BGONLY ){
						lit_grp->type |= LIT_TYPE_CHANGE ;
						lits->flag |= FIXLIGHT_CHANGE ;
					}
				}

			} else if( lit_grp->type & LIT_TYPE_LINE ){
				lines = lit_grp->lit ;
				for( k = lit_grp->n_lights ; k > 0 ; k--, lines++ ){
					if( ( lines->flag & LIT_FLAG_DISABLE ) == check_flag ) continue ;
					if( !( lines->point.vx < max->vx && min->vx < lines->point.vx &&
					       lines->point.vy < max->vy && min->vy < lines->point.vy &&
					       lines->point.vz < max->vz && min->vz < lines->point.vz ) ) continue ;

					old = lines->flag ;
					lines->flag = ( old & ~LIT_FLAG_DISABLE ) | check_flag ;
					if( old & LIT_FLAG_BGONLY ){
						lit_grp->type |= LIT_TYPE_CHANGE ;
						lits->flag |= FIXLIGHT_CHANGE ;
					}
				}

			} else if( lit_grp->type & LIT_TYPE_BLACKPOINT ){
				blacks = lit_grp->lit ;
				for( k = lit_grp->n_lights ; k > 0 ; k--, blacks++ ){
					if( ( blacks->flag & LIT_FLAG_DISABLE ) == check_flag ) continue ;
					if( !( blacks->point.vx < max->vx && min->vx < blacks->point.vx &&
					       blacks->point.vy < max->vy && min->vy < blacks->point.vy &&
					       blacks->point.vz < max->vz && min->vz < blacks->point.vz ) ) continue ;

					old = blacks->flag ;
					blacks->flag = ( old & ~LIT_FLAG_DISABLE ) | check_flag ;
					if( old & LIT_FLAG_BGONLY ){
						lit_grp->type |= LIT_TYPE_CHANGE ;
						lits->flag |= FIXLIGHT_CHANGE ;
					}
				}
			}
		}
		lits->flag &= ~FIXLIGHT_CHANGE ;
	}
}

void DG_DestroyLightSphere( FVECTOR *pos, float r_range )
{
	DG_SwitchLightSphere( pos, r_range, 0 ) ;
}

void DG_DestroyLightBound( FVECTOR *max, FVECTOR *min )
{
	DG_SwitchLightBound( max, min, 0 ) ;
}

void DG_LightReshadeChanl( int which )
{
	FIXLIGHT		*lits ;
	LIT_DEF			*lit_def ;
	FMATRIX			light_backup[ 2 ] ;
	GS_SCENE_BUCKET	*list ;
	AN_MODEL		*model ;
	int			i, pass, n, start_flag ;

	( void )which ;
	lit_def = NULL ;
	start_flag = 0 ;
	lits = DG_FixedLights ;
	for( i = DG_MAX_FIXED_LIGHTS ; i > 0 ; i--, lits++ ){
		if( lits->FixedLights != NULL && ( lits->flag & FIXLIGHT_CHANGE ) ){
			lit_def = lits->FixedLights ;
			lits->flag &= ~FIXLIGHT_CHANGE ;
			start_flag = 1 ;
			break ;
		}
	}
	if( start_flag == 0 ) return ;

	light_backup[ 0 ] = DG_LightMatrix ;
	light_backup[ 1 ] = DG_ColorMatrix ;
	DG_ColorMatrix.m[ 3 ][ 0 ] = ( float )lit_def->ambient.r ;
	DG_ColorMatrix.m[ 3 ][ 1 ] = ( float )lit_def->ambient.g ;
	DG_ColorMatrix.m[ 3 ][ 2 ] = ( float )lit_def->ambient.b ;
	DG_LightMatrix.m[ 0 ][ 0 ] = lit_def->dir.vx ;
	DG_LightMatrix.m[ 1 ][ 0 ] = lit_def->dir.vy ;
	DG_LightMatrix.m[ 2 ][ 0 ] = lit_def->dir.vz ;
	DG_LightMatrix.m[ 3 ][ 0 ] = lit_def->dir.vw ;
	DG_ColorMatrix.m[ 0 ][ 0 ] = ( float )lit_def->color.r ;
	DG_ColorMatrix.m[ 0 ][ 1 ] = ( float )lit_def->color.g ;
	DG_ColorMatrix.m[ 0 ][ 2 ] = ( float )lit_def->color.b ;

	for( pass = 0 ; pass < 2 ; pass++ ){
		list = &CAM_DefaultScenes[0].lists[
			pass == 0 ? GS_SCENE_LIST_SKIN_1 : GS_SCENE_LIST_SKIN_0];
		if( list->count <= 0 ) continue ;

		model = (AN_MODEL *)list->head.next;
		for( n = list->count ; n > 0 ; n--, model = (AN_MODEL *)model->node.next ){
			if( ( model->createFlags & DG_FLAG_PAINT ) && ( model->createFlags & DG_FLAG_AUTOREPAINT ) &&
			    model->fix_light == lit_def ){
				DG_MakePreshadeParts( model, lit_def ) ;
			}
		}
	}

	DG_LightMatrix = light_backup[ 0 ] ;
	DG_ColorMatrix = light_backup[ 1 ] ;

	for( i = 0 ; i < lit_def->n_lit_group ; i++ ){
		DG_LightGroups( lit_def )[ i ].type &= ~LIT_TYPE_CHANGE ;
	}
}
