#ifndef __LIBDG_LIGHT_TYPES_H__
#define __LIBDG_LIGHT_TYPES_H__

#include "../../include/mgs_type.h"

#define LIT_FLAG_CHARAONLY		0x0100
#define LIT_FLAG_BGONLY			0x0200
#define LIT_FLAG_SHADOW			0x0400
#define LIT_FLAG_DISABLE		0x8000

#define LIT_TYPE_POINT			0x0001
#define LIT_TYPE_SPOT			0x0002
#define LIT_TYPE_LINE			0x0004
#define LIT_TYPE_BLACKPOINT		0x0010
#define LIT_TYPE_PARALLEL		0x0020
#define LIT_TYPE_DYNAMIC		0x0100
#define LIT_TYPE_DISABLE		0x4000
#define LIT_TYPE_CHANGE			0x8000

#define DG_MAX_FIXED_LIGHTS		16
#define MAX_TMPLIGHTS			32
#define FIXLIGHT_CHANGE			0x0001

extern FMATRIX	DG_LightMatrices[ 2 ] ;

#define DG_LightMatrix		DG_LightMatrices[ 0 ]
#define DG_ColorMatrix		DG_LightMatrices[ 1 ]

typedef struct _LIT_POINT {
	FVECTOR	point ;
	CVECTOR	color ;
	float	r_range ;
	float	e_range ;
	int	flag ;
} LIT_POINT ;

typedef struct _LIT_SPOT {
	FVECTOR	bound_max ;
	FVECTOR	bound_min ;
	FVECTOR	point ;
	FVECTOR	dir ;
	CVECTOR	color ;
	float	umbra ;
	float	penumbra ;
	int	flag ;
} LIT_SPOT ;

typedef struct _LIT_LINE {
	FVECTOR	bound_max ;
	FVECTOR	bound_min ;
	FVECTOR	point ;
	FVECTOR	dir ;
	CVECTOR	color ;
	float	r_range ;
	int	pad ;
	int	flag ;
} LIT_LINE ;

typedef struct _LIT_BLACKPOINT {
	FVECTOR	bound_max ;
	FVECTOR	bound_min ;
	FVECTOR	point ;
	float	r_range ;
	int	flag ;
	int	pad[ 2 ] ;
} LIT_BLACKPOINT ;

typedef struct _LIT_PARALLEL {
	FVECTOR	bound_max ;
	FVECTOR	bound_min ;
	FVECTOR	dir ;
	CVECTOR	color ;
	CVECTOR	ambient ;
	float	force ;
	int	flag ;
} LIT_PARALLEL ;

/* A .lit file record, read in place: the file writes a 32-bit offset into the
   last eight bytes and FS_LoadLight replaces it with the resolved pointer, so
   the slot is declared wide enough for either and the record stays 0x30. */
typedef struct _LIT_GRP {
	FVECTOR	bound_max ;
	FVECTOR	bound_min ;
	int	n_lights ;
	u_int	type ;
	union {
		void	*lit ;
		u_char	litSlot[ 8 ] ;
	} ;
} LIT_GRP ;

typedef struct _LIT_DEF {
	FVECTOR	dir ;
	CVECTOR	color ;
	CVECTOR	ambient ;
	int	n_lit_group ;
	int	pad ;
} LIT_DEF ;

static inline LIT_GRP *DG_LightGroups( LIT_DEF *definition )
{
	return ( LIT_GRP * )( ( u_char * )definition + sizeof( *definition ) ) ;
}

static inline LIT_GRP const *DG_LightGroupsConst( LIT_DEF const *definition )
{
	return ( LIT_GRP const * )( ( u_char const * )definition + sizeof( *definition ) ) ;
}

typedef struct _FIXLIGHT {
	int	map_id ;
	int	flag ;
	int	pad ;
	LIT_DEF	*FixedLights ;
} FIXLIGHT ;

typedef struct _DG_TLIGHT {
	LIT_DEF			TmpLightDef ;
	LIT_GRP		TmpLightGrp[ 3 ] ;
	LIT_POINT	points[ MAX_TMPLIGHTS ] ;
	LIT_SPOT	spots[ MAX_TMPLIGHTS ] ;
	LIT_BLACKPOINT	blacks[ MAX_TMPLIGHTS ] ;
} DG_TLIGHT ;

extern FIXLIGHT	DG_FixedLights[ DG_MAX_FIXED_LIGHTS ] ;
extern DG_TLIGHT	DG_TLights[ 2 ] ;
extern int	DG_LightClock ;

typedef char LIT_POINT_size_check[ sizeof( LIT_POINT ) == 0x20 ? 1 : -1 ] ;
typedef char LIT_SPOT_size_check[ sizeof( LIT_SPOT ) == 0x50 ? 1 : -1 ] ;
typedef char LIT_LINE_size_check[ sizeof( LIT_LINE ) == 0x50 ? 1 : -1 ] ;
typedef char LIT_BLACKPOINT_size_check[ sizeof( LIT_BLACKPOINT ) == 0x40 ? 1 : -1 ] ;
typedef char LIT_PARALLEL_size_check[ sizeof( LIT_PARALLEL ) == 0x40 ? 1 : -1 ] ;
typedef char LIT_PARALLEL_color_check[ __builtin_offsetof( LIT_PARALLEL, color ) == 0x30 ? 1 : -1 ] ;
typedef char LIT_PARALLEL_ambient_check[ __builtin_offsetof( LIT_PARALLEL, ambient ) == 0x34 ? 1 : -1 ] ;
typedef char LIT_PARALLEL_flag_check[ __builtin_offsetof( LIT_PARALLEL, flag ) == 0x3c ? 1 : -1 ] ;
typedef char LIT_GRP_size_check[ sizeof( LIT_GRP ) == 0x30 ? 1 : -1 ] ;
typedef char LIT_GRP_count_check[ __builtin_offsetof( LIT_GRP, n_lights ) == 0x20 ? 1 : -1 ] ;
typedef char LIT_GRP_type_check[ __builtin_offsetof( LIT_GRP, type ) == 0x24 ? 1 : -1 ] ;
typedef char LIT_GRP_lit_check[ __builtin_offsetof( LIT_GRP, lit ) == 0x28 ? 1 : -1 ] ;
typedef char LIT_DEF_size_check[ sizeof( LIT_DEF ) == 0x20 ? 1 : -1 ] ;
typedef char DG_TLIGHT_header_check[ __builtin_offsetof( DG_TLIGHT, TmpLightGrp ) == sizeof( LIT_DEF ) ? 1 : -1 ] ;
typedef char FIXLIGHT_size_check[ sizeof( FIXLIGHT ) == 0x8 + 2 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_TLIGHT_size_check[ sizeof( DG_TLIGHT ) == 0x16b0 ? 1 : -1 ] ;
typedef char DG_TLIGHT_group_check[ __builtin_offsetof( DG_TLIGHT, TmpLightGrp ) == 0x20 ? 1 : -1 ] ;
typedef char DG_TLIGHT_point_check[ __builtin_offsetof( DG_TLIGHT, points ) == 0xb0 ? 1 : -1 ] ;
typedef char DG_TLIGHT_spot_check[ __builtin_offsetof( DG_TLIGHT, spots ) == 0x4b0 ? 1 : -1 ] ;
typedef char DG_TLIGHT_black_check[ __builtin_offsetof( DG_TLIGHT, blacks ) == 0xeb0 ? 1 : -1 ] ;

#endif
