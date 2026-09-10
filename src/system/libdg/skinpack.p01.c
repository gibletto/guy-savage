#include <string.h>

#include "mgs_type.h"
#include "libdg.h"
#include "draw_workspace.h"

#include "native_dma_bridge.h"
#include "native_model_registry.h"
#include "pc_model.h"
#include "native_clip.h"
#include "pc_memory.h"
#include "skin_draw.h"

#define SKINPACK_VU_DRAW_PARAM		0x8000
#define SKINPACK_VU_TEXTURE0		0x80c8
#define SKINPACK_VU_TEXTURE1		0x80c0
#define SKINPACK_VU_TEXTURE2		0x80b8
#define SKINPACK_VU_POSITION		0x80d8
#define SKINPACK_VU_ATTRIBUTE		0xc0d9
#define SKINPACK_VU_ATTRIBUTE_EX	0xc0dd

#define SKINPACK_DRAW_UV1		0x00008000u
#define SKINPACK_DRAW_UV2		0x00000004u
#define SKINPACK_UNIT_EXTENDED		0x00000001u
#define SKINPACK_UNIT_DEPTH_SORT	0x00000010u
#define SKINPACK_MODEL_SEMITRANS	0x00000020u
#define SKINPACK_MODEL_FAR_CULL		0x00020000u
#define SKINPACK_MODEL_MODE_SHIFT	30
#define SKINPACK_DRAW_CLIPPED		0x0000c000u
#define SKINPACK_STATE_FOG_FIXED	0x00000040u
#define SKINPACK_BOUND_ACTIVE		0x00000013u
#define SKINPACK_BOUND_LOD		1
#define SKINPACK_PRIM_NORMAL		0x78
#define SKINPACK_PRIM_IR		0x28
#define SKINPACK_LAYER_BASE		0x100u
#define SKINPACK_VIF_VERTEX_MASK	0xffffc0c0u

static inline __attribute__(( always_inline )) float SkinpackSafeDiv( float numerator, float denominator )
{
	return numerator / denominator ;
}

#define SKINPACK_CULL_NEAR		0x000003c0u
#define SKINPACK_CULL_FAR		0x00000c0fu
#define SKINPACK_CULL_REJECT		0x0000000cu
#define SKINPACK_CULL_CLIPPED		0x00000010u

#define SKINPACK_VIF_MASKED		0x10
#define SKINPACK_VIF_STMASK		GS_VIF_CODE( 0, 0, GS_VIF_CMD_STMASK, 0 )
#define SKINPACK_VIF_UNPACK_MASKED( _addr, _num, _fmt ) \
	GS_VIF_CODE( (_addr), (_num), \
		GS_VIF_CMD_UNPACK | (_fmt) | SKINPACK_VIF_MASKED, 0 )

#define SKINPACK_SCREEN_SCALE		2000.0f
#define SKINPACK_SCREEN_CENTER		2048.0f

typedef union __attribute__(( may_alias )) _SKINPACK_QWORD {
	GS_QWORD	q ;
	FVECTOR		v ;
	u_int		w[ 4 ] ;
	u_long64	d[ 2 ] ;
	float		f[ 4 ] ;
} SKINPACK_QWORD TYPE_ALIGN16 ;

typedef struct _SKINPACK_WORK {
	FMATRIX		clipTest ;
	FMATRIX		inverse ;
	FMATRIX		view ;
	FVECTOR		clipScale ;
	FVECTOR		clipOffset ;
	FMATRIX		local ;
	FMATRIX		drawMatrix ;
	FMATRIX		light[ 2 ] ;
	SKINPACK_QWORD	packet[ 64 ] ;
	int		stateResetPending ;
	short		vuProgram[ 8 ] ;
	u_char		cullState[ 64 ] ;
	u_int		stateFlags ;
	u_int		changeFlags ;
	FVECTOR		fogColor ;
	float		farCullLimit ;
	int		farCullEnable ;
	GS_PACKET_OUTPUT	output ;
} SKINPACK_WORK ;

typedef union _SKINPACK_FLOAT_BITS {
	u_int	word ;
	float	value ;
} SKINPACK_FLOAT_BITS ;

static void SkinQueueNativeMdbLocal( SKINPACK_WORK const *work,
	AN_MODEL const *model )
{
	AN_MDL_DEF const		*definition ;
	GS_NATIVE_MDB_LOCAL_PARAM	packet ;
	int				i ;

	definition = ( AN_MDL_DEF const * )model->fileData ;
	if( definition == 0 || AN_ModelFormat( model->resource ) != AN_MAGIC_MDB ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	memset( &packet, 0, sizeof( packet ) ) ;
	memcpy( packet.model, &model->local, sizeof( packet.model ) ) ;
	for( i = 0 ; i < 4 ; i++ ) packet.world[ i ][ i ] = 1.0f ;
	memcpy( packet.perspective, &work->clipTest,
		sizeof( packet.perspective ) ) ;
	memcpy( packet.opt0, &work->inverse, sizeof( packet.opt0 ) ) ;
	memcpy( packet.light_dir, &work->light[ 0 ],
		sizeof( packet.light_dir ) ) ;
	memcpy( packet.light_col, &work->light[ 1 ],
		sizeof( packet.light_col ) ) ;
	packet.primary_tri_id = AN_ModelTextureId( model->resource ) ;
	packet.model_flags = model->createFlags ;
	packet.poly_alpha = model->poly_alpha ;
	GS_NativeRenderQueueMdbLocal( &packet ) ;
}

static void SkinQueueNativeMdbRender( SKINPACK_WORK const *work,
	AN_MODEL_UNIT const *unit, AN_MESH_PACKET const *record,
	u_char const *stream, u_char const *colors, u_int drawFlags, int extended )
{
	AN_MODEL const		*model ;
	AN_MDL_DEF const		*definition ;
	GS_NATIVE_MDB_RENDER	packet ;
	DG_TEX const		*texture ;
	u_int			bytes ;
	int			count, i ;

	if( drawFlags == 0 ) return ;
	model = unit->ownerModel ;
	if( model == 0 || model->fileData == 0 || stream == 0 ||
		record->vertexCount <= 0 || record->stride <= 0 ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	definition = ( AN_MDL_DEF const * )model->fileData ;
	if( AN_ModelFormat( model->resource ) != AN_MAGIC_MDB ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	if( ( u_int )record->stride > 0xffffffffu / 8u ||
		( u_int )record->vertexCount >
		0xffffffffu / ( ( u_int )record->stride << 3 ) ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	bytes = ( u_int )record->vertexCount *
		( ( u_int )record->stride << 3 ) ;
	memset( &packet, 0, sizeof( packet ) ) ;
	packet.model_handle = AN_ModelResourceHandle( model->resource ) ;
	packet.unit_index = ( u_int )( unit -
		model->units ) ;
	packet.packet_index = ( u_int )( record -
		unit->meshPackets ) ;
	packet.packet_flags = drawFlags ;
	packet.vertex_count = ( u_int )record->vertexCount ;
	packet.stride_qwords = ( u_int )record->stride ;
	packet.vertex_data_size = bytes ;
	packet.mesh_handle = GS_NativeModelMeshRegister( stream, bytes ) ;
	if( packet.mesh_handle == 0 ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	packet.unit_flags = unit->mdlFlags ;
	packet.draw_flags = drawFlags ;
	if( unit->source.mdl != 0 ){
		memcpy( packet.normal_scale, &unit->source.mdl->normalScale,
			sizeof( packet.normal_scale ) ) ;
	}
	memcpy( packet.part_matrix, &work->drawMatrix,
		sizeof( packet.part_matrix ) ) ;
	count = extended ? 3 : 1 ;
	for( i = 0 ; i < count ; i++ ){
		if( record->textures[ i ].marker == AN_MODEL_TEXTURE_DEFAULT ){
			packet.texture_ids[ i ] = AN_MODEL_TEXTURE_DEFAULT ;
			continue ;
		}
		texture = record->textures[ i ].texture ;
		if( texture == 0 ) continue ;
		packet.texture_ids[ i ] = texture->tex_id ;
		packet.texture_handles[ i ] = texture->texture_handle ;
		memcpy( &packet.textures[ i ], texture,
			sizeof( packet.textures[ i ] ) ) ;
	}
	packet.color_data_size = colors != 0 ? packet.vertex_count * 4u : 0u ;
	GS_NativeRenderQueueMdbRenderColors( &packet, 0, colors ) ;
}

static GS_QWORD const SkinpackProgramUploadNop = {{
	GS_DMA_TAG( GS_DMA_ID_CNT, 0 ), 0, 0, 0
}} ;

static short const SkinDrawProgram[ 8 ] = {
	861, 978, 1086, 1224, 1353, 1470, 1578, 1716
} ;

static FMATRIX SkinIrLight[ 2 ] = {
	{{{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}},
	{{{255, 255, 255, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {128, 128, 128, 128}}}
} ;

static SKINPACK_QWORD *SkinAppendRef( SKINPACK_QWORD *tag, void *addr,
	int qwc, u_int cycle, u_int unpack )
{
	tag->w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_REF, qwc ) ;
	tag->w[ 1 ] = GS_NativeDmaAddress( addr ) ;
	tag->w[ 2 ] = cycle ;
	tag->w[ 3 ] = unpack ;
	return tag + 1 ;
}

static void SkinMultiplyMatrix( FMATRIX *out, FMATRIX const *left,
	FMATRIX const *right )
{
	GS_NativeMulMatrix( out, left, right ) ;
}

static void SkinTransformVector( FVECTOR *out, FMATRIX const *matrix,
	FVECTOR const *vector )
{
	*out = GS_NativeTransformPoint( matrix, vector ) ;
}

static u_int SkinClipCode( SKINPACK_WORK const *work, FMATRIX const *matrix, FVECTOR const *min,
	FVECTOR const *max )
{
	u_int		vi2, vi3, code ;

	{
		GS_NATIVE_CLIP_FLAGS flags ;
		flags = GS_NativeClassifyAabbScaleBias( matrix, min, max,
			&work->clipScale, &work->clipOffset ) ;
		vi2 = flags.andFlags ;
		vi3 = flags.orFlags ;
	}

	code = 0 ;
	if( vi2 & SKINPACK_CULL_NEAR ) code = 4 ;
	if( vi2 & SKINPACK_CULL_FAR ) code |= 8 ;
	if( vi3 & SKINPACK_CULL_FAR ){
		code |= 0x10 ;
	}else if( vi3 & SKINPACK_CULL_NEAR ){
		code |= 2 ;
	}else{
		code |= 3 ;
	}
	return code ;
}

static int VIF_BuildStateResetPacket( GS_QWORD *out, int mode )
{
	if( mode == 0 || mode == 1 ){
		*out = SkinpackProgramUploadNop ;
	}
	return 1 ;
}

static void VIF_BuildLightPacket( SKINPACK_WORK *work, AN_MODEL *model )
{
	SKINPACK_QWORD	*packet, *matrix, *light ;
	u_long64	prim ;
	int		i ;

	packet = work->packet ;

	packet[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
	packet[ 0 ].w[ 2 ] = 0 ;
	packet[ 0 ].w[ 3 ] = SCE_VIF1_SET_FLUSHE( 0 ) ;
	packet[ 1 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
	packet[ 1 ].w[ 2 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	packet[ 1 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
		0x0008, 4, GS_VIF_UNPACK_V4_32, 0 ) ;
	matrix = ( SKINPACK_QWORD * )&work->clipTest ;
	for( i = 0 ; i < 4 ; i++ ) packet[ i + 2 ] = matrix[ i ] ;

	packet[ 6 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
	packet[ 6 ].w[ 2 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	packet[ 6 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
		0x0010, 4, GS_VIF_UNPACK_V4_32, 0 ) ;
	matrix = ( SKINPACK_QWORD * )&work->inverse ;
	for( i = 0 ; i < 4 ; i++ ) packet[ i + 7 ] = matrix[ i ] ;

	packet[ 11 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
	packet[ 11 ].w[ 2 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	packet[ 11 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
		0x0040, 4, GS_VIF_UNPACK_V4_32, 0 ) ;
	packet[ 16 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 8 ) ;
	packet[ 16 ].w[ 2 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	packet[ 16 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
		0x0018, 8, GS_VIF_UNPACK_V4_32, 0 ) ;

	light = ( SKINPACK_QWORD * )work->light ;
	matrix = ( SKINPACK_QWORD * )model->light ;
	for( i = 0 ; i < 8 ; i++ ) light[ i ] = matrix[ i ] ;
	prim = SKINPACK_PRIM_NORMAL ;
	if( ( DG_DisplayStatus & DG_STATE_IR_MODE ) &&
		( model->createFlags & DG_EVMOBJ_IRREACTION ) ){
		matrix = ( SKINPACK_QWORD * )SkinIrLight ;
		for( i = 0 ; i < 8 ; i++ ) light[ i ] = matrix[ i ] ;
		work->light[ 0 ].m[ 0 ][ 0 ] = work->view.m[ 2 ][ 0 ] ;
		work->light[ 0 ].m[ 1 ][ 0 ] = work->view.m[ 2 ][ 1 ] ;
		work->light[ 0 ].m[ 2 ][ 0 ] = work->view.m[ 2 ][ 2 ] ;
		prim = SKINPACK_PRIM_IR ;
	}
	work->light[ 1 ].m[ 3 ][ 3 ] = ( float )model->poly_alpha ;
	SkinQueueNativeMdbLocal( work, model ) ;

	packet[ 12 ].d[ 0 ] = GS_GIF_TAG( 0, 1, 1,
		prim | GS_PRIM_TRISTRIP, GS_GIF_FLG_PACKED, 3 ) ;
	packet[ 12 ].d[ 1 ] = GS_GIF_REGS_3(
		GS_GIF_REG_ST, GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;
	packet[ 13 ].d[ 0 ] = GS_GIF_TAG( 0, 1, 1,
		prim | GS_PRIM_TRISTRIP, GS_GIF_FLG_PACKED, 5 ) ;
	packet[ 13 ].d[ 1 ] = GS_GIF_REGS_5( GS_GIF_REG_ST,
		GS_GIF_REG_NOP, GS_GIF_REG_NOP, GS_GIF_REG_RGBAQ,
		GS_GIF_REG_XYZF2 ) ;
	packet[ 14 ].d[ 0 ] = GS_GIF_TAG( 0, 1, 1,
		prim | GS_PRIM_TRIFAN, GS_GIF_FLG_PACKED, 5 ) ;
	packet[ 14 ].d[ 1 ] = packet[ 13 ].d[ 1 ] ;
	packet[ 15 ].w[ 0 ] = 0 ;
	packet[ 15 ].w[ 1 ] = GS_GIF_REGS_5( GS_GIF_REG_ST,
		GS_GIF_REG_NOP, GS_GIF_REG_NOP, GS_GIF_REG_RGBAQ,
		GS_GIF_REG_XYZF2 ) ;
	packet[ 15 ].w[ 2 ] = GS_GIF_REGS_5( GS_GIF_REG_NOP,
		GS_GIF_REG_ST, GS_GIF_REG_NOP, GS_GIF_REG_RGBAQ,
		GS_GIF_REG_XYZF2 ) ;
	packet[ 15 ].w[ 3 ] = GS_GIF_REGS_5( GS_GIF_REG_NOP,
		GS_GIF_REG_NOP, GS_GIF_REG_ST, GS_GIF_REG_RGBAQ,
		GS_GIF_REG_XYZF2 ) ;
	for( i = 0 ; i < 8 ; i++ ) packet[ i + 17 ] = light[ i ] ;

	packet[ 25 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
	packet[ 25 ].w[ 2 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	packet[ 25 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
		0x0020, 4, GS_VIF_UNPACK_V4_32, 0 ) ;
	matrix = ( SKINPACK_QWORD * )&work->local ;
	for( i = 0 ; i < 4 ; i++ ) packet[ i + 26 ] = matrix[ i ] ;

	GS_WritePacketOutput( &work->output, packet, 30 ) ;
}

static int VIF_BuildFogPacket( SKINPACK_WORK const *work, GS_QWORD *out )
{
	SKINPACK_QWORD	*packet ;

	packet = ( SKINPACK_QWORD * )out ;
	packet[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 1 ) ;
	packet[ 0 ].w[ 2 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
	packet[ 0 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
		0x0002, 1, GS_VIF_UNPACK_V4_32, 0 ) ;
	if( work->stateFlags & SKINPACK_STATE_FOG_FIXED ){
		packet[ 1 ].w[ 0 ] = 0 ;
		packet[ 1 ].f[ 1 ] = 0x1.fe3334p+7f ;
		packet[ 1 ].f[ 2 ] = 255.0f ;
		packet[ 1 ].w[ 3 ] = 0 ;
	}else{
		packet[ 1 ].v = work->fogColor ;
	}
	return 2 ;
}

static void SkinBuildMeshPartPacket( SKINPACK_WORK *work, AN_MODEL_UNIT *unit, int clipFlag,
	int modeFlag, int extended )
{
	AN_MESH_PACKET	*record ;
	SKINPACK_QWORD	*packet, *cursor, special ;
	u_char		*streamA, *streamB, *streamC ;
	u_int		drawFlags, clipMode, savedAddr ;
	int		count, qwc, packetSize, first, program ;

	packet = work->packet ;
	clipMode = clipFlag ? SKINPACK_DRAW_CLIPPED : 0 ;
	first = 1 ;
	streamA = unit->vertexStream ;
	streamB = ( u_char * )unit->activeColors ;
	streamC = unit->bindingStream ;
	record = unit->meshPackets ;
	count = unit->n_packs ;

	if( extended && ( work->changeFlags & 1 ) ){
		savedAddr = packet[ 0 ].w[ 1 ] ;
		special.w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
		special.w[ 1 ] = savedAddr ;
		special.w[ 2 ] = 0 ;
		special.w[ 3 ] = SCE_VIF1_SET_FLUSHE( 0 ) ;
		GS_WritePacketOutput( &work->output, &special, 1 ) ;
	}

	while( count-- > 0 ){
		__builtin_prefetch( record + 2 ) ;
		cursor = packet ;
		packetSize = 0 ;
		drawFlags = record->flags ;
		SkinQueueNativeMdbRender( work, unit, record, streamA,
			( ( drawFlags & SKINPACK_DRAW_UV1 ) || modeFlag ) ? streamB : 0,
			drawFlags, extended ) ;

		if( record->textures[ 0 ].texture &&
			record->textures[ 0 ].marker != AN_MODEL_TEXTURE_DEFAULT ){
			cursor = SkinAppendRef( cursor, &record->textures[ 0 ].texture->tex_trans, 8,
				SCE_VIF1_SET_STCYCL( 1, 1, 0 ),
				SCE_VIF1_SET_UNPACK( SKINPACK_VU_TEXTURE0, 8,
					GS_VIF_UNPACK_V4_32, 0 ) ) ;
			packetSize++ ;
		}
		if( extended && record->textures[ 1 ].texture &&
			record->textures[ 1 ].marker != AN_MODEL_TEXTURE_DEFAULT ){
			cursor = SkinAppendRef( cursor, &record->textures[ 1 ].texture->tex_trans, 8,
				SCE_VIF1_SET_STCYCL( 1, 1, 0 ),
				SCE_VIF1_SET_UNPACK( SKINPACK_VU_TEXTURE1, 8,
					GS_VIF_UNPACK_V4_32, 0 ) ) ;
			packetSize++ ;
		}
		if( extended && record->textures[ 2 ].texture &&
			record->textures[ 2 ].marker != AN_MODEL_TEXTURE_DEFAULT ){
			cursor = SkinAppendRef( cursor, &record->textures[ 2 ].texture->tex_trans, 8,
				SCE_VIF1_SET_STCYCL( 1, 1, 0 ),
				SCE_VIF1_SET_UNPACK( SKINPACK_VU_TEXTURE2, 8,
					GS_VIF_UNPACK_V4_32, 0 ) ) ;
			packetSize++ ;
		}

		if( streamA ){
			qwc = ( record->vertexCount * record->stride * 8 + 15 ) >> 4 ;
			cursor = SkinAppendRef( cursor, streamA, qwc,
				SCE_VIF1_SET_STCYCL( record->stride,
					extended ? 6 : 3, 0 ),
				SCE_VIF1_SET_UNPACK( SKINPACK_VU_POSITION, qwc * 2,
					GS_VIF_UNPACK_V4_16, 0 ) ) ;
			streamA += qwc * 16 ;
			packetSize++ ;
		}
		if( ( drawFlags & SKINPACK_DRAW_UV1 ) || modeFlag ){
			qwc = ( record->vertexCount + 3 ) / 4 ;
			cursor = SkinAppendRef( cursor, streamB, qwc,
				SCE_VIF1_SET_STCYCL( 1, extended ? 6 : 3, 0 ),
				SCE_VIF1_SET_UNPACK( extended ? SKINPACK_VU_ATTRIBUTE_EX :
					SKINPACK_VU_ATTRIBUTE, qwc * 4,
					GS_VIF_UNPACK_V4_8, 0 ) ) ;
			streamB += qwc * 16 ;
			packetSize++ ;
		}
		if( streamC ){
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
			cursor[ 0 ].w[ 2 ] = SKINPACK_VIF_STMASK ;
			cursor[ 0 ].w[ 3 ] = SKINPACK_VIF_VERTEX_MASK ;
			qwc = ( record->vertexCount * unit->bindingCopies + 1 ) / 2 ;
			cursor = SkinAppendRef( cursor + 1, streamC, qwc,
				SCE_VIF1_SET_STCYCL( unit->bindingCopies,
					extended ? 6 : 3, 0 ),
				SKINPACK_VIF_UNPACK_MASKED(
					( unit->bindingPhase + 0x00d8 ) | 0x8000,
					qwc * 2, GS_VIF_UNPACK_V4_16 ) ) ;
			streamC += qwc * 16 ;
			packetSize += 2 ;
		}

		if( drawFlags ){
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 1 ) ;
			cursor[ 0 ].w[ 2 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
			cursor[ 0 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
				SKINPACK_VU_DRAW_PARAM, 1, GS_VIF_UNPACK_V4_32, 0 ) ;
			cursor[ 1 ].w[ 0 ] = record->vertexCount ;
			cursor[ 1 ].w[ 1 ] = drawFlags ;
			cursor[ 1 ].w[ 2 ] = clipMode ;
			cursor += 2 ;
			packetSize += 2 ;

			if( first ){
				cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
				cursor[ 0 ].w[ 2 ] = SCE_VIF1_SET_FLUSHE( 0 ) ;
				cursor[ 0 ].w[ 3 ] = SCE_VIF1_SET_UNPACK(
					0x0020, 4, GS_VIF_UNPACK_V4_32, 0 ) ;
				memcpy( cursor + 1, &work->drawMatrix,
					sizeof( work->drawMatrix ) ) ;
				cursor += 5 ;
				packetSize += 5 ;
				if( work->changeFlags & SKINPACK_STATE_FOG_FIXED ){
					qwc = VIF_BuildFogPacket( work, &cursor->q ) ;
					cursor += qwc ;
					packetSize += qwc ;
				}
				first = 0 ;
			}

			program = extended ? 4 : 0 ;
			if( ( drawFlags & SKINPACK_DRAW_UV1 ) || modeFlag ) program++ ;
			if( drawFlags & SKINPACK_DRAW_UV2 ) program += 2 ;
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
			cursor[ 0 ].w[ 2 ] = GS_VIF_CODE(
				( int )work->vuProgram[ program ], 0, GS_VIF_CMD_MSCAL, 0 ) ;
			cursor[ 0 ].w[ 3 ] = 0 ;
			packetSize++ ;
			GS_WritePacketOutput( &work->output, packet, packetSize ) ;
		}
		record++ ;
	}
}

static void VIF_BuildMeshPartPacket( SKINPACK_WORK *work, AN_MODEL_UNIT *unit, int clipFlag,
	int modeFlag )
{
	SkinBuildMeshPartPacket( work, unit, clipFlag, modeFlag, 0 ) ;
}

static void VIF_BuildMeshPartPacketEx( SKINPACK_WORK *work, AN_MODEL_UNIT *unit, int clipFlag,
	int modeFlag )
{
	SkinBuildMeshPartPacket( work, unit, clipFlag, modeFlag, 1 ) ;
}

static FVECTOR SkinMakeDepthCenter( AN_MDL_DEF_UNIT const *bone )
{
	FVECTOR	center ;
	center.vx = ( bone->lx + bone->ux ) * 0.5f + bone->normalScale.vx ;
	center.vy = ( bone->ly + bone->uy ) * 0.5f + bone->normalScale.vy ;
	center.vz = ( bone->lz + bone->uz ) * 0.5f + bone->normalScale.vz ;
	center.vw = 1.0f ;
	return center ;
}

static void AN_DrawSkinBones( SKINPACK_WORK *work,
	GS_SKIN_DRAW_QUEUE *queue, AN_MODEL *model )
{
	GS_BOUND		*bound ;
	GS_BOUND_ARRAY_DATA	*detail ;
	AN_MODEL_UNIT		*unit ;
	AN_MDL_DEF_UNIT		*bone ;
	FMATRIX			clipMatrix ;
	FVECTOR			center, localCenter, screenCenter ;
	FVECTOR			bounds[ 2 ] ;
	u_int			clipCode, state, depth ;
	int			count, drawUnit, i, modeFlag ;

	VIF_BuildLightPacket( work, model ) ;
	modeFlag = ( model->createFlags >> SKINPACK_MODEL_MODE_SHIFT ) & 1 ;

	bound = model->boundTree ;
	if( bound == 0 ){
		memset( work->cullState, 0x10, sizeof( work->cullState ) ) ;
	}else{
		if( ( bound->result & SKINPACK_BOUND_ACTIVE ) == 0 ) return ;
		if( bound->type != SKINPACK_BOUND_LOD ){
			memset( work->cullState, 0x10, sizeof( work->cullState ) ) ;
		}else{
			detail = bound->data.array ;
			for( i = 0 ; i < detail->count ; i++ ){
				work->cullState[ i ] = ( u_char )detail->result[ i ] ;
			}
		}
	}

	bone = ( ( AN_MDL_DEF * )model->fileData )->models ;
	unit = model->units ;
	count = model->n_units ;
	while( count-- > 0 ){
		__builtin_prefetch( unit + 1 ) ;
		state = work->cullState[ unit->cullIndex ] ;
		drawUnit = ( ( model->jointMask >> ( unit->matchedPart & 63 ) ) & 1 ) == 0 &&
			( model->parts[ unit->matchedPart ].flags & AN_JOINT_ENABLE_MASK ) == 0 &&
			( state & SKINPACK_CULL_REJECT ) == 0 ;
		if( drawUnit ){
			bounds[ 0 ] = ( FVECTOR ){ bone->lx, bone->ly, bone->lz, bone->reserved1c } ;
			bounds[ 1 ] = ( FVECTOR ){ bone->ux, bone->uy, bone->uz, bone->reserved2c } ;
			clipCode = state ;
			if( state & SKINPACK_CULL_CLIPPED ){
				SkinMultiplyMatrix( &clipMatrix, &work->clipTest, &work->local ) ;
				clipCode = SkinClipCode( work, &clipMatrix,
					&bounds[ 0 ], &bounds[ 1 ] ) ;
				if( clipCode & SKINPACK_CULL_REJECT ) drawUnit = 0 ;
			}

			if( drawUnit && work->farCullEnable &&
				( model->createFlags & SKINPACK_MODEL_FAR_CULL ) &&
				COL_TestBoundExtent( &work->clipTest, &work->local, bounds ) >
					work->farCullLimit ){
				drawUnit = 0 ;
			}

			if( drawUnit && ( unit->mdlFlags & SKINPACK_UNIT_DEPTH_SORT ) ){
				center = SkinMakeDepthCenter( bone ) ;
				SkinTransformVector( &localCenter, &work->local, &center ) ;
				SkinTransformVector( &screenCenter, &work->inverse, &localCenter ) ;
				depth = ( ( u_int )( int )screenCenter.vz + 0x7fffffffu ) >> 6 ;
				unit->sortDepth = depth ;
				unit->sortNext = queue->buckets[ depth & 0x3f ] ;
				queue->buckets[ depth & 0x3f ] = unit ;
			}else if( drawUnit ){
				work->drawMatrix = work->local ;
				SkinTransformVector( ( FVECTOR * )&work->drawMatrix.m[ 3 ][ 0 ],
					&work->local, &bone->normalScale ) ;
				work->changeFlags = work->stateFlags ^ unit->mdlFlags ;
				work->stateFlags = unit->mdlFlags ;
				if( unit->mdlFlags & SKINPACK_UNIT_EXTENDED ){
					VIF_BuildMeshPartPacketEx( work, unit,
						( clipCode & SKINPACK_CULL_CLIPPED ) != 0,
						modeFlag ) ;
				}else{
					VIF_BuildMeshPartPacket( work, unit,
						( clipCode & SKINPACK_CULL_CLIPPED ) != 0,
						modeFlag ) ;
				}
			}
		}
		unit++ ;
		bone++ ;
	}
}

static u_int SkinCullModel( SKINPACK_WORK const *work, AN_MODEL *model )
{
	AN_MDL_DEF	*definition ;
	FMATRIX		clipMatrix ;
	u_int		code ;

	definition = ( AN_MDL_DEF * )model->fileData ;
	SkinMultiplyMatrix( &clipMatrix, &work->clipTest, &work->local ) ;
	code = SkinClipCode( work, &clipMatrix,
		AN_ModelBoundsMinimum( model->resource ), AN_ModelBoundsMaximum( model->resource ) ) ;
	model->cullState = ( u_char )code ;
	return code ;
}

void AN_DrawSkin( GS_RENDER_CONTEXT *ctx, u_int pass,
	GS_SCENE_BUCKET *nodeList, GS_SKIN_DRAW_QUEUE *queue )
{
	SKINPACK_WORK	storage = { 0 }, *work = &storage ;
	GS_QWORD	*payloadEnd ;
	GS_SCENE_BUCKET	*list ;
	AN_MODEL	*model ;
	AN_MDL_DEF	*definition ;
	DG_TEXTURE_LIST	*texture ;
	SKINPACK_FLOAT_BITS	farFlag ;
	u_int		layerMask, clipCode, flags ;
	int		count, size, semiTrans, i ;
	u_int		currentTexture ;

	list = nodeList ;
	count = list->count ;
	if( count == 0 ) return ;

	work->clipTest = ctx->clipTestMatrix ;
	work->inverse = ctx->invMatrix ;
	work->view = ctx->viewMatrix ;
	work->clipScale.vx = SkinpackSafeDiv( ctx->halfWidth, SKINPACK_SCREEN_SCALE ) ;
	work->clipScale.vy = SkinpackSafeDiv( ctx->halfHeight, SKINPACK_SCREEN_SCALE ) ;
	work->clipScale.vz = 1.0f ;
	work->clipScale.vw = 1.0f ;
	work->clipOffset.vx = SkinpackSafeDiv(
		ctx->gsOffsetX - SKINPACK_SCREEN_CENTER, SKINPACK_SCREEN_SCALE ) ;
	work->clipOffset.vy = SkinpackSafeDiv(
		ctx->gsOffsetY - SKINPACK_SCREEN_CENTER, SKINPACK_SCREEN_SCALE ) ;
	work->clipOffset.vz = 0.0f ;
	work->clipOffset.vw = 0.0f ;
	memcpy( &work->fogColor, ctx->renderParam, sizeof( work->fogColor ) ) ;
	work->farCullLimit = ctx->modelFieldB ;
	farFlag.word = ctx->farClipFlag ;
	work->farCullEnable = farFlag.value < 1.0f ;
	work->stateResetPending = -1 ;
	work->stateFlags = 1 ;
	for( i = 0 ; i < 8 ; i++ ){
		work->vuProgram[ i ] = SkinDrawProgram[ i ] ;
	}
	memset( queue, 0, sizeof( *queue ) ) ;
	layerMask = SKINPACK_LAYER_BASE << ( ctx->layer & 31 ) ;

	VIF_LoadVu0ClipProgram() ;
	if( !DG_OpenDmaTaskBounded( DG_DMA_VIF1, NULL, 0, &payloadEnd ) ) return ;
	FlushCache( 0 ) ;
	GS_InitPacketOutput( &work->output, DG_CurrentDmaAddr, payloadEnd ) ;
	size = VIF_BuildFrameSetupPacket( &work->packet[ 0 ].q, ctx ) ;
	GS_WritePacketOutput( &work->output, work->packet, size ) ;

	model = ( AN_MODEL * )list->head.next ;
	currentTexture = 0xffffffffu ;
	semiTrans = 0 ;
	while( count-- > 0 ){
		flags = model->createFlags ;
		if( ( flags & layerMask ) == 0 &&
			( model->groupMask & DG_CurrentGroupID ) != 0 ){
			if( model->localSource ) model->local = *model->localSource ;
			work->local = model->local ;
			clipCode = SkinCullModel( work, model ) ;
			if( ( clipCode & SKINPACK_CULL_REJECT ) == 0 ){
				definition = ( AN_MDL_DEF * )model->fileData ;
				if( AN_ModelTextureId( model->resource ) != currentTexture ){
					currentTexture = AN_ModelTextureId( model->resource ) ;
					texture = DG_GetTextureList( currentTexture ) ;
					if( texture ){
						texture->texture_dirty = 1 ;
						if( !GS_TextureChangePacketFits( texture,
							sizeof( work->packet ) / sizeof( work->packet[ 0 ] ) ) ){
							work->output.failed = 1 ;
							break ;
						}
						size = DG_WriteTextureChangePacks2(
							work->packet, texture, pass ) ;
						GS_WritePacketOutput( &work->output,
							work->packet, size ) ;
					}
				}

				if( flags & SKINPACK_MODEL_SEMITRANS ){
					if( semiTrans == 0 ){
						size = DG_WriteRasterMaskPacks( work->packet, 1 ) ;
						GS_WritePacketOutput( &work->output, work->packet, size ) ;
					}
					semiTrans = 1 ;
				}else{
					if( semiTrans != 0 ){
						size = DG_WriteRasterMaskPacks( work->packet, 0 ) ;
						GS_WritePacketOutput( &work->output, work->packet, size ) ;
					}
					semiTrans = 0 ;
				}

				if( work->stateResetPending != 0 ){
					size = VIF_BuildStateResetPacket(
						&work->packet[ 0 ].q, 0 ) ;
					GS_WritePacketOutput( &work->output, work->packet, size ) ;
					work->stateResetPending = 0 ;
				}
				AN_DrawSkinBones( work, queue, model ) ;
			}
		}
		model = ( AN_MODEL * )model->node.next ;
	}

	if( semiTrans != 0 ){
		size = DG_WriteRasterMaskPacks( work->packet, 0 ) ;
		GS_WritePacketOutput( &work->output, work->packet, size ) ;
	}
	size = DG_WriteObjsPacketEnd( work->packet ) ;
	GS_WritePacketOutput( &work->output, work->packet, size ) ;
	DG_CurrentDmaAddr = work->output.current ;
	if( !DG_CloseDmaTaskBounded( work->output.failed ) ){
		memset( queue, 0, sizeof( *queue ) ) ;
	}
}

void AN_DrawSkinSlot1( GS_RENDER_CONTEXT *ctx, u_int pass,
	GS_SKIN_DRAW_QUEUE *queue )
{
	AN_DrawSkin( ctx, pass, &ctx->scene->lists[ GS_SCENE_LIST_SKIN_1 ], queue ) ;
}

void AN_DrawSkinSlot0( GS_RENDER_CONTEXT *ctx, u_int pass,
	GS_SKIN_DRAW_QUEUE *queue )
{
	AN_DrawSkin( ctx, pass, &ctx->scene->lists[ GS_SCENE_LIST_SKIN_0 ], queue ) ;
}

void AN_DrawSkinSlot2( GS_RENDER_CONTEXT *ctx, u_int pass,
	GS_SKIN_DRAW_QUEUE *queue )
{
	AN_DrawSkin( ctx, pass, &ctx->scene->lists[ GS_SCENE_LIST_SKIN_2 ], queue ) ;
}
