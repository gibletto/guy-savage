#include "mgs_type.h"
#include "libdg.h"

#define GS_CONTEXT_STREAM_TEXTURES	0x01000000u
#define TEX_STREAM_IMAGE_ADDR		0x00080000
#define TEX_STREAM_TEXTURE_BASE		0x3000

#define TEX_SIGN_EXTEND_WORD( _value ) \
	( ( int )( ( ( u_int )(_value) & 0x80000000u ) ? \
		( ( long64 )( u_int )(_value) - 0x100000000LL ) : \
		( long64 )( u_int )(_value) ) )
#define TEX_WORD_ADD( _left, _right ) \
	TEX_SIGN_EXTEND_WORD( ( u_int )(_left) + ( u_int )(_right) )

void TEX_ConfigureStream( GS_RENDER_CONTEXT *ctx, void *storeAddress,
			  int pixelMode, int resolution, int destX, int destY,
			  int destWidth, int destHeight, u_int setupFlags )
{
	DG_TEX		*texture ;
	DG_LOADIMAGE	*loadPacket ;
	u_long64	tex0 ;
	float		scale ;
	int		texturePsm ;
	int		srcWidth ;
	int		srcPsm ;
	int		width ;
	int		height ;
	int		validResolution ;

	if( storeAddress == NULL ){
		ctx->flags &= ~GS_CONTEXT_STREAM_TEXTURES ;
		return ;
	}

	ctx->flags |= GS_CONTEXT_STREAM_TEXTURES ;
	ctx->streamStoreAddress = storeAddress ;
	ctx->streamPixelMode = pixelMode ;
	ctx->streamResolution = resolution ;
	ctx->streamDestX = destX ;
	ctx->streamDestY = destY ;
	ctx->streamDestWidth = destWidth ;
	ctx->streamDestHeight = destHeight ;
	ctx->streamSetupFlags = setupFlags ;

	texture = &ctx->streamTexture ;
	loadPacket = &ctx->streamLoadPacket ;
	texture->tex_id = 0 ;
	texture->tri_id = 0 ;

	texturePsm = SCE_GS_PSMCT24 ;
	if( pixelMode == 1 || pixelMode == 3 ){
		texturePsm = SCE_GS_PSMCT16 ;
	}

	validResolution = 1 ;
	switch( resolution ){
	  case 0:
		scale = 1.0f / 512.0f ;
		tex0 = SCE_GS_SET_TEX0( TEX_STREAM_TEXTURE_BASE, 8, texturePsm,
			9, 9, 0, 0, 0, 0, 0, 0, 0 ) ;
		break ;
	  case 1:
		scale = 1.0f / 256.0f ;
		tex0 = SCE_GS_SET_TEX0( TEX_STREAM_TEXTURE_BASE, 4, texturePsm,
			8, 8, 0, 0, 0, 0, 0, 0, 0 ) ;
		break ;
	  case 2:
		scale = 1.0f / 128.0f ;
		tex0 = SCE_GS_SET_TEX0( TEX_STREAM_TEXTURE_BASE, 2, texturePsm,
			7, 7, 0, 0, 0, 0, 0, 0, 0 ) ;
		break ;
	  default:
		validResolution = 0 ;
		break ;
	}

	if( validResolution ){
		texture->u_offset = ( float )destX * scale ;
		texture->v_offset = ( float )destY * scale ;
		texture->u_scale = ( float )TEX_WORD_ADD( destX, destWidth ) * scale ;
		texture->v_scale = ( float )TEX_WORD_ADD( destY, destHeight ) * scale ;
		texture->tex_trans.tex0.data = tex0 ;
		texture->tex_trans.clamp.data = SCE_GS_SET_CLAMP( 1, 1, 0, 0, 0, 0 ) ;
	}
	texture->tex_trans.tex0.reg = GS_GIF_REG_TEX0_1 ;
	texture->tex_trans.clamp.reg = GS_REG_CLAMP_1 ;
	texture->tex_trans.giftag.tag = SCE_GIF_SET_TAG( 1, 1, 0, 0,
		SCE_GIF_PACKED, 7 ) ;
	texture->tex_trans.giftag.regs = GS_GIF_REGS_7(
		GS_GIF_REG_AD, GS_GIF_REG_AD, GS_GIF_REG_AD, GS_GIF_REG_AD,
		GS_GIF_REG_AD, GS_GIF_REG_NOP, GS_GIF_REG_NOP ) ;
	texture->tex_trans.sampler_or_test.data = SCE_GS_SET_TEX1( 1, 0, 1, 1, 0, 0, 0 ) ;
	texture->tex_trans.sampler_or_test.reg = GS_REG_TEX1_1 ;
	texture->tex_trans.tex2.data = 0 ;
	texture->tex_trans.tex2.reg = GS_REG_NOP ;
	texture->tex_trans.alpha.data = SCE_GS_SET_ALPHA( 0, 1, 0, 1, 128 ) ;
	texture->tex_trans.alpha.reg = GS_REG_ALPHA_1 ;
	texture->tex_trans.vec1.vx = texture->u_offset ;
	texture->tex_trans.vec1.vy = texture->v_offset ;
	texture->tex_trans.vec1.vz = 0.0f ;
	texture->tex_trans.vec1.vw = 0.0f ;
	texture->tex_trans.vec2.vx = texture->u_scale ;
	texture->tex_trans.vec2.vy = texture->v_scale ;
	texture->tex_trans.vec2.vz = 1.0f ;
	texture->tex_trans.vec2.vw = 1.0f ;
	if( validResolution == 0 ) return ;

	srcWidth = 0 ;
	srcPsm = SCE_GS_PSMCT32 ;
	width = 0 ;
	height = 0 ;
	switch( resolution ){
	  case 0:
		switch( pixelMode ){
		  case 0:
			srcWidth = width = 64 ;
			height = 4095 ;
			break ;
		  case 1:
			srcWidth = width = 64 ;
			height = 2048 ;
			break ;
		  case 2:
			srcWidth = width = 512 ;
			height = 512 ;
			break ;
		  case 3:
			srcWidth = width = 512 ;
			srcPsm = SCE_GS_PSMCT16 ;
			height = 512 ;
			break ;
		  default:
			return ;
		}
		break ;
	  case 1:
		switch( pixelMode ){
		  case 0:
			srcWidth = width = 64 ;
			height = 1024 ;
			break ;
		  case 1:
			srcWidth = width = 64 ;
			height = 512 ;
			break ;
		  case 2:
			srcWidth = width = 256 ;
			height = 256 ;
			break ;
		  case 3:
			srcWidth = width = 256 ;
			srcPsm = SCE_GS_PSMCT16 ;
			height = 256 ;
			break ;
		  default:
			return ;
		}
		break ;
	  case 2:
		switch( pixelMode ){
		  case 0:
			srcWidth = width = 64 ;
			height = 256 ;
			break ;
		  case 1:
			srcWidth = width = 64 ;
			height = 128 ;
			break ;
		  case 2:
			srcWidth = width = 128 ;
			height = 128 ;
			break ;
		  case 3:
			srcWidth = width = 128 ;
			srcPsm = SCE_GS_PSMCT16 ;
			height = 128 ;
			break ;
		  default:
			return ;
		}
		break ;
	  default:
		return ;
	}

	GS_SubmitPackedQuad( loadPacket, TEX_STREAM_IMAGE_ADDR, srcWidth, srcPsm,
		0, 0, width, height, storeAddress ) ;
}
