#include <math.h>

#include "mgs_mathf.h"

#include "mgs_type.h"
#include "libdg.h"
#include "native_dma_bridge.h"

#define TEX_SET_BITBLTBUF( _sbp, _sbw, _spsm, _dbp, _dbw, _dpsm ) \
	( (u_long64)(_sbp) | ( (u_long64)(_sbw) << 16 ) | \
	  ( (u_long64)(_spsm) << 24 ) | ( (u_long64)(_dbp) << 32 ) | \
	  ( (u_long64)(_dbw) << 48 ) | ( (u_long64)(_dpsm) << 56 ) )
#define TEX_SET_TRXPOS( _ssax, _ssay, _dsax, _dsay, _dir ) \
	( (u_long64)(_ssax) | ( (u_long64)(_ssay) << 16 ) | \
	  ( (u_long64)(_dsax) << 32 ) | ( (u_long64)(_dsay) << 48 ) | \
	  ( (u_long64)(_dir) << 59 ) )
#define TEX_SET_TRXREG( _rrw, _rrh ) \
	( (u_long64)(_rrw) | ( (u_long64)(_rrh) << 32 ) )
#define TEX_SET_MIPTBP1( _tbp1, _tbw1, _tbp2, _tbw2, _tbp3, _tbw3 ) \
	( (u_long64)(_tbp1) | ( (u_long64)(_tbw1) << 14 ) | \
	  ( (u_long64)(_tbp2) << 20 ) | ( (u_long64)(_tbw2) << 34 ) | \
	  ( (u_long64)(_tbp3) << 40 ) | ( (u_long64)(_tbw3) << 54 ) )
#define TEX_SET_MIPTBP2( _tbp4, _tbw4, _tbp5, _tbw5, _tbp6, _tbw6 ) \
	( (u_long64)(_tbp4) | ( (u_long64)(_tbw4) << 14 ) | \
	  ( (u_long64)(_tbp5) << 20 ) | ( (u_long64)(_tbw5) << 34 ) | \
	  ( (u_long64)(_tbp6) << 40 ) | ( (u_long64)(_tbw6) << 54 ) )

void *DG_MakeMoveImagePacket( void *tag_addr,
			      int dst_addr, int dst_width, int dst_fmt, int dst_x, int dst_y,
			      int src_addr, int src_width, int src_fmt, int src_x, int src_y,
			      int width, int height, int dir )
{
	DG_MOVEIMAGE *moveimage ;

	moveimage = (DG_MOVEIMAGE *)tag_addr ;

	moveimage->dmatag.qwcTag = GS_DMA_TAG( GS_DMA_ID_CNT, 5 ) ;
	moveimage->dmatag.addr = 0 ;
	moveimage->dmatag.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	moveimage->dmatag.vif[ 1 ] = SCE_VIF1_SET_DIRECT( 5, 0 ) ;

	moveimage->giftag.tag = SCE_GIF_SET_TAG( 4, 1, 0, 0, GS_GIF_FLG_PACKED, 1 ) ;
	moveimage->giftag.regs = GS_GIF_REG_AD ;

	moveimage->bitbltbuf.reg = GS_REG_BITBLTBUF ;
	moveimage->bitbltbuf.data = TEX_SET_BITBLTBUF( src_addr / 64, src_width / 64, src_fmt,
		dst_addr / 64, dst_width / 64, dst_fmt ) ;
	moveimage->trxpos.reg = GS_REG_TRXPOS ;
	moveimage->trxpos.data = TEX_SET_TRXPOS( src_x, src_y, dst_x, dst_y, dir ) ;
	moveimage->trxreg.reg = GS_REG_TRXREG ;
	moveimage->trxreg.data = TEX_SET_TRXREG( width, height ) ;
	moveimage->trxdir.reg = GS_REG_TRXDIR ;
	moveimage->trxdir.data = 2 ;

	return &moveimage[ 1 ] ;
}

void DG_GetTexelInfo( int *width, int *height, int *offset_x, int *offset_y,
			      DG_TEX *tex )
{
	int w, h, tw, th, x, y, u, v ;

	tw = ( tex->tex_trans.tex0.data >> 26 ) & 0x0f ;
	th = ( tex->tex_trans.tex0.data >> 30 ) & 0x0f ;
	w = 1 << tw ;
	h = 1 << th ;
	u = (int)( (float)w * tex->u_offset * 16.0f + 0.5f ) ;
	v = (int)( (float)h * tex->v_offset * 16.0f + 0.5f ) ;
	x = (int)( (float)w * tex->u_scale + 0.5f ) ;
	y = (int)( (float)h * tex->v_scale + 0.5f ) ;
	if ( ( u & 0x0f ) != 0 || (int)( (u_int)v << 4 ) != v ){
		if ( width != NULL ) *width = x + 1 ;
		if ( height != NULL ) *height = y + 1 ;
	} else {
		if ( width != NULL ) *width = x ;
		if ( height != NULL ) *height = y ;
	}
	if ( offset_x != NULL ) *offset_x = u >> 4 ;
	if ( offset_y != NULL ) *offset_y = v >> 4 ;
}

DG_TEX_MOVEREPLACE *DG_MakeMoveReplacePacket( int tri_code, int dst_tex_id,
					      int src_tex_id )
{
	DG_TEX_MOVEREPLACE	*tex_replace ;
	DG_TEX			*dst_tex, *src_tex ;
	DG_TEXTURE_LIST		*tex_list ;
	int		dst_base, dst_width, dst_fmt, dst_x, dst_y, dst_w, dst_h, dst_offset ;
	int		src_base, src_width, src_fmt, src_x, src_y, src_offset ;

	if ( ( tex_list = DG_GetTextureList( tri_code ) ) == NULL ) return NULL ;
	if ( ( dst_tex = DG_GetTexture2( tri_code, dst_tex_id ) ) == NULL ) return NULL ;
	if ( ( src_tex = DG_GetTexture2( tri_code, src_tex_id ) ) == NULL ) return NULL ;

	if ( ( tex_replace = MEM_Alloc( sizeof( DG_TEX_MOVEREPLACE ), 2, 16 ) ) == NULL ) return NULL ;

	dst_base = dst_tex->tex_trans.tex0.data & 0x3fff ;
	dst_width = ( dst_tex->tex_trans.tex0.data >> 14 ) & 0x3f ;
	dst_fmt = ( dst_tex->tex_trans.tex0.data >> 20 ) & 0x3f ;
	src_base = src_tex->tex_trans.tex0.data & 0x3fff ;
	src_width = ( src_tex->tex_trans.tex0.data >> 14 ) & 0x3f ;
	src_fmt = ( src_tex->tex_trans.tex0.data >> 20 ) & 0x3f ;
	DG_GetTexelInfo( &dst_w, &dst_h, &dst_x, &dst_y, dst_tex ) ;
	DG_GetTexelInfo( NULL, NULL, &src_x, &src_y, src_tex ) ;
	DG_MakeMoveImagePacket( &tex_replace->texel_move,
		dst_base * 64, dst_width * 64, dst_fmt, dst_x, dst_y,
		src_base * 64, src_width * 64, src_fmt, src_x, src_y,
		dst_w, dst_h, 0 ) ;

	if ( dst_fmt == SCE_GS_PSMT8 ){

		dst_w = 16 ;
		dst_h = 16 ;
	} else {

		dst_w = 8 ;
		dst_h = 2 ;
	}
	dst_base = ( dst_tex->tex_trans.tex0.data >> 37 ) & 0x3fff ;
	dst_width = 1 ;
	dst_fmt = ( dst_tex->tex_trans.tex0.data >> 51 ) & 0x0f ;
	dst_offset = ( dst_tex->tex_trans.tex0.data >> 56 ) & 0x1f ;
	dst_x = ( dst_offset & 1 ) ? 8 : 0 ;
	dst_y = dst_offset & ~1 ;
	src_base = ( src_tex->tex_trans.tex0.data >> 37 ) & 0x3fff ;
	src_width = 1 ;
	src_fmt = ( src_tex->tex_trans.tex0.data >> 51 ) & 0x0f ;
	src_offset = ( src_tex->tex_trans.tex0.data >> 56 ) & 0x1f ;
	src_x = ( src_offset & 1 ) ? 8 : 0 ;
	src_y = src_offset & ~1 ;
	DG_MakeMoveImagePacket( &tex_replace->clut_move,
		dst_base * 64, dst_width * 64, dst_fmt, dst_x, dst_y,
		src_base * 64, src_width * 64, src_fmt, src_x, src_y,
		dst_w, dst_h, 0 ) ;

	tex_replace->rettag.qwcTag = GS_DMA_TAG( GS_DMA_ID_RET, 0 ) ;
	tex_replace->rettag.addr = 0 ;
	tex_replace->rettag.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	tex_replace->rettag.vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;

	tex_replace->tex_list = tex_list ;
	tex_replace->prev = NULL ;
	tex_replace->next = NULL ;

	return tex_replace ;
}

DG_TEX_LOADREPLACE *DG_MakeLoadReplacePacket( int tri_code, int dst_tex_id,
					      void *texel, void *clut )
{
	DG_TEX_LOADREPLACE	*tex_replace ;
	DG_TEX			*dst_tex ;
	DG_TEXTURE_LIST		*tex_list ;
	int		dst_base, dst_width, dst_fmt, dst_x, dst_y, dst_w, dst_h, dst_offset ;

	if ( ( tex_list = DG_GetTextureList( tri_code ) ) == NULL ) return NULL ;
	if ( ( dst_tex = DG_GetTexture2( tri_code, dst_tex_id ) ) == NULL ) return NULL ;

	if ( ( tex_replace = MEM_Alloc( sizeof( DG_TEX_LOADREPLACE ), 2, 16 ) ) == NULL ) return NULL ;

	dst_base = dst_tex->tex_trans.tex0.data & 0x3fff ;
	dst_width = ( dst_tex->tex_trans.tex0.data >> 14 ) & 0x3f ;
	dst_fmt = ( dst_tex->tex_trans.tex0.data >> 20 ) & 0x3f ;
	DG_GetTexelInfo( &dst_w, &dst_h, &dst_x, &dst_y, dst_tex ) ;
	DG_MakeLoadImagePacket( &tex_replace->texel_load, dst_fmt,
		dst_w | ( dst_x << 16 ), dst_h | ( dst_y << 16 ),
		dst_base * 64, dst_width * 64, texel ) ;

	if ( dst_fmt == SCE_GS_PSMT8 ){

		dst_w = 16 ;
		dst_h = 16 ;
	} else {

		dst_w = 8 ;
		dst_h = 2 ;
	}
	dst_base = ( dst_tex->tex_trans.tex0.data >> 37 ) & 0x3fff ;
	dst_width = 1 ;
	dst_fmt = ( dst_tex->tex_trans.tex0.data >> 51 ) & 0x0f ;
	dst_offset = ( dst_tex->tex_trans.tex0.data >> 56 ) & 0x1f ;
	dst_x = ( dst_offset & 1 ) ? 8 : 0 ;
	dst_y = dst_offset & ~1 ;
	DG_MakeLoadImagePacket( &tex_replace->clut_load, dst_fmt,
		dst_w | ( dst_x << 16 ), dst_h | ( dst_y << 16 ),
		dst_base * 64, dst_width * 64, clut ) ;

	tex_replace->rettag.qwcTag = GS_DMA_TAG( GS_DMA_ID_RET, 0 ) ;
	tex_replace->rettag.addr = 0 ;
	tex_replace->rettag.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	tex_replace->rettag.vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;

	tex_replace->tex_list = tex_list ;
	tex_replace->prev = NULL ;
	tex_replace->next = NULL ;

	return tex_replace ;
}

void DG_SetMoveReplaceTexture( DG_TEX_MOVEREPLACE *tex_replace )
{
	DG_TEX_MOVEREPLACE	*current ;
	DG_TEXTURE_LIST		*tex_list ;

	if ( tex_replace == NULL ) return ;
	GS_NativeRenderActivateMoveReplacement( tex_replace ) ;
	tex_list = tex_replace->tex_list ;

	if ( tex_list->move_link == NULL ){

		tex_list->move_link = tex_replace ;
		tex_replace->prev = NULL ;
		tex_replace->next = NULL ;
	} else {

		current = tex_list->move_link ;
		while ( current->next != NULL ){
			current = current->next ;
		}
		current->next = tex_replace ;
		tex_replace->prev = current ;
		tex_replace->next = NULL ;
	}
}

void DG_ResetMoveReplaceTexture( DG_TEX_MOVEREPLACE *tex_replace )
{
	DG_TEX_MOVEREPLACE	*prev, *next ;
	DG_TEXTURE_LIST		*tex_list ;

	if ( tex_replace == NULL ) return ;
	GS_NativeRenderDeactivateReplacement( tex_replace ) ;
	tex_list = tex_replace->tex_list ;

	prev = tex_replace->prev ;
	next = tex_replace->next ;
	if ( prev != NULL ){
		prev->next = next ;
	}
	if ( next != NULL ){
		next->prev = prev ;
	}

	if ( prev == NULL ){
		tex_list->move_link = next ;
	}
}

void DG_SetLoadReplaceTexture( DG_TEX_LOADREPLACE *tex_replace )
{
	DG_TEX_LOADREPLACE	*current ;
	DG_TEXTURE_LIST		*tex_list ;

	if ( tex_replace == NULL ) return ;
	GS_NativeRenderActivateLoadReplacement( tex_replace ) ;
	tex_list = tex_replace->tex_list ;

	if ( tex_list->load_link == NULL ){

		tex_list->load_link = tex_replace ;
		tex_replace->prev = NULL ;
		tex_replace->next = NULL ;
	} else {

		current = tex_list->load_link ;
		while ( current->next != NULL ){
			current = current->next ;
		}
		current->next = tex_replace ;
		tex_replace->prev = current ;
		tex_replace->next = NULL ;
	}
}

void DG_ResetLoadReplaceTexture( DG_TEX_LOADREPLACE *tex_replace )
{
	DG_TEX_LOADREPLACE	*prev, *next ;
	DG_TEXTURE_LIST		*tex_list ;

	if ( tex_replace == NULL ) return ;
	GS_NativeRenderDeactivateReplacement( tex_replace ) ;
	tex_list = tex_replace->tex_list ;

	prev = tex_replace->prev ;
	next = tex_replace->next ;
	if ( prev != NULL ){
		prev->next = next ;
	}
	if ( next != NULL ){
		next->prev = prev ;
	}

	if ( prev == NULL ){
		tex_list->load_link = next ;
	}
}

void DG_MakeMipmap( DG_MIPMAP *mipmap )
{
	int		i ;
	u_long64	bp, bw ;
	int		bpl[ 7 ], bwl[ 7 ] ;

	for ( i = 0 ; i <= mipmap->max_level ; i++ ){
		if ( mipmap->tex[ i ] == NULL ){
			mipmap->tex[ i ] = DG_GetTexture2( mipmap->tri_id, mipmap->tex_id[ i ] ) ;
		}
		bp = mipmap->tex[ i ]->tex_trans.tex0.data & 0x3fff ;
		bw = ( mipmap->tex[ i ]->tex_trans.tex0.data >> 14 ) & 0x3f ;
		bpl[ i ] = (int)bp ;
		bwl[ i ] = (int)bw ;
	}
	mipmap->miptbp1.data = TEX_SET_MIPTBP1( bpl[ 1 ], bwl[ 1 ], bpl[ 2 ], bwl[ 2 ],
		bpl[ 3 ], bwl[ 3 ] ) ;
	mipmap->miptbp2.data = TEX_SET_MIPTBP2( bpl[ 4 ], bwl[ 4 ], bpl[ 5 ], bwl[ 5 ],
		bpl[ 6 ], bwl[ 6 ] ) ;
}

void DG_SetMipmapLodParam( DG_MIPMAP *mipmap, float screen )
{
	int lod_k ;

	lod_k = (int)( -16.0f * GS_Logf( mipmap->z0 * screen ) /
		0x1.62e43p-1f  ) ;
	lod_k <<= mipmap->lod_l ;
	lod_k &= 0x0fff ;
	mipmap->tex1.data = SCE_GS_SET_TEX1( 0, mipmap->max_level, 1, 5, 0,
		mipmap->lod_l, lod_k ) ;
}

void DG_SetNewTextureBuffer( int tri_code, DG_TEX *tex, u_long64 offset,
			     int mode )
{

	tex->tex_trans.tex0.data += offset ;
	tex->tex_trans.tex2.data += offset ;

	if ( mode ){
		tex->tri_id = tri_code | 0x80000000 ;
	} else {
		tex->tri_id = tri_code ;
	}
}
