#ifndef __MGS00_FRAME_FEEDBACK_EFFECTS_H__
#define __MGS00_FRAME_FEEDBACK_EFFECTS_H__

#include "../../system/libhzx/libhzx.h"
#include "../../system/libdg/libdg.h"

typedef void ( *MGS00_ACTOR_SIGNAL_CALLBACK )( u_long parentHandle,
	void *target, COL_OBJ *collision, FVECTOR *position,
	FVECTOR *direction ) ;

u_long MGS00_NewActorSignalTimer( u_long parentHandle,
	FVECTOR const *position, int *request, u_long64 targetHandle,
	MGS00_ACTOR_SIGNAL_CALLBACK callback, int kind, int priority ) ;
u_long MGS00_NewPairBridge( AN_MODEL *first, AN_MODEL *second,
	int lifetime ) ;
u_long MGS00_NewBloodImpact( float radius, FVECTOR const *hitPoint,
	COL_POLY *polygon, int life, int mode, u_int textureId ) ;
void MGS00_ResetBloodImpactData( void ) ;
int MGS00_TestBloodImpactContact( FVECTOR const *position,
	COL_POLY const *polygon ) ;
u_long MGS00_NewBloodDecal( float radius, FVECTOR *position,
	FVECTOR *velocity, COL_POLY *polygon, int life, int mode,
	int subId, int flags, u_int textureId ) ;
u_long MGS00_NewImpactMist( FVECTOR *position, FVECTOR *velocity ) ;
void MGS00_RandomRotateVector( float maximumAngle, FVECTOR *output,
	FVECTOR const *input ) ;
u_int MGS00_GetEffectColor( void ) ;
u_int MGS00_GetImpactColor( void ) ;
int MGS00_ReadEffectColorOption( void ) ;

#endif
