#include <string.h>

#include "mgs_type.h"
#include "fx_draw.h"
#include "native_dma_bridge.h"
#include "../libdg/native_clip.h"
#include "native_vu_capture.h"
#include "native_dma_address.h"

enum {
	FX_CAPTURE_TEMPLATE = 1,
	FX_CAPTURE_TEXTURE_TABLE = 2,
	FX_CAPTURE_STATE = 3,
	FX_CAPTURE_FRAME_CHAIN = 4,
	FX_CAPTURE_SPRITE = 5,
	FX_CAPTURE_LAYERED = 6,
	FX_CAPTURE_BILLBOARD = 7,
	FX_CAPTURE_BILLBOARD_ALT = 8
};

/* The capture stream records the tag's own address word, so a dump lines up
   with the packet the range belongs to. */
#define FX_CAPTURE_DMA_RANGE( _address, _size ) \
	GS_NativeVuCaptureRecordDmaRange( GS_NativeDmaAddress( _address ), ( _size ) )

static const u16 FX_DrawPrograms[ FX_DRAW_PROGRAM_COUNT ] = {
	0x071e, 0x0736, 0x072a, 0x0736, 0x0742, 0x073c,
	0x0724, 0x073c, 0x0730, 0x073c, 0x0742, 0x073c,
	0x0748, 0x0750, 0x074c, 0x0750, 0x075c, 0x0760,
	0x0754, 0x0760, 0x0758, 0x0760, 0x075c, 0x0760
} ;

void FX_InitDrawWork( FX_DRAW_WORK *work, GS_RENDER_CONTEXT const *ctx,
	GS_QWORD *current, GS_QWORD *end )
{
	memset( work, 0, sizeof( *work ) ) ;
	work->farClip = ctx->farClipData ;
	work->halfSize.vx = ( float )( ctx->width / 2 ) ;
	work->halfSize.vy = ( float )( ctx->height / 2 ) ;
	work->clipScale.vx = 0.064f ;
	work->clipScale.vy = 0.064f ;
	work->clipScale.vz = 1.0f ;
	work->clipScale.vw = 1.0f ;
	GS_InitPacketOutput( &work->output, current, end ) ;
}

void FX_FailDraw( FX_DRAW_WORK *work )
{
	work->output.failed = 1 ;
	GS_NativeRenderMarkDmaTaskConversionFailure() ;
}

static int FX_SprAppendPacket( FX_DRAW_WORK *work, u32 qwc, u32 captureKind )
{
	if( qwc > FX_DRAW_PACKET_CAPACITY ){
		FX_FailDraw( work ) ;
		return 0 ;
	}
	if( !GS_WritePacketOutput( &work->output, work->packet.qwords, ( int )qwc ) ) return 0 ;
	GS_NativeVuCaptureRecord( captureKind, work->packet.qwords,
		qwc * sizeof( GS_QWORD ) ) ;
	return 1 ;
}

static int FX_ValidateDrawBatch( FX_DRAW_WORK *work, AN_MODEL_UNIT const *record,
	int programOffset )
{
	if( work->output.failed ) return 0 ;
	if( programOffset < 0 || programOffset >= FX_DRAW_PROGRAM_COUNT ||
		work->texProgramBase < 0 ||
		work->texProgramBase >= FX_DRAW_PROGRAM_COUNT - programOffset ||
		record->n_packs < 0 ||
		( record->n_packs != 0 && record->meshPackets == NULL ) ){
		FX_FailDraw( work ) ;
		return 0 ;
	}
	return 1 ;
}

u32 FX_InitDrawTemplate( FX_DRAW_WORK *work, FX_DRAW_TEMPLATE *out,
	GS_RENDER_CONTEXT const *ctx )
{
	out->dmaTag0 = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
	out->residentPacket = NULL ;
	out->reserved08[ 0 ] = 0 ;
	out->reserved08[ 1 ] = 0 ;
	out->gsReg = ( void * )0x1000000cu ;
	out->flag18 = 0x1000101 ;
	out->dmaTag1 = 0x6c0c0000 ;

	out->basisRow0.vx = ctx->halfWidth ;
	out->basisRow0.vy = ctx->halfHeight ;
	out->basisRow0.vz = ctx->zHalfRange ;
	out->basisRow0.vw = ctx->gsScaleConst ;
	out->basisRow1.vx = ctx->gsOffsetX ;
	out->basisRow1.vy = ctx->gsOffsetY ;
	out->basisRow1.vz = ctx->zCenter ;
	out->basisRow1.vw = ctx->gsOffsetZ ;

	out->viewScale = ctx->projectionScale ;
	out->aspectScale = ctx->projectionScale * 0x1.1ef9dcp+0f *
		( float )ctx->width / ( float )ctx->height ;

	memcpy( &out->screenRect.vx, &ctx->renderParam[ 0 ], sizeof( u32 ) ) ;
	memcpy( &out->screenRect.vy, &ctx->renderParam[ 1 ], sizeof( u32 ) ) ;
	out->screenRect.vz = ctx->farClipDistance ;
	memcpy( &out->screenRect.vw, &ctx->farClipFlag, sizeof( u32 ) ) ;

	out->quadBasis = work->farClip ;
	GS_NativeVuCaptureRecord( FX_CAPTURE_TEMPLATE, out, sizeof( *out ) ) ;

	return 0xe ;
}

u32 FX_InitTexIndexTable( FX_DRAW_WORK *work, GS_QWORD *out, int firstCall )
{
	GS_DMATAG tag ;
	int		i ;

	if( firstCall == 0 ){
		tag.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
		tag.addr = 0 ;
		tag.vif[ 0 ] = 0 ;
		tag.vif[ 1 ] = 0 ;
		memcpy( out, &tag, sizeof( tag ) ) ;

		for( i = 0 ; i < FX_DRAW_PROGRAM_COUNT ; i++ ){
			work->texProgram[ i ] = FX_DrawPrograms[ i ] ;
		}
		GS_NativeVuCaptureRecord( FX_CAPTURE_TEXTURE_TABLE, out, 0x10 ) ;
	}
	return 1 ;
}

void FX_ResetDrawBuffers( FX_DRAW_WORK *work, AN_MODEL const *system,
	FX_DRAW_PARAMS const *viewParams )
{

	u32		qwc ;
	u_long64	tag52 ;
	int		i ;

	if( work->output.failed ) return ;
	if( system->light == NULL ){
		FX_FailDraw( work ) ;
		return ;
	}

	work->packet.words[  0 ] = 0x10000000 ;
	work->packet.words[  2 ] = 0 ;
	work->packet.words[  3 ] = 0x10000000 ;
	work->packet.words[  4 ] = 0x10000004u ;
	work->packet.words[  6 ] = 0x1000101 ;
	work->packet.words[  7 ] = 0x6c040008 ;
	qwc = 0x78 ;

	memcpy( &work->packet.words[ 8 ], &work->farClip, sizeof( FMATRIX ) ) ;
	work->packet.words[ 24 ] = 0x10000004u ;
	work->packet.words[ 26 ] = 0x1000101 ;
	work->packet.words[ 27 ] = 0x6c040010 ;

	memcpy( &work->packet.words[ 28 ], &work->drawMatrix, sizeof( FMATRIX ) ) ;
	work->packet.words[ 44 ] = 0x10000004u ;
	work->packet.words[ 46 ] = 0x1000101 ;
	work->packet.words[ 47 ] = 0x6c040040 ;

	work->packet.words[ 64 ] = 0x10000008u ;
	work->packet.words[ 66 ] = 0x1000101 ;
	work->packet.words[ 67 ] = 0x6c080018 ;

	memcpy( &work->light, system->light, sizeof( work->light ) ) ;

	if( work->resetMode == 0 ){
		float	slopeB, interceptB ;

		work->light.vectors[ 7 ] = viewParams->originBasis ;

		interceptB = ( viewParams->rangeY0 * viewParams->rangeX1 - viewParams->rangeY1 * viewParams->rangeX0 ) /
		             ( viewParams->rangeX1 - viewParams->rangeX0 ) ;
		slopeB     = ( viewParams->rangeY1 - viewParams->rangeY0 ) / ( viewParams->rangeX1 - viewParams->rangeX0 ) ;

		work->light.values[ 0 ] = work->translation.vx ;
		work->light.values[ 1 ] = interceptB ;
		work->light.values[ 4 ] = work->translation.vy ;
		work->light.values[ 5 ] = slopeB ;
		work->light.values[ 8 ] = work->translation.vz ;
		work->light.words[  9 ] = 0 ;

		qwc = 0x58 ;
		work->texProgramBase = 6 ;
		if( ( ( int )system->createFlags < 0 ) ||
		    ( ( system->createFlags & AN_MODEL_F_MULTITEX_LORES ) == 0 ) ){
			work->texProgramBase = 0 ;
		}
	}
	else if( work->resetMode == 1 ){
		work->light.words[ 28 ] = 0 ;
		work->light.words[ 29 ] = 0 ;
		work->light.words[ 30 ] = 0 ;
		work->light.words[ 31 ] = 0x43000000 ;

		qwc = 0x48 ;
		work->texProgramBase = 0x12 ;
		if( ( ( int )system->createFlags < 0 ) ||
		    ( ( system->createFlags & AN_MODEL_F_MULTITEX_LORES ) == 0 ) ){
			work->texProgramBase = 0xc ;
		}
	}

	tag52 = ( ( u_long64 )( qwc | 4 ) ) << 0x2f ;
	work->packet.dwords[ 26 ] = tag52 ;
	work->packet.dwords[ 28 ] = ( ( ( u_long64 )( qwc | 5 ) ) << 0x2f ) | 0x5000400000008000ULL ;
	work->packet.dwords[ 24 ] = tag52 | 0x3000400000008000ULL ;
	work->packet.dwords[ 26 ] = tag52 | 0x5000400000008000ULL ;
	work->packet.words[ 63 ] = 0x412ff ;
	work->packet.dwords[ 25 ] = 0x412 ;
	work->packet.dwords[ 29 ] = 0x41ff2 ;
	work->packet.words[ 61 ] = 0x41ff2 ;
	work->packet.words[ 62 ] = 0x41f2f ;
	work->packet.dwords[ 27 ] = 0x41ff2 ;
	work->packet.words[ 60 ] = 0 ;

	for( i = 0 ; i < 32 ; i++ ) work->packet.words[ 68 + i ] = work->light.words[ i ] ;

	FX_SprAppendPacket( work, 0x19, FX_CAPTURE_STATE ) ;
}

u32 FX_UpdateSpriteFrame( FX_DRAW_WORK *work, AN_MODEL_UNIT const *record )
{
	u32 *chainCursor ;
	u_char const *link ;
	u32 chainCode, newCode, nextCode ;
	int		n, count ;
	u32		qwc ;
	u32		result ;

	if( work->output.failed ) return 0 ;
	if( record->paletteCount < 1 || record->paletteCount > 8 ||
		work->frameCount < 0 || work->frameCount > FX_DRAW_FRAME_CAPACITY ||
		record->paletteIndex[ 0 ] >= work->frameCount ){
		FX_FailDraw( work ) ;
		return 0 ;
	}
	for( n = 1 ; n < record->paletteCount ; n++ ){
		u_char index = record->paletteIndex[ n ] ;
		if( index != 0xff && index >= work->frameCount ){
			FX_FailDraw( work ) ;
			return 0 ;
		}
	}
	work->packet.words[ 2 ] = 0x1000101 ;
	work->packet.words[ 0 ] = ( ( record->paletteCount * 4 ) + 1 ) | 0x10000000 ;
	work->packet.words[ 6 ] = 0x10000000 ;
	work->packet.words[ 3 ] = 0 ;
	work->packet.words[ 4 ] = 0 ;
	work->packet.words[ 5 ] = 0 ;
	work->packet.words[ 7 ] = ( record->paletteCount << 0x12 ) | 0x6c000020 ;

	memcpy( &work->packet.words[ 8 ], &work->frameRows[ record->paletteIndex[ 0 ] ], sizeof( FMATRIX ) ) ;

	chainCursor = &work->packet.words[ 24 ] ;
	chainCode = work->frameCodes[ record->paletteIndex[ 0 ] ] ;

	count = record->paletteCount ;
	if( count > 1 ){
		link = &record->paletteIndex[ 1 ] ;
		for( n = 1 ; n < count ; n++, link++, chainCursor += 16 ){
			if( *link != 0xff ){
				FMATRIX const *chainEntry ;

				chainEntry = &work->frameRows[ *link ] ;
				memcpy( chainCursor, chainEntry, sizeof( *chainEntry ) ) ;
				newCode = work->frameCodes[ *link ] ;

				if( chainCode == newCode )     nextCode = chainCode ;
				else if( chainCode == 3 )      nextCode = newCode ;
				else if( newCode == 3 )        nextCode = chainCode ;
				else                           nextCode = 1 ;
				chainCode = nextCode ;
			}
		}
	}

	result = 0 ;
	if( chainCode != 2 ){
		qwc = ( count * 4 ) + 2 ;
		result = FX_SprAppendPacket( work, qwc, FX_CAPTURE_FRAME_CHAIN ) ;
	}
	return result ;
}

void FX_DrawSpriteQuad( FX_DRAW_WORK *work, AN_MODEL_UNIT const *record, int frameFlag )
{
	u32			blendFlag ;
	int			count ;
	u_char const	*vertexStream, *bindingStream ;
	u16			height, width ;
	AN_MESH_PACKET const	*inst ;

	if( !FX_ValidateDrawBatch( work, record, 1 ) ) return ;

	blendFlag = ( frameFlag != 0 ) ? 0xc000 : 0 ;
	count   = record->n_packs ;
	vertexStream = record->vertexStream ;
	bindingStream = record->bindingStream ;
	width   = record->bindingCopies ;
	height  = record->bindingPhase ;
	inst    = record->meshPackets ;

	for( ; count > 0 && !work->output.failed ; count--, inst++ ){
		u32	*p ;
		u32	qwc ;

		p = work->packet.words ;
		qwc = 0 ;
		if( work->animTexture != NULL ){
			FX_CAPTURE_DMA_RANGE( ( u_char const * )work->animTexture + 0x20, 0x80 ) ;
			work->packet.words[ 1 ] = GS_NativeDmaAddress(
				( u_char const * )work->animTexture + 0x20 ) ;
			work->packet.words[ 0 ] = 0x30000008 ;
			p = &work->packet.words[ 4 ] ;
			work->packet.words[ 3 ] = 0x6c0880c8 ;
			work->packet.words[ 2 ] = 0x1000101 ;
			qwc = 1 ;
		}

		if( vertexStream != NULL ){
			u32	rowQwc ;

			rowQwc = ( ( u32 )inst->vertexCount * ( u32 )inst->stride * 8 + 0xf ) >> 4 ;
			FX_CAPTURE_DMA_RANGE( vertexStream, rowQwc * 0x10 ) ;
			p[ 1 ] = GS_NativeDmaAddress( vertexStream ) ;
			qwc += 1 ;
			p[ 0 ] = rowQwc | 0x30000000 ;
			vertexStream += rowQwc * 0x10 ;
			p[ 3 ] = ( rowQwc << 0x11 ) | 0x6d0080d8 ;
			p[ 2 ] = ( ( u32 )inst->stride << 8 ) | 0x1000006 ;
			p += 4 ;
		}
		if( bindingStream != NULL ){
			u32	rowQwc ;

			p[ 2 ] = 0x20000000 ;
			p[ 3 ] = 0xffffc0c0 ;
			qwc += 2 ;
			p[ 5 ] = GS_NativeDmaAddress( bindingStream ) ;
			p[ 0 ] = 0x10000000 ;
			p[ 6 ] = ( ( u32 )width << 8 ) | 0x1000006 ;
			rowQwc = ( ( u32 )inst->vertexCount * width + 1 ) / 2 ;
			FX_CAPTURE_DMA_RANGE( bindingStream, rowQwc * 0x10 ) ;
			p[ 4 ] = rowQwc | 0x30000000 ;
			p[ 7 ] = ( ( u32 )height + 0xd8 ) | 0x8000 | ( rowQwc << 0x11 ) | 0x7d000000 ;
			p += 8 ;
			bindingStream += rowQwc * 0x10 ;
		}

		p[ 0 ] = 0x10000001u ;
		p[ 2 ] = 0x1000101 ;
		p[ 3 ] = 0x6c018000 ;
		p[ 4 ] = ( u32 )inst->vertexCount ;
		p[ 6 ] = blendFlag ;
		p[ 5 ] = inst->flags ;
		p[ 10 ] = 0x4000001 ;
		p[ 8 ] = 0x10000000 ;
		p[ 11 ] = ( u32 )( s16 )work->texProgram[ work->texProgramBase + ( inst->flags & 1 ) ] | 0x14000000 ;
		qwc += 3 ;

		FX_SprAppendPacket( work, qwc, FX_CAPTURE_SPRITE ) ;
	}
}

void FX_DrawLayeredSpriteQuad( FX_DRAW_WORK *work, AN_MODEL_UNIT const *record, int blendFlag )
{
	u32			tagFlag ;
	int			count ;
	u_char const	*vertexStream, *bindingStream ;
	u16			height, width ;
	AN_SKIN_PACKET const	*inst ;

	if( !FX_ValidateDrawBatch( work, record, 3 ) ) return ;

	tagFlag = ( blendFlag == 0 ) ? 0 : 0xc000 ;
	count   = record->n_packs ;
	vertexStream = record->vertexStream ;
	bindingStream = record->bindingStream ;
	width   = record->bindingCopies ;
	height  = record->bindingPhase ;
	inst    = record->skinPackets ;

	for( ; count > 0 && !work->output.failed ; count--, inst++ ){
		u32	*p ;
		u16	rowSize ;
		u32	qwc ;
		int	layer ;

		for( layer = 0 ; layer < 8 ; layer++ ){
			int index = inst->paletteIndex[ layer ] ;
			if( index != 0xff && ( index >= work->frameCount ||
				work->frameCount > FX_DRAW_FRAME_CAPACITY ) ){
				FX_FailDraw( work ) ;
				return ;
			}
		}

		p = work->packet.words ;
		qwc = 0 ;
		if( work->animTexture != NULL ){
			FX_CAPTURE_DMA_RANGE( ( u_char const * )work->animTexture + 0x20, 0x80 ) ;
			work->packet.words[ 1 ] = GS_NativeDmaAddress(
				( u_char const * )work->animTexture + 0x20 ) ;
			work->packet.words[ 0 ] = 0x30000008 ;
			p = &work->packet.words[ 4 ] ;
			work->packet.words[ 3 ] = 0x6c0880c8 ;
			work->packet.words[ 2 ] = 0x1000101 ;
			qwc = 1 ;
		}

		rowSize = inst->vertexCount ;

		if( vertexStream != NULL ){
			u32	rowQwc ;

			rowQwc = rowSize * 3 ;
			FX_CAPTURE_DMA_RANGE( vertexStream, rowQwc * 0x10 ) ;
			p[ 2 ] = 0x1000606 ;
			p[ 1 ] = GS_NativeDmaAddress( vertexStream ) ;
			vertexStream += rowSize * 0x30 ;
			p[ 0 ] = rowQwc | 0x30000000 ;
			qwc += 1 ;
			p[ 3 ] = ( rowQwc << 0x11 ) | 0x6d0080d8 ;
			p += 4 ;
		}
		if( bindingStream != NULL ){
			u32	rowQwc ;

			p[ 2 ] = 0x20000000 ;
			p[ 3 ] = 0xffffc0c0 ;
			p[ 5 ] = GS_NativeDmaAddress( bindingStream ) ;
			p[ 0 ] = 0x10000000 ;
			qwc += 2 ;
			p[ 6 ] = ( ( u32 )width << 8 ) | 0x1000006 ;
			rowQwc = ( ( u32 )rowSize * width + 1 ) / 2 ;
			FX_CAPTURE_DMA_RANGE( bindingStream, rowQwc * 0x10 ) ;
			p[ 4 ] = rowQwc | 0x30000000 ;
			p[ 7 ] = ( ( u32 )height + 0xd8 ) | 0x8000 | ( rowQwc << 0x11 ) | 0x7d000000 ;
			p += 8 ;
			bindingStream += rowQwc * 0x10 ;
		}

		p[ 0 ] = 0x10000001u ;
		p[ 3 ] = 0x6c018000 ;
		qwc += 2 ;
		p[ 2 ] = 0x1000101 ;
		p[ 4 ] = rowSize ;
		p[ 6 ] = tagFlag ;
		p[ 5 ] = inst->flags ;
		p[ 7 ] = inst->influenceCount ;
		p += 8 ;

		for( layer = 0 ; layer < 8 ; layer++ ){
			u_char	texId ;

			texId = inst->paletteIndex[ layer ] ;
			if( texId != 0xff ){
				p[ 0 ] = 0x10000004u ;
				p[ 2 ] = 0x10000000 ;
				p[ 3 ] = ( layer * 4 + 0x20 ) | 0x6c040000 ;
				qwc += 5 ;
				memcpy( &p[ 4 ], &work->frameRows[ texId ], sizeof( FMATRIX ) ) ;
				p += 0x14 ;
			}
		}

		p[ 2 ] = 0x4000001 ;
		p[ 0 ] = 0x10000000 ;
		p[ 3 ] = ( u32 )( s16 )work->texProgram[ work->texProgramBase + 2 + ( ( inst->flags & 1 ) ? 1 : 0 ) ] | 0x14000000 ;
		qwc += 1 ;

		FX_SprAppendPacket( work, qwc, FX_CAPTURE_LAYERED ) ;
	}
}

void FX_DrawBillboardQuad( FX_DRAW_WORK *work, AN_MODEL_UNIT const *record, u32 clipFlag )
{
	u32			blendFlag ;
	int			count ;
	u_char const	*vertexStream, *bindingStream ;
	u16			height, width ;
	AN_MESH_PACKET const	*inst ;
	int			first ;

	if( !FX_ValidateDrawBatch( work, record, 4 ) ) return ;

	blendFlag = ( clipFlag != 0 ) ? 0xc000 : 0 ;
	count   = record->n_packs ;
	vertexStream = record->vertexStream ;
	bindingStream = record->bindingStream ;
	width   = record->bindingCopies ;
	height  = record->bindingPhase ;
	inst    = record->meshPackets ;
	first   = TRUE ;

	for( ; count > 0 && !work->output.failed ; count--, inst++ ){
		u32	*p, *hdr ;
		u32	qwc ;

		p = work->packet.words ;
		qwc = 0 ;
		if( work->animTexture != NULL ){
			FX_CAPTURE_DMA_RANGE( ( u_char const * )work->animTexture + 0x20, 0x80 ) ;
			work->packet.words[ 1 ] = GS_NativeDmaAddress(
				( u_char const * )work->animTexture + 0x20 ) ;
			work->packet.words[ 0 ] = 0x30000008 ;
			p = &work->packet.words[ 4 ] ;
			work->packet.words[ 3 ] = 0x6c0880c8 ;
			work->packet.words[ 2 ] = 0x1000101 ;
			qwc = 1 ;
		}

		if( vertexStream != NULL ){
			u32	rowQwc ;

			rowQwc = ( ( u32 )inst->vertexCount * ( u32 )inst->stride * 8 + 0xf ) >> 4 ;
			FX_CAPTURE_DMA_RANGE( vertexStream, rowQwc * 0x10 ) ;
			p[ 1 ] = GS_NativeDmaAddress( vertexStream ) ;
			qwc += 1 ;
			p[ 0 ] = rowQwc | 0x30000000 ;
			vertexStream += rowQwc * 0x10 ;
			p[ 3 ] = ( rowQwc << 0x11 ) | 0x6d0080d8 ;
			p[ 2 ] = ( ( u32 )inst->stride << 8 ) | 0x1000003 ;
			p += 4 ;
		}
		if( bindingStream != NULL ){
			u32	rowQwc ;

			p[ 2 ] = 0x20000000 ;
			p[ 3 ] = 0xffffc0c0 ;
			qwc += 2 ;
			p[ 5 ] = GS_NativeDmaAddress( bindingStream ) ;
			p[ 0 ] = 0x10000000 ;
			p[ 6 ] = ( ( u32 )width << 8 ) | 0x1000003 ;
			rowQwc = ( ( u32 )inst->vertexCount * width + 1 ) / 2 ;
			FX_CAPTURE_DMA_RANGE( bindingStream, rowQwc * 0x10 ) ;
			p[ 4 ] = rowQwc | 0x30000000 ;
			p[ 7 ] = ( ( u32 )height + 0xd8 ) | 0x8000 | ( rowQwc << 0x11 ) | 0x7d000000 ;
			p += 8 ;
			bindingStream += rowQwc * 0x10 ;
		}

		p[ 0 ] = 0x10000001u ;
		qwc += 2 ;
		p[ 2 ] = 0x1000101 ;
		p[ 3 ] = 0x6c018000 ;
		p[ 4 ] = ( u32 )inst->vertexCount ;
		p[ 6 ] = blendFlag ;
		p[ 5 ] = inst->flags ;
		hdr = p + 8 ;

		if( first ){
			hdr[ 0 ] = 0x10000004u ;
			qwc += 5 ;
			p[ 11 ] = 0x6c040020 ;
			first = FALSE ;
			p[ 10 ] = 0x10000000 ;
			memcpy( &p[ 12 ], &work->billboardHeaderXform, sizeof( FMATRIX ) ) ;
			hdr = p + 0x1c ;
		}

		hdr[ 0 ] = 0x10000000 ;
		hdr[ 2 ] = 0x4000001 ;
		hdr[ 3 ] = ( u32 )( s16 )work->texProgram[ work->texProgramBase + 4 ] | 0x14000000 ;
		qwc += 1 ;

		FX_SprAppendPacket( work, qwc, FX_CAPTURE_BILLBOARD ) ;
	}
}

void FX_DrawBillboardQuadAlt( FX_DRAW_WORK *work, AN_MODEL_UNIT const *record, u32 clipFlag )
{
	u32			blendFlag ;
	int			count ;
	u_char const	*vertexStream, *bindingStream ;
	u16			height, width ;
	AN_MESH_PACKET const	*inst ;
	int			first ;
	int			hasActiveColors ;

	if( !FX_ValidateDrawBatch( work, record, record->activeColors != NULL ? 6 : 5 ) ) return ;

	blendFlag = ( clipFlag == 0 ) ? 0 : 0xc000 ;
	count   = record->n_packs ;
	vertexStream = record->vertexStream ;
	hasActiveColors = record->activeColors != NULL ;
	bindingStream = record->bindingStream ;
	width   = record->bindingCopies ;
	height  = record->bindingPhase ;
	inst    = record->meshPackets ;
	first   = TRUE ;

	for( ; count > 0 && !work->output.failed ; count--, inst++ ){
		u32	*p, *hdr ;
		u32	qwc ;

		p = work->packet.words ;
		qwc = 0 ;
		if( work->animTexture != NULL ){
			FX_CAPTURE_DMA_RANGE( ( u_char const * )work->animTexture + 0x20, 0x80 ) ;
			work->packet.words[ 1 ] = GS_NativeDmaAddress(
				( u_char const * )work->animTexture + 0x20 ) ;
			work->packet.words[ 0 ] = 0x30000008 ;
			p = &work->packet.words[ 4 ] ;
			work->packet.words[ 3 ] = 0x6c0880c8 ;
			work->packet.words[ 2 ] = 0x1000101 ;
			qwc = 1 ;
		}

		if( vertexStream != NULL ){
			u32	rowQwc ;

			rowQwc = ( ( u32 )inst->vertexCount * ( u32 )inst->stride * 8 + 0xf ) >> 4 ;
			FX_CAPTURE_DMA_RANGE( vertexStream, rowQwc * 0x10 ) ;
			p[ 1 ] = GS_NativeDmaAddress( vertexStream ) ;
			qwc += 1 ;
			p[ 0 ] = rowQwc | 0x30000000 ;
			vertexStream += rowQwc * 0x10 ;
			p[ 3 ] = ( rowQwc << 0x11 ) | 0x6d0080d8 ;
			p[ 2 ] = ( ( u32 )inst->stride << 8 ) | 0x1000006 ;
			p += 4 ;
		}
		if( bindingStream != NULL ){
			u32	rowQwc ;

			p[ 2 ] = 0x20000000 ;
			p[ 3 ] = 0xffffc0c0 ;
			qwc += 2 ;
			p[ 5 ] = GS_NativeDmaAddress( bindingStream ) ;
			p[ 0 ] = 0x10000000 ;
			p[ 6 ] = ( ( u32 )width << 8 ) | 0x1000006 ;
			rowQwc = ( ( u32 )inst->vertexCount * width + 1 ) / 2 ;
			FX_CAPTURE_DMA_RANGE( bindingStream, rowQwc * 0x10 ) ;
			p[ 4 ] = rowQwc | 0x30000000 ;
			p[ 7 ] = ( ( u32 )height + 0xd8 ) | 0x8000 | ( rowQwc << 0x11 ) | 0x7d000000 ;
			p += 8 ;
			bindingStream += rowQwc * 0x10 ;
		}

		p[ 0 ] = 0x10000001u ;
		qwc += 2 ;
		p[ 2 ] = 0x1000101 ;
		p[ 3 ] = 0x6c018000 ;
		p[ 4 ] = ( u32 )inst->vertexCount ;
		p[ 5 ] = inst->flags ;
		p[ 6 ] = blendFlag ;
		hdr = p + 8 ;

		if( first ){
			hdr[ 0 ] = 0x10000004u ;
			qwc += 5 ;
			p[ 11 ] = 0x6c040020 ;
			first = FALSE ;
			p[ 10 ] = 0x10000000 ;
			memcpy( &p[ 12 ], &work->billboardHeaderXform, sizeof( FMATRIX ) ) ;
			hdr = p + 0x1c ;
		}

		hdr[ 0 ] = 0x10000000 ;
		hdr[ 2 ] = 0x4000001 ;
		hdr[ 3 ] = ( u32 )( s16 )work->texProgram[ work->texProgramBase + ( ( hasActiveColors ) ? 6 : 5 ) ] | 0x14000000 ;
		qwc += 1 ;

		FX_SprAppendPacket( work, qwc, FX_CAPTURE_BILLBOARD_ALT ) ;
	}
}

void FX_DrawSpriteList( FX_DRAW_WORK *work, AN_MODEL const *system,
	FX_DRAW_PARAMS const *viewParams )
{
	AN_MODEL_UNIT const *rec ;
	int		count ;

	if( work->output.failed ) return ;
	if( system->n_units < 0 || ( system->n_units != 0 && system->units == NULL ) ){
		FX_FailDraw( work ) ;
		return ;
	}
	FX_ResetDrawBuffers( work, system, viewParams ) ;
	if( work->output.failed ) return ;

	count = system->n_units ;
	if( count > 0 ){
		rec = system->units ;
		for( ;; ){
			if( rec->matchedPart < 0 || rec->matchedPart >= 64 ){
				FX_FailDraw( work ) ;
				return ;
			}
			if( ( ( system->jointMask >> rec->matchedPart ) & 1 ) == 0 ){
				u32	frameCode ;

				switch( rec->mdlFlags & 0xf ){
				case FX_DRAW_TYPE_SPRITE :
					frameCode = FX_UpdateSpriteFrame( work, rec ) ;
					if( frameCode != 0 ) FX_DrawSpriteQuad( work, rec, frameCode ) ;
					break ;
				case FX_DRAW_TYPE_LAYERED :
					FX_DrawLayeredSpriteQuad( work, rec, 1 ) ;
					break ;
				}
			}
			count-- ;
			if( count < 1 || work->output.failed ) break ;
			rec++ ;
		}
	}
}

void FX_DrawBillboardList( FX_DRAW_WORK *work, AN_MODEL const *system,
	FX_DRAW_PARAMS const *viewParams )
{
	AN_MODEL_UNIT const *rec ;
	AN_MDL_DEF_UNIT const	*corner ;
	int		count ;
	int		needClip ;

	if( work->output.failed ) return ;
	if( system->n_units < 0 || ( system->n_units != 0 && system->units == NULL ) ){
		FX_FailDraw( work ) ;
		return ;
	}
	FX_ResetDrawBuffers( work, system, viewParams ) ;
	if( work->output.failed ) return ;

	work->billboardCameraBasis = system->local ;

	if( system->n_units == 0 ) return ;
	if( system->mdlData == NULL || system->mdlData->models == NULL ){
		FX_FailDraw( work ) ;
		return ;
	}
	count  = system->n_units ;
	corner = system->mdlData->models ;
	rec    = system->units ;

	for( ;; ){
		if( count < 1 || work->output.failed ) break ;
		if( rec->matchedPart < 0 || rec->matchedPart >= 64 || rec->cullIndex < 0 ||
			rec->cullIndex >= work->clipCount || work->clipCount > FX_DRAW_CLIP_CAPACITY ){
			FX_FailDraw( work ) ;
			return ;
		}

		if( ( ( ( system->jointMask >> rec->matchedPart ) & 1 ) == 0 ) &&
		    ( ( work->clipCodes[ rec->cullIndex ] & 0xc ) == 0 ) ){
			int	skip ;

			needClip = FALSE ;
			skip = FALSE ;

			if( ( work->clipCodes[ rec->cullIndex ] & 0x10 ) != 0 ){
				FMATRIX		combined ;
				u32		clip ;

				{
					GS_NATIVE_CLIP_FLAGS flags ;
					FVECTOR minimum = { corner->lx, corner->ly, corner->lz, corner->reserved1c } ;
					FVECTOR maximum = { corner->ux, corner->uy, corner->uz, corner->reserved2c } ;

					GS_NativeMulMatrix( &combined, &work->farClip,
						&work->billboardCameraBasis ) ;
					flags = GS_NativeClassifyAabbScaleBias( &combined,
						&minimum, &maximum,
						&work->clipScale, &work->clipPlane ) ;
					clip = GS_NativeMakeCullCode( flags ) ;
				}
				if( ( clip & 0xc ) != 0 ) skip = TRUE ;
				else needClip = ( clip & 0x10 ) != 0 ;
			}

			if( !skip ){

				work->billboardHeaderXform.row[ 0 ] = work->billboardCameraBasis.row[ 0 ] ;
				work->billboardHeaderXform.row[ 1 ] = work->billboardCameraBasis.row[ 1 ] ;
				work->billboardHeaderXform.row[ 2 ] = work->billboardCameraBasis.row[ 2 ] ;

				{
					FVECTOR transformed ;

					transformed = GS_NativeTransformPoint( &work->billboardCameraBasis,
						&corner->normalScale ) ;
					work->billboardHeaderXform.row[ 3 ] = transformed ;
				}

				if( ( rec->mdlFlags & 0x30 ) == 0 ){
					if( ( rec->mdlFlags & 1 ) == 0 ) FX_DrawBillboardQuad( work, rec, needClip ) ;
					else                              FX_DrawBillboardQuadAlt( work, rec, needClip ) ;
				}
			}
		}

		count-- ;
		corner++ ;
		rec++ ;
	}
}
