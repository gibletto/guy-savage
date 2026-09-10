#ifndef __MGS00_MODEL_BINDING_H__
#define __MGS00_MODEL_BINDING_H__

#include "../../system/libdg/libdg.h"
#include <limits.h>

static inline int MGS00_ModelPacketVertexCount( AN_MODEL_UNIT const *unit,
	int packet )
{
	if( ( unit->mdlFlags & 15 ) == 0 )
		return unit->meshPackets[ packet ].vertexCount ;
	if( ( unit->mdlFlags & 15 ) == 1 )
		return unit->skinPackets[ packet ].vertexCount ;
	return -1 ;
}

static inline int MGS00_ModelCvdMapValid( AN_MODEL const *model,
	AN_CVD const *definition )
{
	AN_CVD_MAP const *map ;
	AN_MODEL_UNIT const *unit ;
	int i, j ;

	if( model == NULL || definition == NULL || model->units == NULL ||
	    model->n_units < 0 || definition->mapCount != model->n_units ||
	    definition->mapCount < 0 || definition->modelCount <= 0 ||
	    definition->maps == NULL || definition->models == NULL ||
	    model->parts == NULL ) return 0 ;
	for( i = 0 ; i < definition->mapCount ; i++ ){
		map = &definition->maps[ i ] ;
		unit = &model->units[ i ] ;
		if( unit->matchedPart < 0 || unit->matchedPart >= model->n_parts ||
		    map->modelId != model->parts[ unit->matchedPart ].jointId ) return 0 ;
		if( unit->n_packs < 0 || map->packetCount != unit->n_packs ||
		    ( unit->n_packs != 0 &&
		      ( unit->packs == NULL || map->packets == NULL ) ) ) return 0 ;
		for( j = 0 ; j < map->packetCount ; j++ ){
			if( map->packets[ j ].indexCount !=
			    MGS00_ModelPacketVertexCount( unit, j ) ) return 0 ;
		}
	}
	return 1 ;
}

#endif
