#include <string.h>
#include <float.h>

#include "mgs_type.h"
#include "libdg.h"
#include "../../game/camera.h"
#include "../libgv/libgv.h"
#include "native_clip.h"
#include "pc_memory.h"

static FVECTOR const GS_BoundsMinInit = { FLT_MAX, FLT_MAX, FLT_MAX, 1.0f } ;
static FVECTOR const GS_BoundsMaxInit = { -FLT_MAX, -FLT_MAX, -FLT_MAX, 1.0f } ;

#define BOUND_WORK_BASE			GS_SCRATCHPAD_BASE

#define BOUND_PIXEL_ASPECT		0x1.1ef9dcp+0f
#define BOUND_SCREEN_NORMALIZE		2000.0F

#define BOUND_CLIP_SIDE_MASK		0x03c0
#define BOUND_CLIP_PLANE_MASK		0x0c0f
#define BOUND_RESULT_SIDE		0x04
#define BOUND_RESULT_OUTSIDE		0x08
#define BOUND_RESULT_INSIDE		0x10
#define BOUND_RESULT_PARTIAL		0x02
#define BOUND_RESULT_ALL_PLANES		0x01
#define BOUND_RESULT_LAYER_HIDDEN	0x08
#define BOUND_BIT_STRING_SIZE		0x30

static inline __attribute__(( always_inline )) float DG_BoundRenderSafeDiv( float numerator, float denominator )
{
	return numerator / denominator ;
}

#define BOUND_TYPE_SINGLE		0
#define BOUND_TYPE_ARRAY		1
#define BOUND_TYPE_MATRIX_ARRAY		2
#define BOUND_TYPE_TERMINAL_FIRST	3
#define BOUND_TYPE_TERMINAL_LAST		5

#define PatchObjsPacketInit	VIF_BuildHeaderB
#define InitMatrixPacket	VIF_PatchChainTail
#define InitPatchPacket		VIF_InitHeaderTemplate
#define ChainObj		GS_DrawSkinnedObject

static GS_QWORD const BoundProgramUploadNop = {{
	GS_DMA_TAG( GS_DMA_ID_CNT, 0 ), 0, 0, 0
}} ;

static char	DG_BitStringBuffer[ BOUND_BIT_STRING_SIZE ] ;
static char	*DG_BitStringCursor ;

typedef struct _BOUND_PATCH_WORK {
	FMATRIX		eyePers ;
	FMATRIX		view ;
	FMATRIX		eye ;
	FMATRIX		world ;
	FMATRIX		screen ;
	FMATRIX		light[ 2 ] ;
	FVECTOR		scale ;
	FVECTOR		tmpVec ;
	GS_QWORD	dmaBuffer[ 64 ] ;
	GS_QWORD	matrixPacket[ 18 ] ;
	GS_QWORD	patchPacket[ 2 ][ 7 ] ;
	int		bufferSwitch ;
	int		lastType ;
	float		camScreen ;
	float		camScreenInv ;
	u_int		fogColor ;
	u_char		reserved7f4[ 0x0c ] ;
	DG_CacheFIFO	cache ;
} BOUND_PATCH_WORK ;

typedef struct _BOUND_FRAME_PACKET {
	GS_QWORD	vuProgram ;
	DG_DMATAG	stateTag ;
	GS_QWORD	reserved20[ 2 ] ;
	u_int		renderParam[ 4 ] ;
	GS_QWORD	reserved50 ;
	FVECTOR		viewport[ 2 ] ;
	GS_QWORD	reserved80 ;
	float		aspect[ 4 ] ;
	FMATRIX		boundMatrix ;
} BOUND_FRAME_PACKET ;

typedef union _BOUND_FLOAT_BITS {
	float	value ;
	u_int	bits ;
} BOUND_FLOAT_BITS ;

typedef char BOUND_patch_cache_check[
	__builtin_offsetof( BOUND_PATCH_WORK, cache ) == 0x800 ? 1 : -1 ] ;
typedef char BOUND_node_data_check[
	__builtin_offsetof( GS_BOUND, data ) == 0x18 + 5 * sizeof( void * ) ? 1 : -1 ] ;
typedef char BOUND_frame_packet_check[
	sizeof( BOUND_FRAME_PACKET ) == 0xe0 ? 1 : -1 ] ;

typedef char BOUND_PATCH_WORK_fits_check[
	sizeof( BOUND_PATCH_WORK ) <= GS_SCRATCHPAD_SIZE ? 1 : -1 ] ;

#define BOUND_PATCH_WORK_PTR	( ( BOUND_PATCH_WORK * )BOUND_WORK_BASE )

#define BOUND_MUL_MATRIX( _dst, _left, _right ) \
	GS_NativeMulMatrix( (_dst), (_left), (_right) )

#define BOUND_TEST_VOLUME( _matrix, _bound, _scale, _and, _or ) \
	do { \
		GS_NATIVE_CLIP_FLAGS _flags = GS_NativeClassifyAabb( \
			(_matrix), &(_bound)[ 0 ], &(_bound)[ 1 ], (_scale) ) ; \
		(_and) = _flags.andFlags ; \
		(_or) = _flags.orFlags ; \
	} while( 0 )

#define BOUND_CLASSIFY( _result, _and, _or ) \
	do { \
		( _result ) = 0 ; \
		if( ( _and ) & BOUND_CLIP_SIDE_MASK ){ \
			( _result ) = BOUND_RESULT_SIDE ; \
		} \
		if( ( _and ) & BOUND_CLIP_PLANE_MASK ){ \
			( _result ) |= BOUND_RESULT_OUTSIDE ; \
		} \
		if( ( _or ) & BOUND_CLIP_PLANE_MASK ){ \
			( _result ) |= BOUND_RESULT_INSIDE ; \
		} else if( ( _or ) & BOUND_CLIP_SIDE_MASK ){ \
			( _result ) |= BOUND_RESULT_PARTIAL ; \
		} else { \
			( _result ) |= BOUND_RESULT_PARTIAL | BOUND_RESULT_ALL_PLANES ; \
		} \
	} while( 0 )

void DG_PatchChanl( GS_RENDER_CONTEXT *ctx, int which )
{
	DG_PATCH		*patch ;
	GS_SCENE_BUCKET	*queue ;
	BOUND_PATCH_WORK	*scrpad ;
	DG_TEXTURE_LIST	*tex_list ;
	int		i, size, old_tex_code, invisible_flag ;
	int		last_semi_trans ;

	queue = &ctx->scene->lists[ GS_SCENE_LIST_PATCH ] ;
	if( queue->count == 0 ) return ;

	scrpad = BOUND_PATCH_WORK_PTR ;
	invisible_flag = DG_PATCH_INVISIBLE0 << ( ctx->layer & 31 ) ;
	last_semi_trans = 0 ;

	VIF_LoadVu0ClipProgram() ;
	scrpad->bufferSwitch = 0 ;
	scrpad->eyePers = ctx->clipTestMatrix ;
	scrpad->view = ctx->invMatrix ;
	memset( &scrpad->eye, 0, sizeof( scrpad->eye ) ) ;
	scrpad->eye.m[ 0 ][ 0 ] = 1.0F ;
	scrpad->eye.m[ 1 ][ 1 ] = 1.0F ;
	scrpad->eye.m[ 2 ][ 2 ] = 1.0F ;
	scrpad->eye.m[ 3 ][ 3 ] = 1.0F ;
	scrpad->eye.m[ 0 ][ 0 ] = -ctx->viewMatrix.m[ 0 ][ 0 ] ;
	scrpad->eye.m[ 0 ][ 1 ] = -ctx->viewMatrix.m[ 0 ][ 2 ] ;
	scrpad->eye.m[ 0 ][ 2 ] =  ctx->viewMatrix.m[ 0 ][ 1 ] ;
	scrpad->eye.m[ 1 ][ 0 ] = -ctx->viewMatrix.m[ 1 ][ 0 ] ;
	scrpad->eye.m[ 1 ][ 1 ] = -ctx->viewMatrix.m[ 1 ][ 2 ] ;
	scrpad->eye.m[ 1 ][ 2 ] =  ctx->viewMatrix.m[ 1 ][ 1 ] ;
	scrpad->eye.m[ 2 ][ 0 ] = -ctx->viewMatrix.m[ 2 ][ 0 ] ;
	scrpad->eye.m[ 2 ][ 1 ] = -ctx->viewMatrix.m[ 2 ][ 2 ] ;
	scrpad->eye.m[ 2 ][ 2 ] =  ctx->viewMatrix.m[ 2 ][ 1 ] ;
	BOUND_MUL_MATRIX( &scrpad->view, &scrpad->eye, &scrpad->view ) ;
	scrpad->scale.vx = ( float )( ctx->width / 2 ) ;
	scrpad->scale.vy = ( float )( ctx->height / 2 ) ;
	scrpad->scale.vz = DG_BoundRenderSafeDiv( 1.0F, ctx->nearProjMatrix.m[ 0 ][ 0 ] ) ;
	scrpad->camScreen = ctx->projectionScale ;
	scrpad->lastType = 0 ;
	scrpad->camScreenInv = DG_BoundRenderSafeDiv( 1.0F, ctx->projectionScale ) ;
	scrpad->fogColor = ctx->drawColor ;
	InitMatrixPacket( scrpad->matrixPacket ) ;
	InitPatchPacket( scrpad->patchPacket[ 0 ] ) ;
	InitPatchPacket( scrpad->patchPacket[ 1 ] ) ;

	DG_OpenDmaTask( DG_DMA_VIF1, NULL, 0 ) ;
	FlushCache( 0 ) ;
	DG_InitCacheFIFO( &scrpad->cache, DG_CurrentDmaAddr, DG_CurrentDmaEnd ) ;

	size = PatchObjsPacketInit( scrpad->dmaBuffer, ctx ) ;
	DG_SendCacheFIFO( &scrpad->cache, scrpad->dmaBuffer, size ) ;

	old_tex_code = -1 ;
	patch = ( DG_PATCH * )queue->head.next ;
	for( i = queue->count ; i > 0 ; i-- ){
		if( !( patch->flags & invisible_flag ) &&
		    ( patch->groupId & DG_CurrentGroupID ) != 0 &&
		    patch->node.priority >= 0 &&
		    patch->node.priority < DG_MaxTextures ){
			if( old_tex_code != patch->textureId ){
				old_tex_code = patch->textureId ;
				tex_list = DG_TextureList[ patch->node.priority ] ;
				tex_list->texture_dirty = 1 ;
				size = DG_WriteTextureChangePacks2(
					scrpad->dmaBuffer, tex_list, which ) ;
				DG_SendCacheFIFO( &scrpad->cache, scrpad->dmaBuffer, size ) ;
			}

			if( patch->flags & DG_PATCH_SEMITRANS ){
				if( last_semi_trans == 0 ){
					size = DG_WriteRasterMaskPacks( scrpad->dmaBuffer, 1 ) ;
					DG_SendCacheFIFO( &scrpad->cache, scrpad->dmaBuffer, size ) ;
				}
				last_semi_trans = 1 ;
			} else {
				if( last_semi_trans != 0 ){
					size = DG_WriteRasterMaskPacks( scrpad->dmaBuffer, 0 ) ;
					DG_SendCacheFIFO( &scrpad->cache, scrpad->dmaBuffer, size ) ;
				}
				last_semi_trans = 0 ;
			}
			ChainObj( patch ) ;
		}
		patch = ( DG_PATCH * )patch->node.next ;
	}

	if( last_semi_trans != 0 ){
		size = DG_WriteRasterMaskPacks( scrpad->dmaBuffer, 0 ) ;
		DG_SendCacheFIFO( &scrpad->cache, scrpad->dmaBuffer, size ) ;
	}

	size = DG_WriteMipmapSettingPacks( scrpad->dmaBuffer, NULL ) ;
	DG_SendCacheFIFO( &scrpad->cache, scrpad->dmaBuffer, size ) ;
	size = DG_WriteObjsPacketEnd( scrpad->dmaBuffer ) ;
	DG_SendCacheFIFO( &scrpad->cache, scrpad->dmaBuffer, size ) ;
	DG_CurrentDmaAddr = DG_EndCacheFIFO( &scrpad->cache ) ;
	DG_CloseDmaTask() ;
}

DG_PATCH *DG_MakePatch( int flag, int n_patch, int n_verts )
{
	DG_PATCH	*patch ;
	int		size ;

	flag |= DG_PATCH_INVISIBLE2 | DG_PATCH_INVISIBLE3 ;
	size = sizeof( DG_PATCH ) + sizeof( DG_PATCH_PARTS ) * n_patch +
		sizeof( DG_PATCH_VERT ) * n_verts * 2 ;
	if( ( patch = MEM_Alloc( size, 2, 16 ) ) == NULL ){
		return NULL ;
	}
	memset( patch, 0, size ) ;

	patch->flags = flag ;
	patch->nVerts = n_verts ;
	patch->nPatch = n_patch ;
	patch->textureId = 0 ;
	patch->lodZBias = ( float )( 1 << 12 ) ;
	patch->lodLevelBias = 12 ;
	patch->world.m[ 0 ][ 0 ] = 1.0F ;
	patch->world.m[ 1 ][ 1 ] = 1.0F ;
	patch->world.m[ 2 ][ 2 ] = 1.0F ;
	patch->world.m[ 3 ][ 3 ] = 1.0F ;
	patch->light = &DG_LightMatrix ;
	patch->envmapCorrect.m[ 0 ][ 0 ] = 1.0F ;
	patch->envmapCorrect.m[ 1 ][ 1 ] = 1.0F ;
	patch->envmapCorrect.m[ 2 ][ 2 ] = 1.0F ;
	patch->envmapCorrect.m[ 3 ][ 3 ] = 1.0F ;

	patch->verts[ 0 ] = ( DG_PATCH_VERT * )( patch + 1 ) ;
	patch->verts[ 1 ] = patch->verts[ 0 ] + n_verts ;
	patch->parts = ( DG_PATCH_PARTS * )( patch->verts[ 1 ] + n_verts ) ;
	return patch ;
}

void DG_FreePatch( DG_PATCH *patch )
{
	MEM_Free( patch ) ;
}

DG_PATCH *DG_MakePatchMesh( int flag, int n_verts_s, int n_verts_t )
{
	DG_PATCH	*patch ;
	DG_PATCH_PARTS	*parts ;
	int		n_patch, n_verts ;
	int		n_patch_s, n_patch_t ;
	int		i, j ;

	if( n_verts_s < 2 ) n_verts_s = 2 ;
	if( n_verts_t < 2 ) n_verts_t = 2 ;
	n_verts = n_verts_s * n_verts_t ;
	n_patch_s = n_verts_s - 1 ;
	n_patch_t = n_verts_t - 1 ;
	n_patch = n_patch_s * n_patch_t ;
	patch = DG_MakePatch( flag, n_patch, n_verts ) ;
	if( patch == NULL ) return NULL ;

	for( i = 0 ; i < n_patch_t ; i++ ){
		for( j = 0 ; j < n_patch_s ; j++ ){
			parts = &patch->parts[ n_patch_s * i + j ] ;

			parts->vertexIndex[ 0 ] = n_verts_s * i + j ;
			parts->vertexIndex[ 1 ] = n_verts_s * i + j + 1 ;
			parts->vertexIndex[ 2 ] = n_verts_s * ( i + 1 ) + j ;
			parts->vertexIndex[ 3 ] = n_verts_s * ( i + 1 ) + j + 1 ;

			if( j > 0 ){
				parts->partsIndex[ 0 ] = n_patch_s * i + j - 1 ;
			}else{
				parts->partsIndex[ 0 ] = -1 ;
			}
			if( j < n_patch_s - 1 ){
				parts->partsIndex[ 1 ] = n_patch_s * i + j + 1 ;
			}else{
				parts->partsIndex[ 1 ] = -1 ;
			}
			if( i > 0 ){
				parts->partsIndex[ 2 ] = n_patch_s * ( i - 1 ) + j ;
			}else{
				parts->partsIndex[ 2 ] = -1 ;
			}
			if( i < n_patch_t - 1 ){
				parts->partsIndex[ 3 ] = n_patch_s * ( i + 1 ) + j ;
			}else{
				parts->partsIndex[ 3 ] = -1 ;
			}
			parts->flags = 0 ;
		}
	}

	return patch ;
}

void DG_SetupPatchMeshBounding( DG_PATCH *patch )
{
	DG_PATCH_PARTS	*parts ;
	DG_PATCH_VERT	*verts ;
	int		i, j ;

	parts = patch->parts ;
	verts = patch->verts[ patch->bufferClock ] ;
	patch->max = GS_BoundsMaxInit ;
	patch->min = GS_BoundsMinInit ;
	for( i = patch->nPatch ; i > 0 ; parts++, i-- ){
		FVECTOR partMax, partMin, center ;
		partMax = GS_BoundsMaxInit ;
		partMin = GS_BoundsMinInit ;
		center.vx = center.vy = center.vz = center.vw = 0.0f ;
		for( j = 0 ; j < 4 ; j++ ){
			DG_PATCH_VERT	*v ;

			v = &verts[ parts->vertexIndex[ j ] ] ;
			partMax.vx = DG_MAX( partMax.vx, v->pos.vx ) ;
			partMax.vy = DG_MAX( partMax.vy, v->pos.vy ) ;
			partMax.vz = DG_MAX( partMax.vz, v->pos.vz ) ;
			partMin.vx = DG_MIN( partMin.vx, v->pos.vx ) ;
			partMin.vy = DG_MIN( partMin.vy, v->pos.vy ) ;
			partMin.vz = DG_MIN( partMin.vz, v->pos.vz ) ;
			center.vx += v->pos.vx ;
			center.vy += v->pos.vy ;
			center.vz += v->pos.vz ;
		}
		center.vx *= 0.25f ;
		center.vy *= 0.25f ;
		center.vz *= 0.25f ;
		parts->max.vx = partMax.vx - center.vx + partMax.vw ;
		parts->max.vy = partMax.vy - center.vy + partMax.vw ;
		parts->max.vz = partMax.vz - center.vz + partMax.vw ;
		parts->min.vx = partMin.vx - center.vx + partMin.vw ;
		parts->min.vy = partMin.vy - center.vy + partMin.vw ;
		parts->min.vz = partMin.vz - center.vz + partMin.vw ;
		patch->max.vx = DG_MAX( patch->max.vx, parts->max.vx ) ;
		patch->max.vy = DG_MAX( patch->max.vy, parts->max.vy ) ;
		patch->max.vz = DG_MAX( patch->max.vz, parts->max.vz ) ;
		patch->min.vx = DG_MIN( patch->min.vx, parts->min.vx ) ;
		patch->min.vy = DG_MIN( patch->min.vy, parts->min.vy ) ;
		patch->min.vz = DG_MIN( patch->min.vz, parts->min.vz ) ;
	}
}

void DG_ConfigPatchLOD( DG_PATCH *patch, int level )
{
	patch->lodZBias = ( float )( s32 )( 1u << ( level & 31 ) ) ;
	patch->lodLevelBias = level ;
}

void DG_QueuePatchObjs( DG_PATCH *patch, int frame )
{
	GS_SCENE_LISTS	*scene ;

	scene = CAM_FindById( frame ) ;
	if( scene == NULL ) return ;
	patch->node.frame = frame ;
	patch->node.priority = DG_IndexTextureObject( patch->textureId ) ;
	CAM_ListInsertSorted( &scene->lists[ GS_SCENE_LIST_PATCH ], &patch->node ) ;
}

void DG_DequeuePatchObjs( DG_PATCH *patch )
{
	GS_SCENE_LISTS	*scene ;

	scene = CAM_FindById( ( u_short )patch->node.frame ) ;
	if( scene == NULL ) return ;
	CAM_ListRemove( &scene->lists[ GS_SCENE_LIST_PATCH ], &patch->node ) ;
}

char *DG_FormatBitString( u_int value, int high_bit )
{
	u_int	mask ;

	DG_BitStringCursor = DG_BitStringBuffer ;
	while( high_bit >= 0 ){
		mask = 1u << ( high_bit & 31 ) ;
		*DG_BitStringCursor++ = ( value & mask ) ? '1' : '0' ;
		high_bit-- ;
	}
	*DG_BitStringCursor = '\0' ;
	return DG_BitStringBuffer ;
}

void VIF_LoadVu0ClipProgram( void )
{
	GS_MEMORY_BARRIER() ;
}

void GS_CullBoundsNode( GS_BOUND *node, FMATRIX const *clipMatrix,
	FVECTOR const *scale )
{
	FMATRIX			transformed ;
	GS_BOUND		*current ;
	GS_BOUND_SINGLE_DATA	*single ;
	GS_BOUND_ARRAY_DATA	*array ;
	GS_BOUND_MATRIX_ARRAY_DATA	*matrixArray ;
	u_int			andFlags, orFlags, result, total ;
	int			i ;

	current = node ;
	while( current ){
		if( current->type >= BOUND_TYPE_TERMINAL_FIRST &&
		    current->type <= BOUND_TYPE_TERMINAL_LAST ){
			return ;
		}

		switch( current->type ){
		case BOUND_TYPE_SINGLE:
			single = current->data.single ;
			if( single->root ){
				single->matrix = *single->root ;
			}
			BOUND_MUL_MATRIX( &transformed, clipMatrix, &single->matrix ) ;
			BOUND_TEST_VOLUME( &transformed, single->bound,
				scale, andFlags, orFlags ) ;
			BOUND_CLASSIFY( result, andFlags, orFlags ) ;
			current->result = result ;
			break ;

		case BOUND_TYPE_ARRAY:
			array = current->data.array ;
			if( array->root ){
				array->matrix = *array->root ;
			}
			BOUND_MUL_MATRIX( &transformed, clipMatrix, &array->matrix ) ;
			total = 0 ;
			for( i = 0 ; i < array->count ; i++ ){
				BOUND_TEST_VOLUME( &transformed, array->bound[ i ],
					scale, andFlags, orFlags ) ;
				BOUND_CLASSIFY( result, andFlags, orFlags ) ;
				array->result[ i ] = result ;
				total |= result ;
			}
			current->result = total ;
			break ;

		case BOUND_TYPE_MATRIX_ARRAY:
			matrixArray = current->data.matrixArray ;
			total = 0 ;
			for( i = 0 ; i < matrixArray->count ; i++ ){
				BOUND_MUL_MATRIX( &transformed,
					clipMatrix, &matrixArray->matrix[ i ] ) ;
				BOUND_TEST_VOLUME( &transformed,
					matrixArray->bound[ i ], scale,
					andFlags, orFlags ) ;
				BOUND_CLASSIFY( result, andFlags, orFlags ) ;
				matrixArray->result[ i ] = result ;
				total |= result ;
			}
			current->result = total ;
			break ;
		}

		if( current->child ){
			GS_CullBoundsNode( current->child, clipMatrix, scale ) ;
		}
		current = current->next ;
	}
}

void DG_ScreenChanl( GS_RENDER_CONTEXT *ctx, int which )
{
	FVECTOR			scale ;
	u_int			layerMask ;
	GS_SCENE_BUCKET		*queue ;
	GS_BOUND		*bound ;
	int			i ;

	( void )which ;
	queue = &ctx->scene->lists[ GS_SCENE_LIST_BOUND ] ;
	if( queue->count == 0 ) return ;

	VIF_LoadVu0ClipProgram() ;
	scale.vx = DG_BoundRenderSafeDiv( ctx->halfWidth, BOUND_SCREEN_NORMALIZE ) ;
	scale.vy = DG_BoundRenderSafeDiv( ctx->halfHeight, BOUND_SCREEN_NORMALIZE ) ;
	scale.vz = 1.0F ;
	scale.vw = 1.0F ;
	layerMask = 1u << ( ctx->layer & 31 ) ;

	bound = ( GS_BOUND * )queue->head.next ;
	for( i = queue->count ; i > 0 ; i-- ){
		if( ( bound->flags & layerMask ) == 0 ){
			GS_CullBoundsNode( bound, &ctx->clipTestMatrix, &scale ) ;
		} else {
			bound->result = BOUND_RESULT_LAYER_HIDDEN ;
		}
		bound = ( GS_BOUND * )bound->link.next ;
	}
}

float COL_TestBoundExtent( FMATRIX const *clipMatrix,
	FMATRIX const *local, FVECTOR const *bound )
{
	FMATRIX		matrix ;

	BOUND_MUL_MATRIX( &matrix, clipMatrix, local ) ;
	{
		float minimum ;
		int i ;
		minimum = FLOAT_MAX ;
		for( i = 0 ; i < 8 ; i++ ){
			FVECTOR point, transformed ;
			point.vx = ( i & 1 ) ? bound[ 1 ].vx : bound[ 0 ].vx ;
			point.vy = ( i & 2 ) ? bound[ 1 ].vy : bound[ 0 ].vy ;
			point.vz = ( i & 4 ) ? bound[ 1 ].vz : bound[ 0 ].vz ;
			point.vw = 1.0f ;
			transformed = GS_NativeTransformPoint( &matrix, &point ) ;
			minimum = DG_MIN( minimum, transformed.vw ) ;
		}
		return minimum ;
	}
}

int VIF_BuildFrameSetupPacket( GS_QWORD *out, GS_RENDER_CONTEXT *ctx )
{
	BOUND_FRAME_PACKET	*packet ;
	BOUND_FLOAT_BITS	far_clip ;

	packet = ( BOUND_FRAME_PACKET * )out ;
	packet->vuProgram = BoundProgramUploadNop ;
	packet->stateTag.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 12 ) ;
	packet->stateTag.vif[ 0 ] = SCE_VIF1_SET_STCYCL( 1, 1, 0 ) ;
	packet->stateTag.vif[ 1 ] = SCE_VIF1_SET_UNPACK( 0, 12, VIF_DATA128, 0 ) ;
	memcpy( packet->viewport, &ctx->halfWidth, sizeof( packet->viewport ) ) ;
	packet->aspect[ 0 ] = ctx->projectionScale ;
	packet->aspect[ 1 ] = DG_BoundRenderSafeDiv(
		ctx->projectionScale * BOUND_PIXEL_ASPECT * ( float )ctx->width,
		( float )ctx->height ) ;
	packet->renderParam[ 0 ] = ctx->renderParam[ 0 ] ;
	packet->renderParam[ 1 ] = ctx->renderParam[ 1 ] ;
	far_clip.value = ctx->farClipDistance ;
	packet->renderParam[ 2 ] = far_clip.bits ;
	packet->renderParam[ 3 ] = ctx->farClipFlag ;
	packet->boundMatrix = ctx->clipTestMatrix ;
	return 14 ;
}
