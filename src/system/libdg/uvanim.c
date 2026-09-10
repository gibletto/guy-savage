#include "libdg.h"

static void ApplyModelUv( AN_PACKED_VECTOR *vertex, u_int flags,
	AN_MODEL_TEXTURE const textures[ 3 ] )
{
	DG_TEX const *texture ;
	AN_PACKED_VECTOR *uv ;
	int i ;

	for( i = 0 ; i < 3 ; i++ ){
		if( ( flags & ( AN_UVANIM_APPLY_0 << i ) ) == 0 ) continue ;
		texture = textures[ i ].texture ;
		uv = &vertex[ 2 + i ] ;
		uv->x = ( short )( int )( ( float )uv->x * texture->u_scale +
			texture->u_offset * AN_UVANIM_FIXED_SCALE ) ;
		uv->y = ( short )( int )( ( float )uv->y * texture->v_scale +
			texture->v_offset * AN_UVANIM_FIXED_SCALE ) ;
	}
}

static void ApplyMeshTextures( AN_MESH_PACKET *packets, int count )
{
	u_char *vertex ;
	int i, j ;

	for( i = 0 ; i < count ; i++ ){
		vertex = packets[ i ].stream ;
		for( j = 0 ; j < packets[ i ].vertexCount ; j++ ){
			ApplyModelUv( ( AN_PACKED_VECTOR * )vertex,
				packets[ i ].flags, packets[ i ].textures ) ;
			vertex += packets[ i ].stride * sizeof( AN_PACKED_VECTOR ) ;
		}
	}
}

static void ApplySkinTextures( AN_SKIN_PACKET *packets, int count )
{
	AN_SKIN_VERTEX *vertex ;
	int i, j ;

	for( i = 0 ; i < count ; i++ ){
		vertex = ( AN_SKIN_VERTEX * )packets[ i ].stream ;
		for( j = 0 ; j < packets[ i ].vertexCount ; j++ ){
			ApplyModelUv( &vertex[ j ].position,
				packets[ i ].flags, packets[ i ].textures ) ;
		}
	}
}

void TEX_ApplyMdcTextures( AN_MDC_DEF *model )
{
	AN_MDC_UNIT_SRC *unit ;
	int i ;

	for( i = 0 ; i < model->n_units ; i++ ){
		unit = &model->unitSrc[ i ] ;
		if( ( unit->mdlFlags & 15U ) == 0 ) ApplyMeshTextures( unit->meshPackets, unit->n_packs ) ;
		else if( ( unit->mdlFlags & 15U ) == 1 ) ApplySkinTextures( unit->skinPackets, unit->n_packs ) ;
	}
}

void TEX_ApplyMdbTextures( AN_MDL_DEF *model )
{
	int i ;
	for( i = 0 ; i < model->n_models ; i++ ){
		ApplyMeshTextures( model->models[ i ].meshPackets, model->models[ i ].n_packs ) ;
	}
}
