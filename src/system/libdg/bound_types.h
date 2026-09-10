#ifndef __LIBDG_BOUND_TYPES_H__
#define __LIBDG_BOUND_TYPES_H__

#include "scene_link.h"

#define GS_BOUND_SINGLE			0
#define GS_BOUND_ARRAY			1
#define GS_BOUND_MATRIX_ARRAY	2
#define GS_BOUND_MATRIX_EXTERNAL	0x00000100U

typedef struct _GS_BOUND_SINGLE_DATA {
	FMATRIX	matrix ;
	FMATRIX	*root ;
	u_char	reserved44[ 0x0c ] ;
	FVECTOR	bound[ 2 ] ;
} GS_BOUND_SINGLE_DATA ;

typedef struct _GS_BOUND_ARRAY_DATA {
	FMATRIX	matrix ;
	FMATRIX	*root ;
	int		count ;
	u_int	*result ;
	FVECTOR	( *bound )[ 2 ] ;
} GS_BOUND_ARRAY_DATA ;

typedef struct _GS_BOUND_MATRIX_ARRAY_DATA {
	int		count ;
	u_int	*result ;
	FMATRIX	*matrix ;
	FVECTOR	( *bound )[ 2 ] ;
} GS_BOUND_MATRIX_ARRAY_DATA ;

/* COL_AllocBound carves the payload out of the same block, straight after this
   header, and every payload leads with a 16-byte-aligned vector.  Aligning the
   header keeps its size a multiple of 16 at either pointer width, which is what
   makes that placement legal; gs_bound_align_check states it. */
typedef DECL_ALIGN16 struct _GS_BOUND {
	GS_SCENE_LINK	link ;
	struct _GS_BOUND	*next ;
	struct _GS_BOUND	*child ;
	u_int	flags ;
	int		groupMask ;
	int		type ;
	u_int	result ;
	u_int	reserved28 ;
	union {
		GS_BOUND_SINGLE_DATA	*single ;
		GS_BOUND_ARRAY_DATA	*array ;
		GS_BOUND_MATRIX_ARRAY_DATA	*matrixArray ;
	} data ;
} GS_BOUND TYPE_ALIGN16 ;

typedef char gs_bound_align_check[
	sizeof( GS_BOUND ) % 16 == 0 &&
	sizeof( GS_BOUND_SINGLE_DATA ) % 16 == 0 &&
	sizeof( GS_BOUND_ARRAY_DATA ) % 16 == 0 &&
	sizeof( GS_BOUND_MATRIX_ARRAY_DATA ) % 16 == 0 ? 1 : -1 ] ;

typedef char gs_bound_layout_check[
	sizeof( GS_BOUND ) == 0x10 + 8 * sizeof( void * ) &&
	offsetof( GS_BOUND, child ) == 0x8 + 3 * sizeof( void * ) &&
	offsetof( GS_BOUND, result ) == 0x14 + 4 * sizeof( void * ) &&
	offsetof( GS_BOUND, data ) == 0x18 + 5 * sizeof( void * ) &&
	sizeof( GS_BOUND_SINGLE_DATA ) == 0x60 + 4 * sizeof( void * ) &&
	sizeof( GS_BOUND_ARRAY_DATA ) == 0x40 + 4 * sizeof( void * ) &&
	sizeof( GS_BOUND_MATRIX_ARRAY_DATA ) == 4 * sizeof( void * ) ? 1 : -1 ] ;

#endif
