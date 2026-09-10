#include "mgs_type.h"
#include "libdg.h"

#define TEX_STREAM_CONVERT_QWC		19
#define TEX_STREAM_TRANSFER_QWC		5
#define TEX_STREAM_IMAGE_ADDR		0x00080000
#define TEX_STREAM_STORE_BYTES		0x00100000
#define TEX_STREAM_MAX_QWC		0x00010000

#define TEX_SIGN_EXTEND_WORD( _value ) \
	( ( int )( ( ( u_int )(_value) & 0x80000000u ) ? \
		( ( long64 )( u_int )(_value) - 0x100000000LL ) : \
		( long64 )( u_int )(_value) ) )
#define TEX_WORD_SHIFT4( _value ) \
	TEX_SIGN_EXTEND_WORD( ( u_int )(_value) << 4 )

static GS_QWORD *build_convert_quad( GS_QWORD *packet, GS_RENDER_CONTEXT const *ctx )
{
	int		dither ;
	int		x, y, width, height ;
	int		u, v, uWidth, vHeight ;

	dither = ctx->streamPixelMode & 1 ;
	x = TEX_WORD_SHIFT4( ctx->streamDestX ) ;
	y = TEX_WORD_SHIFT4( ctx->streamDestY ) ;
	width = TEX_WORD_SHIFT4( ctx->streamDestWidth ) ;
	height = TEX_WORD_SHIFT4( ctx->streamDestHeight ) ;
	u = TEX_WORD_SHIFT4( ctx->rectX0 ) ;
	v = TEX_WORD_SHIFT4( ctx->rectY0 ) ;
	uWidth = TEX_WORD_SHIFT4( ctx->width ) ;
	vHeight = TEX_WORD_SHIFT4( ctx->height ) ;

	switch ( ctx->streamResolution ){
	  case 0:
		if ( dither ){
			return GS_DrawQuad512Dither( packet, x, y, width, height,
				u, v, uWidth, vHeight ) ;
		}
		return GS_DrawQuad512( packet, x, y, width, height,
			u, v, uWidth, vHeight ) ;
	  case 1:
		if ( dither ){
			return GS_DrawQuad256Dither( packet, x, y, width, height,
				u, v, uWidth, vHeight ) ;
		}
		return GS_DrawQuad256( packet, x, y, width, height,
			u, v, uWidth, vHeight ) ;
	  case 2:
		if ( dither ){
			return GS_DrawQuad128Dither( packet, x, y, width, height,
				u, v, uWidth, vHeight ) ;
		}
		return GS_DrawQuad128( packet, x, y, width, height,
			u, v, uWidth, vHeight ) ;
	}

	return NULL ;
}

static GS_QWORD *build_store_transfer( GS_QWORD *packet, GS_RENDER_CONTEXT const *ctx )
{
	int	srcWidth, srcPsm, width, height ;
	int	valid ;

	srcWidth = 0 ;
	srcPsm = SCE_GS_PSMCT32 ;
	width = 0 ;
	height = 0 ;
	valid = 1 ;

	switch ( ctx->streamResolution ){
	  case 0:
		switch ( ctx->streamPixelMode ){
		  case 0:
			srcWidth = 64 ;
			width = 64 ;
			height = 4095 ;
			break ;
		  case 1:
			srcWidth = 64 ;
			width = 64 ;
			height = 2048 ;
			break ;
		  case 2:
			srcWidth = 512 ;
			width = 512 ;
			height = 512 ;
			break ;
		  case 3:
			srcWidth = 512 ;
			srcPsm = SCE_GS_PSMCT16 ;
			width = 512 ;
			height = 512 ;
			break ;
		  default:
			valid = 0 ;
			break ;
		}
		break ;
	  case 1:
		switch ( ctx->streamPixelMode ){
		  case 0:
			srcWidth = 64 ;
			width = 64 ;
			height = 1024 ;
			break ;
		  case 1:
			srcWidth = 64 ;
			width = 64 ;
			height = 512 ;
			break ;
		  case 2:
			srcWidth = 256 ;
			width = 256 ;
			height = 256 ;
			break ;
		  case 3:
			srcWidth = 256 ;
			srcPsm = SCE_GS_PSMCT16 ;
			width = 256 ;
			height = 256 ;
			break ;
		  default:
			valid = 0 ;
			break ;
		}
		break ;
	  case 2:
		switch ( ctx->streamPixelMode ){
		  case 0:
			srcWidth = 64 ;
			width = 64 ;
			height = 256 ;
			break ;
		  case 1:
			srcWidth = 64 ;
			width = 64 ;
			height = 128 ;
			break ;
		  case 2:
			srcWidth = 128 ;
			width = 128 ;
			height = 128 ;
			break ;
		  case 3:
			srcWidth = 128 ;
			srcPsm = SCE_GS_PSMCT16 ;
			width = 128 ;
			height = 128 ;
			break ;
		  default:
			valid = 0 ;
			break ;
		}
		break ;
	  default:
		valid = 0 ;
		break ;
	}

	if ( valid ){
		return GS_BuildImageXferTag( packet, TEX_STREAM_IMAGE_ADDR,
			srcWidth, srcPsm, 0, 0, width, height, 0 ) ;
	}
	return NULL ;
}

void TEX_ConvertAndStream( GS_RENDER_CONTEXT *ctx, u_int pass )
{
	GS_QWORD		*packet, *packetEnd, *payloadEnd ;
	int			pixelScale ;
	int			storeSize ;
	int			storeQwc ;
	u_int			shift ;

	( void )pass ;
	if( ctx == NULL || ctx->streamStoreAddress == NULL ||
		ctx->streamResolution < 0 || ctx->streamResolution > 2 ||
		ctx->streamPixelMode < 0 || ctx->streamPixelMode > 3 ) return ;
	shift = ( u_int )ctx->streamResolution << 1 ;
	pixelScale = TEX_SIGN_EXTEND_WORD( 1u << ( shift & 31 ) ) ;
	storeSize = TEX_STREAM_STORE_BYTES / pixelScale ;
	if ( ctx->streamPixelMode & 1 ){
		storeSize /= 2 ;
	}
	storeQwc = storeSize / 16 ;
	if ( storeQwc == TEX_STREAM_MAX_QWC ){
		storeQwc -= 16 ;
	}

	if( !DG_OpenDmaTaskBounded( DG_DMA_STORE, ctx->streamStoreAddress,
		storeQwc, &payloadEnd ) ) return ;
	if( payloadEnd - DG_CurrentDmaAddr <
		TEX_STREAM_CONVERT_QWC + TEX_STREAM_TRANSFER_QWC ){
		DG_CloseRawDmaTaskBounded( 1 ) ;
		return ;
	}

	packet = DG_CurrentDmaAddr ;
	( ( GS_DMATAG * )packet )->addr = 0 ;
	packetEnd = build_convert_quad( packet, ctx ) ;
	if( packetEnd != packet + TEX_STREAM_CONVERT_QWC ){
		DG_CloseRawDmaTaskBounded( 1 ) ;
		return ;
	}
	packet = packetEnd ;
	packetEnd = build_store_transfer( packet, ctx ) ;
	if( packetEnd != packet + TEX_STREAM_TRANSFER_QWC ){
		DG_CloseRawDmaTaskBounded( 1 ) ;
		return ;
	}
	DG_CurrentDmaAddr = packetEnd ;
	DG_CloseRawDmaTaskBounded( 0 ) ;
}
