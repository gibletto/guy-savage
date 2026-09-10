#include "mgs_type.h"
#include "libsnd.h"
#include "../../game/game_state.h"
#include "../libdg/libdg.h"
#include <string.h>
#include "game.h"
#include "libgcl.h"

typedef struct _SD_CAPTION_CACHE_SLOT {
	void	*data ;
	int		size ;
	int		state ;
	int		subtype ;
} SD_CAPTION_CACHE_SLOT ;

static void *SD_CaptionCachePool ;
static int SD_CaptionCacheCount ;
static SD_CAPTION_CACHE_SLOT *SD_CaptionCacheSlots[ SD_CAPTION_TRACKS ] ;

typedef struct _SD_LINKVAR_GATE {
	u_char	reserved00[ 0x0c ] ;
	u_int	flags ;
} SD_LINKVAR_GATE ;
#define SD_CAPTION_GATE		( ( ( SD_LINKVAR_GATE * )linkvarbuf )->flags )

#define SD_CAPTION_GATE_BOTH		0x11
#define SD_CAPTION_GATE_LO			0x01
#define SD_CAPTION_GATE_HI			0x10
#define SD_CAPTION_CAM_SWAP_CAP		0x0290
#define SD_CAPTION_CAM_SWAP_ACT		0x03f0
#define SD_CAPTION_CAM_HOLD_MASK	0x100003f0U

void SD_InitCaptionCache( int count )
{
	u_char	*base ;
	u_char	*data0 ;
	u_char	*data1 ;
	int		i ;

	if( SD_CaptionCachePool == 0 ){
		base = ( u_char * )MEM_Alloc(
			count * ( 2 * sizeof( SD_CAPTION_CACHE_SLOT ) + 2 * SD_CAPTION_SLOT_DATA_SIZE ), 2, 0x10 ) ;

		data0 = base + 2 * count * sizeof( SD_CAPTION_CACHE_SLOT ) ;
		data1 = data0 + count * SD_CAPTION_SLOT_DATA_SIZE ;

		SD_CaptionCacheCount = count ;
		SD_CaptionCachePool  = base ;
		SD_CaptionCacheSlots[ 0 ] = ( SD_CAPTION_CACHE_SLOT * )base ;
		SD_CaptionCacheSlots[ 1 ] = ( SD_CAPTION_CACHE_SLOT * )( base + count * sizeof( SD_CAPTION_CACHE_SLOT ) ) ;

		for( i = 0 ; i < count ; i++ ){
			SD_CaptionCacheSlots[ 0 ][ i ].data = data0 ;
			data0 += SD_CAPTION_SLOT_DATA_SIZE ;
			SD_CaptionCacheSlots[ 1 ][ i ].data = data1 ;
			data1 += SD_CAPTION_SLOT_DATA_SIZE ;
		}
	}

	for( i = 0 ; i < count ; i++ ){
		SD_CaptionCacheSlots[ 0 ][ i ].state = 0 ;
		SD_CaptionCacheSlots[ 1 ][ i ].state = 0 ;
	}
}

void SD_FreeCaptionCache( void )
{
	if( SD_CaptionCachePool != 0 ){
		MEM_Free( SD_CaptionCachePool ) ;
	}

	SD_CaptionCachePool = 0 ;
	SD_CaptionCacheCount = 0 ;
	SD_CaptionCacheSlots[ 0 ] = NULL ;
	SD_CaptionCacheSlots[ 1 ] = NULL ;
}

void SD_ResetCaptionCacheState( void )
{
	SD_CaptionCachePool = 0 ;
	SD_CaptionCacheCount = 0 ;
	HUD_CaptionSlotIndex = 0 ;
	SD_CaptionCacheSlots[ 0 ] = NULL ;
	SD_CaptionCacheSlots[ 1 ] = NULL ;
}

int SD_CaptionCacheFill( SD_CAPTION_STREAM *obj )
{
	SD_CAPTION_CACHE_SLOT	*slot ;
	SD_QUEUE_MSG			*msg ;
	void					*payload ;
	int						size ;
	int						i ;

	if( SD_CaptionCachePool == 0 ){
		return 0 ;
	}

	slot = SD_CaptionCacheSlots[ obj->channel ] ;

	for( i = 0 ; i < SD_CaptionCacheCount ; i++ ){
		if( slot[ i ].state == 0 ) break ;
	}
	if( i == SD_CaptionCacheCount ){
		return 0 ;
	}

	payload = SD_QueueFindTag( obj->ctrl->queue, obj->tag ) ;
	if( payload == NULL ){
		return 0 ;
	}

	size = SD_QueueTagValue( obj->ctrl->queue, payload ) ;
	msg  = ( SD_QUEUE_MSG * )( ( u_char * )payload - sizeof( SD_QUEUE_MSG ) ) ;

	slot[ i ].size    = size ;
	slot[ i ].subtype = msg->value ;
	memcpy( slot[ i ].data, payload, size ) ;
	SD_QueueFreeTag( obj->ctrl->queue, payload ) ;
	slot[ i ].state = 1 ;

	return 1 ;
}

void *SD_CaptionCacheFetch( SD_CAPTION_STREAM *obj, long channel )
{
	SD_CAPTION_CACHE_SLOT	*slot ;
	SD_QUEUE_MSG			*msg ;
	void					*payload ;
	int						size ;
	int						subtype ;

	slot = NULL ;

	if( SD_CaptionCachePool == 0 ){
		payload = SD_QueueFindTag( obj->ctrl->queue, obj->tag ) ;
		if( payload == NULL ){
			return NULL ;
		}
		size = SD_QueueTagValue( obj->ctrl->queue, payload ) ;
		msg  = ( SD_QUEUE_MSG * )( ( u_char * )payload - sizeof( SD_QUEUE_MSG ) ) ;
		subtype = msg->value ;
	}else{
		slot = SD_CaptionCacheSlots[ obj->channel ] ;
		if( slot->state != 1 ){
			return NULL ;
		}
		payload = slot->data ;
		slot->state = 2 ;
		subtype = slot->subtype ;
		size = slot->size ;
	}

	if( channel == 0 ){
		memcpy( &obj->ring[ 0 ], payload, size ) ;
	}else{
		memcpy( &obj->ring[ 1 ], payload, size ) ;
	}

	if( SD_CaptionRingBufferSetup( obj, subtype, channel ) != 0 ){
		return payload ;
	}

	if( SD_CaptionCachePool == 0 ){
		SD_QueueReleaseTag( obj->ctrl->queue, payload ) ;
	}else if( slot != NULL ){
		slot->state = 1 ;
	}

	return NULL ;
}

int SD_CaptionCachePopFront( SD_CAPTION_STREAM *obj, void *payload )
{
	SD_CAPTION_CACHE_SLOT	*slot ;
	void					*data ;
	int						i ;

	if( SD_CaptionCachePool == 0 ){
		SD_QueueFreeTag( obj->ctrl->queue, payload ) ;
		return 0 ;
	}

	slot = SD_CaptionCacheSlots[ obj->channel ] ;
	data = slot[ 0 ].data ;

	for( i = 0 ; i < SD_CaptionCacheCount - 1 ; i++ ){
		slot[ i ] = slot[ i + 1 ] ;
	}

	slot[ SD_CaptionCacheCount - 1 ].data  = data ;
	slot[ SD_CaptionCacheCount - 1 ].state = 0 ;

	return 0 ;
}

int SD_CaptionRingBufferSetup( SD_CAPTION_STREAM *obj, long size, long channel )
{
	SD_CAPTION_RING	*ring ;
	u_char			*data ;
	u_char			*end ;
	int				*mark ;
	int				*cur ;
	int				*read ;

	ring = &obj->ring[ channel ] ;
	data = ring->data ;
	end  = data + ring->size ;

	if( size <= 0 ){
		mark = NULL ;
		cur  = ( int * )end ;
	}else{
		mark = ( int * )( end - size ) ;
		cur  = mark ;
	}

	read = ( ( int * )data == cur ) ? NULL : ( int * )data ;

	if( channel == 0 ){
		obj->cap_read  = read ;
		obj->cap_cur   = cur ;
		obj->cap_mark  = mark ;
		obj->cap_state = 0 ;
		obj->cap_end   = ( int * )end ;
	}else{
		if( *obj->cap_read <= *read ){
			return 0 ;
		}
		obj->act_read  = read ;
		obj->act_cur   = cur ;
		obj->act_mark  = mark ;
		obj->act_state = 0 ;
		obj->act_end   = ( int * )end ;
	}

	HUD_FontSetBank( 3, end + 4 ) ;

	return 1 ;
}

void SD_CaptionAdvance( SD_CAPTION_STREAM *obj, long channel )
{
	SD_CAPTION_ENTRY	*entry ;
	int					*read ;

	if( channel == 0 ){
		entry = ( SD_CAPTION_ENTRY * )obj->cap_read ;
		read  = ( int * )( ( u_char * )obj->cap_read + entry->length ) ;
		obj->cap_read = read ;
		if( obj->cap_cur <= read ){
			obj->cap_read = NULL ;
		}
	}else{
		entry = ( SD_CAPTION_ENTRY * )obj->act_read ;
		read  = ( int * )( ( u_char * )obj->act_read + entry->length ) ;
		obj->act_read = read ;
		if( obj->act_cur <= read ){
			DBG_Printf( "[%d]-------- caption2 end --------\n", ACT_TimerFrameCount ) ;
			obj->act_read = NULL ;
		}
	}
}

void SD_CaptionStreamTick( SD_CAPTION_STREAM *obj )
{
	SD_CAPTION_ENTRY	*hdr ;
	int					*entry ;
	int					*mark ;
	u_int				gate ;
	u_int				skip ;
	void				*payload ;

	while( SD_CaptionCacheFill( obj ) == 1 ){
	}

	entry = obj->cap_read ;

	for( ; ; ){
		if( entry != NULL ){
			if( obj->cap_state == 0 ){
				hdr = ( SD_CAPTION_ENTRY * )entry ;
				if( obj->ctrl->tick_accum < hdr->startTick ){
					if( obj->act_read == NULL && obj->act_mark == NULL ){
						payload = SD_CaptionCacheFetch( obj, 1 ) ;
						if( payload != NULL ){
							DBG_Printf( "-------- caption2 wakeup --------\n" ) ;
							SD_CaptionCachePopFront( obj, payload ) ;
						}
					}
				}else{
					obj->cap_state = 1 ;
					HUD_CaptionCurrentName    = obj->ctrl->id ;
					HUD_CaptionCurrentHandler = hdr->handler ;
					obj->cap_shown = 0 ;

					gate = SD_CAPTION_GATE ;
					skip = 0 ;
					if( ( gate & SD_CAPTION_GATE_BOTH ) != 0 ){
						skip = gate & SD_CAPTION_GATE_HI ;
						if( ( ( CAM_ViewState.flags3 | CAM_ViewState.flags2 ) & SD_CAPTION_CAM_SWAP_CAP ) != 0 ){
							skip = gate & SD_CAPTION_GATE_LO ;
						}
					}
					if( skip == 0 ){
						HUD_CaptionRender( obj->ctrl->id, ( u_char * )( hdr + 1 ) ) ;
						obj->cap_shown = 1 ;
					}
				}
			}else if( obj->cap_state == 1 ){
				hdr = ( SD_CAPTION_ENTRY * )entry ;
				if( ( ( CAM_ViewState.flags3 | CAM_ViewState.flags2 ) & SD_CAPTION_CAM_HOLD_MASK ) == 0
				 && STG_IsLoadBusy() == 0
				 && ( SD_CAPTION_GATE & SD_CAPTION_GATE_HI ) == 0 ){
					if( ACT_PauseMask == 0 ){
						if( obj->cap_shown == 0 ){
							HUD_CaptionRender( obj->ctrl->id, ( u_char * )( hdr + 1 ) ) ;
						}
						obj->cap_shown = 1 ;
					}else{
						GM_JimakuHide() ;
						obj->cap_shown = 0 ;
					}
				}
				if( hdr->endTick <= obj->ctrl->tick_accum ){
					GM_JimakuHide() ;
					obj->cap_shown = 0 ;
					obj->cap_state = 0 ;
					HUD_CaptionCurrentName    = obj->ctrl->id ;
					HUD_CaptionCurrentHandler = 0 ;
					SD_CaptionAdvance( obj, 0 ) ;
				}
			}

			entry = obj->cap_read ;
			if( entry != NULL ) break ;
		}

		if( obj->cap_mark == 0 ){
			payload = SD_CaptionCacheFetch( obj, 0 ) ;
			if( payload == NULL ){
				if( obj->ctrl->tick_state == 2 ){
					ACT_DestroyNode( &obj->node ) ;
					return ;
				}
			}else{
				SD_CaptionCachePopFront( obj, payload ) ;
			}
			entry = obj->cap_read ;
		}
		if( entry == NULL ) break ;
	}

	mark = obj->cap_mark ;
	if( mark != NULL && obj->ctrl->tick_accum >= *mark ){
		obj->cap_mark = mark + 4 ;
		if( obj->cap_end <= obj->cap_mark ){
			obj->cap_mark = NULL ;
		}
	}
	entry = obj->act_read ;

	if( entry == NULL ){
		mark = obj->act_mark ;
	}else if( obj->act_state == 0 ){
		hdr = ( SD_CAPTION_ENTRY * )entry ;
		if( obj->ctrl->tick_accum < hdr->startTick ){
			mark = obj->act_mark ;
		}else{
			obj->act_shown = 0 ;
			obj->act_state = 1 ;

			gate = SD_CAPTION_GATE ;
			skip = 0 ;
			if( ( gate & SD_CAPTION_GATE_BOTH ) != 0 ){
				skip = gate & SD_CAPTION_GATE_LO ;
				if( ( ( CAM_ViewState.flags3 | CAM_ViewState.flags2 ) & SD_CAPTION_CAM_SWAP_ACT ) == 0 ){
					skip = gate & SD_CAPTION_GATE_HI ;
				}
			}
			if( skip == 0 ){
				HUD_CaptionRender( obj->ctrl->id, ( u_char * )( hdr + 1 ) ) ;
				obj->act_shown = 1 ;
			}
			mark = obj->act_mark ;
		}
	}else if( obj->act_state == 1 ){
		if( ( ( CAM_ViewState.flags3 | CAM_ViewState.flags2 ) & SD_CAPTION_CAM_SWAP_ACT ) == 0
		 && STG_IsLoadBusy() == 0
		 && ( SD_CAPTION_GATE & SD_CAPTION_GATE_HI ) == 0 ){
			if( ACT_PauseMask == 0 ){
				if( obj->act_shown == 0 ){

					HUD_CaptionRender( obj->ctrl->id,
						( u_char * )( ( SD_CAPTION_ENTRY * )obj->cap_read + 1 ) ) ;
				}
				obj->act_shown = 1 ;
			}else{
				GM_JimakuHide() ;
				obj->act_shown = 0 ;
			}
		}

		hdr = ( SD_CAPTION_ENTRY * )entry ;
		if( obj->ctrl->tick_accum < hdr->endTick ){
			mark = obj->act_mark ;
		}else{
			GM_JimakuHide() ;
			obj->act_shown = 0 ;
			obj->act_state = 0 ;
			SD_CaptionAdvance( obj, 1 ) ;

			mark = obj->act_mark ;
			if( obj->act_read == NULL && mark == NULL ){

				HUD_FontSetBank( 3, ( u_char * )obj->cap_end + 4 ) ;
			}
		}
	}else{
		mark = obj->act_mark ;
	}

	if( mark == NULL || obj->ctrl->tick_accum < *mark ){
		return ;
	}

	obj->act_mark = mark + 4 ;
	if( obj->act_end <= obj->act_mark ){
		obj->act_mark = NULL ;
		DBG_Printf( "\t\taction2 end\n" ) ;
		if( obj->act_read == NULL && obj->act_mark == NULL ){
			HUD_FontSetBank( 3, ( u_char * )obj->cap_end + 4 ) ;
		}
	}
}
