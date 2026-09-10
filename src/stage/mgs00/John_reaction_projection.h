#ifndef __MGS00_JOHN_REACTION_PROJECTION_H__
#define __MGS00_JOHN_REACTION_PROJECTION_H__

#include "John.h"
#include "../../system/libdg/libdg.h"

#define MGS00_PROJECTION_JOINT_LIMIT	32
#define MGS00_PROJECTION_VERTEX_LIMIT	1024

/* allocate=0 borrows vertices until the next call; allocate=1 returns owned data. */
FVECTOR *MGS00_CreateJohnReactionProjectionData( AN_MODEL *model,
	u_int modelId, int counts[ MGS00_PROJECTION_JOINT_LIMIT ], int allocate ) ;
void MGS00_JohnReleaseReactionProjectionData( FVECTOR *data ) ;

u_long MGS00_NewJohnReactionProjection( AN_MODEL *model, u_int modelId,
	FVECTOR *projectionData, int const counts[ MGS00_PROJECTION_JOINT_LIMIT ],
	u_int textureCode, u_int color ) ;

#endif
