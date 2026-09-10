/* John's offence and the low-health branch: which recovery he picks as his
   health runs out, the sever reaction, and the scripted attack of action 32. */
#include "pc_runtime.h"
#include "John_commands.h"
#include "John_combat.h"
#include "John_link.h"
#include "John_damage_reactions.h"
#include "John_hit_reactions.h"
#include "John_reaction_effects.h"
#include "frame_feedback.h"
#include "frame_feedback_effects.h"
#include "frame_feedback_joint.h"
#include "stage_math.h"
#include "../../game/game.h"
#include "../../system/libeft/libeft.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"

#include <string.h>

#include <stdio.h>
#include <stdlib.h>
#include "John_effects.h"
#include <math.h>
#include <stddef.h>

static int john_low_health_recovery_ground( MGS00_JOHN *john ) ;
static int john_low_health_recovery_short( MGS00_JOHN *john ) ;
static int john_low_health_recovery_medium( MGS00_JOHN *john ) ;
static int john_low_health_recovery_long( MGS00_JOHN *john ) ;
static int john_low_health_recovery_final( MGS00_JOHN *john ) ;
static int john_low_health_recovery_motion_only( MGS00_JOHN *john ) ;

static MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const
john_low_health_cross_negative = {
	john_low_health_recovery_ground, 73, 0, { 0 }
} ;

static MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const
john_low_health_cross_positive = {
	john_low_health_recovery_ground, 74, 0, { 0 }
} ;

static MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const john_low_health_random[] = {
	{ john_low_health_recovery_short, 71, 70, { 0 } },
	{ john_low_health_recovery_short, 72, 63, { 0 } },
	{ john_low_health_recovery_short, 82, 63, { 0 } },
	{ john_low_health_recovery_medium, 55, 64, { 0 } },
	{ john_low_health_recovery_medium, 69, 99, { 0 } },
	{ john_low_health_recovery_medium, 87, 99, { 0 } },
	{ john_low_health_recovery_long, 94, 55, { 0 } },
	{ john_low_health_recovery_long, 96, 38, { 0 } },
	{ NULL, 0, 0, { 0 } }
} ;

static MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const john_low_health_special[] = {
	{ john_low_health_recovery_long, 94, 55, { 0 } },
	{ NULL, 0, 0, { 0 } }
} ;

static MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const john_low_health_fallback[] = {
	{ john_low_health_recovery_final, 68, 0, { 0 } },
	{ john_low_health_recovery_final, 95, 0, { 0 } },
	{ NULL, 0, 0, { 0 } }
} ;

typedef char john_low_health_descriptor_size_must_be_36[
	sizeof( MGS00_JOHN_LOW_HEALTH_DESCRIPTOR ) == 32 + sizeof( void * ) ? 1 : -1 ] ;

static FVECTOR const CharacterUpDirection = { 0.0F, 1.0F, 0.0F, 0.0F } ;

static float john_action_combat_dot( FVECTOR const *left,
	FVECTOR const *right )
{
	return left->vx * right->vx + left->vy * right->vy +
		left->vz * right->vz ;
}

static void john_action_combat_cross( FVECTOR *result,
	FVECTOR const *left, FVECTOR const *right )
{
	result->vx = left->vy * right->vz - left->vz * right->vy ;
	result->vy = left->vz * right->vx - left->vx * right->vz ;
	result->vz = left->vx * right->vy - left->vy * right->vx ;
	result->vw = 0.0F ;
}

static float john_action_combat_length_squared( FVECTOR const *vector )
{
	return vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
}

static float john_action_combat_abs( float value )
{
	return value < 0.0F ? -value : value ;
}

static void john_action_combat_normalize( FVECTOR *vector )
{
	float inverse ;

	inverse = 1.0F / MGS00_MathSqrtf(
		john_action_combat_length_squared( vector ) ) ;
	vector->vx *= inverse ;
	vector->vy *= inverse ;
	vector->vz *= inverse ;
	vector->vw *= inverse ;
}

static void john_action_combat_link_direction( MGS00_JOHN *john,
	MGS00_JOHN_LINK_TARGET *link )
{
	FX_OBJTAG	*tag ;
	FVECTOR		*target ;
	FVECTOR		direction ;
	float		lengthSquared ;

	link->direction = john->character.worldMatrix.row[ 2 ] ;
	if( MGS00_JohnLinkTargetIsActive( &john->linkTarget ) == 0 ) return ;
	tag = FX_ResolveTag( link->tag ) ;
	if( tag == NULL ) return ;
	target = tag->position ;
	direction.vx = target->vx - john->character.worldMatrix.m[ 3 ][ 0 ] ;
	direction.vy = target->vy - john->character.worldMatrix.m[ 3 ][ 1 ] ;
	direction.vz = target->vz - john->character.worldMatrix.m[ 3 ][ 2 ] ;
	direction.vw = 0.0F ;
	if( john_action_combat_abs( direction.vx ) < 1.0e-6F &&
		john_action_combat_abs( direction.vy ) < 1.0e-6F &&
		john_action_combat_abs( direction.vz ) < 1.0e-6F ) return ;
	lengthSquared = john_action_combat_length_squared( &direction ) ;
	if( !( 1.0e-12F < lengthSquared ) ) return ;
	john_action_combat_normalize( &direction ) ;
	link->direction = direction ;
}

static int john_action_combat_motion_ready( MGS00_JOHN *john )
{
	MGS00_MOTION *motion ;

	motion = john->character.motion ;
	if( motion == NULL ) return 1 ;
	return ( motion->channels->flags & MGS00_MOTION_CHANNEL_ENDING ) != 0 ;
}

static u_int john_action_combat_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float john_action_combat_random_unit( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( john_action_combat_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float john_action_combat_random_double_unit( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( john_action_combat_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_TWO ;
	return random.value - 2.0F ;
}

static void john_action_combat_transform( FVECTOR *destination,
	FMATRIX const *matrix, FVECTOR const *source )
{
	FVECTOR input ;

	input = *source ;
	source = &input ;
	destination->vx = matrix->m[ 0 ][ 0 ] * source->vx +
		matrix->m[ 1 ][ 0 ] * source->vy +
		matrix->m[ 2 ][ 0 ] * source->vz +
		matrix->m[ 3 ][ 0 ] * source->vw ;
	destination->vy = matrix->m[ 0 ][ 1 ] * source->vx +
		matrix->m[ 1 ][ 1 ] * source->vy +
		matrix->m[ 2 ][ 1 ] * source->vz +
		matrix->m[ 3 ][ 1 ] * source->vw ;
	destination->vz = matrix->m[ 0 ][ 2 ] * source->vx +
		matrix->m[ 1 ][ 2 ] * source->vy +
		matrix->m[ 2 ][ 2 ] * source->vz +
		matrix->m[ 3 ][ 2 ] * source->vw ;
	destination->vw = matrix->m[ 0 ][ 3 ] * source->vx +
		matrix->m[ 1 ][ 3 ] * source->vy +
		matrix->m[ 2 ][ 3 ] * source->vz +
		matrix->m[ 3 ][ 3 ] * source->vw ;
}

static void john_action_combat_transform_xyz( FVECTOR *destination,
	FMATRIX const *matrix, FVECTOR const *source )
{
	destination->vx = matrix->m[ 0 ][ 0 ] * source->vx +
		matrix->m[ 1 ][ 0 ] * source->vy +
		matrix->m[ 2 ][ 0 ] * source->vz ;
	destination->vy = matrix->m[ 0 ][ 1 ] * source->vx +
		matrix->m[ 1 ][ 1 ] * source->vy +
		matrix->m[ 2 ][ 1 ] * source->vz ;
	destination->vz = matrix->m[ 0 ][ 2 ] * source->vx +
		matrix->m[ 1 ][ 2 ] * source->vy +
		matrix->m[ 2 ][ 2 ] * source->vz ;
}

static float *john_action_combat_direction_w( MGS00_JOHN *john )
{
	return &john->recoveryState ;
}

static void john_action_combat_random_quaternion( FVECTOR *quaternion )
{
	quaternion->vx = john_action_combat_random_double_unit() - 1.0F ;
	quaternion->vy = john_action_combat_random_double_unit() - 1.0F ;
	quaternion->vz = john_action_combat_random_double_unit() - 1.0F ;
	quaternion->vw = john_action_combat_random_unit() *
		3.1415927F / 60.0F + 0.05235988F ;
	MGS00_QuatSetValue( quaternion, quaternion ) ;
}

int MGS00_JohnStartSeverReaction( MGS00_JOHN *john, FVECTOR const *start,
	FVECTOR const *end, FVECTOR const *direction )

{
	u_long handle ;

	if( john->tail.effectHandle[ 2 ] != 0 ) return 0 ;
	handle = MGS00_NewJohnSeverReaction( john->character.model,
		john->linkTarget.modelResourceId, start, end, direction, 75, 24.0F ) ;
	john->tail.effectHandle[ 2 ] = handle ;
	return handle != 0 ? 1 : -1 ;
}

MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *
MGS00_JohnSelectLowHealthRecovery(
	MGS00_JOHN *john, MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *table,
	u_int randomValue )

{
	int count ;

	( void )john ;
	count = 0 ;
	while( table[ count ].callback != NULL ){
		count++ ;
		if( count >= 128 ) return NULL ;
	}
	return &table[ randomValue % ( u_int )count ] ;
}

void MGS00_JohnSetLowHealthRecovery( MGS00_JOHN *john,
	MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *descriptor )

{
	john->effectState.state14 = 0 ;
	john->effectState.recovery = NULL ;
	john->effectState.phase = 0 ;
	john->effectState.timer = 0 ;
	john->effectState.state0c = 0 ;
	john->effectState.flags = 0 ;
	john->effectState.recovery = descriptor ;
}

void MGS00_JohnChooseLowHealthRecovery( MGS00_JOHN *john )

{
	MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *descriptor ;
	FVECTOR cross ;
	FVECTOR left ;
	FVECTOR right ;
	u_int randomValue ;

	descriptor = NULL ;
	if( ( john->rangeState.runtime.contactState.flags & 1U ) != 0 ){
		DBG_Printf( "dmgcnt:%d\n",
			john->rangeState.runtime.contactReactionCount ) ;
		if( ( john->damage.state & 0x10U ) != 0 &&
			john->rangeState.runtime.contactReactionCount >= 4 ){
			DBG_Printf( "-------- forced knockdown on 4th hit --------\n" ) ;
			randomValue = john_action_combat_random() ;
			descriptor = MGS00_JohnSelectLowHealthRecovery(
				john, john_low_health_special, randomValue ) ;
		}
		if( descriptor == NULL ){
			if( john->rangeState.runtime.contactReactionCount < 5 ){
				if( john_action_combat_random_unit() < 0.5F ){
					memcpy( &left,
						&john->rangeState.runtime.contactState.matrix.row[ 2 ],
						sizeof( left ) ) ;
					memcpy( &right,
						&john->rangeState.runtime.contactState.normalizedHitDirection,
						sizeof( right ) ) ;
					john_action_combat_cross( &cross, &left, &right ) ;
					descriptor = cross.vy > 0.0F ?
						&john_low_health_cross_positive :
						&john_low_health_cross_negative ;
				}else{
					randomValue = john_action_combat_random() ;
					descriptor = MGS00_JohnSelectLowHealthRecovery(
						john, john_low_health_random, randomValue ) ;
				}
			}else{
				randomValue = john_action_combat_random() ;
				descriptor = MGS00_JohnSelectLowHealthRecovery(
					john, john_low_health_fallback, randomValue ) ;
			}
		}
	}else{
		randomValue = john_action_combat_random() ;
		descriptor = MGS00_JohnSelectLowHealthRecovery(
			john, john_low_health_fallback, randomValue ) ;
	}

	john->character.flags |= MGS00_CHAR_AUX_COLLISION ;
	john->character.flags |= MGS00_CHAR_AUX_BLEND ;
	john->character.groundBlend = john->character.config->wallRadius * 0.5F ;
	john->character.groundTarget = john->character.config->wallRadius * 1.2F ;
	john->character.groundRate = 0.1F ;
	MGS00_JohnSetLowHealthRecovery( john, descriptor ) ;
}

static MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *
john_action_combat_recovery_descriptor( MGS00_JOHN *john )
{
	return john->effectState.recovery ;
}

int MGS00_JohnRunLowHealthCallback( MGS00_JOHN *john )

{
	MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *descriptor ;

	descriptor = john_action_combat_recovery_descriptor( john ) ;
	if( descriptor == NULL || descriptor->callback == NULL ) return 2 ;
	return descriptor->callback( john ) ;
}

static float john_action_combat_motion_ratio( MGS00_JOHN *john )
{
	if( john->character.motion == NULL ) return 1.0F ;
	return john->character.motion->channels->playTime /
		john->character.motion->channels->totalTime ;
}

static void john_action_combat_disable_collision_trio( MGS00_JOHN *john )
{
	john->character.collisionDamage.frame_flags |= COL_FRAME_DISABLED ;
	john->character.collisionBody.frame_flags |= COL_FRAME_DISABLED ;
	john->character.collisionSensor.frame_flags |= COL_FRAME_DISABLED ;
}

static void john_action_combat_hide_collision( MGS00_JOHN *john )
{
	MGS00_JohnDisableDamageCollision( john ) ;
	john->character.collisionBody.frame_flags |= COL_FRAME_DISABLED ;
	john->character.collisionSensor.frame_flags |= COL_FRAME_DISABLED ;
}

static void john_action_combat_play_recovery_window( MGS00_JOHN *john,
	int index )

{
	static float const windows[ 12 ][ 2 ] = {
		{ 0.0F, 200.0F }, { 0.0F, 240.0F }, { 695.0F, 785.0F },
		{ 80.0F, 405.0F }, { 460.0F, 680.0F }, { 0.0F, 420.0F },
		{ 0.0F, 195.0F }, { 0.0F, 410.0F }, { 0.0F, 185.0F },
		{ 0.0F, 150.0F }, { 135.0F, 225.0F }, { 140.0F, 200.0F }
	} ;
	float value ;
	float time ;
	float playTick ;

	if( ( u_int )index >= 12U ) return ;
	time = john->character.motion->channels->playTime ;
	playTick = john->character.motion->channels->playTick ;
	value = windows[ index ][ 0 ] ;
	if( 0.00056F < value && value <= time && time < value + playTick ){
		SD_Play3DObject( 0x06109fU,
			( void * )( size_t )john->character.daemonSlot, NULL,
			&john->character.worldMatrix.row[ 3 ], NULL ) ;
	}
	value = windows[ index ][ 1 ] ;
	if( 0.00056F < value && value <= time && time < value + playTick ){
		SD_Play3DObject( 0x161099U,
			( void * )( size_t )john->character.daemonSlot, NULL,
			&john->character.worldMatrix.row[ 3 ], NULL ) ;
	}
}

static void john_action_combat_start_recovery( MGS00_JOHN *john )

{
	MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *descriptor ;

	descriptor = john_action_combat_recovery_descriptor( john ) ;
	john->character.groundEnabled = 1 ;
	COL_SetHitPriority( 0.5F, &john->character.collisionDamage, 102 ) ;
	COL_SetHitPriority( 0.5F, &john->character.collisionSensor, 102 ) ;
	COL_SetHitPriority( 0.5F, &john->character.collisionBody, 102 ) ;
	MGS00_CharacterConfigureMotion( &john->character,
		descriptor->motionNo, 1, 30, 0, 0, -1 ) ;
	john->character.wallRadius = 30.0F ;
	john->character.flags |= MGS00_CHAR_RADIUS_LOCK ;
}

static int john_low_health_recovery_ground( MGS00_JOHN *john )

{
	MGS00_JOHN_DAMAGE *damage ;
	MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *descriptor ;
	float ratio ;
	int phase ;

	phase = ( int )john->effectState.phase ;
	descriptor = john_action_combat_recovery_descriptor( john ) ;
	if( phase == 0 ){
		john_action_combat_start_recovery( john ) ;
		damage = &john->damage ;
		damage->base.state.hitSuppressionTime = 10000 ;
		damage->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
		john->effectState.phase++ ;
		return 0 ;
	}
	if( phase == 1 ){
		ratio = john_action_combat_motion_ratio( john ) ;
		if( 0.7F < ratio ) MGS00_CharacterUpdateGroundModel( &john->character ) ;
		if( descriptor->motionNo == 73 ) john_action_combat_play_recovery_window( john, 0 ) ;
		else if( descriptor->motionNo == 74 ) john_action_combat_play_recovery_window( john, 1 ) ;
		ratio = john_action_combat_motion_ratio( john ) ;
		if( 0.5F < ratio ) john->character.applyMotionRoot = 0 ;
		if( !( 0.7F < ratio ) ) return 0 ;
		if( ( john->effectState.flags & 1U ) == 0 ){
			john->effectState.flags |= 1U ;
			john_action_combat_disable_collision_trio( john ) ;
			damage = &john->damage ;
			damage->base.state.hitSuppressionTime = 0 ;
			damage->base.state.flags &= ~MGS00_DAMAGE_HIT_SUPPRESSED ;
		}
		if( john->character.motion == NULL ||
			( john->character.motion->channels->flags & MGS00_MOTION_CHANNEL_ENDING ) != 0 ){
			if( john->character.motion != NULL )
				john->character.motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
			john_action_combat_disable_collision_trio( john ) ;
			john->effectState.phase++ ;
		}
		return 0 ;
	}
	if( phase == 2 ){
		MGS00_CharacterUpdateGroundModel( &john->character ) ;
		john->effectState.timer += 5U ;
		if( john->effectState.timer < 30U ||
			john->effectState.timer >= 35U ) return 0 ;
		damage = &john->damage ;
		return damage->base.state.current > 0 ? 4 : 1 ;
	}
	return 0 ;
}

static int john_low_health_recovery_short( MGS00_JOHN *john )

{
	MGS00_JOHN_DAMAGE *damage ;
	MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *descriptor ;
	float ratio ;
	int phase ;

	phase = ( int )john->effectState.phase ;
	descriptor = john_action_combat_recovery_descriptor( john ) ;
	if( phase == 0 ){
		john_action_combat_start_recovery( john ) ;
		john->effectState.phase++ ;
		return 0 ;
	}
	if( phase != 1 ) return 0 ;
	if( descriptor->motionNo == 71 ) john_action_combat_play_recovery_window( john, 2 ) ;
	else if( descriptor->motionNo == 72 ) john_action_combat_play_recovery_window( john, 3 ) ;
	else if( descriptor->motionNo == 82 ) john_action_combat_play_recovery_window( john, 4 ) ;
	ratio = john_action_combat_motion_ratio( john ) ;
	if( ( float )descriptor->threshold / 100.0F < ratio )
		MGS00_CharacterUpdateGroundModel( &john->character ) ;
	if( john->character.motion != NULL &&
		( john->character.motion->channels->flags & MGS00_MOTION_CHANNEL_ENDING ) == 0 ) return 0 ;
	if( john->character.motion != NULL )
		john->character.motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
	john_action_combat_disable_collision_trio( john ) ;
	damage = &john->damage ;
	return damage->base.state.current > 0 ? 4 : 1 ;
}

static int john_low_health_recovery_medium( MGS00_JOHN *john )

{
	MGS00_JOHN_DAMAGE *damage ;
	MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *descriptor ;
	float ratio ;
	int phase ;

	phase = ( int )john->effectState.phase ;
	descriptor = john_action_combat_recovery_descriptor( john ) ;
	if( phase == 0 ){
		john_action_combat_start_recovery( john ) ;
		john->effectState.phase++ ;
		return 0 ;
	}
	if( phase != 1 ) return 0 ;
	if( descriptor->motionNo == 55 ) john_action_combat_play_recovery_window( john, 5 ) ;
	else if( descriptor->motionNo == 69 ) john_action_combat_play_recovery_window( john, 6 ) ;
	else if( descriptor->motionNo == 87 ) john_action_combat_play_recovery_window( john, 7 ) ;
	ratio = john_action_combat_motion_ratio( john ) ;
	if( 0.5F < ratio ) MGS00_CharacterUpdateGroundModel( &john->character ) ;
	ratio = john_action_combat_motion_ratio( john ) ;
	if( ( float )descriptor->threshold / 100.0F < ratio )
		john->character.applyMotionRoot = 0 ;
	if( john->character.motion != NULL &&
		( john->character.motion->channels->flags & MGS00_MOTION_CHANNEL_ENDING ) == 0 ) return 0 ;
	if( john->character.motion != NULL )
		john->character.motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
	john_action_combat_disable_collision_trio( john ) ;
	damage = &john->damage ;
	return damage->base.state.current > 0 ? 3 : 1 ;
}

static int john_low_health_recovery_long( MGS00_JOHN *john )

{
	MGS00_JOHN_DAMAGE *damage ;
	MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *descriptor ;
	float ratio ;
	int phase ;

	phase = ( int )john->effectState.phase ;
	descriptor = john_action_combat_recovery_descriptor( john ) ;
	if( phase == 0 ){
		john_action_combat_start_recovery( john ) ;
		john->effectState.phase++ ;
		return 0 ;
	}
	if( phase != 1 ) return 0 ;
	if( descriptor->motionNo == 94 ) john_action_combat_play_recovery_window( john, 8 ) ;
	else if( descriptor->motionNo == 96 ) john_action_combat_play_recovery_window( john, 9 ) ;
	else return 0 ;
	ratio = john_action_combat_motion_ratio( john ) ;
	if( ( float )descriptor->threshold / 100.0F < ratio )
		MGS00_CharacterUpdateGroundModel( &john->character ) ;
	if( john->character.motion != NULL &&
		( john->character.motion->channels->flags & MGS00_MOTION_CHANNEL_ENDING ) == 0 ) return 0 ;
	if( john->character.motion != NULL )
		john->character.motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
	john_action_combat_disable_collision_trio( john ) ;
	damage = &john->damage ;
	return damage->base.state.current > 0 ? 3 : 1 ;
}

static int john_low_health_recovery_final( MGS00_JOHN *john )

{
	MGS00_JOHN_DAMAGE *damage ;
	MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *descriptor ;
	int phase ;

	phase = ( int )john->effectState.phase ;
	descriptor = john_action_combat_recovery_descriptor( john ) ;
	if( phase == 0 ){
		john_action_combat_start_recovery( john ) ;
		john->effectState.phase++ ;
		return 0 ;
	}
	if( phase != 1 ) return 0 ;
	if( descriptor->motionNo == 68 ) john_action_combat_play_recovery_window( john, 10 ) ;
	else if( descriptor->motionNo == 95 ) john_action_combat_play_recovery_window( john, 11 ) ;
	else return 0 ;
	MGS00_CharacterUpdateGroundModel( &john->character ) ;
	if( john->character.motion != NULL &&
		( john->character.motion->channels->flags & MGS00_MOTION_CHANNEL_ENDING ) == 0 ) return 0 ;
	if( john->character.motion != NULL )
		john->character.motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
	john_action_combat_disable_collision_trio( john ) ;
	damage = &john->damage ;
	return damage->base.state.current > 0 ? 4 : 1 ;
}

static int john_low_health_recovery_motion_only( MGS00_JOHN *john )

{
	MGS00_JOHN_DAMAGE *damage ;
	MGS00_JOHN_LOW_HEALTH_DESCRIPTOR const *descriptor ;
	int phase ;

	phase = ( int )john->effectState.phase ;
	if( phase == 0 ){
		COL_SetHitPriority( 0.5F,
			&john->character.collisionDamage, 102 ) ;
		COL_SetHitPriority( 0.5F,
			&john->character.collisionSensor, 102 ) ;
		COL_SetHitPriority( 0.5F,
			&john->character.collisionBody, 102 ) ;
		descriptor = john_action_combat_recovery_descriptor( john ) ;
		MGS00_CharacterConfigureMotion( &john->character,
			descriptor->motionNo, 1, 30, 0, 0, -1 ) ;
		john->effectState.phase++ ;
		return 0 ;
	}
	if( phase != 1 ) return 0 ;
	if( john->character.motion != NULL &&
		( john->character.motion->channels->flags & MGS00_MOTION_CHANNEL_ENDING ) == 0 ) return 0 ;
	if( john->character.motion != NULL )
		john->character.motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
	damage = &john->damage ;
	return damage->base.state.current > 0 ? 2 : 1 ;
}

static void john_action_combat_build_low_recovery( MGS00_JOHN *john,
	int count, float distance, float height, int maximum,
	float rotationAngle, int useContactHeight )
{
	FMATRIX basis, rotation ;
	FVECTOR direction, side, up, rotated ;
	float length ;
	float directionW ;

	if( john->character.model == NULL ) return ;
	if( count > 10 ) count = 10 ;
	direction.vx = john->character.position.vx -
		john->rangeState.runtime.contactState.matrix.m[ 3 ][ 0 ] ;
	if( useContactHeight != 0 ){
		direction.vy = john->character.position.vy -
			john->rangeState.runtime.contactState.matrix.m[ 3 ][ 1 ] ;
	}else{
		direction.vy = -john->character.position.vy ;
	}
	direction.vz = john->character.position.vz -
		john->rangeState.runtime.contactState.matrix.m[ 3 ][ 2 ] ;
	direction.vw = john->character.position.vw -
		john->rangeState.runtime.contactState.matrix.m[ 3 ][ 3 ] ;
	if( john_action_combat_abs( direction.vx ) < 1.0e-6F &&
		john_action_combat_abs( direction.vy ) < 1.0e-6F &&
		john_action_combat_abs( direction.vz ) < 1.0e-6F ) return ;
	length = john_action_combat_length_squared( &direction ) ;
	if( 1.0e-12F < length ){
		length = 1.0F / MGS00_MathSqrtf( length ) ;
		direction.vx *= length ; direction.vy *= length ;
		direction.vz *= length ; direction.vw *= length ;
	}
	memset( &basis, 0, sizeof( basis ) ) ;
	up.vx = 0.0F ; up.vy = 1.0F ; up.vz = 0.0F ; up.vw = 0.0F ;
	john_action_combat_cross( &side, &up, &direction ) ;
	john_action_combat_cross( &up, &direction, &side ) ;
	length = 1.0F / MGS00_MathSqrtf( john_action_combat_length_squared( &side ) ) ;
	side.vx *= length ; side.vy *= length ; side.vz *= length ;
	length = 1.0F / MGS00_MathSqrtf( john_action_combat_length_squared( &up ) ) ;
	up.vx *= length ; up.vy *= length ; up.vz *= length ;
	basis.row[ 0 ] = side ; basis.row[ 1 ] = up ;
	basis.row[ 2 ] = direction ; basis.m[ 3 ][ 3 ] = 1.0F ;
	GTE_MakeRotateAxis( &rotation, &basis.row[ 0 ],
		rotationAngle ) ;
	john_action_combat_transform( &rotated, &rotation, &direction ) ;
	directionW = john->recoveryState ;
	MGS00_SetJohnHeavyRecoveryTarget( distance, height,
		1000.0F, 200.0F, 300.0F, 1.1F,
		&directionW, count,
		&john->character.model->worldMats[ 4 ].row[ 3 ],
		&rotated, 150, maximum ) ;
	john->recoveryState = directionW ;
}

void MGS00_JohnBuildLowHealthRecoveryA( MGS00_JOHN *john, int count )
{
	john_action_combat_build_low_recovery( john, count,
		70.0F, 2000.0F, 150, 1.0471976F, 0 ) ;
}

void MGS00_JohnBuildLowHealthRecoveryB( MGS00_JOHN *john, int count )

{
	john_action_combat_build_low_recovery( john, count,
		80.0F, 3000.0F, 200, 0.95993108F, 1 ) ;
}

void MGS00_JohnPlayLowHealthStart( MGS00_JOHN *john,
	u_int randomValue )

{
	u_int soundId ;

	soundId = ( randomValue & 1U ) != 0 ? 4206U : 4205U ;
	SD_Play3DObject( soundId,
		( void * )( size_t )john->character.daemonSlot, NULL,
		&john->character.worldMatrix.row[ 3 ], NULL ) ;
}

int MGS00_CharacterFaceDirection( float rate,
	MGS00_CHARACTER *character, FVECTOR const *direction )

{
	FVECTOR const	*up ;
	FMATRIX		basis ;
	FVECTOR		position ;
	FVECTOR		currentQuat ;
	FVECTOR		targetQuat ;
	FVECTOR		forward ;
	float		dot ;

	up = &CharacterUpDirection ;
	dot = john_action_combat_dot( direction, up ) ;
	if( dot < 0.0F ) dot = -dot ;
	if( dot > 0.866F ) return -1 ;

	memset( &basis, 0, sizeof( basis ) ) ;
	basis.m[ 0 ][ 0 ] = 1.0F ;
	basis.m[ 1 ][ 1 ] = 1.0F ;
	basis.m[ 2 ][ 2 ] = 1.0F ;
	basis.m[ 3 ][ 3 ] = 1.0F ;
	basis.m[ 2 ][ 0 ] = direction->vx ;
	basis.m[ 2 ][ 1 ] = direction->vy ;
	basis.m[ 2 ][ 2 ] = direction->vz ;
	john_action_combat_cross( &basis.row[ 0 ], up,
		&basis.row[ 2 ] ) ;
	john_action_combat_cross( &forward,
		&basis.row[ 0 ], up ) ;
	if( basis.m[ 0 ][ 0 ] != 0.0F || basis.m[ 0 ][ 1 ] != 0.0F ||
		basis.m[ 0 ][ 2 ] != 0.0F ){
		john_action_combat_normalize( &basis.row[ 0 ] ) ;
		john_action_combat_normalize( &forward ) ;
		basis.row[ 1 ] = *up ;
		basis.row[ 2 ] = forward ;
	}else{
		basis.m[ 0 ][ 0 ] = 1.0F ;
		basis.m[ 0 ][ 1 ] = 0.0F ;
		basis.m[ 0 ][ 2 ] = 0.0F ;
		basis.m[ 1 ][ 0 ] = 0.0F ;
		basis.m[ 1 ][ 1 ] = 1.0F ;
		basis.m[ 1 ][ 2 ] = 0.0F ;
	}

	position = character->worldMatrix.row[ 3 ] ;
	MT_MatrixToQuat( &currentQuat, &character->worldMatrix ) ;
	MT_MatrixToQuat( &targetQuat, &basis ) ;
	MT_QuatSlerp( rate, &targetQuat, &currentQuat, &targetQuat ) ;
	MT_QuatNormalize( &targetQuat, &targetQuat ) ;
	MT_QuatToMatrix( &character->worldMatrix, &targetQuat ) ;
	character->worldMatrix.row[ 3 ] = position ;
	dot = john_action_combat_dot(
		&character->worldMatrix.row[ 2 ],
		&basis.row[ 2 ] ) ;
	return dot == 0.9961F ;
}

void MGS00_JohnAction21Act( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_LINK_TARGET	*link ;

	if( john->character.actionTime == 0 ){
		COL_SetHitPriority( 0.8F,
			&john->character.collisionDamage, 101 ) ;
		COL_SetHitPriority( 0.8F,
			&john->character.collisionSensor, 101 ) ;
		COL_SetHitPriority( 0.8F,
			&john->character.collisionBody, 101 ) ;
		john->character.velocity.vx = 0.0F ;
		john->character.velocity.vy = 0.0F ;
		john->character.velocity.vz = 0.0F ;
		john->character.velocity.vw = 1.0F ;
		john->character.targetVelocity = john->character.velocity ;
		MGS00_CharacterConfigureMotion( &john->character,
			john->jointMap[ 7 ], 0, 30, 0, 0, -1 ) ;
		DBG_Printf( "guard act first frame (%d) (%d)\n",
			john->debugId, ACT_TimerFrameCount ) ;
	}
	if( ( john->stateMachine.signals & 0x40 ) == 0 ){
		MGS00_StateMachineDecide( &john->stateMachine ) ;
		return ;
	}
	if( ( u_int )time % 1500U == 0 ){
		john->rangeState.runtime.historyCursor = 0 ;
		memset( john->rangeState.runtime.historyVariantIds, 0,
			sizeof( john->rangeState.runtime.historyVariantIds ) ) ;
		memset( john->rangeState.runtime.historyCollisionHandles, 0,
			sizeof( john->rangeState.runtime.historyCollisionHandles ) ) ;
		memset( john->rangeState.runtime.historyAttackAttributes, 0,
			sizeof( john->rangeState.runtime.historyAttackAttributes ) ) ;
		memset( john->rangeState.runtime.historyAttackSubAttributes, 0,
			sizeof( john->rangeState.runtime.historyAttackSubAttributes ) ) ;
	}
	if( john->character.grounded != 0 ){
		john->character.rigGroundAdjust = 60.0F ;
	}
	link = &john->linkTarget ;
	john_action_combat_link_direction( john, link ) ;
	MGS00_CharacterFaceDirection( 0.05F,
		&john->character, &link->direction ) ;
}

void MGS00_JohnAction25Act( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_JOHN_LINK_TARGET	*link ;
	MGS00_JOHN_DAMAGE	*status ;

	( void )time ;
	if( john->character.actionTime == 0 ){
		MGS00_CharacterConfigureMotion( &john->character,
			79, 0, 30, 0, 0, -1 ) ;
		john->character.velocity.vx = 0.0F ;
		john->character.velocity.vy = 0.0F ;
		john->character.velocity.vz = 0.0F ;
		john->character.velocity.vw = 1.0F ;
		john->character.targetVelocity = john->character.velocity ;
		COL_SetHitPriority( 0.8F,
			&john->character.collisionDamage, 101 ) ;
		COL_SetHitPriority( 0.8F,
			&john->character.collisionSensor, 101 ) ;
		COL_SetHitPriority( 0.8F,
			&john->character.collisionBody, 101 ) ;
	}
	if( john->character.actionState.phases[ 0 ] != 0 ) return ;
	status = &john->damage ;
	status->base.state.hitSuppressionTime = 10 ;
	status->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
	john->character.applyMotionRoot = 0 ;
	link = &john->linkTarget ;
	john_action_combat_link_direction( john, link ) ;
	MGS00_CharacterFaceDirection( 0.1F,
		&john->character, &link->direction ) ;
	if( john_action_combat_motion_ready( john ) != 0 ){
		john->frameLimit = ( int )( john_action_combat_random() % 400U ) +
			300 ;
		if( john->character.motion != NULL ){
			john->character.motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
		}
		MGS00_StateMachineDecide( &john->stateMachine ) ;
	}
}

int MGS00_JohnPrepareDismemberment( MGS00_JOHN *john )

{
	AN_MODEL		*model ;
	FVECTOR		velocity[ 2 ] ;
	FVECTOR		rotation[ 2 ] ;
	float		lengthSquared ;
	u_char		fade ;
	u_long		handle ;

	model = john->character.model ;
	if( model != NULL ) model->createFlags |= DG_EVMOBJ_INVISIBLE ;
	velocity[ 0 ].vx = john_action_combat_random_unit() * 0.5F + 0.8F ;
	if( john->playerFacingDot < 0.0F )
		velocity[ 0 ].vx = -velocity[ 0 ].vx ;
	velocity[ 0 ].vy = john_action_combat_random_unit() ;
	velocity[ 0 ].vz = john_action_combat_random_unit() + 0.7F ;
	velocity[ 0 ].vw = 0.0F ;
	lengthSquared = john_action_combat_length_squared( &velocity[ 0 ] ) ;
	if( 1.0e-12F < lengthSquared ){
		float inverse ;

		inverse = 1.0F / MGS00_MathSqrtf( lengthSquared ) ;
		velocity[ 0 ].vx *= inverse ;
		velocity[ 0 ].vy *= inverse ;
		velocity[ 0 ].vz *= inverse ;
		velocity[ 0 ].vw *= inverse ;
	}
	lengthSquared = john_action_combat_random_unit() * 50.0F + 100.0F ;
	velocity[ 0 ].vx *= lengthSquared ;
	velocity[ 0 ].vy *= lengthSquared ;
	velocity[ 0 ].vz *= lengthSquared ;
	velocity[ 0 ].vw *= lengthSquared ;
	velocity[ 1 ] = velocity[ 0 ] ;
	velocity[ 1 ].vx = -velocity[ 1 ].vx ;
	john_action_combat_transform( &velocity[ 0 ], MGS00_PlayerMatrix,
		&velocity[ 0 ] ) ;
	john_action_combat_transform( &velocity[ 1 ], MGS00_PlayerMatrix,
		&velocity[ 1 ] ) ;
	john_action_combat_random_quaternion( &rotation[ 0 ] ) ;
	john_action_combat_random_quaternion( &rotation[ 1 ] ) ;
	fade = model->fade ;
	handle = MGS00_FrameFeedbackTestPair( 0, model,
		john->damage.state & 4U ? 1U : 0U, velocity, rotation ) ;
	if( handle == 0 ){
		model->fade = fade ;
		model->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
		return 0 ;
	}
	john->tail.swordVisible0 = ( u_int )-1 ;
	john->tail.swordVisible1 = ( u_int )-1 ;
	return 1 ;
}

static void john_action_combat_begin_recovery( MGS00_JOHN *john )
{
	MGS00_JOHN_MODEL_EFFECT *effect ;

	effect = &john->modelEffect ;
	if( MGS00_PlayerWork->combat.form == 1 ){
		MGS00_JohnPlayLowHealthStart( john, john_action_combat_random() ) ;
		john->character.secondaryActionState.phases[ 3 ] = 1 ;
		john->character.secondaryActionState.timers[ 3 ] = 0 ;
	}else{
		MGS00_JohnPlayFallSound( john, john_action_combat_random() ) ;
	}
	memset( &john->character.velocity, 0,
		sizeof( john->character.velocity ) ) ;
	memset( &john->character.targetVelocity, 0,
		sizeof( john->character.targetVelocity ) ) ;
	john->linkTarget.commands = MGS00_JohnCommands ;
	john->character.collisionDamage.ignoredAttackAttributes =
		( int )MGS00_JohnCommandMask( MGS00_JohnCommands ) ;
	( void )effect ;
}

static void john_action_combat_mark_dead( MGS00_JOHN *john )
{
	MGS00_JOHN_DAMAGE *damage ;

	damage = &john->damage ;
	MGS00_JohnDisableDamageCollision( john ) ;
	john->character.collisionDamage.frame_flags |= COL_FRAME_DISABLED ;
	john->character.collisionDamage.frame_flags |= MGS00_COL_FRAME_TARGET_RETIRED ;
	FX_ObjTagDispatch( john->rangeState.runtime.effectTag, 2,
		&john->character.fxTag,
		&john->character.collisionDamage,
		&john->rangeState.runtime.contactState.hitDirection, NULL ) ;
	damage->base.state.hitSuppressionTime = 1000000 ;
	damage->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
}

static void john_action_combat_finish_low_health( MGS00_JOHN *john )
{
	MGS00_JOHN_DAMAGE *damage ;
	int result ;

	if( john->character.secondaryActionState.phases[ 3 ] == 1 ){
		john->character.secondaryActionState.phases[ 3 ] = 2 ;
		john->character.secondaryActionState.timers[ 3 ] = 40 ;
	}else if( john->character.secondaryActionState.phases[ 3 ] == 2 ){
		john->character.secondaryActionState.timers[ 3 ] -= 5 ;
		if( john->character.secondaryActionState.timers[ 3 ] <= 0 ){
			SD_Play3DObject( 0x0e10e6U,
				( void * )( size_t )john->character.daemonSlot, NULL,
				&john->character.worldMatrix.row[ 3 ], NULL ) ;
			john->character.secondaryActionState.phases[ 3 ] = 3 ;
			john->character.secondaryActionState.timers[ 3 ] = 0 ;
		}
	}
	if( john->character.actionState.phases[ 0 ] != 0 ) return ;
	result = MGS00_JohnRunLowHealthCallback( john ) ;
	damage = &john->damage ;
	if( result == 1 ){
		DBG_Printf( "damage -> death handling : %d : (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
		damage->base.state.flags = ( damage->base.state.flags & ~0x38U ) | 8U ;
		MGS00_StateMachineRequestImmediate( &john->stateMachine, MGS00_JOHN_STATE_DEATH, MGS00_JOHN_ACTION_DEATH, 1 ) ;
	}else if( result == 2 ){
		DBG_Printf( "damage -> normal handling : %d : (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
		MGS00_StateMachineDecide( &john->stateMachine ) ;
	}else if( result == 3 ){
		DBG_Printf( "damage -> face-up knockdown : %d (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
		damage->base.state.flags = ( damage->base.state.flags & 0x8fffffffU ) |
			0x10000000U ;
		MGS00_StateMachineDecide( &john->stateMachine ) ;
	}else if( result == 4 ){
		DBG_Printf( "damage -> face-down knockdown : %d (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
		damage->base.state.flags = ( damage->base.state.flags & 0x8fffffffU ) |
			0x20000000U ;
		MGS00_StateMachineDecide( &john->stateMachine ) ;
	}
}

int MGS00_JohnTryCombatSeverReaction( float probability,
	MGS00_JOHN *john )

{
	FVECTOR start ;
	FVECTOR end ;
	FVECTOR direction ;
	FVECTOR local ;
	FVECTOR *position ;
	FMATRIX inversePlayer ;
	u_int jointId ;

	if( ( john->character.model->createFlags & DG_EVMOBJ_INVISIBLE ) != 0 ) return 0 ;
	if( probability < john_action_combat_random_unit() ) return 0 ;
	if( GM_CheckAtrociousFlag( 0x20 ) == 0 ) return 0 ;
	position = &john->character.worldMatrix.row[ 3 ] ;
	direction = john->rangeState.runtime.contactState.hitDirection ;
	start = direction ;
	start.vx *= -1000.0F ; start.vy *= -1000.0F ; start.vz *= -1000.0F ;
	start.vw *= -1000.0F ;
	start.vx += position->vx ; start.vy += position->vy ;
	start.vz += position->vz ; start.vw += position->vw ;
	end = direction ;
	end.vx *= 1000.0F ; end.vy *= 1000.0F ; end.vz *= 1000.0F ;
	end.vw *= 1000.0F ;
	end.vx += position->vx ; end.vy += position->vy ;
	end.vz += position->vz ; end.vw += position->vw ;
	end.vy += 100.0F ;
	MT_InversMatrix( &inversePlayer, MGS00_PlayerMatrix ) ;
	local = inversePlayer.row[ 0 ] ;
	john_action_combat_transform_xyz( &local, &inversePlayer, &direction ) ;
	local.vz = 0.0F ;
	direction = MGS00_PlayerMatrix->row[ 0 ] ;
	john_action_combat_transform_xyz( &direction, MGS00_PlayerMatrix, &local ) ;
	if( john_action_combat_abs( direction.vx ) < 1.0e-6F &&
		john_action_combat_abs( direction.vy ) < 1.0e-6F &&
		john_action_combat_abs( direction.vz ) < 1.0e-6F ){
		DBG_Printf( "sever direction degenerate, randomising\n" ) ;
		direction.vx = john_action_combat_random_double_unit() - 1.0F ;
		direction.vy = john_action_combat_random_unit() + 0.01F ;
		direction.vz = john_action_combat_random_double_unit() - 1.0F ;
		direction.vw = 1.0F ;
	}
	jointId = STR_Strcode( ( u_char const * )"MESH_waistU" ) ;
	AN_DisableJoint( john->character.model, jointId ) ;
	if( MGS00_JohnStartSeverReaction( john, &start, &end, &direction ) < 0 ){
		AN_EnableJoint( john->character.model, jointId ) ;
		return 0 ;
	}
	MGS00_NewJointBurst( 80.0F, position, &direction, 1 ) ;
	SD_Play3DObject( 0x100cU,
		( void * )( size_t )john->character.daemonSlot, NULL,
		( FVECTOR * )position, NULL ) ;
	if( john->damage.base.state.current > 0 ){
		FX_ObjTagDispatch( john->rangeState.runtime.effectTag, 2,
			&john->character.fxTag,
			&john->character.collisionDamage,
			&john->rangeState.runtime.contactState.hitDirection, NULL ) ;
	}
	MGS00_JohnApplyDamage( &john->damage, -1,
		john->rangeState.runtime.sourceGroupId ) ;
	MGS00_JohnUpdateDamageFade( john ) ;
	john_action_combat_hide_collision( john ) ;
	john->character.collisionDamage.frame_flags =
		( john->character.collisionDamage.frame_flags & ~COL_FRAME_DISABLED ) | MGS00_COL_FRAME_TARGET_RETIRED ;
	john->damage.base.state.flags =
		( john->damage.base.state.flags & ~0x38U ) | 0x30U ;
	return 1 ;
}

void MGS00_JohnActionLowHealth( MGS00_JOHN *john, int time )

{
	MGS00_JOHN_DAMAGE *damage ;
	MGS00_JOHN_MODEL_EFFECT *effect ;
	FVECTOR direction ;
	FVECTOR quaternion ;
	int attachmentIndex ;
	int attachmentAttempted ;
	u_char fade ;
	u_int oldFlags ;
	int count ;

	( void )time ;
	damage = &john->damage ;
	effect = &john->modelEffect ;
	if( john->character.actionTime != 0 ){
		john_action_combat_finish_low_health( john ) ;
		return ;
	}
	john_action_combat_begin_recovery( john ) ;
	if( effect->attachmentCount < ( int )effect->attachmentLimit - 1 ){
		MGS00_JohnApplyDamage( &john->damage,
			( int )john->rangeState.runtime.damage,
			john->rangeState.runtime.sourceGroupId ) ;
	}else{
		DBG_Printf( "-------- everything already severed, going to death --------\n" ) ;
		MGS00_JohnApplyDamage( &john->damage, -1,
			john->rangeState.runtime.sourceGroupId ) ;
	}
	MGS00_JohnUpdateDamageFade( john ) ;
	if( damage->base.state.current < 1 ) john_action_combat_mark_dead( john ) ;
	direction = john->rangeState.runtime.contactState.normalizedHitDirection ;
	MGS00_SpawnJohnReactionJointEffects( 0.005F,
		john_action_combat_direction_w( john ), john->character.model,
		&direction,
		8, 4 ) ;
	count = ( int )john->rangeState.runtime.contactReactionCount ;
	if( count < 3 ) MGS00_JohnBuildLowHealthRecoveryA( john,
		( count & ~3 ) + 1 ) ;
	else MGS00_JohnBuildLowHealthRecoveryB( john,
		( count & ~3 ) + 1 ) ;
	count = effect->attachmentCount < 0 ? 0 : effect->attachmentCount ;
	if( john_action_combat_abs(
			john->rangeState.runtime.contactState.hitDirection.component[ 0 ] ) < 1.0e-6F &&
		john_action_combat_abs(
			john->rangeState.runtime.contactState.hitDirection.component[ 1 ] ) < 1.0e-6F &&
		john_action_combat_abs(
			john->rangeState.runtime.contactState.hitDirection.component[ 2 ] ) < 1.0e-6F ){
		direction = john->character.worldMatrix.row[ 2 ] ;
	}else{
		direction = john->rangeState.runtime.contactState.hitDirection ;
		john_action_combat_normalize( &direction ) ;
		{
			float scale = john_action_combat_random_unit() * 50.0F + 125.0F ;
			direction.vx *= scale ; direction.vy *= scale ;
			direction.vz *= scale ; direction.vw *= scale ;
		}
	}
	DBG_Printf( "@@@@@@@@@@ dmgcnt:%d (%d)\n", count,
		ACT_TimerFrameCount ) ;
	DBG_Printf( "@@@@@@@@@@ EH_aPiecesDat:0x%04x\n",
		effect->messageMask[ count ] ) ;
	oldFlags = effect->attachmentFlags ;
	attachmentAttempted = 0 ;
	if( count < 8 ) for( attachmentIndex = 0 ; attachmentIndex < 9 ;
		attachmentIndex++ ){
		if( ( effect->messageMask[ count ] &
			( 1U << attachmentIndex ) ) == 0 ) continue ;
		attachmentAttempted = 1 ;
		john_action_combat_random_quaternion( &quaternion ) ;
		fade = john->character.model->fade ;
		john->character.model->fade = 0xfeU ;
		if( john->character.model->fade < fade )
			john->character.model->fade = fade ;
		MGS00_FrameFeedbackTestAttach( attachmentIndex,
			john->character.model, 1, &direction, &quaternion,
			&effect->attachmentFlags ) ;
		john->character.model->fade = fade ;
	}
	if( attachmentAttempted ){
		effect->attachmentCount++ ;
		if( ( oldFlags & 2U ) == 0 &&
			( effect->attachmentFlags & 2U ) != 0 )
			john->tail.swordVisible1 = ( u_int )-1 ;
		if( ( oldFlags & 4U ) == 0 &&
			( effect->attachmentFlags & 4U ) != 0 )
			john->tail.swordVisible0 = ( u_int )-1 ;
		if( ( effect->attachmentFlags & 0x180U ) == 0x180U &&
			damage->base.state.current > 0 ){
			DBG_Printf( "whole body already gone, killing\n" ) ;
			MGS00_JohnApplyDamage( &john->damage, -1,
				john->rangeState.runtime.sourceGroupId ) ;
			if( john->character.model != NULL )
				john->character.model->createFlags |= DG_EVMOBJ_INVISIBLE ;
		}else if( ( effect->attachmentFlags & 0x60U ) != 0 &&
			damage->base.state.current > 0 ){
			DBG_Printf( "both legs already gone, killing\n" ) ;
			MGS00_JohnApplyDamage( &john->damage, -1,
				john->rangeState.runtime.sourceGroupId ) ;
		}
	}
	MGS00_JohnChooseLowHealthRecovery( john ) ;
	john_action_combat_finish_low_health( john ) ;
}

static void john_action_combat_emit_blood_decal( FVECTOR const *position,
	FVECTOR const *velocity )
{
	FVECTOR line[ 2 ] ;
	FVECTOR hit ;
	FVECTOR ray ;
	COL_POLY *polygon ;
	u_int textureId ;

	MGS00_RandomRotateVector( 1.5707964F, &ray, velocity ) ;
	line[ 0 ] = *position ;
	line[ 1 ].vx = position->vx + ray.vx ;
	line[ 1 ].vy = position->vy + ray.vy ;
	line[ 1 ].vz = position->vz + ray.vz ;
	line[ 1 ].vw = position->vw + ray.vw ;
	polygon = COL_LineCheck( line, &hit, 0 ) ;
	if( polygon == NULL ) return ;
	textureId = STR_Strcode( ( u_char const * )"blood_03_alp" ) ;
	MGS00_NewBloodDecal( 500.0F, &hit, ( FVECTOR * )velocity,
		polygon, 8, 1, 1, 0, textureId ) ;
}

void MGS00_JohnActionDefaultCombat( MGS00_JOHN *john, int time )

{
	MGS00_JOHN_DAMAGE *damage ;
	MGS00_JOHN_MODEL_EFFECT *effect ;
	FMATRIX inverse ;
	FVECTOR direction ;
	FVECTOR transformed ;
	FVECTOR const *cameraDirection ;
	int count ;
	int i ;
	float roll ;

	( void )time ;
	damage = &john->damage ;
	effect = &john->modelEffect ;
	if( john->character.actionTime != 0 ){
		john_action_combat_finish_low_health( john ) ;
		return ;
	}
	if( ( effect->attachmentFlags & 1U ) == 0 ){
		switch( john_action_combat_random() % 12U ){
		case 0: SD_Play3DObject( 4237U,
			( void * )( size_t )john->character.daemonSlot, NULL,
			&john->character.worldMatrix.row[ 3 ], NULL ) ; break ;
		case 1: SD_Play3DObject( 4238U,
			( void * )( size_t )john->character.daemonSlot, NULL,
			&john->character.worldMatrix.row[ 3 ], NULL ) ; break ;
		case 2: SD_Play3DObject( 4270U,
			( void * )( size_t )john->character.daemonSlot, NULL,
			&john->character.worldMatrix.row[ 3 ], NULL ) ; break ;
		case 3: SD_Play3DObject( 4271U,
			( void * )( size_t )john->character.daemonSlot, NULL,
			&john->character.worldMatrix.row[ 3 ], NULL ) ; break ;
		default: break ;
		}
	}
	john_action_combat_begin_recovery( john ) ;
	MGS00_JohnApplyDamage( &john->damage,
		( int )john->rangeState.runtime.damage,
		john->rangeState.runtime.sourceGroupId ) ;
	MGS00_JohnUpdateDamageFade( john ) ;
	if( damage->base.state.current < 1 ){
		john_action_combat_mark_dead( john ) ;
		if( GS_Environment( "GS_TRACE_HEAVY_REACTION" ) != NULL ){
			fprintf( stderr, "[john-heavy-gate] frame=%u john=%p atrocious=%08x "
				"player-mode=%u damage-flags=%08x attachment=%08x state4c=%08x\n",
				ACT_FrameCount, ( void * )john, GM_GetAtrociousFlag(),
				( u_int )MGS00_PlayerWork->combat.form, damage->state,
				effect->attachmentFlags, john->rangeState.runtime.attackAttributes ) ;
		}
		if( MGS00_PlayerWork->combat.form == 1 ){
			roll = john_action_combat_random_unit() ;
			if( roll < 0.4F && GM_CheckAtrociousFlag( 0x20 ) != 0 &&
				john->rangeState.runtime.attackAttributes != 0x10000U &&
				effect->attachmentFlags == 0 ){
				MGS00_JohnTryCombatSeverReaction( 0.4F, john ) ;
			}else if( 0.55F < roll && GM_CheckAtrociousFlag( 0x40 ) != 0 &&
				effect->attachmentFlags == 0 &&
				MGS00_JohnCanUseHeavyReaction( john ) != 0 ){
				MGS00_CharacterSetAction( &john->character, MGS00_JOHN_ACTION_SHATTER, 1 ) ;
				return ;
			}else{
				MGS00_JohnTryFatalEffect( 0.8F, john ) ;
			}
		}else if( john_action_combat_random_unit() < 0.6F &&
			( damage->state & 0x10U ) == 0 &&
			GM_CheckAtrociousFlag( 0x40 ) != 0 &&
			effect->attachmentFlags == 0 ){
			if( MGS00_JohnCanUseHeavyReaction( john ) != 0 ){
				MGS00_CharacterSetAction( &john->character, MGS00_JOHN_ACTION_SHATTER, 1 ) ;
				return ;
			}
			MGS00_JohnTryFatalEffect( 0.8F, john ) ;
		}else if( john_action_combat_random_unit() < 0.3F ){
			MGS00_JohnTryFatalEffect( 0.8F, john ) ;
		}
	}else{
		if( ( john->rangeState.runtime.attackSubAttributes & 0x800U ) != 0 &&
			john->character.previousAction != MGS00_JOHN_ACTION_DISMEMBER && GM_CheckAtrociousFlag( 0x10 ) != 0 ){
			MGS00_CharacterSetAction( &john->character, MGS00_JOHN_ACTION_DISMEMBER, 1 ) ;
			damage->base.state.hitSuppressionTime = 20 ;
			damage->base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
			return ;
		}
		if( damage->base.state.current < 201 && effect->attachmentFlags == 0 &&
			MGS00_PlayerWork->combat.form == 1 &&
			GM_CheckAtrociousFlag( 0x20 ) != 0 ){
			MGS00_JohnTryCombatSeverReaction( 0.4F, john ) ;
			damage->base.state.hitSuppressionTime = 0 ;
			damage->base.state.flags &= ~MGS00_DAMAGE_HIT_SUPPRESSED ;
		}
	}
	MGS00_JohnChooseLowHealthRecovery( john ) ;
	if( MGS00_PlayerWork->combat.form == 1 ){
		MT_InversMatrix( &inverse, &john->character.worldMatrix ) ;
		transformed = john->rangeState.runtime.contactState.normalizedHitDirection ;
		direction = inverse.row[ 0 ] ;
		john_action_combat_transform_xyz( &direction, &inverse,
			&transformed ) ;
		direction.vz = 0.0F ;
		transformed = direction ;
		direction = john->character.worldMatrix.row[ 0 ] ;
		john_action_combat_transform_xyz( &direction,
			&john->character.worldMatrix, &transformed ) ;
		cameraDirection = &( ( FMATRIX const * )CAM_GetMatrixPtr() )->row[ 2 ] ;
		MGS00_SpawnJohnReactionJointEffects( 0.005F,
			john_action_combat_direction_w( john ), john->character.model,
			cameraDirection, 4, 7 ) ;
		direction.vy = -0.5F ;
		for( i = 0 ; i < 2 ; i++ ){
			MGS00_NewJointBurst( 100.0F,
				&john->character.model->worldMats[ 4 ].row[ 3 ],
				&direction, 1 ) ;
		}
		direction.vx *= 4000.0F ; direction.vy *= 4000.0F ;
		direction.vz *= 4000.0F ; direction.vw *= 4000.0F ;
		for( i = 0 ; i < 4 ; i++ ){
			john_action_combat_emit_blood_decal(
				&john->character.model->worldMats[ 4 ].row[ 3 ],
				&direction ) ;
		}
	}else{
		direction = john->rangeState.runtime.contactState.normalizedHitDirection ;
		MGS00_SpawnJohnReactionJointEffects( 0.005F,
			john_action_combat_direction_w( john ), john->character.model,
			&direction,
			0, 4 ) ;
		count = ( int )john->rangeState.runtime.contactReactionCount ;
		if( count < 3 ) MGS00_JohnBuildLowHealthRecoveryA( john,
			( count >> 2 ) * 8 + 1 ) ;
		else MGS00_JohnBuildLowHealthRecoveryB( john,
			( count >> 2 ) * 8 + 1 ) ;
	}
	john_action_combat_finish_low_health( john ) ;
}

/* Action 32: turn to face the player, then open a timed attack volume. */

typedef char john_action32_motion_state_layout_check[
	offsetof( MGS00_MOTION_CHANNEL, flags ) == 0x10 + 4 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, totalTime ) == 0x20 + 4 * sizeof( void * ) &&
	offsetof( MGS00_MOTION_CHANNEL, playTime ) == 0x28 + 4 * sizeof( void * ) ? 1 : -1 ] ;

static int john_action32_motion_ready( MGS00_JOHN *john )
{
	MGS00_MOTION *motion ;

	motion = john->character.motion ;
	if( motion == NULL ) return 1 ;
	return ( motion->channels->flags & MGS00_MOTION_CHANNEL_ENDING ) != 0 ;
}

static float john_action32_motion_ratio( MGS00_MOTION *motion )
{
	MGS00_MOTION_CHANNEL *state ;

	if( motion == NULL ) return 1.0F ;
	state = motion->channels ;
	return state->playTime / state->totalTime ;
}

static float john_action32_motion_time( MGS00_MOTION *motion )
{
	MGS00_MOTION_CHANNEL *state ;

	if( motion == NULL ) return 9999999.0F ;
	state = motion->channels ;
	return state->playTime ;
}

static void john_action32_advance( MGS00_JOHN *john )
{
	MGS00_ActionStateSetPhase( &john->character.actionState, ( short )(
		( u_short )john->character.actionState.phases[ 0 ] + 1 ) ) ;
}

static void john_action32_reset_phase( MGS00_JOHN *john )
{
	MGS00_ActionStateSetPhase( &john->character.actionState, 0 ) ;
}

static void john_action32_face_player( MGS00_JOHN *john )
{
	FVECTOR difference ;
	float lengthSquared ;
	float inverse ;

	john->linkTarget.direction =
		john->character.worldMatrix.row[ 2 ] ;
	difference.vx = MGS00_PlayerPosition->vx -
		john->character.worldMatrix.m[ 3 ][ 0 ] ;
	difference.vy = MGS00_PlayerPosition->vy -
		john->character.worldMatrix.m[ 3 ][ 1 ] ;
	difference.vz = MGS00_PlayerPosition->vz -
		john->character.worldMatrix.m[ 3 ][ 2 ] ;
	difference.vw = MGS00_PlayerPosition->vw -
		john->character.worldMatrix.m[ 3 ][ 3 ] ;
	if( fabsf( difference.vx ) < 1.0e-6F &&
		fabsf( difference.vy ) < 1.0e-6F &&
		fabsf( difference.vz ) < 1.0e-6F ) return ;
	lengthSquared = difference.vx * difference.vx +
		difference.vy * difference.vy + difference.vz * difference.vz ;
	if( lengthSquared <= 1.0e-12F ) return ;
	inverse = 1.0F / sqrtf( lengthSquared ) ;
	john->linkTarget.direction.vx = difference.vx * inverse ;
	john->linkTarget.direction.vy = difference.vy * inverse ;
	john->linkTarget.direction.vz = difference.vz * inverse ;
	john->linkTarget.direction.vw = difference.vw * inverse ;
}

static void john_action32_queue_hit( MGS00_JOHN *john )
{
	COL_HIT_PAYLOAD payload ;

	john->damage.base.state.flags =
		( john->damage.base.state.flags & 0xfe03ffffU ) | 0x00200000U ;
	payload.point = john->tail.messageVector0 ;
	payload.source = john->character.worldMatrix.row[ 3 ] ;
	payload.collision = &john->character.collisionDamage ;
	payload.sourceFlags = 0x00100000U ;
	payload.hitFlags = 0x00200000U ;
	COL_QueueHitCandidate( john->sourceTag, 7,
		&john->character.fxTag,
		&payload,
		john->playerDistance ) ;
}

static void john_action32_update_volume( MGS00_JOHN *john,
	int firstJoint, int secondJoint, u_int attackSubAttributes, float *bladeValue )
{
	FVECTOR first ;
	FVECTOR direction ;
	FVECTOR second ;
	float lengthSquared ;
	float scale ;
	float fade ;

	first = john->character.model->worldMats[ firstJoint ].row[ 3 ] ;
	direction.vx = john->character.model->worldMats[ secondJoint ].m[ 3 ][ 0 ] -
		first.vx ;
	direction.vy = john->character.model->worldMats[ secondJoint ].m[ 3 ][ 1 ] -
		first.vy ;
	direction.vz = john->character.model->worldMats[ secondJoint ].m[ 3 ][ 2 ] -
		first.vz ;
	direction.vw = john->character.model->worldMats[ secondJoint ].m[ 3 ][ 3 ] -
		first.vw ;
	lengthSquared = direction.vx * direction.vx +
		direction.vy * direction.vy + direction.vz * direction.vz ;
	scale = 800.0F / sqrtf( lengthSquared ) ;
	direction.vx *= scale ;
	direction.vy *= scale ;
	direction.vz *= scale ;
	direction.vw *= scale ;
	direction.vy = 0.0F ;
	second = first ;
	second.vx += direction.vx ;
	second.vy += direction.vy ;
	second.vz += direction.vz ;
	MGS00_AttackVolumeSetCapsule( 350.0F, john->attackVolume,
		&first, &second ) ;
	MGS00_AttackVolumeSetMotion( john->attackVolume,
		&john->character.worldMatrix ) ;
	john->attackVolume->collision.damage = 200.0F ;
	john->attackVolume->collision.attackSubAttributes = attackSubAttributes ;
	john->attackVolume->collision.attackAttributes = 32 ;
	fade = john->tail.bladeFade + 20.0F ;
	if( fade > 100.0F ) fade = 100.0F ;
	*bladeValue = fade ;
	john->tail.bladeFade = fade ;
}

void MGS00_JohnAction32Act( MGS00_CHARACTER *characterContext, int time )

{
	MGS00_JOHN *john = ( MGS00_JOHN * )characterContext ;

	MGS00_MOTION *motion ;
	float ratio ;
	float motionTime ;
	float threshold ;
	int motionNo ;
	u_short phase ;

	( void )time ;
	if( john->character.actionTime == 0 ){
		john->tail.bladeFade = 0.0F ;
		MGS00_CharacterConfigureMotion( &john->character,
			110, 0, 30, 0, 0, -1 ) ;
		john->enemyWork.counterSet0[ 0 ] = 110 ;
		john->sourceState = 0 ;
		john->resetFlags = 0 ;
	}
	if( john->character.grounded != 0 ){
		john->character.rigGroundAdjust = 60.0F ;
	}
	john_action32_face_player( john ) ;
	MGS00_CharacterFaceDirection( 0.1F,
		&john->character, &john->linkTarget.direction ) ;
	john->character.applyMotionRoot = 0 ;
	john->actionCooldown = 25 ;
	COL_SetFlags( &john->character.collisionDamage, 0x00080000U ) ;

	phase = ( u_short )john->character.actionState.phases[ 0 ] ;
	if( phase == 0 ){
		if( ( john->linkedTag != 0 || john->linkedState != 0 ) &&
			( john->damage.base.state.flags & 0x01000000U ) == 0 ){
			john_action32_queue_hit( john ) ;
			MGS00_JohnSpawnBurstAtPosition( john,
				&john->tail.messageVector0 ) ;
			john_action32_advance( john ) ;
			motion = john->character.motion ;
			if( motion != NULL ){
				motion->channels->flags |= MGS00_MOTION_CHANNEL_HELD ;
				john->character.motionTransitionTime = 30 ;
				john->character.flags |= MGS00_CHAR_MOTION_TRANSITION ;
			}
		}
	}else if( phase == 1 ){
		motion = john->character.motion ;
		if( motion == NULL || ( motion->channels->flags & MGS00_MOTION_CHANNEL_HELD ) == 0 ){
			john_action32_reset_phase( john ) ;
		}
	}

	motion = john->character.motion ;
	ratio = john_action32_motion_ratio( motion ) ;
	motionTime = john_action32_motion_time( motion ) ;
	motionNo = john->character.motionNo[ 0 ] ;
	threshold = 0.0F ;
	switch( motionNo ){
	case 110:
		if( ( john->character.rigFlags & MGS00_CHAR_RIG_ALLOC ) != 0 ){
			john->sourceState = 1 ;
			john->enemyWork.counterSet0[ 0 ] = 298 ;
		}
		break ;
	case 298:
		threshold = 200.0F ;
		if( ( john->character.rigFlags & MGS00_CHAR_RIG_ALLOC ) != 0 &&
			ratio > 0.15F && ratio < 0.5F ){
			john->sourceState = 1 ;
			john->enemyWork.counterSet0[ 0 ] = 299 ;
		}
		break ;
	case 299:
		threshold = 200.0F ;
		if( ( john->character.rigFlags & MGS00_CHAR_RIG_ALLOC ) != 0 &&
			ratio > 0.15F && ratio < 0.5F ){
			john->sourceState = 1 ;
			john->enemyWork.counterSet0[ 0 ] = 298 ;
		}
		break ;
	default:
		break ;
	}
	if( motionTime >= threshold && john->sourceState != 0 ){
		motionNo = john->enemyWork.counterSet0[ 0 ] ;
		john->sourceState = 0 ;
		MGS00_CharacterConfigureMotion( &john->character,
			motionNo, 0, 30, 0, 0, -1 ) ;
		john->resetFlags++ ;
	}

	motion = john->character.motion ;
	ratio = john_action32_motion_ratio( motion ) ;
	motionNo = john->character.motionNo[ 0 ] ;
	if( motionNo == 298 ){
		if( ratio > 0.22F && ratio < 0.35F ){
			john_action32_update_volume( john, 7, 9,
				0x00800000U, &john->tail.bladeValue[ 0 ] ) ;
		}else{
			john->tail.bladeFade = 0.0F ;
			john->tail.bladeValue[ 0 ] = john->tail.bladeFade ;
		}
	}else if( motionNo == 299 ){
		if( ratio > 0.22F && ratio < 0.35F ){
			john_action32_update_volume( john, 12, 14,
				0x01000000U, &john->tail.bladeValue[ 1 ] ) ;
		}else{
			john->tail.bladeFade = 0.0F ;
			john->tail.bladeValue[ 1 ] = john->tail.bladeFade ;
		}
	}
	if( john_action32_motion_ready( john ) != 0 ){
		john->sourceState = 0 ;
		MGS00_CharacterConfigureMotion( &john->character,
			110, 0, 30, 0, 0, -1 ) ;
	}
}
