#ifndef __MGS00_WAVING_CLOTH_H__
#define __MGS00_WAVING_CLOTH_H__

#include "character_common.h"
#include "cloth_presets.h"

/* A cloth actor: a strip of vertices pinned to a model's joints, pulled by
   gravity and wind and pushed back out of the body it hangs on. */

typedef struct _MGS00_WAVING_CLOTH_MODEL_PARAM {
	 	float	springU ;
	 	float	pa ;
	 	float	inverseSpringU ;
	 	float	recoverU ;
	 	float	k ;
	 	int	gravity ;
	 	float	xlimit ;
} MGS00_WAVING_CLOTH_MODEL_PARAM ;

typedef struct _MGS00_WAVING_CLOTH_WORK {
	 	AN_MODEL	*model ;
	 	u_char		reserved004[ 0x0c ] ;
	 	FMATRIX		light[ 2 ] ;
	 	FVECTOR		targetPosition ;
	 	FMATRIX		rotationMatrix ;
	 	FMATRIX		*attachment[ 16 ] ;
	 	AN_MODEL	*target ;
	 	int		targetJoint[ 16 ] ;
	 	int		simulationPasses ;
	 	int		modelMatrixCount ;
	 	int		simulationVertexCount ;
	 	FVECTOR		*simulationBuffer ;
	 	FVECTOR		*position ;
	 	FVECTOR		*velocity ;
	 	FVECTOR		*delta ;
	 	FMATRIX		*baseMatrix ;
	 	FVECTOR		*skeletonTranslation ;
	 	int		*parentIndex ;
	 	int		*jointRemap ;
	 	MGS00_WAVING_CLOTH_MODEL_PARAM modelParam ;
	 	float		ovalParameter ;
	 	float		collisionScale ;
	 	float		collisionOffset ;
	 	int		collisionJointCount ;
	 	u_char		collisionJoint[ 0x20 ] ;
	 	int		forceDisplay ;
	 	int		visible ;
	int		lightingMode ;
	AN_MDC_DEF const	*boundModel ;
	 	u_int		simulationFlags ;
	 	int		simulationMode ;
	 	float		gravityOverride ;
	 	int		gravityHoldTime ;
	 	int		gravityFadeTime ;
	 	FMATRIX		mappedLocal[ 16 ] ;
	 	FMATRIX		mappedWorld[ 16 ] ;
	 	int		mappingCount ;
	MGS00_CLOTH_JOINT_MAPPING const *mapping ;
	MGS00_CLOTH_VERTEX_SCALE const *vertexYScale ;
	 	u_int		reserveda0c ;
		u_int		messageId ;
	 	int		sampleIndex ;
	 	u_char		reserveda18[ 8 ] ;
	 	int		firstUpdate ;
	 	u_int		modelResourceId ;
	 	u_long		oozeBloodHandle ;
	 	AN_MODEL	*copyTarget ;
	 	int		copyTargetJoint ;
	 	u_char		reserveda38[ 8 ] ;
} MGS00_WAVING_CLOTH_WORK ;

typedef struct _MGS00_WAVING_CLOTH {
	 	ACT_NODE			actor ;
	 	MGS00_WAVING_CLOTH_WORK	work ;
} MGS00_WAVING_CLOTH ;

extern ACT_VTABLE const		MGS00_WavingClothMethodTable ;

long MGS00_WavingClothSignal( void *actor, int signal, ACT_SIGNAL_VALUE value ) ;
void *MGS00_WavingClothScratchAllocLow( int size ) ;
void MGS00_WavingClothScratchFreeLow( void *memory ) ;
void MGS00_WavingClothUpdate( MGS00_WAVING_CLOTH *cloth ) ;
void MGS00_WavingClothDestruct( MGS00_WAVING_CLOTH *cloth,
	u_long flags ) ;
MGS00_WAVING_CLOTH_WORK *MGS00_WavingClothGetWork( u_long handle ) ;
u_long MGS00_WavingClothCreate( float ovalParameter, u_int messageId,
	u_int modelResourceId, int sampleIndex, AN_MODEL *target,
	int targetJoint, FVECTOR const *position, SVECTOR const *rotation,
	int reserved0, int reserved1, int forceDisplay, int lightingMode,
	u_int boundModelId ) ;

int MGS00_WavingClothInitObject( MGS00_WAVING_CLOTH_WORK *work,
	u_int modelResourceId, int flags ) ;
void MGS00_WavingClothUpdateMappedMatrices( MGS00_WAVING_CLOTH_WORK *work ) ;
void MGS00_WavingClothInitSimulation( MGS00_WAVING_CLOTH_WORK *work ) ;
void MGS00_WavingClothMoveWithObject( MGS00_WAVING_CLOTH_WORK *work ) ;
void MGS00_WavingClothCopyTargetMatrices( MGS00_WAVING_CLOTH *cloth ) ;
void MGS00_WavingClothExit( MGS00_WAVING_CLOTH_WORK *work ) ;

#endif
