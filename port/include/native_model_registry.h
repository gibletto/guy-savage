#ifndef GUY_SAVAGE_NATIVE_MODEL_REGISTRY_H
#define GUY_SAVAGE_NATIVE_MODEL_REGISTRY_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct GS_NATIVE_MODEL_MESH_INFO {
	unsigned int handle;
	unsigned int data_size;
	unsigned int content_hash;
	void const *data;
} GS_NATIVE_MODEL_MESH_INFO;

void GS_NativeModelMeshReset( void );
unsigned int GS_NativeModelMeshRegister( void const *source,
	unsigned int data_size );
int GS_NativeModelMeshGet( unsigned int handle,
	GS_NATIVE_MODEL_MESH_INFO *destination );

#ifdef __cplusplus
}
#endif

#endif
