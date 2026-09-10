#include "John_states.h"
#include <math.h>



int MGS00_CharacterSetApproachVector( float range, float innerRange,
	float minimumScale, float maximumScale, MGS00_CHARACTER *character,
	FVECTOR const *target )
{
	FVECTOR	*vector ;
	float	distanceSquared ;
	float	distanceFromInner ;
	float	inverse ;
	float	scale ;

	vector = &character->moveInput ;
	vector->vx = target->vx - character->worldMatrix.m[ 3 ][ 0 ] ;
	vector->vy = target->vy - character->worldMatrix.m[ 3 ][ 1 ] ;
	vector->vz = target->vz - character->worldMatrix.m[ 3 ][ 2 ] ;
	vector->vw = target->vw - character->worldMatrix.m[ 3 ][ 3 ] ;
	distanceSquared = vector->vx * vector->vx +
		vector->vy * vector->vy + vector->vz * vector->vz ;
	vector->vy = 0.0F ;
	distanceFromInner = sqrtf( distanceSquared ) - innerRange ;
	if( distanceFromInner <= 0.0F ){
		character->moveInputLevel = 0.0F ;
		character->moveInputNeutral = 1 ;
		vector->vx = 0.0F ;
		vector->vy = 0.0F ;
		vector->vz = 0.0F ;
		vector->vw = 1.0F ;
		return 1 ;
	}
	distanceSquared = vector->vx * vector->vx +
		vector->vy * vector->vy + vector->vz * vector->vz ;
	if( distanceSquared > 1.0e-12F ){
		inverse = 1.0F / sqrtf( distanceSquared ) ;
		vector->vx *= inverse ;
		vector->vy *= inverse ;
		vector->vz *= inverse ;
		vector->vw *= inverse ;
	}
	if( range <= distanceFromInner ){
		scale = maximumScale ;
	}else{
		scale = minimumScale + ( maximumScale - minimumScale ) *
			distanceFromInner / range ;
	}
	character->moveInputLevel = scale ;
	scale *= 128.0F ;
	vector->vx *= scale ;
	vector->vy *= scale ;
	vector->vz *= scale ;
	vector->vw *= scale ;
	character->moveInputNeutral = 0 ;
	return 0 ;
}

int MGS00_JohnHasRearObstacle( MGS00_JOHN *john )

{
	COL_OBJ			*object ;
	FVECTOR			difference ;
	u_long64		modelState ;
	float			distanceSquared ;
	float			inverse ;
	float			dot ;

	modelState = john->modelEffect.attachmentFlags ;
	if( ( modelState & 6 ) != 0 ) return 0 ;
	ACT_BeginFindKind0Or2() ;
	while( ( object = ACT_FindNextKind0Or2( 0 ) ) != NULL ){
		if( ( object->frame_flags & 8 ) != 0 ) continue ;
		difference.vx = john->character.worldMatrix.m[ 3 ][ 0 ] -
			object->xform.row[ 3 ].vx ;
		difference.vy = john->character.worldMatrix.m[ 3 ][ 1 ] -
			object->xform.row[ 3 ].vy ;
		difference.vz = john->character.worldMatrix.m[ 3 ][ 2 ] -
			object->xform.row[ 3 ].vz ;
		difference.vw = john->character.worldMatrix.m[ 3 ][ 3 ] -
			object->xform.row[ 3 ].vw ;
		distanceSquared = difference.vx * difference.vx +
			difference.vy * difference.vy +
			difference.vz * difference.vz ;
		if( sqrtf( distanceSquared ) >= 3500.0F ) continue ;
		if( ( object->link_flags & 1 ) != 0 ){
			difference = object->traceMatrix.row[ 2 ] ;
		}else if( distanceSquared > 1.0e-12F ){
			inverse = 1.0F / sqrtf( distanceSquared ) ;
			difference.vx *= inverse ;
			difference.vy *= inverse ;
			difference.vz *= inverse ;
			difference.vw *= inverse ;
		}
		difference.vy = 0.0F ;
		if( fabsf( difference.vx ) < 1.0e-6F &&
			fabsf( difference.vy ) < 1.0e-6F &&
			fabsf( difference.vz ) < 1.0e-6F ){
			return 1 ;
		}
		dot = difference.vx * john->character.worldMatrix.m[ 2 ][ 0 ] +
			difference.vy * john->character.worldMatrix.m[ 2 ][ 1 ] +
			difference.vz * john->character.worldMatrix.m[ 2 ][ 2 ] ;
		DBG_Printf( "_fin:%f  (%d)\n", ( double )dot,
			ACT_TimerFrameCount ) ;
		if( dot < -0.2F ){
			DBG_Printf( "shall we try guarding?\n" ) ;
			return 1 ;
		}
	}
	return 0 ;
}

float MGS00_CharacterMovementBlend( MGS00_CHARACTER *character,
	FVECTOR *movement )
{
	float value ;

	( void )character ;
	value = sqrtf( movement->vx * movement->vx +
		movement->vy * movement->vy +
		movement->vz * movement->vz ) * ( 1.0F / 127.0F ) ;
	if( value < 0.0F ) value = 0.0F ;
	if( value > 1.0F ) value = 1.0F ;
	return value ;
}
