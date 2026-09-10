#ifndef __MGS00_ATTACK_VOLUME_H__
#define __MGS00_ATTACK_VOLUME_H__

#include "character_common.h"

/* A live attack: the shape that carries an attack's damage and attributes
   while a swing is out, and the callbacks that report what it touched. */

#define MGS00_ATTACK_VOLUME_ACTIVE	0x00000001U
#define MGS00_ATTACK_VOLUME_STOP		0x00000002U
#define MGS00_ATTACK_VOLUME_CHANGE_SHAPE	0x00000004U
#define MGS00_ATTACK_VOLUME_HIT		0x00000010U
#define MGS00_ATTACK_VOLUME_TRACE	0x00000001U
#define MGS00_ATTACK_VOLUME_FIXED_DIRECTION	0x00000002U
#define MGS00_ATTACK_VOLUME_BREAKABLES	0x00000001U
#define MGS00_ATTACK_VOLUME_COL_FLAGS	0x00140000U
#define MGS00_ATTACK_VOLUME_SOURCE_FLAGS	0x001c0000U
#define MGS00_ATTACK_VOLUME_GROUP	0x00000200U
#define MGS00_ATTACK_VOLUME_PRIORITY_LOW	0x68
#define MGS00_ATTACK_VOLUME_PRIORITY_HIGH	0xc0
#define MGS00_ATTACK_VOLUME_COL_PRIORITY	0x80
#define MGS00_ATTACK_VOLUME_FLAG_ENABLE	0x00000200U
#define MGS00_ATTACK_VOLUME_EPSILON	1.0e-6F
#define MGS00_ATTACK_VOLUME_EPSILON_SQ	1.0e-12F
#define MGS00_ATTACK_VOLUME_DEFAULT_NEAR_Z	10.0F

typedef struct _MGS00_ATTACK_VOLUME {
	 	ACT_NODE	actor ;
	 	u_int		modeFlags ;
	 	u_int		traceFlags ;
	 	u_int		commandFlags ;
	 	u_char		pendingShape ;
	 	u_char		pad04d[ 3 ] ;
	 	u_int		callbackFrame ;
	 	u_char		pad054[ 0x0c ] ;
	 	FVECTOR		localOffset ;
	 	FMATRIX		basis ;
	 	FMATRIX		traceShape ;
	 	FMATRIX		motion ;
	 	void		( *hitCallback )( void *owner,
					COL_OBJ *self, COL_OBJ *other ) ;
	 	void		( *activeCallback )( void *owner,
					COL_OBJ *self, COL_OBJ *other ) ;
	 	void		( *sourceCallback )( void *owner,
					COL_OBJ *self, COL_OBJ *other ) ;
	 	u_int		pad13c ;
	 	FVECTOR		traceOrigin ;
	 	FVECTOR		traceDelta ;
	 	FVECTOR		traceDirection ;
	 	int		remaining ;
	 	u_char		pad174[ 0x0c ] ;
	 	COL_OBJ		collision ;
	 	COL_OBJ		*source ;
	 	u_int		pad354 ;
	 	u_long64	ownerHandle ;
} MGS00_ATTACK_VOLUME ;

void MGS00_AttackVolumeSetSphereRadius( float radius,
	MGS00_ATTACK_VOLUME *volume ) ;


extern ACT_VTABLE const		MGS00_AttackVolumeMethodTable ;

void MGS00_AttackVolumeHitTarget( COL_OBJ *self, COL_OBJ *other ) ;
void MGS00_AttackVolumeHitSource( COL_OBJ *self, COL_OBJ *other ) ;
void MGS00_AttackVolumeConstruct( MGS00_ATTACK_VOLUME *volume ) ;
void MGS00_AttackVolumeDestruct( MGS00_ATTACK_VOLUME *volume,
	u_long flags ) ;
void MGS00_AttackVolumeReset( MGS00_ATTACK_VOLUME *volume ) ;
void MGS00_AttackVolumeSetMotion( MGS00_ATTACK_VOLUME *volume,
	FMATRIX const *motion ) ;
void MGS00_AttackVolumeSetShapeMotion( MGS00_ATTACK_VOLUME *volume,
	FMATRIX const *motion, u_char shape ) ;
void MGS00_AttackVolumeActivate( MGS00_ATTACK_VOLUME *volume,
	FMATRIX const *motion ) ;
void MGS00_AttackVolumeUpdate( MGS00_ATTACK_VOLUME *volume ) ;
int MGS00_AttackVolumeInit( float damageAmount,
	MGS00_ATTACK_VOLUME *volume, FMATRIX const *basis,
	int createSource, u_long64 targetHandle, u_long64 ownerHandle,
	u_char mode, u_char kind, u_char shape, u_char subId,
	u_char variantId, u_int modeFlags,
	void ( *hitCallback )( void *, COL_OBJ *, COL_OBJ * ),
	void ( *sourceCallback )( void *, COL_OBJ *, COL_OBJ * ),
	FVECTOR const *shapeParam, FVECTOR const *capsuleEnd,
	u_int exclusionId ) ;
u_char MGS00_AttackVolumePriority( u_char mode ) ;
u_long MGS00_AttackVolumeCreateSphere( float damageAmount,
	FMATRIX const *basis, int createSource, u_long64 targetHandle,
	u_long64 ownerHandle, float radius, u_char mode, u_char subId,
	u_char variantId, u_int modeFlags,
	void ( *hitCallback )( void *, COL_OBJ *, COL_OBJ * ),
	void ( *sourceCallback )( void *, COL_OBJ *, COL_OBJ * ),
	u_int exclusionId ) ;
u_long MGS00_AttackVolumeCreateBoneCapsule( float damageAmount,
	FMATRIX const *basis, int createSource, u_long64 targetHandle,
	u_long64 ownerHandle, float radius, float height, u_char mode,
	u_char subId, u_char variantId, u_int modeFlags,
	void ( *hitCallback )( void *, COL_OBJ *, COL_OBJ * ),
	void ( *sourceCallback )( void *, COL_OBJ *, COL_OBJ * ),
	u_int exclusionId ) ;
void MGS00_AttackVolumeSetCapsule( float radius,
	MGS00_ATTACK_VOLUME *volume, FVECTOR const *farPoint,
	FVECTOR const *nearPoint ) ;
void MGS00_AttackVolumeSetDirection( MGS00_ATTACK_VOLUME *volume,
	FVECTOR const *direction ) ;
u_long MGS00_AttackVolumeCreate( float damageAmount, float radius,
	FVECTOR const *farPoint, FVECTOR const *nearPoint, int createSource,
	u_long64 targetHandle, u_long64 ownerHandle, u_char mode,
	u_char subId, u_char variantId, u_int modeFlags,
	void ( *hitCallback )( void *, COL_OBJ *, COL_OBJ * ),
	void ( *sourceCallback )( void *, COL_OBJ *, COL_OBJ * ),
	u_int exclusionId ) ;

#endif
