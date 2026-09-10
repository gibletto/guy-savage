#ifndef __MGS_MATHF_H__
#define __MGS_MATHF_H__

#include <math.h>

/* Deterministic float transcendentals.
 *
 * MSVC's float routines are not the same code on x86 and x64: measured over
 * 40000 arguments, the two targets disagree by up to 1 ULP on sinf and cosf
 * (56 arguments each), tanf (4), logf (26), acosf (746) and asinf (2556).
 * The game integrates position from these every frame, so a single differing
 * ULP compounds and the two builds drift apart.
 *
 * The double routines are bit-identical on both targets, and narrowing them
 * reproduces the x86 float results exactly on every one of those arguments,
 * so routing the game's float math through here makes x64 agree with x86
 * without moving x86 at all.  atan2f and atanf already agree; they are here so
 * the rule is "float transcendentals go through GS_*f", with no exceptions to
 * remember.  sqrtf and fabsf are single IEEE instructions, exact and identical
 * on both targets, and deliberately stay as they are.
 */
static inline float GS_Sinf( float a ) { return ( float )sin( ( double )a ) ; }
static inline float GS_Cosf( float a ) { return ( float )cos( ( double )a ) ; }
static inline float GS_Tanf( float a ) { return ( float )tan( ( double )a ) ; }
static inline float GS_Asinf( float a ) { return ( float )asin( ( double )a ) ; }
static inline float GS_Acosf( float a ) { return ( float )acos( ( double )a ) ; }
static inline float GS_Atanf( float a ) { return ( float )atan( ( double )a ) ; }
static inline float GS_Logf( float a ) { return ( float )log( ( double )a ) ; }
static inline float GS_Atan2f( float y, float x )
{
	return ( float )atan2( ( double )y, ( double )x ) ;
}

#endif
