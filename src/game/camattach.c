#include <math.h>

#include "mgs_type.h"
#include "camera.h"
#include "../system/libgv/libgv.h"
#include "../system/libgv/native_handle.h"
#include "../system/libeft/libeft.h"
#include <string.h>
#include "libmt.h"
#include "game.h"

CAM_ATTACH_METHOD_TABLE const CAM_AttachBaseVTable = {
	.destroy = CAM_AttachDestroy,
	.setupBasic = CAM_AttachInvokeMethod1,
	.setupFull = CAM_AttachInvokeMethod2
} ;

void CAM_AttachCreate( CAM_ATTACH_CLIENT *client )
{
	client->vtable = &CAM_AttachBaseVTable ;
	client->next = NULL ;
	client->reserved10 = 0 ;
	client->handle = 0 ;
	CAM_AttachClearFields( client ) ;

	client->handle = GS_HandleRegisterClient( client ) ;

	FX_SmallListInsert( client ) ;
}

void CAM_AttachDestroy( CAM_ATTACH_CLIENT *client, u_int freeFlag )
{
	GS_HandleRetire( client->handle, client ) ;
	client->handle = 0 ;
	client->vtable = &CAM_AttachBaseVTable ;
	FX_SmallListRemove( client ) ;
	if( ( freeFlag & 1 ) != 0 ){
		MEM_Free( client ) ;
	}
}

CAM_ATTACH_CLIENT *CAM_ResolveClient( u_long64 handle )
{
	return GS_HandleResolveClient( handle ) ;
}

int CAM_IsClientHandleValid( u_long64 handle )
{
	return CAM_ResolveClient( handle ) != NULL ;
}

void CAM_AttachClearFields( CAM_ATTACH_CLIENT *client )
{
	client->state = 0 ;
	client->targetHandle = 0 ;
	client->lockCount = 0 ;
	client->flags = 0 ;
}

CAM_ATTACH_TARGET *CAM_AttachFind( CAM_ATTACH_CLIENT *handleHolder )
{
	CAM_ATTACH_TARGET	*found ;

	if( CAM_IsTargetHandleValid( handleHolder->targetHandle ) == 0 ){
		return 0 ;
	}
	found = CAM_ResolveTarget( handleHolder->targetHandle ) ;
	if( found == 0 ){
		return 0 ;
	}
	if( found->clientHandle != handleHolder->handle ){
		return 0 ;
	}
	return found ;
}

int CAM_AttachGetStatus( CAM_ATTACH_CLIENT *handleHolder )
{
	CAM_ATTACH_TARGET	*found ;

	found = CAM_AttachFind( handleHolder ) ;
	if( found == 0 ){
		return -1 ;
	}
	return ( int )found->hitSource.sub_id ;
}

COL_OBJ *CAM_AttachGetResource( CAM_ATTACH_CLIENT *handleHolder )
{
	CAM_ATTACH_TARGET	*found ;
	u_long64			resource ;

	found = CAM_AttachFind( handleHolder ) ;
	if( found == 0 ){
		return 0 ;
	}
	resource = found->hitSource.damageTag ;
	if( resource == 0 || ! COL_IsHandleValid( resource ) ){
		return 0 ;
	}
	return COL_ResolveHandle( resource ) ;
}

u_int CAM_AttachIsValid( CAM_ATTACH_CLIENT *handleHolder )
{
	CAM_ATTACH_TARGET	*found ;

	found = CAM_AttachFind( handleHolder ) ;
	if( found == 0 || found->clientHandle != handleHolder->handle ){
		return FALSE ;
	}
	return TRUE ;
}

u_int CAM_AttachBindTarget( CAM_ATTACH_CLIENT *client, u_long64 targetHandle )
{
	if( targetHandle == 0 ){
		return FALSE ;
	}
	if( CAM_AttachIsValid( client ) != 0 ){
		return FALSE ;
	}

	DBG_Printf( "CAT_GrabStart : grab start!!!\n" ) ;
	client->targetHandle = targetHandle ;
	client->lockCount = 0 ;
	client->flags = ( client->flags & ~CAM_ATTACH_F_LOCKED ) | CAM_ATTACH_F_BOUND ;
	return TRUE ;
}

int CAM_AttachLock( CAM_ATTACH_CLIENT *client )
{
	CAM_ATTACH_CLIENT	*self ;
	CAM_ATTACH_TARGET	*found ;
	int					result ;

	self = client ;
	self->lockCount = self->lockCount + 1 ;
	if( self->lockCount >= 4 ){
		return -1 ;
	}

	found = CAM_AttachFind( client ) ;
	if( found == 0 ){
		return -1 ;
	}
	if( found->clientHandle != client->handle ){
		return -1 ;
	}

	self->flags |= CAM_ATTACH_F_LOCKED ;
	result = 0 ;
	if( ( self->flags & CAM_ATTACH_F_LOCKED ) != 0 ){
		result = 1 ;
		if( ( found->flags & CAM_ATTACH_F_LOCKED ) == 0 ){
			result = 0 ;
		}
	}
	return result ;
}

int CAM_AttachSetMatrix( CAM_ATTACH_CLIENT *client, FMATRIX *matrix )
{
	CAM_ATTACH_CLIENT	*self ;
	CAM_ATTACH_TARGET	*found ;

	self = client ;
	if( ( self->flags & CAM_ATTACH_F_MATRIX_SET ) != 0 ){
		self->flags &= ~CAM_ATTACH_F_MATRIX_SET ;
		return 1 ;
	}

	found = CAM_AttachFind( client ) ;
	if( found == 0 ){
		return -1 ;
	}
	if( ( found->flags & CAM_ATTACH_F_LOCKED ) == 0 ){
		return -2 ;
	}
	if( found->clientHandle != client->handle ){
		DBG_Printf( "GRAB_CATCH : consistency error\n" ) ;
		DBG_Printf( "0x%16lx  0x%16lx\n", found->clientHandle, client->handle ) ;
		return -2 ;
	}

	found->boundMatrix = *matrix ;
	return 0 ;
}

void CAM_AttachResetBinding( CAM_ATTACH_CLIENT *client )
{
	client->targetHandle = 0 ;
	client->flags &= ~CAM_ATTACH_F_LOCKED ;
	client->lockCount = 0 ;
}

void CAM_AttachInitMatrix( CAM_ATTACH_CLIENT *client, FMATRIX *matrix )
{
	CAM_ATTACH_TARGET	*found ;

	if( CAM_AttachIsValid( client ) == 0 ){
		return ;
	}
	found = CAM_AttachFind( client ) ;
	if( found == 0 ){
		return ;
	}
	found->flags |= CAM_ATTACH_F_MATRIX_SET ;
	found->boundMatrix = *matrix ;
}

void CAM_AttachSetOffsetDefault( CAM_ATTACH_CLIENT *client, FMATRIX *matrix, FVECTOR *offsetVec, u_long64 targetHandle )
{
	CAM_AttachApplyOffset( client, matrix, offsetVec, targetHandle ) ;
}

void CAM_AttachSetOffsetScaled( float scale, CAM_ATTACH_CLIENT *client, FMATRIX *matrix, FVECTOR *basis, u_long64 targetHandle )
{
	FVECTOR	offset ;

	MT_ScaleVector( &offset, scale, basis ) ;
	offset.vw = 1.0f ;
	CAM_AttachApplyOffset( client, matrix, &offset, targetHandle ) ;
}

void CAM_AttachApplyOffset( CAM_ATTACH_CLIENT *client, FMATRIX *matrix, FVECTOR *offsetVec, u_long64 targetHandle )
{
	CAM_ATTACH_TARGET	*found ;

	if( CAM_AttachIsValid( client ) == 0 ){
		return ;
	}
	found = CAM_AttachFind( client ) ;
	if( found == 0 ){
		return ;
	}
	CAM_AttachSetOffsetData( found, matrix, offsetVec, targetHandle ) ;
}

void CAM_AttachSetFlag10( CAM_ATTACH_CLIENT *client )
{
	CAM_ATTACH_TARGET	*found ;

	if( CAM_AttachIsValid( client ) == 0 ){
		return ;
	}
	found = CAM_AttachFind( client ) ;
	if( found == 0 ){
		return ;
	}
	CAM_AttachSetFlagOption( found ) ;
}

void CAM_AttachSetTargetPtr( CAM_ATTACH_CLIENT *client, u_long64 targetHandle )
{
	CAM_ATTACH_TARGET	*found ;

	if( CAM_AttachIsValid( client ) == 0 ){
		return ;
	}
	found = CAM_AttachFind( client ) ;
	if( found == 0 ){
		return ;
	}
	CAM_AttachSetTargetPointer( found, targetHandle ) ;
}

#define CAM_ATTACH_F_METHOD_GATE_MASK	0x7e

static CAM_ATTACH_TARGET *attach_method_target( CAM_ATTACH_CLIENT *client )
{
	CAM_ATTACH_TARGET *target ;

	target = CAM_AttachFind( client ) ;
	if( target == NULL ) return NULL ;
	if( CAM_TargetFind( target ) == NULL ||
		( target->flags & CAM_ATTACH_F_METHOD_GATE_MASK ) != CAM_ATTACH_F_LOCKED ){
		return NULL ;
	}
	return target ;
}

int CAM_AttachInvokeMethod1( CAM_ATTACH_CLIENT *client, FMATRIX *matrix,
	FMATRIX *sourceMatrix, FVECTOR *position, FVECTOR *rotation,
	u_int flags, float *rate )
{
	CAM_ATTACH_TARGET *target ;

	target = attach_method_target( client ) ;
	if( target == NULL ) return FALSE ;
	target->classDesc->setupBasic( target, matrix,
		sourceMatrix, position, rotation, flags, rate ) ;
	return TRUE ;
}

int CAM_AttachInvokeMethod2( CAM_ATTACH_CLIENT *client, FMATRIX *matrix,
	FMATRIX *sourceMatrix, FVECTOR *position, FVECTOR *rotation,
	u_int flags, float *rate )
{
	CAM_ATTACH_TARGET *target ;

	target = attach_method_target( client ) ;
	if( target == NULL ) return FALSE ;
	target->classDesc->setupFull( target, matrix,
		sourceMatrix, position, rotation, flags, rate ) ;
	return TRUE ;
}

int CAM_AttachInvokeMethod3( CAM_ATTACH_CLIENT *client, int side )
{
	CAM_ATTACH_TARGET *target ;
	CAM_TARGET_METHOD_TABLE const *methods ;
	int result ;

	target = CAM_AttachFind( client ) ;
	if( target == NULL ) return FALSE ;

	result = ( target->flags & CAM_ATTACH_F_METHOD34 ) != 0 ;
	if( result ){
		methods = target->classDesc ;
		methods->setAttackSide( target, side ) ;
	}
	return result ;
}

int CAM_AttachInvokeMethod4( CAM_ATTACH_CLIENT *client, FMATRIX *matrix )
{
	CAM_ATTACH_TARGET *target ;
	CAM_TARGET_METHOD_TABLE const *methods ;
	int result ;

	target = CAM_AttachFind( client ) ;
	if( target == NULL ) return FALSE ;

	result = ( target->flags & CAM_ATTACH_F_METHOD34 ) != 0 ;
	if( result ){
		methods = target->classDesc ;
		methods->notifyGrab( target, matrix ) ;
	}
	return result ;
}

void CAM_AttachPing( CAM_ATTACH_CLIENT *handleHolder )
{
	CAM_AttachIsValid( handleHolder ) ;
}

void CAM_AttachSetOffsetData( CAM_ATTACH_TARGET *target, FMATRIX *matrix, FVECTOR *offsetVec, u_long64 targetHandle )
{
	target->flags |= CAM_ATTACH_F_OFFSET_SET ;
	target->releaseVelocity = *offsetVec ;
	target->boundMatrix = *matrix ;
	target->releaseTargetHandle = targetHandle ;
}

void CAM_AttachSetFlagOption( CAM_ATTACH_TARGET *target )
{
	target->flags |= CAM_ATTACH_F_OPTION10 ;
}

void CAM_AttachSetTargetPointer( CAM_ATTACH_TARGET *target, u_long64 targetHandle )
{
	target->releaseTargetHandle = targetHandle ;
	target->flags |= CAM_ATTACH_F_TARGETPTR ;
}

#define CAM_ATTACH_UPD_OK			0
#define CAM_ATTACH_UPD_NO_TARGET	0xffffffff
#define CAM_ATTACH_UPD_MISMATCH		0xfffffffe
#define CAM_ATTACH_UPD_MATRIX_SET	1
#define CAM_ATTACH_UPD_OFFSET_SET	2
#define CAM_ATTACH_UPD_OPTION10		3
#define CAM_ATTACH_UPD_TARGETPTR	4

u_int CAM_AttachUpdate( CAM_ATTACH_TARGET *target, FMATRIX *outMatrix )
{
	CAM_ATTACH_CLIENT	*bound ;

	if( ( target->flags & CAM_ATTACH_F_TARGETPTR ) != 0 ){
		COL_ResolveGrabHazard( target, outMatrix ) ;
		target->flags &= ~CAM_ATTACH_F_TARGETPTR ;
		return CAM_ATTACH_UPD_TARGETPTR ;
	}
	if( ( target->flags & CAM_ATTACH_F_OPTION10 ) != 0 ){
		COL_ResolveGrabHazard( target, outMatrix ) ;
		target->flags &= ~CAM_ATTACH_F_OPTION10 ;
		return CAM_ATTACH_UPD_OPTION10 ;
	}
	if( ( target->flags & CAM_ATTACH_F_OFFSET_SET ) != 0 ){
		COL_ResolveGrabHazard( target, outMatrix ) ;
		target->flags &= ~CAM_ATTACH_F_OFFSET_SET ;
		return CAM_ATTACH_UPD_OFFSET_SET ;
	}
	if( ( target->flags & CAM_ATTACH_F_MATRIX_SET ) != 0 ){
		COL_ResolveGrabHazard( target, outMatrix ) ;
		target->flags &= ~CAM_ATTACH_F_MATRIX_SET ;
		return CAM_ATTACH_UPD_MATRIX_SET ;
	}

	bound = CAM_TargetFind( target ) ;
	if( bound == 0 ){
		return CAM_ATTACH_UPD_NO_TARGET ;
	}
	if( ( bound->flags & CAM_TARGET_F_LOCKED ) == 0 ){
		return CAM_ATTACH_UPD_MISMATCH ;
	}

	if( ( target->flags & CAM_TARGET_F_INTERP ) != 0 ){
		CAM_AttachUpdateTransform( target, outMatrix ) ;
	}

	if( bound->targetHandle != target->handle ){
		DBG_Printf( "GRABBED : consistency error\n" ) ;
		DBG_Printf( "0x%16lx  0x%16lx\n", bound->targetHandle, target->handle ) ;
		return CAM_ATTACH_UPD_MISMATCH ;
	}
	return CAM_ATTACH_UPD_OK ;
}

#define CAM_TARGET_F_RESET_MASK	0x03fe

void CAM_TargetResetBinding( CAM_ATTACH_TARGET *target )
{
	COL_OBJ	*hitSource ;

	target->clientHandle = 0 ;
	hitSource = &target->hitSource ;
	hitSource->frame_flags &= ~( COL_FRAME_RESERVED1 | COL_FRAME_DISABLED ) ;
	target->row0Ptr = &target->row0Default ;
	target->rotAnglesPtr = &target->row1Default.vx ;
	target->sourceMatrix = NULL ;
	target->flags &= ~CAM_TARGET_F_RESET_MASK ;
	target->lockCount = 0 ;
}

#define CAM_ATTACH_SLERP_DOT_THRESH		0x1.fae148p-1f
#define CAM_ATTACH_SLERP_SNAP_DISTSQ		2500.0f

void CAM_AttachUpdateTransform( CAM_ATTACH_TARGET *target, FMATRIX *outMatrix )
{
	FMATRIX	combined ;
	FVECTOR	quatPrev ;
	FVECTOR	quatNew ;
	FMATRIX	blended ;
	float	blendWeight ;
	float	dot0, dot1, dot2 ;
	float	dx, dy, dz ;

	CAM_AttachCombineMatrices( target, &combined ) ;

	if( ( target->flags & CAM_TARGET_F_SLERP ) != 0 ){
		MT_MatrixToQuat( &quatPrev, outMatrix ) ;
		MT_MatrixToQuat( &quatNew, &combined ) ;
		MT_QuatSlerp( target->interpRate, &quatNew, &quatPrev, &quatNew ) ;
		MT_QuatNormalize( &quatNew, &quatNew ) ;
		MT_QuatToMatrix( &blended, &quatNew ) ;

		blendWeight = target->interpRate ;
		blended.m[ 3 ][ 0 ] = outMatrix->m[ 3 ][ 0 ] * ( 1.0f - blendWeight ) + combined.m[ 3 ][ 0 ] * blendWeight ;
		blended.m[ 3 ][ 1 ] = outMatrix->m[ 3 ][ 1 ] * ( 1.0f - blendWeight ) + combined.m[ 3 ][ 1 ] * blendWeight ;
		blended.m[ 3 ][ 2 ] = outMatrix->m[ 3 ][ 2 ] * ( 1.0f - blendWeight ) + combined.m[ 3 ][ 2 ] * blendWeight ;
		blended.m[ 3 ][ 3 ] = outMatrix->m[ 3 ][ 3 ] * ( 1.0f - blendWeight ) + combined.m[ 3 ][ 3 ] * blendWeight ;

		dot0 = combined.m[ 0 ][ 0 ] * blended.m[ 0 ][ 0 ] + combined.m[ 0 ][ 1 ] * blended.m[ 0 ][ 1 ] + combined.m[ 0 ][ 2 ] * blended.m[ 0 ][ 2 ] ;
		dot1 = combined.m[ 1 ][ 0 ] * blended.m[ 1 ][ 0 ] + combined.m[ 1 ][ 1 ] * blended.m[ 1 ][ 1 ] + combined.m[ 1 ][ 2 ] * blended.m[ 1 ][ 2 ] ;
		dot2 = combined.m[ 2 ][ 0 ] * blended.m[ 2 ][ 0 ] + combined.m[ 2 ][ 1 ] * blended.m[ 2 ][ 1 ] + combined.m[ 2 ][ 2 ] * blended.m[ 2 ][ 2 ] ;
		dx = combined.m[ 3 ][ 0 ] - blended.m[ 3 ][ 0 ] ;
		dy = combined.m[ 3 ][ 1 ] - blended.m[ 3 ][ 1 ] ;
		dz = combined.m[ 3 ][ 2 ] - blended.m[ 3 ][ 2 ] ;

		if( dot0 <= CAM_ATTACH_SLERP_DOT_THRESH || dot1 <= CAM_ATTACH_SLERP_DOT_THRESH ||
			dot2 <= CAM_ATTACH_SLERP_DOT_THRESH ||
			( dx * dx + dy * dy + dz * dz ) >= CAM_ATTACH_SLERP_SNAP_DISTSQ ){
			*outMatrix = blended ;
			return ;
		}

		DBG_Printf( "interpolation complete (%d)\n", ACT_TimerFrameCount ) ;
		target->interpRate = 1.0f ;
		target->flags &= ~CAM_TARGET_F_SLERP ;
	}

	*outMatrix = combined ;
}

static void attach_mul_matrix( FMATRIX *dst, FMATRIX *a, FMATRIX *b )
{
	FMATRIX	result ;
	int		i ;

	for( i = 0 ; i < 4 ; i++ ){
		result.m[ i ][ 0 ] = a->m[ i ][ 0 ] * b->m[ 0 ][ 0 ] + a->m[ i ][ 1 ] * b->m[ 1 ][ 0 ] + a->m[ i ][ 2 ] * b->m[ 2 ][ 0 ] + a->m[ i ][ 3 ] * b->m[ 3 ][ 0 ] ;
		result.m[ i ][ 1 ] = a->m[ i ][ 0 ] * b->m[ 0 ][ 1 ] + a->m[ i ][ 1 ] * b->m[ 1 ][ 1 ] + a->m[ i ][ 2 ] * b->m[ 2 ][ 1 ] + a->m[ i ][ 3 ] * b->m[ 3 ][ 1 ] ;
		result.m[ i ][ 2 ] = a->m[ i ][ 0 ] * b->m[ 0 ][ 2 ] + a->m[ i ][ 1 ] * b->m[ 1 ][ 2 ] + a->m[ i ][ 2 ] * b->m[ 2 ][ 2 ] + a->m[ i ][ 3 ] * b->m[ 3 ][ 2 ] ;
		result.m[ i ][ 3 ] = a->m[ i ][ 0 ] * b->m[ 0 ][ 3 ] + a->m[ i ][ 1 ] * b->m[ 1 ][ 3 ] + a->m[ i ][ 2 ] * b->m[ 2 ][ 3 ] + a->m[ i ][ 3 ] * b->m[ 3 ][ 3 ] ;
	}
	*dst = result ;
}

static void attach_transform_vec3( FVECTOR *dst, FVECTOR *v, FMATRIX *m )
{
	dst->vx = v->vx * m->m[ 0 ][ 0 ] + v->vy * m->m[ 1 ][ 0 ] + v->vz * m->m[ 2 ][ 0 ] ;
	dst->vy = v->vx * m->m[ 0 ][ 1 ] + v->vy * m->m[ 1 ][ 1 ] + v->vz * m->m[ 2 ][ 1 ] ;
	dst->vz = v->vx * m->m[ 0 ][ 2 ] + v->vy * m->m[ 1 ][ 2 ] + v->vz * m->m[ 2 ][ 2 ] ;
}

void CAM_AttachCombineMatrices( CAM_ATTACH_TARGET *target, FMATRIX *outMatrix )
{
	FMATRIX	*rowMatrix ;
	float	*rotAngles ;
	int		noRotation ;
	FVECTOR	transformed ;

	rowMatrix = target->sourceMatrix ;
	*outMatrix = *rowMatrix ;

	rotAngles = target->rotAnglesPtr ;
	noRotation = ( fabsf( rotAngles[ 0 ] ) < 1e-06f &&
	               fabsf( rotAngles[ 1 ] ) < 1e-06f &&
	               fabsf( rotAngles[ 2 ] ) < 1e-06f ) ;

	if( noRotation || ( target->flags & CAM_TARGET_F_ROTOVERRIDE ) != 0 ){
		if( ( target->flags & CAM_TARGET_F_ROTOVERRIDE ) != 0 ){
			attach_mul_matrix( outMatrix, &target->localMatrix, outMatrix ) ;
		}
	}
	else {
		target->localMatrix.m[ 0 ][ 0 ] = 0.0f ;	target->localMatrix.m[ 0 ][ 1 ] = 0.0f ;	target->localMatrix.m[ 0 ][ 2 ] = 0.0f ;	target->localMatrix.m[ 0 ][ 3 ] = 0.0f ;
		target->localMatrix.m[ 1 ][ 0 ] = 0.0f ;	target->localMatrix.m[ 1 ][ 1 ] = 0.0f ;	target->localMatrix.m[ 1 ][ 2 ] = 0.0f ;	target->localMatrix.m[ 1 ][ 3 ] = 0.0f ;
		target->localMatrix.m[ 2 ][ 0 ] = 0.0f ;	target->localMatrix.m[ 2 ][ 1 ] = 0.0f ;	target->localMatrix.m[ 2 ][ 2 ] = 0.0f ;	target->localMatrix.m[ 2 ][ 3 ] = 0.0f ;
		target->localMatrix.m[ 3 ][ 0 ] = 0.0f ;	target->localMatrix.m[ 3 ][ 1 ] = 0.0f ;	target->localMatrix.m[ 3 ][ 2 ] = 0.0f ;	target->localMatrix.m[ 3 ][ 3 ] = 0.0f ;
		target->localMatrix.m[ 0 ][ 0 ] = 1.0f ;
		target->localMatrix.m[ 1 ][ 1 ] = 1.0f ;
		target->localMatrix.m[ 2 ][ 2 ] = 1.0f ;
		target->localMatrix.m[ 3 ][ 3 ] = 1.0f ;

		MT_RotMatrixZ( &target->localMatrix, &target->localMatrix, rotAngles[ 2 ] ) ;
		MT_RotMatrixX( &target->localMatrix, &target->localMatrix, rotAngles[ 0 ] ) ;
		MT_RotMatrixY( &target->localMatrix, &target->localMatrix, rotAngles[ 1 ] ) ;

		attach_mul_matrix( outMatrix, &target->localMatrix, outMatrix ) ;
	}

	attach_mul_matrix( outMatrix, &target->rotMatrix, outMatrix ) ;

	attach_transform_vec3( &transformed, target->row0Ptr, rowMatrix ) ;
	outMatrix->m[ 3 ][ 0 ] += transformed.vx ;
	outMatrix->m[ 3 ][ 1 ] += transformed.vy ;
	outMatrix->m[ 3 ][ 2 ] += transformed.vz ;

	rowMatrix = target->sourceMatrix ;
	attach_transform_vec3( &transformed, &target->positionOffset, rowMatrix ) ;
	outMatrix->m[ 3 ][ 0 ] += transformed.vx ;
	outMatrix->m[ 3 ][ 1 ] += transformed.vy ;
	outMatrix->m[ 3 ][ 2 ] += transformed.vz ;
}

COL_OBJ *CAM_AttachReleaseTarget( CAM_ATTACH_TARGET *target )
{
	if( COL_IsHandleValid( target->releaseTargetHandle ) != 0 ){
		return COL_ResolveHandle( target->releaseTargetHandle ) ;
	}

	return NULL ;
}
