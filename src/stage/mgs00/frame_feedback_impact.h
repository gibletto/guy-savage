#ifndef __MGS00_FRAME_FEEDBACK_IMPACT_H__
#define __MGS00_FRAME_FEEDBACK_IMPACT_H__

#include "mgs_type.h"

void MGS00_NewAttachImpact( u_int modelId, FVECTOR *position,
	FVECTOR *velocity, int life ) ;
void MGS00_NewDebrisScatter( float speed, float speedScale,
	float angleDegrees, float gravity, float damping, FVECTOR const *position,
	FVECTOR const *direction, FVECTOR const *scaleBase,
	FVECTOR const *scaleRange, u_int colorBase, u_int colorRange,
	int life, int initialLife, u_int modelId, u_int flags, int count ) ;

#endif
