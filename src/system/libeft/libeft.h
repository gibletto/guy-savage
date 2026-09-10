#ifndef __LIBEFT_H__
#define __LIBEFT_H__

#include "../../include/mgs_type.h"
#include "../libdg/libdg.h"
#include "../libhzx/libhzx.h"
#include "fx_ring.h"

#define FX_PKTBUF_A_ADDR	( GS_SCRATCHPAD_BASE + 0x220 )
#define FX_PKTBUF_A			( (FX_SPR_RING *)FX_PKTBUF_A_ADDR )

typedef struct _DG_DMAPACK_RSPRT_COMMAND {
	u_char	tag ;
	u_char	reserved01[ 3 ] ;
	u_int	rgba ;
	u_short	u0, v0, u1, v1 ;
	u_short	x0, y0, x1, y1, x2, y2, x3, y3 ;
} DG_DMAPACK_RSPRT_COMMAND ;

typedef struct _GS_CMD_TYPE3 {
	u_char	tag ;
	u_char	reserved01[ 3 ] ;
	u_int	p4 ;
	u_short	p2, p3 ;
	u_int	p7 ;
	u_short	p5, p6 ;
	u_int	p10 ;
	u_short	p8, p9 ;
	u_int	p13 ;
	u_short	p11, p12 ;
} GS_CMD_TYPE3 ;

typedef DG_TEX FX_GS_PRESET ;

#define FX_PRESET_MODE_DEFAULT		0
#define FX_PRESET_MODE_1			1
#define FX_PRESET_MODE_2			2
#define FX_PRESET_MODE_3			3
#define FX_PRESET_MODE_5			5
#define FX_PRESET_MODE_100			0x100
#define FX_PRESET_MODE_101			0x101
#define FX_PRESET_MODE_102			0x102

#define FX_PresetTable		DG_SystemTexture
#define FX_PresetSingle1	DG_SystemTexture[ 2 ]
#define FX_PresetSingle2	DG_SystemTexture[ 2 ]
#define FX_PresetSingle3	DG_SystemTexture[ 3 ]
#define FX_PresetSingle5 DG_SystemTexture[ 12 ]
#define FX_PresetTable100 ( &DG_SystemTexture[ 4 ] )
#define FX_PresetSingle102 DG_SystemTexture[ 6 ]
#define FX_PresetDefault DG_SystemTexture[ 13 ]


int			DMA_BuildDefaultPacket( void *out ) ;

int			DMA_BuildEndTag( void *out ) ;

void		DMA_CompilePacket( u_char *cmd_list, long flags ) ;

u_char		*DMA_CmdSetPreset( u_char *cmd_ptr ) ;

u_char		*DMA_CmdSetByteParam( u_char *cmd_ptr ) ;

void		GS_ComputeSpritePrim( void ) ;

u_char		*GS_WriteCmdType12( u_char *out, float p2, float p3 ) ;
u_char		*GS_WriteCmdType13( u_char *out, u32 tex_id ) ;
u_char		*GS_WriteCmdType14( u_char *out, u32 width, u32 height, int page_x, int page_y, u16 format, void *image ) ;
u_char		*GS_WriteCmdType15( u_char *out, u32 mode ) ;
u_char		*GS_WriteCmdType16( u_char *out, float value ) ;
u_char		*GS_WriteCmdType26( u_char *out, void *target ) ;
u_char		*GS_WriteCmdType27( u_char *out, void *target ) ;
u_char		*GS_WriteCmdType28( u_char *out ) ;
u_char		*GS_WriteCmdType21( u_char *out, s32 mode ) ;
u_char		*GS_WriteCmdType19( u_char *out, u16 p2, u16 p3, int p4, u16 p5 ) ;
u_char		*GS_WriteCmdType20( u_char *out, u32 value ) ;
u_char		*GS_WriteCmdType22( u_char *out, u_long64 value ) ;
u_char		*GS_WriteCmdType23( u_char *out, short x, short y ) ;
u_char		*GS_WriteCmdType24( u_char *out, u32 value ) ;
u_char		*GS_WriteCmdType25( u_char *out, u_char value ) ;
u_char		*GS_WriteCmdType2( u_char *out, u16 x0, u16 y0, u32 rgba0, u16 x1, u16 y1, u32 rgba1, u16 x2, u16 y2, u32 rgba2 ) ;
u_char		*GS_WriteCmdType1( u_char *out, u16 x0, u16 y0, u32 rgba0, u16 x1, u16 y1, u32 rgba1 ) ;
u_char		*GS_WriteCmdType9( u_char *out, s32 count ) ;

u_char		*DMA_CmdSkipHeader( u_char *cmd_ptr ) ;
u_char		*DMA_CmdEmitColor2( u_char *cmd_ptr ) ;
u_char		*DMA_CmdEmitColor3( u_char *cmd_ptr ) ;
u_char		*DMA_CmdEmitColor4( u_char *cmd_ptr ) ;
u_char		*DMA_CmdEmitFlat2( u_char *cmd_ptr ) ;
u_char		*DMA_CmdEmitTextured2( u_char *cmd_ptr ) ;
u_char		*DMA_CmdEmitTextured4( u_char *cmd_ptr ) ;
u_char		*DMA_CmdEmitStripA( u_char *cmd_ptr ) ;
u_char		*DMA_CmdEmitStripB( u_char *cmd_ptr ) ;
u_char		*DMA_CmdSetViewport( u_char *cmd_ptr ) ;
u_char		*DMA_CmdSetClipRange( u_char *cmd_ptr ) ;
u_char		*DMA_CmdSetFloatPair( u_char *cmd_ptr ) ;
u_char		*DMA_CmdSetFrameMode( u_char *cmd_ptr ) ;
u_char		*DMA_CmdSetFloatValue( u_char *cmd_ptr ) ;
u_char		*DMA_CmdSetRegister64( u_char *cmd_ptr ) ;
u_char		*DMA_CmdSetSpriteTransform( u_char *cmd_ptr ) ;
u_char		*DMA_CmdSetWordValue( u_char *cmd_ptr ) ;
u_char		*DMA_CmdSetRegister32( u_char *cmd_ptr ) ;
u_char		*DMA_CmdSetScreenOffset( u_char *cmd_ptr ) ;
u_char		*DMA_CmdSetModeFlag( u_char *cmd_ptr ) ;
u_char		*DMA_CmdJump( u_char *cmd_ptr ) ;
u_char		*DMA_CmdCall( u_char *cmd_ptr ) ;
u_char		*DMA_CmdReturn( u_char *cmd_ptr ) ;
u_char		*DMA_CmdEnd( u_char *cmd_ptr ) ;

GS_CMD_TYPE3	*GS_WriteCmdType3( GS_CMD_TYPE3 *out, u16 p2, u16 p3, u32 p4, u16 p5, u16 p6, u32 p7, u16 p8, u16 p9, u32 p10, u16 p11, u16 p12, u32 p13 ) ;

u_char		*DMA_CmdDrawLineStrip( u_char *cmd_ptr ) ;

u_char		*FX_BuildCachedEffectPacket( u_char *cmd_ptr ) ;

u_char		*FX_EmitSpriteQuad( u_char *cmd_ptr ) ;

u_char		*DMA_CmdSetTexture( u_char *cmd_ptr ) ;


typedef struct _FX_SPRITE {
	u_char	reserved00[ 0x10 ] ;
	float	scaleX ;
	float	scaleY ;
	float	growX ;
	float	growY ;
	float	growRateX ;
	float	growRateY ;
	float	reserved28 ;
	float	reserved2c ;
	float	decayRateX ;
	float	decayRateY ;
	float	reserved38 ;
	float	reserved3c ;
	float	colorR ;
	float	colorG ;
	float	colorB ;
	float	colorA ;
	u_int	ownerA ;
	u_int	ownerB ;
	u_char	reserved58[ 8 ] ;
} FX_SPRITE ;

FX_SPRITE	*FX_CreateSprite( u32 ownerA, u32 ownerB ) ;

void		FX_DestroySprite( FX_SPRITE *obj ) ;

void		FX_SetSpriteDefaults( float sx, float sy, float gx, float gy, float dx, float dy, FX_SPRITE *obj ) ;

void		FX_SetSpriteColor( FX_SPRITE *obj, u32 rgba ) ;

typedef struct _CAM_ATTACH_CLIENT CAM_ATTACH_CLIENT ;
typedef struct _CAM_ATTACH_TARGET CAM_ATTACH_TARGET ;


void		FX_InitPools( void ) ;

void		FX_ResetPools( void ) ;

void		FX_PoolsUpdate( void *work ) ;

void		FX_SmallListInsert( CAM_ATTACH_CLIENT *obj ) ;

void		FX_SmallListRemove( CAM_ATTACH_CLIENT *obj ) ;

void		FX_LargeListInsert( CAM_ATTACH_TARGET *obj ) ;

void		FX_LargeListRemove( CAM_ATTACH_TARGET *obj ) ;

void		FX_PoolsRegister( s32 mode, s64 magic ) ;

void		FX_PoolsAdd( void ) ;

void		FX_PoolsRemove( void ) ;

void		FX_ResetIterator( void ) ;

#define FX_OBJTAG_F_LINKED		0x01

typedef struct _FX_OBJTAG FX_OBJTAG ;

typedef struct _FX_OBJTAG_METHOD_TABLE {
	void ( *destroy )( FX_OBJTAG *object, u32 flags ) ;
} FX_OBJTAG_METHOD_TABLE ;

extern FX_OBJTAG_METHOD_TABLE const FX_ObjTagVTable ;

typedef s64 ( *FX_EVENT_CALLBACK )( int operation, void *object,
	FX_OBJTAG const *source, void const *data, void const *extra,
	void const *context ) ;

typedef struct _FX_LEVELNODE {
	struct _FX_LEVELNODE	*next ;
	u_int					level ;
	FX_OBJTAG				*owner ;
	u_char					reserved0c[ 4 ] ;
} FX_LEVELNODE ;

struct _FX_OBJTAG {
	u_long64		tag ;
	u_int			flags ;
	u_char			reserved0c[ 4 ] ;
	FX_LEVELNODE	node ;
	void			*desc ;
	u_long64		handle ;
	u_int			field30 ;
	FMATRIX			*matrix ;
	FVECTOR			*position ;
	FX_EVENT_CALLBACK	handler ;
	FX_OBJTAG_METHOD_TABLE const *vtable ;
} ;

typedef char FX_OBJTAG_pointer_layout_check[
	__builtin_offsetof( FX_OBJTAG, desc ) == 0x10 + 4 * sizeof( void * ) &&
	__builtin_offsetof( FX_OBJTAG, matrix ) == 0x20 + 5 * sizeof( void * ) &&
	__builtin_offsetof( FX_OBJTAG, position ) == 0x20 + 6 * sizeof( void * ) &&
	sizeof( FX_OBJTAG ) == 0x28 + 8 * sizeof( void * ) ? 1 : -1 ] ;

void		FX_ObjTagConstruct( FX_OBJTAG *obj ) ;

void		FX_ObjTagDestruct( FX_OBJTAG *obj, u32 freeFlag ) ;

void		FX_ObjTagInit( FX_OBJTAG *obj, u64 handle, FMATRIX *matrix,
	FVECTOR *position, void *desc, u32 a6, char category ) ;

void		FX_ObjTagClearFields( FX_OBJTAG *obj ) ;

FX_OBJTAG	*FX_ResolveTag( u_long64 tag ) ;

u32			FX_ObjTagIsValid( u_long64 tag ) ;

u64 FX_ObjTagDispatch( u_long64 tag, int operation, FX_OBJTAG const *source,
	void const *data, void const *extra, void const *context ) ;


void		FX_IterRewind( void ) ;

FX_OBJTAG	*FX_IterNext( void ) ;

void		FX_SelectLevel0( void ) ;

FX_OBJTAG	*FX_GetLevel0Next( void ) ;

void		FX_SelectLevel1( void ) ;

FX_OBJTAG	*FX_GetLevel1Next( void ) ;

void		FX_SelectLevel2( void ) ;

FX_OBJTAG	*FX_GetLevel2Next( void ) ;

void		FX_IterRewindLevel0( void ) ;

FX_OBJTAG	*FX_IterNextFallback( void ) ;

FX_OBJTAG	*FX_SeekById( s32 id ) ;

FX_OBJTAG	*FX_FindAcrossLevels( s32 id ) ;

FX_OBJTAG	*FX_FindInLevel2( s32 id ) ;

FX_OBJTAG	*FX_FindInLevel1( s32 id ) ;

void		FX_ResetLevels( void ) ;

void		FX_SelectLevelCursor( s32 level ) ;

FX_LEVELNODE	*FX_AdvanceLevelCursor( s32 level ) ;

void		FX_LevelNodeInit( FX_LEVELNODE *node ) ;

void		FX_LevelNodeInitOwner( FX_LEVELNODE *node, FX_OBJTAG *owner ) ;

void		FX_LevelNodeLink( FX_LEVELNODE *node, u32 level ) ;

void		FX_LevelNodeUnlink( FX_LEVELNODE *node ) ;

void		FX_LevelListsRegister( s32 mode, s64 magic ) ;

void		FX_LevelListsAdd( void ) ;

void		FX_LevelListsRemove( void ) ;

typedef struct _EFG_NODE_HEADER {
	u16		version ;
	u16		flags ;
	u32		n_types ;
	u32		n_blocks ;
} EFG_NODE_HEADER ;

void		EFT_InitSystem( void ) ;

void		EFT_ResetSystem( void ) ;

void		FX_Update( long enable ) ;

void		FX_PrintNodeHeader( EFG_NODE_HEADER *header ) ;

#endif
