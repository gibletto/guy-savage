#ifndef __MGS00_EFFECT_POOL_H__
#define __MGS00_EFFECT_POOL_H__

#include "../../system/libdg/libdg.h"

#define MGS00_EFFECT_POOL_COUNT		128
#define MGS00_EFFECT_POOL_PAIR_COUNT	16

typedef struct _MGS00_EFFECT_POOL_ATTRIBUTE {
	short r ;
	short g ;
	short b ;
	short a ;
	short u ;
	short v ;
	short q ;
	short adc ;
} MGS00_EFFECT_POOL_ATTRIBUTE ;

typedef struct _MGS00_EFFECT_POOL_CLIENT {
	struct _MGS00_EFFECT_POOL_CLIENT *next ;
} MGS00_EFFECT_POOL_CLIENT ;

typedef struct _MGS00_EFFECT_POOL_WORK {
	ACT_NODE actor ;
	GS_MESH_PART *primitive[ MGS00_EFFECT_POOL_COUNT ] ;
	u_long64 usedBitmap[ 2 ] ;
	int freeCount ;
	int bitmapWordCount ;
	MGS00_EFFECT_POOL_CLIENT *clientHead ;
	MGS00_EFFECT_POOL_CLIENT *clientTail ;
} MGS00_EFFECT_POOL_WORK ;

typedef char mgs00_effect_pool_attribute_size_check[
	sizeof( MGS00_EFFECT_POOL_ATTRIBUTE ) == 0x10 ? 1 : -1 ] ;
typedef char mgs00_effect_pool_work_size_check[
	sizeof( MGS00_EFFECT_POOL_WORK ) == 0x30 + 140 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_effect_pool_work_offset_check[
	offsetof( MGS00_EFFECT_POOL_WORK, primitive ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_EFFECT_POOL_WORK, usedBitmap ) == 0x18 + 138 * sizeof( void * ) &&
	offsetof( MGS00_EFFECT_POOL_WORK, freeCount ) == 0x28 + 138 * sizeof( void * ) &&
	offsetof( MGS00_EFFECT_POOL_WORK, bitmapWordCount ) == 0x2c + 138 * sizeof( void * ) &&
	offsetof( MGS00_EFFECT_POOL_WORK, clientHead ) == 0x30 + 138 * sizeof( void * ) &&
	offsetof( MGS00_EFFECT_POOL_WORK, clientTail ) == 0x30 + 139 * sizeof( void * ) ? 1 : -1 ] ;

void MGS00_EffectPoolRegisterClient( MGS00_EFFECT_POOL_CLIENT *client ) ;
void MGS00_EffectPoolUnregisterClient( MGS00_EFFECT_POOL_CLIENT *client ) ;
int MGS00_EffectPoolAvailable( void ) ;
int MGS00_EffectPoolIsTail( MGS00_EFFECT_POOL_CLIENT const *client ) ;
int MGS00_EffectPoolFindFree( void ) ;
GS_MESH_PART *MGS00_EffectPoolAcquire( int index ) ;
void MGS00_EffectPoolRelease( int index ) ;
void MGS00_EffectPoolSetPairCount( GS_MESH_PART *part, int count,
	short alpha ) ;
u_long MGS00_NewEffectPool( void ) ;

#endif
