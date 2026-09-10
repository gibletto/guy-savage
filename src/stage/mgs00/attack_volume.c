/* The attack volume: a sphere or bone capsule that carries an attack's damage
   and attributes for as long as a swing is live, and reports what it touched.
   Player, John and the enemy manager all raise them; nothing here is player
   specific beyond where it happens to have been typed. */

#include "attack_volume.h"
#include "player.h"
#include "break_callback.h"
#include "overlay_collision.h"
#include "overlay_helpers.h"
#include "stage_math.h"
#include "../../game/game.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static void attack_volume_destruct_callback( void *object, u_long flags )
{
	MGS00_AttackVolumeDestruct( object, flags ) ;
}

static void attack_volume_update_callback( void *object )
{
	MGS00_AttackVolumeUpdate( object ) ;
}

ACT_VTABLE const MGS00_AttackVolumeMethodTable = {
	.destroy = attack_volume_destruct_callback,
	.update = attack_volume_update_callback
} ;

static FMATRIX *attack_volume_motion_matrix( COL_OBJ *collision )
{
	return &collision->traceMatrix ;
}

static FVECTOR *attack_volume_trace_vector( COL_OBJ *collision )
{
	return &collision->hitDirection ;
}

static void attack_volume_identity( FMATRIX *matrix )
{
	int row, column ;

	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			matrix->m[ row ][ column ] = 0.0F ;
		}
		matrix->m[ row ][ row ] = 1.0F ;
	}
}

static int attack_volume_vector_is_zero( FVECTOR const *vector )
{
	return fabsf( vector->vx ) < MGS00_ATTACK_VOLUME_EPSILON &&
		fabsf( vector->vy ) < MGS00_ATTACK_VOLUME_EPSILON &&
		fabsf( vector->vz ) < MGS00_ATTACK_VOLUME_EPSILON ;
}

static void attack_volume_normalize( FVECTOR *result,
	FVECTOR const *vector )
{
	float lengthSquared, inverse ;

	lengthSquared = vector->vx * vector->vx +
		vector->vy * vector->vy + vector->vz * vector->vz ;
	if( lengthSquared > MGS00_ATTACK_VOLUME_EPSILON_SQ ){
		inverse = 1.0F / sqrtf( lengthSquared ) ;
		result->vx = vector->vx * inverse ;
		result->vy = vector->vy * inverse ;
		result->vz = vector->vz * inverse ;
		result->vw = vector->vw * inverse ;
	}
}

static void attack_volume_cross( FVECTOR *result,
	FVECTOR const *left, FVECTOR const *right )
{
	result->vx = left->vy * right->vz - left->vz * right->vy ;
	result->vy = left->vz * right->vx - left->vx * right->vz ;
	result->vz = left->vx * right->vy - left->vy * right->vx ;
	result->vw = 0.0F ;
}

static void attack_volume_build_impact_matrix( FMATRIX *matrix,
	FVECTOR const *normal )
{
	FVECTOR axis, tangent, bitangent ;

	axis = *normal ;
	attack_volume_cross( &tangent,
		&matrix->row[ 1 ], &axis ) ;
	attack_volume_cross( &bitangent, &axis, &tangent ) ;
	attack_volume_normalize( &tangent, &tangent ) ;
	attack_volume_normalize( &bitangent, &bitangent ) ;
	matrix->row[ 0 ] = tangent ;
	matrix->row[ 1 ] = bitangent ;
	matrix->row[ 2 ] = axis ;
}

void MGS00_AttackVolumeHitTarget( COL_OBJ *self,
	COL_OBJ *other )
{
	MGS00_ATTACK_VOLUME *volume ;
	void *owner ;

	COL_NativeTraceCallback( "attack-hit-target", self, other ) ;
	volume = ( MGS00_ATTACK_VOLUME * )ACT_ResolveHandle(
		( u_long )self->self_handle ) ;
	if( volume == NULL ){
		COL_NativeTraceCallbackResult( "attack-hit-target-reject-volume", self, other ) ;
		return ;
	}
	if( ACT_IsHandleValid( ( u_long )volume->ownerHandle ) == 0 ){
		COL_NativeTraceCallbackResult( "attack-hit-target-reject-owner", self, other ) ;
		return ;
	}
	if( volume->hitCallback == NULL ){
		COL_NativeTraceCallbackResult( "attack-hit-target-reject-callback", self, other ) ;
		return ;
	}
	owner = ACT_ResolveHandle( ( u_long )volume->ownerHandle ) ;
	if( owner != NULL ){
		COL_NativeTraceCallbackResult( "attack-hit-target-dispatch", self, other ) ;
		volume->hitCallback( owner, self, other ) ;
	}
}

void MGS00_AttackVolumeHitSource( COL_OBJ *self,
	COL_OBJ *other )
{
	MGS00_ATTACK_VOLUME *volume ;
	void *owner ;

	COL_NativeTraceCallback( "attack-hit-source", self, other ) ;
	volume = ( MGS00_ATTACK_VOLUME * )ACT_ResolveHandle(
		( u_long )other->self_handle ) ;
	if( volume == NULL ){
		COL_NativeTraceCallbackResult( "attack-hit-source-reject-volume", self, other ) ;
		return ;
	}
	if( ACT_IsHandleValid( ( u_long )volume->ownerHandle ) == 0 ){
		COL_NativeTraceCallbackResult( "attack-hit-source-reject-owner", self, other ) ;
		return ;
	}
	if( volume->activeCallback == NULL ){
		COL_NativeTraceCallbackResult( "attack-hit-source-reject-callback", self, other ) ;
		return ;
	}
	owner = ACT_ResolveHandle( ( u_long )volume->ownerHandle ) ;
	if( owner != NULL ){
		COL_NativeTraceCallbackResult( "attack-hit-source-dispatch", self, other ) ;
		volume->activeCallback( owner, self, other ) ;
	}
}

void MGS00_AttackVolumeReset(
	MGS00_ATTACK_VOLUME *volume )
{
	volume->modeFlags = 0 ;
	volume->traceFlags = 0 ;
	volume->commandFlags = 0 ;
	volume->pendingShape = 0 ;
	volume->source = NULL ;
	volume->localOffset.vx = 0.0F ;
	volume->localOffset.vy = 0.0F ;
	volume->localOffset.vz = 0.0F ;
	volume->localOffset.vw = 1.0F ;
	attack_volume_identity( &volume->basis ) ;
	attack_volume_identity( &volume->traceShape ) ;
	attack_volume_identity( &volume->motion ) ;
	volume->traceOrigin.vx = 0.0F ;
	volume->traceOrigin.vy = 0.0F ;
	volume->traceOrigin.vz = 0.0F ;
	volume->traceOrigin.vw = 1.0F ;
	volume->traceDelta = volume->traceOrigin ;
	volume->traceDirection = volume->traceOrigin ;
	volume->ownerHandle = 0 ;
	volume->remaining = 0 ;
}

void MGS00_AttackVolumeConstruct(
	MGS00_ATTACK_VOLUME *volume )
{
	ACT_InitNodeBase( &volume->actor ) ;
	volume->actor.vtable = &MGS00_AttackVolumeMethodTable ;
	COL_ConstructObject( &volume->collision ) ;
	MGS00_AttackVolumeReset( volume ) ;
}

void MGS00_AttackVolumeDestruct( MGS00_ATTACK_VOLUME *volume,
	u_long flags )
{
	volume->actor.vtable = &MGS00_AttackVolumeMethodTable ;
	if( volume->source != NULL ){
		COL_DestroyObject( volume->source, 3 ) ;
	}
	COL_DestroyObject( &volume->collision, 2 ) ;
	ACT_ReleaseNode( &volume->actor, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		if( ( volume->actor.flags & ACT_NODE_STATIC ) == 0 ){
			MEM_Free( volume ) ;
		}
	}
}

void MGS00_AttackVolumeSetMotion( MGS00_ATTACK_VOLUME *volume,
	FMATRIX const *motion )
{
	volume->commandFlags &= ~MGS00_ATTACK_VOLUME_STOP ;
	volume->commandFlags |= MGS00_ATTACK_VOLUME_ACTIVE ;
	volume->motion = *motion ;
	volume->motion.m[ 3 ][ 3 ] = 1.0F ;
	if( volume->modeFlags & MGS00_ATTACK_VOLUME_BREAKABLES ){
		volume->remaining = 2 ;
	}
}

void MGS00_AttackVolumeSetShapeMotion( MGS00_ATTACK_VOLUME *volume,
	FMATRIX const *motion, u_char shape )
{
	volume->pendingShape = shape ;
	volume->commandFlags |= MGS00_ATTACK_VOLUME_CHANGE_SHAPE ;
	MGS00_AttackVolumeSetMotion( volume, motion ) ;
}

void MGS00_AttackVolumeActivate( MGS00_ATTACK_VOLUME *volume,
	FMATRIX const *motion )
{
	volume->commandFlags |= MGS00_ATTACK_VOLUME_STOP ;
	if( ( volume->commandFlags & MGS00_ATTACK_VOLUME_ACTIVE ) == 0 ){
		volume->activeCallback = volume->sourceCallback ;
		volume->callbackFrame = ACT_FrameCount ;
		volume->motion = *motion ;
		volume->motion.m[ 3 ][ 3 ] = 1.0F ;
	}
}

u_char MGS00_AttackVolumePriority(
	u_char mode )
{
	return mode != 0 ? MGS00_ATTACK_VOLUME_PRIORITY_HIGH :
		MGS00_ATTACK_VOLUME_PRIORITY_LOW ;
}

u_long MGS00_AttackVolumeCreateSphere( float damageAmount,
	FMATRIX const *basis, int createSource, u_long64 targetHandle,
	u_long64 ownerHandle, float radius, u_char mode, u_char subId,
	u_char variantId, u_int modeFlags,
	void ( *hitCallback )( void *, COL_OBJ *, COL_OBJ * ),
	void ( *sourceCallback )( void *, COL_OBJ *, COL_OBJ * ),
	u_int exclusionId )
{
	MGS00_ATTACK_VOLUME *volume ;
	FVECTOR shapeParam ;
	u_long handle ;

	shapeParam.vx = radius ;
	volume = ( MGS00_ATTACK_VOLUME * )MEM_Alloc(
		sizeof( MGS00_ATTACK_VOLUME ), 2, 16 ) ;
	if( volume != NULL ) MGS00_AttackVolumeConstruct( volume ) ;
	if( volume == NULL ) return 0 ;
	handle = ACT_CreateNode( volume, 4,
		MGS00_AttackVolumePriority( mode ), 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &volume->actor ) ;
		return 0 ;
	}
	if( MGS00_AttackVolumeInit( damageAmount, volume, basis, createSource,
		targetHandle, ownerHandle, mode, 0, COL_SHAPE_SPHERE,
		subId, variantId, modeFlags, hitCallback, sourceCallback,
		&shapeParam, NULL, exclusionId ) < 0 ){
		ACT_DestroyNode( &volume->actor ) ;
		return 0 ;
	}
	return handle ;
}

u_long MGS00_AttackVolumeCreateBoneCapsule( float damageAmount,
	FMATRIX const *basis, int createSource, u_long64 targetHandle,
	u_long64 ownerHandle, float radius, float height, u_char mode,
	u_char subId, u_char variantId, u_int modeFlags,
	void ( *hitCallback )( void *, COL_OBJ *, COL_OBJ * ),
	void ( *sourceCallback )( void *, COL_OBJ *, COL_OBJ * ),
	u_int exclusionId )
{
	MGS00_ATTACK_VOLUME *volume ;
	FVECTOR shapeParam ;
	u_long handle ;

	shapeParam.vx = radius ;
	shapeParam.vz = height ;
	volume = ( MGS00_ATTACK_VOLUME * )MEM_Alloc(
		sizeof( MGS00_ATTACK_VOLUME ), 2, 16 ) ;
	if( volume != NULL ) MGS00_AttackVolumeConstruct( volume ) ;
	if( volume == NULL ) return 0 ;
	handle = ACT_CreateNode( volume, 4,
		MGS00_AttackVolumePriority( mode ), 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &volume->actor ) ;
		return 0 ;
	}
	if( MGS00_AttackVolumeInit( damageAmount, volume, basis, createSource,
		targetHandle, ownerHandle, mode, 0, COL_SHAPE_CAPSULE_BONE,
		subId, variantId, modeFlags, hitCallback, sourceCallback,
		&shapeParam, NULL, exclusionId ) < 0 ){
		ACT_DestroyNode( &volume->actor ) ;
		return 0 ;
	}
	return handle ;
}

int MGS00_AttackVolumeInit( float damageAmount,
	MGS00_ATTACK_VOLUME *volume, FMATRIX const *basis,
	int createSource, u_long64 targetHandle, u_long64 ownerHandle,
	u_char mode, u_char kind, u_char shape, u_char subId,
	u_char variantId, u_int modeFlags,
	void ( *hitCallback )( void *, COL_OBJ *, COL_OBJ * ),
	void ( *sourceCallback )( void *, COL_OBJ *, COL_OBJ * ),
	FVECTOR const *shapeParam, FVECTOR const *capsuleEnd,
	u_int exclusionId )
{
	FVECTOR farPoint ;
	u_int collisionFlags ;

	MGS00_AttackVolumeReset( volume ) ;
	collisionFlags = createSource ? MGS00_ATTACK_VOLUME_SOURCE_FLAGS :
		MGS00_ATTACK_VOLUME_COL_FLAGS ;
	volume->hitCallback = hitCallback ;
	volume->activeCallback = NULL ;
	volume->sourceCallback = sourceCallback ;
	volume->modeFlags = modeFlags ;
	volume->ownerHandle = ownerHandle ;
	volume->basis = *basis ;
	volume->basis.m[ 3 ][ 3 ] = 1.0F ;
	volume->traceShape = *basis ;
	volume->traceShape.m[ 3 ][ 3 ] = 1.0F ;

	COL_CreateObjectA( damageAmount, &volume->collision,
		&volume->traceShape, targetHandle,
		volume->actor.handle, kind, mode, shape,
		MGS00_ATTACK_VOLUME_GROUP, collisionFlags, subId,
		variantId, MGS00_AttackVolumeHitTarget,
		MGS00_ATTACK_VOLUME_COL_PRIORITY, exclusionId, ( u_int )-1, 0 ) ;

	if( createSource != 0 ){
		volume->source = ( COL_OBJ * )MEM_Alloc(
			sizeof( COL_OBJ ), 2, 16 ) ;
		if( volume->source != NULL ){
			COL_ConstructObject( volume->source ) ;
			COL_CreateObjectB( 0.5F, volume->source,
				&volume->traceShape, targetHandle,
				volume->actor.handle, 3, mode, shape,
				MGS00_ATTACK_VOLUME_GROUP, collisionFlags,
				subId, variantId, 1,
				MGS00_AttackVolumeHitSource,
				MGS00_ATTACK_VOLUME_COL_PRIORITY, exclusionId,
				( u_int )-1, 0 ) ;
		}
	}

	if( shapeParam == NULL ) return 0 ;
	switch( shape ){
	case COL_SHAPE_BOX:
		COL_SetBoxExtents( shapeParam->vx, shapeParam->vy,
			shapeParam->vz, &volume->collision ) ;
		if( volume->source != NULL ){
			COL_SetBoxExtents( shapeParam->vx, shapeParam->vy,
				shapeParam->vz, volume->source ) ;
		}
		break ;
	case COL_SHAPE_SPHERE:
		COL_SetSphereRadius( shapeParam->vx, &volume->collision ) ;
		if( volume->source != NULL ){
			COL_SetSphereRadius( shapeParam->vx, volume->source ) ;
		}
		break ;
	case COL_SHAPE_CAPSULE_BONE:
		COL_SetCapsuleDimensions( shapeParam->vz, shapeParam->vx,
			&volume->collision ) ;
		if( volume->source != NULL ){
			COL_SetCapsuleDimensions( shapeParam->vz,
				shapeParam->vx, volume->source ) ;
		}
		break ;
	case COL_SHAPE_SEGMENT:
		farPoint = *shapeParam ;
		farPoint.vw = 1.0F ;
		COL_SetCapsuleShape( shapeParam->vw, &volume->collision,
			&farPoint, ( FVECTOR * )capsuleEnd ) ;
		if( volume->source != NULL ){
			COL_SetCapsuleShape( shapeParam->vw, volume->source,
				&farPoint, ( FVECTOR * )capsuleEnd ) ;
		}
		break ;
	default:
		return -1 ;
	}
	volume->collision.frame_flags |= COL_FRAME_DISABLED ;
	if( volume->source != NULL ){
		volume->source->frame_flags |= COL_FRAME_DISABLED ;
	}
	return 1 ;
}

void MGS00_AttackVolumeSetSphereRadius( float radius,
	MGS00_ATTACK_VOLUME *volume )
{
	if( volume->collision.shape != COL_SHAPE_SPHERE ) return ;
	COL_SetSphereRadius( radius, &volume->collision ) ;
	if( volume->source != NULL ){
		COL_SetSphereRadius( radius, volume->source ) ;
	}
}

u_long MGS00_AttackVolumeCreate( float damageAmount, float radius,
	FVECTOR const *farPoint, FVECTOR const *nearPoint, int createSource,
	u_long64 targetHandle, u_long64 ownerHandle, u_char mode,
	u_char subId, u_char variantId, u_int modeFlags,
	void ( *hitCallback )( void *, COL_OBJ *, COL_OBJ * ),
	void ( *sourceCallback )( void *, COL_OBJ *, COL_OBJ * ),
	u_int exclusionId )
{
	MGS00_ATTACK_VOLUME *volume ;
	FMATRIX identity ;
	FVECTOR far, near ;
	u_long handle ;

	attack_volume_identity( &identity ) ;
	if( farPoint != NULL ){
		far = *farPoint ;
	}else{
		far.vx = far.vy = far.vz = 0.0F ;
		far.vw = 1.0F ;
	}
	far.vw = radius ;
	if( nearPoint != NULL ){
		near = *nearPoint ;
	}else{
		near.vx = near.vy = near.vz = 0.0F ;
		near.vw = 1.0F ;
		near.vz += MGS00_ATTACK_VOLUME_DEFAULT_NEAR_Z ;
	}

	volume = ( MGS00_ATTACK_VOLUME * )MEM_Alloc(
		sizeof( MGS00_ATTACK_VOLUME ), 2, 16 ) ;
	if( volume != NULL ) MGS00_AttackVolumeConstruct( volume ) ;
	if( volume == NULL ) return 0 ;
	handle = ACT_CreateNode( volume, 4,
		MGS00_AttackVolumePriority( mode ), 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &volume->actor ) ;
		return 0 ;
	}
	if( MGS00_AttackVolumeInit( damageAmount, volume, &identity,
		createSource, targetHandle, ownerHandle, mode, 0,
		COL_SHAPE_SEGMENT, subId, variantId, modeFlags,
		hitCallback, sourceCallback, &far, &near,
		exclusionId ) < 0 ){
		ACT_DestroyNode( &volume->actor ) ;
		return 0 ;
	}
	return handle ;
}

void MGS00_AttackVolumeSetCapsule( float radius,
	MGS00_ATTACK_VOLUME *volume, FVECTOR const *farPoint,
	FVECTOR const *nearPoint )
{
	FVECTOR *first ;

	if( volume->remaining > 0 ){
		if( volume->modeFlags & MGS00_ATTACK_VOLUME_BREAKABLES ){
			volume->traceOrigin =
				volume->traceShape.row[ 1 ] ;
		}
	}
	first = &volume->traceShape.row[ 0 ] ;
	*first = *farPoint ;
	volume->traceShape.row[ 1 ] = *nearPoint ;
	first->vw = 1.0F ;
	volume->traceShape.m[ 1 ][ 3 ] = 1.0F ;
	volume->traceShape.m[ 2 ][ 3 ] = radius ;
}

void MGS00_AttackVolumeSetDirection( MGS00_ATTACK_VOLUME *volume,
	FVECTOR const *direction )
{
	FVECTOR *trace ;

	if( ( volume->modeFlags & MGS00_ATTACK_VOLUME_BREAKABLES ) == 0 ){
		return ;
	}
	if( attack_volume_vector_is_zero( direction ) ){
		volume->traceDelta.vx = 0.0F ;
		volume->traceDelta.vy = 0.0F ;
		volume->traceDelta.vz = 0.0F ;
		volume->traceDelta.vw = 1.0F ;
		volume->traceDirection = volume->traceDelta ;
	}else{
		volume->traceFlags |= MGS00_ATTACK_VOLUME_FIXED_DIRECTION ;
		volume->traceDelta = *direction ;
		attack_volume_normalize( &volume->traceDirection, direction ) ;
	}
	COL_SetFlags( &volume->collision,
		MGS00_ATTACK_VOLUME_FLAG_ENABLE ) ;
	trace = attack_volume_trace_vector( &volume->collision ) ;
	*trace = volume->traceDelta ;
	trace->vw = 0.0F ;
}

static FVECTOR *attack_volume_current_point(
	MGS00_ATTACK_VOLUME *volume )
{
	if( volume->collision.shape == COL_SHAPE_SEGMENT ){
		return &volume->traceShape.row[ 1 ] ;
	}
	return &volume->collision.xform.row[ 3 ] ;
}

static void attack_volume_sync_collision(
	MGS00_ATTACK_VOLUME *volume )
{
	FVECTOR offset, position ;
	FMATRIX *motion ;

	motion = attack_volume_motion_matrix( &volume->collision ) ;
	if( volume->collision.shape != COL_SHAPE_SEGMENT ){
		if( ( volume->modeFlags & MGS00_ATTACK_VOLUME_BREAKABLES ) &&
		    volume->remaining > 0 ){
			volume->traceOrigin =
				volume->collision.xform.row[ 3 ] ;
		}
		offset.vx = volume->basis.m[ 0 ][ 0 ] * volume->localOffset.vx +
			volume->basis.m[ 1 ][ 0 ] * volume->localOffset.vy +
			volume->basis.m[ 2 ][ 0 ] * volume->localOffset.vz ;
		offset.vy = volume->basis.m[ 0 ][ 1 ] * volume->localOffset.vx +
			volume->basis.m[ 1 ][ 1 ] * volume->localOffset.vy +
			volume->basis.m[ 2 ][ 1 ] * volume->localOffset.vz ;
		offset.vz = volume->basis.m[ 0 ][ 2 ] * volume->localOffset.vx +
			volume->basis.m[ 1 ][ 2 ] * volume->localOffset.vy +
			volume->basis.m[ 2 ][ 2 ] * volume->localOffset.vz ;
		offset.vw = 0.0F ;
		volume->traceShape = volume->basis ;
		position.vx = volume->basis.m[ 3 ][ 0 ] + offset.vx ;
		position.vy = volume->basis.m[ 3 ][ 1 ] + offset.vy ;
		position.vz = volume->basis.m[ 3 ][ 2 ] + offset.vz ;
		position.vw = 1.0F ;
		volume->traceShape.row[ 3 ] = position ;
		volume->collision.xform = volume->traceShape ;
	}
	*motion = volume->motion ;

	volume->collision.link_flags |= COL_LINK_HAS_EYEPOS ;
	if( volume->source != NULL ){
		if( volume->collision.shape != COL_SHAPE_SEGMENT ){
			volume->source->xform = volume->traceShape ;
			volume->source->xform.m[ 3 ][ 3 ] = 1.0F ;
		}
		*attack_volume_motion_matrix( volume->source ) = volume->motion ;
		volume->source->link_flags |= COL_LINK_HAS_EYEPOS ;
	}
}

static int attack_volume_damage_surface( MGS00_ATTACK_VOLUME *volume,
	COL_POLY *surface, FVECTOR const *hitPosition )
{
	FMATRIX impact ;
	FVECTOR direction ;

	attack_volume_identity( &impact ) ;
	if( ( volume->traceFlags & MGS00_ATTACK_VOLUME_FIXED_DIRECTION ) ||
	    ( volume->modeFlags & MGS00_ATTACK_VOLUME_BREAKABLES ) ){
		direction = volume->traceDirection ;
	}else{
		direction = surface->normal ;
		direction.vx = -direction.vx ;
		direction.vy = -direction.vy ;
		direction.vz = -direction.vz ;
	}
	attack_volume_build_impact_matrix( &impact, &direction ) ;
	impact.row[ 3 ] = *hitPosition ;
	impact.m[ 3 ][ 3 ] = 1.0F ;
	HZD_ApplyWeaponDamage( surface, &impact,
		volume->collision.variant_id, volume->collision.mode, 0 ) ;
	volume->commandFlags |= MGS00_ATTACK_VOLUME_HIT ;
	return 0 ;
}

static int attack_volume_trace_breakables(
	MGS00_ATTACK_VOLUME *volume )
{
	FVECTOR line[ 3 ], hit, delta, direction ;
	COL_POLY *surface ;
	float lengthSquared, distance, scale ;

	line[ 0 ] = volume->collision.capsule_p0 ;
	line[ 1 ] = volume->motion.row[ 3 ] ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	delta.vx = line[ 1 ].vx - line[ 0 ].vx ;
	delta.vy = line[ 1 ].vy - line[ 0 ].vy ;
	delta.vz = line[ 1 ].vz - line[ 0 ].vz ;
	delta.vw = line[ 1 ].vw - line[ 0 ].vw ;
	if( !attack_volume_vector_is_zero( &delta ) ){
		surface = COL_LineCheck(
			line, &hit, 0 ) ;
		if( surface != NULL ){
			/* Load-bearing, despite HZD_PolyIsDynamicHazard() opening with
			   the same bit test: a bone-attached surface blocks the weapon
			   and returns 1 WITHOUT damage, where falling through to the
			   helper would report true and force damage on it instead. */
			if( surface->mask & HZD_NODEREF_BONE ) return 1 ;
			if( HZD_PolyIsDynamicHazard( surface ) ){
				DBG_Printf( "weapon is beyond the wall, but forcing damage on the wall anyway\n" ) ;
				return attack_volume_damage_surface( volume,
					surface, &hit ) ;
			}
			return 0 ;
		}
	}

	direction.vx = volume->collision.xform.m[ 3 ][ 0 ] -
		volume->collision.capsule_p0.vx ;
	direction.vy = volume->collision.xform.m[ 3 ][ 1 ] -
		volume->collision.capsule_p0.vy ;
	direction.vz = volume->collision.xform.m[ 3 ][ 2 ] -
		volume->collision.capsule_p0.vz ;
	direction.vw = 0.0F ;
	if( attack_volume_vector_is_zero( &direction ) ) return 0 ;
	lengthSquared = direction.vx * direction.vx +
		direction.vy * direction.vy + direction.vz * direction.vz ;
	scale = sqrtf( volume->collision.radius / lengthSquared ) ;
	direction.vx *= scale ;
	direction.vy *= scale ;
	direction.vz *= scale ;
	line[ 0 ] = volume->collision.capsule_p0 ;
	line[ 1 ].vx = line[ 0 ].vx + direction.vx ;
	line[ 1 ].vy = line[ 0 ].vy + direction.vy ;
	line[ 1 ].vz = line[ 0 ].vz + direction.vz ;
	line[ 1 ].vw = line[ 0 ].vw ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	surface = COL_LineCheck(
		line, &hit, 0 ) ;
	if( surface == NULL ) return 1 ;
	if( surface->mask & HZD_NODEREF_BONE ) return 1 ;
	attack_volume_damage_surface( volume, surface, &hit ) ;
	direction.vx = hit.vx - volume->collision.capsule_p0.vx ;
	direction.vy = hit.vy - volume->collision.capsule_p0.vy ;
	direction.vz = hit.vz - volume->collision.capsule_p0.vz ;
	lengthSquared = direction.vx * direction.vx +
		direction.vy * direction.vy + direction.vz * direction.vz ;
	distance = sqrtf( lengthSquared ) ;
	scale = distance - volume->collision.radius ;
	if( scale == 0.0F ) scale = 1.0F ;
	if( scale < 0.0F ) return 0 ;
	scale = sqrtf( scale / distance ) ;
	direction.vx = volume->collision.capsule_p0.vx + direction.vx * scale ;
	direction.vy = volume->collision.capsule_p0.vy + direction.vy * scale ;
	direction.vz = volume->collision.capsule_p0.vz + direction.vz * scale ;
	direction.vw = 1.0F ;
	COL_SetCapsuleShape( -1.0F, &volume->collision,
		&volume->collision.capsule_p0, &direction ) ;
	return 1 ;
}

void MGS00_AttackVolumeUpdate(
	MGS00_ATTACK_VOLUME *volume )
{
	FVECTOR *current, delta, *trace ;
	int enable ;

	volume->commandFlags &= ~MGS00_ATTACK_VOLUME_HIT ;
	if( volume->commandFlags & MGS00_ATTACK_VOLUME_ACTIVE ){
		if( volume->commandFlags & MGS00_ATTACK_VOLUME_CHANGE_SHAPE ){
			COL_SetShape( &volume->collision, volume->pendingShape ) ;
		}else{
			COL_ClearOwner( &volume->collision ) ;
		}
	}

	if( volume->commandFlags & MGS00_ATTACK_VOLUME_ACTIVE ){
		attack_volume_sync_collision( volume ) ;
		volume->collision.frame_flags &= ~COL_FRAME_DISABLED ;
		if( volume->source != NULL ){
			volume->source->frame_flags &= ~COL_FRAME_DISABLED ;
		}

		if( volume->collision.shape == COL_SHAPE_SEGMENT ){
			COL_SetCapsuleShape( volume->traceShape.m[ 2 ][ 3 ],
				&volume->collision,
				&volume->traceShape.row[ 0 ],
				&volume->traceShape.row[ 1 ] ) ;
			if( volume->source != NULL ){
				COL_SetCapsuleShape( volume->traceShape.m[ 2 ][ 3 ],
					volume->source,
					&volume->traceShape.row[ 0 ],
					&volume->traceShape.row[ 1 ] ) ;
			}
		}

		if( ( volume->modeFlags & MGS00_ATTACK_VOLUME_BREAKABLES ) &&
		    volume->remaining > 0 ){
			current = attack_volume_current_point( volume ) ;
			if( ( volume->traceFlags & MGS00_ATTACK_VOLUME_TRACE ) == 0 ){
				volume->traceFlags |= MGS00_ATTACK_VOLUME_TRACE ;
				if( volume->collision.shape != COL_SHAPE_SEGMENT ){
					volume->traceOrigin = *current ;
				}
				if( ( volume->traceFlags &
				      MGS00_ATTACK_VOLUME_FIXED_DIRECTION ) == 0 ){
					volume->traceDelta.vx = 0.0F ;
					volume->traceDelta.vy = 0.0F ;
					volume->traceDelta.vz = 0.0F ;
					volume->traceDelta.vw = 1.0F ;
					volume->traceDirection = volume->traceDelta ;
					COL_SetFlags( &volume->collision,
						MGS00_ATTACK_VOLUME_FLAG_ENABLE ) ;
					trace = attack_volume_trace_vector(
						&volume->collision ) ;
					*trace = volume->traceDelta ;
					trace->vw = 0.0F ;
				}
			}else if( ( volume->traceFlags &
			           MGS00_ATTACK_VOLUME_FIXED_DIRECTION ) == 0 ){
				delta.vx = current->vx - volume->traceOrigin.vx ;
				delta.vy = current->vy - volume->traceOrigin.vy ;
				delta.vz = current->vz - volume->traceOrigin.vz ;
				delta.vw = current->vw - volume->traceOrigin.vw ;
				volume->traceDelta = delta ;
				if( attack_volume_vector_is_zero( &delta ) ){
					volume->traceDirection.vx = 0.0F ;
					volume->traceDirection.vy = 0.0F ;
					volume->traceDirection.vz = 0.0F ;
					volume->traceDirection.vw = 0.0F ;
				}else{
					attack_volume_normalize(
						&volume->traceDirection, &delta ) ;
				}
				COL_SetFlags( &volume->collision,
					MGS00_ATTACK_VOLUME_FLAG_ENABLE ) ;
				trace = attack_volume_trace_vector( &volume->collision ) ;
				*trace = volume->traceDelta ;
				trace->vw = 0.0F ;
			}
			if( volume->collision.shape == COL_SHAPE_SEGMENT ){
				volume->collision.frame_flags |= COL_FRAME_DISABLED ;
				if( volume->source != NULL ){
					volume->source->frame_flags |= COL_FRAME_DISABLED ;
				}
				enable = attack_volume_trace_breakables( volume ) ;
				if( enable != 0 ){
					volume->collision.frame_flags &= ~COL_FRAME_DISABLED ;
					if( volume->source != NULL ){
						volume->source->frame_flags &=
							~COL_FRAME_DISABLED ;
					}
				}
			}
		}
	}else if( volume->commandFlags & MGS00_ATTACK_VOLUME_STOP ){
		volume->collision.frame_flags |= COL_FRAME_DISABLED ;
		if( volume->source != NULL ){
			volume->source->frame_flags &= ~COL_FRAME_DISABLED ;
		}
	}else{
		volume->collision.frame_flags |= COL_FRAME_DISABLED ;
		if( volume->source != NULL ){
			volume->source->frame_flags |= COL_FRAME_DISABLED ;
		}
	}

	if( volume->commandFlags & MGS00_ATTACK_VOLUME_ACTIVE ){
		COL_NativeTraceObject( "attack-update-active", &volume->collision ) ;
	}else if( volume->commandFlags & MGS00_ATTACK_VOLUME_STOP ){
		COL_NativeTraceObject( "attack-update-stop", &volume->collision ) ;
	}else{
		COL_NativeTraceObject( "attack-update-disabled", &volume->collision ) ;
	}
	if( volume->source != NULL ){
		COL_NativeTraceObject( "attack-update-source", volume->source ) ;
	}
	if( ACT_FrameCount != volume->callbackFrame ){
		volume->activeCallback = NULL ;
	}
	volume->remaining-- ;
	if( volume->remaining <= 0 ){
		volume->remaining = 0 ;
		volume->traceFlags &= ~MGS00_ATTACK_VOLUME_TRACE ;
		if( ( volume->traceFlags &
		      MGS00_ATTACK_VOLUME_FIXED_DIRECTION ) == 0 ){
			volume->traceDelta.vx = 0.0F ;
			volume->traceDelta.vy = 0.0F ;
			volume->traceDelta.vz = 0.0F ;
			volume->traceDelta.vw = 1.0F ;
			volume->traceDirection = volume->traceDelta ;
			COL_SetFlags( &volume->collision,
				MGS00_ATTACK_VOLUME_FLAG_ENABLE ) ;
			trace = attack_volume_trace_vector( &volume->collision ) ;
			*trace = volume->traceDelta ;
			trace->vw = 0.0F ;
		}
	}
	volume->traceFlags &= ~MGS00_ATTACK_VOLUME_FIXED_DIRECTION ;
	volume->commandFlags &= ~( MGS00_ATTACK_VOLUME_ACTIVE |
		MGS00_ATTACK_VOLUME_STOP ) ;
}
