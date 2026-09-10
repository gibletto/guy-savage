#ifndef __MGS00_FRAME_FEEDBACK_ARC_H__
#define __MGS00_FRAME_FEEDBACK_ARC_H__

#include "mgs_type.h"

u_long MGS00_NewJointArc( FMATRIX *matrix, FVECTOR *first,
	FVECTOR *second ) ;
void MGS00_JointArcSetControlFlag( u_long handle ) ;
void MGS00_JointArcRequestFadeOut( u_long handle ) ;

#endif
