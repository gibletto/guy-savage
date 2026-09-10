#ifndef __CAMERA_H__
#define __CAMERA_H__

#include "../system/libdg/libdg.h"
#include "../system/libhzx/libhzx.h"
#include "game_state.h"

typedef GS_SCENE_LINK	CAM_NODE_LINK ;
typedef GS_SCENE_BUCKET	CAM_LIST ;

#define CAM_NODE_F_LINKED		0x8000
#define CAM_NODE_F_KEEPALIVE	0x0002

void	CAM_InitDrawList( CAM_LIST *list ) ;
void	CAM_ClearDrawList( CAM_LIST *list ) ;
void	CAM_ListInsert( CAM_LIST *list, CAM_NODE_LINK *node ) ;
void	CAM_ListInsertAfter( CAM_LIST *list, CAM_NODE_LINK *node, CAM_NODE_LINK *anchor ) ;
void	CAM_ListInsertBefore( CAM_LIST *list, CAM_NODE_LINK *node, CAM_NODE_LINK *anchor ) ;
void	CAM_ListInsertSorted( CAM_LIST *list, CAM_NODE_LINK *node ) ;
void	CAM_ListRemove( CAM_LIST *list, CAM_NODE_LINK *node ) ;
CAM_NODE_LINK	*CAM_ListFind( CAM_LIST *list, CAM_NODE_LINK *node ) ;

#define CAM_SCENE_NUM_LISTS		GS_SCENE_LIST_COUNT
#define CAM_SCENE_F_STATIC		0x0002

typedef GS_SCENE_LISTS CAM_SCENE ;

extern CAM_LIST		CAM_MasterList ;
extern int CAM_NextId;

void	CAM_InitScene( CAM_SCENE *scene ) ;
void	CAM_ClearScene( CAM_SCENE *scene ) ;
void	CAM_InitDefaults( void ) ;
void	CAM_Renumber( void ) ;
CAM_SCENE	*CAM_FindById( int id ) ;
CAM_SCENE	*CAM_Create( void ) ;
void	CAM_Destroy( CAM_SCENE *scene ) ;
CAM_SCENE	*CAM_Add( CAM_SCENE *scene ) ;
void	CAM_Remove( CAM_SCENE *scene ) ;
void	CAM_NullHookD( void ) ;

typedef GS_RENDER_CONTEXT CAM_CAMERA ;

#define CAM_NUM_CAMERAS			GS_RENDER_CONTEXT_COUNT
#define CAM_CAMERA_F_DIRTY		0x1

extern float		CAM_FogFarValue ;
extern int CAM_ActivePriority;
extern float		CAM_FogNearValue ;

int		CAM_ClipTestPoint( float point[ 3 ] ) ;
int		CAM_ProjectPoint( float *outScreen, float *point ) ;
void	CAM_SetProjectionScale256( float projectionScale ) ;
float	CAM_GetProjectionScale256( void ) ;
void	CAM_UpdateFrustum( float projectionScale ) ;
float	CAM_GetProjectionScale( void ) ;
void	CAM_SetFogRange( float near_z, float far_z, float near_value, float far_value ) ;
void	CAM_SetCameraClearColor( u_char r, u_char g, u_char b ) ;
void	CAM_ComputeFacingNormal( float scale, FVECTOR *outNormal, FVECTOR *pointA, FVECTOR *pointB ) ;
void	CAM_NullHookC( void ) ;
void	CAM_SetActiveDefault( FMATRIX *matrix ) ;
void	CAM_ResetPriority( void ) ;
void	CAM_SetActive( FMATRIX *matrix, int priority ) ;
float	*CAM_GetMatrixPtr( void ) ;
float	*CAM_GetMatrix( float *dest ) ;
float	*CAM_GetInvMatrixPtr( void ) ;
float	*CAM_GetInvMatrix( float *dest ) ;
float	*CAM_GetNearProjMatrixPtr( void ) ;
float	*CAM_GetNearProjMatrix( float *dest ) ;
float	*CAM_GetProjMatrixPtr( void ) ;
float	*CAM_GetProjMatrix( float *dest ) ;
void	CAM_InitRenderSystem( void ) ;
void	CAM_BuildFrustum( float projectionScale, CAM_CAMERA *camera, FMATRIX *viewProjMtx ) ;
void	CAM_InitProjection( CAM_CAMERA *camera ) ;
void	CAM_InitAll( void ) ;
void	CAM_ClearDirtyFlags( void ) ;
void	CAM_SetViewport( CAM_CAMERA *camera, int x0, int y0, int x1, int y1 ) ;
void	CAM_SetDepthRange( CAM_CAMERA *camera, int zMin, int zMax, int nearF, int farF ) ;

void	CAM_BuildProjMatrix( float a, float b, float c, float d, float e, float near, float far, float fov, float param9, FMATRIX *dst ) ;

extern int			CAM_InitCounter ;

#define CAM_STATE_F_ENABLED	0x0010
#define CAM_STATE_F_DISABLED	0x10000

void	CAM_ResetState( void ) ;
void	CAM_ResetPartial( void ) ;
void	CAM_Enable( void ) ;
void	CAM_Disable( void ) ;
void	CAM_Init( void *actor ) ;
int	CAM_Shutdown( void *actor ) ;
void	CAM_NullHookA( void ) ;
void	CAM_NullHookB( void ) ;
void	CAM_SetClearColor( void ) ;
void	CAM_RequestUpdate( void ) ;
void	CAM_CheckIdle( void ) ;
void	CAM_ClearReady( void ) ;
void	CAM_UpdateReadyState( void ) ;

typedef struct _CAM_ATTACH_TARGET CAM_ATTACH_TARGET ;
typedef struct _CAM_ATTACH_CLIENT CAM_ATTACH_CLIENT ;

CAM_ATTACH_TARGET *CAM_ResolveTarget( u_long64 handle ) ;
u_int	CAM_IsTargetHandleValid( u_long64 handle ) ;
CAM_ATTACH_CLIENT *CAM_ResolveClient( u_long64 handle ) ;
int CAM_IsClientHandleValid( u_long64 handle ) ;

typedef void ( *CAM_TARGET_SETUP_CALLBACK )( CAM_ATTACH_TARGET *target,
	FMATRIX *matrix, FMATRIX *sourceMatrix, FVECTOR *position,
	FVECTOR *rotation, u_int flags, float *rate ) ;

typedef struct _CAM_TARGET_METHOD_TABLE {
	void ( *destroy )( CAM_ATTACH_TARGET *target, u_long flags ) ;
	CAM_TARGET_SETUP_CALLBACK setupBasic ;
	CAM_TARGET_SETUP_CALLBACK setupFull ;
	void ( *setAttackSide )( CAM_ATTACH_TARGET *target, int side ) ;
	void ( *notifyGrab )( CAM_ATTACH_TARGET *target, FMATRIX *matrix ) ;
} CAM_TARGET_METHOD_TABLE ;

typedef int ( *CAM_ATTACH_SETUP_CALLBACK )( CAM_ATTACH_CLIENT *client,
	FMATRIX *matrix, FMATRIX *sourceMatrix, FVECTOR *position,
	FVECTOR *rotation, u_int flags, float *rate ) ;

typedef struct _CAM_ATTACH_METHOD_TABLE {
	void ( *destroy )( CAM_ATTACH_CLIENT *client, u_int flags ) ;
	CAM_ATTACH_SETUP_CALLBACK setupBasic ;
	CAM_ATTACH_SETUP_CALLBACK setupFull ;
} CAM_ATTACH_METHOD_TABLE ;

#define CAM_ATTACH_F_LOCKED			0x0002
#define CAM_ATTACH_F_MATRIX_SET		0x0004
#define CAM_ATTACH_F_OFFSET_SET		0x0008
#define CAM_ATTACH_F_METHOD34		0x0040
#define CAM_ATTACH_F_OPTION10		0x0010
#define CAM_ATTACH_F_BOUND			0x0010000
#define CAM_ATTACH_F_TARGETPTR		0x0020

struct _CAM_ATTACH_CLIENT {
	u_long64	handle ;
	u_long64	targetHandle ;
	u_int		reserved10 ;
	u_int		flags ;
	int			lockCount ;
	u_int		state ;
	CAM_ATTACH_CLIENT *next ;
	CAM_ATTACH_METHOD_TABLE const *vtable ;
	u_char		reserved28[ 8 ] ;
} ;

typedef char CAM_ATTACH_CLIENT_layout_check[
	sizeof( CAM_ATTACH_CLIENT ) == 0x28 + 2 * sizeof( void * ) &&
	offsetof( CAM_ATTACH_CLIENT, next ) == 0x20 &&
	offsetof( CAM_ATTACH_CLIENT, vtable ) == 0x20 + sizeof( void * ) ? 1 : -1 ] ;

extern CAM_ATTACH_METHOD_TABLE const CAM_AttachBaseVTable ;

void	CAM_AttachCreate( CAM_ATTACH_CLIENT *client ) ;
void	CAM_AttachDestroy( CAM_ATTACH_CLIENT *client, u_int freeFlag ) ;
void	CAM_AttachClearFields( CAM_ATTACH_CLIENT *client ) ;
CAM_ATTACH_TARGET	*CAM_AttachFind( CAM_ATTACH_CLIENT *handleHolder ) ;
int		CAM_AttachGetStatus( CAM_ATTACH_CLIENT *handleHolder ) ;
COL_OBJ	*CAM_AttachGetResource( CAM_ATTACH_CLIENT *handleHolder ) ;
u_int	CAM_AttachIsValid( CAM_ATTACH_CLIENT *handleHolder ) ;
u_int	CAM_AttachBindTarget( CAM_ATTACH_CLIENT *client, u_long64 targetHandle ) ;
int		CAM_AttachLock( CAM_ATTACH_CLIENT *client ) ;
int		CAM_AttachSetMatrix( CAM_ATTACH_CLIENT *client, FMATRIX *matrix ) ;
void	CAM_AttachResetBinding( CAM_ATTACH_CLIENT *client ) ;
void	CAM_AttachInitMatrix( CAM_ATTACH_CLIENT *client, FMATRIX *matrix ) ;
void	CAM_AttachSetOffsetDefault( CAM_ATTACH_CLIENT *client, FMATRIX *matrix, FVECTOR *offsetVec, u_long64 targetHandle ) ;
void	CAM_AttachSetOffsetScaled( float scale, CAM_ATTACH_CLIENT *client, FMATRIX *matrix, FVECTOR *basis, u_long64 targetHandle ) ;
void	CAM_AttachApplyOffset( CAM_ATTACH_CLIENT *client, FMATRIX *matrix, FVECTOR *offsetVec, u_long64 targetHandle ) ;
void	CAM_AttachSetFlag10( CAM_ATTACH_CLIENT *client ) ;
void	CAM_AttachSetTargetPtr( CAM_ATTACH_CLIENT *client, u_long64 targetHandle ) ;
int CAM_AttachInvokeMethod1( CAM_ATTACH_CLIENT *client, FMATRIX *matrix,
	FMATRIX *sourceMatrix, FVECTOR *position, FVECTOR *rotation,
	u_int flags, float *rate ) ;
int CAM_AttachInvokeMethod2( CAM_ATTACH_CLIENT *client, FMATRIX *matrix,
	FMATRIX *sourceMatrix, FVECTOR *position, FVECTOR *rotation,
	u_int flags, float *rate ) ;
int CAM_AttachInvokeMethod3( CAM_ATTACH_CLIENT *client, int side ) ;
int CAM_AttachInvokeMethod4( CAM_ATTACH_CLIENT *client, FMATRIX *matrix ) ;
void	CAM_AttachPing( CAM_ATTACH_CLIENT *handleHolder ) ;
void	CAM_AttachSetOffsetData( CAM_ATTACH_TARGET *target, FMATRIX *matrix, FVECTOR *offsetVec, u_long64 targetHandle ) ;
void	CAM_AttachSetFlagOption( CAM_ATTACH_TARGET *target ) ;
void	CAM_AttachSetTargetPointer( CAM_ATTACH_TARGET *target, u_long64 targetHandle ) ;
u_int	CAM_AttachUpdate( CAM_ATTACH_TARGET *target, FMATRIX *outMatrix ) ;
void	CAM_AttachUpdateTransform( CAM_ATTACH_TARGET *target, FMATRIX *outMatrix ) ;
void	CAM_AttachCombineMatrices( CAM_ATTACH_TARGET *target, FMATRIX *outMatrix ) ;
COL_OBJ	*CAM_AttachReleaseTarget( CAM_ATTACH_TARGET *target ) ;

#define CAM_TARGET_F_READY			0x0004
#define CAM_TARGET_F_LOCKED			0x0002
#define CAM_TARGET_F_INTERP			0x0040
#define CAM_TARGET_F_SLERP			0x0100
#define CAM_TARGET_F_ROTOVERRIDE	0x0080
#define CAM_TARGET_F_BOUND			0x0010000

struct _CAM_ATTACH_TARGET {
	u_long64	handle ;
	u_long64	clientHandle ;
	u_int		reserved10 ;
	u_int		flags ;
	u_int		hazardMask ;
	int			lockCount ;
	FMATRIX		localMatrix ;
	FVECTOR		row0Default ;
	FVECTOR		row1Default ;
	FMATRIX		boundMatrix ;
	FMATRIX		rotMatrix ;
	FVECTOR		positionOffset ;
	FMATRIX		*sourceMatrix ;
	FVECTOR		*row0Ptr ;
	float		*rotAnglesPtr ;
	u_char		reserved11c[ 4 ] ;
	FVECTOR		releaseVelocity ;
	u_long64	releaseTargetHandle ;
	float		interpRate ;
	float		grabPushLength ;
	CAM_ATTACH_TARGET *next ;
	u_char		reserved144[ 0xc ] ;
	COL_OBJ		hitSource ;
	CAM_TARGET_METHOD_TABLE const *classDesc ;
} ;

typedef char CAM_ATTACH_TARGET_sourcePtr_check[
	( offsetof( CAM_ATTACH_TARGET, clientHandle ) == 0x008 ) ? 1 : -1 ] ;
typedef char CAM_ATTACH_TARGET_flags_check[
	( offsetof( CAM_ATTACH_TARGET, flags ) == 0x014 ) ? 1 : -1 ] ;
typedef char CAM_ATTACH_TARGET_hazardMask_check[
	( offsetof( CAM_ATTACH_TARGET, hazardMask ) == 0x018 ) ? 1 : -1 ] ;
typedef char CAM_ATTACH_TARGET_lockCount_check[
	( offsetof( CAM_ATTACH_TARGET, lockCount ) == 0x01c ) ? 1 : -1 ] ;
typedef char CAM_ATTACH_TARGET_boundMatrix_check[
	( offsetof( CAM_ATTACH_TARGET, boundMatrix ) == 0x080 ) ? 1 : -1 ] ;
typedef char CAM_ATTACH_TARGET_grabPushLength_check[
	( offsetof( CAM_ATTACH_TARGET, grabPushLength ) == 0x12c + 4 * sizeof( void * ) ) ? 1 : -1 ] ;
typedef char CAM_ATTACH_TARGET_hitSource_check[
	( offsetof( CAM_ATTACH_TARGET, hitSource ) == 0x130 + 8 * sizeof( void * ) ) ? 1 : -1 ] ;
typedef char CAM_ATTACH_TARGET_classDesc_check[
	( offsetof( CAM_ATTACH_TARGET, classDesc ) == 0x300 + 8 * sizeof( void * ) ) ? 1 : -1 ] ;

extern CAM_TARGET_METHOD_TABLE const CAM_TargetBaseVTable ;

void	CAM_TargetCreate( CAM_ATTACH_TARGET *target ) ;
void	CAM_TargetDestroy( CAM_ATTACH_TARGET *target, u_int freeFlag ) ;
void	CAM_TargetClearFields( CAM_ATTACH_TARGET *target ) ;
void CAM_TargetInitWithParam( CAM_ATTACH_TARGET *target, FMATRIX const *xformSrc,
	u_long64 targetHandle, u_long64 selfHandle, u_char mode, u_char shape,
	u_int groupId, u_int flags, u_char subId,
	void ( *hitCallback )( COL_OBJ *self, COL_OBJ *other ),
	u_char priority, u_int reserved15, u_int extraId ) ;
CAM_ATTACH_CLIENT	*CAM_TargetFind( CAM_ATTACH_TARGET *target ) ;
u_int	CAM_TargetBindSource( CAM_ATTACH_TARGET *target, COL_OBJ *source ) ;
u_int	CAM_TargetLock( CAM_ATTACH_TARGET *target ) ;
void	CAM_TargetResetBinding( CAM_ATTACH_TARGET *target ) ;
void	CAM_TargetMarkReady( CAM_ATTACH_TARGET *target ) ;
void CAM_TargetSetupBasic( CAM_ATTACH_TARGET *target, FMATRIX *matrix,
	FMATRIX *sourceMatrix, FVECTOR *position, FVECTOR *rotation,
	u_int flags, float *rate ) ;
void CAM_TargetSetupFull( CAM_ATTACH_TARGET *target, FMATRIX *matrix,
	FMATRIX *sourceMatrix, FVECTOR *position, FVECTOR *rotation,
	u_int flags, float *rate ) ;
u_int CAM_TargetInitInterp( CAM_ATTACH_TARGET *target, u_int flags,
	float *interpRatePtr ) ;
void CAM_TargetNullMethod3( CAM_ATTACH_TARGET *target, int side ) ;
void CAM_TargetNullMethod4( CAM_ATTACH_TARGET *target, FMATRIX *matrix ) ;
void	CAM_TargetSetRotationFromStruct( CAM_ATTACH_TARGET *target, float rot3[ 3 ] ) ;
void	CAM_TargetBuildRotationMatrix( float rx, float ry, float rz, CAM_ATTACH_TARGET *target ) ;

#endif
