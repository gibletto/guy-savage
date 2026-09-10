#include "mgs_type.h"
#include "libhzx.h"

#include <math.h>
#include "libmt.h"

static inline __attribute__(( always_inline )) float col_closestpt_div( float numerator, float denominator )
{
	return numerator / denominator ;
}

void COL_ClosestPtSegmentSegment( float epsilon, FVECTOR *p1, FVECTOR *q1, FVECTOR *p2, FVECTOR *q2, long clampMode, FVECTOR *outC1, FVECTOR *outC2, FVECTOR *outMid, FVECTOR *outNormal )
{
	FVECTOR	d1, d2, r;
	float	a, e, f, denom;
	float	c, g, s, t;
	float	unusedT = 0.0f;

	d1.vx = q1->vx - p1->vx;
	d1.vy = q1->vy - p1->vy;
	d1.vz = q1->vz - p1->vz;
	a = d1.vx * d1.vx + d1.vy * d1.vy + d1.vz * d1.vz;

	d2.vx = q2->vx - p2->vx;
	d2.vy = q2->vy - p2->vy;
	d2.vz = q2->vz - p2->vz;
	e = d2.vx * d2.vx + d2.vy * d2.vy + d2.vz * d2.vz;

	if( a < epsilon * epsilon ){
		*outC1 = *p1;
		COL_ClosestPtPointSegment( epsilon, p2, &d2, p1, clampMode, outC2, &unusedT ) ;
	}else if( e < epsilon * epsilon ){
		*outC2 = *p2;
		COL_ClosestPtPointSegment( epsilon, p1, &d1, p2, clampMode, outC1, &unusedT ) ;
	}else{
		r.vx = p2->vx - p1->vx;
		r.vy = p2->vy - p1->vy;
		r.vz = p2->vz - p1->vz;

		f = -( d1.vx * d2.vx + d1.vy * d2.vy + d1.vz * d2.vz ) ;
		denom = a * e - f * f;

		if( fabsf( denom ) < epsilon ){
			COL_ClosestPtSegmentSegmentParallel( epsilon, p1, q1, &d1, p2, q2, &d2, clampMode, outC1, outC2 ) ;
		}else{
			c = d1.vx * r.vx + d1.vy * r.vy + d1.vz * r.vz;
			g = -( d2.vx * r.vx + d2.vy * r.vy + d2.vz * r.vz ) ;

			t = col_closestpt_div( a * g - c * f, denom );
			s = col_closestpt_div( c - f * t, a );

			outC1->vx = d1.vx * s + p1->vx;
			outC1->vy = d1.vy * s + p1->vy;
			outC1->vz = d1.vz * s + p1->vz;

			outC2->vx = d2.vx * t + p2->vx;
			outC2->vy = d2.vy * t + p2->vy;
			outC2->vz = d2.vz * t + p2->vz;

			if( clampMode == 0 && ( s < 0.0f || 1.0f < s || t < 0.0f || 1.0f < t ) ){
				COL_ClampSegmentSegmentParams( epsilon, s, t, p1, &d1, p2, &d2, outC1, outC2 ) ;
			}
		}
	}

	outC1->vw = 1.0f;
	outC2->vw = 1.0f;
	AN_VecLerp( 0.5f, outMid, outC1, outC2 ) ;
	outMid->vw = 1.0f;

	outNormal->vx = outC2->vx - outC1->vx;
	outNormal->vy = outC2->vy - outC1->vy;
	outNormal->vz = outC2->vz - outC1->vz;
	outNormal->vw = 1.0f;
}

__attribute__(( noinline, noclone, noipa ))
void COL_ClosestPtPointSegment( float threshSq, FVECTOR *segStart, FVECTOR *axis, FVECTOR *queryPoint, long noClamp, FVECTOR *outPoint, float *outT )
{
	FVECTOR	rel;
	float	axisLenSq, t;

	axisLenSq = axis->vx * axis->vx + axis->vy * axis->vy + axis->vz * axis->vz;

	if( axisLenSq < threshSq ){
		outPoint->vx = segStart->vx;
		outPoint->vy = segStart->vy;
		outPoint->vz = segStart->vz;
	}else{
		rel.vx = queryPoint->vx - segStart->vx;
		rel.vy = queryPoint->vy - segStart->vy;
		rel.vz = queryPoint->vz - segStart->vz;

		t = col_closestpt_div( rel.vx * axis->vx + rel.vy * axis->vy + rel.vz * axis->vz,
			axisLenSq );

		if( noClamp == 0 ){
			t = ( 1.0f < t ) ? 1.0f : t;
			t = ( 0.0f <= t ) ? t : 0.0f;
		}

		outPoint->vx = axis->vx * t + segStart->vx;
		outPoint->vy = axis->vy * t + segStart->vy;
		outPoint->vz = axis->vz * t + segStart->vz;

		if( outT != NULL ){
			*outT = t;
		}
	}
}

void COL_NearestPointOnSegment( FVECTOR *p1, FVECTOR *p2, FVECTOR *p3, FVECTOR *outPoint )
{
	FVECTOR	dir, rel;
	float	lenSq, t;

	dir.vx = p2->vx - p1->vx;
	dir.vy = p2->vy - p1->vy;
	dir.vz = p2->vz - p1->vz;
	dir.vw = p2->vw - p1->vw;
	lenSq = dir.vx * dir.vx + dir.vy * dir.vy + dir.vz * dir.vz;

	if( lenSq < 1e-05f ){
		outPoint->vx = p1->vx;
		outPoint->vy = p1->vy;
		outPoint->vz = p1->vz;
	}else{
		rel.vx = p3->vx - p1->vx;
		rel.vy = p3->vy - p1->vy;
		rel.vz = p3->vz - p1->vz;

		t = col_closestpt_div( rel.vx * dir.vx + rel.vy * dir.vy + rel.vz * dir.vz,
			lenSq );
		t = ( 1.0f < t ) ? 1.0f : t;
		t = ( 0.0f <= t ) ? t : 0.0f;

		outPoint->vx = dir.vx * t + p1->vx;
		outPoint->vy = dir.vy * t + p1->vy;
		outPoint->vz = dir.vz * t + p1->vz;
		outPoint->vw = dir.vw * t + p1->vw;
	}
}

void COL_ClosestPtSegmentSegmentParallel( float epsilon, FVECTOR *p1, FVECTOR *q1, FVECTOR *axis1, FVECTOR *p2, FVECTOR *q2, FVECTOR *axis2, long clampMode, FVECTOR *outC1, FVECTOR *outC2 )
{
	FVECTOR	discard;
	float	sA, sB, sMid;

	COL_ClosestPtPointSegment( epsilon, p1, axis1, p2, 1, outC1, &sA ) ;

	if( clampMode == 1 ){
		*outC2 = *p2;
		return;
	}

	COL_ClosestPtPointSegment( epsilon, p1, axis1, q2, 1, &discard, &sB ) ;

	if( sA < 0.0f && sB < 0.0f ){
		*outC1 = *p1;
		*outC2 = ( sA < sB ) ? *q2 : *p2;
	}else if( 1.0f < sA && 1.0f < sB ){
		*outC1 = *q1;
		*outC2 = ( sA < sB ) ? *p2 : *q2;
	}else{
		sA = ( 1.0f < sA ) ? 1.0f : sA;
		sA = ( 0.0f <= sA ) ? sA : 0.0f;
		sB = ( 1.0f < sB ) ? 1.0f : sB;
		sB = ( 0.0f <= sB ) ? sB : 0.0f;
		sMid = ( sA + sB ) * 0.5f;

		*outC2 = *q2;

		outC1->vx = axis1->vx * sMid + p1->vx;
		outC1->vy = axis1->vy * sMid + p1->vy;
		outC1->vz = axis1->vz * sMid + p1->vz;

		COL_ClosestPtPointSegment( epsilon, p2, axis2, outC1, 1, outC2, &sMid ) ;
	}
}

void COL_ClampSegmentSegmentParams( float epsilon, float s, float t, FVECTOR *p1, FVECTOR *axis1, FVECTOR *p2, FVECTOR *axis2, FVECTOR *outC1, FVECTOR *outC2 )
{
	float	clamped;
	float	junk;

	if( ( 0.0f <= s && s <= 1.0f ) || ( 0.0f <= t && t <= 1.0f ) ){
		if( s < 0.0f || 1.0f < s ){
			clamped = ( 1.0f < s ) ? 1.0f : s;
			clamped = ( 0.0f <= clamped ) ? clamped : 0.0f;

			outC1->vx = axis1->vx * clamped + p1->vx;
			outC1->vy = axis1->vy * clamped + p1->vy;
			outC1->vz = axis1->vz * clamped + p1->vz;

			COL_ClosestPtPointSegment( epsilon, p2, axis2, outC1, 0, outC2, &junk ) ;
		}else if( t < 0.0f || 1.0f < t ){
			clamped = ( 1.0f < t ) ? 1.0f : t;
			clamped = ( 0.0f <= clamped ) ? clamped : 0.0f;

			outC2->vx = axis2->vx * clamped + p2->vx;
			outC2->vy = axis2->vy * clamped + p2->vy;
			outC2->vz = axis2->vz * clamped + p2->vz;

			COL_ClosestPtPointSegment( epsilon, p1, axis1, outC2, 0, outC1, &junk ) ;
		}

	}else{
		clamped = ( 1.0f < s ) ? 1.0f : s;
		clamped = ( 0.0f <= clamped ) ? clamped : 0.0f;

		outC1->vx = axis1->vx * clamped + p1->vx;
		outC1->vy = axis1->vy * clamped + p1->vy;
		outC1->vz = axis1->vz * clamped + p1->vz;

		COL_ClosestPtPointSegment( epsilon, p2, axis2, outC1, 1, outC2, &t ) ;

		if( t < 0.0f || 1.0f < t ){
			clamped = ( 1.0f < t ) ? 1.0f : t;
			clamped = ( 0.0f <= clamped ) ? clamped : 0.0f;

			outC2->vx = axis2->vx * clamped + p2->vx;
			outC2->vy = axis2->vy * clamped + p2->vy;
			outC2->vz = axis2->vz * clamped + p2->vz;

			COL_ClosestPtPointSegment( epsilon, p1, axis1, outC2, 0, outC1, &s ) ;
			COL_ClosestPtPointSegment( epsilon, p2, axis2, outC1, 0, outC2, &t ) ;
		}
	}
}
