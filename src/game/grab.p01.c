#include <math.h>

#include "mgs_type.h"
#include "game.h"
#include "../system/libhzx/libhzx.h"
#include "libgv.h"

static __attribute__(( noinline, noclone, noipa )) float GrabHazardInvLength( float numerator, float value )
{
	return numerator / sqrtf( value ) ;
}

void COL_ResolveGrabHazard( CAM_ATTACH_TARGET *target, FMATRIX *outMatrix )
{
	FVECTOR	line[ 3 ] ;
	FVECTOR	hit ;
	FVECTOR	push ;
	FVECTOR	*outPosition ;
	float	lengthSq ;
	float	scale ;

	DBG_Printf( "@@@@@@@@@@@@ Grab Hzd Check [%d]\n", ACT_TimerFrameCount ) ;

	outPosition = &outMatrix->row[ 3 ] ;
	line[ 0 ] = *outPosition ;
	line[ 1 ] = target->boundMatrix.row[ 3 ] ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;

	if( COL_LineCheck( line, &hit, target->hazardMask ) == NULL ){
		return ;
	}

	DBG_Printf( "Grab Hzd Hit!!!\n" ) ;
	push.vx = line[ 1 ].vx - hit.vx ;
	push.vy = line[ 1 ].vy - hit.vy ;
	push.vz = line[ 1 ].vz - hit.vz ;
	push.vw = line[ 1 ].vw - hit.vw ;

	if( fabsf( push.vx ) < 1e-6f && fabsf( push.vy ) < 1e-6f &&
		fabsf( push.vz ) < 1e-6f ){
		*outPosition = line[ 1 ] ;
		DBG_Printf( "Push same pos\n" ) ;
		return ;
	}

	lengthSq = push.vx * push.vx + push.vy * push.vy + push.vz * push.vz ;
	scale = GrabHazardInvLength( target->grabPushLength, lengthSq ) ;
	push.vx *= scale ;
	push.vy *= scale ;
	push.vz *= scale ;
	push.vw *= scale ;
	outPosition->vx += push.vx ;
	outPosition->vy += push.vy ;
	outPosition->vz += push.vz ;
	outPosition->vw += push.vw ;

	DBG_Printf( "Push len.:%f\n", ( double )target->grabPushLength ) ;
}
