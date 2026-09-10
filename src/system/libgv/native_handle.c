#include "native_handle.h"
#include "libgv.h"
#include "../libhzx/libhzx.h"
#include "../libeft/libeft.h"
#include "../../game/camera.h"
#include "native_thread.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef enum {
	HANDLE_ACTOR = 0,
	HANDLE_CLIENT = 2,
	HANDLE_TARGET = 3,
	HANDLE_EFFECT = 4,
	HANDLE_COLLISION = 5
} HANDLE_KIND;

typedef struct {
	void *owner;
	size_t size;
	u_long64 token;
	u_int generation;
	u_int nextFree;
} HANDLE_SLOT;

#define HANDLE_GENERATION_MAX 0x0fffffffU
#define HANDLE_NO_SLOT UINT32_MAX

static HANDLE_SLOT *slots;
static size_t slotCount;
static u_int firstFree = HANDLE_NO_SLOT;

static void handle_failure( char const *reason )
{
	fprintf( stderr, "[native] object handle failure: %s\n", reason );
	fflush( stderr );
	abort();
}

static void retire_slot( u_int index )
{
	HANDLE_SLOT *slot = &slots[ index ];

	slot->owner = NULL;
	slot->size = 0;
	slot->token = 0;
	if( slot->generation < HANDLE_GENERATION_MAX ){
		slot->nextFree = firstFree;
		firstFree = index;
	}
}

static void grow_slots( void )
{
	size_t count = slotCount != 0 ? slotCount * 2 : 64;
	size_t index;
	HANDLE_SLOT *grown;

	if( slotCount > UINT32_MAX / 2 || count > SIZE_MAX / sizeof( *slots ) ){
		handle_failure( "registry capacity exhausted" );
	}
	grown = realloc( slots, count * sizeof( *slots ) );
	if( grown == NULL ) handle_failure( "out of memory" );
	slots = grown;
	for( index = slotCount; index < count; index++ ){
		slots[ index ].owner = NULL;
		slots[ index ].size = 0;
		slots[ index ].token = 0;
		slots[ index ].generation = 0;
		slots[ index ].nextFree = firstFree;
		firstFree = ( u_int )index;
	}
	slotCount = count;
}

static u_long64 register_owner( void *owner, size_t size, HANDLE_KIND kind )
{
	uintptr_t address = ( uintptr_t )owner;
	HANDLE_SLOT *slot;
	u_long64 token;
	u_int index;
	size_t previous;

	if( owner == NULL || size == 0 || size > UINTPTR_MAX - address ){
		handle_failure( "invalid object extent" );
	}
	GS_NativeLock();
	for( previous = 0; previous < slotCount; previous++ ){
		if( slots[ previous ].owner == owner &&
			( slots[ previous ].token >> 60 ) == ( u_int )kind ){
			retire_slot( ( u_int )previous );
			break;
		}
	}
	if( firstFree == HANDLE_NO_SLOT ) grow_slots();
	index = firstFree;
	slot = &slots[ index ];
	firstFree = slot->nextFree;
	slot->generation++;
	token = ( ( u_long64 )kind << 60 ) |
		( ( u_long64 )slot->generation << 32 ) | ( index + 1U );
	slot->owner = owner;
	slot->size = size;
	slot->token = token;
	slot->nextFree = HANDLE_NO_SLOT;
	GS_NativeUnlock();
	return token;
}

static void *resolve_owner( u_long64 token, HANDLE_KIND kind )
{
	u_int index = ( u_int )token;
	void *owner = NULL;

	if( index == 0 || ( token >> 60 ) != ( u_int )kind ) return NULL;
	index--;
	GS_NativeLock();
	if( index < slotCount && slots[ index ].token == token ){
		owner = slots[ index ].owner;
	}
	GS_NativeUnlock();
	return owner;
}

static int has_owner( void const *owner, HANDLE_KIND kind )
{
	size_t index;
	int found = 0;

	if( owner == NULL ) return 0;
	GS_NativeLock();
	for( index = 0; index < slotCount; index++ ){
		if( slots[ index ].owner == owner &&
			( slots[ index ].token >> 60 ) == ( u_int )kind ){
			found = 1;
			break;
		}
	}
	GS_NativeUnlock();
	return found;
}

void GS_HandleRetire( u_long64 token, void const *owner )
{
	u_int index = ( u_int )token;

	if( index == 0 || owner == NULL ) return;
	index--;
	GS_NativeLock();
	if( index < slotCount && slots[ index ].token == token &&
		slots[ index ].owner == owner ) retire_slot( index );
	GS_NativeUnlock();
}

int GS_HandleRetireRange( void const *base, size_t size )
{
	uintptr_t start = ( uintptr_t )base;
	uintptr_t end;
	size_t index;

	if( size == 0 ) return 1;
	if( base == NULL || size > UINTPTR_MAX - start ) return 0;
	end = start + size;
	GS_NativeLock();
	for( index = 0; index < slotCount; index++ ){
		HANDLE_SLOT const *slot = &slots[ index ];
		uintptr_t owner = ( uintptr_t )slot->owner;
		if( slot->owner != NULL && owner < end && start < owner + slot->size ){
			retire_slot( ( u_int )index );
		}
	}
	GS_NativeUnlock();
	return 1;
}

u_long64 GS_HandleRegisterActor( ACT_NODE *owner )
{
	return register_owner( owner, sizeof( *owner ), HANDLE_ACTOR );
}

u_long64 GS_HandleRegisterCollision( COL_OBJ *owner )
{
	return register_owner( owner, sizeof( *owner ), HANDLE_COLLISION );
}

u_long64 GS_HandleRegisterClient( CAM_ATTACH_CLIENT *owner )
{
	return register_owner( owner, sizeof( *owner ), HANDLE_CLIENT );
}

u_long64 GS_HandleRegisterTarget( CAM_ATTACH_TARGET *owner )
{
	return register_owner( owner, sizeof( *owner ), HANDLE_TARGET );
}

u_long64 GS_HandleRegisterEffect( FX_OBJTAG *owner )
{
	return register_owner( owner, sizeof( *owner ), HANDLE_EFFECT );
}

ACT_NODE *GS_HandleResolveActor( u_long64 handle )
{
	return resolve_owner( handle, HANDLE_ACTOR );
}

COL_OBJ *GS_HandleResolveCollision( u_long64 handle )
{
	return resolve_owner( handle, HANDLE_COLLISION );
}

CAM_ATTACH_CLIENT *GS_HandleResolveClient( u_long64 handle )
{
	return resolve_owner( handle, HANDLE_CLIENT );
}

CAM_ATTACH_TARGET *GS_HandleResolveTarget( u_long64 handle )
{
	return resolve_owner( handle, HANDLE_TARGET );
}

FX_OBJTAG *GS_HandleResolveEffect( u_long64 handle )
{
	return resolve_owner( handle, HANDLE_EFFECT );
}

int GS_HandleHasActor( ACT_NODE const *owner )
{
	return has_owner( owner, HANDLE_ACTOR );
}

int GS_HandleHasCollision( COL_OBJ const *owner )
{
	return has_owner( owner, HANDLE_COLLISION );
}
