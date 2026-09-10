#ifndef __MGS00_FOOTSTAMP_H__
#define __MGS00_FOOTSTAMP_H__

#include "../../system/libgv/libgv.h"
#include "../../system/libdg/libdg.h"

#define MGS00_FOOTSTAMP_FEET		2
#define MGS00_FOOTSTAMP_VERTICES	512

typedef struct _MGS00_FOOTSTAMP_ATTRIBUTE {
	short	r ;
	short	g ;
	short	b ;
	short	a ;
	short	u ;
	short	v ;
	short	q ;
	short	flags ;
} MGS00_FOOTSTAMP_ATTRIBUTE ;

typedef struct _MGS00_FOOTSTAMP_SEGMENT {
	FVECTOR		point0 ;
	FVECTOR		point1 ;
	u_short		life ;
	u_short		flags ;
	struct _MGS00_FOOTSTAMP_SEGMENT	*next ;
} MGS00_FOOTSTAMP_SEGMENT ;

typedef struct _MGS00_FOOTSTAMP_TARGET {
	 	u_long		handle ;
	 	signed char	joint[ MGS00_FOOTSTAMP_FEET ] ;
	 	signed char	variant[ MGS00_FOOTSTAMP_FEET ] ;
	 	short		contactTime[ MGS00_FOOTSTAMP_FEET ] ;
	 	FVECTOR		position[ MGS00_FOOTSTAMP_FEET ] ;
	 	FVECTOR		previousPosition[ MGS00_FOOTSTAMP_FEET ] ;
	 	FVECTOR		normal[ MGS00_FOOTSTAMP_FEET ] ;
	 	FVECTOR		basis[ MGS00_FOOTSTAMP_FEET ] ;
	 	u_int		reserved90[ 4 ] ;
	 	float		forwardSize0 ;
	 	float		forwardSize1 ;
	 	float		halfWidth ;
	 	u_int		flags ;
} MGS00_FOOTSTAMP_TARGET ;

typedef struct _MGS00_FOOTSTAMP_WORK {
	 	ACT_NODE	actor ;
	 	u_int		reserved40 ;
	 	int		segmentCount ;
	 	int		targetCount ;
	 	u_int		color ;
	 	GS_MESH_PART	*segmentMesh ;
	 	GS_MESH_PART	*footMesh ;
	 	DG_TEX		*texture ;
	 	void		*segmentMemory ;
	 	MGS00_FOOTSTAMP_SEGMENT	*activeSegments ;
	 	MGS00_FOOTSTAMP_SEGMENT	*freeSegments ;
	 	MGS00_FOOTSTAMP_TARGET	*targets ;
	 	MGS00_FOOTSTAMP_TARGET	*playerTarget ;
} MGS00_FOOTSTAMP_WORK ;

typedef char mgs00_footstamp_attribute_size_check[
	sizeof( MGS00_FOOTSTAMP_ATTRIBUTE ) == 0x10 ? 1 : -1 ] ;
typedef char mgs00_footstamp_segment_size_check[
	sizeof( MGS00_FOOTSTAMP_SEGMENT ) == 0x30 ? 1 : -1 ] ;
typedef char mgs00_footstamp_target_size_check[
	sizeof( MGS00_FOOTSTAMP_TARGET ) == 0xb0 ? 1 : -1 ] ;
typedef char mgs00_footstamp_work_size_check[
	sizeof( MGS00_FOOTSTAMP_WORK ) == 0x28 + 18 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_footstamp_target_offset_check[
	offsetof( MGS00_FOOTSTAMP_TARGET, position ) == 0x10 &&
	offsetof( MGS00_FOOTSTAMP_TARGET, previousPosition ) == 0x30 &&
	offsetof( MGS00_FOOTSTAMP_TARGET, normal ) == 0x50 &&
	offsetof( MGS00_FOOTSTAMP_TARGET, basis ) == 0x70 &&
	offsetof( MGS00_FOOTSTAMP_TARGET, flags ) == 0xac ? 1 : -1 ] ;
typedef char mgs00_footstamp_work_offset_check[
	offsetof( MGS00_FOOTSTAMP_WORK, segmentCount ) == 0x1c + 10 * sizeof( void * ) &&
	offsetof( MGS00_FOOTSTAMP_WORK, targetCount ) == 0x20 + 10 * sizeof( void * ) &&
	offsetof( MGS00_FOOTSTAMP_WORK, footMesh ) == 0x28 + 11 * sizeof( void * ) &&
	offsetof( MGS00_FOOTSTAMP_WORK, targets ) == 0x28 + 16 * sizeof( void * ) &&
	offsetof( MGS00_FOOTSTAMP_WORK, playerTarget ) == 0x28 + 17 * sizeof( void * ) ? 1 : -1 ] ;

u_long MGS00_NewFootstamp( void ) ;
void MGS00_ResetFootstampData( void ) ;

#endif
