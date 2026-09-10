/* The wolf form's moveset (player->combat.form == 1): grabbing, carrying and
   throwing a target where the normal form swings the blade. */
#include "pc_runtime.h"
#include "stage_math.h"
#include "player_wolf_actions.h"
#include "player_blade_actions.h"
#include "player_carry_actions.h"
#include "player_model_swap.h"

#include "../../game/camera.h"
#include "../../game/game.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"

#include <stdio.h>
#include <stdlib.h>

#include <math.h>
#include <string.h>
#include "libgv.h"
#include "frame_feedback_joint.h"
#include "John_combat.h"

#define MGS00_ALT_ACTION_LOCK		0x00002000U
#define MGS00_ALT_PLAYER_BLADE		0x00000300ULL
#define MGS00_ALT_PLAYER_CHAIN		0x00001000ULL
#define MGS00_ALT_PLAYER_EVENT		0x01000000ULL
#define MGS00_ALT_PLAYER_CONTROL		0x20000000ULL
#define MGS00_ALT_NO_TIME		9999999.0F
#define MGS00_ALT_LINE_CHECK_OBJECTS	0x00000400U
#define MGS00_ALT_PLANE_REDIRECT_MASK	0x08000800U
#define MGS00_ALT_QUERY_STATIC_HIT	0x00000001U
#define MGS00_ALT_QUERY_PLANE_REDIRECT	0x00000002U
#define MGS00_ALT_QUERY_TOO_CLOSE		0x00000004U
#define MGS00_ALT_QUERY_OBJECT_HIT	0x00000008U
#define MGS00_ALT_QUERY_NEAREST_OBJECT	0x00000010U
#define MGS00_ALT_SEGMENT_EPSILON	1.0e-5F

FVECTOR const MGS00_AlternateAction12TrailLocalPoint =
	{ 456.84F, 0.0F, 50.0F, 1.0F } ;
FVECTOR MGS00_AlternateAction12TrailPoint[ 4 ] ;

typedef union _MGS00_ALT_FLOAT_WORD {
	float	value ;
	u_int	word ;
} MGS00_ALT_FLOAT_WORD ;

static int alternate_motion_done( MGS00_CHARACTER const *character ) ;
static void alternate_lock( MGS00_CHARACTER *character ) ;
static int alternate_target_valid( MGS00_PLAYER const *player ) ;

static float alternate_vector_length( FVECTOR const *vector )
{
	return sqrtf( vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ) ;
}

static float alternate_root_length( MGS00_CHARACTER const *character )
{
	MGS00_MOTION const *motion = character->motion ;
	return sqrtf( motion->step.vx * motion->step.vx +
		motion->step.vy * motion->step.vy + motion->step.vz * motion->step.vz ) ;
}

static void alternate_cross_product( FVECTOR *output, FVECTOR const *left,
	FVECTOR const *right )
{
	output->vx = left->vy * right->vz - left->vz * right->vy ;
	output->vy = left->vz * right->vx - left->vx * right->vz ;
	output->vz = left->vx * right->vy - left->vy * right->vx ;
	output->vw = left->vw ;
}

static void alternate_segment_query_init( MGS00_SEGMENT_QUERY *query )

{
	query->flags = 0 ;
	query->position.vx = 0.0F ;
	query->position.vy = 0.0F ;
	query->position.vz = 0.0F ;
	query->position.vw = 0.0F ;
	query->object = NULL ;
}

static int alternate_segment_hits_point( float radius, float pointRadius,
	FVECTOR *start, FVECTOR *end, FVECTOR *point )

{
	FVECTOR nearest ;
	float distance ;
	float combinedRadius ;

	COL_NearestPointOnSegment( start, end, point, &nearest ) ;
	nearest.vx = point->vx - nearest.vx ;
	nearest.vy = point->vy - nearest.vy ;
	nearest.vz = point->vz - nearest.vz ;
	distance = nearest.vx * nearest.vx + nearest.vy * nearest.vy +
		nearest.vz * nearest.vz ;
	combinedRadius = radius + pointRadius ;
	return distance <= combinedRadius * combinedRadius ;
}

static int alternate_segment_hits_segment( float radius, float otherRadius,
	FVECTOR *start, FVECTOR *end, FVECTOR *otherStart, FVECTOR *otherEnd )

{
	FVECTOR midpoint ;
	FVECTOR otherMidpoint ;
	FVECTOR difference ;
	FVECTOR closestStart ;
	FVECTOR closestEnd ;
	FVECTOR closestMidpoint ;
	FVECTOR closestDifference ;
	FVECTOR segmentDelta ;
	FVECTOR otherDelta ;
	float combinedRadius ;
	float midpointRadius ;

	AN_VecLerp( 0.5F, &midpoint, start, end ) ;
	AN_VecLerp( 0.5F, &otherMidpoint, otherStart, otherEnd ) ;
	combinedRadius = radius + otherRadius ;
	segmentDelta.vx = end->vx - start->vx ;
	segmentDelta.vy = end->vy - start->vy ;
	segmentDelta.vz = end->vz - start->vz ;
	otherDelta.vx = otherEnd->vx - otherStart->vx ;
	otherDelta.vy = otherEnd->vy - otherStart->vy ;
	otherDelta.vz = otherEnd->vz - otherStart->vz ;
	midpointRadius = combinedRadius +
		alternate_vector_length( &segmentDelta ) * 0.5F +
		alternate_vector_length( &otherDelta ) * 0.5F ;
	difference.vx = midpoint.vx - otherMidpoint.vx ;
	difference.vy = midpoint.vy - otherMidpoint.vy ;
	difference.vz = midpoint.vz - otherMidpoint.vz ;
	if( midpointRadius * midpointRadius < difference.vx * difference.vx +
		difference.vy * difference.vy + difference.vz * difference.vz ){
		return 0 ;
	}
	COL_ClosestPtSegmentSegment( MGS00_ALT_SEGMENT_EPSILON, start, end,
		otherStart, otherEnd, 0, &closestStart, &closestEnd,
		&closestMidpoint, &closestDifference ) ;
	difference.vx = closestDifference.vx ;
	difference.vy = closestDifference.vy ;
	difference.vz = closestDifference.vz ;
	return difference.vx * difference.vx + difference.vy * difference.vy +
		difference.vz * difference.vz < combinedRadius * combinedRadius ;
}

int MGS00_QuerySegmentCollision( float length, float radius,
	MGS00_SEGMENT_QUERY *query, u_long64 ignoredHandle,
	FVECTOR const *origin, FVECTOR const *direction, u_int lineMask,
	int findNearestObject, int adjustToHitPlane )

{
	FVECTOR line[ 3 ] ;
	FVECTOR endpoint ;
	FVECTOR offset ;
	FVECTOR planeCross ;
	FVECTOR segmentStart ;
	FVECTOR segmentEnd ;
	COL_POLY *poly ;
	COL_OBJ *object ;
	float distance ;
	float nearestDistance ;

	alternate_segment_query_init( query ) ;

	endpoint.vx = origin->vx + direction->vx * length ;
	endpoint.vy = origin->vy + direction->vy * length ;
	endpoint.vz = origin->vz + direction->vz * length ;
	endpoint.vw = origin->vw + direction->vw * length ;
	line[ 0 ] = *origin ;
	line[ 1 ] = endpoint ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	poly = COL_LineCheck( line, &query->position,
		lineMask | MGS00_ALT_LINE_CHECK_OBJECTS ) ;
	if( poly != NULL ){
		query->flags |= MGS00_ALT_QUERY_STATIC_HIT ;
		endpoint = query->position ;
		if( adjustToHitPlane != 0 &&
			( poly->mask & MGS00_ALT_PLANE_REDIRECT_MASK ) != 0 ){
			query->flags |= MGS00_ALT_QUERY_PLANE_REDIRECT ;
			alternate_cross_product( &planeCross, direction, &COL_HitPlaneVec ) ;
			alternate_cross_product( &offset, &COL_HitPlaneVec, &planeCross ) ;
			endpoint.vx = origin->vx + offset.vx * length ;
			endpoint.vy = origin->vy + offset.vy * length ;
			endpoint.vz = origin->vz + offset.vz * length ;
			endpoint.vw = origin->vw + offset.vw * length ;
			line[ 0 ] = *origin ;
			line[ 1 ] = endpoint ;
			line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
			line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
			line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
			line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
			if( COL_LineCheck( line, &query->position,
				lineMask | MGS00_ALT_LINE_CHECK_OBJECTS ) != 0 ){
				endpoint = query->position ;
			}
		}
	}

	offset.vx = endpoint.vx - origin->vx ;
	offset.vy = endpoint.vy - origin->vy ;
	offset.vz = endpoint.vz - origin->vz ;
	offset.vw = endpoint.vw - origin->vw ;
	distance = alternate_vector_length( &offset ) ;
	if( distance <= radius + radius ){
		query->flags |= MGS00_ALT_QUERY_TOO_CLOSE ;
		return query->flags ;
	}
	offset.vx *= radius / distance ;
	offset.vy *= radius / distance ;
	offset.vz *= radius / distance ;
	offset.vw *= radius / distance ;
	segmentStart.vx = origin->vx + offset.vx ;
	segmentStart.vy = origin->vy + offset.vy ;
	segmentStart.vz = origin->vz + offset.vz ;
	segmentStart.vw = origin->vw + offset.vw ;
	segmentEnd.vx = endpoint.vx - offset.vx ;
	segmentEnd.vy = endpoint.vy - offset.vy ;
	segmentEnd.vz = endpoint.vz - offset.vz ;
	segmentEnd.vw = endpoint.vw - offset.vw ;

	nearestDistance = length ;
	ACT_BeginFindGroup4B() ;
	while( ( object = ACT_FindNextKind3Or6() ) != NULL ){
		if( ( object->frame_flags & COL_FRAME_DISABLED ) != 0 ||
			object->target_handle == ignoredHandle ){
			continue ;
		}
		if( object->shape == COL_SHAPE_SPHERE ){
			if( !alternate_segment_hits_point( radius, object->radius,
				&segmentStart, &segmentEnd,
				&object->xform.row[ 3 ] ) ){
				continue ;
			}
		}else if( object->shape == COL_SHAPE_SEGMENT ){
			if( !alternate_segment_hits_segment( radius, object->radius,
				&segmentStart, &segmentEnd,
				&object->xform.row[ 3 ], &object->capsule_p0 ) ){
				continue ;
			}
		}else{
			continue ;
		}
		query->flags |= MGS00_ALT_QUERY_OBJECT_HIT ;
		if( findNearestObject == 0 ) return query->flags ;
		offset.vx = origin->vx - object->xform.m[ 3 ][ 0 ] ;
		offset.vy = origin->vy - object->xform.m[ 3 ][ 1 ] ;
		offset.vz = origin->vz - object->xform.m[ 3 ][ 2 ] ;
		distance = alternate_vector_length( &offset ) ;
		if( distance < nearestDistance ){
			query->object = object ;
			query->flags |= MGS00_ALT_QUERY_NEAREST_OBJECT ;
			nearestDistance = distance ;
		}
	}
	return query->flags ;
}

static float alternate_abs( float value )
{
	return value < 0.0F ? -value : value ;
}

static void alternate_transform_point( FVECTOR *output,
	FMATRIX const *matrix, FVECTOR const *input )
{
	FVECTOR result ;

	result.vx = matrix->m[ 0 ][ 0 ] * input->vx +
		matrix->m[ 1 ][ 0 ] * input->vy +
		matrix->m[ 2 ][ 0 ] * input->vz +
		matrix->m[ 3 ][ 0 ] * input->vw ;
	result.vy = matrix->m[ 0 ][ 1 ] * input->vx +
		matrix->m[ 1 ][ 1 ] * input->vy +
		matrix->m[ 2 ][ 1 ] * input->vz +
		matrix->m[ 3 ][ 1 ] * input->vw ;
	result.vz = matrix->m[ 0 ][ 2 ] * input->vx +
		matrix->m[ 1 ][ 2 ] * input->vy +
		matrix->m[ 2 ][ 2 ] * input->vz +
		matrix->m[ 3 ][ 2 ] * input->vw ;
	result.vw = matrix->m[ 0 ][ 3 ] * input->vx +
		matrix->m[ 1 ][ 3 ] * input->vy +
		matrix->m[ 2 ][ 3 ] * input->vz +
		matrix->m[ 3 ][ 3 ] * input->vw ;
	*output = result ;
}

static int alternate_project_effect_point( float limit, FVECTOR *output,
	FVECTOR const *input )
{
	FMATRIX const *projection ;
	FVECTOR point ;
	float bound ;
	float oldValue ;
	int clipped ;

	projection = ( FMATRIX const * )CAM_GetProjMatrixPtr() ;
	alternate_transform_point( &point, projection, input ) ;
	if( point.vw < 0.0F ) point.vw = -point.vw ;
	point.vx /= point.vw ;
	point.vy /= point.vw ;
	clipped = 0 ;
	if( point.vz < point.vw ){
		if( point.vx > limit ){
			oldValue = point.vx ;
			point.vx = limit ;
			point.vy = limit * point.vy / oldValue ;
			clipped = 1 ;
		}else if( point.vx < -limit ){
			oldValue = point.vx ;
			point.vx = -limit ;
			point.vy = -limit * point.vy / oldValue ;
			clipped = 1 ;
		}
		if( point.vy > limit ){
			oldValue = point.vy ;
			point.vy = limit ;
			point.vx = limit * point.vx / oldValue ;
			clipped = 1 ;
		}else if( point.vy < -limit ){
			oldValue = point.vy ;
			point.vy = -limit ;
			point.vx = -limit * point.vx / oldValue ;
			clipped = 1 ;
		}
	}else if( alternate_abs( point.vy ) < alternate_abs( point.vx ) ){
		oldValue = point.vx ;
		bound = oldValue > 0.0F ? limit : -limit ;
		point.vx = bound ;
		point.vy = bound * point.vy / oldValue ;
		clipped = 1 ;
	}else{
		oldValue = point.vy ;
		bound = oldValue > 0.0F ? limit : -limit ;
		point.vy = bound ;
		point.vx = bound * point.vx / oldValue ;
		clipped = 1 ;
	}
	output->vx = point.vx * -256.0F ;
	output->vy = point.vy * -224.0F ;
	output->vz = 0.0F ;
	output->vw = 1.0F ;
	return clipped ;
}

static u_long alternate_spawn_blood_drops( float spread, float size,
	FVECTOR const *position, FVECTOR const *direction, int count )

{
	FVECTOR start ;
	FVECTOR endpoint ;
	FVECTOR velocity ;
	float lengthSquared ;
	float length ;
	float inverse ;

	alternate_project_effect_point( 0.99F, &start, position ) ;
	endpoint.vx = position->vx + direction->vx ;
	endpoint.vy = position->vy + direction->vy ;
	endpoint.vz = position->vz + direction->vz ;
	endpoint.vw = position->vw + direction->vw ;
	alternate_project_effect_point( 0.95F, &endpoint, &endpoint ) ;
	velocity.vx = endpoint.vx - start.vx ;
	velocity.vy = endpoint.vy - start.vy ;
	velocity.vz = endpoint.vz - start.vz ;
	velocity.vw = endpoint.vw - start.vw ;
	if( !( alternate_abs( velocity.vx ) < 0.000001F &&
	       alternate_abs( velocity.vy ) < 0.000001F &&
	       alternate_abs( velocity.vz ) < 0.000001F ) ){
		lengthSquared = velocity.vx * velocity.vx +
			velocity.vy * velocity.vy + velocity.vz * velocity.vz ;
		if( lengthSquared > 0.000000000001F ){
			inverse = 1.0F / sqrtf( lengthSquared ) ;
			velocity.vx *= inverse ;
			velocity.vy *= inverse ;
			velocity.vz *= inverse ;
			velocity.vw *= inverse ;
		}
	}
	length = sqrtf( direction->vx * direction->vx +
		direction->vy * direction->vy + direction->vz * direction->vz ) ;
	if( length > 100.0F ) length = spread * 30.0F + 70.0F ;
	if( length <= 0.0F ) length = 1.0F ;
	length *= 2.5F ;
	velocity.vx *= length ;
	velocity.vy *= length ;
	velocity.vz = 0.0F ;
	velocity.vw *= length ;
	return MGS00_BloodDropCreate( size, &start, &velocity, count ) ;
}

u_long64 MGS00_CollisionSetAttach(
	MGS00_PLAYER_COLLISION *collision, u_long64 handle )

{
	u_long64 previous ;

	previous = collision->object.hit_target ;
	collision->object.hit_target = handle ;
	return previous ;
}

void MGS00_PlayerAlternateAction11Finish( MGS00_CHARACTER *character )

{
	MGS00_PLAYER *player ;

	player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ) MGS00_PlayerSetMotion( player, 299,
		0, 30, 0, 0, ( u_long )-1 ) ;
	character->applyMotionRoot = character->grounded ;
	if( alternate_motion_done( character ) ) alternate_lock( character ) ;
}

void MGS00_PlayerAlternateAction12RandomBurst( FVECTOR const *position,
	FVECTOR const *direction )

{
	FVECTOR burstPosition, burstDirection ;
	union { u_int bits ; float value ; } random ;
	u_int seed ;
	int count ;

	seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1U ;
	random_seed = seed ; random.bits = ( seed & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
	burstDirection = *direction ;
	burstDirection.vx *= 30.0F + ( random.value - 1.0F ) * 20.0F ;
	burstDirection.vy *= 30.0F + ( random.value - 1.0F ) * 20.0F ;
	burstDirection.vz *= 30.0F + ( random.value - 1.0F ) * 20.0F ;
	burstDirection.vw *= 30.0F + ( random.value - 1.0F ) * 20.0F ;
	burstPosition = *position ;
	seed = seed * MGS00_RANDOM_MULTIPLIER + 1U ; random_seed = seed ;
	random.bits = ( seed & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	burstPosition.vx += ( random.value - 3.0F ) * 400.0F ;
	seed = seed * MGS00_RANDOM_MULTIPLIER + 1U ; random_seed = seed ;
	random.bits = ( seed & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	burstPosition.vy += ( random.value - 3.0F ) * 400.0F ;
	seed = seed * MGS00_RANDOM_MULTIPLIER + 1U ; random_seed = seed ;
	random.bits = ( seed & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	burstPosition.vz += ( random.value - 3.0F ) * 400.0F ;
	seed = seed * MGS00_RANDOM_MULTIPLIER + 1U ; random_seed = seed ;
	random.bits = ( seed & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
	count = ( int )( 90.0F + ( random.value - 1.0F ) * 50.0F ) ;

	alternate_spawn_blood_drops( 8.0F, 50.0F, &burstPosition,
		&burstDirection, count ) ;
}

static float alternate_play_time( MGS00_CHARACTER const *character )
{
	MGS00_MOTION const *motion ;

	motion = character->motion ;
	if( motion == NULL || motion->channels == NULL ) return MGS00_ALT_NO_TIME ;
	return motion->channels->playTime ;
}

static int alternate_motion_crossed( MGS00_CHARACTER const *character,
	float time )
{
	MGS00_MOTION const *motion ;

	motion = character->motion ;
	if( motion == NULL || motion->channels == NULL ) return 1 ;
	return time <= motion->channels->playTime &&
		motion->channels->playTime < time + motion->channels->playTick ;
}

static int alternate_motion_done( MGS00_CHARACTER const *character )
{
	MGS00_MOTION const *motion ;

	motion = character->motion ;
	if( motion == NULL || motion->channels == NULL ) return 1 ;
	return ( motion->channels->flags & MGS00_MOTION_CHANNEL_ENDING ) != 0 ;
}

static int alternate_target_valid( MGS00_PLAYER const *player )
{
	COL_OBJ *target ;

	if( !COL_IsHandleValid( player->attackTargetHandle ) ) return 0 ;
	target = COL_ResolveHandle( player->attackTargetHandle ) ;
	return target != NULL && ( target->frame_flags & MGS00_COL_FRAME_TARGET_REJECT ) == 0 ;
}

static int alternate_vector_zero( FVECTOR const *vector )
{
	return fabsf( vector->vx ) < 1.0e-6F &&
		fabsf( vector->vy ) < 1.0e-6F &&
		fabsf( vector->vz ) < 1.0e-6F ;
}

static void alternate_reset_phase( MGS00_CHARACTER *character, short phase )
{
	MGS00_ActionStateSetPhase( &character->actionState, phase ) ;
}

static void alternate_lock( MGS00_CHARACTER *character )
{
	character->actionLock = 1 ;
	character->flags |= MGS00_ALT_ACTION_LOCK ;
}

static void alternate_clear_motion( MGS00_CHARACTER *character )
{
	character->velocity.vx = 0.0F ;
	character->velocity.vy = 0.0F ;
	character->velocity.vz = 0.0F ;
	character->velocity.vw = 1.0F ;
	character->targetVelocity = character->velocity ;
}

static void alternate_blade_enable( u_long handle )
{
	MGS00_PLAYER_BLADE_EFFECT *effect ;

	effect = ( MGS00_PLAYER_BLADE_EFFECT * )ACT_ResolveHandle( handle ) ;
	if( effect == NULL ) return ;
	effect->flags |= 0x1001U ;
	effect->part->flags |= DG_PRIM2_INVISIBLE ;
}

static void alternate_blade_disable( u_long handle )
{
	MGS00_PLAYER_BLADE_EFFECT *effect ;
	int i ;

	effect = ( MGS00_PLAYER_BLADE_EFFECT * )ACT_ResolveHandle( handle ) ;
	if( effect == NULL ) return ;
	effect->flags = ( effect->flags & 0xefffU ) | 2U ;
	for( i = 0 ; i < 33 ; i++ ) effect->samples[ i ] = 0.0F ;
}

static void alternate_add_blade_effect_source( float value,
	MGS00_PLAYER *player, int blade )

{
	if( blade == 0 || blade == 2 ){
		player->bladeEffectSource[ 0 ] += value ;
		if( 255.0F < player->bladeEffectSource[ 0 ] )
			player->bladeEffectSource[ 0 ] = 255.0F ;
	}
	if( blade == 1 || blade == 2 ){
		player->bladeEffectSource[ 1 ] += value ;
		if( 255.0F < player->bladeEffectSource[ 1 ] )
			player->bladeEffectSource[ 1 ] = 255.0F ;
	}
	if( blade == 0 ) player->stateFlags |= 0x100000ULL ;
	else if( blade == 1 ) player->stateFlags |= 0x200000ULL ;
	else if( blade == 2 ) player->stateFlags |= 0x300000ULL ;
}

static void alternate_effect_disable( u_long handle )

{
	MGS00_PLAYER_BLADE *effect ;

	effect = ( MGS00_PLAYER_BLADE * )ACT_ResolveHandle( handle ) ;
	if( effect == NULL ) return ;
	effect->flags = ( effect->flags & ~0x1000U ) | 2U ;
	memset( effect->samples, 0, sizeof( effect->samples ) ) ;
}

static void alternate_normalize_vector( FVECTOR *vector )
{
	float lengthSquared ;
	float inverseLength ;

	lengthSquared = vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
	if( lengthSquared <= 1.0e-12F ) return ;
	inverseLength = 1.0F / sqrtf( lengthSquared ) ;
	vector->vx *= inverseLength ;
	vector->vy *= inverseLength ;
	vector->vz *= inverseLength ;
	vector->vw *= inverseLength ;
}

void MGS00_PlayerAlternateAction00Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	float speed, motionSpeed, rootLength ;
	int motionNo, startTime ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		character->orientDirection.vx = 0.0F ;
		character->orientDirection.vy = 0.0F ;
		character->orientDirection.vz = 0.0F ;
		character->orientDirection.vw = 1.0F ;
	}
	if( player->stateFlags & MGS00_ALT_PLAYER_CONTROL ){
		MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
			NULL, 0.0F, 1.0F ) ;
		MGS00_PlayerSetMotion( player, 337, 1, 60, 1, 185, 0x7ffeU ) ;
		character->applyMotionRoot = 1 ; return ;
	}
	if( player->chainAttached == 0 || ( player->stateFlags & MGS00_ALT_PLAYER_EVENT ) == 0 ){
		if( !alternate_vector_zero( &character->moveDirection ) ){
			character->orientDirection.vx = character->moveDirection.vx ;
			character->orientDirection.vy = character->moveDirection.vy ;
			character->orientDirection.vz = character->moveDirection.vz ;
		}
		speed = character->moveInputLevel ;
		if( character->moveInputNeutral != 0 ){
			MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
				NULL, 0.0F, 1.0F ) ;
			MGS00_PlayerSetMotion( player, 300, 0, 30, 0, 0,
				( u_long )-1 ) ;
		}else{
			motionNo = 305 ;
			if( speed > 0.7F && ( character->flags & MGS00_CHAR_WALL_BLOCKED ) == 0 ){
				motionNo = 304 ;
			}
			startTime = 0 ;
			if( character->motionNo[ 0 ] == 304 ||
				character->motionNo[ 0 ] == 305 ){
				startTime = ( int )alternate_play_time( character ) ;
			}
			motionSpeed = speed > 0.7F ? -1.0F :
				( speed - 0.5F ) * 4.0F + 5.0F ;

			rootLength = alternate_root_length( character ) ;
			MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
				NULL, rootLength, 1.0F ) ;
			MGS00_PlayerSetMotion( player, motionNo, 0, 30, 0,
				startTime, ( u_long )-1 ) ;
			MGS00_PlayerSetMotionSpeed( player, motionSpeed ) ;
		}
	}else{
		MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
			NULL, 0.0F, 1.0F ) ;
		MGS00_PlayerSetMotion( player, 300, 0, 30, 0, 0,
			( u_long )-1 ) ;
	}
	if( character->motionNo[ 0 ] == 304 ){
		if( alternate_motion_crossed( character, 80.0F ) ||
			alternate_motion_crossed( character, 155.0F ) ){
			SD_Play3DObject( 0xc102a,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->worldMatrix.row[ 3 ], NULL ) ;
		}
	}else if( character->motionNo[ 0 ] == 305 ){
		if( alternate_motion_crossed( character, 255.0F ) ||
			alternate_motion_crossed( character, 475.0F ) ){
			SD_Play3DObject( 0xc104e,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->worldMatrix.row[ 3 ], NULL ) ;
		}
	}
}

void MGS00_PlayerAlternateAction01Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	FVECTOR direction ;
	COL_OBJ *target ;
	int targetValid ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		player->dashDirection.vx = player->dashDirection.vy = player->dashDirection.vz = 0.0F ;
		player->dashDirection.vw = 1.0F ;
	}
	targetValid = 0 ;
	if( player->chainAttached != 0 && ( player->stateFlags & MGS00_ALT_PLAYER_EVENT ) != 0 &&
		ACT_IsHandleValid( player->chainTargetHandle ) ){
		target = player->targetCollision ;
		targetValid = ( target->frame_flags & MGS00_COL_FRAME_TARGET_RETIRED ) == 0 ;
	}
	if( targetValid ){
		direction.vx = player->chainTargetMatrix.m[ 3 ][ 0 ] - character->worldMatrix.m[ 3 ][ 0 ] ;
		direction.vy = player->chainTargetMatrix.m[ 3 ][ 1 ] - character->worldMatrix.m[ 3 ][ 1 ] ;
		direction.vz = player->chainTargetMatrix.m[ 3 ][ 2 ] - character->worldMatrix.m[ 3 ][ 2 ] ;
		direction.vw = 0.0F ;
		if( !alternate_vector_zero( &direction ) ) alternate_normalize_vector( &direction ) ;
		MGS00_PlayerSetMotion( player, 317, 0, 30, 0, 0, ( u_long )-1 ) ;
		MGS00_PlayerSetMotionSpeed( player, 7.5F ) ;
		MGS00_CharacterBlendMotionInput( character, &direction, NULL,
			alternate_root_length( character ), 0.5F ) ;
		character->targetVelocity.vx += player->chargeVelocity.vx ;
		character->targetVelocity.vy += player->chargeVelocity.vy ;
		character->targetVelocity.vz += player->chargeVelocity.vz ;
		character->groundMode = 0 ;
	}else{
		if( character->moveInputNeutral != 0 ){
			MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
				NULL, 0.0F, 1.0F ) ;
			MGS00_PlayerSetMotion( player, 300, 0, 30, 0, 0, ( u_long )-1 ) ;
		}else{
			MGS00_CharacterBlendMotionInput( character, &character->moveDirection,
				NULL, alternate_root_length( character ), 1.0F ) ;
			character->orientDirection.vx = character->moveDirection.vx ;
			character->orientDirection.vy = character->moveDirection.vy ;
			character->orientDirection.vz = character->moveDirection.vz ;
			MGS00_PlayerSetMotion( player, 317, 0, 30, 0, 0, ( u_long )-1 ) ;
		}

		if( ( character->inputMap->digitalStatusAlt & 0x0200U ) == 0 ){
			alternate_lock( character ) ;
		}
	}
	if( character->motionNo[ 0 ] == 317 ){
		if( alternate_motion_crossed( character, 30.0F ) ||
			alternate_motion_crossed( character, 40.0F ) ){
			SD_Play3DObject( 0xc1032, ( void * )( size_t )character->daemonSlot,
				NULL, &character->worldMatrix.row[ 3 ], NULL ) ;
		}else if( alternate_motion_crossed( character, 145.0F ) ||
			alternate_motion_crossed( character, 155.0F ) ){
			SD_Play3DObject( 0xc10a7, ( void * )( size_t )character->daemonSlot,
				NULL, &character->worldMatrix.row[ 3 ], NULL ) ;
		}
	}
}

void MGS00_PlayerAlternateAction02Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;

	( void )time ; player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		character->verticalState = character->input->currentButtons ;
		character->groundLatch = 0 ; character->groundBlocked = 1 ;
		MGS00_PlayerSetMotion( player, 312, 0, 30, 0, 0,
			( u_long )-1 ) ;
		SD_Play3DObject( 0x1074, ( void * )( size_t )character->daemonSlot,
			NULL, &character->worldMatrix.row[ 3 ], NULL ) ;
	}
	if( character->actionState.phases[ 0 ] == 0 && alternate_motion_done( character ) ){
		MGS00_PlayerSetMotion( player, 313, 0, 30, 0, 0,
			( u_long )-1 ) ; alternate_reset_phase( character, 1 ) ;
	}else if( character->actionState.phases[ 0 ] == 1 && character->groundDistance <= 0.0F ){
		MGS00_PlayerSetMotion( player, 316, 0, 30, 0, 0,
			( u_long )-1 ) ; MGS00_PlayerSetMotionSpeed( player, 10.0F ) ;
		character->wallRadius = 300.0F ; alternate_reset_phase( character, 99 ) ;
		character->flags = ( character->flags & ~MGS00_CHAR_JUMPING ) | MGS00_CHAR_RADIUS_LOCK ;
	}
	if( character->actionState.phases[ 0 ] == 99 && alternate_motion_done( character ) ) alternate_lock( character ) ;
}

void MGS00_PlayerAlternateAction03Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;

	( void )time ; player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 314, 0, 30, 0, 0,
			( u_long )-1 ) ; alternate_clear_motion( character ) ;
	}
	if( character->actionState.phases[ 0 ] == 0 && alternate_motion_done( character ) ){
		MGS00_PlayerSetMotion( player, 315, 0, 30, 0, 0,
			( u_long )-1 ) ; alternate_reset_phase( character, 1 ) ;
	}
	if( character->actionState.phases[ 0 ] == 1 && character->groundDistance >= 600.0F ){
		MGS00_PlayerSetMotion( player, 316, 0, 30, 0, 0,
			( u_long )-1 ) ; MGS00_PlayerSetMotionSpeed( player, 10.0F ) ;
		alternate_reset_phase( character, 99 ) ;
	}
	if( character->actionState.phases[ 0 ] == 99 && alternate_motion_done( character ) ) alternate_lock( character ) ;
}

void MGS00_PlayerAlternateAction04Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	( void )time ; player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 374, 1, 30, 0, 0, ( u_long )-1 ) ;
		MGS00_PlayerSetMotionSpeed( player, 7.5F ) ; alternate_clear_motion( character ) ;
	}
	character->applyMotionRoot = character->grounded ;
	if( character->grounded && ( alternate_motion_crossed( character, 120.0F ) ||
		alternate_motion_crossed( character, 260.0F ) ) ){
		SD_Play3DObject( 0xc10a7, ( void * )( size_t )character->daemonSlot,
			NULL, &character->worldMatrix.row[ 3 ], NULL ) ;
	}
	if( alternate_play_time( character ) >= 200.0F ) alternate_lock( character ) ;
}

void MGS00_PlayerAlternateAction05Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	( void )time ; player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 383, 1, 30, 0, 0, ( u_long )-1 ) ;
		alternate_clear_motion( character ) ; player->vibrationMotor[ 1 ] = 255 ;
		player->vibrationTime[ 1 ] = 25 ;
		MGS00_PlayerResetChainState( player ) ;
		player->stateFlags |= 2ULL ;
		SD_Play3DObject( 0x108f, ( void * )( size_t )character->daemonSlot,
			NULL, &character->worldMatrix.row[ 3 ], NULL ) ;
	}
	character->applyMotionRoot = character->grounded ;
	if( character->grounded && ( alternate_motion_crossed( character, 125.0F ) ||
		alternate_motion_crossed( character, 225.0F ) ) ){
		SD_Play3DObject( 0xc10a7, ( void * )( size_t )character->daemonSlot,
			NULL, &character->worldMatrix.row[ 3 ], NULL ) ;
	}
	if( alternate_play_time( character ) >= 200.0F ){
		player->stateFlags &= ~( MGS00_ALT_PLAYER_EVENT | 2ULL ) ;
		alternate_lock( character ) ;
	}
}

void MGS00_PlayerWolfRevertAct( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	FVECTOR fade0, fade1 ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		character->flags &= ~( MGS00_CHAR_AIRBORNE | MGS00_CHAR_JUMPING | MGS00_CHAR_KNOCKED_BACK ) ;
		character->groundLatch = 0 ;
		character->groundBlocked = 0 ;
		character->groundLockA = 0 ;
		MGS00_PlayerSetMotion( player, 319, 0, 30, 0, 0, ( u_long )-1 ) ;
		MGS00_PlayerResetChainState( player ) ;
		alternate_clear_motion( character ) ;
		player->stateFlags |= 2ULL ;
		fade0.vx = fade0.vy = fade0.vz = 0.0F ; fade0.vw = 1.0F ;
		fade1.vx = fade1.vy = fade1.vz = 128.0F ; fade1.vw = 8.0F ;
		MGS00_SetScreenTransition( &fade0, &fade1, 1200 ) ;
		player->timerReset = 5 ;
		if( CAM_AttachIsValid( &player->attach0 ) != 0 ){
			CAM_AttachInitMatrix( &player->attach0,
				&character->worldMatrix ) ;
			CAM_AttachResetBinding( &player->attach0 ) ;
			player->attach0.state = 0 ;
			character->flags &= ~MGS00_CHAR_CAMERA_ATTACHED ;
			player->stateFlags &= ~0x30000000ULL ;
		}
	}
	character->applyMotionRoot = 1 ;
	if( character->actionState.phases[ 0 ] == 0 ){
		if( alternate_motion_crossed( character, 80.0F ) ){
			SD_Play3DObject( 0x1098, ( void * )( size_t )character->daemonSlot,
				NULL, &character->worldMatrix.row[ 3 ], NULL ) ;
		}
		if( alternate_play_time( character ) < 220.0F ) player->timerReset = 6 ;
		if( alternate_motion_crossed( character, 220.0F ) ){
			MGS00_PlayerSwapActionModel( player ) ;
			player->timerReset = 7 ;
			player->combat.changePending = 1 ;
			player->combat.requestedForm = 0 ;
		}
		if( alternate_motion_done( character ) ){
			player->stateFlags &= ~2ULL ;
			alternate_lock( character ) ;
		}
	}
	character->playerChain->flags |= 0x01000000U | 0x00020000U ;
}

void MGS00_PlayerAlternateAction08Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ; MGS00_ALT_ACTION_DATA const *data ;
	MGS00_ATTACK_VOLUME *volume ; FVECTOR start, end, normal, direction ;
	float timeNow, length ;

	( void )time ; player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->alternate ;
	if( character->actionTime == 0 ) MGS00_PlayerSetMotion( player, 302,
		0, 30, 0, 0, ( u_long )-1 ) ;
	timeNow = alternate_play_time( character ) ;
	if( 20.0F < timeNow ) player->faceTarget = 0 ;
	volume = player->attackVolume[ 0 ] ;
	if( volume != NULL && 30.0F <= timeNow && timeNow <= 50.0F ){
		start = character->model->worldMats[ 8 ].row[ 3 ] ;
		end = character->model->worldMats[ 9 ].row[ 3 ] ;
		normal.vx = end.vx - start.vx ; normal.vy = end.vy - start.vy ;
		normal.vz = end.vz - start.vz ; normal.vw = end.vw ;
		length = sqrtf( normal.vx * normal.vx + normal.vy * normal.vy + normal.vz * normal.vz ) ;
		if( length != 0.0F ){ normal.vx *= data->normalScale / length ; normal.vy *= data->normalScale / length ; normal.vz *= data->normalScale / length ; }
		end.vx = start.vx + normal.vx ; end.vy = start.vy + normal.vy ; end.vz = start.vz + normal.vz ;
		direction = character->worldMatrix.row[ 2 ] ;
		direction.vx *= data->directionScale ; direction.vy *= data->directionScale ; direction.vz *= data->directionScale ; direction.vw *= data->directionScale ;
		MGS00_AttackVolumeSetCapsule( data->attackRadius, volume, &start, &end ) ;
		MGS00_AttackVolumeSetDirection( volume, &direction ) ;
		MGS00_AttackVolumeSetMotion( volume, &character->worldMatrix ) ;
		if( alternate_motion_crossed( character, 30.0F ) ) player->actionSoundHandle = SD_Play3DObject( 0x61089, ( void * )( size_t )character->daemonSlot, NULL, &character->origin, NULL ) ;
	}
	if( 20.0F <= timeNow && timeNow <= 60.0F ){
		player->bladeEffectSource[ 0 ] += 64.0F ;
		if( 255.0F < player->bladeEffectSource[ 0 ] ) player->bladeEffectSource[ 0 ] = 255.0F ;
		player->stateFlags |= 0x100000ULL ;
	}
	if( ( character->flags & MGS00_CHAR_ATTACK_CONNECTED ) != 0 ) player->actionSoundHandle = SD_Play3DObject( 0x106d, ( void * )( size_t )character->daemonSlot, NULL, &character->origin, NULL ) ;
	character->actionQueueGate = data->queueTime < timeNow ;
	character->actionLock = data->lockTime < timeNow ; character->applyMotionRoot = character->grounded ;
	if( alternate_motion_done( character ) ) alternate_lock( character ) ;
}

void MGS00_PlayerAlternateAction09Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ; MGS00_ALT_ACTION_DATA const *data ;
	MGS00_ATTACK_VOLUME *volume ; FVECTOR start, end, normal, direction ; float timeNow, length ;
	( void )time ; player = ( MGS00_PLAYER * )character ; data = &character->actionData->alternate ;
	if( character->actionTime == 0 ) MGS00_PlayerSetMotion( player, 303, 0, 30, 0, 0, ( u_long )-1 ) ;
	timeNow = alternate_play_time( character ) ; if( 20.0F < timeNow ) player->faceTarget = 0 ; volume = player->attackVolume[ 1 ] ;
	if( volume != NULL && 30.0F <= timeNow && timeNow <= 50.0F ){
		start = character->model->worldMats[ 13 ].row[ 3 ] ; end = character->model->worldMats[ 14 ].row[ 3 ] ;
		normal.vx=end.vx-start.vx ; normal.vy=end.vy-start.vy ; normal.vz=end.vz-start.vz ; normal.vw=end.vw ; length=sqrtf(normal.vx*normal.vx+normal.vy*normal.vy+normal.vz*normal.vz) ;
		if( length != 0.0F ){ normal.vx*=data->normalScale/length ; normal.vy*=data->normalScale/length ; normal.vz*=data->normalScale/length ; }
		end.vx=start.vx+normal.vx ; end.vy=start.vy+normal.vy ; end.vz=start.vz+normal.vz ; direction=character->worldMatrix.row[ 2 ] ; direction.vx*=data->directionScale ; direction.vy*=data->directionScale ; direction.vz*=data->directionScale ; direction.vw*=data->directionScale ;
		MGS00_AttackVolumeSetCapsule(data->attackRadius,volume,&start,&end); MGS00_AttackVolumeSetDirection(volume,&direction); MGS00_AttackVolumeSetMotion(volume,&character->worldMatrix);
		if( alternate_motion_crossed(character,30.0F) ) player->actionSoundHandle=SD_Play3DObject(0x61089,(void *)(size_t)character->daemonSlot,NULL,&character->origin,NULL);
	}
	if( 20.0F <= timeNow && timeNow <= 60.0F ){
		player->bladeEffectSource[ 1 ] += 64.0F ;
		if( 255.0F < player->bladeEffectSource[ 1 ] ) player->bladeEffectSource[ 1 ] = 255.0F ;
		player->stateFlags |= 0x200000ULL ;
	}
	if( ( character->flags & MGS00_CHAR_ATTACK_CONNECTED ) != 0 ) player->actionSoundHandle=SD_Play3DObject(0x106d,(void *)(size_t)character->daemonSlot,NULL,&character->origin,NULL);
	character->actionQueueGate=data->queueTime<timeNow; character->actionLock=data->lockTime<timeNow; character->applyMotionRoot=character->grounded; if(alternate_motion_done(character)) alternate_lock(character);
}

void MGS00_PlayerAlternateAction10Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player; MGS00_ALT_ACTION_DATA const *data; MGS00_ATTACK_VOLUME *volume; FVECTOR start,end,normal,direction; float timeNow,length;
	( void )time; player=(MGS00_PLAYER *)character; data=&character->actionData->alternate; if(character->actionTime==0) MGS00_PlayerSetMotion(player,298,0,30,0,0,(u_long)-1);
	timeNow=alternate_play_time(character); if(100.0F<timeNow) player->faceTarget=0; volume=player->attackVolume[0];
	if(volume!=NULL && 100.0F<=timeNow && timeNow<=140.0F){ start=character->model->worldMats[8].row[ 3 ]; end=character->model->worldMats[9].row[ 3 ]; normal.vx=end.vx-start.vx; normal.vy=end.vy-start.vy; normal.vz=end.vz-start.vz; normal.vw=end.vw; length=sqrtf(normal.vx*normal.vx+normal.vy*normal.vy+normal.vz*normal.vz); if(length!=0.0F){normal.vx*=data->normalScale/length;normal.vy*=data->normalScale/length;normal.vz*=data->normalScale/length;} end.vx=start.vx+normal.vx;end.vy=start.vy+normal.vy;end.vz=start.vz+normal.vz;direction=character->worldMatrix.row[ 2 ];direction.vx*=data->directionScale;direction.vy*=data->directionScale;direction.vz*=data->directionScale;direction.vw*=data->directionScale;MGS00_AttackVolumeSetCapsule(data->attackRadius,volume,&start,&end);MGS00_AttackVolumeSetDirection(volume,&direction);MGS00_AttackVolumeSetMotion(volume,&character->worldMatrix);if(alternate_motion_crossed(character,100.0F))player->actionSoundHandle=SD_Play3DObject(0x1088,(void *)(size_t)character->daemonSlot,NULL,&character->origin,NULL);}
	player->bladeEffectSource[0]+=64.0F;if(255.0F<player->bladeEffectSource[0])player->bladeEffectSource[0]=255.0F;player->stateFlags|=MGS00_CHAR_MODEL_TRANSFORM_LOCK;if((character->flags&MGS00_CHAR_ATTACK_CONNECTED)!=0)player->actionSoundHandle=SD_Play3DObject(0x106d,(void *)(size_t)character->daemonSlot,NULL,&character->origin,NULL);character->actionQueueGate=data->queueTime<timeNow;character->actionLock=data->lockTime<timeNow;character->applyMotionRoot=character->grounded;if(alternate_motion_done(character))alternate_lock(character);
}

void MGS00_PlayerAlternateAction11Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player; MGS00_ALT_ACTION_DATA const *data; MGS00_ATTACK_VOLUME *volume; FVECTOR start,end,normal,direction; float timeNow,length;
	( void )time;player=(MGS00_PLAYER *)character;data=&character->actionData->alternate;if(character->actionTime==0)MGS00_PlayerSetMotion(player,299,0,30,0,0,(u_long)-1);timeNow=alternate_play_time(character);if(100.0F<timeNow)player->faceTarget=0;volume=player->attackVolume[1];
	if(volume!=NULL && 100.0F<=timeNow && timeNow<=140.0F){start=character->model->worldMats[13].row[ 3 ];end=character->model->worldMats[14].row[ 3 ];normal.vx=end.vx-start.vx;normal.vy=end.vy-start.vy;normal.vz=end.vz-start.vz;normal.vw=end.vw;length=sqrtf(normal.vx*normal.vx+normal.vy*normal.vy+normal.vz*normal.vz);if(length!=0.0F){normal.vx*=data->normalScale/length;normal.vy*=data->normalScale/length;normal.vz*=data->normalScale/length;}end.vx=start.vx+normal.vx;end.vy=start.vy+normal.vy;end.vz=start.vz+normal.vz;direction=character->worldMatrix.row[ 2 ];direction.vx*=data->directionScale;direction.vy*=data->directionScale;direction.vz*=data->directionScale;direction.vw*=data->directionScale;MGS00_AttackVolumeSetCapsule(data->attackRadius,volume,&start,&end);MGS00_AttackVolumeSetDirection(volume,&direction);MGS00_AttackVolumeSetMotion(volume,&character->worldMatrix);if(alternate_motion_crossed(character,100.0F))player->actionSoundHandle=SD_Play3DObject(0x1088,(void *)(size_t)character->daemonSlot,NULL,&character->origin,NULL);}
	player->bladeEffectSource[1]+=64.0F;if(255.0F<player->bladeEffectSource[1])player->bladeEffectSource[1]=255.0F;player->stateFlags|=MGS00_CHAR_RADIUS_LOCK;if((character->flags&MGS00_CHAR_ATTACK_CONNECTED)!=0)player->actionSoundHandle=SD_Play3DObject(0x106d,(void *)(size_t)character->daemonSlot,NULL,&character->origin,NULL);character->actionQueueGate=data->queueTime<timeNow;character->actionLock=data->lockTime<timeNow;character->applyMotionRoot=character->grounded;if(alternate_motion_done(character))alternate_lock(character);
}

void MGS00_PlayerAlternateAction12Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ;
	MGS00_ALT_ACTION_DATA const *data ;
	CAM_ATTACH_CLIENT *attach ;
	MGS00_ATTACK_VOLUME *volume ;
	MGS00_SEGMENT_QUERY query ;
	FMATRIX *camera ;
	FVECTOR start, end, direction, position ;
	float playTime, bindRate, cameraDistance ;
	int attachmentStatus ;

	( void )time ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->alternate ;
	attach = &player->attach1 ;
	attachmentStatus = -1 ;
	if( character->actionTime == 0 ){
		MGS00_PlayerSetMotion( player, 307, 0, 30, 0, 0, ( u_long )-1 ) ;
		alternate_blade_disable( player->bladeEffect[ 0 ] ) ;
		alternate_blade_disable( player->bladeEffect[ 1 ] ) ;
		MGS00_PlayerEnableEffect( player->effectHandle[ 0 ] ) ;
		MGS00_PlayerEnableEffect( player->effectHandle[ 1 ] ) ;
		attach->state = 0 ;
		MGS00_CollisionSetAttach( &player->collision, attach->handle ) ;
		player->collision.object.attackAttributes = 0x10000U ;
		player->collision.object.ignoredAttackAttributes = 1 ;
	}

	playTime = alternate_play_time( character ) ;
	if( 90.0F < playTime ) player->faceTarget = 0 ;
	if( 90.0F < playTime && playTime < 130.0F ){
		start = character->origin ;
		direction = character->worldMatrix.row[ 2 ] ;
		direction.vx *= data->normalScale ;
		direction.vy *= data->normalScale ;
		direction.vz *= data->normalScale ;
		direction.vw *= data->normalScale ;
		end.vx = start.vx + direction.vx ;
		end.vy = start.vy + direction.vy ;
		end.vz = start.vz + direction.vz ;
		end.vw = start.vw + direction.vw ;
		volume = player->attackVolume[ 0 ] ;
		if( CAM_AttachIsValid( attach ) == 0 ){
			MGS00_AttackVolumeSetCapsule( data->attackRadius, volume,
				&start, &end ) ;
			direction = character->worldMatrix.row[ 2 ] ;
			direction.vx *= data->directionScale ;
			direction.vy *= data->directionScale ;
			direction.vz *= data->directionScale ;
			direction.vw *= data->directionScale ;
			MGS00_AttackVolumeSetDirection( volume, &direction ) ;
			MGS00_AttackVolumeSetMotion( volume, &character->worldMatrix ) ;
		}
		if( CAM_AttachIsValid( attach ) == 0 &&
			attach->state == 0 ){
			MGS00_PlayerCollisionTraceSegment( data->attackRadius,
				&player->collision, &character->worldMatrix, &start, &end,
				0, 0, 1 ) ;
		}
	}

	if( attach->state == 0 ){
		if( attach->flags & 0x10000U ) attach->state = 1 ;
		else character->applyMotionRoot = 0 ;
	}else if( attach->state == 1 ){
		attachmentStatus = CAM_AttachLock( attach ) ;
		if( attachmentStatus == 1 ){
			bindRate = 0.05F ;
			if( CAM_AttachInvokeMethod2( attach,
				&character->worldMatrix, &character->worldMatrix,
				NULL, NULL, 0, &bindRate ) != 0 ){
				attach->state = 2 ;
				position = character->model->worldMats[ 14 ].row[ 3 ] ;
				end = character->model->worldMats[ 9 ].row[ 3 ] ;
				position.vx = ( position.vx + end.vx ) * 0.5F ;
				position.vy = ( position.vy + end.vy ) * 0.5F + 600.0F ;
				position.vz = ( position.vz + end.vz ) * 0.5F ;
				direction = MGS00_PlayerMatrix->row[ 2 ] ;
				MGS00_NewJointBurst( -50.0F, &position, &direction, 1 ) ;
				player->actionSoundHandle = SD_Play3DObject( 0x1087,
					( void * )( size_t )character->daemonSlot, NULL,
					&character->origin, NULL ) ;
				player->vibrationMotor[ 0 ] = 1 ;
				player->vibrationMotor[ 1 ] = 255 ;
				player->vibrationTime[ 0 ] = 20 ;
				player->vibrationTime[ 1 ] = 20 ;
			}else{
				CAM_AttachResetBinding( attach ) ;
				attach->state = 3 ;
			}
		}else if( attachmentStatus == 0 ){
			character->applyMotionRoot = 0 ;
		}else{
			CAM_AttachResetBinding( attach ) ;
			attach->state = 3 ;
		}
		character->applyMotionRoot = 0 ;
	}else if( attach->state == 2 ){
		attachmentStatus = CAM_AttachSetMatrix( attach,
			&character->worldMatrix ) ;
		random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1U ;
		if( ( ( random_seed >> 16 ) & 31U ) == 0U ){
			position = character->model->worldMats[ 14 ].row[ 3 ] ;
			end = character->model->worldMats[ 9 ].row[ 3 ] ;
			position.vx = ( position.vx + end.vx ) * 0.5F ;
			position.vy = ( position.vy + end.vy ) * 0.5F + 300.0F ;
			position.vz = ( position.vz + end.vz ) * 0.5F ;
			direction = MGS00_PlayerMatrix->row[ 2 ] ;
			MGS00_NewJointBurst( -50.0F, &position, &direction, 1 ) ;
		}
		if( attachmentStatus < 0 ){
			DBG_Printf( "PLAYER : some error occurred. releasing. %d\n",
				ACT_TimerFrameCount ) ;
			CAM_AttachResetBinding( attach ) ;
			attach->state = 3 ;
		}else if( attachmentStatus == 1 ){
			DBG_Printf( "PLAYER : opponent detached %d\n",
				ACT_TimerFrameCount ) ;
			CAM_AttachResetBinding( attach ) ;
			attach->state = 3 ;
		}
		character->applyMotionRoot = 0 ;
	}

	if( alternate_motion_crossed( character, 135.0F ) ){
		SD_Play3DObject( 0xc10a7, ( void * )( size_t )character->daemonSlot,
			NULL, &character->origin, NULL ) ;
	}
	if( 90.0F < playTime && playTime < 180.0F )
		alternate_add_blade_effect_source( 64.0F, player, 2 ) ;
	if( alternate_motion_crossed( character, 140.0F ) ){
		CAM_AttachSetFlag10( attach ) ;
		CAM_AttachResetBinding( attach ) ;
		attach->state = 3 ;
		alternate_blade_enable( player->bladeEffect[ 0 ] ) ;
		alternate_blade_enable( player->bladeEffect[ 1 ] ) ;
		alternate_effect_disable( player->effectHandle[ 0 ] ) ;
		alternate_effect_disable( player->effectHandle[ 1 ] ) ;
		if( attachmentStatus == 0 ){
			player->vibrationMotor[ 0 ] = 1 ;
			player->vibrationMotor[ 1 ] = 255 ;
			player->vibrationTime[ 0 ] = 20 ;
			player->vibrationTime[ 1 ] = 20 ;
		}
	}
	if( alternate_motion_crossed( character, 150.0F ) ){
		SD_Play3DObject( 0x6107b, ( void * )( size_t )character->daemonSlot,
			NULL, &character->origin, NULL ) ;
	}

	if( GM_CheckAtrociousFlag( 0x200U ) != 0 ){
		if( character->actionState.phases[ 0 ] == 0 ){
			if( player->stateFlags & 0x04000000ULL )
				alternate_reset_phase( character, 1 ) ;
		}else if( character->actionState.phases[ 0 ] == 1 ){
			if( alternate_motion_crossed( character, 140.0F ) ){
				alternate_transform_point( &MGS00_AlternateAction12TrailPoint[ 0 ],
					&character->model->worldMats[ 9 ],
					&MGS00_AlternateAction12TrailLocalPoint ) ;
				alternate_transform_point( &MGS00_AlternateAction12TrailPoint[ 1 ],
					&character->model->worldMats[ 14 ],
					&MGS00_AlternateAction12TrailLocalPoint ) ;
			}
			if( alternate_motion_crossed( character, 180.0F ) ){
				if( GS_Environment( "GS_TRACE_SCREEN_EFFECTS" ) != NULL ){
					fprintf( stderr, "[wolf-rip-event] frame=%u motion=%g\n",
						ACT_FrameCount, alternate_play_time( character ) ) ;
				}
				alternate_transform_point( &MGS00_AlternateAction12TrailPoint[ 2 ],
					&character->model->worldMats[ 9 ],
					&MGS00_AlternateAction12TrailLocalPoint ) ;
				alternate_transform_point( &MGS00_AlternateAction12TrailPoint[ 3 ],
					&character->model->worldMats[ 14 ],
					&MGS00_AlternateAction12TrailLocalPoint ) ;

				camera = ( FMATRIX * )CAM_GetMatrixPtr() ;
				direction = camera->row[ 3 ] ;
				direction.vx -= character->origin.vx ;
				direction.vy -= character->origin.vy ;
				direction.vz -= character->origin.vz ;
				direction.vw -= character->origin.vw ;
				cameraDistance = alternate_vector_length( &direction ) ;
				if( cameraDistance < 6000.0F && fabsf( direction.vy ) < 2500.0F ){
					int visible = 1 ;
					if( !alternate_vector_zero( &direction ) ){
						alternate_normalize_vector( &direction ) ;
						start.vx = character->origin.vx + direction.vx * 100.0F ;
						start.vy = character->origin.vy + direction.vy * 100.0F ;
						start.vz = character->origin.vz + direction.vz * 100.0F ;
						start.vw = character->origin.vw + direction.vw * 100.0F ;
						visible = ( MGS00_QuerySegmentCollision( cameraDistance - 180.0F,
							100.0F, &query, character->collisionDamage.target_handle,
							&start, &direction, 0, 0, 0 ) & 9 ) == 0 ;
					}
					if( visible ){
						direction.vx = MGS00_AlternateAction12TrailPoint[ 2 ].vx -
							MGS00_AlternateAction12TrailPoint[ 0 ].vx ;
						direction.vy = MGS00_AlternateAction12TrailPoint[ 2 ].vy -
							MGS00_AlternateAction12TrailPoint[ 0 ].vy ;
						direction.vz = MGS00_AlternateAction12TrailPoint[ 2 ].vz -
							MGS00_AlternateAction12TrailPoint[ 0 ].vz ;
						direction.vw = MGS00_AlternateAction12TrailPoint[ 2 ].vw -
							MGS00_AlternateAction12TrailPoint[ 0 ].vw ;
						alternate_normalize_vector( &direction ) ;
						MGS00_PlayerAlternateAction12RandomBurst(
							&MGS00_AlternateAction12TrailPoint[ 0 ], &direction ) ;
						MGS00_PlayerAlternateAction12RandomBurst(
							&MGS00_AlternateAction12TrailPoint[ 1 ], &direction ) ;
					}
				}
			}
		}
	}
	if( character->secondaryActionState.phases[ 0 ] == 0 &&
		90.0F < playTime && playTime < 130.0F ){
		if( character->secondaryActionState.timers[ 0 ] == 0 ){
			player->actionSoundHandle = SD_Play3DObject( 0x61089,
				( void * )( size_t )character->daemonSlot, NULL,
				&character->origin, NULL ) ;
		}
		if( character->secondaryActionState.timers[ 0 ] < 25U )
			character->secondaryActionState.timers[ 0 ] += 5 ;
		else character->secondaryActionState.timers[ 0 ] = 0 ;
	}
	if( alternate_motion_done( character ) ) alternate_lock( character ) ;
}

void MGS00_PlayerAlternateAction13Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ; MGS00_ALT_ACTION_DATA const *data ;
	FVECTOR direction, line[ 3 ], hit ;
	float distance, blendRate, playTime ;
	player = ( MGS00_PLAYER * )character ;
	data = &character->actionData->alternate ;
	if( character->actionTime == 0 ){
		MGS00_CollisionSetAttach( &player->collision,
			player->attach0.handle ) ;
		player->collision.object.flags |= 0x20000U ;
		player->collision.object.attackAttributes = ( u_int )data->attackAttributes ;
		player->collision.object.ignoredAttackAttributes = ( int )data->ignoredAttackAttributes ;
		alternate_reset_phase( character, 0 ) ;
	}
	player->collision.object.flags |= 0x20000U ;
	character->applyMotionRoot = 1 ;
	player->steerEnabled = 0 ;
	direction.vx = character->origin.vx - player->attackTargetMatrix.m[ 3 ][ 0 ] ;
	direction.vy = character->origin.vy - player->attackTargetMatrix.m[ 3 ][ 1 ] ;
	direction.vz = character->origin.vz - player->attackTargetMatrix.m[ 3 ][ 2 ] ;
	direction.vw = 1.0F ;
	if( direction.vx * player->attackTargetMatrix.m[ 0 ][ 0 ] +
		direction.vy * player->attackTargetMatrix.m[ 0 ][ 1 ] +
		direction.vz * player->attackTargetMatrix.m[ 0 ][ 2 ] >= 0.0F ){
		direction.vx = -player->attackTargetMatrix.m[ 0 ][ 0 ] ;
		direction.vy = -player->attackTargetMatrix.m[ 0 ][ 1 ] ;
		direction.vz = -player->attackTargetMatrix.m[ 0 ][ 2 ] ;
	}else{
		direction = player->attackTargetMatrix.row[ 0 ] ;
	}
	MGS00_CharacterFaceDirection( 0.14F, character, &direction ) ;
	line[ 0 ] = character->origin ;
	line[ 1 ] = character->origin ;
	line[ 1 ].vx += direction.vx * 10000.0F ;
	line[ 1 ].vy += direction.vy * 10000.0F ;
	line[ 1 ].vz += direction.vz * 10000.0F ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	distance = 0.0F ;
	if( COL_LineCheck( line, &hit, 0U ) != 0 ){
		distance = sqrtf( ( hit.vx - character->origin.vx ) *
			( hit.vx - character->origin.vx ) + ( hit.vy - character->origin.vy ) *
			( hit.vy - character->origin.vy ) + ( hit.vz - character->origin.vz ) *
			( hit.vz - character->origin.vz ) ) ;
	}
	player->attackTargetDistance = distance ;
	if( ( character->flags & MGS00_CHAR_CAMERA_ATTACHED ) != 0 ){
		MGS00_CharacterBlendMotionInput( character, &character->moveDirection, NULL, 0.0F,
			1.0F ) ;
	}else{
		blendRate = 0.0F ;
		if( 800.0F < distance ) blendRate = 30.0F ;
		else if( distance < 750.0F ) blendRate = -30.0F ;
		MGS00_CharacterBlendMotionInput( character, &direction, NULL,
			blendRate, 1.0F ) ;
	}
	if( character->actionState.phases[ 0 ] == 0 ){
		if( !alternate_target_valid( player ) ){
			DBG_Printf( "grab target disappeared mid-grab\n" ) ; alternate_lock( character ) ;
		}else if( time < 151 && distance < 750.0F ){
			MGS00_PlayerSetMotion( player, 11, 0, 30, 0, 0, ( u_long )-1 ) ;
		}else if( time < 151 && 850.0F < distance ){
			MGS00_PlayerSetMotion( player, 10, 0, 30, 0, 0, ( u_long )-1 ) ;
		}else alternate_reset_phase( character, 1 ) ;
	}else if( character->actionState.phases[ 0 ] == 1 ){
		if( !alternate_target_valid( player ) ){
			DBG_Printf( "grab target disappeared mid-grab\n" ) ; alternate_lock( character ) ;
		}else{
			MGS00_PlayerSetMotion( player, 68, 1, 30, 0, 0, ( u_long )-1 ) ;
			alternate_reset_phase( character, 2 ) ;
		}
	}else if( character->actionState.phases[ 0 ] == 2 ){
		playTime = alternate_play_time( character ) ;
		if( CAM_AttachIsValid( &player->attach0 ) != 0 ||
			player->attach0.state != 0 ){
			alternate_reset_phase( character, 3 ) ;
		}else if( 230.0F <= playTime && playTime <= 240.0F ){
			line[ 0 ] = character->origin ;
			line[ 1 ] = character->origin ;
			line[ 1 ].vx += character->worldMatrix.m[ 2 ][ 0 ] ;
			line[ 1 ].vy += character->worldMatrix.m[ 2 ][ 1 ] ;
			line[ 1 ].vz += character->worldMatrix.m[ 2 ][ 2 ] ;
			MGS00_PlayerCollisionTraceSegment( 1200.0F,
				&player->collision, &character->worldMatrix,
				&line[ 0 ], &line[ 1 ], 0, player->attackTargetHandle, 0 ) ;
		}else{
			player->collision.object.frame_flags |= 8U ;
		}
		if( alternate_motion_done( character ) ) alternate_lock( character ) ;
	}else if( character->actionState.phases[ 0 ] == 3 ){
		if( alternate_motion_done( character ) ){
			MGS00_PlayerSetMotion( player, 0, 0, 30, 0, 0, ( u_long )-1 ) ;
			alternate_reset_phase( character, 4 ) ;
		}
	}else if( character->actionState.phases[ 0 ] == 4 ){
		MGS00_PlayerSetMotion( player, 352, 0, 480, 0, 0, ( u_long )-1 ) ;
		MGS00_PlayerSetMotion( player, 337, 1, 480, 1, 185, 0x7ffeU ) ;
		if( CAM_AttachFind( &player->attach0 ) != NULL ){
			float rate ;
			MGS00_ALT_FLOAT_WORD angle ;
			rate = ( float )character->actionState.timers[ 0 ] / 400.0F ;
			if( 1.0F < rate ) rate = 1.0F ;
			angle.value = -45.0F * rate ;
			player->attachAngle = angle.word ;
		}
		character->actionState.timers[ 0 ] += 5 ;
		if( 480U < character->actionState.timers[ 0 ] ){
			MGS00_PlayerSetMotion( player, 352, 1, 480, 0, 0,
				( u_long )-1 ) ; alternate_lock( character ) ;
		}
	}
}

void MGS00_PlayerAlternateAction14Act( MGS00_CHARACTER *character,
	int time )
{
	MGS00_PLAYER *player ; FVECTOR offset ; FMATRIX matrix, rotation ;
	( void )time ; player = ( MGS00_PLAYER * )character ;
	if( character->actionTime == 0 ){
		if( CAM_AttachFind( &player->attach0 ) == NULL ){
			DBG_Printf( "the held object was detached somehow.\n" ) ;
			alternate_lock( character ) ; return ;
		}
		MGS00_PlayerSetMotion( player, 353, 0, 30, 0, 0, ( u_long )-1 ) ;
		if( character->grounded != 0 && !alternate_vector_zero( &character->moveDirection ) )
			character->orientDirection = character->moveDirection ;
	}
	character->applyMotionRoot = 1 ;
	if( 20.0F < alternate_play_time( character ) ) player->faceTarget = 0 ;
	if( alternate_motion_crossed( character, 255.0F ) ){
		matrix = character->worldMatrix ;
		matrix.m[ 3 ][ 0 ] = 0.0F ; matrix.m[ 3 ][ 1 ] = 0.0F ;
		matrix.m[ 3 ][ 2 ] = 0.0F ; matrix.m[ 3 ][ 3 ] = 1.0F ;
		MT_UnitMatrix( &rotation ) ;
		MT_RotMatrixX( &rotation, &rotation, -0.34906584F ) ;
		MT_MulMatrix( &matrix, &matrix, &rotation ) ;
		offset = matrix.row[ 2 ] ;
		offset.vx *= 300.0F ; offset.vy *= 300.0F ; offset.vz *= 300.0F ;
		DBG_Printf( "PLAYER : threw %d\n", ACT_TimerFrameCount ) ;
		CAM_AttachSetOffsetDefault( &player->attach0,
			&character->worldMatrix, &offset,
			character->collisionDamage.handle ) ;
		CAM_AttachResetBinding( &player->attach0 ) ;
		player->attach0.state = 0 ;
		character->flags &= ~MGS00_CHAR_CAMERA_ATTACHED ; player->stateFlags &= ~0x30000000ULL ;
	}
	if( alternate_motion_done( character ) ) alternate_lock( character ) ;
}

void MGS00_PlayerAlternateAction12Exit( MGS00_CHARACTER *character )

{
	MGS00_PLAYER *player ;

	player = ( MGS00_PLAYER * )character ;
	CAM_AttachInitMatrix( &player->attach1,
		&character->worldMatrix ) ;
	CAM_AttachResetBinding( &player->attach1 ) ;
	MGS00_PlayerBladeActionExit( character ) ;
}
