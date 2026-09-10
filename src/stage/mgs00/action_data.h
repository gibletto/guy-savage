#ifndef MGS00_ACTION_DATA_H
#define MGS00_ACTION_DATA_H

#include "../../include/mgs_type.h"

typedef struct _MGS00_PLAYER_ACTION_DATA {
	float	initialVerticalSpeed ;
	float	maximumVerticalSpeed ;
	float	verticalSpeedStep ;
	float	inputScale ;
} MGS00_PLAYER_ACTION_DATA ;

typedef struct _MGS00_BASE_ACTION_DATA {
	float	directionScale ;
	float	verticalSpeed ;
	float	duration ;
} MGS00_BASE_ACTION_DATA ;

typedef struct _MGS00_BLADE_ACTION_DATA {
	float	attackStart ;
	float	queueTime ;
	float	lockTime ;
	float	normalScale ;
	float	attackRadius ;
	float	reserved14 ;
	float	weapon ;
	float	attackAttributes ;
	float	attackSubAttributes ;
	float	attackFlags ;
} MGS00_BLADE_ACTION_DATA ;

typedef struct _MGS00_ALT_ACTION_DATA {
	float	attackStart ;
	float	queueTime ;
	float	lockTime ;
	float	normalScale ;
	float	attackRadius ;
	float	directionScale ;
	u_int	attackFlags ;
	float	attackAttributes ;
	float	ignoredAttackAttributes ;
} MGS00_ALT_ACTION_DATA ;

typedef union _MGS00_ACTION_DATA {
	MGS00_PLAYER_ACTION_DATA jump ;
	MGS00_BASE_ACTION_DATA base ;
	MGS00_BLADE_ACTION_DATA blade ;
	MGS00_ALT_ACTION_DATA alternate ;
	float motionBlend ;
} MGS00_ACTION_DATA ;

#endif
