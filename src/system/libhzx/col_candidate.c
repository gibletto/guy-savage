#include "mgs_type.h"
#include "libhzx.h"

#include <math.h>

#include "../libgv/libgv.h"

static COL_CANDIDATE COL_SelfCollisionCtx;
static u_int COL_CandidateBufferIndex;
static u_int COL_CandidateQueryMode;
static COL_CANDIDATE *COL_CandidateCursor;

#define COL_CandidateListHead COL_SelfCollisionCtx.next

static int	col_NearlyZeroVec3( FVECTOR *v ) ;

static __attribute__(( noinline, noclone, noipa )) float col_candidate_rsqrt( float value )
{
	return 1.0f / sqrtf( value ) ;
}

static __attribute__(( noinline, noclone, noipa )) float col_candidate_sqrt( float value )
{
	value = sqrtf( value ) ;
	return value ;
}

void COL_InvokeLayerCallback( COL_OBJ *objA, COL_OBJ *objB )
{
	if( ( objB->flags & COL_FLAG_SUPPRESS_OTHER ) != 0 &&
		( objA->flags & COL_FLAG_NO_EYES ) != 0 &&
		objA->callback != NULL ){
		objA->callback( objA, objB ) ;
	}
}

void COL_ResetCandidateList( void )
{
	COL_CandidateListHead[ 1 ] = NULL ;
	COL_CandidateBufferIndex = 0 ;
	COL_CandidateQueryMode = 0 ;
	COL_CandidateCursor = NULL ;
	COL_CandidateListHead[ 0 ] = NULL ;
}

void COL_SwapCandidateBuffer( void )
{
	u_int	index ;

	COL_CandidateQueryMode = 0 ;
	index = COL_CandidateBufferIndex ;
	COL_CandidateBufferIndex = 1 - index ;
	COL_CandidateListHead[ index ] = NULL ;
	COL_CandidateCursor = NULL ;
}

void COL_SetMode( COL_CANDIDATE *obj )
{
	COL_ConstructObject( &obj->object ) ;
}

void COL_SetModeAndDetach( COL_CANDIDATE *obj, u_long flags )
{
	COL_DestroyObject( &obj->object, 2 ) ;
	if( ( flags & 1 ) != 0 ){
		MEM_Free( obj ) ;
	}
}

void COL_SetQueryMode( u_int mode )
{
	COL_CandidateQueryMode = mode ;
	COL_CandidateCursor = COL_CandidateListHead[ COL_CandidateBufferIndex ] ;
}

COL_CANDIDATE *COL_NextCandidate( COL_OBJ *owner )
{
	COL_CANDIDATE	*candidate ;
	COL_OBJ			*actor ;
	int				result ;

	if( COL_CandidateCursor == NULL ) return 0 ;

	do {
		result = 0 ;
		candidate = COL_CandidateCursor ;

		if( COL_IsHandleValid( candidate->object.candidate_owner_handle ) ){
			actor = COL_ResolveHandle( candidate->object.candidate_owner_handle ) ;
			if( ( actor->frame_flags & COL_FRAME_DISABLED ) == 0 && owner == actor ){
				result = 1 ;
			}
		}

		COL_CandidateCursor = candidate->next[ COL_CandidateBufferIndex ] ;

		if( result == 0 ) continue ;

		switch( COL_CandidateQueryMode ){
		case 0 :
			if( candidate->object.mode == 1 ) return candidate ;
			break ;
		case 1 :
			if( candidate->object.mode == 0 ) return candidate ;
			break ;
		case 2 :
			return candidate ;
		default :
			break ;
		}
	} while( COL_CandidateCursor != NULL ) ;

	return 0 ;
}

static int col_NearlyZeroVec3( FVECTOR *v )
{
	return ( fabsf( v->vx ) < 1e-06f && fabsf( v->vy ) < 1e-06f && fabsf( v->vz ) < 1e-06f ) ;
}

COL_CANDIDATE *COL_FindNearestCandidate( FVECTOR *pos, COL_OBJ *owner, float *distOut, u_int mode )
{
	COL_CANDIDATE	*candidate ;
	COL_CANDIDATE	*best ;
	FVECTOR			diff ;
	float			dist ;
	float			bestDist ;

	COL_SetQueryMode( mode ) ;
	best = NULL ;
	bestDist = 1e+08f ;

	while( ( candidate = COL_NextCandidate( owner ) ) != NULL ){
		diff.vx = pos->vx - candidate->object.traceMatrix.row[ 3 ].vx ;
		diff.vy = pos->vy - candidate->object.traceMatrix.row[ 3 ].vy ;
		diff.vz = pos->vz - candidate->object.traceMatrix.row[ 3 ].vz ;

		if( col_NearlyZeroVec3( &diff ) ){
			best = candidate ;
			bestDist = 0.0f ;
			break ;
		}

		dist = sqrtf( diff.vx * diff.vx + diff.vy * diff.vy + diff.vz * diff.vz ) ;
		if( dist < bestDist ){
			best = candidate ;
			bestDist = dist ;
		}
	}

	if( distOut != NULL ) *distOut = bestDist ;
	return best ;
}

COL_CANDIDATE *COL_FindNearestCandidateInCone( FVECTOR *pos, COL_OBJ *owner, float *distOut, u_int mode )
{
	COL_CANDIDATE	*candidate ;
	COL_CANDIDATE	*best ;
	FVECTOR			diff ;
	FVECTOR			dir ;
	FVECTOR			facingDir ;
	float			lensq ;
	float			facingLensq ;
	float			rlen ;
	float			dist ;
	float			bestDist ;
	float			cosAngle ;

	COL_SetQueryMode( mode ) ;
	best = NULL ;
	bestDist = 1e+08f ;

	while( ( candidate = COL_NextCandidate( owner ) ) != NULL ){
		diff.vx = pos->vx - candidate->object.traceMatrix.row[ 3 ].vx ;
		diff.vy = pos->vy - candidate->object.traceMatrix.row[ 3 ].vy ;
		diff.vz = pos->vz - candidate->object.traceMatrix.row[ 3 ].vz ;

		if( col_NearlyZeroVec3( &diff ) ){
			best = candidate ;
			bestDist = 0.0f ;
			break ;
		}

		lensq = diff.vx * diff.vx + diff.vy * diff.vy + diff.vz * diff.vz ;
		if( 1e-12f < lensq ){
			rlen = col_candidate_rsqrt( lensq ) ;
			dir.vx = diff.vx * rlen ;
			dir.vy = diff.vy * rlen ;
			dir.vz = diff.vz * rlen ;
		}

		if( col_NearlyZeroVec3( &candidate->facing ) ) continue ;

		facingLensq = candidate->facing.vx * candidate->facing.vx +
					  candidate->facing.vy * candidate->facing.vy +
					  candidate->facing.vz * candidate->facing.vz ;
		if( 1e-12f < facingLensq ){
			rlen = col_candidate_rsqrt( facingLensq ) ;
			facingDir.vx = candidate->facing.vx * rlen ;
			facingDir.vy = candidate->facing.vy * rlen ;
			facingDir.vz = candidate->facing.vz * rlen ;
		}

		cosAngle = facingDir.vx * dir.vx + facingDir.vy * dir.vy +
			facingDir.vz * dir.vz ;
		if( cosAngle < 0.06f ) continue ;

		dist = col_candidate_sqrt( lensq ) ;
		if( dist < bestDist ){
			best = candidate ;
			bestDist = dist ;
		}
	}

	if( distOut != NULL ) *distOut = bestDist ;
	return best ;
}

void COL_SetSelfCollisionState( int enable, long sentinel )
{
	if( sentinel != 0xffff ) return ;

	if( enable == 1 ){
		COL_SetMode( &COL_SelfCollisionCtx ) ;
	}
	if( enable == 0 ){
		COL_SetModeAndDetach( &COL_SelfCollisionCtx, 2 ) ;
	}
}

void COL_EnableSelfCollision( void )
{
	COL_SetSelfCollisionState( 1, 0xffff ) ;
}

void COL_DisableSelfCollision( void )
{
	COL_SetSelfCollisionState( 0, 0xffff ) ;
}
