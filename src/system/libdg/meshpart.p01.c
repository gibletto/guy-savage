#include <limits.h>
#include <string.h>

#include "mgs_type.h"
#include "libdg.h"
#include "../../game/camera.h"

#define MESH_BUFFER_COUNT		2
#define MESH_HEADER_HIDDEN		0x0000c000u
#define MESH_CLAMPED_LAYOUT		0x02000000u
#define MESH_TEXTURE_ID_MASK		0x00ffffffu

#define MESH_FORMAT_LINE		1
#define MESH_FORMAT_POLY		2
#define MESH_FORMAT_CULLPOLY		3
#define MESH_FORMAT_SPRITE		4
#define MESH_FORMAT_ROT_SPRITE		5

#define SCE_GS_PRIM_LINE		1
#define SCE_GS_PRIM_LINESTRIP		2

#define MESH_VU_DRAW_PARAM		0x8000
#define MESH_VU_TEXTURE_PARAM		0x80c8
#define MESH_VU_POSITION		0x80d8
#define MESH_VU_ATTRIBUTE		0x80d9

#define MESH_VIF_STCYCL( _wl, _cl ) \
	SCE_VIF1_SET_STCYCL( (_wl), (_cl), 0 )
#define MESH_VIF_UNPACK( _addr, _num, _fmt ) \
	SCE_VIF1_SET_UNPACK( (_addr), (_num), (_fmt), 0 )

#define MESH_GIF_REGS_6( _r0, _r1, _r2, _r3, _r4, _r5 ) \
	( GS_GIF_REGS_5( (_r0), (_r1), (_r2), (_r3), (_r4) ) | \
	  ( (u_long64)(_r5) << 20 ) )

#define MESH_REGS_STANDARD \
	GS_GIF_REGS_3( GS_GIF_REG_ST, GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 )
#define MESH_REGS_CLIPPED \
	GS_GIF_REGS_5( GS_GIF_REG_ST, GS_GIF_REG_NOP, GS_GIF_REG_NOP, \
		GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2 )
#define MESH_REGS_SPRITE \
	MESH_GIF_REGS_6( GS_GIF_REG_ST, GS_GIF_REG_RGBAQ, GS_GIF_REG_XYZF2, \
		GS_GIF_REG_ST, GS_GIF_REG_NOP, GS_GIF_REG_XYZF2 )

#define MESH_SCENE_TEXTURE_SORTED	7
#define MESH_SCENE_TEXTURE_ALT		8
#define MESH_SCENE_TEXTURE_BOUND	20

typedef union _MESH_QWORD {
	GS_QWORD	q ;
	u_int		w[ 4 ] ;
	u_long64	d[ 2 ] ;
} MESH_QWORD TYPE_ALIGN16 ;

typedef struct __attribute__(( may_alias )) _MESH_OT_QWORD {
	GS_MESH_ROW	*entry[ 4 ] ;
} MESH_OT_QWORD TYPE_ALIGN16 ;

typedef char MESH_OT_QWORD_size_check[
	sizeof( MESH_OT_QWORD ) == 4 * sizeof( void * ) ? 1 : -1 ] ;

typedef struct _MESH_SCRATCH {
	u_char		reserved000[ 0x1a0 ] ;
	GS_MESH_ROW	*ot3[ 64 ] ;
	GS_MESH_ROW	*ot2[ 64 ] ;
	GS_MESH_ROW	*ot1[ 64 ] ;
} MESH_SCRATCH ;

typedef struct _MESH_TEXTURE_BLOCK {
	u_char		reserved000[ 0x4a0 ] ;
	u_char		returnData[ 0x20 ] ;
	DG_TEX_TRANS	tex_trans ;
	u_char		unpackedData[ 0 ] ;
} MESH_TEXTURE_BLOCK ;

typedef char MESH_SCRATCH_fits_check[
	sizeof( MESH_SCRATCH ) <= GS_SCRATCHPAD_SIZE ? 1 : -1 ] ;
typedef char MESH_SCRATCH_ot3_check[
	__builtin_offsetof( MESH_SCRATCH, ot3 ) == 0x1a0 ? 1 : -1 ] ;
typedef char MESH_SCRATCH_ot1_check[
	__builtin_offsetof( MESH_SCRATCH, ot1 ) == 0x1a0 + 128 * sizeof( void * ) ? 1 : -1 ] ;
typedef char MESH_TEXTURE_BLOCK_tex_check[
	__builtin_offsetof( MESH_TEXTURE_BLOCK, tex_trans ) == 0x4c0 ? 1 : -1 ] ;
typedef char MESH_TEXTURE_BLOCK_data_check[
	__builtin_offsetof( MESH_TEXTURE_BLOCK, unpackedData ) == 0x540 ? 1 : -1 ] ;

#define MESH_SCRATCHPAD	(( MESH_SCRATCH * )GS_SCRATCHPAD_BASE)

static DECL_ALIGN16 const DG_TEX DG_DefaultTexture = {
	.u_scale = 1.0f, .v_scale = 1.0f,
	.tex_trans = {
		.giftag = { 0x7000000000008001ULL, 0x0ffeeeeeULL },
		.sampler_or_test = { 0, GS_REG_TEX1_1 },
		.tex2 = { 0, GS_REG_TEX2_1 },
		.tex0 = { 0, 0x06 },
		.alpha = { 0x8000000044ULL, GS_REG_ALPHA_1 },
		.clamp = { 0, GS_REG_CLAMP_1 },
	},
} ;

DECL_ALIGN16 GS_MESH_ROW	*DG_SkinPrim2OT[ 64 ] ALIGN16 ;

static int MeshPartAllocationSize( u_int flags, int rows, u_int vertices,
	u_int attributeSize, int buffers, u_int *size )
{
	u_long64 bytes = sizeof( GS_MESH_PART ) +
		( u_long64 )sizeof( GS_MESH_ROW ) * rows * buffers ;

	if( !( flags & GS_MESHPART_F_NO_STREAMS ) ){
		bytes += ( sizeof( FVECTOR ) + ( u_long64 )attributeSize ) *
			vertices * buffers ;
	}
	if( bytes > UINT_MAX ) return 0 ;
	*size = ( u_int )bytes ;
	return 1 ;
}

GS_MESH_PART *GS_CreateMeshPart( u_int flags, int rows, int cols )
{
	GS_MESH_PART	*part ;
	GS_MESH_ROW	*packet ;
	FVECTOR		*vertex ;
	u_char		*attribute ;
	GS_MESH_PARAM	*param ;
	u_int		prim, size, attribute_size ;
	int		format, n_buffer ;

	if( rows == 0 ){
		return GS_CreateMeshPartSimple( flags, cols ) ;
	}

	flags |= MESH_HEADER_HIDDEN ;
	format = flags & GS_MESHPART_FORMAT_MASK ;
	if( format < MESH_FORMAT_LINE || format > MESH_FORMAT_ROT_SPRITE ||
	    rows < 0 || rows > SHRT_MAX || cols < 0 || cols > SHRT_MAX ||
	    ( format == MESH_FORMAT_ROT_SPRITE && cols > SHRT_MAX / 4 ) ){
		return NULL ;
	}
	if( flags & GS_MESHPART_F_SINGLE_BUFFER ) n_buffer = 1 ;
	else n_buffer = MESH_BUFFER_COUNT ;
	if( format < MESH_FORMAT_SPRITE ) attribute_size = sizeof( GS_QWORD ) ;
	else attribute_size = sizeof( GS_QWORD ) * 2 ;

	if( !MeshPartAllocationSize( flags, rows, ( u_int )rows * cols,
		attribute_size, n_buffer, &size ) ) return NULL ;

	part = ( GS_MESH_PART * )MEM_Alloc( size, 2, sizeof( GS_QWORD ) ) ;
	if( part == NULL ) return NULL ;
	memset( part, 0, sizeof( GS_MESH_PART ) ) ;

	part->flags = flags ;
	memset( &part->local, 0, sizeof( part->local ) ) ;
	part->local.m[ 0 ][ 0 ] = 1.0F ;
	part->local.m[ 1 ][ 1 ] = 1.0F ;
	part->local.m[ 2 ][ 2 ] = 1.0F ;
	part->local.m[ 3 ][ 3 ] = 1.0F ;
	part->groupMask = 0x7fffffff ;
	part->channel = 0 ;
	part->format = format ;
	part->rows = rows ;
	part->cols = cols ;

	packet = ( GS_MESH_ROW * )&part[ 1 ] ;
	part->row[ 0 ] = packet ;
	part->row[ 1 ] = packet + rows * ( n_buffer - 1 ) ;

	if( !( flags & GS_MESHPART_F_NO_STREAMS ) ){
		vertex = ( FVECTOR * )( packet + rows * n_buffer ) ;
		part->vertexBuf[ 0 ] = vertex ;
		part->vertexBuf[ 1 ] = vertex + rows * cols * ( n_buffer - 1 ) ;
		attribute = ( u_char * )( vertex + rows * cols * n_buffer ) ;
		part->attributeBuf[ 0 ] = attribute ;
		part->attributeBuf[ 1 ] = attribute +
			attribute_size * rows * cols * ( n_buffer - 1 ) ;
		GS_InitMeshPartRows( part, part->vertexBuf[ 0 ], part->vertexBuf[ 1 ],
			part->attributeBuf[ 0 ], part->attributeBuf[ 1 ] ) ;
	}

	prim = SCE_GS_SET_PRIM( 0,
		( ( flags & GS_MESHPART_F_TEX0 ) != 0 ),
		( ( flags & GS_MESHPART_F_TEX1 ) != 0 ),
		( ( flags & GS_MESHPART_F_COLOR ) != 0 ),
		( ( flags & GS_MESHPART_F_NORMAL ) != 0 ),
		( ( flags & GS_MESHPART_F_EXTRA ) != 0 ), 0, 0, 0 ) ;

	param = part->primParam ;
	param->vertexCount = cols ;
	param->flags = 0 ;
	switch( format ){
	case MESH_FORMAT_LINE:
		param->giftagNormal.tag = SCE_GIF_SET_TAG( 0, 1, 1,
			prim | SCE_GS_PRIM_LINESTRIP, GS_GIF_FLG_PACKED, 3 ) ;
		param->giftagNormal.regs = MESH_REGS_STANDARD ;
		param->giftagClip.tag = SCE_GIF_SET_TAG( 0, 1, 1,
			prim | SCE_GS_PRIM_LINE, GS_GIF_FLG_PACKED, 3 ) ;
		param->giftagClip.regs = MESH_REGS_STANDARD ;
		break ;
	case MESH_FORMAT_POLY:
	case MESH_FORMAT_CULLPOLY:
		param->giftagNormal.tag = SCE_GIF_SET_TAG( 0, 1, 1,
			prim | GS_PRIM_TRISTRIP, GS_GIF_FLG_PACKED, 3 ) ;
		param->giftagNormal.regs = MESH_REGS_STANDARD ;
		param->giftagClip.tag = SCE_GIF_SET_TAG( 0, 1, 1,
			prim | GS_PRIM_TRIFAN, GS_GIF_FLG_PACKED, 5 ) ;
		param->giftagClip.regs = MESH_REGS_CLIPPED ;
		break ;
	case MESH_FORMAT_SPRITE:
		prim &= ~SCE_GS_SET_PRIM( 0, 1, 0, 0, 0, 0, 0, 0, 0 ) ;
		param->giftagNormal.tag = SCE_GIF_SET_TAG( 0, 1, 1,
			prim | SCE_GS_PRIM_SPRITE, GS_GIF_FLG_PACKED, 6 ) ;
		param->giftagNormal.regs = MESH_REGS_SPRITE ;
		param->giftagClip = param->giftagNormal ;
		break ;
	case MESH_FORMAT_ROT_SPRITE:
		prim &= ~SCE_GS_SET_PRIM( 0, 1, 0, 0, 0, 0, 0, 0, 0 ) ;
		param->giftagNormal.tag = SCE_GIF_SET_TAG( 0, 1, 1,
			prim | GS_PRIM_TRISTRIP, GS_GIF_FLG_PACKED, 3 ) ;
		param->giftagNormal.regs = MESH_REGS_STANDARD ;
		param->giftagClip.tag = SCE_GIF_SET_TAG( 0, 1, 1,
			prim | GS_PRIM_TRIFAN, GS_GIF_FLG_PACKED, 5 ) ;
		param->giftagClip.regs = MESH_REGS_CLIPPED ;
		break ;
	}
	param[ 1 ] = param[ 0 ] ;

	part->texture = DG_DefaultTexture.tex_trans ;

	return part ;
}

GS_MESH_PART *GS_CreateMeshPartSimple( u_int flags, int count )
{
	GS_MESH_PART	*part ;
	GS_MESH_ROW	*packet ;
	FVECTOR		*vertex ;
	u_char		*attribute ;
	GS_MESH_PARAM	*param ;
	u_int		prim, stored_flags, size, attribute_size ;
	int		format, n_buffer ;
	int		max_verts, overlap, rows, remaining ;

	flags |= MESH_HEADER_HIDDEN ;
	format = flags & GS_MESHPART_FORMAT_MASK ;
	if( format < MESH_FORMAT_LINE || format > MESH_FORMAT_ROT_SPRITE ||
	    count < 0 || count > SHRT_MAX ) return NULL ;
	if( flags & GS_MESHPART_F_SINGLE_BUFFER ) n_buffer = 1 ;
	else n_buffer = MESH_BUFFER_COUNT ;

	max_verts = 64 ;
	overlap = 1 ;
	attribute_size = sizeof( GS_QWORD ) ;
	switch( format ){
	case MESH_FORMAT_LINE:
		max_verts = 64 ;
		overlap = 1 ;
		attribute_size = sizeof( GS_QWORD ) ;
		break ;
	case MESH_FORMAT_POLY:
	case MESH_FORMAT_CULLPOLY:
		max_verts = 64 ;
		overlap = 2 ;
		attribute_size = sizeof( GS_QWORD ) ;
		break ;
	case MESH_FORMAT_SPRITE:
		max_verts = 32 ;
		overlap = 0 ;
		attribute_size = sizeof( GS_QWORD ) * 2 ;
		break ;
	case MESH_FORMAT_ROT_SPRITE:
		max_verts = 16 ;
		overlap = 0 ;
		attribute_size = sizeof( GS_QWORD ) * 2 ;
		break ;
	}

	rows = 0 ;
	remaining = count ;
	while( remaining != 0 ){
		rows++ ;
		if( remaining > max_verts ) remaining = remaining - max_verts + overlap ;
		else remaining = 0 ;
	}

	if( !MeshPartAllocationSize( flags, rows, count,
		attribute_size, n_buffer, &size ) ) return NULL ;

	part = ( GS_MESH_PART * )MEM_Alloc( size, 2, sizeof( GS_QWORD ) ) ;
	if( part == NULL ) return NULL ;
	memset( part, 0, sizeof( GS_MESH_PART ) ) ;

	stored_flags = flags | MESH_CLAMPED_LAYOUT ;
	part->flags = stored_flags ;
	memset( &part->local, 0, sizeof( part->local ) ) ;
	part->local.m[ 0 ][ 0 ] = 1.0F ;
	part->local.m[ 1 ][ 1 ] = 1.0F ;
	part->local.m[ 2 ][ 2 ] = 1.0F ;
	part->local.m[ 3 ][ 3 ] = 1.0F ;
	part->groupMask = 0x7fffffff ;
	part->channel = 0 ;
	part->format = format ;
	part->rows = rows ;
	part->cols = count ;

	packet = ( GS_MESH_ROW * )&part[ 1 ] ;
	part->row[ 0 ] = packet ;
	part->row[ 1 ] = packet + rows * ( n_buffer - 1 ) ;

	if( !( flags & GS_MESHPART_F_NO_STREAMS ) ){
		vertex = ( FVECTOR * )( packet + rows * n_buffer ) ;
		part->vertexBuf[ 0 ] = vertex ;
		part->vertexBuf[ 1 ] = vertex + count * ( n_buffer - 1 ) ;
		attribute = ( u_char * )( vertex + count * n_buffer ) ;
		part->attributeBuf[ 0 ] = attribute ;
		part->attributeBuf[ 1 ] = attribute +
			attribute_size * count * ( n_buffer - 1 ) ;
		GS_InitMeshPartRowsClamped( part, part->vertexBuf[ 0 ],
			part->vertexBuf[ 1 ], part->attributeBuf[ 0 ],
			part->attributeBuf[ 1 ] ) ;
	}

	prim = SCE_GS_SET_PRIM( 0,
		( ( flags & GS_MESHPART_F_TEX0 ) != 0 ),
		( ( flags & GS_MESHPART_F_TEX1 ) != 0 ),
		( ( flags & GS_MESHPART_F_COLOR ) != 0 ),
		( ( flags & GS_MESHPART_F_NORMAL ) != 0 ),
		( ( flags & GS_MESHPART_F_EXTRA ) != 0 ), 0, 0, 0 ) ;

	param = part->primParam ;
	param->flags = 0 ;
	switch( format ){
	case MESH_FORMAT_LINE:
		param->giftagNormal.tag = SCE_GIF_SET_TAG( 0, 1, 1,
			prim | SCE_GS_PRIM_LINESTRIP, GS_GIF_FLG_PACKED, 3 ) ;
		param->giftagNormal.regs = MESH_REGS_STANDARD ;
		param->giftagClip.tag = SCE_GIF_SET_TAG( 0, 1, 1,
			prim | SCE_GS_PRIM_LINE, GS_GIF_FLG_PACKED, 3 ) ;
		param->giftagClip.regs = MESH_REGS_STANDARD ;
		break ;
	case MESH_FORMAT_POLY:
	case MESH_FORMAT_CULLPOLY:
		param->giftagNormal.tag = SCE_GIF_SET_TAG( 0, 1, 1,
			prim | GS_PRIM_TRISTRIP, GS_GIF_FLG_PACKED, 3 ) ;
		param->giftagNormal.regs = MESH_REGS_STANDARD ;
		param->giftagClip.tag = SCE_GIF_SET_TAG( 0, 1, 1,
			prim | GS_PRIM_TRIFAN, GS_GIF_FLG_PACKED, 5 ) ;
		param->giftagClip.regs = MESH_REGS_CLIPPED ;
		break ;
	case MESH_FORMAT_SPRITE:
		prim &= ~SCE_GS_SET_PRIM( 0, 1, 0, 0, 0, 0, 0, 0, 0 ) ;
		param->giftagNormal.tag = SCE_GIF_SET_TAG( 0, 1, 1,
			prim | SCE_GS_PRIM_SPRITE, GS_GIF_FLG_PACKED, 6 ) ;
		param->giftagNormal.regs = MESH_REGS_SPRITE ;
		param->giftagClip = param->giftagNormal ;
		break ;
	case MESH_FORMAT_ROT_SPRITE:
		prim &= ~SCE_GS_SET_PRIM( 0, 1, 0, 0, 0, 0, 0, 0, 0 ) ;
		param->giftagNormal.tag = SCE_GIF_SET_TAG( 0, 1, 1,
			prim | GS_PRIM_TRISTRIP, GS_GIF_FLG_PACKED, 3 ) ;
		param->giftagNormal.regs = MESH_REGS_STANDARD ;
		param->giftagClip.tag = SCE_GIF_SET_TAG( 0, 1, 1,
			prim | GS_PRIM_TRIFAN, GS_GIF_FLG_PACKED, 5 ) ;
		param->giftagClip.regs = MESH_REGS_CLIPPED ;
		break ;
	}
	param[ 1 ] = param[ 0 ] ;

	part->texture = DG_DefaultTexture.tex_trans ;

	return part ;
}

void GS_FreeMeshPart( GS_MESH_PART *part )
{
	if( part == NULL ) return ;
	MEM_Free( part ) ;
}

void TEX_BindMeshTexture( GS_MESH_PART *part, DG_TEX const *tex )
{
	DG_TEX_TRANS	*tex_trans ;
	u_int		old_id, new_id ;
	u_short		frame ;

	if( part == NULL ) return ;
	tex_trans = &part->texture ;
	*tex_trans = tex->tex_trans ;
	tex_trans->sampler_or_test.data = SCE_GS_SET_TEST( 1, 5, 0x64, 3, 0, 0, 1, 2 ) ;
	tex_trans->sampler_or_test.reg = GS_REG_TEST_1 ;

	old_id = part->textureId ;
	new_id = ( u_int )tex->tri_id & MESH_TEXTURE_ID_MASK ;
	part->textureId = new_id ;
	if( !( part->flags & GS_MESHPART_F_ALT_POOL ) &&
	    ( part->node.flags & CAM_NODE_F_LINKED ) && old_id != new_id ){
		frame = ( u_short )part->node.frame ;
		TEX_ReleaseTexturePage( part ) ;
		TEX_AcquireTexturePage( part, frame ) ;
	}
}

void *TEX_UnpackMeshTextureBlock( GS_MESH_PART *part, void *src_blob )
{
	MESH_TEXTURE_BLOCK	*block ;
	u_int			old_id ;
	u_short			frame ;

	if( part == NULL ) return NULL ;
	block = ( MESH_TEXTURE_BLOCK * )src_blob ;
	part->clearPacket = ( GS_QWORD const * )block->unpackedData ;
	part->texture = block->tex_trans ;

	old_id = part->textureId ;
	part->textureId = 0 ;
	if( !( part->flags & GS_MESHPART_F_ALT_POOL ) &&
	    ( part->node.flags & CAM_NODE_F_LINKED ) && old_id != 0 ){
		frame = ( u_short )part->node.frame ;
		TEX_ReleaseTexturePage( part ) ;
		TEX_AcquireTexturePage( part, frame ) ;
	}

	return block->returnData ;
}

void GS_InitMeshPartRows( GS_MESH_PART *part, FVECTOR *vertex0, FVECTOR *vertex1,
	void *attribute0, void *attribute1 )
{
	GS_MESH_ROW	*packet ;
	FVECTOR		*vertex ;
	u_char		*attribute ;
	int		attribute_size, stream_multiplier ;
	int		buffer, i, rows, cols ;

	part->vertexBuf[ 0 ] = vertex0 ;
	part->vertexBuf[ 1 ] = vertex1 ;
	part->attributeBuf[ 0 ] = attribute0 ;
	part->attributeBuf[ 1 ] = attribute1 ;
	attribute_size = sizeof( GS_QWORD ) ;
	if( ( part->flags & GS_MESHPART_FORMAT_MASK ) >= MESH_FORMAT_SPRITE ){
		attribute_size = sizeof( GS_QWORD ) * 2 ;
	}
	stream_multiplier = 1 ;
	if( ( part->flags & GS_MESHPART_FORMAT_MASK ) == MESH_FORMAT_ROT_SPRITE ){
		stream_multiplier = 4 ;
	}
	rows = part->rows ;
	cols = part->cols ;

	for( buffer = 0 ; buffer < MESH_BUFFER_COUNT ; buffer++ ){
		packet = part->row[ buffer ] ;
		vertex = part->vertexBuf[ buffer ] ;
		attribute = ( u_char * )part->attributeBuf[ buffer ] ;
		for( i = 0 ; i < rows ; i++ ){
			packet->part = part ;
			packet->format = ( u_short )part->format ;
			packet->flags = ( u_short )part->flags ;
			packet->vertexCount = cols ;
			packet->streamCount = cols * stream_multiplier ;
			packet->next = NULL ;
			packet->vertexStream = vertex ;
			packet->attributeStream = attribute ;
			vertex += cols ;
			attribute += attribute_size * cols ;
			packet++ ;
		}
	}
}

void GS_InitMeshPartRowsClamped( GS_MESH_PART *part, FVECTOR *vertex0, FVECTOR *vertex1,
	void *attribute0, void *attribute1 )
{
	GS_MESH_ROW	*packet ;
	FVECTOR		*vertex ;
	u_char		*attribute ;
	int		max_verts, overlap, attribute_size, stream_multiplier ;
	int		buffer, i, rows, remaining, count, format ;

	part->vertexBuf[ 0 ] = vertex0 ;
	part->vertexBuf[ 1 ] = vertex1 ;
	part->attributeBuf[ 0 ] = attribute0 ;
	part->attributeBuf[ 1 ] = attribute1 ;

	max_verts = 64 ;
	overlap = 1 ;
	attribute_size = sizeof( GS_QWORD ) ;
	stream_multiplier = 1 ;
	format = part->flags & GS_MESHPART_FORMAT_MASK ;
	switch( format ){
	case MESH_FORMAT_LINE:
		max_verts = 64 ;
		overlap = 1 ;
		attribute_size = sizeof( GS_QWORD ) ;
		stream_multiplier = 1 ;
		break ;
	case MESH_FORMAT_POLY:
	case MESH_FORMAT_CULLPOLY:
		max_verts = 64 ;
		overlap = 2 ;
		attribute_size = sizeof( GS_QWORD ) ;
		stream_multiplier = 1 ;
		break ;
	case MESH_FORMAT_SPRITE:
		max_verts = 32 ;
		overlap = 0 ;
		attribute_size = sizeof( GS_QWORD ) * 2 ;
		stream_multiplier = 1 ;
		break ;
	case MESH_FORMAT_ROT_SPRITE:
		max_verts = 16 ;
		overlap = 0 ;
		attribute_size = sizeof( GS_QWORD ) * 2 ;
		stream_multiplier = 4 ;
		break ;
	}

	rows = part->rows ;
	for( buffer = 0 ; buffer < MESH_BUFFER_COUNT ; buffer++ ){
		remaining = part->cols ;
		packet = part->row[ buffer ] ;
		vertex = part->vertexBuf[ buffer ] ;
		attribute = ( u_char * )part->attributeBuf[ buffer ] ;
		for( i = 0 ; i < rows ; i++ ){
			packet->part = part ;
			packet->format = ( u_short )part->format ;
			packet->flags = ( u_short )part->flags ;
			packet->vertexStream = vertex ;
			packet->attributeStream = attribute ;
			if( remaining > max_verts ){
				count = max_verts ;
				remaining = remaining - max_verts + overlap ;
			}else{
				count = remaining ;
				remaining = 0 ;
			}
			packet->vertexCount = count ;
			packet->streamCount = count * stream_multiplier ;
			packet->next = NULL ;
			vertex += count - overlap ;
			attribute += attribute_size * ( count - overlap ) ;
			packet++ ;
		}
	}
}

void GS_AttachMeshPart( GS_MESH_PART *part, GS_MESH_PART *new_part )
{
	GS_MESH_ROW	*packet ;
	GS_MESH_PART	*tail ;
	int		buffer, i ;

	for( buffer = 0 ; buffer < MESH_BUFFER_COUNT ; buffer++ ){
		for( i = 0 ; i < part->rows ; i++ ){
			packet = &part->row[ buffer ][ i ] ;
			while( packet->next != NULL ) packet = packet->next ;
			packet->next = &new_part->row[ buffer ][ i ] ;
		}
	}

	tail = part ;
	while( tail->sibling != NULL ) tail = tail->sibling ;
	tail->sibling = new_part ;
}

void TEX_AcquireTexturePage( GS_MESH_PART *part, u_short frame )
{
	CAM_SCENE	*scene ;

	scene = CAM_FindById( frame ) ;
	if( scene == NULL ) return ;
	part->node.frame = frame ;
	if( part->flags & GS_MESHPART_F_BOUND_POOL ){
		CAM_ListInsert( &scene->lists[ MESH_SCENE_TEXTURE_BOUND ],
			&part->node ) ;
	}else if( part->flags & GS_MESHPART_F_ALT_POOL ){
		CAM_ListInsert( &scene->lists[ MESH_SCENE_TEXTURE_ALT ],
			&part->node ) ;
	}else{
		part->node.priority = ( short )DG_IndexTextureObject( part->textureId ) ;
		CAM_ListInsertSorted( &scene->lists[ MESH_SCENE_TEXTURE_SORTED ],
			&part->node ) ;
	}
}

void TEX_ReleaseTexturePage( GS_MESH_PART *part )
{
	CAM_SCENE	*scene ;

	scene = CAM_FindById( ( u_short )part->node.frame ) ;
	if( scene == NULL ) return ;
	if( part->flags & GS_MESHPART_F_BOUND_POOL ){
		CAM_ListRemove( &scene->lists[ MESH_SCENE_TEXTURE_BOUND ],
			&part->node ) ;
	}else if( part->flags & GS_MESHPART_F_ALT_POOL ){
		CAM_ListRemove( &scene->lists[ MESH_SCENE_TEXTURE_ALT ],
			&part->node ) ;
	}else{
		CAM_ListRemove( &scene->lists[ MESH_SCENE_TEXTURE_SORTED ],
			&part->node ) ;
	}
}

void DG_MakeSkinSortListPrim( GS_MESH_ROW *packet, int raise )
{
	MESH_SCRATCH	*work ;
	u_int		z ;
	GS_MESH_ROW	**ot ;

	work = MESH_SCRATCHPAD ;

	z = ( ( u_int )( packet->sortZ + 0x7fffff - raise ) >> 6 ) ;
	packet->sortZ = z ;
	z &= 63 ;
	ot = work->ot1 + z ;
	packet->sortNext = *ot ;
	*ot = packet ;
}

void DG_SortSkinListPrims( void )
{
	MESH_SCRATCH	*work ;
	int		i ;
	u_int		z ;
	GS_MESH_ROW	*packet ;
	GS_MESH_ROW	**ot2, **ot3, *next_addr ;
	MESH_OT_QWORD	*dst, *src ;

	work = MESH_SCRATCHPAD ;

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

	src = ( MESH_OT_QWORD * )work->ot3 ;
	dst = ( MESH_OT_QWORD * )DG_SkinPrim2OT ;
	for( i = 64 / 4 ; i > 0 ; i-- ){
		*dst++ = *src++ ;
	}
}

int DG_WriteSkinPrimPacks( GS_MESH_ROW *packet, GS_QWORD *addr, int which,
	GS_QWORD const *extra, int extra_count )
{
	GS_DMATAG	*tag ;
	GS_MESH_PART	*part ;
	GS_MESH_PARAM	*param ;
	MESH_QWORD	*data ;
	int		prog_no ;
	int		i ;

	tag = ( GS_DMATAG * )addr ;
	part = packet->part ;
	prog_no = 0 ;

	switch( packet->format ){
	case MESH_FORMAT_LINE:
		prog_no = 6 ;
		break ;
	case MESH_FORMAT_POLY:
		prog_no = 4 ;
		break ;
	case MESH_FORMAT_CULLPOLY:
		prog_no = 5 ;
		break ;
	case MESH_FORMAT_SPRITE:
		prog_no = 7 ;
		break ;
	case MESH_FORMAT_ROT_SPRITE:
		prog_no = 8 ;
		break ;
	}

	if( packet->format < MESH_FORMAT_SPRITE ){

		tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, packet->vertexCount ) ;
		tag->addr = GS_NativeDmaAddress( packet->vertexStream ) ;
		tag->vif[ 0 ] = MESH_VIF_STCYCL( 1, 3 ) ;
		tag->vif[ 1 ] = MESH_VIF_UNPACK( MESH_VU_POSITION,
			packet->vertexCount, VIF_DATA128 ) ;
		tag++ ;

		tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, packet->vertexCount ) ;
		tag->addr = GS_NativeDmaAddress( packet->attributeStream ) ;
		tag->vif[ 0 ] = MESH_VIF_STCYCL( 2, 3 ) ;
		tag->vif[ 1 ] = MESH_VIF_UNPACK( MESH_VU_ATTRIBUTE,
			packet->vertexCount * 2, GS_VIF_UNPACK_V4_16 ) ;
		tag++ ;
	}else if( packet->format == MESH_FORMAT_SPRITE ){

		tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, packet->vertexCount ) ;
		tag->addr = GS_NativeDmaAddress( packet->vertexStream ) ;
		tag->vif[ 0 ] = MESH_VIF_STCYCL( 1, 6 ) ;
		tag->vif[ 1 ] = MESH_VIF_UNPACK( MESH_VU_POSITION,
			packet->vertexCount, VIF_DATA128 ) ;
		tag++ ;

		tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, packet->vertexCount * 2 ) ;
		tag->addr = GS_NativeDmaAddress( packet->attributeStream ) ;
		tag->vif[ 0 ] = MESH_VIF_STCYCL( 2, 3 ) ;
		tag->vif[ 1 ] = MESH_VIF_UNPACK( MESH_VU_ATTRIBUTE,
			packet->vertexCount * 4, GS_VIF_UNPACK_V4_16 ) ;
		tag++ ;
	}else{

		tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, packet->vertexCount ) ;
		tag->addr = GS_NativeDmaAddress( packet->vertexStream ) ;
		tag->vif[ 0 ] = MESH_VIF_STCYCL( 1, 12 ) ;
		tag->vif[ 1 ] = MESH_VIF_UNPACK( MESH_VU_POSITION,
			packet->vertexCount, VIF_DATA128 ) ;
		tag++ ;

		tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, packet->vertexCount * 2 ) ;
		tag->addr = GS_NativeDmaAddress( packet->attributeStream ) ;
		tag->vif[ 0 ] = MESH_VIF_STCYCL( 4, 12 ) ;
		tag->vif[ 1 ] = MESH_VIF_UNPACK( MESH_VU_ATTRIBUTE,
			packet->vertexCount * 4, GS_VIF_UNPACK_V4_16 ) ;
		tag++ ;
	}

	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF, 8 ) ;
	tag->addr = GS_NativeDmaAddress( &part->texture ) ;
	tag->vif[ 0 ] = MESH_VIF_STCYCL( 1, 1 ) ;
	tag->vif[ 1 ] = MESH_VIF_UNPACK( MESH_VU_TEXTURE_PARAM, 8,
		VIF_DATA128 ) ;
	tag++ ;

	tag->qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 7 ) ;
	tag->vif[ 0 ] = MESH_VIF_STCYCL( 1, 1 ) ;
	tag->vif[ 1 ] = MESH_VIF_UNPACK( MESH_VU_DRAW_PARAM, 7,
		VIF_DATA128 ) ;
	tag++ ;

	param = part->primParam + which ;
	data = ( MESH_QWORD * )tag ;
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

	return ( int )( ( GS_QWORD * )tag - addr ) ;
}
