#include "mgs_type.h"
#include "game.h"
#include "../system/libgcl/libgcl.h"
#include "resource.h"
#include <limits.h>

#define GM_MAX_RESOURCES	16

typedef struct _GM_RESIDENT_RESOURCE {
	short	ref_id ;
	short	res_id ;
} GM_RESIDENT_RESOURCE ;

static GM_RESIDENT_RESOURCE GM_ResourceTable[ GM_MAX_RESOURCES ] ;
static GCL_STRING_RESOURCE *GM_ResourceInfo ;
static int GM_ResourceCount ;

typedef char GM_RESIDENT_RESOURCE_size_check[
	sizeof( GM_RESIDENT_RESOURCE ) == 4 &&
	offsetof( GM_RESIDENT_RESOURCE, res_id ) == 2 ? 1 : -1 ] ;

void GM_InitResource( void )
{
	GM_ResourceCount = 0 ;
}

void GM_SetResourceInfo( GCL_STRING_RESOURCE *res )
{
	GM_ResourceInfo = res ;
}

void GM_SetResourceId( int ref_id, int res_id )
{
	int	n ;

	if( GM_ResourceCount >= GM_MAX_RESOURCES ){
		return ;
	}
	n = GM_ResourceCount ;
	GM_ResourceTable[ n ].ref_id = ref_id ;
	GM_ResourceTable[ n ].res_id = res_id ;
	GM_ResourceCount++ ;
}

void *GM_GetResource( int ref_id, int offset )
{
	int	i ;

	for( i = 0 ; i < GM_ResourceCount ; i++ ){
		if( GM_ResourceTable[ i ].ref_id == ref_id ){
			long64 id ;

			id = (long64)GM_ResourceTable[ i ].res_id + offset ;
			if( id < 0 || id > INT_MAX ) return NULL ;
			return GCL_GetResourceFromInfo( GM_ResourceInfo, (int)id ) ;
		}
	}
	return NULL ;
}
