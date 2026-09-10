#ifndef __MGS00_JOHN_STEERING_H__
#define __MGS00_JOHN_STEERING_H__

#include "John.h"
#include "../../system/libeft/libeft.h"

void MGS00_JohnApplyInput( void *object, MGS00_JOHN *john ) ;

void MGS00_JohnRangeSetMatrix( float verticalOffset,
	MGS00_JOHN_RANGE_STATE *range, FMATRIX const *matrix ) ;

void MGS00_JohnRangeCheckProbes( MGS00_JOHN_RANGE_STATE *range ) ;

void MGS00_JohnRangeEvaluateTarget( MGS00_JOHN_RANGE_STATE *range,
	int lineCheck, int allowPlayer ) ;
void MGS00_JohnExpandRangeFlags( u_int *flags ) ;
FX_OBJTAG *MGS00_JohnFindNearestLevel1( float distance,
	FVECTOR const *position ) ;
void MGS00_JohnResetSteerOscillator( MGS00_JOHN *john ) ;

void MGS00_JohnUpdateSteerOscillator( MGS00_JOHN *john ) ;

void MGS00_JohnBuildSteerInput( float angleDegrees, float scale,
	MGS00_JOHN *john, FVECTOR *output, FVECTOR const *source ) ;

void MGS00_JohnThinkSteerAct( MGS00_CHARACTER *ownerContext ) ;


#endif
