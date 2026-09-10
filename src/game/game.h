#ifndef __GAME_H__
#define __GAME_H__

#include "../system/libgv/libgv.h"
#include "camera.h"
#include "chara.h"

#define GM_REQ_SCREEN_ON	0x0080
#define GM_REQ_RESET		0x0040
#define GM_REQ_EXEC_PROC	0x0020
#define GM_REQ_SAVE_VAR		0x0010
#define GM_REQ_RESTORE_VAR	0x0100
#define GM_REQ_CONTINUE		0x0200
#define GM_REQ_DEBUG_RESET	0x0002
#define GM_LOAD_TYPE_MASK	0x000f

#define STG_REQ_RESIDENT	0x1000
#define STG_REQ_DEFER_RETRY	0x2000

#define GM_STATUS_GNO		0x04000000

extern short	GM_ScrAdjX ;
extern short	GM_ScrAdjY ;
extern int	GM_Configuration ;
extern int	GM_Language ;

void	GM_SetArea( char const *dirname, u_int flags ) ;
void	GM_ChangeResidentArea( char const *dirname ) ;

enum {
	GM_OVERFLAG_NONE			= 0x0000,
	GM_OVERFLAG_OVER			= 0x0001,
	GM_OVERFLAG_START_BY_ACTOR	= 0x0002,
	GM_OVERFLAG_END_BY_ACTOR	= 0x0004,
	GM_OVERFLAG_EXEC_CALLBACK	= 0x0010,
	GM_OVERFLAG_LOGO_START		= 0x0020,
	GM_OVERFLAG_CLEARED		= 0x0040,
	GM_OVERFLAG_LOADOK		= 0x0080
} ;

#define GM_OVERFLAG_START	( GM_OVERFLAG_OVER | GM_OVERFLAG_START_BY_ACTOR )

#define STG_HANDLE_MAX		9

void	GM_InitResource( void ) ;

typedef CAM_VIEWSTATE GM_GAME_STATE ;

#define GM_GameState			CAM_ViewState
#define GM_AtrociousBloodFlags		GM_GameState.mode
#define GM_DebugNumericOption		GM_GameState.debugNumericOption
#define GM_PadVibrations1		GM_GameState.vibrationTime
#define GM_LoadComplete			GM_GameState.loadStatus
#define GM_GameOverActor		GM_GameState.gameOverActor
#define GM_CurrentStageHash		GM_GameState.currentNameHash
#define GM_ChangeResident		GM_GameState.residentChange
#define GM_PadVibrations2		GM_GameState.vibrationMotor
#define GM_GameOverStartTime		GM_GameState.gameOverStartTime
#define GM_GameStatusScn		GM_GameState.flags2
#define GM_LoadRequest			GM_GameState.flags1
#define GM_GameStatus			GM_GameState.flags3
#define GM_GameOverTimer		GM_GameState.gameOverTimer
#define GM_GameOverFlag			GM_GameState.gameOverFlags

#define STG_LoadStateQueue	( &GM_GameState.loadQueue )
#define STG_LoadStateDepth	CAM_InitCounter

typedef struct _GM_GAME_INFO {
	/* Inherited link-variable header: +0/+2/+4/+6 are Konami's
	   GameClearCount/TankerClearCount/PlantClearCount/Configuration.
	   The recovered symbol GM_ResetPlantClearCount pins +4. */
	short	gameClearCount ;
	short	tankerClearCount ;
	short	plantClearCount ;
	short	field06 ;
	short	screenAdjustX ;
	short	screenAdjustY ;
	u_int	flags ;
	u_char	reserved10[ 8 ] ;
	STRCODE currentStageHash ;
	char	currentStageName[ STG_STAGE_NAME_LEN ] ;
	char	residentStageName[ STG_STAGE_NAME_LEN ] ;
	u_short	continueCount ;
	short	field3e ;
	int	totalPlayTime ;
	int	stagePlayTime ;
	u_char	reserved48[ 0x1002 ] ;
	u_short field104a ;
	u_short field104c ;
} GM_GAME_INFO ;

enum STG_MANAGER_STATE {
	STG_WAIT_LOAD = 0,
	STG_WORKING,
	STG_DESTROY_WAIT
} ;

typedef struct _STG_LOAD_MANAGER_WORK {
	ACT_NODE	actor ;
	int		status ;
	int		killing_count ;
} STG_LOAD_MANAGER_WORK ;

typedef struct _STG_LOAD_REQUEST {
	ACT_NODE	actor ;
	char		name[ 8 ] ;
	int		state ;
	int		complete ;
	struct _STG_LOAD_INFO *handle ;
	u_char		reserved54[ 0x0c ] ;
} STG_LOAD_REQUEST ;

typedef struct _STG_NOTIFY_WORK {
	ACT_NODE	actor ;
	int		notified ;
	u_int		value ;
} STG_NOTIFY_WORK ;

/* Both of these are the .efg file's own records, read in place out of the
   loaded graph buffer, so the two trailing words hold graph-relative byte
   offsets and not addresses; STG_EfgNodeInfo() below resolves one. */
typedef struct _STG_EFG_NODE_INFO {
	float	position[ 3 ] ;
	int	hazardId ;
	short	rotation[ 3 ] ;
	short	field16 ;
	int	nodeId ;
	u_int	dataOffset ;
} STG_EFG_NODE_INFO ;

typedef struct _STG_EFG_NODE_TYPE {
	int		type ;
	int		n_nodes ;
	u_char		reserved08[ 4 ] ;
	u_int		nodeOffset ;
} STG_EFG_NODE_TYPE ;

typedef struct _STG_EFG_GRAPH {
	u_short		traceFlag ;
	u_char		reserved02[ 2 ] ;
	int		n_types ;
	u_char		reserved08[ 8 ] ;
	STG_EFG_NODE_TYPE type[ 1 ] ;
} STG_EFG_GRAPH ;

static inline STG_EFG_NODE_INFO *STG_EfgNodeInfo( STG_EFG_GRAPH *graph,
	STG_EFG_NODE_TYPE const *nodeType )
{
	if( nodeType->nodeOffset == 0 ) return NULL ;
	return ( STG_EFG_NODE_INFO * )( ( u_char * )graph + nodeType->nodeOffset ) ;
}

typedef struct _STG_EFG_RANGE {
	float	value0 ;
	float	value1 ;
} STG_EFG_RANGE ;

typedef char STG_LOAD_MANAGER_WORK_status_check[
	( offsetof( STG_LOAD_MANAGER_WORK, status ) == 0x18 + 10 * sizeof( void * ) ) ? 1 : -1 ] ;
typedef char STG_LOAD_MANAGER_WORK_size_check[
	sizeof( STG_LOAD_MANAGER_WORK ) == 0x20 + 10 * sizeof( void * ) &&
	offsetof( STG_LOAD_MANAGER_WORK, killing_count ) == 0x1c + 10 * sizeof( void * ) ? 1 : -1 ] ;
typedef char STG_LOAD_REQUEST_state_check[
	( offsetof( STG_LOAD_REQUEST, state ) == 0x20 + 10 * sizeof( void * ) ) ? 1 : -1 ] ;
typedef char STG_LOAD_REQUEST_size_check[
	( sizeof( STG_LOAD_REQUEST ) == 0x30 + 12 * sizeof( void * ) ) ? 1 : -1 ] ;
typedef char STG_NOTIFY_WORK_notified_check[
	( offsetof( STG_NOTIFY_WORK, notified ) == 0x18 + 10 * sizeof( void * ) ) ? 1 : -1 ] ;
typedef char STG_NOTIFY_WORK_value_check[
	( offsetof( STG_NOTIFY_WORK, value ) == 0x1c + 10 * sizeof( void * ) ) ? 1 : -1 ] ;
typedef char STG_EFG_NODE_INFO_size_check[
	( sizeof( STG_EFG_NODE_INFO ) == 0x20 ) ? 1 : -1 ] ;
typedef char STG_EFG_NODE_TYPE_size_check[
	( sizeof( STG_EFG_NODE_TYPE ) == 0x10 ) ? 1 : -1 ] ;
typedef char GM_GAME_INFO_currentName_check[
	( offsetof( GM_GAME_INFO, currentStageName ) == 0x1c ) ? 1 : -1 ] ;
typedef char GM_GAME_INFO_residentName_check[
	( offsetof( GM_GAME_INFO, residentStageName ) == 0x2c ) ? 1 : -1 ] ;
typedef char GM_GAME_INFO_tail_check[
	( offsetof( GM_GAME_INFO, field104c ) == 0x104c ) ? 1 : -1 ] ;

extern int			STG_ResidentLoadReady ;
extern int			( *STG_TickCallback )( void ) ;
void	STG_SetTickCallback( int ( *callback )( void ) ) ;
extern STG_LOAD_MANAGER_WORK	STG_LoadManager ;
extern STG_LOAD_REQUEST		STG_LoadRequestWork ;
extern int			STG_HandleTable[ STG_HANDLE_MAX ] ;
extern char const		STG_DefaultNameByte ;

void	STG_ReleaseOldData( void ) ;
int	STG_IsLoadBusy( void ) ;
int	GM_GameOverStart( ACT_NODE *actor ) ;
void	GM_GameOverEnd( ACT_NODE *actor ) ;
void	STG_RequestRestart( void ) ;
void	STG_FinalizeTransition( int mode ) ;
void	STG_ClearBuffer( void ) ;
int	STG_ProcessLoadQueue( u_int flags, int mode ) ;
void	STG_LoadManagerTick( STG_LOAD_MANAGER_WORK *work ) ;
void	GM_InitSystem( void ) ;
void	STG_MarkTransitionFlags( void ) ;
int	NewSaveVariable( void ) ;
int	NewReadSavedVariable( void ) ;
void	NewSetMenuStatus( void ) ;
int	DBG_ParseWOptions( void ) ;
int	GM_COM_IsGameOver( void ) ;
void	DBG_ParseSecondaryNumericOption( void ) ;
void	DBG_ParseNumericOption( void ) ;
void	STG_NullHook_00104cd8( void ) ;
void	STG_NullHook_00104ce0( void ) ;
void	STG_InitFromCmdLine( void ) ;
int	GM_DebugGameOverStart( void ) ;
int	GM_DebugGameOverEnd( void ) ;
int	DBG_ParseFadePercent( void ) ;
int	GM_SetSonyCode( void ) ;
int	GM_ResetPlantClearCount( void ) ;
int	GM_SetGnoStatus( void ) ;
void	STG_EnqueueLoadRequest( void ) ;
u_int	GM_GetAtrociousFlag( void ) ;
int	GM_CheckAtrociousFlag( u_int mask ) ;
int	GM_GetBloodLevel( void ) ;
int	DBG_ParseAtrociousFlag( void ) ;
int	DBG_ParseBloodLevel( void ) ;
void	ACT_FontLifecycleEvent( int enter, long fromState ) ;
void	ACT_FontOnEnter( void ) ;
void	ACT_FontOnExit( void ) ;
void	STG_SetCurrentName( char const *name ) ;
char	*STG_GetCurrentName( void ) ;
void	STG_SetResidentName( char const *name ) ;
char	*STG_GetResidentName( void ) ;
void	STG_CommitResidentName( void ) ;
void	STG_CommitCurrentName( void ) ;
int	STG_StartLoadRequest( STG_LOAD_REQUEST *request, char const *name ) ;
void	STG_RequestReset( STG_LOAD_REQUEST *request ) ;
void	STG_RequestFinalize( STG_LOAD_REQUEST *request, u_long flags ) ;
void	STG_RequestPoll( STG_LOAD_REQUEST *request ) ;
void	STG_BeginLoadRequest( char const *name ) ;
void	STG_RequestLifecycleEvent( int enter, long fromState ) ;
void	STG_RequestOnEnter( void ) ;
void	STG_RequestOnExit( void ) ;
void	STG_ResetHandleTable( void ) ;
void	STG_ReleaseHandle( int index, void *args ) ;
int	DBG_ParseHandleTable( void ) ;

int	LoadCmd( char *top ) ;
int	PreseekCmd( char *top ) ;
int	RestartCmd( char *top ) ;
void	GM_ResetScript( void ) ;
void	STG_InitOrReset( int mode ) ;

void	COL_ResolveGrabHazard( CAM_ATTACH_TARGET *target, FMATRIX *outMatrix ) ;
void	STG_DumpEfgNodeType( STG_EFG_NODE_TYPE *nodeType ) ;
void	STG_DumpEfgNodeInfo( STG_EFG_NODE_INFO *nodeInfo ) ;
void	STG_EfgAddRef( STG_EFG_GRAPH *graph ) ;
void	STG_EfgClearRefList( void ) ;
void	STG_RegisterEfgLoader( void ) ;
int	STG_EfgTraceGate( u_short const *flag ) ;
int	STG_LoadEfgGraph( STG_EFG_GRAPH *graph ) ;
void	STG_EfgGetVector( FVECTOR *out, int id ) ;
void	STG_EfgSetVector( FVECTOR *vector, int id ) ;
void	STG_EfgSetVectorDefault( FVECTOR const *value ) ;
void	STG_EfgResetVectorDefault( void ) ;
void	STG_EfgResetRangeDefault( void ) ;
void	STG_EfgSetRangeDefault( float value0, float value1 ) ;
STG_EFG_RANGE *STG_EfgGetRange( int id ) ;
void	STG_EfgSetRange( float value0, float value1, int id ) ;
float	STG_EfgGetScale( void ) ;
void	STG_EfgResetTables( void ) ;

void	STG_PushLoadState( char const *name ) ;
void	STG_PopLoadState( void ) ;
int	STG_UpdateLoadTick( void ) ;
int	STG_ChangeStage( STG_LOAD_MANAGER_WORK *work ) ;
int	GM_UpdateGameOver( void ) ;
void	STG_NotifyLoadOnce( STG_NOTIFY_WORK *work ) ;

void	GM_JimakuHide( void ) ;
void	GM_JimakuSetDefaultPosY( void ) ;
void	GM_JimakuSetPosY( int posY ) ;
void	GM_JimakuSetZoom( int rate, int height ) ;
int	GM_JimakuGetStreamID( void ) ;
void	GM_JimakuDisable( void ) ;
void	GM_JimakuClearText_00109cd0( void ) ;
void	GM_JimakuHideCmd( void ) ;
void	GM_JimakuResetPosY_00109d18( void ) ;
void	GM_JimakuResetZoom_00109d38( void ) ;
void	HUD_CaptionSetDefaultColor_00109d58( void ) ;
void	HUD_CaptionSetFlag_00109d70( void ) ;

#endif
