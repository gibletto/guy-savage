#include "pc_runtime.h"
#include "mgs_type.h"
#include "libhzx.h"
#include "../libdg/libdg.h"
#include "native_callback.h"

#include <math.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "libgv.h"

static int hzd_break_trace_enabled( void )
{
	char const	*fromText ;
	char const	*toText ;
	u_int		from, to ;

	fromText = GS_Environment( "GS_TRACE_BREAKABLE_FROM" ) ;
	toText = GS_Environment( "GS_TRACE_BREAKABLE_TO" ) ;
	if( ( fromText == NULL ) || ( toText == NULL ) ) return 0 ;
	from = ( u_int )strtoul( fromText, NULL, 0 ) ;
	to = ( u_int )strtoul( toText, NULL, 0 ) ;
	return ( ACT_FrameCount >= from ) && ( ACT_FrameCount <= to ) ;
}

static void hzd_break_trace_plane( char const *phase, HZD_PLANE const *plane )
{
	if( !hzd_break_trace_enabled() ) return ;
	fprintf( stderr, "[breakable] frame=%u phase=%s plane=%p id=%08x group=%08x flags=%02x damage=%u durability=%u joint=%08x next=%p\n",
		ACT_FrameCount, phase, plane, plane->id, plane->group_key,
		plane->break_flags, plane->damage, plane->durability, plane->joint_id,
		plane->next ) ;
}

static const u_short WPN_DamageTable[ 256 ] = {
	100, 100, 100, 100, 100, 100, 100, 100,
	100, 100, 100, 100, 100, 100, 100, 100,
	100, 100, 100, 100, 100, 100, 100, 100,
	100, 100, 100, 100, 100, 100, 100, 100,
	100, 100, 100, 100, 100, 100, 100, 100,
	100, 100, 100, 100, 100, 100, 100, 100,
	100, 100, 100, 100, 100, 100, 100, 100,
	100, 100, 100, 100, 100, 100, 100, 100,
	100, 100, 100, 100, 100, 100, 100, 100,
	100, 100, 100, 100, 100, 100, 100, 100,
	100, 100, 100, 100, 100, 100, 100, 100,
	100, 100, 100, 100, 100, 100, 100, 100,
	100, 100, 100, 100, 100, 100, 100, 100,
} ;
static const u_short WPN_DefaultDamage = 0xffff ;

u_int HZD_BreakNodeCount ;
u_int HZD_BreakGroupCount ;
HZD_BREAK_GROUP HZD_BreakGroupTable[ HZD_BREAK_GROUP_CAPACITY ] ;
HZD_BREAK_NODE_INFO HZD_BreakNodeTable[ HZD_BREAK_NODE_CAPACITY ] ;
HZD_BREAK_HANDLER HZD_BreakCallback ;
u_int HZD_BreakDebugMark ;

void HZD_ForceBreakPlane( HZD_PLANE *pPlane )
{
	pPlane->break_flags |= HZD_BREAK_FLAG_BREAK ;
	HZD_ChangeHazard( pPlane ) ;
}

void HZD_ApplyChainDamage( HZD_PLANE *pPlane, HZD_BREAK_EVENT *pEvent )
{
	pEvent->damage = 0xffff ;
	HZD_AddDamage( pPlane, pEvent ) ;
}

void HZD_ApplyMaxDamage( HZD_PLANE *pPlane )
{
	HZD_BREAK_EVENT	event ;

	event.damage = 0xffff ;
	event.plane = pPlane ;
	HZD_AddDamage( pPlane, &event ) ;
}

int HZD_AddDamage( HZD_PLANE *pPlane, HZD_BREAK_EVENT *pEvent )
{
	u_short		oldDamage ;
	u_short		durability ;
	int			amount ;
	u_char		result ;

	hzd_break_trace_plane( "add-enter", pPlane ) ;

	if( ( pPlane->break_flags & ( HZD_BREAK_FLAG_BREAK | HZD_BREAK_FLAG_DETACHED ) ) != 0 ){
		DBG_Printf( "\tnode %08x already broken\n", pPlane->id ) ;
		return 2 ;
	}
	if( ( pPlane->flags2 & HZD_PLANE_NODAMAGE ) != 0 ) return 0 ;

	oldDamage = pPlane->damage ;
	durability = pPlane->durability ;
	amount = pEvent->damage ;

	if( amount < ( int )( 0xffff - oldDamage ) ){
		pPlane->damage = oldDamage + ( u_short )amount ;
	} else {
		pPlane->damage = 0xffff ;
	}

	DBG_Printf( "\tAddDamage ===== %d / %d \n", pPlane->damage, durability ) ;

	if( ( pPlane->damage < durability ) && ( amount != 0xffff ) ) return 0 ;

	pPlane->break_flags |= HZD_BREAK_FLAG_BREAK ;
	pEvent->confirm = 1 ;
	pEvent->transform = &pPlane->transform ;

	result = 0 ;
	if( HZD_BreakCallback != NULL ){
		if( GS_Environment( "GS_TRACE_BREAK_RENDER" ) != NULL ){
			fprintf( stderr,
				"[break-render] frame=%u phase=break-callback "
				"callback=%p valid=%d plane=%p\\n", ACT_FrameCount,
				( void const * )HZD_BreakCallback,
				GS_NativeCallbackIsExecutable( ( void const * )HZD_BreakCallback ),
				( void const * )pPlane ) ;
		}
		if( GS_NativeCallbackIsExecutable( ( void const * )HZD_BreakCallback ) )
		result = ( *HZD_BreakCallback )( pEvent ) ;
	}
	if( GS_Environment( "GS_TRACE_BREAK_RENDER" ) != NULL ){
		fprintf( stderr,
			"[break-render] frame=%u phase=break-callback-result "
			"result=%u confirm=%u\\n", ACT_FrameCount, result,
			pEvent->confirm ) ;
	}
	pEvent->confirm = result ;

	if( result == 4 ){
		pPlane->damage = oldDamage ;
		pEvent->confirm = 0 ;
		pPlane->break_flags &= ~HZD_BREAK_FLAG_BREAK ;
	} else if( result == 1 ){
		HZD_BreakChain( pPlane, pEvent ) ;
	}
	hzd_break_trace_plane( "add-exit", pPlane ) ;

	return 1 ;
}

void HZD_BreakChain( HZD_PLANE *pPlane, HZD_BREAK_EVENT *pEvent )
{
	HZD_PLANE	*pLink ;
	int			i ;

	for( i = 0 ; i < 15 ; i++ ){
		pLink = pPlane->extra_links[ i ] ;
		if( pLink == NULL ) continue ;
		if( ( pLink->flags2 & HZD_PLANE_JOINT_PRIMARY ) == 0 ) continue ;
		if( ( pLink->break_flags & ( HZD_BREAK_FLAG_BREAK | HZD_BREAK_FLAG_DETACHED ) ) != 0 ) continue ;

		pEvent->flags |= HZD_BRKEVT_CHAIN ;
		DBG_Printf( "########### BREAKCHAIN %08x (%d)\n", pLink->id, i ) ;
		pEvent->plane = pLink ;
		HZD_ApplyChainDamage( pLink, pEvent ) ;
	}
}

void HZD_PlaneBreak( COL_POLY *pPlane, void *pAttackCtx, u_char flag )
{
	if( hzd_break_trace_enabled() ){
		fprintf( stderr, "[breakable] frame=%u phase=force node=%p flag=%u\n",
			ACT_FrameCount, pPlane, flag ) ;
	}
	DBG_Printf( "HZD_PLANE::Break\n" ) ;

	HZD_ApplyWeaponDamage( pPlane, pAttackCtx, HZD_WEAPONID_FORCE, 3, flag ) ;
}

u_int HZD_ApplyWeaponDamage( COL_POLY *pNodeRef, void *pAttackCtx, u_int weaponId, u_char param4, u_char flags )
{
	HZD_BREAK_EVENT			event ;
	HZD_PLANE				*pTarget ;
	HZD_DYNPLANE			*dynamicPlane ;
	HZD_TRAP_INST			*pEntry ;
	HZD_BREAK_FUNC	breakFunc ;
	u_short					damage ;
	u_char					result ;

	if( hzd_break_trace_enabled() ){
		fprintf( stderr, "[breakable] frame=%u phase=weapon node=%p tag=%08x weapon=%u flags=%u\n",
			ACT_FrameCount, pNodeRef, pNodeRef != NULL ? pNodeRef->mask : 0,
			weaponId, flags ) ;
	}

	if( weaponId < 256 ){
		damage = WPN_DamageTable[ weaponId ] ;
	} else {
		damage = WPN_DefaultDamage ;
		if( weaponId != HZD_WEAPONID_FORCE ){
			DBG_Printf( "#### warning ! wrong weapon id %d\n", weaponId ) ;
		}
	}

	if( ( ( flags ^ 1 ) & 1 ) != 0 ){

		HZD_DamageEffectStub() ;
	}

	event.owner     = pAttackCtx ;
	event.node_ref  = pNodeRef ;
	event.damage    = damage ;
	event.weapon_id = weaponId ;
	event.hit_part  = param4 ;
	event.flags     = flags ;

	if( ( pNodeRef->mask & HZD_NODEREF_BONE ) != 0 ){

		dynamicPlane = pNodeRef->dynamicPlane ;
		if( dynamicPlane == NULL ) return 0 ;

		event.entry       = NULL ;
		event.plane       = NULL ;
		event.confirm     = ( u_char )( weaponId == HZD_WEAPONID_FORCE ) ;
		event.plane_id    = 0 ;
		memcpy( &event.child_count, &dynamicPlane->local.vertices[ 3 ].vx,
			sizeof( event.child_count ) ) ;
		event.child_count &= HZD_BREAK_CHILD_MASK ;
		event.group_key   = 0 ;

		result = 0 ;
		if( dynamicPlane->breakCallback != NULL ){
			if( GS_NativeCallbackIsExecutable( ( void const * )dynamicPlane->breakCallback ) )
			result = dynamicPlane->breakCallback( dynamicPlane->breakData, &event ) ;
		}
		if( result == 1 ){
			COL_DispatchCallbackList( dynamicPlane, HZD_EVT_INSIDE, &event ) ;
		}
		return result ;
	}

	if( ( pNodeRef->mask & HZD_NODEREF_PTREE ) == 0 ) return 0 ;

	pEntry = HZD_FindCallbackEntry( pNodeRef ) ;
	event.entry = pEntry ;

	if( ( pEntry != NULL ) && ( ( pEntry->transformFlags & HZD_DYNPLANE_XFORM_HAS_BREAKCB ) != 0 ) ){
		pTarget = pNodeRef->treeNode ;

		event.plane       = pTarget ;
		event.confirm     = 0 ;
		event.plane_id    = pTarget->id ;
		event.child_count = pTarget->break_flags & HZD_BREAK_CHILD_MASK ;
		event.group_key   = pTarget->group_key ;

		result = 0 ;
		breakFunc = pEntry->breakCallback ;
		if( breakFunc != NULL ){
			if( GS_NativeCallbackIsExecutable( ( void const * )breakFunc ) )
			result = breakFunc( pEntry->breakData, &event ) ;
		}
		if( ( result != 1 ) && ( result != 5 ) ) return result ;
		if( result == 5 ) event.flags |= HZD_BRKEVT_RETRY ;
		COL_DispatchPlaneCallbacks( pEntry, HZD_EVT_INSIDE, &event ) ;
		return result ;
	}

	if( ( pEntry != NULL ) && ( ( pEntry->transformFlags & HZD_DYNPLANE_XFORM_HAS_ADDDAMAGE ) == 0 ) ){
		return 0 ;
	}

	pTarget = pNodeRef->treeNode ;
	if( ( pTarget->break_flags & ( HZD_BREAK_FLAG_BREAK | HZD_BREAK_FLAG_DETACHED ) ) != 0 ) return 2 ;
	if( ( pTarget->flags2 & HZD_PLANE_JOINT_PRIMARY ) == 0 ) return 0 ;

	event.plane       = pTarget ;
	event.plane_id    = pTarget->id ;
	event.child_count = pTarget->break_flags & HZD_BREAK_CHILD_MASK ;
	event.group_key   = pTarget->group_key ;

	return HZD_AddDamage( pTarget, &event ) ;
}

void HZD_ResetPlaneState( HZD_PLANE *pPlane )
{
	u_int	flags2 ;

	flags2 = pPlane->flags2 ;
	pPlane->damage = 0 ;
	pPlane->break_flags &= ~( HZD_BREAK_FLAG_BREAK | HZD_BREAK_FLAG_DETACHED ) ;

	if( ( flags2 & HZD_PLANE_JOINT_ENABLE ) != 0 ){
		pPlane->flags2 = flags2 | HZD_PLANE_HASCHILD ;
	} else {
		pPlane->flags2 = flags2 & ~HZD_PLANE_HASCHILD ;
	}
}

void *HZD_ChangeHazard( HZD_PLANE *pPlane )
{
	u_char		flags ;
	HZD_PLANE	*pNext ;
	HZD_PLANE	*pParent ;
	HZD_PLANE	*pResult ;

	hzd_break_trace_plane( "hazard-enter", pPlane ) ;

	flags = pPlane->break_flags ;
	if( ( flags & HZD_BREAK_FLAG_DETACHED ) != 0 ){
		DBG_Printf( "%s : %08x : already broken\n", "ChangeHazard", pPlane->id ) ;
		return pPlane ;
	}
	if( ( flags & HZD_BREAK_FLAG_BREAK ) == 0 ){
		DBG_Printf( "%s : %08x : not broken?\n", "ChangeHazard", pPlane->id ) ;
		return pPlane ;
	}

	pNext = pPlane->next ;
	pPlane->damage = 0xffff ;
	pResult = pPlane ;

	if( ( pNext != NULL ) && ( ( pParent = pPlane->parent ) != NULL ) ){
		if( pParent->child_a == pPlane ){
			pParent->child_a = pNext ;
		} else {
			pParent->child_b = pNext ;
		}

		pNext->child_b = pPlane->child_b ;
		if( pPlane->child_b != NULL ){
			pPlane->child_b->parent = pNext ;
		}

		pNext->parent = pPlane->parent ;
		pNext->break_from = pPlane ;
		pNext->break_flags = ( pNext->break_flags & ~HZD_BREAK_CHILD_MASK ) |
			( ( ( pPlane->break_flags & HZD_BREAK_CHILD_MASK ) + 1 ) & HZD_BREAK_CHILD_MASK ) ;
		pNext->flags2 &= ~HZD_PLANE_HASCHILD ;

		flags = pPlane->break_flags ;
		pResult = pNext ;
	}

	pPlane->break_flags = flags | HZD_BREAK_FLAG_DETACHED ;
	HZD_BreakEffectStub() ;
	pPlane->flags2 |= HZD_PLANE_HASCHILD ;
	DBG_Printf( "ChangeHazard | ---- node %x is break now\n", pPlane->id ) ;
	COL_MarkPolyVisited( pPlane->id ) ;
	hzd_break_trace_plane( "hazard-exit", pPlane ) ;

	return pResult ;
}

int HZD_IsPlaneMaterialIdle( HZD_PLANE *pPlane )
{
	AN_MODEL_PART	*material ;

	material = pPlane->material ;
	if( material == NULL ) return 0 ;

	return ( material->flags & 3 ) == 0 ;
}

void HZD_ChangeBreakModel( HZD_PLANE *pPlane )
{
	HZD_PLANE	*pNext ;

	hzd_break_trace_plane( "model-enter", pPlane ) ;

	DBG_Printf( "\tChangeBreakModel : this = %08x, plane_num =%d\n", pPlane, pPlane->n_ptree ) ;

	if( ( pPlane->break_flags & HZD_BREAK_FLAG_BREAK ) == 0 ){
		DBG_Printf( "\twarning : !HZD_BREAK_FLAG_BREAK\n" ) ;
		return ;
	}

	if( pPlane->anim_model != NULL ){
		AN_EnableJoint( pPlane->anim_model, pPlane->joint_id ) ;
	}

	pNext = pPlane->next ;
	if( ( pNext != NULL ) && ( pNext->anim_model != NULL ) ){
		AN_DisableJoint( pNext->anim_model, pNext->joint_id ) ;
	}
	hzd_break_trace_plane( "model-exit", pPlane ) ;
}

void HZD_RestoreBreakModel( HZD_PLANE *pPlane )
{
	HZD_PLANE	*pParent ;
	HZD_PLANE	*pFrom ;

	pParent = pPlane->parent ;
	if( pParent == NULL ){
		DBG_Printf( "\twarning : RestoreBreakModel : pRef == NULL\n" ) ;
		return ;
	}

	pFrom = pPlane->break_from ;
	if( pFrom == NULL ){
		DBG_Printf( "\twarning : RestoreBreakModel : pBreakFrom == NULL\n" ) ;
		HZD_ResetPlaneState( pPlane ) ;
		return ;
	}

	if( pParent->child_a == pPlane ){
		pParent->child_a = pFrom ;
	} else {
		pParent->child_b = pFrom ;
	}
	if( pPlane->child_b != NULL ){
		pPlane->child_b->parent = pFrom ;
	}

	if( pPlane->anim_model == NULL ){
		DBG_Printf( "warning : RestoreBreakModel: pmdl = NULL\n" ) ;
		return ;
	}

	HZD_ResetPlaneState( pFrom ) ;
	HZD_RestoreEffectStub() ;
	AN_EnableJoint( pPlane->anim_model, pPlane->joint_id ) ;
	if( pFrom->anim_model != NULL ){
		AN_DisableJoint( pFrom->anim_model, pFrom->joint_id ) ;
	}
}

void HZD_ResetBreakGroups( void )
{
	HZD_BreakGroupCount = 0 ;
	memset( HZD_BreakGroupTable, 0, sizeof( HZD_BreakGroupTable ) ) ;
}

void HZD_BreakAllPlanes( void )
{
	HZD_BREAK_NODE_INFO	*pEntry ;
	HZD_PLANE			*pNode ;
	COL_POLY			*pTarget ;
	u_int				i ;

	pEntry = HZD_BreakNodeTable ;
	for( i = HZD_BreakNodeCount ; i != 0 ; i--, pEntry++ ){
		pNode = pEntry->plane ;
		if( pNode == NULL ) continue ;

		pTarget = pNode->ptree ;
		if( pTarget == NULL ) continue ;

		HZD_PlaneBreak( pTarget, NULL, 0 ) ;
	}
}

void HZD_BreakPlanesByGroup( int groupId, void *pContext )
{
	HZD_BREAK_NODE_INFO	*pEntry ;
	HZD_PLANE			*pNode ;
	COL_POLY			*pTarget ;
	u_int				i ;

	pEntry = HZD_BreakNodeTable ;
	for( i = HZD_BreakNodeCount ; i != 0 ; i--, pEntry++ ){
		pNode = pEntry->plane ;
		if( pNode == NULL ) continue ;
		if( ( int )pNode->id != groupId ) continue ;

		pTarget = pNode->ptree ;
		if( pTarget == NULL ) continue ;

		HZD_PlaneBreak( pTarget, pContext, 0 ) ;
	}
}

void HZD_DamageNearbyPlanes( float radius, FVECTOR *pos, u_int weaponId, u_char flag )
{
	HZD_BREAK_NODE_INFO	*pEntry ;
	COL_POLY			*pTarget ;
	FMATRIX				xform ;
	u_int				i ;

	pEntry = HZD_BreakNodeTable ;
	for( i = HZD_BreakNodeCount ; i != 0 ; i--, pEntry++ ){
		if( fabsf( pEntry->center.vx - pos->vx ) >= radius ) continue ;
		if( fabsf( pEntry->center.vy - pos->vy ) >= radius ) continue ;
		if( fabsf( pEntry->center.vz - pos->vz ) >= radius ) continue ;

		pTarget = pEntry->plane->ptree ;
		if( pTarget == NULL ) continue ;

		memset( &xform, 0, sizeof( xform ) ) ;
		xform.m[ 0 ][ 0 ] = 1.0F ;
		xform.m[ 1 ][ 1 ] = 1.0F ;
		xform.m[ 2 ][ 2 ] = 1.0F ;
		xform.m[ 3 ][ 0 ] = pEntry->center.vx - pos->vx ;
		xform.m[ 3 ][ 1 ] = pEntry->center.vy - pos->vy ;
		xform.m[ 3 ][ 2 ] = pEntry->center.vz - pos->vz ;
		xform.m[ 3 ][ 3 ] = 1.0F ;

		HZD_ApplyWeaponDamage( pTarget, &xform, weaponId, flag, 1 ) ;
	}
}

void HZD_BreakNearbyPlanes( float radius, FVECTOR *pos )
{
	HZD_BREAK_NODE_INFO	*pEntry ;
	COL_POLY			*pTarget ;
	FMATRIX				xform ;

	u_int				i ;

	pEntry = HZD_BreakNodeTable ;
	for( i = HZD_BreakNodeCount ; i != 0 ; i--, pEntry++ ){
		if( fabsf( pEntry->center.vx - pos->vx ) >= radius ) continue ;
		if( fabsf( pEntry->center.vy - pos->vy ) >= radius ) continue ;
		if( fabsf( pEntry->center.vz - pos->vz ) >= radius ) continue ;

		pTarget = pEntry->plane->ptree ;
		if( pTarget == NULL ) continue ;

		xform.m[ 0 ][ 0 ] = 1.0F ;  xform.m[ 0 ][ 1 ] = 0.0F ;  xform.m[ 0 ][ 2 ] = 0.0F ;  xform.m[ 0 ][ 3 ] = 0.0F ;
		xform.m[ 1 ][ 0 ] = 0.0F ;  xform.m[ 1 ][ 1 ] = 1.0F ;  xform.m[ 1 ][ 2 ] = 0.0F ;  xform.m[ 1 ][ 3 ] = 0.0F ;
		xform.m[ 2 ][ 0 ] = 0.0F ;  xform.m[ 2 ][ 1 ] = 0.0F ;  xform.m[ 2 ][ 2 ] = 1.0F ;  xform.m[ 2 ][ 3 ] = 0.0F ;
		xform.m[ 3 ][ 0 ] = pEntry->center.vx - pos->vx ;
		xform.m[ 3 ][ 1 ] = pEntry->center.vy - pos->vy ;
		xform.m[ 3 ][ 2 ] = pEntry->center.vz - pos->vz ;
		xform.m[ 3 ][ 3 ] = 1.0F ;
		HZD_PlaneBreak( pTarget, &xform, 1 ) ;
	}
}

void HZD_RegisterBreakNode( HZD_PLANE *plane )
{
	HZD_BREAK_GROUP *group ;
	HZD_BREAK_NODE_INFO *entry ;

	if( plane->ptree == NULL ){
		DBG_Printf( "warning : pplane == NULL\n" ) ;
		return ;
	}
	group = HZD_FindBreakGroup( ( int )plane->group_key ) ;
	if( HZD_BreakNodeCount >= HZD_BREAK_NODE_CAPACITY ||
		( group == NULL && HZD_BreakGroupCount >= HZD_BREAK_GROUP_CAPACITY ) ){
		DBG_Printf( "breakable table full\n" ) ;
		return ;
	}
	if( group == NULL ){
		group = &HZD_BreakGroupTable[ HZD_BreakGroupCount++ ] ;
		group->key = plane->group_key ;
		group->flags = 0xff ;
		group->reserved0a = 0 ;
	}
	group->count++ ;
	plane->durability = 0 ;
	plane->break_index = ( u_short )HZD_BreakNodeCount ;
	entry = &HZD_BreakNodeTable[ HZD_BreakNodeCount++ ] ;
	entry->plane = plane ;
	entry->center.vx = ( plane->bbox_min.vx + plane->bbox_max.vx ) * 0.5F ;
	entry->center.vy = ( plane->bbox_min.vy + plane->bbox_max.vy ) * 0.5F ;
	entry->center.vz = ( plane->bbox_min.vz + plane->bbox_max.vz ) * 0.5F ;
	entry->center.vw = 1.0F ;
}

void HZD_RemovePlaneBreakEntries( HZD_PLANE *removed )
{
	u_int readIndex, writeIndex = 0 ;
	HZD_PLANE *plane ;
	HZD_BREAK_GROUP *group ;
	if( removed == NULL ) return ;

	for( readIndex = 0; readIndex < HZD_BreakNodeCount; ++readIndex ){
		plane = HZD_BreakNodeTable[ readIndex ].plane ;
		if( plane == removed ){
			group = HZD_FindBreakGroup( (int)plane->group_key ) ;
			if( group != NULL && group->count != 0 ) --group->count ;
			continue ;
		}
		HZD_BreakNodeTable[ writeIndex ] = HZD_BreakNodeTable[ readIndex ] ;
		if( plane != NULL ) plane->break_index = (u_short)writeIndex ;
		++writeIndex ;
	}
	memset( HZD_BreakNodeTable + writeIndex, 0,
		( HZD_BreakNodeCount - writeIndex ) * sizeof( HZD_BreakNodeTable[ 0 ] ) ) ;
	HZD_BreakNodeCount = writeIndex ;
}

void HZD_RemoveNodeBreakEntries( HZD_NODE_RESOURCE *resource )
{
	u_int index ;
	for( index = 0; index < HZD_NodeCount( resource ); ++index ){
		HZD_RemovePlaneBreakEntries( HZD_NodeAt( resource, index ) ) ;
	}
}

HZD_BREAK_GROUP *HZD_FindBreakGroup( int groupId )
{
	HZD_BREAK_GROUP	*pGroup ;
	u_int			i ;

	pGroup = HZD_BreakGroupTable ;
	for( i = HZD_BreakGroupCount ; i != 0 ; i--, pGroup++ ){
		if( pGroup->key == ( u_int )groupId ) return pGroup ;
	}
	return NULL ;
}

int HZD_CheckRestoreTime( short breakIndex )
{
	( void )breakIndex ;
	return 0 ;
}

void HZD_BreakEffectStub( void )
{
}

void HZD_RestoreEffectStub( void )
{
}

void HZD_RestoreBreakFlag( void )
{
	HZD_BREAK_NODE_INFO	*pEntry ;
	HZD_PLANE			*pNode ;
	u_int				i ;

	DBG_Printf( "###########################################\n" ) ;
	DBG_Printf( "Restore Break Flag %4d\n", HZD_BreakNodeCount ) ;
	DBG_Printf( "OFFSET             %4d / %4d\n", HZD_BreakDebugMark, ( HZD_BreakDebugMark & 0x7ffffff ) >> 4 ) ;
	DBG_Printf( "###########################################\n" ) ;

	pEntry = HZD_BreakNodeTable ;
	i = HZD_BreakNodeCount ;
	if( i != 0 ){
		do {
			pNode = pEntry->plane ;
			pEntry++ ;

			if( pNode == NULL ){
				DBG_Printf( "#### RestoreBreakFlag failed. pnode = NULL\n" ) ;
			} else if( HZD_CheckRestoreTime( pNode->break_index ) ){
				DBG_Printf( "Restore break : pnode->u16BreakIndex = %4d, 0x%08x\n", pNode->break_index, pNode->id ) ;
				pNode->break_flags |= HZD_BREAK_FLAG_BREAK ;
				HZD_ChangeBreakModel( pNode ) ;
				HZD_ChangeHazard( pNode ) ;
			} else {
				DBG_Printf( "    not break : pnode->u16BreakIndex = %4d, 0x%08x\n", pNode->break_index, pNode->id ) ;
			}
		} while( --i != 0 ) ;
	}
}

u_char HZD_DefaultBreakCallback( HZD_BREAK_EVENT *pBreakEvent )
{
	DBG_Printf( "DefaultBreakCallback %d\n", pBreakEvent->confirm ) ;
	if( pBreakEvent->confirm == 1 ){
		HZD_ChangeHazard( pBreakEvent->plane ) ;
		HZD_ChangeBreakModel( pBreakEvent->plane ) ;
	}
	DBG_Printf( "DefaultBreakCallback End\n" ) ;
	return pBreakEvent->confirm ;
}

void HZD_DamageEffectStub( void )
{
}
