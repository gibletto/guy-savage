#include <string.h>

#include "mgs_type.h"
#include "draw_workspace.h"
#include <malloc.h>
#include <stdint.h>
#include "native_clip.h"
#include "native_display.h"
#include "native_dma_bridge.h"

int GS_InitDrawWorkspace( GS_DRAW_WORKSPACE *work, int matrixCount, int flagCount )
{
	memset( work, 0, sizeof( *work ) ) ;
	if( matrixCount < 0 || flagCount < 0 ||
		( size_t )matrixCount > SIZE_MAX / sizeof( FMATRIX ) ) return 0 ;
	if( flagCount < matrixCount ) flagCount = matrixCount ;
	if( matrixCount != 0 ){
		work->matrices = _aligned_malloc( ( size_t )matrixCount * sizeof( FMATRIX ), 16 ) ;
		if( work->matrices == NULL ) return 0 ;
	}
	if( flagCount != 0 ){
		work->flags = malloc( flagCount ) ;
		if( work->flags == NULL ){
			_aligned_free( work->matrices ) ;
			work->matrices = NULL ;
			return 0 ;
		}
		memset( work->flags, 0, flagCount ) ;
	}
	work->matrixCapacity = matrixCount ;
	work->flagCapacity = flagCount ;
	return 1 ;
}

void GS_FreeDrawWorkspace( GS_DRAW_WORKSPACE *work )
{
	_aligned_free( work->matrices ) ;
	free( work->flags ) ;
	memset( work, 0, sizeof( *work ) ) ;
}

void GS_InitPacketOutput( GS_PACKET_OUTPUT *output, GS_QWORD *current, GS_QWORD *end )
{
	output->current = current ;
	output->end = end ;
	output->failed = current == NULL || end == NULL || current > end ;
	if( output->failed ) GS_NativeRenderMarkDmaTaskConversionFailure() ;
}

int GS_WritePacketOutput( GS_PACKET_OUTPUT *output, void const *packet, int count )
{
	if( output->failed ) return 0 ;
	if( count < 0 || ( size_t )count > ( size_t )( output->end - output->current ) ||
		( count != 0 && packet == NULL ) ){
		output->failed = 1 ;
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return 0 ;
	}
	if( count != 0 ){
		memcpy( output->current, packet, ( size_t )count * sizeof( GS_QWORD ) ) ;
		output->current += count ;
	}
	return 1 ;
}

#define VERTEX_SCREEN_NORMALIZE		2000.0F
#define VERTEX_PIXEL_ASPECT		0x1.1ef9dcp+0f
#define VERTEX_FAR_CLIP			255.0F

#define VERTEX_BOUND_TYPE_ARRAY		1
#define VERTEX_BOUND_ACTIVE		0x00000013u
#define VERTEX_CULL_REJECT		0x0c
#define VERTEX_CULL_ACCEPT		0x10
#define VERTEX_CULL_DEFAULT		0x10

#define VERTEX_OBJECT_PACKET_QWC	14
#define VERTEX_FRAME_PACKET_QWC		20

static inline __attribute__(( always_inline )) float VertexSafeDiv( float numerator, float denominator )
{
	return numerator / denominator ;
}

static GS_QWORD const VertexProgramUploadNop = {{
	GS_DMA_TAG( GS_DMA_ID_CNT, 0 ), 0, 0, 0
}} ;

typedef union _VERTEX_QWORD {
	GS_QWORD	q ;
	u_int		w[ 4 ] ;
	u_long64	d[ 2 ] ;
	float		f[ 4 ] ;
} VERTEX_QWORD TYPE_ALIGN16 ;

typedef struct _VERTEX_OBJECT_PACKET {
	GS_QWORD	vuProgram ;
	DG_DMATAG	stateTag ;
	GS_QWORD	reserved20[ 2 ] ;
	VERTEX_QWORD	renderParam ;
	GS_QWORD	reserved50 ;
	FVECTOR		viewport[ 2 ] ;
	GS_QWORD	reserved80 ;
	VERTEX_QWORD	aspect ;
	FMATRIX		matrix ;
} VERTEX_OBJECT_PACKET ;

typedef struct _VERTEX_GIF_FORMATS {
	DG_GIFTAG	normal3 ;
	DG_GIFTAG	normal5 ;
	DG_GIFTAG	clipped5 ;
	u_int		unused ;
	u_int		registers[ 3 ] ;
} VERTEX_GIF_FORMATS ;

typedef struct _VERTEX_FRAME_PACKET {
	DG_DMATAG	waitTag ;
	DG_DMATAG	matrixTag ;
	FMATRIX		matrixA ;
	DG_DMATAG	formatTag ;
	VERTEX_GIF_FORMATS	formats ;
	DG_DMATAG	paramTag ;
	FMATRIX		matrixB ;
	FMATRIX		itemMatrix ;
} VERTEX_FRAME_PACKET ;

typedef char VERTEX_OBJECT_PACKET_size_check[
	sizeof( VERTEX_OBJECT_PACKET ) == VERTEX_OBJECT_PACKET_QWC * sizeof( GS_QWORD ) ? 1 : -1 ] ;
typedef char VERTEX_FRAME_PACKET_size_check[
	sizeof( VERTEX_FRAME_PACKET ) == VERTEX_FRAME_PACKET_QWC * sizeof( GS_QWORD ) ? 1 : -1 ] ;
static u_int GS_ModelVu1Function[ 15 ] = {
	0x030d, 0x0354, 0x0388, 0x0354, 0x03ed, 0x0354, 0x0420,
	0x030d, 0x0354, 0x0388, 0x0354, 0x03ed, 0x0354, 0x0420,
	0x27bdffe0
} ;

static u_int VertexClassifyBound( FMATRIX const *matrix,
	FVECTOR const bound[ 2 ], FVECTOR const *scale, FVECTOR const *offset )
{
	return GS_NativeMakeCullCode( GS_NativeClassifyAabbScaleBias(
		matrix, &bound[ 0 ], &bound[ 1 ], scale, offset ) ) ;
}

static void VertexFillCullFlags( GS_DRAW_WORKSPACE *work )
{
	int	i ;

	for( i = 0 ; i < work->flagCapacity ; i++ ){
		work->flags[ i ] = VERTEX_CULL_DEFAULT ;
	}
}

static u_int GS_XformVertexBatch( GS_DRAW_WORKSPACE *work, AN_MODEL const *model,
	FMATRIX const *clipMatrix, FVECTOR const *viewport )
{
	AN_SKELETON	*skeleton ;
	FMATRIX		*matrix ;
	FVECTOR		scale ;
	u_int		result ;
	int		i ;

	scale.vx = VertexSafeDiv( viewport->vx, VERTEX_SCREEN_NORMALIZE ) ;
	scale.vy = VertexSafeDiv( viewport->vy, VERTEX_SCREEN_NORMALIZE ) ;

	scale.vz = 1.0F ;
	scale.vw = 1.0F ;

	result = 0 ;
	skeleton = model->skeleton ;
	matrix = work->matrices ;
	for( i = 0 ; i < model->matrixCount ; i++, matrix++, skeleton++ ){
		FMATRIX clipOutput ;
		int lane ;
		GS_NATIVE_CLIP_FLAGS flags ;
		u_int cull ;

		for( lane = 0 ; lane < 4 ; lane++ ){
			matrix->m[ 3 ][ lane ] -=
				matrix->m[ 0 ][ lane ] * skeleton->boundOffset.vx +
				matrix->m[ 1 ][ lane ] * skeleton->boundOffset.vy +
				matrix->m[ 2 ][ lane ] * skeleton->boundOffset.vz ;
		}
		GS_NativeMulMatrix( &clipOutput, clipMatrix, matrix ) ;
		flags = GS_NativeClassifyAabb( &clipOutput, &skeleton->boundMin,
			&skeleton->boundMax, &scale ) ;
		cull = GS_NativeMakeCullCode( flags ) ;
		work->flags[ i ] = ( u_char )cull ;
		if( ( cull & VERTEX_CULL_REJECT ) == 0 ) result = 1 ;
	}
	return result ;
}

u_int GS_PrepVertexBatch( GS_DRAW_WORKSPACE *work, AN_MODEL const *model,
	FMATRIX const *clipMatrix, FVECTOR const *viewport )
{
	int		i ;

	if( model->matrixCount < 0 || model->matrixCount > work->matrixCapacity ||
		model->matrixCount > work->flagCapacity ) return 0 ;
	if( model->matrixCount != 0 && ( model->worldMats == NULL ||
		model->skeleton == NULL || work->matrices == NULL || work->flags == NULL ) ) return 0 ;
	for( i = 0 ; i < model->matrixCount ; i++ ){
		work->matrices[ i ] = model->worldMats[ i ] ;
	}
	return GS_XformVertexBatch( work, model, clipMatrix, viewport ) ;
}

u_int GS_UpdateCullFlags( GS_DRAW_WORKSPACE *work, AN_MODEL const *model,
	FMATRIX const *clipMatrix, FVECTOR const *scale, FVECTOR const *offset, int mode )
{
	GS_BOUND const	*node ;
	GS_BOUND_ARRAY_DATA	array ;
	FMATRIX		matrix ;
	u_int		flag ;
	int		i ;

	node = model->boundTree ;
	if( node != NULL && node->type == VERTEX_BOUND_TYPE_ARRAY ){
		if( node->data.array == NULL || node->data.array->count < 0 ||
			node->data.array->count > work->flagCapacity ) return 0 ;
		if( node->data.array->count != 0 && ( work->flags == NULL ||
			node->data.array->result == NULL ||
			( mode != 2 && node->data.array->bound == NULL ) ) ) return 0 ;
	}

	switch( mode ){
	case 0:
		if( node == NULL ){
			VertexFillCullFlags( work ) ;
			return 1 ;
		}
		if( ( node->result & VERTEX_BOUND_ACTIVE ) == 0 ) return 0 ;
		if( node->type != VERTEX_BOUND_TYPE_ARRAY ){
			VertexFillCullFlags( work ) ;
			return 1 ;
		}

		array = *node->data.array ;
		GS_NativeMulMatrix( &matrix, clipMatrix, &model->local ) ;
		for( i = 0 ; i < array.count ; i++ ){
			flag = ( u_char )array.result[ i ] ;
			work->flags[ i ] = flag ;
			if( ( flag & VERTEX_CULL_REJECT ) == 0 &&
				( flag & VERTEX_CULL_ACCEPT ) == 0 ){
				work->flags[ i ] = VertexClassifyBound( &matrix, array.bound[ i ], scale, offset ) ;
			}
		}
		return 1 ;

	case 1:
		if( node == NULL || node->type != VERTEX_BOUND_TYPE_ARRAY ){
			VertexFillCullFlags( work ) ;
			return 1 ;
		}

		array = *node->data.array ;
		GS_NativeMulMatrix( &matrix, clipMatrix, &model->local ) ;
		for( i = 0 ; i < array.count ; i++ ){
			work->flags[ i ] = VertexClassifyBound( &matrix, array.bound[ i ], scale, offset ) ;
		}
		return 1 ;

	case 2:
		if( node == NULL ){
			VertexFillCullFlags( work ) ;
			return 1 ;
		}

		if( ( node->result & VERTEX_BOUND_ACTIVE ) == 0 ){
			return 1 ;
		}
		if( node->type != VERTEX_BOUND_TYPE_ARRAY ){
			VertexFillCullFlags( work ) ;
			return 1 ;
		}

		array = *node->data.array ;
		for( i = 0 ; i < array.count ; i++ ){
			work->flags[ i ] = ( u_char )array.result[ i ] ;
		}
		return 1 ;

	default:
		return 1 ;
	}
}

u_int GS_BuildObjectTemplate( GS_QWORD *out,
	GS_RENDER_CONTEXT const *ctx )
{
	VERTEX_OBJECT_PACKET	*packet ;

	packet = ( VERTEX_OBJECT_PACKET * )out ;
	packet->vuProgram = VertexProgramUploadNop ;
	packet->stateTag.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 12 ) ;
	packet->stateTag.vif[ 0 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	packet->stateTag.vif[ 1 ] = SCE_VIF1_SET_UNPACK(
		0, 12, GS_VIF_UNPACK_V4_32, 0 ) ;

	packet->renderParam.w[ 0 ] = ctx->renderParam[ 0 ] ;
	packet->renderParam.w[ 1 ] = ctx->renderParam[ 1 ] ;
	packet->renderParam.f[ 2 ] = VERTEX_FAR_CLIP ;
	memcpy( packet->viewport, &ctx->halfWidth, sizeof( packet->viewport ) ) ;
	packet->aspect.f[ 0 ] = ctx->projectionScale ;
	packet->aspect.f[ 0 ] *= GS_NativeDisplayScaleX() ;
	packet->aspect.f[ 1 ] = VertexSafeDiv(
		ctx->projectionScale * VERTEX_PIXEL_ASPECT * ( float )ctx->width,
		( float )ctx->height ) ;
	packet->matrix = ctx->clipTestMatrix ;
	return VERTEX_OBJECT_PACKET_QWC ;
}

u_int GS_InitFormatTable( GS_QWORD *out, short program[ 8 ], int mode )
{
	u_int		*source ;
	int		i ;

	if( mode != 0 && mode != 1 ) return 1 ;
	*out = VertexProgramUploadNop ;
	source = &GS_ModelVu1Function[ mode * 7 ] ;
	for( i = 0 ; i < 8 ; i++ ){
		program[ i ] = ( short )source[ i ] ;
	}
	return 1 ;
}

u_int GS_InitFrameEnvelope( GS_QWORD *out, FMATRIX const *clipMatrix,
	FMATRIX const *inverse, GS_MODEL_BATCH_ITEM const *item )
{
	VERTEX_FRAME_PACKET	*packet ;
	u_long64	prim ;

	packet = ( VERTEX_FRAME_PACKET * )out ;
	packet->waitTag.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
	packet->waitTag.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	packet->waitTag.vif[ 1 ] = SCE_VIF1_SET_FLUSHE( 0 ) ;

	packet->matrixTag.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
	packet->matrixTag.vif[ 0 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	packet->matrixTag.vif[ 1 ] = SCE_VIF1_SET_UNPACK(
		0x0008, 4, GS_VIF_UNPACK_V4_32, 0 ) ;
	packet->matrixA = *clipMatrix ;

	packet->formatTag.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 4 ) ;
	packet->formatTag.vif[ 0 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	packet->formatTag.vif[ 1 ] = SCE_VIF1_SET_UNPACK(
		0x0040, 4, GS_VIF_UNPACK_V4_32, 0 ) ;
	prim = SCE_GS_SET_PRIM( GS_PRIM_TRISTRIP, 1, 1, 0, 1, 0, 0, 0, 0 ) ;
	packet->formats.normal3.tag = SCE_GIF_SET_TAG(
		0, 1, 1, prim, SCE_GIF_PACKED, 3 ) ;
	packet->formats.normal3.regs = GS_GIF_REGS_3(
		GS_GIF_REG_ST, GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;
	packet->formats.normal5.tag = SCE_GIF_SET_TAG(
		0, 1, 1, prim, SCE_GIF_PACKED, 5 ) ;
	packet->formats.normal5.regs = GS_GIF_REGS_5(
		GS_GIF_REG_ST, GS_GIF_REG_NOP, GS_GIF_REG_NOP,
		GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;
	prim = SCE_GS_SET_PRIM( GS_PRIM_TRIFAN, 1, 1, 0, 1, 0, 0, 0, 0 ) ;
	packet->formats.clipped5.tag = SCE_GIF_SET_TAG(
		0, 1, 1, prim, SCE_GIF_PACKED, 5 ) ;
	packet->formats.clipped5.regs = packet->formats.normal5.regs ;
	packet->formats.unused = 0 ;
	packet->formats.registers[ 0 ] = GS_GIF_REGS_5(
		GS_GIF_REG_ST, GS_GIF_REG_NOP, GS_GIF_REG_NOP,
		GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;
	packet->formats.registers[ 1 ] = GS_GIF_REGS_5(
		GS_GIF_REG_NOP, GS_GIF_REG_ST, GS_GIF_REG_NOP,
		GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;
	packet->formats.registers[ 2 ] = GS_GIF_REGS_5(
		GS_GIF_REG_NOP, GS_GIF_REG_NOP, GS_GIF_REG_ST,
		GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 ) ;

	packet->paramTag.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 8 ) ;
	packet->paramTag.vif[ 0 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	packet->paramTag.vif[ 1 ] = SCE_VIF1_SET_UNPACK(
		0x0018, 8, GS_VIF_UNPACK_V4_32, 0 ) ;

	packet->matrixB = *inverse ;
	packet->itemMatrix = item->matrix ;

	return VERTEX_FRAME_PACKET_QWC ;
}
