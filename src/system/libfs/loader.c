#include "libfs.h"
#include <string.h>
#include "loader_types.h"

#define FS_LOADER_MAX 32
#define FS_PENDING_MAX 128
#define FS_LOAD_PENDING 0x80000000U

typedef struct _FS_LOADER_ENTRY {
	u_char ext ;
	u_char flags ;
	FS_LOADER_FUNC load ;
	FS_OWNED_LOADER_FUNC import;
	FS_RESOURCE_SELECT select;
} FS_LOADER_ENTRY ;

typedef struct _FS_PENDING_ENTRY {
	u_int key ;
	FS_RESOURCE resource ;
	FS_RESOURCE_OWNER owner;
	FS_RESOURCE_SELECT select;
} FS_PENDING_ENTRY ;

static struct {
	u_int loader_count ;
	FS_LOADER_ENTRY *last_loader ;
	FS_LOADER_ENTRY loaders[ FS_LOADER_MAX ] ;
	u_int pending_count ;
	FS_PENDING_ENTRY pending[ FS_PENDING_MAX ] ;
} loader_registry ;

void FS_InitLoaders( void )
{
	FS_PendingListClear();
	memset( &loader_registry, 0, sizeof( loader_registry ) ) ;
	loader_registry.last_loader = loader_registry.loaders ;
}

void FS_PendingListClear( void )
{
	FS_RESOURCE_OWNER owners[FS_PENDING_MAX];
	u_int count = loader_registry.pending_count;
	u_int i;
	for( i = 0; i < count; ++i ){
		owners[i] = loader_registry.pending[i].owner;
		loader_registry.pending[i].owner = (FS_RESOURCE_OWNER){ 0 };
	}
	loader_registry.pending_count = 0 ;
	for( i = 0; i < count; ++i ){
		if( owners[i].release != NULL ) owners[i].release( owners[i].data );
	}
}

void FS_RegisterOwnedLoader( u_int extCode, FS_OWNED_LOADER_FUNC loaderFn )
{
	FS_RegisterSelectingOwnedLoader( extCode, loaderFn, NULL );
}

void FS_RegisterSelectingOwnedLoader( u_int extCode, FS_OWNED_LOADER_FUNC loaderFn,
	FS_RESOURCE_SELECT select )
{
	FS_LOADER_ENTRY *entry;
	if( loader_registry.loader_count >= FS_LOADER_MAX || loaderFn == NULL ) return;
	entry = &loader_registry.loaders[loader_registry.loader_count++];
	entry->ext = (u_char)extCode;
	entry->import = loaderFn;
	entry->select = select;
}

void FS_RegisterLoader( u_int extCode, FS_LOADER_FUNC loaderFn, int flags )
{
	FS_LOADER_ENTRY *entry ;

	DBG_Printf( "LoaderSet %02X", extCode ) ;
	if( loader_registry.loader_count >= FS_LOADER_MAX || loaderFn == NULL ){
		DBG_Printf( "Invalid loader registration %02X\n", extCode ) ;
		return ;
	}
	entry = &loader_registry.loaders[ loader_registry.loader_count++ ] ;
	entry->flags = ( u_char )( ( u_int )flags >> 31 ) ;
	entry->ext = ( u_char )extCode ;
	entry->load = loaderFn ;
}

static FS_LOADER_ENTRY *find_loader( u_int id )
{
	u_int ext = id >> 24 ;
	FS_LOADER_ENTRY *entry = loader_registry.last_loader ;
	u_int i ;

	if( entry != NULL && (entry->ext == ext ||
		(entry->import != NULL && entry->ext == (ext & 0x7fU))) ){
		return entry ;
	}
	for( i = 0 ; i < FS_LOADER_MAX ; i++ ){
		entry = &loader_registry.loaders[ i ] ;
		if( entry->ext == ext || (entry->import != NULL && entry->ext == (ext & 0x7fU)) ){
			loader_registry.last_loader = entry ;
			return entry ;
		}
	}
	return NULL ;
}

int FS_DispatchLoad( void *data, u_int id, int mode, u_int size )
{
	FS_LOADER_ENTRY *entry = find_loader( id ) ;
	FS_RESOURCE_OWNER owner = { 0 };
	int result = 1 ;

	if( entry != NULL && entry->import != NULL ){
		u_int i;
		if( mode == 3 || (id & FS_LOAD_PENDING) != 0 ){
			for( i = 0; i < loader_registry.pending_count; ++i ){
				FS_PENDING_ENTRY const *pending = &loader_registry.pending[i];
				if( pending->key == (id & ~FS_LOAD_PENDING) && pending->resource.data == data &&
					pending->resource.size == size && pending->owner.data != NULL ){
					owner = pending->owner;
					owner.retain( owner.data );
					break;
				}
			}
		}
		if( owner.data == NULL ) result = entry->import( data, id, mode, size, &owner );
		if( !FS_ResourceOwnerValid( owner ) ){
			if( owner.data != NULL && owner.release != NULL ) owner.release( owner.data );
			return -1;
		}
	}else if( entry != NULL && entry->load != NULL &&
		( mode != 3 || ( entry->flags & 1 ) != 0 ) ){
		result = entry->load( data, id, mode, size ) ;
	}
	if( result == 1 && mode != 0 ){
		u_int key = id | ( mode == 1 ? 0 : FS_LOAD_PENDING ) ;
		if( ( id & FS_LOAD_PENDING ) != 0 &&
			loader_registry.pending_count == FS_PENDING_MAX ){
			result = -1;
			goto done;
		}
		if( FS_RegisterOwnedResource( key, data, size, owner ) < 0 ){
			result = -1;
			goto done;
		}
		if( id & FS_LOAD_PENDING ){
			FS_PENDING_ENTRY *pending =
				&loader_registry.pending[ loader_registry.pending_count++ ] ;
			pending->key = id & ~FS_LOAD_PENDING ;
			pending->resource = ( FS_RESOURCE ){ data, size } ;
			pending->owner = owner;
			pending->select = entry != NULL ? entry->select : NULL;
			if( owner.data != NULL ) owner.retain( owner.data );
		}
	}
done:
	if( result == 1 && owner.data != NULL && entry != NULL && entry->select != NULL ){
		entry->select( owner.data );
	}
	if( owner.release != NULL ) owner.release( owner.data );
	return result ;
}

int FS_RetryPendingLoads( void )
{
	u_int i ;

	for( i = 0 ; i < loader_registry.pending_count ; i++ ){
		FS_PENDING_ENTRY const *pending = &loader_registry.pending[ i ] ;
		if( FS_RegisterOwnedResource( pending->key | FS_LOAD_PENDING,
			pending->resource.data, pending->resource.size, pending->owner ) < 0 ){
			return -1 ;
		}
		if( pending->owner.data != NULL && pending->select != NULL ){
			pending->select( pending->owner.data );
		}
	}
	return 0 ;
}
