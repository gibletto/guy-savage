#ifndef __AN_MODEL_LOADER_H__
#define __AN_MODEL_LOADER_H__

#include "../../include/mgs_type.h"
#include "../libfs/loader_types.h"

#ifdef __cplusplus
extern "C" {
#endif

int FS_LoadModel( void *data, u_int id, int mode, u_int size ) ;
struct _AN_MODEL_RESOURCE;
struct _AN_MDC_DEF;
struct _AN_MDL_DEF;
union _AN_MODEL_DEFINITION;
struct _AN_MODEL_RESOURCE *AN_ImportModel( void const *data, u_int id, u_int size );
struct _AN_MODEL_RESOURCE *AN_GetModelResource( u_int key );
void AN_RetainModelResource( struct _AN_MODEL_RESOURCE *resource );
void AN_ReleaseModelResource( struct _AN_MODEL_RESOURCE *resource );
union _AN_MODEL_DEFINITION *AN_ModelDefinition( struct _AN_MODEL_RESOURCE *resource );
struct _AN_MDC_DEF *AN_GetMdcDefinition( u_int key );
struct _AN_MDL_DEF *AN_GetMdbDefinition( u_int key );
u_int AN_ModelResourceHandle( struct _AN_MODEL_RESOURCE const *resource );
u_int AN_ModelFormat( struct _AN_MODEL_RESOURCE const *resource );
u_int AN_ModelTextureId( struct _AN_MODEL_RESOURCE const *resource );
int AN_ModelPartCount( struct _AN_MODEL_RESOURCE const *resource );
int AN_ModelUnitCount( struct _AN_MODEL_RESOURCE const *resource );
FVECTOR const *AN_ModelBoundsMinimum( struct _AN_MODEL_RESOURCE const *resource );
FVECTOR const *AN_ModelBoundsMaximum( struct _AN_MODEL_RESOURCE const *resource );
int AN_LoadModelResource( void const *data, u_int id, int mode, u_int size,
	FS_RESOURCE_OWNER *owner );

#ifdef __cplusplus
}
#endif

#endif
