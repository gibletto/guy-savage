#include "mgs_type.h"
#include "libdg.h"
#include <string.h>
#include "native_dma_bridge.h"
#include "native_display.h"
#include "native_vu_capture.h"

#define MAT_VIF_STCYCL_1_1 \
	SCE_VIF1_SET_STCYCL( 1, 1, 0 )
#define MAT_VIF_UNPACK_STATE \
	SCE_VIF1_SET_UNPACK( 0, 12, VIF_DATA128, 0 )

#define MAT_ASPECT_SCALE		0x1.1ef9dcp+0F
#define MAT_PROJECTION_HALF		0.5F
#define MAT_SPRITE_HALF_SIZE		128
#define MAT_SPRITE_SIZE			256
#define MAT_SPRITE_SIZE_INV		( 1.0F / MAT_SPRITE_SIZE )
#define MAT_GS_CENTER			2048
#define MAT_GS_SUBPIXEL			16
#define MAT_SHADOW_FRAME_PAGE		0x144
#define MAT_SHADOW_ZBUF_PAGE		0x140
#define MAT_SHADOW_FRAME_WIDTH		512
#define MAT_FLOAT_ONE_BITS		0x3f800000

static inline __attribute__(( always_inline )) float DG_MatpackSafeDiv( float numerator, float denominator )
{
	return numerator / denominator ;
}

typedef union _MAT_FLOAT {
	float	f ;
	u_int	u ;
} MAT_FLOAT ;

typedef struct _vu1_work {
	FVECTOR	clamp_min ;
	FVECTOR	clamp_max ;
	MAT_FLOAT	fog_param1 ;
	MAT_FLOAT	fog_param2 ;
	MAT_FLOAT	fog_param3 ;
	MAT_FLOAT	fog_param4 ;
	float	color_clip ;
	float	poly_alpha ;
	float	specular_mul ;
	float	specular_clip ;
	FVECTOR	scale ;
	FVECTOR	offset ;
	float	param1 ;
	float	param2 ;
	float	param3 ;
	float	param4 ;
	FVECTOR	aspect ;
	FMATRIX	pers ;
} Vu1Work TYPE_ALIGN16 ;

typedef union _VU1_WORK_DATA {
	Vu1Work		field ;
	GS_QWORD		qword[ 12 ] ;
} VU1_WORK_DATA TYPE_ALIGN16 ;

typedef struct _GS_MATERIAL_UPLOAD_PACKET {
	GS_DMATAG		init ;
	VU1_WORK_DATA		state ;
} GS_MATERIAL_UPLOAD_PACKET TYPE_ALIGN16 ;

typedef struct _GS_MATERIAL_BASE_PACKET {
	GS_QWORD			header ;
	GS_MATERIAL_UPLOAD_PACKET	upload ;
	GS_DMATAG			draw ;
} GS_MATERIAL_BASE_PACKET TYPE_ALIGN16 ;

typedef struct _GS_MATERIAL_FULL_PACKET {
	GS_MATERIAL_BASE_PACKET	base ;
	GS_DMATAG		end ;
	GS_GIFTAG		giftag ;
	GS_GSREG		test ;
} GS_MATERIAL_FULL_PACKET TYPE_ALIGN16 ;

typedef char MAT_state_size_check[
	sizeof( Vu1Work ) == 0xc0 ? 1 : -1 ] ;
typedef char MAT_native_state_size_check[
	sizeof( Vu1Work ) == sizeof( GS_NATIVE_OBJ_INIT_PACKET ) ? 1 : -1 ] ;
typedef char MAT_state_render_check[
	__builtin_offsetof( Vu1Work, fog_param1 ) == 0x20 ? 1 : -1 ] ;
typedef char MAT_state_scale_check[
	__builtin_offsetof( Vu1Work, scale ) == 0x40 ? 1 : -1 ] ;
typedef char MAT_state_projection_check[
	__builtin_offsetof( Vu1Work, aspect ) == 0x70 ? 1 : -1 ] ;
typedef char MAT_state_matrix_check[
	__builtin_offsetof( Vu1Work, pers ) == 0x80 ? 1 : -1 ] ;
typedef char MAT_upload_size_check[
	sizeof( GS_MATERIAL_UPLOAD_PACKET ) == 0xd0 ? 1 : -1 ] ;
typedef char MAT_base_size_check[
	sizeof( GS_MATERIAL_BASE_PACKET ) == 0xf0 ? 1 : -1 ] ;
typedef char MAT_full_size_check[
	sizeof( GS_MATERIAL_FULL_PACKET ) == 0x120 ? 1 : -1 ] ;
static VU1_WORK_DATA default_vu1_work = {
	{
		{ 0.0F, 0.0F, 0.0F, -1.0F },
		{ 4095.0F, 4095.0F, 16777216.0F, 1.0F },
		{ 0.0F }, { 0.0F }, { 0.0F }, { 0.0F },
		255.0F, 128.0F, 0.0F, 0x1.99999ap-1F,
		{ 256.0F, 224.0F, 8384512.0F, 0.0F },
		{ 2048.0F, 2048.0F, 8388608.0F, 0.0F },
		1.0F / 4096.0F, 0.5F, 0.0F, 0.0F,
		{ 0.0F, 0.0F, 1.0F, 1.0F },
		{ { { 0.0F } } }
	}
} ;

GS_QWORD const	GS_MaterialPacketHeader = {
	{ GS_DMA_TAG( GS_DMA_ID_CNT, 0 ), 0, 0, 0 }
} ;
GS_QWORD	*GS_MaterialPacketCursorA ;
GS_QWORD	*GS_MaterialPacketCursorB ;
GS_QWORD	*GS_MaterialPacketCursorC ;

int DG_WriteObjsPacketInit( GS_QWORD *dst, GS_RENDER_CONTEXT *ctx, int pass )
{
	GS_MATERIAL_FULL_PACKET	*packet ;
	Vu1Work		*state ;
	int			i ;

	GS_MaterialPacketCursorA = dst ;
	packet = ( GS_MATERIAL_FULL_PACKET * )GS_MaterialPacketCursorA ;
	packet->base.header = GS_MaterialPacketHeader ;
	packet->base.upload.init.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 12 ) ;
	packet->base.upload.init.vif[ 0 ] = MAT_VIF_STCYCL_1_1 ;
	packet->base.upload.init.vif[ 1 ] = MAT_VIF_UNPACK_STATE ;

	for( i = 0 ; i < 12 ; i++ ){
		packet->base.upload.state.qword[ i ] = default_vu1_work.qword[ i ] ;
	}

	packet->base.draw.qwcTag = GS_DMA_TAG( GS_DMA_ID_CALL, 0 ) ;
	packet->base.draw.addr = GS_NativeDmaAddress( ctx->packet[ pass ] ) ;
	packet->base.draw.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->base.draw.vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->end.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 2 ) ;
	packet->end.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->end.vif[ 1 ] = SCE_VIF1_SET_DIRECT( 2, 0 ) ;
	packet->giftag.tag = SCE_GIF_SET_TAG( 1, 1, 0, 0, 0, 1 ) ;
	packet->giftag.regs = GS_GIF_REG_AD ;
	packet->test.data = SCE_GS_SET_TEST( 1, 2, 0, 1, 0, 0, 1, 2 ) ;
	packet->test.reg = GS_REG_TEST_1 ;

	state = &packet->base.upload.state.field ;
	state->scale.vx = ( float )( ctx->width / 2 ) ;
	state->scale.vy = ( float )( ctx->height / 2 ) ;
	state->fog_param1.u = ctx->renderParam[ 0 ] ;
	state->fog_param2.u = ctx->renderParam[ 1 ] ;
	state->fog_param3.f = ctx->farClipDistance ;
	state->fog_param4.u = ctx->farClipFlag ;
	state->pers = ctx->clipTestMatrix ;
	state->aspect.vx = ctx->projectionScale * MAT_PROJECTION_HALF ;
	state->aspect.vx *= GS_NativeDisplayScaleX() ;
	state->aspect.vy = DG_MatpackSafeDiv(
		ctx->projectionScale * MAT_ASPECT_SCALE * ( float )ctx->width,
		( float )ctx->height ) * MAT_PROJECTION_HALF ;
	GS_NativeRenderQueueObjInit(
		( GS_NATIVE_OBJ_INIT_PACKET const * )state ) ;

	return GS_PacketQwc( ( GS_QWORD * )( packet + 1 ) - dst ) ;
}

int DG_WriteObjsPacketInit2( GS_QWORD *dst, GS_RENDER_CONTEXT *ctx, int pass )
{
	GS_MATERIAL_BASE_PACKET	*packet ;
	Vu1Work		*state ;
	int			i ;

	GS_MaterialPacketCursorB = dst ;
	packet = ( GS_MATERIAL_BASE_PACKET * )GS_MaterialPacketCursorB ;
	packet->header = GS_MaterialPacketHeader ;
	packet->upload.init.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 12 ) ;
	packet->upload.init.vif[ 0 ] = MAT_VIF_STCYCL_1_1 ;
	packet->upload.init.vif[ 1 ] = MAT_VIF_UNPACK_STATE ;

	for( i = 0 ; i < 12 ; i++ ){
		packet->upload.state.qword[ i ] = default_vu1_work.qword[ i ] ;
	}

	packet->draw.qwcTag = GS_DMA_TAG( GS_DMA_ID_CALL, 0 ) ;
	packet->draw.addr = GS_NativeDmaAddress( ctx->packet[ pass ] ) ;
	packet->draw.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->draw.vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;

	state = &packet->upload.state.field ;
	state->scale.vx = ( float )( ctx->width / 2 ) ;
	state->scale.vy = ( float )( ctx->height / 2 ) ;
	state->fog_param1.u = ctx->renderParam[ 0 ] ;
	state->fog_param2.u = ctx->renderParam[ 1 ] ;
	state->fog_param3.f = ctx->farClipDistance ;
	state->fog_param4.u = ctx->farClipFlag ;
	state->pers = ctx->clipTestMatrix ;
	state->aspect.vx = ctx->projectionScale ;
	state->aspect.vx *= GS_NativeDisplayScaleX() ;
	state->aspect.vy = DG_MatpackSafeDiv(
		ctx->projectionScale * MAT_ASPECT_SCALE * ( float )ctx->width,
		( float )ctx->height ) ;
	{
		GS_NATIVE_PRIM_INIT_PACKET primInit ;
		GS_NativeRenderQueueObjInit(
			( GS_NATIVE_OBJ_INIT_PACKET const * )state ) ;
		memset( &primInit, 0, sizeof( primInit ) ) ;
		memcpy( primInit.aspect, &state->aspect,
			sizeof( primInit.aspect ) ) ;

		memcpy( primInit.perspective, &ctx->farProjMatrix,
			sizeof( primInit.perspective ) ) ;
		memcpy( primInit.fog_param, &state->fog_param1,
			sizeof( primInit.fog_param ) ) ;
		GS_NativeRenderQueuePrimInit( &primInit ) ;
	}

	return GS_PacketQwc( ( GS_QWORD * )( packet + 1 ) - dst ) ;
}

int DG_WriteObjsPacketInit_MakeShadow( GS_QWORD *dst, GS_RENDER_CONTEXT *ctx, int pass )
{
	GS_MATERIAL_FULL_PACKET	*packet ;
	Vu1Work		*state ;
	GS_QWORD		*start ;
	int			i ;

	start = dst ;
	dst = GS_DrawFilterQuad( dst, ctx ) ;
	GS_MaterialPacketCursorC = dst ;
	packet = ( GS_MATERIAL_FULL_PACKET * )GS_MaterialPacketCursorC ;
	packet->base.header = GS_MaterialPacketHeader ;
	packet->base.upload.init.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 12 ) ;
	packet->base.upload.init.vif[ 0 ] = MAT_VIF_STCYCL_1_1 ;
	packet->base.upload.init.vif[ 1 ] = MAT_VIF_UNPACK_STATE ;

	for( i = 0 ; i < 12 ; i++ ){
		packet->base.upload.state.qword[ i ] = default_vu1_work.qword[ i ] ;
	}

	packet->base.draw.qwcTag = GS_DMA_TAG( GS_DMA_ID_CALL, 0 ) ;
	packet->base.draw.addr = GS_NativeDmaAddress( ctx->packet[ pass ] ) ;
	packet->base.draw.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->base.draw.vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->end.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 2 ) ;
	packet->end.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->end.vif[ 1 ] = SCE_VIF1_SET_DIRECT( 2, 0 ) ;
	packet->giftag.tag = SCE_GIF_SET_TAG( 1, 1, 0, 0, 0, 1 ) ;
	packet->giftag.regs = GS_GIF_REG_AD ;
	packet->test.data = SCE_GS_SET_TEST( 1, 2, 0, 1, 0, 0, 1, 2 ) ;
	packet->test.reg = GS_REG_TEST_1 ;

	state = &packet->base.upload.state.field ;
	state->scale.vx = ( float )( ctx->width / 2 ) ;
	state->scale.vy = ( float )( ctx->height / 2 ) ;
	state->fog_param1.u = ctx->renderParam[ 0 ] ;
	state->fog_param2.u = ctx->renderParam[ 1 ] ;
	state->fog_param3.f = ctx->farClipDistance ;
	state->fog_param4.u = ctx->farClipFlag ;
	state->pers = ctx->clipTestMatrix ;
	state->aspect.vx = ctx->projectionScale ;
	state->aspect.vy = DG_MatpackSafeDiv(
		ctx->projectionScale * MAT_ASPECT_SCALE * ( float )ctx->width,
		( float )ctx->height ) ;
	{
		GS_NATIVE_PRIM_INIT_PACKET primInit ;
		GS_NativeRenderQueueObjInit(
			( GS_NATIVE_OBJ_INIT_PACKET const * )state ) ;
		memset( &primInit, 0, sizeof( primInit ) ) ;
		memcpy( primInit.aspect, &state->aspect,
			sizeof( primInit.aspect ) ) ;
		memcpy( primInit.perspective, &ctx->farProjMatrix,
			sizeof( primInit.perspective ) ) ;
		memcpy( primInit.fog_param, &state->fog_param1,
			sizeof( primInit.fog_param ) ) ;
		GS_NativeRenderQueuePrimInit( &primInit ) ;
	}

	return GS_PacketQwc( ( GS_QWORD * )( packet + 1 ) - start ) ;
}

int DG_WriteObjsPacketInit_MakeSpot( GS_QWORD *packet, GS_RENDER_CONTEXT *ctx )
{
	DG_DRAWENV			env ;
	GS_MATERIAL_UPLOAD_PACKET	*material ;
	Vu1Work			*state ;
	GS_QWORD			*start ;
	GS_QWORD			*cursor ;
	float				projectionScale ;
	int				packetSize ;
	int				i ;

	start = packet ;
	DG_ResetDrawEnv( &env ) ;
	DG_SetDrawEnvFrame( &env, SCE_GS_SET_FRAME( MAT_SHADOW_FRAME_PAGE,
		MAT_SHADOW_FRAME_WIDTH / 64, SCE_GS_PSMCT32, 0 ) ) ;
	DG_SetDrawEnvZBuf( &env, SCE_GS_SET_ZBUF( MAT_SHADOW_ZBUF_PAGE,
		SCE_GS_PSMZ24, 0 ) ) ;
	DG_SetDrawEnvScissor( &env, SCE_GS_SET_SCISSOR( 0, MAT_SPRITE_SIZE,
		0, MAT_SPRITE_SIZE ) ) ;
	DG_SetDrawEnvXYOffset( &env, SCE_GS_SET_XYOFFSET(
		( MAT_GS_CENTER - MAT_SPRITE_HALF_SIZE ) * MAT_GS_SUBPIXEL,
		( MAT_GS_CENTER - MAT_SPRITE_HALF_SIZE ) * MAT_GS_SUBPIXEL ) ) ;
	packetSize = DG_PackDrawEnv( packet, &env, 0 ) ;

	GS_BeginPacket( packet + packetSize, GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ) ;
	GS_AddPacketData( GS_REG_TEST_1,
		SCE_GS_SET_TEST( 0, 0, 0, 0, 0, 0, 1, 1 ) ) ;
	GS_AddPacketData( GS_GIF_REG_PRIM,
		SCE_GS_SET_PRIM( SCE_GS_PRIM_SPRITE, 0, 0, 0, 0, 0, 0, 0, 0 ) ) ;
	GS_AddPacketData( GS_GIF_REG_RGBAQ, SCE_GS_SET_RGBAQ( 0, 0, 0, 0, 0 ) ) ;
	GS_AddPacketData( GS_GIF_REG_XYZ2, SCE_GS_SET_XYZ2(
		( MAT_GS_CENTER - MAT_SPRITE_HALF_SIZE ) * MAT_GS_SUBPIXEL,
		( MAT_GS_CENTER - MAT_SPRITE_HALF_SIZE ) * MAT_GS_SUBPIXEL, 0 ) ) ;
	GS_AddPacketData( GS_GIF_REG_XYZ2, SCE_GS_SET_XYZ2(
		( MAT_GS_CENTER + MAT_SPRITE_HALF_SIZE ) * MAT_GS_SUBPIXEL,
		( MAT_GS_CENTER + MAT_SPRITE_HALF_SIZE ) * MAT_GS_SUBPIXEL, 0 ) ) ;
	GS_AddPacketData( GS_REG_TEST_1,
		SCE_GS_SET_TEST( 1, 5, 64, 1, 0, 0, 1, 2 ) ) ;
	cursor = GS_EndPacket() ;

	material = ( GS_MATERIAL_UPLOAD_PACKET * )cursor ;
	material->init.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 12 ) ;
	material->init.vif[ 0 ] = MAT_VIF_STCYCL_1_1 ;
	material->init.vif[ 1 ] = MAT_VIF_UNPACK_STATE ;
	for( i = 0 ; i < 12 ; i++ ){
		material->state.qword[ i ] = default_vu1_work.qword[ i ] ;
	}

	state = &material->state.field ;
	state->scale.vx = ( float )MAT_SPRITE_HALF_SIZE ;
	state->scale.vy = ( float )MAT_SPRITE_HALF_SIZE ;
	state->fog_param1.u = ctx->renderParam[ 0 ] ;
	state->fog_param2.u = ctx->renderParam[ 1 ] ;
	state->fog_param3.f = ctx->farClipDistance ;
	state->fog_param4.u = ctx->farClipFlag ;
	state->pers = ctx->clipTestMatrix ;
	state->aspect.vx = ctx->projectionScale ;
	projectionScale = ctx->projectionScale * ( float )MAT_SPRITE_SIZE ;
	state->aspect.vy = projectionScale * MAT_SPRITE_SIZE_INV ;
	GS_NativeVuCaptureRecord( GS_NATIVE_VU_CAPTURE_MAKE_SPOT, start,
		( u_int )( ( GS_QWORD * )( material + 1 ) - start ) * sizeof( *start ) ) ;

	return GS_PacketQwc( ( GS_QWORD * )( material + 1 ) - start ) ;
}

int DG_WriteObjsPacketInit_WriteShadow( GS_QWORD *packet )
{
	GS_QWORD	*start ;
	GS_QWORD	*end ;

	start = packet ;
	GS_BeginPacket( packet, GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ) ;
	GS_AddPacketData( GS_REG_TEST_1,
		SCE_GS_SET_TEST( 1, 0, 0, 1, 0, 0, 1, 1 ) ) ;
	GS_AddPacketData( GS_GIF_REG_PRIM,
		SCE_GS_SET_PRIM( SCE_GS_PRIM_SPRITE, 0, 0, 0, 0, 0, 0, 0, 0 ) ) ;
	GS_AddPacketData( GS_GIF_REG_RGBAQ, SCE_GS_SET_RGBAQ( 0, 0, 0, 0, 0 ) ) ;
	GS_AddPacketData( GS_GIF_REG_XYZ2, SCE_GS_SET_XYZ2(
		( MAT_GS_CENTER - MAT_SPRITE_HALF_SIZE ) * MAT_GS_SUBPIXEL,
		( MAT_GS_CENTER - MAT_SPRITE_HALF_SIZE ) * MAT_GS_SUBPIXEL, 0 ) ) ;
	GS_AddPacketData( GS_GIF_REG_XYZ2, SCE_GS_SET_XYZ2(
		( MAT_GS_CENTER + MAT_SPRITE_HALF_SIZE ) * MAT_GS_SUBPIXEL,
		( MAT_GS_CENTER + MAT_SPRITE_HALF_SIZE ) * MAT_GS_SUBPIXEL, 0 ) ) ;
	GS_AddPacketData( GS_REG_TEST_1,
		SCE_GS_SET_TEST( 1, 5, 64, 1, 0, 0, 1, 2 ) ) ;
	end = GS_EndPacket() ;

	return GS_PacketQwc( end - start ) ;
}

int DG_WriteObjsPacketInit_MakeShadowMask( GS_QWORD *packet, GS_QWORD const *source )
{
	GS_DMATAG	*tag ;
	GS_QWORD	*start ;
	GS_QWORD	*end ;

	start = packet ;
	tag = ( GS_DMATAG * )packet ;
	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, 8 ) ;
	tag->addr = GS_NativeDmaAddress( ( void * )( source + 2 ) ) ;
	tag->vif[ 0 ] = SCE_VIF1_SET_FLUSHE( 0 ) ;
	tag->vif[ 1 ] = SCE_VIF1_SET_DIRECT( 8, 0 ) ;

	GS_BeginPacket( packet + 1, GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ) ;
	GS_AddPacketData( GS_REG_TEST_1,
		SCE_GS_SET_TEST( 1, 0, 0, 1, 0, 0, 1, 1 ) ) ;
	GS_AddPacketData( GS_GIF_REG_PRIM,
		SCE_GS_SET_PRIM( SCE_GS_PRIM_SPRITE, 0, 1, 0, 0, 0, 0, 0, 0 ) ) ;
	GS_AddPacketData( GS_GIF_REG_RGBAQ,
		SCE_GS_SET_RGBAQ( 128, 128, 128, 128, MAT_FLOAT_ONE_BITS ) ) ;
	GS_AddPacketData( GS_GIF_REG_ST, 0 ) ;
	GS_AddPacketData( GS_GIF_REG_XYZ2, SCE_GS_SET_XYZ2(
		( MAT_GS_CENTER - MAT_SPRITE_HALF_SIZE ) * MAT_GS_SUBPIXEL,
		( MAT_GS_CENTER - MAT_SPRITE_HALF_SIZE ) * MAT_GS_SUBPIXEL, 0 ) ) ;
	GS_AddPacketData( GS_GIF_REG_ST,
		SCE_GS_SET_ST( MAT_FLOAT_ONE_BITS, MAT_FLOAT_ONE_BITS ) ) ;
	GS_AddPacketData( GS_GIF_REG_XYZ2, SCE_GS_SET_XYZ2(
		( MAT_GS_CENTER + MAT_SPRITE_HALF_SIZE ) * MAT_GS_SUBPIXEL,
		( MAT_GS_CENTER + MAT_SPRITE_HALF_SIZE ) * MAT_GS_SUBPIXEL, 0 ) ) ;
	GS_AddPacketData( GS_REG_TEST_1,
		SCE_GS_SET_TEST( 1, 5, 64, 1, 0, 0, 1, 2 ) ) ;
	end = GS_EndPacket() ;
	GS_NativeVuCaptureRecord( GS_NATIVE_VU_CAPTURE_SHADOW_MASK_DIRECT,
		source + 2, 8 * sizeof( *source ) ) ;
	GS_NativeVuCaptureRecord( GS_NATIVE_VU_CAPTURE_SHADOW_MASK_PACKET,
		start, ( u_int )( end - start ) * sizeof( *start ) ) ;

	return GS_PacketQwc( end - start ) ;
}

int DG_WriteObjsPacketInit_CoverShadow( GS_QWORD *dst, GS_RENDER_CONTEXT *ctx, int pass )
{
	GS_MATERIAL_UPLOAD_PACKET	*material ;
	Vu1Work			*state ;
	GS_DMATAG			*tag ;
	GS_QWORD			*cursor ;
	GS_QWORD			*start ;
	int				i ;

	start = dst ;
	tag = ( GS_DMATAG * )dst ;
	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
	tag->vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	tag->vif[ 1 ] = SCE_VIF1_SET_FLUSH( 0 ) ;
	cursor = GS_BuildSpriteBatchHeader( dst + 1 ) ;

	tag = ( GS_DMATAG * )cursor ;
	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CALL, 0 ) ;
	tag->addr = GS_NativeDmaAddress( ctx->packet[ pass ] ) ;
	tag->vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	tag->vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;
	material = ( GS_MATERIAL_UPLOAD_PACKET * )( cursor + 1 ) ;
	material->init.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 12 ) ;
	material->init.vif[ 0 ] = MAT_VIF_STCYCL_1_1 ;
	material->init.vif[ 1 ] = MAT_VIF_UNPACK_STATE ;
	for( i = 0 ; i < 12 ; i++ ){
		material->state.qword[ i ] = default_vu1_work.qword[ i ] ;
	}

	state = &material->state.field ;
	state->scale.vx = ( float )( ctx->width / 2 ) ;
	state->scale.vy = ( float )( ctx->height / 2 ) ;
	state->fog_param1.u = ctx->renderParam[ 0 ] ;
	state->fog_param2.u = ctx->renderParam[ 1 ] ;
	state->fog_param3.f = ctx->farClipDistance ;
	state->fog_param4.u = ctx->farClipFlag ;
	state->pers = ctx->clipTestMatrix ;
	GS_NativeVuCaptureRecord( GS_NATIVE_VU_CAPTURE_COVER_SHADOW, start,
		( u_int )( ( GS_QWORD * )( material + 1 ) - start ) * sizeof( *start ) ) ;

	return GS_PacketQwc( ( GS_QWORD * )( material + 1 ) - start ) ;
}

int DG_WriteObjsPacketEnd( void *tag_addr )
{
	DG_DMATAG	*tag ;

	tag = ( DG_DMATAG * )tag_addr ;

	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
	tag->vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	tag->vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;

	return 1 ;
}

int DG_WriteTextureChangePacks( void *tag_addr, void *tex_packet )
{

	GS_DMATAG	*tag ;
	DECL_ALIGN16 static u_long64 tex_flush_packet[ 6 ] ALIGN16 = {
		SCE_GIF_SET_TAG( 2, 1, 0, 0, 0, 1 ),
		GS_GIF_REG_AD,
		0,
		GS_REG_TEXFLUSH,
		SCE_GS_SET_TEX2( SCE_GS_PSMT8, 0, 0, 0, 0, 0x2 ),
		GS_REG_TEX2_1
	} ;

	tag = ( GS_DMATAG * )tag_addr ;

	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CALL, 0 ) ;
	tag->addr = GS_NativeDmaAddress( tex_packet ) ;
	tag->vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	tag->vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;
	tag++ ;
	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, 3 ) ;
	tag->addr = GS_NativeDmaAddress( tex_flush_packet ) ;
	tag->vif[ 0 ] = SCE_VIF1_SET_FLUSH( 0 ) ;
	tag->vif[ 1 ] = SCE_VIF1_SET_DIRECT( 3, 0 ) ;
	tag++ ;

	return 2 ;
}

int DG_WriteTextureChangePacks2( void *tag_addr, DG_TEXTURE_LIST *tex_list, int which )
{

	DECL_ALIGN16 static u_long64 tex_flush_packet[ 6 ] ALIGN16 = {
		SCE_GIF_SET_TAG( 2, 1, 0, 0, 0, 1 ),
		GS_GIF_REG_AD,
		0,
		GS_REG_TEXFLUSH,
		SCE_GS_SET_TEX2( SCE_GS_PSMT8, 0, 0, 0, 0, 0x2 ),
		GS_REG_TEX2_1
	} ;
	DG_DMATAG		*dmatag ;
	int			size = 2 ;
	void			*tex_packet ;

	dmatag = ( DG_DMATAG * )tag_addr ;
	tex_packet = &tex_list->tex_packet[ which ] ;

	dmatag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CALL, 0 ) ;
	dmatag->addr = GS_NativeDmaAddress( tex_packet ) ;
	dmatag->vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	dmatag->vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;
	dmatag++ ;

	if( tex_list->move_link != NULL ){
		DG_TEX_MOVEREPLACE	*replace ;
		replace = tex_list->move_link ;
		while( replace != NULL ){
			dmatag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CALL, 0 ) ;
			dmatag->addr = GS_NativeDmaAddress( replace ) ;
			dmatag->vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
			dmatag->vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;
			dmatag++ ;
			size++ ;
			replace = replace->next ;
		}
	}
	if( tex_list->load_link != NULL ){
		DG_TEX_LOADREPLACE	*replace ;
		replace = tex_list->load_link ;
		while( replace != NULL ){
			dmatag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CALL, 0 ) ;
			dmatag->addr = GS_NativeDmaAddress( replace ) ;
			dmatag->vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
			dmatag->vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;
			dmatag++ ;
			size++ ;
			replace = replace->next ;
		}
	}

	dmatag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, 3 ) ;
	dmatag->addr = GS_NativeDmaAddress( tex_flush_packet ) ;
	dmatag->vif[ 0 ] = SCE_VIF1_SET_FLUSH( 0 ) ;
	dmatag->vif[ 1 ] = SCE_VIF1_SET_DIRECT( 3, 0 ) ;
	dmatag++ ;

	return size ;
}

int GS_CopyPacketBlock( GS_QWORD *dst, GS_QWORD const *src )
{
	GS_DMATAG	*tag ;
	int			i ;
	DECL_ALIGN16 static u_long64 tex_flush_packet[ 6 ] ALIGN16 = {
		SCE_GIF_SET_TAG( 2, 1, 0, 0, 0, 1 ),
		GS_GIF_REG_AD,
		0,
		GS_REG_TEXFLUSH,
		SCE_GS_SET_TEX2( SCE_GS_PSMT8, 0, 0, 0, 0, 0x2 ),
		GS_REG_TEX2_1
	} ;

	for( i = 0 ; i < 8 ; i++ ){
		dst[ i ] = src[ i ] ;
	}

	tag = ( GS_DMATAG * )( dst + 8 ) ;
	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, 3 ) ;
	tag->addr = GS_NativeDmaAddress( tex_flush_packet ) ;
	tag->vif[ 0 ] = SCE_VIF1_SET_FLUSH( 0 ) ;
	tag->vif[ 1 ] = SCE_VIF1_SET_DIRECT( 3, 0 ) ;

	return 9 ;
}

int DG_WriteFogChangePacks( void *tag_addr, int fogcol )
{
	DG_DMATAG	*dmatag ;
	DG_GIFTAG	*giftag ;
	DG_GSREG	*gsreg ;

	dmatag = ( DG_DMATAG * )tag_addr ;

	dmatag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 2 ) ;
	dmatag->vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	dmatag->vif[ 1 ] = SCE_VIF1_SET_DIRECT( 2, 0 ) ;
	dmatag++ ;

	giftag = ( DG_GIFTAG * )dmatag ;
	giftag->tag = SCE_GIF_SET_TAG( 1, 1, 0, 0, 0, 1 ) ;
	giftag->regs = GS_GIF_REG_AD ;
	giftag++ ;

	gsreg = ( DG_GSREG * )giftag ;
	gsreg->reg = GS_REG_FOGCOL ;
	gsreg->data = fogcol ;
	gsreg++ ;

	return 3 ;
}

int DG_WriteRasterMaskPacks( void *tag_addr, int mask )
{
	DG_DMATAG	*dmatag ;
	DG_GIFTAG	*giftag ;
	DG_GSREG	*gsreg ;

	dmatag = ( DG_DMATAG * )tag_addr ;

	dmatag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 2 ) ;
	dmatag->vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	dmatag->vif[ 1 ] = SCE_VIF1_SET_DIRECT( 2, 0 ) ;
	dmatag++ ;

	giftag = ( DG_GIFTAG * )dmatag ;
	giftag->tag = SCE_GIF_SET_TAG( 1, 1, 0, 0, 0, 1 ) ;
	giftag->regs = GS_GIF_REG_AD ;
	giftag++ ;

	gsreg = ( DG_GSREG * )giftag ;
	gsreg->reg = GS_REG_SCANMSK ;
	gsreg->data = mask ? 2 : 0 ;
	gsreg++ ;

	return 3 ;
}

int DG_WriteMipmapSettingPacks( void *tag_addr, DG_MIPMAP *mipmap )
{
	DG_DMATAG	*dmatag ;
	DG_GIFTAG	*giftag ;
	DG_GSREG	*gsreg ;

	dmatag = ( DG_DMATAG * )tag_addr ;

	dmatag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
	dmatag->vif[ 0 ] = SCE_VIF1_SET_FLUSHA( 0 ) ;
	dmatag->vif[ 1 ] = SCE_VIF1_SET_DIRECT( 4, 0 ) ;
	dmatag++ ;

	giftag = ( DG_GIFTAG * )dmatag ;
	giftag->tag = SCE_GIF_SET_TAG( 3, 1, 0, 0, 0, 1 ) ;
	giftag->regs = GS_GIF_REG_AD ;
	giftag++ ;

	gsreg = ( DG_GSREG * )giftag ;
	if( mipmap != NULL ){
		gsreg->reg = GS_REG_TEX1_1 ;
		gsreg->data = mipmap->tex1.data ;
		gsreg++ ;
		gsreg->reg = GS_REG_MIPTBP1_1 ;
		gsreg->data = mipmap->miptbp1.data ;
		gsreg++ ;
		gsreg->reg = GS_REG_MIPTBP2_1 ;
		gsreg->data = mipmap->miptbp2.data ;
		gsreg++ ;
	}else{
		gsreg->reg = GS_REG_TEX1_1 ;
		gsreg->data = SCE_GS_SET_TEX1( 1, 0, SCE_GS_LINEAR,
			SCE_GS_LINEAR, 0, 0, 0 ) ;
		gsreg++ ;
		gsreg->reg = GS_REG_NOP ;
		gsreg->data = 0 ;
		gsreg++ ;
		gsreg->reg = GS_REG_NOP ;
		gsreg->data = 0 ;
		gsreg++ ;
	}

	return 5 ;
}

int DG_WriteTextureFlushPacks( void *tag_addr )
{
	DECL_ALIGN16 static u_long64 tex_flush_packet[ 6 ] ALIGN16 = {
		SCE_GIF_SET_TAG( 2, 1, 0, 0, 0, 1 ),
		GS_GIF_REG_AD,
		0,
		GS_REG_TEXFLUSH,
		SCE_GS_SET_TEX2( SCE_GS_PSMT8, 0, 0, 0, 0, 0x2 ),
		GS_REG_TEX2_1
	} ;
	DG_DMATAG	*dmatag ;

	dmatag = ( DG_DMATAG * )tag_addr ;
	dmatag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, 3 ) ;
	dmatag->addr = GS_NativeDmaAddress( tex_flush_packet ) ;
	dmatag->vif[ 0 ] = SCE_VIF1_SET_FLUSH( 0 ) ;
	dmatag->vif[ 1 ] = SCE_VIF1_SET_DIRECT( 3, 0 ) ;

	return 1 ;
}
