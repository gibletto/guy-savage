#ifndef __MGS00_FRAME_FEEDBACK_JOINT_H__
#define __MGS00_FRAME_FEEDBACK_JOINT_H__

#include "mgs_type.h"

void MGS00_JointBurstClearFirstControlX( u_long handle ) ;

u_long MGS00_NewJointBurst( float scale, FVECTOR *position,
	FVECTOR *direction, int withWave ) ;
u_long MGS00_NewBurstWave( float radiusMin, float radiusRange,
	float tangentRange, float damping, FVECTOR const *position,
	FVECTOR const *direction, int count, int life, int delay ) ;
u_long MGS00_NewFixedBurstWave( float scale, FVECTOR const *position,
	FVECTOR const *direction, int delay ) ;

#endif
