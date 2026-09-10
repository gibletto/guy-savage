#include "mgs_type.h"
#include "libsnd.h"
#include "libfs.h"
#include "pc_audio.h"
#include "libgv.h"
#include <string.h>
#include "libgcl.h"

static void destroy_daemon( void *object, u_long flags )
{
	SD_DAEMON *daemon = object ;
	SD_DestroyDaemonObject( daemon, flags ) ;
}

static void update_daemon( void *object )
{
	( void )object ;
	SD_InitVoiceDaemon() ;
}

ACT_VTABLE const SD_DaemonVtable = {
	.destroy = destroy_daemon,
	.update = update_daemon
} ;

SD_DAEMON_STATE SD_DaemonState ;
static SD_DAEMON SD_DaemonInstance ;
SD_BGM_PLAYBACK SD_BgmPlayback = SD_BGM_STOPPED ;
u_long SD_DaemonHandle ;

SD_DAEMON *SD_GetDaemon( void )
{
	return ( SD_DAEMON * )ACT_ResolveHandle( SD_DaemonHandle ) ;
}

u_long SD_GetOrCreateDaemon( void )
{
	u_long	handle ;

	handle = SD_DaemonHandle ;
	if( handle == 0 ){
		SD_InitDaemonObject( &SD_DaemonInstance ) ;
		handle = ACT_CreateNode( &SD_DaemonInstance, 8, 0x80, 1 ) ;
		if( handle == 0 ){
			ACT_DestroyNode( &SD_DaemonInstance.node ) ;
		}else if( SD_DaemonPostInitStub() < 0 ){
			ACT_DestroyNode( &SD_DaemonInstance.node ) ;
			handle = 0 ;
		}
		SD_DaemonHandle = handle ;
	}
	return handle ;
}

void SD_InitDaemonObject( SD_DAEMON *daemon )
{
	ACT_InitNodeBase( &daemon->node ) ;
	daemon->node.vtable = &SD_DaemonVtable ;
}

void SD_DestroyDaemonObject( SD_DAEMON *daemon, u_long flags )
{
	daemon->node.vtable = &SD_DaemonVtable ;
	SD_DaemonHandle = 0 ;
	ACT_ReleaseNode( &daemon->node, 0 ) ;
	if( ( flags & 1 ) && ( ( daemon->node.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( daemon ) ;
	}
}

long SD_DaemonPostInitStub( void )
{
	return 0 ;
}

void SD_InitVoiceDaemon( void )
{
	SD_Update() ;
}

void SD_StartSoundDaemon( void )
{
	DBG_Printf( "GM_StartSoundDaemon\n" ) ;
	SD_StartDaemon() ;
	SD_GetOrCreateDaemon() ;
}

void SD_DaemonControl( int mode, long sentinel )
{
	if( sentinel == 0xffff ){
		if( mode == 1 ){
			SD_InitDaemonObject( &SD_DaemonInstance ) ;
		}
		if( mode == 0 ){
			SD_DestroyDaemonObject( &SD_DaemonInstance, 2 ) ;
		}
	}
}

void SD_DaemonReset( void )
{
	SD_DaemonControl( 1, 0xffff ) ;
}

void SD_DaemonDestroy( void )
{
	SD_DaemonControl( 0, 0xffff ) ;
}

int SD_BgmStreamPlay( u_int voxId )
{
	FS_FILE_INFO	*file ;
	int				track ;

	if( voxId & SD_VOXID_REGION_BIT ){
		file = &FS_FileTable[ FS_FileTable[ FS_FILE_VOX ].alt ] ;
	}else{
		file = &FS_FileTable[ FS_FILE_VOX ] ;
	}
	FS_CurrentLayer = file->layer ;

	track = ( file->pos < 0 ) ? -1 : file->pos + ( int )( voxId & SD_VOXID_OFFSET_MASK ) ;
	if( track < 0 ) return -1 ;
	if( SD_BgmPlayback != SD_BGM_STOPPED ) return 0 ;

	if( !GS_PC_AudioPlayBgm( voxId ) ) return -1 ;
	SD_BgmPlayback = SD_BGM_PLAYING ;
	return 1 ;
}

void SD_BgmStreamSetAT( u_int unused, int value )
{
	( void )unused ;
	DBG_Printf( "BgmStreamSetAT %d\n", value ) ;
	JSIFMAN_ProcessCmd( SD_CMD_BGM_SET_AT | ( value & 0x7f ), 0, 0, 0 ) ;
}

int SD_BgmStreamGetStatus( void )
{

	if( SD_BgmPlayback == SD_BGM_STOPPED ) return 0 ;
	if( GS_PC_AudioBgmStatus() == 0 ){
		SD_BgmPlayback = SD_BGM_STOPPED ;
		return 0 ;
	}
	return 1 ;
}

void SD_BgmStreamPause( void )
{
	if( SD_BgmPlayback != SD_BGM_STOPPED ){
		GS_PC_AudioPauseBgm() ;
		SD_BgmPlayback = SD_BGM_PAUSED ;
	}
}

void SD_BgmStreamResume( void )
{
	if( SD_BgmPlayback != SD_BGM_STOPPED ){
		GS_PC_AudioResumeBgm() ;
		SD_BgmPlayback = SD_BGM_PLAYING ;
	}
}

void SD_BgmStreamStop( void )
{
	GS_PC_AudioStopBgm() ;
	SD_BgmPlayback = SD_BGM_STOPPED ;
}

long SD_CreateBgmPlayTask( void )
{
	u_int				track ;
	int					status ;
	SD_BGM_PLAY_TASK	*task ;
	u_long				handle ;

	track = GCL_GetOptionValue( 'p', 0 ) ;
	status = SD_BgmStreamPlay( track ) ;

	task = ( SD_BGM_PLAY_TASK * )MEM_Alloc( sizeof( SD_BGM_PLAY_TASK ), 2, 0x10 ) ;
	if( task != 0 ){
		ACT_InitNodeBase( &task->node ) ;
		task->node.vtable = &SD_BgmPlayTaskVtable ;
	}
	if( task != 0 ){
		handle = ACT_CreateNode( &task->node, 1, 0x80, 0 ) ;
		if( handle == 0 ){
			ACT_DestroyNode( &task->node ) ;
		}else{
			task->play_status = status ;
			task->reserved40 = 0 ;
		}
	}
	return 0 ;
}

void SD_DaemonCmd4( void )
{
	JSIFMAN_ProcessCmd( SD_CMD_DAEMON_INIT4, 0, 0, 0 ) ;
}

void SD_DaemonCmd5( void )
{
	JSIFMAN_ProcessCmd( SD_CMD_DAEMON_INIT5, 0, 0, 0 ) ;
}

void SD_DaemonCmd2( void )
{
	JSIFMAN_ProcessCmd( SD_CMD_DAEMON_INIT2, 0, 0, 0 ) ;
}

void SD_DaemonCmd3( void )
{
	JSIFMAN_ProcessCmd( SD_CMD_DAEMON_INIT3, 0, 0, 0 ) ;
}

void SD_DaemonCmd6( void )
{
	JSIFMAN_ProcessCmd( SD_CMD_DAEMON_INIT6, 0, 0, 0 ) ;
}

void SD_DaemonCmd7( void )
{
	JSIFMAN_ProcessCmd( SD_CMD_DAEMON_INIT7, 0, 0, 0 ) ;
}

void SD_ResetVoicesWait( void )
{
	int	i ;

	for( i = 1 ; i >= 0 ; i-- ){
		JSIFMAN_SendCmd( SD_CMD_RESET_VOICES | i, 1, 0, 0 ) ;
	}
}

void SD_ResetVoices( void )
{
	int	i ;

	for( i = 1 ; i >= 0 ; i-- ){
		JSIFMAN_ProcessCmd( SD_CMD_RESET_VOICES | i, 0, 0, 0 ) ;
	}
}

void SD_SetDaemonParam( u_int port, u_int value )
{
	JSIFMAN_ProcessCmd( SD_CMD_SET_PARAM | ( port & 0x7f ) | ( ( value & 0x7f ) << 7 ), 0, 0, 0 ) ;
}

int SD_IsBusy( void )
{
	return JSIFMAN_ProcessCmd( SD_CMD_BUSY_QUERY, 0, 0, 0 ) == 1 ;
}

void SD_WaitBusy( void )
{
	/* The driver answers inside the request call, so the query can only ever
	   report the finished transfer; polling it had nothing to wait for. */
	JSIFMAN_ProcessCmd( SD_CMD_BUSY_QUERY, 0, 0, 0 ) ;
}

void SD_StartDaemon( void )
{
	SD_NextVoiceHandle = 0x100 ;
	SD_ClearDaemonState() ;
	SD_DaemonCmd6() ;
	SD_SetDaemonParam( 2, 0x1c ) ;
	SD_ResetVoices() ;
}

void SD_ClearDaemonState( void )
{
	memset( &SD_DaemonState, 0, sizeof( SD_DaemonState ) ) ;
}

int SD_AllocDaemonSlot( u_int tier )
{
	switch( tier ){
	case 0:
	case 1:
	case 2:
	case 3:
	case 4:
	case 5:
	case 6:
	case 7:
	case 8:
	case 9:
	case 10:
	case 11:
	case 12:
	case 13:
	case 14:
	case 15:
		return tier ;
	case 16:
		return MEM_AllocBitmapSlot( SD_DaemonState.tier16.bitmap, 32, 32 ) ;
	case 17:
		return MEM_AllocBitmapSlot( SD_DaemonState.tier17.bitmap, 128, 64 ) ;
	case 18:
		return MEM_AllocBitmapSlot( SD_DaemonState.tier18.bitmap, 256, 192 ) ;
	case 19:
		return MEM_AllocBitmapSlot( SD_DaemonState.tier19.bitmap, 448, 448 ) ;
	default:
		return -1 ;
	}
}

void SD_FreeDaemonSlot( int slot )
{
	if( slot >= 448 ){
		MEM_FreeBitmapSlot( SD_DaemonState.tier19.bitmap, slot - 448 ) ;
	}else if( slot >= 192 ){
		MEM_FreeBitmapSlot( SD_DaemonState.tier18.bitmap, slot - 192 ) ;
	}else if( slot >= 64 ){
		MEM_FreeBitmapSlot( SD_DaemonState.tier17.bitmap, slot - 64 ) ;
	}else if( slot >= 32 ){
		MEM_FreeBitmapSlot( SD_DaemonState.tier16.bitmap, slot - 32 ) ;
	}
}
