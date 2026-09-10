#include "John_sword_attachment.h"
#include "stage_math.h"
#include "John_grab_cross.h"
#include "pc_runtime.h"
#include "John.h"
#include "John_link.h"
#include "John_steering.h"
#include "John_states.h"
#include "enemy_manager.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include <stdio.h>
#include <stdlib.h>
#include "libmt.h"
#include "libsnd.h"

#define MGS00_JOHN_PATH_COLLISION_MASK	0x00080c00U

static u_int john_state_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float john_state_random_unit( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( john_state_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}
static MGS00_ENEMY_MANAGER *john_enemy_manager( void )
{
	return MGS00_EnemyManager ;
}

static float john_vector_length_squared( FVECTOR const *vector )
{
	return vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
}

static void john_vector_scale( FVECTOR *result, FVECTOR const *vector,
	float scale )
{
	result->vx = vector->vx * scale ;
	result->vy = vector->vy * scale ;
	result->vz = vector->vz * scale ;
	result->vw = vector->vw * scale ;
}

static void john_vector_add( FVECTOR *result, FVECTOR const *a,
	FVECTOR const *b )
{
	result->vx = a->vx + b->vx ;
	result->vy = a->vy + b->vy ;
	result->vz = a->vz + b->vz ;
	result->vw = a->vw + b->vw ;
}

static void john_vector_subtract( FVECTOR *result, FVECTOR const *a,
	FVECTOR const *b )
{
	result->vx = a->vx - b->vx ;
	result->vy = a->vy - b->vy ;
	result->vz = a->vz - b->vz ;
	result->vw = a->vw - b->vw ;
}

static void john_transform_vector( FVECTOR *result, FMATRIX const *matrix,
	FVECTOR const *vector )
{
	FVECTOR value ;

	value.vx = matrix->m[ 0 ][ 0 ] * vector->vx +
		matrix->m[ 1 ][ 0 ] * vector->vy +
		matrix->m[ 2 ][ 0 ] * vector->vz +
		matrix->m[ 3 ][ 0 ] * vector->vw ;
	value.vy = matrix->m[ 0 ][ 1 ] * vector->vx +
		matrix->m[ 1 ][ 1 ] * vector->vy +
		matrix->m[ 2 ][ 1 ] * vector->vz +
		matrix->m[ 3 ][ 1 ] * vector->vw ;
	value.vz = matrix->m[ 0 ][ 2 ] * vector->vx +
		matrix->m[ 1 ][ 2 ] * vector->vy +
		matrix->m[ 2 ][ 2 ] * vector->vz +
		matrix->m[ 3 ][ 2 ] * vector->vw ;
	value.vw = matrix->m[ 0 ][ 3 ] * vector->vx +
		matrix->m[ 1 ][ 3 ] * vector->vy +
		matrix->m[ 2 ][ 3 ] * vector->vz +
		matrix->m[ 3 ][ 3 ] * vector->vw ;
	*result = value ;
}

static int john_line_is_blocked( FVECTOR *line, u_int collisionMask )
{
	COL_POLY	*hit ;

	hit = COL_LineCheck( line, 0, collisionMask ) ;
	if( hit == 0 ) return 0 ;
	return HZD_PolyIsDynamicHazard( hit ) ;
}

static int john_path_is_available( FVECTOR *line, u_int collisionMask )
{
	COL_POLY	*hit ;

	hit = COL_LineCheck( line, 0, collisionMask ) ;
	if( hit == 0 ) return 1 ;
	return HZD_PolyIsDynamicHazard( hit ) ;
}

void MGS00_JohnPathInit( float limit, MGS00_JOHN_PATH *path,
	FVECTOR const *start, FVECTOR const *end, int reverse,
	int segmentCount )
{
	float	lengthSquared ;
	float	inverse ;

	if( segmentCount < 4 ) segmentCount = 4 ;
	if( ( segmentCount & 1 ) != 0 ) segmentCount++ ;
	path->index = 0 ;
	path->count = segmentCount / 2 ;
	path->limit = limit ;
	path->start = *start ;
	path->step = *end ;
	path->step.vy = path->start.vy ;
	john_vector_subtract( &path->step, &path->step, &path->start ) ;
	path->step.vw = 1.0F ;
	if( fabsf( path->step.vx ) < 1.0e-6F &&
		fabsf( path->step.vy ) < 1.0e-6F &&
		fabsf( path->step.vz ) < 1.0e-6F ){
		path->step.vx = 1.0F ;
	}
	lengthSquared = john_vector_length_squared( &path->step ) ;
	path->distance = sqrtf( lengthSquared ) ;
	if( lengthSquared > 1.0e-12F ){
		inverse = 1.0F / sqrtf( lengthSquared ) ;
		john_vector_scale( &path->direction, &path->step, inverse ) ;
	}
	john_vector_scale( &path->step, &path->direction, limit ) ;
	john_vector_scale( &path->probeChoice[ 0 ], &path->direction, limit ) ;
	john_vector_scale( &path->probeChoice[ 1 ], &path->direction, limit ) ;
	path->directionChoice[ 0 ] = path->direction ;
	path->directionChoice[ 1 ] = path->direction ;
	path->angleStep = 6.2831855F / ( float )segmentCount ;
	if( reverse != 0 ) path->angleStep = -path->angleStep ;
}

int MGS00_JohnPathAdvance( MGS00_JOHN_PATH *path, FVECTOR *position,
	u_int collisionMask )
{
	FMATRIX	rotation ;
	FVECTOR	line[ 3 ] ;
	FVECTOR	candidate[ 2 ] ;
	float	score[ 2 ] ;
	float	scale ;
	float	angle ;
	int	side ;

	scale = path->distance < path->limit ?
		path->distance : path->limit ;
	if( path->index == 0 ){
		line[ 0 ] = path->start ;
		john_vector_add( &line[ 1 ], &path->start, &path->step ) ;
		john_vector_subtract( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
		if( john_path_is_available( line, collisionMask ) != 0 ){
			john_vector_scale( position, &path->direction, scale ) ;
			john_vector_add( position, position, &path->start ) ;
			return 1 ;
		}
	}
	if( path->index == path->count - 1 ){
		line[ 0 ] = path->start ;
		john_vector_add( &line[ 1 ], &path->start, &path->step ) ;
		john_vector_subtract( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
		if( john_path_is_available( line, collisionMask ) != 0 ){
			john_vector_scale( position, &path->direction, scale ) ;
			john_vector_add( position, position, &path->start ) ;
			return 1 ;
		}
		path->index++ ;
		return -1 ;
	}
	score[ 0 ] = 1.0e9F ;
	score[ 1 ] = 1.0e9F ;
	for( side = 0 ; side < 2 ; side++ ){
		memset( &rotation, 0, sizeof( rotation ) ) ;
		rotation.m[ 0 ][ 0 ] = 1.0F ;
		rotation.m[ 1 ][ 1 ] = 1.0F ;
		rotation.m[ 2 ][ 2 ] = 1.0F ;
		rotation.m[ 3 ][ 3 ] = 1.0F ;
		angle = side == 0 ? path->angleStep : -path->angleStep ;
		MT_RotMatrixY( &rotation, &rotation, angle ) ;
		john_transform_vector( &path->probeChoice[ side ], &rotation,
			&path->probeChoice[ side ] ) ;
		john_transform_vector( &path->directionChoice[ side ], &rotation,
			&path->directionChoice[ side ] ) ;
		line[ 0 ] = path->start ;
		john_vector_add( &line[ 1 ], &path->start,
			&path->probeChoice[ side ] ) ;
		john_vector_subtract( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
		if( john_path_is_available( line, collisionMask ) != 0 ){
			john_vector_scale( &candidate[ side ],
				&path->directionChoice[ side ], scale ) ;
			score[ side ] = sqrtf( john_vector_length_squared(
				&candidate[ side ] ) ) ;
			john_vector_add( &candidate[ side ], &candidate[ side ],
				&path->start ) ;
		}
	}
	if( score[ 0 ] < 1.0e9F || score[ 1 ] < 1.0e9F ){
		*position = score[ 0 ] < score[ 1 ] ?
			candidate[ 0 ] : candidate[ 1 ] ;
		return 1 ;
	}
	path->index++ ;
	return path->index < path->count ? 0 : -1 ;
}

void MGS00_CharacterUpdateRigInputMagnitude(
	MGS00_CHARACTER *character )
{
	FVECTOR const *input ;
	float magnitude ;

	input = &character->moveInput ;
	if( fabsf( input->vx ) < 0.000001F &&
	    fabsf( input->vy ) < 0.000001F &&
	    fabsf( input->vz ) < 0.000001F ){
		character->moveInputLevel = 0.0F ;
		character->moveInputNeutral = 1 ;
		return ;
	}
	character->moveInputNeutral = 0 ;
	magnitude = sqrtf( input->vx * input->vx + input->vy * input->vy +
		input->vz * input->vz ) * 0x1.024008p-7F ;
	if( magnitude < 0.0F ) magnitude = 0.0F ;
	if( magnitude > 1.0F ) magnitude = 1.0F ;
	character->moveInputLevel = magnitude ;
}

void MGS00_CharacterSetRigInput( MGS00_CHARACTER *character,
	FVECTOR const *input )
{
	character->moveInput.vx = input->vx ;
	character->moveInput.vy = input->vy ;
	character->moveInput.vz = input->vz ;
	MGS00_CharacterUpdateRigInputMagnitude( character ) ;
}

int MGS00_JohnQueueRandomSideFlag( MGS00_JOHN *john,
	u_int stateFlag )
{
	u_long64	modelState ;
	u_int		flags ;

	modelState = john->modelEffect.attachmentFlags ;
	if( ( modelState & 6 ) == 6 ) return 0 ;
	john->resetCounter = 0 ;
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	flags = john->resetCounter ;
	if( ( random_seed & 1 ) != 0 ){
		flags |= ( modelState & 2 ) != 0 ? 8 : 4 ;
	}else{
		flags |= ( modelState & 4 ) != 0 ? 4 : 8 ;
	}
	john->resetCounter = flags ;
	john->stateMachine.signals |= stateFlag ;
	john->damage.base.state.flags |= 0x100 ;
	return 1 ;
}

int MGS00_JohnApproachLinkTarget( MGS00_JOHN *john )

{
	MGS00_JOHN_LINK_TARGET	*range ;
	FVECTOR const			*position ;
	int				index ;

	if( MGS00_JohnLinkTargetIsActive( &john->linkTarget ) == 0 ){
		return 2 ;
	}
	range = &john->linkTarget ;
	index = MGS00_JohnSelectLinkRange( range->distance,
		&john->linkTarget ) ;
	if( ( float )index > 7000.0F ) return 2 ;
	if( john->stateMachine.phases[ 1 ] != 0 ) return 0 ;
	MGS00_JohnLinkTargetGetPosition( &john->linkTarget, &position, 1 ) ;
	if( MGS00_CharacterSetApproachVector( 3000.0F, 900.0F,
		0.7F, 1.0F, &john->character, position ) != 0 ){
		return 1 ;
	}
	return 0 ;
}

int MGS00_JohnCheckLinkReaction( MGS00_JOHN *john )

{
	MGS00_JOHN_LINK_TARGET		*range ;
	MGS00_DAMAGE_OBJECT		*desc ;
	COL_OBJ	*runtime ;
	MGS00_JOHN_DAMAGE			*status ;
	FX_OBJTAG				*tag ;
	u_long64				modelState ;
	u_long64				tagValue ;
	int					trigger ;
	int					special ;
	int					limit ;

	trigger = 0 ;
	special = 0 ;

	int trace = GS_Environment( "GS_TRACE_JOHN_LINK_REACTION" ) != NULL ;
	float roll = -1.0F ;
	float facing = 2.0F ;
	modelState = john->modelEffect.attachmentFlags ;
	if( ( modelState & 6 ) == 6 ) return 0 ;
	range = &john->linkTarget ;
	if( range->distance < 2300.0F && john->frameLimit == 0 ){

		roll = john_state_random_unit() ;
		if( roll < 0.25F ){
			trigger = 1 ;
		}else{
			john->frameLimit = john_state_random() % 250 + 500 ;
		}
	}
	if( trigger == 0 ){
		if( trace ) fprintf( stderr,
			"[john-link-reaction] frame=%u john=%p action=%d state=%d "
			"distance=%.7g gate=%d frame-limit=%d roll=%.7g decision=wait\n",
			ACT_FrameCount, ( void * )john, john->character.currentAction,
			john->stateMachine.currentState, range->distance,
			range->distance < 2300.0F, john->frameLimit, roll ) ;
		return 0 ;
	}
	tagValue = john->linkTarget.tag ;
	tag = FX_ResolveTag( tagValue ) ;
	if( tag == 0 ) return 0 ;
	desc = tag->desc ;
	if( desc == 0 ) return 0 ;
	if( ( desc->state.flags & 0x2000U ) != 0 ) return 1 ;
	runtime = desc->collision ;
	if( runtime == 0 ) return 0 ;

	facing = MGS00_JohnLinkTargetDirectionDot( &john->linkTarget,
		&john->character.worldMatrix.row[ 2 ],
		&john->character.worldMatrix.row[ 3 ] ) ;
	if( facing >= -0.78F ){
		if( trace ) fprintf( stderr,
			"[john-link-reaction] frame=%u john=%p action=%d state=%d "
			"distance=%.7g gate=1 frame-limit=%d roll=%.7g facing=%.7g "
			"decision=facing-block\n", ACT_FrameCount, ( void * )john,
			john->character.currentAction, john->stateMachine.currentState,
			range->distance, john->frameLimit, roll, facing ) ;
		return 0 ;
	}
	limit = COL_GetCurrentHitCount( runtime ) ;
	status = &john->damage ;
	if( ( status->state & 4 ) != 0 && ( modelState & 6 ) == 0 &&
		john_state_random_unit() < 0.8F ){
		special = 1 ;
	}
	if( limit >= ( special != 0 ? 1 : 2 ) ) return 0 ;
	if( special != 0 ){
		john->resetCounter = 16 ;
		john->stateMachine.signals |= 4 ;
	}else{
		MGS00_JohnQueueRandomSideFlag( john, 1 ) ;
	}
	MGS00_JohnTrackLinkHit( &john->linkTarget, john->attackVolume ) ;
	john->frameLimit = john_state_random() % 300 + 500 ;
	if( trace ) fprintf( stderr,
		"[john-link-reaction] frame=%u john=%p action=%d state=%d "
		"distance=%.7g gate=1 frame-limit=%d roll=%.7g facing=%.7g "
		"limit=%d special=%d request=%08x decision=queued\n",
		ACT_FrameCount, ( void * )john, john->character.currentAction,
		john->stateMachine.currentState, range->distance, john->frameLimit,
		roll, facing, limit, special, john->stateMachine.signals ) ;
	return 1 ;
}

int MGS00_JohnResolveZoneMovement( MGS00_JOHN *john )

{
	MGS00_STATE_MACHINE	*machine ;
	COL_ZONE_OBJ		*zoneObject ;
	FVECTOR			*movement ;
	int			result ;
	int			choice ;
	int			side ;
	COL_ZONE_RESULT	zone ;

	int trace = GS_Environment( "GS_TRACE_JOHN_LINK_REACTION" ) != NULL ;
	if( trace ) fprintf( stderr, "[john-zone] frame=%u john=%p stage=begin\n",
		ACT_FrameCount, ( void * )john ) ;
	if( MGS00_JohnLinkTargetIsActive( &john->linkTarget ) == 0 ){
		return 2 ;
	}
	zoneObject = MGS00_JohnLinkTargetZoneObject( &john->linkTarget ) ;
	if( trace ) fprintf( stderr, "[john-zone] frame=%u john=%p stage=zone "
		"object=%p\n", ACT_FrameCount, ( void * )john,
		( void * )zoneObject ) ;
	if( zoneObject == 0 ) return 3 ;
	machine = &john->stateMachine ;
	if( machine->phases[ 1 ] == 0 ){
		choice = john_state_random() % 10 ;
		side = john_state_random() & 1 ;
		if( choice < 5 ){
			john->enemyWork.counterSet0[ 0 ] = COL_LookupZoneId(
				zoneObject, john_state_random() & 1, side ) ;
		}else if( choice < 8 ){
			john->enemyWork.counterSet0[ 0 ] =
				COL_LookupCornerZoneId( zoneObject,
				john_state_random() & 1,
				john_state_random() & 1, side ) ;
		}else{
			john->enemyWork.counterSet0[ 0 ] =
				COL_LookupInnerZoneId( zoneObject,
				john_state_random() & 1, side ) ;
		}
		machine->timers[ 1 ] = 0 ;
		machine->phases[ 1 ] = 1 ;
	}
	movement = &john->character.moveInput ;
	result = COL_ZoneResolveDirection( zoneObject,
		&john->character.worldMatrix, movement, &zone, 0,
		john->enemyWork.counterSet0[ 0 ], 300.0F, 64.0F,
		127.0F, 5000.0F ) ;
	if( trace ) fprintf( stderr, "[john-zone] frame=%u john=%p stage=resolved "
		"result=%d movement=(%.7g,%.7g,%.7g)\n", ACT_FrameCount,
		( void * )john, result, movement->vx, movement->vy, movement->vz ) ;
	if( fabsf( movement->vx ) >= 1.0e-6F ||
		fabsf( movement->vy ) >= 1.0e-6F ||
		fabsf( movement->vz ) >= 1.0e-6F ){
		john->character.moveInputNeutral = 0 ;
		john->character.moveInputLevel =
			MGS00_CharacterMovementBlend( &john->character, movement ) ;
	}
	if( result == 1 ) return 1 ;
	if( result == 2 ) return 2 ;
	machine->timers[ 1 ] += 5 ;
	if( machine->timers[ 1 ] > 9000 ){
		DBG_Printf( "retry\n" ) ;
		machine->phases[ 1 ] = 0 ;
	}
	return 0 ;
}

void MGS00_JohnState04Act( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_STATE_MACHINE		*machine ;
	MGS00_JOHN_DAMAGE		*status ;
	MGS00_JOHN_RANGE_STATE	*rangeState ;
	COL_POLY	*hit ;
	HZD_PLANE	*node ;
	FVECTOR				line[ 3 ] ;
	u_long64			modelState ;
	float				probability ;
	int				result ;
	int				blocked ;

	machine = &john->stateMachine ;
	status = &john->damage ;
	rangeState = &john->rangeState ;
	john->character.moveInputNeutral = 1 ;
	john->character.moveInputLevel = 0.0F ;
	john->character.moveInput.vx = 0.0F ;
	john->character.moveInput.vy = 0.0F ;
	john->character.moveInput.vz = 0.0F ;
	john->character.moveInput.vw = 1.0F ;
	if( machine->elapsedTicks == 0 ) machine->timers[ 2 ] = 0 ;
	if( ( status->state & 2 ) != 0 ){
		MGS00_StateMachineDecide( machine ) ;
		return ;
	}
	if( MGS00_JohnCheckLinkReaction( john ) != 0 ) return ;
	if( ( status->state & 4 ) != 0 ){
		probability = 0.2F ;
		if( MGS00_PlayerWork->timerReset != 0 ) probability = -0.1F ;
		if( MGS00_JohnHasRearObstacle( john ) != 0 &&
			john_state_random_unit() < probability ){
			COL_SetFlags( &john->character.collisionDamage,
				0x00100000U ) ;
			machine->signals |= 0x40 ;
			return ;
		}
	}
	switch( machine->phases[ 0 ] ){
	case 0:
		machine->timers[ 0 ] = 0 ;
		machine->phases[ 0 ] = 1 ;

	case 1:
		if( machine->timers[ 0 ] > 0 ) machine->timers[ 0 ] -= 5 ;
		probability = MGS00_JohnLinkTargetDirectionDot(
			&john->linkTarget,
			&john->character.worldMatrix.row[ 2 ],
			&john->character.worldMatrix.row[ 3 ] ) ;
		if( probability <= 1.0F ){
			if( probability > -0.97F ){
				machine->signals |= 8 ;
			}else if( machine->timers[ 0 ] <= 0 ){
				machine->phases[ 0 ] = 2 ;
			}
		}
		break ;
	case 2:
		john->movementConfig.height = 0.5F ;
		john->movementConfig.weight = 1.1F ;
		machine->phases[ 0 ] = 3 ;
		machine->phases[ 1 ] = 0 ;

	case 3:
		result = MGS00_JohnResolveZoneMovement( john ) ;
		if( result == 2 ){
			MGS00_StateMachineDecide( machine ) ;
			return ;
		}
		if( result == 1 ){
			machine->phases[ 0 ] = 1 ;
			machine->timers[ 0 ] = john_state_random() % 400 + 800 ;
		}else if( result == 3 ){
			machine->phases[ 0 ] = 5 ;
		}
		break ;
	case 4:
		break ;
	case 5:
		john->movementConfig.height = 1.2F ;
		john->movementConfig.weight = 2.2F ;
		machine->phases[ 0 ] = 6 ;
		machine->phases[ 1 ] = 0 ;

	case 6:
		machine->signals |= 0x10 ;
		result = MGS00_JohnApproachLinkTarget( john ) ;
		if( result == 1 ){
			machine->phases[ 0 ] = 7 ;
			machine->timers[ 0 ] = john_state_random() % 400 + 700 ;
		}else if( result == 2 ){
			MGS00_StateMachineDecide( machine ) ;
			return ;
		}
		break ;
	case 7:
		machine->timers[ 0 ] -= 5 ;
		if( machine->timers[ 0 ] <= 0 ) machine->phases[ 0 ] = 5 ;
		break ;
	}
	if( MGS00_JohnChooseReactionDirection( 0.4F, john, 0 ) != 0 ){
		MGS00_StateMachineRequest( machine, MGS00_JOHN_STATE_STEER, MGS00_JOHN_ACTION_STEER_MOVE, 1 ) ;
		return ;
	}
	if( GS_Environment( "GS_TRACE_JOHN_LINK_REACTION" ) != NULL ){
		fprintf( stderr, "[john-state4] frame=%u john=%p stage=post-direction "
			"substate=%d\n", ACT_FrameCount, ( void * )john,
			machine->phases[ 0 ] ) ;
	}
	modelState = john->modelEffect.attachmentFlags ;
	if( ( modelState & 1 ) != 0 ){
		MGS00_MakeYawDirection(
			john_state_random_unit() * 2.0F - 1.0F,
			&john->linkTarget.direction ) ;
		rangeState->steeringSource = john->linkTarget.direction ;
		MGS00_StateMachineRequest( machine, MGS00_JOHN_STATE_STEER_2, MGS00_JOHN_ACTION_STEER_MOVE, 1 ) ;
		return ;
	}
	if( ( john->debugId * 5 ) % 300 ==
		( int )( john_enemy_manager()->tickCount % 300 ) ){
		if( GS_Environment( "GS_TRACE_JOHN_LINK_REACTION" ) != NULL ){
			fprintf( stderr, "[john-state4] frame=%u john=%p stage=relink\n",
				ACT_FrameCount, ( void * )john ) ;
		}
		if( MGS00_JohnTryLinkTarget( 6000.0F, &john->linkTarget,
			&john->character.worldMatrix.row[ 3 ],
			&john->character.worldMatrix.row[ 2 ],
			1, 0 ) != 0 ){
			MGS00_StateMachineDecide( machine ) ;
			return ;
		}
	}
	machine->timers[ 2 ] -= 5 ;
	if( machine->timers[ 2 ] > 0 ) return ;
	machine->timers[ 2 ] = ( john->debugId & 7 ) * 30 + 250 ;
	if( ( modelState & 6 ) == 6 ) return ;
	if( GS_Environment( "GS_TRACE_JOHN_LINK_REACTION" ) != NULL ){
		fprintf( stderr, "[john-state4] frame=%u john=%p stage=line-check\n",
			ACT_FrameCount, ( void * )john ) ;
	}
	line[ 0 ].vx = john->character.worldMatrix.m[ 3 ][ 0 ] ;
	line[ 0 ].vy = john->character.worldMatrix.m[ 3 ][ 1 ] ;
	line[ 0 ].vz = john->character.worldMatrix.m[ 3 ][ 2 ] ;
	line[ 0 ].vw = john->character.worldMatrix.m[ 3 ][ 3 ] ;
	line[ 1 ].vx = line[ 0 ].vx +
		john->character.worldMatrix.m[ 2 ][ 0 ] * 1800.0F ;
	line[ 1 ].vy = line[ 0 ].vy +
		john->character.worldMatrix.m[ 2 ][ 1 ] * 1800.0F ;
	line[ 1 ].vz = line[ 0 ].vz +
		john->character.worldMatrix.m[ 2 ][ 2 ] * 1800.0F ;
	line[ 1 ].vw = 1.0F ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	hit = COL_LineCheck( line, 0, 0 ) ;
	if( GS_Environment( "GS_TRACE_JOHN_LINK_REACTION" ) != NULL ){
		fprintf( stderr, "[john-state4] frame=%u john=%p stage=line-done "
			"hit=%p\n", ACT_FrameCount, ( void * )john, ( void * )hit ) ;
	}
	blocked = 0 ;
	if( hit != 0 ){
		if( ( hit->mask & 0x10000000U ) != 0 ){
			blocked = 1 ;
		}else if( ( hit->mask & 0x20000000U ) != 0 ){
			node = hit->treeNode ;
			if( node != 0 && ( node->flags2 & 1 ) != 0 ) blocked = 1 ;
		}
	}
	if( blocked != 0 ) MGS00_JohnQueueRandomSideFlag( john, 2 ) ;
}

void MGS00_MakeYawDirection( float angle,
	FVECTOR *direction )
{
	FMATRIX matrix ;

	memset( &matrix, 0, sizeof( matrix ) ) ;
	matrix.m[ 0 ][ 0 ] = 1.0F ;
	matrix.m[ 1 ][ 1 ] = 1.0F ;
	matrix.m[ 2 ][ 2 ] = 1.0F ;
	matrix.m[ 3 ][ 3 ] = 1.0F ;
	MT_RotMatrixY( &matrix, &matrix, angle * 3.1415927F ) ;
	direction->vx = matrix.m[ 2 ][ 0 ] ;
	direction->vy = matrix.m[ 2 ][ 1 ] ;
	direction->vz = matrix.m[ 2 ][ 2 ] ;
	direction->vw = matrix.m[ 2 ][ 3 ] ;
}

int MGS00_JohnChooseReactionDirection( float chance, MGS00_JOHN *john,
	int randomDirection )
{
	MGS00_JOHN_RANGE_STATE	*rangeState ;
	FVECTOR				direction ;
	float				lengthSquared ;
	float				inverse ;
	float				angle ;

	if( MGS00_PlayerWork == 0 || MGS00_PlayerWork->character.actor.handle == 0 ){
		return 0 ;
	}
	if( MGS00_PlayerWork->timerReset != 1 ) return 0 ;
	if( !( john_state_random_unit() < chance ) ) return 0 ;
	if( randomDirection != 0 ){
		angle = ( john_state_random_unit() * 2.0F - 1.0F ) *
			3.1415927F ;
		{
			FMATRIX matrix ;

			memset( &matrix, 0, sizeof( matrix ) ) ;
			matrix.m[ 0 ][ 0 ] = 1.0F ;
			matrix.m[ 1 ][ 1 ] = 1.0F ;
			matrix.m[ 2 ][ 2 ] = 1.0F ;
			matrix.m[ 3 ][ 3 ] = 1.0F ;
			MT_RotMatrixY( &matrix, &matrix, angle ) ;
			direction.vx = matrix.m[ 2 ][ 0 ] ;
			direction.vy = matrix.m[ 2 ][ 1 ] ;
			direction.vz = matrix.m[ 2 ][ 2 ] ;
			direction.vw = matrix.m[ 2 ][ 3 ] ;
		}
	}else{
		direction.vx = john->character.worldMatrix.m[ 3 ][ 0 ] -
			MGS00_PlayerPosition->vx ;
		direction.vy = john->character.worldMatrix.m[ 3 ][ 1 ] -
			MGS00_PlayerPosition->vy ;
		direction.vz = john->character.worldMatrix.m[ 3 ][ 2 ] -
			MGS00_PlayerPosition->vz ;
		direction.vw = john->character.worldMatrix.m[ 3 ][ 3 ] -
			MGS00_PlayerPosition->vw ;
		if( fabsf( direction.vx ) >= 1.0e-6F ||
			fabsf( direction.vy ) >= 1.0e-6F ||
			fabsf( direction.vz ) >= 1.0e-6F ){
			lengthSquared = direction.vx * direction.vx +
				direction.vy * direction.vy +
				direction.vz * direction.vz ;
			if( lengthSquared > 1.0e-12F ){
				inverse = 1.0F / sqrtf( lengthSquared ) ;
				direction.vx *= inverse ;
				direction.vy *= inverse ;
				direction.vz *= inverse ;
				direction.vw *= inverse ;
			}
		}
	}
	rangeState = &john->rangeState ;
	rangeState->steeringSource = direction ;
	return 1 ;
}

int MGS00_JohnTrackLinkHit( MGS00_JOHN_LINK_TARGET *target,
	MGS00_ATTACK_VOLUME *attack )
{
	FX_OBJTAG			*tag ;
	MGS00_DAMAGE_OBJECT	*desc ;
	COL_OBJ				*collision ;
	u_long64			value ;

	value = target->tag ;
	if( !FX_ObjTagIsValid( value ) ){
		target->tag = 0 ;
		return 0 ;
	}
	tag = FX_ResolveTag( value ) ;
	desc = tag->desc ;
	if( desc == 0 ) return 0 ;
	collision = desc->collision ;
	if( collision == 0 || collision->hit_history == 0 ) return 0 ;
	COL_AddHitHistoryEntry( collision,
		attack->collision.handle ) ;
	return 1 ;
}

int MGS00_JohnSelectLinkRange( float distance,
	MGS00_JOHN_LINK_TARGET *target )
{
	MGS00_JOHN_LINK_TARGET	*range ;

	range = target ;
	if( distance < range->threshold[ 0 ] ) return 0 ;
	if( distance < range->threshold[ 1 ] ) return 1 ;
	if( distance < range->threshold[ 2 ] ) return 2 ;
	if( distance < range->threshold[ 3 ] ) return 3 ;
	return 4 ;
}

void MGS00_JohnState02Act( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_STATE_MACHINE	*machine ;

	machine = &john->stateMachine ;
	if( machine->phases[ 0 ] == 0 ){
		machine->phases[ 0 ] = 1 ;
		machine->stateCommand = 5 ;
	}
}

void MGS00_JohnState02Decide( MGS00_CHARACTER *ownerContext, int *state,
	int *action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
	*state = 0 ;
	*action = 0 ;
}

void MGS00_JohnState02Exit( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
	( void )state ;
	( void )action ;
}

void MGS00_JohnStateEnterDefault( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
}

void MGS00_JohnState00Act( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_STATE_MACHINE	*machine ;
	MGS00_JOHN_DAMAGE	*status ;

	machine = &john->stateMachine ;
	if( machine->phases[ 0 ] == 0 ){
		machine->phases[ 0 ]++ ;
		random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
		machine->timers[ 0 ] = random_seed % 120 + 80 ;
	}else if( machine->phases[ 0 ] == 1 ){
		if( ( MGS00_PlayerWork->stateFlags & 1 ) != 0 ) return ;
		status = &john->damage ;
		if( ( status->state & 2 ) != 0 ) return ;
		machine->timers[ 0 ] -= 5 ;
		if( machine->timers[ 0 ] <= 0 ){
			MGS00_JohnTryLinkTarget( 6000.0F, &john->linkTarget,
				&john->character.worldMatrix.row[ 3 ],
				&john->character.worldMatrix.row[ 2 ], 1, 0 ) ;
			MGS00_StateMachineRequest( machine, MGS00_JOHN_STATE_APPROACH, MGS00_JOHN_ACTION_MOVE_04, 1 ) ;
		}
	}
}

void MGS00_JohnStateDecideNone( MGS00_CHARACTER *ownerContext, int *state,
	int *action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
	*state = 0 ;
	*action = 0 ;
}

void MGS00_JohnStateExitDefault( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
	( void )state ;
	( void )action ;
}

void MGS00_JohnThinkDeathAct( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
}

void MGS00_JohnThinkDeathDecide( MGS00_CHARACTER *ownerContext, int *state,
	int *action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	DBG_Printf( "death think: branch (%d) (%d)\n", john->debugId,
		ACT_TimerFrameCount ) ;
	*state = 8 ;
	*action = 17 ;
}

void MGS00_JohnThinkDeathExit( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
	( void )state ;
	( void )action ;
}

void MGS00_JohnThinkIdleAct( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	if( john->stateMachine.phases[ 0 ] == 0 ){
		DBG_Printf( "idle think first frame (%d) (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
		john->stateMachine.phases[ 0 ] = 1 ;
	}
}

void MGS00_JohnThinkIdleDecide( MGS00_CHARACTER *ownerContext, int *state,
	int *action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	DBG_Printf( "idle think: branch (%d) (%d)\n", john->debugId,
		ACT_TimerFrameCount ) ;
	*state = 2 ;
	*action = 3 ;
	john->character.flags &= ~MGS00_CHAR_RADIUS_LOCK ;
}

void MGS00_JohnThinkIdleExit( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )state ;
	( void )action ;
	DBG_Printf( "idle think: exit (%d) (%d)\n", john->debugId,
		ACT_TimerFrameCount ) ;
	john->damage.base.state.flags &= ~4U ;
}

void MGS00_JohnState01Act( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
}

void MGS00_JohnState01Decide( MGS00_CHARACTER *ownerContext, int *state,
	int *action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_JOHN_LINK_TARGET	*range ;

	range = &john->linkTarget ;
	if( MGS00_JohnSelectLinkRange( range->distance,
		&john->linkTarget ) < 2 ){
		*state = 4 ;
		*action = 5 ;
	}else{
		*state = 0 ;
		*action = 0 ;
	}
}

void MGS00_JohnState01Exit( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_CHARACTER_CONFIG const	*config ;

	( void )state ;
	( void )action ;
	config = john->character.config ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionDamage, config->hitCount ) ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionSensor, config->hitCount ) ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionBody, config->hitCount ) ;
}

void MGS00_JohnThinkDamageAct( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	if( john->stateMachine.elapsedTicks == 0 ){
		john->damage.base.state.flags |= 0x200 ;
		john->character.collisionDamage.flags &= ~0x80000U ;
	}
}

void MGS00_JohnThinkDamageDecide( MGS00_CHARACTER *ownerContext, int *state,
	int *action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	DBG_Printf( "damage think: branch : %d : (%d)\n", john->debugId,
		ACT_TimerFrameCount ) ;
	if( ( john->damage.base.state.flags & 0x70000000U ) != 0 ){
		*state = 6 ;
		*action = 14 ;
	}else{
		*state = 0 ;
		*action = 0 ;
	}
}

void MGS00_JohnThinkDamageExit( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_JOHN_DAMAGE	*status ;
	MGS00_CHARACTER_CONFIG const	*config ;
	int			i ;

	status = &john->damage ;
	DBG_Printf( "damage think: exit (%d) (%d)  next:%d nextcom:%d\n", john->debugId,
		ACT_TimerFrameCount, state, action ) ;
	if( state != MGS00_JOHN_STATE_DAMAGE ){
		if( GS_Environment( "GS_TRACE_JOHN_COUNT" ) != NULL &&
		    john->rangeState.runtime.contactReactionCount > 0 )
			fprintf( stderr, "[jcount] frame=%u RESET (was %d) exitState=%d next=%d\n",
				ACT_FrameCount, john->rangeState.runtime.contactReactionCount, state, action ) ;
		john->rangeState.runtime.contactReactionCount = 0 ;
		if( ( status->base.state.flags & 0x38 ) != 0 ){
			if( status->lethalHitSource == 1 ){
				MGS00_PlayerWork->inputState.killCount++ ;
			}
			DBG_Printf( "damage exit @ death (%d) (%d)\n", john->debugId,
				ACT_TimerFrameCount ) ;
			MGS00_JohnDisableDamageCollision( john ) ;
		}else{
			MGS00_JohnEnableDamageCollision( john ) ;
			if( ( status->state & 2 ) == 0 ){
				MGS00_JohnTryLinkCandidate( &john->linkTarget,
					&john->character.worldMatrix.row[ 3 ],
					&john->character.worldMatrix.row[ 2 ],
					john->rangeState.runtime.effectTag, 0 ) ;
			}
		}
		john->character.collisionDamage.ignoredAttackAttributes = 0 ;
		john->linkTarget.commands = MGS00_JohnCommands ;
		john->character.collisionDamage.flags &= ~0x4000U ;
	}
	config = john->character.config ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionDamage, config->hitCount ) ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionSensor, config->hitCount ) ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionBody, config->hitCount ) ;
	john->rangeState.runtime.historyCursor = 0 ;
	for( i = 0 ; i < 4 ; i++ ){
		john->rangeState.runtime.historyVariantIds[ i ] = 0 ;
		john->rangeState.runtime.historyCollisionHandles[ i ] = 0 ;
		john->rangeState.runtime.historyAttackAttributes[ i ] = 0 ;
		john->rangeState.runtime.historyAttackSubAttributes[ i ] = 0 ;
	}
	status->base.state.flags &= ~0x200U ;
	john->character.flags &= ~MGS00_CHAR_AUX_COLLISION ;
	john->character.groundLockB = 0 ;
}

void MGS00_JohnState04Decide( MGS00_CHARACTER *ownerContext, int *state,
	int *action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
	*state = 0 ;
	*action = 0 ;
}

void MGS00_JohnState04Exit( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
	( void )state ;
	( void )action ;
}

void MGS00_JohnState09Act( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_STATE_MACHINE	*machine ;

	machine = &john->stateMachine ;
	if( machine->elapsedTicks == 0 ){
		john->movementConfig.distance = 60.0F ;
		john->movementConfig.scale = 1.5F ;
		john->movementConfig.height = 0.7F ;
		john->movementConfig.weight = 1.5F ;
		john->movementConfig.minimumBlend = 0.05F ;
		john->movementConfig.maximumBlend = 0.1F ;
		john->damage.base.state.flags |= 0x100 ;
	}
	switch( machine->phases[ 0 ] ){
	case 0:
		machine->stateCommand = 2 ;
		MGS00_JohnTrackLinkHit( &john->linkTarget,
			john->attackVolume ) ;
		machine->phases[ 0 ]++ ;
		break ;
	case 1:
		MGS00_JohnTrackLinkHit( &john->linkTarget,
			john->attackVolume ) ;
		if( machine->actionResponse != 4 && machine->actionResponse != 1 ){
			break ;
		}
		machine->phases[ 0 ]++ ;
		random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
		machine->timers[ 0 ] = random_seed % 120 + 70 ;
		break ;
	case 2:
		MGS00_JohnTrackLinkHit( &john->linkTarget,
			john->attackVolume ) ;
		machine->timers[ 0 ] -= 5 ;
		if( machine->timers[ 0 ] <= 0 ){
			MGS00_StateMachineDecide( machine ) ;
		}
		break ;
	}
}

void MGS00_JohnState11Act( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_STATE_MACHINE	*machine ;

	machine = &john->stateMachine ;
	if( machine->elapsedTicks == 0 ){
		john->movementConfig.distance = 60.0F ;
		john->movementConfig.scale = 1.5F ;
		john->movementConfig.height = 0.7F ;
		john->movementConfig.weight = 1.5F ;
		john->movementConfig.minimumBlend = 0.05F ;
		john->movementConfig.maximumBlend = 0.1F ;
		john->damage.base.state.flags |= 0x100 ;
	}
	switch( machine->phases[ 0 ] ){
	case 0:
		machine->stateCommand = 2 ;
		machine->phases[ 0 ]++ ;
		break ;
	case 1:
		if( machine->actionResponse != 4 && machine->actionResponse != 1 ){
			break ;
		}
		machine->phases[ 0 ]++ ;
		random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
		machine->timers[ 0 ] = random_seed % 20 + 50 ;
		break ;
	case 2:
		machine->timers[ 0 ] -= 5 ;
		if( machine->timers[ 0 ] <= 0 ){
			MGS00_StateMachineDecide( machine ) ;
		}
		break ;
	}
}

void MGS00_JohnState10Act( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_STATE_MACHINE	*machine ;

	machine = &john->stateMachine ;
	if( machine->elapsedTicks == 0 ){
		john->movementConfig.distance = 60.0F ;
		john->movementConfig.scale = 1.5F ;
		john->movementConfig.height = 0.2F ;
		john->movementConfig.weight = 1.5F ;
		john->movementConfig.minimumBlend = 0.05F ;
		john->movementConfig.maximumBlend = 0.1F ;
		john->damage.base.state.flags |= 0x100 ;
	}
	switch( machine->phases[ 0 ] ){
	case 0:
		DBG_Printf( "sent combo start message (%d)\n",
			ACT_TimerFrameCount ) ;
		machine->stateCommand = 3 ;
		MGS00_JohnTrackLinkHit( &john->linkTarget,
			john->attackVolume ) ;
		machine->phases[ 0 ]++ ;
		break ;
	case 1:
		MGS00_JohnTrackLinkHit( &john->linkTarget,
			john->attackVolume ) ;
		if( machine->actionResponse != 4 && machine->actionResponse != 1 ){
			break ;
		}
		machine->phases[ 0 ]++ ;
		random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
		machine->timers[ 0 ] = random_seed % 120 + 70 ;
		break ;
	case 2:
		MGS00_JohnTrackLinkHit( &john->linkTarget,
			john->attackVolume ) ;
		machine->timers[ 0 ] -= 5 ;
		if( machine->timers[ 0 ] <= 0 ){
			MGS00_StateMachineDecide( machine ) ;
		}
		break ;
	}
}

void MGS00_JohnState09Decide( MGS00_CHARACTER *ownerContext, int *state,
	int *action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_JOHN_LINK_TARGET	*range ;

	range = &john->linkTarget ;
	if( MGS00_JohnSelectLinkRange( range->distance,
		&john->linkTarget ) < 2 ){
		*state = 4 ;
		*action = 5 ;
	}else{
		*state = 0 ;
		*action = 0 ;
	}
}

void MGS00_JohnState09Exit( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_CHARACTER_CONFIG const	*config ;

	( void )state ;
	( void )action ;
	config = john->character.config ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionDamage, config->hitCount ) ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionSensor, config->hitCount ) ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionBody, config->hitCount ) ;
	john->frameLimit = 0 ;
	john->resetCounter = 0 ;
	john->resetValue = 0.0F ;
	john->damage.base.state.flags &= ~0x100U ;
}

void MGS00_JohnThinkKnockdownAct( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	if( john->stateMachine.elapsedTicks == 0 ){
		john->character.groundLockB = 1 ;
	}
}

void MGS00_JohnThinkKnockdownDecide( MGS00_CHARACTER *ownerContext, int *state,
	int *action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	DBG_Printf( "knockdown think: branch : %d : (%d)\n", john->debugId,
		john_enemy_manager()->tickCount ) ;
	*state = 0 ;
	*action = 0 ;
}

void MGS00_JohnThinkKnockdownExit( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_JOHN_DAMAGE	*status ;
	int			i ;

	( void )state ;
	( void )action ;
	status = &john->damage ;
	DBG_Printf( "knockdown think: exit : %d : (%d)\n", john->debugId,
		john_enemy_manager()->tickCount ) ;
	if( ( status->base.state.flags & 0x38 ) != 0 ){
		DBG_Printf( "%d : knockdown cleanup @ death (%d)\n", john->debugId,
			john_enemy_manager()->tickCount ) ;
		MGS00_JohnDisableDamageCollision( john ) ;
	}else{
		MGS00_JohnEnableDamageCollision( john ) ;
	}
	MGS00_CharacterEnableBodyCollision( &john->character ) ;
	DBG_Printf( "ThinkDownEnd : damage info reset (%d) (%d)\n", john->debugId,
		ACT_TimerFrameCount ) ;
	john->rangeState.runtime.historyCursor = 0 ;
	for( i = 0 ; i < 4 ; i++ ){
		john->rangeState.runtime.historyVariantIds[ i ] = 0 ;
		john->rangeState.runtime.historyCollisionHandles[ i ] = 0 ;
		john->rangeState.runtime.historyAttackAttributes[ i ] = 0 ;
		john->rangeState.runtime.historyAttackSubAttributes[ i ] = 0 ;
	}
	status->base.state.flags &= ~0x200U ;
	status->base.state.flags &= ~0xc0U ;
	status->base.state.flags &= ~0x70000000U ;
	status->base.state.flags &= ~0x2800U ;
	john->character.flags &= ~MGS00_CHAR_AUX_COLLISION ;
	status->base.state.hitSuppressionTime = 0 ;
	status->base.state.flags &= ~MGS00_DAMAGE_HIT_SUPPRESSED ;
	john->linkTarget.commands = MGS00_JohnCommands ;
	status->base.state.hitSuppressionTime = 0 ;
	status->base.state.flags &= ~MGS00_DAMAGE_HIT_SUPPRESSED ;
	john->character.groundLockB = 0 ;
}

void MGS00_JohnThinkApproachAct( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_STATE_MACHINE		*machine ;
	MGS00_JOHN_DAMAGE		*status ;
	MGS00_JOHN_LINK_TARGET	*range ;
	MGS00_JOHN_PATH			*path ;
	FVECTOR const			*targetPosition ;
	FVECTOR				*movePosition ;
	FVECTOR				start ;
	FVECTOR				end ;
	FVECTOR				line[ 3 ] ;
	u_long64			modelState ;
	float				height ;
	float				distanceSquared ;
	int				result ;

	machine = &john->stateMachine ;
	status = &john->damage ;
	if( ( status->state & 2 ) != 0 ){
		MGS00_StateMachineDecide( machine ) ;
		return ;
	}
	if( machine->actionResponse == 1 ){
		DBG_Printf( "received end message, leaving approach A\n" ) ;
		MGS00_StateMachineDecide( machine ) ;
		return ;
	}
	machine->signals |= 0x30 ;
	path = &john->path ;
	movePosition = &john->pathPosition ;
	switch( machine->phases[ 0 ] ){
	case 0:
		machine->timers[ 1 ] = 0 ;
		if( MGS00_JohnLinkTargetGetPosition( &john->linkTarget,
			&targetPosition, 1 ) == 0 ){
			DBG_Printf( "no opponent, leaving approach A\n" ) ;
			MGS00_StateMachineDecide( machine ) ;
			return ;
		}
		start = john->character.worldMatrix.row[ 3 ] ;
		end = *targetPosition ;
		height = john->character.motion->rootHeight * 0.6F ;
		start.vy -= height ;
		end.vy -= height ;
		start.vw = 1.0F ;
		end.vw = 1.0F ;
		MGS00_JohnPathInit( 4000.0F, path, &start, &end, 1, 8 ) ;
		machine->phases[ 0 ] = 1 ;

	case 1:
		result = MGS00_JohnPathAdvance( path, movePosition,
			MGS00_JOHN_PATH_COLLISION_MASK ) ;
		if( result < 0 ){
			DBG_Printf( "dead end\n" ) ;
			MGS00_StateMachineDecide( machine ) ;
			return ;
		}
		if( result == 1 ){
			machine->phases[ 0 ] = 2 ;
			machine->timers[ 0 ] = ( john->debugId & 7 ) * 5 + 250 ;
		}
		break ;
	case 2:
		machine->timers[ 0 ] -= 5 ;
		if( machine->timers[ 0 ] <= 0 ){
			machine->phases[ 0 ] = 0 ;
			break ;
		}
		line[ 0 ] = *movePosition ;
		line[ 1 ] = john->character.worldMatrix.row[ 3 ] ;
		john_vector_subtract( &line[ 2 ], &line[ 0 ], &line[ 1 ] ) ;
		distanceSquared = john_vector_length_squared( &line[ 2 ] ) ;
		if( distanceSquared < 2250000.0F ) machine->phases[ 0 ] = 0 ;
		break ;
	}
	MGS00_CharacterSetApproachVector( -1.0F, 0.0F, 0.0F, 1.0F,
		&john->character, movePosition ) ;
	machine->timers[ 1 ] -= 5 ;
	if( machine->timers[ 1 ] <= 0 ){
		machine->timers[ 1 ] = ( john->debugId & 7 ) * 20 + 150 ;
		modelState = john->modelEffect.attachmentFlags ;
		if( ( modelState & 6 ) != 6 ){
			line[ 0 ] = john->character.worldMatrix.row[ 3 ] ;
			john_vector_scale( &line[ 1 ], &john->character.worldMatrix.row[ 2 ], 1700.0F ) ;
			john_vector_add( &line[ 1 ], &line[ 1 ], &line[ 0 ] ) ;
			line[ 1 ].vw = 1.0F ;
			john_vector_subtract( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
			if( john_line_is_blocked( line, 0 ) != 0 ){
				MGS00_JohnQueueRandomSideFlag( john, 2 ) ;
			}
		}
	}
	if( MGS00_JohnLinkTargetIsActive( &john->linkTarget ) == 0 ){
		DBG_Printf( "no opponent, leaving approach B\n" ) ;
		MGS00_StateMachineDecide( machine ) ;
		return ;
	}
	range = &john->linkTarget ;
	if( MGS00_JohnSelectLinkRange( range->distance,
		&john->linkTarget ) < 2 ){
		MGS00_StateMachineRequest( machine, MGS00_JOHN_STATE_LINK_REACTION, MGS00_JOHN_ACTION_LINK_REACTION, 1 ) ;
		machine->flags |= MGS00_SM_REQUEST_LOCKED ;
	}
}

void MGS00_JohnThinkApproachDecide( MGS00_CHARACTER *ownerContext, int *state,
	int *action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
	*state = 0 ;
	*action = 0 ;
}

void MGS00_JohnThinkApproachExit( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
	( void )state ;
	( void )action ;
}

void MGS00_JohnThinkSteerDecide( MGS00_CHARACTER *ownerContext, int *state,
	int *action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
	*state = 0 ;
	*action = 0 ;
}

void MGS00_JohnThinkSteerExit( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
	( void )state ;
	( void )action ;
}

void MGS00_JohnThinkGuardAct( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_STATE_MACHINE	*machine ;
	MGS00_CHARACTER_CONFIG const	*config ;
	COL_OBJ	*linked ;
	int			base ;

	machine = &john->stateMachine ;
	if( machine->elapsedTicks == 0 ){
		config = john->character.config ;
		COL_SetHitPriority( config->collisionDuration,
			&john->character.collisionDamage, config->hitCount ) ;
		COL_SetHitPriority( config->collisionDuration,
			&john->character.collisionSensor, config->hitCount ) ;
		COL_SetHitPriority( config->collisionDuration,
			&john->character.collisionBody, config->hitCount ) ;
		john->damage.base.state.flags =
			( john->damage.base.state.flags & ~0xc0U ) | 0x40U ;
		base = 180 ;
		if( COL_IsHandleValid( john->rangeState.runtime.committedCollisionHandle ) ){
			linked = COL_ResolveHandle(
				john->rangeState.runtime.committedCollisionHandle ) ;
			if( ( linked->attackSubAttributes & 0x80 ) != 0 ){
				DBG_Printf( "guarding longer (%d) (%d)\n",
					john->debugId, ACT_TimerFrameCount ) ;
				base = 300 ;
			}
		}
		random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
		machine->timers[ 1 ] = random_seed % 70 + base ;
		DBG_Printf( "guard think first frame (%d) (%d)\n", john->debugId,
			ACT_TimerFrameCount ) ;
	}
	if( machine->phases[ 0 ] == 0 ){
		machine->signals |= 0x40 ;
		machine->timers[ 1 ] -= 5 ;
		if( machine->timers[ 1 ] <= 0 ){
			machine->phases[ 0 ]++ ;
		}
	}
}

void MGS00_JohnThinkGuardDecide( MGS00_CHARACTER *ownerContext, int *state,
	int *action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_JOHN_LINK_TARGET	*range ;

	DBG_Printf( "guard think: branch : %d : (%d)\n", john->debugId,
		ACT_TimerFrameCount ) ;
	range = &john->linkTarget ;
	if( MGS00_JohnSelectLinkRange( range->distance,
		&john->linkTarget ) < 2 ){
		*state = 4 ;
		*action = 5 ;
	}else{
		*state = 0 ;
		*action = 0 ;
	}
}

void MGS00_JohnThinkGuardExit( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	int	i ;

	DBG_Printf( "guard think: exit (%d) (%d)  next:%d nextcom:%d\n", john->debugId,
		ACT_TimerFrameCount, state, action ) ;
	if( state != MGS00_JOHN_STATE_GUARD ){
		john->rangeState.runtime.burstReactionCount = 0 ;
		john->rangeState.runtime.historyCursor = 0 ;
		for( i = 0 ; i < 4 ; i++ ){
			john->rangeState.runtime.historyVariantIds[ i ] = 0 ;
			john->rangeState.runtime.historyCollisionHandles[ i ] = 0 ;
			john->rangeState.runtime.historyAttackAttributes[ i ] = 0 ;
			john->rangeState.runtime.historyAttackSubAttributes[ i ] = 0 ;
		}
	}
	john->damage.base.state.flags &= ~0xc0U ;
}

void MGS00_JohnState15Act( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
}

void MGS00_JohnState15Decide( MGS00_CHARACTER *ownerContext, int *state,
	int *action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
	*state = 0 ;
	*action = 0 ;
}

void MGS00_JohnState15Exit( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )state ;
	( void )action ;
	john->character.flags &= ~MGS00_CHAR_RADIUS_LOCK ;
	john->character.flags &= ~MGS00_CHAR_JUMPING ;
	john->character.verticalSpeed = 24.5F ;
	john->character.groundBlocked = 0 ;
}

void MGS00_JohnThinkGrabbedEnter( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	FX_ObjTagDispatch( john->rangeState.runtime.effectTag, 6,
		&john->character.fxTag, NULL, NULL, NULL ) ;
	COL_SetSphereRadius( 150.0F, &john->character.collisionBody ) ;
	COL_SetSphereRadius( 150.0F, &john->character.collisionSensor ) ;
}

void MGS00_JohnThinkGrabbedAct( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
}

void MGS00_JohnThinkGrabbedDecide( MGS00_CHARACTER *ownerContext, int *state,
	int *action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	DBG_Printf( "normal-grabbed think: branch : %d : (%d)\n", john->debugId,
		ACT_TimerFrameCount ) ;
	*state = 0 ;
	*action = 0 ;
}

void MGS00_JohnThinkGrabbedExit( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_CHARACTER_CONFIG const	*config ;
	MGS00_JOHN_DAMAGE	*status ;
	COL_OBJ			*cameraCollision ;
	AN_MODEL		*model ;
	u_long64		modelState ;

	DBG_Printf( "normal-grabbed think: exit (%d) (%d)  next:%d nextcom:%d\n", john->debugId,
		ACT_TimerFrameCount, state, action ) ;
	if( action != MGS00_JOHN_ACTION_HELD ){
		model = john->character.model ;
		if( john->tail.poseCopyHandle != 0 ){
			MGS00_CopyModelPoseAndDestroy( john->tail.poseCopyHandle,
				model->worldMats ) ;
			john->tail.poseCopyHandle = 0 ;
		}
		if( model != 0 ){
			model->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
		}
		MGS00_AttachModelEffect( john->tail.swordEffect[ 0 ],
			john->tail.model[ 0 ], model, model->worldMats + 14 ) ;
		MGS00_AttachModelEffect( john->tail.swordEffect[ 1 ],
			john->tail.model[ 1 ], model, model->worldMats + 9 ) ;
		john->tail.swordVisible1 = 0 ;
		john->tail.swordVisible0 = 0 ;
		modelState = john->modelEffect.attachmentFlags ;
		john->tail.swordVisible1 = ( modelState & 2 ) != 0 ? -1 : 0 ;
		john->tail.swordVisible0 = ( modelState & 4 ) != 0 ? -1 : 0 ;
	}
	config = john->character.config ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionDamage, config->hitCount ) ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionSensor, config->hitCount ) ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionBody, config->hitCount ) ;
	CAM_TargetResetBinding( &john->cameraTarget ) ;
	cameraCollision = &john->cameraTarget.hitSource ;
	cameraCollision->frame_flags &= ~COL_FRAME_DISABLED ;
	status = &john->damage ;
	status->base.state.flags &= ~0x400U ;
	john->character.collisionDamage.frame_flags &= ~1U ;
	COL_SetFlags( &john->character.collisionDamage, 2 ) ;
	john->cameraTarget.positionOffset.vx = 0.0F ;
	john->cameraTarget.positionOffset.vy = 0.0F ;
	john->cameraTarget.positionOffset.vz = 0.0F ;
	john->cameraTarget.positionOffset.vw = 1.0F ;
	CAM_TargetBuildRotationMatrix( 0.0F, 0.0F, 0.0F,
		&john->cameraTarget ) ;
	if( john->character.collisionDamage.saved_target_handle != 0 ){
		john->character.collisionDamage.target_handle =
			john->character.collisionDamage.saved_target_handle ;
		john->character.collisionDamage.saved_target_handle = 0 ;
	}
	if( cameraCollision->saved_target_handle != 0 ){
		cameraCollision->target_handle = cameraCollision->saved_target_handle ;
		cameraCollision->saved_target_handle = 0 ;
	}
	if( john->character.collisionBody.saved_target_handle != 0 ){
		john->character.collisionBody.target_handle =
			john->character.collisionBody.saved_target_handle ;
		john->character.collisionBody.saved_target_handle = 0 ;
	}
	if( john->character.collisionSensor.saved_target_handle != 0 ){
		john->character.collisionSensor.target_handle =
			john->character.collisionSensor.saved_target_handle ;
		john->character.collisionSensor.saved_target_handle = 0 ;
	}
	COL_SetSphereRadius( config->bodyRadius,
		&john->character.collisionBody ) ;
	COL_SetSphereRadius( config->bodyRadius,
		&john->character.collisionSensor ) ;
	john->character.collisionDamage.frame_flags &= ~COL_FRAME_DISABLED ;
	status->base.state.flags &= ~0x400U ;
	john->linkTarget.commands = MGS00_JohnCommands ;
}

int MGS00_JohnActionFromStatusFlags( u_int flags )
{
	switch( flags ){
	case 0x00040000:
		return 0 ;
	case 0x00080000:
		return 10 ;
	case 0x00100000:
		return 20 ;
	case 0x00200000:
		return 30 ;
	case 0x00400000:
		return 40 ;
	case 0x00800000:
		return 50 ;
	case 0x01000000:
		return 60 ;
	case 0:
		return 99 ;
	default:
		DBG_Printf( "_cross:%d\n", ( int )flags ) ;
		return 99 ;
	}
}

void MGS00_JohnThinkCrossEnter( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
}

void MGS00_JohnThinkCrossAct( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_STATE_MACHINE	*machine ;
	u_int			flags ;

	machine = &john->stateMachine ;
	if( machine->elapsedTicks == 0 ){
		machine->timers[ 0 ] = 10 ;
	}
	if( ( john->damage.base.state.flags & 0x01000000U ) != 0 ) return ;
	if( machine->timers[ 0 ] > 0 ){
		machine->timers[ 0 ] -= 5 ;
		if( machine->timers[ 0 ] <= 0 ){
			if( MGS00_PlayerWork->crossTag !=
				john->character.fxTag.tag ){
				DBG_Printf( "my message was not accepted. cancelling cross (%d) (%d)\n",
					john->debugId, ACT_TimerFrameCount ) ;
				MGS00_StateMachineDecide( machine ) ;
			}else{
				DBG_Printf( "accepted. issuing cross command (%d) (%d)\n",
					john->debugId, ACT_TimerFrameCount ) ;
				MGS00_CharacterSetAction( &john->character, MGS00_JOHN_ACTION_CROSS_GRAB_26, 1 ) ;
				flags = john->damage.base.state.flags & 0x01fc0000U ;
				machine->phases[ 0 ] =
					MGS00_JohnActionFromStatusFlags( flags ) ;
			}
		}
	}
}

void MGS00_JohnThinkCrossInteraction( MGS00_JOHN *john )
{
	MGS00_STATE_MACHINE *machine ;
	int interaction ;

	machine = &john->stateMachine ;
	interaction = MGS00_JohnCheckPlayerInteraction( john ) ;
	if( interaction != 2 ){
		if( john->character.motionNo[ 0 ] == 110 ){
			MGS00_StateMachineDecide( machine ) ;
		}
		return ;
	}
	machine->timers[ 1 ] += 5 ;
	if( machine->timers[ 1 ] < 100 ){
		if( MGS00_JohnQueueRandomSideFlag( john, 1 ) == 0 ){
			MGS00_StateMachineDecide( machine ) ;
		}
		machine->timers[ 1 ] = 0 ;
	}
}

void MGS00_JohnThinkCrossExit( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	MGS00_CHARACTER_CONFIG const	*config ;
	MGS00_MOTION		*motion ;
	int			i ;

	DBG_Printf( "JOHN: cross think: exit (%d) (%d)  next:%d nextcom:%d\n", john->debugId,
		ACT_TimerFrameCount, state, action ) ;
	config = john->character.config ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionDamage, config->hitCount ) ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionSensor, config->hitCount ) ;
	COL_SetHitPriority( config->collisionDuration,
		&john->character.collisionBody, config->hitCount ) ;
	john->rangeState.runtime.historyCursor = 0 ;
	for( i = 0 ; i < 4 ; i++ ){
		john->rangeState.runtime.historyVariantIds[ i ] = 0 ;
		john->rangeState.runtime.historyCollisionHandles[ i ] = 0 ;
		john->rangeState.runtime.historyAttackAttributes[ i ] = 0 ;
		john->rangeState.runtime.historyAttackSubAttributes[ i ] = 0 ;
	}
	john->damage.base.state.flags &= ~0xc0U ;
	john->linkTarget.commands = MGS00_JohnCommands ;
	if( state != MGS00_JOHN_STATE_CROSS ){
		john->rangeState.runtime.grabBurstCount = 0 ;
	}
	john->damage.base.state.flags &= ~0x01fc0000U ;
	motion = john->character.motion ;
	if( motion != 0 ){
		motion->channels->flags &= ~MGS00_MOTION_CHANNEL_HELD ;
		john->character.motionTransitionTime = 0 ;
		john->character.flags &= ~MGS00_CHAR_MOTION_TRANSITION ;
	}
	COL_SetSphereRadius( config->bodyRadius,
		&john->character.collisionBody ) ;
	COL_SetSphereRadius( config->bodyRadius,
		&john->character.collisionSensor ) ;
}

void MGS00_JohnState18Act( MGS00_CHARACTER *ownerContext )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
}

void MGS00_JohnState18Exit( MGS00_CHARACTER *ownerContext, int state,
	int action )
{
	MGS00_JOHN *john = ( MGS00_JOHN * )ownerContext ;

	( void )john ;
	( void )state ;
	( void )action ;
}

/*
 * John's think table.  A state is what John is currently trying to do; the
 * action table in John_actions_table.c holds the concrete moves a state asks
 * for.  Per frame the runtime runs the state's act, and decide picks the next
 * (state, action) pair; enter and exit bracket a change.  The two index spaces
 * are unrelated -- state 14 is guard, action 14 is a knockdown.
 *
 * The original developers called this layer "thought" and left that word in the
 * debug traces ("guard think: branch", "damage think: exit"), so a named state
 * reads MGS00_JohnThink<Label>.  A state whose callbacks still carry a number is
 * one those traces never named.
 */
MGS00_STATE_DESC const MGS00_JohnStates[ MGS00_JOHN_STATE_COUNT ] = {
	/* 00  neutral default, no decide of its own (unnamed) */
	{ MGS00_JohnStateEnterDefault,
		MGS00_JohnState00Act,
		MGS00_JohnStateDecideNone,
		MGS00_JohnStateExitDefault },
	/* 01  dedicated state, shared by the cross aftermath's decide (unnamed) */
	{ 0, MGS00_JohnState01Act,
		MGS00_JohnState01Decide,
		MGS00_JohnState01Exit },
	/* 02  dedicated state (unnamed) */
	{ MGS00_JohnStateEnterDefault,
		MGS00_JohnState02Act,
		MGS00_JohnState02Decide,
		MGS00_JohnState02Exit },
	/* 03  approach: path toward the current link target */
	{ MGS00_JohnStateEnterDefault,
		MGS00_JohnThinkApproachAct,
		MGS00_JohnThinkApproachDecide,
		MGS00_JohnThinkApproachExit },
	/* 04  entered when approach completes; picks a link reaction for action 5 (unnamed) */
	{ MGS00_JohnStateEnterDefault,
		MGS00_JohnState04Act,
		MGS00_JohnState04Decide,
		MGS00_JohnState04Exit },
	/* 05  damage: react to being hit */
	{ 0, MGS00_JohnThinkDamageAct,
		MGS00_JohnThinkDamageDecide,
		MGS00_JohnThinkDamageExit },
	/* 06  knockdown: down on the floor and getting back up */
	{ MGS00_JohnStateEnterDefault,
		MGS00_JohnThinkKnockdownAct,
		MGS00_JohnThinkKnockdownDecide,
		MGS00_JohnThinkKnockdownExit },
	/* 07  death; requested together with action 15 */
	{ MGS00_JohnStateEnterDefault,
		MGS00_JohnThinkDeathAct,
		MGS00_JohnThinkDeathDecide,
		MGS00_JohnThinkDeathExit },
	/* 08  idle; John's initial state, paired with spawn action 17 */
	{ MGS00_JohnStateEnterDefault,
		MGS00_JohnThinkIdleAct,
		MGS00_JohnThinkIdleDecide,
		MGS00_JohnThinkIdleExit },
	/* 09  attack-sequence variant, shares 09's decide/exit (unnamed) */
	{ MGS00_JohnStateEnterDefault,
		MGS00_JohnState09Act,
		MGS00_JohnState09Decide,
		MGS00_JohnState09Exit },
	/* 10  attack-sequence variant; sends the combo-start message (unnamed) */
	{ MGS00_JohnStateEnterDefault,
		MGS00_JohnState10Act,
		MGS00_JohnState09Decide,
		MGS00_JohnState09Exit },
	/* 11  attack-sequence variant (unnamed) */
	{ MGS00_JohnStateEnterDefault,
		MGS00_JohnState11Act,
		MGS00_JohnState09Decide,
		MGS00_JohnState09Exit },
	/* 12  steer: range probes drive an oscillating approach direction */
	{ MGS00_JohnStateEnterDefault,
		MGS00_JohnThinkSteerAct,
		MGS00_JohnThinkSteerDecide,
		MGS00_JohnThinkSteerExit },
	/* 13  steer again; the original table points both rows at one implementation */
	{ MGS00_JohnStateEnterDefault,
		MGS00_JohnThinkSteerAct,
		MGS00_JohnThinkSteerDecide,
		MGS00_JohnThinkSteerExit },
	/* 14  guard */
	{ 0, MGS00_JohnThinkGuardAct,
		MGS00_JohnThinkGuardDecide,
		MGS00_JohnThinkGuardExit },
	/* 15  dedicated state (unnamed) */
	{ MGS00_JohnStateEnterDefault,
		MGS00_JohnState15Act,
		MGS00_JohnState15Decide,
		MGS00_JohnState15Exit },
	/* 16  grabbed: John is holding a captured target (actions 23/24) */
	{ MGS00_JohnThinkGrabbedEnter,
		MGS00_JohnThinkGrabbedAct,
		MGS00_JohnThinkGrabbedDecide,
		MGS00_JohnThinkGrabbedExit },
	/* 17  cross: the possession/transformation sequence */
	{ MGS00_JohnThinkCrossEnter,
		MGS00_JohnThinkCrossAct,
		MGS00_JohnState01Decide,
		MGS00_JohnThinkCrossExit },
	/* 18  follows cross and reuses state 1's decide (unnamed) */
	{ 0, MGS00_JohnState18Act,
		MGS00_JohnState01Decide,
		MGS00_JohnState18Exit }
} ;
