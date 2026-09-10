#include "stage_tick.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libfs/libfs.h"
#include "../../game/game.h"

#define MGS00_STAGE_TICK_PREVIOUS	0x0010
#define MGS00_STAGE_TICK_NEXT		0x0040
#define MGS00_STAGE_TICK_CONFIRM		0x2000

#define MGS00_STAGE_TICK_CONFIRM_TIME	48
#define MGS00_STAGE_TICK_AUTO_TIME	120
#define MGS00_STAGE_TICK_ACTOR_KIND	7
#define MGS00_STAGE_TICK_ACTOR_PRIORITY	0x80

typedef struct _MGS00_STAGE_TICK_WORK {
	ACT_NODE actor ;
	int mode ;
	int time ;
	int checkMedia ;
	int reserved4c ;
} MGS00_STAGE_TICK_WORK ;

typedef char mgs00_stage_tick_work_size_check[
	sizeof( MGS00_STAGE_TICK_WORK ) == 0x28 + 10 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_stage_tick_work_offset_check[
	offsetof( MGS00_STAGE_TICK_WORK, mode ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_STAGE_TICK_WORK, time ) == 0x1c + 10 * sizeof( void * ) &&
	offsetof( MGS00_STAGE_TICK_WORK, checkMedia ) == 0x20 + 10 * sizeof( void * ) ? 1 : -1 ] ;


static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;

static ACT_VTABLE const StageTickVtable = {
	.destroy = Die,
	.update = Act
} ;

static void construct( MGS00_STAGE_TICK_WORK *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &StageTickVtable ;
	work->time = 0 ;
	work->mode = 0 ;
}

static void Act( void *actorContext )
{
	MGS00_STAGE_TICK_WORK *work = actorContext ;

	u_short press ;

	if( work->time == 0 ){
		press = GV_PadData[ GV_PAD_1_DIRECT ].digitalPress ;
		if( press & MGS00_STAGE_TICK_PREVIOUS ){
			work->mode = 0 ;
		}
		press = GV_PadData[ GV_PAD_1_DIRECT ].digitalPress ;
		if( press & MGS00_STAGE_TICK_NEXT ){
			work->mode = 1 ;
		}
		press = GV_PadData[ GV_PAD_1_DIRECT ].digitalPress ;
		if( press & MGS00_STAGE_TICK_CONFIRM ){
			work->time = MGS00_STAGE_TICK_CONFIRM_TIME ;
		}

		if( work->checkMedia != 0 ){
			work->mode = 0 ;
			work->time = MGS00_STAGE_TICK_AUTO_TIME ;
		}
		return ;
	}

	work->time-- ;
	if( work->time != 0 ) return ;

	if( work->checkMedia != 0 && FS_MediaType() == 0 ){
		work->time = -1 ;
		return ;
	}

	STG_RequestRestart() ;
	STG_FinalizeTransition( work->mode ) ;
	ACT_DestroyNode( &work->actor ) ;
	work->time = -1 ;
}

static int new_stage_tick_no_media( void )
{
	MGS00_STAGE_TICK_WORK *work ;
	int handle ;

	work = ( MGS00_STAGE_TICK_WORK * )MEM_Alloc(
		sizeof( MGS00_STAGE_TICK_WORK ), 2, 0x10 ) ;
	if( work != NULL ) construct( work ) ;
	if( work == NULL ) return 0 ;

	handle = ( int )ACT_CreateNode( &work->actor,
		MGS00_STAGE_TICK_ACTOR_KIND,
		MGS00_STAGE_TICK_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}

	work->checkMedia = 0 ;
	return handle ;
}

void MGS00_RegisterStageTickNoMedia( void )
{
	STG_SetTickCallback( new_stage_tick_no_media ) ;
}

static int new_stage_tick( void )
{
	MGS00_STAGE_TICK_WORK *work ;
	int handle ;

	work = ( MGS00_STAGE_TICK_WORK * )MEM_Alloc(
		sizeof( MGS00_STAGE_TICK_WORK ), 2, 0x10 ) ;
	if( work != NULL ) construct( work ) ;
	if( work == NULL ) return 0 ;

	handle = ( int )ACT_CreateNode( &work->actor,
		MGS00_STAGE_TICK_ACTOR_KIND,
		MGS00_STAGE_TICK_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}

	work->checkMedia = 1 ;
	return handle ;
}

void MGS00_RegisterStageTick( void )
{
	STG_SetTickCallback( new_stage_tick ) ;
}

static void Die( void *actorContext,
	u_long flags )
{
	MGS00_STAGE_TICK_WORK *work = actorContext ;

	work->actor.vtable = &StageTickVtable ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}
