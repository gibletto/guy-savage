#include "mgs_type.h"
#include "libsnd.h"
#include <string.h>

static u_int SD_PcmChannelUsedMask ;
static u_int SD_PcmChannelPauseMask ;
static SD_PCM_CTRL SD_PcmGlobalCtrl ;

#define SD_STREAM_HDR_B_RATE		48000
#define SD_STREAM_HDR_B_HDRSIZE	0x7f8
#define SD_STREAM_HDR_B_BLOCK		0x110

#define SD_MSG_HEADER( _payload )	( ( SD_QUEUE_MSG * )( ( u_char * )(_payload) - sizeof( SD_QUEUE_MSG ) ) )

SD_PCM_DRIVER_TYPE SD_PcmDriverTypeTable[ 2 ] = {
	{ SD_STREAM_TYPE_STV, SD_SendCmdCD, SD_SendCmdD1, SD_SendCmdC8,
	  SD_SendCmdC3, SD_SendCmdC4, SD_SendCmdC5, SD_SendCmdC6, SD_SendCmdC9,
	  SD_SendCmdD4, SD_SendCmdD5, SD_SendCmdD2, SD_ParseStreamHeaderA },
	{ SD_STREAM_TYPE_MTA, SD_SendCmd92, SD_SendCmd96, SD_SendCmd8A,
	  SD_SendCmd83, SD_SendCmd84, SD_SendCmd85, SD_SendCmd86, SD_SendCmd8B,
	  SD_SendCmd99, SD_SendCmd9A, SD_SendCmd97, SD_ParseStreamHeaderB }
} ;

SD_STREAM_DRIVER SD_PcmStreamDriver = { NULL, 0, SD_NewStreamDriver } ;

ACT_VTABLE const SD_PcmDriverVtable = {
	.destroy = ACT_DestructObjectB,
	.update = ACT_InvokeMemberVirtual
} ;

static int get_free_channel( void ) ;

static inline __attribute__(( always_inline )) float sd_stream_safe_div( float numerator, float denominator )
{
	return numerator / denominator ;
}

void SD_ParseStreamHeaderA( int channel, SD_STREAM_INFO *dst, void const *hdr )
{
	SD_STREAM_HDR_A const	*h ;
	int						rate ;
	int						size ;
	int						channels ;

	( void )channel ;
	memset( dst, 0, sizeof( SD_STREAM_INFO ) ) ;
	h = ( SD_STREAM_HDR_A const * )hdr ;

	rate = h->rate[ 0 ] | ( h->rate[ 1 ] << 8 ) | ( h->rate[ 2 ] << 16 ) | ( h->rate[ 3 ] << 24 ) ;
	dst->rate = rate ;

	size = h->size[ 0 ] | ( h->size[ 1 ] << 8 ) | ( h->size[ 2 ] << 16 ) | ( h->size[ 3 ] << 24 ) ;
	dst->size = size ;

	channels = ( h->mono_flag == '1' ) ? 1 : 2 ;
	dst->channels = channels ;

	if( size < 0 ) size += 15 ;
	dst->duration = ( int )sd_stream_safe_div(
		( float )( ( size >> 4 ) * 0x1c ) * 300.0F,
		( float )( rate * channels ) ) ;
}

void SD_ParseStreamHeaderB( int channel, SD_STREAM_INFO *dst, void const *hdr )
{
	SD_STREAM_HDR_B const	*h ;
	int						size ;
	int						channels ;

	( void )channel ;
	memset( dst, 0, sizeof( SD_STREAM_INFO ) ) ;
	dst->rate = SD_STREAM_HDR_B_RATE ;

	h = ( SD_STREAM_HDR_B const * )hdr ;
	size = h->size - SD_STREAM_HDR_B_HDRSIZE ;
	dst->size = size ;

	channels = h->channels ;
	dst->channels = channels ;

	dst->duration = (int)( ( (float)( ( size / SD_STREAM_HDR_B_BLOCK ) << 8 ) * 300.0F )
						 / (float)( ( channels * SD_STREAM_HDR_B_RATE ) / 2 ) ) ;
}

SD_PCM_DRIVER_TYPE *SD_FindStreamDriverType( u_int stream_type )
{
	SD_PCM_DRIVER_TYPE	*type ;
	u_int				i ;

	type = SD_PcmDriverTypeTable ;
	for( i = 0 ; i < NELEMS( SD_PcmDriverTypeTable ) ; i ++ ){
		if( type->stream_type == stream_type ) return type ;
		type ++ ;
	}
	return NULL ;
}

static int get_free_channel( void )
{
	if( !( SD_PcmChannelUsedMask & 1 ) ){
		SD_PcmChannelUsedMask |= 1 ;
		return 0 ;
	} else if( !( SD_PcmChannelUsedMask & 2 ) ){
		SD_PcmChannelUsedMask |= 2 ;
		return 1 ;
	}
	return -1 ;
}

int SD_StreamSdGetChannelNo( int chan )
{
	if( chan < 0 ){
		return get_free_channel() ;
	}
	if( ( SD_PcmChannelUsedMask & ( 1 << chan ) ) != 0 ){

		DBG_Printf( "USED CHANNEL %X %d\n", SD_PcmChannelUsedMask, chan ) ;
		return -1 ;
	}
	SD_PcmChannelUsedMask |= ( 1 << chan ) ;
	return chan ;
}

void SD_StreamUpdateVolume( SD_PCM_CTRL *ctrl )
{
	SD_STREAM_CTRL	*owner ;
	long			dist ;
	int				level ;

	owner = ctrl->owner ;
	if( owner == NULL ) return ;

	dist = ctrl->type->getStatus( ctrl->channel ) ;
	level = 0 ;
	if( dist > 3 ){
		level = ctrl->type->getLevel( ctrl->channel ) ;
		level = ( level * 3 ) / 10 ;
	}

	if( owner->tick_accum < 0 && level == 0 ){
		owner->tick_accum = 0 ;
	} else if( level < 1 ){
		if( owner->tick_accum > 0 && level == 0 ){
			SD_StreamSetDieState( ctrl ) ;
		}
	} else {
		level = (int)( (float)level * 3.0F * 0.5F ) ;
		owner->last_tick = level ;
		while( ( level - owner->tick_accum ) > 5 ){
			owner->tick_accum += 5 ;
		}
		if( owner->tick_accum < level ){
			owner->tick_accum += 5 ;
		}
	}
}

void SD_StreamDeadState( SD_PCM_CTRL *ctrl )
{
	ctrl->owner->frozen = 0 ;
	ctrl->owner->last_tick = -1 ;
}

void SD_StreamDieWaitState( SD_PCM_CTRL *ctrl )
{
	long	dist ;

	SD_StreamUpdateVolume( ctrl ) ;
	dist = ctrl->type->getStatus( ctrl->channel ) ;
	DBG_Printf( "DieWait %d\n", dist ) ;
	if( dist < 2 ){
		ctrl->tick = SD_StreamDeadState ;
		ACT_DestroyActor( ctrl->handle ) ;
	}
}

void SD_StreamSetDieState( SD_PCM_CTRL *ctrl )
{
	ctrl->tick = SD_StreamDieWaitState ;
}

void SD_StreamUpdateState( SD_PCM_CTRL *ctrl )
{
	SD_QUEUE		*queue ;
	SD_QUEUE_MSG	*msg ;
	void			*payload ;
	int				playPos ;
	int				room ;
	int				consumed ;

	SD_StreamUpdateVolume( ctrl ) ;

	if( ctrl->pending == NULL ){
		queue = ctrl->queue ;
	} else {
		playPos = ctrl->type->getPlayPos( ctrl->channel ) ;
		if( playPos < ctrl->consumed ) return ;

		SD_QueueFreeTag( ctrl->queue, ctrl->pending ) ;
		ctrl->pending = NULL ;

		if( ctrl->limit >= ctrl->info.size && !ctrl->more ){
			SD_StreamSetDieState( ctrl ) ;
			return ;
		}
		queue = ctrl->queue ;
	}

	for( ;; ){
		payload = SD_QueueFindTag( queue, ctrl->tag ) ;
		if( payload == NULL ) return ;

		room = ctrl->type->getRoom( ctrl->channel ) ;
		msg = SD_MSG_HEADER( payload ) ;
		if( msg->value != 0 ) break ;

		SD_QueueFreeTag( ctrl->queue, payload ) ;
		queue = ctrl->queue ;
	}

	consumed = ctrl->consumed + msg->value ;
	if( consumed <= room ){
		ctrl->consumed = consumed ;
		ctrl->pending = payload ;
		ctrl->limit += msg->size - sizeof( SD_QUEUE_MSG ) ;
		ctrl->type->commit( ctrl->channel, payload, msg->value ) ;
		return ;
	}
	SD_QueueReleaseTag( ctrl->queue, payload ) ;
}

void SD_StreamStartState( SD_PCM_CTRL *ctrl )
{
	long	dist ;

	dist = ctrl->type->getStatus( ctrl->channel ) ;
	if( dist > 2 ){
		SD_QueueFreeTag( ctrl->queue, ctrl->pending ) ;
		ctrl->pending = NULL ;
		ctrl->tick = SD_StreamUpdateState ;
		SD_StreamUpdateState( ctrl ) ;
		ctrl->type->start( ctrl->channel ) ;
	}
}

int SD_StreamInitBuffer( SD_PCM_CTRL *ctrl )
{
	void	*payload ;

	payload = SD_QueueFindTag( ctrl->queue, ctrl->tag ) ;
	ctrl->type->init( ctrl->channel, payload ) ;
	ctrl->type->fillHeader( ctrl->channel, &ctrl->info, payload ) ;
	ctrl->type->setPanRange( ctrl->channel, 0, 0x7f ) ;

	ctrl->pending = payload ;
	ctrl->consumed = 0 ;
	ctrl->more = 0 ;

	if( ctrl->owner != NULL ){
		ctrl->owner->frozen = ctrl->info.duration ;
	}
	return 0 ;
}

int SD_InitStreamDriver( SD_PCM_DRIVER *drv, SD_STREAM_CTRL *owner, u_int stream_type, u_int channel )
{
	SD_PCM_CTRL	*ctrl ;

	ctrl = &drv->ctrl ;
	ctrl->type = SD_FindStreamDriverType( stream_type ) ;
	if( ctrl->type == NULL ) return -1 ;

	ctrl->owner = owner ;
	owner->sd_channel = ( short )channel ;
	ctrl->channel = channel ;
	ctrl->tag = stream_type ;
	ctrl->queue = owner->queue ;
	owner->tick_accum = -1 ;
	owner->frozen = -1 ;
	ctrl->handle = drv->node.handle ;
	ctrl->tick = SD_StreamStartState ;

	if( SD_StreamInitBuffer( ctrl ) < 0 ) return -1 ;

	DBG_Printf( "NewStreamSoundDriver end\n" ) ;
	return 1 ;
}

u_long SD_NewStreamDriver( SD_STREAM_CTRL *ctrl, u_int type )
{
	SD_PCM_DRIVER	*drv ;
	u_long			handle ;
	int				channel ;
	long			initResult ;

	channel = ctrl->sd_channel ;
	if( channel < 0 ){
		channel = get_free_channel() ;
		if( channel < 0 ) return 0 ;
	}

	drv = ( SD_PCM_DRIVER * )MEM_Alloc( sizeof( SD_PCM_DRIVER ), 2, 0x10 ) ;
	if( drv == NULL ) return 0 ;
	ACT_InitNodeBase( &drv->node ) ;
	drv->node.vtable = &SD_PcmDriverVtable ;

	handle = ACT_CreateNode( drv, 1, 0xf2, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &drv->node ) ;
		return 0 ;
	}

	initResult = SD_InitStreamDriver( drv, ctrl, type, channel ) ;
	if( initResult >= 0 ) return handle ;

	ACT_DestroyNode( &drv->node ) ;
	return 0 ;
}

void SD_StreamPauseOn( void )
{
	DBG_Printf( "GM_StreamSdPauseOn\n" ) ;
}

void SD_StreamPauseOff( void )
{
	DBG_Printf( "GM_StreamSdPauseOff\n" ) ;
}

void SD_StreamPauseControl( int chan, int on )
{
	u_int	bit ;

	DBG_Printf( "GM_StreamSdPauseControl %d %d\n", chan, on ) ;
	bit = 1 << chan ;
	if( on == 0 ){
		SD_PcmChannelPauseMask &= ~bit ;
	} else {
		SD_PcmChannelPauseMask |= bit ;
	}
}

int SD_InitSystem( void )
{
	SD_PcmChannelUsedMask = 0 ;
	SD_PcmChannelPauseMask = 0 ;
	SD_AddStreamDriver( &SD_PcmStreamDriver, CHANK_TYPE_PCM ) ;
	return 0 ;
}

int SD_PcmStreamOpen( SD_QUEUE *queue, u_int stream_type )
{
	SD_PCM_DRIVER_TYPE	*driverType ;

	driverType = SD_FindStreamDriverType( stream_type ) ;
	SD_PcmGlobalCtrl.type = driverType ;
	if( driverType == NULL ) return -1 ;

	SD_PcmGlobalCtrl.queue = queue ;
	SD_PcmGlobalCtrl.tag = stream_type ;
	SD_PcmGlobalCtrl.channel = 0 ;
	if( SD_StreamInitBuffer( &SD_PcmGlobalCtrl ) < 0 ) return -1 ;

	SD_PcmGlobalCtrl.handle = 0 ;
	SD_PcmGlobalCtrl.tick = SD_StreamStartState ;
	SD_PcmGlobalCtrl.more = 1 ;
	return 0 ;
}

int SD_PcmStreamIsActive( void )
{
	if( SD_PcmGlobalCtrl.queue == NULL ) return TRUE ;
	return ( *SD_PcmGlobalCtrl.type->getStatus )( SD_PcmGlobalCtrl.channel ) ;
}

int SD_PcmStreamUpdate( void )
{
	( *SD_PcmGlobalCtrl.tick )( &SD_PcmGlobalCtrl ) ;
	return SD_PcmGlobalCtrl.tick != SD_StreamDeadState ;
}

void SD_PcmStreamClose( void )
{
	( *SD_PcmGlobalCtrl.type->stop )( 0, 1 ) ;
}

void SD_BgmStop( void )
{
	( *SD_PcmGlobalCtrl.type->stop )( 0, 2 ) ;
}

void SD_BgmPause( void )
{
	( *SD_PcmGlobalCtrl.type->pause )( 0 ) ;
}
