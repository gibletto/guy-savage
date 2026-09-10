#ifndef GS_PC_GAME_STATE_H
#define GS_PC_GAME_STATE_H

#include "mgs_type.h"
#include "libgv.h"

#define GM_REQ_EXEC_PROC	0x0020
#define GM_STATUS_GNO		0x04000000
#define STG_STAGE_NAME_LEN	16
#define STG_HANDLE_MAX		9
#define STG_LOAD_QUEUE_MAX	4

typedef struct _GS_PC_GAME_STATE {
	int secondaryNumericOption ;
} GS_PC_GAME_STATE ;

extern GS_PC_GAME_STATE GS_PC_GameState ;
extern u_int GS_PC_AtrociousBloodFlags ;
extern int GS_PC_DebugNumericOption ;
extern u_int GS_PC_GameStatusScn ;
extern u_int GS_PC_GameStatus ;
extern u_int GS_PC_LoadRequest ;
extern ACT_NODE *GS_PC_GameOverActor ;
extern u_int GS_PC_GameOverStartTime ;
extern int GS_PC_GameOverTimer ;
extern u_int GS_PC_GameOverFlag ;
extern int GS_PC_LoadComplete ;
extern int GS_PC_PlayerFrame ;

#define GM_GameState			GS_PC_GameState
#define GM_AtrociousBloodFlags	GS_PC_AtrociousBloodFlags
#define GM_DebugNumericOption	GS_PC_DebugNumericOption
#define GM_GameStatusScn		GS_PC_GameStatusScn
#define GM_GameStatus			GS_PC_GameStatus
#define GM_LoadRequest			GS_PC_LoadRequest
#define GM_GameOverActor		GS_PC_GameOverActor
#define GM_GameOverStartTime	GS_PC_GameOverStartTime
#define GM_GameOverTimer		GS_PC_GameOverTimer
#define GM_GameOverFlag			GS_PC_GameOverFlag
#define GM_LoadComplete			GS_PC_LoadComplete

typedef struct _STG_LOAD_STATE_QUEUE {
	char name[ STG_LOAD_QUEUE_MAX ][ STG_STAGE_NAME_LEN ] ;
} STG_LOAD_STATE_QUEUE ;

extern STG_LOAD_STATE_QUEUE GS_PC_LoadStateQueue ;
extern int STG_LoadStateDepth ;
#define STG_LoadStateQueue ( &GS_PC_LoadStateQueue )

typedef struct _GM_GAME_INFO {
	short gameClearCount ;
	short tankerClearCount ;
	short plantClearCount ;
	short field06 ;
	short screenAdjustX ;
	short screenAdjustY ;
	u_int flags ;
	u_char reserved10[ 8 ] ;
	u_int currentStageHash ;
	char currentStageName[ STG_STAGE_NAME_LEN ] ;
	char residentStageName[ STG_STAGE_NAME_LEN ] ;
	u_short continueCount ;
	short field3e ;
	int totalPlayTime ;
	int stagePlayTime ;
	u_char reserved48[ 0x1002 ] ;
	u_short field104a ;
	u_short field104c ;
} GM_GAME_INFO ;

typedef struct _STG_LOAD_REQUEST {
	ACT_NODE actor ;
	char name[ 8 ] ;
	int state ;
	int complete ;
	struct _STG_LOAD_INFO *handle ;
	u_char reserved54[ 0x0c ] ;
} STG_LOAD_REQUEST ;

extern STG_LOAD_REQUEST STG_LoadRequestWork ;
extern int STG_HandleTable[ STG_HANDLE_MAX ] ;
extern char const STG_DefaultNameByte ;
extern char *linkvarbuf ;

void GM_SetArea( char const *dirname, u_int flags ) ;
void GM_ChangeResidentArea( char const *dirname ) ;
int STG_IsLoadBusy( void ) ;
int GM_GameOverStart( ACT_NODE *actor ) ;
void GM_GameOverEnd( ACT_NODE *actor ) ;
void GS_PC_UpdateGameOver( void ) ;
int GS_PC_GameOverSelfTest( void ) ;
int GS_PC_AreaRequestSelfTest( void ) ;
void DG_SetDisplayOffset( int x, int y, int flag ) ;
void PAD_ClearConfigFlag4( int which ) ;
void PAD_SetConfigFlag4( int which ) ;
void PAD_SetOverrideMask( int which, u_int mask ) ;
void PAD_ClearOverrideMask( int which, u_int mask ) ;

#endif
