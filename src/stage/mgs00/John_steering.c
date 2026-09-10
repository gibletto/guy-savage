/* Think-states 12 and 13: probe the space around John at several ranges and
   oscillate an approach direction out of what the probes hit. */
#include "John_steering.h"
#include "stage_math.h"

#include <math.h>
#include <stddef.h>
#include "libmt.h"
#include "libsnd.h"

#define MGS00_JOHN_RANGE_ZERO_EPSILON	1.0e-6F
#define MGS00_JOHN_RANGE_LENGTH_EPSILON	1.0e-12F
#define MGS00_JOHN_STATE12_COUNTER_LIMIT	99999999U
#define MGS00_JOHN_STATE12_PI		3.1415927F

typedef union _MGS00_JOHN_STATE12_FLOAT_WORD {
	u_int	word ;
	float	value ;
} MGS00_JOHN_STATE12_FLOAT_WORD ;

typedef char mgs00_john_state12_range_layout_check[
	offsetof( MGS00_JOHN_RANGE_STATE, runtime ) == 0xe0 &&
	offsetof( MGS00_JOHN_RANGE_STATE, searchDistance ) == 0x20 &&
	offsetof( MGS00_JOHN_RANGE_STATE, directionState ) == 0x24 &&
	offsetof( MGS00_JOHN_RANGE_STATE, persistenceCounter ) == 0x28 &&
	offsetof( MGS00_JOHN_RANGE_STATE, collisionMask ) == 0x2c &&
	offsetof( MGS00_JOHN_RANGE_STATE, localProbe ) == 0x30 &&
	offsetof( MGS00_JOHN_RANGE_STATE, worldProbe ) == 0x60 &&
	offsetof( MGS00_JOHN_RANGE_STATE, steeringSource ) == 0x90 &&
	offsetof( MGS00_JOHN_RANGE_STATE, matrix ) == 0xa0 ? 1 : -1 ] ;
typedef char mgs00_john_state12_oscillator_layout_check[
	sizeof( MGS00_JOHN_STEER_OSCILLATOR ) == 0x10 ? 1 : -1 ] ;

static MGS00_JOHN_STEER_OSCILLATOR *john_steer_oscillator(
	MGS00_JOHN *john )
{
	return &john->steeringOscillator ;
}

static MGS00_DAMAGE_STATE *john_steer_desc( FX_OBJTAG *tag )
{
	return tag->desc ;
}

static FVECTOR *john_steer_tag_position( FX_OBJTAG *tag )
{
	return tag->position ;
}

static FVECTOR const *john_steer_matrix_row_const( FMATRIX const *matrix,
	int row )
{
	return &matrix->row[ row ] ;
}

static void john_steer_identity( FMATRIX *matrix )
{
	int row, column ;

	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			matrix->m[ row ][ column ] = row == column ? 1.0F : 0.0F ;
		}
	}
}

static void john_steer_transform( FVECTOR *output, FMATRIX const *matrix,
	FVECTOR const *input )
{
	output->vx = matrix->m[ 0 ][ 0 ] * input->vx +
		matrix->m[ 1 ][ 0 ] * input->vy +
		matrix->m[ 2 ][ 0 ] * input->vz +
		matrix->m[ 3 ][ 0 ] * input->vw ;
	output->vy = matrix->m[ 0 ][ 1 ] * input->vx +
		matrix->m[ 1 ][ 1 ] * input->vy +
		matrix->m[ 2 ][ 1 ] * input->vz +
		matrix->m[ 3 ][ 1 ] * input->vw ;
	output->vz = matrix->m[ 0 ][ 2 ] * input->vx +
		matrix->m[ 1 ][ 2 ] * input->vy +
		matrix->m[ 2 ][ 2 ] * input->vz +
		matrix->m[ 3 ][ 2 ] * input->vw ;
	output->vw = matrix->m[ 0 ][ 3 ] * input->vx +
		matrix->m[ 1 ][ 3 ] * input->vy +
		matrix->m[ 2 ][ 3 ] * input->vz +
		matrix->m[ 3 ][ 3 ] * input->vw ;
}

static float john_steer_distance_squared( FVECTOR const *left,
	FVECTOR const *right )
{
	float x, y, z ;

	x = left->vx - right->vx ;
	y = left->vy - right->vy ;
	z = left->vz - right->vz ;
	return x * x + y * y + z * z ;
}

static int john_steer_is_zero( FVECTOR const *vector )
{
	return fabsf( vector->vx ) < MGS00_JOHN_RANGE_ZERO_EPSILON &&
		fabsf( vector->vy ) < MGS00_JOHN_RANGE_ZERO_EPSILON &&
		fabsf( vector->vz ) < MGS00_JOHN_RANGE_ZERO_EPSILON ;
}

static u_int john_steer_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1U ;
	return random_seed ;
}

static float john_steer_random_unit( void )
{
	MGS00_JOHN_STATE12_FLOAT_WORD value ;

	value.word = ( john_steer_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
	return value.value - 1.0F ;
}

void MGS00_JohnApplyInput( void *object,
	MGS00_JOHN *john )
{
	( void )object ;
	if( john->stateMachine.currentState != MGS00_JOHN_STATE_STEER ) return ;
	if( MGS00_PlayerWork == NULL ||
		MGS00_PlayerWork->character.actor.handle == 0 ||
		MGS00_PlayerWork->timerReset == 0 ){
		MGS00_StateMachineDecide( &john->stateMachine ) ;
	}
}

void MGS00_JohnRangeSetMatrix( float verticalOffset,
	MGS00_JOHN_RANGE_STATE *rangeState,
	FMATRIX const *matrix )
{
	MGS00_JOHN_RANGE_STATE *range ;
	FMATRIX adjusted ;
	FVECTOR probe, world ;
	int i ;

	range = rangeState ;
	adjusted = *matrix ;
	adjusted.row[ 3 ].vy -= verticalOffset ;
	range->matrix = adjusted ;
	for( i = 0 ; i < 3 ; i++ ){
		probe = range->localProbe[ i ] ;
		john_steer_transform( &world, &adjusted, &probe ) ;
		range->worldProbe[ i ] = world ;
	}
}

void MGS00_JohnRangeCheckProbes(
	MGS00_JOHN_RANGE_STATE *rangeState )
{
	MGS00_JOHN_RANGE_STATE *range ;
	FVECTOR line[ 3 ] ;
	FVECTOR hit ;
	FVECTOR position ;
	int i ;

	range = rangeState ;
	position = range->matrix.row[ 3 ] ;
	range->probeFlags = 0 ;
	for( i = 0 ; i < 3 ; i++ ){
		line[ 0 ] = position ;
		line[ 1 ] = range->worldProbe[ i ] ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		if( COL_LineCheck( line, &hit, range->collisionMask ) != 0 ){
			range->probeFlags |= 1U << i ;
		}
	}
	MGS00_JohnExpandRangeFlags( &range->probeFlags ) ;
}

FX_OBJTAG *MGS00_JohnFindNearestLevel1( float distance,
	FVECTOR const *position )
{
	MGS00_DAMAGE_STATE	*desc ;
	FX_OBJTAG		*tag ;
	FX_OBJTAG		*nearest ;
	float			nearestDistance ;
	float			candidateDistance ;

	nearestDistance = distance * distance ;
	nearest = NULL ;
	FX_SelectLevel1() ;
	for( tag = FX_GetLevel1Next() ;
		tag != NULL ;
		tag = FX_GetLevel1Next() ){
		desc = john_steer_desc( tag ) ;
		if( desc->current <= 0 ) continue ;
		if( ( desc->flags & MGS00_DAMAGE_TARGET_EXCLUDE ) != 0 ){
			continue ;
		}
		candidateDistance = john_steer_distance_squared( position,
			john_steer_tag_position( tag ) ) ;
		if( candidateDistance < nearestDistance ){
			nearest = tag ;
			nearestDistance = candidateDistance ;
		}
	}
	return nearest ;
}

void MGS00_JohnExpandRangeFlags( u_int *flags )
{
	switch( *flags & 7U ){
	case 1:
		*flags |= 0x008U ;
		break ;
	case 2:
		*flags |= 0x010U ;
		break ;
	case 4:
		*flags |= 0x020U ;
		break ;
	case 7:
		*flags |= 0x200U ;
		break ;
	case 6:
		*flags |= 0x040U ;
		break ;
	case 3:
		*flags |= 0x080U ;
		break ;
	case 5:
		*flags |= 0x100U ;
		break ;
	default:
		break ;
	}
}

void MGS00_JohnRangeEvaluateTarget( MGS00_JOHN_RANGE_STATE *rangeState,
	int lineCheck, int allowPlayer )
{
	MGS00_JOHN_RANGE_STATE *range ;
	FX_OBJTAG *tag ;
	FVECTOR *position ;
	FVECTOR *forward ;
	FMATRIX matrix ;
	FVECTOR difference ;
	FVECTOR cross ;
	FVECTOR line[ 3 ] ;
	FVECTOR hit ;
	float lengthSquared ;
	float inverseLength ;
	float dot ;

	range = rangeState ;
	matrix = range->matrix ;
	position = &matrix.row[ 3 ] ;
	forward = &matrix.row[ 2 ] ;
	range->targetFlags = 0 ;
	tag = MGS00_JohnFindNearestLevel1( range->searchDistance, position ) ;
	if( tag == NULL ){
		if( allowPlayer == 0 ) return ;
		tag = FX_ResolveTag(
			MGS00_PlayerWork->character.fxTag.tag ) ;
		if( tag == NULL ) return ;
	}

	difference.vx = position->vx - john_steer_tag_position( tag )->vx ;
	difference.vy = position->vy - john_steer_tag_position( tag )->vy ;
	difference.vz = position->vz - john_steer_tag_position( tag )->vz ;
	difference.vw = position->vw - john_steer_tag_position( tag )->vw ;
	if( john_steer_is_zero( &difference ) ){
		range->targetFlags |= 0x207U ;
		return ;
	}

	if( lineCheck != 0 ){
		line[ 0 ] = *john_steer_tag_position( tag ) ;
		line[ 1 ] = *position ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		if( COL_LineCheck( line, &hit, range->collisionMask ) != 0 ){
			return ;
		}
	}

	lengthSquared = difference.vx * difference.vx +
		difference.vy * difference.vy + difference.vz * difference.vz ;
	if( MGS00_JOHN_RANGE_LENGTH_EPSILON < lengthSquared ){
		inverseLength = 1.0F / sqrtf( lengthSquared ) ;
		difference.vx *= inverseLength ;
		difference.vy *= inverseLength ;
		difference.vz *= inverseLength ;
		difference.vw *= inverseLength ;
	}
	dot = forward->vx * difference.vx + forward->vy * difference.vy +
		forward->vz * difference.vz ;
	if( !( dot < 0.0F ) ) return ;
	if( dot < -0.5F ) range->targetFlags |= 0x001U ;

	difference.vy = forward->vy ;
	cross.vx = forward->vy * difference.vz -
		forward->vz * difference.vy ;
	cross.vy = forward->vz * difference.vx -
		forward->vx * difference.vz ;
	cross.vz = forward->vx * difference.vy -
		forward->vy * difference.vx ;
	cross.vw = 0.0F ;
	if( 0.0F < cross.vy ){
		range->targetFlags |= 0x002U ;
	}else{
		range->targetFlags |= 0x004U ;
	}
	MGS00_JohnExpandRangeFlags( &range->targetFlags ) ;
}

void MGS00_JohnResetSteerOscillator(
	MGS00_JOHN *john )
{
	MGS00_JOHN_STEER_OSCILLATOR *oscillator ;

	oscillator = john_steer_oscillator( john ) ;
	oscillator->counter = 0 ;
	oscillator->inactive = 1 ;
	oscillator->delay = 0 ;
	oscillator->yawDegrees = 0.0F ;
}

void MGS00_JohnUpdateSteerOscillator(
	MGS00_JOHN *john )
{
	MGS00_JOHN_STEER_OSCILLATOR *oscillator ;
	FMATRIX rotation ;
	FVECTOR source ;

	oscillator = john_steer_oscillator( john ) ;
	oscillator->counter += 5 ;
	if( oscillator->counter % 100 == john->debugId * 5 % 100 ){
		oscillator->inactive = 0 ;
		oscillator->delay = ( int )( john_steer_random() % 150U ) + 80 ;
		oscillator->yawDegrees = john_steer_random_unit() * 7.0F + 3.0F ;
		if( john_steer_random_unit() < 0.5F ){
			oscillator->yawDegrees = -oscillator->yawDegrees ;
		}
	}
	if( oscillator->inactive != 0 ) return ;
	oscillator->delay -= 5 ;
	if( oscillator->delay < 0 ) oscillator->inactive = 1 ;

	john_steer_identity( &rotation ) ;
	MT_RotMatrixY( &rotation, &rotation,
		oscillator->yawDegrees * MGS00_JOHN_STATE12_PI / 180.0F ) ;
	source = john->character.moveInput ;
	john_steer_transform( &john->character.moveInput, &rotation, &source ) ;
}

void MGS00_JohnBuildSteerInput( float angleDegrees, float scale,
	MGS00_JOHN *john, FVECTOR *output,
	FVECTOR const *source )
{
	FMATRIX rotation ;
	float inputScale ;

	( void )john ;
	john_steer_identity( &rotation ) ;
	if( angleDegrees == 0.0F ){
		*output = *source ;
	}else{
		MT_RotMatrixY( &rotation, &rotation,
			angleDegrees * MGS00_JOHN_STATE12_PI / 180.0F ) ;
		john_steer_transform( output, &rotation, source ) ;
	}
	inputScale = scale * 127.0F ;
	output->vx *= inputScale ;
	output->vy *= inputScale ;
	output->vz *= inputScale ;
	output->vw *= inputScale ;
}

static void john_steer_select_direction( MGS00_JOHN_RANGE_STATE *range,
	MGS00_STATE_MACHINE *machine, int stateA, int stateB )
{
	if( range->directionState == 1 ){
		machine->phases[ 0 ] = stateA ;
	}else if( range->directionState == 2 ){
		machine->phases[ 0 ] = stateB ;
	}
}

void MGS00_JohnThinkSteerAct( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_STATE_MACHINE *machine ;
	MGS00_JOHN_RANGE_STATE *range ;
	FVECTOR const *source ;
	FVECTOR steering ;
	u_int flags ;
	u_int value ;
	float verticalOffset ;
	float angle ;
	int angledInput ;

	machine = &john->stateMachine ;
	range = &john->rangeState ;
	angle = 0.0F ;
	angledInput = 0 ;
	if( machine->elapsedTicks == 0 ) range->persistenceCounter = 0 ;
	john->character.moveInputLevel = 0.0F ;
	john->character.moveInputNeutral = 1 ;
	john->character.moveInput.vx = 0.0F ;
	john->character.moveInput.vy = 0.0F ;
	john->character.moveInput.vz = 0.0F ;
	john->character.moveInput.vw = 1.0F ;
	john->character.moveInputNeutral = 0 ;
	john->character.moveInputLevel = 0.9F ;

	switch( machine->phases[ 0 ] ){
	case 0:
		machine->timers[ 1 ] = 0 ;
		machine->phases[ 0 ]++ ;

	case 1:
		MGS00_JohnResetSteerOscillator( john ) ;
		machine->phases[ 0 ]++ ;
		range->probeFlags = 0 ;

	case 2:
		if( range->persistenceCounter == 0 ){
			steering = range->steeringSource ;
			source = &steering ;
		}else{
			source = john_steer_matrix_row_const(
				&john->character.worldMatrix, 2 ) ;
		}
		MGS00_JohnBuildSteerInput( 0.0F,
			john->character.moveInputLevel, john,
			&john->character.moveInput, source ) ;
		MGS00_JohnUpdateSteerOscillator( john ) ;
		verticalOffset = john->character.motion->rootHeight * 0.6F ;
		MGS00_JohnRangeSetMatrix( verticalOffset, &john->rangeState,
			&john->character.worldMatrix ) ;
		machine->timers[ 1 ] += 5 ;
		if( machine->timers[ 1 ] % 40 != john->debugId * 5 % 40 ) break ;

		if( john->character.collisionDamage.mode == 2 ){
			MGS00_JohnRangeEvaluateTarget( &john->rangeState, 1, 1 ) ;
			MGS00_JohnRangeCheckProbes( &john->rangeState ) ;
			flags = ( range->probeFlags & 7U ) |
				( range->targetFlags & 7U ) ;
			MGS00_JohnExpandRangeFlags( &flags ) ;
			range->probeFlags = flags ;
		}else{
			MGS00_JohnRangeCheckProbes( &john->rangeState ) ;
		}
		flags = range->probeFlags ;
		if( ( flags & 7U ) == 0 ){
			range->directionState = 0 ;
			break ;
		}
		value = range->persistenceCounter + 1U ;
		range->persistenceCounter = value ;
		if( MGS00_JOHN_STATE12_COUNTER_LIMIT < value ){
			range->persistenceCounter = MGS00_JOHN_STATE12_COUNTER_LIMIT ;
		}

		if( ( flags & 0x008U ) != 0 ){
			machine->timers[ 2 ] =
				( int )( john_steer_random() % 20U ) + 20 ;
			if( range->directionState != 0 ){
				john_steer_select_direction( range, machine, 3, 4 ) ;
			}else if( john_steer_random_unit() < 0.5F ){
				range->directionState = 1 ;
				machine->phases[ 0 ] = 3 ;
			}else{
				range->directionState = 2 ;
				machine->phases[ 0 ] = 4 ;
			}
		}else if( ( flags & 0x010U ) != 0 ){
			machine->timers[ 2 ] =
				( int )( john_steer_random() % 20U ) + 30 ;
			machine->phases[ 0 ] = 4 ;
		}else if( ( flags & 0x020U ) != 0 ){
			machine->timers[ 2 ] =
				( int )( john_steer_random() % 20U ) + 30 ;
			machine->phases[ 0 ] = 3 ;
		}else if( ( flags & 0x080U ) != 0 ){
			machine->timers[ 2 ] =
				( int )( john_steer_random() % 30U ) + 40 ;
			machine->phases[ 0 ] = 6 ;
		}else if( ( flags & 0x100U ) != 0 ){
			machine->timers[ 2 ] =
				( int )( john_steer_random() % 30U ) + 40 ;
			machine->phases[ 0 ] = 5 ;
		}else if( ( flags & 0x200U ) != 0 ){
			if( range->directionState != 0 ){
				machine->timers[ 2 ] =
					( int )( john_steer_random() % 30U ) + 80 ;
				john_steer_select_direction( range, machine, 5, 6 ) ;
			}else{
				machine->timers[ 2 ] =
					( int )( john_steer_random() % 30U ) + 170 ;
				if( john_steer_random_unit() < 0.5F ){
					range->directionState = 1 ;
					machine->phases[ 0 ] = 5 ;
				}else{
					range->directionState = 2 ;
					machine->phases[ 0 ] = 6 ;
				}
			}
		}else if( ( flags & 0x040U ) == 0 ){
			DBG_Printf( "FLAG : 0x%08x\n", flags ) ;
		}
		break ;
	case 3:
		angle = -7.0F ;
		angledInput = 1 ;
		break ;
	case 4:
		angle = 7.0F ;
		angledInput = 1 ;
		break ;
	case 5:
		angle = -27.0F ;
		angledInput = 1 ;
		break ;
	case 6:
		angle = 27.0F ;
		angledInput = 1 ;
		break ;
	default:
		break ;
	}

	if( angledInput != 0 ){
		MGS00_JohnBuildSteerInput( angle,
			john->character.moveInputLevel, john,
			&john->character.moveInput,
			john_steer_matrix_row_const(
				&john->character.worldMatrix, 2 ) ) ;
		machine->timers[ 2 ] -= 5 ;
		if( machine->timers[ 2 ] <= 0 ) machine->phases[ 0 ] = 1 ;
	}

	if( john_steer_is_zero( &john->character.moveInput ) ){
		john->character.moveInputNeutral = 1 ;
	}
	machine->signals |= 0x30 ;
	MGS00_JohnInvokeInput( john ) ;
}
