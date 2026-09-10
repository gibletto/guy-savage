#include <string.h>

#include "mgs_type.h"
#include "libdg.h"
#include "native_clip.h"
#include "native_dma_bridge.h"

#define PRIM2_SCRATCHPAD		(( PRIM2_SCRATCH * )GS_SCRATCHPAD_BASE)
#define PRIM2_CACHE_QWC		0x1b7

#define DG_PRIM2_LINE		1
#define DG_PRIM2_POLY		2
#define DG_PRIM2_CULLPOLY	3
#define DG_PRIM2_SPRT		4
#define DG_PRIM2_RSPRT		5

#define DG_PRIM2_ON_CAMERA	0x00800000u
#define DG_PRIM2_SORT_SINGLE	0x08000000u
#define DG_PRIM2_SORT_POINT	0x10000000u
#define DG_PRIM2_SORT_MODE	( DG_PRIM2_SORT_SINGLE | DG_PRIM2_SORT_POINT )
#define DG_PRIM2_BOUND_SKIP	0x0000000cu

#define PRIM2_VU_DRAW_PARAM	0x8000
#define PRIM2_VU_TEXTURE_PARAM	0x80c8
#define PRIM2_VU_POSITION	0x80d8
#define PRIM2_VU_ATTRIBUTE	0x80d9

#define PRIM2_VIF_STCYCL( _wl, _cl ) \
	SCE_VIF1_SET_STCYCL( (_wl), (_cl), 0 )
#define PRIM2_VIF_UNPACK( _addr, _num, _fmt ) \
	SCE_VIF1_SET_UNPACK( (_addr), (_num), (_fmt), 0 )

typedef union _PRIM2_QWORD {
	GS_QWORD q ;
	u_int w[ 4 ] ;
	u_long64 d[ 2 ] ;
} PRIM2_QWORD TYPE_ALIGN16 ;

typedef struct __attribute__(( may_alias )) _PRIM2_OT_QWORD {
	GS_MESH_ROW	*entry[ 4 ] ;
} PRIM2_OT_QWORD TYPE_ALIGN16 ;

typedef char PRIM2_OT_QWORD_size_check[
	sizeof( PRIM2_OT_QWORD ) == 4 * sizeof( void * ) ? 1 : -1 ] ;

typedef struct _PRIM2_CACHE {
	int		clock ;
	int		count ;
	int		max_count ;
	GS_QWORD	*current ;
	GS_QWORD	*mem_addr ;
	GS_QWORD	*end_addr ;
	int		reserved18[ 2 ] ;
} PRIM2_CACHE ;

typedef struct _PRIM2_SCRATCH {
	FMATRIX		eye_pers ;
	FMATRIX		pers ;
	FMATRIX		world ;
	FMATRIX		screen ;
	u_char		reserved100[ 0x80 ] ;
	FVECTOR		scale ;
	FVECTOR		tmp_vec ;
	GS_MESH_ROW	*ot3[ 64 ] ;
	GS_MESH_ROW	*ot2[ 64 ] ;
	GS_MESH_ROW	*ot1[ 64 ] ;
	PRIM2_QWORD	fog_off[ 3 ] ;
	PRIM2_QWORD	fog_on[ 3 ] ;
	GS_QWORD	packet_work[ 64 ] ;
	PRIM2_CACHE	cache ;
	GS_QWORD	cache_buffer[ PRIM2_CACHE_QWC * 2 ] ;
} PRIM2_SCRATCH ;

typedef char PRIM2_SCRATCH_ot_check[
	__builtin_offsetof( PRIM2_SCRATCH, ot3 ) == 0x1a0 ? 1 : -1 ] ;
typedef char PRIM2_SCRATCH_cache_check[
	__builtin_offsetof( PRIM2_SCRATCH, cache ) == 0x600 + 192 * sizeof( void * ) ? 1 : -1 ] ;
typedef char PRIM2_SCRATCH_size_check[
	sizeof( PRIM2_SCRATCH ) == 0x3cf0 + 196 * sizeof( void * ) ? 1 : -1 ] ;
typedef char PRIM2_SCRATCH_fits_check[
	sizeof( PRIM2_SCRATCH ) <= GS_SCRATCHPAD_SIZE ? 1 : -1 ] ;

int Vu1DrawPrim2_Func[ 10 ] = {
	0x2e2, 0x357, 0x3c3, 0x44d, 0x4ce,
	0x50d, 0x556, 0x6dc, 0x73b, 0x7a9
} ;

DECL_ALIGN16 GS_MESH_ROW	*DG_Prim2OT[ 64 ] ALIGN16 ;

static FMATRIX Prim2NativeMatrix ;
static const FMATRIX Prim2NativeIdentity = {{
	{ 1.0f, 0.0f, 0.0f, 0.0f },
	{ 0.0f, 1.0f, 0.0f, 0.0f },
	{ 0.0f, 0.0f, 1.0f, 0.0f },
	{ 0.0f, 0.0f, 0.0f, 1.0f }
}} ;

static void Prim2QueueNativePacket( GS_MESH_PART *prim,
	GS_MESH_ROW *packet, GS_MESH_PARAM *param, int which )
{
	GS_NATIVE_PRIM_LOCAL_PARAM local ;
	GS_NATIVE_PRIM_RENDER_PACKET render ;
	DG_TEXTURE_LIST *textureList ;
	DG_TEX *texture ;
	int textureIndex, ownerIndex ;
	int vertexCount, attributeStride ;

	if( prim == NULL || packet == NULL || param == NULL ||
		packet->vertexStream == NULL || packet->attributeStream == NULL ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	vertexCount = ( u_short )packet->vertexCount ;
	if( vertexCount <= 0 ){
		GS_NativeRenderMarkDmaTaskConversionFailure() ;
		return ;
	}
	attributeStride = packet->format < DG_PRIM2_SPRT ? 16 : 32 ;
	memset( &local, 0, sizeof( local ) ) ;

	memcpy( local.screen, &prim->screen, sizeof( local.screen ) ) ;
	memset( &render, 0, sizeof( render ) ) ;
	render.owner = prim ;
	render.owner_packet_count = ( u_short )prim->rows ;
	if( prim->row[ which ] != NULL ){
		for( ownerIndex = 0 ; ownerIndex < prim->rows ; ownerIndex++ ){
			if( &prim->row[ which ][ ownerIndex ] == packet ){
				render.owner_packet_index = ( u_short )ownerIndex ;
				break ;
			}
		}
	}
	render.prim_flags = prim->flags ;
	render.packet_flags = packet->flags ;
	render.texture_id = prim->textureId ;
	if( prim->textureId != 0 ){
		textureList = DG_GetTextureList( prim->textureId ) ;
		if( textureList != NULL && textureList->header != NULL ){
			texture = textureList->textures ;
			for( textureIndex = textureList->header->n_textures ;
			     textureIndex > 0 ; textureIndex--, texture++ ){
				if( texture->tex_trans.tex0.data ==
				    prim->texture.tex0.data &&
				    texture->tex_trans.vec1.vx == prim->texture.vec1.vx &&
				    texture->tex_trans.vec1.vy == prim->texture.vec1.vy &&
				    texture->tex_trans.vec2.vx == prim->texture.vec2.vx &&
				    texture->tex_trans.vec2.vy == prim->texture.vec2.vy ){
					render.texture_handle = texture->texture_handle ;
					break ;
				}
			}
		}
	}
	render.position_data_size = vertexCount * sizeof( FVECTOR ) ;
	render.attribute_data_size = vertexCount * attributeStride ;
	render.type = ( u_short )packet->format ;
	render.vertex_count = ( u_short )vertexCount ;
	render.stream_count = ( u_short )packet->streamCount ;
	render.pass = ( u_short )which ;
	memcpy( render.giftag_normal, &param->giftagNormal,
		sizeof( render.giftag_normal ) ) ;
	memcpy( render.giftag_clip, &param->giftagClip,
		sizeof( render.giftag_clip ) ) ;
	memcpy( render.texture_state, &prim->texture,
		sizeof( render.texture_state ) ) ;
	GS_NativeRenderQueuePrimLocal( &local ) ;
	GS_NativeRenderQueuePrimRender( &render, packet->vertexStream,
		packet->attributeStream ) ;
}

#define PRIM2_WAIT_FROM_SPR()	GS_MEMORY_BARRIER()

#define PRIM2_CACHE_FLUSH( _cache ) \
	do { \
		GS_QWORD *_prim2_source ; \
		PRIM2_WAIT_FROM_SPR() ; \
		_prim2_source = PRIM2_SCRATCHPAD->cache_buffer ; \
		if( (_cache)->clock != 0 ){ \
			_prim2_source += (_cache)->max_count ; \
		} \
		memcpy( (_cache)->mem_addr, _prim2_source, \
			(_cache)->count * sizeof( GS_QWORD ) ) ; \
		(_cache)->mem_addr += (_cache)->count ; \
		(_cache)->clock = 1 - (_cache)->clock ; \
		(_cache)->count = 0 ; \
		(_cache)->current = PRIM2_SCRATCHPAD->cache_buffer ; \
		if( (_cache)->clock != 0 ){ \
			(_cache)->current += (_cache)->max_count ; \
		} \
	} while( 0 )

#define PRIM2_CACHE_HAS_ROOM( _cache ) \
	( ( size_t )(_cache)->mem_addr + ( size_t )(_cache)->count <= \
	  ( size_t )(_cache)->end_addr )

#define PRIM2_CACHE_INIT( _cache ) \
	do { \
		(_cache)->clock = 0 ; \
		(_cache)->count = 0 ; \
		(_cache)->max_count = PRIM2_CACHE_QWC ; \
		(_cache)->current = PRIM2_SCRATCHPAD->cache_buffer ; \
		(_cache)->mem_addr = DG_CurrentDmaAddr ; \
		(_cache)->end_addr = DG_CurrentDmaEnd ; \
	} while( 0 )

#define PRIM2_CACHE_SEND( _cache, _source, _size ) \
	do { \
		GS_QWORD const *_prim2_src ; \
		GS_QWORD *_prim2_dst ; \
		int _prim2_i ; \
		int _prim2_size ; \
		_prim2_size = (_size) ; \
		if( PRIM2_CACHE_HAS_ROOM( (_cache) ) ){ \
			if( (_cache)->count + _prim2_size > (_cache)->max_count ){ \
				PRIM2_CACHE_FLUSH( (_cache) ) ; \
			} \
			_prim2_src = ( GS_QWORD const * )(_source) ; \
			_prim2_dst = (_cache)->current ; \
			for( _prim2_i = _prim2_size ; _prim2_i > 4 ; _prim2_i -= 4 ){ \
				_prim2_dst[ 0 ] = _prim2_src[ 0 ] ; \
				_prim2_dst[ 1 ] = _prim2_src[ 1 ] ; \
				_prim2_dst[ 2 ] = _prim2_src[ 2 ] ; \
				_prim2_dst[ 3 ] = _prim2_src[ 3 ] ; \
				_prim2_dst += 4 ; \
				_prim2_src += 4 ; \
			} \
			for( ; _prim2_i > 0 ; _prim2_i-- ){ \
				*_prim2_dst++ = *_prim2_src++ ; \
			} \
			(_cache)->current += _prim2_size ; \
			(_cache)->count += _prim2_size ; \
		} \
	} while( 0 )

#define PRIM2_CACHE_END( _cache ) \
	do { \
		if( (_cache)->count > 0 ){ \
			GS_MEMORY_BARRIER() ; \
			PRIM2_CACHE_FLUSH( (_cache) ) ; \
		} \
		GS_MEMORY_BARRIER() ; \
		PRIM2_WAIT_FROM_SPR() ; \
	} while( 0 )

#define PRIM2_MUL_MATRIX( _dst, _left, _right ) \
	GS_NativeMulMatrix( (_dst), (_left), (_right) )

#define PRIM2_SET_MATRIX( _matrix ) \
	do { Prim2NativeMatrix = *(_matrix) ; } while( 0 )

static void MakeSortListPrim( GS_MESH_ROW *packet, int raise )
{
	PRIM2_SCRATCH	*work = PRIM2_SCRATCHPAD ;
	u_int		z ;
	GS_MESH_ROW	**ot ;

	z = ( ( u_int )( packet->sortZ + 0x7fffff - raise ) >> 6 ) ;
	packet->sortZ = z ;
	z &= 63 ;
	ot = work->ot1 + z ;
	packet->sortNext = *ot ;
	*ot = packet ;
}

static void SortListPrims( void )
{
	PRIM2_SCRATCH	*work = PRIM2_SCRATCHPAD ;
	int		i ;
	u_int		z ;
	GS_MESH_ROW	*packet ;
	GS_MESH_ROW	**ot2, **ot3, *next_addr ;
	PRIM2_OT_QWORD	*dst, *src ;

	for( i = 63 ; i >= 0 ; i-- ){
		next_addr = work->ot1[ i ] ;
		while( next_addr != NULL ){
			packet = next_addr ;
			next_addr = packet->sortNext ;
			z = packet->sortZ ;
			z = ( z >> 6 ) & 63 ;
			ot2 = work->ot2 + z ;
			packet->sortNext = *ot2 ;
			*ot2 = packet ;
		}
	}

	for( i = 0 ; i < 64 ; i++ ){
		next_addr = work->ot2[ i ] ;
		while( next_addr != NULL ){
			packet = next_addr ;
			next_addr = packet->sortNext ;
			z = packet->sortZ ;
			z = ( z >> 12 ) & 63 ;
			ot3 = work->ot3 + z ;
			packet->sortNext = *ot3 ;
			*ot3 = packet ;
		}
	}

	src = ( PRIM2_OT_QWORD * )work->ot3 ;
	dst = ( PRIM2_OT_QWORD * )DG_Prim2OT ;
	for( i = 64 / 4 ; i > 0 ; i-- ){
		*dst++ = *src++ ;
	}
}

int DG_WritePrimPacks( GS_MESH_ROW *packet, void *addr, int which,
		       GS_QWORD const *extra, int extra_count )
{
	GS_DMATAG	*tag ;
	GS_MESH_PART	*prim ;
	GS_MESH_PARAM	*param ;
	PRIM2_QWORD	*data ;
	int		prog_no ;
	int		i ;

	tag = ( GS_DMATAG * )addr ;
	prim = packet->part ;
	prog_no = 0 ;

	switch( packet->format ){
	case DG_PRIM2_LINE:
		prog_no = 6 ;
		break ;
	case DG_PRIM2_POLY:
		prog_no = 4 ;
		break ;
	case DG_PRIM2_CULLPOLY:
		prog_no = 5 ;
		break ;
	case DG_PRIM2_SPRT:
		prog_no = 7 ;
		break ;
	case DG_PRIM2_RSPRT:
		prog_no = 8 ;
		break ;
	}

	if( packet->format < DG_PRIM2_SPRT ){

		tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, packet->vertexCount ) ;
		tag->addr = GS_NativeDmaAddress( packet->vertexStream ) ;
		tag->vif[ 0 ] = PRIM2_VIF_STCYCL( 1, 3 ) ;
		tag->vif[ 1 ] = PRIM2_VIF_UNPACK( PRIM2_VU_POSITION, packet->vertexCount,
			VIF_DATA128 ) ;
		tag++ ;

		tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, packet->vertexCount ) ;
		tag->addr = GS_NativeDmaAddress( packet->attributeStream ) ;
		tag->vif[ 0 ] = PRIM2_VIF_STCYCL( 2, 3 ) ;
		tag->vif[ 1 ] = PRIM2_VIF_UNPACK( PRIM2_VU_ATTRIBUTE,
			packet->vertexCount * 2, GS_VIF_UNPACK_V4_16 ) ;
		tag++ ;
	}else if( packet->format == DG_PRIM2_SPRT ){

		tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, packet->vertexCount ) ;
		tag->addr = GS_NativeDmaAddress( packet->vertexStream ) ;
		tag->vif[ 0 ] = PRIM2_VIF_STCYCL( 1, 6 ) ;
		tag->vif[ 1 ] = PRIM2_VIF_UNPACK( PRIM2_VU_POSITION, packet->vertexCount,
			VIF_DATA128 ) ;
		tag++ ;

		tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, packet->vertexCount * 2 ) ;
		tag->addr = GS_NativeDmaAddress( packet->attributeStream ) ;
		tag->vif[ 0 ] = PRIM2_VIF_STCYCL( 2, 3 ) ;
		tag->vif[ 1 ] = PRIM2_VIF_UNPACK( PRIM2_VU_ATTRIBUTE,
			packet->vertexCount * 4, GS_VIF_UNPACK_V4_16 ) ;
		tag++ ;
	}else{

		tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, packet->vertexCount ) ;
		tag->addr = GS_NativeDmaAddress( packet->vertexStream ) ;
		tag->vif[ 0 ] = PRIM2_VIF_STCYCL( 1, 12 ) ;
		tag->vif[ 1 ] = PRIM2_VIF_UNPACK( PRIM2_VU_POSITION, packet->vertexCount,
			VIF_DATA128 ) ;
		tag++ ;

		tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, packet->vertexCount * 2 ) ;
		tag->addr = GS_NativeDmaAddress( packet->attributeStream ) ;
		tag->vif[ 0 ] = PRIM2_VIF_STCYCL( 4, 12 ) ;
		tag->vif[ 1 ] = PRIM2_VIF_UNPACK( PRIM2_VU_ATTRIBUTE,
			packet->vertexCount * 4, GS_VIF_UNPACK_V4_16 ) ;
		tag++ ;
	}

	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, 8 ) ;
	tag->addr = GS_NativeDmaAddress( &prim->texture ) ;
	tag->vif[ 0 ] = PRIM2_VIF_STCYCL( 1, 1 ) ;
	tag->vif[ 1 ] = PRIM2_VIF_UNPACK( PRIM2_VU_TEXTURE_PARAM, 8,
		VIF_DATA128 ) ;
	tag++ ;

	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 7 ) ;
	tag->vif[ 0 ] = PRIM2_VIF_STCYCL( 1, 1 ) ;
	tag->vif[ 1 ] = PRIM2_VIF_UNPACK( PRIM2_VU_DRAW_PARAM, 7,
		VIF_DATA128 ) ;
	tag++ ;

	param = &prim->primParam[ which ] ;
	Prim2QueueNativePacket( prim, packet, param, which ) ;
	data = ( PRIM2_QWORD * )tag ;
	data[ 0 ].w[ 0 ] = packet->vertexCount ;
	data[ 0 ].w[ 1 ] = 0 ;
	memcpy( &data[ 1 ], &param->giftagNormal, sizeof( param->giftagNormal ) ) ;
	data[ 1 ].d[ 0 ] |= ( short )packet->streamCount ;
	memcpy( &data[ 2 ], &param->giftagClip, sizeof( param->giftagClip ) ) ;
	*( FMATRIX * )&data[ 3 ] = param->screen ;
	data += 7 ;

	for( i = extra_count ; i > 0 ; i-- ){
		data->q = *extra++ ;
		data++ ;
	}

	tag = ( GS_DMATAG * )data ;
	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 0 ) ;
	tag->vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	tag->vif[ 1 ] = GS_VIF_CODE( Vu1DrawPrim2_Func[ prog_no ], 0,
		GS_VIF_CMD_MSCAL, 0 ) ;
	tag++ ;

	return ( int )( ( GS_QWORD * )tag - ( GS_QWORD * )addr ) ;
}

static void CalcSortZ( GS_MESH_ROW *packet )
{
	PRIM2_SCRATCH	*work = PRIM2_SCRATCHPAD ;
	FVECTOR		*src ;
	float		d ;
	int		count ;

	d = 1.0F / ( float )packet->vertexCount ;
	src = packet->vertexStream ;
	count = ( u_short )packet->vertexCount ;
	{
		FVECTOR point ;
		FVECTOR transformed ;
		int i ;

		work->tmp_vec.vx = 0.0F ;
		work->tmp_vec.vy = 0.0F ;
		work->tmp_vec.vz = 0.0F ;
		work->tmp_vec.vw = 0.0F ;
		for( i = 0 ; i < count ; i++ ){
			point = src[ i ] ;
			point.vw = 1.0F ;
			transformed = GS_NativeTransformPoint( &Prim2NativeMatrix, &point ) ;
			work->tmp_vec.vx += transformed.vx ;
			work->tmp_vec.vy += transformed.vy ;
			work->tmp_vec.vz += transformed.vz ;
			work->tmp_vec.vw += transformed.vw ;
		}
	}

	d *= work->tmp_vec.vw ;
	packet->sortZ = ( int )d ;
}

static void CalcSortZSingle( GS_MESH_ROW *packet )
{
	PRIM2_SCRATCH	*work = PRIM2_SCRATCHPAD ;

	{
		FVECTOR point = *( FVECTOR const * )packet->vertexStream ;

		point.vw = 1.0F ;
		work->tmp_vec = GS_NativeTransformPoint( &Prim2NativeMatrix, &point ) ;
	}

	packet->sortZ = ( int )work->tmp_vec.vw ;
}

static void CalcSortZPoint( GS_MESH_ROW *packet,
			    FVECTOR const *point )
{
	PRIM2_SCRATCH	*work = PRIM2_SCRATCHPAD ;

	{
		FVECTOR position = *point ;

		position.vw = 1.0F ;
		work->tmp_vec = GS_NativeTransformPoint( &Prim2NativeMatrix, &position ) ;
	}

	packet->sortZ = ( int )work->tmp_vec.vw ;
}

void DG_Prim2Chanl( GS_RENDER_CONTEXT *cp, int which )
{
	PRIM2_SCRATCH	*work = PRIM2_SCRATCHPAD ;
	PRIM2_CACHE	*cache = &work->cache ;
	GS_SCENE_BUCKET	*opaque, *sorted ;
	GS_MESH_PART	*prim2, *sibling ;
	GS_MESH_ROW	*packet, *next_packet ;
	DG_TEXTURE_LIST	*texture ;
	u_int		invisible_flag ;
	int		i, j, gid, c_gid, size, current_texture ;

	opaque = &cp->scene->lists[ GS_SCENE_LIST_PRIM2_OPAQUE ] ;
	sorted = &cp->scene->lists[ GS_SCENE_LIST_PRIM2_SORTED ] ;
	memset( DG_Prim2OT, 0, sizeof( DG_Prim2OT ) ) ;
	if( opaque->count == 0 && sorted->count == 0 ){
		return ;
	}

	memset( work->ot3, 0, sizeof( work->ot3 ) * 3 ) ;
	work->eye_pers = cp->farClipData ;
	work->pers = cp->farProjMatrix ;
	work->scale.vx = ( float )( cp->width / 2 ) ;
	work->scale.vy = ( float )( cp->height / 2 ) ;
	c_gid = DG_CurrentGroupID ;
	invisible_flag = DG_PRIM2_INVISIBLE0 << cp->layer ;
	DG_WriteFogChangePacks( work->fog_off, 0 ) ;
	DG_WriteFogChangePacks( work->fog_on, cp->clearColor ) ;

	if( opaque->count != 0 ){
		DG_OpenDmaTask( DG_DMA_VIF1, 0, 0 ) ;
		PRIM2_CACHE_INIT( cache ) ;
		size = DG_WriteObjsPacketInit2(
			( GS_QWORD * )work->packet_work, cp, which ) ;
		PRIM2_CACHE_SEND( cache, work->packet_work, size ) ;

		current_texture = -1 ;
		i = opaque->count ;
		prim2 = ( GS_MESH_PART * )opaque->head.next ;
		for( ; i > 0 ; i--, prim2 = ( GS_MESH_PART * )prim2->node.next ){
			if( prim2->flags & invisible_flag ){
				continue ;
			}
			gid = prim2->groupMask ;
			if( gid != 0 && !( gid & c_gid ) ){
				continue ;
			}

			if( prim2->root != NULL ){
				prim2->local = *prim2->root ;
			}
			work->world = prim2->local ;

			if( prim2->flags & DG_PRIM2_ON_CAMERA ){
				work->screen = work->pers ;
				prim2->screen = Prim2NativeIdentity ;
			}else{
				PRIM2_MUL_MATRIX( &work->screen,
					&work->eye_pers, &work->world ) ;
				PRIM2_MUL_MATRIX( &prim2->screen,
					&cp->invMatrix, &work->world ) ;
			}

			prim2->primParam[ which ].screen = work->screen ;
			for( sibling = prim2->sibling ; sibling != NULL ;
			     sibling = sibling->sibling ){
				sibling->screen = prim2->screen ;
				sibling->primParam[ which ].screen = work->screen ;
			}
			PRIM2_SET_MATRIX( &work->screen ) ;

			if( prim2->bound != NULL &&
			    ( prim2->bound->result & DG_PRIM2_BOUND_SKIP ) != 0 ){
				continue ;
			}

			if( ( int )prim2->textureId != current_texture ){
				if( prim2->textureId != 0 ){
					current_texture = prim2->textureId ;
					texture = DG_GetTextureList( prim2->textureId ) ;
					texture->texture_dirty = 1 ;
					size = DG_WriteTextureChangePacks2(
						work->packet_work, texture, which ) ;
					PRIM2_CACHE_SEND( cache, work->packet_work, size ) ;
				}else if( current_texture != 0 &&
					  prim2->clearPacket != NULL ){
					size = GS_CopyPacketBlock(
						( GS_QWORD * )work->packet_work,
						prim2->clearPacket ) ;
					current_texture = 0 ;
					PRIM2_CACHE_SEND( cache, work->packet_work, size ) ;
				}
			}

			packet = prim2->row[ prim2->bufferClock ] ;
			for( j = prim2->rows ; j > 0 ; j--, packet++ ){
				if( packet->flags & invisible_flag ){
					continue ;
				}
				for( next_packet = packet ; next_packet != NULL ;
				     next_packet = next_packet->next ){
					size = DG_WritePrimPacks( next_packet,
						work->packet_work, which, NULL, 0 ) ;
					PRIM2_CACHE_SEND( cache, work->packet_work, size ) ;
				}
			}
		}

		size = DG_WriteObjsPacketEnd( work->packet_work ) ;
		PRIM2_CACHE_SEND( cache, work->packet_work, size ) ;
		PRIM2_CACHE_END( cache ) ;
		DG_CurrentDmaAddr = cache->mem_addr ;
		GS_NativeRenderSuppressConvertedDmaTask() ;
		DG_CloseDmaTask() ;
	}

	i = sorted->count ;
	if( i == 0 ){
		return ;
	}
	prim2 = ( GS_MESH_PART * )sorted->head.next ;
	for( ; i > 0 ; i--, prim2 = ( GS_MESH_PART * )prim2->node.next ){
		if( prim2->flags & invisible_flag ){
			continue ;
		}
		gid = prim2->groupMask ;
		if( gid != 0 && !( gid & c_gid ) ){
			continue ;
		}

		if( prim2->root != NULL ){
			prim2->local = *prim2->root ;
		}
		work->world = prim2->local ;

		if( prim2->flags & DG_PRIM2_ON_CAMERA ){
			work->screen = work->pers ;
			prim2->screen = Prim2NativeIdentity ;
		}else{
			PRIM2_MUL_MATRIX( &work->screen,
				&work->eye_pers, &work->world ) ;
			PRIM2_MUL_MATRIX( &prim2->screen,
				&cp->invMatrix, &work->world ) ;
		}

		prim2->primParam[ which ].screen = work->screen ;
		for( sibling = prim2->sibling ; sibling != NULL ;
		     sibling = sibling->sibling ){
			sibling->screen = prim2->screen ;
			sibling->primParam[ which ].screen = work->screen ;
		}
		PRIM2_SET_MATRIX( &work->screen ) ;

		if( prim2->bound != NULL &&
		    ( prim2->bound->result & DG_PRIM2_BOUND_SKIP ) != 0 ){
			continue ;
		}

		packet = prim2->row[ prim2->bufferClock ] ;
		for( j = prim2->rows ; j > 0 ; j--, packet++ ){
			if( packet->flags & invisible_flag ){
				continue ;
			}
			if( !( prim2->flags & DG_PRIM2_SORT_MODE ) ){
				CalcSortZ( packet ) ;
			}else if( prim2->flags & DG_PRIM2_SORT_SINGLE ){
				CalcSortZSingle( packet ) ;
			}else{
				CalcSortZPoint( packet, &prim2->sortPoint ) ;
			}
			MakeSortListPrim( packet, prim2->raise ) ;
		}
	}

	SortListPrims() ;
}
