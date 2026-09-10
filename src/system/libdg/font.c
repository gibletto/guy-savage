#include "mgs_type.h"
#include "libdg.h"

#include <string.h>
#include <stddef.h>

static int HUD_FontRefNum ;
static int HUD_FontCharCount ;

u_int	*HUD_FontAsciiTable ;
void	*HUD_FontAsciiBitmapBase ;
void	*HUD_FontKanjiBankTable[ HUD_FONT_MAX_BANK ] ;
void	*HUD_FontKanjiBank2Ext ;
static u_char const *rubi_data ;
static u_int ascii_glyph_count ;
int		HUD_FontLineLen = 0x24 ;
u_char	HUD_FontAACoverageTable[ 5 ] = { 0, 1, 2, 3, 3 } ;
int		HUD_FontKanjiRowCount ;
void	*HUD_FontKanjiBank0 ;

static int getcode( int code )
{
	return code & ~( HUD_FONT_TOP_KINSOKU_MASK | HUD_FONT_BACK_KINSOKU_MASK ) ;
}

static u_char const *getnextchar( int *code, u_char const *m )
{
	int a ;

	if( *m == 0x1f ){
		a = 0x8000 | ( int )( *( m + 1 ) + 0x7f ) ;
		m += 2 ;
	} else if( *m < 0x80 ){
		a = 0x8000 | ( int )*m ;
		m ++ ;
	} else {
		a = ( ( int )*m << 8 ) | ( int )*( m + 1 ) ;
		m += 2 ;
	}
	*code = a ;
	return m ;
}

void font_resident_rubi_set( u_char const *rubitop )
{
	rubi_data = rubitop ;
}

void HUD_FontSetBank( int bankIndex, void *addr )
{
	HUD_FontKanjiBankTable[ bankIndex ] = addr ;
	if( bankIndex == HUD_FONT_TYPE_GCL ){
		HUD_FontKanjiBank2Ext = ( u_char * )addr + HUD_FONT_GCL2_OFFSET ;
	}
}

void *HUD_FontKanjiAddress( u_int sjisCode )
{
	int code ;
	int pos ;
	void *top ;

	code = getcode( sjisCode ) ;
	top = HUD_FontKanjiBank0 ;

	switch( code >> 8 ){
	  case 0x81:
		pos = code - HUD_FONT_HIRA_BASE ;
		break ;
	  case 0x82:
		pos = code - HUD_FONT_KATA_BASE ;
		break ;
	  case 0x83:
		pos = code - HUD_FONT_KIGOU_BASE ;
		break ;
	  default:
		{
			int type ;

			type = ( code - 0x8400 ) / 0x400 ;
			pos = code - type * 0x400 - HUD_FONT_KANJI_BASE ;
			pos = pos - pos / 256 ;
			top = HUD_FontKanjiBankTable[ type ] ;
		}
		break ;
	}
	return ( u_char * )top + pos * HUD_FONT_GLYPH_SIZE ;
}

int HUD_FontInit( HUD_FONT_HEADER *fontHeader, u_int size )
{
	u_int bitmapOffset, glyphCount, bitmapSize, i ;
	u_int spaceEnd = ( HUD_FONT_SP_SPACE - HUD_FONT_KIGOU_BASE + 1 ) *
		HUD_FONT_GLYPH_SIZE + 1 ;

	if( fontHeader == NULL || size < sizeof( *fontHeader ) ||
		( size_t )fontHeader % _Alignof( HUD_FONT_HEADER ) != 0 ) return -1 ;
	bitmapOffset = fontHeader->asciiBitmapAndRows & 0x3ffffff ;
	if( bitmapOffset < offsetof( HUD_FONT_HEADER, asciiTable ) + sizeof( u_int ) ||
		bitmapOffset > size || bitmapOffset % sizeof( u_int ) != 0 ) return -1 ;
	if( fontHeader->kanjiBank0Offset > size ||
		spaceEnd > size - fontHeader->kanjiBank0Offset ) return -1 ;
	glyphCount = ( bitmapOffset - offsetof( HUD_FONT_HEADER, asciiTable ) ) /
		sizeof( u_int ) ;
	bitmapSize = size - bitmapOffset ;
	for( i = 0 ; i < glyphCount ; i++ ){
		u_int glyph = fontHeader->asciiTable[ i ] ;
		u_int offset = HUD_FONT_HAN_OFFSET( glyph ) ;
		u_int bytes = ( HUD_FONT_HAN_WIDTH( glyph ) + 1 ) * HUD_FONT_GLYPH_H / 4 + 1 ;

		if( offset > bitmapSize || bytes > bitmapSize - offset ) return -1 ;
	}

	HUD_FontAsciiTable = fontHeader->asciiTable ;
	HUD_FontAsciiBitmapBase = ( u_char * )fontHeader + bitmapOffset ;
	HUD_FontKanjiBank0 = ( u_char * )fontHeader + fontHeader->kanjiBank0Offset ;
	HUD_FontKanjiBankTable[ 0 ] = ( u_char * )HUD_FontKanjiBank0 + HUD_FONT_KANJI_BANK0_GAP ;
	HUD_FontKanjiRowCount = fontHeader->asciiBitmapAndRows >> 0x1a ;
	ascii_glyph_count = glyphCount ;

	memset( HUD_FontKanjiAddress( HUD_FONT_SP_SPACE ), 0, HUD_FONT_GLYPH_SIZE ) ;
	return 0 ;
}

u_int HUD_FontAsciiGlyphInfo( int charCode )
{
	if( 0 < charCode ){
		charCode -= 0x20 ;
	}
	if( ascii_glyph_count == 0 ) return 0 ;
	if( charCode < 0 || ( u_int )charCode >= ascii_glyph_count ) charCode = 0 ;
	return HUD_FontAsciiTable[ charCode ] ;
}

void HUD_FontDrawUnderline( void *dst, int x, int y, int stride, u_char color )
{
	u_char data ;
	int i, j ;

	data = 0x33 | color ;

	for( i = 0; i < 4; i++ ){
		for( j = 0; j < 4; j += 2 ){
			*( ( u_char * )dst + ( x + j ) / 2 + ( y + i ) * stride ) |= data ;
		}
	}
}

#define CONV2TO4HI( c )		( ( u_char )( ( ( (int)(c) & 0xc0 ) >> 6 ) | ( (int)(c) & 0x30 ) ) )
#define CONV2TO4LO( c )		( ( u_char )( ( ( (int)(c) & 0x0c ) >> 2 ) | ( ( (int)(c) & 0x03 ) << 4 ) ) )

int HUD_FontDrawKanjiGlyph( HUD_FONT_VRAMINFO *ctx, int x, int y, u_int code, int underline )
{
	u_char *vram ;
	u_char *p ;
	u_char color ;
	int row ;
	int i ;

	vram = ctx->vramtop ;
	row = ctx->row ;
	color = ( ctx->color << 6 ) | ( ctx->color << 2 ) ;

	if( underline != 0 ){
		int ytop ;

		ytop = ctx->l_skip / 2 + 2 ;
		if( ytop > 4 ){
			HUD_FontDrawUnderline( vram, x + HUD_FONT_GLYPH_W / 2 - 2, y - ytop, row, color ) ;
		}
	}

	vram = vram + x / 2 + y * row ;
	p = HUD_FontKanjiAddress( code ) ;

	if( x % 2 == 0 ){
		for( i = HUD_FONT_GLYPH_H; i > 0; i-- ){
			int j ;

			for( j = HUD_FONT_GLYPH_W / 4; j > 0; j-- ){
				*( vram ++ ) = CONV2TO4HI( *p ) | color ;
				*( vram ++ ) = CONV2TO4LO( *p ) | color ;
				p ++ ;
			}
			vram += row - HUD_FONT_GLYPH_W / 2 ;
		}
	} else {
		int j, cn, cp ;
		u_char d ;
		u_char *v ;

		color = ctx->color << 2 ;
		cn = 4 ;
		d = *p ;
		for( i = 0; i < HUD_FONT_GLYPH_H; i++ ){
			cp = ( 1 - x % 2 ) * 4 ;
			v = vram ;
			for( j = 0; j < HUD_FONT_GLYPH_W; j++ ){
				u_char data ;

				data = color | ( u_char )( d >> 6 ) ;
				if( --cn == 0 ){
					d = *( ++p ) ;
					cn = 4 ;
				} else {
					d = d << 2 ;
				}
				*v |= data << ( 4 - cp ) ;
				if( cp == 0 ){
					v ++ ;
					cp = 4 ;
				} else {
					cp = 0 ;
				}
			}
			vram += row ;
		}
	}
	return HUD_FONT_GLYPH_W ;
}

int HUD_FontDrawAsciiGlyph( HUD_FONT_VRAMINFO *ctx, int x, int y, u_int code, int underline )
{
	u_char *vtop, *vram, *v ;
	u_char *p, d ;
	u_char color ;
	u_int han ;
	int i, j, width, height, row ;
	int cn, cp ;

	row = ctx->row ;
	vtop = ( u_char * )ctx->vramtop ;
	vram = vtop + x / 2 + y * row ;
	code = code & 0xff ;

	if( code > 0 && code < 0xff ){
		han = HUD_FontAsciiGlyphInfo( code ) ;
		p = ( u_char * )HUD_FontAsciiBitmapBase + HUD_FONT_HAN_OFFSET( han ) ;
		width = HUD_FONT_HAN_WIDTH( han ) + 1 ;
		height = HUD_FONT_GLYPH_H ;

		color = ( ctx->color << 2 ) | ( ctx->color << 6 ) ;
		if( underline != 0 ){
			int w, ytop ;

			w = ( width + 1 ) / 2 - 2 ;
			ytop = ctx->l_skip / 2 + 2 ;
			if( ytop > 4 ){
				HUD_FontDrawUnderline( vtop, x + w, y - ytop, row, color ) ;
			}
		}

		vram += row * HUD_FONT_HAN_ROWOFF( han ) ;
		v = vram ;

		cn = 4 ;
		d = *( p ++ ) ;

		for( i = 0; i < height; i++ ){
			cp = ( 1 - x % 2 ) * 4 ;
			for( j = 0; j < width; j++ ){
				u_char data ;

				data = ( u_char )( d >> 6 ) ;
				if( --cn == 0 ){
					d = *( p ++ ) ;
					cn = 4 ;
				} else {
					d = d << 2 ;
				}
				*v &= 0xf0 >> ( 4 - cp ) ;
				*v |= ( color | data ) << ( 4 - cp ) ;
				if( cp == 0 ){
					v ++ ;
					cp = 4 ;
				} else {
					cp = 0 ;
				}
			}
			v = ( vram += row ) ;
		}
	} else {
		if( code == 0 ){
			int xx, w ;
			u_char cc ;

			cc = 0x33 | ( ctx->color << 6 ) | ( ctx->color << 2 ) ;
			xx = x % 2 ;
			for( i = 0; i < 2; i++ ){
				w = HUD_FontLineLen ;
				v = vram + row * ( HUD_FONT_GLYPH_H / 2 + i - 2 ) ;
				if( xx > 0 ){
					*v |= cc >> ( xx * 4 ) ;
					v ++ ;
					w -= 2 - xx ;
				}
				for( ; w > 1; w -= 2 ){
					*v |= cc ;
					v ++ ;
				}
				if( w > 0 ){
					xx = ( 2 - w ) * 4 ;
					*v |= cc << ( 4 - xx ) ;
					v ++ ;
				}
			}
			width = HUD_FontLineLen ;
		} else {
			return 0 ;
		}
	}
	return width ;
}

void HUD_TextWrapMark( HUD_FONT_DRAWINFO *wrap, int xmax, int x, int y )
{
	wrap->wrapMarkX = x ;
	wrap->wrapMarkY = y ;
	wrap->wrapMarkBound = xmax ;
}

void HUD_TextWrapMarkX( HUD_FONT_DRAWINFO *wrap, int xmax )
{
	wrap->wrapMarkBound = xmax ;
}

static int rubi_get_bit( u_char const *datatop, int pos )
{
	return ( datatop[ pos / 4 ] & ( 3 << ( ( 3 - ( pos % 4 ) ) * 2 ) ) ) ? 1 : 0 ;
}

static int rubi_get_pattern( u_char const *datatop, int width, int x, int y )
{

	int count ;
	int pos ;

	pos = x + y * width ;

	count = rubi_get_bit( datatop, pos ) + rubi_get_bit( datatop, pos + width ) ;
	if( x < width ){
		count += rubi_get_bit( datatop, pos + 1 ) + rubi_get_bit( datatop, pos + width + 1 ) ;
	}
	return HUD_FontAACoverageTable[ count ] ;
}

u_int HUD_FontDrawGlyphAA( HUD_FONT_VRAMINFO *ctx, int x, int y, u_int code )
{
	u_char *vram, *v ;
	u_char *p ;
	u_char color ;
	int i, j, width, height, row ;
	int cp ;

	row = ctx->row ;
	vram = ( u_char * )ctx->vramtop + x / 2 + y * row ;

	if( ( code & 0xff00 ) == 0x8000 ){
		u_int han ;

		code = code & 0xff ;
		han = HUD_FontAsciiGlyphInfo( code ) ;
		p = ( u_char * )HUD_FontAsciiBitmapBase + HUD_FONT_HAN_OFFSET( han ) ;
		width = HUD_FONT_HAN_WIDTH( han ) + 1 ;
		height = HUD_FONT_GLYPH_H ;
		vram += row * HUD_FONT_HAN_ROWOFF( han ) ;
	} else {
		p = HUD_FontKanjiAddress( code ) ;
		width = HUD_FONT_GLYPH_W ;
		height = HUD_FONT_GLYPH_H ;
	}

	v = vram ;
	color = ctx->color << 2 ;

	for( i = 0; i < height; i += 2 ){
		cp = ( 1 - x % 2 ) * 4 ;
		for( j = 0; j < width; j += 2 ){
			u_char data ;

			data = rubi_get_pattern( p, width, j, i ) ;
			*v |= ( color | data ) << ( 4 - cp ) ;
			if( cp == 0 ){
				v ++ ;
				cp = 4 ;
			} else {
				cp = 0 ;
			}
		}
		v = ( vram += row ) ;
	}

	return ( width + 1 ) / 2 ;
}

int HUD_FontMeasureString( int *outCharCount, u_char const *text )
{
	u_char const *m ;
	int n, w ;

	w = 0 ;
	n = 0 ;
	m = text ;

	for( ;; ){
		int code ;
		int width ;

		m = getnextchar( &code, m ) ;
		code = getcode( code ) ;

		if( code == HUD_FONT_CODE( '}' ) ){
			break ;
		}

		if( code < 0x8100 ){
			width = HUD_FONT_HAN_WIDTH( HUD_FontAsciiGlyphInfo( code & 0xff ) ) ;
		} else {
			width = HUD_FONT_GLYPH_H ;
		}
		w += ( width + 1 ) / 2 ;
		n ++ ;
	}
	*outCharCount = n ;
	return w ;
}

int HUD_FontDrawJustifiedLine( HUD_FONT_DRAWINFO *wrap, int width, int height, u_char const *text )
{
	int measuredWidth ;
	int count ;
	int basewidth, basey, xmax ;
	int dx, top ;
	u_char const *m ;

	measuredWidth = HUD_FontMeasureString( &count, text ) ;

	if( wrap->wrapMarkY < height ){
		xmax = wrap->wrapMarkBound ;
		if( xmax - wrap->wrapMarkX <= width / 2 ){
			basey = height ;
			basewidth = width ;
			wrap->wrapMarkX = 0 ;
		} else {
			basewidth = xmax - wrap->wrapMarkX ;
			basey = wrap->wrapMarkY ;
		}
	} else {
		xmax = wrap->wrapMarkBound ;
		basewidth = width - wrap->wrapMarkX ;
		basey = height ;
	}

	dx = 1 ;
	count = count - 1 ;
	if( count > 0 && measuredWidth - basewidth < 0 ){
		dx = ( basewidth - measuredWidth ) / count ;
		if( dx > 4 ) dx = 4 ;
		if( dx < 1 ) dx = 1 ;
	}
	measuredWidth = measuredWidth + dx * count ;

	top = wrap->wrapMarkX + ( basewidth - measuredWidth ) / 2 ;
	if( top + measuredWidth > xmax ){
		top = xmax - measuredWidth ;
	}
	if( top < 0 ) top = 0 ;

	for( m = text; ; ){
		int code ;

		m = getnextchar( &code, m ) ;
		code = getcode( code ) ;
		if( code == HUD_FONT_CODE( '}' ) ){
			break ;
		}
		top += HUD_FontDrawGlyphAA( wrap->ctx, top, basey - HUD_FONT_GLYPH_H / 2, code ) + dx ;
	}

	return 0 ;
}

void HUD_FontContextInit( HUD_FONT_VRAMINFO *ctx, void *buffer, int width, int height, int c_skip, int l_skip, u_char flags )
{
	int w, h ;

	w = width / ( HUD_FONT_GLYPH_W + c_skip ) ;
	h = height / ( HUD_FONT_GLYPH_H + l_skip ) ;

	ctx->vramtop = buffer ;
	ctx->row = width / 2 ;
	ctx->height = height ;
	ctx->c_skip = c_skip ;
	ctx->l_skip = l_skip ;
	ctx->flags = flags ;
	ctx->width = w * ( HUD_FONT_GLYPH_W + c_skip ) - c_skip ;

	if( flags & HUD_FONT_NO_ORIKAESHI ){
		ctx->cellCols = w + 1 ;
	} else {
		ctx->cellCols = w ;
	}
	ctx->cellRows = h + 1 ;

	if( l_skip >= HUD_FONT_GLYPH_H / 2 ){
		ctx->hasBox = 1 ;
	} else {
		ctx->hasBox = 0 ;
	}
	ctx->y_step = HUD_FONT_GLYPH_H + l_skip ;

	ctx->color = 0 ;
	ctx->maxWidth = 0 ;

	ctx->drawAsciiGlyph = HUD_FontDrawAsciiGlyph ;
	ctx->drawKanjiGlyph = HUD_FontDrawKanjiGlyph ;
	ctx->drawJustifiedLine = HUD_FontDrawJustifiedLine ;
}

void HUD_BuildGradientColors( u_int *out, int index, u_int color1, u_int color2 )
{
	u_int *top ;
	u_char r1, g1, b1 ;
	u_char r2, g2, b2 ;
	int r, g, b ;

	top = out + index * 4 ;

	r1 = ( u_char )color1 ;		g1 = ( u_char )( color1 >> 8 ) ;	b1 = ( u_char )( color1 >> 0x10 ) ;
	r2 = ( u_char )color2 ;		g2 = ( u_char )( color2 >> 8 ) ;	b2 = ( u_char )( color2 >> 0x10 ) ;

	top[ 0 ] = color2 ;

	r = ( r1 + r2 * 2 ) / 3 ;
	g = ( g1 + g2 * 2 ) / 3 ;
	b = ( b1 + b2 * 2 ) / 3 ;
	top[ 1 ] = HUD_FONT_RGB( r, g, b ) ;

	r = ( r1 * 5 + r2 * 3 ) / 8 ;
	g = ( g1 * 5 + g2 * 3 ) / 8 ;
	b = ( b1 * 5 + b2 * 3 ) / 8 ;
	top[ 2 ] = HUD_FONT_RGB( r, g, b ) ;

	top[ 3 ] = color1 ;
}

#define CODE( c )		( 0x8000 | (int)(c) )
#define IS_HANKAKU( c )		( (c) < 0x8100 )
#define TOP_KINSOKU_MASK	0x4000
#define BACK_KINSOKU_MASK	0x2000
#define FONT_LINE_LEN		0x24
#define DOWN_MARGINE		0x19
#define SP_SPACE		0x8301
#define SP_JMARU		0x8309
#define IS_BLOCK_END_CODE( c )	( ( (u_int)(c) - 0x8308 ) < 2 || (c) == CODE( '}' ) || (c) == CODE( ',' ) )

static inline int getcode( int code ) ;
static inline u_char const *getnextchar( int *code, u_char const *m ) ;

int HUD_FontDrawChar( HUD_FONT_DRAWINFO *wrap, int x, int y, u_int code )
{
	HUD_FONT_VRAMINFO *ctx;
	int dx;

	ctx = wrap->ctx;
	if( IS_HANKAKU( code ) ){
		dx = ( *ctx->drawAsciiGlyph )( ctx, x, y, code, wrap->put_Tdot_flag );
	} else {
		dx = ( *ctx->drawKanjiGlyph )( ctx, x, y, code, wrap->put_Tdot_flag );
	}
	return dx + ctx->c_skip;
}

int HUD_FontFlushLine( HUD_FONT_DRAWINFO *wrap, int x, int y, u_char const *text )
{
	if( wrap->ctx->hasBox == 0 ){
		return 0;
	}
	return ( *wrap->ctx->drawJustifiedLine )( wrap, x, y, text );
}

int HUD_FontGetCharCount( void )
{
	return HUD_FontCharCount;
}

u_int HUD_FontDrawString( HUD_FONT_DRAWINFO *work, u_char const *text )
{
	HUD_FONT_VRAMINFO *outinfo;
	u_char const *m;
	int x, y;
	int dx;
	u_int result;
	int orikaeshi_flag;
	int no_orikaeshi;

	outinfo = work->ctx;
	x = work->xtop;
	y = work->ytop + outinfo->l_skip;

	m = text;
	outinfo->maxWidth = 0;
	dx = 0;
	result = 0;
	orikaeshi_flag = 0;
	no_orikaeshi = 0;
	HUD_FontCharCount = 1;

	for( ;; ){
		u_char const *next;
		int mdata, code;

		if( *m == '\0' ){
			break;
		}
		next = getnextchar( &mdata, m );
		code = getcode( mdata );

		if( mdata < CODE( 0x20 ) ){
			m = next;
		} else {
			if( code == CODE( '#' ) ){
				int d;

				m = getnextchar( &d, next );
				d = getcode( d );
				switch( d ){
				  case CODE( 'R' ):
					m = getnextchar( &d, m );

				  case CODE( '{' ):
					work->block_flag = TRUE;
					if( outinfo->hasBox ){
						work->wrapMarkPending = TRUE;
						HUD_TextWrapMark( work, outinfo->width, x, y );
					}
					break;
				  case CODE( 'T' ):
					m = getnextchar( &d, m );
					work->block_flag = TRUE;
					work->put_Tdot_flag = TRUE;
					break;
				  case CODE( '-' ):
				  case 0x8312:
				  case 0x8313:

					HUD_FontLineLen = FONT_LINE_LEN;
					code = 0;
					goto DRAW;
				  case CODE( '_' ):
					HUD_FontLineLen = HUD_FONT_GLYPH_W;
					code = 0;
					goto DRAW;
				  case CODE( 'N' ):

					mdata = code = CODE( '\n' );
					break;
				  case CODE( '1' ):
					if( HUD_FontRefNum < 10 ){
						mdata = code = CODE( '0' + HUD_FontRefNum );
					} else {
						mdata = code = CODE( '*' );
					}
					goto DRAW;
				  case CODE( 0x8302 ):
				  case CODE( 0x8303 ):
				  case CODE( 0x8304 ):
				  case CODE( 0x8305 ):

					mdata = code = d;
					break;
				  default:
					break;
				}
			} else if( work->block_flag ){
				if( IS_BLOCK_END_CODE( code ) ){
					if( work->wrapMarkPending && code != CODE( '}' ) ){
						HUD_FontFlushLine( work, x, y, next );
					}
					work->wrapMarkPending = FALSE;
					do {
						m = getnextchar( &code, m );
						code = getcode( code );
					} while( code != CODE( '}' ) );
					next = getnextchar( &code, m );
					if( getcode( code ) == CODE( '#' ) ){

						m = next;
					}
					work->put_Tdot_flag = FALSE;
					work->block_flag = FALSE;
					dx = 0;
					goto NEXT;
				}
			} else if( code == CODE( '|' ) ){

				m = next;
				mdata = code = CODE( '\n' );
			}
		}

		if( mdata < CODE( 0x20 ) ){
			switch( mdata ){
			  case CODE( '\n' ):

				if( work->cr_flag == FALSE ){
					goto DO_CR;
				} else {
					work->cr_flag = FALSE;
					orikaeshi_flag = 0;
				}
				break;
			}
			continue;
		}

		work->prev_char = m;
		m = getnextchar( &mdata, m );
		code = getcode( mdata );
DRAW:
		dx = HUD_FontDrawChar( work, x, y, code );
NEXT:
		{
			u_char const *nn;
			int next_width;
			int next_mdata, next_code;
			int buf_width;

			nn = getnextchar( &next_mdata, m );
			next_code = getcode( next_mdata );
			if( IS_HANKAKU( next_code ) ){
				next_width = HUD_FONT_HAN_WIDTH( HUD_FontAsciiGlyphInfo( next_code & 0xff ) );
			} else {
				next_width = HUD_FONT_GLYPH_W;
			}

			if( outinfo->flags & HUD_FONT_NO_KINSOKU ){
				buf_width = outinfo->width;
			} else {
				buf_width = outinfo->width - HUD_FONT_GLYPH_W;
			}

			if( next_width > 0 && ( x + dx + next_width + outinfo->c_skip - 1 ) >= buf_width ){
				if( !( outinfo->flags & HUD_FONT_NO_KINSOKU ) ){
					if( mdata & BACK_KINSOKU_MASK ){

						HUD_FontDrawChar( work, x, y, SP_SPACE );
						m = work->prev_char;
						dx = 0;
					} else if( next_mdata & TOP_KINSOKU_MASK ){
						if( work->block_flag && IS_BLOCK_END_CODE( next_code ) ){

							goto NO_KINSOKU;
						} else {
							int nn_mdata;

							getnextchar( &nn_mdata, nn );
							if( code == SP_JMARU || !( nn_mdata & TOP_KINSOKU_MASK ) ){
								dx += HUD_FontDrawChar( work, x + dx, y, next_code );
								m = nn;
								no_orikaeshi = 1;
							}
						}
					}
				}
				if( no_orikaeshi == 0 ){
					orikaeshi_flag = 1;
				}
				if( work->wrapMarkPending ){
					HUD_TextWrapMarkX( work, x + dx );
				}
DO_CR:
				x += dx;
				if( outinfo->maxWidth < x ) outinfo->maxWidth = x;
				x = work->xtop;
				y = y + outinfo->y_step;
				work->lineCount ++;
				work->cr_flag = TRUE;

				if( *m != '\0' ){
					HUD_FontCharCount ++;
				}
				if( outinfo->height < y + HUD_FontKanjiRowCount + DOWN_MARGINE
					|| outinfo->cellRows <= work->lineCount ){
					if( *m != '\0' && *m != '\n' ){
						result |= HUD_FONT_RESULT_OVER;
					}
					return result;
				}
			} else {
NO_KINSOKU:

				x += dx;
				work->cr_flag = FALSE;
				if( orikaeshi_flag ){
					result |= HUD_FONT_RESULT_ORIKAESHI;
				}
			}
		}
	}
	if( outinfo->maxWidth < x ) outinfo->maxWidth = x;
	return result;
}

void HUD_TextWrapStateInit( HUD_FONT_DRAWINFO *wrap, HUD_FONT_VRAMINFO *ctx )
{
	memset( wrap, 0, sizeof( HUD_FONT_DRAWINFO ) );
	wrap->ctx = ctx;
}

void HUD_FontSetLocate( HUD_FONT_DRAWINFO *wrap, int x, int y )
{
	wrap->xtop = x;
	wrap->ytop = y;
}

void HUD_FontSetColor( HUD_FONT_DRAWINFO *wrap, int color )
{
	wrap->color = color;
	wrap->ctx->color = color;
}

void HUD_FontSetRefNum( int refnum )
{
	HUD_FontRefNum = refnum;
}
