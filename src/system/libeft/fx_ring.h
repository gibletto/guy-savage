#ifndef FX_RING_H
#define FX_RING_H

#include "../../include/mgs_type.h"

enum { FX_PACKET_QUADWORD_BYTES = 16 } ;

typedef struct _FX_SPR_RING {
	u_int	parity ;
	u_int	count ;
	u_int	capacity ;
	u_char	*cursor ;
	u_char	*mem_base ;
	u_char	*mem_limit ;
	u_char	reserved18[ 8 ] ;
} FX_SPR_RING ;

typedef char fx_spr_ring_size_check[
	sizeof( FX_SPR_RING ) == 0x10 + 4 * sizeof( void * ) ? 1 : -1 ] ;

#ifdef __cplusplus
extern "C" {
#endif

int FX_RingAppend( FX_SPR_RING *ring, void const *packet, u_int quadwords ) ;
int FX_RingFlush( FX_SPR_RING *ring ) ;

#ifdef __cplusplus
}
#endif

#endif
