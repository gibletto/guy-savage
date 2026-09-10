#ifndef __MGS_TYPE_H__
#define __MGS_TYPE_H__

#include <stddef.h>

#if defined( _MSC_VER )
#include <intrin.h>
#define GS_MEMORY_BARRIER() \
	do { _ReadWriteBarrier() ; _mm_mfence() ; _ReadWriteBarrier() ; } while( 0 )
#else
#define GS_MEMORY_BARRIER()	__sync_synchronize()
#endif

#if defined( _MSC_VER ) && !defined( __clang__ )
#ifndef __attribute__
#define __attribute__( _attributes )
#endif

#ifndef __builtin_prefetch
#define __builtin_prefetch( _address, ... ) \
	_mm_prefetch( ( char const * )( _address ), _MM_HINT_T0 )
#endif
#ifndef __builtin_unreachable
#define __builtin_unreachable() __assume( 0 )
#endif
#if !defined( __builtin_offsetof ) && !defined( _CRT_USE_BUILTIN_OFFSETOF )
#define __builtin_offsetof( _type, _member ) offsetof( _type, _member )
#endif
#ifndef __alignof__
#define __alignof__( _type ) __alignof( _type )
#endif
#endif

/* The `typedef char *_check[ ... ? 1 : -1 ]` layout checks throughout the
   tree pin the field order recorded from the 32-bit original. Where a struct
   embeds pointers, the recorded byte offset is written as the bytes that do
   not move plus the pointers that precede the field - `0x20 + 3 * sizeof(
   void * )` - so the same check holds at either pointer width. */

typedef unsigned char		u_char;
typedef unsigned short		u_short;
typedef unsigned int		u_int;
typedef unsigned long long	u_long;
typedef long long			long64;
typedef unsigned long long	u_long64;
#if defined( __GNUC__ ) && defined( __x86_64__ )
typedef unsigned int		u_long128 __attribute__( ( mode( TI ) ) );
#else
typedef struct { u_int w[4]; }	u_long128;
#endif
#if defined( _MSC_VER )
typedef __declspec( align( 16 ) ) int	qword[ 4 ] ;
#else
typedef int					qword[ 4 ] __attribute__( ( aligned( 16 ) ) ) ;
#endif

typedef unsigned int		u32;
typedef unsigned short		u16;
typedef unsigned char		u8;
typedef signed int			s32;
typedef signed short		s16;
typedef signed char		s8;
typedef unsigned long long	u64;
typedef long long			s64;

#if defined( _MSC_VER )
#define ALIGN16
#define DECL_ALIGN16	__declspec( align( 16 ) )
#define TYPE_ALIGN16
#else
#define ALIGN16		__attribute__( ( aligned( 16 ) ) )
#define DECL_ALIGN16
#define TYPE_ALIGN16	ALIGN16
#endif

typedef struct { u_char	r, g, b, cd ; }	CVECTOR ;
typedef struct { short	vx, vy, vz, pad ; }	SVECTOR ;
#if defined( _MSC_VER )
typedef __declspec( align( 16 ) ) struct { int	vx, vy, vz, vw ; }	IVECTOR ;
#else
typedef struct { int	vx, vy, vz, vw ; }	IVECTOR ALIGN16 ;
#endif

#if defined( _MSC_VER )
typedef __declspec( align( 16 ) ) struct {
	union {
		struct { float vx, vy, vz, vw ; } ;
		float component[ 4 ] ;
	} ;
} FVECTOR ;
typedef __declspec( align( 16 ) ) union {
	float m[ 4 ][ 4 ] ;
	FVECTOR row[ 4 ] ;
} FMATRIX ;
#else
typedef struct __attribute__( ( aligned( 16 ), may_alias ) ) {
	union {
		struct { float vx, vy, vz, vw ; } ;
		float component[ 4 ] ;
	} ;
} FVECTOR ;
typedef union {
	float m[ 4 ][ 4 ] ;
	FVECTOR row[ 4 ] ;
} FMATRIX ALIGN16 ;
#endif

#ifndef TRUE
#define TRUE	1
#define FALSE	0
#endif

#define NORM16( a )		( ( (u_int)(a) + 15 ) & ~0x0f )
#define NORM64( a )		( ( (u_int)(a) + 63 ) & ~0x3f )
#define NELEMS( a )		( sizeof( a ) / sizeof( (a)[0] ) )

#define FLOAT_MAX 0x1.ffffdcp+127f

typedef u_int	STRCODE;

#endif
