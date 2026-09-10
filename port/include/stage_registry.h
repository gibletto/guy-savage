#ifndef GUY_SAVAGE_STAGE_REGISTRY_H
#define GUY_SAVAGE_STAGE_REGISTRY_H

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned long long GS_NATIVE_STAGE_FUNCTION( void );

GS_NATIVE_STAGE_FUNCTION *GS_NativeStageFunction( unsigned int classId,
	unsigned int originalAddress );

#ifdef __cplusplus
}
#endif

#endif
