#ifndef __MGS00_FOOTSTAMP_SOURCE_H__
#define __MGS00_FOOTSTAMP_SOURCE_H__

#include "../../include/mgs_type.h"

u_long MGS00_NewFootstampSource( void ) ;
void MGS00_ResetFootstampSourceData( void ) ;

void MGS00_QueueFootstampBasis( FVECTOR const *center,
	FVECTOR const *axis, void *surface ) ;
void MGS00_QueueFootstampQuad( FVECTOR const corners[ 4 ],
	void *surface ) ;

#endif
