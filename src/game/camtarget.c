#include "mgs_type.h"
#include "camera.h"
#include "../system/libhzx/libhzx.h"
#include "../system/libgv/libgv.h"
#include "../system/libgv/native_handle.h"
#include "../system/libeft/libeft.h"
#include "libmt.h"

static void destroy_target( CAM_ATTACH_TARGET *target, u_long flags )
{
	CAM_TargetDestroy( target, ( u_int )flags ) ;
}

CAM_TARGET_METHOD_TABLE const CAM_TargetBaseVTable = {
	.destroy = destroy_target,
	.setupBasic = CAM_TargetSetupBasic,
	.setupFull = CAM_TargetSetupFull,
	.setAttackSide = CAM_TargetNullMethod3,
	.notifyGrab = CAM_TargetNullMethod4
} ;




static FVECTOR const	CAM_Vf0Vector = { 0.0f, 0.0f, 0.0f, 1.0f } ;

static void ClearMatrixIdentity( FMATRIX *m )
{
	m->m[ 0 ][ 0 ] = 0.0f ;	m->m[ 0 ][ 1 ] = 0.0f ;	m->m[ 0 ][ 2 ] = 0.0f ;	m->m[ 0 ][ 3 ] = 0.0f ;
	m->m[ 1 ][ 0 ] = 0.0f ;	m->m[ 1 ][ 1 ] = 0.0f ;	m->m[ 1 ][ 2 ] = 0.0f ;	m->m[ 1 ][ 3 ] = 0.0f ;
	m->m[ 2 ][ 0 ] = 0.0f ;	m->m[ 2 ][ 1 ] = 0.0f ;	m->m[ 2 ][ 2 ] = 0.0f ;	m->m[ 2 ][ 3 ] = 0.0f ;
	m->m[ 3 ][ 0 ] = 0.0f ;	m->m[ 3 ][ 1 ] = 0.0f ;	m->m[ 3 ][ 2 ] = 0.0f ;	m->m[ 3 ][ 3 ] = 0.0f ;
	m->m[ 0 ][ 0 ] = 1.0f ;
	m->m[ 1 ][ 1 ] = 1.0f ;
	m->m[ 2 ][ 2 ] = 1.0f ;
	m->m[ 3 ][ 3 ] = 1.0f ;
}

CAM_ATTACH_TARGET *CAM_ResolveTarget( u_long64 handle )
{
	return GS_HandleResolveTarget( handle ) ;
}

u_int CAM_IsTargetHandleValid( u_long64 handle )
{
	return CAM_ResolveTarget( handle ) != NULL ;
}

void CAM_TargetCreate( CAM_ATTACH_TARGET *target )
{
	target->classDesc = &CAM_TargetBaseVTable ;
	COL_ConstructObject( &target->hitSource ) ;
	target->next = NULL ;
	target->reserved10 = 0 ;
	target->handle = 0 ;

	CAM_TargetClearFields( target ) ;

	target->grabPushLength = 1000.0f ;
	target->handle = GS_HandleRegisterTarget( target ) ;

	FX_LargeListInsert( target ) ;
}

void CAM_TargetDestroy( CAM_ATTACH_TARGET *target, u_int freeFlag )
{
	GS_HandleRetire( target->handle, target ) ;
	target->classDesc = &CAM_TargetBaseVTable ;
	target->handle = 0 ;

	FX_LargeListRemove( target ) ;
	COL_DestroyObject( &target->hitSource, 2 ) ;

	if( ( freeFlag & 1 ) != 0 ){
		MEM_Free( target ) ;
	}
}

void CAM_TargetClearFields( CAM_ATTACH_TARGET *target )
{
	target->clientHandle = 0 ;
	target->lockCount = 0 ;
	target->flags = 0 ;
	target->hazardMask = 0 ;
	target->interpRate = 0.0f ;
	target->releaseTargetHandle = 0 ;
	target->releaseVelocity = CAM_Vf0Vector ;
	target->row0Default = CAM_Vf0Vector ;
	target->row1Default = CAM_Vf0Vector ;

	ClearMatrixIdentity( &target->localMatrix ) ;
	target->positionOffset = CAM_Vf0Vector ;
	ClearMatrixIdentity( &target->rotMatrix ) ;
	ClearMatrixIdentity( &target->boundMatrix ) ;

	target->rotAnglesPtr = NULL ;
	target->sourceMatrix = NULL ;
	target->row0Ptr = NULL ;
}

void CAM_TargetInitWithParam( CAM_ATTACH_TARGET *target, FMATRIX const *xformSrc,
	u_long64 targetHandle, u_long64 selfHandle, u_char mode, u_char shape,
	u_int groupId, u_int flags, u_char subId,
	void ( *hitCallback )( COL_OBJ *self, COL_OBJ *other ),
	u_char priority, u_int reserved15, u_int extraId )
{
	COL_OBJ	*hit ;

	hit = &target->hitSource ;

	COL_CreateObjectB( 0.5f, hit, xformSrc, targetHandle, selfHandle, 6, mode, shape,
		groupId, flags | COL_FLAG_SUPPRESS_OTHER, subId, 0, 1,
		hitCallback, priority, reserved15, 0xffffffff, extraId ) ;

	target->reserved10 = reserved15 ;
	COL_ExchangeHitSource( hit, target->handle ) ;
}

CAM_ATTACH_CLIENT *CAM_TargetFind( CAM_ATTACH_TARGET *handleHolder )
{
	CAM_ATTACH_CLIENT	*target ;
	CAM_ATTACH_CLIENT	*found ;

	found = NULL ;
	if( CAM_IsClientHandleValid( handleHolder->clientHandle ) ){
		target = CAM_ResolveClient( handleHolder->clientHandle ) ;
		if( ( target != NULL ) && ( target->targetHandle == handleHolder->handle ) ){
			found = target ;
		}
	}
	return found ;
}

u_int CAM_TargetBindSource( CAM_ATTACH_TARGET *target, COL_OBJ *source )
{
	COL_OBJ			*hit ;
	u_long64		linkHandle ;
	u_int			result ;

	result = 0 ;
	linkHandle = source->hit_target ;
	if( linkHandle != 0 ){
		if( CAM_TargetFind( target ) == NULL ){
			target->clientHandle = linkHandle ;
			target->lockCount = 0 ;
			hit = &target->hitSource ;
			hit->frame_flags |= COL_FRAME_RESERVED1 | COL_FRAME_DISABLED ;
			target->flags = ( target->flags & ~CAM_TARGET_F_LOCKED ) | CAM_TARGET_F_BOUND ;
			result = 1 ;
		}
	}
	return result ;
}

u_int CAM_TargetLock( CAM_ATTACH_TARGET *handleHolder )
{
	CAM_ATTACH_TARGET	*target ;
	CAM_ATTACH_CLIENT	*found ;
	u_int			result ;

	target = handleHolder ;
	result = 0xffffffff ;
	target->lockCount = target->lockCount + 1 ;
	if( target->lockCount < 4 ){
		found = CAM_TargetFind( handleHolder ) ;
		result = 0xffffffff ;
		if( ( found != NULL ) && ( found->targetHandle == target->handle ) ){
			target->flags |= CAM_TARGET_F_LOCKED ;
			result = 0 ;
			if( ( found->flags & CAM_TARGET_F_LOCKED ) != 0 ){
				result = 1 ;
				if( ( target->flags & CAM_TARGET_F_LOCKED ) == 0 ){
					result = 0 ;
				}
			}
		}
	}
	return result ;
}

void CAM_TargetMarkReady( CAM_ATTACH_TARGET *handleHolder )
{
	CAM_ATTACH_CLIENT	*target ;

	target = CAM_TargetFind( handleHolder ) ;
	if( target != NULL ){
		target->flags |= CAM_TARGET_F_READY ;
	}
}

void CAM_TargetSetupBasic( CAM_ATTACH_TARGET *target, FMATRIX *matrix,
	FMATRIX *sourceMatrix, FVECTOR *position, FVECTOR *rotation,
	u_int flags, float *rate )
{
	u_int	ready ;

	ready = CAM_TargetInitInterp( target, flags, rate ) ;
	if( ready ){
		target->boundMatrix = *matrix ;
		if( position == NULL ) position = &target->row0Default ;
		if( rotation == NULL ) rotation = &target->row1Default ;
		target->sourceMatrix = sourceMatrix ;
		target->rotAnglesPtr = &rotation->vx ;
		target->row0Ptr = position ;

		DBG_Printf( "attached (full reference) %d\n", ACT_TimerFrameCount ) ;
	}
}

void CAM_TargetSetupFull( CAM_ATTACH_TARGET *target, FMATRIX *matrix,
	FMATRIX *sourceMatrix, FVECTOR *position, FVECTOR *rotation,
	u_int flags, float *rate )
{
	u_int	ready ;

	ready = CAM_TargetInitInterp( target, flags, rate ) ;
	if( ready ){
		target->boundMatrix = *matrix ;
		target->sourceMatrix = sourceMatrix ;
		target->rotAnglesPtr = &target->row1Default.vx ;
		target->row0Ptr = &target->row0Default ;

		if( position != NULL ){
			target->row0Default = *position ;
		}

		if( rotation != NULL ){
			target->flags |= CAM_TARGET_F_ROTOVERRIDE ;
			MT_RotMatrixZ( &target->localMatrix, &target->localMatrix, rotation->vz ) ;
			MT_RotMatrixX( &target->localMatrix, &target->localMatrix, rotation->vx ) ;
			MT_RotMatrixY( &target->localMatrix, &target->localMatrix, rotation->vy ) ;
		}

		DBG_Printf( "attached (matrix reference only) %d\n", ACT_TimerFrameCount ) ;
	}
}

u_int CAM_TargetInitInterp( CAM_ATTACH_TARGET *target, u_int flags, float *interpRatePtr )
{
	CAM_ATTACH_CLIENT	*found ;
	u_int			ready ;
	u_int			newFlags ;
	float			rate ;

	found = CAM_TargetFind( target ) ;
	ready = FALSE ;
	if( found != NULL ){
		ready = TRUE ;

		if( ( target->flags & 0x7e ) != CAM_TARGET_F_LOCKED ){
			ready = FALSE ;
		}
	}
	if( ! ready ) return FALSE ;

	target->row0Default = CAM_Vf0Vector ;
	target->row1Default = CAM_Vf0Vector ;
	ClearMatrixIdentity( &target->localMatrix ) ;

	newFlags = ( target->flags & ~( CAM_TARGET_F_ROTOVERRIDE | CAM_TARGET_F_SLERP ) ) | CAM_TARGET_F_INTERP ;
	target->flags = newFlags ;

	if( ( flags & 8 ) != 0 ){
		target->flags = newFlags | CAM_TARGET_F_SLERP ;
		if( interpRatePtr == NULL ){
			target->interpRate = 0x1.99999ap-3f ;
		} else {
			target->interpRate = *interpRatePtr ;
		}
		rate = target->interpRate ;
		if( rate < 0.0f ){
			target->interpRate = 0.0f ;
		}
		if( 1.0f < rate ){
			target->interpRate = 1.0f ;
		}
		DBG_Printf( "fInterpRate:%f\n", target->interpRate ) ;
	}
	return TRUE ;
}


void CAM_TargetSetRotationFromStruct( CAM_ATTACH_TARGET *target, float rot3[ 3 ] )
{
	CAM_TargetBuildRotationMatrix( rot3[ 0 ], rot3[ 1 ], rot3[ 2 ], target ) ;
}

void CAM_TargetBuildRotationMatrix( float rx, float ry, float rz, CAM_ATTACH_TARGET *target )
{
	FMATRIX	*rot ;

	rot = &target->rotMatrix ;

	rot->m[ 0 ][ 0 ] = 0.0f ;	rot->m[ 0 ][ 1 ] = 0.0f ;	rot->m[ 0 ][ 2 ] = 0.0f ;	rot->m[ 0 ][ 3 ] = 0.0f ;
	rot->m[ 1 ][ 0 ] = 0.0f ;	rot->m[ 1 ][ 1 ] = 0.0f ;	rot->m[ 1 ][ 2 ] = 0.0f ;	rot->m[ 1 ][ 3 ] = 0.0f ;
	rot->m[ 2 ][ 0 ] = 0.0f ;	rot->m[ 2 ][ 1 ] = 0.0f ;	rot->m[ 2 ][ 2 ] = 0.0f ;	rot->m[ 2 ][ 3 ] = 0.0f ;
	rot->m[ 3 ][ 0 ] = 0.0f ;	rot->m[ 3 ][ 1 ] = 0.0f ;	rot->m[ 3 ][ 2 ] = 0.0f ;	rot->m[ 3 ][ 3 ] = 0.0f ;
	rot->m[ 0 ][ 0 ] = 1.0f ;
	rot->m[ 1 ][ 1 ] = 1.0f ;
	rot->m[ 2 ][ 2 ] = 1.0f ;
	rot->m[ 3 ][ 3 ] = 1.0f ;

	MT_RotMatrixZ( rot, rot, rz ) ;
	MT_RotMatrixX( rot, rot, rx ) ;
	MT_RotMatrixY( rot, rot, ry ) ;
}
