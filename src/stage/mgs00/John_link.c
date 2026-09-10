#include "John_link.h"
#include "../../system/libeft/libeft.h"

#include <math.h>
#include <stddef.h>

#define MGS00_JOHN_LINK_MAX_DISTANCE	10000000.0F
#define MGS00_JOHN_LINK_ZERO_EPSILON	1.0e-6F
#define MGS00_JOHN_LINK_LENGTH_EPSILON	1.0e-12F

static FMATRIX const LinkFallbackDirection = { .m = {
	{ 1.0F, 0.0F, 0.0F, 0.0F },
	{ 0.0F, 1.0F, 0.0F, 0.0F },
	{ 0.0F, 0.0F, 1.0F, 0.0F },
	{ 0.0F, 0.0F, 0.0F, 1.0F }
} } ;
static FVECTOR const LinkFallbackPosition = { 1.0F, 1.0F, 1.0F, 1.0F } ;

static MGS00_DAMAGE_OBJECT *john_link_desc( FX_OBJTAG *tag )
{
	return tag->desc ;
}

static FVECTOR *john_link_position( FX_OBJTAG *tag )
{
	return tag->position ;
}

static FMATRIX *john_link_direction( FX_OBJTAG *tag )
{
	return tag->matrix ;
}

static float john_link_distance_squared( FVECTOR const *left,
	FVECTOR const *right )
{
	float x, y, z ;

	x = left->vx - right->vx ;
	y = left->vy - right->vy ;
	z = left->vz - right->vz ;
	return x * x + y * y + z * z ;
}

static int john_link_is_zero( FVECTOR const *vector )
{
	return fabsf( vector->vx ) < MGS00_JOHN_LINK_ZERO_EPSILON &&
		fabsf( vector->vy ) < MGS00_JOHN_LINK_ZERO_EPSILON &&
		fabsf( vector->vz ) < MGS00_JOHN_LINK_ZERO_EPSILON ;
}

static float john_link_dot( FVECTOR const *left, FVECTOR const *right )
{
	return left->vx * right->vx + left->vy * right->vy +
		left->vz * right->vz ;
}

static FX_OBJTAG *john_link_find_level2( float distance,
	FVECTOR *position )
{
	MGS00_DAMAGE_OBJECT	*desc ;
	FX_OBJTAG		*tag ;
	FX_OBJTAG		*nearest ;
	float			nearestDistance ;
	float			candidateDistance ;

	nearestDistance = distance * distance ;
	nearest = NULL ;
	FX_SelectLevel2() ;
	for( tag = FX_GetLevel2Next() ;
		tag != NULL ;
		tag = FX_GetLevel2Next() ){
		desc = john_link_desc( tag ) ;
		if( desc->state.current <= 0 ) continue ;
		if( ( desc->state.flags & MGS00_DAMAGE_TARGET_EXCLUDE ) != 0 ){
			continue ;
		}
		candidateDistance = john_link_distance_squared(
			position, john_link_position( tag ) ) ;
		if( candidateDistance < nearestDistance ){
			nearest = tag ;
			nearestDistance = candidateDistance ;
		}
	}
	return nearest ;
}

static FX_OBJTAG *john_link_find_level0_or_level2( float distance,
	FVECTOR *position )
{
	MGS00_DAMAGE_OBJECT	*desc ;
	FX_OBJTAG		*tag ;
	FX_OBJTAG		*nearest ;
	float			nearestDistance ;
	float			candidateDistance ;

	nearestDistance = distance * distance ;
	nearest = NULL ;
	FX_SelectLevel0() ;
	for( tag = FX_GetLevel0Next() ;
		tag != NULL ;
		tag = FX_GetLevel0Next() ){
		desc = john_link_desc( tag ) ;
		if( desc->state.current <= 0 ) continue ;
		if( ( desc->state.flags & MGS00_DAMAGE_TARGET_EXCLUDE ) != 0 ){
			continue ;
		}
		candidateDistance = john_link_distance_squared(
			position, john_link_position( tag ) ) ;
		if( candidateDistance < nearestDistance ){
			nearest = tag ;
			nearestDistance = candidateDistance ;
		}
	}

	FX_SelectLevel2() ;
	for( tag = FX_GetLevel2Next() ;
		tag != NULL ;
		tag = FX_GetLevel2Next() ){
		desc = john_link_desc( tag ) ;
		if( desc->state.current <= 0 ) continue ;
		if( ( desc->state.flags & MGS00_DAMAGE_TARGET_EXCLUDE ) != 0 ){
			continue ;
		}
		candidateDistance = john_link_distance_squared(
			position, john_link_position( tag ) ) ;
		if( candidateDistance < nearestDistance ){
			nearest = tag ;
			nearestDistance = candidateDistance ;
		}
	}
	return nearest ;
}

void MGS00_JohnSetLinkTargetTag( MGS00_JOHN_LINK_TARGET *target,
	u_long64 tagValue )
{

	if( FX_ObjTagIsValid( tagValue ) != 0 ) target->tag = tagValue ;
}

void MGS00_JohnInitLinkTarget( MGS00_JOHN_LINK_TARGET *target,
	u_long64 tagValue, FVECTOR *position,
	FVECTOR *direction )
{

	if( FX_ObjTagIsValid( tagValue ) != 0 ){
		target->tag = tagValue ;
		MGS00_JohnUpdateLinkTarget( target, position, direction ) ;
	}
}

int MGS00_JohnLinkTargetIsSelectable(
	MGS00_JOHN_LINK_TARGET *target )
{
	MGS00_DAMAGE_OBJECT *desc ;
	FX_OBJTAG *tag ;

	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		return 0 ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	desc = john_link_desc( tag ) ;
	if( desc == NULL ) return 0 ;
	return ( desc->state.flags & MGS00_DAMAGE_TARGET_EXCLUDE ) == 0 ;
}

int MGS00_JohnLinkTargetIsActive(
	MGS00_JOHN_LINK_TARGET *target )
{
	MGS00_DAMAGE_OBJECT		*desc ;
	FX_OBJTAG			*tag ;

	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		return 0 ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	desc = john_link_desc( tag ) ;
	if( desc == NULL ) return 0 ;
	return ( desc->state.flags & 0x1004U ) == 0 ;
}

u_int MGS00_JohnLinkTargetGetId(
	MGS00_JOHN_LINK_TARGET *target )
{
	MGS00_DAMAGE_OBJECT		*desc ;
	FX_OBJTAG			*tag ;

	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		return 0 ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	desc = john_link_desc( tag ) ;
	if( desc == NULL ) return 0 ;
	return desc->state.id ;
}

int MGS00_JohnLinkTargetGetSubtype(
	MGS00_JOHN_LINK_TARGET *target )
{
	MGS00_DAMAGE_OBJECT		*desc ;
	FX_OBJTAG			*tag ;

	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		return 0 ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	desc = john_link_desc( tag ) ;
	if( desc == NULL ) return 0 ;
	return desc->state.classId ;
}

int MGS00_JohnLinkTargetGetCategory(
	MGS00_JOHN_LINK_TARGET *target )
{
	MGS00_DAMAGE_OBJECT		*desc ;
	FX_OBJTAG			*tag ;

	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		return 0 ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	desc = john_link_desc( tag ) ;
	if( desc == NULL ) return 0 ;
	return desc->state.category ;
}

int MGS00_JohnLinkTargetGetPosition( MGS00_JOHN_LINK_TARGET *target,
	FVECTOR const **position, int usePlayerPosition )
{
	FX_OBJTAG			*tag ;

	( void )usePlayerPosition ;
	*position = &LinkFallbackPosition ;
	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		return 0 ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	*position = tag->position ;
	return 1 ;
}

int MGS00_JohnLinkTargetGetDirection( MGS00_JOHN_LINK_TARGET *target,
	FMATRIX const **direction )
{
	FX_OBJTAG			*tag ;

	*direction = &LinkFallbackDirection ;
	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		return 0 ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	*direction = john_link_direction( tag ) ;
	return 1 ;
}

float MGS00_JohnLinkTargetDistance( MGS00_JOHN_LINK_TARGET *target,
	FVECTOR *position )
{
	FX_OBJTAG			*tag ;
	float				distance ;

	distance = MGS00_JOHN_LINK_MAX_DISTANCE ;
	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		return distance ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	distance = sqrtf( john_link_distance_squared(
		john_link_position( tag ), position ) ) ;
	target->distance = distance ;
	return distance ;
}

float MGS00_JohnLinkTargetMeasureDistance(
	MGS00_JOHN_LINK_TARGET *target,
	FVECTOR *position )
{
	FX_OBJTAG *tag ;

	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		return MGS00_JOHN_LINK_MAX_DISTANCE ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	return sqrtf( john_link_distance_squared(
		john_link_position( tag ), position ) ) ;
}

int MGS00_JohnUpdateLinkTarget( MGS00_JOHN_LINK_TARGET *target,
	FVECTOR *position, FVECTOR *direction )
{
	FMATRIX *targetDirection ;
	FVECTOR *targetPosition ;
	FVECTOR difference ;
	FX_OBJTAG *tag ;
	float lengthSquared ;
	float inverse ;

	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		return 0 ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	targetPosition = john_link_position( tag ) ;
	target->distance = sqrtf( john_link_distance_squared(
		targetPosition, position ) ) ;

	difference.vx = position->vx - targetPosition->vx ;
	difference.vy = 0.0F ;
	difference.vz = position->vz - targetPosition->vz ;
	difference.vw = position->vw - targetPosition->vw ;
	if( john_link_is_zero( &difference ) ){
		target->directionDot = -1.0F ;
	}else{
		lengthSquared = difference.vx * difference.vx +
			difference.vy * difference.vy +
			difference.vz * difference.vz ;
		if( lengthSquared > MGS00_JOHN_LINK_LENGTH_EPSILON ){
			inverse = 1.0F / sqrtf( lengthSquared ) ;
			difference.vx *= inverse ;
			difference.vy *= inverse ;
			difference.vz *= inverse ;
			difference.vw *= inverse ;
		}
		target->directionDot = john_link_dot( direction, &difference ) ;
	}

	targetDirection = john_link_direction( tag ) ;
	if( john_link_is_zero( &targetDirection->row[ 2 ] ) ){
		target->targetDirectionDot = -1.0F ;
	}else{
		target->targetDirectionDot = john_link_dot(
			direction, &targetDirection->row[ 2 ] ) ;
	}
	return 1 ;
}

int MGS00_JohnTryLinkTarget( float distance,
	MGS00_JOHN_LINK_TARGET *target, FVECTOR *position,
	FVECTOR *direction, int useNearest,
	int replace )
{
	FX_OBJTAG *candidate ;
	FX_OBJTAG *current ;
	float currentDistance ;
	float candidateDistance ;

	if( useNearest != 0 ){
		candidate = john_link_find_level0_or_level2(
			distance, position ) ;
	}else{
		candidate = john_link_find_level2( distance, position ) ;
	}
	if( candidate == NULL ) return 0 ;

	if( FX_ObjTagIsValid( target->tag ) != 0 ){
		current = FX_ResolveTag( target->tag ) ;
		if( current == candidate ) return 0 ;
		currentDistance = MGS00_JohnLinkTargetMeasureDistance(
			target, position ) ;
		candidateDistance = sqrtf( john_link_distance_squared(
			john_link_position( candidate ), position ) ) ;
		if( !( candidateDistance < currentDistance ) ) return 0 ;
		if( replace != 0 ) return 0 ;
	}

	MGS00_JohnInitLinkTarget( target, candidate->tag,
		position, direction ) ;
	return 1 ;
}

int MGS00_JohnTryLinkCandidate( MGS00_JOHN_LINK_TARGET *target,
	FVECTOR *position, FVECTOR *direction, u_long64 candidateTag,
	int replace )
{
	MGS00_DAMAGE_OBJECT *desc ;
	FX_OBJTAG *candidate ;
	FX_OBJTAG *current ;
	float currentDistance ;
	float candidateDistance ;

	if( candidateTag == 0 ) return 0 ;
	if( FX_ObjTagIsValid( candidateTag ) == 0 ) return 0 ;
	candidate = FX_ResolveTag( candidateTag ) ;
	if( candidate == NULL ) return 0 ;
	desc = john_link_desc( candidate ) ;
	if( desc == NULL ) return 0 ;
	if( desc->state.category != 1 && desc->state.category != 3 ) return 0 ;
	if( ( desc->state.flags & MGS00_DAMAGE_TARGET_EXCLUDE ) != 0 ) return 0 ;

	if( MGS00_JohnLinkTargetIsSelectable( target ) != 0 ){
		current = FX_ResolveTag( target->tag ) ;
		if( current == candidate ) return 0 ;
		currentDistance = MGS00_JohnLinkTargetMeasureDistance(
			target, position ) ;
		candidateDistance = sqrtf( john_link_distance_squared(
			john_link_position( candidate ), position ) ) ;
		if( !( candidateDistance < currentDistance ) ) return 0 ;
		if( replace != 0 ) return 0 ;
	}

	MGS00_JohnInitLinkTarget( target, candidate->tag,
		position, direction ) ;
	return 1 ;
}

float MGS00_JohnLinkTargetDirectionDot( MGS00_JOHN_LINK_TARGET *target,
	FVECTOR *direction, FVECTOR *position )
{
	FX_OBJTAG			*tag ;
	FVECTOR				*targetPosition ;
	FVECTOR				difference ;
	float				lengthSquared ;
	float				inverse ;

	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		return 2.0F ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	targetPosition = john_link_position( tag ) ;
	difference = *position ;
	difference.vy = targetPosition->vy ;
	difference.vx -= targetPosition->vx ;
	difference.vy -= targetPosition->vy ;
	difference.vz -= targetPosition->vz ;
	difference.vw -= targetPosition->vw ;
	if( john_link_is_zero( &difference ) ) return -1.0F ;
	lengthSquared = difference.vx * difference.vx +
		difference.vy * difference.vy +
		difference.vz * difference.vz ;
	if( lengthSquared > MGS00_JOHN_LINK_LENGTH_EPSILON ){
		inverse = 1.0F / sqrtf( lengthSquared ) ;
		difference.vx *= inverse ;
		difference.vy *= inverse ;
		difference.vz *= inverse ;
		difference.vw *= inverse ;
	}
	return john_link_dot( direction, &difference ) ;
}

float MGS00_JohnLinkTargetDirectionDot3D(
	MGS00_JOHN_LINK_TARGET *target, FVECTOR *direction,
	FVECTOR *position )
{
	FX_OBJTAG			*tag ;
	FVECTOR				*targetPosition ;
	FVECTOR				difference ;
	float				lengthSquared ;
	float				inverse ;

	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		return 2.0F ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	targetPosition = john_link_position( tag ) ;
	difference.vx = position->vx - targetPosition->vx ;
	difference.vy = position->vy - targetPosition->vy ;
	difference.vz = position->vz - targetPosition->vz ;
	difference.vw = position->vw - targetPosition->vw ;
	if( john_link_is_zero( &difference ) ) return -1.0F ;
	lengthSquared = difference.vx * difference.vx +
		difference.vy * difference.vy + difference.vz * difference.vz ;
	if( lengthSquared > MGS00_JOHN_LINK_LENGTH_EPSILON ){
		inverse = 1.0F / sqrtf( lengthSquared ) ;
		difference.vx *= inverse ;
		difference.vy *= inverse ;
		difference.vz *= inverse ;
		difference.vw *= inverse ;
	}
	return john_link_dot( direction, &difference ) ;
}

float MGS00_JohnLinkTargetVerticalDelta(
	MGS00_JOHN_LINK_TARGET *target,
	FVECTOR *position )
{
	FX_OBJTAG			*tag ;

	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		return 0.0F ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	return john_link_position( tag )->vy - position->vy ;
}

COL_ZONE_OBJ *MGS00_JohnLinkTargetZoneObject(
	MGS00_JOHN_LINK_TARGET *target )
{
	MGS00_DAMAGE_OBJECT		*desc ;
	COL_OBJ		*runtime ;
	FX_OBJTAG			*tag ;

	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		return 0 ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	desc = john_link_desc( tag ) ;
	if( desc == NULL || desc->collision == NULL ) return 0 ;
	runtime = desc->collision ;
	return runtime->shape_extra ;
}

int MGS00_JohnLinkTargetAddHitHistory( MGS00_JOHN_LINK_TARGET *target,
	u_long64 *handle )
{
	MGS00_DAMAGE_OBJECT		*desc ;
	COL_OBJ	*runtime ;
	FX_OBJTAG			*tag ;

	if( FX_ObjTagIsValid( target->tag ) == 0 ){
		target->tag = 0 ;
		return 0 ;
	}
	tag = FX_ResolveTag( target->tag ) ;
	desc = john_link_desc( tag ) ;
	if( desc == NULL || desc->collision == NULL ) return 0 ;
	runtime = desc->collision ;
	if( runtime->hit_history == NULL ) return 0 ;
	COL_AddHitHistoryEntry( runtime, *handle ) ;
	return 1 ;
}
