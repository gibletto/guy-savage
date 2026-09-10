#include "mgs_type.h"
#include "libhzx.h"

#include "../libeft/libeft.h"

COL_HITENTRY COL_HitBuffer[COL_HITBUF_SLOTS];
u_int COL_HitBufferCount;
u_int COL_HitBufferReserved;

static u_int COL_CandidatePendingFlag;

#define COL_HITBUF_RESET_DIST			1.0e7f
#define COL_HITENTRY_DEFAULT_FLAGS		0x02000000

static FVECTOR const HitEntryResetVec = { 0.0f, 0.0f, 0.0f, 1.0f } ;

static void	reset_hit_slots( void ) ;

static void reset_hit_slots( void )
{
	COL_HITENTRY	*entry;
	int				i;

	COL_HitBufferCount = 0;
	entry = COL_HitBuffer;
	for( i = 0; i < COL_HITBUF_SLOTS; i++ ){
		entry->id = 0;
		entry->operation = 0;
		entry->target = 0;
		entry->distance = COL_HITBUF_RESET_DIST;
		entry->payload.source = HitEntryResetVec;
		entry->payload.point = HitEntryResetVec;
		entry->payload.collision = 0;
		entry->payload.sourceFlags = COL_HITENTRY_DEFAULT_FLAGS;
		entry->payload.hitFlags = 0;
		entry++;
	}
}

void COL_ResetHitBuffer( void )
{
	COL_HitBufferReserved = 0;
	reset_hit_slots();
}

void COL_ResolveNearestHit( void )
{
	COL_HITENTRY	*entry;
	float			bestDist;
	int				bestIndex;
	int				i;

	if( COL_HitBufferCount != 0 ){
		bestIndex = -1;
		bestDist = COL_HITBUF_RESET_DIST;
		for( i = 0; i < ( int )COL_HitBufferCount; i++ ){
			if( COL_HitBuffer[ i ].distance < bestDist ){
				bestDist = COL_HitBuffer[ i ].distance;
				bestIndex = i;
			}
		}
		if( bestIndex >= 0 ){
			entry = &COL_HitBuffer[ bestIndex ];
			FX_ObjTagDispatch( entry->id, entry->operation,
				entry->target,
				&entry->payload, NULL, NULL );
		}
		reset_hit_slots();
	}
}

int COL_QueueHitCandidate( u_long64 id, u_int operation,
	FX_OBJTAG *target, COL_HIT_PAYLOAD const *payload, float distance )
{
	COL_HITENTRY	*entry ;
	u_int			index ;

	index = COL_HitBufferCount ;
	if( index >= COL_HITBUF_SLOTS ){
		return 0 ;
	}

	entry = &COL_HitBuffer[ index ] ;
	entry->id = id ;
	entry->operation = operation ;
	entry->target = target ;
	entry->distance = distance ;
	entry->payload = *payload ;
	COL_HitBufferCount = index + 1 ;
	return 1 ;
}

void COL_ClearPendingFlag( void )
{
	COL_CandidatePendingFlag = 0;
}
