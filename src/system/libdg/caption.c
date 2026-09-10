#include "mgs_type.h"
#include "libdg.h"
#include <string.h>
#include "game.h"

static HUD_CAPTION_SLOT HUD_CaptionSlot[ HUD_MAX_CAPTIONS ] ;
static int HUD_CaptionSlotUsed[ HUD_MAX_CAPTIONS ] ;
static HUD_CAPTION_SLOT *HUD_CaptionActiveSlot ;
int HUD_CaptionSlotIndex ;
int HUD_CaptionCurrentHandler ;
int HUD_CaptionCurrentName ;

SD_STREAM_DRIVER HUD_CaptionStreamDriverRec = { NULL, 0, HUD_CaptionCreate } ;

static void destroy_caption( void *object, u_long flags )
{
	HUD_CAPTION_SLOT *slot = object ;
	HUD_CaptionKill( slot, ( u_int )flags ) ;
}

ACT_VTABLE const HUD_CaptionSlotVTable = {
	.destroy = destroy_caption,
	.update = ACT_InvokeVtableSlot
} ;

void HUD_CaptionKill( HUD_CAPTION_SLOT *slot, u_int flags )
{
	slot->node.vtable = &HUD_CaptionSlotVTable ;
	HUD_CaptionCurrentName = 0 ;
	HUD_CaptionCurrentHandler = 0 ;

	if( slot->cap_state == 1 ){
		GM_JimakuHide() ;
	}

	if( HUD_CaptionActiveSlot == slot ){
		HUD_CaptionActiveSlot = NULL ;
	}

	HUD_CaptionSlotUsed[ slot->channel ] = 0 ;
	ACT_ReleaseNode( &slot->node, 0 ) ;

	if( ( flags & ACT_RELEASE_FREEMEM ) && ( ( slot->node.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( slot ) ;
	}
}

void HUD_CaptionReset( HUD_CAPTION_SLOT *slot )
{
	ACT_InitNodeBase( &slot->node ) ;

	slot->tag = 0 ;
	slot->ctrl = NULL ;
	slot->node.vtable = &HUD_CaptionSlotVTable ;
	slot->cap_state = 0 ;
	slot->cap_read = NULL ;
	slot->cap_cur = NULL ;
	slot->cap_mark = NULL ;
	slot->cap_end = NULL ;
	slot->act_state = 0 ;
	slot->act_read = NULL ;
	slot->act_cur = NULL ;
	slot->act_mark = NULL ;
	slot->act_end = NULL ;
	slot->channel = HUD_CaptionSlotIndex ;
	memset( &slot->ring[ 0 ], 0, sizeof( slot->ring[ 0 ] ) ) ;
	slot->node.flags = ( slot->node.flags & ~ACT_NODE_FLAG_KILLTAG ) | ACT_NODE_AUTOKILL ;
}

void HUD_CaptionStart( HUD_CAPTION_SLOT *slot, SD_STREAM_CTRL *stream, u_int tag )
{
	slot->ctrl = stream ;
	slot->tag = tag ;
	slot->tick = SD_CaptionStreamTick ;
	slot->cap_read = NULL ;
	HUD_CaptionActiveSlot = slot ;
}

int HUD_CaptionTryActivate( SD_STREAM_CTRL *stream )
{
	short	priority ;
	short	active_priority ;

	if( HUD_CaptionActiveSlot != NULL ){
		priority = ( short )stream->param ;
		active_priority = ( short )HUD_CaptionActiveSlot->ctrl->param ;
		DBG_Printf( "dup_caption %X %X\n", priority, active_priority ) ;

		if( priority < active_priority ){
			DBG_Printf( "no set\n" ) ;
			return -1 ;
		}

		DBG_Printf( "set dummy\n" ) ;
		HUD_CaptionActiveSlot->tick = SD_StreamQueueCheckDone ;
		HUD_CaptionActiveSlot = NULL ;
	}

	return 0 ;
}

u_long HUD_CaptionCreate( SD_STREAM_CTRL *stream, u_int tag )
{
	HUD_CAPTION_SLOT	*slot ;
	HUD_CAPTION_SLOT	*node ;
	u_long				handle ;
	int					i ;

	if( HUD_CaptionTryActivate( stream ) < 0 ){
		return 0 ;
	}

	HUD_CaptionSlotIndex = -1 ;
	if( HUD_CaptionSlotUsed[ 0 ] == 0 ){
		HUD_CaptionSlotIndex = 0 ;
	}else{
		for( i = 1 ; i < HUD_MAX_CAPTIONS ; i++ ){
			if( HUD_CaptionSlotUsed[ i ] == 0 ){
				HUD_CaptionSlotIndex = i ;
				break ;
			}
		}
	}

	slot = &HUD_CaptionSlot[ HUD_CaptionSlotIndex ] ;
	if( slot != NULL ){
		HUD_CaptionReset( slot ) ;
	}

	handle = ACT_CreateNode( slot, 1, 0xf2, 1 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &slot->node ) ;
	}

	node = ( HUD_CAPTION_SLOT * )ACT_ResolveHandle( handle ) ;
	if( node != NULL ){
		node->node.flags &= ~ACT_NODE_FLAG_KILLTAG ;
		HUD_CaptionSlotUsed[ node->channel ] = 1 ;
		HUD_CaptionStart( node, stream, tag ) ;
	}

	return handle ;
}

int HUD_CaptionSystemInit( void )
{
	HUD_CaptionObjectCreate() ;
	SD_AddStreamDriver( &HUD_CaptionStreamDriverRec, 4 ) ;

	HUD_CaptionActiveSlot = NULL ;
	SD_ResetCaptionCacheState() ;

	HUD_CaptionSlotUsed[ 0 ] = 0 ;
	HUD_CaptionSlotUsed[ 1 ] = 0 ;

	return 0 ;
}

void HUD_CaptionResetAll( int mode, u_int flags )
{
	HUD_CAPTION_SLOT	*slot ;
	int					i ;

	if( flags != 0xffff ) return ;

	if( mode == 1 ){
		HUD_CaptionReset( &HUD_CaptionSlot[ 0 ] ) ;
		HUD_CaptionReset( &HUD_CaptionSlot[ 1 ] ) ;
	}

	if( mode == 0 ){
		for( i = HUD_MAX_CAPTIONS - 1 ; i >= 0 ; i-- ){
			slot = &HUD_CaptionSlot[ i ] ;
			slot->node.vtable->destroy( slot, 2 ) ;
		}
	}
}

void HUD_CaptionInitAll( void )
{
	HUD_CaptionResetAll( 1, 0xffff ) ;
}

void HUD_CaptionShutdownAll( void )
{
	HUD_CaptionResetAll( 0, 0xffff ) ;
}
