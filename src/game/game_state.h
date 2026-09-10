#ifndef GS_GAME_STATE_H
#define GS_GAME_STATE_H

#include "../include/mgs_type.h"

#define STG_STAGE_NAME_LEN 16
#define STG_LOAD_QUEUE_MAX 4

typedef struct _STG_LOAD_STATE_QUEUE {
	char name[STG_LOAD_QUEUE_MAX][STG_STAGE_NAME_LEN];
} STG_LOAD_STATE_QUEUE;

typedef struct _CAM_VIEWSTATE {
	u_int	mode ;
	u_char	reserved04[ 4 ] ;
	char	currentName[ 16 ] ;
	u_int	debugNumericOption ;
	u_char	reserved1c[ 4 ] ;
	u_int vibrationTime[2];
	int		loadStatus ;
	FVECTOR	vecZero30 ;
	struct _ACT_NODE *gameOverActor;
	STRCODE	currentNameHash ;
	char	committedName[ 16 ] ;
	u_int	residentChange ;
	u_char	reserved5c[ 4 ] ;
	char	residentName[ 16 ] ;
	u_int vibrationMotor[2];
	STG_LOAD_STATE_QUEUE loadQueue;
	u_int	gameOverStartTime ;
	u_int	flags2 ;
	u_int	stateC0 ;
	u_int	defaultFloatC4 ;
	u_int	stateC8 ;
	u_int	stateCC ;
	u_int	stateD0 ;
	u_int	flags1 ;
	u_int	flags3 ;
	u_int	stateDc ;
	u_int	secondaryNumericOption ;
	u_int	gameOverTimer ;
	u_int	gameOverFlags ;
	u_int	stateEc ;
	u_int	stateF0 ;
} CAM_VIEWSTATE ;

typedef char CAM_VIEWSTATE_currentName_offset_check[
	( offsetof( CAM_VIEWSTATE, currentName ) == 0x08 ) ? 1 : -1 ] ;
typedef char CAM_VIEWSTATE_currentNameHash_offset_check[
	( offsetof( CAM_VIEWSTATE, currentNameHash ) == 0x40 + sizeof( void * ) ) ? 1 : -1 ] ;
typedef char CAM_VIEWSTATE_residentName_offset_check[
	( offsetof( CAM_VIEWSTATE, residentName ) == 0x5c + sizeof( void * ) ) ? 1 : -1 ] ;
typedef char CAM_VIEWSTATE_loadQueue_offset_check[
	( offsetof( CAM_VIEWSTATE, loadQueue ) == 0x74 + sizeof( void * ) ) ? 1 : -1 ] ;
typedef char CAM_VIEWSTATE_flags1_offset_check[
	( offsetof( CAM_VIEWSTATE, flags1 ) == 0xd0 + sizeof( void * ) ) ? 1 : -1 ] ;
typedef char CAM_VIEWSTATE_size_check[
	( sizeof( CAM_VIEWSTATE ) == 0x100 ) ? 1 : -1 ] ;

extern CAM_VIEWSTATE	CAM_ViewState ;

#endif
