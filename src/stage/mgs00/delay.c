#include "delay.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libgcl/libgcl.h"
#include "../../game/game.h"

static int const DelayFastForwardFrames = 0 ;
#define MGS00_DELAY_PAUSE_OVERRIDE	0x10
#define MGS00_DELAY_FAST_FORWARD_MASK	0x3f0
#define MGS00_DELAY_ACTOR_KIND		2
#define MGS00_DELAY_ACTOR_PRIORITY	0x80
#define MGS00_DELAY_ACTOR_FLAG		0x10

typedef struct delay_Work
{
	ACT_NODE	actor ;
	int		name ;
	GCL_ARGS	arg ;
	/* A proc id, or the address of a script block when isBlock is set; the
	   original packed the two into one word with the top bit as the tag. */
	GCL_WORD	command ;
	int		isBlock ;
	int		time ;
	int		flag ;
	GCL_WORD	argv[ GCL_MAX_ARGS ] ;
} Work ;

typedef char mgs00_delay_work_size_check[
	sizeof( Work ) == 0x28 + 22 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_delay_work_offset_check[
	offsetof( Work, name ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( Work, arg ) == 0x18 + 11 * sizeof( void * ) &&
	offsetof( Work, command ) == 0x18 + 13 * sizeof( void * ) &&
	offsetof( Work, isBlock ) == 0x18 + 14 * sizeof( void * ) &&
	offsetof( Work, time ) == 0x1c + 14 * sizeof( void * ) &&
	offsetof( Work, flag ) == 0x20 + 14 * sizeof( void * ) &&
	offsetof( Work, argv ) == 0x20 + 15 * sizeof( void * ) ? 1 : -1 ] ;

static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;

static ACT_VTABLE const DelayVtable = {
	.destroy = Die,
	.update = Act
} ;

static void DelayConstruct( Work *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &DelayVtable ;
}

static void Act( void *actorContext )
{
	Work *work = actorContext ;

	int res ;

	if( ( work->flag & MGS00_DELAY_PAUSE_OVERRIDE ) == 0 &&
		ACT_PauseMask != 0 ) return ;

	if( ( ( GM_GameStatus | GM_GameStatusScn ) &
		MGS00_DELAY_FAST_FORWARD_MASK ) != 0 ){
		work->time -= DelayFastForwardFrames ;
	}

	if( --work->time <= 0 ){
		if( work->isBlock ){
			res = GCL_ExecBlock( ( u_char * )work->command, &work->arg ) ;
		}else{
			res = GCL_ExecProc( ( u_int )work->command, &work->arg ) ;
		}

		if( res == 0 ){
			ACT_DestroyNode( &work->actor ) ;
		}else{
			work->time = res ;
		}
	}
}

static int GetResources( Work *work, GCL_WORD command, int isBlock,
	GCL_ARGS *arg, int time )
{
	GCL_WORD *src, *dst ;
	int i ;

	if( arg == NULL ){
		work->arg.argc = 0 ;
	}else{
		src = arg->argv ;
		dst = work->arg.argv = work->argv ;
		for( i = work->arg.argc = arg->argc ; i > 0 ; i-- ){
			*( dst++ ) = *( src++ ) ;
		}
	}

	if( time < 0 ){
		work->flag = 1 ;
		time = -time ;
	}else{
		work->flag = 0 ;
	}

	work->time = time ;
	work->command = command ;
	work->isBlock = isBlock ;
	work->actor.flags |= MGS00_DELAY_ACTOR_FLAG ;
	return 0 ;
}

static u_long UTL_DelayedExecCommand( GCL_WORD command, int isBlock,
	GCL_ARGS *arg, int time )
{
	Work *work ;
	u_long handle ;

	work = ( Work * )MEM_Alloc( ( u_int )sizeof( Work ), 2, 0x10 ) ;
	if( work != NULL ) DelayConstruct( work ) ;
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, MGS00_DELAY_ACTOR_KIND,
		MGS00_DELAY_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}

	if( GetResources( work, command, isBlock, arg, time ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

u_long MGS00_NewDelay( int name, int map )
{
	Work *work ;
	u_long handle ;
	GCL_WORD command ;
	int isBlock ;
	u_int type ;
	int time ;
	int flag ;
	int i ;

	( void )name ;
	( void )map ;
	time = 0 ;
	command = 0 ;
	isBlock = 0 ;

	if( GCL_GetOption( 't' ) != NULL ){
		time = GCL_GetNextInt() ;
	}
	if( GCL_GetOption( 'p' ) != NULL ){
		command = GCL_GetNextInt() ;
	}
	if( GCL_GetOption( 'e' ) != NULL ){
		GCL_GetNextValue( ( u_char * )GCL_NextStr(), &type, &command ) ;
		isBlock = 1 ;
	}
	if( GCL_GetOption( 'g' ) != NULL ){
		time = -time ;
	}
	flag = GCL_GetOptionValue( 'f', 0 ) ;

	handle = UTL_DelayedExecCommand( command, isBlock, NULL, time ) ;
	if( handle == 0 ) return 0 ;
	work = ( Work * )ACT_ResolveHandle( handle ) ;
	if( work != NULL ){
		work->name = hash_call_arg ;
		work->flag |= flag ;

		if( GCL_GetOption( 'a' ) != NULL ){
			work->arg.argv = work->argv ;
			for( i = 0 ; i < GCL_MAX_ARGS ; i++ ){
				if( GCL_NextStr() == NULL ) break ;
				work->arg.argv[ i ] = GCL_GetNextInt() ;
			}
			work->arg.argc = ( u_short )i ;
		}
	}
	return handle ;
}

static void Die( void *actorContext, u_long flags )
{
	Work *work = actorContext ;

	work->actor.vtable = &DelayVtable ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}
