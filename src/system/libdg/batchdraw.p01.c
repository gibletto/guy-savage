#include "mgs_type.h"
#include "draw_workspace.h"

#include "native_dma_bridge.h"
#include "native_model_registry.h"
#include "pc_model.h"

#include <string.h>
#include "pc_memory.h"
#include "libdg.h"

#define BATCH_LAYER_BASE		0x00010000u
#define BATCH_ITEM_PACKET_BLOCK	0x00000002u
#define BATCH_ITEM_RASTER_MASK	0x00000010u
#define BATCH_MODEL_FORMAT_ALT	0x10000000u
#define BATCH_MODEL_SKINNED	0x80000000u
#define BATCH_DRAW_CLIPPED	0x0000c000u

#define BATCH_UNIT_TYPE_MASK	0x0000000fu
#define BATCH_UNIT_STANDARD	0
#define BATCH_UNIT_MULTI	1
#define BATCH_UNIT_SKIP_MASK	0x00000030u
#define BATCH_CULL_SKIP_MASK	0x0c
#define BATCH_CULL_CLIPPED	0x10

#define BATCH_PALETTE_NONE	0xff
#define BATCH_PALETTE_MIXED	1
#define BATCH_PALETTE_DEFER	2
#define BATCH_PALETTE_NEUTRAL	3
#define BATCH_PALETTE_INDEX_COUNT	8

#define BATCH_PACKET_BLOCK_SKIP_QWC	2
#define BATCH_PACKET_BLOCK_DATA_QWC	8
#define BATCH_PACKET_BLOCK_QWC		10

#define BATCH_VU_PALETTE		0x0020
#define BATCH_VU_DRAW_PARAM	0x8000
#define BATCH_VU_TEXTURE		0x80c8
#define BATCH_VU_POSITION	0x80d8
#define BATCH_VU_STREAM_BASE	0x00d8
#define BATCH_VU_UNSIGNED	0x8000

#define BATCH_VIF_STCYL_1_1	SCE_VIF1_SET_STCYCL( 1, 1, 0 )
#define BATCH_VIF_FLUSHE		SCE_VIF1_SET_FLUSHE( 0 )
#define BATCH_VIF_ITOP_1		GS_VIF_CODE( 1, 0, GS_VIF_CMD_ITOP, 0 )
#define BATCH_VIF_STMASK		GS_VIF_CODE( 0, 0, GS_VIF_CMD_STMASK, 0 )
#define BATCH_VIF_MASK_STANDARD	0xffffc0c0u
#define BATCH_VIF_UNPACK_MASKED( _addr, _num ) \
	GS_VIF_CODE( (_addr), (_num), \
		GS_VIF_CMD_UNPACK | GS_VIF_UNPACK_V4_16 | 0x10, 0 )

typedef union _BATCH_QWORD {
	GS_QWORD	q ;
	FVECTOR		v ;
	u_int		w[ 4 ] ;
	u_long64	d[ 2 ] ;
} BATCH_QWORD TYPE_ALIGN16 ;

typedef struct _BATCH_WORK {
	FMATRIX clipTest ;
	FMATRIX inverse ;
	FVECTOR halfSize ;
	FMATRIX modelMatrix ;
	FMATRIX partMatrix ;
	BATCH_QWORD packet[ 64 ] ;
	int formatMode ;
	GS_QWORD const *packetBlock ;
	short vuProgram[ 8 ] ;
	GS_DRAW_WORKSPACE cull ;
	GS_PACKET_OUTPUT output ;
} BATCH_WORK ;

static void BatchQueueNativeMdbWrap( GS_QWORD const *packetBlock )
{
	GS_NATIVE_MDB_WRAP_PACKET	packet ;

	if( packetBlock == 0 ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	memcpy( &packet, packetBlock + BATCH_PACKET_BLOCK_SKIP_QWC,
		sizeof( packet ) ) ;
	GS_NativeRenderQueueMdbWrap( &packet ) ;
}

static void BatchQueueNativeMdbLocal( BATCH_WORK const *work,
	AN_MODEL const *model, GS_MODEL_BATCH_ITEM const *item )
{
	AN_MDL_DEF const		*definition ;
	GS_NATIVE_MDB_LOCAL_PARAM	packet ;

	definition = ( AN_MDL_DEF const * )model->fileData ;
	if( definition == 0 || AN_ModelFormat( model->resource ) != AN_MAGIC_MDB ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	memset( &packet, 0, sizeof( packet ) ) ;
	memcpy( packet.model, &model->local, sizeof( packet.model ) ) ;
	memcpy( packet.world, &item->matrix, sizeof( packet.world ) ) ;
	memcpy( packet.perspective, &work->clipTest,
		sizeof( packet.perspective ) ) ;
	memcpy( packet.opt0, &work->inverse, sizeof( packet.opt0 ) ) ;
	if( model->light != 0 ){
		memcpy( packet.light_dir, &model->light[ 0 ],
			sizeof( packet.light_dir ) ) ;
		memcpy( packet.light_col, &model->light[ 1 ],
			sizeof( packet.light_col ) ) ;
	}
	packet.primary_tri_id = AN_ModelTextureId( model->resource ) ;
	packet.model_flags = model->createFlags ;
	packet.poly_alpha = model->poly_alpha ;
	GS_NativeRenderQueueMdbLocal( &packet ) ;
}

static void BatchQueueNativeMdbRender( BATCH_WORK const *work, AN_MODEL_UNIT const *unit,
	AN_MESH_PACKET const *record, u_char const *stream, u_int drawFlags )
{
	AN_MODEL const		*model ;
	AN_MDL_DEF const		*definition ;
	GS_NATIVE_MDB_RENDER	packet ;
	DG_TEX			*texture ;
	u_int			bytes ;
	int			i ;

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
		0xffffffffu / ( ( u_int )record->stride * 8u ) ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	bytes = ( u_int )record->vertexCount *
		( ( u_int )record->stride * 8u ) ;
	memset( &packet, 0, sizeof( packet ) ) ;
	packet.model_handle = AN_ModelResourceHandle( model->resource ) ;
	packet.unit_index = ( u_int )( unit -
		model->units ) ;
	packet.packet_index = ( u_int )( record -
		unit->meshPackets ) ;
	packet.packet_flags = record->flags ;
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
	memcpy( packet.part_matrix, &work->partMatrix,
		sizeof( packet.part_matrix ) ) ;
	for( i = 0 ; i < 3 ; i++ ){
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
	GS_NativeRenderQueueMdbRender( &packet, 0 ) ;
}

GS_QWORD GS_DefaultPacketBlock[ BATCH_PACKET_BLOCK_QWC ] = {
	{{0x00000000, 0x00000000, 0x3f800000, 0x3f800000}},
	{{0x00000000, 0x00000000, 0x00000000, 0x00000000}},
	{{0x00008001, 0x70000000, 0x0fffeeee, 0x00000000}},
	{{0x00000005, 0x00000000, 0x00000008, 0x00000000}},
	{{0x00000000, 0x00000000, 0x0000007f, 0x00000000}},
	{{0x20212e00, 0x00000002, 0x00000006, 0x00000000}},
	{{0x00000044, 0x00000000, 0x00000042, 0x00000000}},
	{{0x00000000, 0x00000000, 0x0000007f, 0x00000000}},
	{{0x00000000, 0x00000000, 0x00000000, 0x00000000}},
	{{0x00000000, 0x00000000, 0x00000000, 0x00000000}}
} ;

static inline __attribute__(( always_inline )) BATCH_QWORD *BatchAppendRef(
	BATCH_QWORD *cursor, void *addr, int qwc, u_int vif0, u_int vif1 )
{
	GS_DMATAG	*tag ;

	tag = ( GS_DMATAG * )cursor ;
	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, qwc ) ;
	tag->addr = GS_NativeDmaAddress( addr ) ;
	tag->vif[ 0 ] = vif0 ;
	tag->vif[ 1 ] = vif1 ;
	return cursor + 1 ;
}

static inline __attribute__(( always_inline )) BATCH_QWORD *BatchBeginRecord(
	BATCH_WORK *work, int *packetSize )
{
	BATCH_QWORD	*cursor ;

	cursor = work->packet ;
	*packetSize = 0 ;
	if( work->packetBlock != 0 ){
		cursor = BatchAppendRef( cursor,
			( void * )( work->packetBlock + BATCH_PACKET_BLOCK_SKIP_QWC ),
			BATCH_PACKET_BLOCK_DATA_QWC,
			BATCH_VIF_STCYL_1_1,
			GS_VIF_UNPACK( BATCH_VU_TEXTURE,
				BATCH_PACKET_BLOCK_DATA_QWC,
				GS_VIF_UNPACK_V4_32, 0 ) ) ;
		*packetSize = 1 ;
	}
	return cursor ;
}

static inline __attribute__(( always_inline )) BATCH_QWORD *BatchAppendVertexStream(
	BATCH_QWORD *cursor, u_char **stream, int vertexCount, int streamWidth,
	int cycleLength, int *packetSize )
{
	u_int	bytes ;
	int	qwc ;

	if( *stream != 0 ){
		bytes = ( u_int )vertexCount * ( u_int )streamWidth ;
		bytes = ( bytes << 3 ) + 15 ;
		qwc = ( int )bytes >> 4 ;
		cursor = BatchAppendRef( cursor, *stream, qwc,
			SCE_VIF1_SET_STCYCL( streamWidth, cycleLength, 0 ),
			GS_VIF_UNPACK( BATCH_VU_POSITION, ( u_int )qwc << 1,
				GS_VIF_UNPACK_V4_16, 0 ) ) ;
		*stream += ( u_int )qwc << 4 ;
		( *packetSize )++ ;
	}
	return cursor ;
}

static inline __attribute__(( always_inline )) BATCH_QWORD *BatchAppendMaskedStream(
	BATCH_QWORD *cursor, u_char **stream, int vertexCount,
	u_short streamWidth, u_short streamDest, int cycleLength, int *packetSize )
{
	u_int	words ;
	int	qwc ;

	if( *stream != 0 ){
		cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
		cursor[ 0 ].w[ 2 ] = BATCH_VIF_STMASK ;
		cursor[ 0 ].w[ 3 ] = BATCH_VIF_MASK_STANDARD ;
		words = ( u_int )vertexCount * streamWidth + 1 ;
		memcpy( &qwc, &words, sizeof( qwc ) ) ;
		qwc /= 2 ;
		cursor = BatchAppendRef( cursor + 1, *stream, qwc,
			SCE_VIF1_SET_STCYCL( streamWidth, cycleLength, 0 ),
			BATCH_VIF_UNPACK_MASKED(
				( streamDest + BATCH_VU_STREAM_BASE ) |
					BATCH_VU_UNSIGNED, ( u_int )qwc << 1 ) ) ;
		*stream += ( u_int )qwc << 4 ;
		*packetSize += 2 ;
	}
	return cursor ;
}

static inline __attribute__(( always_inline )) int BatchCopyPaletteAndReadMode(
	BATCH_WORK *work, BATCH_QWORD *dest, FMATRIX const *source, int index )
{
	int	mode ;

	memcpy( dest, source, sizeof( *source ) ) ;

	mode = work->cull.flags[ index ] & 3 ;
	return mode ;
}

static inline __attribute__(( always_inline )) void BatchTransformNormal(
	float *out, FMATRIX const *matrix, FVECTOR const *vector )
{
	float result[ 4 ] ;
	float const *value ;
	int lane ;

	value = &vector->vx ;
	for( lane = 0 ; lane < 4 ; lane++ ){
		result[ lane ] =
			matrix->m[ 0 ][ lane ] * value[ 0 ] +
			matrix->m[ 1 ][ lane ] * value[ 1 ] +
			matrix->m[ 2 ][ lane ] * value[ 2 ] +
			matrix->m[ 3 ][ lane ] * value[ 3 ] ;
	}
	memcpy( out, result, sizeof( result ) ) ;
}

static u_int GS_BuildSkinPalette( BATCH_WORK *work, AN_MODEL_UNIT *unit, AN_SKELETON *skeleton )
{
	BATCH_QWORD	*packet, *dest ;
	FMATRIX const	*source ;
	int		count, index, mode, newMode ;
	int		i ;

	( void )skeleton ;
	packet = work->packet ;
	count = unit->paletteCount ;

	packet[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, count * 4 + 1 ) ;
	packet[ 0 ].w[ 2 ] = BATCH_VIF_STCYL_1_1 ;
	packet[ 0 ].w[ 3 ] = 0 ;
	packet[ 1 ].w[ 0 ] = 0 ;
	packet[ 1 ].w[ 1 ] = 0 ;
	packet[ 1 ].w[ 2 ] = BATCH_VIF_FLUSHE ;
	packet[ 1 ].w[ 3 ] = GS_VIF_UNPACK(
		BATCH_VU_PALETTE, count * 4, GS_VIF_UNPACK_V4_32, 0 ) ;

	index = unit->paletteIndex[ 0 ] ;
	source = &work->cull.matrices[ index ] ;
	memcpy( &packet[ 2 ], source, sizeof( *source ) ) ;
	mode = work->cull.flags[ index ] & 3 ;

	dest = &packet[ 6 ] ;
	for( i = 1 ; i < count ; i++, dest += 4 ){
		index = unit->paletteIndex[ i ] ;
		if( index == BATCH_PALETTE_NONE ){
			continue ;
		}
		source = &work->cull.matrices[ index ] ;
		newMode = BatchCopyPaletteAndReadMode( work, dest, source, index ) ;
		if( mode != newMode ){
			if( mode == BATCH_PALETTE_NEUTRAL ){
				mode = newMode ;
			}else if( newMode != BATCH_PALETTE_NEUTRAL ){
				mode = BATCH_PALETTE_MIXED ;
			}
		}
	}

	if( mode == BATCH_PALETTE_DEFER ){
		return 0 ;
	}
	GS_WritePacketOutput( &work->output, packet, count * 4 + 2 ) ;
	return 1 ;
}

static void GS_BuildTexPacket( BATCH_WORK *work, AN_MODEL_UNIT *unit, int clipped )
{
	AN_MESH_PACKET	*record ;
	BATCH_QWORD	*packet, *cursor ;
	u_char		*streamA, *streamC ;
	u_int		drawFlags ;
	int		count, packetSize, program ;

	packet = work->packet ;
	record = unit->meshPackets ;
	count = unit->n_packs ;
	streamA = unit->vertexStream ;
	streamC = unit->bindingStream ;
	drawFlags = clipped ? BATCH_DRAW_CLIPPED : 0 ;

	while( count-- > 0 ){
		BatchQueueNativeMdbRender( work, unit, record, streamA, drawFlags ) ;
		cursor = BatchBeginRecord( work, &packetSize ) ;
		cursor = BatchAppendVertexStream( cursor, &streamA,
			record->vertexCount, record->stride, 6, &packetSize ) ;
		cursor = BatchAppendMaskedStream( cursor, &streamC,
			record->vertexCount, unit->bindingCopies, unit->bindingPhase,
			6, &packetSize ) ;

		cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 1 ) ;
		cursor[ 0 ].w[ 2 ] = BATCH_VIF_STCYL_1_1 ;
		cursor[ 0 ].w[ 3 ] = GS_VIF_UNPACK(
			BATCH_VU_DRAW_PARAM, 1, GS_VIF_UNPACK_V4_32, 0 ) ;
		cursor[ 1 ].w[ 0 ] = record->vertexCount ;
		cursor[ 1 ].w[ 1 ] = record->flags ;
		cursor[ 1 ].w[ 2 ] = drawFlags ;
		cursor[ 2 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
		cursor[ 2 ].w[ 2 ] = BATCH_VIF_ITOP_1 ;
		program = record->flags & 1 ;
		cursor[ 2 ].w[ 3 ] = ( u_int )( int )work->vuProgram[ program ] |
			GS_VIF_CODE( 0, 0, GS_VIF_CMD_MSCAL, 0 ) ;
		packetSize += 3 ;
		GS_WritePacketOutput( &work->output, packet, packetSize ) ;
		record++ ;
	}
}

static void GS_BuildTexPacketMulti( BATCH_WORK *work, AN_MODEL_UNIT *unit, int clipped )
{
	AN_SKIN_PACKET	*record ;
	BATCH_QWORD	*packet, *cursor ;
	FMATRIX const	*source ;
	u_char		*streamA, *streamC ;
	u_int		drawFlags ;
	int		count, packetSize, qwc, program ;
	int		i, index, vuAddress ;

	packet = work->packet ;
	record = unit->skinPackets ;
	count = unit->n_packs ;
	streamA = unit->vertexStream ;
	streamC = unit->bindingStream ;
	drawFlags = clipped ? BATCH_DRAW_CLIPPED : 0 ;

	while( count-- > 0 ){
		cursor = BatchBeginRecord( work, &packetSize ) ;
		if( streamA != 0 ){
			qwc = record->vertexCount * 3 ;
			cursor = BatchAppendRef( cursor, streamA, qwc,
				SCE_VIF1_SET_STCYCL( 6, 6, 0 ),
				GS_VIF_UNPACK( BATCH_VU_POSITION,
					record->vertexCount * 6,
					GS_VIF_UNPACK_V4_16, 0 ) ) ;
			streamA += record->vertexCount * 0x30 ;
			packetSize++ ;
		}
		cursor = BatchAppendMaskedStream( cursor, &streamC,
			record->vertexCount, unit->bindingCopies, unit->bindingPhase,
			6, &packetSize ) ;

		cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 1 ) ;
		cursor[ 0 ].w[ 2 ] = BATCH_VIF_STCYL_1_1 ;
		cursor[ 0 ].w[ 3 ] = GS_VIF_UNPACK(
			BATCH_VU_DRAW_PARAM, 1, GS_VIF_UNPACK_V4_32, 0 ) ;
		cursor[ 1 ].w[ 0 ] = record->vertexCount ;
		cursor[ 1 ].w[ 1 ] = record->flags ;
		cursor[ 1 ].w[ 2 ] = drawFlags ;
		cursor[ 1 ].w[ 3 ] = record->influenceCount ;
		cursor += 2 ;
		packetSize += 2 ;

		vuAddress = BATCH_VU_PALETTE ;
		for( i = 0 ; i < BATCH_PALETTE_INDEX_COUNT ; i++, vuAddress += 4 ){
			index = record->paletteIndex[ i ] ;
			if( index == BATCH_PALETTE_NONE ){
				continue ;
			}
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
			cursor[ 0 ].w[ 2 ] = BATCH_VIF_FLUSHE ;
			cursor[ 0 ].w[ 3 ] = GS_VIF_UNPACK(
				vuAddress, 4, GS_VIF_UNPACK_V4_32, 0 ) ;
			source = &work->cull.matrices[ index ] ;
			memcpy( &cursor[ 1 ], source, sizeof( *source ) ) ;
			cursor += 5 ;
			packetSize += 5 ;
		}

		cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
		cursor[ 0 ].w[ 2 ] = BATCH_VIF_ITOP_1 ;
		program = 2 + ( record->flags & 1 ) ;
		cursor[ 0 ].w[ 3 ] = ( u_int )( int )work->vuProgram[ program ] |
			GS_VIF_CODE( 0, 0, GS_VIF_CMD_MSCAL, 0 ) ;
		packetSize++ ;
		GS_WritePacketOutput( &work->output, packet, packetSize ) ;
		record++ ;
	}
}

static void GS_BuildSkinTexPacket( BATCH_WORK *work, AN_MODEL_UNIT *unit, int clipped )
{
	AN_MESH_PACKET	*record ;
	BATCH_QWORD	*packet, *cursor ;
	u_char		*streamA, *streamC ;
	u_int		drawFlags ;
	int		count, packetSize, first ;

	packet = work->packet ;
	record = unit->meshPackets ;
	count = unit->n_packs ;
	streamA = unit->vertexStream ;
	streamC = unit->bindingStream ;
	drawFlags = clipped ? BATCH_DRAW_CLIPPED : 0 ;
	first = 1 ;

	while( count-- > 0 ){
		BatchQueueNativeMdbRender( work, unit, record, streamA, drawFlags ) ;
		cursor = BatchBeginRecord( work, &packetSize ) ;
		cursor = BatchAppendVertexStream( cursor, &streamA,
			record->vertexCount, record->stride, 3, &packetSize ) ;
		cursor = BatchAppendMaskedStream( cursor, &streamC,
			record->vertexCount, unit->bindingCopies, unit->bindingPhase,
			3, &packetSize ) ;

		cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 1 ) ;
		cursor[ 0 ].w[ 2 ] = BATCH_VIF_STCYL_1_1 ;
		cursor[ 0 ].w[ 3 ] = GS_VIF_UNPACK(
			BATCH_VU_DRAW_PARAM, 1, GS_VIF_UNPACK_V4_32, 0 ) ;
		cursor[ 1 ].w[ 0 ] = record->vertexCount ;
		cursor[ 1 ].w[ 1 ] = record->flags ;
		cursor[ 1 ].w[ 2 ] = drawFlags ;
		cursor += 2 ;
		packetSize += 2 ;

		if( first ){
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
			cursor[ 0 ].w[ 2 ] = BATCH_VIF_FLUSHE ;
			cursor[ 0 ].w[ 3 ] = GS_VIF_UNPACK(
				BATCH_VU_PALETTE, 4, GS_VIF_UNPACK_V4_32, 0 ) ;
			memcpy( &cursor[ 1 ], &work->partMatrix,
				sizeof( work->partMatrix ) ) ;
			cursor += 5 ;
			packetSize += 5 ;
			first = 0 ;
		}

		cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
		cursor[ 0 ].w[ 2 ] = BATCH_VIF_ITOP_1 ;
		cursor[ 0 ].w[ 3 ] = ( u_int )( int )work->vuProgram[ 4 ] |
			GS_VIF_CODE( 0, 0, GS_VIF_CMD_MSCAL, 0 ) ;
		packetSize++ ;
		GS_WritePacketOutput( &work->output, packet, packetSize ) ;
		record++ ;
	}
}

static void GS_BuildSkinTexPacketAlt( BATCH_WORK *work, AN_MODEL_UNIT *unit, int clipped )
{
	AN_MESH_PACKET	*record ;
	BATCH_QWORD	*packet, *cursor ;
	u_char		*streamA, *streamC ;
	u_int		drawFlags ;
	int		count, packetSize, first, program ;

	packet = work->packet ;
	record = unit->meshPackets ;
	count = unit->n_packs ;
	streamA = unit->vertexStream ;
	streamC = unit->bindingStream ;
	drawFlags = clipped ? BATCH_DRAW_CLIPPED : 0 ;
	first = 1 ;
	program = unit->activeColors != 0 ? 6 : 5 ;

	while( count-- > 0 ){
		cursor = BatchBeginRecord( work, &packetSize ) ;
		cursor = BatchAppendVertexStream( cursor, &streamA,
			record->vertexCount, record->stride, 6, &packetSize ) ;
		cursor = BatchAppendMaskedStream( cursor, &streamC,
			record->vertexCount, unit->bindingCopies, unit->bindingPhase,
			6, &packetSize ) ;

		cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 1 ) ;
		cursor[ 0 ].w[ 2 ] = BATCH_VIF_STCYL_1_1 ;
		cursor[ 0 ].w[ 3 ] = GS_VIF_UNPACK(
			BATCH_VU_DRAW_PARAM, 1, GS_VIF_UNPACK_V4_32, 0 ) ;
		cursor[ 1 ].w[ 0 ] = record->vertexCount ;
		cursor[ 1 ].w[ 1 ] = record->flags ;
		cursor[ 1 ].w[ 2 ] = drawFlags ;
		cursor += 2 ;
		packetSize += 2 ;

		if( first ){
			cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
			cursor[ 0 ].w[ 2 ] = BATCH_VIF_FLUSHE ;
			cursor[ 0 ].w[ 3 ] = GS_VIF_UNPACK(
				BATCH_VU_PALETTE, 4, GS_VIF_UNPACK_V4_32, 0 ) ;
			memcpy( &cursor[ 1 ], &work->partMatrix,
				sizeof( work->partMatrix ) ) ;
			cursor += 5 ;
			packetSize += 5 ;
			first = 0 ;
		}

		cursor[ 0 ].w[ 0 ] = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
		cursor[ 0 ].w[ 2 ] = BATCH_VIF_ITOP_1 ;
		cursor[ 0 ].w[ 3 ] = ( u_int )( int )work->vuProgram[ program ] |
			GS_VIF_CODE( 0, 0, GS_VIF_CMD_MSCAL, 0 ) ;
		packetSize++ ;
		GS_WritePacketOutput( &work->output, packet, packetSize ) ;
		record++ ;
	}
}

static void GS_DispatchTexPackets( BATCH_WORK *work, AN_MODEL *model )
{
	AN_MODEL_UNIT	*unit ;
	u_int		type, paletteReady ;
	int		count ;

	unit = model->units ;
	count = model->n_units ;
	while( count-- > 0 ){
		if( ( ( model->jointMask >> ( unit->matchedPart & 63 ) ) & 1 ) == 0 ){
			type = unit->mdlFlags & BATCH_UNIT_TYPE_MASK ;
			if( type == BATCH_UNIT_STANDARD ){
				paletteReady = GS_BuildSkinPalette( work, unit, model->skeleton ) ;
				if( paletteReady ){
					GS_BuildTexPacket( work, unit, paletteReady ) ;
				}
			}else if( type == BATCH_UNIT_MULTI ){
				GS_BuildTexPacketMulti( work, unit, 1 ) ;
			}
		}
		unit++ ;
	}
}

static void GS_DispatchSkinTexPackets( BATCH_WORK *work, AN_MODEL *model )
{
	AN_MODEL_UNIT	*unit ;
	AN_MDL_DEF	*definition ;
	AN_MDL_DEF_UNIT	*source ;
	u_char		cull ;
	int		count, clipped ;

	work->modelMatrix = model->local ;
	definition = ( AN_MDL_DEF * )model->fileData ;
	source = definition->models ;
	unit = model->units ;
	count = model->n_units ;

	while( count-- > 0 ){
		if( ( ( model->jointMask >> ( unit->matchedPart & 63 ) ) & 1 ) == 0 ){
			cull = work->cull.flags[ unit->cullIndex ] ;
			clipped = ( cull & BATCH_CULL_CLIPPED ) != 0 ;
			if( ( cull & BATCH_CULL_SKIP_MASK ) == 0 ){
				work->partMatrix = work->modelMatrix ;
				BatchTransformNormal( work->partMatrix.m[ 3 ],
					&work->modelMatrix, &source->normalScale ) ;
				if( ( unit->mdlFlags & BATCH_UNIT_SKIP_MASK ) == 0 ){
					if( ( unit->mdlFlags & 1 ) == 0 ){
						GS_BuildSkinTexPacket( work, unit, clipped ) ;
					}else{
						GS_BuildSkinTexPacketAlt( work, unit, clipped ) ;
					}
				}
			}
		}
		unit++ ;
		source++ ;
	}
}

static int BatchInitWorkspace( GS_DRAW_WORKSPACE *work, GS_SCENE_BUCKET const *bucket )
{
	GS_MODEL_BATCH_ITEM const *item ;
	AN_MODEL const *model ;
	int i, matrixCount = 0, flagCount = 64 ;

	item = ( GS_MODEL_BATCH_ITEM const * )bucket->head.next ;
	for( i = 0 ; i < bucket->count ; i++ ){
		model = item->model ;
		if( model->createFlags & BATCH_MODEL_SKINNED ){
			if( model->boundTree != NULL && model->boundTree->type == GS_BOUND_ARRAY ){
				GS_BOUND_ARRAY_DATA const *array = model->boundTree->data.array ;
				if( array == NULL || array->count < 0 ) return 0 ;
				if( flagCount < array->count ) flagCount = array->count ;
			}
		}else{
			if( model->matrixCount < 0 ) return 0 ;
			if( matrixCount < model->matrixCount ) matrixCount = model->matrixCount ;
		}
		item = ( GS_MODEL_BATCH_ITEM const * )item->node.next ;
	}
	return GS_InitDrawWorkspace( work, matrixCount, flagCount ) ;
}

void GS_RenderModelList( GS_RENDER_CONTEXT *ctx, u_int pass )
{
	BATCH_WORK		storage = { 0 }, *work ;
	GS_SCENE_BUCKET		*bucket ;
	GS_MODEL_BATCH_ITEM	*item ;
	AN_MODEL		*model ;
	GS_QWORD const		*currentPacket ;
	GS_QWORD		*end, *payloadEnd ;
	u_int			layerBit, flags, modelFlags ;
	int			count, size, formatMode, rasterMask ;

	( void )pass ;
	bucket = &ctx->scene->lists[ GS_SCENE_LIST_MODEL_BATCH ] ;
	count = bucket->count ;
	if( count == 0 ){
		return ;
	}

	work = &storage ;
	if( !BatchInitWorkspace( &work->cull, bucket ) ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	work->clipTest = ctx->clipTestMatrix ;
	work->inverse = ctx->invMatrix ;
	work->halfSize.vx = ( float )( ctx->width / 2 ) ;
	work->halfSize.vy = ( float )( ctx->height / 2 ) ;
	work->formatMode = -1 ;
	layerBit = BATCH_LAYER_BASE << ( ctx->layer & 31 ) ;

	GS_MEMORY_BARRIER() ;

	if( !DG_OpenDmaTaskBounded( DG_DMA_VIF1, NULL, 0, &payloadEnd ) ){
		GS_FreeDrawWorkspace( &work->cull ) ;
		return ;
	}
	FlushCache( 0 ) ;
	GS_InitPacketOutput( &work->output, DG_CurrentDmaAddr, payloadEnd ) ;

	size = GS_BuildObjectTemplate( &work->packet[ 0 ].q, ctx ) ;
	GS_WritePacketOutput( &work->output, work->packet, size ) ;
	end = GS_DrawFilterQuad( &work->packet[ 0 ].q, ctx ) ;
	size = GS_PacketQwc( end - &work->packet[ 0 ].q ) ;
	GS_WritePacketOutput( &work->output, work->packet, size ) ;
	work->packetBlock = GS_DefaultPacketBlock ;
	BatchQueueNativeMdbWrap( GS_DefaultPacketBlock ) ;

	currentPacket = 0 ;
	rasterMask = 0 ;
	item = ( GS_MODEL_BATCH_ITEM * )bucket->head.next ;
	while( count-- > 0 ){
		flags = item->flags ;
		model = item->model ;
		if( ( flags & layerBit ) == 0 &&
			( model->groupMask & DG_CurrentGroupID ) != 0 ){
			modelFlags = model->createFlags ;
			if( modelFlags & BATCH_MODEL_SKINNED ){
				if( !GS_UpdateCullFlags( &work->cull, model, &work->clipTest, NULL, NULL, 2 ) ){
					item = ( GS_MODEL_BATCH_ITEM * )item->node.next ;
					continue ;
				}
			}else if( !GS_PrepVertexBatch( &work->cull, model, &work->clipTest, &work->halfSize ) ){
				item = ( GS_MODEL_BATCH_ITEM * )item->node.next ;
				continue ;
			}

			modelFlags = model->createFlags ;
			formatMode = ( modelFlags & BATCH_MODEL_FORMAT_ALT ) != 0 ;
			if( modelFlags & BATCH_MODEL_SKINNED ){
				formatMode = 1 ;
			}
			if( work->formatMode != formatMode ){
				size = GS_InitFormatTable( &work->packet[ 0 ].q, work->vuProgram, formatMode ) ;
				GS_WritePacketOutput( &work->output, work->packet, size ) ;
				work->formatMode = formatMode ;
			}

			if( flags & BATCH_ITEM_PACKET_BLOCK ){
				if( currentPacket != item->packetCopy ){
					currentPacket = item->packetCopy ;
					size = GS_CopyPacketBlock( &work->packet[ 0 ].q,
						item->packetCopy ) ;
					GS_WritePacketOutput( &work->output, work->packet, size ) ;
					work->packetBlock = item->packetBlock ;
					BatchQueueNativeMdbWrap( work->packetBlock ) ;
				}
			}else{
				if( currentPacket != 0 ){
					end = GS_DrawFilterQuad( &work->packet[ 0 ].q, ctx ) ;
					size = GS_PacketQwc( end - &work->packet[ 0 ].q ) ;
					GS_WritePacketOutput( &work->output, work->packet, size ) ;
					work->packetBlock = GS_DefaultPacketBlock ;
					BatchQueueNativeMdbWrap( work->packetBlock ) ;
				}
				currentPacket = 0 ;
			}

			if( flags & BATCH_ITEM_RASTER_MASK ){
				if( !rasterMask ){
					size = DG_WriteRasterMaskPacks( work->packet, 1 ) ;
					GS_WritePacketOutput( &work->output, work->packet, size ) ;
					rasterMask = 1 ;
				}
			}else if( rasterMask ){
				size = DG_WriteRasterMaskPacks( work->packet, 0 ) ;
				GS_WritePacketOutput( &work->output, work->packet, size ) ;
				rasterMask = 0 ;
			}

			size = GS_InitFrameEnvelope( &work->packet[ 0 ].q,
				&work->clipTest, &work->inverse, item ) ;
			GS_WritePacketOutput( &work->output, work->packet, size ) ;
			BatchQueueNativeMdbLocal( work, model, item ) ;
			if( model->createFlags & BATCH_MODEL_SKINNED ){
				GS_DispatchSkinTexPackets( work, model ) ;
			}else{
				GS_DispatchTexPackets( work, model ) ;
			}
		}
		item = ( GS_MODEL_BATCH_ITEM * )item->node.next ;
	}

	if( rasterMask ){
		size = DG_WriteRasterMaskPacks( work->packet, 0 ) ;
		GS_WritePacketOutput( &work->output, work->packet, size ) ;
	}

	size = DG_WriteObjsPacketEnd( work->packet ) ;
	GS_WritePacketOutput( &work->output, work->packet, size ) ;
	DG_CurrentDmaAddr = work->output.current ;

	DG_CloseDmaTaskBounded( work->output.failed ) ;
	GS_FreeDrawWorkspace( &work->cull ) ;
}
