#ifndef __MGS00_IK_SYSTEM_H__
#define __MGS00_IK_SYSTEM_H__

#include "../../include/mgs_type.h"

typedef struct _AN_MODEL AN_MODEL ;

#define MGS00_IK_MAX_JOINTS 31

typedef struct _MGS00_IK_JOINT {
	FVECTOR	rotate ;
	FVECTOR	maximum ;
	FVECTOR	minimum ;
	FVECTOR	translation ;
	int	modelJoint ;
	float	weight ;
	int	reserved48[ 2 ] ;
} MGS00_IK_JOINT ;

typedef struct _MGS00_IK_CONTROL {
	int		flags ;
	int		jointCount ;
	int		loopCount ;
	AN_MODEL	*model ;
	FVECTOR		targetPosition ;
	FMATRIX		baseWorld ;
	MGS00_IK_JOINT	joints[ 1 ] ;
} MGS00_IK_CONTROL ;

#ifdef __cplusplus
extern "C" {
#endif

MGS00_IK_CONTROL *MGS00_MakeIKControl( int flags, int jointCount,
	AN_MODEL *model ) ;
void MGS00_FreeIKControl( MGS00_IK_CONTROL *control ) ;
void MGS00_ConfigIKJointModel( MGS00_IK_CONTROL *control,
	int joint, int modelJoint ) ;
void MGS00_ConfigIKJointLimits( MGS00_IK_CONTROL *control,
	int joint, FVECTOR const *maximum, FVECTOR const *minimum ) ;
void MGS00_ConfigIKJointLimitX( float maximum, float minimum,
	MGS00_IK_CONTROL *control, int joint ) ;
void MGS00_ConfigIKJointLimitY( float maximum, float minimum,
	MGS00_IK_CONTROL *control, int joint ) ;
void MGS00_ConfigIKJointLimitZ( float maximum, float minimum,
	MGS00_IK_CONTROL *control, int joint ) ;
void MGS00_CalculateInverseKinematics( MGS00_IK_CONTROL *control ) ;

#ifdef __cplusplus
}
#endif

#endif
