#include "mgs_type.h"
#include "libdg.h"
#include "libgv.h"

static __attribute__(( noinline, noclone, noipa )) u_int *NoShadeRGB( AN_MODEL_UNIT *unit, u_int *colors,
		u_int flatColor )
{
	AN_MESH_PACKET	*pack ;
	u_int		*source ;
	int			count ;
	int			words ;

	count = unit->n_packs ;
	pack = unit->meshPackets ;
	while( count > 0 ){
		words = ( pack->vertexCount + 3 ) & 0xfffc ;
		if( pack->flags & DG_MDLPACK_PRELIT ){
			source = pack->colors ;
			while( words > 0 ){
				colors[ 0 ] = source[ 0 ] ;
				colors[ 1 ] = source[ 1 ] ;
				colors[ 2 ] = source[ 2 ] ;
				colors[ 3 ] = source[ 3 ] ;
				source += 4 ;
				colors += 4 ;
				words -= 4 ;
			}
		}else{
			while( words > 0 ){
				colors[ 0 ] = flatColor ;
				colors[ 1 ] = flatColor ;
				colors[ 2 ] = flatColor ;
				colors[ 3 ] = flatColor ;
				colors += 4 ;
				words -= 4 ;
			}
		}
		pack++ ;
		count-- ;
	}
	return colors ;
}

int AN_FillPreshadeColor( AN_MODEL *model, u_int color )
{
	AN_MODEL_UNIT	*unit ;
	u_int			*colors ;
	int				count ;

	if( ( model->createFlags & AN_MODEL_F_COLORCACHE ) == 0 ||
		( model->createFlags & AN_MODEL_F_SINGLEPART ) == 0 ){
		return -1 ;
	}

	colors = model->rgb_buff ;
	if( colors == NULL ){
		DBG_Printf( "no shade ..\n" ) ;
		return -1 ;
	}

	count = model->n_units ;
	unit = model->units ;
	if( count > 0 ){
		unit->colorStart = colors ;
		do {
			unit->activeColors = colors ;
			colors = NoShadeRGB( unit, colors, color ) ;
			unit++ ;
			count-- ;
			if( count > 0 ){
				unit->colorStart = colors ;
			}
		} while( count > 0 ) ;
	}

	return 0 ;
}

int AN_FillDefaultPreshade( AN_MODEL *model )
{
	return AN_FillPreshadeColor( model, 0x80808080 ) ;
}
