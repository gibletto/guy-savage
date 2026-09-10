#ifndef __FS_LOADER_TYPES_H__
#define __FS_LOADER_TYPES_H__

#include "../../include/mgs_type.h"

typedef struct _FS_RESOURCE {
	void *data ;
	u_int size ;
} FS_RESOURCE ;

typedef int ( *FS_LOADER_FUNC )( void *data, u_int id, int mode, u_int size ) ;
typedef void ( *FS_RESOURCE_RELEASE )( void *attachment ) ;
typedef void ( *FS_RESOURCE_RETAIN )( void *attachment ) ;
typedef void ( *FS_RESOURCE_SELECT )( void *attachment ) ;
typedef struct _FS_RESOURCE_OWNER {
	void *data;
	FS_RESOURCE_RETAIN retain;
	FS_RESOURCE_RELEASE release;
} FS_RESOURCE_OWNER;
static inline int FS_ResourceOwnerValid( FS_RESOURCE_OWNER owner )
{
	return owner.data == NULL ? owner.retain == NULL && owner.release == NULL :
		owner.retain != NULL && owner.release != NULL;
}
typedef int ( *FS_OWNED_LOADER_FUNC )( void const *data, u_int id, int mode,
	u_int size, FS_RESOURCE_OWNER *owner );

void FS_InitLoaders( void ) ;
void FS_LoaderTableInit( void ) ;
void FS_LoaderTableShutdown( void ) ;
FS_RESOURCE FS_GetResource( u_int key ) ;
void *FS_GetResourceAttachment( u_int key ) ;
int FS_SetResourceAttachment( u_int key, void const *source, void *attachment,
	FS_RESOURCE_RELEASE release ) ;
int FS_RegisterResource( u_int key, void *data, u_int size ) ;
int FS_RegisterOwnedResource( u_int key, void *data, u_int size, FS_RESOURCE_OWNER owner );
void FS_RegisterOwnedLoader( u_int extCode, FS_OWNED_LOADER_FUNC loaderFn );
void FS_RegisterSelectingOwnedLoader( u_int extCode, FS_OWNED_LOADER_FUNC loaderFn,
	FS_RESOURCE_SELECT select );
int FS_ClearLoadResult( u_int key ) ;
void FS_RemoveEntry( u_int key ) ;
void FS_RegisterLoader( u_int extCode, FS_LOADER_FUNC loaderFn, int flags ) ;
int FS_DispatchLoad( void *data, u_int id, int mode, u_int size ) ;
void FS_PendingListClear( void ) ;
int FS_RetryPendingLoads( void ) ;

#endif
