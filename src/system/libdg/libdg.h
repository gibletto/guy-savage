#ifndef __LIBDG_H__
#define __LIBDG_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "../../include/mgs_type.h"
#include "../libgv/libgv.h"
#include "../libsnd/libsnd.h"
#include "light_types.h"
#include "light_loader.h"
#include "bound_types.h"
#include "model_stream.h"
#include "model_loader.h"
#include "cvd.h"
#include "../libhzx/libhzx.h"
#include "native_dma_address.h"
#include "pc_graphics.h"

#define HUD_FONT_GLYPH_W		24
#define HUD_FONT_GLYPH_H		24
#define HUD_FONT_GLYPH_SIZE		( HUD_FONT_GLYPH_W * HUD_FONT_GLYPH_H / 4 )

#define HUD_FONT_TYPE_GCL		2
#define HUD_FONT_MAX_BANK		4
#define HUD_FONT_GCL2_OFFSET	( HUD_FONT_GLYPH_SIZE * ( 1024 - 4 ) )

#define HUD_FONT_HIRA_BASE		0x8101
#define HUD_FONT_KATA_BASE		0x81B0
#define HUD_FONT_KIGOU_BASE		0x825C
#define HUD_FONT_KANJI_BASE		0x8401
#define HUD_FONT_KANJI_BANK0_GAP	0x152
#define HUD_FONT_SP_SPACE		0x8301

#define HUD_FONT_TOP_KINSOKU_MASK	0x4000
#define HUD_FONT_BACK_KINSOKU_MASK	0x2000
#define HUD_FONT_CODE( _a )		( (_a) | 0x8000 )

#define HUD_FONT_HAN_OFFSET( _h )	( (_h) & 0x000FFFFF )
#define HUD_FONT_HAN_WIDTH( _h )	( ( (_h) >> 0x14 ) & 0x3F )
#define HUD_FONT_HAN_ROWOFF( _h )	( (u_int)(_h) >> 0x1A )

#define HUD_FONT_NO_ORIKAESHI	0x01
#define HUD_FONT_NO_KINSOKU		0x02

#define HUD_FONT_RGB( _r, _g, _b )	( (u_int)(_r) | ( (u_int)(_g) << 8 ) | ( (u_int)(_b) << 0x10 ) | 0x80000000 )

#if defined( _MSC_VER ) && defined( __cplusplus )
#pragma warning( push )
#pragma warning( disable : 4200 )
#endif
typedef struct _HUD_FONT_HEADER {
	u_int	asciiBitmapAndRows ;
	u_int	kanjiBank0Offset ;
	u_int	asciiTable[] ;
} HUD_FONT_HEADER ;
#if defined( _MSC_VER ) && defined( __cplusplus )
#pragma warning( pop )
#endif

typedef struct _HUD_FONT_DRAWINFO HUD_FONT_DRAWINFO ;

typedef struct _HUD_FONT_VRAMINFO {
	u_char	cellCols ;
	u_char	cellRows ;
	u_char	c_skip ;
	u_char	l_skip ;
	u_char	color ;
	u_char	flags ;
	u_char	hasBox ;
	u_char	y_step ;
	short	row ;
	short	width ;
	short	height ;
	short	maxWidth ;
	void	*vramtop ;
	int		( *drawAsciiGlyph )( struct _HUD_FONT_VRAMINFO *out, int x, int y, u_int code, int underline ) ;
	int		( *drawKanjiGlyph )( struct _HUD_FONT_VRAMINFO *out, int x, int y, u_int code, int underline ) ;
	int		( *drawJustifiedLine )( HUD_FONT_DRAWINFO *wrap, int width, int height, u_char const *text ) ;
} HUD_FONT_VRAMINFO ;

struct _HUD_FONT_DRAWINFO {
	HUD_FONT_VRAMINFO	*ctx ;
	int		xtop ;
	int		ytop ;
	int		color ;
	int		put_Tdot_flag ;
	int		wrapMarkX ;
	int		wrapMarkY ;
	int		wrapMarkBound ;
	int		block_flag ;
	int		wrapMarkPending ;
	int		cr_flag ;
	int		reserved2c ;
	int		reserved30 ;
	int		lineCount ;
	u_char const	*prev_char ;
} ;

#define HUD_FONT_RESULT_OVER		0x01
#define HUD_FONT_RESULT_ORIKAESHI	0x02

extern int		HUD_FontKanjiRowCount ;
extern u_int	*HUD_FontAsciiTable ;
extern void		*HUD_FontAsciiBitmapBase ;
extern void		*HUD_FontKanjiBankTable[ HUD_FONT_MAX_BANK ] ;
extern void		*HUD_FontKanjiBank2Ext ;
extern int		HUD_FontLineLen ;
extern u_char	HUD_FontAACoverageTable[ 5 ] ;
extern void		*HUD_FontKanjiBank0 ;

void	font_resident_rubi_set( u_char const *rubitop ) ;
void	HUD_FontSetBank( int bankIndex, void *addr ) ;
void	*HUD_FontKanjiAddress( u_int sjisCode ) ;
int		HUD_FontInit( HUD_FONT_HEADER *fontHeader, u_int size ) ;
u_int	HUD_FontAsciiGlyphInfo( int charCode ) ;
void	HUD_FontDrawUnderline( void *dst, int x, int y, int stride, u_char color ) ;
int		HUD_FontDrawKanjiGlyph( HUD_FONT_VRAMINFO *ctx, int x, int y, u_int code, int underline ) ;
int		HUD_FontDrawAsciiGlyph( HUD_FONT_VRAMINFO *ctx, int x, int y, u_int code, int underline ) ;
void	HUD_TextWrapMark( HUD_FONT_DRAWINFO *wrap, int xmax, int x, int y ) ;
void	HUD_TextWrapMarkX( HUD_FONT_DRAWINFO *wrap, int xmax ) ;
u_int	HUD_FontDrawGlyphAA( HUD_FONT_VRAMINFO *ctx, int x, int y, u_int code ) ;
int		HUD_FontMeasureString( int *outCharCount, u_char const *text ) ;
int		HUD_FontDrawJustifiedLine( HUD_FONT_DRAWINFO *wrap, int width, int height, u_char const *text ) ;
void	HUD_FontContextInit( HUD_FONT_VRAMINFO *ctx, void *buffer, int width, int height, int c_skip, int l_skip, u_char flags ) ;
void	HUD_BuildGradientColors( u_int *out, int index, u_int color1, u_int color2 ) ;
int		HUD_FontDrawChar( HUD_FONT_DRAWINFO *wrap, int x, int y, u_int code ) ;
int		HUD_FontFlushLine( HUD_FONT_DRAWINFO *wrap, int x, int y, u_char const *text ) ;
int		HUD_FontGetCharCount( void ) ;
u_int	HUD_FontDrawString( HUD_FONT_DRAWINFO *wrap, u_char const *text ) ;
void	HUD_TextWrapStateInit( HUD_FONT_DRAWINFO *wrap, HUD_FONT_VRAMINFO *ctx ) ;
void	HUD_FontSetLocate( HUD_FONT_DRAWINFO *wrap, int x, int y ) ;
void	HUD_FontSetColor( HUD_FONT_DRAWINFO *wrap, int color ) ;
void	HUD_FontSetRefNum( int refnum ) ;

#define HUD_MAX_CAPTIONS		2
#define HUD_CAPTION_DATA_SIZE	0x1400

typedef SD_CAPTION_STREAM HUD_CAPTION_SLOT ;

extern int					HUD_CaptionSlotIndex ;
extern ACT_VTABLE const			HUD_CaptionSlotVTable ;
extern int					HUD_CaptionCurrentHandler ;
extern int					HUD_CaptionCurrentName ;
struct _SD_STREAM_DRIVER ;
extern struct _SD_STREAM_DRIVER	HUD_CaptionStreamDriverRec ;

void	HUD_CaptionKill( HUD_CAPTION_SLOT *slot, u_int flags ) ;
void	HUD_CaptionReset( HUD_CAPTION_SLOT *slot ) ;
void	HUD_CaptionStart( HUD_CAPTION_SLOT *slot, SD_STREAM_CTRL *stream, u_int tag ) ;
int		HUD_CaptionTryActivate( SD_STREAM_CTRL *stream ) ;
u_long	HUD_CaptionCreate( SD_STREAM_CTRL *stream, u_int tag ) ;
int		HUD_CaptionSystemInit( void ) ;
void	HUD_CaptionResetAll( int mode, u_int flags ) ;
void	HUD_CaptionInitAll( void ) ;
void	HUD_CaptionShutdownAll( void ) ;

typedef struct _HUD_CAPTION_QUAD {
	u_long64	rgba ;
	short		u0 ;
	short		v0 ;
	u_char		reserved0c[ 4 ] ;
	short		y0 ;
	short		x0 ;
	u_char		reserved14[ 4 ] ;
	short		u1 ;
	short		v1 ;
	u_char		reserved1c[ 4 ] ;
	short		y1 ;
	short		x1 ;
	u_char		reserved24[ 4 ] ;
} HUD_CAPTION_QUAD ;

typedef struct _HUD_CAPTION_GS_TAIL {
	u_int		gifTagW0 ;
	u_int		gifTagW1 ;
	u_int		gifTagW2 ;
	u_int		gifTagW3 ;
	u_long64	reg90 ;
	u_long64	reg98 ;
	u_char		reservedA0[ 8 ] ;
	u_long64	regA8 ;
	u_long64	regB0 ;
	u_long64	regB8 ;
	u_long64	regC0 ;
	u_long64	regC8 ;
	u_long64	regD0 ;
	u_long64	regD8 ;
	u_long64	regE0 ;
	u_long64	regE8 ;
	u_long64	regF0 ;
	u_long64	regF8 ;
	u_long64	reg100 ;
	u_long64	reg108 ;
	u_long64	reg110 ;
	u_long64	reg118 ;
} HUD_CAPTION_GS_TAIL ;

typedef struct _HUD_CAPTION_OBJECT HUD_CAPTION_OBJECT ;

extern HUD_CAPTION_OBJECT	*HUD_CaptionObject ;
extern ACT_VTABLE const			HUD_CaptionObjectVTable ;
extern int					HUD_CaptionCurrentId ;
extern u_long64				GS_CaptionInitReg ;

void	HUD_CaptionObjectInit( HUD_CAPTION_OBJECT *obj ) ;
void	HUD_CaptionObjectUpdate( void *obj ) ;
void	HUD_CaptionObjectDestroy( HUD_CAPTION_OBJECT *obj, u_int flags ) ;
void	HUD_CaptionLayoutBuild( HUD_CAPTION_OBJECT *obj, int tallBox ) ;
void	HUD_CaptionBuildGsPacket( HUD_CAPTION_OBJECT *obj ) ;
int		HUD_CaptionObjectAlloc( HUD_CAPTION_OBJECT *obj ) ;
HUD_CAPTION_OBJECT	*HUD_CaptionObjectCreate( void ) ;
void	HUD_CaptionDrawText( int id, u_char const *text ) ;
void	HUD_CaptionClear( void ) ;
void	HUD_CaptionSetPosition( int posY ) ;
void	HUD_CaptionSetSize( int width, int height ) ;
void	HUD_CaptionDisable( void ) ;
void	HUD_CaptionRender( int id, u_char const *text ) ;

#define AN_MAGIC_MDC		0x2043444d
#define AN_MAGIC_MDCL		0x6c43444d
#define AN_MAGIC_MDCZ		0x7a43444d
#define AN_MAGIC_MDCZU		0x5a43444d
#define AN_MAGIC_MDB		0x2042444d
#define AN_MAGIC_VTXCLON	0x4e4f4c43
#define AN_MAGIC_ALT		0xbf427f

#define AN_MODEL_F_ATTACHTYPE1		0x00000080
#define AN_MODEL_F_ATTACHTYPE2		0x00040000
#define AN_MODEL_F_MULTITEX		0x01000000
#define AN_MODEL_F_MULTITEX_LORES	0x10000000
#define AN_MODEL_F_COLORCACHE		0x40000000
#define AN_MODEL_F_SINGLEPART		0x80000000

#define AN_MODEL_DRAW_MASK0		0x00000048
#define AN_MODEL_DRAW_MASK1		0x00001090
#define AN_MODEL_DRAW_MASK2		0x00000f20

#define DG_STATE_IR_MODE		0x00000001
#define DG_EVMOBJ_IRREACTION		0x00000010
#define DG_EVMOBJ_SEMITRANS		0x00000020

/* AN_MODEL.createFlags visibility, one bit per render channel: the draw
   lists skip a model whose channel bit is set (modeldraw.p01.c layerBit). */
#define DG_EVMOBJ_INVISIBLE0		0x00000100
#define DG_EVMOBJ_INVISIBLE1		0x00000200
#define DG_EVMOBJ_INVISIBLE2		0x00000400
#define DG_EVMOBJ_INVISIBLE3		0x00000800
#define DG_EVMOBJ_INVISIBLE		( DG_EVMOBJ_INVISIBLE0 | DG_EVMOBJ_INVISIBLE1 )



#define AN_JOINT_ENABLE_MASK		0x00000003

typedef struct _DG_DMAPACK {
	GS_SCENE_LINK	node ;
	u_int			flag ;
	short			phase ;
	u_short			priority ;
	void			*packet[ 2 ] ;
	int				packetSelect ;
	u_char			reserved24[ 8 ] ;
	u_char			*command ;
} DG_DMAPACK ;

#define DG_DMAPACK_NORMAL		0x0001
#define DG_DMAPACK_MENU			0x0002
#define DG_DMAPACK_INVISIBLE0	0x0010
#define DG_DMAPACK_INVISIBLE1	0x0020
#define DG_DMAPACK_INVISIBLE2	0x0040
#define DG_DMAPACK_INVISIBLE3	0x0080
#define DG_DMAPACK_INVISIBLE		( DG_DMAPACK_INVISIBLE0 | DG_DMAPACK_INVISIBLE1 )
#define DG_DMAPACK_INVISIBLEMENU	0x0100
#define DG_DMAPACK_ALT_PACKET	0x4000
#define DG_DMAPACK_PRIVILEGE		0x8000
#define DG_DMAPACK_BASEFLAGS		( DG_DMAPACK_INVISIBLE2 | DG_DMAPACK_INVISIBLE3 )

typedef struct _AN_MODEL_PART {
	int		jointId ;
	u_int	flags ;
	int		parentIndex ;
	int		reserved0c ;
} AN_MODEL_PART ;

typedef struct _AN_MODEL_UNIT {
	u_int	flags ;
	int		matchedPart ;
	int		mdlFlags ;
	int		cullIndex ;
	union {
		struct _AN_MDL_DEF_UNIT *mdl ;
		struct _AN_MDC_UNIT_SRC *mdc ;
	} source ;
	int		n_packs ;
	union {
		AN_MODEL_PACKET	*packs ;
		AN_MESH_PACKET	*meshPackets ;
		AN_SKIN_PACKET	*skinPackets ;
	} ;
	u_char	*vertexStream ;
	u_int	*activeColors ;
	u_char	*bindingStream ;
	u_short	bindingPhase ;
	u_short	bindingCopies ;
	u_int	*colorStart ;
	u_int	sortDepth ;
	struct _AN_MODEL_UNIT *sortNext ;
	struct _AN_MODEL *ownerModel ;
	int		reserved3c ;
	u_int	uvAnimCount ;
	int		paletteCount ;
	u_char	paletteIndex[ 8 ] ;
} AN_MODEL_UNIT ;

#define AN_UVANIM_APPLY_0		0x00000040
#define AN_UVANIM_APPLY_1		0x00000080
#define AN_UVANIM_APPLY_2		0x00000100
#define AN_UVANIM_F_UPGRADE		0x00001400
#define AN_UVANIM_FIXED_SCALE		4096.0f

typedef struct _AN_SKELETON {
	u_char	reserved00[ 8 ] ;
	int		parentIndex ;
	int		reserved0c ;
	FVECTOR	trans ;
	FVECTOR	boundOffset ;
	FVECTOR	boundMin ;
	FVECTOR	boundMax ;
} AN_SKELETON ;

struct _STG_EFG_RANGE ;
typedef struct _AN_MODEL_RESOURCE AN_MODEL_RESOURCE;
typedef union _AN_MODEL_DEFINITION AN_MODEL_DEFINITION;

typedef struct _AN_MODEL {
	GS_SCENE_LINK	node ;
	FMATRIX		local ;
	FMATRIX		*localSource ;
	FMATRIX		*light ;
	u_long64	jointMask ;
	GS_BOUND	*boundTree ;
	u_int		createFlags ;
	int			groupMask ;
	int			n_parts ;
	AN_MODEL_PART	*parts ;
	int			n_units ;
	union {
		AN_MODEL_DEFINITION *fileData ;
		struct _AN_MDL_DEF	*mdlData ;
		struct _AN_MDC_DEF	*mdcData ;
	} ;
	AN_MODEL_UNIT	*units ;
	int			matrixCount ;
	AN_SKELETON	*skeleton ;
	FMATRIX		*worldMats ;
	u_int		*rgb_buff ;
	LIT_DEF		*fix_light ;
	int			poly_alpha ;
	u_int		flags ;
	struct _AN_MODEL	*next_dgobjs ;
	u_char		reserveda0[ 0x10 ] ;
	FVECTOR		bound_min ;
	FVECTOR		bound_max ;
	struct _STG_EFG_RANGE const *efgRange ;
	FMATRIX		*screenMats ;
	u_char		fade ;
	u_char		cullState ;
	u_char		reservedDA[ 6 ] ;
	AN_MODEL_RESOURCE *resource;

} AN_MODEL ;

typedef struct _GS_MODEL_BATCH_ITEM {
	GS_SCENE_LINK	node ;
	FMATRIX		matrix ;
	AN_MODEL	*model ;
	u_int		flags ;
	struct _GS_QWORD const	*packetCopy ;
	struct _GS_QWORD const	*packetBlock ;
} GS_MODEL_BATCH_ITEM ;

void	DG_InitLightSystem( void ) ;
void	DG_SetAmbient( int r, int g, int b ) ;
void	DG_SetMainLightDir( float x, float y, float z ) ;
void	DG_SetMainLightCol( int r, int g, int b ) ;
void	DG_ResetFixedLight( void ) ;
void	DG_SetFixedLightMap( LIT_DEF *light, int map_id ) ;
LIT_DEF	*DG_GetFixedLight( int map_id ) ;
void	DG_LightFlagClear( LIT_DEF *lit_def ) ;
void	DG_ClearTmpLight( void ) ;
int	DG_SetTmpLight( FVECTOR *point, float r_range, float e_range ) ;
int	DG_SetTmpLight2( FVECTOR *point, float r_range, float e_range,
		int color, int flag ) ;
int	DG_SetTmpSpotLight( FVECTOR *point, FVECTOR *dir, float range,
		float umbra, float penumbra, int color, int flag ) ;
extern FVECTOR	DG_DefaultLightDirection ;
extern FVECTOR	DG_DefaultLightAmbient ;
extern FVECTOR	DG_DefaultLightColor ;
int	GetLightMatrix( FVECTOR *pos, FMATRIX *light, int flags ) ;
int	DG_GetLightMatrix( FVECTOR *pos, FMATRIX *light ) ;
int	DG_GetLightMatrixFix( FVECTOR *pos, FMATRIX *light ) ;
int	DG_GetShadowLight( FVECTOR *lit_pos, FVECTOR *lit_dir,
		float *lit_power, FVECTOR *pos, int fix_flag ) ;
void	DG_SwitchLightSphere( FVECTOR *pos, float r_range, int flag ) ;
void	DG_SwitchLightBound( FVECTOR *max, FVECTOR *min, int flag ) ;
void	DG_DestroyLightSphere( FVECTOR *pos, float r_range ) ;
void	DG_DestroyLightBound( FVECTOR *max, FVECTOR *min ) ;
void	DG_LightReshadeChanl( int which ) ;

AN_MODEL_PART	*AN_FindModelPart( AN_MODEL *model, int jointId ) ;
void	AN_UpdateJointMatrices( AN_MODEL *model ) ;
void	AN_ClearDrawMask0( AN_MODEL *model ) ;
void	AN_SetDrawMask0( AN_MODEL *model ) ;
void	AN_ClearDrawMask1( AN_MODEL *model ) ;
void	AN_SetDrawMask1( AN_MODEL *model ) ;
void	AN_ClearDrawMask2( AN_MODEL *model ) ;
void	AN_SetDrawMask2( AN_MODEL *model ) ;

void	DG_SetLightMatrix( AN_MODEL *model, FMATRIX *light ) ;
void	DG_SetModelLightDirection( AN_MODEL *model, FVECTOR const *direction ) ;
void	DG_SetModelLightDirectionTransformed( AN_MODEL *model,
		FMATRIX const *basis, FVECTOR const *direction ) ;
void	DG_SetDefaultLightColor( int r, int g, int b ) ;
void	DG_ApplyDefaultLightAmbient( FMATRIX light[ 2 ] ) ;
u_int	DG_GetDefaultLightColor( void ) ;
void	DG_SetDefaultLightAmbient( int r, int g, int b ) ;
void	DG_SetDefaultLightDirection( float x, float y, float z ) ;
void	DG_GetDefaultLightDirection( FVECTOR *out ) ;
int	DG_GetModelLightMatrix( FVECTOR *pos, FMATRIX light[ 2 ],
		FMATRIX const *basis, FVECTOR const *direction ) ;
int	DG_GetModelLightMatrixFix( FVECTOR *pos, FMATRIX light[ 2 ] ) ;

int	AN_FillPreshadeColor( AN_MODEL *model, u_int color ) ;
int	AN_FillDefaultPreshade( AN_MODEL *model ) ;

typedef struct _AN_MDC_UNIT_SRC {
	int		jointId ;
	u_int		mdlFlags ;
	int		n_packs ;
	union {
		AN_MODEL_PACKET *packs ;
		AN_MESH_PACKET *meshPackets ;
		AN_SKIN_PACKET *skinPackets ;
	} ;
	int		paletteCount ;
	int		reserved14 ;
	u_char		paletteIndex[ 8 ] ;
	u_char		reserved20[ 0x20 ] ;
} AN_MDC_UNIT_SRC ;

typedef struct _AN_MDC_DEF {
	u_int		magic ;
	int		matrixCount ;
	int		n_parts ;
	int		n_units ;
	u_int		primaryTexId ;
	AN_SKELETON	*skeleton ;
	AN_MODEL_PART	*partSrc ;
	AN_MDC_UNIT_SRC	*unitSrc ;
	FVECTOR		bound_min ;
	FVECTOR		bound_max ;
	AN_MODEL_RESOURCE *resource;
} AN_MDC_DEF ;

typedef char an_mdc_layout_check[
	offsetof( AN_MODEL_UNIT, source ) == 0x10 &&
	offsetof( AN_MODEL_UNIT, paletteCount ) == 0x18 + 11 * sizeof( void * ) &&
	offsetof( AN_MODEL_UNIT, paletteIndex ) == 0x1c + 11 * sizeof( void * ) ? 1 : -1 ] ;

#define AN_MDLPACK_PRELIT	0x00000080

typedef struct _AN_MDL_DEF_UNIT {
	int		jointId ;
	int		mdlFlags ;
	int		n_packs ;
	union {
		AN_MODEL_PACKET *packs ;
		AN_MESH_PACKET *meshPackets ;
	} ;
	float	lx, ly, lz ;

	float	reserved1c ;
	float	ux, uy, uz ;
	float	reserved2c ;
	FVECTOR	normalScale ;

} AN_MDL_DEF_UNIT ;

typedef struct _AN_MDL_DEF {
	u_int	magic ;
	u_int	reserved04 ;
	int		n_x_models ;
	int		n_models ;
	u_int	primaryTexId ;

	AN_MODEL_PART	*x_models ;
	AN_MDL_DEF_UNIT	*models ;
	u_char	reserved1c[ 4 ] ;
	FVECTOR	bound_min ;

	FVECTOR	bound_max ;
	AN_MODEL_RESOURCE *resource;
} AN_MDL_DEF ;

union _AN_MODEL_DEFINITION {
	u_int magic;
	AN_MDC_DEF mdc;
	AN_MDL_DEF mdb;
};

typedef AN_MODEL		DG_OBJS ;
typedef AN_MODEL_UNIT	DG_OBJ ;
typedef AN_MDL_DEF_UNIT	DG_MDL ;
typedef AN_MDL_DEF		DG_DEF ;

#define DG_MDLPACK_PRELIT		0x00008000
#define DG_TYPE_NOSHADE			0x00000080
#define DG_FLAG_AUTOREPAINT		0x00010000
#define DG_FLAG_TEMP_PRESHADE	0x08000000
#define DG_FLAG_PAINT			0x40000000

int	DG_MakePreshade( DG_OBJS *objs, LIT_DEF *lit_def ) ;
int	DG_MakePreshadeParts( DG_OBJS *objs, LIT_DEF *lit_def ) ;
void	DG_FreePreshade( DG_OBJS *objs ) ;
void	DG_TmpLightPreshadeChanl( int which ) ;
void	DG_RefreshVAnimeChanl( int which ) ;


#define AN_ATTACHTYPE_FREE		0
#define AN_ATTACHTYPE_JOINT1	1
#define AN_ATTACHTYPE_JOINT2	2

typedef struct _AN_ATTACH_NODE {
	GS_SCENE_LINK	node ;
	FMATRIX		local ;
	FMATRIX		world ;
	u_char		reserved90[ 0x40 ] ;
	float		rangeX ;
	float		rangeY ;
	float		rangeZ ;
	float		rangeW ;
	u_int		flags ;
	int			type ;
	int			groupMask ;
	int			extra ;
	u_int		srcA ;		/* texture ids, not pointers: keys for DG_GetTexture2 */
	u_int		srcB ;
	void		*resolved ;
	int			owner ;
	int			type0Extra ;
	float		lookScale ;
	float		lookOffset ;
	float		lookRange ;
	int			lookAngle ;
	u_char		reserved114[ 0xc ] ;
} AN_ATTACH_NODE ;

#define AN_VTXBLK_MAX_VERTS		99

#define AN_VTXBLK_F_AA1		0x00000002
#define AN_VTXBLK_F_NOFOG	0x00000004

typedef struct _AN_VERTEX_BLOCK {
	GS_SCENE_LINK	node ;
	u_int		flags ;
	int			groupMask ;
	u_int		textureArchiveId ;
	int			count ;
	int			qwc ;
	void		*data ;
	int			slotCount ;
	FMATRIX		*slots ;
	u_char		reserved30[ 0x10 ] ;
	FMATRIX		light[ 2 ] ;
	u_char		packetOverride[ 0x80 ] ;
} AN_VERTEX_BLOCK ;

typedef struct _AN_CLONE_VERTEX {
	short	x, y, z, index ;
	short	nx, ny, nz, reserved0e ;
	short	u, v, reserved14[ 2 ] ;
} AN_CLONE_VERTEX ;

#if defined( _MSC_VER ) && defined( __cplusplus )
#pragma warning( push )
#pragma warning( disable : 4200 )
#endif
typedef struct _AN_VERTEX_CLONE {
	u_int	magic ;
	u_int	textureArchiveId ;
	u_int	textureId ;
	int		vertexCount ;
	AN_CLONE_VERTEX vertices[] ;
} AN_VERTEX_CLONE ;
#if defined( _MSC_VER ) && defined( __cplusplus )
#pragma warning( pop )
#endif

typedef char an_vertex_clone_layout_check[
	sizeof( AN_CLONE_VERTEX ) == 24 &&
	offsetof( AN_CLONE_VERTEX, nx ) == 8 &&
	offsetof( AN_CLONE_VERTEX, u ) == 16 &&
	offsetof( AN_VERTEX_CLONE, vertices ) == 16 ? 1 : -1 ] ;

#define AN_SKIN_F_INTERLACED	0x02000000


typedef struct _AN_CHUNKC_SUBENTRY {
	u_int	jointId ;
	int		pointCount ;
	SVECTOR const *points ;
	void const *dataB ;
} AN_CHUNKC_SUBENTRY ;

typedef struct _AN_CHUNKC_ENTRY {
	int		jointId ;
	int		subCount ;
	AN_CHUNKC_SUBENTRY	*subEntries ;
	int		reserved0c ;
	int		pointCount ;
	SVECTOR const *points ;
	/* Live pointer, not padding: resolved from the file's extraOffset
	   exactly as points is from pointOffset (cvg.c). */
	void const *extra ;
	int		reserved1c ;
} AN_CHUNKC_ENTRY ;

typedef struct _AN_CHUNKC_HEADER {
	int		count ;
	u_int	flags ;
	u_char	reserved08[ 8 ] ;
	AN_CHUNKC_ENTRY *groups ;
} AN_CHUNKC_HEADER ;

int	COL_BuildBoundTree( AN_MODEL *model ) ;
AN_MODEL	*AN_CreateModel( AN_MODEL_RESOURCE *resource, u_int flags ) ;
void	AN_DestroyModel( AN_MODEL *model ) ;
void	AN_SetFrame( AN_MODEL *model, short frame ) ;
void	AN_RefreshFrame( AN_MODEL *model ) ;
u_long64	AN_ComputeJointMask( AN_MODEL *model ) ;
void	AN_DisableJoint( AN_MODEL *model, int jointId ) ;
void	AN_EnableJoint( AN_MODEL *model, int jointId ) ;
int		AN_IsJointDisabled( AN_MODEL *model, int jointId, u_int mask ) ;

void	TEX_ApplyMdcTextures( AN_MDC_DEF *model ) ;
void	TEX_ApplyMdbTextures( AN_MDL_DEF *model ) ;

void	AN_QueueAttachBindingAfter( AN_MODEL *binding, GS_SCENE_LINK *anchor, short id ) ;
void	AN_QueueAttachBindingBefore( AN_MODEL *binding, GS_SCENE_LINK *anchor, short id ) ;
void	DG_ConnectObjs( AN_MODEL *parent, AN_MODEL *child ) ;
void	DG_DisconnectObjs( AN_MODEL *parent, AN_MODEL *child ) ;
AN_ATTACH_NODE	*AN_AllocAttachNode( u_int type, u_int flags ) ;
void	AN_CreateAttachType0( u_int a, u_int b, u_int extra, u_int flags ) ;
AN_ATTACH_NODE	*AN_CreateAttachType1( u_int owner, u_int keyA, u_int keyB, u_int flags ) ;
AN_ATTACH_NODE	*AN_CreateAttachType2( u_int owner, u_int keyA, u_int keyB, u_int flags ) ;
void	AN_ReleaseAttach( AN_ATTACH_NODE *node ) ;
void	AN_UpdateAttachOrient( AN_ATTACH_NODE *node, u_short orient ) ;
void	AN_UpdateAttachTransform( AN_ATTACH_NODE *node ) ;

typedef struct _GS_MESH_PART GS_MESH_PART ;
void	AN_UpdateSkinOutput( GS_MESH_PART *part, FVECTOR *vertex0, FVECTOR *vertex1, void *attribute0, void *attribute1 ) ;
void	AN_UpdateSkinOutputAlt( GS_MESH_PART *part, FVECTOR *vertex0, FVECTOR *vertex1, void *attribute0, void *attribute1 ) ;
void	AN_UpdateSkinOutputOther( GS_MESH_PART *part, GS_MESH_PART *newPart ) ;
void	AN_CommitSkinBufferA( GS_MESH_PART *part ) ;
void	AN_CommitSkinBufferB( GS_MESH_PART *part ) ;
void	AN_CopyPrevToCurr( GS_MESH_PART *part ) ;
void	AN_CopyCurrToPrev( GS_MESH_PART *part ) ;

int		FS_LoadCvg( void *data, u_int id, int mode, u_int size ) ;
AN_CHUNKC_HEADER const *DG_GetVertexGroups( u_int modelId ) ;

AN_VERTEX_BLOCK	*AN_CreateVertexClone( AN_VERTEX_CLONE const *source,
	u_int size, u_int flags, int count ) ;
void	AN_FreeVertexBlock( AN_VERTEX_BLOCK *block ) ;
void	AN_RegisterVertexBlock( AN_VERTEX_BLOCK *block, u_short frame ) ;
void	AN_UnregisterVertexBlock( AN_VERTEX_BLOCK *block ) ;

/* The PS2 scratchpad was 16 KB of hardware.  Here it is a host array, and the
   only thing its size has to satisfy is the work areas laid over it; those hold
   pointers, so it grows with pointer width.  Each overlay pins itself against
   this where it is declared, which is what 0x4000 alone stopped doing. */
#define GS_SCRATCHPAD_SIZE		( 0x3000u + 0x400u * ( u_int )sizeof( void * ) )
extern u_char *GS_NativeScratchpad ;
#define GS_SCRATCHPAD_BASE		( ( size_t )GS_NativeScratchpad )
#define GS_SPR_PACKET_OFS		0x00002760u

#define GS_VU_LANE_X			0x8
#define GS_VU_LANE_Y			0x4
#define GS_VU_LANE_Z			0x2
#define GS_VU_LANE_W			0x1
#define GS_VU_LANES_XYZ			( GS_VU_LANE_X | GS_VU_LANE_Y | GS_VU_LANE_Z )
#define GS_VU_LANES_XYZW		( GS_VU_LANES_XYZ | GS_VU_LANE_W )
#define GS_VU_LQ_BYTES			16
#define GS_VU_SQ_BYTES			16

#define GS_DMAC_CHCR_STR		0x00000100u
#define GS_DMAC_CHCR_CHAIN		0x00000004u
#define GS_DMAC_CHCR_TTE		0x00000040u
#define GS_DMAC_CHCR_FROM_MEM		0x00000001u
#define GS_DMAC_CHCR_VIF0_CHAIN		0x00000141u

#define GS_DMA_ID_REFE			( 0u << 28 )
#define GS_DMA_ID_CNT			( 1u << 28 )
#define GS_DMA_ID_NEXT			( 2u << 28 )
#define GS_DMA_ID_REF			( 3u << 28 )
#define GS_DMA_ID_REFS			( 4u << 28 )
#define GS_DMA_ID_CALL			( 5u << 28 )
#define GS_DMA_ID_RET			( 6u << 28 )
#define GS_DMA_ID_END			( 7u << 28 )
#define GS_DMA_IRQ			0x80000000u
#define GS_DMA_TAG( _id, _qwc )		( (u_int)(_id) | ( (u_int)(_qwc) & 0xffff ) )
#define DMATAG_ID_CNT			GS_DMA_ID_CNT
#define DMATAG_ID_REF			GS_DMA_ID_REF
#define DMATAG_ID_RET			GS_DMA_ID_RET
#define DMATAG_SET_QWC( _id, _qwc )	( (u_int)(_id) | (u_int)(_qwc) )

#define GS_VIF_CMD_NOP			0x00
#define GS_VIF_CMD_STCYCL		0x01
#define GS_VIF_CMD_OFFSET		0x02
#define GS_VIF_CMD_BASE			0x03
#define GS_VIF_CMD_ITOP			0x04
#define GS_VIF_CMD_STMOD		0x05
#define GS_VIF_CMD_MSKPATH3		0x06
#define GS_VIF_CMD_FLUSHE		0x10
#define GS_VIF_CMD_FLUSH		0x11
#define GS_VIF_CMD_FLUSHA		0x13
#define GS_VIF_CMD_MSCAL		0x14
#define GS_VIF_CMD_MSCALF		0x15
#define GS_VIF_CMD_MSCNT		0x17
#define GS_VIF_CMD_STMASK		0x20
#define GS_VIF_CMD_STROW		0x30
#define GS_VIF_CMD_STCOL		0x31
#define GS_VIF_CMD_MPG			0x4a
#define GS_VIF_CMD_DIRECT		0x50
#define GS_VIF_CMD_DIRECTHL		0x51
#define GS_VIF_CMD_UNPACK		0x60
#define GS_VIF_UNPACK_V4_32		0x0c
#define GS_VIF_UNPACK_V4_16		0x0d
#define GS_VIF_UNPACK_V4_8		0x0e
#define GS_VIF_UNPACK_V2_16		0x15
#define GS_VIF_CODE( _imm, _num, _cmd, _irq ) \
	( (u_int)(_imm) | ( (u_int)(_num) << 16 ) | ( (u_int)(_cmd) << 24 ) | ( (u_int)(_irq) << 31 ) )
#define GS_VIF_UNPACK( _addr, _num, _fmt, _irq ) \
	GS_VIF_CODE( (_addr), (_num), GS_VIF_CMD_UNPACK | (_fmt), (_irq) )
#define VIF_DATA128			GS_VIF_UNPACK_V4_32
#define SCE_VIF1_SET_NOP( _irq ) \
	GS_VIF_CODE( 0, 0, GS_VIF_CMD_NOP, (_irq) )
#define SCE_VIF1_SET_STCYCL( _wl, _cl, _irq ) \
	GS_VIF_CODE( (u_int)(_cl) | ( (u_int)(_wl) << 8 ), 0, GS_VIF_CMD_STCYCL, (_irq) )
#define SCE_VIF1_SET_FLUSHE( _irq ) \
	GS_VIF_CODE( 0, 0, GS_VIF_CMD_FLUSHE, (_irq) )
#define SCE_VIF1_SET_FLUSH( _irq ) \
	GS_VIF_CODE( 0, 0, GS_VIF_CMD_FLUSH, (_irq) )
#define SCE_VIF1_SET_FLUSHA( _irq ) \
	GS_VIF_CODE( 0, 0, GS_VIF_CMD_FLUSHA, (_irq) )
#define SCE_VIF1_SET_DIRECT( _count, _irq ) \
	GS_VIF_CODE( (_count), 0, GS_VIF_CMD_DIRECT, (_irq) )
#define SCE_VIF1_SET_UNPACK( _addr, _num, _fmt, _irq ) \
	GS_VIF_UNPACK( (_addr), (_num), (_fmt), (_irq) )

#define GS_GIF_REG_PRIM			0x0
#define GS_GIF_REG_RGBAQ		0x1
#define GS_GIF_REG_ST			0x2
#define GS_GIF_REG_UV			0x3
#define GS_GIF_REG_XYZF2		0x4
#define GS_GIF_REG_XYZ2			0x5
#define GS_GIF_REG_TEX0_1		0x6
#define GS_GIF_REG_TEX0_2		0x7
#define GS_GIF_REG_CLAMP_1		0x8
#define GS_GIF_REG_CLAMP_2		0x9
#define GS_GIF_REG_FOG			0xa
#define GS_GIF_REG_XYZF3		0xc
#define GS_GIF_REG_XYZ3			0xd
#define GS_GIF_REG_AD			0xe
#define GS_GIF_REG_NOP			0xf
#define GS_GIF_FLG_PACKED		0
#define GS_GIF_FLG_REGLIST		1
#define GS_GIF_FLG_IMAGE		2
#define SCE_GIF_PACKED			GS_GIF_FLG_PACKED
#define SCE_GIF_IMAGE			GS_GIF_FLG_IMAGE
#define SCE_GS_PRIM_TRISTRIP		4
#define SCE_GS_PRIM_TRIFAN		5
#define GS_PRIM_TRISTRIP		SCE_GS_PRIM_TRISTRIP
#define GS_PRIM_TRIFAN			SCE_GS_PRIM_TRIFAN
#define GS_GIF_TAG( _nloop, _eop, _pre, _prim, _flg, _nreg ) \
	( (u_long64)(_nloop) | ( (u_long64)(_eop) << 15 ) | \
	  ( (u_long64)(_pre) << 46 ) | ( (u_long64)(_prim) << 47 ) | \
	  ( (u_long64)(_flg) << 58 ) | ( (u_long64)(_nreg) << 60 ) )
#define SCE_GIF_SET_TAG( _nloop, _eop, _pre, _prim, _flg, _nreg ) \
	GS_GIF_TAG( (_nloop), (_eop), (_pre), (_prim), (_flg), (_nreg) )
#define GS_GIF_REGS_3( _r0, _r1, _r2 ) \
	( (u_long64)(_r0) | ( (u_long64)(_r1) << 4 ) | ( (u_long64)(_r2) << 8 ) )
#define GS_GIF_REGS_5( _r0, _r1, _r2, _r3, _r4 ) \
	( GS_GIF_REGS_3( (_r0), (_r1), (_r2) ) | \
	  ( (u_long64)(_r3) << 12 ) | ( (u_long64)(_r4) << 16 ) )
#define GS_GIF_REGS_7( _r0, _r1, _r2, _r3, _r4, _r5, _r6 ) \
	( GS_GIF_REGS_5( (_r0), (_r1), (_r2), (_r3), (_r4) ) | \
	  ( (u_long64)(_r5) << 20 ) | ( (u_long64)(_r6) << 24 ) )

#define GS_REG_TEX1_1			0x14
#define GS_REG_TEX1_2			0x15
#define GS_REG_CLAMP_1			0x08
#define GS_REG_TEX2_1			0x16
#define GS_REG_TEX2_2			0x17
#define GS_REG_XYOFFSET_1		0x18
#define GS_REG_XYOFFSET_2		0x19
#define GS_REG_PRMODECONT		0x1a
#define GS_REG_PRMODE			0x1b
#define GS_REG_TEXCLUT			0x1c
#define GS_REG_SCANMSK			0x22
#define GS_REG_MIPTBP1_1		0x34
#define GS_REG_MIPTBP1_2		0x35
#define GS_REG_MIPTBP2_1		0x36
#define GS_REG_MIPTBP2_2		0x37
#define GS_REG_TEXA			0x3b
#define GS_REG_FOGCOL			0x3d
#define GS_REG_TEXFLUSH			0x3f
#define GS_REG_SCISSOR_1		0x40
#define GS_REG_SCISSOR_2		0x41
#define GS_REG_ALPHA_1			0x42
#define GS_REG_ALPHA_2			0x43
#define GS_REG_DIMX			0x44
#define GS_REG_DTHE			0x45
#define GS_REG_COLCLAMP			0x46
#define GS_REG_TEST_1			0x47
#define GS_REG_TEST_2			0x48
#define GS_REG_PABE			0x49
#define GS_REG_FBA_1			0x4a
#define GS_REG_FBA_2			0x4b
#define GS_REG_FRAME_1			0x4c
#define GS_REG_FRAME_2			0x4d
#define GS_REG_ZBUF_1			0x4e
#define GS_REG_ZBUF_2			0x4f
#define GS_REG_BITBLTBUF		0x50
#define GS_REG_TRXPOS			0x51
#define GS_REG_TRXREG			0x52
#define GS_REG_TRXDIR			0x53
#define GS_REG_HWREG			0x54
#define GS_REG_SIGNAL			0x60
#define GS_REG_FINISH			0x61
#define GS_REG_LABEL			0x62
#define GS_REG_NOP			0x7f

#define SCE_GS_PSMCT32			0
#define SCE_GS_PSMCT24			1
#define SCE_GS_PSMCT16			2
#define SCE_GS_PSMCT16S			10
#define SCE_GS_PSMT8			19
#define SCE_GS_PSMT4			20
#define SCE_GS_PSMT8H			27
#define SCE_GS_PSMT4HL			36
#define SCE_GS_PSMT4HH			44
#define SCE_GS_PSMZ24			49
#define SCE_GS_LINEAR			1
#define SCE_GS_PRIM_SPRITE		6
#define SCE_GS_SET_FRAME( _fbp, _fbw, _psm, _fbmask ) \
	( (u_long64)(_fbp) | ( (u_long64)(_fbw) << 16 ) | \
	  ( (u_long64)(_psm) << 24 ) | ( (u_long64)(_fbmask) << 32 ) )
#define SCE_GS_SET_ZBUF( _zbp, _psm, _zmsk ) \
	( (u_long64)(_zbp) | ( (u_long64)(_psm) << 24 ) | \
	  ( (u_long64)(_zmsk) << 32 ) )
#define SCE_GS_SET_SCISSOR( _scax0, _scax1, _scay0, _scay1 ) \
	( (u_long64)(_scax0) | ( (u_long64)(_scax1) << 16 ) | \
	  ( (u_long64)(_scay0) << 32 ) | ( (u_long64)(_scay1) << 48 ) )
#define SCE_GS_SET_XYOFFSET( _ofx, _ofy ) \
	( (u_long64)(_ofx) | ( (u_long64)(_ofy) << 32 ) )
#define SCE_GS_SET_TEST( _ate, _atst, _aref, _afail, _date, _datm, _zte, _ztst ) \
	( (u_long64)(_ate) | ( (u_long64)(_atst) << 1 ) | \
	  ( (u_long64)(_aref) << 4 ) | ( (u_long64)(_afail) << 12 ) | \
	  ( (u_long64)(_date) << 14 ) | ( (u_long64)(_datm) << 15 ) | \
	  ( (u_long64)(_zte) << 16 ) | ( (u_long64)(_ztst) << 17 ) )
#define SCE_GS_SET_PRIM( _prim, _iip, _tme, _fge, _abe, _aa1, _fst, _ctxt, _fix ) \
	( (u_long64)(_prim) | ( (u_long64)(_iip) << 3 ) | \
	  ( (u_long64)(_tme) << 4 ) | ( (u_long64)(_fge) << 5 ) | \
	  ( (u_long64)(_abe) << 6 ) | ( (u_long64)(_aa1) << 7 ) | \
	  ( (u_long64)(_fst) << 8 ) | ( (u_long64)(_ctxt) << 9 ) | \
	  ( (u_long64)(_fix) << 10 ) )
#define SCE_GS_SET_RGBAQ( _r, _g, _b, _a, _q ) \
	( (u_long64)(_r) | ( (u_long64)(_g) << 8 ) | \
	  ( (u_long64)(_b) << 16 ) | ( (u_long64)(_a) << 24 ) | \
	  ( (u_long64)(_q) << 32 ) )
#define SCE_GS_SET_ST( _s, _t ) \
	( (u_long64)(_s) | ( (u_long64)(_t) << 32 ) )
#define SCE_GS_SET_XYZ2( _x, _y, _z ) \
	( (u_long64)(_x) | ( (u_long64)(_y) << 16 ) | \
	  ( (u_long64)(_z) << 32 ) )
#define SCE_GS_SET_TEX1( _lcm, _mxl, _mmag, _mmin, _mtba, _l, _k ) \
	( (u_long64)(_lcm) | ( (u_long64)(_mxl) << 2 ) | \
	  ( (u_long64)(_mmag) << 5 ) | ( (u_long64)(_mmin) << 6 ) | \
	  ( (u_long64)(_mtba) << 9 ) | ( (u_long64)(_l) << 19 ) | \
	  ( (u_long64)(_k) << 32 ) )
#define SCE_GS_SET_ALPHA( _a, _b, _c, _d, _fix ) \
	( (u_long64)(_a) | ( (u_long64)(_b) << 2 ) | \
	  ( (u_long64)(_c) << 4 ) | ( (u_long64)(_d) << 6 ) | \
	  ( (u_long64)(_fix) << 32 ) )
#define SCE_GS_SET_TEX2( _psm, _cbp, _cpsm, _csm, _csa, _cld ) \
	( ( (u_long64)(_psm) << 20 ) | ( (u_long64)(_cbp) << 37 ) | \
	  ( (u_long64)(_cpsm) << 51 ) | ( (u_long64)(_csm) << 55 ) | \
	  ( (u_long64)(_csa) << 56 ) | ( (u_long64)(_cld) << 61 ) )
#define SCE_GS_SET_TEX0( _tbp, _tbw, _psm, _tw, _th, _tcc, _tfx, \
			 _cbp, _cpsm, _csm, _csa, _cld ) \
	( (u_long64)(_tbp) | ( (u_long64)(_tbw) << 14 ) | \
	  ( (u_long64)(_psm) << 20 ) | ( (u_long64)(_tw) << 26 ) | \
	  ( (u_long64)(_th) << 30 ) | ( (u_long64)(_tcc) << 34 ) | \
	  ( (u_long64)(_tfx) << 35 ) | ( (u_long64)(_cbp) << 37 ) | \
	  ( (u_long64)(_cpsm) << 51 ) | ( (u_long64)(_csm) << 55 ) | \
	  ( (u_long64)(_csa) << 56 ) | ( (u_long64)(_cld) << 61 ) )
#define SCE_GS_SET_CLAMP( _wms, _wmt, _minu, _maxu, _minv, _maxv ) \
	( (u_long64)(_wms) | ( (u_long64)(_wmt) << 2 ) | \
	  ( (u_long64)(_minu) << 4 ) | ( (u_long64)(_maxu) << 14 ) | \
	  ( (u_long64)(_minv) << 24 ) | ( (u_long64)(_maxv) << 34 ) )
#define SCE_GS_SET_UV( _u, _v ) \
	( (u_long64)(_u) | ( (u_long64)(_v) << 16 ) )
#define SCE_GS_SET_BITBLTBUF( _sbp, _sbw, _spsm, _dbp, _dbw, _dpsm ) \
	( (u_long64)(_sbp) | ( (u_long64)(_sbw) << 16 ) | \
	  ( (u_long64)(_spsm) << 24 ) | ( (u_long64)(_dbp) << 32 ) | \
	  ( (u_long64)(_dbw) << 48 ) | ( (u_long64)(_dpsm) << 56 ) )
#define SCE_GS_SET_TRXPOS( _ssax, _ssay, _dsax, _dsay, _dir ) \
	( (u_long64)(_ssax) | ( (u_long64)(_ssay) << 16 ) | \
	  ( (u_long64)(_dsax) << 32 ) | ( (u_long64)(_dsay) << 48 ) | \
	  ( (u_long64)(_dir) << 59 ) )
#define SCE_GS_SET_TRXREG( _rrw, _rrh ) \
	( (u_long64)(_rrw) | ( (u_long64)(_rrh) << 32 ) )
#define SCE_GS_SET_TRXDIR( _xdr ) \
	( (u_long64)(_xdr) )

#define DG_MAX( _a, _b )	( ( _a ) > ( _b ) ? ( _a ) : ( _b ) )
#define DG_MIN( _a, _b )	( ( _a ) < ( _b ) ? ( _a ) : ( _b ) )

#define GS_DRAW_CULL			0x00000001
#define GS_DRAW_SKIN_SLOT0		0x00000002
#define GS_DRAW_LIST_B			0x00000004
#define GS_DRAW_SKIN_SLOT1		0x00000010
#define GS_DRAW_LIST_A			0x00000020
#define GS_DRAW_STATIC			0x00000040
#define GS_DRAW_SKINNED_PASS		0x00000080
#define GS_DRAW_MODEL_PARTS		0x00000100
#define GS_DRAW_MODEL_LIST		0x00000400
#define GS_DRAW_BATCHED_MODELS		0x00000800
#define GS_DRAW_OBJECT_LIST		0x00001000
#define GS_DRAW_LIST_D			0x00002000
#define GS_DRAW_SKINNED_OBJECTS		0x00004000
#define GS_DRAW_SKIN_SLOT2		0x00008000
#define GS_DRAW_DMAPACK_FIRST		0x00010000
#define GS_DRAW_DMAPACK_NORMAL		0x00020000
#define GS_DRAW_DMAPACK_AFTER		0x00040000
#define GS_DRAW_DMAPACK_LAST		0x00080000
#define GS_DRAW_LIST_C			0x00100000

#define GS_MESHPART_FORMAT_MASK		0x0000000f
#define GS_MESHPART_F_TEX0		0x00010000
#define GS_MESHPART_F_TEX1		0x00020000
#define GS_MESHPART_F_COLOR		0x00040000
#define GS_MESHPART_F_NORMAL		0x00080000
#define GS_MESHPART_F_EXTRA		0x00100000
#define GS_MESHPART_F_NO_STREAMS	0x00200000
#define GS_MESHPART_F_SINGLE_BUFFER	0x00400000
#define GS_MESHPART_F_ALT_POOL		0x01000000
#define GS_MESHPART_F_BOUND_POOL	0x40000000

/* GS_MESH_PART.flags visibility, same one-bit-per-channel scheme as
   DG_EVMOBJ_INVISIBLE* but at mesh-part scale (modelpart.p01.c). Channels
   2 and 3 start hidden, see MESH_HEADER_HIDDEN in meshpart.p01.c. */
#define DG_PRIM2_INVISIBLE0		0x00001000
#define DG_PRIM2_INVISIBLE1		0x00002000
#define DG_PRIM2_INVISIBLE2		0x00004000
#define DG_PRIM2_INVISIBLE3		0x00008000
#define DG_PRIM2_INVISIBLE		( DG_PRIM2_INVISIBLE0 | DG_PRIM2_INVISIBLE1 )

#define DG_PATCH_INVISIBLE		0x0003
#define DG_PATCH_INVISIBLE0		0x0001
#define DG_PATCH_INVISIBLE1		0x0002
#define DG_PATCH_INVISIBLE2		0x0004
#define DG_PATCH_INVISIBLE3		0x0008
#define DG_PATCH_SINGLE			0x0010
#define DG_PATCH_NOCHECK		0x0020
#define DG_PATCH_FOGBLACK		0x0040
#define DG_PATCH_SEMITRANS		0x0080
#define DG_PATCH_TYPEMASK		0xff00
#define DG_PATCH_NORMAL			0x0000
#define DG_PATCH_REFLECTPLANE		0x0100
#define DG_PATCH_BUMPMAP		0x0200

typedef struct _GS_QWORD {
	u_int	w[ 4 ] ;
} GS_QWORD TYPE_ALIGN16 ;

/* addr is the tag's 32-bit address word, not a pointer: the tag is one qword
   on every target, so a host pointer goes through GS_NativeDmaAddress. */
typedef struct _GS_DMATAG {
	u_int	qwcTag ;
	u_int	addr ;
	u_int	vif[ 2 ] ;
} GS_DMATAG TYPE_ALIGN16 ;

/* Packet builders report how many qwords they wrote as an int. The value is a
   cursor difference over a fixed-size packet, and a DMA tag carries only 16
   bits of QWC, so naming the narrowing here beats a bare cast at each return. */
static inline int GS_PacketQwc( ptrdiff_t qwords )
{
	return ( int )qwords ;
}

typedef struct _GS_GIFTAG {
	u_long64	tag ;
	u_long64	regs ;
} GS_GIFTAG TYPE_ALIGN16 ;

typedef struct _GS_GSREG {
	u_long64	data ;
	u_long64	reg ;
} GS_GSREG TYPE_ALIGN16 ;

typedef struct _GS_SCENE_BUCKET {
	u_int	reserved00 ;
	int	count ;
	GS_SCENE_LINK	head ;
	GS_SCENE_LINK	tail ;
} GS_SCENE_BUCKET ;

#define GS_SCENE_LIST_BOUND		0
#define GS_SCENE_LIST_DRAW_B		1
#define GS_SCENE_LIST_DRAW_A		2
#define GS_SCENE_LIST_DRAW_C		3
#define GS_SCENE_LIST_SKIN_0		4
#define GS_SCENE_LIST_SKIN_1		5
#define GS_SCENE_LIST_SKIN_2		6
#define GS_SCENE_LIST_PRIM2_OPAQUE	7
#define GS_SCENE_LIST_PRIM2_SORTED	8
#define GS_SCENE_LIST_BONE_CHAIN	9
#define GS_SCENE_LIST_SHARED_BONE	10
#define GS_SCENE_LIST_SKINNED_MODELS	11
#define GS_SCENE_LIST_STATIC		12
#define GS_SCENE_LIST_PATCH		13
#define GS_SCENE_LIST_MODEL_BATCH	14
#define GS_SCENE_LIST_DMAPACK_FIRST	15
#define GS_SCENE_LIST_DMAPACK_NORMAL	16
#define GS_SCENE_LIST_DMAPACK_AFTER	17
#define GS_SCENE_LIST_DMAPACK_LAST	18
#define GS_SCENE_LIST_DRAW_D		19
#define GS_SCENE_LIST_TEXTURE_BOUND	20
#define GS_SCENE_LIST_COUNT		21

typedef struct _GS_SCENE_LISTS {
	GS_SCENE_LINK	link ;
	int	id ;
	u_char	reserved014[ 0x0c ] ;
	GS_SCENE_BUCKET	lists[ GS_SCENE_LIST_COUNT ] ;
} GS_SCENE_LISTS ;

extern GS_SCENE_LISTS CAM_DefaultScenes[2];

typedef struct _GS_RENDER_CONTEXT GS_RENDER_CONTEXT ;

typedef struct _GS_MESH_ROW {
	int	sortZ ;
	struct _GS_MESH_ROW	*sortNext ;
	struct _GS_MESH_PART	*part ;
	short	format ;
	u_short	flags ;
	short	vertexCount ;
	short	streamCount ;
	struct _GS_MESH_ROW	*next ;
	FVECTOR	*vertexStream ;
	void	*attributeStream ;
} GS_MESH_ROW ;

typedef struct _DG_PATCH_VERT {
	FVECTOR	pos ;
	FVECTOR	posDs ;
	FVECTOR	posDt ;
	FVECTOR	uv ;
} DG_PATCH_VERT ;

typedef struct _DG_PATCH_PARTS {
	int	vertexIndex[ 4 ] ;
	int	partsIndex[ 4 ] ;
	FVECTOR	max ;
	FVECTOR	min ;
	int	flags ;
	int	lodLevel ;
	int	edgeFlags ;
	int	reserved4c ;
} DG_PATCH_PARTS ;

typedef DG_PATCH_PARTS GS_RENDER_JOINT ;

typedef struct _GS_RENDER_OBJECT {
	GS_SCENE_LINK	node ;
	FMATRIX	world ;
	FMATRIX	*root ;
	FMATRIX	*light ;
	u_int	flags ;
	int	nVerts ;
	int	nPatch ;
	int	groupId ;
	int	channel ;
	int	textureId ;
	float	lodZBias ;
	int	lodLevelBias ;
	int	bufferClock ;
	struct _DG_TEX	*texture ;
	DG_PATCH_VERT	*verts[ 2 ] ;
	DG_PATCH_PARTS	*parts ;
	struct _DG_MIPMAP	*mipmap ;
	FVECTOR	max ;
	FVECTOR	min ;
	FMATRIX	envmapCorrect ;
} GS_RENDER_OBJECT ;

typedef GS_RENDER_OBJECT DG_PATCH ;

typedef struct _GS_STATIC_OBJECT {
	GS_SCENE_LINK	node ;
	u_int	flags ;
	u_int	groupMask ;
	int	textureId ;
	u_int	reserved1c ;
	int	matrixUploadQwc ;
	GS_QWORD	*matrixUpload ;
	int	matrixCount ;
	FMATRIX	*matrixStream ;
	GS_BOUND	*bound ;
	u_char	reserved34[ 0x0c ] ;
	GS_QWORD	packetB[ 8 ] ;
	GS_QWORD	packetA[ 8 ] ;
} GS_STATIC_OBJECT ;

typedef struct _GS_DEPTH_ITEM {
	u_int	depth ;
	struct _GS_DEPTH_ITEM	*next ;
	GS_MESH_PART	*part ;
	short	mode ;
	short	reserved0e ;
	short	vertexCount ;
	short	extraCount ;
	u_char	reserved14[ 4 ] ;
	void	*streamA ;
	void	*streamB ;
} GS_DEPTH_ITEM ;

#define DG_DMA_VIF1			0
#define DG_DMA_GIF			1
#define DG_DMA_STORE			2
#define DG_MAX_DMATASK			64
#define DG_STORE_CHUNK_QWC		0x4000
#define DG_STORE_DIRECT_LIMIT_QWC	0x8000

#define DG_DMAC_CHCR_VIF_COMMAND	0x101
#define DG_DMAC_CHCR_GIF_CHAIN		0x105
#define DG_DMAC_CHCR_VIF0_CHAIN		0x141
#define DG_DMAC_CHCR_VIF1_CHAIN		0x145
#define DG_DMAC_CHCR_VIF1_REVERSE	0x100

#define DG_GS_CSR_REG			0x12001000u
#define DG_GS_IMR_REG			0x12001010u
#define DG_GS_BUSDIR_REG		0x12001040u

#define DG_DRAWENV_FRAME		0x0000000000000001ULL
#define DG_DRAWENV_ZBUF			0x0000000000000002ULL
#define DG_DRAWENV_XYOFFSET		0x0000000000000004ULL
#define DG_DRAWENV_SCISSOR		0x0000000000000008ULL
#define DG_DRAWENV_PRMODECONT		0x0000000000000010ULL
#define DG_DRAWENV_COLCLAMP		0x0000000000000020ULL
#define DG_DRAWENV_TEST			0x0000000000000040ULL
#define DG_DRAWENV_PABE			0x0000000000000080ULL
#define DG_DRAWENV_TEXA			0x0000000000000100ULL
#define DG_DRAWENV_DTHE			0x0000000000000200ULL
#define DG_DRAWENV_DIMX			0x0000000000000400ULL
#define DG_DRAWENV_FOGCOL		0x0000000000001000ULL
#define DG_DRAWENV_TEX1			0x0000000000002000ULL
#define DG_DRAWENV_TEX2			0x0000000000004000ULL
#define DG_DRAWENV_SCANMSK		0x0000000000008000ULL

#define TRI_FLAG_COMPRESS		0x00000001
#define TRI_FLAG_TRANS			0x00000002
#define TRI_FLAG_STATIC			0x00000004
#define TRI_FLAG_LATTERDRAW		0x00000008

#define TEXTURE_TOP_PAGE()		0x000c0000
#define TEXTURE_UPLOAD_LIMIT		0x00040000

typedef GS_DMATAG DG_DMATAG ;
typedef GS_GIFTAG DG_GIFTAG ;
typedef GS_GSREG DG_GSREG ;

/* One definition, in pc_graphics.h, shared with the shim that hands these out. */
typedef GS_DMA_CHANNEL DG_DMA_CHANNEL ;
typedef GS_DMA_CHANNEL sceDmaChan ;

#if defined( _MSC_VER )
#pragma warning( push )
#pragma warning( disable : 4200 )
#endif
typedef struct _DG_CacheFIFO {
	int		clock ;
	int		count ;
	int		max_count ;
	GS_QWORD	*current ;
	GS_QWORD	*mem_addr ;
	GS_QWORD	*end_addr ;
	u_int		pad[ 2 ] ;
	GS_QWORD	dma_buffer[ 0 ] ;
} DG_CacheFIFO ;
#if defined( _MSC_VER )
#pragma warning( pop )
#endif

static inline void DG_StartSprToMem( void *mem_addr, void *spr_addr, int size )
{

	memcpy( mem_addr, spr_addr, (size_t)size * sizeof( GS_QWORD ) ) ;
}

static inline void DG_EndSprToMem( void )
{
}

static inline void DG_InitCacheFIFO( void *addr, void *mem_addr, void *end_addr )
{
	DG_CacheFIFO	*work ;

	work = ( DG_CacheFIFO * )addr ;
	work->clock = 0 ;
	work->count = 0 ;
	work->max_count = ( int )( ( GS_SCRATCHPAD_BASE + GS_SCRATCHPAD_SIZE -
		( size_t )addr - sizeof( DG_CacheFIFO ) ) / sizeof( GS_QWORD ) / 2 ) ;
	work->current = work->dma_buffer ;
	work->mem_addr = ( GS_QWORD * )mem_addr ;
	work->end_addr = ( GS_QWORD * )end_addr ;
}

static inline void DG_SendCacheFIFO( void *work_addr, void const *data_src, int size )
{
	DG_CacheFIFO	*work ;
	GS_QWORD const	*src ;
	GS_QWORD	*dst ;
	int		i ;

	work = ( DG_CacheFIFO * )work_addr ;
	/* count is added unscaled, as the original does; only the truncation to
	   int is fixed here, so the guard fires on exactly the same inputs. */
	if( ( uintptr_t )work->mem_addr + ( uintptr_t )work->count >
		( uintptr_t )work->end_addr ) return ;

	if( work->count + size > work->max_count ){
		DG_EndSprToMem() ;
		DG_StartSprToMem( work->mem_addr,
			work->clock == 0 ? &work->dma_buffer[ 0 ] :
			&work->dma_buffer[ work->max_count ], work->count ) ;
		work->mem_addr += work->count ;
		work->clock = 1 - work->clock ;
		work->count = 0 ;
		work->current = work->clock == 0 ? &work->dma_buffer[ 0 ] :
			&work->dma_buffer[ work->max_count ] ;
	}

	src = ( GS_QWORD const * )data_src ;
	dst = work->current ;
	for( i = size ; i > 4 ; i -= 4 ){
		dst[ 0 ] = src[ 0 ] ;
		dst[ 1 ] = src[ 1 ] ;
		dst[ 2 ] = src[ 2 ] ;
		dst[ 3 ] = src[ 3 ] ;
		dst += 4 ;
		src += 4 ;
	}
	for( ; i > 0 ; i-- ){
		*dst++ = *src++ ;
	}
	work->current += size ;
	work->count += size ;
}

static inline void *DG_EndCacheFIFO( void *work_addr )
{
	DG_CacheFIFO	*work ;

	work = ( DG_CacheFIFO * )work_addr ;
	if( work->count > 0 ){
		DG_EndSprToMem() ;
		DG_StartSprToMem( work->mem_addr,
			work->clock == 0 ? &work->dma_buffer[ 0 ] :
			&work->dma_buffer[ work->max_count ], work->count ) ;
		work->mem_addr += work->count ;
		work->clock = 1 - work->clock ;
		work->count = 0 ;
		work->current = work->clock == 0 ? &work->dma_buffer[ 0 ] :
			&work->dma_buffer[ work->max_count ] ;
	}
	DG_EndSprToMem() ;
	return work->mem_addr ;
}

typedef struct _DG_DMATASK {
	short	dma_type ;
	u_short	mark ;
	void	*dma_ptr ;
	void	*store_addr ;
	int	store_qwc ;
} DG_DMATASK ;

typedef struct _DG_DMATASK_SCHEDULE {
	int	n_task ;
	int	next_task ;
	int	completed_task ;
	int	terminate_flag ;
	DG_DMATASK	task_list[ DG_MAX_DMATASK ] ;
} DG_DMATASK_SCHEDULE ;

typedef struct _DG_VIF_STREAM {
	int	bank ;
	GS_QWORD const	*src ;
	int	read_qwc ;
	int	available_qwc ;
	int	remaining_qwc ;
} DG_VIF_STREAM ;

#if defined( _MSC_VER )
typedef __declspec( align( 8 ) ) struct _DG_VU_QWORD {
	u_int	word[ 4 ] ;
} DG_VU_QWORD ;
#else
typedef struct _DG_VU_QWORD {
	u_int	word[ 4 ] ;
} DG_VU_QWORD __attribute__( ( aligned( 8 ) ) ) ;
#endif

typedef struct _DG_DRAWENV {
	DG_GSREG	frame ;
	DG_GSREG	zbuf ;
	DG_GSREG	xyoffset ;
	DG_GSREG	scissor ;
	DG_GSREG	prmodecont ;
	DG_GSREG	colclamp ;
	DG_GSREG	test ;
	DG_GSREG	pabe ;
	DG_GSREG	texa ;
	DG_GSREG	dthe ;
	DG_GSREG	dimx ;
	DG_GSREG	fogcol ;
	DG_GSREG	tex1 ;
	DG_GSREG	tex2 ;
	DG_GSREG	scanmsk ;
	u_long64	active ;
	u_char	reservedF8[ 8 ] ;
} DG_DRAWENV ;

typedef struct _sceGsClear {
	DG_GSREG	testa ;
	DG_GSREG	prim ;
	DG_GSREG	rgbaq ;
	DG_GSREG	xyz2a ;
	DG_GSREG	xyz2b ;
	DG_GSREG	testb ;
} sceGsClear ;

typedef struct _DG_CLEAR_PACKET {
	DG_GIFTAG	giftag ;
	sceGsClear	clear ;
} DG_CLEAR_PACKET ;

typedef struct _TRI_FILEHEADER {
	u_int	tex_offset ;
	u_int	tex_size ;
	u_int	clut_offset ;
	u_int	clut_size ;
	u_int	n_textures ;
	u_int	compress_flag ;
	u_int	texel_addr ;
	u_int	clut_addr ;
} TRI_FILEHEADER ;

typedef struct _DG_LOADIMAGE {
	DG_DMATAG	dmatag0 ;
	DG_GIFTAG	giftag0 ;
	DG_GSREG	bitbltbuf ;
	DG_GSREG	trxpos ;
	DG_GSREG	trxreg ;
	DG_GSREG	trxdir ;
	DG_GIFTAG	giftag1 ;
	DG_DMATAG	dmatag1 ;
} DG_LOADIMAGE ;

typedef struct _HUD_CAPTION_GLYPH_PACKET {
	DG_LOADIMAGE		loadImage ;
	HUD_CAPTION_GS_TAIL	tail ;
} HUD_CAPTION_GLYPH_PACKET ;

struct _HUD_CAPTION_OBJECT {
	ACT_NODE		node ;
	u_char			reserved40[ 4 ] ;
	int			posY ;
	int			rate ;
	int			height ;
	int			textWidth ;
	int			disabled ;
	HUD_FONT_VRAMINFO	ctx ;
	DG_DMAPACK		*gridNode ;
	u_char			reserved7c[ 4 ] ;
	DG_LOADIMAGE		clutPacket ;
	HUD_CAPTION_GLYPH_PACKET glyphPacket ;
	HUD_CAPTION_QUAD	quad[ 5 ] ;
	u_char			reserved2e8[ 8 ] ;
	u_int			gradient[ 4 ] ;
	u_char			reserved300[ 0x70 ] ;
	void			*glyphBuffer ;
	int			charCount ;
	/* Zeroed at init, set to 1 by HUD_CaptionSetFlag; no reader and no
	   caller in this tree, so only "a flag" is established, not what of. */
	int			captionFlag ;
	u_char			reserved37c[ 4 ] ;
} ;

typedef struct _DG_MOVEIMAGE {
	DG_DMATAG	dmatag ;
	DG_GIFTAG	giftag ;
	DG_GSREG	bitbltbuf ;
	DG_GSREG	trxpos ;
	DG_GSREG	trxreg ;
	DG_GSREG	trxdir ;
} DG_MOVEIMAGE ;

typedef struct _DG_TEX_TRANS {
	DG_GIFTAG	giftag ;
	DG_GSREG	sampler_or_test ;
	DG_GSREG	tex2 ;
	DG_GSREG	tex0 ;
	DG_GSREG	alpha ;
	DG_GSREG	clamp ;
	FVECTOR	vec1 ;
	FVECTOR	vec2 ;
} DG_TEX_TRANS ;

typedef struct _DG_TEX {
	float	u_offset ;
	float	v_offset ;
	float	u_scale ;
	float	v_scale ;
	u_int	tex_id ;
	u_int	tri_id ;
	int	flags ;
	u_int	texture_handle ;
	DG_TEX_TRANS	tex_trans ;
} DG_TEX ;

#define DG_SYSTEM_TEXTURE_COUNT 14
extern DG_TEX	DG_SystemTexture[ DG_SYSTEM_TEXTURE_COUNT ] ;
DG_TEX *DG_GetSystemTexture( int index ) ;

typedef struct _GS_MESH_PARAM {
	FMATRIX	screen ;
	int	vertexCount ;
	int	flags ;
	int	reserved48 ;
	int	reserved4c ;
	DG_GIFTAG	giftagNormal ;
	DG_GIFTAG	giftagClip ;
} GS_MESH_PARAM ;

struct _GS_MESH_PART {
	GS_SCENE_LINK	node ;
	FMATRIX	local ;
	FMATRIX	screen ;
	GS_BOUND	*bound ;
	FMATRIX	*root ;
	u_int	flags ;
	int	groupMask ;
	u_int	textureId ;
	u_short	channel ;
	short	format ;
	short	rows ;
	short	cols ;
	u_int	bufferClock ;
	FVECTOR	*vertexBuf[ 2 ] ;
	void	*attributeBuf[ 2 ] ;
	GS_MESH_PARAM	primParam[ 2 ] ;
	DG_TEX_TRANS	texture ;
	GS_MESH_ROW	*row[ 2 ] ;
	int	raise ;
	char const	*debugName ;
	GS_QWORD const	*clearPacket ;
	GS_MESH_PART	*sibling ;
	u_char	reserved238[ 8 ] ;
	FVECTOR	sortPoint ;
} ;

typedef char gs_mesh_part_texture_state_offset_check[
	offsetof( GS_MESH_PART, texture.alpha.data ) == 0x1b0 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char gs_mesh_part_runtime_layout_check[
	sizeof( GS_MESH_PARAM ) == 0x70 &&
	offsetof( GS_MESH_PART, bound ) == 0x80 + 4 * sizeof( void * ) &&
	offsetof( GS_MESH_PART, primParam ) == 0x90 + 12 * sizeof( void * ) &&
	offsetof( GS_MESH_PART, texture ) == 0x170 + 12 * sizeof( void * ) &&
	offsetof( GS_MESH_PART, raise ) == 0x1f0 + 14 * sizeof( void * ) &&
	offsetof( GS_MESH_PART, clearPacket ) == 0x1f0 + 16 * sizeof( void * ) &&
	offsetof( GS_MESH_PART, sortPoint ) == 0x1f0 + 20 * sizeof( void * ) ? 1 : -1 ] ;

struct _GS_RENDER_CONTEXT {
	FMATRIX	viewMatrix ;
	FMATRIX	invMatrix ;
	FMATRIX	nearProjMatrix ;
	FMATRIX	clipTestMatrix ;
	u_char	reserved100[ 0x80 ] ;
	FMATRIX	farProjMatrix ;
	FMATRIX	farClipData ;
	u_char	reserved200[ 0x80 ] ;
	FVECTOR	frustumPlanes[ 6 ] ;
	float	halfWidth ;
	float	halfHeight ;
	float	zHalfRange ;
	float	gsScaleConst ;
	float	gsOffsetX ;
	float	gsOffsetY ;
	float	zCenter ;
	float	gsOffsetZ ;
	int	rectX0 ;
	int	rectY0 ;
	int	rectX1 ;
	int	rectY1 ;
	int	width ;
	int	height ;
	int	zMin ;
	int	zMax ;
	float	nearF ;
	float	farF ;
	float	projectionScale ;
	u_int	flags ;
	u_int	borderColor ;
	u_int	clearColor ;
	u_int	drawColor ;
	float	modelFieldA ;
	float	modelFieldB ;
	int	layer ;
	u_int	groupMask ;
	int	index ;
	GS_RENDER_CONTEXT	*next ;
	u_int	renderMask ;
	u_int	renderParam[ 2 ] ;
	float	farClipDistance ;
	u_int	farClipFlag ;
	void	*streamStoreAddress ;
	int	streamPixelMode ;
	int	streamResolution ;
	int	streamDestX ;
	int	streamDestY ;
	int	streamDestWidth ;
	int	streamDestHeight ;
	u_int	streamSetupFlags ;
	GS_QWORD	*packet[ 2 ] ;
	GS_SCENE_LISTS	*scene ;
	u_char	reserved394[ 0x0c ] ;
	DG_DRAWENV	drawEnv ;
	DG_TEX	streamTexture ;
	DG_LOADIMAGE	streamLoadPacket ;
} ;

#define GS_RENDER_CONTEXT_COUNT		5

extern GS_RENDER_CONTEXT	CAM_Cameras[ GS_RENDER_CONTEXT_COUNT ] ;

typedef struct _DG_TEX_PACKET {
	DG_LOADIMAGE	texel0 ;
	DG_LOADIMAGE	texel1 ;
	DG_LOADIMAGE	clut ;
	DG_DMATAG	rettag ;
} DG_TEX_PACKET ;

typedef struct _DG_TEX_LOADREPLACE DG_TEX_LOADREPLACE ;
typedef struct _DG_TEX_MOVEREPLACE DG_TEX_MOVEREPLACE ;

typedef struct _DG_TEXTURE_LIST {
	DG_TEX_PACKET	tex_packet[ 2 ] ;
	u_long64	load_tex0 ;
	int	code ;
	int	load_tex_base ;
	int	load_clut_base ;
	TRI_FILEHEADER	*header ;
	DG_TEX	*textures ;
	int	*texture_image ;
	int	*clut_image ;
	int	*tmp_clut_image ;
	int	tex_size ;
	/* Set to 1 immediately before every DG_WriteTextureChangePacks2 and
	   cleared when the list is loaded; nothing reads it back in this tree.
	   Was named unused_flag, which invited deleting a live field. */
	short	texture_dirty ;
	short	prio ;
	DG_TEX_LOADREPLACE	*load_link ;
	DG_TEX_MOVEREPLACE	*move_link ;
	int	pad[ 2 ] ;
} DG_TEXTURE_LIST ;

struct _DG_TEX_LOADREPLACE {
	DG_LOADIMAGE	texel_load ;
	DG_LOADIMAGE	clut_load ;
	DG_DMATAG	rettag ;
	DG_TEXTURE_LIST	*tex_list ;
	DG_TEX_LOADREPLACE	*prev ;
	DG_TEX_LOADREPLACE	*next ;
	int	pad ;
} ;

struct _DG_TEX_MOVEREPLACE {
	DG_MOVEIMAGE	texel_move ;
	DG_MOVEIMAGE	clut_move ;
	DG_DMATAG	rettag ;
	DG_TEXTURE_LIST	*tex_list ;
	DG_TEX_MOVEREPLACE	*prev ;
	DG_TEX_MOVEREPLACE	*next ;
	int	pad ;
} ;

typedef struct _DG_MIPMAP {
	int	max_level ;
	int	flag ;
	float	z0 ;
	int	lod_l ;
	int	pad ;
	int	tri_id ;
	int	tex_id[ 7 ] ;
	DG_TEX	*tex[ 7 ] ;
	DG_GSREG	tex1 ;
	DG_GSREG	miptbp1 ;
	DG_GSREG	miptbp2 ;
} DG_MIPMAP ;

/* The layout checks below are written in pointer widths, and the port has only
   ever been built at 4 or 8; the check keeps that assumption honest. */
typedef char DG_pointer_width_check[
	sizeof( void * ) == 4 || sizeof( void * ) == 8 ? 1 : -1 ] ;
typedef char DG_u_long64_width_check[ sizeof( u_long64 ) == 8 ? 1 : -1 ] ;
typedef char DG_u_long128_width_check[ sizeof( u_long128 ) == 16 ? 1 : -1 ] ;
typedef char GS_QWORD_size_check[ sizeof( GS_QWORD ) == 0x10 ? 1 : -1 ] ;
typedef char GS_DMATAG_size_check[ sizeof( GS_DMATAG ) == 0x10 ? 1 : -1 ] ;
typedef char GS_GIFTAG_size_check[ sizeof( GS_GIFTAG ) == 0x10 ? 1 : -1 ] ;
typedef char GS_GSREG_size_check[ sizeof( GS_GSREG ) == 0x10 ? 1 : -1 ] ;
typedef char GS_SCENE_LINK_size_check[ sizeof( GS_SCENE_LINK ) == 0x8 + 2 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_SCENE_LINK_layout_check[
	offsetof( GS_SCENE_LINK, prev ) == 0 &&
	offsetof( GS_SCENE_LINK, next ) == sizeof( void * ) &&
	offsetof( GS_SCENE_LINK, flags ) == 2 * sizeof( void * ) &&
	offsetof( GS_SCENE_LINK, priority ) == 0x2 + 2 * sizeof( void * ) &&
	offsetof( GS_SCENE_LINK, frame ) == 0x4 + 2 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_SCENE_BUCKET_size_check[ sizeof( GS_SCENE_BUCKET ) == 0x18 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_SCENE_LISTS_size_check[ sizeof( GS_SCENE_LISTS ) == 0x210 + 86 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_MESH_ROW_size_check[ sizeof( GS_MESH_ROW ) == 0x8 + 6 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_MESH_PART_size_check[ sizeof( GS_MESH_PART ) == 0x200 + 20 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_RENDER_JOINT_size_check[ sizeof( GS_RENDER_JOINT ) == 0x50 ? 1 : -1 ] ;
typedef char DG_PATCH_VERT_size_check[ sizeof( DG_PATCH_VERT ) == 0x40 ? 1 : -1 ] ;
typedef char DG_PATCH_PARTS_size_check[ sizeof( DG_PATCH_PARTS ) == 0x50 ? 1 : -1 ] ;
typedef char GS_RENDER_OBJECT_size_check[ sizeof( GS_RENDER_OBJECT ) == 0xc0 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_STATIC_OBJECT_size_check[ sizeof( GS_STATIC_OBJECT ) == 0x120 + 8 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_RENDER_CONTEXT_size_check[ sizeof( GS_RENDER_CONTEXT ) == 0x5a0 + 8 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_SCENE_LISTS_drawA_check[
	( __builtin_offsetof( GS_SCENE_LISTS, lists ) +
	  sizeof( ((GS_SCENE_LISTS *)0)->lists[ 0 ] ) * GS_SCENE_LIST_DRAW_A ) == 0x48 + 10 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_SCENE_LISTS_static_check[
	( __builtin_offsetof( GS_SCENE_LISTS, lists ) +
	  sizeof( ((GS_SCENE_LISTS *)0)->lists[ 0 ] ) * GS_SCENE_LIST_STATIC ) == 0x138 + 50 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_SCENE_LISTS_drawD_check[
	( __builtin_offsetof( GS_SCENE_LISTS, lists ) +
	  sizeof( ((GS_SCENE_LISTS *)0)->lists[ 0 ] ) * GS_SCENE_LIST_DRAW_D ) == 0x1e0 + 78 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_RENDER_CONTEXT_clip_check[ __builtin_offsetof( GS_RENDER_CONTEXT, clipTestMatrix ) == 0xc0 ? 1 : -1 ] ;
typedef char GS_RENDER_CONTEXT_frustum_check[ __builtin_offsetof( GS_RENDER_CONTEXT, frustumPlanes ) == 0x280 ? 1 : -1 ] ;
typedef char GS_RENDER_CONTEXT_viewport_check[ __builtin_offsetof( GS_RENDER_CONTEXT, halfWidth ) == 0x2e0 ? 1 : -1 ] ;
typedef char GS_RENDER_CONTEXT_border_color_check[ __builtin_offsetof( GS_RENDER_CONTEXT, borderColor ) == 0x330 ? 1 : -1 ] ;
typedef char GS_RENDER_CONTEXT_color_check[ __builtin_offsetof( GS_RENDER_CONTEXT, clearColor ) == 0x334 ? 1 : -1 ] ;
typedef char GS_RENDER_CONTEXT_stream_check[ __builtin_offsetof( GS_RENDER_CONTEXT, streamStoreAddress ) == 0x360 + 2 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_RENDER_CONTEXT_packet_check[ __builtin_offsetof( GS_RENDER_CONTEXT, packet ) == 0x378 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_RENDER_CONTEXT_scene_check[ __builtin_offsetof( GS_RENDER_CONTEXT, scene ) == 0x378 + 6 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_RENDER_CONTEXT_drawenv_check[ __builtin_offsetof( GS_RENDER_CONTEXT, drawEnv ) == 0x380 + 8 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_RENDER_CONTEXT_stream_texture_check[ __builtin_offsetof( GS_RENDER_CONTEXT, streamTexture ) == 0x480 + 8 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_RENDER_CONTEXT_stream_packet_check[ __builtin_offsetof( GS_RENDER_CONTEXT, streamLoadPacket ) == 0x520 + 8 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_SKELETON_size_check[ sizeof( AN_SKELETON ) == 0x50 ? 1 : -1 ] ;
typedef char AN_SKELETON_parent_index_check[ __builtin_offsetof( AN_SKELETON, parentIndex ) == 0x08 ? 1 : -1 ] ;
typedef char AN_SKELETON_bound_offset_check[ __builtin_offsetof( AN_SKELETON, boundOffset ) == 0x20 ? 1 : -1 ] ;
typedef char AN_SKELETON_bound_min_check[ __builtin_offsetof( AN_SKELETON, boundMin ) == 0x30 ? 1 : -1 ] ;
typedef char AN_SKELETON_bound_max_check[ __builtin_offsetof( AN_SKELETON, boundMax ) == 0x40 ? 1 : -1 ] ;
typedef char AN_MODEL_local_source_check[ __builtin_offsetof( AN_MODEL, localSource ) == 0x40 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_light_check[ __builtin_offsetof( AN_MODEL, light ) == 0x40 + 5 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_part_count_check[ __builtin_offsetof( AN_MODEL, n_parts ) == 0x50 + 7 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_parts_check[ __builtin_offsetof( AN_MODEL, parts ) == 0x50 + 8 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_unit_count_check[ __builtin_offsetof( AN_MODEL, n_units ) == 0x50 + 9 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_units_check[ __builtin_offsetof( AN_MODEL, units ) == 0x50 + 11 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_matrix_count_check[ __builtin_offsetof( AN_MODEL, matrixCount ) == 0x50 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_skeleton_check[ __builtin_offsetof( AN_MODEL, skeleton ) == 0x50 + 13 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_world_mats_check[ __builtin_offsetof( AN_MODEL, worldMats ) == 0x50 + 14 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_color_cache_check[ __builtin_offsetof( AN_MODEL, rgb_buff ) == 0x50 + 15 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_UNIT_n_packs_check[ __builtin_offsetof( AN_MODEL_UNIT, n_packs ) == 0x10 + sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_UNIT_packs_check[ __builtin_offsetof( AN_MODEL_UNIT, packs ) == 0x10 + 2 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_UNIT_active_colors_check[ __builtin_offsetof( AN_MODEL_UNIT, activeColors ) == 0x10 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_UNIT_color_start_check[ __builtin_offsetof( AN_MODEL_UNIT, colorStart ) == 0x10 + 7 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_UNIT_size_check[ sizeof( AN_MODEL_UNIT ) == 0x20 + 12 * sizeof( void * ) ? 1 : -1 ] ;
/* Matrices carved out right behind these headers are read with aligned
   loads, so the headers must end on a 16-byte boundary at either width. */
typedef char AN_MODEL_matrix_align_check[ sizeof( AN_MODEL ) % 16 == 0 ? 1 : -1 ] ;
typedef char AN_VERTEX_BLOCK_matrix_align_check[ sizeof( AN_VERTEX_BLOCK ) % 16 == 0 ? 1 : -1 ] ;
typedef char AN_MODEL_UNIT_runtime_layout_check[
	offsetof( AN_MODEL_UNIT, cullIndex ) == 0x0c &&
	offsetof( AN_MODEL_UNIT, vertexStream ) == 0x10 + 3 * sizeof( void * ) &&
	offsetof( AN_MODEL_UNIT, bindingStream ) == 0x10 + 5 * sizeof( void * ) &&
	offsetof( AN_MODEL_UNIT, bindingPhase ) == 0x10 + 6 * sizeof( void * ) &&
	offsetof( AN_MODEL_UNIT, bindingCopies ) == 0x12 + 6 * sizeof( void * ) &&
	offsetof( AN_MODEL_UNIT, sortDepth ) == 0x10 + 8 * sizeof( void * ) &&
	offsetof( AN_MODEL_UNIT, sortNext ) == 0x10 + 9 * sizeof( void * ) &&
	offsetof( AN_MODEL_UNIT, ownerModel ) == 0x10 + 10 * sizeof( void * ) &&
	offsetof( AN_MODEL_UNIT, paletteCount ) == 0x18 + 11 * sizeof( void * ) &&
	offsetof( AN_MODEL_UNIT, paletteIndex ) == 0x1c + 11 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MDL_DEF_UNIT_bounds_check[
	sizeof( AN_MDL_DEF_UNIT ) == 0x30 + 4 * sizeof( void * ) &&
	offsetof( AN_MDL_DEF_UNIT, lx ) == 0x8 + 2 * sizeof( void * ) &&
	offsetof( AN_MDL_DEF_UNIT, ux ) == 0x18 + 2 * sizeof( void * ) &&
	offsetof( AN_MDL_DEF_UNIT, normalScale ) == 0x20 + 4 * sizeof( void * ) &&
	offsetof( AN_MDL_DEF, models ) == 0x10 + 2 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_MODEL_BATCH_ITEM_matrix_check[
	__builtin_offsetof( GS_MODEL_BATCH_ITEM, matrix ) == 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_DMAPACK_flag_check[
	__builtin_offsetof( DG_DMAPACK, flag ) == 0x8 + 2 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_DMAPACK_packet_check[
	__builtin_offsetof( DG_DMAPACK, packet ) == 0x10 + 2 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_DMAPACK_command_check[
	__builtin_offsetof( DG_DMAPACK, command ) == 0x18 + 5 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_DMAPACK_size_check[
	sizeof( DG_DMAPACK ) == 0x18 + 6 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_MODEL_BATCH_ITEM_model_check[
	__builtin_offsetof( GS_MODEL_BATCH_ITEM, model ) == 0x40 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_MODEL_BATCH_ITEM_flags_check[
	__builtin_offsetof( GS_MODEL_BATCH_ITEM, flags ) == 0x40 + 5 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_MODEL_BATCH_ITEM_packet_copy_check[
	__builtin_offsetof( GS_MODEL_BATCH_ITEM, packetCopy ) == 0x40 + 6 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_MODEL_BATCH_ITEM_packet_block_check[
	__builtin_offsetof( GS_MODEL_BATCH_ITEM, packetBlock ) == 0x40 + 7 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_MODEL_BATCH_ITEM_size_check[
	sizeof( GS_MODEL_BATCH_ITEM ) == 0x40 + 8 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_poly_alpha_check[ __builtin_offsetof( AN_MODEL, poly_alpha ) == 0x50 + 17 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_flags_check[ __builtin_offsetof( AN_MODEL, flags ) == 0x54 + 17 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_screen_mats_check[ __builtin_offsetof( AN_MODEL, screenMats ) == 0x80 + 21 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_fade_check[ __builtin_offsetof( AN_MODEL, fade ) == 0x80 + 22 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_MODEL_cull_state_check[ __builtin_offsetof( AN_MODEL, cullState ) == 0x81 + 22 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_RENDER_OBJECT_light_check[ __builtin_offsetof( GS_RENDER_OBJECT, light ) == 0x40 + 5 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_RENDER_OBJECT_parts_check[ __builtin_offsetof( GS_RENDER_OBJECT, parts ) == 0x60 + 10 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_RENDER_OBJECT_envmap_check[ __builtin_offsetof( GS_RENDER_OBJECT, envmapCorrect ) == 0x80 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_STATIC_OBJECT_upload_check[ __builtin_offsetof( GS_STATIC_OBJECT, matrixUploadQwc ) == 0x18 + 2 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_STATIC_OBJECT_packet_a_check[ __builtin_offsetof( GS_STATIC_OBJECT, packetA ) == 0xa4 + 7 * sizeof( void * ) ? 1 : -1 ] ;
typedef char AN_VERTEX_BLOCK_light_check[ __builtin_offsetof( AN_VERTEX_BLOCK, light ) == 0x20 + 8 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_MESH_PART_flags_check[ __builtin_offsetof( GS_MESH_PART, flags ) == 0x80 + 6 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_MESH_PART_rows_check[ __builtin_offsetof( GS_MESH_PART, row ) == 0x1f0 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_DMA_CHANNEL_size_check[ sizeof( DG_DMA_CHANNEL ) == 0x70 + 8 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_DMA_CHANNEL_madr_check[ __builtin_offsetof( DG_DMA_CHANNEL, madr ) == 0x10 ? 1 : -1 ] ;
typedef char DG_DMA_CHANNEL_qwc_check[ __builtin_offsetof( DG_DMA_CHANNEL, qwc ) == 0x1c + sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_DMA_CHANNEL_tadr_check[ __builtin_offsetof( DG_DMA_CHANNEL, tadr ) == 0x28 + 2 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_DMA_CHANNEL_sadr_check[ __builtin_offsetof( DG_DMA_CHANNEL, sadr ) == 0x64 + 7 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_DMATASK_size_check[ sizeof( DG_DMATASK ) == 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_DMATASK_ptr_check[ __builtin_offsetof( DG_DMATASK, dma_ptr ) == sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_DMATASK_store_check[ __builtin_offsetof( DG_DMATASK, store_qwc ) == 3 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_DMATASK_SCHEDULE_size_check[ sizeof( DG_DMATASK_SCHEDULE ) == 0x10 + 256 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_DMATASK_SCHEDULE_tasks_check[ __builtin_offsetof( DG_DMATASK_SCHEDULE, task_list ) == 0x10 ? 1 : -1 ] ;
typedef char DG_VIF_STREAM_size_check[ sizeof( DG_VIF_STREAM ) == 0x8 + 3 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_VIF_STREAM_src_check[ __builtin_offsetof( DG_VIF_STREAM, src ) == sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_VIF_STREAM_remaining_check[ __builtin_offsetof( DG_VIF_STREAM, remaining_qwc ) == 0x8 + 2 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_DRAWENV_size_check[ sizeof( DG_DRAWENV ) == 0x100 ? 1 : -1 ] ;
typedef char DG_DRAWENV_test_check[ __builtin_offsetof( DG_DRAWENV, test ) == 0x60 ? 1 : -1 ] ;
typedef char DG_DRAWENV_fogcol_check[ __builtin_offsetof( DG_DRAWENV, fogcol ) == 0xb0 ? 1 : -1 ] ;
typedef char DG_DRAWENV_active_check[ __builtin_offsetof( DG_DRAWENV, active ) == 0xf0 ? 1 : -1 ] ;
typedef char sceGsClear_size_check[ sizeof( sceGsClear ) == 0x60 ? 1 : -1 ] ;
typedef char sceGsClear_testb_check[ __builtin_offsetof( sceGsClear, testb ) == 0x50 ? 1 : -1 ] ;
typedef char DG_CLEAR_PACKET_size_check[ sizeof( DG_CLEAR_PACKET ) == 0x70 ? 1 : -1 ] ;
typedef char DG_CLEAR_PACKET_clear_check[ __builtin_offsetof( DG_CLEAR_PACKET, clear ) == 0x10 ? 1 : -1 ] ;
typedef char TRI_FILEHEADER_size_check[ sizeof( TRI_FILEHEADER ) == 0x20 ? 1 : -1 ] ;
typedef char DG_LOADIMAGE_size_check[ sizeof( DG_LOADIMAGE ) == 0x80 ? 1 : -1 ] ;
typedef char DG_LOADIMAGE_giftag1_check[ __builtin_offsetof( DG_LOADIMAGE, giftag1 ) == 0x60 ? 1 : -1 ] ;
typedef char HUD_CAPTION_GLYPH_PACKET_size_check[ sizeof( HUD_CAPTION_GLYPH_PACKET ) == 0x120 ? 1 : -1 ] ;
typedef char HUD_CAPTION_OBJECT_size_check[ sizeof( HUD_CAPTION_OBJECT ) == 0x338 + 18 * sizeof( void * ) ? 1 : -1 ] ;
typedef char HUD_CAPTION_OBJECT_clut_check[ __builtin_offsetof( HUD_CAPTION_OBJECT, clutPacket ) == 0x40 + 16 * sizeof( void * ) ? 1 : -1 ] ;
typedef char HUD_CAPTION_OBJECT_glyph_check[ __builtin_offsetof( HUD_CAPTION_OBJECT, glyphPacket ) == 0xc0 + 16 * sizeof( void * ) ? 1 : -1 ] ;
typedef char HUD_CAPTION_OBJECT_quad_check[ __builtin_offsetof( HUD_CAPTION_OBJECT, quad ) == 0x1e0 + 16 * sizeof( void * ) ? 1 : -1 ] ;
typedef char HUD_CAPTION_OBJECT_buffer_check[ __builtin_offsetof( HUD_CAPTION_OBJECT, glyphBuffer ) == 0x330 + 16 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_MOVEIMAGE_size_check[ sizeof( DG_MOVEIMAGE ) == 0x60 ? 1 : -1 ] ;
typedef char DG_TEX_TRANS_size_check[ sizeof( DG_TEX_TRANS ) == 0x80 ? 1 : -1 ] ;
typedef char DG_TEX_size_check[ sizeof( DG_TEX ) == 0xa0 ? 1 : -1 ] ;
typedef char DG_TEX_trans_check[ __builtin_offsetof( DG_TEX, tex_trans ) == 0x20 ? 1 : -1 ] ;
typedef char DG_TEX_PACKET_size_check[ sizeof( DG_TEX_PACKET ) == 0x190 ? 1 : -1 ] ;
typedef char DG_TEX_PACKET_ret_check[ __builtin_offsetof( DG_TEX_PACKET, rettag ) == 0x180 ? 1 : -1 ] ;
typedef char DG_TEXTURE_LIST_size_check[ sizeof( DG_TEXTURE_LIST ) == 0x340 + 8 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_TEXTURE_LIST_tex0_check[ __builtin_offsetof( DG_TEXTURE_LIST, load_tex0 ) == 0x320 ? 1 : -1 ] ;
typedef char DG_TEXTURE_LIST_header_check[ __builtin_offsetof( DG_TEXTURE_LIST, header ) == 0x330 + sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_TEXTURE_LIST_links_check[ __builtin_offsetof( DG_TEXTURE_LIST, load_link ) == 0x338 + 6 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_TEX_LOADREPLACE_size_check[ sizeof( DG_TEX_LOADREPLACE ) == 0x110 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_TEX_LOADREPLACE_links_check[ __builtin_offsetof( DG_TEX_LOADREPLACE, tex_list ) == 0x110 ? 1 : -1 ] ;
typedef char DG_TEX_MOVEREPLACE_size_check[ sizeof( DG_TEX_MOVEREPLACE ) == 0xd0 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_TEX_MOVEREPLACE_links_check[ __builtin_offsetof( DG_TEX_MOVEREPLACE, tex_list ) == 0xd0 ? 1 : -1 ] ;
typedef char DG_MIPMAP_size_check[ sizeof( DG_MIPMAP ) == 0x60 + 8 * sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_MIPMAP_tex_check[ __builtin_offsetof( DG_MIPMAP, tex ) == 0x30 + sizeof( void * ) ? 1 : -1 ] ;
typedef char DG_MIPMAP_tex1_check[ __builtin_offsetof( DG_MIPMAP, tex1 ) == 0x30 + 8 * sizeof( void * ) ? 1 : -1 ] ;

extern GS_QWORD		*DG_DmaBuffer[ 2 ] ;
extern GS_QWORD		*DG_DmaBufferEnd[ 2 ] ;
extern DG_DMATASK_SCHEDULE DG_DmaTaskSchedule[ 2 ] ;
extern DG_DMATASK_SCHEDULE *DG_CurrentSchedule ;
extern DG_DMATASK_SCHEDULE *DG_ExecSchedule ;
extern volatile int	DG_GsFinishFlag ;
extern u_int		DG_DmaStartTime ;
extern int		DG_Vif1DmaActive ;
extern int		DG_GifDmaActive ;
extern GS_QWORD		*DG_LastDmaAddr ;
extern GS_QWORD		*DG_CurrentDmaEnd ;
extern GS_QWORD		*DG_CurrentDmaAddr ;
extern u_int		DG_CurrentGroupID ;
extern GS_MESH_ROW	*DG_Prim2OT[ 64 ] ;
extern GS_MESH_ROW	*DG_SkinPrim2OT[ 64 ] ;

extern GS_QWORD		GS_DefaultPacketBlock[] ;

extern int		DG_Clock ;
extern u_char		DG_FogRed ;
extern u_char		DG_FogGreen ;
extern u_char		DG_FogBlue ;
extern float		DG_FogSlope ;
extern float		DG_FogIntercept ;
extern float		DG_ClipNear ;
extern float		DG_ClipFar ;
extern int		DG_DisplayStatus ;
extern int		DG_FrameSkipCount ;
extern int		DG_DeferredBuffer ;
extern FVECTOR		DG_WorldUp ;
extern int		DG_TickCount ;
extern u_long64		DG_GSDisplay1 ;
extern u_long64		DG_GSDisplay2 ;
extern float		DG_FogNear ;
extern float		DG_FogFar ;
extern DG_DRAWENV	DG_DefaultDrawEnv[ 2 ] ;
extern DG_DRAWENV	DG_SavedDrawEnv ;
extern DG_CLEAR_PACKET	DG_ClearPacket ;
extern FVECTOR		DG_LastCameraXAxis ;
extern u_int		DG_FogColor ;

extern int		DG_MaxTextures ;
extern int		DG_TextureTmpClutIndex ;
extern int		DG_SemiTransTextureBase ;
extern int		DG_PermanentTextureBase ;
extern u_int		DG_CurrentTriCode ;
extern DG_TEXTURE_LIST	*DG_TextureList[] ;

int	DG_IsPacketMemoryResized( void ) ;
int	DG_CheckPacketMemoryUsage( int percent ) ;
void	DG_DmaReset( void ) ;
void	DG_DmaClearBuffer( int which ) ;
void	DG_DmaStartChain( int which ) ;
void	DG_DmaSkipBuffer( int which ) ;
int	DG_DmaCheckEnd( void ) ;
void	*DG_OpenDmaTask( int type, void *addr, int size ) ;
int	DG_OpenDmaTaskBounded( int type, void *addr, int size, GS_QWORD **payloadEnd ) ;
int	DG_CloseDmaTaskBounded( int failed ) ;
int	DG_CloseRawDmaTaskBounded( int failed ) ;
void	DG_CloseDmaTask( void ) ;
void	*DG_ResizePacketMemory( int size ) ;
void	*DG_OpenDmaPacketArea( void ) ;
void	DG_CloseDmaPacketArea( void *addr ) ;
void	DG_DumpDmaStatus( void ) ;
void	DG_SetFogColor( int r, int g, int b ) ;
void	DG_SetFogParam( float near_z, float far_z ) ;
void	DG_SetClipParam( float near_z, float far_z ) ;
void	DG_DmaStart( int which ) ;
void	DG_DmaClear( int which ) ;
void	DG_DmaSkip( int which ) ;
void	DG_InitFrameSystem( void ) ;
void	DG_InitFrameHook( int unused ) ;
void	DG_StartFrame( void ) ;
void	DG_EndFrame( void ) ;
void	DG_MakeCameraMatrix( FMATRIX *mat, FVECTOR const *from, FVECTOR const *to ) ;
void	DG_SaveDrawEnv( DG_DRAWENV const *env ) ;
void	DG_RestoreDrawEnv( DG_DRAWENV *env ) ;
int	DG_PackDrawEnv( GS_QWORD *dst, DG_DRAWENV const *env, int mode ) ;
void	GS_BuildDrawEnv( DG_DRAWENV *env, GS_RENDER_CONTEXT const *ctx, int page ) ;
void	DG_SetDrawEnvFramePage( DG_DRAWENV *env, int page ) ;
void	DG_ResetDrawEnv( DG_DRAWENV *env ) ;
void	DG_SetDrawEnvFrame( DG_DRAWENV *env, u_long64 data ) ;
void	DG_SetDrawEnvZBuf( DG_DRAWENV *env, u_long64 data ) ;
void	DG_SetDrawEnvXYOffset( DG_DRAWENV *env, u_long64 data ) ;
void	DG_SetDrawEnvScissor( DG_DRAWENV *env, u_long64 data ) ;
void	DG_SetDrawEnvPrmodecont( DG_DRAWENV *env, u_long64 data ) ;
void	DG_SetDrawEnvColclamp( DG_DRAWENV *env, u_long64 data ) ;
void	DG_SetDrawEnvTest( DG_DRAWENV *env, u_long64 data ) ;
void	DG_SetDrawEnvPabe( DG_DRAWENV *env, u_long64 data ) ;
void	DG_SetDrawEnvTexa( DG_DRAWENV *env, u_long64 data ) ;
void	DG_SetDrawEnvDthe( DG_DRAWENV *env, u_long64 data ) ;
void	DG_SetDrawEnvDimx( DG_DRAWENV *env, u_long64 data ) ;

void	DG_FrameStartAct( void *work ) ;
void	DG_FrameEndAct( void *work ) ;
void	DG_ResetSystem( void ) ;
void	DG_StartDaemon( void ) ;
void	DG_VramClear( void ) ;
void	DG_SetDisplayOffset( int x, int y, int flag ) ;
void	DG_SyncFrame( void *work ) ;
int	sceGsSetDefClear( sceGsClear *clear, short ztst, short x, short y, short w, short h,
		u_char r, u_char g, u_char b, u_char a, u_int z ) ;

void	VIF_StreamInit( DG_VIF_STREAM *state, void const *src, int remaining_qwc ) ;
void	VIF_WaitStreamDma( DG_VIF_STREAM *state ) ;
int	VIF_StreamReadQwc( DG_VIF_STREAM *state, GS_QWORD *dst, int count ) ;
void	DG_InitTextureCache( void ) ;
int	DG_LoadInitTriBuf( void *buf, int code, DG_TEXTURE_LIST *list, u_int size ) ;
int	DG_LoadInitTri( void *buf, int code, u_int size ) ;
void	*DG_FreeTextureCache( void *buf ) ;
void	DG_SetTextureTmpClut( int which ) ;
void	DG_ResetTextureTmpClut( void ) ;
DG_TEX	*DG_GetTexture( u_int code ) ;
DG_TEX	*DG_GetTexture2( u_int tri_code, u_int code ) ;
DG_TEXTURE_LIST	*DG_GetTextureList( u_int code ) ;
void	*DG_MakeLoadImagePacket( void *tag_addr, int fmt, int width, int height,
		int vram_addr, int vram_width, void *tex_addr ) ;
void	*DG_MakeMoveImagePacket( void *tag_addr,
		int dst_addr, int dst_width, int dst_fmt, int dst_x, int dst_y,
		int src_addr, int src_width, int src_fmt, int src_x, int src_y,
		int width, int height, int dir ) ;
int	DG_IndexTextureObject( int id ) ;
void	DG_GetTexelInfo( int *width, int *height, int *offset_x, int *offset_y, DG_TEX *tex ) ;
DG_TEX_MOVEREPLACE	*DG_MakeMoveReplacePacket( int tri_code, int dst_tex_id, int src_tex_id ) ;
void	DG_SetNewTextureBuffer( int tri_code, DG_TEX *tex,
		u_long64 offset, int mode ) ;
void	DG_MakeMipmap( DG_MIPMAP *mipmap ) ;
void	DG_SetMipmapLodParam( DG_MIPMAP *mipmap, float screen ) ;
void	LoadImageTriTextureData( DG_TEXTURE_LIST *tex_list, int init_flag ) ;
void	TEX_ConvertAndStream( GS_RENDER_CONTEXT *ctx, u_int pass ) ;

extern GS_RENDER_CONTEXT	*CAM_DirtyListHead ;
#define GS_ActiveRenderContexts	CAM_DirtyListHead

int	SetEvmInitPacket( void *tag_addr, GS_RENDER_CONTEXT *ctx, int flag ) ;
int	DG_WriteTexVariantPacketA( void *tag_addr, int variant ) ;
int	DG_WriteTexVariantPacketB( void *tag_addr, int variant ) ;
void	GS_DrawListA( GS_RENDER_CONTEXT *ctx, u_int pass ) ;
void	GS_DrawListB( GS_RENDER_CONTEXT *ctx, u_int pass ) ;
void	GS_DrawListC( GS_RENDER_CONTEXT *ctx, u_int pass ) ;
void	GS_DrawListD( GS_RENDER_CONTEXT *ctx, u_int pass ) ;

void	GS_UpdateModelList( int pass ) ;
GS_RENDER_CONTEXT	*GS_CreateModelInstance( int x0, int y0, int x1, int y1, int index, int sceneId, int layer, int renderMask ) ;
void	GS_FreeModelInstance( GS_RENDER_CONTEXT *ctx ) ;
void	GS_InsertModelSorted( GS_RENDER_CONTEXT *ctx ) ;
void	GS_RemoveModelSorted( GS_RENDER_CONTEXT *ctx ) ;
void	GS_AddCurrentGroup( GS_RENDER_CONTEXT *ctx, u_int groups ) ;
void	GS_DeleteCurrentGroup( GS_RENDER_CONTEXT *ctx, u_int groups ) ;
FMATRIX	*GS_GetViewMatrix( GS_RENDER_CONTEXT *ctx ) ;
FMATRIX	*GS_GetInvMatrix( GS_RENDER_CONTEXT *ctx ) ;
FMATRIX	*GS_GetNearProjMatrix( GS_RENDER_CONTEXT *ctx ) ;
FMATRIX	*GS_GetClipTestMatrix( GS_RENDER_CONTEXT *ctx ) ;
void	GS_SetModelFields( GS_RENDER_CONTEXT *ctx, u_int clearColor, float modelFieldA, float modelFieldB ) ;
void	GS_SetModelFogRange( GS_RENDER_CONTEXT *ctx, float nearValue, float farValue ) ;
void	GS_SetModelExtra( GS_RENDER_CONTEXT *ctx, u_int value ) ;
void	GS_SubmitPackedQuad( void *loadPacket, int destBase, int destWidth, int psm, int x, int y, int width, int height, void *source ) ;
void	GS_BuildBorderPacket( GS_RENDER_CONTEXT *ctx, int pass ) ;
void	TEX_ConfigureStream( GS_RENDER_CONTEXT *ctx, void *storeAddress,
		int pixelMode, int resolution, int destX, int destY,
		int destWidth, int destHeight, u_int setupFlags ) ;

extern GS_QWORD const	GS_MaterialPacketHeader ;
extern GS_QWORD		*GS_MaterialPacketCursorA ;
extern GS_QWORD		*GS_MaterialPacketCursorB ;
extern GS_QWORD		*GS_MaterialPacketCursorC ;
int	DG_WriteObjsPacketInit( GS_QWORD *dst, GS_RENDER_CONTEXT *ctx, int pass ) ;
int	DG_WriteObjsPacketInit2( GS_QWORD *dst, GS_RENDER_CONTEXT *ctx, int pass ) ;
int	DG_WriteObjsPacketInit_MakeShadow( GS_QWORD *dst, GS_RENDER_CONTEXT *ctx, int pass ) ;
int	DG_WriteObjsPacketInit_MakeSpot( GS_QWORD *packet, GS_RENDER_CONTEXT *ctx ) ;
int	DG_WriteObjsPacketInit_WriteShadow( GS_QWORD *packet ) ;
int	DG_WriteObjsPacketInit_MakeShadowMask( GS_QWORD *packet, GS_QWORD const *source ) ;
int	DG_WriteObjsPacketInit_CoverShadow( GS_QWORD *dst, GS_RENDER_CONTEXT *ctx, int pass ) ;
int	DG_WriteObjsPacketEnd( void *tag_addr ) ;
int	DG_WriteTextureChangePacks( void *tag_addr, void *tex_packet ) ;
int	DG_WriteTextureChangePacks2( void *tag_addr, DG_TEXTURE_LIST *tex_list, int which ) ;
int	GS_CopyPacketBlock( GS_QWORD *dst, GS_QWORD const *src ) ;
int	DG_WriteFogChangePacks( void *tag_addr, int fogcol ) ;
int	DG_WriteRasterMaskPacks( void *tag_addr, int mask ) ;
int	DG_WriteMipmapSettingPacks( void *tag_addr, DG_MIPMAP *mipmap ) ;
int	DG_WriteTextureFlushPacks( void *tag_addr ) ;

DG_DMAPACK	*DG_MakeDmapack2( int flag, int phase, int priority ) ;
void	DG_FreeDmapack( DG_DMAPACK *dmapack ) ;
int	DG_QueueDmapack( DG_DMAPACK *dmapack, int cameraId ) ;
void	DG_DequeueDmapack( DG_DMAPACK *dmapack ) ;
void	DG_DmapackChanl( GS_RENDER_CONTEXT *ctx, int which, int phase ) ;
void	*DG_SetDmapackWindow( void *addr, int x, int y, int width, int height ) ;
void	*DG_SetDmapackViewMapping( void *addr, float x0, float y0, float x1, float y1 ) ;
void	*DG_SetDmapackEnd( void *addr ) ;
void	*DG_SetDmapackTex( void *addr, DG_TEX *tex ) ;
void	*DG_SetDmapackAlpha( void *addr, u_long64 alpha ) ;
void	*DG_SetDmapackBox( void *addr, u16 x0, u16 y0, u16 x1, u16 y1, u32 rgba ) ;
void	*DG_SetDmapackSprt( void *addr, u16 x0, u16 y0, u16 x1, u16 y1,
		u16 u0, u16 v0, u16 u1, u16 v1, u32 rgba ) ;
void	*DG_SetDmapackRSprt( void *addr,
		u16 x0, u16 y0, u16 x1, u16 y1,
		u16 x2, u16 y2, u16 x3, u16 y3,
		u16 u0, u16 v0, u16 u1, u16 v1, u32 rgba ) ;
void	*DG_SetDmapackLineStrip( void *addr, int count ) ;
void	*DG_SetDmapackTriangleStrip( void *addr, int count ) ;
void	*DG_SetDmapackVertex( void *addr, u16 x, u16 y,
		u16 u, u16 v, u32 rgba ) ;

extern int	Vu1DrawPrim2_Func[ 10 ] ;
int	DG_WritePrimPacks( GS_MESH_ROW *packet, void *addr, int which,
			   GS_QWORD const *extra, int extraCount ) ;
void	DG_Prim2Chanl( GS_RENDER_CONTEXT *ctx, int which ) ;

GS_MESH_PART	*GS_CreateMeshPart( u_int flags, int rows, int cols ) ;
GS_MESH_PART	*GS_CreateMeshPartSimple( u_int flags, int count ) ;
void	GS_FreeMeshPart( GS_MESH_PART *part ) ;
void	TEX_BindMeshTexture( GS_MESH_PART *part, DG_TEX const *texture ) ;
void	*TEX_UnpackMeshTextureBlock( GS_MESH_PART *part, void *srcBlob ) ;
void	GS_InitMeshPartRows( GS_MESH_PART *part, FVECTOR *vertex0, FVECTOR *vertex1, void *attribute0, void *attribute1 ) ;
void	GS_InitMeshPartRowsClamped( GS_MESH_PART *part, FVECTOR *vertex0, FVECTOR *vertex1, void *attribute0, void *attribute1 ) ;
void	GS_AttachMeshPart( GS_MESH_PART *part, GS_MESH_PART *newPart ) ;
void	TEX_AcquireTexturePage( GS_MESH_PART *part, u_short frame ) ;
void	TEX_ReleaseTexturePage( GS_MESH_PART *part ) ;
void	DG_MakeSkinSortListPrim( GS_MESH_ROW *packet, int raise ) ;
void	DG_SortSkinListPrims( void ) ;
int	DG_WriteSkinPrimPacks( GS_MESH_ROW *packet, GS_QWORD *addr, int which,
			       GS_QWORD const *extra, int extraCount ) ;

int	GS_BuildMaterialStatePacket( GS_QWORD *dst, GS_RENDER_CONTEXT *ctx, int pass ) ;
void	GS_DrawSkinnedObjectsTail( GS_RENDER_CONTEXT *ctx, u_int pass ) ;
void	AN_JointBoundsAccumulate( GS_MESH_ROW *row ) ;
void	AN_JointBoundsAccumulateOne( GS_MESH_ROW *row ) ;
int	COL_ClipBoundsFast( FMATRIX const *matrix, FVECTOR const *bounds ) ;
void	GS_DrawSkinnedObjects( GS_RENDER_CONTEXT *ctx, int pass ) ;
int	VIF_BuildHeaderA( GS_QWORD *out, GS_RENDER_CONTEXT *ctx ) ;
int	VIF_BuildUnpackChain( GS_QWORD *out, GS_STATIC_OBJECT const *object ) ;
u_int	VIF_BuildUnpackBlock( GS_QWORD *out, void const *src, u_int qwc ) ;
void	GS_DrawStaticObjects( GS_RENDER_CONTEXT *ctx, u_int pass ) ;
int	COL_ClipJudge( FMATRIX const *matrix, FVECTOR const *bounds,
		       FVECTOR const *scale, int checkFlag ) ;
int	VIF_BuildHeaderB( GS_QWORD *out, GS_RENDER_CONTEXT *ctx ) ;
void	VIF_PatchChainTail( GS_QWORD *chain ) ;
void	VIF_InitHeaderTemplate( GS_QWORD *chain ) ;
void	GS_DrawSkinnedObject( GS_RENDER_OBJECT *object ) ;

void	DG_PatchChanl( GS_RENDER_CONTEXT *ctx, int which ) ;
GS_RENDER_OBJECT	*GS_CreateRenderObject( u_int flags, int jointCount, int matrixCount ) ;
void	GS_DestroyRenderObject( GS_RENDER_OBJECT *object ) ;
void	GS_ComputeObjectBounds( GS_RENDER_OBJECT *object ) ;
void	GS_RegisterRenderObject( GS_RENDER_OBJECT *object, short category ) ;
void	VIF_LoadVu0ClipProgram( void ) ;
void	GS_CullBoundsNode( GS_BOUND *node, FMATRIX const *clipMatrix, FVECTOR const *scale ) ;
void	DG_ScreenChanl( GS_RENDER_CONTEXT *ctx, int which ) ;
GS_BOUND	*COL_AllocBound( int type, u_int flags, int count ) ;
void	COL_FreeBound( GS_BOUND *bound ) ;
void	COL_LinkBound( GS_BOUND *bound, int frame ) ;
void	COL_UnlinkBound( GS_BOUND *bound ) ;
void	COL_AppendBoundChild( GS_BOUND *parent, GS_BOUND *child ) ;
void	COL_RemoveBoundChild( GS_BOUND *parent, GS_BOUND *child ) ;
float	COL_TestBoundExtent( FMATRIX const *clipMatrix, FMATRIX const *local, FVECTOR const *bound ) ;
int	VIF_BuildFrameSetupPacket( GS_QWORD *out, GS_RENDER_CONTEXT *ctx ) ;

#include "skin_draw.h"

void	AN_DrawBoneChainList( GS_RENDER_CONTEXT *ctx, u_int pass ) ;
void	AN_DrawSharedBoneList( GS_RENDER_CONTEXT *ctx, u_int pass ) ;
void	GS_DrawSkinnedModels( GS_RENDER_CONTEXT *ctx, u_int pass ) ;
void	GS_DrawSkinnedPass( GS_RENDER_CONTEXT *ctx, u_int pass ) ;

void	GS_BeginPacket( GS_QWORD *base, u_int flags ) ;
GS_QWORD	*GS_EndPacket( void ) ;
void	GS_AddPacketData( u_long64 reg, u_long64 value ) ;
GS_QWORD	*GS_BuildSpriteBatchHeader( GS_QWORD *packet ) ;
GS_QWORD	*GS_DrawFilterQuad( GS_QWORD *base, GS_RENDER_CONTEXT const *ctx ) ;
GS_QWORD	*GS_DrawQuad512( GS_QWORD *base, int x, int y, int width, int height,
		int u, int v, int uWidth, int vHeight ) ;
GS_QWORD	*GS_DrawQuad512Dither( GS_QWORD *base, int x, int y, int width, int height,
		int u, int v, int uWidth, int vHeight ) ;
GS_QWORD	*GS_DrawQuad256( GS_QWORD *base, int x, int y, int width, int height,
		int u, int v, int uWidth, int vHeight ) ;
GS_QWORD	*GS_DrawQuad256Dither( GS_QWORD *base, int x, int y, int width, int height,
		int u, int v, int uWidth, int vHeight ) ;
GS_QWORD	*GS_DrawQuad128( GS_QWORD *base, int x, int y, int width, int height,
		int u, int v, int uWidth, int vHeight ) ;
GS_QWORD	*GS_DrawQuad128Dither( GS_QWORD *base, int x, int y, int width, int height,
		int u, int v, int uWidth, int vHeight ) ;
GS_QWORD	*GS_BuildImageXferTag( GS_QWORD *packet, int srcAddr, int srcWidth, int srcPsm,
		int srcX, int srcY, int width, int height, int direction ) ;

void	GS_RenderModelList( GS_RENDER_CONTEXT *ctx, u_int pass ) ;

#endif
