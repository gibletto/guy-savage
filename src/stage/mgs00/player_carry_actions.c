/* One three-action moveset per category of thing the player can pick up and
   throw - pole, loose debris, medium and large bodies - matching the
   MGS00_PLAYER_ATTACH_GROUP_* bits that select them. */
#include "player_carry_actions.h"
#include "player_wolf_actions.h"

#include "../../game/camera.h"

#include <math.h>
#include "libmt.h"
#include "libgv.h"
#include "pc_runtime.h"
#include "stage_math.h"
#include "pole.h"
#include "frame_feedback_joint.h"
#include "../../system/libmt/libmt.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "libsnd.h"

#define MGS00_INITIAL_VECTOR_EPSILON	1.0e-6F
#define MGS00_INITIAL_NO_PLAY_TIME	9999999.0F

typedef struct _MGS00_INITIAL_ACTION_DATA {
	float	reserved00 ;
	float	queueTime ;
	float	lockTime ;
} MGS00_INITIAL_ACTION_DATA ;

typedef struct _MGS00_INITIAL_ACTION00_DATA {
	float	reserved00[ 7 ] ;
	float	attackAttributes ;
	float	attackSubAttributes ;
} MGS00_INITIAL_ACTION00_DATA ;

typedef char mgs00_initial_motion_flags_check[
	__builtin_offsetof( MGS00_MOTION_CHANNEL, flags ) == 0x10 + 4 * sizeof( void * ) ?
	1 : -1 ] ;
typedef char mgs00_initial_motion_time_check[
	__builtin_offsetof( MGS00_MOTION_CHANNEL, playTime ) == 0x28 + 4 * sizeof( void * ) &&
	__builtin_offsetof( MGS00_MOTION_CHANNEL, playTick ) == 0x2c + 4 * sizeof( void * ) ?
	1 : -1 ] ;
typedef char mgs00_initial_attach_flags_check[
	__builtin_offsetof( CAM_ATTACH_TARGET, hitSource.group_id ) == 0x270 + 8 * sizeof( void * ) ?
	1 : -1 ] ;

static int player_initial_vector_is_zero( FVECTOR const *vector )
{
	return fabsf( vector->vx ) < MGS00_INITIAL_VECTOR_EPSILON &&
		fabsf( vector->vy ) < MGS00_INITIAL_VECTOR_EPSILON &&
		fabsf( vector->vz ) < MGS00_INITIAL_VECTOR_EPSILON ;
}

static float player_initial_play_time( MGS00_CHARACTER const *character )
{
	MGS00_MOTION const *motion ;

	motion = character->motion ;
	if( motion == NULL ) return MGS00_INITIAL_NO_PLAY_TIME ;
	return motion->channels->playTime ;
}

static int player_initial_motion_crossed( MGS00_CHARACTER const *character,
	float frame )
{
	MGS00_MOTION const *motion ;
	MGS00_MOTION_CHANNEL const *channel ;

	motion = character->motion ;
	if( motion == NULL ) return 1 ;
	channel = motion->channels ;
	return frame <= channel->playTime &&
		channel->playTime < frame + channel->playTick ;
}

static int player_initial_motion_complete( MGS00_CHARACTER const *character )
{
	MGS00_MOTION const *motion ;

	motion = character->motion ;
	if( motion == NULL ) return 1 ;
	return ( motion->channels->flags & MGS00_MOTION_CHANNEL_ENDING ) != 0 ;
}

static void player_initial_copy_input_direction( MGS00_CHARACTER *character )
{
	if( character->grounded != 0 &&
	    !player_initial_vector_is_zero( &character->moveDirection ) ){
		character->orientDirection.vx = character->moveDirection.vx ;
		character->orientDirection.vy = character->moveDirection.vy ;
		character->orientDirection.vz = character->moveDirection.vz ;
	}
}

static int player_initial_target_ready( MGS00_PLAYER const *player )
{
	COL_OBJ *target ;

	if( COL_IsHandleValid( player->attackTargetHandle ) == 0 ) return 0 ;
	target = COL_ResolveHandle( player->attackTargetHandle ) ;
	return target != NULL && ( target->frame_flags & MGS00_COL_FRAME_TARGET_REJECT ) == 0 ;
}

static u_int player_initial_float_to_uint( float value )
{
	if( 2147483648.0F <= value ){
		return ( u_int )( int )( value - 2147483648.0F ) |
			0x80000000U ;
	}
	return ( u_int )( int )value ;
}

static void player_initial_reset_phase( MGS00_CHARACTER *character,
	short phase )
{
	MGS00_ActionStateSetPhase( &character->actionState, phase ) ;
}

void MGS00_PlayerInitialAction00Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_INITIAL_ACTION00_DATA *data ;
	COL_OBJ *target ;
	FVECTOR start, end ;
	float startTime, endTime, playTime, speed ;
	int motionNo ;
	u_int group ;

	player = ( MGS00_PLAYER * )character ;
	data = ( MGS00_INITIAL_ACTION00_DATA * )character->actionData ;
	target = COL_ResolveHandle( player->attackTargetHandle ) ;
	if( character->actionTime == 0 ){
		MGS00_CollisionSetAttach( &player->collision,
			player->attach0.handle ) ;
		player->collision.object.attackAttributes =
			player_initial_float_to_uint( data->attackAttributes ) ;
		player->collision.object.attackSubAttributes =
			player_initial_float_to_uint( data->attackSubAttributes ) ;
		player_initial_reset_phase( character, 1 ) ;
	}
	character->applyMotionRoot = 1 ;

	switch( character->actionState.phases[ 0 ] ){
	  case 0:
		if( !player_initial_target_ready( player ) ){
			DBG_Printf( "grab target disappeared mid-grab\n" ) ;
			character->actionLock = 1 ;
			character->flags |= MGS00_CHAR_ACTION_OVERRIDE ;
			break ;
		}
		if( time >= 151 ){
			DBG_Printf( "giving up the grab\n" ) ;
			character->actionLock = 1 ;
			character->flags |= MGS00_CHAR_ACTION_OVERRIDE ;
			break ;
		}
		if( player->attackTargetDistance < 700.0F ) motionNo = 11 ;
		else if( 900.0F < player->attackTargetDistance ) motionNo = 10 ;
		else{
			player_initial_reset_phase( character, 1 ) ;
			break ;
		}
		MGS00_PlayerSetMotion( player, motionNo, 0, 30, 0, 0,
			( u_long )-1 ) ;
		return ;

	  case 1:
		if( !player_initial_target_ready( player ) ){
			DBG_Printf( "grab target disappeared mid-grab\n" ) ;
			character->actionLock = 1 ;
			character->flags |= MGS00_CHAR_ACTION_OVERRIDE ;
			break ;
		}
		target = COL_ResolveHandle( player->attackTargetHandle ) ;
		motionNo = 27 ;
		speed = 5.0F ;
		group = target->group_id & 0x0003f000U ;
		if( group == 0x00001000U ){
			DBG_Printf( "grab: pole\n" ) ;
			motionNo = 57 ;
		}else if( group == 0x00002000U ){
			DBG_Printf( "grab: dropped object\n" ) ;
			motionNo = 293 ;
			speed = 15.0F ;
		}
		MGS00_PlayerSetMotion( player, motionNo, 1, 30, 0, 0,
			( u_long )-1 ) ;
		MGS00_PlayerSetMotionSpeed( player, speed ) ;
		player_initial_reset_phase( character, 2 ) ;
		break ;

	  case 2:
		if( CAM_AttachIsValid( &player->attach0 ) ==
		    0 && player->attach0.state == 0 ){
			group = target->group_id & 0x0003f000U ;
			startTime = 0.0F ;
			endTime = 0.0F ;
			if( group == 0x00002000U ){
				startTime = 80.0F ;
				endTime = 100.0F ;
			}else if( group == 0x00001000U ||
				 group == 0x00008000U ||
				 group == 0x00010000U ){
				startTime = 40.0F ;
				endTime = 45.0F ;
			}
			start.vx = character->worldMatrix.m[ 3 ][ 0 ] ;
			start.vy = character->worldMatrix.m[ 3 ][ 1 ] ;
			start.vz = character->worldMatrix.m[ 3 ][ 2 ] ;
			start.vw = character->worldMatrix.m[ 3 ][ 3 ] ;
			end.vx = start.vx + character->worldMatrix.m[ 2 ][ 0 ] ;
			end.vy = start.vy + character->worldMatrix.m[ 2 ][ 1 ] ;
			end.vz = start.vz + character->worldMatrix.m[ 2 ][ 2 ] ;
			end.vw = start.vw + character->worldMatrix.m[ 2 ][ 3 ] ;
			playTime = player_initial_play_time( character ) ;
			if( startTime <= playTime && playTime <= endTime ){
				MGS00_PlayerCollisionTraceSegment( 1200.0F,
					&player->collision, &character->worldMatrix,
					&start, &end, 0, player->attackTargetHandle, 0 ) ;
			}else{
				player->collision.object.frame_flags |=
					COL_FRAME_DISABLED ;
			}
		}
		break ;

	  default:
		return ;
	}

	if( ( character->flags & MGS00_CHAR_CAMERA_ATTACHED ) != 0 ){
		character->actionLock = 1 ;
	}
	playTime = player_initial_play_time( character ) ;
	if( player_initial_motion_complete( character ) || playTime > 100.0F ){
		character->actionLock = 1 ;
		character->flags |= MGS00_CHAR_ACTION_OVERRIDE ;
	}
	if( playTime > 20.0F ) player->chainAttached = 0 ;
}

void MGS00_PlayerInitialAction01Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER			*player ;
	MGS00_INITIAL_ACTION_DATA	*data ;
	float				playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = ( MGS00_INITIAL_ACTION_DATA * )character->actionData ;

	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 299, 0, 30, 0, 0,
			( u_long )-1 ) ;
		player_initial_copy_input_direction( character ) ;
	}

	playTime = player_initial_play_time( character ) ;
	player->chainAttached = playTime <= 20.0F ;
	MGS00_PlayerSetMotionSpeed( player, -1.0F ) ;

	if( 80.0F <= playTime && playTime <= 85.0F &&
	    ( character->input->currentButtons & 0x100U ) != 0 ){
		MGS00_PlayerSetMotionSpeed( player, 1.0F ) ;
		if( playTime == 85.0F ){
			MGS00_PlayerBeginControlTransition( player, 10 ) ;
			if( player->chainAttached == 0 ){
				player_initial_copy_input_direction( character ) ;
			}else{
				player->chainAttached = 1 ;
			}
			player->attackTargetHandle = 0 ;
		}
	}

	if( 100.0F <= playTime && playTime <= 130.0F &&
	    CAM_AttachIsValid( &player->attach0 ) != 0 ){
		CAM_AttachInvokeMethod4( &player->attach0,
			&character->worldMatrix ) ;
	}
	if( character->groundDistance <= 100.0F ){
		character->groundBlocked = 0 ;
		character->flags &= ~MGS00_CHAR_JUMPING ;
	}

	character->actionQueueGate = data->queueTime <= playTime ;
	character->actionLock = data->lockTime <= playTime ;
	character->applyMotionRoot = character->grounded ;
	if( 250.0F <= playTime ){
		character->actionLock = 1 ;
		character->flags |= MGS00_CHAR_ACTION_OVERRIDE ;
	}
}

void MGS00_PlayerInitialAction02Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER			*player ;
	CAM_ATTACH_TARGET		*attach ;
	FMATRIX				matrix, rotation ;
	FVECTOR				offset ;
	u_int				mode ;
	float				playTime, speed ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;

	if( character->actionTime == 0 ){
		if( CAM_AttachFind( &player->attach0 ) ==
		    NULL ){
			DBG_Printf( "the held object was detached somehow.\n" ) ;
			character->actionLock = 1 ;
			character->flags |= MGS00_CHAR_ACTION_OVERRIDE ;
			return ;
		}

		speed = 5.0F ;
		attach = CAM_AttachFind(
			&player->attach0 ) ;
		mode = attach->hitSource.group_id & 0x0003f000U ;
		switch( mode ){
		  case 0x00001000:
			DBG_Printf( "throw: pole\n" ) ;
			break ;
		  case 0x00002000:
			speed = 20.0F ;
			DBG_Printf( "throw: dropped object\n" ) ;
			break ;
		  case 0x00008000:
			DBG_Printf( "throw: humanoid (medium)\n" ) ;
			break ;
		  case 0x00010000:
			DBG_Printf( "throw: humanoid (large)\n" ) ;
			break ;
		}
		MGS00_PlayerSetMotion( player, 194, 1, 30, 0, 0,
			( u_long )-1 ) ;
		MGS00_PlayerSetMotionSpeed( player, speed ) ;
		player_initial_copy_input_direction( character ) ;
	}

	character->applyMotionRoot = 1 ;
	if( character->actionState.phases[ 0 ] != 0 ) return ;

	if( player_initial_motion_crossed( character, 200.0F ) ){
		matrix = character->worldMatrix ;
		matrix.m[ 3 ][ 0 ] = 0.0F ;
		matrix.m[ 3 ][ 1 ] = 0.0F ;
		matrix.m[ 3 ][ 2 ] = 0.0F ;
		matrix.m[ 3 ][ 3 ] = 1.0F ;
		MT_UnitMatrix( &rotation ) ;
		MT_RotMatrixX( &rotation, &rotation, -0.34906584F ) ;
		MT_MulMatrix( &matrix, &matrix, &rotation ) ;
		offset.vx = matrix.m[ 2 ][ 0 ] * 300.0F ;
		offset.vy = matrix.m[ 2 ][ 1 ] * 300.0F ;
		offset.vz = matrix.m[ 2 ][ 2 ] * 300.0F ;
		DBG_Printf( "PLAYER : threw %d\n",
			ACT_TimerFrameCount ) ;
		CAM_AttachSetOffsetDefault(
			&player->attach0,
			&character->worldMatrix, &offset,
			character->collisionDamage.handle ) ;
		CAM_AttachResetBinding(
			&player->attach0 ) ;
		player->attach0.state = 0 ;
		character->flags &= ~MGS00_CHAR_CAMERA_ATTACHED ;
		player->stateFlags &= ~0x30000000ULL ;
	}

	if( player_initial_motion_complete( character ) ){
		character->actionLock = 1 ;
		character->flags |= MGS00_CHAR_ACTION_OVERRIDE ;
	}
	playTime = player_initial_play_time( character ) ;
	if( 20.0F < playTime ) player->chainAttached = 0 ;
}

#define MGS00_VARIANT_VECTOR_EPSILON	1.0e-6F
#define MGS00_VARIANT_NO_PLAY_TIME	9999999.0F
#define MGS00_VARIANT_ACTION_LOCK	0x00002000U
#define MGS00_VARIANT_ATTACH_FLAG	0x00040000U
#define MGS00_VARIANT_INPUT_ATTACK	0x00000100U
#define MGS00_VARIANT_INPUT_PHASE	0x00000400U

typedef struct _MGS00_VARIANT_ACTION_DATA {
	float	reserved00 ;
	float	queueTime ;
	float	lockTime ;
	float	reserved0c[ 4 ] ;
	float	attackAttributes ;
	float	attackSubAttributes ;
} MGS00_VARIANT_ACTION_DATA ;

typedef char mgs00_variant_motion_time_check[
	offsetof( MGS00_MOTION_CHANNEL, playTime ) == 0x28 + 4 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, playTick ) == 0x2c + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_variant_resource_flags_check[
	offsetof( MGS00_POLE_WORK, flags ) == 0xcc + 12 * sizeof( void * ) ? 1 : -1 ] ;

static int variant_vector_is_zero( FVECTOR const *vector )
{
	return fabsf( vector->vx ) < MGS00_VARIANT_VECTOR_EPSILON &&
		fabsf( vector->vy ) < MGS00_VARIANT_VECTOR_EPSILON &&
		fabsf( vector->vz ) < MGS00_VARIANT_VECTOR_EPSILON ;
}

static float variant_play_time( MGS00_CHARACTER const *character )
{
	MGS00_MOTION const *motion ;

	motion = character->motion ;
	if( motion == NULL ) return MGS00_VARIANT_NO_PLAY_TIME ;
	return motion->channels->playTime ;
}

static int variant_motion_crossed( MGS00_CHARACTER const *character,
	float frame )
{
	MGS00_MOTION const *motion ;
	MGS00_MOTION_CHANNEL const *channel ;

	motion = character->motion ;
	if( motion == NULL ) return 1 ;
	channel = motion->channels ;
	return frame <= channel->playTime &&
		channel->playTime < frame + channel->playTick ;
}

static int variant_motion_complete( MGS00_CHARACTER const *character )
{
	MGS00_MOTION const *motion ;

	motion = character->motion ;
	if( motion == NULL ) return 1 ;
	return ( motion->channels->flags & MGS00_MOTION_CHANNEL_ENDING ) != 0 ;
}

static int variant_target_ready( MGS00_PLAYER const *player )
{
	COL_OBJ *target ;

	if( COL_IsHandleValid( player->attackTargetHandle ) == 0 ) return 0 ;
	target = COL_ResolveHandle( player->attackTargetHandle ) ;
	return target != NULL && ( target->frame_flags & MGS00_COL_FRAME_TARGET_REJECT ) == 0 ;
}

static u_int variant_float_to_uint( float value )
{
	if( 2147483648.0F <= value ){
		return ( u_int )( int )( value - 2147483648.0F ) |
			0x80000000U ;
	}
	return ( u_int )( int )value ;
}

static void variant_reset_phase( MGS00_CHARACTER *character, short phase )
{
	MGS00_ActionStateSetPhase( &character->actionState, phase ) ;
}

static void variant_copy_input_direction( MGS00_CHARACTER *character )
{
	if( character->grounded != 0 &&
	    !variant_vector_is_zero( &character->moveDirection ) ){
		character->orientDirection.vx = character->moveDirection.vx ;
		character->orientDirection.vy = character->moveDirection.vy ;
		character->orientDirection.vz = character->moveDirection.vz ;
	}
}

static void variant_lock_action( MGS00_CHARACTER *character )
{
	character->actionLock = 1 ;
	character->flags |= MGS00_VARIANT_ACTION_LOCK ;
}

static void variant_update_action_gates( MGS00_CHARACTER *character,
	MGS00_VARIANT_ACTION_DATA const *data, float playTime )
{
	character->actionQueueGate = data->queueTime <= playTime ;
	character->actionLock = data->lockTime <= playTime ;
	character->applyMotionRoot = character->grounded ;
}

static void variant_clear_near_ground( MGS00_CHARACTER *character )
{
	if( character->groundDistance <= 100.0F ){
		character->groundBlocked = 0 ;
		character->flags &= ~MGS00_CHAR_JUMPING ;
	}
}

static void variant_make_trace_points( MGS00_CHARACTER const *character,
	FVECTOR *start, FVECTOR *end )
{
	start->vx = character->worldMatrix.m[ 3 ][ 0 ] ;
	start->vy = character->worldMatrix.m[ 3 ][ 1 ] ;
	start->vz = character->worldMatrix.m[ 3 ][ 2 ] ;
	start->vw = character->worldMatrix.m[ 3 ][ 3 ] ;
	end->vx = start->vx + character->worldMatrix.m[ 2 ][ 0 ] ;
	end->vy = start->vy + character->worldMatrix.m[ 2 ][ 1 ] ;
	end->vz = start->vz + character->worldMatrix.m[ 2 ][ 2 ] ;
	end->vw = start->vw + character->worldMatrix.m[ 2 ][ 3 ] ;
}

static int variant_pole_is_broken( u_long64 handle )
{
	MGS00_POLE_WORK *pole ;

	pole = ( MGS00_POLE_WORK * )ACT_ResolveHandle(
		( u_long )handle ) ;
	return pole != NULL && ( pole->flags & 2U ) != 0 ;
}

static void variant_detach_camera( MGS00_PLAYER *player, FVECTOR *offset,
	char const *debugText )
{
	MGS00_CHARACTER *character ;

	character = &player->character ;
	DBG_Printf( debugText, ACT_TimerFrameCount ) ;
	CAM_AttachSetOffsetDefault( &player->attach0,
		&character->worldMatrix, offset,
		character->collisionDamage.handle ) ;
	CAM_AttachResetBinding( &player->attach0 ) ;
	player->attach0.state = 0 ;
	character->flags &= ~MGS00_VARIANT_ATTACH_FLAG ;
	player->stateFlags &= ~0x30000000ULL ;
}

static void variant_rotated_forward( MGS00_CHARACTER const *character,
	float angle, float scale, FVECTOR *offset )
{
	FMATRIX matrix, rotation ;

	matrix = character->worldMatrix ;
	MT_UnitMatrix( &rotation ) ;
	MT_RotMatrixX( &rotation, &rotation, angle ) ;
	MT_MulMatrix( &matrix, &matrix, &rotation ) ;
	offset->vx = matrix.m[ 2 ][ 0 ] * scale ;
	offset->vy = matrix.m[ 2 ][ 1 ] * scale ;
	offset->vz = matrix.m[ 2 ][ 2 ] * scale ;
	offset->vw = 1.0F ;
}

static int variant_trim_segment( float radius,
	MGS00_PLAYER_COLLISION *collision, FVECTOR *output,
	FVECTOR const *start, FVECTOR const *end )
{
	FVECTOR direction ;
	float length, scale ;

	( void )collision ;
	direction.vx = end->vx - start->vx ;
	direction.vy = end->vy - start->vy ;
	direction.vz = end->vz - start->vz ;
	direction.vw = end->vw - start->vw ;
	length = sqrtf( direction.vx * direction.vx +
		direction.vy * direction.vy + direction.vz * direction.vz ) ;
	if( length - radius <= 0.0F ) return 0 ;
	scale = ( length - radius ) / length ;
	output->vx = start->vx + direction.vx * scale ;
	output->vy = start->vy + direction.vy * scale ;
	output->vz = start->vz + direction.vz * scale ;
	output->vw = start->vw + direction.vw * scale ;
	return 1 ;
}

int MGS00_PlayerCollisionTraceSegment( float radius,
	MGS00_PLAYER_COLLISION *collision, FMATRIX *matrix,
	FVECTOR *start, FVECTOR *end, u_int lineMask,
	u_long64 ownerHandle, int checkBackLine )
{
	COL_OBJ *object ;
	CAM_ATTACH_CLIENT *previous ;
	FVECTOR midpoint, difference, first, last, line[ 3 ], hit ;
	float scale ;

	object = &collision->object ;
	if( object->shape != COL_SHAPE_SEGMENT ) return 0 ;
	previous = COL_ReleaseHitTarget( object ) ;
	object->frame_flags |= COL_FRAME_DISABLED ;
	if( previous == NULL || CAM_AttachIsValid( previous ) != 0 ) return 0 ;

	AN_VecLerp( 0.5F, &midpoint, start, end ) ;
	difference.vx = matrix->m[ 3 ][ 0 ] - midpoint.vx ;
	difference.vy = matrix->m[ 3 ][ 1 ] - midpoint.vy ;
	difference.vz = matrix->m[ 3 ][ 2 ] - midpoint.vz ;
	difference.vw = matrix->m[ 3 ][ 3 ] - midpoint.vw ;
	if( !variant_vector_is_zero( &difference ) ){
		line[ 0 ] = midpoint ;
		line[ 1 ] = matrix->row[ 3 ] ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		if( COL_LineCheck( line, NULL, lineMask ) != 0 ) return 0 ;
	}

	first = *start ;
	last = *end ;
	difference.vx = last.vx - first.vx ;
	difference.vy = last.vy - first.vy ;
	difference.vz = last.vz - first.vz ;
	difference.vw = last.vw - first.vw ;
	if( variant_vector_is_zero( &difference ) ) return 0 ;
	scale = radius / sqrtf( difference.vx * difference.vx +
		difference.vy * difference.vy + difference.vz * difference.vz ) ;
	difference.vx *= scale ;
	difference.vy *= scale ;
	difference.vz *= scale ;
	difference.vw *= scale ;
	midpoint.vx = last.vx + difference.vx ;
	midpoint.vy = last.vy + difference.vy ;
	midpoint.vz = last.vz + difference.vz ;
	midpoint.vw = last.vw + difference.vw ;
	line[ 0 ].vx = first.vx - difference.vx ;
	line[ 0 ].vy = first.vy - difference.vy ;
	line[ 0 ].vz = first.vz - difference.vz ;
	line[ 0 ].vw = first.vw - difference.vw ;

	if( checkBackLine != 0 ){
		line[ 1 ].vx = midpoint.vx - line[ 0 ].vx ;
		line[ 1 ].vy = midpoint.vy - line[ 0 ].vy ;
		line[ 1 ].vz = midpoint.vz - line[ 0 ].vz ;
		line[ 1 ].vw = midpoint.vw - line[ 0 ].vw ;
		line[ 1 ].vx += line[ 0 ].vx ;
		line[ 1 ].vy += line[ 0 ].vy ;
		line[ 1 ].vz += line[ 0 ].vz ;
		line[ 1 ].vw += line[ 0 ].vw ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		if( COL_LineCheck( line, &hit, lineMask ) != 0 &&
		    !variant_trim_segment( radius, collision, &last,
			&first, &hit ) ) return 0 ;
	}

	if( ( object->frame_flags & COL_FRAME_HIT_LINKED ) != 0 ) return 0 ;
	object->link_flags |= COL_LINK_HAS_EYEPOS ;
	object->traceMatrix = *matrix ;
	COL_SetCapsuleShape( radius, object, &first, &last ) ;
	object->frame_flags &= ~COL_FRAME_DISABLED ;
	if( ownerHandle != 0 ){
		COL_SetOwner( object, ownerHandle ) ;
	}else{
		COL_ClearOwner( object ) ;
	}
	if( GS_Environment( "GS_TRACE_PLAYER_ATTACK_COLLISION" ) != NULL ){
		fprintf( stderr, "[player-attack-collision] frame=%u radius=%g "
			"start=(%g,%g,%g) end=(%g,%g,%g) mask=%08x "
			"owner=%016llx back-line=%d object=%p kind=%u flags=%08x\n",
			ACT_FrameCount, radius, first.vx, first.vy, first.vz,
			last.vx, last.vy, last.vz, lineMask,
			( unsigned long long )ownerHandle, checkBackLine, ( void * )object,
			object->kind, object->flags ) ;
	}
	return 1 ;
}

int MGS00_PlayerCollisionTraceSphere( float radius,
	MGS00_PLAYER_COLLISION *collision, FMATRIX *matrix,
	FVECTOR *position, u_int lineMask, u_long64 ownerHandle )

{
	COL_OBJ *object ;
	CAM_ATTACH_CLIENT *previous ;
	FVECTOR line[ 3 ] ;

	object = &collision->object ;
	if( object->shape != COL_SHAPE_SPHERE ) return 0 ;
	previous = COL_ReleaseHitTarget( object ) ;
	object->frame_flags |= COL_FRAME_DISABLED ;
	if( previous == NULL || CAM_AttachIsValid( previous ) != 0 ) return 0 ;

	line[ 2 ].vx = matrix->m[ 3 ][ 0 ] - position->vx ;
	line[ 2 ].vy = matrix->m[ 3 ][ 1 ] - position->vy ;
	line[ 2 ].vz = matrix->m[ 3 ][ 2 ] - position->vz ;
	line[ 2 ].vw = matrix->m[ 3 ][ 3 ] - position->vw ;
	if( !variant_vector_is_zero( &line[ 2 ] ) ){
		line[ 0 ] = *position ;
		line[ 1 ] = matrix->row[ 3 ] ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		if( COL_LineCheck( line, NULL, lineMask ) != 0 ) return 0 ;
	}

	if( ( object->frame_flags & COL_FRAME_HIT_LINKED ) != 0 ) return 0 ;
	object->link_flags |= COL_LINK_HAS_EYEPOS ;
	object->traceMatrix = *matrix ;
	object->xform.row[ 3 ] = *position ;
	object->xform.m[ 3 ][ 3 ] = 1.0F ;
	COL_SetSphereRadius( radius, object ) ;
	object->frame_flags &= ~COL_FRAME_DISABLED ;
	if( ownerHandle != 0 ){
		COL_SetOwner( object, ownerHandle ) ;
	}else{
		COL_ClearOwner( object ) ;
	}
	return 1 ;
}

void MGS00_PlayerVariant1000Action00Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_VARIANT_ACTION_DATA *data ;
	FVECTOR start, end ;
	float playTime ;
	int motionNo ;

	player = ( MGS00_PLAYER * )character ;
	data = ( MGS00_VARIANT_ACTION_DATA * )character->actionData ;
	if( character->actionTime == 0 ){
		MGS00_CollisionSetAttach( &player->collision,
			player->attach0.handle ) ;
		player->collision.object.attackAttributes =
			variant_float_to_uint( data->attackAttributes ) ;
		player->collision.object.attackSubAttributes =
			variant_float_to_uint( data->attackSubAttributes ) ;
		COL_SetSphereRadius( character->config->damageRadius,
			&character->collisionBody ) ;
	}
	character->applyMotionRoot = 1 ;

	switch( character->actionState.phases[ 0 ] ){
	  case 0:
		if( !variant_target_ready( player ) ){
			DBG_Printf( "grab target disappeared mid-grab\n" ) ;
			variant_lock_action( character ) ;
			break ;
		}
		if( time >= 151 ){
			DBG_Printf( "giving up the grab\n" ) ;
			variant_lock_action( character ) ;
			break ;
		}
		if( player->attackTargetDistance < 400.0F ) motionNo = 11 ;
		else if( 600.0F < player->attackTargetDistance ) motionNo = 10 ;
		else{
			variant_reset_phase( character, 1 ) ;
			break ;
		}
		MGS00_PlayerSetMotion( player, motionNo, 0, 30, 0, 0,
			( u_long )-1 ) ;
		return ;

	  case 1:
		if( !variant_target_ready( player ) ){
			DBG_Printf( "grab target disappeared mid-grab\n" ) ;
			variant_lock_action( character ) ;
			break ;
		}
		MGS00_PlayerSetMotion( player, 365, 1, 30, 0, 0,
			( u_long )-1 ) ;
		variant_reset_phase( character, 2 ) ;
		break ;

	  case 2:
		if( CAM_AttachIsValid( &player->attach0 ) ==
		    0 && player->attach0.state == 0 ){
			variant_make_trace_points( character, &start, &end ) ;
			playTime = variant_play_time( character ) ;
			if( 180.0F <= playTime && playTime <= 185.0F ){
				MGS00_PlayerCollisionTraceSegment( 1200.0F,
					&player->collision, &character->worldMatrix,
					&start, &end, 0, player->attackTargetHandle, 0 ) ;
			}else{
				player->collision.object.frame_flags |=
					COL_FRAME_DISABLED ;
			}
		}
		break ;

	  default:
		return ;
	}

	if( ( character->flags & MGS00_VARIANT_ATTACH_FLAG ) != 0 ){
		character->actionLock = 1 ;
	}
	playTime = variant_play_time( character ) ;
	if( playTime >= 180.0F ){
		character->velocity.vx = 0.0F ;
		character->velocity.vy = 0.0F ;
		character->velocity.vz = 0.0F ;
		character->velocity.vw = 1.0F ;
		character->targetVelocity.vx = 0.0F ;
		character->targetVelocity.vy = 0.0F ;
		character->targetVelocity.vz = 0.0F ;
		character->targetVelocity.vw = 1.0F ;
	}else{
		MGS00_CharacterBlendMotionInput( character,
			&character->worldMatrix.row[ 2 ], NULL,
			30.0F, 1.0F ) ;
	}
	if( variant_motion_complete( character ) ) variant_lock_action( character ) ;
	if( playTime > 20.0F ) player->chainAttached = 0 ;
}

void MGS00_PlayerVariant1000Action01Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_VARIANT_ACTION_DATA *data ;
	CAM_ATTACH_TARGET *resource ;
	FVECTOR offset ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = ( MGS00_VARIANT_ACTION_DATA * )character->actionData ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 366, 1, 30, 0, 0,
			( u_long )-1 ) ;
		variant_copy_input_direction( character ) ;
	}
	playTime = variant_play_time( character ) ;
	player->chainAttached = playTime <= 20.0F ;
	MGS00_PlayerSetMotionSpeed( player, -1.0F ) ;

	if( 165.0F <= playTime && playTime <= 170.0F &&
	    ( character->input->currentButtons & MGS00_VARIANT_INPUT_ATTACK ) != 0 ){
		MGS00_PlayerSetMotionSpeed( player, 1.0F ) ;
		if( 170.0F <= playTime ){
			MGS00_PlayerBeginControlTransition( player, 10 ) ;
			if( player->chainAttached == 0 ) variant_copy_input_direction( character ) ;
			else player->chainAttached = 1 ;
			player->attackTargetHandle = 0 ;
		}
	}
	if( 185.0F <= playTime && playTime <= 205.0F &&
	    CAM_AttachIsValid( &player->attach0 ) != 0 ){
		CAM_AttachInvokeMethod4( &player->attach0,
			&character->worldMatrix ) ;
	}
	if( variant_motion_crossed( character, 210.0F ) ){
		resource = CAM_AttachFind(
			&player->attach0 ) ;
		if( resource != NULL &&
		    variant_pole_is_broken( resource->hitSource.self_handle ) ){
			offset = character->model->worldMats[ 9 ].row[ 2 ] ;
			offset.vx *= 400.0F ;
			offset.vy *= 400.0F ;
			offset.vz *= 400.0F ;
			variant_detach_camera( player, &offset, "PLAYER : threw %d\n" ) ;
		}
	}
	variant_clear_near_ground( character ) ;
	variant_update_action_gates( character, data, playTime ) ;
	if( variant_motion_complete( character ) ) variant_lock_action( character ) ;
}

void MGS00_PlayerVariant1000Action02Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	FVECTOR offset ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		if( CAM_AttachFind( &player->attach0 ) == NULL ){
			DBG_Printf( "the held object was detached somehow.\n" ) ;
			variant_lock_action( character ) ;
			return ;
		}
		MGS00_PlayerSetMotion( player, 298, 1, 30, 0, 0,
			( u_long )-1 ) ;
		variant_copy_input_direction( character ) ;
	}
	character->applyMotionRoot = 1 ;
	if( character->actionState.phases[ 0 ] != 0 ) return ;
	if( variant_motion_crossed( character, 105.0F ) ){
		variant_rotated_forward( character, -0.34906584F, 300.0F,
			&offset ) ;
		variant_detach_camera( player, &offset, "PLAYER : threw %d\n" ) ;
	}
	playTime = variant_play_time( character ) ;
	if( 250.0F <= playTime ) variant_lock_action( character ) ;
	if( 20.0F < playTime ) player->chainAttached = 0 ;
}

void MGS00_PlayerVariant10000Action00Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_VARIANT_ACTION_DATA *data ;
	FVECTOR start, end ;
	float playTime ;
	int motionNo ;

	player = ( MGS00_PLAYER * )character ;
	data = ( MGS00_VARIANT_ACTION_DATA * )character->actionData ;
	if( character->actionTime == 0 ){
		MGS00_CollisionSetAttach( &player->collision,
			player->attach0.handle ) ;
		player->collision.object.attackAttributes =
			variant_float_to_uint( data->attackAttributes ) ;
		player->collision.object.attackSubAttributes =
			variant_float_to_uint( data->attackSubAttributes ) ;
		variant_reset_phase( character, 1 ) ;
	}
	character->applyMotionRoot = 1 ;
	switch( character->actionState.phases[ 0 ] ){
	  case 0:
		if( !variant_target_ready( player ) ){
			DBG_Printf( "grab target disappeared mid-grab\n" ) ;
			variant_lock_action( character ) ;
			break ;
		}
		if( time >= 151 ){
			DBG_Printf( "giving up the grab\n" ) ;
			variant_lock_action( character ) ;
			break ;
		}
		if( player->attackTargetDistance < 700.0F ) motionNo = 11 ;
		else if( 900.0F < player->attackTargetDistance ) motionNo = 10 ;
		else{
			variant_reset_phase( character, 1 ) ;
			break ;
		}
		MGS00_PlayerSetMotion( player, motionNo, 0, 30, 0, 0,
			( u_long )-1 ) ;
		return ;

	  case 1:
		if( !variant_target_ready( player ) ){
			DBG_Printf( "grab target disappeared mid-grab\n" ) ;
			variant_lock_action( character ) ;
			break ;
		}
		MGS00_PlayerSetMotion( player, 336, 1, 30, 0, 0,
			( u_long )-1 ) ;
		variant_reset_phase( character, 2 ) ;
		break ;

	  case 2:
		if( CAM_AttachIsValid( &player->attach0 ) ==
		    0 && player->attach0.state == 0 ){
			variant_make_trace_points( character, &start, &end ) ;
			playTime = variant_play_time( character ) ;
			if( 110.0F <= playTime && playTime <= 130.0F ){
				MGS00_PlayerCollisionTraceSegment( 1200.0F,
					&player->collision, &character->worldMatrix,
					&start, &end, 0, player->attackTargetHandle, 0 ) ;
			}else{
				player->collision.object.frame_flags |=
					COL_FRAME_DISABLED ;
			}
		}
		break ;

	  default:
		return ;
	}
	if( ( character->flags & MGS00_VARIANT_ATTACH_FLAG ) != 0 ){
		character->actionLock = 1 ;
	}
	playTime = variant_play_time( character ) ;
	if( variant_motion_complete( character ) || 170.0F < playTime ){
		variant_lock_action( character ) ;
	}
	if( 20.0F < playTime ) player->chainAttached = 0 ;
}

static void variant_standard_action01( MGS00_CHARACTER *character )
{
	MGS00_PLAYER *player ;
	MGS00_VARIANT_ACTION_DATA *data ;
	float playTime ;

	player = ( MGS00_PLAYER * )character ;
	data = ( MGS00_VARIANT_ACTION_DATA * )character->actionData ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 298, 0, 30, 0, 0,
			( u_long )-1 ) ;
		variant_copy_input_direction( character ) ;
	}
	playTime = variant_play_time( character ) ;
	player->chainAttached = playTime <= 20.0F ;
	MGS00_PlayerSetMotionSpeed( player, -1.0F ) ;
	if( 80.0F <= playTime && playTime <= 85.0F &&
	    ( character->input->currentButtons & MGS00_VARIANT_INPUT_ATTACK ) != 0 ){
		MGS00_PlayerSetMotionSpeed( player, 1.0F ) ;
		if( playTime == 85.0F ){
			MGS00_PlayerBeginControlTransition( player, 10 ) ;
			if( player->chainAttached == 0 ) variant_copy_input_direction( character ) ;
			else player->chainAttached = 1 ;
			player->attackTargetHandle = 0 ;
		}
	}
	if( 100.0F <= playTime && playTime <= 130.0F &&
	    CAM_AttachIsValid( &player->attach0 ) != 0 ){
		CAM_AttachInvokeMethod4( &player->attach0,
			&character->worldMatrix ) ;
	}
	variant_clear_near_ground( character ) ;
	variant_update_action_gates( character, data, playTime ) ;
	if( 250.0F <= playTime ) variant_lock_action( character ) ;
}

void MGS00_PlayerVariant10000Action01Act( MGS00_CHARACTER *character,
	int time )
{
	( void )time ;
	variant_standard_action01( character ) ;
}

void MGS00_PlayerVariant10000Action02Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	COL_OBJ *focus ;
	FVECTOR offset ;
	float length, playTime, scale ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		if( CAM_AttachFind( &player->attach0 ) == NULL ){
			DBG_Printf( "the held object was detached somehow.\n" ) ;
			variant_lock_action( character ) ;
			return ;
		}
		MGS00_PlayerSetMotion( player, 298, 1, 30, 0, 0,
			( u_long )-1 ) ;
		variant_copy_input_direction( character ) ;
	}
	character->applyMotionRoot = 1 ;
	playTime = variant_play_time( character ) ;
	if( 100.0F <= playTime && playTime <= 115.0F &&
	    CAM_AttachIsValid( &player->attach0 ) != 0 ){
		CAM_AttachInvokeMethod4( &player->attach0,
			&character->worldMatrix ) ;
	}
	if( character->actionState.phases[ 0 ] != 0 ) return ;
	if( variant_motion_crossed( character, 115.0F ) ){
		if( player->chainAttached != 0 ){
			focus = player->targetCollision ;
			offset.vx = focus->xform.m[ 3 ][ 0 ] -
				character->worldMatrix.m[ 3 ][ 0 ] ;
			offset.vy = focus->xform.m[ 3 ][ 1 ] -
				character->worldMatrix.m[ 3 ][ 1 ] ;
			offset.vz = focus->xform.m[ 3 ][ 2 ] -
				character->worldMatrix.m[ 3 ][ 2 ] ;
			offset.vw = focus->xform.m[ 3 ][ 3 ] -
				character->worldMatrix.m[ 3 ][ 3 ] ;
			length = sqrtf( offset.vx * offset.vx +
				offset.vy * offset.vy + offset.vz * offset.vz ) ;
			scale = 400.0F / length ;
			offset.vx *= scale ;
			offset.vy = offset.vy * scale + 70.0F ;
			offset.vz *= scale ;
			offset.vw *= scale ;
		}else{
			variant_rotated_forward( character, -0.17453292F,
				400.0F, &offset ) ;
		}
		variant_detach_camera( player, &offset, "PLAYER : threw %d\n" ) ;
		MGS00_PlayerSetMotionSpeed( player, -1.0F ) ;
	}
	if( 250.0F <= playTime ) variant_lock_action( character ) ;
	if( 20.0F < playTime ) player->chainAttached = 0 ;
}

void MGS00_PlayerVariant8000Action00Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_VARIANT_ACTION_DATA *data ;
	FVECTOR *jointDirection ;
	FVECTOR start, end, position ;
	float playTime ;
	int motionNo ;

	player = ( MGS00_PLAYER * )character ;
	data = ( MGS00_VARIANT_ACTION_DATA * )character->actionData ;
	if( character->actionTime == 0 ){
		MGS00_CollisionSetAttach( &player->collision,
			player->attach0.handle ) ;
		player->collision.object.attackAttributes =
			variant_float_to_uint( data->attackAttributes ) ;
		player->collision.object.attackSubAttributes =
			variant_float_to_uint( data->attackSubAttributes ) ;
		variant_reset_phase( character, 1 ) ;
	}
	character->applyMotionRoot = 1 ;
	switch( character->actionState.phases[ 0 ] ){
	  case 0:
		if( !variant_target_ready( player ) ){
			DBG_Printf( "grab target disappeared mid-grab\n" ) ;
			variant_lock_action( character ) ;
			break ;
		}
		if( time >= 151 ){
			DBG_Printf( "giving up the grab\n" ) ;
			variant_lock_action( character ) ;
			break ;
		}
		if( player->attackTargetDistance < 700.0F ) motionNo = 11 ;
		else if( 900.0F < player->attackTargetDistance ) motionNo = 10 ;
		else{
			variant_reset_phase( character, 1 ) ;
			break ;
		}
		MGS00_PlayerSetMotion( player, motionNo, 0, 30, 0, 0,
			( u_long )-1 ) ;
		return ;

	  case 1:
		if( !variant_target_ready( player ) ){
			DBG_Printf( "grab target disappeared mid-grab\n" ) ;
			variant_lock_action( character ) ;
			break ;
		}
		MGS00_PlayerSetMotion( player, 359, 1, 30, 0, 0,
			( u_long )-1 ) ;
		variant_reset_phase( character, 2 ) ;
		break ;

	  case 2:
		if( CAM_AttachIsValid( &player->attach0 ) ==
		    0 && player->attach0.state == 0 ){
			variant_make_trace_points( character, &start, &end ) ;
			playTime = variant_play_time( character ) ;
			if( 110.0F <= playTime && playTime <= 130.0F ){
				MGS00_PlayerCollisionTraceSegment( 1200.0F,
					&player->collision, &character->worldMatrix,
					&start, &end, 0, player->attackTargetHandle, 0 ) ;
			}else{
				player->collision.object.frame_flags |=
					COL_FRAME_DISABLED ;
			}
		}
		if( variant_motion_complete( character ) ){
			MGS00_PlayerSetMotion( player, 360, 0, 30, 0, 0,
				( u_long )-1 ) ;
			variant_reset_phase( character, 3 ) ;
		}
		playTime = variant_play_time( character ) ;
		if( 20.0F < playTime ) player->chainAttached = 0 ;
		return ;

	  case 3:
		if( CAM_AttachIsValid( &player->attach0 ) == 0 ){
			DBG_Printf( "grab target disappeared mid-grab\n" ) ;
			variant_lock_action( character ) ;
			break ;
		}
		random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1U ;
		if( ( ( random_seed >> 16 ) & 0x1fU ) == 0 ){
			jointDirection = &character->model->worldMats[ 14 ].row[ 0 ] ;
			position.vx = jointDirection->vx * -1000.0F +
				character->model->worldMats[ 14 ].row[ 3 ].vx ;
			position.vy = jointDirection->vy * -1000.0F +
				character->model->worldMats[ 14 ].row[ 3 ].vy ;
			position.vz = jointDirection->vz * -1000.0F +
				character->model->worldMats[ 14 ].row[ 3 ].vz ;
			position.vw = jointDirection->vw * -1000.0F +
				character->model->worldMats[ 14 ].row[ 3 ].vw ;
			MGS00_NewJointBurst( -20.0F, &position,
				jointDirection, 0 ) ;
		}
		if( ( character->input->currentButtons &
		      MGS00_VARIANT_INPUT_PHASE ) != 0 ){
			MGS00_PlayerSetMotion( player, 362, 0, 30, 0, 0,
				( u_long )-1 ) ;
			variant_reset_phase( character, 4 ) ;
		}
		break ;

	  case 4:
		if( variant_motion_crossed( character, 230.0F ) ){
			CAM_AttachSetTargetPtr(
				&player->attach0,
				character->collisionDamage.handle ) ;
			MGS00_PlayerStartTimerEffect() ;
		}
		if( variant_motion_crossed( character, 400.0F ) ){
			MGS00_PlayerStartTimerEffect() ;
		}
		if( variant_motion_crossed( character, 550.0F ) ){
			character->input->currentButtons |= 0x08000000U ;
			character->input->pressedButtons =
				~character->input->previousButtons &
				character->input->currentButtons ;
			character->input->releasedButtons =
				character->input->previousButtons &
				~character->input->currentButtons ;
		}
		if( variant_motion_complete( character ) ){
			variant_lock_action( character ) ;
		}
		break ;

	  default:
		return ;
	}
}

void MGS00_PlayerVariant8000Action01Act( MGS00_CHARACTER *character,
	int time )
{
	( void )time ;
	variant_standard_action01( character ) ;
}

void MGS00_PlayerVariant8000Action02Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	FVECTOR offset ;
	float playTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		if( CAM_AttachFind( &player->attach0 ) == NULL ){
			DBG_Printf( "the held object was detached somehow.\n" ) ;
			variant_lock_action( character ) ;
			return ;
		}
		MGS00_PlayerSetMotion( player, 298, 1, 30, 0, 0,
			( u_long )-1 ) ;
		variant_copy_input_direction( character ) ;
	}
	character->applyMotionRoot = 1 ;
	if( character->actionState.phases[ 0 ] != 0 ) return ;
	if( variant_motion_crossed( character, 105.0F ) ){
		variant_rotated_forward( character, -0.08726646F,
			400.0F, &offset ) ;
		variant_detach_camera( player, &offset, "PLAYER : threw %d\n" ) ;
		MGS00_PlayerSetMotionSpeed( player, -1.0F ) ;
	}
	playTime = variant_play_time( character ) ;
	if( 250.0F <= playTime ) variant_lock_action( character ) ;
	if( 20.0F < playTime ) player->chainAttached = 0 ;
}
