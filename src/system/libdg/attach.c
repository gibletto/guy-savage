#include "mgs_type.h"
#include "libdg.h"
#include "../../game/camera.h"
#include <string.h>

void DG_ConnectObjs( AN_MODEL *parent, AN_MODEL *child )
{
	while( parent->next_dgobjs != NULL ){
		parent = parent->next_dgobjs ;
	}
	parent->next_dgobjs = child ;
}

void DG_DisconnectObjs( AN_MODEL *parent, AN_MODEL *child )
{

	if( child == NULL ) return ;
	if( parent == NULL ) return ;
	if( ( parent->node.flags & CAM_NODE_F_LINKED ) == 0 ) return ;

	while( parent->next_dgobjs != child ){
		parent = parent->next_dgobjs ;
		if( parent == NULL ){
			DBG_Printf( "Disconnect error!!\n" ) ;
			return ;
		}
	}
	parent->next_dgobjs = parent->next_dgobjs->next_dgobjs ;
}

void AN_QueueAttachBindingAfter( AN_MODEL *binding, GS_SCENE_LINK *anchor, short id )
{
	CAM_SCENE	*cam ;
	CAM_LIST	*list ;

	cam = CAM_FindById( id ) ;
	if( cam == NULL ) return ;
	binding->node.frame = id ;

	if( binding->createFlags & AN_MODEL_F_SINGLEPART ){
		if( ( binding->createFlags & AN_MODEL_F_ATTACHTYPE1 ) == 0 ){
			if( ( binding->createFlags & AN_MODEL_F_ATTACHTYPE2 ) == 0 ){
				CAM_ListInsertAfter( &cam->lists[ GS_SCENE_LIST_SKIN_1 ], &binding->node, anchor ) ;
				if( binding->boundTree != 0 ){
					COL_LinkBound( binding->boundTree, id ) ;
				}
				return ;
			}
			list = &cam->lists[ GS_SCENE_LIST_SKIN_2 ] ;
		}else{
			list = &cam->lists[ GS_SCENE_LIST_SKIN_0 ] ;
		}
	}else if( binding->createFlags & AN_MODEL_F_MULTITEX ){
		list = &cam->lists[ GS_SCENE_LIST_DRAW_D ] ;
	}else{
		if( ( binding->createFlags & AN_MODEL_F_ATTACHTYPE1 ) == 0 ){
			if( ( binding->createFlags & AN_MODEL_F_ATTACHTYPE2 ) == 0 ){
				list = &cam->lists[ GS_SCENE_LIST_DRAW_A ] ;
			}else{
				list = &cam->lists[ GS_SCENE_LIST_DRAW_C ] ;
			}
		}else{
			list = &cam->lists[ GS_SCENE_LIST_DRAW_B ] ;
		}
	}

	CAM_ListInsertAfter( list, &binding->node, anchor ) ;
	if( binding->boundTree != 0 ){
		COL_LinkBound( binding->boundTree, id ) ;
	}
}

void AN_QueueAttachBindingBefore( AN_MODEL *binding, GS_SCENE_LINK *anchor, short id )
{
	CAM_SCENE	*cam ;
	CAM_LIST	*list ;

	cam = CAM_FindById( id ) ;
	if( cam == NULL ) return ;
	binding->node.frame = id ;

	if( binding->createFlags & AN_MODEL_F_SINGLEPART ){
		if( ( binding->createFlags & AN_MODEL_F_ATTACHTYPE1 ) == 0 ){
			if( ( binding->createFlags & AN_MODEL_F_ATTACHTYPE2 ) == 0 ){
				CAM_ListInsertBefore( &cam->lists[ GS_SCENE_LIST_SKIN_1 ], &binding->node, anchor ) ;
				if( binding->boundTree != 0 ){
					COL_LinkBound( binding->boundTree, id ) ;
				}
				return ;
			}
			list = &cam->lists[ GS_SCENE_LIST_SKIN_2 ] ;
		}else{
			list = &cam->lists[ GS_SCENE_LIST_SKIN_0 ] ;
		}
	}else if( binding->createFlags & AN_MODEL_F_MULTITEX ){
		list = &cam->lists[ GS_SCENE_LIST_DRAW_D ] ;
	}else{
		if( ( binding->createFlags & AN_MODEL_F_ATTACHTYPE1 ) == 0 ){
			if( ( binding->createFlags & AN_MODEL_F_ATTACHTYPE2 ) == 0 ){
				list = &cam->lists[ GS_SCENE_LIST_DRAW_A ] ;
			}else{
				list = &cam->lists[ GS_SCENE_LIST_DRAW_C ] ;
			}
		}else{
			list = &cam->lists[ GS_SCENE_LIST_DRAW_B ] ;
		}
	}

	CAM_ListInsertBefore( list, &binding->node, anchor ) ;
	if( binding->boundTree != 0 ){
		COL_LinkBound( binding->boundTree, id ) ;
	}
}

AN_ATTACH_NODE *AN_AllocAttachNode( u_int type, u_int flags )
{
	AN_ATTACH_NODE	*node ;

	node = ( AN_ATTACH_NODE * )MEM_Alloc( sizeof( AN_ATTACH_NODE ), 2, 0x10 ) ;
	if( node == 0 ){
		return node ;
	}

	memset( node, 0, sizeof( AN_ATTACH_NODE ) ) ;

	node->local.m[ 0 ][ 0 ] = 1.0f ;
	node->local.m[ 1 ][ 1 ] = 1.0f ;
	node->local.m[ 2 ][ 2 ] = 1.0f ;
	node->local.m[ 3 ][ 3 ] = 1.0f ;

	node->world.m[ 0 ][ 0 ] = 1.0f ;
	node->world.m[ 1 ][ 1 ] = 1.0f ;
	node->world.m[ 2 ][ 2 ] = 1.0f ;
	node->world.m[ 3 ][ 3 ] = 1.0f ;

	node->flags = flags | 0xc ;
	node->type = type ;
	node->groupMask = 0x7fffffff ;
	node->rangeX = 128.0f ;
	node->rangeY = 128.0f ;
	node->rangeZ = 128.0f ;
	node->rangeW = 128.0f ;
	node->lookScale = 50.0f ;
	node->lookOffset = 1.0f ;
	node->lookRange = 10000.0f ;
	node->lookAngle = 0 ;

	return node ;
}

void AN_CreateAttachType0( u_int type0Extra, u_int owner, u_int extra, u_int flags )
{
	AN_ATTACH_NODE	*node ;

	node = AN_AllocAttachNode( AN_ATTACHTYPE_FREE, flags ) ;
	if( node != 0 ){
		node->extra = extra ;
		node->type0Extra = type0Extra ;
		node->owner = owner ;
	}
}

AN_ATTACH_NODE *AN_CreateAttachType1( u_int owner, u_int keyA, u_int keyB, u_int flags )
{
	AN_ATTACH_NODE	*node ;
	void			*resolved ;

	node = AN_AllocAttachNode( AN_ATTACHTYPE_JOINT1, flags ) ;
	if( node != 0 ){
		resolved = DG_GetTexture2( keyA, keyB ) ;
		if( resolved == 0 ){
			node = 0 ;
		}else{
			node->owner = owner ;
			node->srcA = keyA ;
			node->srcB = keyB ;
			node->resolved = resolved ;
		}
	}
	return node ;
}

AN_ATTACH_NODE *AN_CreateAttachType2( u_int owner, u_int keyA, u_int keyB, u_int flags )
{
	AN_ATTACH_NODE	*node ;
	void			*resolved ;

	node = AN_AllocAttachNode( AN_ATTACHTYPE_JOINT2, flags ) ;
	if( node != 0 ){
		resolved = DG_GetTexture2( keyA, keyB ) ;
		if( resolved == 0 ){
			node = 0 ;
		}else{
			node->owner = owner ;
			node->srcA = keyA ;
			node->srcB = keyB ;
			node->resolved = resolved ;
		}
	}
	return node ;
}

void AN_ReleaseAttach( AN_ATTACH_NODE *node )
{
	if( node != 0 ){
		MEM_Free( node ) ;
	}
}

void AN_UpdateAttachOrient( AN_ATTACH_NODE *node, u_short orient )
{
	CAM_SCENE	*cam ;

	cam = CAM_FindById( orient ) ;
	if( cam == NULL ) return ;
	node->node.frame = orient ;

	switch( node->type ){
	case AN_ATTACHTYPE_JOINT1 :
		node->node.priority = DG_IndexTextureObject( ( int )node->srcA ) ;
		CAM_ListInsertSorted( &cam->lists[ GS_SCENE_LIST_SHARED_BONE ], &node->node ) ;
		break ;
	case AN_ATTACHTYPE_FREE :
		CAM_ListInsert( &cam->lists[ GS_SCENE_LIST_BONE_CHAIN ], &node->node ) ;
		break ;
	case AN_ATTACHTYPE_JOINT2 :
		node->node.priority = DG_IndexTextureObject( ( int )node->srcA ) ;
		CAM_ListInsertSorted( &cam->lists[ GS_SCENE_LIST_SKINNED_MODELS ], &node->node ) ;
		break ;
	default :
		break ;
	}
}

void AN_UpdateAttachTransform( AN_ATTACH_NODE *node )
{
	CAM_SCENE	*cam ;

	cam = CAM_FindById( (u_short)node->node.frame ) ;
	if( cam == NULL ) return ;

	switch( node->type ){
	case AN_ATTACHTYPE_JOINT1 :
		CAM_ListRemove( &cam->lists[ GS_SCENE_LIST_SHARED_BONE ], &node->node ) ;
		break ;
	case AN_ATTACHTYPE_FREE :
		CAM_ListRemove( &cam->lists[ GS_SCENE_LIST_BONE_CHAIN ], &node->node ) ;
		break ;
	case AN_ATTACHTYPE_JOINT2 :
		CAM_ListRemove( &cam->lists[ GS_SCENE_LIST_SKINNED_MODELS ], &node->node ) ;
		break ;
	default :
		break ;
	}
}
