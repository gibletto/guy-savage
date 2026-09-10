#include "mgs_type.h"
#include "libhzx.h"
#include "../libdg/libdg.h"

#include <string.h>
#include "libgv.h"

HZD_DYNPLANE *COL_AddDynamicPlane( FVECTOR **desc, int mode )
{
	HZD_DYNPLANE	*plane ;

	plane = ( HZD_DYNPLANE * )MEM_Alloc( sizeof( HZD_DYNPLANE ), 2, 16 ) ;
	if( plane == NULL ){
		DBG_Printf( "AddDynamicPlane:: malloc failed" ) ;
		return NULL ;
	}
	plane->callbacks = NULL ;
	plane->breakCallback = NULL ;
	plane->next = NULL ;

	if( mode == COL_PLANE_QUAD ){
		HZD_BuildPlaneFromPoints( &plane->local, desc[ 0 ], desc[ 1 ], desc[ 2 ], desc[ 3 ] ) ;
	}else{
		HZD_BuildPlaneFromPoints( &plane->local, desc[ 0 ], desc[ 1 ], desc[ 2 ], NULL ) ;
	}

	plane->world = plane->local ;

	COL_LinkPlaneToList( &COL_DynamicPlaneList, plane ) ;

	return plane ;
}

void COL_RemoveDynamicPlane( HZD_DYNPLANE *plane )
{
	COL_UnlinkPlaneFromList( &COL_DynamicPlaneList, plane ) ;
}

void COL_LinkToActiveList( HZD_DEFAULT_NODE *list, COL_PLANE_MGR *node )
{
	node->active_next = list->head ;
	list->head = node ;
	list->count++ ;
}

void COL_UnlinkFromActiveList( HZD_DEFAULT_NODE *list, COL_PLANE_MGR *node )
{
	COL_PLANE_MGR	*pre, *cur ;

	pre = list->head ;
	if( pre == NULL ){
		DBG_Printf( "pnode == NULL" ) ;
		return ;
	}
	if( pre == node ){
		list->head = node->active_next ;
		list->count-- ;
		return ;
	}

	cur = pre->active_next ;
	while( cur != node ){
		if( cur == NULL ) return ;
		pre = cur ;
		cur = pre->active_next ;
	}
	pre->active_next = cur->active_next ;
	list->count-- ;
}

void COL_AttachToDefaultList( COL_PLANE_MGR *node, HZD_DEFAULT_NODE *list )
{
	if( list == NULL ){
		list = HZD_CurrentListNode ;
	}
	COL_LinkToActiveList( list, node ) ;
}

void COL_DetachFromDefaultList( COL_PLANE_MGR *node )
{
	COL_UnlinkFromActiveList( HZD_CurrentListNode, node ) ;
}

void COL_CountModelNodes( HZD_TRAP_INST *instance, HZD_PLANE *node )
{
	instance->nodeCount++ ;

	if( node->child_a != NULL ){
		COL_CountModelNodes( instance, node->child_a ) ;
	}
	if( node->child_b != NULL ){
		COL_CountModelNodes( instance, node->child_b ) ;
	}
	if( node->next != NULL ){
		instance->breakNodeCount++ ;
		COL_CountModelNodes( instance, node->next ) ;
	}
}

void COL_RemoveTrapInstance( HZD_TRAP_INST *instance )
{
	HZD_RemoveTrapInstance( HZD_CurrentTrapManager, instance ) ;
}

void COL_UnlinkModel( HZD_TRAP_INST *instance )
{
	u_int index ;
	HZD_PLANE *node ;
	HZD_CALLBACK *callback, *next ;

	if( instance == NULL ) return ;
	for( index = 0; index < HZD_NodeCount( instance->resource ); ++index ){
		node = HZD_NodeAt( instance->resource, index ) ;
		if( instance->model != NULL && node->anim_model == instance->model ){
			HZD_RemovePlaneBreakEntries( node ) ;
			node->anim_model = NULL ;
			node->material = NULL ;
		}
		if( node->link_owner == instance ) node->link_owner = NULL ;
	}
	for( callback = instance->callbacks; callback != NULL; callback = next ){
		next = callback->next ;
		callback->tree = NULL ;
		callback->next = NULL ;
	}
	instance->callbacks = NULL ;
	instance->model = NULL ;
	instance->breakCallback = NULL ;
	instance->breakData = NULL ;
}

void COL_LinkModel( HZD_TRAP_INST *instance, AN_MODEL *model )
{
	HZD_PLANE *root ;

	instance->model = model ;
	root = instance->root ;
	COL_SetMoverMatrix( instance, &model->local ) ;
	instance->breakNodeCount = 0 ;
	instance->nodeCount = 0 ;

	COL_LinkPlaneNode( instance, root, model ) ;

	DBG_Printf( "---- LinkModel ----\n NODE  NUM = %d\n BREAK NUM = %d\n-------------------\n\n",
		instance->nodeCount, instance->breakNodeCount ) ;
}

HZD_PLANE *COL_FindTrapByKey( HZD_TRAP_INST *instance, u_int key )
{
	HZD_PLANE *plane ;
	int count ;

	if( instance == NULL || instance->nodeCount == 0 ) return NULL ;
	for( count = 0; (u_int)count < HZD_NodeCount( instance->resource ); ++count ){
		plane = HZD_NodeAt( instance->resource, (u_int)count ) ;
		if( plane->id == key ) return plane ;
	}
	return NULL ;
}

static int TrapInstanceIsActive( const HZD_TRAP_POOL *pool, const HZD_TRAP_INST *instance )
{
	u_int i ;

	for( i = 0; i < pool->instanceCount; ++i ){
		if( pool->index[ i ] == instance ) return TRUE ;
	}
	return FALSE ;
}

HZD_TRAP_INST *COL_AllocTrapInstance( HZD_TRAP_POOL *pool, u_int id, HZD_NODE_RESOURCE *resource )
{
	HZD_TRAP_INST		*instance ;
	u_int				count ;
	u_int				slot ;

	if( pool == NULL || resource == NULL ) return NULL ;

	count = pool->instanceCount ;
	if( count >= HZD_TRAP_POOL_SIZE ) return NULL ;

	instance = &pool->instances[ count ] ;
	if( TrapInstanceIsActive( pool, instance ) ){
		for( slot = 0; slot < count; ++slot ){
			instance = &pool->instances[ slot ] ;
			if( !TrapInstanceIsActive( pool, instance ) ) break ;
		}
		if( slot == count ) return NULL ;
	}
	pool->index[ count ] = instance ;
	HZD_RetainNodeResource( resource ) ;
	instance->resource = resource ;

	instance->id = id ;
	instance->transformFlags = TRUE ;
	instance->root = HZD_NodeRoot( resource ) ;
	instance->model = NULL ;

	memset( &instance->world, 0, sizeof( instance->world ) ) ;
	instance->world.m[ 0 ][ 0 ] = 1.0f ;
	instance->world.m[ 1 ][ 1 ] = 1.0f ;
	instance->world.m[ 2 ][ 2 ] = 1.0f ;
	instance->world.m[ 3 ][ 3 ] = 1.0f ;

	memset( &instance->inverse, 0, sizeof( instance->inverse ) ) ;
	instance->inverse.m[ 0 ][ 0 ] = 1.0f ;
	instance->inverse.m[ 1 ][ 1 ] = 1.0f ;
	instance->inverse.m[ 2 ][ 2 ] = 1.0f ;
	instance->inverse.m[ 3 ][ 3 ] = 1.0f ;

	instance->nodeCount = 0 ;
	instance->breakNodeCount = 0 ;
	instance->callbacks = NULL ;
	instance->breakCallback = NULL ;
	instance->breakData = NULL ;

	pool->instanceCount = count + 1 ;

	return instance ;
}
