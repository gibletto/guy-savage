#ifndef MGS00_MOTION_WORKSPACE_H
#define MGS00_MOTION_WORKSPACE_H

#include "../../include/mgs_type.h"
#include "../../system/libmt/exchange_types.h"

#define MGS00_MOTION_MAX_JOINTS 128
#define MGS00_MOTION_MAX_LAYERS 64
#define MGS00_MOTION_MAX_EVENTS 32

typedef struct _MGS00_MOTION_EVENT {
	u_int code ;
	short maskBit ;
	short tableId ;
	short layer ;
	short time ;
	u_int reserved0c ;
} MGS00_MOTION_EVENT ;

typedef struct _MGS00_MOTION_POSE_WORK {
	FVECTOR root ;
	FVECTOR rotations[ MGS00_MOTION_MAX_JOINTS ] ;
	FVECTOR translations[ MGS00_MOTION_MAX_JOINTS ] ;
} MGS00_MOTION_POSE_WORK ;

typedef struct _MGS00_MOTION_SEQUENCE_WORK {
	int count ;
	MT_EXCHANGE_SOUND sound ;
	u_long64 masks[ MGS00_MOTION_MAX_LAYERS ] ;
	MGS00_MOTION_EVENT events[ MGS00_MOTION_MAX_EVENTS ] ;
} MGS00_MOTION_SEQUENCE_WORK ;

typedef struct _MGS00_MOTION_WORKSPACE {
	union {
		MGS00_MOTION_POSE_WORK pose ;
		MGS00_MOTION_SEQUENCE_WORK sequence ;
	} phase ;
	FVECTOR translation ;
	FMATRIX rootMatrix ;
	FMATRIX matrices[ MGS00_MOTION_MAX_JOINTS ] ;
	FVECTOR slerpResult ;
} MGS00_MOTION_WORKSPACE ;

#ifdef __cplusplus
extern "C" {
#endif
extern MGS00_MOTION_WORKSPACE MGS00_MotionWorkspace ;
#ifdef __cplusplus
}
#endif

#endif
