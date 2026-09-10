#ifndef __MGS00_STAGE_PARAMS_H__
#define __MGS00_STAGE_PARAMS_H__

#include "../../include/mgs_type.h"

enum {
	MGS00_PLAYER_DAMAGE_LEVEL_COUNT = 20,
	MGS00_PLAYER_DAMAGE_MODE_COUNT = 10
} ;

typedef struct _MGS00_PLAYER_DAMAGE_LEVEL {
	int value ;
	int currentAdd ;
	int attackDamageAdd ;
	int defenseAdd ;
} MGS00_PLAYER_DAMAGE_LEVEL ;

typedef struct _MGS00_PLAYER_DAMAGE_MODE {
	u_int damage ;
	u_int reserved ;
} MGS00_PLAYER_DAMAGE_MODE ;

typedef struct _MGS00_PLAYER_BLADE_RESOURCES {
	u_int modelId[ 2 ] ;
} MGS00_PLAYER_BLADE_RESOURCES ;

extern MGS00_PLAYER_DAMAGE_LEVEL
	MGS00_PlayerDamageLevels[ MGS00_PLAYER_DAMAGE_LEVEL_COUNT ] ;
extern MGS00_PLAYER_DAMAGE_MODE
	MGS00_PlayerDamageModes[ MGS00_PLAYER_DAMAGE_MODE_COUNT ] ;
extern MGS00_PLAYER_BLADE_RESOURCES MGS00_PlayerBladeResources ;

int MGS00_LoadPlayerDamageLevels( void ) ;
int MGS00_LoadPlayerBladeResources( void ) ;
int MGS00_LoadPlayerDamageModes( void ) ;

#endif
