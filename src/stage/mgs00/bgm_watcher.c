#include "bgm_watcher.h"
#include "player.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libsnd/libsnd.h"

#define MGS00_BGM_FLAG_STARTED		0x01
#define MGS00_BGM_FLAG_STATE_ONE		0x02
#define MGS00_BGM_FLAG_HIGH_RATE		0x04

#define MGS00_BGM_START_TIME		300
#define MGS00_BGM_START_STEP		5
#define MGS00_BGM_RATE_THRESHOLD	0.25F
#define MGS00_BGM_ACTOR_KIND		6
#define MGS00_BGM_ACTOR_PRIORITY	0x80

typedef struct _MGS00_BGM_WATCHER {
	ACT_NODE actor ;
	int flags ;
	int stream ;
	int time ;
	int reserved4c ;
} MGS00_BGM_WATCHER ;

typedef char mgs00_bgm_watcher_size_check[
	sizeof( MGS00_BGM_WATCHER ) == 0x28 + 10 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_bgm_watcher_offset_check[
	offsetof( MGS00_BGM_WATCHER, flags ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_BGM_WATCHER, stream ) == 0x1c + 10 * sizeof( void * ) &&
	offsetof( MGS00_BGM_WATCHER, time ) == 0x20 + 10 * sizeof( void * ) ? 1 : -1 ] ;


static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;

static ACT_VTABLE const BgmWatcherVtable = {
	.destroy = Die,
	.update = Act
} ;

static void Act( void *actorContext )
{
	MGS00_BGM_WATCHER *work = actorContext ;

	int state ;
	float rate ;

	if( MGS00_PlayerWork == NULL || MGS00_PlayerWork->character.actor.handle == 0 ) return ;

	if( ( work->flags & MGS00_BGM_FLAG_STARTED ) == 0 ){
		if( SD_BgmStreamGetStatus() != 1 ) return ;

		work->time -= MGS00_BGM_START_STEP ;
		if( work->time > 0 ) return ;

		work->flags |= MGS00_BGM_FLAG_STARTED ;
		SD_BgmStreamSetAT( work->stream, 0 ) ;
	}

	state = MGS00_PlayerWork->timerReset ;
	rate = MGS00_PlayerWork->chainFade ;
	if( work->flags & MGS00_BGM_FLAG_STATE_ONE ){
		if( state == 7 ){
			SD_BgmStreamSetAT( work->stream, 3 ) ;
			work->flags &= ~( MGS00_BGM_FLAG_STATE_ONE |
				MGS00_BGM_FLAG_HIGH_RATE ) ;
		}
	}else if( state == 1 ){
		SD_BgmStreamSetAT( work->stream, 2 ) ;
		work->flags |= MGS00_BGM_FLAG_STATE_ONE ;
	}else if( ( work->flags & MGS00_BGM_FLAG_HIGH_RATE ) == 0 ){
		if( rate >= MGS00_BGM_RATE_THRESHOLD ){
			SD_BgmStreamSetAT( work->stream, 1 ) ;
			work->flags |= MGS00_BGM_FLAG_HIGH_RATE ;
		}
	}else if( rate < MGS00_BGM_RATE_THRESHOLD ){
		SD_BgmStreamSetAT( work->stream, 4 ) ;
		work->flags &= ~MGS00_BGM_FLAG_HIGH_RATE ;
	}
}

static int get_resources( MGS00_BGM_WATCHER *work,
	u_int streamId )
{
	work->flags = 0 ;
	work->stream = SD_BgmStreamPlay( streamId ) ;
	work->time = MGS00_BGM_START_TIME ;
	return work->stream > 0 ? 1 : -1 ;
}

u_long MGS00_NewBgmStateWatcher( void )
{
	MGS00_BGM_WATCHER *work ;
	u_long handle ;
	u_int streamId ;

	streamId = ( u_int )GCL_GetOptionValue( 'p', -1 ) ;
	work = ( MGS00_BGM_WATCHER * )MEM_Alloc(
		sizeof( MGS00_BGM_WATCHER ), 2, 0x10 ) ;
	if( work != NULL ){
		ACT_InitNodeBase( &work->actor ) ;
		work->actor.vtable = &BgmWatcherVtable ;
	}
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, MGS00_BGM_ACTOR_KIND,
		MGS00_BGM_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}

	if( get_resources( work, streamId ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void Die( void *actorContext,
	u_long flags )
{
	MGS00_BGM_WATCHER *work = actorContext ;

	work->actor.vtable = &BgmWatcherVtable ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}
