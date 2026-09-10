#ifndef __MGS00_ENEMY_MESSAGES_H__
#define __MGS00_ENEMY_MESSAGES_H__

#include "../../include/mgs_type.h"

#define MGS00_ENEMY_ORDER_WORDS 16
#define MGS00_ENEMY_ORDER_GROUPS 8

typedef struct _MGS00_ENEMY_ORDERS {
	int words[ MGS00_ENEMY_ORDER_WORDS ] ;
	u_int wordCount ;
	u_int groupCount ;
} MGS00_ENEMY_ORDERS ;

typedef struct _MGS00_ENEMY_PLACEMENT {
	short pitch ;
	short yaw ;
	short roll ;
	short reserved06 ;
	u_int mode ;
} MGS00_ENEMY_PLACEMENT ;

typedef struct _MGS00_ENEMY_ACTIVATION {
	SVECTOR position ;
	MGS00_ENEMY_PLACEMENT placement ;
} MGS00_ENEMY_ACTIVATION ;

typedef struct _MGS00_ENEMY_MOVEMENT {
	int mode ;
	int procedure ;
	float speed ;
	float reserved0c ;
	FVECTOR target ;
	float stopDistance ;
	float distanceLimit0 ;
	float distanceLimit1 ;
	u_int reserved2c ;
} MGS00_ENEMY_MOVEMENT ;

typedef char MGS00_ENEMY_PLACEMENT_layout_check[
	sizeof( MGS00_ENEMY_PLACEMENT ) == 12 &&
	offsetof( MGS00_ENEMY_PLACEMENT, yaw ) == 2 &&
	offsetof( MGS00_ENEMY_PLACEMENT, mode ) == 8 ? 1 : -1 ] ;
typedef char MGS00_ENEMY_MOVEMENT_layout_check[
	sizeof( MGS00_ENEMY_MOVEMENT ) == 0x30 &&
	offsetof( MGS00_ENEMY_MOVEMENT, target ) == 0x10 &&
	offsetof( MGS00_ENEMY_MOVEMENT, stopDistance ) == 0x20 ? 1 : -1 ] ;

#endif
