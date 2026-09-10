#include "mgs_type.h"
#include "libdg.h"

#define TEX_SIGN_EXTEND_WORD( _value ) \
	( ( int )( ( ( u_int )(_value) & 0x80000000u ) ? \
		( ( long64 )( u_int )(_value) - 0x100000000LL ) : \
		( long64 )( u_int )(_value) ) )
#define TEX_WORD_MUL( _left, _right ) \
	TEX_SIGN_EXTEND_WORD( ( u_int )(_left) * ( u_int )(_right) )

static void DG_SetDefLoadTextureImage( DG_TEX_PACKET *tex, int base, int size,
					       void *image, int clut_size, void *clut_image ) ;

void *DG_MakeLoadImagePacket( void *tag_addr, int fmt, int width, int height,
				      int vram_addr, int vram_width, void *tex_addr )
{

	DG_LOADIMAGE	*loadimage ;
	int			oft_x, oft_y, dma_size, area ;

	oft_x = width >> 16 ;
	oft_y = height >> 16 ;
	width &= 0xffff ;
	height &= 0xffff ;
	area = TEX_WORD_MUL( width, height ) ;

	switch ( fmt ){
	  case SCE_GS_PSMCT32:
		dma_size = area / 4 ;
		break ;
	  case SCE_GS_PSMCT16:
	  case SCE_GS_PSMCT16S:
		dma_size = area / 8 ;
		break ;
	  case SCE_GS_PSMT8:
	  case SCE_GS_PSMT8H:
		dma_size = area / 16 ;
		break ;
	  case SCE_GS_PSMT4:
	  case SCE_GS_PSMT4HL:
	  case SCE_GS_PSMT4HH:
		dma_size = area / 32 ;
		break ;
	  default:
		dma_size = area / 4 ;
		break ;
	}

	loadimage = ( DG_LOADIMAGE * )tag_addr ;

	loadimage->dmatag0.qwcTag = DMATAG_SET_QWC( DMATAG_ID_CNT, 6 ) ;
	loadimage->dmatag0.addr = 0 ;
	loadimage->dmatag0.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	loadimage->dmatag0.vif[ 1 ] = SCE_VIF1_SET_DIRECT( 6, 0 ) ;

	loadimage->giftag0.tag = SCE_GIF_SET_TAG( 4, 0, 0, 0, SCE_GIF_PACKED, 1 ) ;
	loadimage->giftag0.regs = GS_GIF_REG_AD ;

	loadimage->bitbltbuf.reg = GS_REG_BITBLTBUF ;
	loadimage->bitbltbuf.data = SCE_GS_SET_BITBLTBUF( 0, 0, 0,
		vram_addr / 64, vram_width / 64, fmt ) ;
	loadimage->trxpos.reg = GS_REG_TRXPOS ;
	loadimage->trxpos.data = SCE_GS_SET_TRXPOS( 0, 0, oft_x, oft_y, 0 ) ;
	loadimage->trxreg.reg = GS_REG_TRXREG ;
	loadimage->trxreg.data = SCE_GS_SET_TRXREG( width, height ) ;
	loadimage->trxdir.reg = GS_REG_TRXDIR ;
	loadimage->trxdir.data = SCE_GS_SET_TRXDIR( 0 ) ;

	loadimage->giftag1.tag = SCE_GIF_SET_TAG( dma_size, 1, 0, 0, SCE_GIF_IMAGE, 0 ) ;
	loadimage->giftag1.regs = 0x00000000 ;

	loadimage->dmatag1.qwcTag = DMATAG_SET_QWC( DMATAG_ID_REF, dma_size ) ;
	loadimage->dmatag1.addr = GS_NativeDmaAddress( tex_addr ) ;
	loadimage->dmatag1.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	if ( dma_size != 0 ){
		loadimage->dmatag1.vif[ 1 ] = SCE_VIF1_SET_DIRECT( dma_size, 0 ) ;
	} else {
		loadimage->dmatag1.vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;
	}

	return &loadimage[ 1 ] ;
}

void LoadImageTriTextureData( DG_TEXTURE_LIST *tex_list, int init_flag )
{
	int		j, flag, texture_base, mode, clut_page_size ;
	u_int		tri_code ;
	DG_TEX		*tex ;

	flag = tex_list->header->compress_flag ;

	clut_page_size = ( tex_list->header->clut_size + 31 ) & ~31 ;

	if ( flag & TRI_FLAG_TRANS ){
		DBG_Printf( "load base: %08x\n", DG_SemiTransTextureBase ) ;

		texture_base = DG_SemiTransTextureBase / 64 ;
		DG_SemiTransTextureBase +=
			( tex_list->header->tex_size + clut_page_size ) * 64 ;
		DBG_Printf( "semi trans textures : last base %08x\n",
			DG_SemiTransTextureBase ) ;
		mode = 1 ;
	} else {
		tri_code = tex_list->code & STR_STRCODE_MASK ;
		if ( tri_code == STR_Strcode( ( u_char const * )"permeat_comb" ) ||
		     tri_code == STR_Strcode( ( u_char const * )"res_permeat_comb" ) ){
			DBG_Printf( "load base: %08x\n", DG_PermanentTextureBase ) ;
			texture_base = DG_PermanentTextureBase / 64 ;
			DG_PermanentTextureBase +=
				( tex_list->header->tex_size + clut_page_size ) * 64 ;
			DBG_Printf( "permeat textures : last base %08x\n",
				DG_PermanentTextureBase ) ;
		} else {
			DBG_Printf( "load base: %08x\n", TEXTURE_TOP_PAGE() ) ;
			if ( (u_int)( ( tex_list->header->tex_size +
					tex_list->header->clut_size ) * 64 ) > TEXTURE_UPLOAD_LIMIT ){
				DBG_Printf( "warning:texture over (%x:%d byte over)\n",
					TEXTURE_TOP_PAGE(),
					( ( tex_list->header->tex_size + clut_page_size ) * 64
						- TEXTURE_UPLOAD_LIMIT ) * 4 ) ;
			}

			texture_base = TEXTURE_TOP_PAGE() / 64 ;
		}
		mode = 0 ;
	}

	tex_list->load_tex_base = texture_base ;
	tex_list->load_clut_base = texture_base + tex_list->header->tex_size ;
	tex_list->load_tex0 = (u_long64)tex_list->load_tex_base +
		( (u_long64)tex_list->load_clut_base << 37 ) ;

	tex = tex_list->textures ;
	for ( j = tex_list->header->n_textures ; j > 0 ; j--, tex++ ){
		if ( init_flag == 0 ){
			DG_SetNewTextureBuffer( tex_list->code, tex, tex_list->load_tex0, mode ) ;
		}
	}

	DG_SetDefLoadTextureImage( &tex_list->tex_packet[ 0 ],
		texture_base, tex_list->header->tex_size, tex_list->texture_image,
		tex_list->header->clut_size, tex_list->clut_image ) ;
	DG_SetDefLoadTextureImage( &tex_list->tex_packet[ 1 ],
		texture_base, tex_list->header->tex_size, tex_list->texture_image,
		tex_list->header->clut_size, tex_list->clut_image ) ;
}

static void DG_SetDefLoadTextureImage( DG_TEX_PACKET *tex, int base, int size,
					       void *image, int clut_size, void *clut_image )
{
	int	size1, size2 ;

	if ( size > 4094 ){
		DBG_Printf( "texture size over !!(%d)\n", size - 4094 ) ;
		size = 4094 ;
	}
	if ( size >= 2048 ){
		size1 = 2047 ;
		size2 = size - 2047 ;
		DBG_Printf( "extend trans %d %d %d\n", size1, size2, size ) ;
	} else {
		size1 = size ;
		size2 = 0 ;
	}

	DG_MakeLoadImagePacket( &tex->texel0, SCE_GS_PSMCT32,
		64, size1, base * 64, 64, image ) ;

	DG_MakeLoadImagePacket( &tex->texel1, SCE_GS_PSMCT32,
		64, size2 | ( ( size1 & 31 ) << 16 ),
		( base + ( size1 & ~31 ) ) * 64, 64,
		( void * )( (u_char *)image + size1 * 16 * 16 ) ) ;

	DG_MakeLoadImagePacket( &tex->clut, SCE_GS_PSMCT32,
		64, clut_size, ( base + size ) * 64, 64, clut_image ) ;
	tex->texel0.giftag1.tag &= ~SCE_GIF_SET_TAG( 0, 1, 0, 0, 0, 0 ) ;
	tex->texel1.giftag1.tag &= ~SCE_GIF_SET_TAG( 0, 1, 0, 0, 0, 0 ) ;

	tex->rettag.qwcTag = DMATAG_SET_QWC( DMATAG_ID_RET, 0 ) ;
	tex->rettag.vif[ 0 ] = SCE_VIF1_SET_NOP( 0 ) ;
	tex->rettag.vif[ 1 ] = SCE_VIF1_SET_NOP( 0 ) ;
}
