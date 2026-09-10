#ifndef __LIBGV_H__
#define __LIBGV_H__

#include "../../include/mgs_type.h"

typedef struct _COL_OBJ COL_OBJ ;
typedef struct _CAM_ATTACH_CLIENT CAM_ATTACH_CLIENT ;

#define GV_SET_PRFC_CLOCK()
#define GV_GET_PRFC_CLOCK()	0

#define STR_STRCODE_BITS	24
#define STR_STRCODE_MASK	( ( 1 << STR_STRCODE_BITS ) - 1 )

typedef struct _STR_EXT_TYPE {
	char const	*ext ;
	int			type_code ;
} STR_EXT_TYPE ;

extern STR_EXT_TYPE	STR_ExtTypeTable[] ;

#define MEM_NUM_HEAPS		4
#define MEM_BLOCK_HDR_SIZE	( ( u_int )sizeof( MEM_BLOCK ) )

#define MEM_BLOCK_FREE			0
#define MEM_BLOCK_USED			1
#define MEM_BLOCK_PENDING_FREE	2
#define MEM_BLOCK_LOCKED		3

typedef struct _MEM_BLOCK {
	struct _MEM_BLOCK	*addr_prev ;
	struct _MEM_BLOCK	*addr_next ;
	struct _MEM_BLOCK	*free_prev ;
	struct _MEM_BLOCK	*free_next ;
	u_int				size ;
	int					reserved14[ 2 ] ;
	short				heap_id ;
	u_char				state ;
	u_char				align_shift ;
} MEM_BLOCK ;

/* An in-memory header, never a stored format, so it may widen with the
   pointer. What must hold is that it keeps payloads 16-byte aligned and that
   align_shift stays its last byte: get_block() reads it back as data[ -1 ]. */
typedef char mem_block_layout_check[
	sizeof( MEM_BLOCK ) % 16 == 0 &&
	offsetof( MEM_BLOCK, size ) == 4 * sizeof( void * ) &&
	offsetof( MEM_BLOCK, state ) == sizeof( MEM_BLOCK ) - 2 &&
	offsetof( MEM_BLOCK, align_shift ) == sizeof( MEM_BLOCK ) - 1 ? 1 : -1 ] ;

typedef struct _MEM_HEAP {
	MEM_BLOCK	*block ;
	MEM_BLOCK	*block_alt ;
	u_int		total_size ;
	u_int		free_size ;
	MEM_BLOCK	*pending_free ;
} MEM_HEAP ;

extern MEM_BLOCK	MEM_BlockPool[ 16 ] ;
extern MEM_HEAP		MEM_ActiveHeap[ MEM_NUM_HEAPS ] ;
extern MEM_HEAP		MEM_ShadowHeap[ MEM_NUM_HEAPS ] ;
extern u_char		MEM_PendingFreeMask ;
extern u_char		MEM_PendingGrowMask ;
extern u_int		MEM_AllocFlags ;
extern float		MEM_DebugTag ;
extern float		MEM_DebugInfo ;

typedef struct _MEM_POOL_TAG {
	struct _MEM_POOL_TAG	*next ;
	int						size ;
} MEM_POOL_TAG ;

typedef struct _MEM_POOL {
	char const		*name ;
	void			*top ;
	void			*bottom ;
	MEM_POOL_TAG	*scan ;
	u_int			unit ;
	MEM_POOL_TAG	freeList ;
} MEM_POOL ;

#define ACT_NUM_KINDS		9

#define ACT_NODE_FLAG_KILLTAG	0x0100
#define ACT_NODE_STATIC			0x0200
#define ACT_NODE_AUTOKILL		0x0400
#define ACT_NODE_KILL_PENDING	0x0800
#define ACT_NODE_HAS_PARENT		0x1000
#define ACT_NODE_HAS_CHILDREN	0x2000

#define ACT_KILLMASK_AUTO	0x02
#define ACT_KILLMASK_TAG	0x04

#define ACT_RELEASE_FREEMEM	0x01
/* Retire the node and unlock its block, but leave the memory to its owner:
   the pool sentinels are static storage and must not be handed to MEM_Free. */
#define ACT_RELEASE_KEEPMEM	0x02
#define ACT_CREATE_F_KILLTAG	0x01
#define ACT_PAUSE_GAME		0x01

typedef void ( *ACT_METHOD_CALLBACK )( void *object ) ;
typedef void ( *ACT_DESTROY_CALLBACK )( void *object, u_long flags ) ;

typedef union _ACT_SIGNAL_VALUE {
	int number ;
	void *data ;
} ACT_SIGNAL_VALUE ;

typedef long ( *ACT_SIGNAL_CALLBACK )( void *object, int signal,
	ACT_SIGNAL_VALUE value ) ;

static inline ACT_SIGNAL_VALUE ACT_SignalNumber( int number )
{
	ACT_SIGNAL_VALUE value = { 0 } ;
	value.number = number ;
	return value ;
}

static inline ACT_SIGNAL_VALUE ACT_SignalData( void *data )
{
	ACT_SIGNAL_VALUE value ;
	value.data = data ;
	return value ;
}

typedef struct _ACT_VTABLE {
	ACT_DESTROY_CALLBACK	destroy ;
	ACT_METHOD_CALLBACK	update ;
} ACT_VTABLE ;

typedef struct _ACT_NODE {
	u_long			handle ;
	u_int			reserved08 ;
	struct _ACT_NODE	*listPrev ;
	struct _ACT_NODE	*listNext ;
	u_char			kind ;
	u_char			priority ;
	u_short			flags ;
	struct _ACT_NODE	*parent ;
	struct _ACT_NODE	*childHead ;
	struct _ACT_NODE	*childNext ;
	ACT_SIGNAL_CALLBACK	sigfunc ;
	u_int			killMask ;
	u_int			reserved2c ;
	ACT_VTABLE const		*vtable ;
	u_int			reserved34[ 3 ] ;
} ACT_NODE ;


typedef struct _ACT_BUCKET {
	ACT_NODE	active ;
	ACT_NODE	pending ;
	u_char		pauseMask ;
	u_char		autoKillMask ;
	u_char		reservedPad[ 0xe ] ;
} ACT_BUCKET ;

extern ACT_BUCKET	ACT_BucketTable[ ACT_NUM_KINDS ] ;
extern ACT_NODE		ACT_FreeListSentinel ;
extern u_char		ACT_PendingKillMask ;
extern u_char		ACT_PauseMask ;
extern u_char		ACT_NextPauseMask ;
extern u_int		ACT_FrameCount ;
extern u_int		ACT_CreateModeFlags ;
extern ACT_NODE		*ACT_UpdateCursor ;
extern ACT_NODE		*ACT_UpdateCursorNext ;
extern u_int		ACT_KillSweepActive ;

#define ACT_MAX_MESSAGES		128
#define ACT_MAX_MESSAGE_PARAM	512
#define ACT_SCRIPT_MESSAGE_ARGS	16
#define ACT_MSG_KILL_ID			0xFFFFFF
#define ACT_MSG_FLAG_RECEIVED	0x01
#define ACT_MSG_FLAG_KILL		0x80

typedef struct _ACT_MSG {
	int		address ;
	short	length ;
	u_short	flag ;
	int		*message ;
	int		message_len ;
} ACT_MSG ;

#define ACT_CAT_KIND_0			0
#define ACT_CAT_KIND_2			2
#define ACT_CAT_KIND_3			3
#define ACT_CAT_KIND_6			6
#define ACT_CAT_ACTIVE_FLAG		0x1000000
#define ACT_AI_STATE_KIND0_MASK		0x700
#define ACT_AI_STATE_KIND0OR2_MASK	0x40700
#define ACT_FIND_CATEGORY_NONE	8

void ACT_ResetSearchState( void ) ;

typedef struct _ACT_CLASS_DESC {
	u_char		reserved00[ 0x10 ] ;
	u_long64	hierarchyMask ;
} ACT_CLASS_DESC ;


extern ACT_VTABLE const	STG_LoadManagerVtable ;
extern ACT_VTABLE const	STG_LoadRequestVtable ;
extern ACT_VTABLE const	SD_StreamVtable ;
extern ACT_VTABLE const	SD_VoiceLinkVtable ;
extern ACT_VTABLE const	SD_BgmPlayTaskVtable ;
extern ACT_VTABLE const	COL_UpdateVtable ;
extern ACT_VTABLE const	FX_PoolsVtable ;
extern ACT_VTABLE const	SD_PcmDriverVtable ;
extern ACT_VTABLE const	ACT_NullVTable ;

extern ACT_NODE	ACT_TimerActor ;
extern ACT_NODE	ACT_SyncFrameTask ;
extern ACT_NODE	ACT_UpdateHookTask ;
extern u_int		ACT_TimerFrameCount ;

extern ACT_VTABLE const	ACT_SyncFrameVtable ;
extern ACT_VTABLE const	ACT_UpdateHookVtable ;
extern ACT_VTABLE const	ACT_TimerVtable ;

enum {
	PAD_RESET_CHECK_MODE = 0,
	PAD_RESET_CHECK_LOCKED,
	PAD_RESET_LOCK_MODE,
	PAD_RESET_WAIT_LOCK,
	PAD_RESET_SET_ACT_ALIGN,
	PAD_RESET_WAIT_ALIGN,
	PAD_RESET_WAIT_PRESSMODE,
	PAD_RESET_CONNECTED,
	PAD_RESET_DISCONNECTING,
} ;

#define PAD_CFGFLAG_1			0x01
#define PAD_CFGFLAG_2			0x02
#define PAD_CFGFLAG_4			0x04
#define PAD_CFGFLAG_8			0x08
#define PAD_CFGFLAG_DEMO		0x10

typedef struct _GV_PAD {
	u_char	sceBuf[ 0x100 ] ;

	u_char	rightDx ;
	u_char	rightDy ;
	u_char	leftDx ;
	u_char	leftDy ;
	u_char	rightDx2 ;

	u_char	rightDy2 ;
	u_char	leftDx2 ;
	u_char	leftDy2 ;

	u_char	pressure[ 12 ] ;

	u_short	digitalStatus ;
	u_short	digitalStatusPrev ;
	u_short	digitalStatusAlt ;
	u_short	digitalPress ;
	u_short	digitalRelease ;

	u_short	status ;

	u_short	statusPrev ;
	u_short	statusAlt ;
	u_short	press ;
	u_short	release ;

	u_char	state ;
	u_char	id ;
	u_char	actParam[ 6 ] ;
	u_int	vibMotor ;
	u_int	vibTime ;
	u_int	vibMotorPrev ;
	u_int	vibTimePrev ;

	u_int	configFlags ;
	u_int	neutralMask ;
	u_int	overrideMask ;

	u_char	needsReset ;

	u_char	reserved14d[ 0x180 - 0x14d ] ;

} GV_PAD ;

typedef char GV_PAD_size_check[ sizeof( GV_PAD ) == 0x180 ? 1 : -1 ] ;
typedef char GV_PAD_config_check[ offsetof( GV_PAD, configFlags ) == 0x140 ? 1 : -1 ] ;

enum {
	GV_PAD_1 = 0,
	GV_PAD_1_DIRECT,
	GV_PAD_2,
	GV_PAD_2_DIRECT,
	GV_PAD_MAX
} ;

extern GV_PAD	GV_PadData[ GV_PAD_MAX ] ;

typedef struct _PAD_RAWBUF {
	u_char	flag ;
	u_char	id ;
	u_short	button ;

	u_char	analog[ 4 ] ;
	u_char	pressure[ 12 ] ;
	u_char	reserved14[ 12 ] ;
} PAD_RAWBUF ;

typedef char PAD_RAWBUF_size_check[ sizeof( PAD_RAWBUF ) == 0x20 ? 1 : -1 ] ;

#define GMD_BUSY	0x80000

typedef struct _GMD_READ_STATUS {
	int			pos ;
	void		*buffer ;
	volatile int	read_size ;
	int			intr_size ;
	int			total_size ;
} GMD_READ_STATUS ;

typedef void ( *GMD_READ_CALLBACK )( GMD_READ_STATUS *read ) ;

typedef struct _GMD_CDBIOS_STATUS {
	volatile u_int	status ;
	int			executing_command ;
	int			last_error ;
	int			seek_position ;
	GMD_READ_STATUS	read ;
} GMD_CDBIOS_STATUS ;

typedef struct _GMD_STATE {
	GMD_CDBIOS_STATUS	common ;
	GMD_READ_CALLBACK	callback ;
} GMD_STATE ;

extern GMD_STATE	*GMD_StatePtr ;

struct _JSIFMAN_SOUND_STATUS ;

typedef struct _GMD_INIT_REQ {
	u_int	readyWords[ 2 ] ;
	u_int	reserved08[ 2 ] ;
	struct _JSIFMAN_SOUND_STATUS *statusBuffer ;
	u_int	statusSize ;
	u_int	reserved18[ 2 ] ;
	struct _JSIFMAN_SOUND_STATUS *status ;
} GMD_INIT_REQ ;

typedef struct _JSIFMAN_COMMAND_REQ {
	u_int	stateWords[ 2 ] ;
	u_int	reserved08[ 2 ] ;
	u_int	command ;
	void	*destination ;
	u_int	argument ;
	u_int	port ;
	struct _JSIFMAN_SOUND_STATUS *status ;
} JSIFMAN_COMMAND_REQ ;

typedef union _GMD_INIT_REQ_STORAGE {
	GMD_INIT_REQ	request ;
	JSIFMAN_COMMAND_REQ command ;
	/* volatile on the field, not on the pointers that reach it: jsifman.c used
	   to declare a local volatile u_long64 * for each access, which left every
	   other access path unqualified and gave the compiler no reason to treat
	   the two as the same storage. */
	volatile u_long64	ready ;
} GMD_INIT_REQ_STORAGE ;

/* The union's first eight bytes stay the ready/state words the sound code
   reads back through .ready, which is what the alignment check below is for.
   The rest is in-process state now, not an IOP packet, and may widen. */
#if defined( _MSC_VER )
typedef char GMD_INIT_REQ_STORAGE_alignment_check[
	__alignof( GMD_INIT_REQ_STORAGE ) == 8 ? 1 : -1 ] ;
#else
typedef char GMD_INIT_REQ_STORAGE_alignment_check[
	__alignof__( GMD_INIT_REQ_STORAGE ) == 8 ? 1 : -1 ] ;
#endif

extern GMD_INIT_REQ_STORAGE	GMD_InitReq ;

#define DECI2_CH_TTY_INIT		1
#define DECI2_CH_2				2
#define DECI2_CH_TTY_PUTS_A		3
#define DECI2_CH_TTY_PUTS_B		4
#define DECI2_CH_TTY_CMD_A		-5
#define DECI2_CH_TTY_CMD_B		-6
#define DECI2_CH_7				-7
#define DECI2_CH_8				-8
#define DECI2_CH_9				-9
#define DECI2_CH_KPRINTF		0x10

u_int	STR_Strcode( u_char const *name ) ;
u_int	STR_StrcodeExt( char const *name ) ;
u_int	STR_GetExtType( u_int code ) ;
MEM_HEAP	*MEM_GetHeap( u_int heapId ) ;

void	GV_LenVec3( SVECTOR *vec1, SVECTOR *vec2, int len1, int len2 ) ;
int		GV_DiffDirU( int from, int to ) ;
int		GV_DiffDirS( int from, int to ) ;
int		GV_DiffDirAbs( int from, int to ) ;

int		MEM_AllocBitmapSlot( u_char *bitmap, int bitCount, int baseIndex ) ;
void	MEM_FreeBitmapSlot( u_char *bitmap, int index ) ;
void	MEM_LockBlock( void *ptr ) ;
void	MEM_UnlockBlock( void *ptr ) ;
void	MEM_RequestFreeFlush( u_int heapId ) ;
u_int	MEM_GetTotalMemorySize( u_int heapId ) ;
int		GV_GetFreeMemorySize( int heapId ) ;
void	MEM_EnableHeap1Override( void ) ;
void	MEM_DisableHeap1Override( void ) ;
u_int	MEM_GetPacketMode( void ) ;
void	MEM_EnablePacketMode( void ) ;
void	MEM_DisablePacketMode( void ) ;
void	MEM_EndPacketMode( void ) ;
void	MEM_SetDebugTag( float value ) ;
void	MEM_SetDebugInfo( float value ) ;
float	MEM_GetDebugTag( void ) ;
float	MEM_GetDebugInfo( void ) ;
int		MEM_IsPoolEmpty( MEM_HEAP *heap ) ;
void	MEM_InitPools( void ) ;
void	MEM_SetPoolRegion( u_int heapId, void *baseAddr, u_int size ) ;
void	MEM_GrowPool( u_int heapId ) ;

void	*MEM_Alloc( u_int size, u_int heapId, u_int align ) ;
void	MEM_Free( void *ptr ) ;
void	MEM_FlushPendingFrees( u_int heapMask ) ;
void	MEM_MergeFreeBlock( MEM_BLOCK *block ) ;
void	MEM_Update( void ) ;
u_int	MEM_GetLargestFreeSize( u_int heapId ) ;
void	MEM_ShrinkBlock( void *ptr, u_int newSize ) ;

void	MEM_MlInit( MEM_POOL *pool, char const *name, void *start, void *end, u_int unit ) ;
void	*MEM_MlMalloc( MEM_POOL *pool, int size ) ;
void	MEM_MlFree( MEM_POOL *pool, void *block, int size ) ;

void	ACT_PoolInit( void ) ;
u_long	ACT_CreateNode( void *node, u_char kind, u_char priority, long staticFlag ) ;
void	ACT_CreateNodeHook( void ) ;
void	ACT_InitNodeBase( ACT_NODE *node ) ;
void	ACT_ListInsertTail( ACT_NODE *listHead, ACT_NODE *node ) ;
void	ACT_ListInsertSorted( ACT_NODE *node ) ;
void	ACT_DestroyNode( ACT_NODE *node ) ;
int		ACT_ValidateNode( ACT_NODE *node ) ;
void	ACT_ReleaseNode( ACT_NODE *node, u_long flags ) ;
void	ACT_ListPoolInit( void ) ;
void	ACT_ListPoolShutdown( void ) ;
void	ACT_Unlink( ACT_NODE *node ) ;

void	ACT_NullCallback( void ) ;
void	ACT_UpdateAll( void ) ;
void	ACT_KillFlaggedActors( u_char flagMask ) ;
void	ACT_KillActorsByMask( u_char mask ) ;
void	ACT_InitAuxList( void ) ;
void	ACT_ClearAllLists( void ) ;
void	ACT_UpdateBuckets( void ) ;
void	ACT_DestroyList( void ) ;

void	ACT_DetachFromParent( ACT_NODE *node ) ;
void	ACT_ChildHookA( void ) ;
void	ACT_DestroyChildren( ACT_NODE *node ) ;
int		ACT_IsChildNode( ACT_NODE *parent, ACT_NODE *child ) ;
void	ACT_ChildHookB( void ) ;
void	ACT_DestroyActor( u_long handle ) ;
u_int	ACT_IsHandleValid( u_long handle ) ;
void	ACT_AddChildActor( u_long parentHandle, u_long childHandle ) ;
void	GV_SetActorSignalFunc( ACT_NODE *node, ACT_SIGNAL_CALLBACK callback ) ;
void	ACT_SignalChildren( u_long handle, int signal, ACT_SIGNAL_VALUE value ) ;
long	ACT_SignalParent( u_long handle, int signal, ACT_SIGNAL_VALUE value ) ;
long	ACT_SignalActor( u_long handle, int signal, ACT_SIGNAL_VALUE value ) ;

void	ACT_MsgInit( void ) ;
void	ACT_MsgSwapBuffers( void ) ;
int		ACT_MsgSend( ACT_MSG const *msg ) ;
long	ACT_MsgGet( u_int id, ACT_MSG **out ) ;

void	ACT_SelectCategory5( void ) ;
void	ACT_PeekCategory5( void ) ;
void	ACT_ResetCategory5( void ) ;
COL_OBJ	*ACT_DrainCategory5UntilKind3( void ) ;
void	ACT_BeginFindKind3A( void ) ;
COL_OBJ	*ACT_FindNextKind3A( void ) ;
void	ACT_SelectCategory6( void ) ;
COL_OBJ	*ACT_DrainCategory6UntilKind3( void ) ;
void	ACT_BeginFindGroup4A( void ) ;

COL_OBJ	*ACT_FindNextKind3B( void ) ;
void	ACT_BeginFindGroup4B( void ) ;
COL_OBJ	*ACT_FindNextKind3Or6( void ) ;
void	ACT_BeginFindKind0Or2( void ) ;
COL_OBJ	*ACT_FindNextKind0Or2( long altMask ) ;
COL_OBJ	*ACT_FindKind6ById( int id ) ;
void	ACT_BeginFindKind3A2( void ) ;
COL_OBJ	*ACT_FindFirstKind6( void ) ;

void	ACT_ConstructType_CE78( void *obj, u_long flags ) ;
void	ACT_MorphToType_CEB8( ACT_NODE *obj ) ;
void	ACT_ConstructType_CEF8( void *obj, u_long flags ) ;
void	ACT_ConstructType_CF58( void *obj, u_long flags ) ;
void	ACT_DestructSyncFrameTask( void *obj, u_long flags ) ;
void	ACT_ConstructType_1B70( void *obj, u_long flags ) ;
void	ACT_ConstructType_1BB0( void *obj, u_long flags ) ;
void	ACT_NullUpdate( void *thisAdj ) ;
void	*ACT_CreateType2( u_int size ) ;
void	*ACT_CreateSized16( u_int size, u_char heapId ) ;
void	ACT_RegisterIfNeeded( ACT_NODE *obj ) ;
void	ACT_FreeCurrent( ACT_NODE *node ) ;
void	ACT_DispatchA( u_long *handle, u_long childHandle ) ;
long	ACT_DispatchB( u_long *handle, int signal, ACT_SIGNAL_VALUE value ) ;
void	ACT_DispatchC( u_long *handle, int signal, ACT_SIGNAL_VALUE value ) ;

void	ACT_DispatchD( void ) ;
void	ACT_DispatchE( u_long handle ) ;
ACT_NODE	*ACT_ResolveHandle( u_long handle ) ;
void	ACT_MorphToType_1BF0( void *obj ) ;
void	ACT_ConstructType_1BF0( void *obj, u_long flags ) ;
struct _CAM_ATTACH_TARGET ;
int ACT_IsQueueEmpty( CAM_ATTACH_CLIENT *handleHolder ) ;
int ACT_IsFlagSet( struct _CAM_ATTACH_TARGET *handleHolder ) ;
int ACT_IsClassLookupMiss( struct _CAM_ATTACH_TARGET *handleHolder ) ;
int		ACT_IsKindOfClass( struct _CAM_ATTACH_TARGET *obj ) ;
void	ACT_ConstructObjectA( ACT_NODE *obj ) ;
void	ACT_DestructObjectA( void *obj, u_long flags ) ;
void	ACT_DestructObjectB( void *obj, u_long flags ) ;
void	ACT_InvokeMemberVirtual( void *obj ) ;

void	ACT_InvokeVtableSlot( void *obj ) ;
void	ACT_CreateSyncFrameTask( ACT_NODE *obj ) ;
void	ACT_FrameUpdateEntry( void *thisAdj ) ;
void	ACT_CreateUpdateHookTask( ACT_NODE *obj ) ;
void	ACT_InitFrameTasks( void ) ;
void	ACT_ResetOrDestroySyncTasks( int mode, long sentinel ) ;
void	ACT_InitSyncTaskPair( void ) ;
void	ACT_TermSyncTaskPair( void ) ;
void	ACT_TimerActorRegister( void ) ;
void	ACT_InitTimerHardware( ACT_NODE *actor ) ;
void	ACT_TimerActorTick( void ) ;
void	GV_InitSystem( void ) ;
void	ACT_TimerActorInitShutdown( int mode, long sentinel ) ;
void	ACT_TimerActorInit( void ) ;
void	ACT_TimerActorShutdown( void ) ;

void	PAD_InitPad( void ) ;
void	PAD_UpdateVibration( GV_PAD *pad, int port ) ;
void	PAD_ComputeButtonState( GV_PAD *pad ) ;
int		PAD_Reset( GV_PAD *pad, int port ) ;
void	PAD_Update( void ) ;
void	PAD_ClearState( GV_PAD *pad ) ;
void	PAD_SetVibrationMotor( GV_PAD *pad, u_int value ) ;
void	PAD_SetVibrationTime( GV_PAD *pad, u_int value ) ;
void	PAD_RefreshAxisConfig( int port ) ;
void	PAD_SetConfigFlag2( int port ) ;
void	PAD_SetConfigFlag8( int port ) ;
void	PAD_SetConfigFlag4( int port ) ;
void	PAD_SetConfigFlag1( int port ) ;
void	PAD_ClearConfigFlag2( int port ) ;
void	PAD_ClearConfigFlag8( int port ) ;
void	PAD_ClearConfigFlag4( int port ) ;

void	PAD_ClearConfigFlag1( int port ) ;
void	PAD_SetNeutralMask( int port, u_int mask ) ;
void	PAD_SetOverrideMask( int port, u_int mask ) ;
void	PAD_ClearNeutralMask( int port, u_int mask ) ;
void	PAD_ClearOverrideMask( int port, u_int mask ) ;
void	GV_PadSetDemoData( int port, void const *data ) ;

void	GMD_Open( void ) ;
u_int	GMD_GetStat( void ) ;
u_int	GMD_GetReqState( void ) ;
void	GMD_SendCmd1( void *buffer, int sector, int size, GMD_READ_CALLBACK callback, int interrupt_size ) ;
void	GMD_SendCmd10( void *buffer, int sector, int size, GMD_READ_CALLBACK callback, int interrupt_size ) ;
void	GMD_SendCmd1Default( void *buffer, int sector, int size ) ;
void	GMD_SendCmd1Deferred( void *buffer, int sector, int size,
							  GMD_READ_CALLBACK callback, int interrupt_size ) ;
void	GMD_PumpDeferredRead( void ) ;
void	GMD_SendCmd4( void ) ;
void	GMD_SendCmd3( u_int mode ) ;
u_int	GMD_SearchFile( void *buf ) ;
int		GMD_Init( int moduleId ) ;

/* Two entry points, because the old EE->IOP packet had one word that was a
   destination buffer for the status reads and a plain payload for every
   other command; the sound driver here reads the command word alone. */
long	JSIFMAN_ProcessCmd( u_long cmd, void *dst, u_int arg3, u_int port ) ;
long	JSIFMAN_SendCmd( u_long cmd, u_int payload, u_int arg3, u_int port ) ;

int		DBG_Printf( char const *fmt, ... ) ;

void	DBG_Deci2Send1( u_int a, u_int b, u_int c ) ;
void	DBG_Deci2Send2( u_int a ) ;
void	DBG_Deci2Send3( u_int a, char b ) ;
void	DBG_Deci2Send4( u_int a ) ;
void	DBG_Deci2SendNeg5( u_int a, u_int b, u_int c ) ;
void	DBG_Deci2SendNeg6( u_int a, u_int b, u_int c ) ;
void	DBG_Deci2SendNeg7( u_int a, char b ) ;
void	DBG_Deci2SendNeg8( u_int a ) ;
void	DBG_Deci2SendNeg9( u_int a ) ;
void	DBG_Deci2Send16( u_int a ) ;

#endif
