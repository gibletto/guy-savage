#include "mgs_type.h"
#include "libhzx.h"
#include "libgv.h"

static COL_SURFACE_HIT_VIEW SurfaceHits ;
int COL_RayCheckFlag ;
COL_MOVER *COL_HitOwner ;

void COL_PublishSurfaceHits( COL_SURFACE_HIT_VIEW view, int mode )
{
	SurfaceHits = view ;
	COL_RayCheckFlag = mode ;
}

static const FMATRIX IdentityMatrix = {{
	{ 1.0F, 0.0F, 0.0F, 0.0F },
	{ 0.0F, 1.0F, 0.0F, 0.0F },
	{ 0.0F, 0.0F, 1.0F, 0.0F },
	{ 0.0F, 0.0F, 0.0F, 1.0F }
}} ;

/* One polygon test shared by every caller that has to tell a hazard object's
   surface from the static world: bone-attached always counts, a plane-tree
   face only while its owning plane is still the hierarchy's primary joint. */
int HZD_PolyIsDynamicHazard( COL_POLY const *polygon )
{
	if( polygon->mask & HZD_NODEREF_BONE ) return 1 ;
	if( ( polygon->mask & HZD_NODEREF_PTREE ) == 0 ) return 0 ;
	if( polygon->treeNode == NULL ) return 0 ;
	return ( polygon->treeNode->flags2 & HZD_PLANE_JOINT_PRIMARY ) != 0 ;
}

FMATRIX *HZD_GetNodeMatrix( COL_POLY *polygon, FMATRIX *out )
{
	HZD_TRAP_INST *instance ;
	HZD_DYNPLANE *plane ;

	if( ( polygon->mask & HZD_NODEREF_TAG_MASK ) == 0 ){
		if( out != NULL ) *out = IdentityMatrix ;
		return NULL ;
	}
	plane = NULL ;
	if( polygon->mask & HZD_NODEREF_BONE ) plane = polygon->dynamicPlane ;
	if( plane != NULL ){
		if( out != NULL ) *out = plane->transform ;
		return &plane->transform ;
	}
	if( ( polygon->mask & HZD_NODEREF_PTREE ) == 0 || polygon->treeNode == NULL ){
		return NULL ;
	}
	instance = HZD_FindCallbackEntry( polygon ) ;
	if( instance == NULL ){
		if( out != NULL ) *out = IdentityMatrix ;
		return NULL ;
	}
	if( out != NULL ) *out = instance->world ;
	return &instance->world ;
}

HZD_TRAP_INST *HZD_FindCallbackEntry( COL_POLY *polygon )
{
	COL_SURFACE_HIT const *hit ;
	int count ;

	if( COL_RayCheckFlag == 1 ) return COL_HitOwner ;
	if( COL_RayCheckFlag > 0 && COL_RayCheckFlag < 4 ){
		hit = SurfaceHits.hits ;
		count = SurfaceHits.count != NULL ? *SurfaceHits.count : 0 ;
		for( ; count > 0 ; count--, hit++ ){
			if( hit->polygon == polygon ) return hit->owner ;
		}
	}
	return NULL ;
}

void HZD_AddPtreeCallback( HZD_NODE_CALLBACK *entry, COL_POLY *polygon )
{
	COL_SURFACE_HIT const *hit ;
	HZD_TRAP_INST *instance ;
	int count ;

	if( COL_RayCheckFlag == 1 ){
		if( COL_HitOwner == NULL ){
			DBG_Printf( "#### _ptree->AddCallback failed", entry ) ;
			return ;
		}
		COL_AddTreeCallback( COL_HitOwner, &entry->callback ) ;
		return ;
	}
	hit = SurfaceHits.hits ;
	count = SurfaceHits.count != NULL ? *SurfaceHits.count : 0 ;
	for( ; count > 0 ; count--, hit++ ){
		if( hit->polygon == polygon ){
			instance = hit->owner ;
			COL_AddTreeCallback( instance, &entry->callback ) ;
			entry->matrix = instance->world ;
			entry->node_ref = polygon ;
		}
	}
}

void HZD_AddBoneCallback( HZD_NODE_CALLBACK *entry, COL_POLY *polygon )
{
	HZD_DYNPLANE *plane ;

	plane = NULL ;
	if( polygon->mask & HZD_NODEREF_BONE ) plane = polygon->dynamicPlane ;
	COL_AddCallback( plane, &entry->callback ) ;
	entry->matrix = plane->transform ;
	entry->node_ref = polygon ;
}

void HZD_AddNodeCallback( COL_POLY *polygon, HZD_NODE_CALLBACK *entry )
{
	if( ( polygon->mask & HZD_NODEREF_BONE ) != 0 && polygon->dynamicPlane != NULL ){
		HZD_AddBoneCallback( entry, polygon ) ;
		return ;
	}
	if( ( polygon->mask & HZD_NODEREF_PTREE ) != 0 && polygon->treeNode != NULL ){
		HZD_AddPtreeCallback( entry, polygon ) ;
	}
}
