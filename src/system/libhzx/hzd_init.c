#include <string.h>
#include "mgs_type.h"
#include "libhzx.h"
#include "../libfs/loader_types.h"
#include "libgv.h"

static HZD_HDR_CACHE HZD_HdrCacheStorage;
HZD_HDR_CACHE *HZD_CurrentHdrCache;

static HZD_DEFAULT_TRAP HZD_DefaultTrapFrame;
HZD_DEFAULT_TRAP *HZD_CurrentDefaultTrap;
static int HZD_TrapDefsInitData;
static int HZD_HazardInitData;
static int *HZD_TrapDefsInitGuard;
static int *HZD_HazardInitGuard;

COL_PLANE_MGR COL_DynamicPlaneList;
static HZD_DEFAULT_NODE HZD_DefaultListNode;
HZD_DEFAULT_NODE *HZD_CurrentListNode;
static HZD_TRAP_POOL HZD_TrapPoolStorage;
HZD_TRAP_POOL *HZD_CurrentTrapManager;

#define FS_RESID_HZD_NODE_A	0x15
#define FS_RESID_HZD_NODE_B	0x19
#define FS_RESID_TRAP_DEF	0x1a
#define FS_RESID_HZ2		0x16

static void ResetDefaultTrapFrame( HZD_DEFAULT_TRAP *trap ) ;
static void ResetPlaneManager( void ) ;
static void RelinkDefaultListNode( HZD_DEFAULT_NODE *node ) ;

static void select_traps( void *owner )
{
	HZD_SelectTrapResource( owner ) ;
}

static int load_hz2( void *data, u_int id, int mode, u_int size )
{
	( void )id ;
	( void )mode ;
	return HZD_ValidateHz2( data, size ) ;
}

void COL_HzdInit( void )
{
	COL_HzdCoreInit() ;
}

void COL_HzdCoreInit( void )
{
	if( ( HZD_TrapDefsInitGuard == NULL ) && ( HZD_HazardInitGuard == NULL ) &&
		( HZD_CurrentDefaultTrap == NULL ) ){

		DBG_Printf( "HZD_CORE Init\n" ) ;

		HZD_TrapDefsInitGuard = &HZD_TrapDefsInitData ;
		HZD_BreakDebugMark = 0 ;
		HZD_BreakCallback = NULL ;
		HZD_BreakGroupCount = 0 ;
		HZD_BreakNodeCount = 0 ;
		HZD_ResetBreakGroups() ;

		HZD_HazardInitGuard = &HZD_HazardInitData ;
		COL_SelectDefaultTrap() ;

		HZD_CurrentDefaultTrap = &HZD_DefaultTrapFrame ;
		HZD_CurrentTrapManager = &HZD_TrapPoolStorage ;
		ResetDefaultTrapFrame( HZD_CurrentDefaultTrap ) ;
		HZD_InitTrapPool( HZD_CurrentTrapManager ) ;

		HZD_CurrentHdrCache = &HZD_HdrCacheStorage ;
		HZD_CurrentHdrCache->count = 0 ;
		memset( HZD_CurrentHdrCache->resourceIds, 0, sizeof( HZD_CurrentHdrCache->resourceIds ) ) ;
		memset( HZD_CurrentHdrCache->headers, 0, sizeof( HZD_CurrentHdrCache->headers ) ) ;

		HZD_CurrentListNode = &HZD_DefaultListNode ;
		RelinkDefaultListNode( HZD_CurrentListNode ) ;

		FS_RegisterOwnedLoader( FS_RESID_HZD_NODE_A, HZD_LoadNodeResource ) ;
		FS_RegisterOwnedLoader( FS_RESID_HZD_NODE_B, HZD_LoadNodeResource ) ;
		FS_RegisterSelectingOwnedLoader( FS_RESID_TRAP_DEF, COL_HzdTrapLoadCallback, select_traps ) ;
		FS_RegisterLoader( FS_RESID_HZ2, load_hz2, 0 ) ;

		COL_HzdReset() ;
		COL_HzdResetDefault() ;
	}
}

void COL_HzdReset( void )
{
	HZD_BreakGroupCount = 0 ;
	HZD_BreakNodeCount = 0 ;
	HZD_BreakCallback = NULL ;
	HZD_BreakDebugMark = 0 ;
	HZD_ResetBreakGroups() ;
	COL_ResetTrapFrame() ;

	ResetDefaultTrapFrame( HZD_CurrentDefaultTrap ) ;
	HZD_ResetTrapPool( HZD_CurrentTrapManager ) ;

	HZD_CurrentHdrCache->count = 0 ;
	memset( HZD_CurrentHdrCache->resourceIds, 0, sizeof( HZD_CurrentHdrCache->resourceIds ) ) ;
	memset( HZD_CurrentHdrCache->headers, 0, sizeof( HZD_CurrentHdrCache->headers ) ) ;

	RelinkDefaultListNode( HZD_CurrentListNode ) ;

	HZD_SelectTrapResource( NULL ) ;
}

void COL_HzdResetDefault( void )
{

	HZD_BreakGroupCount = 0 ;
	HZD_BreakNodeCount = 0 ;
	HZD_BreakDebugMark = 0 ;

	HZD_BreakCallback = NULL ;
	HZD_ResetBreakGroups() ;
	HZD_BreakCallback = HZD_DefaultBreakCallback ;

	ResetDefaultTrapFrame( HZD_CurrentDefaultTrap ) ;
	HZD_ResetTrapPool( HZD_CurrentTrapManager ) ;

	HZD_CurrentHdrCache->count = 0 ;
	memset( HZD_CurrentHdrCache->resourceIds, 0, sizeof( HZD_CurrentHdrCache->resourceIds ) ) ;
	memset( HZD_CurrentHdrCache->headers, 0, sizeof( HZD_CurrentHdrCache->headers ) ) ;

	ResetPlaneManager() ;
	RelinkDefaultListNode( HZD_CurrentListNode ) ;

	COL_ResetHazardListeners() ;
}

static void ResetDefaultTrapFrame( HZD_DEFAULT_TRAP *trap )
{
	trap->bmin0.vx = -FLOAT_MAX ;
	trap->bmin0.vy = -FLOAT_MAX ;
	trap->bmin0.vz = -FLOAT_MAX ;
	trap->bmin0.vw = 1.0f ;
	trap->bmax0.vx = FLOAT_MAX ;
	trap->bmax0.vy = FLOAT_MAX ;
	trap->bmax0.vz = FLOAT_MAX ;
	trap->bmax0.vw = 1.0f ;
	trap->bmin1.vx = -FLOAT_MAX ;
	trap->bmin1.vy = -FLOAT_MAX ;
	trap->bmin1.vz = -FLOAT_MAX ;
	trap->bmin1.vw = 1.0f ;
	trap->bmax1.vx = FLOAT_MAX ;
	trap->bmax1.vy = FLOAT_MAX ;
	trap->bmax1.vz = FLOAT_MAX ;
	trap->bmax1.vw = 1.0f ;
	trap->flags = 0 ;
}

static void ResetPlaneManager( void )
{
	HZD_DYNPLANE	*plane ;
	HZD_DYNPLANE	*next ;

	COL_DynamicPlaneList.xform.m[ 0 ][ 0 ] = 1.0f ;
	COL_DynamicPlaneList.xform.m[ 0 ][ 1 ] = 0.0f ;
	COL_DynamicPlaneList.xform.m[ 0 ][ 2 ] = 0.0f ;
	COL_DynamicPlaneList.xform.m[ 0 ][ 3 ] = 0.0f ;
	COL_DynamicPlaneList.xform.m[ 1 ][ 0 ] = 0.0f ;
	COL_DynamicPlaneList.xform.m[ 1 ][ 1 ] = 1.0f ;
	COL_DynamicPlaneList.xform.m[ 1 ][ 2 ] = 0.0f ;
	COL_DynamicPlaneList.xform.m[ 1 ][ 3 ] = 0.0f ;
	COL_DynamicPlaneList.xform.m[ 2 ][ 0 ] = 0.0f ;
	COL_DynamicPlaneList.xform.m[ 2 ][ 1 ] = 0.0f ;
	COL_DynamicPlaneList.xform.m[ 2 ][ 2 ] = 1.0f ;
	COL_DynamicPlaneList.xform.m[ 2 ][ 3 ] = 0.0f ;
	COL_DynamicPlaneList.xform.m[ 3 ][ 0 ] = 0.0f ;
	COL_DynamicPlaneList.xform.m[ 3 ][ 1 ] = 0.0f ;
	COL_DynamicPlaneList.xform.m[ 3 ][ 2 ] = 0.0f ;
	COL_DynamicPlaneList.xform.m[ 3 ][ 3 ] = 1.0f ;
	COL_DynamicPlaneList.state = 0 ;
	COL_DynamicPlaneList.count = 0 ;

	if( COL_DynamicPlaneList.head != NULL ){
		plane = COL_DynamicPlaneList.head ;
		do{
			next = plane->next ;
			COL_UnlinkPlaneFromList( &COL_DynamicPlaneList, plane ) ;
			COL_DynamicPlaneList.head = next ;
			plane = next ;
		}while( plane != NULL ) ;
	}

	COL_DynamicPlaneList.bmin[ 0 ] = -FLOAT_MAX ;
	COL_DynamicPlaneList.bmin[ 1 ] = -FLOAT_MAX ;
	COL_DynamicPlaneList.bmin[ 2 ] = -FLOAT_MAX ;
	COL_DynamicPlaneList.bmax[ 0 ] = FLOAT_MAX ;
	COL_DynamicPlaneList.bmax[ 1 ] = FLOAT_MAX ;
	COL_DynamicPlaneList.bmax[ 2 ] = FLOAT_MAX ;
	COL_DynamicPlaneList.head = NULL ;
	COL_DynamicPlaneList.active_next = NULL ;
}

static void RelinkDefaultListNode( HZD_DEFAULT_NODE *node )
{
	node->count = 0 ;
	node->head = NULL ;

	COL_LinkToActiveList( node, &COL_DynamicPlaneList ) ;
}

HZD_TRAP_INST *COL_HzdRegisterNode( u_int id, HZD_NODE_RESOURCE *resource )
{

	return COL_AllocTrapInstance( HZD_CurrentTrapManager, id, resource ) ;
}

HZD_TRAP_INST *COL_HzdRegisterOwner( HZD_NODE_RESOURCE *resource )
{
	return COL_AllocTrapInstance( HZD_CurrentTrapManager, 0, resource ) ;
}

void COL_HzdResetTrapInstances( void )
{
	HZD_ResetTrapPool( HZD_CurrentTrapManager ) ;
}

void COL_HzdRemoveTrapInstance( HZD_TRAP_INST *instance )
{
	HZD_RemoveTrapInstance( HZD_CurrentTrapManager, instance ) ;
}

void COL_HzdSetNodeFlag( int groupId )
{
	HZD_BREAK_GROUP	*group ;

	group = COL_HzdGetCurrentNode( groupId ) ;
	if( group != NULL ){
		group->flags |= HZD_GROUP_FLAG_SET ;
	}
}

void COL_HzdClearNodeFlag( int groupId )
{
	HZD_BREAK_GROUP	*group ;

	group = COL_HzdGetCurrentNode( groupId ) ;
	if( group != NULL ){
		group->flags &= ~HZD_GROUP_FLAG_SET ;
	}
}

HZD_BREAK_GROUP * COL_HzdGetCurrentNode( int groupId )
{
	return HZD_FindBreakGroup( groupId ) ;
}

u_short COL_HzdGetNodeParam( int groupId )
{
	HZD_BREAK_GROUP	*group ;

	group = HZD_FindBreakGroup( groupId ) ;
	if( group == NULL ) return 0xffff ;
	return group->reserved0a ;
}

HZD_PLANE *COL_HzdSearchBreakNode( int id )
{
	u_int				count ;
	HZD_BREAK_NODE_INFO	*entry ;
	HZD_PLANE			*plane ;

	count = HZD_BreakNodeCount ;
	entry = HZD_BreakNodeTable ;

	if( count != 0 ){
		plane = entry->plane ;
		for( ;; ){
			if( plane->id == ( u_int )id ) return plane ;
			entry ++ ;
			if( --count == 0 ) break ;
			plane = entry->plane ;
		}
	}

	DBG_Printf( "#### warning : SearchBreakNode %08x failed\n", id ) ;
	return 0 ;
}

HZD_BREAK_NODE_INFO * COL_HzdSearchBreakNodeTraced( int id )
{
	u_int				count ;
	HZD_BREAK_NODE_INFO	*entry ;
	HZD_PLANE			*plane ;

	count = HZD_BreakNodeCount ;
	entry = HZD_BreakNodeTable ;

	if( count != 0 ){
		plane = entry->plane ;
		for( ;; ){
			DBG_Printf( "id = %d\n", plane->id ) ;
			if( plane->id == ( u_int )id ) return entry ;
			entry ++ ;
			if( --count == 0 ) break ;
			plane = entry->plane ;
		}
	}

	DBG_Printf( "#### warning : SearchBreakNode %08x failed\n", id ) ;
	return NULL ;
}

HZD_PLANE *COL_HzdFind( u_int id )
{
	int			headerIndex ;
	u_int		instanceIndex ;
	HZD_PLANE	*plane ;

	for( headerIndex = HZD_CurrentHdrCache->count; headerIndex > 0; --headerIndex ){
		plane = HZD_FindPlaneById( HZD_CurrentHdrCache->headers[ headerIndex - 1 ], id ) ;
		if( plane != NULL ) return plane ;
	}

	for( instanceIndex = HZD_CurrentTrapManager->instanceCount; instanceIndex > 0; --instanceIndex ){
		plane = COL_FindTrapByKey( HZD_CurrentTrapManager->index[ instanceIndex - 1 ], id ) ;
		if( plane != NULL ) return plane ;
	}

	return NULL ;
}

void COL_HzdSetState( int mode, long id )
{
	if( ( id == 0xffff ) && ( mode == 1 ) ){

		COL_DynamicPlaneList.head = NULL ;
		ResetPlaneManager() ;
		ResetDefaultTrapFrame( &HZD_DefaultTrapFrame ) ;
		HZD_DefaultListNode.count = 0 ;
		HZD_DefaultListNode.head = NULL ;
	}
}

void COL_HzdResetToDefault( void )
{
	COL_HzdSetState( 1, 0xffff ) ;
}

int COL_HzdNodeLoadCallback( const void *data, u_int size )
{
	return HZD_ValidateNodes( data, size ) ;
}
