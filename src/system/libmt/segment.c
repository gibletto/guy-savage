#include "mgs_type.h"
#include "libmt.h"

#include <math.h>

static __attribute__(( noinline, noclone, noipa )) float COL_SegmentInvSqrt( float value )
{
	return 1.0f / sqrtf( value ) ;
}

int COL_SegmentProject( FVECTOR *out, FVECTOR *point, FVECTOR *segA, FVECTOR *segB )
{
	int		degenerate;
	float	lenSq, invLen;
	FVECTOR	relPoint;
	FVECTOR	dir;
	FVECTOR	segAB;
	FVECTOR	cross1;
	FVECTOR	proj;

	relPoint.vx = point->vx - segA->vx;
	relPoint.vy = point->vy - segA->vy;
	relPoint.vz = point->vz - segA->vz;

	degenerate = ( segA == segB ) ||
		( ( segA->vx == segB->vx ) && ( segA->vy == segB->vy ) && ( segA->vz == segB->vz ) );

	if( degenerate ){
		out->vx = relPoint.vx;
		out->vy = relPoint.vy;
		out->vz = relPoint.vz;
		return COL_SEG_INSIDE;
	}

	dir.vx = segB->vx - segA->vx;
	dir.vy = segB->vy - segA->vy;
	dir.vz = segB->vz - segA->vz;

	lenSq = dir.vx * dir.vx + dir.vy * dir.vy + dir.vz * dir.vz;
	if( lenSq > MT_LENSQ_EPSILON ){
		invLen = COL_SegmentInvSqrt( lenSq );
		dir.vx *= invLen;
		dir.vy *= invLen;
		dir.vz *= invLen;
	}

	cross1.vx = dir.vy * relPoint.vz - dir.vz * relPoint.vy;
	cross1.vy = dir.vz * relPoint.vx - dir.vx * relPoint.vz;
	cross1.vz = dir.vx * relPoint.vy - dir.vy * relPoint.vx;

	out->vx = dir.vy * cross1.vz - dir.vz * cross1.vy;
	out->vy = dir.vz * cross1.vx - dir.vx * cross1.vz;
	out->vz = dir.vx * cross1.vy - dir.vy * cross1.vx;

	segAB.vx = segB->vx - segA->vx;
	segAB.vy = segB->vy - segA->vy;
	segAB.vz = segB->vz - segA->vz;

	proj.vx = point->vx + out->vx - segA->vx;
	proj.vy = point->vy + out->vy - segA->vy;
	proj.vz = point->vz + out->vz - segA->vz;

	if( segAB.vx * proj.vx + segAB.vy * proj.vy + segAB.vz * proj.vz < 0.0f ){
		return COL_SEG_BEFORE_A;
	}

	if( segAB.vx * segAB.vx + segAB.vy * segAB.vy + segAB.vz * segAB.vz <
		proj.vx * proj.vx + proj.vy * proj.vy + proj.vz * proj.vz ){
		return COL_SEG_BEFORE_B;
	}

	return COL_SEG_INSIDE;
}

int COL_PointInBounds( FVECTOR *point, FVECTOR *boundsA, FVECTOR *boundsB )
{
	FVECTOR	center;
	FVECTOR	halfExtent;
	FVECTOR	relPoint;

	center.vx = ( boundsA->vx + boundsB->vx ) * 0.5f;
	center.vy = ( boundsA->vy + boundsB->vy ) * 0.5f;
	center.vz = ( boundsA->vz + boundsB->vz ) * 0.5f;

	halfExtent.vx = ( boundsA->vx - boundsB->vx ) * 0.5f;
	halfExtent.vy = ( boundsA->vy - boundsB->vy ) * 0.5f;
	halfExtent.vz = ( boundsA->vz - boundsB->vz ) * 0.5f;

	relPoint.vx = point->vx - center.vx;
	relPoint.vy = point->vy - center.vy;
	relPoint.vz = point->vz - center.vz;

	if( relPoint.vx > halfExtent.vx || relPoint.vx < -halfExtent.vx ||
		relPoint.vy > halfExtent.vy || relPoint.vy < -halfExtent.vy ||
		relPoint.vz > halfExtent.vz || relPoint.vz < -halfExtent.vz ){
		return 0 ;
	}
	return 1 ;
}
