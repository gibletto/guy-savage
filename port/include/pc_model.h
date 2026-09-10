#ifndef GS_PC_MODEL_H
#define GS_PC_MODEL_H

#include "mgs_type.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GS_PC_MODEL_MAGIC_MDC  0x2043444dU
#define GS_PC_MODEL_MAGIC_MDCL 0x6c43444dU
#define GS_PC_MODEL_MAGIC_MDB  0x2042444dU

typedef struct _GS_PC_MODEL_RESOURCE_DESC {
	u_int handle ;
	u_int id ;
	u_int magic ;
	u_int size ;
	int matrix_count ;
	int part_count ;
	int unit_count ;
	u_int primary_texture_id ;
	int mesh_count ;
	int vertex_count ;
	int triangle_count ;
	u_long64 generation ;
} GS_PC_MODEL_RESOURCE_DESC ;

void GS_PC_ResetModelResources( void ) ;
int GS_PC_RegisterModelResource( void const *data, u_int id, u_int size ) ;
int GS_PC_GetModelResourceCount( void ) ;
u_long64 GS_PC_GetModelGeneration( void ) ;
u_int GS_PC_FindModelResourceHandle( u_int id ) ;
u_int GS_PC_FindModelResourceHandleByData( void const *data ) ;
u_int GS_PC_CheckModelResourceHandle( u_int handle, u_long64 generation );
u_int GS_PC_GetModelResourceIdentity( void const *data, u_long64 *generation );
int GS_PC_CopyModelResourceDescriptor( int index,
	GS_PC_MODEL_RESOURCE_DESC *descriptor ) ;
int GS_PC_CopyModelResourceBytes( u_int handle, u_int offset,
	void *output, u_int size ) ;
int GS_PC_SampleModelFloor( u_int handle, float x, float z,
	float maximum_y, float *height ) ;

#ifdef __cplusplus
}
#endif

#endif
