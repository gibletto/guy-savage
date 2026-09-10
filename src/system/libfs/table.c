#include "libfs.h"
#include <string.h>
#include "loader_types.h"

#define FS_TABLE_NODES_PER_BLOCK 64
#define FS_TABLE_BUCKETS 16
#define FS_TABLE_KEY_MASK 0x7fffffffU
#define FS_TABLE_KEY_PENDING 0x80000000U

typedef struct _FS_TABLE_NODE {
	struct _FS_TABLE_NODE *left ;
	struct _FS_TABLE_NODE *right ;
	u_int key ;
	FS_RESOURCE resource ;
	void *attachment ;
	FS_RESOURCE_RELEASE release ;
} FS_TABLE_NODE ;

typedef struct _FS_TABLE_BLOCK {
	struct _FS_TABLE_BLOCK *next ;
	u_int count ;
	FS_TABLE_NODE nodes[ FS_TABLE_NODES_PER_BLOCK ] ;
} FS_TABLE_BLOCK ;

static struct {
	FS_TABLE_BLOCK *blocks ;
	FS_TABLE_NODE *free_nodes ;
	FS_TABLE_NODE *buckets[ FS_TABLE_BUCKETS ] ;
} resource_cache ;

static void release_attachment( FS_TABLE_NODE *node )
{
	void *attachment = node->attachment;
	FS_RESOURCE_RELEASE release = node->release;
	node->attachment = NULL;
	node->release = NULL;
	if( release != NULL ) release( attachment );
}

void FS_LoaderTableInit( void )
{
	FS_LoaderTableShutdown();
}

void FS_LoaderTableShutdown( void )
{
	FS_TABLE_BLOCK *block = resource_cache.blocks ;

	memset( &resource_cache, 0, sizeof( resource_cache ) ) ;
	while( block != NULL ){
		FS_TABLE_BLOCK *next = block->next ;
		u_int i;
		for( i = 0; i < block->count; ++i ) release_attachment( &block->nodes[i] );
		MEM_Free( block ) ;
		block = next ;
	}
}

static FS_TABLE_NODE *alloc_node( u_int key, void *data, u_int size )
{
	FS_TABLE_NODE *node = resource_cache.free_nodes ;

	if( node != NULL ){
		resource_cache.free_nodes = node->left ;
	}else{
		FS_TABLE_BLOCK *block = resource_cache.blocks ;
		if( block == NULL || block->count == FS_TABLE_NODES_PER_BLOCK ){
			block = MEM_Alloc( sizeof( *block ), 2, 16 ) ;
			if( block == NULL ){
				return NULL ;
			}
			block->count = 0 ;
			block->next = resource_cache.blocks ;
			resource_cache.blocks = block ;
		}
		node = &block->nodes[ block->count++ ] ;
	}
	*node = ( FS_TABLE_NODE ){ NULL, NULL, key, { data, size }, NULL, NULL } ;
	return node ;
}

static FS_TABLE_NODE **find_link( u_int key )
{
	FS_TABLE_NODE **link = &resource_cache.buckets[ ( key >> 3 ) & 15 ] ;
	u_int masked_key = key & FS_TABLE_KEY_MASK ;

	while( *link != NULL ){
		u_int node_key = ( *link )->key & FS_TABLE_KEY_MASK ;
		if( masked_key == node_key ){
			break ;
		}
		link = masked_key < node_key ? &( *link )->left : &( *link )->right ;
	}
	return link ;
}

int FS_RegisterResource( u_int key, void *data, u_int size )
{
	return FS_RegisterOwnedResource( key, data, size, (FS_RESOURCE_OWNER){ 0 } );
}

int FS_RegisterOwnedResource( u_int key, void *data, u_int size, FS_RESOURCE_OWNER owner )
{
	FS_TABLE_NODE **link = find_link( key ) ;
	FS_TABLE_NODE *node = *link ;
	if( !FS_ResourceOwnerValid( owner ) ) return -1;

	if( node == NULL ){
		node = alloc_node( key, data, size ) ;
		if( node == NULL ){
			return -1 ;
		}
		if( owner.data != NULL ) owner.retain( owner.data );
		node->attachment = owner.data;
		node->release = owner.release;
		*link = node ;
	}else if( node->key & FS_TABLE_KEY_PENDING ){
		void *previous = node->attachment;
		FS_RESOURCE_RELEASE release = node->release;
		if( owner.data != NULL ) owner.retain( owner.data );
		node->key = key ;
		node->resource = ( FS_RESOURCE ){ data, size } ;
		node->attachment = owner.data;
		node->release = owner.release;
		if( release != NULL ) release( previous );
	}
	return 0 ;
}

FS_RESOURCE FS_GetResource( u_int key )
{
	FS_TABLE_NODE *node = *find_link( key ) ;

	if( node == NULL ){
		DBG_Printf( "warning : data not found %x", key ) ;
		return ( FS_RESOURCE ){ NULL, 0 } ;
	}
	return node->resource ;
}

void *FS_GetResourceAttachment( u_int key )
{
	FS_TABLE_NODE *node = *find_link( key );
	return node != NULL ? node->attachment : NULL;
}

int FS_SetResourceAttachment( u_int key, void const *source, void *attachment,
	FS_RESOURCE_RELEASE release )
{
	FS_TABLE_NODE *node = *find_link( key );
	if( node == NULL || node->resource.data != source || node->attachment != NULL ||
		attachment == NULL || release == NULL ) return -1;
	node->attachment = attachment;
	node->release = release;
	return 0;
}

int FS_ClearLoadResult( u_int key )
{
	FS_TABLE_NODE **link = find_link( key ) ;
	FS_TABLE_NODE *node = *link ;

	if( node == NULL ){
		return -1 ;
	}
	if( node->left == NULL ){
		*link = node->right ;
	}else if( node->right == NULL ){
		*link = node->left ;
	}else{
		FS_TABLE_NODE **successor_link = &node->right ;
		FS_TABLE_NODE *successor ;
		while( ( *successor_link )->left != NULL ){
			successor_link = &( *successor_link )->left ;
		}
		successor = *successor_link ;
		*successor_link = successor->right ;
		successor->left = node->left ;
		successor->right = node->right ;
		*link = successor ;
	}
	release_attachment( node );
	node->left = resource_cache.free_nodes ;
	resource_cache.free_nodes = node ;
	return 0 ;
}

void FS_RemoveEntry( u_int key )
{
	FS_ClearLoadResult( key ) ;
}
