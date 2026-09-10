#ifndef MGS00_BREAK_CALLBACK_PRIMITIVE_H
#define MGS00_BREAK_CALLBACK_PRIMITIVE_H

#include "../../system/libgv/libgv.h"
#include "../../system/libdg/libdg.h"

#define MGS00_PRIMITIVE_SLOT_COUNT 256

typedef struct _MGS00_PRIMITIVE_ATTRIBUTE {
	short r ;
	short g ;
	short b ;
	short a ;
	short u0 ;
	short v0 ;
	short q0 ;
	short adc0 ;
	short scaleX ;
	short scaleY ;
	short reserved14 ;
	short reserved16 ;
	short u1 ;
	short v1 ;
	short q1 ;
	short adc1 ;
} MGS00_PRIMITIVE_ATTRIBUTE ;

typedef struct _MGS00_PRIMITIVE_WORK {
	ACT_NODE actor ;
	float wave[ MGS00_PRIMITIVE_SLOT_COUNT ][ 2 ] ;
	u_int slot[ MGS00_PRIMITIVE_SLOT_COUNT ] ;
	u_int defaultColor ;
	GS_MESH_PART *part ;
	u_int reservedC48[ 2 ] ;
} MGS00_PRIMITIVE_WORK ;

typedef char mgs00_primitive_attribute_size_check[
	sizeof( MGS00_PRIMITIVE_ATTRIBUTE ) == 0x20 ? 1 : -1 ] ;
typedef char mgs00_primitive_work_size_check[
	sizeof( MGS00_PRIMITIVE_WORK ) == 0xc20 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_primitive_work_offset_check[
	offsetof( MGS00_PRIMITIVE_WORK, wave ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_PRIMITIVE_WORK, slot ) == 0x818 + 10 * sizeof( void * ) &&
	offsetof( MGS00_PRIMITIVE_WORK, defaultColor ) == 0xc18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_PRIMITIVE_WORK, part ) == 0xc18 + 11 * sizeof( void * ) ? 1 : -1 ] ;


MGS00_PRIMITIVE_WORK *MGS00_GetBreakPrimitive( void ) ;
typedef char mgs00_primitive_mesh_stream_check[
	offsetof( GS_MESH_PART, bufferClock ) == 0x94 + 6 * sizeof( void * ) &&
	offsetof( GS_MESH_PART, row ) == 0x1f0 + 12 * sizeof( void * ) &&
	sizeof( GS_MESH_ROW ) == 0x8 + 6 * sizeof( void * ) &&
	offsetof( GS_MESH_ROW, vertexStream ) == 0x8 + 4 * sizeof( void * ) &&
	offsetof( GS_MESH_ROW, attributeStream ) == 0x8 + 5 * sizeof( void * ) ? 1 : -1 ] ;
void MGS00_ResetBreakPrimitiveData( void ) ;

#endif
