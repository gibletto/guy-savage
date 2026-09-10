#include <string.h>

#include "mgs_type.h"
#include "game.h"
#include "../system/libeft/libeft.h"
#include "../system/libfs/libfs.h"

#define STG_EFG_REF_MAX 16

static int STG_EfgRefCount ;
static STG_EFG_GRAPH *STG_EfgRefs[ STG_EFG_REF_MAX ] ;

void STG_DumpEfgNodeType( STG_EFG_NODE_TYPE *nodeType )
{
	DBG_Printf( "EFG_NODE_TYPE\n" ) ;
	DBG_Printf( "\ttype     = %d (%08x)\n", nodeType->type, nodeType->type ) ;
	DBG_Printf( "\tn_nodes  = %d\n", nodeType->n_nodes ) ;
	DBG_Printf( "\tnode     = %08x\n", nodeType->nodeOffset ) ;
}

void STG_DumpEfgNodeInfo( STG_EFG_NODE_INFO *nodeInfo )
{
	DBG_Printf( "EFG_NODE_INFO\n" ) ;
	DBG_Printf( "\tpos      = (%f, %f, %f)\n",
		nodeInfo->position[ 0 ], nodeInfo->position[ 1 ], nodeInfo->position[ 2 ] ) ;
	DBG_Printf( "\thzd_id   = %d (%08x)\n", nodeInfo->hazardId, nodeInfo->hazardId ) ;
	DBG_Printf( "\trot      = %d, %d, %d\n",
		nodeInfo->rotation[ 0 ], nodeInfo->rotation[ 1 ], nodeInfo->rotation[ 2 ] ) ;
	DBG_Printf( "\tblock    = %d\n", nodeInfo->field16 ) ;
	DBG_Printf( "\tnode_id  = %d (%08x)\n", nodeInfo->nodeId, nodeInfo->nodeId ) ;
	DBG_Printf( "\tdatas    = %08x\n", nodeInfo->dataOffset ) ;
}

void STG_EfgAddRef( STG_EFG_GRAPH *graph )
{
	if( STG_EfgRefCount < STG_EFG_REF_MAX ){
		STG_EfgRefs[ STG_EfgRefCount ] = graph ;
		STG_EfgRefCount++ ;
	}
}

void STG_EfgClearRefList( void )
{
	memset( STG_EfgRefs, 0, sizeof( STG_EfgRefs ) ) ;
	STG_EfgRefCount = 0 ;
}

static int load_efg( void *data, u_int id, int mode, u_int size )
{
	( void )id ;
	( void )mode ;
	( void )size ;
	return STG_LoadEfgGraph( data ) ;
}

void STG_RegisterEfgLoader( void )
{
	FS_RegisterLoader( 0x21, load_efg, 0 ) ;
	STG_EfgClearRefList() ;
}

int STG_EfgTraceGate( u_short const *flag )
{
	return *flag == 0 ;
}

int STG_LoadEfgGraph( STG_EFG_GRAPH *graph )
{
	STG_EFG_NODE_TYPE	*nodeType ;
	STG_EFG_NODE_INFO	*nodeInfo ;
	int			typeCount ;
	int			nodeCount ;

	if( STG_EfgTraceGate( &graph->traceFlag ) == 0 ){
		return -1 ;
	}

	STG_EfgAddRef( graph ) ;
	DBG_Printf( "---- dump efg start ----\n" ) ;
	FX_PrintNodeHeader( ( EFG_NODE_HEADER * )graph ) ;

	nodeType = graph->type ;
	typeCount = graph->n_types ;
	while( typeCount > 0 ){
		STG_DumpEfgNodeType( nodeType ) ;

		nodeInfo = STG_EfgNodeInfo( graph, nodeType ) ;
		nodeCount = nodeInfo != NULL ? nodeType->n_nodes : 0 ;
		while( nodeCount > 0 ){
			STG_DumpEfgNodeInfo( nodeInfo ) ;
			nodeInfo++ ;
			nodeCount-- ;
		}

		nodeType++ ;
		typeCount-- ;
	}

	DBG_Printf( "---- dump efg end ----\n" ) ;
	return 1 ;
}
