#include <string.h>
#include <limits.h>

#include "mgs_type.h"
#include "libdg.h"
#include "../../game/camera.h"
#include "../libgv/libgv.h"


#define COL_BOUND_UNIT_MATRIX( _matrix ) \
	do { \
		memset( ( _matrix ), 0, sizeof( *( _matrix ) ) ) ; \
		( _matrix )->m[ 0 ][ 0 ] = 1.0F ; \
		( _matrix )->m[ 1 ][ 1 ] = 1.0F ; \
		( _matrix )->m[ 2 ][ 2 ] = 1.0F ; \
		( _matrix )->m[ 3 ][ 3 ] = 1.0F ; \
	} while( 0 )

GS_BOUND *COL_AllocBound( int type, u_int flags, int count )
{
	GS_BOUND		*bound ;
	GS_BOUND_SINGLE_DATA	*single ;
	GS_BOUND_ARRAY_DATA	*array ;
	GS_BOUND_MATRIX_ARRAY_DATA	*matrix_array ;
	u_int			size, stride ;

	switch( type ){
	case GS_BOUND_SINGLE:
		size = sizeof( GS_BOUND ) + sizeof( GS_BOUND_SINGLE_DATA ) ;
		stride = 0 ;
		break ;
	case GS_BOUND_ARRAY:
		size = sizeof( GS_BOUND ) + sizeof( GS_BOUND_ARRAY_DATA ) ;
		stride = sizeof( array->bound[ 0 ] ) + sizeof( array->result[ 0 ] ) ;
		break ;
	case GS_BOUND_MATRIX_ARRAY:
		size = sizeof( GS_BOUND ) + sizeof( GS_BOUND_MATRIX_ARRAY_DATA ) ;
		stride = sizeof( matrix_array->bound[ 0 ] ) +
			sizeof( matrix_array->result[ 0 ] ) ;
		if( ( flags & GS_BOUND_MATRIX_EXTERNAL ) == 0 ){
			stride += sizeof( matrix_array->matrix[ 0 ] ) ;
		}
		break ;
	default:
		DBG_Printf( "bound type error!!\n" ) ;
		return NULL ;
	}
	if( stride != 0 ){
		if( count < 0 || ( u_int )count >
		    ( UINT_MAX - 15 - MEM_BLOCK_HDR_SIZE - size ) / stride ) return NULL ;
		size += ( u_int )count * stride ;
	}
	bound = MEM_Alloc( size, 2, 16 ) ;
	if( bound == NULL ) return NULL ;
	memset( bound, 0, sizeof( *bound ) ) ;

	switch( type ){
	case GS_BOUND_SINGLE:
		single = ( GS_BOUND_SINGLE_DATA * )( bound + 1 ) ;
		bound->data.single = single ;
		COL_BOUND_UNIT_MATRIX( &single->matrix ) ;
		single->root = NULL ;
		break ;
	case GS_BOUND_ARRAY:
		array = ( GS_BOUND_ARRAY_DATA * )( bound + 1 ) ;
		bound->data.array = array ;
		COL_BOUND_UNIT_MATRIX( &array->matrix ) ;
		array->root = NULL ;
		array->count = count ;
		array->bound = ( FVECTOR ( * )[ 2 ] )( array + 1 ) ;
		array->result = ( u_int * )( array->bound + count ) ;
		break ;
	case GS_BOUND_MATRIX_ARRAY:
		matrix_array = ( GS_BOUND_MATRIX_ARRAY_DATA * )( bound + 1 ) ;
		bound->data.matrixArray = matrix_array ;
		matrix_array->count = count ;
		matrix_array->bound = ( FVECTOR ( * )[ 2 ] )( matrix_array + 1 ) ;
		if( flags & GS_BOUND_MATRIX_EXTERNAL ){
			matrix_array->matrix = NULL ;
			matrix_array->result = ( u_int * )( matrix_array->bound + count ) ;
		}else{
			matrix_array->matrix = ( FMATRIX * )( matrix_array->bound + count ) ;
			matrix_array->result = ( u_int * )( matrix_array->matrix + count ) ;
		}
		break ;
	}

	bound->flags = flags ;
	bound->type = type ;
	bound->groupMask = 0x7fffffff ;
	return bound ;
}

void COL_FreeBound( GS_BOUND *ptr )
{
	if( ptr ) MEM_Free( ptr ) ;
}

void COL_AppendBoundChild( GS_BOUND *parent_bound, GS_BOUND *child_bound )
{
	GS_BOUND	*parent ;
	GS_BOUND	*child ;
	GS_BOUND	*node ;

	parent = parent_bound ;
	child = child_bound ;
	if( parent->child == NULL ){
		parent->child = child ;
		return ;
	}

	node = parent->child ;
	while( node->next ){
		node = node->next ;
	}
	node->next = child ;
}

void COL_RemoveBoundChild( GS_BOUND *parent_bound, GS_BOUND *child_bound )
{
	GS_BOUND	*parent ;
	GS_BOUND	*child ;
	GS_BOUND	*node ;
	GS_BOUND	*next ;

	parent = parent_bound ;
	child = child_bound ;
	node = parent->child ;
	if( node == NULL ) return ;
	if( node == child ){
		parent->child = node->next ;
		return ;
	}

	while( node ){
		next = node->next ;
		if( next == child ){
			node->next = next->next ;
			return ;
		}
		node = next ;
	}
}

void COL_LinkBound( GS_BOUND *bound, int frame )
{
	GS_SCENE_LISTS	*scene ;

	scene = CAM_FindById( frame ) ;
	if( scene == NULL ) return ;
	bound->link.frame = frame ;
	CAM_ListInsert( &scene->lists[ GS_SCENE_LIST_BOUND ], &bound->link ) ;
}

void COL_UnlinkBound( GS_BOUND *bound )
{
	GS_SCENE_LISTS	*scene ;

	scene = CAM_FindById( ( u_short )bound->link.frame ) ;
	if( scene == NULL ) return ;
	CAM_ListRemove( &scene->lists[ GS_SCENE_LIST_BOUND ], &bound->link ) ;
}
