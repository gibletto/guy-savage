#include <stddef.h>
#include <string.h>

#include "mgs_type.h"
#include "libeft.h"
#include "native_dma_bridge.h"
#include "libgv.h"
#include "libdg.h"

#define EE_SYNC_L()		GS_MEMORY_BARRIER()
#define EE_SYNC_P()		GS_MEMORY_BARRIER()

static inline __attribute__(( always_inline )) float DMA_PackSafeDiv( float numerator, float denominator )
{
	return numerator / denominator ;
}

#define FX_PKSTAGE_ADDR			( GS_SCRATCHPAD_BASE + 0x020 )

#define FX_PkStage				( ( void * )FX_PKSTAGE_ADDR )

typedef struct _DMA_COMPILER_STATE {
	u_char	*returnAddress[ 3 ] ;
	size_t	callDepth ;
	bool	textureEnabled ;
	u_char	stripMode ;
	u_int	spriteEntry ;
	u_int	stripEntry ;
} DMA_COMPILER_STATE ;

static DMA_COMPILER_STATE DMA_Compiler ;

#define FX_PKTBUF_A_CAPACITY	0x1ee

#define FX_DMATAG_CNT0			0x10000000u
#define FX_DMATAG_CNT1			0x10000001u
#define FX_DMATAG_CNT2			0x10000002u
#define FX_DMATAG_CNT3			0x10000003u
#define FX_DMATAG_CNT4			0x10000004u
#define FX_DMATAG_CNT8			0x10000008u
#define FX_DMATAG_CNT9			0x10000009u
#define FX_DMATAG_CNT12		0x1000000cu

#define GS_GIFTAG_SPRITE_HEADER	GS_GIF_TAG( 1, 1, 0, 0, GS_GIF_FLG_PACKED, 1 )
#define FX_GIFTAG_AD2			GS_GIF_TAG( 2, 1, 0, 0, GS_GIF_FLG_PACKED, 1 )

#define FX_VIF_STCYCL_1_1		GS_VIF_CODE( 0x0101, 0, GS_VIF_CMD_STCYCL, 0 )
#define FX_VIF_DIRECTHL( _qwc )	GS_VIF_CODE( (_qwc), 0, GS_VIF_CMD_DIRECTHL, 0 )

#define GS_GIFTAG_10Q_FOOTER	0x14000123u

#define FX_ASPECT_FUDGE			0x1.1ef9dcp+0f

#define FX_TEX_ENTRY_STRIDE		400

#define FX_ENDTAG_ADDR_WORD		0x11000000u

#define FX_CMD_COUNT			30
#define FX_CMD_END			29

#define FX_PACKET_CODE_LINE		0x00000016u
#define FX_PACKET_CODE_FLAT2		0x0000027bu
#define FX_PACKET_CODE_COLOR3	0x00000094u
#define FX_PACKET_CODE_COLOR4	0x0000009du
#define FX_PACKET_CODE_FLOAT1	0x000000e5u
#define FX_PACKET_CODE_TRANSFORM	0x000000edu
#define FX_PACKET_CODE_CLIP		0x000000ffu
#define FX_PACKET_CODE_VIEWPORT	0x00000108u
#define FX_PACKET_CODE_FLOAT2	0x00000111u
#define FX_PACKET_CODE_WORD		0x0000012eu
#define FX_PACKET_EOP			0x14000000u

#define FX_GIFTAG_COLOR2		0x6d048000u
#define FX_GIFTAG_COLOR3		0x6d068000u
#define FX_GIFTAG_VIEWPORT		0x6c028000u
#define FX_GIFTAG_PARAM1		0x64018000u
#define FX_GIFTAG_PARAM2		0x64028000u
#define FX_GIFTAG_PARAM3		0x64038000u
#define FX_GIFTAG_WORD			0x6e01c000u

#define FX_FRAME_BASE			0x00080000u
#define FX_FRAME_ALT			0x00082000u
#define FX_FRAME_MASK_ALT		49
#define FX_ZBUF_BASE			0x31000000u
#define FX_XYOFFSET_X_BASE		0x7000
#define FX_XYOFFSET_Y_BASE		0x7200
#define FX_TEX1_MODE_OFF		1
#define FX_TEX1_MODE_ON			97

typedef struct _DMA_CMD_PRESET {
	u_char	opcode ;
	u_char	reserved01[ 3 ] ;
	s32		mode ;
} DMA_CMD_PRESET ;

typedef struct _DMA_CMD_BYTEPARAM {
	u_char	opcode ;
	u_char	value ;
	u_char	reserved02[ 2 ] ;
} DMA_CMD_BYTEPARAM ;

typedef struct _DMA_CMD_EFFECT {
	u_char	opcode ;
	u_char	reserved01[ 3 ] ;
	u32		texId ;
} DMA_CMD_EFFECT ;

typedef struct _DMA_COLOR_XY {
	u32		rgba ;
	u16		x, y ;
} DMA_COLOR_XY ;

typedef struct _DMA_CMD_COLOR2 {
	u_char			opcode ;
	u_char			reserved01[ 3 ] ;
	DMA_COLOR_XY	vertex[ 2 ] ;
} DMA_CMD_COLOR2 ;

typedef struct _DMA_CMD_COLOR3 {
	u_char			opcode ;
	u_char			reserved01[ 3 ] ;
	DMA_COLOR_XY	vertex[ 3 ] ;
} DMA_CMD_COLOR3 ;

typedef struct _DMA_CMD_FLAT2 {
	u_char	opcode ;
	u_char	reserved01[ 3 ] ;
	u32		rgba ;
	u16		x0, y0, x1, y1 ;
} DMA_CMD_FLAT2 ;

typedef struct _DMA_CMD_TEX2 {
	u_char	opcode ;
	u_char	reserved01[ 3 ] ;
	u32		rgba ;
	u16		field[ 8 ] ;
} DMA_CMD_TEX2 ;

typedef struct _DMA_CMD_WORD {
	u_char	opcode ;
	u_char	reserved01[ 3 ] ;
	u32		value ;
} DMA_CMD_WORD ;

typedef struct _DMA_CMD_BRANCH {
	u_char	opcode ;
	u_char	reserved01[ 3 ] ;
	u_char	*target ;
} DMA_CMD_BRANCH ;

typedef char DMA_CMD_BRANCH_size_check[
	sizeof( DMA_CMD_BRANCH ) == 2 * sizeof( void * ) ? 1 : -1 ] ;

typedef struct _DMA_CMD_FLOAT4 {
	u_char	opcode ;
	u_char	reserved01[ 3 ] ;
	float	value[ 4 ] ;
} DMA_CMD_FLOAT4 ;

typedef struct _DMA_CMD_FLOAT2 {
	u_char	opcode ;
	u_char	reserved01[ 3 ] ;
	float	value[ 2 ] ;
} DMA_CMD_FLOAT2 ;

typedef struct _DMA_CMD_FLOAT1 {
	u_char	opcode ;
	u_char	reserved01[ 3 ] ;
	float	value ;
} DMA_CMD_FLOAT1 ;

typedef struct _DMA_CMD_SHORT4 {
	u_char	opcode ;
	u_char	reserved01[ 3 ] ;
	u16		value[ 4 ] ;
} DMA_CMD_SHORT4 ;

typedef struct _DMA_CMD_SHORT2 {
	u_char	opcode ;
	u_char	reserved01[ 3 ] ;
	short	x, y ;
} DMA_CMD_SHORT2 ;

typedef struct _DMA_CMD_U64 {
	u_char	opcode ;
	u_char	reserved01[ 3 ] ;
	u32		lo, hi ;
} DMA_CMD_U64 ;

typedef struct _DMA_CMD_VIEWPORT {
	u_char	opcode ;
	u_char	reserved01[ 3 ] ;
	u16		x, y, width, height ;
} DMA_CMD_VIEWPORT ;

typedef struct _DMA_STRIP_VERTEX {
	u32		reserved00 ;
	u32		rgba ;
	u16		field[ 4 ] ;
} DMA_STRIP_VERTEX ;

typedef struct _DMA_CMD_STRIP {
	u_char			opcode ;
	u_char			reserved01[ 3 ] ;
	s32				count ;
	DMA_STRIP_VERTEX	vertex[ 1 ] ;
} DMA_CMD_STRIP ;

typedef struct _FX_CMD_SPRITE {
	u_char	opcode ;
	u_char	reserved01[ 3 ] ;
	u32		width ;
	u32		height ;
	u16		vramAddr64 ;
	u16		vramWidth64 ;
	u16		format ;
	u_char	reserved12[ 2 ] ;
	void		*image ;
} FX_CMD_SPRITE ;

typedef struct _DG_DMAPACK_TEX_COMMAND {
	u_char		opcode ;
	u_char		reserved01[ 3 ] ;
	DG_TEX		*texture ;
} DG_DMAPACK_TEX_COMMAND ;

typedef struct _FX_PACKET_HEADER {
	u32	tag ;
	u32	reserved04 ;
	u32	reserved08 ;
	u32	giftag ;
} FX_PACKET_HEADER ;

typedef struct _FX_PACKET_VERTEX {
	u16		field0, field1, field2, field3 ;
	u_long64	rgba ;
} FX_PACKET_VERTEX ;

typedef struct _FX_PACKET_FOOTER {
	u32	tag ;
	u32	reserved04, reserved08, reserved0c ;
} FX_PACKET_FOOTER ;

typedef struct _FX_PACKET_CONTROL_FOOTER {
	u32	reserved00, reserved04, reserved08 ;
	u32	tag ;
} FX_PACKET_CONTROL_FOOTER ;

typedef struct _FX_PACKET_COLOR2 {
	FX_PACKET_HEADER	header ;
	FX_PACKET_VERTEX	vertex[ 2 ] ;
	FX_PACKET_FOOTER	footer ;
} FX_PACKET_COLOR2 ;

typedef struct _FX_PACKET_COLOR3 {
	FX_PACKET_HEADER	header ;
	FX_PACKET_VERTEX	vertex[ 3 ] ;
	FX_PACKET_FOOTER	footer ;
} FX_PACKET_COLOR3 ;

typedef struct _FX_PACKET_COLOR4 {
	FX_PACKET_HEADER	header ;
	FX_PACKET_VERTEX	triangle0[ 3 ] ;
	FX_PACKET_FOOTER	bridge ;
	FX_PACKET_VERTEX	triangle1[ 3 ] ;
	FX_PACKET_FOOTER	footer ;
} FX_PACKET_COLOR4 ;

typedef struct _FX_PACKET_PARAM2 {
	FX_PACKET_HEADER	header ;
	float				value0, value1 ;
	u32				reserved18 ;
	u32				footer ;
} FX_PACKET_PARAM2 ;

typedef struct _FX_PACKET_CLIP {
	FX_PACKET_HEADER	header ;
	float				scale_x, scale_y, offset_x, offset_y ;
	FX_PACKET_CONTROL_FOOTER	footer ;
} FX_PACKET_CLIP ;

typedef struct _FX_PACKET_VIEWPORT {
	FX_PACKET_HEADER	header ;
	float				half_width, half_height, depth ;
	u32				reserved1c ;
	float				x, y, far_z ;
	u32				reserved2c ;
	FX_PACKET_CONTROL_FOOTER	footer ;
} FX_PACKET_VIEWPORT ;

typedef struct _FX_PACKET_TRANSFORM {
	FX_PACKET_HEADER	header ;
	float				x, y, sin_scale, cos_scale ;
	float				scale ;
	u32				reserved24 ;
	u32				footer ;
	u32				reserved2c ;
} FX_PACKET_TRANSFORM ;

typedef struct _FX_PACKET_WORD {
	FX_PACKET_HEADER	header ;
	u32				value, footer, reserved18, reserved1c, reserved20 ;
} FX_PACKET_WORD ;

typedef struct _FX_AD_PACKET3 {
	u32			tag, reserved04, word08, word0c ;
	u_long64	giftag, regs ;
	u_long64	data, reg ;
} FX_AD_PACKET3 ;

typedef struct _FX_AD_PACKET4 {
	u32			tag, reserved04, word08, word0c ;
	u_long64	giftag, regs ;
	u_long64	data0, reg0 ;
	u_long64	data1, reg1 ;
} FX_AD_PACKET4 ;

typedef char DMA_CMD_COLOR2_size_check[ sizeof( DMA_CMD_COLOR2 ) == 0x14 ? 1 : -1 ] ;
typedef char DMA_CMD_COLOR3_size_check[ sizeof( DMA_CMD_COLOR3 ) == 0x1c ? 1 : -1 ] ;
typedef char DMA_CMD_FLAT2_size_check[ sizeof( DMA_CMD_FLAT2 ) == 0x10 ? 1 : -1 ] ;
typedef char DMA_CMD_TEX2_size_check[ sizeof( DMA_CMD_TEX2 ) == 0x18 ? 1 : -1 ] ;
typedef char DMA_STRIP_VERTEX_size_check[ sizeof( DMA_STRIP_VERTEX ) == 0x10 ? 1 : -1 ] ;
typedef char FX_PACKET_COLOR4_size_check[ sizeof( FX_PACKET_COLOR4 ) == 0x90 ? 1 : -1 ] ;

static u32 DG_PrivilegeMode ;
static u32 FX_LastEffectTexId ;

typedef struct _DG_DMAPACK_CALLPAIR {
	u32		tag0 ;
	void	*addr0 ;
	u32		vif0 ;
	u32		vif1 ;
	u32		tag1 ;
	void	*addr1 ;
	u32		vif2 ;
	u32		vif3 ;
} DG_DMAPACK_CALLPAIR ;

typedef char DG_DMAPACK_CALLPAIR_size_check[
	sizeof( DG_DMAPACK_CALLPAIR ) == 0x10 + 4 * sizeof( void * ) ? 1 : -1 ] ;

typedef struct _DG_DMAPACK_NULL_TEX_PACKET {
	u32		tag ;
	u_char	reserved04[ 4 ] ;
	u32		reserved08 ;
	u32		giftag ;
} DG_DMAPACK_NULL_TEX_PACKET ;

typedef struct _DG_DMAPACK_TEX_PACKET {
	u32			tag ;
	u_char		reserved04[ 4 ] ;
	u32			reserved08 ;
	u32			giftag ;
	DG_TEX_TRANS	texTrans ;
	u32			footerTag ;
	u32			reserved94 ;
	u32			reserved98 ;
	u32			reserved9c ;
} DG_DMAPACK_TEX_PACKET ;

typedef struct _FX_SPRITE_TAG_PATCH {
	u_char	reserved00[ 8 ] ;
	u32		tag ;
} FX_SPRITE_TAG_PATCH ;

typedef struct _FX_SYNC_TRAILER {
	u32			tag ;
	u_char		reserved04[ 4 ] ;
	u32			word08 ;
	u32			word0c ;
	u_long64	giftag ;
	u_long64	word18 ;
	u_long64	word20 ;
	u_long64	word28 ;
} FX_SYNC_TRAILER ;

typedef struct _FX_PRESET_RECORD {
	u32			tag ;
	u_char		reserved04[ 4 ] ;
	u32			reserved08 ;
	u32			giftag ;
	DG_TEX_TRANS	body ;
	u32			footerTag ;
	u32			reserved94 ;
	u32			reserved98 ;
	u32			reserved9c ;
} FX_PRESET_RECORD ;

typedef char FX_PRESET_RECORD_size_check[
	sizeof( FX_PRESET_RECORD ) == 0xa0 ? 1 : -1 ] ;
typedef char FX_PRESET_RECORD_body_check[
	offsetof( FX_PRESET_RECORD, body ) == 0x10 ? 1 : -1 ] ;

typedef struct _GS_LINEVERTEX {
	u_char	reserved00[ 4 ] ;
	u32		rgba ;
	u16		s0 ;
	u16		s1 ;
	u16		s2 ;
	u16		s3 ;
} GS_LINEVERTEX ;

typedef struct _GS_LINELIST {
	u_char			reserved00[ 4 ] ;
	s32				count ;
	GS_LINEVERTEX	verts[ 1 ] ;
} GS_LINELIST ;

typedef struct _GS_LINEVERT_OUT {
	u16			s2 ;
	u16			s3 ;
	u16			s0 ;
	u16			s1 ;
	u_long64	rgba ;
} GS_LINEVERT_OUT ;

typedef struct _GS_LINESEG_RECORD {
	u32				tag ;
	u_char			reserved04[ 4 ] ;
	u32				reserved08 ;
	u32				giftag ;
	GS_LINEVERT_OUT	v0 ;
	GS_LINEVERT_OUT	v1 ;
	u32				footerTag ;
	u32				reserved34 ;
	u32				reserved38 ;
	u32				reserved3c ;
} GS_LINESEG_RECORD ;

typedef struct _DG_VU1_WORK {
	FVECTOR	clamp_min ;
	FVECTOR	clamp_max ;
	float	fog_param1, fog_param2, fog_param3, fog_param4 ;
	float	color_clip, poly_alpha, specular_mul, specular_clip ;
	FVECTOR	scale ;
	FVECTOR	offset ;
	float	param1, param2, param3, param4 ;
	FVECTOR	aspect ;
	FMATRIX	pers ;
} DG_VU1_WORK ;

typedef struct _DG_OBJS_INIT_PACKET {
	GS_DMATAG	tag0 ;
	u32			chainTag ;
	u_char		reserved14[ 4 ] ;
	u32			vifStcycl ;
	u32			vifUnpack ;
	DG_VU1_WORK	init_param ;
} DG_OBJS_INIT_PACKET ;

typedef char DG_VU1_WORK_size_check[ sizeof( DG_VU1_WORK ) == 0xc0 ? 1 : -1 ] ;
typedef char DG_VU1_WORK_scale_check[ __builtin_offsetof( DG_VU1_WORK, scale ) == 0x40 ? 1 : -1 ] ;
typedef char DG_VU1_WORK_aspect_check[ __builtin_offsetof( DG_VU1_WORK, aspect ) == 0x70 ? 1 : -1 ] ;
typedef char DG_VU1_WORK_pers_check[ __builtin_offsetof( DG_VU1_WORK, pers ) == 0x80 ? 1 : -1 ] ;
typedef char DG_OBJS_INIT_PACKET_size_check[ sizeof( DG_OBJS_INIT_PACKET ) == 0xe0 ? 1 : -1 ] ;

typedef union _DG_FLOAT_BITS {
	float	value ;
	u32	word ;
} DG_FLOAT_BITS ;

static u_short const DG_EvmProgramsA[ 4 ][ 8 ] = {
	{ 0x3a8, 0x3fa, 0x436, 0x493, 0x4da, 0x54a, 0x586, 0x601 },
	{ 0x3ad, 0x402, 0x440, 0x4a0, 0x4e9, 0x55c, 0x59a, 0x618 },
	{ 0x3a8, 0x3fa, 0x436, 0x493, 0x4da, 0x54a, 0x586, 0x601 },
	{ 0x3ad, 0x402, 0x440, 0x4a0, 0x4e9, 0x55c, 0x59a, 0x618 }
} ;

static u_short const DG_EvmProgramsB[ 4 ][ 8 ] = {
	{ 0x3d3, 0x423, 0x45d, 0x4b8, 0x4fd, 0x56c, 0x5a6, 0x61f },
	{ 0x3d8, 0x42b, 0x467, 0x4c5, 0x50c, 0x57d, 0x5b9, 0x635 },
	{ 0x3d3, 0x3d3, 0x45d, 0x45d, 0x4fd, 0x4fd, 0x5a6, 0x5a6 },
	{ 0x3d8, 0x42d, 0x46b, 0x4cb, 0x514, 0x587, 0x5c5, 0x643 }
} ;

#define DG_EvmTexUvScratch	( ( u_short * )( GS_SCRATCHPAD_BASE + 0x720 ) )

typedef struct _FX_DEFAULT_PACKET {
	GS_DMATAG	program ;
	GS_DMATAG	templateUpload ;
	GS_GIFTAG	primitiveTemplates[ 8 ] ;
	GS_DMATAG	parameterUpload ;
	FVECTOR		vuParameters[ 12 ] ;
} FX_DEFAULT_PACKET ;

typedef char FX_DEFAULT_PACKET_size_check[
	sizeof( FX_DEFAULT_PACKET ) == 23 * sizeof( GS_QWORD ) ? 1 : -1 ] ;

typedef struct _FX_END_TAG {
	u32	tag ;
	u32	reserved04 ;
	u32	addr ;
	u32	reserved0c ;
} FX_END_TAG ;

static void		FX_PkWaitDmac( void ) ;
static void		FX_PkArmChannel8( void ) ;
static void		FX_PkFlush( FX_SPR_RING *ring ) ;
static void		FX_PkAppend( FX_SPR_RING *ring, u_int nqw ) ;
static void		FX_PkAppendSyncTrailer( void ) ;
static u_long64	FX_ExpandColorBytes( u32 rgba ) ;
static void		FX_SetPacketHeader( FX_PACKET_HEADER *header, u32 tag, u32 giftag ) ;
static void		FX_SetPacketFooter( FX_PACKET_FOOTER *footer, u32 tag ) ;
static void		FX_SetPacketVertex( FX_PACKET_VERTEX *vertex,
					u16 field0, u16 field1, u16 field2, u16 field3, u32 rgba ) ;
static float	FX_SinApprox( float value ) ;
static FX_GS_PRESET	*FX_SelectPreset( s32 mode ) ;

static void FX_PkWaitDmac( void )
{
	GS_MEMORY_BARRIER() ;
}

static void FX_PkArmChannel8( void )
{
	FX_PkWaitDmac() ;
}

static void FX_PkFlush( FX_SPR_RING *ring )
{
	FX_PkArmChannel8() ;
	FX_RingFlush( ring ) ;
}

static void FX_PkAppend( FX_SPR_RING *ring, u_int nqw )
{
	FX_RingAppend( ring, FX_PkStage, nqw ) ;
}

static void FX_PkAppendSyncTrailer( void )
{
	FX_SYNC_TRAILER	*rec ;

	rec = ( FX_SYNC_TRAILER * )FX_PkStage ;
	rec->tag    = FX_DMATAG_CNT2 ;
	rec->word08 = FX_DMATAG_CNT0 ;
	rec->word0c = FX_VIF_DIRECTHL( 2 ) ;
	rec->giftag = GS_GIFTAG_SPRITE_HEADER ;
	rec->word18 = 0xe ;
	rec->word20 = 0 ;
	rec->word28 = 0x3f ;
	FX_PkAppend( FX_PKTBUF_A, 3 ) ;
}

static u_long64 FX_ExpandColorBytes( u32 rgba )
{
	u_long64	out ;
	u_int		i ;

	out = 0 ;
	for( i = 0 ; i < 4 ; i++ ){
		out |= ( u_long64 )( ( rgba >> ( i * 8 ) ) & 0xff ) << ( i * 16 ) ;
	}
	return out ;
}

static void FX_SetPacketHeader( FX_PACKET_HEADER *header, u32 tag, u32 giftag )
{
	header->tag = tag ;
	header->reserved08 = 0 ;
	header->giftag = giftag ;
}

static void FX_SetPacketFooter( FX_PACKET_FOOTER *footer, u32 tag )
{
	footer->tag = tag | FX_PACKET_EOP ;
	footer->reserved04 = 0 ;
	footer->reserved08 = 0 ;
	footer->reserved0c = 0 ;
}

static void FX_SetPacketVertex( FX_PACKET_VERTEX *vertex,
	u16 field0, u16 field1, u16 field2, u16 field3, u32 rgba )
{
	vertex->field0 = field0 ;
	vertex->field1 = field1 ;
	vertex->field2 = field2 ;
	vertex->field3 = field3 ;
	vertex->rgba = FX_ExpandColorBytes( rgba ) ;
}

static float FX_SinApprox( float value )
{
	float	squared, cubed, fifth, seventh, ninth, result ;

	squared = value * value ;
	cubed = value * squared ;
	fifth = cubed * squared ;
	seventh = fifth * squared ;
	ninth = seventh * squared ;

	result = value + cubed * -0.16666657f + fifth * 0x1.110e7cp-7f +
		seventh * -0.00019807414f + ninth * 0.000002601887f ;
	return result ;
}

void DG_DmapackChanl( GS_RENDER_CONTEXT *ctx, int which, int phase )
{
	GS_SCENE_BUCKET			*queue ;
	DG_DMAPACK				*dmapack ;
	DG_DMAPACK				*next ;
	DG_DMAPACK_CALLPAIR		*call ;
	u32						shiftAmt ;
	s32						remaining ;
	s32						nqw ;
	int						started ;
	long					skipDefault ;
	int						nativeConverted ;

	skipDefault = 0 ;
	started = FALSE ;
	nativeConverted = TRUE ;

	queue = &ctx->scene->lists[ GS_SCENE_LIST_DMAPACK_FIRST + phase ] ;
	remaining = queue->count ;
	if( remaining == 0 ){
		return ;
	}

	shiftAmt = ( u32 )ctx->layer ;
	dmapack = ( DG_DMAPACK * )queue->head.next ;

	if( 0 < remaining ){
		next = ( DG_DMAPACK * )dmapack->node.next ;
		if( next != NULL ){
			do {
				if( ( ( dmapack->flag & ( DG_DMAPACK_INVISIBLE0 << ( shiftAmt & 0x1f ) ) ) == 0 ) &&
				    ( ( ctx->layer != 4 ) || ( DG_PrivilegeMode == 0 ) ||
				      ( ( dmapack->flag & DG_DMAPACK_PRIVILEGE ) != 0 ) ) ){
					if( !started ){
						started = TRUE ;
						DG_OpenDmaTask( 0, 0, 0 ) ;
						FX_PKTBUF_A->capacity  = FX_PKTBUF_A_CAPACITY ;
						FX_PKTBUF_A->cursor    = ( u_char * )FX_PKTBUF_A + sizeof( *FX_PKTBUF_A ) ;
						FX_PKTBUF_A->mem_base  = ( void * )DG_CurrentDmaAddr ;
						FX_PKTBUF_A->mem_limit = ( void * )DG_CurrentDmaEnd ;
						FX_PKTBUF_A->parity    = 0 ;
						FX_PKTBUF_A->count     = 0 ;
					}
					if( dmapack->command == NULL ){
						call = ( DG_DMAPACK_CALLPAIR * )FX_PkStage ;
						call->tag0 = GS_DMA_TAG( GS_DMA_ID_CALL, 0 ) ;
						if( ( dmapack->flag & DG_DMAPACK_ALT_PACKET ) != 0 ){

							call->addr0 = dmapack->packet[ dmapack->packetSelect ] ;
						}
						else {
							call->addr0 = dmapack->packet[ which ] ;
						}
						call->vif0 = SCE_VIF1_SET_FLUSHA( 0 ) ;
						call->vif1 = 0 ;
						call->tag1 = GS_DMA_TAG( GS_DMA_ID_CALL, 0 ) ;
						call->addr0 = dmapack->packet[ which ] ;
						call->addr1 = ctx->packet[ which ] ;
						call->vif2 = SCE_VIF1_SET_FLUSHA( 0 ) ;
						call->vif3 = 0 ;
						FX_PkAppend( FX_PKTBUF_A, 2 ) ;
						{
							int callbackResult ;

							callbackResult = GS_NativeRenderQueueDmapackCallback(
								dmapack ) ;
							if( callbackResult < 0 ){
								nativeConverted = FALSE ;
							}
							else if( callbackResult == 0 &&
								!GS_NativeRenderQueueDmaPairOwned(
									dmapack->packet[ which ], ctx->packet[ which ],
									dmapack, ( u_int )dmapack->phase,
									( u_int )dmapack->priority, dmapack->flag ) ){
								nativeConverted = FALSE ;
							}
						}
						skipDefault = 0 ;
						next = ( DG_DMAPACK * )dmapack->node.next ;
					}
					else {
						if( !GS_NativeRenderBeginAutoPacket( dmapack,
							( int )skipDefault ) ) nativeConverted = FALSE ;
						DMA_CompilePacket( dmapack->command, skipDefault ) ;
						if( !GS_NativeRenderEndAutoPacket() ) nativeConverted = FALSE ;
						skipDefault = 1 ;
						next = ( DG_DMAPACK * )dmapack->node.next ;
					}
				}
				dmapack = next ;
				remaining-- ;
			} while( ( 0 < remaining ) &&
				( next = ( DG_DMAPACK * )dmapack->node.next, next != NULL ) ) ;
		}
	}

	if( started ){
		nqw = DG_WriteObjsPacketEnd( FX_PkStage ) ;
		FX_PkAppend( FX_PKTBUF_A, nqw ) ;

		if( ( s32 )FX_PKTBUF_A->count > 0 ){
			EE_SYNC_L() ;
			EE_SYNC_P() ;
			FX_PkFlush( FX_PKTBUF_A ) ;
		}

		EE_SYNC_L() ;
		EE_SYNC_P() ;
		FX_PkArmChannel8() ;

		DG_CurrentDmaAddr = ( GS_QWORD * )FX_PKTBUF_A->mem_base ;
		if( nativeConverted ) GS_NativeRenderSuppressNextDmaTask() ;
		DG_CloseDmaTask() ;
	}
}

void *DG_SetDmapackWindow( void *out, int x, int y, int width, int height )
{
	DMA_CMD_SHORT4	*cmd ;

	cmd = ( DMA_CMD_SHORT4 * )out ;
	cmd->opcode = 10 ;
	cmd->value[ 0 ] = x ;
	cmd->value[ 1 ] = y ;
	cmd->value[ 2 ] = width ;
	cmd->value[ 3 ] = height ;
	return cmd + 1 ;
}

void *DG_SetDmapackViewMapping( void *out,
	float x0, float y0, float x1, float y1 )
{
	DMA_CMD_FLOAT4	*cmd ;

	cmd = ( DMA_CMD_FLOAT4 * )out ;
	cmd->opcode = 11 ;
	cmd->value[ 0 ] = x0 ;
	cmd->value[ 1 ] = y0 ;
	cmd->value[ 2 ] = x1 ;
	cmd->value[ 3 ] = y1 ;
	return cmd + 1 ;
}

u_char *GS_WriteCmdType12( u_char *out, float p2, float p3 )
{
	DMA_CMD_FLOAT2	*cmd ;

	cmd = ( DMA_CMD_FLOAT2 * )out ;
	cmd->opcode = 12 ;
	cmd->value[ 0 ] = p2 ;
	cmd->value[ 1 ] = p3 ;
	return out + sizeof( *cmd ) ;
}

u_char *GS_WriteCmdType13( u_char *out, u32 tex_id )
{
	DMA_CMD_EFFECT	*cmd ;

	cmd = ( DMA_CMD_EFFECT * )out ;
	cmd->opcode = 13 ;
	cmd->texId = tex_id ;
	return out + sizeof( *cmd ) ;
}

u_char *GS_WriteCmdType14( u_char *out, u32 width, u32 height,
	int page_x, int page_y, u16 format, void *image )
{
	FX_CMD_SPRITE	*cmd ;

	cmd = ( FX_CMD_SPRITE * )out ;
	cmd->opcode = 14 ;
	cmd->width = width ;
	cmd->height = height ;
	cmd->vramAddr64 = page_x / 64 ;
	cmd->vramWidth64 = page_y / 64 ;
	cmd->format = format ;
	cmd->image = image ;
	return out + sizeof( *cmd ) ;
}

u_char *GS_WriteCmdType15( u_char *out, u32 mode )
{
	DMA_CMD_WORD	*cmd ;

	cmd = ( DMA_CMD_WORD * )out ;
	cmd->opcode = 15 ;
	cmd->value = mode ;
	return out + sizeof( *cmd ) ;
}

void *DG_SetDmapackEnd( void *out )
{
	u_char *command = ( u_char * )out ;
	command[ 0 ] = 29 ;
	return command + 4 ;
}

u_char *GS_WriteCmdType16( u_char *out, float value )
{
	DMA_CMD_FLOAT1	*cmd ;

	cmd = ( DMA_CMD_FLOAT1 * )out ;
	cmd->opcode = 16 ;
	cmd->value = value ;
	return out + sizeof( *cmd ) ;
}

u_char *GS_WriteCmdType26( u_char *out, void *target )
{
	DMA_CMD_BRANCH	*cmd ;

	cmd = ( DMA_CMD_BRANCH * )out ;
	cmd->opcode = 26 ;
	cmd->target = target ;
	return out + sizeof( *cmd ) ;
}

u_char *GS_WriteCmdType27( u_char *out, void *target )
{
	DMA_CMD_BRANCH	*cmd ;

	cmd = ( DMA_CMD_BRANCH * )out ;
	cmd->opcode = 27 ;
	cmd->target = target ;
	return out + sizeof( *cmd ) ;
}

u_char *GS_WriteCmdType28( u_char *out )
{
	out[ 0 ] = 28 ;
	return out + 4 ;
}

u_char *GS_WriteCmdType21( u_char *out, s32 mode )
{
	DMA_CMD_PRESET	*cmd ;

	cmd = ( DMA_CMD_PRESET * )out ;
	cmd->opcode = 21 ;
	cmd->mode = mode ;
	return out + sizeof( *cmd ) ;
}

void *DG_SetDmapackTex( void *out, DG_TEX *texture )
{
	DG_DMAPACK_TEX_COMMAND	*cmd ;

	cmd = ( DG_DMAPACK_TEX_COMMAND * )out ;
	cmd->opcode = 17 ;
	cmd->texture = texture ;
	return cmd + 1 ;
}

void *DG_SetDmapackAlpha( void *out, u_long64 alpha )
{
	DMA_CMD_U64	*cmd ;

	cmd = ( DMA_CMD_U64 * )out ;
	cmd->opcode = 18 ;
	cmd->lo = ( u32 )alpha ;
	cmd->hi = ( u32 )( alpha >> 32 ) ;
	return cmd + 1 ;
}

u_char *GS_WriteCmdType19( u_char *out, u16 p2, u16 p3, int p4, u16 p5 )
{
	DMA_CMD_SHORT4	*cmd ;

	cmd = ( DMA_CMD_SHORT4 * )out ;
	cmd->opcode = 19 ;
	cmd->value[ 0 ] = p2 ;
	cmd->value[ 1 ] = p3 ;
	p4 &= 0xfff ;
	if( ( p4 & 0x800 ) != 0 ){
		p4 |= -0x1000 ;
	}
	cmd->value[ 2 ] = p4 ;
	cmd->value[ 3 ] = p5 ;
	return out + sizeof( *cmd ) ;
}

u_char *GS_WriteCmdType20( u_char *out, u32 value )
{
	DMA_CMD_WORD	*cmd ;

	cmd = ( DMA_CMD_WORD * )out ;
	cmd->opcode = 20 ;
	cmd->value = value ;
	return out + sizeof( *cmd ) ;
}

u_char *GS_WriteCmdType22( u_char *out, u_long64 value )
{
	DMA_CMD_WORD	*cmd ;

	cmd = ( DMA_CMD_WORD * )out ;
	cmd->opcode = 22 ;
	cmd->value = ( u32 )value ;
	return out + sizeof( *cmd ) ;
}

u_char *GS_WriteCmdType23( u_char *out, short x, short y )
{
	DMA_CMD_SHORT2	*cmd ;

	cmd = ( DMA_CMD_SHORT2 * )out ;
	cmd->opcode = 23 ;
	cmd->x = x ;
	cmd->y = y ;
	return out + sizeof( *cmd ) ;
}

u_char *GS_WriteCmdType24( u_char *out, u32 value )
{
	DMA_CMD_WORD	*cmd ;

	cmd = ( DMA_CMD_WORD * )out ;
	cmd->opcode = 24 ;
	cmd->value = value ;
	return out + sizeof( *cmd ) ;
}

u_char *GS_WriteCmdType25( u_char *out, u_char value )
{
	DMA_CMD_BYTEPARAM	*cmd ;

	cmd = ( DMA_CMD_BYTEPARAM * )out ;
	cmd->opcode = 25 ;
	cmd->value = value ;
	return out + sizeof( *cmd ) ;
}

void *DG_SetDmapackBox( void *out, u16 x0, u16 y0,
	u16 x1, u16 y1, u32 rgba )
{
	DMA_CMD_FLAT2	*cmd ;

	cmd = ( DMA_CMD_FLAT2 * )out ;
	cmd->opcode = 4 ;
	cmd->rgba = rgba ;
	cmd->x0 = x0 ;
	cmd->y0 = y0 ;
	cmd->x1 = x1 ;
	cmd->y1 = y1 ;
	return cmd + 1 ;
}

void *DG_SetDmapackSprt( void *out, u16 x0, u16 y0, u16 x1, u16 y1,
	u16 u0, u16 v0, u16 u1, u16 v1, u32 rgba )
{
	DMA_CMD_TEX2	*cmd ;

	cmd = ( DMA_CMD_TEX2 * )out ;
	cmd->opcode = 5 ;
	cmd->rgba = rgba ;
	cmd->field[ 0 ] = u0 ;
	cmd->field[ 1 ] = v0 ;
	cmd->field[ 2 ] = x0 ;
	cmd->field[ 3 ] = y0 ;
	cmd->field[ 4 ] = u1 ;
	cmd->field[ 5 ] = v1 ;
	cmd->field[ 6 ] = x1 ;
	cmd->field[ 7 ] = y1 ;
	return cmd + 1 ;
}

void *DG_SetDmapackRSprt( void *out,
	u16 x0, u16 y0, u16 x1, u16 y1,
	u16 x2, u16 y2, u16 x3, u16 y3,
	u16 u0, u16 v0, u16 u1, u16 v1, u32 rgba )
{
	DG_DMAPACK_RSPRT_COMMAND *cmd = ( DG_DMAPACK_RSPRT_COMMAND * )out ;
	cmd->tag = 6 ;
	cmd->rgba = rgba ;
	cmd->u0 = u0 ;
	cmd->v0 = v0 ;
	cmd->u1 = u1 ;
	cmd->v1 = v1 ;
	cmd->x0 = x0 ;
	cmd->y0 = y0 ;
	cmd->x1 = x1 ;
	cmd->y1 = y1 ;
	cmd->x2 = x2 ;
	cmd->y2 = y2 ;
	cmd->x3 = x3 ;
	cmd->y3 = y3 ;
	return cmd + 1 ;
}

u_char *GS_WriteCmdType2( u_char *out, u16 x0, u16 y0, u32 rgba0,
	u16 x1, u16 y1, u32 rgba1, u16 x2, u16 y2, u32 rgba2 )
{
	DMA_CMD_COLOR3	*cmd ;

	cmd = ( DMA_CMD_COLOR3 * )out ;
	cmd->opcode = 2 ;
	cmd->vertex[ 0 ].rgba = rgba0 ;
	cmd->vertex[ 0 ].x = x0 ;
	cmd->vertex[ 0 ].y = y0 ;
	cmd->vertex[ 1 ].rgba = rgba1 ;
	cmd->vertex[ 1 ].x = x1 ;
	cmd->vertex[ 1 ].y = y1 ;
	cmd->vertex[ 2 ].rgba = rgba2 ;
	cmd->vertex[ 2 ].x = x2 ;
	cmd->vertex[ 2 ].y = y2 ;
	return out + sizeof( *cmd ) ;
}

GS_CMD_TYPE3 *GS_WriteCmdType3( GS_CMD_TYPE3 *out, u16 p2, u16 p3, u32 p4, u16 p5, u16 p6, u32 p7, u16 p8, u16 p9, u32 p10, u16 p11, u16 p12, u32 p13 )
{
	out->tag = 3 ;
	out->p13 = p13 ;
	out->p2 = p2 ;
	out->p3 = p3 ;
	out->p4 = p4 ;
	out->p5 = p5 ;
	out->p6 = p6 ;
	out->p7 = p7 ;
	out->p8 = p8 ;
	out->p9 = p9 ;
	out->p10 = p10 ;
	out->p11 = p11 ;
	out->p12 = p12 ;
	return out + 1 ;
}

u_char *GS_WriteCmdType1( u_char *out, u16 x0, u16 y0, u32 rgba0,
	u16 x1, u16 y1, u32 rgba1 )
{
	DMA_CMD_COLOR2	*cmd ;

	cmd = ( DMA_CMD_COLOR2 * )out ;
	cmd->opcode = 1 ;
	cmd->vertex[ 0 ].rgba = rgba0 ;
	cmd->vertex[ 0 ].x = x0 ;
	cmd->vertex[ 0 ].y = y0 ;
	cmd->vertex[ 1 ].rgba = rgba1 ;
	cmd->vertex[ 1 ].x = x1 ;
	cmd->vertex[ 1 ].y = y1 ;
	return out + sizeof( *cmd ) ;
}

void *DG_SetDmapackLineStrip( void *out, int count )
{
	DMA_CMD_WORD	*cmd ;

	cmd = ( DMA_CMD_WORD * )out ;
	cmd->opcode = 7 ;
	cmd->value = count ;
	return cmd + 1 ;
}

void *DG_SetDmapackTriangleStrip( void *out, int count )
{
	DMA_CMD_WORD	*cmd ;

	cmd = ( DMA_CMD_WORD * )out ;
	cmd->opcode = 8 ;
	cmd->value = count ;
	return cmd + 1 ;
}

u_char *GS_WriteCmdType9( u_char *out, s32 count )
{
	DMA_CMD_WORD	*cmd ;

	cmd = ( DMA_CMD_WORD * )out ;
	cmd->opcode = 9 ;
	cmd->value = count ;
	return out + sizeof( *cmd ) ;
}

void *DG_SetDmapackVertex( void *out, u16 x, u16 y,
	u16 u, u16 v, u32 rgba )
{
	DMA_CMD_FLAT2	*cmd ;

	cmd = ( DMA_CMD_FLAT2 * )out ;
	cmd->rgba = rgba ;
	cmd->x0 = u ;
	cmd->y0 = v ;
	cmd->x1 = x ;
	cmd->y1 = y ;
	return cmd + 1 ;
}

void GS_ComputeSpritePrim( void )
{
	if( DMA_Compiler.textureEnabled != 0 ){
		DMA_Compiler.spriteEntry = 0x27d ;
		if( DMA_Compiler.stripMode != 0 ){
			DMA_Compiler.stripEntry = 0x9a ;
			return ;
		}
		DMA_Compiler.stripEntry = 0x96 ;
		return ;
	}
	DMA_Compiler.spriteEntry = 0x27b ;
	if( DMA_Compiler.stripMode != 0 ){
		DMA_Compiler.stripEntry = 0x98 ;
		return ;
	}
	DMA_Compiler.stripEntry = 0x94 ;
}

u_char *DMA_CmdSkipHeader( u_char *cmd_ptr )
{
	return cmd_ptr + 12 ;
}

u_char *DMA_CmdEmitColor2( u_char *cmd_ptr )
{
	DMA_CMD_COLOR2		*cmd ;
	FX_PACKET_COLOR2	*packet ;

	cmd = ( DMA_CMD_COLOR2 * )cmd_ptr ;
	packet = ( FX_PACKET_COLOR2 * )FX_PkStage ;
	FX_SetPacketHeader( &packet->header, FX_DMATAG_CNT3, FX_GIFTAG_COLOR2 ) ;
	FX_SetPacketVertex( &packet->vertex[ 0 ], cmd->vertex[ 0 ].x,
		cmd->vertex[ 0 ].y, 0, 0, cmd->vertex[ 0 ].rgba ) ;
	FX_SetPacketVertex( &packet->vertex[ 1 ], cmd->vertex[ 1 ].x,
		cmd->vertex[ 1 ].y, 0, 0, cmd->vertex[ 1 ].rgba ) ;
	FX_SetPacketFooter( &packet->footer, FX_PACKET_CODE_LINE ) ;
	FX_PkAppend( FX_PKTBUF_A, 4 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdEmitColor3( u_char *cmd_ptr )
{
	DMA_CMD_COLOR3		*cmd ;
	FX_PACKET_COLOR3	*packet ;
	int					i ;

	cmd = ( DMA_CMD_COLOR3 * )cmd_ptr ;
	packet = ( FX_PACKET_COLOR3 * )FX_PkStage ;
	FX_SetPacketHeader( &packet->header, FX_DMATAG_CNT4, FX_GIFTAG_COLOR3 ) ;
	for( i = 0 ; i < 3 ; i++ ){
		packet->vertex[ i ].field0 = cmd->vertex[ i ].x ;
		packet->vertex[ i ].field1 = cmd->vertex[ i ].y ;
		packet->vertex[ i ].rgba = FX_ExpandColorBytes( cmd->vertex[ i ].rgba ) ;
	}
	FX_SetPacketFooter( &packet->footer, FX_PACKET_CODE_COLOR3 ) ;
	FX_PkAppend( FX_PKTBUF_A, 5 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdEmitColor4( u_char *cmd_ptr )
{
	GS_CMD_TYPE3		*cmd ;
	FX_PACKET_COLOR4	*packet ;

	cmd = ( GS_CMD_TYPE3 * )cmd_ptr ;
	packet = ( FX_PACKET_COLOR4 * )FX_PkStage ;
	FX_SetPacketHeader( &packet->header, FX_DMATAG_CNT8, FX_GIFTAG_COLOR3 ) ;

	packet->triangle0[ 0 ].field0 = cmd->p2 ;
	packet->triangle0[ 0 ].field1 = cmd->p3 ;
	packet->triangle0[ 0 ].rgba = FX_ExpandColorBytes( cmd->p4 ) ;
	packet->triangle0[ 1 ].field0 = cmd->p5 ;
	packet->triangle0[ 1 ].field1 = cmd->p6 ;
	packet->triangle0[ 1 ].rgba = FX_ExpandColorBytes( cmd->p7 ) ;
	packet->triangle0[ 2 ].field0 = cmd->p8 ;
	packet->triangle0[ 2 ].field1 = cmd->p9 ;
	packet->triangle0[ 2 ].rgba = FX_ExpandColorBytes( cmd->p10 ) ;

	packet->bridge.tag = FX_PACKET_CODE_COLOR3 | FX_PACKET_EOP ;
	packet->bridge.reserved04 = 0 ;
	packet->bridge.reserved08 = 0 ;
	packet->bridge.reserved0c = FX_GIFTAG_COLOR3 ;

	packet->triangle1[ 0 ].field0 = cmd->p2 ;
	packet->triangle1[ 0 ].field1 = cmd->p3 ;
	packet->triangle1[ 0 ].rgba = FX_ExpandColorBytes( cmd->p4 ) ;
	packet->triangle1[ 1 ].field0 = cmd->p8 ;
	packet->triangle1[ 1 ].field1 = cmd->p9 ;
	packet->triangle1[ 1 ].rgba = FX_ExpandColorBytes( cmd->p10 ) ;
	packet->triangle1[ 2 ].field0 = cmd->p11 ;
	packet->triangle1[ 2 ].field1 = cmd->p12 ;
	packet->triangle1[ 2 ].rgba = FX_ExpandColorBytes( cmd->p13 ) ;

	FX_SetPacketFooter( &packet->footer, FX_PACKET_CODE_COLOR4 ) ;
	FX_PkAppend( FX_PKTBUF_A, 9 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdEmitFlat2( u_char *cmd_ptr )
{
	DMA_CMD_FLAT2		*cmd ;
	FX_PACKET_COLOR2	*packet ;

	cmd = ( DMA_CMD_FLAT2 * )cmd_ptr ;
	packet = ( FX_PACKET_COLOR2 * )FX_PkStage ;
	FX_SetPacketHeader( &packet->header, FX_DMATAG_CNT3, FX_GIFTAG_COLOR2 ) ;
	packet->vertex[ 0 ].field0 = cmd->x0 ;
	packet->vertex[ 0 ].field1 = cmd->y0 ;
	packet->vertex[ 0 ].rgba = FX_ExpandColorBytes( cmd->rgba ) ;
	packet->vertex[ 1 ].field0 = cmd->x1 ;
	packet->vertex[ 1 ].field1 = cmd->y1 ;
	packet->vertex[ 1 ].rgba = FX_ExpandColorBytes( cmd->rgba ) ;
	FX_SetPacketFooter( &packet->footer, FX_PACKET_CODE_FLAT2 ) ;
	FX_PkAppend( FX_PKTBUF_A, 4 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdEmitTextured2( u_char *cmd_ptr )
{
	DMA_CMD_TEX2		*cmd ;
	FX_PACKET_COLOR2	*packet ;

	cmd = ( DMA_CMD_TEX2 * )cmd_ptr ;
	packet = ( FX_PACKET_COLOR2 * )FX_PkStage ;
	FX_SetPacketHeader( &packet->header, FX_DMATAG_CNT3, FX_GIFTAG_COLOR2 ) ;
	FX_SetPacketVertex( &packet->vertex[ 0 ], cmd->field[ 2 ], cmd->field[ 3 ],
		cmd->field[ 0 ], cmd->field[ 1 ], cmd->rgba ) ;
	FX_SetPacketVertex( &packet->vertex[ 1 ], cmd->field[ 6 ], cmd->field[ 7 ],
		cmd->field[ 4 ], cmd->field[ 5 ], cmd->rgba ) ;
	FX_SetPacketFooter( &packet->footer, DMA_Compiler.spriteEntry ) ;
	FX_PkAppend( FX_PKTBUF_A, 4 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdEmitTextured4( u_char *cmd_ptr )
{
	DG_DMAPACK_RSPRT_COMMAND	*cmd ;
	FX_PACKET_COLOR4	*packet ;

	cmd = ( DG_DMAPACK_RSPRT_COMMAND * )cmd_ptr ;
	packet = ( FX_PACKET_COLOR4 * )FX_PkStage ;
	FX_SetPacketHeader( &packet->header, FX_DMATAG_CNT8, FX_GIFTAG_COLOR3 ) ;
	FX_SetPacketVertex( &packet->triangle0[ 0 ], cmd->x0, cmd->y0,
		cmd->u0, cmd->v0, cmd->rgba ) ;
	FX_SetPacketVertex( &packet->triangle0[ 1 ], cmd->x1, cmd->y1,
		cmd->u1, cmd->v0, cmd->rgba ) ;
	FX_SetPacketVertex( &packet->triangle0[ 2 ], cmd->x2, cmd->y2,
		cmd->u0, cmd->v1, cmd->rgba ) ;

	packet->bridge.tag = DMA_Compiler.spriteEntry | FX_PACKET_EOP ;
	packet->bridge.reserved04 = 0 ;
	packet->bridge.reserved08 = 0 ;
	packet->bridge.reserved0c = FX_GIFTAG_COLOR3 ;

	FX_SetPacketVertex( &packet->triangle1[ 0 ], cmd->x1, cmd->y1,
		cmd->u1, cmd->v0, cmd->rgba ) ;
	FX_SetPacketVertex( &packet->triangle1[ 1 ], cmd->x2, cmd->y2,
		cmd->u0, cmd->v1, cmd->rgba ) ;
	FX_SetPacketVertex( &packet->triangle1[ 2 ], cmd->x3, cmd->y3,
		cmd->u1, cmd->v1, cmd->rgba ) ;
	FX_SetPacketFooter( &packet->footer, FX_PACKET_CODE_COLOR4 ) ;
	FX_PkAppend( FX_PKTBUF_A, 9 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdDrawLineStrip( u_char *cmd_ptr )
{
	GS_LINELIST			*ll ;
	GS_LINEVERTEX		*v ;
	GS_LINESEG_RECORD	*rec ;
	s32					count ;

	ll = ( GS_LINELIST * )cmd_ptr ;
	v = ll->verts ;
	count = ll->count ;

	for( ; 1 < count ; count--, v++ ){
		rec = ( GS_LINESEG_RECORD * )FX_PkStage ;
		rec->tag = FX_DMATAG_CNT3 ;
		rec->reserved08 = 0 ;
		rec->giftag = 0x6d048000 ;

		rec->v0.s2 = v[ 0 ].s2 ;
		rec->v0.s3 = v[ 0 ].s3 ;
		rec->v0.s0 = v[ 0 ].s0 ;
		rec->v0.s1 = v[ 0 ].s1 ;
		rec->v0.rgba = FX_ExpandColorBytes( v[ 0 ].rgba ) ;

		rec->v1.s2 = v[ 1 ].s2 ;
		rec->v1.s3 = v[ 1 ].s3 ;
		rec->v1.s0 = v[ 1 ].s0 ;
		rec->v1.s1 = v[ 1 ].s1 ;
		rec->v1.rgba = FX_ExpandColorBytes( v[ 1 ].rgba ) ;

		rec->footerTag = 0x14000016 ;
		rec->reserved34 = 0 ;
		rec->reserved38 = 0 ;
		rec->reserved3c = 0 ;

		FX_PkAppend( FX_PKTBUF_A, 4 ) ;
	}

	return ( u_char * )( v + 1 ) ;
}

#if defined( GS_NATIVE ) && defined( _MSC_VER )

u_char *GS_AppendLineSegments( u_char *cmd_ptr )
{
	return DMA_CmdDrawLineStrip( cmd_ptr ) ;
}
#endif

u_char *DMA_CmdEmitStripA( u_char *cmd_ptr )
{
	DMA_CMD_STRIP		*cmd ;
	DMA_STRIP_VERTEX	*vertex ;
	FX_PACKET_COLOR3	*packet ;
	s32				count ;
	int				i ;

	cmd = ( DMA_CMD_STRIP * )cmd_ptr ;
	vertex = cmd->vertex ;
	count = cmd->count ;
	while( count >= 3 ){
		packet = ( FX_PACKET_COLOR3 * )FX_PkStage ;
		FX_SetPacketHeader( &packet->header, FX_DMATAG_CNT4, FX_GIFTAG_COLOR3 ) ;
		for( i = 0 ; i < 3 ; i++ ){
			FX_SetPacketVertex( &packet->vertex[ i ],
				vertex[ i ].field[ 2 ], vertex[ i ].field[ 3 ],
				vertex[ i ].field[ 0 ], vertex[ i ].field[ 1 ],
				vertex[ i ].rgba ) ;
		}
		FX_SetPacketFooter( &packet->footer, DMA_Compiler.stripEntry ) ;
		FX_PkAppend( FX_PKTBUF_A, 5 ) ;
		vertex++ ;
		count-- ;
	}
	return ( u_char * )( vertex + 2 ) ;
}

u_char *DMA_CmdEmitStripB( u_char *cmd_ptr )
{
	DMA_CMD_STRIP		*cmd ;
	DMA_STRIP_VERTEX	*base, *edge ;
	FX_PACKET_COLOR3	*packet ;
	s32				count ;

	cmd = ( DMA_CMD_STRIP * )cmd_ptr ;
	base = &cmd->vertex[ 0 ] ;
	edge = &cmd->vertex[ 1 ] ;
	count = cmd->count ;
	while( count >= 3 ){
		packet = ( FX_PACKET_COLOR3 * )FX_PkStage ;
		FX_SetPacketHeader( &packet->header, FX_DMATAG_CNT4, FX_GIFTAG_COLOR3 ) ;
		FX_SetPacketVertex( &packet->vertex[ 0 ],
			base->field[ 2 ], base->field[ 3 ],
			base->field[ 0 ], base->field[ 1 ], base->rgba ) ;
		FX_SetPacketVertex( &packet->vertex[ 1 ],
			edge[ 0 ].field[ 2 ], edge[ 0 ].field[ 3 ],
			edge[ 0 ].field[ 0 ], edge[ 0 ].field[ 1 ], edge[ 0 ].rgba ) ;
		FX_SetPacketVertex( &packet->vertex[ 2 ],
			edge[ 1 ].field[ 2 ], edge[ 1 ].field[ 3 ],
			edge[ 1 ].field[ 0 ], edge[ 1 ].field[ 1 ], edge[ 1 ].rgba ) ;
		FX_SetPacketFooter( &packet->footer, DMA_Compiler.stripEntry ) ;
		FX_PkAppend( FX_PKTBUF_A, 5 ) ;
		edge++ ;
		count-- ;
	}
	return ( u_char * )( edge + 1 ) ;
}

u_char *DMA_CmdSetViewport( u_char *cmd_ptr )
{
	DMA_CMD_VIEWPORT	*cmd ;
	FX_PACKET_VIEWPORT	*packet ;

	cmd = ( DMA_CMD_VIEWPORT * )cmd_ptr ;
	packet = ( FX_PACKET_VIEWPORT * )FX_PkStage ;
	FX_SetPacketHeader( &packet->header, FX_DMATAG_CNT3, FX_GIFTAG_VIEWPORT ) ;
	packet->half_width = ( float )cmd->width * 0.5f ;
	packet->half_height = ( float )cmd->height * 0.5f ;
	packet->depth = 0x1.ffcp+23f ;
	packet->x = ( float )cmd->x + packet->half_width - 256.0f + 2048.0f ;
	packet->y = ( float )cmd->y + packet->half_height - 224.0f + 2048.0f ;
	packet->far_z = 4096.0f ;
	packet->footer.reserved00 = 0 ;
	packet->footer.reserved04 = 0 ;
	packet->footer.reserved08 = 0 ;
	packet->footer.tag = FX_PACKET_CODE_VIEWPORT | FX_PACKET_EOP ;
	FX_PkAppend( FX_PKTBUF_A, 4 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdSetClipRange( u_char *cmd_ptr )
{
	DMA_CMD_FLOAT4	*cmd ;
	FX_PACKET_CLIP	*packet ;

	cmd = ( DMA_CMD_FLOAT4 * )cmd_ptr ;
	packet = ( FX_PACKET_CLIP * )FX_PkStage ;
	FX_SetPacketHeader( &packet->header, FX_DMATAG_CNT2, FX_GIFTAG_PARAM2 ) ;
	packet->scale_x = DMA_PackSafeDiv(
		2.0f, cmd->value[ 2 ] - cmd->value[ 0 ] ) ;
	packet->scale_y = DMA_PackSafeDiv(
		2.0f, cmd->value[ 3 ] - cmd->value[ 1 ] ) ;
	packet->offset_x = -( cmd->value[ 0 ] * packet->scale_x + 1.0f ) ;
	packet->offset_y = -( cmd->value[ 1 ] * packet->scale_y + 1.0f ) ;
	packet->footer.reserved00 = 0 ;
	packet->footer.reserved04 = 0 ;
	packet->footer.reserved08 = 0 ;
	packet->footer.tag = FX_PACKET_CODE_CLIP | FX_PACKET_EOP ;
	FX_PkAppend( FX_PKTBUF_A, 3 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdSetFloatPair( u_char *cmd_ptr )
{
	DMA_CMD_FLOAT2	*cmd ;
	FX_PACKET_PARAM2	*packet ;

	cmd = ( DMA_CMD_FLOAT2 * )cmd_ptr ;
	packet = ( FX_PACKET_PARAM2 * )FX_PkStage ;
	FX_SetPacketHeader( &packet->header, FX_DMATAG_CNT1, FX_GIFTAG_PARAM1 ) ;
	packet->value0 = cmd->value[ 0 ] ;
	packet->value1 = cmd->value[ 1 ] ;
	packet->reserved18 = 0 ;
	packet->footer = FX_PACKET_CODE_FLOAT2 | FX_PACKET_EOP ;
	FX_PkAppend( FX_PKTBUF_A, 2 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *FX_BuildCachedEffectPacket( u_char *cmd_ptr )
{
	DMA_CMD_EFFECT	*cmd ;
	DG_TEXTURE_LIST	*tex ;
	s32				nqw ;

	cmd = ( DMA_CMD_EFFECT * )cmd_ptr ;

	if( ( FX_LastEffectTexId != cmd->texId ) &&
	    ( FX_LastEffectTexId = cmd->texId, tex = DG_GetTextureList( cmd->texId ), tex != NULL ) ){
		nqw = DG_WriteTextureChangePacks( FX_PkStage, ( u_char * )tex + DG_Clock * FX_TEX_ENTRY_STRIDE ) ;
		FX_PkAppend( FX_PKTBUF_A, nqw ) ;
	}

	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *FX_EmitSpriteQuad( u_char *cmd_ptr )
{
	FX_CMD_SPRITE	*cmd ;

	cmd = ( FX_CMD_SPRITE * )cmd_ptr ;

	DG_MakeLoadImagePacket( FX_PkStage, cmd->format, cmd->width, cmd->height,
		( u32 )cmd->vramAddr64 << 6, ( u32 )cmd->vramWidth64 << 6, cmd->image ) ;

	( ( FX_SPRITE_TAG_PATCH * )FX_PkStage )->tag = FX_DMATAG_CNT0 ;
	FX_PkAppend( FX_PKTBUF_A, 8 ) ;

	FX_PkAppendSyncTrailer() ;
	FX_LastEffectTexId = 0 ;

	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdSetFrameMode( u_char *cmd_ptr )
{
	DMA_CMD_WORD	*cmd ;
	FX_AD_PACKET4	*packet ;
	u32			value ;
	u32			field ;
	u32			param ;

	cmd = ( DMA_CMD_WORD * )cmd_ptr ;
	field = FX_FRAME_BASE ;
	param = 0 ;
	switch( cmd->value ){
	case 1:
		value = 1 - DG_Clock ;
		break ;
	case 2:
		value = 2 ;
		break ;
	case 3:
		value = 2 ;
		param = FX_FRAME_MASK_ALT ;
		break ;
	case 4:
		value = 2 ;
		field = FX_FRAME_ALT ;
		break ;
	default:
		value = DG_Clock ;
		break ;
	}

	packet = ( FX_AD_PACKET4 * )FX_PkStage ;
	packet->tag = FX_DMATAG_CNT3 ;
	packet->word08 = FX_DMATAG_CNT0 ;
	packet->word0c = FX_VIF_DIRECTHL( 3 ) ;
	packet->giftag = FX_GIFTAG_AD2 ;
	packet->regs = GS_GIF_REG_AD ;
	packet->data0 = ( u_long64 )( s64 )( s32 )( value << 7 ) | FX_FRAME_BASE |
		( ( u_long64 )param << 24 ) ;
	packet->reg0 = GS_REG_FRAME_1 ;
	packet->data1 = FX_ZBUF_BASE | ( field >> 11 ) ;
	packet->reg1 = GS_REG_ZBUF_1 ;
	FX_PkAppend( FX_PKTBUF_A, 4 ) ;

	FX_LastEffectTexId = 0 ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdSetFloatValue( u_char *cmd_ptr )
{
	DMA_CMD_FLOAT1	*cmd ;
	FX_PACKET_PARAM2	*packet ;

	cmd = ( DMA_CMD_FLOAT1 * )cmd_ptr ;
	packet = ( FX_PACKET_PARAM2 * )FX_PkStage ;
	FX_SetPacketHeader( &packet->header, FX_DMATAG_CNT1, FX_GIFTAG_PARAM1 ) ;
	packet->value0 = cmd->value ;
	packet->value1 = 0.0f ;
	packet->reserved18 = 0 ;
	packet->footer = FX_PACKET_CODE_FLOAT1 | FX_PACKET_EOP ;
	FX_PkAppend( FX_PKTBUF_A, 2 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdSetTexture( u_char *cmd_ptr )
{
	DG_DMAPACK_TEX_COMMAND		*cmd ;
	DG_DMAPACK_NULL_TEX_PACKET	*empty ;
	DG_DMAPACK_TEX_PACKET		*packet ;

	cmd = ( DG_DMAPACK_TEX_COMMAND * )cmd_ptr ;

	if( cmd->texture == NULL ){
		empty = ( DG_DMAPACK_NULL_TEX_PACKET * )FX_PkStage ;
		empty->tag = FX_DMATAG_CNT0 ;
		empty->reserved08 = 0 ;
		empty->giftag = 0x1400011a ;
		FX_PkAppend( FX_PKTBUF_A, 1 ) ;
	}
	else {
		packet = ( DG_DMAPACK_TEX_PACKET * )FX_PkStage ;
		packet->tag = FX_DMATAG_CNT9 ;
		packet->reserved08 = 0 ;
		packet->giftag = 0x6c088000 ;
		packet->texTrans = cmd->texture->tex_trans ;
		packet->footerTag = GS_GIFTAG_10Q_FOOTER ;
		packet->reserved94 = 0 ;
		packet->reserved98 = 0 ;
		packet->reserved9c = 0 ;
		FX_PkAppend( FX_PKTBUF_A, 10 ) ;
	}

	DMA_Compiler.textureEnabled = cmd->texture != NULL ;

	GS_ComputeSpritePrim() ;
	return cmd_ptr + sizeof( *cmd ) ;
}

#if defined( GS_NATIVE ) && defined( _MSC_VER )

u_char *FX_EmitTrailPoint( u_char *cmd_ptr )
{
	return DMA_CmdSetTexture( cmd_ptr ) ;
}
#endif

u_char *DMA_CmdSetRegister64( u_char *cmd_ptr )
{
	DMA_CMD_U64	*cmd ;
	FX_AD_PACKET3	*packet ;

	cmd = ( DMA_CMD_U64 * )cmd_ptr ;
	packet = ( FX_AD_PACKET3 * )FX_PkStage ;
	packet->tag = FX_DMATAG_CNT2 ;
	packet->word08 = FX_DMATAG_CNT0 ;
	packet->word0c = FX_VIF_DIRECTHL( 2 ) ;
	packet->giftag = GS_GIFTAG_SPRITE_HEADER ;
	packet->regs = GS_GIF_REG_AD ;
	packet->data = ( ( u_long64 )cmd->hi << 32 ) | cmd->lo ;
	packet->reg = GS_REG_ALPHA_1 ;
	FX_PkAppend( FX_PKTBUF_A, 3 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdSetSpriteTransform( u_char *cmd_ptr )
{
	DMA_CMD_SHORT4		*cmd ;
	FX_PACKET_TRANSFORM	*packet ;
	DG_FLOAT_BITS		angle_bits ;
	float				angle ;
	float				sine_arg ;
	float				cosine_arg ;
	float				scale ;

	cmd = ( DMA_CMD_SHORT4 * )cmd_ptr ;
	angle = ( float )( short )cmd->value[ 2 ] * ( 1.0f / 2048.0f ) *
		0x1.921fb6p+1f ;
	angle_bits.value = angle ;
	sine_arg = angle ;
	if( 0x3fc90fdbu < ( angle_bits.word & 0x7fffffffu ) ){
		if( ( s32 )angle_bits.word < 0 ){
			sine_arg = -angle - 0x1.921fb6p+1f ;
		}
		else {
			sine_arg = 0x1.921fb6p+1f - angle ;
		}
	}

	scale = ( float )( short )cmd->value[ 3 ] * ( 1.0f / 256.0f ) ;
	if( ( s32 )angle_bits.word < 0 ){
		cosine_arg = 1.5707964f + angle ;
	}
	else {
		cosine_arg = 1.5707964f - angle ;
	}

	packet = ( FX_PACKET_TRANSFORM * )FX_PkStage ;
	FX_SetPacketHeader( &packet->header, FX_DMATAG_CNT2, FX_GIFTAG_PARAM3 ) ;
	packet->x = ( float )( short )cmd->value[ 0 ] ;
	packet->y = ( float )( short )cmd->value[ 1 ] ;
	packet->sin_scale = FX_SinApprox( sine_arg ) * scale ;
	packet->cos_scale = FX_SinApprox( cosine_arg ) * scale ;
	packet->scale = scale ;
	packet->footer = FX_PACKET_CODE_TRANSFORM | FX_PACKET_EOP ;
	packet->reserved2c = 0 ;
	FX_PkAppend( FX_PKTBUF_A, 3 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdSetWordValue( u_char *cmd_ptr )
{
	DMA_CMD_WORD	*cmd ;
	FX_PACKET_WORD	*packet ;

	cmd = ( DMA_CMD_WORD * )cmd_ptr ;
	packet = ( FX_PACKET_WORD * )FX_PkStage ;
	FX_SetPacketHeader( &packet->header, FX_DMATAG_CNT1, FX_GIFTAG_WORD ) ;
	packet->value = cmd->value ;
	packet->footer = FX_PACKET_CODE_WORD | FX_PACKET_EOP ;
	packet->reserved18 = 0 ;
	packet->reserved1c = 0 ;
	packet->reserved20 = 0 ;
	FX_PkAppend( FX_PKTBUF_A, 2 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

static FX_GS_PRESET *FX_SelectPreset( s32 mode )
{
	switch( mode ){
	case 4 :
		return &FX_PresetDefault ;
	case 2 :
		return &FX_PresetSingle2 ;
	case 3 :
		return &FX_PresetSingle3 ;
	case FX_PRESET_MODE_DEFAULT :
		return &FX_PresetTable[ DG_Clock ] ;
	case FX_PRESET_MODE_100 :
		return &FX_PresetTable100[ DG_Clock ] ;
	case FX_PRESET_MODE_5 :
		return &FX_PresetSingle5 ;
	case FX_PRESET_MODE_102 :
		return &FX_PresetSingle102 ;
	case FX_PRESET_MODE_101 :
		return &FX_PresetTable[ 5 - DG_Clock ] ;
	default :
		return &FX_PresetTable[ 1 - DG_Clock ] ;
	}
}

u_char *DMA_CmdSetPreset( u_char *cmd_ptr )
{
	DMA_CMD_PRESET		*cmd ;
	FX_GS_PRESET		*preset ;
	FX_PRESET_RECORD	*rec ;

	cmd = ( DMA_CMD_PRESET * )cmd_ptr ;
	preset = FX_SelectPreset( cmd->mode ) ;

	DMA_Compiler.textureEnabled = preset != NULL ;

	rec = ( FX_PRESET_RECORD * )FX_PkStage ;
	rec->tag = FX_DMATAG_CNT9 ;
	rec->reserved08 = 0 ;
	rec->giftag = 0x6c088000 ;
	rec->body = preset->tex_trans ;
	rec->footerTag = GS_GIFTAG_10Q_FOOTER ;
	rec->reserved94 = 0 ;
	rec->reserved98 = 0 ;
	rec->reserved9c = 0 ;
	FX_PkAppend( FX_PKTBUF_A, 10 ) ;

	FX_PkAppendSyncTrailer() ;

	GS_ComputeSpritePrim() ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdSetRegister32( u_char *cmd_ptr )
{
	DMA_CMD_WORD	*cmd ;
	FX_AD_PACKET3	*packet ;

	cmd = ( DMA_CMD_WORD * )cmd_ptr ;
	packet = ( FX_AD_PACKET3 * )FX_PkStage ;
	packet->tag = FX_DMATAG_CNT2 ;
	packet->word08 = FX_DMATAG_CNT0 ;
	packet->word0c = FX_VIF_DIRECTHL( 2 ) ;
	packet->giftag = GS_GIFTAG_SPRITE_HEADER ;
	packet->regs = GS_GIF_REG_AD ;
	packet->data = ( u_long64 )( s64 )( s32 )cmd->value ;
	packet->reg = GS_REG_TEST_1 ;
	FX_PkAppend( FX_PKTBUF_A, 3 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdSetScreenOffset( u_char *cmd_ptr )
{
	DMA_CMD_SHORT2	*cmd ;
	FX_AD_PACKET3	*packet ;
	u32			low ;
	u32			high ;

	cmd = ( DMA_CMD_SHORT2 * )cmd_ptr ;
	low = ( s32 )cmd->x + FX_XYOFFSET_X_BASE ;
	high = ( s32 )cmd->y + FX_XYOFFSET_Y_BASE ;

	packet = ( FX_AD_PACKET3 * )FX_PkStage ;
	packet->tag = FX_DMATAG_CNT2 ;
	packet->word08 = FX_DMATAG_CNT0 ;
	packet->word0c = FX_VIF_DIRECTHL( 2 ) ;
	packet->giftag = GS_GIFTAG_SPRITE_HEADER ;
	packet->regs = GS_GIF_REG_AD ;
	packet->data = ( ( u_long64 )high << 32 ) |
		( u_long64 )( s64 )( s32 )low ;
	packet->reg = GS_REG_XYOFFSET_1 ;
	FX_PkAppend( FX_PKTBUF_A, 3 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdSetModeFlag( u_char *cmd_ptr )
{
	DMA_CMD_WORD	*cmd ;
	FX_AD_PACKET3	*packet ;

	cmd = ( DMA_CMD_WORD * )cmd_ptr ;
	packet = ( FX_AD_PACKET3 * )FX_PkStage ;
	packet->tag = FX_DMATAG_CNT2 ;
	packet->word08 = FX_DMATAG_CNT0 ;
	packet->word0c = FX_VIF_DIRECTHL( 2 ) ;
	packet->giftag = GS_GIFTAG_SPRITE_HEADER ;
	packet->regs = GS_GIF_REG_AD ;
	packet->data = cmd->value != 0 ? FX_TEX1_MODE_ON : FX_TEX1_MODE_OFF ;
	packet->reg = GS_REG_TEX1_1 ;
	FX_PkAppend( FX_PKTBUF_A, 3 ) ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdSetByteParam( u_char *cmd_ptr )
{
	DMA_CMD_BYTEPARAM	*cmd ;

	cmd = ( DMA_CMD_BYTEPARAM * )cmd_ptr ;
	DMA_Compiler.stripMode = cmd->value ;
	GS_ComputeSpritePrim() ;
	return cmd_ptr + sizeof( *cmd ) ;
}

u_char *DMA_CmdJump( u_char *cmd_ptr )
{
	DMA_CMD_BRANCH	*cmd ;

	cmd = ( DMA_CMD_BRANCH * )cmd_ptr ;
	return cmd->target ;
}

u_char *DMA_CmdCall( u_char *cmd_ptr )
{
	DMA_CMD_BRANCH	*cmd ;
	size_t		depth ;

	cmd = ( DMA_CMD_BRANCH * )cmd_ptr ;
	depth = DMA_Compiler.callDepth ;
	if( depth == NELEMS( DMA_Compiler.returnAddress ) ){
		DBG_Printf( "dmapack: command call stack overflow\n" ) ;
		GS_NativeRenderCancelAutoPacket() ;
		return NULL ;
	}
	DMA_Compiler.returnAddress[ depth ] = cmd_ptr + sizeof( *cmd ) ;
	DMA_Compiler.callDepth = depth + 1 ;
	return cmd->target ;
}

u_char *DMA_CmdReturn( u_char *cmd_ptr )
{
	size_t	depth ;

	( void )cmd_ptr ;
	if( DMA_Compiler.callDepth == 0 ){
		DBG_Printf( "dmapack: command call stack underflow\n" ) ;
		GS_NativeRenderCancelAutoPacket() ;
		return NULL ;
	}
	depth = DMA_Compiler.callDepth - 1 ;
	DMA_Compiler.callDepth = depth ;
	return DMA_Compiler.returnAddress[ depth ] ;
}

u_char *DMA_CmdEnd( u_char *cmd_ptr )
{
	( void )cmd_ptr ;
	return NULL ;
}

static u_char *(*const DMA_CmdHandlerTable[ FX_CMD_COUNT ])( u_char *cmd_ptr ) = {
	DMA_CmdSkipHeader,
	DMA_CmdEmitColor2,
	DMA_CmdEmitColor3,
	DMA_CmdEmitColor4,
	DMA_CmdEmitFlat2,
	DMA_CmdEmitTextured2,
	DMA_CmdEmitTextured4,
	DMA_CmdDrawLineStrip,
	DMA_CmdEmitStripA,
	DMA_CmdEmitStripB,
	DMA_CmdSetViewport,
	DMA_CmdSetClipRange,
	DMA_CmdSetFloatPair,
	FX_BuildCachedEffectPacket,
	FX_EmitSpriteQuad,
	DMA_CmdSetFrameMode,
	DMA_CmdSetFloatValue,
	DMA_CmdSetTexture,
	DMA_CmdSetRegister64,
	DMA_CmdSetSpriteTransform,
	DMA_CmdSetWordValue,
	DMA_CmdSetPreset,
	DMA_CmdSetRegister32,
	DMA_CmdSetScreenOffset,
	DMA_CmdSetModeFlag,
	DMA_CmdSetByteParam,
	DMA_CmdJump,
	DMA_CmdCall,
	DMA_CmdReturn,
	DMA_CmdEnd
} ;

int DMA_BuildDefaultPacket( void *packet )
{
	static GS_GIFTAG const primitiveTemplates[ 8 ] = {
		{ 0x30e5400000008002ULL, 0x431 },
		{ 0x30a6c00000008003ULL, 0x431 },
		{ 0x30a3400000008002ULL, 0x431 },
		{ 0x30aec00000008003ULL, 0x431 },
		{ 0x30ab400000008002ULL, 0x431 },
		{ 0x1000000000008001ULL, 0xf },
		{ 0x30e6c00000008003ULL, 0x431 },
		{ 0x30eec00000008003ULL, 0x431 }
	} ;
	static FVECTOR const vuParameters[ 12 ] = {
		{ 1.0f, 1.0f, 1.0f / 16.0f, 1.0f / 16.0f },
		{ 1.0f, 0.0f, 0.0f, 0.0f },
		{ 0.0f, 1.0f, 0.0f, 0.0f },
		{ 0.0f, 0.0f, 0.0f, 0.0f },
		{ 0.0f, 0.0f, 1.0f, 1.0f },
		{ 1.0f / 256.0f, 1.0f / 224.0f, 1.0f, 0.0f },
		{ -1.0f, -1.0f, 0.0f, 0.0f },
		{ 256.0f, 224.0f, 0x1.ffcp+23f, 0.0f },
		{ 2048.0f, 2048.0f, 4096.0f, 0.0f },
		{ 1.0f, 1.0f, 0.0f, 0.0f },
		{ 0.0f, 0.0f, 0.0f, 0.0f },
		{ 1.0f, 1.0f, 1.0f, 1.0f }
	} ;
	FX_DEFAULT_PACKET	*p ;

	p = ( FX_DEFAULT_PACKET * )packet ;
	p->program = ( GS_DMATAG ){ .qwcTag = FX_DMATAG_CNT0 } ;
	p->templateUpload.qwcTag = FX_DMATAG_CNT8 ;
	p->templateUpload.vif[ 0 ] = FX_VIF_STCYCL_1_1 ;
	p->templateUpload.vif[ 1 ] = GS_VIF_UNPACK( 0x10, 8, GS_VIF_UNPACK_V4_32, 0 ) ;
	memcpy( p->primitiveTemplates, primitiveTemplates, sizeof( primitiveTemplates ) ) ;
	p->parameterUpload.qwcTag = FX_DMATAG_CNT12 ;
	p->parameterUpload.vif[ 0 ] = FX_VIF_STCYCL_1_1 ;
	p->parameterUpload.vif[ 1 ] = GS_VIF_UNPACK( 0x01, 12, GS_VIF_UNPACK_V4_32, 0 ) ;
	memcpy( p->vuParameters, vuParameters, sizeof( vuParameters ) ) ;

	FX_LastEffectTexId = 0 ;
	return sizeof( *p ) / sizeof( GS_QWORD ) ;
}

int DMA_BuildEndTag( void *packet )
{
	FX_END_TAG	*out ;

	out = ( FX_END_TAG * )packet ;
	out->tag  = FX_DMATAG_CNT0 ;
	out->addr = FX_ENDTAG_ADDR_WORD ;
	out->reserved0c = 0 ;
	return 1 ;
}

void DMA_CompilePacket( u_char *cmd_list, long flags )
{
	u_char	*next ;
	s32		nqw ;
	u_char	*command ;
	u_char	opcode ;

	DMA_Compiler.stripMode = 0 ;
	DMA_Compiler.textureEnabled = 0 ;
	GS_ComputeSpritePrim() ;

	if( flags == 0 ){
		nqw = DMA_BuildDefaultPacket( FX_PkStage ) ;
		FX_PkAppend( FX_PKTBUF_A, nqw ) ;
	}

	DMA_Compiler.callDepth = 0 ;

	next = cmd_list ;
	for( ;; ){
		if( next == NULL ){
			break ;
		}
		if( *next >= NELEMS( DMA_CmdHandlerTable ) ){
			DBG_Printf( "%s:packet error!!(%02x)\n", "dmapack.c", *next ) ;
			GS_NativeRenderCancelAutoPacket() ;
			break ;
		}
		command = next ;
		opcode = *command ;
		next = DMA_CmdHandlerTable[ *next ]( next ) ;
		if( opcode == 14 && next != NULL && command < next ){
			FX_CMD_SPRITE *imagecmd ;

			imagecmd = ( FX_CMD_SPRITE * )command ;
			GS_NativeRenderAppendAutoImage( command, imagecmd->image ) ;
		}
		else if( opcode == 17 && next != NULL && command < next ){
			DG_DMAPACK_TEX_COMMAND *texcmd ;

			texcmd = ( DG_DMAPACK_TEX_COMMAND * )command ;
			GS_NativeRenderAppendAutoTexture( command, texcmd->texture,
				texcmd->texture != NULL ? sizeof( *texcmd->texture ) : 0 ) ;
		}
		else if( opcode == 21 && next != NULL && command < next ){
			DMA_CMD_PRESET *presetcmd ;
			FX_GS_PRESET *preset ;

			presetcmd = ( DMA_CMD_PRESET * )command ;
			preset = FX_SelectPreset( presetcmd->mode ) ;
			GS_NativeRenderAppendAutoPreset( command, preset,
				sizeof( *preset ) ) ;
		}
		else if( opcode < 26 && next != NULL && command < next ){
			GS_NativeRenderAppendAutoPacket( command,
				( int )( next - command ) ) ;
		}
		else if( opcode == 29 ){
			GS_NativeRenderAppendAutoPacket( command, 4 ) ;
		}
	}

	nqw = DMA_BuildEndTag( FX_PkStage ) ;
	FX_PkAppend( FX_PKTBUF_A, nqw ) ;
}

int SetEvmInitPacket( void *tag_addr, GS_RENDER_CONTEXT *ctx, int flag )
{
	DG_OBJS_INIT_PACKET	*packet ;
	DG_FLOAT_BITS		bits ;
	GS_NATIVE_EVM_INIT_PACKET nativePacket ;

	packet = ( DG_OBJS_INIT_PACKET * )tag_addr ;
	( void )flag ;
	packet->tag0 = ( GS_DMATAG ){ .qwcTag = FX_DMATAG_CNT0 } ;
	packet->chainTag = FX_DMATAG_CNT12 ;
	packet->vifStcycl = FX_VIF_STCYCL_1_1 ;
	packet->vifUnpack = GS_VIF_UNPACK( 0, 12, GS_VIF_UNPACK_V4_32, 0 ) ;

	packet->init_param.scale.vx = ctx->halfWidth ;
	packet->init_param.scale.vy = ctx->halfHeight ;
	packet->init_param.scale.vz = ctx->zHalfRange ;
	packet->init_param.scale.vw = ctx->gsScaleConst ;
	packet->init_param.offset.vx = ctx->gsOffsetX ;
	packet->init_param.offset.vy = ctx->gsOffsetY ;
	packet->init_param.offset.vz = ctx->zCenter ;
	packet->init_param.offset.vw = ctx->gsOffsetZ ;

	packet->init_param.pers = ctx->clipTestMatrix ;

	packet->init_param.aspect.vx = ctx->projectionScale ;
	packet->init_param.aspect.vy =
		( ctx->projectionScale * FX_ASPECT_FUDGE * ( float )ctx->width ) /
		( float )ctx->height ;

	bits.word = ctx->renderParam[ 0 ] ;
	packet->init_param.fog_param1 = bits.value ;
	bits.word = ctx->renderParam[ 1 ] ;
	packet->init_param.fog_param2 = bits.value ;
	packet->init_param.fog_param3 = ctx->farClipDistance ;
	bits.word = ctx->farClipFlag ;
	packet->init_param.fog_param4 = bits.value ;

	memset( &nativePacket, 0, sizeof( nativePacket ) ) ;

	memcpy( nativePacket.eye_pers, &ctx->clipTestMatrix,
		sizeof( nativePacket.eye_pers ) ) ;
	memcpy( nativePacket.eye_inv, &ctx->invMatrix,
		sizeof( nativePacket.eye_inv ) ) ;
	nativePacket.fog_param[ 0 ] = packet->init_param.fog_param1 ;
	nativePacket.fog_param[ 1 ] = packet->init_param.fog_param2 ;
	nativePacket.fog_param[ 2 ] = packet->init_param.fog_param3 ;
	nativePacket.fog_param[ 3 ] = packet->init_param.fog_param4 ;
	GS_NativeRenderQueueEvmInit( &nativePacket ) ;

	return 0xe ;
}

static void select_tex_tag( void *packet, u_short const programs[ 8 ] )
{
	u_short	*dst ;
	int		i ;

	GS_DMATAG tag = { .qwcTag = FX_DMATAG_CNT0 } ;
	memcpy( packet, &tag, sizeof( tag ) ) ;

	dst = DG_EvmTexUvScratch ;
	for( i = 0 ; i < 8 ; i++ ){
		*( dst++ ) = programs[ i ] ;
	}
}

s32 DG_WriteTexVariantPacketA( void *packet, s32 variant )
{
	switch( variant ){
	case 0:
		select_tex_tag( packet, DG_EvmProgramsA[ 0 ] ) ;
		break ;
	case 1:
		select_tex_tag( packet, DG_EvmProgramsA[ 1 ] ) ;
		break ;
	case 2:
		select_tex_tag( packet, DG_EvmProgramsA[ 2 ] ) ;
		break ;
	case 3:
		select_tex_tag( packet, DG_EvmProgramsA[ 3 ] ) ;
		break ;
	}

	return 1 ;
}

s32 DG_WriteTexVariantPacketB( void *packet, s32 variant )
{
	switch( variant ){
	case 0:
		select_tex_tag( packet, DG_EvmProgramsB[ 0 ] ) ;
		break ;
	case 1:
		select_tex_tag( packet, DG_EvmProgramsB[ 1 ] ) ;
		break ;
	case 2:
		select_tex_tag( packet, DG_EvmProgramsB[ 2 ] ) ;
		break ;
	case 3:
		select_tex_tag( packet, DG_EvmProgramsB[ 3 ] ) ;
		break ;
	}

	return 1 ;
}
