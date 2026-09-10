#include "pc_runtime.h"
#include "mgs_type.h"
#include "draw_workspace.h"
#include "../../game/camera.h"
#include "native_clip.h"
#include "native_dma_bridge.h"
#include "native_model_registry.h"
#include "pc_model.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc_memory.h"
#include "libdg.h"
#include "libgv.h"
extern u_int MGS00_BreakModelHandle ;

#define MESH_MODEL_CULL_BYPASS		0x00100000u
#define MESH_MODEL_PACKET_ALT		0x01000000u
#define MESH_MODEL_TEX_VARIANT_1	0x10000000u
#define MESH_MODEL_TEX_VARIANT_0	0x20000000u

#define MESH_PART_FORCE_BLEND		0x00000010u
#define MESH_UNIT_TYPE_MASK		0x0000000fu
#define MESH_UNIT_STANDARD		0
#define MESH_UNIT_BLENDED		1
#define MESH_BLEND_INDEX_NONE		0xff
#define MESH_BLEND_MODE_MIXED		1
#define MESH_BLEND_MODE_DEFER		2
#define MESH_BLEND_MODE_NEUTRAL		3
#define MESH_DRAW_UV_SLOT_1		0x00000001u
#define MESH_DRAW_UV_SLOT_2		0x00000004u
#define MESH_DRAW_MODE_ALT		2
#define MESH_CULL_VISIBLE		1
#define MESH_CULL_REJECTED		4
#define EVM_PRIM_NORMAL			0x78
#define EVM_PRIM_IR			0x28

static inline __attribute__(( always_inline )) float MeshSafeDiv( float numerator, float denominator )
{
	return numerator / denominator ;
}

#define MESH_VIF_STCYCL( _cl, _wl ) \
	GS_VIF_CODE( ( (u_int)(_wl) << 8 ) | (u_int)(_cl), 0, GS_VIF_CMD_STCYCL, 0 )
#define MESH_VIF_UNPACK_MASK		0x10
#define MESH_VIF_UNPACK_TOPS		0x8000
#define MESH_VIF_UNPACK_MASKED( _addr, _num, _fmt ) \
	GS_VIF_CODE( (_addr), (_num), GS_VIF_CMD_UNPACK | (_fmt) | MESH_VIF_UNPACK_MASK, 0 )
#define MESH_VIF_STCYCL_1_1		MESH_VIF_STCYCL( 1, 1 )
#define MESH_VIF_STCYCL_6_6		MESH_VIF_STCYCL( 6, 6 )
#define MESH_VIF_STCYCL_6_1		MESH_VIF_STCYCL( 6, 1 )
#define MESH_VIF_FLUSHE			GS_VIF_CODE( 0, 0, GS_VIF_CMD_FLUSHE, 0 )
#define MESH_VIF_STMASK			GS_VIF_CODE( 0, 0, GS_VIF_CMD_STMASK, 0 )
#define MESH_VIF_MASK_STANDARD		0xffffc000u
#define MESH_VIF_MASK_BLENDED		0xffffffc0u
#define MESH_VIF_BLEND_ENABLE		0x0000c000u

#define MESH_PI				0x1.921fb6p+1f
#define MESH_HALF_PI			0x1.921fb6p+0f
#define MESH_QUARTER_PI			0x1.921fb6p-1f
#define MESH_TWO_PI			6.2831854820251465f

static FVECTOR GS_LastMeshViewDirection;

typedef union __attribute__(( may_alias )) _MESH_QWORD {
	GS_QWORD	q ;
	FVECTOR		v ;
	u_int		w[ 4 ] ;
	u_long64	d[ 2 ] ;
	float		f[ 4 ] ;
} MESH_QWORD TYPE_ALIGN16 ;

typedef struct _GS_MESHDRAW_WORK {
	FMATRIX	nearProj ;
	FMATRIX	clipTest ;
	FMATRIX	inv ;
	FMATRIX	view ;
	FVECTOR	viewport ;
	FMATRIX	local ;
	FMATRIX	light[ 2 ] ;
	MESH_QWORD	packet[ 64 ] ;
	int		currentTexVariant ;
	int		clipMode ;
	u_short	textureUv[ 8 ] ;
	u_int		vuState[ 2 ] ;
	GS_DRAW_WORKSPACE cull ;
	GS_PACKET_OUTPUT output ;
	int drawMode ;
	FVECTOR	viewDirection ;
} GS_MESHDRAW_WORK ;

static void MeshQueueNativeEvmRender( GS_MESHDRAW_WORK *work, AN_MODEL_UNIT const *unit,
	AN_MODEL_TEXTURE const textures[ 3 ], u_int packetKind,
	u_int packetIndex, u_int drawFlags, u_int vertexCount,
	u_int recordStreamWidth, u_int packetParam,
	u_char const *recordPalette, int blended, u_int uvSlot, int mscalCode,
	u_char const *const stream[ 3 ], u_int const streamSize[ 3 ] )
{
	AN_MODEL const		*model ;
	AN_MDL_DEF const	*definition ;
	GS_NATIVE_EVM_RENDER	packet ;
	DG_TEX const		*texture ;
	/* Wide on purpose: this difference is the guard against a unit that does
	   not belong to this model, and narrowing it could fake a valid index. */
	ptrdiff_t		unitIndex ;
	int			i, multiTexture ;

	if( unit == 0 || textures == 0 || stream == 0 || streamSize == 0 ||
		vertexCount < 3 || recordStreamWidth == 0 ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	model = unit->ownerModel ;
	if( model == 0 || model->fileData == 0 || model->units == 0 ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	unitIndex = unit - model->units ;
	if( unitIndex < 0 || unitIndex >= model->n_units ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	definition = ( AN_MDL_DEF const * )model->fileData ;
	memset( &packet, 0, sizeof( packet ) ) ;
	memset( packet.unit_palette_index, MESH_BLEND_INDEX_NONE,
		sizeof( packet.unit_palette_index ) ) ;
	memset( packet.record_palette_index, MESH_BLEND_INDEX_NONE,
		sizeof( packet.record_palette_index ) ) ;
	packet.packet_kind = packetKind ;
	packet.model_handle = AN_ModelResourceHandle( model->resource ) ;

	if( model->n_units != AN_ModelUnitCount( model->resource ) ||
		model->n_parts != AN_ModelPartCount( model->resource ) ) packet.model_handle = 0 ;
	if( GS_Environment( "GS_TRACE_ATTACH" ) != NULL && ACT_FrameCount % 30 == 0 &&
		model->n_units != AN_ModelUnitCount( model->resource ) ){
		fprintf( stderr, "[attach-mesh] frame=%u model=%p handle=%u unit=%td "
			"units=%d/%d matrices=%d source-joint=%x part-joint=%x\n",
			ACT_FrameCount, ( void * )model, packet.model_handle, unitIndex,
			model->n_units, AN_ModelUnitCount( model->resource ), model->matrixCount,
			( ( AN_MODEL_PART const * )unit->source.mdl )->jointId,
			model->parts[ unit->matchedPart ].jointId ) ;
	}
	packet.draw_mode = work->drawMode ;
	packet.unit_index = ( u_int )unitIndex ;
	packet.packet_index = packetIndex ;

	packet.packet_count = 1 ;
	for( i = 0 ; i < 3 ; i++ ){
		packet.texture_source_identity[ i ] =
			( unsigned long long )( uintptr_t )textures[ i ].texture ;
	}
	packet.primary_tri_id = AN_ModelTextureId( model->resource ) ;
	packet.model_magic = AN_ModelFormat( model->resource ) ;
	packet.create_flags = model->createFlags ;
	packet.model_flags = model->flags ;
	packet.unit_flags = unit->mdlFlags ;
	packet.draw_flags = drawFlags ;
	packet.effective_draw_flags = drawFlags & model->flags ;
	packet.vertex_count = vertexCount ;
	packet.stream_width = recordStreamWidth ;
	packet.unit_stream_width = streamSize[ 2 ] != 0 ? unit->bindingCopies : 0 ;
	packet.stream_dest = streamSize[ 2 ] != 0 ? unit->bindingPhase : 0 ;
	packet.blend_enabled = blended != 0 ;
	packet.packet_param = packetParam ;
	packet.uv_slot = uvSlot ;
	packet.mscal_code = mscalCode ;
	if( unit->paletteCount < 0 || unit->paletteCount > 8 ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	packet.unit_palette_count = unit->paletteCount ;
	memcpy( packet.unit_palette_index, unit->paletteIndex,
		sizeof( packet.unit_palette_index ) ) ;
	if( recordPalette != 0 ){
		memcpy( packet.record_palette_index, recordPalette,
			sizeof( packet.record_palette_index ) ) ;
	}
	multiTexture = 0 ;
	for( i = 0 ; i < 3 ; i++ ){
		if( streamSize[ i ] != 0 ){
			if( stream[ i ] == 0 ){
				GS_NativeRenderMarkDmaTaskConversionFailure() ;
				return ;
			}
			packet.stream_handle[ i ] = GS_NativeModelMeshRegister(
				stream[ i ], streamSize[ i ] ) ;
			if( packet.stream_handle[ i ] == 0 ){
				GS_NativeRenderMarkDmaTaskConversionFailure() ;
				return ;
			}
			packet.stream_size[ i ] = streamSize[ i ] ;
		}

		texture = textures[ i ].texture ;
		packet.texture_mask |= 1u << i ;
		if( texture == 0 ) continue ;
		if( i != 0 ) multiTexture = 1 ;
		memcpy( &packet.textures[ i ], texture,
			sizeof( packet.textures[ i ] ) ) ;
	}

	if( multiTexture ){
		if( GS_Environment( "GS_TRACE_BREAK_RENDER" ) != NULL &&
			packet.model_handle != 0 && packet.model_handle ==
			MGS00_BreakModelHandle ){
			fprintf( stderr,
				"[break-render] frame=%u phase=evm-queue handle=%u "
				"unit=%u packet=%u kind=%u verts=%u magic=%08x flags=%08x/%08x\n",
				ACT_FrameCount, packet.model_handle, packet.unit_index,
				packet.packet_index, packet.packet_kind, packet.vertex_count,
				packet.model_magic, packet.draw_flags,
				packet.effective_draw_flags ) ;
		}
		GS_NativeRenderQueueEvmRenderMulti( &packet ) ;
	}else{
		if( GS_Environment( "GS_TRACE_BREAK_RENDER" ) != NULL &&
			packet.model_handle != 0 && packet.model_handle ==
			MGS00_BreakModelHandle ){
			fprintf( stderr,
				"[break-render] frame=%u phase=evm-queue handle=%u "
				"unit=%u packet=%u kind=%u verts=%u magic=%08x flags=%08x/%08x\n",
				ACT_FrameCount, packet.model_handle, packet.unit_index,
				packet.packet_index, packet.packet_kind, packet.vertex_count,
				packet.model_magic, packet.draw_flags,
				packet.effective_draw_flags ) ;
		}
		GS_NativeRenderQueueEvmRender( &packet ) ;
	}
}

static MESH_QWORD *MeshAppendRef( MESH_QWORD *tag, void *addr, int qwc,
					  u_int vif0, u_int vif1 )
{
	GS_DMATAG	*dmaTag ;

	dmaTag = ( GS_DMATAG * )tag ;
	dmaTag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, qwc ) ;
	dmaTag->addr = GS_NativeDmaAddress( addr ) ;
	dmaTag->vif[ 0 ] = vif0 ;
	dmaTag->vif[ 1 ] = vif1 ;
	return tag + 1 ;
}

static int MeshReadFirstBlendMode( GS_MESHDRAW_WORK *work, int index )
{
	int	mode ;

	mode = work->cull.flags[ index ] & 3 ;
	return mode ;
}

static int MeshCopyBlendAndReadMode( GS_MESHDRAW_WORK *work, MESH_QWORD *dest, MESH_QWORD const *source, int index )
{
	int	mode ;

	memcpy( dest, source, sizeof( FMATRIX ) ) ;
	mode = work->cull.flags[ index ] & 3 ;
	return mode ;
}

typedef union _MESH_FLOAT_BITS {
	float	value ;
	u_int	word ;
} MESH_FLOAT_BITS ;

static float MeshAbs( float value )
{
	MESH_FLOAT_BITS	bits ;

	bits.value = value ;
	bits.word &= 0x7fffffffu ;
	return bits.value ;
}

static int MeshNegative( float value )
{
	MESH_FLOAT_BITS	bits ;

	bits.value = value ;
	return bits.word >> 31 ;
}

static float MeshAtanDirection( float x, float y )
{
	float	ax, ay, ratio, square, cube, fourth, fifth ;
	float	seventh, ninth, eleventh, thirteenth, fifteenth, angle ;
	int	negativeX, negativeY, yDominant ;

	negativeX = MeshNegative( x ) ;
	negativeY = MeshNegative( y ) ;
	ax = MeshAbs( x ) ;
	ay = MeshAbs( y ) ;

	if( ay < ax ){
		yDominant = 1 ;
		ratio = MeshSafeDiv( ay - ax, ax + ay ) ;
	}else{
		yDominant = 0 ;
		ratio = MeshSafeDiv( ax - ay, ax + ay ) ;
	}

	square = ratio * ratio ;
	cube = ratio * square ;
	fourth = cube * ratio ;
	fifth = square * cube ;
	seventh = square * fifth ;
	ninth = fifth * fourth ;
	eleventh = seventh * fourth ;
	thirteenth = ninth * fourth ;
	fifteenth = eleventh * fourth ;
	angle = ratio * 0.9999993443489075f ;
	angle += cube * -0.33329856395721436f ;
	angle += fifth * 0.19946447014808655f ;
	angle += seventh * -0.1390853375196457f ;
	angle += ninth * 0x1.8aefbep-4f ;
	angle += eleventh * -0.055909886956214905f ;
	angle += thirteenth * 0.021861229091882706f ;
	angle += fifteenth * -0x1.09afcep-8f ;
	angle += MESH_QUARTER_PI ;

	if( yDominant ){
		angle = MESH_HALF_PI - angle ;
	}
	if( negativeY ){
		angle = MESH_PI - angle ;
	}
	if( negativeX ){
		angle = -angle ;
	}
	if( angle > MESH_PI ){
		angle -= MESH_TWO_PI ;
	}else if( angle < -MESH_PI ){
		angle += MESH_TWO_PI ;
	}
	return angle ;
}

static float MeshSinPolynomial( float angle )
{
	float	square, cube, fifth, seventh, ninth, result ;

	square = angle * angle ;
	cube = angle * square ;
	fifth = cube * square ;
	seventh = fifth * square ;
	ninth = seventh * square ;
	result = angle ;
	result += cube * -0x1.555548p-3f ;
	result += fifth * 0x1.110e7cp-7f ;
	result += seventh * -0.00019807414f ;
	result += ninth * 0.000002601887f ;
	return result ;
}

static void MeshBuildViewDirection( GS_RENDER_CONTEXT *ctx, GS_MESHDRAW_WORK *work )
{
	FVECTOR	axis, cross ;
	float	angle, sineArg, cosineArg ;

	axis.vx = DG_LightMatrix.m[ 0 ][ 0 ] ;
	axis.vy = DG_LightMatrix.m[ 1 ][ 0 ] ;
	axis.vz = DG_LightMatrix.m[ 2 ][ 0 ] ;
	axis.vw = 0.0f ;

	cross.vx = ctx->viewMatrix.m[ 2 ][ 1 ] * axis.vz -
		ctx->viewMatrix.m[ 2 ][ 2 ] * axis.vy ;
	cross.vy = ctx->viewMatrix.m[ 2 ][ 2 ] * axis.vx -
		ctx->viewMatrix.m[ 2 ][ 0 ] * axis.vz ;
	cross.vz = ctx->viewMatrix.m[ 2 ][ 0 ] * axis.vy -
		ctx->viewMatrix.m[ 2 ][ 1 ] * axis.vx ;

	if( cross.vx == 0.0f && cross.vy == 0.0f ){
		work->viewDirection = GS_LastMeshViewDirection ;
	}else{
		angle = MeshAtanDirection( cross.vx, cross.vy ) ;

		sineArg = angle + MESH_PI ;
		if( MeshAbs( sineArg ) > MESH_HALF_PI ){
			if( MeshNegative( sineArg ) ){
				sineArg = MeshAbs( sineArg ) - MESH_PI ;
			}else{
				sineArg = MESH_PI - sineArg ;
			}
		}
		work->viewDirection.vx = -MeshSinPolynomial( sineArg ) ;

		if( MeshNegative( angle ) ){
			cosineArg = MESH_HALF_PI + angle ;
		}else{
			cosineArg = MESH_HALF_PI - angle ;
		}
		work->viewDirection.vy = MeshSinPolynomial( cosineArg ) ;
	}

	work->viewDirection.vz = 0.03125f ;
	work->viewDirection.vw = 0.0f ;
	GS_LastMeshViewDirection = work->viewDirection ;
}

static void MeshStartMatrixUpload( AN_MODEL *model, GS_MESHDRAW_WORK *work )
{
	if( model->matrixCount != 0 ){
		memcpy( work->cull.matrices, model->worldMats,
			( size_t )model->matrixCount * sizeof( FMATRIX ) ) ;
	}
}

static int MeshCullAndUpload( AN_MODEL *model, GS_MESHDRAW_WORK *work )
{
	AN_MDL_DEF	*definition ;
	DECL_ALIGN16 FMATRIX		clipLocal ALIGN16 ;
	int		result ;

	definition = ( AN_MDL_DEF * )model->fileData ;
	{
		FVECTOR scale ;
		GS_NATIVE_CLIP_FLAGS flags ;

		GS_NativeMulMatrix( &clipLocal, &work->clipTest, &work->local ) ;
		scale.vx = work->viewport.vx / 2000.0f ;
		scale.vy = work->viewport.vy / 2000.0f ;
		scale.vz = 1.0f ;
		scale.vw = 1.0f ;
		flags = GS_NativeClassifyAabb( &clipLocal, AN_ModelBoundsMinimum( model->resource ),
			AN_ModelBoundsMaximum( model->resource ), &scale ) ;
		result = ( int )flags.andFlags ;

		if( GS_Environment( "GS_DIAG_DISABLE_CULL" ) != NULL ) result = 0 ;
	}

	MeshStartMatrixUpload( model, work ) ;
	GS_MEMORY_BARRIER() ;
	return result ;
}

static void SetMatrixInitPacket( GS_MESHDRAW_WORK *work, AN_MODEL *model )
{
	MESH_QWORD		*packet ;
	MESH_QWORD const	*matrix ;
	GS_QWORD const		*light ;
	u_long64		prim ;
	int			i ;
	GS_NATIVE_EVM_LOCAL_PARAM nativePacket ;

	packet = work->packet ;

	packet[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
	packet[ 0 ].w[ 2 ] = 0 ;
	packet[ 0 ].w[ 3 ] = MESH_VIF_FLUSHE ;
	packet[ 1 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
	packet[ 1 ].w[ 2 ] = MESH_VIF_STCYCL_1_1 ;
	packet[ 1 ].w[ 3 ] = GS_VIF_UNPACK( 0x0008, 4, GS_VIF_UNPACK_V4_32, 0 ) ;

	matrix = ( MESH_QWORD const * )&work->clipTest ;
	for( i = 0 ; i < 4 ; i++ ){
		packet[ i + 2 ] = matrix[ i ] ;
	}

	packet[ 6 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 6 ) ;
	packet[ 6 ].w[ 2 ] = MESH_VIF_STCYCL_1_1 ;
	packet[ 6 ].w[ 3 ] = GS_VIF_UNPACK( 0x0010, 6, GS_VIF_UNPACK_V4_32, 0 ) ;
	matrix = ( MESH_QWORD const * )&work->inv ;
	for( i = 0 ; i < 4 ; i++ ){
		packet[ i + 7 ] = matrix[ i ] ;
	}

	packet[ 11 ].w[ 0 ] = 0 ;
	packet[ 11 ].f[ 1 ] = 1.0f - ( float )model->fade * 0.0078125f ;
	packet[ 11 ].w[ 2 ] = 0 ;
	packet[ 11 ].w[ 3 ] = 0 ;
	packet[ 12 ].v = work->viewDirection ;

	packet[ 13 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
	packet[ 13 ].w[ 2 ] = MESH_VIF_STCYCL_1_1 ;
	packet[ 13 ].w[ 3 ] = GS_VIF_UNPACK( 0x0040, 4, GS_VIF_UNPACK_V4_32, 0 ) ;
	packet[ 18 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 8 ) ;
	packet[ 18 ].w[ 2 ] = MESH_VIF_STCYCL_1_1 ;
	packet[ 18 ].w[ 3 ] = GS_VIF_UNPACK( 0x0018, 8, GS_VIF_UNPACK_V4_32, 0 ) ;

	light = ( GS_QWORD const * )model->light ;
	for( i = 0 ; i < 8 ; i++ ){
		( ( MESH_QWORD * )work->light )[ i ].q = light[ i ] ;
	}
	prim = EVM_PRIM_NORMAL ;

	if( ( DG_DisplayStatus & DG_STATE_IR_MODE ) &&
		( model->createFlags & DG_EVMOBJ_IRREACTION ) ){
		static FMATRIX ir_light[ 2 ] = {
			{{{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}},
			{{{255, 255, 255, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {128, 128, 128, 128}}}
		} ;

		for( i = 0 ; i < 8 ; i++ ){
			( ( MESH_QWORD * )work->light )[ i ].q =
				( ( MESH_QWORD * )ir_light )[ i ].q ;
		}
		work->light[ 0 ].m[ 0 ][ 0 ] = work->view.m[ 2 ][ 0 ] ;
		work->light[ 0 ].m[ 1 ][ 0 ] = work->view.m[ 2 ][ 1 ] ;
		work->light[ 0 ].m[ 2 ][ 0 ] = work->view.m[ 2 ][ 2 ] ;
		prim = EVM_PRIM_IR ;
	}
	work->light[ 1 ].m[ 3 ][ 3 ] = ( float )model->poly_alpha ;

	packet[ 14 ].d[ 0 ] = GS_GIF_TAG( 0, 1, 1, prim | GS_PRIM_TRISTRIP,
		GS_GIF_FLG_PACKED, 3 ) ;
	packet[ 14 ].d[ 1 ] = GS_GIF_REGS_3( GS_GIF_REG_ST,
		GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;
	packet[ 15 ].d[ 0 ] = GS_GIF_TAG( 0, 1, 1, prim | GS_PRIM_TRISTRIP,
		GS_GIF_FLG_PACKED, 5 ) ;
	packet[ 15 ].d[ 1 ] = GS_GIF_REGS_5( GS_GIF_REG_ST, GS_GIF_REG_NOP,
		GS_GIF_REG_NOP, GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;
	packet[ 16 ].d[ 0 ] = GS_GIF_TAG( 0, 1, 1, prim | GS_PRIM_TRIFAN,
		GS_GIF_FLG_PACKED, 5 ) ;
	packet[ 16 ].d[ 1 ] = GS_GIF_REGS_5( GS_GIF_REG_ST, GS_GIF_REG_NOP,
		GS_GIF_REG_NOP, GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;

	if( model->createFlags & MESH_MODEL_PACKET_ALT ){
		packet[ 17 ].w[ 0 ] = GS_GIF_REGS_5( GS_GIF_REG_NOP, GS_GIF_REG_ST,
			GS_GIF_REG_NOP, GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;
		packet[ 17 ].w[ 1 ] = 0 ;
		packet[ 17 ].w[ 2 ] = GS_GIF_REGS_5( GS_GIF_REG_NOP, GS_GIF_REG_NOP,
			GS_GIF_REG_ST, GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;
		packet[ 17 ].w[ 3 ] = GS_GIF_REGS_5( GS_GIF_REG_ST, GS_GIF_REG_NOP,
			GS_GIF_REG_NOP, GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;
	}else{
		packet[ 17 ].w[ 0 ] = 0 ;
		packet[ 17 ].w[ 1 ] = GS_GIF_REGS_5( GS_GIF_REG_ST, GS_GIF_REG_NOP,
			GS_GIF_REG_NOP, GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;
		packet[ 17 ].w[ 2 ] = GS_GIF_REGS_5( GS_GIF_REG_NOP, GS_GIF_REG_ST,
			GS_GIF_REG_NOP, GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;
		packet[ 17 ].w[ 3 ] = GS_GIF_REGS_5( GS_GIF_REG_NOP, GS_GIF_REG_NOP,
			GS_GIF_REG_ST, GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;
	}

	for( i = 0 ; i < 8 ; i++ ){
		packet[ i + 19 ] = ( ( MESH_QWORD * )work->light )[ i ] ;
	}
	memset( &nativePacket, 0, sizeof( nativePacket ) ) ;
	memcpy( nativePacket.light_dir, &work->light[ 0 ],
		sizeof( nativePacket.light_dir ) ) ;
	memcpy( nativePacket.light_col, &work->light[ 1 ],
		sizeof( nativePacket.light_col ) ) ;
	nativePacket.matrix_count = model->matrixCount ;
	nativePacket.matrix_data_size = model->matrixCount * sizeof( FMATRIX ) ;
	nativePacket.create_flags = model->createFlags ;
	nativePacket.model_flags = model->flags ;
	nativePacket.poly_alpha = model->poly_alpha ;
	nativePacket.is_ir_mode = ( DG_DisplayStatus & DG_STATE_IR_MODE ) != 0 &&
		( model->createFlags & DG_EVMOBJ_IRREACTION ) != 0 ;
	nativePacket.fade = model->fade ;
	nativePacket.model_handle =
		AN_ModelResourceHandle( model->resource ) ;
	GS_NativeRenderQueueEvmLocal( &nativePacket, work->cull.matrices ) ;
	GS_WritePacketOutput( &work->output, packet, 27 ) ;
}

static int AN_BuildBlendPacket( GS_MESHDRAW_WORK *work, AN_MODEL_UNIT *unit, AN_SKELETON *skeleton, int force )
{
	MESH_QWORD		*packet, *dest ;
	MESH_QWORD const	*source ;
	int			blendCount, index, mode, newMode ;
	int			i ;

	( void )skeleton ;
	packet = work->packet ;
	blendCount = unit->paletteCount ;

	packet[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, blendCount * 4 + 1 ) ;
	packet[ 0 ].w[ 2 ] = MESH_VIF_STCYCL_1_1 ;
	packet[ 0 ].w[ 3 ] = 0 ;
	packet[ 1 ].w[ 0 ] = 0 ;
	packet[ 1 ].w[ 1 ] = 0 ;
	packet[ 1 ].w[ 2 ] = MESH_VIF_FLUSHE ;
	packet[ 1 ].w[ 3 ] = GS_VIF_UNPACK(
		0x0020, blendCount * 4, GS_VIF_UNPACK_V4_32, 0 ) ;

	index = unit->paletteIndex[ 0 ] ;
	source = ( MESH_QWORD const * )&work->cull.matrices[ index ] ;
	packet[ 2 ] = source[ 0 ] ;
	packet[ 3 ] = source[ 1 ] ;
	packet[ 4 ] = source[ 2 ] ;
	packet[ 5 ] = source[ 3 ] ;
	mode = MeshReadFirstBlendMode( work, index ) ;

	dest = &packet[ 6 ] ;
	for( i = 1 ; i < blendCount ; i++, dest += 4 ){
		index = unit->paletteIndex[ i ] ;
		if( index == MESH_BLEND_INDEX_NONE ){
			continue ;
		}
		source = ( MESH_QWORD const * )&work->cull.matrices[ index ] ;
		newMode = MeshCopyBlendAndReadMode( work, dest, source, index ) ;
		if( mode != newMode ){
			if( mode == MESH_BLEND_MODE_NEUTRAL ){
				mode = newMode ;
			}else if( newMode != MESH_BLEND_MODE_NEUTRAL ){
				mode = MESH_BLEND_MODE_MIXED ;
			}
		}
	}

	if( mode == MESH_BLEND_MODE_DEFER && !force ){
		return 0 ;
	}
	GS_WritePacketOutput( &work->output, packet, blendCount * 4 + 2 ) ;
	return 1 ;
}

static void GS_BuildSubmeshPacket( GS_MESHDRAW_WORK *work, AN_MODEL_UNIT *unit, int blended )
{
	AN_MESH_PACKET	*record ;
	MESH_QWORD		*packet, *cursor ;
	u_char			*streamA, *streamB, *streamC ;
	u_int			drawFlags, blendVif ;
	int			packetCount, packetSize, qwc, textureIndex ;
	u_char const		*nativeStream[ 3 ] ;
	u_int			nativeStreamSize[ 3 ] ;
	u_int			nativePacketIndex ;

	packet = work->packet ;
	record = unit->meshPackets ;
	packetCount = unit->n_packs ;
	streamA = unit->vertexStream ;
	streamB = 0 ;
	if( unit->ownerModel->createFlags & MESH_MODEL_TEX_VARIANT_0 ){
		streamB = ( u_char * )unit->activeColors ;
	}
	streamC = unit->bindingStream ;
	blendVif = blended ? MESH_VIF_BLEND_ENABLE : 0 ;
	nativePacketIndex = 0 ;

	while( packetCount-- > 0 ){
		__builtin_prefetch( record + 2 ) ;
		cursor = packet ;
		packetSize = 0 ;
		nativeStream[ 0 ] = streamA ;
		nativeStream[ 1 ] = streamB ;
		nativeStream[ 2 ] = streamC ;
		nativeStreamSize[ 0 ] = 0 ;
		nativeStreamSize[ 1 ] = 0 ;
		nativeStreamSize[ 2 ] = 0 ;

		if( record->textures[ 0 ].texture ){
			cursor = MeshAppendRef( cursor, &record->textures[ 0 ].texture->tex_trans,
				8, MESH_VIF_STCYCL_1_1,
				GS_VIF_UNPACK( 0x80c8, 8, GS_VIF_UNPACK_V4_32, 0 ) ) ;
			packetSize++ ;
		}
		if( record->textures[ 1 ].texture ){
			cursor = MeshAppendRef( cursor, &record->textures[ 1 ].texture->tex_trans,
				8, MESH_VIF_STCYCL_1_1,
				GS_VIF_UNPACK( 0x80c0, 8, GS_VIF_UNPACK_V4_32, 0 ) ) ;
			packetSize++ ;
		}
		if( record->textures[ 2 ].texture ){
			cursor = MeshAppendRef( cursor, &record->textures[ 2 ].texture->tex_trans,
				8, MESH_VIF_STCYCL_1_1,
				GS_VIF_UNPACK( 0x80b8, 8, GS_VIF_UNPACK_V4_32, 0 ) ) ;
			packetSize++ ;
		}

		if( streamA ){
			qwc = ( record->vertexCount * record->stride * 8 + 15 ) >> 4 ;
			nativeStreamSize[ 0 ] = qwc * 16 ;
			cursor = MeshAppendRef( cursor, streamA, qwc,
				MESH_VIF_STCYCL( 6, record->stride ),
				GS_VIF_UNPACK( 0x80d8, qwc * 2, GS_VIF_UNPACK_V4_16, 0 ) ) ;
			streamA += qwc * 16 ;
			packetSize++ ;
		}
		if( streamB ){
			qwc = ( record->vertexCount + 3 ) / 4 ;
			nativeStreamSize[ 1 ] = qwc * 16 ;
			cursor = MeshAppendRef( cursor, streamB, qwc, MESH_VIF_STCYCL_6_1,
				GS_VIF_UNPACK( 0xc0dd, qwc * 4, GS_VIF_UNPACK_V4_8, 0 ) ) ;
			streamB += qwc * 16 ;
			packetSize++ ;
		}
		if( streamC ){
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
			cursor[ 0 ].w[ 2 ] = MESH_VIF_STMASK ;
			cursor[ 0 ].w[ 3 ] = MESH_VIF_MASK_STANDARD ;
			qwc = ( record->vertexCount * unit->bindingCopies + 1 ) / 2 ;
			nativeStreamSize[ 2 ] = qwc * 16 ;
			cursor = MeshAppendRef( cursor + 1, streamC, qwc,
				MESH_VIF_STCYCL( 6, unit->bindingCopies ),
				MESH_VIF_UNPACK_MASKED(
					( unit->bindingPhase + 0xd8 ) | MESH_VIF_UNPACK_TOPS,
					qwc * 2, GS_VIF_UNPACK_V4_16 ) ) ;
			streamC += qwc * 16 ;
			packetSize += 2 ;
		}

		drawFlags = record->flags ;
		if( drawFlags ){
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 1 ) ;
			cursor[ 0 ].w[ 2 ] = MESH_VIF_STCYCL_1_1 ;
			cursor[ 0 ].w[ 3 ] = GS_VIF_UNPACK( 0x8000, 1, GS_VIF_UNPACK_V4_32, 0 ) ;
			cursor[ 1 ].w[ 0 ] = record->vertexCount ;
			cursor[ 1 ].w[ 1 ] = drawFlags & unit->ownerModel->flags ;
			cursor[ 1 ].w[ 2 ] = blendVif ;
			cursor[ 2 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
			cursor[ 2 ].w[ 2 ] = 0 ;
			textureIndex = ( drawFlags & MESH_DRAW_UV_SLOT_1 ) != 0 ;
			if( drawFlags & MESH_DRAW_UV_SLOT_2 ){
				textureIndex += 2 ;
			}
			MeshQueueNativeEvmRender( work, unit, record->textures, 0,
				nativePacketIndex, drawFlags, record->vertexCount,
				record->stride, 0, 0, blended, textureIndex,
				( int )( short )work->textureUv[ textureIndex ],
				nativeStream, nativeStreamSize ) ;
			cursor[ 2 ].w[ 3 ] = GS_VIF_CODE(
				( int )( short )work->textureUv[ textureIndex ], 0, GS_VIF_CMD_MSCAL, 0 ) ;
			packetSize += 3 ;
			GS_WritePacketOutput( &work->output, packet, packetSize ) ;
		}
		record++ ;
		nativePacketIndex++ ;
	}
}

static void GS_BuildSubmeshPacketBlended( GS_MESHDRAW_WORK *work, AN_MODEL_UNIT *unit, int blended )
{
	AN_SKIN_PACKET	*record ;
	MESH_QWORD			*packet, *cursor ;
	MESH_QWORD const		*source ;
	u_char				*streamA, *streamB, *streamC ;
	u_int				drawFlags, blendVif ;
	int				packetCount, packetSize, qwc, textureIndex ;
	int				i, index, vuAddress ;
	u_char const			*nativeStream[ 3 ] ;
	u_int				nativeStreamSize[ 3 ] ;
	u_int				nativePacketIndex ;

	packet = work->packet ;
	record = unit->skinPackets ;
	packetCount = unit->n_packs ;
	streamA = unit->vertexStream ;
	streamB = ( u_char * )unit->activeColors ;
	streamC = unit->bindingStream ;
	blendVif = blended ? MESH_VIF_BLEND_ENABLE : 0 ;
	nativePacketIndex = 0 ;

	while( packetCount-- > 0 ){
		__builtin_prefetch( record + 2 ) ;
		cursor = packet ;
		packetSize = 0 ;
		nativeStream[ 0 ] = streamA ;
		nativeStream[ 1 ] = streamB ;
		nativeStream[ 2 ] = streamC ;
		nativeStreamSize[ 0 ] = 0 ;
		nativeStreamSize[ 1 ] = 0 ;
		nativeStreamSize[ 2 ] = 0 ;

		if( record->textures[ 0 ].texture ){
			cursor = MeshAppendRef( cursor, &record->textures[ 0 ].texture->tex_trans,
				8, MESH_VIF_STCYCL_1_1,
				GS_VIF_UNPACK( 0x80c8, 8, GS_VIF_UNPACK_V4_32, 0 ) ) ;
			packetSize++ ;
		}
		if( record->textures[ 1 ].texture ){
			cursor = MeshAppendRef( cursor, &record->textures[ 1 ].texture->tex_trans,
				8, MESH_VIF_STCYCL_1_1,
				GS_VIF_UNPACK( 0x80c0, 8, GS_VIF_UNPACK_V4_32, 0 ) ) ;
			packetSize++ ;
		}
		if( record->textures[ 2 ].texture ){
			cursor = MeshAppendRef( cursor, &record->textures[ 2 ].texture->tex_trans,
				8, MESH_VIF_STCYCL_1_1,
				GS_VIF_UNPACK( 0x80b8, 8, GS_VIF_UNPACK_V4_32, 0 ) ) ;
			packetSize++ ;
		}

		if( streamA ){
			qwc = record->vertexCount * 3 ;
			nativeStreamSize[ 0 ] = qwc * 16 ;
			cursor = MeshAppendRef( cursor, streamA, qwc, MESH_VIF_STCYCL_6_6,
				GS_VIF_UNPACK(
					0x80d8, record->vertexCount * 6, GS_VIF_UNPACK_V4_16, 0 ) ) ;
			streamA += record->vertexCount * 0x30 ;
			packetSize++ ;
		}
		if( streamB ){
			qwc = ( record->vertexCount + 3 ) >> 2 ;
			nativeStreamSize[ 1 ] = qwc * 16 ;
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
			cursor[ 0 ].w[ 2 ] = MESH_VIF_STMASK ;
			cursor[ 0 ].w[ 3 ] = MESH_VIF_MASK_BLENDED ;
			cursor = MeshAppendRef( cursor + 1, streamB, qwc, MESH_VIF_STCYCL_6_1,
				MESH_VIF_UNPACK_MASKED( 0xc0dc, qwc * 4, GS_VIF_UNPACK_V4_8 ) ) ;
			streamB += qwc * 16 ;
			packetSize += 2 ;
		}
		if( streamC ){
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
			cursor[ 0 ].w[ 2 ] = MESH_VIF_STMASK ;
			cursor[ 0 ].w[ 3 ] = MESH_VIF_MASK_STANDARD ;
			qwc = ( record->vertexCount * unit->bindingCopies + 1 ) / 2 ;
			nativeStreamSize[ 2 ] = qwc * 16 ;
			cursor = MeshAppendRef( cursor + 1, streamC, qwc,
				MESH_VIF_STCYCL( 6, unit->bindingCopies ),
				MESH_VIF_UNPACK_MASKED(
					( unit->bindingPhase + 0xd8 ) | MESH_VIF_UNPACK_TOPS,
					qwc * 2, GS_VIF_UNPACK_V4_16 ) ) ;
			streamC += qwc * 16 ;
			packetSize += 2 ;
		}

		drawFlags = record->flags ;
		if( drawFlags ){
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 1 ) ;
			cursor[ 0 ].w[ 2 ] = MESH_VIF_STCYCL_1_1 ;
			cursor[ 0 ].w[ 3 ] = GS_VIF_UNPACK( 0x8000, 1, GS_VIF_UNPACK_V4_32, 0 ) ;
			cursor[ 1 ].w[ 0 ] = record->vertexCount ;
			cursor[ 1 ].w[ 1 ] = drawFlags & unit->ownerModel->flags ;
			cursor[ 1 ].w[ 2 ] = blendVif ;
			cursor[ 1 ].w[ 3 ] = record->influenceCount ;
			cursor += 2 ;
			packetSize += 2 ;

			vuAddress = 0x20 ;
			for( i = 0 ; i < 8 ; i++, vuAddress += 4 ){
				index = record->paletteIndex[ i ] ;
				if( index == MESH_BLEND_INDEX_NONE ){
					continue ;
				}
				cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
				cursor[ 0 ].w[ 2 ] = MESH_VIF_FLUSHE ;
				cursor[ 0 ].w[ 3 ] = GS_VIF_UNPACK(
					vuAddress, 4, GS_VIF_UNPACK_V4_32, 0 ) ;
				source = ( MESH_QWORD const * )&work->cull.matrices[ index ] ;
				cursor[ 1 ] = source[ 0 ] ;
				cursor[ 2 ] = source[ 1 ] ;
				cursor[ 3 ] = source[ 2 ] ;
				cursor[ 4 ] = source[ 3 ] ;
				cursor += 5 ;
				packetSize += 5 ;
			}

			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
			cursor[ 0 ].w[ 2 ] = 0 ;
			textureIndex = 4 + ( ( drawFlags & MESH_DRAW_UV_SLOT_1 ) != 0 ) ;
			if( drawFlags & MESH_DRAW_UV_SLOT_2 ){
				textureIndex += 2 ;
			}
			MeshQueueNativeEvmRender( work, unit, record->textures, 1,
				nativePacketIndex, drawFlags, record->vertexCount, 6,
				record->influenceCount, record->paletteIndex, blended,
				textureIndex, ( int )( short )work->textureUv[ textureIndex ],
				nativeStream, nativeStreamSize ) ;
			cursor[ 0 ].w[ 3 ] = GS_VIF_CODE(
				( int )( short )work->textureUv[ textureIndex ], 0, GS_VIF_CMD_MSCAL, 0 ) ;
			packetSize++ ;
			GS_WritePacketOutput( &work->output, packet, packetSize ) ;
		}
		record++ ;
		nativePacketIndex++ ;
	}
}

static void ChainEvmObj( GS_MESHDRAW_WORK *work, AN_MODEL *model )
{
	AN_MODEL_UNIT	*unit ;
	u_int		partFlags, type ;
	int		count, blended ;

	SetMatrixInitPacket( work, model ) ;
	unit = model->units ;
	count = model->n_units ;
	while( count-- > 0 ){
		if( ( ( model->jointMask >> ( unit->matchedPart & 63 ) ) & 1 ) == 0 ){
			partFlags = model->parts[ unit->matchedPart ].flags ;
			if( ( partFlags & AN_JOINT_ENABLE_MASK ) == 0 ){
				type = unit->mdlFlags & MESH_UNIT_TYPE_MASK ;
				if( type == MESH_UNIT_STANDARD ){
					if( partFlags & MESH_PART_FORCE_BLEND ){
						AN_BuildBlendPacket( work, unit, model->skeleton, 1 ) ;
						blended = 1 ;
					}else{
						blended = AN_BuildBlendPacket( work, unit, model->skeleton, 0 ) ;
						if( !blended ){
							unit++ ;
							continue ;
						}
					}
					GS_BuildSubmeshPacket( work, unit, blended ) ;
				}else if( type == MESH_UNIT_BLENDED ){
					GS_BuildSubmeshPacketBlended( work, unit, 1 ) ;
				}
			}
		}
		unit++ ;
	}
}

static int MeshInitWorkspace( GS_DRAW_WORKSPACE *work, GS_SCENE_BUCKET const *bucket )
{
	AN_MODEL const *model ;
	int i, matrixCount = 0 ;

	model = ( AN_MODEL const * )bucket->head.next ;
	for( i = 0 ; i < bucket->count ; i++ ){
		if( model->matrixCount < 0 ) return 0 ;
		if( matrixCount < model->matrixCount ) matrixCount = model->matrixCount ;
		model = ( AN_MODEL const * )model->node.next ;
	}
	return GS_InitDrawWorkspace( work, matrixCount, matrixCount ) ;
}

static void _DG_ChainEvmChanl( GS_RENDER_CONTEXT *ctx, u_int pass, GS_SCENE_BUCKET *drawList, int mode )
{
	GS_QWORD		*payloadEnd ;
	GS_MESHDRAW_WORK storage = { 0 }, *work ;
	AN_MODEL		*model ;
	AN_MDL_DEF		*definition ;
	DG_TEXTURE_LIST		*texture ;
	u_int			layerMask, flags, variant ;
	int			count, size, cullResult ;
	int			currentTexture, semiTrans, drawModel ;

	count = drawList->count ;
	if( count == 0 ){
		return ;
	}
	work = &storage ;
	if( !MeshInitWorkspace( &work->cull, drawList ) ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	work->drawMode = mode ;
	work->nearProj = ctx->nearProjMatrix ;
	work->inv = ctx->invMatrix ;
	work->view = ctx->viewMatrix ;
	work->clipTest = ctx->clipTestMatrix ;
	work->viewport.vx = ( float )( ctx->width / 2 ) ;
	work->viewport.vy = ( float )( ctx->height / 2 ) ;
	work->currentTexVariant = -1 ;
	work->vuState[ 0 ] = 0 ;
	work->vuState[ 1 ] = 0 ;
	layerMask = 0x100u << ( ctx->layer & 31 ) ;
	MeshBuildViewDirection( ctx, work ) ;

	GS_MEMORY_BARRIER() ;
	if( !DG_OpenDmaTaskBounded( DG_DMA_VIF1, NULL, 0, &payloadEnd ) ){
		GS_FreeDrawWorkspace( &work->cull ) ;
		return ;
	}
	FlushCache( 0 ) ;
	GS_InitPacketOutput( &work->output, DG_CurrentDmaAddr, payloadEnd ) ;
	size = SetEvmInitPacket( work->packet, ctx, mode ) ;
	GS_WritePacketOutput( &work->output, work->packet, size ) ;

	model = ( AN_MODEL * )drawList->head.next ;
	currentTexture = -1 ;
	semiTrans = 0 ;
	while( count-- > 0 ){
		flags = model->createFlags ;

		if( ( flags & layerMask ) == 0 && ( model->groupMask & DG_CurrentGroupID ) != 0 ){
			drawModel = 1 ;
			if( model->localSource ){
				model->local = *model->localSource ;
			}
			work->local = model->local ;

			if( flags & MESH_MODEL_CULL_BYPASS ){
				MeshStartMatrixUpload( model, work ) ;
				GS_MEMORY_BARRIER() ;
				VU_TransformVectorBlock( &work->cull, model, &work->clipTest, &work->viewport ) ;
				model->cullState = MESH_CULL_VISIBLE ;
			}else{
				cullResult = MeshCullAndUpload( model, work ) ;
				work->clipMode = cullResult ? MESH_CULL_REJECTED : 0 ;
				if( work->clipMode ){
					drawModel = 0 ;
				}else if( !VU_TransformVectorBlock( &work->cull, model, &work->clipTest, &work->viewport ) ){
					model->cullState = MESH_CULL_REJECTED ;
					drawModel = 0 ;
				}else{
					model->cullState = MESH_CULL_VISIBLE ;
				}
			}

			if( drawModel ){
				definition = ( AN_MDL_DEF * )model->fileData ;
				if( ( int )AN_ModelTextureId( model->resource ) != currentTexture ){
					texture = DG_GetTextureList( AN_ModelTextureId( model->resource ) ) ;
					texture->texture_dirty = 1 ;
					size = DG_WriteTextureChangePacks2( work->packet, texture, pass ) ;
					GS_WritePacketOutput( &work->output, work->packet, size ) ;
					currentTexture = AN_ModelTextureId( model->resource ) ;
				}

				flags = model->createFlags ;
				if( flags & DG_EVMOBJ_SEMITRANS ){
					if( !semiTrans ){
						size = DG_WriteRasterMaskPacks( work->packet, 1 ) ;
						GS_WritePacketOutput( &work->output, work->packet, size ) ;
					}
					semiTrans = 1 ;
				}else{
					if( semiTrans ){
						size = DG_WriteRasterMaskPacks( work->packet, 0 ) ;
						GS_WritePacketOutput( &work->output, work->packet, size ) ;
					}
					semiTrans = 0 ;
				}

				flags = model->createFlags ;
				variant = ( flags & MESH_MODEL_TEX_VARIANT_0 ) != 0 ;
				if( flags & MESH_MODEL_TEX_VARIANT_1 ){
					variant += 2 ;
				}
				if( work->currentTexVariant != ( int )variant ){
					if( mode == MESH_DRAW_MODE_ALT ){
						size = DG_WriteTexVariantPacketB( work->packet, variant ) ;
					}else{
						size = DG_WriteTexVariantPacketA( work->packet, variant ) ;
					}
					work->currentTexVariant = variant ;
					GS_WritePacketOutput( &work->output, work->packet, size ) ;
				}
				ChainEvmObj( work, model ) ;
			}
		}
		model = ( AN_MODEL * )model->node.next ;
	}

	if( semiTrans ){
		size = DG_WriteRasterMaskPacks( work->packet, 0 ) ;
		GS_WritePacketOutput( &work->output, work->packet, size ) ;
	}
	size = DG_WriteObjsPacketEnd( work->packet ) ;
	GS_WritePacketOutput( &work->output, work->packet, size ) ;
	DG_CurrentDmaAddr = work->output.current ;
	DG_CloseDmaTaskBounded( work->output.failed ) ;
	GS_FreeDrawWorkspace( &work->cull ) ;
}

void GS_DrawListA( GS_RENDER_CONTEXT *ctx, u_int pass )
{
	_DG_ChainEvmChanl( ctx, pass,
		&ctx->scene->lists[ GS_SCENE_LIST_DRAW_A ], 0 ) ;
}

void GS_DrawListB( GS_RENDER_CONTEXT *ctx, u_int pass )
{
	_DG_ChainEvmChanl( ctx, pass,
		&ctx->scene->lists[ GS_SCENE_LIST_DRAW_B ], 0 ) ;
}

void GS_DrawListC( GS_RENDER_CONTEXT *ctx, u_int pass )
{
	_DG_ChainEvmChanl( ctx, pass,
		&ctx->scene->lists[ GS_SCENE_LIST_DRAW_C ], 0 ) ;
}

void GS_DrawListD( GS_RENDER_CONTEXT *ctx, u_int pass )
{
	_DG_ChainEvmChanl( ctx, pass,
		&ctx->scene->lists[ GS_SCENE_LIST_DRAW_D ], MESH_DRAW_MODE_ALT ) ;
}
