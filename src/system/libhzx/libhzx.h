#ifndef __LIBHZX_H__
#define __LIBHZX_H__

#include "../../include/mgs_type.h"
#include <string.h>
#include "../libdg/light_types.h"

#define HZD_EVT_ENTER		1
#define HZD_EVT_LEAVE		2
#define HZD_EVT_INSIDE		4

typedef struct _HZD_PLANE HZD_PLANE ;
typedef struct _HZD_NODE_RESOURCE HZD_NODE_RESOURCE ;
struct _FS_RESOURCE_OWNER;
typedef struct _HZD_BREAK_EVENT HZD_BREAK_EVENT ;
typedef struct _HZD_DYNPLANE HZD_DYNPLANE ;
typedef struct _HZD_TRAP_INST HZD_TRAP_INST ;
typedef struct _HZD_CALLBACK HZD_CALLBACK ;
typedef struct _COL_ZONE_OBJ COL_ZONE_OBJ ;
struct _AN_MODEL ;
struct _AN_MODEL_PART ;
typedef u_char ( *HZD_BREAK_FUNC )( void *userData, HZD_BREAK_EVENT *event ) ;
struct _MGS00_DAMAGE_STATE ;

typedef struct _COL_POLY {
	u_int		mask ;
	union {
		void		*owner ;
		HZD_PLANE	*treeNode ;
		HZD_DYNPLANE	*dynamicPlane ;
	} ;
	u_int		reserved08 ;
	u_int		flags ;
	FVECTOR		vertices[ 4 ] ;
	FVECTOR		normal ;
} COL_POLY ;

typedef COL_POLY HZD_PTREE_ENTRY ;

#define HZD_PTREE_LINK_MASK		0x30000000
#define HZD_PTREE_LINKED		0x20000000

struct _HZD_PLANE {
	union {
		FVECTOR bbox_min ;
		float minPoint[ 3 ] ;
	} ;
	union {
		FVECTOR bbox_max ;
		float maxPoint[ 3 ] ;
	} ;
	HZD_PLANE *child_b_src ;
	HZD_PLANE *child_a_src ;
	 	HZD_PLANE		*child_a ;
	 	HZD_PLANE		*child_b ;
	 	HZD_PLANE		*parent ;
	 	u_int			flags2 ;
	 	u_int			mask ;
	 	short			plane_index ;
	 	u_short			n_ptree ;

	 	HZD_PTREE_ENTRY	*ptree ;
	 	u_short			damage ;
	 	u_short			durability ;
	 	u_char			break_flags ;
	 	u_char			reserved41 ;
	 	u_short			break_index ;
	 	u_int			id ;
	 	u_int			joint_id ;
	 	u_int			group_key ;
	int				reserved50[ 4 ] ;
	struct _AN_MODEL_PART	*material ;
	struct _AN_MODEL		*anim_model ;
	 	HZD_PLANE		*next ;
	 	HZD_PLANE		*break_from ;
	 	HZD_TRAP_INST		*link_owner ;
	 	HZD_PLANE		*extra_links[ 15 ] ;

	FMATRIX			transform ;
} ;

HZD_NODE_RESOURCE *HZD_ImportNodes( const void *data, u_int size );
int HZD_ValidateNodes( const void *data, u_int size );
HZD_NODE_RESOURCE *HZD_GetNodeResource( u_int key );
int HZD_LoadNodeResource( const void *data, u_int id, int mode, u_int size,
    struct _FS_RESOURCE_OWNER *owner );
void HZD_RetainNodeResource( HZD_NODE_RESOURCE *resource );
void HZD_ReleaseNodeResource( HZD_NODE_RESOURCE *resource );
HZD_PLANE *HZD_NodeRoot( HZD_NODE_RESOURCE *resource );
u_int HZD_NodeCount( const HZD_NODE_RESOURCE *resource );
HZD_PLANE *HZD_NodeAt( HZD_NODE_RESOURCE *resource, u_int index );
void HZD_RemoveNodeBreakEntries( HZD_NODE_RESOURCE *resource );
void HZD_RemovePlaneBreakEntries( HZD_PLANE *plane );
void COL_UnlinkModel( HZD_TRAP_INST *instance );

#define HZD_BREAK_FLAG_BREAK		0x10
#define HZD_BREAK_FLAG_DETACHED		0x20
#define HZD_BREAK_CHILD_MASK		0x0f

#define HZD_PLANE_NODAMAGE			0x00000020
#define HZD_PLANE_HASCHILD			0x00000004
#define HZD_PLANE_JOINT_MASK		0x00000003
#define HZD_PLANE_JOINT_ENABLE		0x00000002

#define HZD_PLANE_JOINT_PRIMARY		0x00000001

typedef struct _HZD_HDR {
	 	u_short		has_planes ;
	 	u_short		n_index_a ;
	 	u_short		n_planes ;
	 	u_short		grid_dim_x ;
	 	u_short		grid_dim_y ;
	 	u_short		grid_dim_z ;
	 	int			grid_row_pitch ;
	float		bounds_min[ 3 ] ;
	float		bounds_max[ 3 ] ;
	float		extent[ 3 ] ;
	 	float		cell_size_x ;
	 	float		cell_size_y ;
	 	float		cell_size_z ;
	 	HZD_PLANE	*planes ;
	 	HZD_PTREE_ENTRY	*index_a ;
	u_short **grid;
	size_t grid_count;
} HZD_HDR ;

void HZD_UnlinkModelFromPlanes( HZD_HDR *header, struct _AN_MODEL *model );

static inline u_short *HZD_GridCell(const HZD_HDR *header, int x, int y, int z)
{
	u_long64 index;
	if (header == NULL || x < 0 || y < 0 || z < 0 ||
	    x >= header->grid_dim_x || y >= header->grid_dim_y || z >= header->grid_dim_z ||
	    header->grid_row_pitch < 0) return NULL;
	index = (u_long64)z * header->grid_row_pitch + (u_long64)y * header->grid_dim_x + x;
	if (index >= header->grid_count || header->grid == NULL) return NULL;
	return header->grid[(size_t)index];
}

extern	HZD_HDR	*HZD_CurrentHdr ;

#define HZD_NODEREF_TAG_MASK	0x30000000
#define HZD_NODEREF_BONE		0x10000000
#define HZD_NODEREF_PTREE		0x20000000

typedef void ( *HZD_CALLBACK_FUNC )( HZD_CALLBACK *entry, void *work1, int eventType, void *param3 ) ;

struct _HZD_CALLBACK {
	HZD_CALLBACK_FUNC	callback ;
	void			*work1 ;
	HZD_TRAP_INST		*tree ;
	HZD_DYNPLANE		*owner ;
	HZD_CALLBACK		*next ;
} ;

typedef struct _HZD_NODE_CALLBACK {
	HZD_CALLBACK	callback ;
	COL_POLY	*node_ref ;
	FMATRIX		matrix ;
} HZD_NODE_CALLBACK ;

#define HZD_DISPATCH_ALL	0x02

#define HZD_HAZARD_ACTIVE	0x00000001

struct _HZD_DYNPLANE {
	COL_POLY		local ;
	COL_POLY		world ;
	HZD_CALLBACK		*callbacks ;
	HZD_DYNPLANE		*next ;
	HZD_BREAK_FUNC		breakCallback ;
	void			*breakData ;
	FMATRIX			transform ;
} ;

#define COL_PLANE_TRIANGLE		3
#define COL_PLANE_QUAD			4

#define HZD_PLANE_TRIANGLE		0x00010000
#define HZD_PLANE_AXIS_MASK		0x000c0000
#define HZD_PLANE_AXIS_X		0x00040000
#define HZD_PLANE_AXIS_Y		0x00080000
#define HZD_PLANE_AXIS_Z		0x000c0000
#define HZD_PLANE_SHAPE_MASK	0x000f0000
#define HZD_PLANE_VERTMASK		0xfff00000

#define HZD_DYNPLANE_XFORM_IDENTITY		1
#define HZD_DYNPLANE_XFORM_TRANSLATE	2
#define HZD_DYNPLANE_XFORM_GENERAL		4

#define HZD_DYNPLANE_XFORM_HAS_BREAKCB	0x00004000
#define HZD_DYNPLANE_XFORM_HAS_ADDDAMAGE	0x00010000


typedef struct _COL_PLANE_MGR {
	 	FMATRIX		xform ;
	 	float		bmin[ 3 ] ;
	 	float		bmax[ 3 ] ;
	u_int		state ;
	 	HZD_DYNPLANE	*head ;
	 	int				count ;
	struct _COL_PLANE_MGR *active_next ;
} COL_PLANE_MGR ;

extern	COL_PLANE_MGR	COL_DynamicPlaneList ;

#define COL_TRAP_TYPE_BASIS		0
#define COL_TRAP_TYPE_AIM		1
#define COL_TRAP_TYPE_SWING		2

typedef struct _COL_TRAP_FRAME {
	FMATRIX		matrix ;
	float		extent ;
} COL_TRAP_FRAME ;

typedef struct _COL_TRAP {
	 	u_char			type ;
	 	FMATRIX			local ;
	 	COL_TRAP_FRAME	basis ;
	 	COL_TRAP_FRAME	frame ;
} COL_TRAP ;

extern	COL_TRAP	*COL_CurrentTrap ;

typedef struct _DEF_TRP_POINT {
	FVECTOR		pos ;
	FVECTOR		reserved10 ;
} DEF_TRP_POINT ;

typedef struct _HZD_LISTENER HZD_LISTENER ;

#define HZD_HAZ_DISABLED		0x00000001
#define HZD_HAZ_SHAPE_MASK		0x30000000
#define HZD_HAZ_SHAPE_BOX		0x00000000
#define HZD_HAZ_SHAPE_SPHERE	0x10000000
#define HZD_MAX_LISTENERS		512
#define HZD_MAX_OVERLAPS		12

typedef struct _HZD_HAZARD_VOL {
	const struct _HZD_TRAP_GEOMETRY *geometry ;
	u_int flags ;
	HZD_LISTENER *listeners ;
} HZD_HAZARD_VOL ;

typedef struct _HZD_TRAP_GEOMETRY {
	FVECTOR bmin ;
	FVECTOR bmax ;
	int name_hash ;
	u_int flags ;
	u_int opaque[2] ;
} HZD_TRAP_GEOMETRY ;

typedef struct _HZD_HAZARD_REG {
	u_short			n_trap ;
	u_short			n_point ;
	const DEF_TRP_POINT *point ;
	HZD_HAZARD_VOL *trap ;
} HZD_HAZARD_REG ;

typedef struct _HZD_TRAP_RESOURCE HZD_TRAP_RESOURCE ;
HZD_TRAP_RESOURCE *HZD_ImportTrapDefs(const void *data, u_int size);
HZD_TRAP_RESOURCE *HZD_GetTrapResource(u_int key);
void HZD_RetainTrapResource(HZD_TRAP_RESOURCE *resource);
void HZD_ReleaseTrapResource(HZD_TRAP_RESOURCE *resource);
void HZD_SelectTrapResource(HZD_TRAP_RESOURCE *resource);
const HZD_HAZARD_REG *HZD_TrapRegistry(const HZD_TRAP_RESOURCE *resource);
int HZD_LoadTrapResource(const void *data,u_int id,int mode,u_int size,struct _FS_RESOURCE_OWNER *owner);
int COL_HzdTrapLoadCallback(const void *data,u_int id,int mode,u_int size,struct _FS_RESOURCE_OWNER *owner);

struct _HZD_TRAP_INST {
	u_int			id ;
	u_int			transformFlags ;
	int			nodeCount ;
	int			breakNodeCount ;
	FMATRIX			world ;
	FMATRIX			inverse ;
	HZD_CALLBACK		*callbacks ;
	HZD_PLANE		*root ;
	struct _AN_MODEL	*model ;
	HZD_BREAK_FUNC		breakCallback ;
	void			*breakData ;
	HZD_NODE_RESOURCE *resource ;
} ;

#define HZD_TRAP_POOL_SIZE	256

typedef struct _HZD_TRAP_POOL {
	int			state ;
	int			linkCount ;
	u_int			instanceCount ;
	HZD_TRAP_INST		instances[ HZD_TRAP_POOL_SIZE ] ;
	HZD_TRAP_INST		*index[ HZD_TRAP_POOL_SIZE ] ;
} HZD_TRAP_POOL ;

extern	HZD_TRAP_POOL	*HZD_CurrentTrapManager ;



typedef struct _HZD_EVT {
	FMATRIX *xform ;
	 	u_int			chara ;
	 	short			n_inside ;
	 	HZD_HAZARD_VOL	*inside[ HZD_MAX_OVERLAPS ] ;
	u_long64 registryGeneration ;
} HZD_EVT ;

struct _HZD_LISTENER {
	HZD_HAZARD_VOL *owner ;
	HZD_LISTENER *next ;
	 	u_int	id ;
	 	u_int	unused ;
	 	u_int	mask ;
	u_char *script ;
} ;

typedef struct _HZD_BREAK_NODE_INFO {
	FVECTOR		center ;
	HZD_PLANE	*plane ;
} HZD_BREAK_NODE_INFO ;

typedef struct _HZD_BREAK_GROUP {
	u_int	key ;
	u_short	flags ;

	u_short	reserved0a ;
	u_short	count ;
} HZD_BREAK_GROUP ;

#define HZD_BREAK_NODE_CAPACITY 512
#define HZD_BREAK_GROUP_CAPACITY 64

typedef u_char ( *HZD_BREAK_HANDLER )( HZD_BREAK_EVENT *event ) ;

#define HZD_GROUP_FLAG_SET		0x8000

struct _HZD_BREAK_EVENT {
	 	void		*owner ;
	COL_POLY	*node_ref ;
	HZD_TRAP_INST	*entry ;
	 	HZD_PLANE	*plane ;
	 	int			damage ;
	 	u_int		weapon_id ;
	 	u_char		confirm ;

	 	u_char		hit_part ;
	 	u_char		flags ;

	 	u_char		child_count ;
	 	u_int		plane_id ;
	 	u_int		group_key ;
	FMATRIX		*transform ;

} ;

#define HZD_BRKEVT_CHAIN	0x01
#define HZD_BRKEVT_RETRY	0x02

#define HZD_WEAPONID_FORCE	0xffffffff

extern	u_int				HZD_BreakNodeCount ;
extern	u_int				HZD_BreakGroupCount ;
extern	HZD_BREAK_GROUP		HZD_BreakGroupTable[ HZD_BREAK_GROUP_CAPACITY ] ;
extern	HZD_BREAK_NODE_INFO	HZD_BreakNodeTable[ HZD_BREAK_NODE_CAPACITY ] ;
extern	HZD_BREAK_HANDLER	HZD_BreakCallback ;
extern	u_int				HZD_BreakDebugMark ;

typedef struct _HZD_HDR_CACHE {
	int		count ;
	int		resourceIds[ 16 ] ;
	HZD_HDR	*headers[ 16 ] ;
} HZD_HDR_CACHE ;

extern	HZD_HDR_CACHE	*HZD_CurrentHdrCache ;

typedef struct _HZD_DEFAULT_NODE {
	int		count ;
	COL_PLANE_MGR *head ;
} HZD_DEFAULT_NODE ;

extern	HZD_DEFAULT_NODE	*HZD_CurrentListNode ;

typedef struct _HZD_DEFAULT_TRAP {
	FVECTOR		bmin0 ;
	FVECTOR		bmax0 ;
	FVECTOR		bmin1 ;
	FVECTOR		bmax1 ;
	u_int			flags ;
} HZD_DEFAULT_TRAP ;

extern HZD_DEFAULT_TRAP *HZD_CurrentDefaultTrap;




extern	void		COL_HzdInit( void ) ;
extern	void		COL_HzdCoreInit( void ) ;
extern	void		COL_HzdReset( void ) ;
extern	void		COL_HzdResetDefault( void ) ;
extern	HZD_TRAP_INST	*COL_HzdRegisterNode( u_int id, HZD_NODE_RESOURCE *resource ) ;
extern	HZD_TRAP_INST	*COL_HzdRegisterOwner( HZD_NODE_RESOURCE *resource ) ;
extern	void		COL_HzdResetTrapInstances( void ) ;
extern	void		COL_HzdRemoveTrapInstance( HZD_TRAP_INST *instance ) ;
extern	void		COL_HzdSetNodeFlag( int groupId ) ;
extern	void		COL_HzdClearNodeFlag( int groupId ) ;
extern	HZD_BREAK_GROUP	*COL_HzdGetCurrentNode( int groupId ) ;
extern	HZD_PLANE	*COL_HzdSearchBreakNode( int id ) ;
extern	HZD_BREAK_NODE_INFO	*COL_HzdSearchBreakNodeTraced( int id ) ;
extern	HZD_PLANE	*COL_HzdFind( u_int id ) ;
extern	void		COL_HzdSetState( int mode, long id ) ;
extern	void		COL_HzdResetToDefault( void ) ;
extern	int			COL_HzdNodeLoadCallback( const void *data, u_int size ) ;

extern	void		COL_LinkPlaneNode( HZD_TRAP_INST *instance, HZD_PLANE *pplane, struct _AN_MODEL *model ) ;
extern	void		COL_InvokeCallbackEntry( HZD_CALLBACK *entry, int eventType, void *param3 ) ;
extern	void		COL_DispatchPlaneCallbacks( HZD_TRAP_INST *plane, int eventType, void *node ) ;
extern	void		COL_AddTreeCallback( HZD_TRAP_INST *plane, HZD_CALLBACK *node ) ;
extern	void		COL_RemoveTreeCallback( HZD_TRAP_INST *plane, HZD_CALLBACK *callback ) ;
extern	void		COL_DispatchCallbackList( HZD_DYNPLANE *plane, int eventType, void *param3 ) ;
extern	void		COL_AddCallback( HZD_DYNPLANE *owner, HZD_CALLBACK *callback ) ;
extern	void		COL_RemoveCallback( HZD_DYNPLANE *owner, HZD_CALLBACK *callback ) ;
extern	void		COL_ActivateHazard( COL_PLANE_MGR *hazard, HZD_DEFAULT_NODE *list ) ;
extern	void		COL_DeactivateHazard( COL_PLANE_MGR *hazard, HZD_DEFAULT_NODE *list ) ;
extern	void		COL_LinkPlaneToList( COL_PLANE_MGR *list, HZD_DYNPLANE *plane ) ;
extern	void		COL_UnlinkPlaneFromList( COL_PLANE_MGR *list, HZD_DYNPLANE *plane ) ;
extern	void		COL_AddPlane( HZD_DYNPLANE *plane, COL_PLANE_MGR *list ) ;
extern	void		COL_RemovePlane( HZD_DYNPLANE *plane, COL_PLANE_MGR *list ) ;

extern	HZD_DYNPLANE	*COL_AddDynamicPlane( FVECTOR **desc, int mode ) ;
extern	void			COL_RemoveDynamicPlane( HZD_DYNPLANE *plane ) ;
extern	void			COL_LinkToActiveList( HZD_DEFAULT_NODE *list, COL_PLANE_MGR *node ) ;

extern	void			COL_UnlinkFromActiveList( HZD_DEFAULT_NODE *list, COL_PLANE_MGR *node ) ;
extern	void			COL_AttachToDefaultList( COL_PLANE_MGR *node, HZD_DEFAULT_NODE *list ) ;
extern	void			COL_DetachFromDefaultList( COL_PLANE_MGR *node ) ;
extern	void			COL_CountModelNodes( HZD_TRAP_INST *instance, HZD_PLANE *node ) ;
extern	void			COL_RemoveTrapInstance( HZD_TRAP_INST *instance ) ;
extern	void			COL_LinkModel( HZD_TRAP_INST *instance, struct _AN_MODEL *model ) ;
extern	HZD_PLANE		*COL_FindTrapByKey( HZD_TRAP_INST *instance, u_int key ) ;
extern	HZD_TRAP_INST	*COL_AllocTrapInstance( HZD_TRAP_POOL *pool, u_int id, HZD_NODE_RESOURCE *resource ) ;

extern	void	MT_BuildLocalOffsetFrame( FMATRIX *srcMatrix, FMATRIX *dstMatrix, FVECTOR *target ) ;
extern	void	MT_OrthonormalizeBasis( FMATRIX *matrix ) ;
extern	void	COL_BuildTrapAimFrame( COL_TRAP_FRAME *frame, FMATRIX *out, FVECTOR *target ) ;
extern	void	COL_BuildOscillationFrame( COL_TRAP_FRAME *frame, FMATRIX *outMatrix, float *phase ) ;
extern	void	MT_OrthonormalizeFrame( COL_TRAP_FRAME *frame ) ;
extern	void	COL_UpdateTrapMatrix( COL_TRAP *trap, FMATRIX *outMatrix, float *phase ) ;
extern	void	COL_EvalTrapPosition( COL_TRAP *trap, FVECTOR *outPoint, float *phase ) ;
extern	void	COL_SetTrapFrame( COL_TRAP *trap, u_char type, FMATRIX *matrix ) ;
extern	void	COL_ResetTrapFrame( void ) ;
extern	void	COL_SelectDefaultTrap( void ) ;
extern	void	COL_SetDefaultTrapIdentity( void ) ;

extern	void	COL_CheckHazardOverlap( HZD_EVT *entity ) ;
extern	void	COL_SweepHazardOverlap( float stepSize, HZD_EVT *entity, FVECTOR *position ) ;
extern	void	COL_NotifyHazardEvent( HZD_LISTENER *listener, HZD_EVT *entity, u_int eventType ) ;
extern	void	COL_DispatchHazardEvent( HZD_HAZARD_VOL *record, HZD_EVT *entity, u_int eventType ) ;
extern	void	COL_InitHazardListener( HZD_LISTENER *listener, u_int id, u_int unused, u_int mask, u_char *script ) ;
extern	int		COL_RegisterHazardListener( int name, HZD_LISTENER const *listener ) ;
extern	void	COL_ResetHazardListeners( void ) ;
extern	void	COL_SetMoverMatrix( HZD_TRAP_INST *plane, FMATRIX *matrix ) ;
extern	void	COL_TranslateMover( HZD_TRAP_INST *plane, FVECTOR *delta ) ;

extern	void		HZD_ResetTrapPool( HZD_TRAP_POOL *pool ) ;
extern	void		HZD_RemoveTrapInstance( HZD_TRAP_POOL *pool, HZD_TRAP_INST *instance ) ;
extern	void		HZD_InitTrapPool( HZD_TRAP_POOL *pool ) ;
int HZD_ValidateHz2(const void *data, u_int size);
HZD_HDR *HZD_ImportHz2(const void *data, u_int size);
void HZD_FreeHz2(HZD_HDR *header);
HZD_HDR *HZD_GetHz2(u_int id);
extern	void		HZD_LinkPlaneNodes( HZD_HDR *pHeader ) ;
extern	HZD_PLANE	*HZD_FindPlaneById( HZD_HDR *pHeader, u_int id ) ;
extern	void		HZD_SetupBreakablePlanes( HZD_HDR *pHeader, struct _AN_MODEL *model ) ;

extern	int			HZD_PolyIsDynamicHazard( COL_POLY const *polygon ) ;
extern	FMATRIX		*HZD_GetNodeMatrix( COL_POLY *pNodeRef, FMATRIX *pOutMatrix ) ;
extern	HZD_TRAP_INST	*HZD_FindCallbackEntry( COL_POLY *polygon ) ;
extern	void			HZD_AddPtreeCallback( HZD_NODE_CALLBACK *entry, COL_POLY *polygon ) ;
extern	void			HZD_AddBoneCallback( HZD_NODE_CALLBACK *entry, COL_POLY *polygon ) ;
extern	void			HZD_AddNodeCallback( COL_POLY *polygon, HZD_NODE_CALLBACK *entry ) ;

extern	void	HZD_ComputePlaneCentroid( COL_POLY *pPlane, FVECTOR *centroid ) ;
extern	void	HZD_TranslatePlanePoints( COL_POLY *pPlane, FVECTOR *offset ) ;
extern	void	HZD_OffsetPlanePointsFrom( COL_POLY *pDstPlane, FVECTOR *offset, COL_POLY *pSrcPlane ) ;
extern	void	HZD_TransformPlanePoints( COL_POLY *pPlane, FMATRIX *matrix ) ;
extern	void	HZD_TransformPlanePointsFrom( COL_POLY *pDstPlane, FMATRIX *matrix, COL_POLY *pSrcPlane ) ;
extern	void	HZD_TransformPlanePointsAboutPivot( COL_POLY *pPlane, FMATRIX *matrix, FVECTOR *pivot ) ;
extern	u_int	HZD_ComputePlaneAxisMask( FVECTOR *points, u_int count ) ;
extern	void	HZD_ComputePlaneNormalAndAxis( COL_POLY *pPlane ) ;
extern	void	HZD_BuildPlaneFromPoints( COL_POLY *pPlane, FVECTOR *p0, FVECTOR *p1, FVECTOR *p2, FVECTOR *p3 ) ;

extern	void	HZD_ForceBreakPlane( HZD_PLANE *pPlane ) ;
extern	void	HZD_ApplyChainDamage( HZD_PLANE *pPlane, HZD_BREAK_EVENT *pEvent ) ;
extern	int		HZD_AddDamage( HZD_PLANE *pPlane, HZD_BREAK_EVENT *pEvent ) ;
extern	void	HZD_ApplyMaxDamage( HZD_PLANE *pPlane ) ;
extern	void	HZD_BreakChain( HZD_PLANE *pPlane, HZD_BREAK_EVENT *pEvent ) ;
extern	void	HZD_PlaneBreak( COL_POLY *pPlane, void *pAttackCtx, u_char flag ) ;
extern	u_int	HZD_ApplyWeaponDamage( COL_POLY *pNodeRef, void *pAttackCtx, u_int weaponId, u_char param4, u_char flags ) ;
extern	void	HZD_ResetPlaneState( HZD_PLANE *pPlane ) ;
extern	void	*HZD_ChangeHazard( HZD_PLANE *pPlane ) ;
extern	int		HZD_IsPlaneMaterialIdle( HZD_PLANE *pPlane ) ;
extern	void	HZD_ChangeBreakModel( HZD_PLANE *pPlane ) ;
extern	void	HZD_RestoreBreakModel( HZD_PLANE *pPlane ) ;
extern	void	HZD_ResetBreakGroups( void ) ;
extern	void	HZD_BreakAllPlanes( void ) ;
extern	void	HZD_BreakPlanesByGroup( int groupId, void *pContext ) ;
extern	void	HZD_DamageNearbyPlanes( float radius, FVECTOR *pos, u_int weaponId, u_char flag ) ;

extern	void			HZD_BreakNearbyPlanes( float radius, FVECTOR *pos ) ;
extern	void			HZD_RegisterBreakNode( HZD_PLANE *plane ) ;
extern	HZD_BREAK_GROUP	*HZD_FindBreakGroup( int groupId ) ;
extern	u_short	COL_HzdGetNodeParam( int groupId ) ;
extern	int				HZD_CheckRestoreTime( short breakIndex ) ;
extern	void			HZD_BreakEffectStub( void ) ;

extern	void			HZD_RestoreEffectStub( void ) ;

extern	void			HZD_RestoreBreakFlag( void ) ;
extern	u_char			HZD_DefaultBreakCallback( HZD_BREAK_EVENT *pBreakEvent ) ;
extern	void			HZD_DamageEffectStub( void ) ;

typedef struct _COL_NAV_REFERENCE {
	void *target;
	u_int source_offset;
} COL_NAV_REFERENCE;

typedef struct _COL_HBAND_PAIR {
	COL_NAV_REFERENCE a;
	COL_NAV_REFERENCE b;
} COL_HBAND_PAIR ;

typedef struct _COL_HBAND_PLANE {
	float point_x;
	float point_z;
	float grad_x;
	float grad_y;
	float grad_z;
} COL_HBAND_PLANE;

typedef struct _COL_LEAFNODE COL_LEAFNODE;
typedef struct _COL_LEAFEDGE COL_LEAFEDGE;
typedef struct _COL_NAVREGION COL_NAVREGION;

struct _COL_LEAFNODE {
	COL_NAV_REFERENCE field00;
	COL_LEAFNODE *left;
	COL_LEAFNODE *right;
	COL_HBAND_PLANE *plane;
	short key;
	u_short flags;
	short n_edges;
	short n_back_edges;
	COL_LEAFEDGE *edges;
	COL_LEAFEDGE *back_edges;
	COL_NAVREGION *owner;
};

#define COL_LEAF_HEAVY 0x0001

struct _COL_LEAFEDGE {
	COL_LEAFNODE *neighbour;
	short dist;
	u_int flags;
};

#define COL_EDGE_DISABLED 0x0002

struct _COL_NAVREGION {
	float min_x;
	float min_z;
	float max_x;
	float max_z;
	COL_LEAFNODE *poly_tree;
	int n_polys;
	float *dist_table;
	int n_pairs;
	COL_HBAND_PAIR *pairs;
	COL_NAV_REFERENCE field38;
};

typedef struct _COL_HEIGHTBAND {
	float min_y;
	int n_nodes;
	COL_NAVREGION *nodes;
} COL_HEIGHTBAND;

#define COL_NAV_POLY_CAPACITY 4

typedef struct _COL_NAVNODE {
	u_int n_subnodes;
	COL_LEAFEDGE **subnodes;
	int n_polys;
	int poly_ids[COL_NAV_POLY_CAPACITY];
	u_int visited_mask;
} COL_NAVNODE;


typedef struct _COL_POLY_INDEX {
	int					poly_id ;
	 	int					count ;
	 	COL_NAVNODE			**nodes ;
} COL_POLY_INDEX ;

typedef struct _COL_LEVEL_HDR {
	 	int					n_heightbands ;
	 	COL_HEIGHTBAND		*heightbands ;
	 	int					n_poly_index ;
	 	int					n_navnodes ;
	 	COL_POLY_INDEX		*poly_index ;
	 	COL_NAVNODE			*navnodes ;
} COL_LEVEL_HDR ;

typedef struct _COL_LEVEL_RESOURCE COL_LEVEL_RESOURCE;
COL_LEVEL_RESOURCE *COL_ImportLevel(const void *data, size_t size);
COL_LEVEL_RESOURCE *COL_GetLevelResource(u_int key);
COL_LEVEL_HDR *COL_LevelData(COL_LEVEL_RESOURCE *resource);
void COL_RetainLevel(COL_LEVEL_RESOURCE *resource);
void COL_ReleaseLevel(COL_LEVEL_RESOURCE *resource);
void COL_SetCurrentLevelResource(COL_LEVEL_RESOURCE *resource);
int COL_LoadLevelResource(const void *data, u_int id, int mode, u_int size,
    struct _FS_RESOURCE_OWNER *owner);

#define COL_LEVEL_FIXUP_RESID	0x23


#define COL_POLY_TYPE_MASK		0x000c0000
#define COL_POLY_TYPE_SHIFT		0x12
#define COL_POLY_TRIANGLE		0x00010000

typedef HZD_DYNPLANE COL_OCTPOLY ;

typedef HZD_PLANE COL_HAZNODE ;

#define COL_NODE_DISABLED		0x00000004

typedef HZD_TRAP_INST COL_MOVER ;

typedef struct _COL_SURFACE_HIT {
	FVECTOR		point ;
	COL_POLY	*polygon ;
	float		distance ;
	u_int		type ;
	COL_MOVER	*owner ;
	float		planeDistance ;
	float		contactDistance ;
	FVECTOR		push ;
	FVECTOR		edge ;
	FVECTOR		normal ;
} COL_SURFACE_HIT ;

typedef struct _COL_SURFACE_HIT_VIEW {
	COL_SURFACE_HIT const *hits ;
	int const *count ;
} COL_SURFACE_HIT_VIEW ;

#ifdef __cplusplus
extern "C" {
#endif
void COL_PublishSurfaceHits( COL_SURFACE_HIT_VIEW view, int mode ) ;
#ifdef __cplusplus
}
#endif

#define COL_MOVER_DISABLED		0x00008000
#define COL_MOVER_TYPE_MASK	0x00000007
#define COL_MOVER_TYPE_IDENTITY		1
#define COL_MOVER_TYPE_TRANSLATE	2
#define COL_MOVER_TYPE_MATRIX		4

#define COL_OCTNODE_EMPTY		0x08000000

#ifdef __cplusplus
extern "C" {
#endif
extern int COL_RayCheckFlag ;
extern COL_MOVER *COL_HitOwner ;
#ifdef __cplusplus
}
#endif
extern	void			*COL_HitOctreeScratch ;
extern	FVECTOR			COL_HitPlaneVec ;
extern	FVECTOR			*COL_HitResultOut ;
extern	float			COL_HitDistance ;
extern	COL_POLY		*COL_HitPoly ;
extern	FVECTOR			*COL_QueryLine ;

extern	void	COL_TestLineVsPolyList( COL_MOVER *owner, COL_HAZNODE *node, float *lineBBox, u_int mask, u_int layerMask ) ;
extern	void	COL_TestLineVsOctree( HZD_DEFAULT_NODE *root, u_int mask, float *lineBBox, u_int layerMask ) ;
extern	void	COL_TestLineVsGrid( FVECTOR *line, u_int mask, float *lineBBox, u_int layerMask ) ;
extern	COL_POLY	*COL_LineCheckImpl( FVECTOR *line, FVECTOR *hitResult, u_int mask, u_int layerMask ) ;
extern	COL_POLY	*COL_LineCheck( FVECTOR *line, FVECTOR *hitResult, u_int mask ) ;
extern	COL_POLY	*COL_LineCheckAlt( FVECTOR *line, FVECTOR *hitResult, u_int mask, u_int layerMask ) ;
extern	COL_POLY *COL_LineCheckPoly( FVECTOR *line, COL_POLY *poly, FVECTOR *hitResult, u_int mask ) ;
extern	void	COL_TestLineVsAttachedNode( COL_MOVER *owner, COL_HAZNODE *node, float *lineBBox, u_int mask, u_int layerMask ) ;


extern	COL_LEVEL_HDR	*COL_GetCurrentLevelBase( void ) ;
extern	void			COL_ClearCurrentLevelBase( void ) ;
extern	int				COL_LoadLevelData( const void *data, size_t size ) ;
extern	void			COL_InitLevelFixupCallback( void ) ;

extern	void	COL_MarkPolyVisited( int polyId ) ;
extern	void	COL_CheckNodeOverflow( void ) ;
extern	COL_LEAFNODE *COL_FindHeightLeaf( const float *pos ) ;

#define COL_DIST_UNVISITED	(-100.0f)

extern	int				COL_TriangularNumber( u_int n ) ;
extern	float			*COL_GetPairRowPtr( float *base, int row, int n ) ;
extern	int				COL_PairCount( int n ) ;
extern	float			COL_GetPolyPairValue( COL_LEAFNODE *polyA, COL_LEAFNODE *polyB ) ;
extern	COL_LEAFNODE	*COL_FindLeafNode( COL_LEAFNODE *node, short key ) ;
extern	COL_LEAFNODE	*COL_FindLeafNodeWrapper( COL_LEAFNODE *node, short key ) ;
extern	void			COL_BuildPolyDistanceTable( COL_LEAFNODE *node, float *table ) ;
extern	void			COL_RebuildNodeDistanceTable( COL_NAVREGION *node, float *table ) ;

typedef struct _COL_ROUTE_PLAN COL_ROUTE_PLAN;
COL_ROUTE_PLAN *COL_PrepareRoute(COL_NAVREGION *region);
void COL_RebuildPreparedRoute(COL_ROUTE_PLAN *plan, float *table);
void COL_FreeRoute(COL_ROUTE_PLAN *plan);

typedef struct _COL_OBJ COL_OBJ ;
typedef struct _COL_CANDIDATE COL_CANDIDATE ;
typedef struct _COL_HIT_HISTORY COL_HIT_HISTORY ;

#define COL_SHAPE_SPHERE			1
#define COL_SHAPE_CAPSULE_LOCAL		2
#define COL_SHAPE_SWEPT				3
#define COL_SHAPE_BOX				4
#define COL_SHAPE_CAPSULE_BONE		5
#define COL_SHAPE_SEGMENT			6

#define COL_LINK_INLIST			0x00004000
#define COL_LINK_HAS_EYEPOS			0x00000001

#define COL_FRAME_RESERVED1			0x00000001

#define COL_FRAME_DISABLED			0x00000008
#define COL_FRAME_HIT_LINKED		0x00000002
#define COL_FRAME_HPT_OVERRIDE		0x00001000

#define COL_FLAG_OWNED				0x00000008
#define COL_FLAG_SWEEP				0x00000100

#define COL_FLAG_JOINED_ONESIDE		0x00040000
#define COL_FLAG_WANT_CONTACT		0x00100000
#define COL_FLAG_SUPPRESS_OTHER		0x00200000
#define COL_FLAG_NO_EYES			0x00400000
#define COL_FLAG_RESERVED_800000	0x00800000
#define COL_FLAG_RESERVED_10000		0x00010000

#define COL_GROUPID_RESERVED_800	0x00000800

struct _COL_OBJ {
	u_long64	handle ;

	 	COL_OBJ		*list_next[ 2 ] ;
	 	u_long64	target_handle ;

	u_long64	saved_target_handle ;
	 	u_int		link_flags ;
	 	u_int		frame_flags ;
	 	u_char		category ;
	 	u_char		saved_category ;
	 	u_char		kind ;
	 	u_char		shape ;
	 	u_char		mode ;
	 	u_char		saved_mode ;
	 	u_char		priority ;
	 	u_int		flags ;
	u_int		attackAttributes ;
	u_int		ignoredAttackAttributes ;
	u_int		attackSubAttributes ;
	u_int		exclusionId ;
	u_int		exclusionGroup ;
	 	u_long64	self_handle ;
	 	COL_OBJ		*best_match ;
	 	FMATRIX		xform ;

	FMATRIX		traceMatrix ;

	 	FVECTOR		world_pos ;
	float		damage ;

	 	float		hit_priority_time ;
	 	float		hit_duration ;
	 	u_int		hit_count ;
	 	FVECTOR		prev_pos ;

	 	float		radius ;
	 	FVECTOR		capsule_p0 ;
	 	FVECTOR		capsule_p1 ;
	 	u_int		group_id ;
	 	u_int		sub_id ;
	 	u_int		variant_id ;
	 	u_int		extra_id ;
	 	FVECTOR		sweep_dir ;

	FVECTOR		hitDirection ;

	 	FVECTOR		contact_point ;
	u_long64	ownerHandle ;
	 	u_long64	candidate_owner_handle ;
	u_long64	damageTag ;
	u_long64	effectTag ;
	COL_ZONE_OBJ	*shape_extra ;
	 	COL_HIT_HISTORY	*hit_history ;
		struct _MGS00_DAMAGE_STATE *damageState ;
	 	u_long64	hit_target ;
	 	u_long64	hit_source ;
	 	void		( *callback )( COL_OBJ *self, COL_OBJ *other ) ;
} ;

extern	COL_OBJ	COL_ObjectListSentinel[ 8 ] ;
extern	COL_OBJ	*COL_ObjectListHead[ 8 ] ;
extern	u_int	COL_FrameParity ;
extern	u_long64	COL_ObjectSerial ;
extern	u_int	COL_HitFrameParity ;



/* The collision query grid (col_grid.c / col_query.c) is not ported yet.
   On PS2 its storage was the lighting system's: COL_Grid, COL_FrameBuffer and
   COL_FrameListIndex were aliases - a #define on MSVC, an __asm__ symbol
   rename elsewhere - for DG_FixedLights, DG_TLights and DG_LightClock, whose
   live windows never overlapped within a frame on a machine with 32MB.  The
   aliases and the COL_ typedefs over the LIT_ types went with them: nothing in
   this tree referred to any of them, and leaving them here meant that whoever
   ports the grid and writes COL_Grid would silently have been writing the
   light table that every frame's light pass reads - wrong lighting, no crash,
   nothing to grep for.  When the grid lands, give it its own arrays. */

struct _COL_CANDIDATE {
	u_char		reserved00[ 0x50 ] ;
	 	COL_OBJ		object ;
	 	FVECTOR		facing ;
	 	COL_CANDIDATE	*next[ 2 ] ;
} ;

typedef char COL_CANDIDATE_object_check[ __builtin_offsetof( COL_CANDIDATE, object ) == 0x50 ? 1 : -1 ] ;
typedef char COL_CANDIDATE_facing_check[ __builtin_offsetof( COL_CANDIDATE, facing ) == 0x220 ? 1 : -1 ] ;
typedef char COL_CANDIDATE_next_check[ __builtin_offsetof( COL_CANDIDATE, next ) == 0x230 ? 1 : -1 ] ;


typedef struct _COL_ZONE_RESULT {
	int	octant ;
	int	row ;
	int	classification ;
} COL_ZONE_RESULT ;

typedef char COL_ZONE_RESULT_size_check[ sizeof( COL_ZONE_RESULT ) == 12 ? 1 : -1 ] ;

typedef struct _COL_ZONE_CELL {
	u_int	occupancyCount ;
	u_int	flags ;
} COL_ZONE_CELL ;

typedef struct _COL_ZONE_SIDE {
	FVECTOR		directions[ 8 ] ;
	FVECTOR		sectorDirections[ 8 ] ;
	FVECTOR		points[ 3 ][ 8 ] ;
	COL_ZONE_CELL	cells[ 2 ][ 3 ][ 8 ] ;
} COL_ZONE_SIDE ;

struct _COL_ZONE_OBJ {
	FMATRIX		root ;
	int			reserved40 ;
	u_int		flags ;
	COL_ZONE_SIDE	side[ 2 ] ;
	float			radius[ 3 ] ;
	float			pointRadius[ 3 ] ;
} ;

void COL_ZoneInit( COL_ZONE_OBJ *zone ) ;
void COL_ZoneClearFrame( COL_ZONE_OBJ *zone, int parity ) ;
void COL_ZoneClearPreviousFrame( COL_ZONE_OBJ *zone ) ;
void COL_ZoneIncrementCell( COL_ZONE_OBJ *zone, COL_ZONE_RESULT const *cell, int side ) ;
void COL_ZoneConfigure( float t, COL_ZONE_OBJ *zone, FMATRIX const *matrix,
	int reserved40, float const *radius ) ;
void COL_ZoneSetRadius( float t, COL_ZONE_OBJ *zone, float const *radius ) ;
void COL_ZoneUpdate( float t, COL_ZONE_OBJ *zone, FMATRIX const *matrix, float const *radius ) ;


typedef struct _COL_HIT_PAYLOAD {
	FVECTOR point ;
	FVECTOR source ;
	COL_OBJ *collision ;
	u_int sourceFlags ;
	u_int hitFlags ;
} COL_HIT_PAYLOAD ;

typedef struct _COL_HITENTRY {
	u_long64	id ;
	 	u_int	operation ;
	 	float	distance ;
	struct _FX_OBJTAG *target ;
	COL_HIT_PAYLOAD payload ;
} COL_HITENTRY ;

#define COL_HITBUF_SLOTS	4

extern	COL_HITENTRY	COL_HitBuffer[ COL_HITBUF_SLOTS ] ;
extern	u_int			COL_HitBufferCount ;
extern	u_int			COL_HitBufferReserved ;

extern	void	COL_InvokeLayerCallback( COL_OBJ *objA, COL_OBJ *objB ) ;
extern	void	COL_ResetCandidateList( void ) ;
extern	void	COL_SwapCandidateBuffer( void ) ;
extern	void	COL_SetMode( COL_CANDIDATE *obj ) ;
extern	void	COL_SetModeAndDetach( COL_CANDIDATE *obj, u_long flags ) ;
extern	void	COL_SetQueryMode( u_int mode ) ;
extern	COL_CANDIDATE *COL_NextCandidate( COL_OBJ *owner ) ;
extern	COL_CANDIDATE *COL_FindNearestCandidate( FVECTOR *pos, COL_OBJ *owner, float *distOut, u_int mode ) ;
extern	COL_CANDIDATE *COL_FindNearestCandidateInCone( FVECTOR *pos, COL_OBJ *owner, float *distOut, u_int mode ) ;
extern	void	COL_SetSelfCollisionState( int enable, long sentinel ) ;
extern	void	COL_EnableSelfCollision( void ) ;
extern	void	COL_DisableSelfCollision( void ) ;

extern	int		COL_LookupZoneId( COL_ZONE_OBJ const *obj, u_long row, u_long col ) ;
extern	int		COL_LookupCornerZoneId( COL_ZONE_OBJ const *obj, u_long row, u_long side, u_long col ) ;
extern	int		COL_LookupInnerZoneId( COL_ZONE_OBJ const *obj, u_long row, u_long col ) ;
extern	int		COL_ClassifyZone( float maxDist, COL_ZONE_OBJ const *obj, FVECTOR const *point,
	COL_ZONE_RESULT *result, u_long side ) ;
extern	int		COL_ValidateZoneId( COL_ZONE_OBJ const *obj, int zoneId ) ;
extern	int		COL_ZoneResolveDirection( COL_ZONE_OBJ const *obj, FMATRIX const *matrix, FVECTOR *out,
	COL_ZONE_RESULT *zone, u_long side, int targetZone, float nearDistSq, float directScale,
						float resultScale, float maxDist ) ;

extern	void	COL_ResetHitBuffer( void ) ;
extern	void	COL_ResolveNearestHit( void ) ;
extern	int		COL_QueueHitCandidate( u_long64 id, u_int operation,
	struct _FX_OBJTAG *target, COL_HIT_PAYLOAD const *payload, float distance ) ;
extern	void	COL_ClearPendingFlag( void ) ;

extern	int		COL_TestShapePair( COL_OBJ *shapeA, COL_OBJ *shapeB ) ;
extern	int		COL_SegmentIntersectsAABB( float *p1, float *p2, float *boxCenter, float *boxHalfExtent ) ;
extern	int		COL_TestBoxBoxSAT( FMATRIX *basisA, float *halfExtentA, FMATRIX *basisB, float *halfExtentB ) ;

extern	int		COL_BoxEdgeIndex[ 24 ] ;

extern	int		COL_TestSphereSphere( COL_OBJ *sphereA, COL_OBJ *sphereB ) ;
extern	int		COL_TestSphereSegment( COL_OBJ *sphere, COL_OBJ *other, FVECTOR *segP1, FVECTOR *segP2 ) ;
extern	int		COL_TestSphereBox( COL_OBJ *sphere, COL_OBJ *box ) ;
extern	int		COL_TestSegmentBox( COL_OBJ *other, COL_OBJ *box, FVECTOR *segP1, FVECTOR *segP2 ) ;

extern	int		COL_TestBoxBox( COL_OBJ *boxA, COL_OBJ *boxB ) ;
extern	int		COL_TestCapsuleSphere( COL_OBJ *capsule, COL_OBJ *sphere ) ;
extern	int		COL_TestCapsuleSegment( COL_OBJ *capsule, COL_OBJ *other, FVECTOR *segP1, FVECTOR *segP2, FVECTOR *point ) ;
extern	int		COL_TestCapsuleCapsule( COL_OBJ *capsuleA, COL_OBJ *capsuleB ) ;
extern	int		COL_TestSegmentSphere( COL_OBJ *segmentShape, COL_OBJ *sphere ) ;
extern	int		COL_TestSegmentSegment( COL_OBJ *shapeA, COL_OBJ *other, FVECTOR *segP1, FVECTOR *segP2, FVECTOR *point ) ;
extern	int		COL_TestHitOriented( COL_OBJ *actorA, COL_OBJ *actorB ) ;
extern	int		COL_TestHitSegments( COL_OBJ *actorA, COL_OBJ *actorB ) ;

extern	void	COL_ContactPointSphereSeg( float rA, float rB, float sumR, FVECTOR *out, FVECTOR *point, FVECTOR *segA, FVECTOR *segB, long flag ) ;
extern	void	COL_ContactPointSegSeg( float rA, float rB, float sumR, FVECTOR *out, FVECTOR *segA0, FVECTOR *segA1, FVECTOR *segB0, FVECTOR *segB1, long flag ) ;
extern	void	COL_ResolveShapePair( float sumR, COL_OBJ *actorA, FVECTOR *outNormal, COL_OBJ *actorB, long flag ) ;

extern	void	COL_ClosestPtSegmentSegment( float epsilon, FVECTOR *p1, FVECTOR *q1, FVECTOR *p2, FVECTOR *q2, long clampMode, FVECTOR *outC1, FVECTOR *outC2, FVECTOR *outMid, FVECTOR *outNormal ) ;
extern	void	COL_ClosestPtPointSegment( float threshSq, FVECTOR *segStart, FVECTOR *axis, FVECTOR *queryPoint, long noClamp, FVECTOR *outPoint, float *outT ) ;
extern	void	COL_NearestPointOnSegment( FVECTOR *p1, FVECTOR *p2, FVECTOR *p3, FVECTOR *outPoint ) ;
extern	void	COL_ClosestPtSegmentSegmentParallel( float epsilon, FVECTOR *p1, FVECTOR *q1, FVECTOR *axis1, FVECTOR *p2, FVECTOR *q2, FVECTOR *axis2, long clampMode, FVECTOR *outC1, FVECTOR *outC2 ) ;
extern	void	COL_ClampSegmentSegmentParams( float epsilon, float s, float t, FVECTOR *p1, FVECTOR *axis1, FVECTOR *p2, FVECTOR *axis2, FVECTOR *outC1, FVECTOR *outC2 ) ;

extern	void	COL_SetParams( float damageAmount, COL_OBJ *obj, u_long64 targetHandle, u_long64 selfHandle, u_char category, u_char kind, u_char mode, u_char shape, u_int groupId, u_int flags, u_int attackAttributes, u_char subId, u_char variantId, u_char priority, u_int exclusionId, u_int exclusionGroup, u_int extraId ) ;
void COL_ConstructObject( COL_OBJ *obj ) ;
COL_OBJ *COL_ResolveHandle( u_long64 handle ) ;
int COL_IsObjectValid( COL_OBJ const *object ) ;
int COL_IsHandleValid( u_long64 handle ) ;
extern	void	COL_DestroyObject( COL_OBJ *obj, u_long flags ) ;
extern	void	COL_ResetLists( void ) ;
extern	void	COL_LinkObject( COL_OBJ *obj, u_int listSel ) ;
extern	void	COL_UnlinkObject( COL_OBJ *obj ) ;
extern	COL_OBJ	*COL_ListNext( int listId, int dir ) ;
extern	void	COL_ListReset( u_int listId ) ;
extern	void	COL_ListResetSlot( u_int listId, int dir ) ;
extern	void	COL_InitObject( COL_OBJ *obj ) ;
extern	void	COL_Init( void ) ;
extern	u_int	COL_ClampCategory( u_char val ) ;
extern	void	COL_CreateObjectA( float damageAmount, COL_OBJ *obj, FMATRIX const *xformSrc, u_long64 targetHandle, u_long64 selfHandle, u_char kind, u_char mode, u_char shape, u_int groupId, u_int flags, u_char subId, u_char variantId, void ( *hitCallback )( COL_OBJ *self, COL_OBJ *other ), u_char priority, u_int exclusionId, u_int exclusionGroup, u_int extraId ) ;
extern	void	COL_CreateAndAttach( float duration, COL_OBJ *obj, FMATRIX const *xformSrc, u_long64 targetHandle, u_long64 selfHandle, u_char mode, u_char shape, u_int groupId, u_int flags, u_char subId, u_char variantId, u_int hitCount, void ( *hitCallback )( COL_OBJ *self, COL_OBJ *other ), u_char priority, u_int exclusionId, u_int exclusionGroup ) ;

extern	u_long64 COL_NextSerial( void ) ;

extern	void	COL_CreateObjectB( float duration, COL_OBJ *obj, FMATRIX const *xformSrc, u_long64 targetHandle, u_long64 selfHandle, u_char kind, u_char mode, u_char shape, u_int groupId, u_int flags, u_char subId, u_char variantId, u_int hitCount, void ( *hitCallback )( COL_OBJ *self, COL_OBJ *other ), u_char priority, u_int exclusionId, u_int exclusionGroup, u_int extraId ) ;
extern	void	COL_SetTransform( COL_OBJ *obj, FMATRIX const *xformSrc ) ;
void COL_SetOwner( COL_OBJ *obj, u_long64 ownerHandle ) ;
extern	void	COL_ClearOwner( COL_OBJ *obj ) ;
extern	void	COL_SetShape( COL_OBJ *obj, u_char shape ) ;
extern	void	COL_Update( void ) ;
extern	void	COL_ResetAll( int mode, long magic ) ;
extern	void	COL_InitAll( void ) ;
extern	void	COL_ShutdownAll( void ) ;
extern	void	COL_InitPool( void ) ;
extern	void	COL_UpdateEntry( void ) ;
extern	void	COL_ResetPool( int mode, long magic ) ;


extern void COL_NativeTraceUpdateEntry( void ) ;
extern void COL_NativeTracePair( char const *event, COL_OBJ const *self,
	COL_OBJ const *other, int listA, int listB, int result ) ;
extern void COL_NativeTraceCallback( char const *callback,
	COL_OBJ const *self, COL_OBJ const *other ) ;
extern void COL_NativeTraceCallbackResult( char const *callback,
	COL_OBJ const *self, COL_OBJ const *other ) ;
extern void COL_NativeTraceObject( char const *event, COL_OBJ const *obj ) ;

extern	void	COL_SetSphereRadius( float radius, COL_OBJ *actor ) ;
extern	void	COL_SetBoxExtents( float x, float y, float z, COL_OBJ *actor ) ;
extern	void	COL_SetCapsuleDimensions( float halfHeight, float radius, COL_OBJ *actor ) ;
extern	int		COL_SetOneShotFlag( COL_OBJ *actor ) ;
extern	u_long64 COL_ExchangeHitTarget( COL_OBJ *actor, u_long64 newHandle ) ;
extern	void	COL_EnablePool( void ) ;
extern	void	COL_DisablePool( void ) ;
extern	void	COL_SetPositionSwept( COL_OBJ *actor, FVECTOR const *prevOverride, FVECTOR const *newPos ) ;
extern	void	COL_SetCapsuleShape( float radius, COL_OBJ *actor, FVECTOR const *farPt, FVECTOR const *nearPt ) ;
extern	float	COL_ClosestPointOnShape( COL_OBJ *shapeActor, FVECTOR *queryPoint, long sqFlag, FVECTOR *outPoint, FVECTOR *outDir ) ;
extern	float	COL_GetShapeRadius( COL_OBJ *actor ) ;
extern	void	COL_GetCapsuleTopWorld( COL_OBJ *actor, FVECTOR *outPoint ) ;
extern	void	COL_GetCapsuleBottomWorld( COL_OBJ *actor, FVECTOR *outPoint ) ;
extern	int		COL_ZoneAllocate( COL_OBJ *actor ) ;
extern	void	COL_SetFlags( COL_OBJ *actor, u_int flags ) ;
extern	void	COL_SetHitPriority( float duration, COL_OBJ *actor, u_int hitCount ) ;
extern	void	COL_ClearHitLinks( COL_OBJ *actor ) ;
extern	struct _CAM_ATTACH_CLIENT *COL_ReleaseHitTarget( COL_OBJ *actor ) ;

extern	struct _CAM_ATTACH_TARGET *COL_ReleaseHitSource( COL_OBJ *actor ) ;

#define COL_HIT_HISTORY_MAX	8

extern	u_long64	COL_ExchangeHitSource( COL_OBJ *actor, u_long64 newHandle ) ;
extern	int			COL_TryLinkHitTargets( COL_OBJ *actorA, COL_OBJ *actorB ) ;
extern	void		COL_AllocHitHistory( COL_OBJ *actor ) ;
extern	void		COL_AdvanceHitHistory( COL_OBJ *actor ) ;
extern	int			COL_GetCurrentHitCount( COL_OBJ const *actor ) ;
extern	COL_OBJ		*COL_GetHitHistoryEntry( COL_OBJ *actor, int index ) ;

extern	int	COL_AddHitHistoryEntry( COL_OBJ *actor, u_long64 handle ) ;

#endif
