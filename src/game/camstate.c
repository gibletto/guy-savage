#include "mgs_type.h"
#include "game.h"
#include "../system/libgv/libgv.h"
#include <string.h>
#include "libfs.h"
#include "camera.h"
#include "libgcl.h"

int CAM_InitCounter;
CAM_VIEWSTATE CAM_ViewState;

#define GCL_LINKVAR_RESIDENT_NAME	0x2c
#define GM_AREA_NO_NAME_UPDATE		0x4000
#define GM_AREA_RESIDENT_REQUEST	0x1001
#define STG_INIT_STAGE_NAME			"init"

void STG_SetTickCallback( int ( *callback )( void ) )
{
	STG_TickCallback = callback ;
}

void CAM_ResetState( void )
{
	CAM_ViewState.residentName[ 0 ] = STG_DefaultNameByte ;
	CAM_ViewState.flags1 = 0 ;
	CAM_ViewState.loadStatus = 0 ;
	CAM_ViewState.flags3 = 0 ;
	CAM_ViewState.flags2 = 0 ;
	CAM_ViewState.stateDc = 0 ;
	CAM_ViewState.stateD0 = 0 ;
	CAM_ViewState.gameOverTimer = 0 ;
	CAM_ViewState.gameOverFlags = 0 ;
	CAM_ViewState.gameOverStartTime = 0 ;
	CAM_ViewState.gameOverActor = NULL ;
	CAM_ViewState.currentNameHash = 0 ;
	CAM_ViewState.committedName[ 0 ] = STG_DefaultNameByte ;
	CAM_ViewState.currentName[ 0 ] = STG_DefaultNameByte ;
	CAM_ViewState.vibrationMotor[1] = 0 ;
	CAM_ViewState.vibrationTime[1] = 0 ;
	CAM_ViewState.residentChange = 0 ;
	CAM_ViewState.defaultFloatC4 = 0xbe8b60b6u ;
	CAM_ViewState.stateCC = 0 ;
	CAM_ViewState.vibrationMotor[0] = 0 ;
	CAM_ViewState.vibrationTime[0] = 0 ;
	CAM_ViewState.stateC0 = 0 ;
	CAM_ViewState.stateC8 = 0 ;
	CAM_ViewState.vecZero30.vx = 0.0f ;
	CAM_ViewState.vecZero30.vy = 0.0f ;
	CAM_ViewState.vecZero30.vz = 0.0f ;
	CAM_ViewState.vecZero30.vw = 1.0f ;
	CAM_ViewState.debugNumericOption = 0xffffffffu ;
	CAM_ViewState.secondaryNumericOption = 0xffffffffu ;
	CAM_ViewState.stateEc = 0 ;
	CAM_ViewState.stateF0 = 0 ;
}

void CAM_ResetPartial( void )
{
	CAM_ViewState.mode = 0xffffffffu ;
	CAM_ViewState.flags3 = 0 ;
	CAM_ViewState.flags2 = 0 ;
	CAM_ViewState.stateDc = 0 ;
	CAM_ViewState.stateD0 = 0 ;
	CAM_ViewState.gameOverTimer = 0 ;
	CAM_ViewState.gameOverFlags = 0 ;
	CAM_ViewState.gameOverStartTime = 0 ;
	CAM_ViewState.gameOverActor = NULL ;
	CAM_ViewState.vibrationMotor[1] = 0 ;
	CAM_ViewState.vibrationTime[1] = 0 ;
	CAM_ViewState.secondaryNumericOption = 0xffffffffu ;
	CAM_ViewState.debugNumericOption = 0xffffffffu ;
	CAM_ViewState.vibrationMotor[0] = 0 ;
	CAM_ViewState.vibrationTime[0] = 0 ;
}

void GM_SetArea( char const *dirname, u_int flags )
{
	if( ( flags & GM_AREA_NO_NAME_UPDATE ) == 0 ){
		STG_SetCurrentName( dirname ) ;
	}
	GM_LoadRequest |= flags ;
}

void GM_ChangeResidentArea( char const *dirname )
{
	if( strcmp( linkvarbuf + GCL_LINKVAR_RESIDENT_NAME, dirname ) != 0 ){
		STG_SetResidentName( dirname ) ;
		GM_LoadRequest |= GM_AREA_RESIDENT_REQUEST ;
	}
}

void CAM_Enable( void )
{
	CAM_ViewState.flags3 = CAM_ViewState.flags3 | CAM_STATE_F_ENABLED ;
	ACT_CreateModeFlags |= ACT_CREATE_F_KILLTAG ;
	GM_NullStub() ;
}

void CAM_Disable( void )
{
	CAM_ViewState.flags3 = CAM_ViewState.flags3 | CAM_STATE_F_DISABLED ;
	ACT_PendingKillMask = ACT_PendingKillMask | ACT_KILLMASK_TAG ;
	ACT_CreateModeFlags &= ~ACT_CREATE_F_KILLTAG ;
	GM_NullStub() ;
}

void CAM_Init( void *actor )
{
	STG_LOAD_MANAGER_WORK *work = actor ;

	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &STG_LoadManagerVtable ;
	CAM_ResetState() ;
	work->status = 0 ;
	work->killing_count = 0 ;
	CAM_InitCounter = 0 ;
}

int CAM_Shutdown( void *actor )
{
	( void )actor ;
	STG_SetCurrentName( STG_INIT_STAGE_NAME ) ;
	STG_BeginLoadRequest( STG_INIT_STAGE_NAME ) ;
	return 0 ;
}

#define CLEARCOLOR_R		0x48
#define CLEARCOLOR_G		0x29
#define CLEARCOLOR_B		0x1f
#define CLEARCOLOR_FOGNEAR	0.0f
#define CLEARCOLOR_FOGFAR	80000.0f

void CAM_NullHookA( void )
{
}

void CAM_NullHookB( void )
{
}

void CAM_SetClearColor( void )
{
	DG_SetFogColor( CLEARCOLOR_R, CLEARCOLOR_G, CLEARCOLOR_B ) ;
	DG_SetFogParam( CLEARCOLOR_FOGNEAR, CLEARCOLOR_FOGFAR ) ;
}

void CAM_RequestUpdate( void )
{
	CAM_NullHookC() ;
}

void CAM_CheckIdle( void )
{
	if( ( ( CAM_ViewState.flags3 | CAM_ViewState.flags2 ) & 0x3f3 ) == 0 &&
		CAM_ViewState.flags1 == 0 &&
		DG_FrameSkipCount == 0 ){
		ACT_NextPauseMask = ACT_PAUSE_GAME ;
	}
}

void CAM_ClearReady( void )
{
	ACT_NextPauseMask &= ~ACT_PAUSE_GAME ;
}

void CAM_UpdateReadyState( void )
{
	if( ( ACT_PauseMask & 0xfe ) == 0 ){
		if( ( ACT_PauseMask & 1 ) == 0 ){
			CAM_CheckIdle() ;
		}
		else if( ( ( ( CAM_ViewState.flags3 | CAM_ViewState.flags2 ) & 0x400 ) == 0 ) ||
			( ( ( CAM_ViewState.flags3 | CAM_ViewState.flags2 ) & 1 ) != 0 ) ){
			CAM_ClearReady() ;
			return ;
		}
	}
	return ;
}
