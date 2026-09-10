#ifndef __MGS00_ENEMY_MANAGER_H__
#define __MGS00_ENEMY_MANAGER_H__

#include "../../system/libgv/libgv.h"
#include "enemy_messages.h"

typedef struct _MGS00_ENEMY_MANAGER MGS00_ENEMY_MANAGER ;
typedef int ( *MGS00_ENEMY_MANAGER_CALLBACK )(
	MGS00_ENEMY_MANAGER *work ) ;

struct _MGS00_ENEMY_MANAGER {
	 	ACT_NODE	actor ;
	 	u_int		tickCount ;
	 	u_int		frameCount ;
	 	int		responseState ;
	 	MGS00_ENEMY_MANAGER_CALLBACK callback ;
	 	u_int		responseIndex ;
	 	u_int		responseTable ;
	 	int		reserved58 ;
	 	int		vectorTimer ;
	 	FVECTOR		vector ;
	 	int		playerAction ;
	 	int		changedAction ;
	 	int		previousAction ;
	 	int		reserved7c ;
} ;

extern MGS00_ENEMY_MANAGER *MGS00_EnemyManager ;

u_long MGS00_NewEnemyManager( void ) ;
int MGS00_SetJohnOrders( void ) ;
int MGS00_SetJohnOrderSettings( void ) ;
int MGS00_EnableEnemyManager( void ) ;

int MGS00_EnemyManagerGetChangedAction( void ) ;

#endif
