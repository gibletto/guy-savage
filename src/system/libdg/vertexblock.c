#include "pc_runtime.h"
#include "mgs_type.h"
#include "libdg.h"
#include "../../game/camera.h"

#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <string.h>
#include "libgv.h"

static int AN_NativeStaticTraceInitialized ;
static int AN_NativeStaticTraceEnabled ;
static u_int AN_NativeStaticTraceFrom ;
static u_int AN_NativeStaticTraceTo ;
static u_int AN_NativeStaticTraceLimit ;
static u_int AN_NativeStaticTraceCount ;

static int AN_NativeStaticTraceTake( void )
{
	char const *fromText, *toText, *limitText ;
	if( AN_NativeStaticTraceInitialized == 0 ){
		AN_NativeStaticTraceInitialized = 1 ;
		AN_NativeStaticTraceEnabled = GS_Environment(
			"GS_TRACE_STATIC_RUNTIME" ) != NULL ;
		fromText = GS_Environment( "GS_TRACE_STATIC_RUNTIME_FROM" ) ;
		toText = GS_Environment( "GS_TRACE_STATIC_RUNTIME_TO" ) ;
		limitText = GS_Environment( "GS_TRACE_STATIC_RUNTIME_LIMIT" ) ;
		AN_NativeStaticTraceFrom = fromText != NULL ?
			( u_int )strtoul( fromText, NULL, 0 ) : 0U ;
		AN_NativeStaticTraceTo = toText != NULL ?
			( u_int )strtoul( toText, NULL, 0 ) : 0xffffffffU ;
		AN_NativeStaticTraceLimit = limitText != NULL ?
			( u_int )strtoul( limitText, NULL, 0 ) : 512U ;
	}
	if( AN_NativeStaticTraceEnabled == 0 ||
		ACT_FrameCount < AN_NativeStaticTraceFrom ||
		ACT_FrameCount > AN_NativeStaticTraceTo ||
		AN_NativeStaticTraceCount >= AN_NativeStaticTraceLimit ) return 0 ;
	AN_NativeStaticTraceCount++ ;
	return 1 ;
}

typedef struct _AN_VTXBLK_GIFTAG {
	u_long64	tag0 ;
	u_long64	regs ;
} AN_VTXBLK_GIFTAG ;

typedef struct _AN_VTXBLK_VERTEX {
	float	s, t, q, pad0 ;
	float	nx, ny, nz ;
	int		idx3 ;
	float	x, y, z, w ;
} AN_VTXBLK_VERTEX ;

#define AN_VTXBLK_UV_SCALE		( 1.0f / AN_UVANIM_FIXED_SCALE )
#define AN_VTXBLK_POS_SCALE		( 1.0f / 16.0f )

#define AN_GS_PRIM_TRISTRIP		0x04
#define AN_GS_PRIM_IIP			0x08
#define AN_GS_PRIM_TME			0x10
#define AN_GS_PRIM_FGE			0x20
#define AN_GS_PRIM_AA1			0x40

#define AN_GIFTAG_EOP					0x0000000000008000ULL
#define AN_GIFTAG_PRE					0x0000400000000000ULL
#define AN_GIFTAG_FLG_PACKED_NREG3		0x3000000000000000ULL
#define AN_GIFTAG_PRIM_SHIFT			47
#define AN_GIFTAG_REGS_ST_RGBAQ_XYZF2	0x412ULL

AN_VERTEX_BLOCK *AN_CreateVertexClone( AN_VERTEX_CLONE const *source,
	u_int size, u_int flags, int count )
{
	AN_VERTEX_BLOCK *block ;
	DG_TEX const *texture ;
	AN_VTXBLK_GIFTAG *tag ;
	AN_VTXBLK_VERTEX *dst ;
	AN_CLONE_VERTEX const *vertex ;
	int allocSize, bufferSize, vertexCount, prim, i ;

	if( source == NULL || size < sizeof( *source ) ||
		( size_t )source % _Alignof( AN_VERTEX_CLONE ) != 0 ) return NULL ;
	if( source->magic != AN_MAGIC_VTXCLON || source->vertexCount < 0 ||
		( u_int )source->vertexCount >
		( size - sizeof( *source ) ) / sizeof( AN_CLONE_VERTEX ) ) return NULL ;
	if( count < 0 ||
		count > ( INT_MAX - ( int )sizeof( *block ) ) / ( int )sizeof( FMATRIX ) ) return NULL ;

	vertexCount = source->vertexCount ;
	if( vertexCount > AN_VTXBLK_MAX_VERTS ) vertexCount = AN_VTXBLK_MAX_VERTS ;
	allocSize = sizeof( *block ) + count * sizeof( FMATRIX ) ;
	block = MEM_Alloc( allocSize, 2, 16 ) ;
	if( block == NULL ) return NULL ;
	memset( block, 0, allocSize ) ;
	block->flags = flags | 0xc0000 ;
	block->groupMask = 0x7fffffff ;
	block->textureArchiveId = source->textureArchiveId ;
	block->slotCount = count ;
	block->slots = ( FMATRIX * )( block + 1 ) ;
	block->light[ 0 ] = DG_LightMatrix ;
	block->light[ 1 ] = DG_ColorMatrix ;
	block->count = vertexCount ;

	texture = DG_GetTexture2( source->textureArchiveId, source->textureId ) ;
	if( texture == NULL ) goto fail ;
	bufferSize = sizeof( *tag ) + vertexCount * sizeof( *dst ) ;
	block->qwc = bufferSize / 16 ;
	tag = MEM_Alloc( bufferSize, 2, 16 ) ;
	if( tag == NULL ) goto fail ;
	block->data = tag ;

	dst = ( AN_VTXBLK_VERTEX * )( tag + 1 ) ;
	vertex = source->vertices ;
	for( i = 0 ; i < vertexCount ; i++, vertex++, dst++ ){
		dst->x = ( float )vertex->x * AN_VTXBLK_POS_SCALE ;
		dst->y = ( float )vertex->y * AN_VTXBLK_POS_SCALE ;
		dst->z = ( float )vertex->z * AN_VTXBLK_POS_SCALE ;
		dst->w = 1.0f ;
		dst->nx = ( float )vertex->nx * AN_VTXBLK_UV_SCALE ;
		dst->ny = ( float )vertex->ny * AN_VTXBLK_UV_SCALE ;
		dst->nz = ( float )vertex->nz * AN_VTXBLK_UV_SCALE ;
		dst->idx3 = vertex->index ;
		dst->q = 1.0f ;
		dst->s = ( float )vertex->u * AN_VTXBLK_UV_SCALE * texture->u_scale + texture->u_offset ;
		dst->t = ( float )vertex->v * AN_VTXBLK_UV_SCALE * texture->v_scale + texture->v_offset ;
	}

	prim = AN_GS_PRIM_TRISTRIP | AN_GS_PRIM_IIP | AN_GS_PRIM_TME ;
	if( !( block->flags & AN_VTXBLK_F_NOFOG ) ) prim |= AN_GS_PRIM_FGE ;
	if( block->flags & AN_VTXBLK_F_AA1 ) prim |= AN_GS_PRIM_AA1 ;
	tag->regs = AN_GIFTAG_REGS_ST_RGBAQ_XYZF2 ;
	tag->tag0 = ( u_long64 )block->count | AN_GIFTAG_EOP | AN_GIFTAG_PRE | AN_GIFTAG_FLG_PACKED_NREG3
		| ( ( u_long64 )prim << AN_GIFTAG_PRIM_SHIFT ) ;
	memcpy( block->packetOverride, &texture->tex_trans, sizeof( block->packetOverride ) ) ;
	return block ;

fail:
	AN_FreeVertexBlock( block ) ;
	return NULL ;
}

void AN_FreeVertexBlock( AN_VERTEX_BLOCK *block )
{
	if( block == NULL ) return ;
	if( block->data != NULL ) MEM_Free( block->data ) ;
	MEM_Free( block ) ;
}

void AN_RegisterVertexBlock( AN_VERTEX_BLOCK *block, u_short frame )
{
	CAM_LIST *list ;
	CAM_SCENE *scene ;

	scene = CAM_FindById( frame ) ;
	if( scene == NULL ) return ;
	block->node.frame = frame ;
	list = &scene->lists[ GS_SCENE_LIST_STATIC ] ;
	block->node.priority = DG_IndexTextureObject( ( int )block->textureArchiveId ) ;
	CAM_ListInsertSorted( list, &block->node ) ;
	if( AN_NativeStaticTraceTake() ){
		fprintf( stderr,
			"[static] frame=%u event=register texIndex=%d count=%d "
			"qwc=%d slots=%p flags=%08x list_count=%d\n",
			ACT_FrameCount, block->node.priority, block->count, block->qwc,
			block->slots, block->flags, list->count ) ;
	}
}

void AN_UnregisterVertexBlock( AN_VERTEX_BLOCK *block )
{
	CAM_LIST *list ;
	CAM_SCENE *scene ;

	scene = CAM_FindById( ( u_short )block->node.frame ) ;
	if( scene == NULL ) return ;
	list = &scene->lists[ GS_SCENE_LIST_STATIC ] ;
	CAM_ListRemove( list, &block->node ) ;
}
