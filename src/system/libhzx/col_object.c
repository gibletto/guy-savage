#include "pc_runtime.h"
#include "mgs_type.h"
#include "libhzx.h"
#include "../libgv/libgv.h"
#include "../libgv/native_handle.h"
#include "../../game/camera.h"
#include <string.h>
#include "pc_io.h"
#include <math.h>

#include <stdio.h>
#include <stdlib.h>
#include "game.h"

static ACT_NODE COL_PoolBase;

#define COL_PAIR_GROUPS 4
#define COL_PAIR_MAX_DISTANCE 3.40282e38f

typedef struct _COL_NEAREST_PAIR {
	float distance ;
	COL_OBJ *self ;
	COL_OBJ *other ;
} COL_NEAREST_PAIR ;

static void update_collision( void *object )
{
	( void )object ;
	COL_UpdateEntry() ;
}

ACT_VTABLE const COL_UpdateVtable = {
	.destroy = ACT_ConstructType_1BF0,
	.update = update_collision
} ;

static qword const	COL_InitVf0Vector = { 0, 0, 0, 0x3F800000 } ;

static int	COL_NativeTraceInitialized ;
static int	COL_NativeTraceEnabled ;
static u_int	COL_NativeTraceFrom ;
static u_int	COL_NativeTraceTo ;
static u_int	COL_NativeTraceLimit ;
static u_int	COL_NativeTraceCount ;

static void COL_NativeTraceInit( void )
{
	char const *fromText, *toText, *limitText ;

	if( COL_NativeTraceInitialized != 0 ) return ;
	COL_NativeTraceInitialized = 1 ;
	COL_NativeTraceEnabled = GS_Environment( "GS_TRACE_COLLISION_RUNTIME" ) != NULL ;
	fromText = GS_Environment( "GS_TRACE_COLLISION_RUNTIME_FROM" ) ;
	toText = GS_Environment( "GS_TRACE_COLLISION_RUNTIME_TO" ) ;
	limitText = GS_Environment( "GS_TRACE_COLLISION_RUNTIME_LIMIT" ) ;
	COL_NativeTraceFrom = fromText != NULL ?
		( u_int )strtoul( fromText, NULL, 0 ) : 0 ;
	COL_NativeTraceTo = toText != NULL ?
		( u_int )strtoul( toText, NULL, 0 ) : 0xffffffffU ;
	COL_NativeTraceLimit = limitText != NULL ?
		( u_int )strtoul( limitText, NULL, 0 ) : 2048U ;
	if( COL_NativeTraceLimit == 0 ) COL_NativeTraceEnabled = 0 ;
}

static int COL_NativeTraceTake( void )
{
	COL_NativeTraceInit() ;
	if( COL_NativeTraceEnabled == 0 ||
	    ACT_FrameCount < COL_NativeTraceFrom ||
	    ACT_FrameCount > COL_NativeTraceTo ||
	    COL_NativeTraceCount >= COL_NativeTraceLimit ) return 0 ;
	COL_NativeTraceCount++ ;
	return 1 ;
}

static int COL_NativeTraceRelevant( COL_OBJ const *obj )
{
	return obj != NULL &&
		( ( obj->category >= 3 && obj->category <= 7 ) ||
		  obj->group_id == 0x00000200U ) ;
}

static int COL_NativeTracePairRelevant( COL_OBJ const *self,
	COL_OBJ const *other )
{
	if( other == NULL ) return COL_NativeTraceRelevant( self ) ;
	if( self->group_id == 0x00000200U ||
	    other->group_id == 0x00000200U ) return 1 ;
	return ( self->category == 3 && other->category >= 4 ) ||
		( other->category == 3 && self->category >= 4 ) ;
}

static u_int COL_NativeTraceHandleGeneration( u_long64 handle )
{
	return ( u_int )( handle >> 32 ) ;
}

static void COL_NativeTracePairLine( char const *event,
	COL_OBJ const *self, COL_OBJ const *other, int listA, int listB,
	int result )
{
	if( !COL_NativeTraceRelevant( self ) &&
	    !COL_NativeTraceRelevant( other ) ) return ;
	if( !COL_NativeTraceTake() ) return ;
	fprintf( stderr,
		"[collision-trace] frame=%u event=%s listA=%d listB=%d result=%d "
		"self=(cat=%u kind=%u shape=%u mode=%u group=%08x sub=%u var=%u "
		"pri=%u ff=%08x fl=%08x hid=%08x pos=%g,%g,%g "
		"cap=%g,%g,%g:%g,%g,%g r=%g) "
		"other=(cat=%u kind=%u shape=%u mode=%u group=%08x sub=%u var=%u "
		"pri=%u ff=%08x fl=%08x hid=%08x pos=%g,%g,%g "
		"cap=%g,%g,%g:%g,%g,%g r=%g)\n",
		ACT_FrameCount, event, listA, listB, result,
		self != NULL ? self->category : 0,
		self != NULL ? self->kind : 0,
		self != NULL ? self->shape : 0,
		self != NULL ? self->mode : 0,
		self != NULL ? self->group_id : 0,
		self != NULL ? self->sub_id : 0,
		self != NULL ? self->variant_id : 0,
		self != NULL ? self->priority : 0,
		self != NULL ? self->frame_flags : 0,
		self != NULL ? self->flags : 0,
		self != NULL ? COL_NativeTraceHandleGeneration( self->self_handle ) : 0,
		self != NULL ? self->xform.m[ 3 ][ 0 ] : 0.0F,
		self != NULL ? self->xform.m[ 3 ][ 1 ] : 0.0F,
		self != NULL ? self->xform.m[ 3 ][ 2 ] : 0.0F,
		self != NULL ? self->capsule_p0.vx : 0.0F,
		self != NULL ? self->capsule_p0.vy : 0.0F,
		self != NULL ? self->capsule_p0.vz : 0.0F,
		self != NULL ? self->capsule_p1.vx : 0.0F,
		self != NULL ? self->capsule_p1.vy : 0.0F,
		self != NULL ? self->capsule_p1.vz : 0.0F,
		self != NULL ? self->radius : 0.0F,
		other != NULL ? other->category : 0,
		other != NULL ? other->kind : 0,
		other != NULL ? other->shape : 0,
		other != NULL ? other->mode : 0,
		other != NULL ? other->group_id : 0,
		other != NULL ? other->sub_id : 0,
		other != NULL ? other->variant_id : 0,
		other != NULL ? other->priority : 0,
		other != NULL ? other->frame_flags : 0,
		other != NULL ? other->flags : 0,
		other != NULL ? COL_NativeTraceHandleGeneration( other->self_handle ) : 0,
		other != NULL ? other->xform.m[ 3 ][ 0 ] : 0.0F,
		other != NULL ? other->xform.m[ 3 ][ 1 ] : 0.0F,
		other != NULL ? other->xform.m[ 3 ][ 2 ] : 0.0F,
		other != NULL ? other->capsule_p0.vx : 0.0F,
		other != NULL ? other->capsule_p0.vy : 0.0F,
		other != NULL ? other->capsule_p0.vz : 0.0F,
		other != NULL ? other->capsule_p1.vx : 0.0F,
		other != NULL ? other->capsule_p1.vy : 0.0F,
		other != NULL ? other->capsule_p1.vz : 0.0F,
		other != NULL ? other->radius : 0.0F ) ;
	fflush( stderr ) ;
}

void COL_NativeTraceUpdateEntry( void )
{
	if( !COL_NativeTraceTake() ) return ;
	fprintf( stderr,
		"[collision-trace] frame=%u event=COL_UpdateEntry gate=%02x parity=%u "
		"pool-table-bound=%u\n", ACT_FrameCount,
		ACT_PauseMask, COL_FrameParity, COL_PoolBase.vtable != NULL ) ;
	fflush( stderr ) ;
}

void COL_NativeTracePair( char const *event, COL_OBJ const *self,
	COL_OBJ const *other, int listA, int listB, int result )
{
	if( listA >= 0 && listB >= 0 &&
	    !COL_NativeTracePairRelevant( self, other ) ) return ;
	COL_NativeTracePairLine( event, self, other, listA, listB, result ) ;
}

void COL_NativeTraceCallback( char const *callback, COL_OBJ const *self,
	COL_OBJ const *other )
{
	COL_NativeTracePairLine( callback, self, other, -1, -1, -1 ) ;
}

void COL_NativeTraceCallbackResult( char const *callback,
	COL_OBJ const *self, COL_OBJ const *other )
{
	COL_NativeTracePairLine( callback, self, other, -1, -1, 0 ) ;
}

void COL_NativeTraceObject( char const *event, COL_OBJ const *obj )
{
	COL_NativeTracePairLine( event, obj, NULL, -1, -1, -1 ) ;
}

COL_OBJ		COL_ObjectListSentinel[ 8 ] ;
COL_OBJ		*COL_ObjectListHead[ 8 ] ;
u_int		COL_FrameParity ;
u_long64	COL_ObjectSerial ;
u_int		COL_HitFrameParity ;

void COL_SetParams( float damageAmount, COL_OBJ *obj, u_long64 targetHandle, u_long64 selfHandle, u_char category, u_char kind, u_char mode, u_char shape, u_int groupId, u_int flags, u_int attackAttributes, u_char subId, u_char variantId, u_char priority, u_int exclusionId, u_int exclusionGroup, u_int extraId )
{
	obj->self_handle = selfHandle ;
	obj->saved_category = category ;
	obj->target_handle = targetHandle ;
	obj->category = category ;
	obj->saved_target_handle = 0 ;

	obj->kind = ( kind < 7 ) ? kind : 0 ;
	obj->mode = ( mode < 4 ) ? mode : 3 ;
	obj->saved_mode = obj->mode ;
	obj->shape = ( shape < 7 ) ? shape : 0 ;

	obj->group_id = groupId ;
	obj->sub_id = ( subId < 0x12 ) ? subId : 0x11 ;
	obj->damage = damageAmount ;
	obj->variant_id = ( variantId < 0x1a ) ? variantId : 0 ;
	obj->extra_id = extraId ;
	obj->priority = priority ;
	obj->exclusionGroup = exclusionGroup ;

	obj->flags = 0 ;
	obj->exclusionId = exclusionId ;
	COL_SetFlags( obj, flags ) ;

	obj->attackSubAttributes = 0 ;
	obj->ignoredAttackAttributes = 0 ;
	obj->attackAttributes = attackAttributes ;
}

void COL_ConstructObject( COL_OBJ *obj )
{
	COL_InitObject( obj ) ;
	obj->handle = GS_HandleRegisterCollision( obj ) ;
}

COL_OBJ *COL_ResolveHandle( u_long64 handle )
{
	return GS_HandleResolveCollision( handle ) ;
}

int COL_IsHandleValid( u_long64 handle )
{
	return COL_ResolveHandle( handle ) != NULL ;
}

int COL_IsObjectValid( COL_OBJ const *object )
{
	return GS_HandleHasCollision( object ) ;
}

void COL_DestroyObject( COL_OBJ *obj, u_long flags )
{
	GS_HandleRetire( obj->handle, obj ) ;
	if( obj->shape_extra != NULL ){
		MEM_Free( obj->shape_extra ) ;
	}
	if( obj->hit_history != NULL ){
		MEM_Free( obj->hit_history ) ;
	}
	COL_UnlinkObject( obj ) ;

	obj->handle = 0 ;
	if( flags & 1 ){
		MEM_Free( obj ) ;
	}
}

void COL_ResetLists( void )
{
	int	i ;

	for( i = 0 ; i < 8 ; i++ ){
		COL_ObjectListSentinel[ i ].list_next[ 0 ] = NULL ;
		COL_ObjectListSentinel[ i ].list_next[ 1 ] = NULL ;
		COL_ObjectListHead[ i ] = NULL ;
	}
}

void COL_LinkObject( COL_OBJ *obj, u_int listSel )
{
	u_int		dir ;
	u_int		category ;
	COL_OBJ		*prev ;
	COL_OBJ		*cur ;

	category = obj->category ;
	dir = listSel & 1 ;

	if( category < 8 ){
		if( obj->link_flags & COL_LINK_INLIST ){
			DBG_Printf( "@@@@@@@@@@@@@ already used\n" ) ;
			return ;
		}

		if( COL_ObjectListSentinel[ category ].list_next[ dir ] == NULL ){
			obj->list_next[ dir ] = NULL ;
			COL_ObjectListSentinel[ category ].list_next[ dir ] = obj ;
		}
		else{
			COL_ListReset( category ) ;
			prev = &COL_ObjectListSentinel[ category ] ;

			for( ;; ){
				cur = COL_ListNext( category, dir ) ;
				if( cur == NULL ){
					break ;
				}
				if( obj->priority >= cur->priority ){
					obj->list_next[ dir ] = prev->list_next[ dir ] ;
					prev->list_next[ dir ] = obj ;
					break ;
				}
				if( cur->list_next[ dir ] == NULL ){
					obj->list_next[ dir ] = NULL ;
					cur->list_next[ dir ] = obj ;
					break ;
				}
				prev = cur ;
			}
			COL_ListReset( category ) ;
		}
		obj->link_flags |= COL_LINK_INLIST ;
	}
}

void COL_UnlinkObject( COL_OBJ *obj )
{
	u_int		category ;
	COL_OBJ		*prev ;
	COL_OBJ		*cur ;

	category = obj->category ;
	if( category >= 8 ) return ;
	if( !( obj->link_flags & COL_LINK_INLIST ) ) return ;

	COL_ListReset( category ) ;
	prev = &COL_ObjectListSentinel[ category ] ;
	for( ;; ){
		cur = COL_ListNext( category, 0 ) ;
		if( cur == NULL ) break ;
		if( cur == obj ) break ;
		prev = cur ;
	}
	if( cur == obj ){
		prev->list_next[ 0 ] = obj->list_next[ 0 ] ;
		obj->link_flags &= ~COL_LINK_INLIST ;
	}

	category = obj->category ;
	COL_ListReset( category ) ;
	prev = &COL_ObjectListSentinel[ category ] ;
	for( ;; ){
		cur = COL_ListNext( category, 1 ) ;
		if( cur == NULL ) return ;
		if( cur == obj ) break ;
		prev = cur ;
	}
	prev->list_next[ 1 ] = obj->list_next[ 1 ] ;
	obj->link_flags &= ~COL_LINK_INLIST ;
}

COL_OBJ *COL_ListNext( int listId, int dir )
{
	COL_OBJ	*next ;

	next = COL_ObjectListHead[ listId ]->list_next[ dir ] ;
	COL_ObjectListHead[ listId ] = next ;
	return next ;
}

void COL_ListReset( u_int listId )
{
	if( listId < 8 ){
		COL_ObjectListHead[ listId ] = &COL_ObjectListSentinel[ listId ] ;
	}
}

void COL_ListResetSlot( u_int listId, int dir )
{
	if( listId < 8 ){
		COL_ObjectListHead[ listId ] = &COL_ObjectListSentinel[ listId ] ;
		COL_ObjectListSentinel[ listId ].list_next[ dir ] = NULL ;
	}
}

void COL_InitObject( COL_OBJ *obj )
{
	obj->list_next[ 0 ] = NULL ;
	obj->list_next[ 1 ] = NULL ;
	obj->target_handle = 0 ;
	obj->saved_target_handle = 0 ;
	obj->link_flags = 0 ;
	obj->frame_flags = COL_FRAME_DISABLED ;
	obj->category = 0 ;
	obj->saved_category = 0 ;
	obj->kind = 0 ;
	obj->shape = 0 ;
	obj->mode = 3 ;
	obj->saved_mode = 3 ;
	obj->priority = 0x80 ;
	obj->flags = 0 ;
	obj->exclusionId = 0 ;
	obj->exclusionGroup = 0xffffffff ;
	obj->self_handle = 0 ;
	obj->best_match = NULL ;

	memset( &obj->xform, 0, sizeof( obj->xform ) ) ;
	obj->xform.m[ 0 ][ 0 ] = 1.0f ;
	obj->xform.m[ 1 ][ 1 ] = 1.0f ;
	obj->xform.m[ 2 ][ 2 ] = 1.0f ;
	obj->xform.m[ 3 ][ 3 ] = 1.0f ;

	memcpy( &obj->world_pos, COL_InitVf0Vector, sizeof( qword ) ) ;
	obj->damage = 0.0f ;
	obj->hit_priority_time = 120.0f ;
	obj->hit_duration = 0.5f ;
	obj->hit_count = 1 ;
	memcpy( &obj->prev_pos, COL_InitVf0Vector, sizeof( qword ) ) ;
	obj->radius = 0.0f ;
	memcpy( &obj->capsule_p0, COL_InitVf0Vector, sizeof( qword ) ) ;
	memcpy( &obj->capsule_p1, COL_InitVf0Vector, sizeof( qword ) ) ;
	obj->group_id = 0 ;
	obj->sub_id = 0 ;
	obj->variant_id = 0 ;
	obj->extra_id = 0 ;
	memcpy( &obj->sweep_dir, COL_InitVf0Vector, sizeof( qword ) ) ;
	memcpy( &obj->hitDirection, COL_InitVf0Vector, sizeof( qword ) ) ;
	memcpy( &obj->contact_point, COL_InitVf0Vector, sizeof( qword ) ) ;

	obj->ownerHandle = 0 ;
	obj->candidate_owner_handle = 0 ;
	obj->damageTag = 0 ;
	obj->effectTag = 0 ;
	obj->shape_extra = NULL ;
	obj->hit_history = NULL ;
	obj->callback = NULL ;

	obj->damageState = NULL ;
	COL_ClearHitLinks( obj ) ;
}

void COL_Init( void )
{
	COL_FrameParity = 0 ;
	COL_HitFrameParity = 0 ;
	COL_ResetLists() ;

	COL_ObjectSerial = 1 ;
	ACT_ResetSearchState() ;
	COL_ResetHitBuffer() ;
}

u_long64 COL_NextSerial( void )
{
	return COL_ObjectSerial++ ;
}

u_int COL_ClampCategory( u_char val )
{
	return ( val < 3 ) ? val : 3 ;
}

void COL_CreateObjectA( float damageAmount, COL_OBJ *obj, FMATRIX const *xformSrc, u_long64 targetHandle, u_long64 selfHandle, u_char kind, u_char mode, u_char shape, u_int groupId, u_int flags, u_char subId, u_char variantId, void ( *hitCallback )( COL_OBJ *self, COL_OBJ *other ), u_char priority, u_int exclusionId, u_int exclusionGroup, u_int extraId )
{
	u_int	category ;

	COL_InitObject( obj ) ;
	obj->callback = hitCallback ;

	if( kind > 2 ) kind = 0 ;
	category = COL_ClampCategory( mode ) ;

	COL_SetParams( damageAmount, obj, targetHandle, selfHandle, category, kind, mode, shape, groupId,
		flags, 0, subId, variantId, priority, exclusionId, exclusionGroup, extraId ) ;

	obj->frame_flags &= ~COL_FRAME_DISABLED ;
	COL_SetTransform( obj, xformSrc ) ;
}

void COL_CreateAndAttach( float duration, COL_OBJ *obj, FMATRIX const *xformSrc, u_long64 targetHandle, u_long64 selfHandle, u_char mode, u_char shape, u_int groupId, u_int flags, u_char subId, u_char variantId, u_int hitCount, void ( *hitCallback )( COL_OBJ *self, COL_OBJ *other ), u_char priority, u_int exclusionId, u_int exclusionGroup )
{
	COL_CreateObjectA( 0.0f, obj, xformSrc, targetHandle, selfHandle, 1, mode, shape, groupId,
		flags, subId, variantId, hitCallback, priority, exclusionId, exclusionGroup, 0 ) ;
	COL_SetHitPriority( duration, obj, hitCount ) ;
}

void COL_CreateObjectB( float duration, COL_OBJ *obj, FMATRIX const *xformSrc, u_long64 targetHandle, u_long64 selfHandle, u_char kind, u_char mode, u_char shape, u_int groupId, u_int flags, u_char subId, u_char variantId, u_int hitCount, void ( *hitCallback )( COL_OBJ *self, COL_OBJ *other ), u_char priority, u_int exclusionId, u_int exclusionGroup, u_int extraId )
{
	u_char	category ;

	COL_InitObject( obj ) ;
	obj->callback = hitCallback ;
	if( kind != 6 && hitCallback == NULL ){
		obj->callback = COL_InvokeLayerCallback ;
	}

	if( kind < 3 || kind > 6 ) kind = 3 ;
	category = ( mode < 4 ) ? ( mode + 4 ) : 7 ;

	COL_SetParams( 0.0f, obj, targetHandle, selfHandle, category, kind, mode, shape, groupId,
		flags, 0, subId, variantId, priority, exclusionId, exclusionGroup, extraId ) ;

	obj->frame_flags &= ~COL_FRAME_DISABLED ;
	COL_SetTransform( obj, xformSrc ) ;
	COL_SetHitPriority( duration, obj, hitCount ) ;
	COL_LinkObject( obj, 0 ) ;
}

void COL_SetTransform( COL_OBJ *obj, FMATRIX const *xformSrc )
{
	FVECTOR	raisedPos ;

	if( obj->shape == COL_SHAPE_SWEPT ){
		raisedPos = xformSrc->row[ 3 ] ;
		raisedPos.vz += 0.5f ;
		COL_SetPositionSwept( obj, &xformSrc->row[ 3 ], &raisedPos ) ;
	}
	else if( obj->shape == COL_SHAPE_SEGMENT ){
		raisedPos = xformSrc->row[ 3 ] ;
		raisedPos.vz += 0.5f ;
		COL_SetCapsuleShape( 1.0f, obj, &xformSrc->row[ 3 ], &raisedPos ) ;
	}
	else{
		obj->xform.row[ 0 ] = xformSrc->row[ 0 ] ;
		obj->xform.row[ 1 ] = xformSrc->row[ 1 ] ;
		obj->xform.row[ 2 ] = xformSrc->row[ 2 ] ;
		obj->xform.row[ 3 ] = xformSrc->row[ 3 ] ;
		obj->xform.m[ 3 ][ 3 ] = 1.0f ;
	}

	obj->world_pos = xformSrc->row[ 3 ] ;
	obj->world_pos.vw = 1.0f ;
}

void COL_SetOwner( COL_OBJ *obj, u_long64 ownerHandle )
{
	obj->ownerHandle = ownerHandle ;
	obj->flags |= COL_FLAG_OWNED ;
	if( obj->kind < 3 ){
		COL_LinkObject( obj, COL_FrameParity ) ;
	}
}

void COL_ClearOwner( COL_OBJ *obj )
{
	obj->ownerHandle = 0 ;
	obj->flags &= ~COL_FLAG_OWNED ;
	if( obj->kind < 3 ){
		obj->category = obj->saved_category ;
		obj->mode = obj->saved_mode ;
		COL_LinkObject( obj, COL_FrameParity ) ;
	}
}

void COL_SetShape( COL_OBJ *obj, u_char shape )
{
	if( obj->kind < 3 && shape < 4 ){
		obj->category = COL_ClampCategory( shape ) ;
		obj->mode = shape ;
		obj->flags &= ~COL_FLAG_OWNED ;
		obj->ownerHandle = 0 ;
		if( obj->kind < 3 ){
			COL_LinkObject( obj, COL_FrameParity ) ;
		}
	}
}

static u_int COL_TestPair( COL_OBJ *self, COL_OBJ *other,
	COL_NEAREST_PAIR *nearest )
{
	int		isKind1, isKind0, isKind2 ;
	float	dx, dy, dz, dist ;

	if( self->target_handle != 0 && self->target_handle == other->target_handle ) return 0 ;

	if( self->flags & COL_FLAG_OWNED ){
		if( other->handle != self->ownerHandle ) return 0 ;
	}

	if( ( int )self->exclusionGroup >= 0 ){
		if( self->exclusionGroup == other->exclusionGroup ) return 0 ;
	}

	if( self->exclusionId != 0 ){
		if( self->exclusionId == other->exclusionId ) return 0 ;
	}

	if( ( self->group_id & COL_GROUPID_RESERVED_800 ) && ( other->flags & COL_FLAG_RESERVED_10000 ) ) return 0 ;

	isKind1 = FALSE ;
	isKind0 = FALSE ;
	isKind2 = FALSE ;

	if( self->kind == 1 ){
		isKind1 = TRUE ;
		if( other->kind != 4 && other->kind != 5 ) return 0 ;
	}
	else if( self->kind == 0 ){
		if( other->kind != 3 ){
			if( other->kind != 4 ) return 0 ;
			if( other->flags & COL_FLAG_RESERVED_800000 ) return 0 ;
		}
		if( self->mode == other->mode ){
			if( self->mode != 3 ) return 0 ;
		}
		if( ( other->flags & COL_FLAG_JOINED_ONESIDE ) && !( self->flags & COL_FLAG_JOINED_ONESIDE ) ) return 0 ;
		isKind0 = TRUE ;
	}
	else if( self->kind == 2 ){
		if( other->kind != 6 ) return 0 ;
		if( other->frame_flags & COL_FRAME_RESERVED1 ) return 0 ;
		if( self->frame_flags & COL_FRAME_HIT_LINKED ) return 0 ;
		isKind2 = TRUE ;
	}

	if( !COL_TestShapePair( self, other ) ) return 0 ;

	if( isKind2 ){
		if( self->link_flags & COL_LINK_HAS_EYEPOS ){
			dx = self->traceMatrix.row[ 3 ].vx - other->xform.m[ 3 ][ 0 ] ;
			dy = self->traceMatrix.row[ 3 ].vy - other->xform.m[ 3 ][ 1 ] ;
			dz = self->traceMatrix.row[ 3 ].vz - other->xform.m[ 3 ][ 2 ] ;
		}
		else{
			dx = self->xform.m[ 3 ][ 0 ] - other->xform.m[ 3 ][ 0 ] ;
			dy = self->xform.m[ 3 ][ 1 ] - other->xform.m[ 3 ][ 1 ] ;
			dz = self->xform.m[ 3 ][ 2 ] - other->xform.m[ 3 ][ 2 ] ;
		}

		dist = dx * dx + dy * dy + dz * dz ;
		if( dist < nearest->distance ){
			nearest->distance = dist ;
			nearest->other = other ;
			nearest->self = self ;
		}
		return 1 ;
	}

	if( !isKind1 && !isKind0 ) return 0 ;

	if( isKind1 ){
		if( self->best_match == NULL || self->best_match->priority <= other->priority ){
			self->best_match = other ;
		}
		if( other->best_match == NULL || other->best_match->priority <= self->priority ){
			other->best_match = self ;
		}
	}

	if( other->flags & COL_FLAG_SUPPRESS_OTHER ){
		if( other->callback != NULL ) other->callback( self, other ) ;
		return 1 ;
	}

	if( other->callback != NULL ) other->callback( self, other ) ;
	if( self->callback != NULL ) self->callback( self, other ) ;
	return 1 ;
}

static void COL_TestGroupPair( u_int listA, u_int listB,
	COL_NEAREST_PAIR nearest[ COL_PAIR_GROUPS ] )
{
	int		category ;
	COL_OBJ	*self ;
	COL_OBJ	*other ;

	category = listB - 4 ;

	COL_ListReset( listA ) ;
	for( self = COL_ListNext( listA, COL_FrameParity ) ; self != NULL ; self = COL_ListNext( listA, COL_FrameParity ) ){
		if( self->frame_flags & COL_FRAME_DISABLED ){
			COL_NativeTracePair( "pair-skip-self-disabled", self, NULL,
				listA, listB, -1 ) ;
			continue ;
		}

		COL_ListReset( listB ) ;
		for( other = COL_ListNext( listB, 0 ) ; other != NULL ; other = COL_ListNext( listB, 0 ) ){
			if( other->frame_flags & COL_FRAME_DISABLED ){
				COL_NativeTracePair( "pair-skip-other-disabled", self, other,
					listA, listB, -1 ) ;
				continue ;
			}
			{
				u_int result = COL_TestPair( self, other, &nearest[ category ] ) ;
				COL_NativeTracePair( "pair-result", self, other, listA, listB,
					(int )result ) ;
			}
		}
	}
}

void COL_Update( void )
{
	COL_NEAREST_PAIR nearest[ COL_PAIR_GROUPS ] ;
	COL_OBJ	*cur ;
	COL_OBJ	*self ;
	COL_OBJ	*other ;
	int		category ;
	int		i ;

	COL_ResolveNearestHit() ;
	if( ACT_PauseMask & 5 ) return ;

	if( ( ( CAM_ViewState.flags3 | CAM_ViewState.flags2 ) & 0x8 ) == 0 &&
		( ( CAM_ViewState.flags3 | CAM_ViewState.flags2 ) & 0x10000000 ) == 0 ){
		STG_IsLoadBusy() ;
	}

	for( category = 0 ; category < 4 ; category++ ){
		COL_ListReset( category ) ;
		for( cur = COL_ListNext( category, COL_FrameParity ) ; cur != NULL ; cur = COL_ListNext( category, COL_FrameParity ) ){
			if( cur->flags & COL_FLAG_SWEEP ){
				cur->sweep_dir.vx = cur->xform.m[ 3 ][ 0 ] - cur->world_pos.vx ;
				cur->sweep_dir.vy = cur->xform.m[ 3 ][ 1 ] - cur->world_pos.vy ;
				cur->sweep_dir.vz = cur->xform.m[ 3 ][ 2 ] - cur->world_pos.vz ;
			}
			cur->link_flags &= 0xff00ffff ;
			cur->frame_flags &= 0x000fffff ;
		}
	}

	for( category = 4 ; category < 8 ; category++ ){
		COL_ListReset( category ) ;
		for( cur = COL_ListNext( category, 0 ) ; cur != NULL ; cur = COL_ListNext( category, 0 ) ){
			if( cur->flags & COL_FLAG_SWEEP ){
				cur->sweep_dir.vx = cur->xform.m[ 3 ][ 0 ] - cur->world_pos.vx ;
				cur->sweep_dir.vy = cur->xform.m[ 3 ][ 1 ] - cur->world_pos.vy ;
				cur->sweep_dir.vz = cur->xform.m[ 3 ][ 2 ] - cur->world_pos.vz ;
			}
			cur->link_flags &= 0xff00ffff ;
			cur->frame_flags &= 0x000fffff ;
			cur->best_match = NULL ;

			COL_AdvanceHitHistory( cur ) ;
		}
	}

	for( i = 0 ; i < COL_PAIR_GROUPS ; i++ ){
		nearest[ i ].distance = COL_PAIR_MAX_DISTANCE ;
		nearest[ i ].self = NULL ;
		nearest[ i ].other = NULL ;
	}

	COL_TestGroupPair( 0, 5, nearest ) ;
	COL_TestGroupPair( 0, 6, nearest ) ;
	COL_TestGroupPair( 0, 7, nearest ) ;
	COL_TestGroupPair( 1, 4, nearest ) ;
	COL_TestGroupPair( 1, 6, nearest ) ;
	COL_TestGroupPair( 1, 7, nearest ) ;
	COL_TestGroupPair( 2, 4, nearest ) ;
	COL_TestGroupPair( 2, 5, nearest ) ;
	COL_TestGroupPair( 2, 7, nearest ) ;
	COL_TestGroupPair( 3, 4, nearest ) ;
	COL_TestGroupPair( 3, 5, nearest ) ;
	COL_TestGroupPair( 3, 6, nearest ) ;
	COL_TestGroupPair( 3, 7, nearest ) ;

	for( category = 0 ; category < COL_PAIR_GROUPS ; category++ ){
		self = nearest[ category ].self ;
		if( self == NULL ) continue ;
		other = nearest[ category ].other ;
		if( other == NULL ) continue ;

		if( other->flags & COL_FLAG_SUPPRESS_OTHER ){
			if( other->callback != NULL ) other->callback( self, other ) ;
		}
		else{
			if( other->callback != NULL ) other->callback( self, other ) ;
			if( self->callback != NULL ) self->callback( self, other ) ;
		}
	}

	for( category = 0 ; category < 4 ; category++ ){
		COL_ListReset( category ) ;
		for( cur = COL_ListNext( category, COL_FrameParity ) ; cur != NULL ; cur = COL_ListNext( category, COL_FrameParity ) ){
			cur->world_pos.vx = cur->xform.m[ 3 ][ 0 ] ;
			cur->world_pos.vy = cur->xform.m[ 3 ][ 1 ] ;
			cur->world_pos.vz = cur->xform.m[ 3 ][ 2 ] ;
			cur->link_flags &= ~COL_LINK_INLIST ;
			cur->link_flags &= 0x00ffffff ;
		}
		COL_ListResetSlot( category, 1 - COL_FrameParity ) ;
	}

	for( category = 4 ; category < 8 ; category++ ){
		COL_ListReset( category ) ;
		for( cur = COL_ListNext( category, 0 ) ; cur != NULL ; cur = COL_ListNext( category, 0 ) ){
			cur->world_pos.vx = cur->xform.m[ 3 ][ 0 ] ;
			cur->world_pos.vy = cur->xform.m[ 3 ][ 1 ] ;
			cur->world_pos.vz = cur->xform.m[ 3 ][ 2 ] ;
			cur->link_flags &= 0x00ffffff ;
			if( cur->shape_extra != NULL ){
				COL_ZoneClearPreviousFrame( cur->shape_extra ) ;
			}
		}
	}

	COL_SwapCandidateBuffer() ;
	COL_FrameParity = 1 - COL_FrameParity ;
	COL_HitFrameParity = 1 - COL_HitFrameParity ;
}

void COL_ResetAll( int mode, long magic )
{
	int	i ;

	if( magic != 0xffff ) return ;

	if( mode == 1 ){
		for( i = 0 ; i < 8 ; i++ ){
			COL_ConstructObject( &COL_ObjectListSentinel[ i ] ) ;
		}
	}
	if( mode == 0 ){
		for( i = 7 ; i >= 0 ; i-- ){
			COL_DestroyObject( &COL_ObjectListSentinel[ i ], 2 ) ;
		}
	}
}

void COL_InitAll( void )
{
	COL_ResetAll( 1, 0xffff ) ;
}

void COL_ShutdownAll( void )
{
	COL_ResetAll( 0, 0xffff ) ;
}

void COL_InitPool( void )
{
	u_long	handle ;

	ACT_InitNodeBase( &COL_PoolBase ) ;
	COL_PoolBase.vtable = &COL_UpdateVtable ;

	handle = ACT_CreateNode( &COL_PoolBase, 0, 0x80, 1 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &COL_PoolBase ) ;
	}
}

void COL_UpdateEntry( void )
{
	COL_NativeTraceUpdateEntry() ;
	COL_Update() ;
}

void COL_ResetPool( int mode, long magic )
{
	if( magic != 0xffff ) return ;

	if( mode == 1 ){
		ACT_InitNodeBase( &COL_PoolBase ) ;
		COL_PoolBase.vtable = &COL_UpdateVtable ;
	}
	if( mode == 0 ){
		COL_PoolBase.vtable = &COL_UpdateVtable ;
		ACT_ReleaseNode( &COL_PoolBase, 0 ) ;
	}
}

#define COL_SHAPE_POS( obj )	( &( obj )->xform.row[ 3 ] )

#define COL_CLOSESTPT_ZERO_EPSILON	1e-06f
#define COL_CLOSESTPT_LENSQ_EPSILON	1e-12f

static inline __attribute__(( always_inline )) float closest_lensq( FVECTOR const *value )
{
	return value->vx * value->vx + value->vy * value->vy + value->vz * value->vz ;
}

static inline __attribute__(( always_inline )) float closest_sqrt( float value )
{
	return sqrtf( value ) ;
}

static inline __attribute__(( always_inline )) float closest_rsqrt( float value )
{
	return 1.0f / sqrtf( value ) ;
}

static inline __attribute__(( always_inline )) void closest_vu_sub( FVECTOR *out, FVECTOR const *lhs, FVECTOR const *rhs )
{
	FVECTOR	value ;

	value.vx = lhs->vx - rhs->vx ;
	value.vy = lhs->vy - rhs->vy ;
	value.vz = lhs->vz - rhs->vz ;
	value.vw = lhs->vw - rhs->vw ;
	*out = value ;
}

static inline __attribute__(( always_inline )) void closest_vu_scale( FVECTOR *out, FVECTOR const *in, float scale )
{
	FVECTOR	value ;

	value.vx = in->vx * scale ;
	value.vy = in->vy * scale ;
	value.vz = in->vz * scale ;
	value.vw = in->vw * scale ;
	*out = value ;
}

static inline __attribute__(( always_inline )) void closest_vu_add( FVECTOR *out, FVECTOR const *lhs, FVECTOR const *rhs )
{
	FVECTOR	value ;

	value.vx = lhs->vx + rhs->vx ;
	value.vy = lhs->vy + rhs->vy ;
	value.vz = lhs->vz + rhs->vz ;
	value.vw = lhs->vw + rhs->vw ;
	*out = value ;
}

static inline __attribute__(( always_inline )) void transform_vec4( FVECTOR *out, FVECTOR const *in, FMATRIX const *matrix ) ;
static inline __attribute__(( always_inline )) void normalize_closest_dir( FVECTOR const *diff, FVECTOR *dir ) ;
static inline __attribute__(( always_inline )) float apply_closest_radius( FVECTOR const *diff, float radius, FVECTOR const *dir, FVECTOR const *queryPoint, long sqFlag, FVECTOR *outSurface ) ;

void COL_EnablePool( void )
{
	COL_ResetPool( 1, 0xffff ) ;
}

void COL_DisablePool( void )
{
	COL_ResetPool( 0, 0xffff ) ;
}

void COL_SetSphereRadius( float radius, COL_OBJ *actor )
{
	memcpy( &actor->prev_pos, COL_InitVf0Vector, sizeof( actor->prev_pos ) ) ;
	actor->radius = radius ;
}

void COL_SetBoxExtents( float x, float y, float z, COL_OBJ *actor )
{
	actor->prev_pos.vx = x ;
	actor->prev_pos.vy = y ;
	actor->prev_pos.vz = z ;
	actor->prev_pos.vw = 1.0f ;
	actor->radius = sqrtf( x * x + y * y + z * z ) ;
}

void COL_SetCapsuleDimensions( float halfHeight, float radius, COL_OBJ *actor )
{
	actor->prev_pos.vx = 0.0f ;
	actor->prev_pos.vy = 0.0f ;
	actor->prev_pos.vz = halfHeight + radius ;
	actor->prev_pos.vw = 1.0f ;

	actor->capsule_p0.vx = 0.0f ;
	actor->capsule_p0.vy = 0.0f ;
	actor->capsule_p0.vz = halfHeight ;
	actor->capsule_p0.vw = 1.0f ;

	actor->capsule_p1.vx = 0.0f ;
	actor->capsule_p1.vy = 0.0f ;
	actor->capsule_p1.vz = -halfHeight ;
	actor->capsule_p1.vw = 1.0f ;
	actor->radius = radius ;
}

void COL_SetPositionSwept( COL_OBJ *actor, FVECTOR const *prevOverride, FVECTOR const *newPos )
{
	if( prevOverride == NULL ){
		prevOverride = COL_SHAPE_POS( actor ) ;
	}
	actor->prev_pos = *prevOverride ;
	*COL_SHAPE_POS( actor ) = *newPos ;
}

void COL_SetCapsuleShape( float radius, COL_OBJ *actor, FVECTOR const *farPt, FVECTOR const *nearPt )
{
	if( farPt == NULL ){
		farPt = COL_SHAPE_POS( actor ) ;
	}
	actor->capsule_p0 = *farPt ;
	*COL_SHAPE_POS( actor ) = *nearPt ;
	if( radius > 0.0f ){
		actor->radius = radius ;
	}
}

static inline __attribute__(( always_inline )) void transform_vec4( FVECTOR *out, FVECTOR const *in, FMATRIX const *matrix )
{
	FVECTOR	value ;
	float	x, y, z, w ;

	x = in->vx ;
	y = in->vy ;
	z = in->vz ;
	w = in->vw ;
	value.vx = x * matrix->m[ 0 ][ 0 ] + y * matrix->m[ 1 ][ 0 ] + z * matrix->m[ 2 ][ 0 ] + w * matrix->m[ 3 ][ 0 ] ;
	value.vy = x * matrix->m[ 0 ][ 1 ] + y * matrix->m[ 1 ][ 1 ] + z * matrix->m[ 2 ][ 1 ] + w * matrix->m[ 3 ][ 1 ] ;
	value.vz = x * matrix->m[ 0 ][ 2 ] + y * matrix->m[ 1 ][ 2 ] + z * matrix->m[ 2 ][ 2 ] + w * matrix->m[ 3 ][ 2 ] ;
	value.vw = x * matrix->m[ 0 ][ 3 ] + y * matrix->m[ 1 ][ 3 ] + z * matrix->m[ 2 ][ 3 ] + w * matrix->m[ 3 ][ 3 ] ;
	*out = value ;
}

static inline __attribute__(( always_inline )) void normalize_closest_dir( FVECTOR const *diff, FVECTOR *dir )
{
	float	lensq ;
	float	invLen ;

	if( fabsf( diff->vx ) < COL_CLOSESTPT_ZERO_EPSILON &&
		fabsf( diff->vy ) < COL_CLOSESTPT_ZERO_EPSILON &&
		fabsf( diff->vz ) < COL_CLOSESTPT_ZERO_EPSILON ){
		return ;
	}

	lensq = closest_lensq( diff ) ;
	if( lensq > COL_CLOSESTPT_LENSQ_EPSILON ){
		invLen = closest_rsqrt( lensq ) ;
		closest_vu_scale( dir, diff, invLen ) ;
	}
}

static inline __attribute__(( always_inline )) float apply_closest_radius( FVECTOR const *diff, float radius, FVECTOR const *dir, FVECTOR const *queryPoint, long sqFlag, FVECTOR *outSurface )
{
	float	lensq ;
	float	dist ;

	dist = closest_sqrt( closest_lensq( diff ) ) ;
	if( dist <= radius ){
		*outSurface = *queryPoint ;
		return 0.0f ;
	}

	dist -= radius ;
	closest_vu_scale( outSurface, dir, dist ) ;
	lensq = closest_lensq( outSurface ) ;
	dist = sqFlag ? lensq : closest_sqrt( lensq ) ;
	closest_vu_add( outSurface, queryPoint, outSurface ) ;
	return dist ;
}

float COL_ClosestPointOnShape( COL_OBJ *shapeActor, FVECTOR *queryPoint, long sqFlag, FVECTOR *outPoint, FVECTOR *outDir )
{
	FVECTOR	dir ;
	FVECTOR	surfacePoint ;
	FVECTOR	diff ;
	FVECTOR	segA, segB ;
	float	dist ;
	float	lensq ;
	float	radius ;

	dir.vx = 0.0f ;
	dir.vy = 0.0f ;
	dir.vz = 1.0f ;
	dir.vw = 1.0f ;
	surfacePoint = *queryPoint ;
	dist = 0.0f ;

	switch( shapeActor->shape ){

	case COL_SHAPE_SPHERE :
		closest_vu_sub( &diff, COL_SHAPE_POS( shapeActor ), queryPoint ) ;
		radius = shapeActor->radius ;
		normalize_closest_dir( &diff, &dir ) ;
		dist = apply_closest_radius( &diff, radius, &dir, queryPoint, sqFlag, &surfacePoint ) ;
		break ;

	case COL_SHAPE_CAPSULE_LOCAL :

		transform_vec4( &segA, &shapeActor->capsule_p0, &shapeActor->xform ) ;
		segA.vw = 1.0f ;
		transform_vec4( &segB, &shapeActor->capsule_p0, &shapeActor->xform ) ;
		segB.vw = 1.0f ;
		COL_NearestPointOnSegment( &segA, &segB, queryPoint, &surfacePoint ) ;
		closest_vu_sub( &dir, &surfacePoint, queryPoint ) ;
		lensq = closest_lensq( &dir ) ;
		dist = sqFlag ? lensq : closest_sqrt( lensq ) ;

		normalize_closest_dir( &dir, &dir ) ;
		break ;

	case COL_SHAPE_SWEPT :
		COL_NearestPointOnSegment( COL_SHAPE_POS( shapeActor ), &shapeActor->prev_pos, queryPoint, &surfacePoint ) ;
		closest_vu_sub( &dir, &surfacePoint, queryPoint ) ;
		lensq = closest_lensq( &dir ) ;
		dist = sqFlag ? lensq : closest_sqrt( lensq ) ;

		normalize_closest_dir( &dir, &dir ) ;
		break ;

	case COL_SHAPE_CAPSULE_BONE :
		COL_GetCapsuleTopWorld( shapeActor, &segA ) ;
		COL_GetCapsuleBottomWorld( shapeActor, &segB ) ;
		COL_NearestPointOnSegment( &segA, &segB, queryPoint, &surfacePoint ) ;
		closest_vu_sub( &diff, &surfacePoint, queryPoint ) ;
		radius = shapeActor->radius ;
		normalize_closest_dir( &diff, &dir ) ;
		dist = apply_closest_radius( &diff, radius, &dir, queryPoint, sqFlag, &surfacePoint ) ;
		break ;

	case COL_SHAPE_SEGMENT :
		COL_NearestPointOnSegment( COL_SHAPE_POS( shapeActor ), &shapeActor->capsule_p0, queryPoint, &surfacePoint ) ;
		closest_vu_sub( &diff, &surfacePoint, queryPoint ) ;
		radius = shapeActor->radius ;
		normalize_closest_dir( &diff, &dir ) ;
		dist = apply_closest_radius( &diff, radius, &dir, queryPoint, sqFlag, &surfacePoint ) ;
		break ;

	default :
		break ;
	}

	if( outPoint != NULL ){
		*outPoint = surfacePoint ;
		outPoint->vw = 1.0f ;
	}
	if( outDir != NULL ){
		*outDir = dir ;
		outDir->vw = 1.0f ;
	}
	return dist ;
}

float COL_GetShapeRadius( COL_OBJ *actor )
{
	FVECTOR	diff ;

	if( actor->shape == COL_SHAPE_CAPSULE_LOCAL ){
		return actor->radius ;
	}
	if( actor->shape != COL_SHAPE_SWEPT ){
		return 0.0f ;
	}

	diff.vx = actor->xform.m[ 3 ][ 0 ] - actor->prev_pos.vx ;
	diff.vy = actor->xform.m[ 3 ][ 1 ] - actor->prev_pos.vy ;
	diff.vz = actor->xform.m[ 3 ][ 2 ] - actor->prev_pos.vz ;
	return closest_sqrt( closest_lensq( &diff ) ) ;
}

void COL_GetCapsuleTopWorld( COL_OBJ *actor, FVECTOR *outPoint )
{
	outPoint->vx = 0.0f ;
	outPoint->vy = 0.0f ;
	outPoint->vz = actor->prev_pos.vz ;
	outPoint->vw = 1.0f ;
	transform_vec4( outPoint, outPoint, &actor->xform ) ;
}

void COL_GetCapsuleBottomWorld( COL_OBJ *actor, FVECTOR *outPoint )
{
	outPoint->vx = 0.0f ;
	outPoint->vy = 0.0f ;
	outPoint->vz = -actor->prev_pos.vz ;
	outPoint->vw = 1.0f ;
	transform_vec4( outPoint, outPoint, &actor->xform ) ;
}

int COL_ZoneAllocate( COL_OBJ *actor )
{
	COL_ZONE_OBJ	*zone ;

	zone = MEM_Alloc( sizeof( *zone ), 2, 0x10 ) ;
	if( zone != NULL ){
		COL_ZoneInit( zone ) ;
	}
	actor->shape_extra = zone ;
	return zone != NULL ;
}

int COL_SetOneShotFlag( COL_OBJ *actor )
{
	if( actor->flags & COL_FLAG_RESERVED_10000 ){
		return 0 ;
	}
	actor->flags |= COL_FLAG_RESERVED_10000 ;
	return 1 ;
}

void COL_SetFlags( COL_OBJ *actor, u_int flags )
{
	if( ( flags & COL_FLAG_RESERVED_800000 ) == 0 || actor->kind == 4 ){
		actor->flags |= flags ;
	}
}

void COL_SetHitPriority( float duration, COL_OBJ *actor, u_int hitCount )
{
	actor->hit_count = hitCount ;
	if( duration >= 0.0f ){
		actor->hit_duration = duration ;
	}

	actor->hit_priority_time = ( float )( actor->hit_count * 2 ) * 120.0f + actor->hit_duration * 120.0f ;
}

void COL_ClearHitLinks( COL_OBJ *actor )
{
	actor->hit_source = 0 ;
	actor->hit_target = 0 ;
}

CAM_ATTACH_CLIENT *COL_ReleaseHitTarget( COL_OBJ *actor )
{
	return CAM_ResolveClient( actor->hit_target ) ;
}

CAM_ATTACH_TARGET *COL_ReleaseHitSource( COL_OBJ *actor )
{
	return CAM_ResolveTarget( actor->hit_source ) ;
}

u_long64 COL_ExchangeHitTarget( COL_OBJ *actor, u_long64 newHandle )
{
	u_long64	oldHandle ;

	oldHandle = actor->hit_target ;
	actor->hit_target = newHandle ;
	return oldHandle ;
}
