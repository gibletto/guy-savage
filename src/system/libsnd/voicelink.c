#include "mgs_type.h"
#include "libsnd.h"

#include <stddef.h>

static void update_voice_link( void *object )
{
	SD_VOICE_LINK *link = object ;
	SD_VoiceLinkRelease( link ) ;
}

ACT_VTABLE const SD_VoiceLinkVtable = {
	.destroy = ACT_ConstructType_CEF8,
	.update = update_voice_link
} ;

int SD_VoiceLinkCheck( u_int *linkFields )
{
	SD_VOICE_LINK	*link ;
	u_int			*payload ;

	link = ( SD_VOICE_LINK * )( ( u_char * )linkFields - offsetof( SD_VOICE_LINK, tag ) ) ;

	payload = SD_QueueFindTag( link->ctrl->queue, link->tag ) ;
	if( payload != NULL ){
		SD_QueueFreeTag( link->ctrl->queue, payload ) ;
		return 0 ;
	}
	if( link->ctrl->tick_state < 2 ) return 0 ;

	return 1 ;
}

void SD_VoiceLinkRelease( SD_VOICE_LINK *link )
{
	if( SD_VoiceLinkCheck( &link->tag ) ){
		ACT_DestroyNode( &link->node ) ;
	}
}

long SD_VoiceLinkInit( SD_VOICE_LINK *link, SD_STREAM_CTRL *ctrl, u_int tag )
{
	link->tag    = tag ;
	link->ctrl   = ctrl ;
	link->handle = link->node.handle ;

	return 0 ;
}

u_long SD_VoiceLinkCreate( SD_STREAM_CTRL *ctrl, u_int tag )
{
	SD_VOICE_LINK	*link ;
	u_long			handle ;
	long			initResult ;

	link = ( SD_VOICE_LINK * )MEM_Alloc( sizeof( SD_VOICE_LINK ), 2, 16 ) ;
	if( link != NULL ){
		ACT_InitNodeBase( &link->node ) ;
		link->node.vtable = &SD_VoiceLinkVtable ;
	}
	if( link == NULL ) return 0 ;

	handle = ACT_CreateNode( link, 1, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &link->node ) ;
		return 0 ;
	}

	initResult = SD_VoiceLinkInit( link, ctrl, tag ) ;
	if( initResult >= 0 ) return handle ;

	ACT_DestroyNode( &link->node ) ;
	return 0 ;
}

void SD_VoiceLinkNotify( u_int *linkFields )
{
	SD_VOICE_LINK	*link ;

	link = ( SD_VOICE_LINK * )( ( u_char * )linkFields - offsetof( SD_VOICE_LINK, tag ) ) ;
	if( SD_VoiceLinkCheck( linkFields ) ){
		ACT_DestroyActor( link->handle ) ;
	}
}
