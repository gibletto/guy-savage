#include "player_frame_proc.h"
#include "player.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libgcl/libgcl.h"

#define MGS00_PLAYER_FRAME_PROC_ACTOR_KIND	6
#define MGS00_PLAYER_FRAME_PROC_PRIORITY	0x80

typedef struct _MGS00_PLAYER_FRAME_PROC {
	ACT_NODE actor ;
	int frame ;
	u_int proc ;
	u_int reserved48[ 2 ] ;
} MGS00_PLAYER_FRAME_PROC ;

typedef char mgs00_player_frame_proc_size_check[
	sizeof( MGS00_PLAYER_FRAME_PROC ) == 0x28 + 10 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_player_frame_proc_offset_check[
	offsetof( MGS00_PLAYER_FRAME_PROC, frame ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_FRAME_PROC, proc ) == 0x1c + 10 * sizeof( void * ) ? 1 : -1 ] ;


static void Act( MGS00_PLAYER_FRAME_PROC *work ) ;
static void Die( MGS00_PLAYER_FRAME_PROC *work, u_long flags ) ;

static void Update( void *work )
{
	Act( work ) ;
}

static void Destroy( void *work, u_long flags )
{
	Die( work, flags ) ;
}

static ACT_VTABLE const PlayerFrameProcVtable = {
	.destroy = Destroy,
	.update = Update
} ;

static void PlayerFrameProcConstruct(
	MGS00_PLAYER_FRAME_PROC *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &PlayerFrameProcVtable ;
}

static int get_resources( MGS00_PLAYER_FRAME_PROC *work )
{
	work->frame = GCL_GetOptionValue( 'c', 0 ) ;
	work->proc = ( u_int )GCL_GetOptionValue( 'p', 0 ) ;
	return 1 ;
}

static void Act( MGS00_PLAYER_FRAME_PROC *work )
{
	int frame ;

	frame = ( int )MGS00_PlayerWork->inputState.killCount ;
	if( frame < work->frame ) return ;

	GCL_ExecProc( work->proc, NULL ) ;
	ACT_DestroyNode( &work->actor ) ;
}

u_long MGS00_NewPlayerFrameProc( void )
{
	MGS00_PLAYER_FRAME_PROC *work ;
	u_long handle ;

	work = ( MGS00_PLAYER_FRAME_PROC * )MEM_Alloc(
		sizeof( MGS00_PLAYER_FRAME_PROC ), 2, 0x10 ) ;
	if( work != NULL ) PlayerFrameProcConstruct( work ) ;
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor,
		MGS00_PLAYER_FRAME_PROC_ACTOR_KIND,
		MGS00_PLAYER_FRAME_PROC_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}

	if( get_resources( work ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void Die( MGS00_PLAYER_FRAME_PROC *work,
	u_long flags )
{
	work->actor.vtable = &PlayerFrameProcVtable ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}
