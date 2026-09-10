#ifndef __MGS00_POLE_H__
#define __MGS00_POLE_H__

#include "John.h"

typedef struct _MGS00_POLE_FRAME_TRACKER {
	int	currentInput ;
	int	previousInput ;
	int	pressed ;
	int	counter ;
	int	interval ;
	GV_PAD	*pad ;
} MGS00_POLE_FRAME_TRACKER ;

typedef struct _MGS00_POLE_MOTION_CHANNEL {
	FVECTOR		direction ;
	FVECTOR		filtered ;
} MGS00_POLE_MOTION_CHANNEL ;

typedef struct _MGS00_POLE_MOTION {
	GV_PAD		*pad ;
	u_char		reserved004[ 0x0c ] ;
	FVECTOR		input[ 2 ] ;
	float		amount[ 2 ] ;
	int		inputZero[ 2 ] ;
	MGS00_POLE_FRAME_TRACKER	frame ;
	u_char		reserved058[ 8 ] ;
	float		movementScale ;
	float		smoothing ;
	u_char		reserved068[ 8 ] ;
	MGS00_POLE_MOTION_CHANNEL channel[ 2 ] ;
} MGS00_POLE_MOTION ;

typedef struct _MGS00_POLE_WORK {
	ACT_NODE	actor ;
	int		state ;
	AN_MODEL	*model ;
	u_char		reserved048[ 8 ] ;
	FMATRIX		light ;
	FMATRIX		modelBasis ;
	FVECTOR		capsuleFar ;
	FVECTOR		capsuleNear ;
	float		cameraRadius ;
	float		collisionRadius ;
	float		attackRadius ;
	u_int		flags ;
	int		attackSide ;
	u_char		reserved104[ 0x0c ] ;
	CAM_ATTACH_TARGET cameraTarget ;
	COL_OBJ		cameraCollision ;
	MGS00_ATTACK_VOLUME *attackVolume ;
	u_char		reserved614[ 0x0c ] ;
	COL_OBJ		bodyCollision ;
	COL_OBJ		attackCollision ;
	MGS00_POLE_MOTION motion ;
	MGS00_CONTACT_RUNTIME range ;
	MGS00_DAMAGE_OBJECT damage ;
	int		attackShape ;
	FVECTOR		velocity ;
	int		flightState ;
	float		angularVelocity ;
	int		flightCounter ;
	u_int		reservedc0c ;
	int		deathTimer ;
	int		attackJoint ;
	u_long64	trailHandle ;
	float		trailBlend ;
	u_char		reservedc24[ 0x0c ] ;
	FMATRIX		world ;
	FMATRIX		local ;
} MGS00_POLE_WORK ;

typedef char mgs00_pole_motion_size_check[
	( sizeof( MGS00_POLE_MOTION ) == 0x90 + 8 * sizeof( void * ) ) ? 1 : -1 ] ;
typedef char mgs00_pole_range_size_check[
	( sizeof( MGS00_CONTACT_RUNTIME ) == 0x140 ) ? 1 : -1 ] ;
typedef char mgs00_pole_work_size_check[
	( sizeof( MGS00_POLE_WORK ) == 0xc20 + 36 * sizeof( void * ) ) ? 1 : -1 ] ;
typedef char mgs00_pole_work_offset_check[
	( offsetof( MGS00_POLE_WORK, cameraTarget ) == 0xe0 + 12 * sizeof( void * ) &&
	  offsetof( MGS00_POLE_WORK, cameraCollision ) == 0x3f0 + 20 * sizeof( void * ) &&
	  offsetof( MGS00_POLE_WORK, attackVolume ) == 0x5c0 + 20 * sizeof( void * ) &&
	  offsetof( MGS00_POLE_WORK, bodyCollision ) == 0x5c0 + 24 * sizeof( void * ) &&
	  offsetof( MGS00_POLE_WORK, attackCollision ) == 0x790 + 24 * sizeof( void * ) &&
	  offsetof( MGS00_POLE_WORK, motion ) == 0x960 + 24 * sizeof( void * ) &&
	  offsetof( MGS00_POLE_WORK, range ) == 0x9f0 + 32 * sizeof( void * ) &&
	  offsetof( MGS00_POLE_WORK, damage ) == 0xb30 + 32 * sizeof( void * ) &&
	  offsetof( MGS00_POLE_WORK, velocity ) == 0xb60 + 36 * sizeof( void * ) &&
	  offsetof( MGS00_POLE_WORK, world ) == 0xba0 + 36 * sizeof( void * ) &&
	  offsetof( MGS00_POLE_WORK, local ) == 0xbe0 + 36 * sizeof( void * ) ) ? 1 : -1 ] ;

int MGS00_PoleReadOptions( void ) ;
void MGS00_ResetPoleData( void ) ;
u_long MGS00_NewPole( void ) ;
void MGS00_PoleBreakModelNow( MGS00_POLE_WORK *work ) ;
void MGS00_PoleRestoreModel( MGS00_POLE_WORK *work ) ;

#endif
