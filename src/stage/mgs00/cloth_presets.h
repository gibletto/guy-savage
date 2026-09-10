#ifndef __MGS00_CLOTH_PRESETS_H__
#define __MGS00_CLOTH_PRESETS_H__

#include "../../include/mgs_type.h"

#define MGS00_CLOTH_PRESET_COUNT 28
#define MGS00_CLOTH_ATTACHMENT_COUNT 20
#define MGS00_CLOTH_LIGHTING_COUNT 16

typedef struct _MGS00_CLOTH_PRESET {
	float pa ;
	float springU ;
	float recoverU ;
	float xlimit ;
	float k ;
	int gravity ;
	float collisionScale ;
	float collisionOffset ;
} MGS00_CLOTH_PRESET ;

typedef struct _MGS00_CLOTH_JOINT_MAPPING {
	u_char sourceJoint ;
	u_char targetJoint ;
} MGS00_CLOTH_JOINT_MAPPING ;

typedef struct _MGS00_CLOTH_VERTEX_SCALE {
	int vertex ;
	float scale ;
} MGS00_CLOTH_VERTEX_SCALE ;

typedef struct _MGS00_CLOTH_ATTACHMENT {
	int collisionJointCount ;
	u_char const *collisionJoints ;
	int mappingCount ;
	MGS00_CLOTH_JOINT_MAPPING const *mapping ;
	MGS00_CLOTH_VERTEX_SCALE const *vertexYScale ;
} MGS00_CLOTH_ATTACHMENT ;

typedef struct _MGS00_CLOTH_LIGHT_ADJUSTMENT {
	float ambient ;
	float diffuse ;
} MGS00_CLOTH_LIGHT_ADJUSTMENT ;

#ifdef __cplusplus
extern "C" {
#endif

extern FMATRIX const MGS00_ClothIdentity ;
MGS00_CLOTH_PRESET const *MGS00_ClothPreset( int index ) ;
MGS00_CLOTH_ATTACHMENT const *MGS00_ClothAttachment( int index ) ;
MGS00_CLOTH_LIGHT_ADJUSTMENT const *MGS00_ClothLightAdjustment( int index ) ;

#ifdef __cplusplus
}
#endif

#endif
