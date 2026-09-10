#include "fx_ring.h"

#include <stdint.h>
#include <string.h>

static u_char *ring_half( FX_SPR_RING *ring )
{
	return ( u_char * )( ring + 1 ) +
		ring->parity * ring->capacity * FX_PACKET_QUADWORD_BYTES ;
}

static int ring_has_space( FX_SPR_RING const *ring, u_int incoming )
{
	uintptr_t start, end ;
	size_t available ;

	if( ring == NULL || ring->parity > 1 || ring->capacity == 0 ||
		ring->capacity > ( SIZE_MAX - sizeof( *ring ) ) /
			( 2 * FX_PACKET_QUADWORD_BYTES ) ||
		ring->count > ring->capacity || incoming > ring->capacity ||
		ring->mem_base == NULL || ring->mem_limit == NULL ) return 0 ;
	start = ( uintptr_t )ring->mem_base ;
	end = ( uintptr_t )ring->mem_limit ;
	if( end < start ) return 0 ;
	available = ( end - start ) / FX_PACKET_QUADWORD_BYTES ;
	return ring->count <= available && incoming <= available - ring->count ;
}

int FX_RingFlush( FX_SPR_RING *ring )
{
	size_t bytes ;

	if( !ring_has_space( ring, 0 ) ) return 0 ;
	bytes = ring->count * FX_PACKET_QUADWORD_BYTES ;
	memcpy( ring->mem_base, ring_half( ring ), bytes ) ;
	ring->mem_base += bytes ;
	ring->count = 0 ;
	ring->parity ^= 1 ;
	ring->cursor = ring_half( ring ) ;
	return 1 ;
}

int FX_RingAppend( FX_SPR_RING *ring, void const *packet, u_int quadwords )
{
	size_t bytes ;

	if( !ring_has_space( ring, quadwords ) ||
		( packet == NULL && quadwords != 0 ) ) return 0 ;
	if( ring->cursor != ring_half( ring ) +
		ring->count * FX_PACKET_QUADWORD_BYTES ) return 0 ;
	if( quadwords == 0 ) return 1 ;
	if( quadwords > ring->capacity - ring->count ){
		if( !FX_RingFlush( ring ) ) return 0 ;
	}
	bytes = quadwords * FX_PACKET_QUADWORD_BYTES ;
	memcpy( ring->cursor, packet, bytes ) ;
	ring->cursor += bytes ;
	ring->count += quadwords ;
	return 1 ;
}
