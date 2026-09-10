#include <string.h>
#include <stdint.h>
#include <limits.h>

#include "mgs_type.h"
#include "libdg.h"
#include "native_texture_registry.h"


#define MAX_TEX_CACHE		( 128 )
#define TEX_SPECIAL_FLAG	0x00000002
#define TEX_SPECIAL_ID		0x006f6c83
#define TEX_SPECIAL_ALPHA	0x000000800000006aULL

int			DG_MaxTextures = 0 ;
int			DG_MaxTexBuffer = 0 ;
int			DG_SemiTransTextureBase = TEXTURE_TOP_PAGE() ;
int			DG_PermanentTextureBase = TEXTURE_TOP_PAGE() ;
u_int			DG_LastLoadTexture ;
DG_TEXTURE_LIST	*DG_TextureList[ MAX_TEX_CACHE ] ;

DECL_ALIGN16 DG_TEX DG_SystemTexture[ DG_SYSTEM_TEXTURE_COUNT ] = {
	{
		.u_scale = 1.0f, .v_scale = 1.0f,
		.tex_trans = {
			.giftag = { 0x7000000000008001ULL, 0x0ffeeeeeULL },
			.sampler_or_test = { 0x61, GS_REG_TEX1_1 },
			.tex2 = { 0, GS_REG_TEX2_1 },
			.tex0 = { 0x264120000ULL, 0x06 },
			.alpha = { 0x8000000044ULL, GS_REG_ALPHA_1 },
			.clamp = { 0x6fc017fc01aULL, GS_REG_CLAMP_1 },
		},
	},
	{
		.u_scale = 1.0f, .v_scale = 1.0f,
		.tex_trans = {
			.giftag = { 0x7000000000008001ULL, 0x0ffeeeeeULL },
			.sampler_or_test = { 0x61, GS_REG_TEX1_1 },
			.tex2 = { 0, GS_REG_TEX2_1 },
			.tex0 = { 0x264121000ULL, 0x06 },
			.alpha = { 0x8000000044ULL, GS_REG_ALPHA_1 },
			.clamp = { 0x6fc017fc01aULL, GS_REG_CLAMP_1 },
		},
	},
	{
		.u_scale = 1.0f, .v_scale = 1.0f,
		.tex_trans = {
			.giftag = { 0x7000000000008001ULL, 0x0ffeeeeeULL },
			.sampler_or_test = { 0x61, GS_REG_TEX1_1 },
			.tex2 = { 0, GS_REG_TEX2_1 },
			.tex0 = { 0x264123000ULL, 0x06 },
			.alpha = { 0x8000000044ULL, GS_REG_ALPHA_1 },
			.clamp = { 0x6fc017fc01aULL, GS_REG_CLAMP_1 },
		},
	},
	{
		.u_scale = 1.0f, .v_scale = 1.0f,
		.tex_trans = {
			.giftag = { 0x7000000000008001ULL, 0x0ffeeeeeULL },
			.sampler_or_test = { 0x61, GS_REG_TEX1_1 },
			.tex2 = { 0, GS_REG_TEX2_1 },
			.tex0 = { 0x264223000ULL, 0x06 },
			.alpha = { 0x8000000044ULL, GS_REG_ALPHA_1 },
			.clamp = { 0x6fc017fc01aULL, GS_REG_CLAMP_1 },
		},
	},
	{
		.u_scale = 1.0f, .v_scale = 1.0f,
		.tex_trans = {
			.giftag = { 0x7000000000008001ULL, 0x0ffeeeeeULL },
			.sampler_or_test = { 0x61, GS_REG_TEX1_1 },
			.tex2 = { 0, GS_REG_TEX2_1 },
			.tex0 = { 0x664020000ULL, 0x06 },
			.alpha = { 0x8000000044ULL, GS_REG_ALPHA_1 },
			.clamp = { 0x6fc017fc01aULL, GS_REG_CLAMP_1 },
		},
	},
	{
		.u_scale = 1.0f, .v_scale = 1.0f,
		.tex_trans = {
			.giftag = { 0x7000000000008001ULL, 0x0ffeeeeeULL },
			.sampler_or_test = { 0x61, GS_REG_TEX1_1 },
			.tex2 = { 0, GS_REG_TEX2_1 },
			.tex0 = { 0x664021000ULL, 0x06 },
			.alpha = { 0x8000000044ULL, GS_REG_ALPHA_1 },
			.clamp = { 0x6fc017fc01aULL, GS_REG_CLAMP_1 },
		},
	},
	{
		.u_scale = 1.0f, .v_scale = 1.0f,
		.tex_trans = {
			.giftag = { 0x7000000000008001ULL, 0x0ffeeeeeULL },
			.sampler_or_test = { 0x61, GS_REG_TEX1_1 },
			.tex2 = { 0, GS_REG_TEX2_1 },
			.tex0 = { 0x664023000ULL, 0x06 },
			.alpha = { 0x8000000044ULL, GS_REG_ALPHA_1 },
			.clamp = { 0x6fc017fc01aULL, GS_REG_CLAMP_1 },
		},
	},
	{
		.u_scale = 1.0f, .v_scale = 1.0f,
		.tex_trans = {
			.giftag = { 0x7000000000008001ULL, 0x0ffeeeeeULL },
			.sampler_or_test = { 0, GS_REG_NOP },
			.tex2 = { 0, GS_REG_TEX2_1 },
			.tex0 = { 0x620013c00ULL, 0x06 },
			.alpha = { 0x8000000044ULL, GS_REG_ALPHA_1 },
			.clamp = { 0x37c013fc00aULL, GS_REG_CLAMP_1 },
		},
	},
	{
		.u_scale = 1.0f, .v_scale = 1.0f,
		.tex_trans = {
			.giftag = { 0x7000000000008001ULL, 0x0ffeeeeeULL },
			.sampler_or_test = { 0, GS_REG_NOP },
			.tex2 = { 0, GS_REG_TEX2_1 },
			.tex0 = { 0x220013800ULL, 0x06 },
			.alpha = { 0x8000000044ULL, GS_REG_ALPHA_1 },
			.clamp = { 0x37c003fc00aULL, GS_REG_CLAMP_1 },
		},
	},
	{
		.u_scale = 1.0f, .v_scale = 1.0f,
		.tex_trans = {
			.giftag = { 0x7000000000008001ULL, 0x0ffeeeeeULL },
			.sampler_or_test = { 0, GS_REG_NOP },
			.tex2 = { 0, GS_REG_TEX2_1 },
			.tex0 = { 0x667122000ULL, 0x06 },
			.alpha = { 0x8000000044ULL, GS_REG_ALPHA_1 },
			.clamp = { 0x6fc017fc01aULL, GS_REG_CLAMP_1 },
		},
	},
	{
		.u_scale = 1.0f, .v_scale = 1.0f,
		.tex_trans = {
			.giftag = { 0x7000000000008001ULL, 0x0ffeeeeeULL },
			.sampler_or_test = { 1, GS_REG_TEX1_1 },
			.tex2 = { 0, GS_REG_TEX2_1 },
			.tex0 = { 0x267120000ULL, 0x06 },
			.alpha = { 0x8000000044ULL, GS_REG_ALPHA_1 },
			.clamp = { 0x6fc017fc01aULL, GS_REG_CLAMP_1 },
		},
	},
	{
		.u_scale = 1.0f, .v_scale = 1.0f,
		.tex_trans = {
			.giftag = { 0x7000000000008001ULL, 0x0ffeeeeeULL },
			.sampler_or_test = { 1, GS_REG_TEX1_1 },
			.tex2 = { 0, GS_REG_TEX2_1 },
			.tex0 = { 0x267121000ULL, 0x06 },
			.alpha = { 0x8000000044ULL, GS_REG_ALPHA_1 },
			.clamp = { 0x6fc017fc01aULL, GS_REG_CLAMP_1 },
		},
	},
	{
		.u_scale = 1.0f, .v_scale = 1.0f,
		.tex_trans = {
			.giftag = { 0x7000000000008001ULL, 0x0ffeeeeeULL },
			.sampler_or_test = { 1, GS_REG_TEX1_1 },
			.tex2 = { 0, GS_REG_TEX2_1 },
			.tex0 = { 0x267122000ULL, 0x06 },
			.alpha = { 0x8000000044ULL, GS_REG_ALPHA_1 },
			.clamp = { 0x6fc017fc01aULL, GS_REG_CLAMP_1 },
		},
	},
	{
		.u_scale = 1.0f, .v_scale = 1.0f,
		.tex_trans = {
			.giftag = { 0x7000000000008001ULL, 0x0ffeeeeeULL },
			.sampler_or_test = { 1, GS_REG_TEX1_1 },
			.tex2 = { 0, GS_REG_TEX2_1 },
			.tex0 = { 0x267123000ULL, 0x06 },
			.alpha = { 0x8000000044ULL, GS_REG_ALPHA_1 },
			.clamp = { 0x6fc017fc01aULL, GS_REG_CLAMP_1 },
		},
	},
} ;

typedef struct _DG_KMS_DEF {
	u_int	data_format ;
	u_int	n_models ;
	u_int	n_x_models ;
	u_int	texture ;
} DG_KMS_DEF ;

DG_TEX *DG_GetSystemTexture( int index )
{
	return &DG_SystemTexture[ index ] ;
}

void DG_InitTextureCache( void )
{
	int i ;

	GS_NativeTextureReset() ;
	for ( i = 0 ; i < DG_MaxTextures ; i++ ){
		MEM_Free( DG_TextureList[ i ] ) ;
		DG_TextureList[ i ] = NULL ;
	}
	DG_MaxTextures = 0 ;
	DG_MaxTexBuffer = 0 ;
	DG_SemiTransTextureBase = 0x0c0000 ;
	DG_PermanentTextureBase = 0x0c0000 ;
}

typedef struct {
	DG_TEX *textures;
	int *texels;
	int *clut;
} TRI_IMAGE_VIEW;

static u_int TriReadWord( u_char const *data )
{
	return (u_int)data[0] | (u_int)data[1] << 8 |
		(u_int)data[2] << 16 | (u_int)data[3] << 24;
}

static int TriImageRange( u_int offset, u_int pages, u_int size, u_int recordsEnd )
{
	return offset <= size && offset % 16 == 0 &&
		pages <= (size - offset) / 256 && (pages == 0 || offset >= recordsEnd);
}

static int TriImageView( void *data, u_int size, TRI_IMAGE_VIEW *view )
{
	u_char *bytes = data;
	u_int count, texPages, clutPages, texOffset, clutOffset, recordsEnd;
	if( data == NULL || (uintptr_t)data % 16 != 0 ||
		size < sizeof(TRI_FILEHEADER) || (uintptr_t)data > UINTPTR_MAX - size ) return 0;
	count = TriReadWord( bytes + 16 );
	if( count > (size - sizeof(TRI_FILEHEADER)) / sizeof(DG_TEX) ) return 0;
	recordsEnd = sizeof(TRI_FILEHEADER) + count * sizeof(DG_TEX);
	texPages = TriReadWord( bytes + 4 );
	clutPages = TriReadWord( bytes + 12 );
	texOffset = TriReadWord( bytes + 24 );
	clutOffset = TriReadWord( bytes + 28 );
	if( texPages > INT_MAX / 256 || clutPages > INT_MAX / 256 - texPages ||
		!TriImageRange( texOffset, texPages, size, recordsEnd ) ||
		!TriImageRange( clutOffset, clutPages, size, recordsEnd ) ) return 0;
	view->textures = (DG_TEX *)(bytes + sizeof(TRI_FILEHEADER));
	view->texels = (int *)(bytes + texOffset);
	view->clut = (int *)(bytes + clutOffset);
	return 1;
}

int DG_LoadInitTriBuf( void *buf, int code, DG_TEXTURE_LIST *list, u_int size )
{
	TRI_FILEHEADER	*header ;
	TRI_IMAGE_VIEW image;
	DG_TEX		*tex ;
	int		init_flag, i, flag ;

	if( list == NULL || DG_MaxTextures < 0 || DG_MaxTextures >= MAX_TEX_CACHE ||
		!TriImageView( buf, size, &image ) ) return -1;
	init_flag = code < 0 ;
	code &= 0x00ffffff ;
	DBG_Printf( "Loadinit TRI addr=%08x code=%d\n", buf, code ) ;
	DG_TextureList[ DG_MaxTextures++ ] = list ;

	memset( list, 0, sizeof( DG_TEXTURE_LIST ) ) ;

	list->header = header = buf ;
	list->textures = image.textures ;
	list->code = code ;
	list->texture_dirty = 0 ;
	list->texture_image = image.texels ;
	list->clut_image = image.clut ;
	list->tex_size = ( header->tex_size + header->clut_size ) * 64 * 4 ;

	LoadImageTriTextureData( list, init_flag ) ;
	DG_LastLoadTexture = code ;

	flag = 0 ;
	tex = list->textures ;
	for ( i = header->n_textures ; i > 0 ; i--, tex++ ){
		if ( tex->flags & TEX_SPECIAL_FLAG ){
			flag = 1 ;
			break ;
		}
	}
	if ( flag ){
		tex = list->textures ;
		for ( i = header->n_textures ; i > 0 ; i--, tex++ ){
			if ( ( tex->flags & TEX_SPECIAL_FLAG ) && tex->tex_id == TEX_SPECIAL_ID ){
				tex->tex_trans.alpha.data = TEX_SPECIAL_ALPHA ;
				DBG_Printf( "Loop %x %x!!\n" ) ;
			}
		}
	}

	if ( !GS_NativeTextureRegisterTri( list ) ){
		DBG_Printf( "native TRI texture registration failed: %06x\n", code ) ;
	}

	return 1 ;
}

int DG_LoadInitTri( void *buf, int code, u_int size )
{
	DG_TEXTURE_LIST *list ;
	TRI_IMAGE_VIEW image;
	int result;

	if( DG_MaxTextures < 0 || DG_MaxTextures >= MAX_TEX_CACHE ||
		!TriImageView( buf, size, &image ) ) return -1;
	list = MEM_Alloc( sizeof( DG_TEXTURE_LIST ), 2, 16 ) ;
	if( list == NULL ) return -1;
	result = DG_LoadInitTriBuf( buf, code, list, size ) ;
	if( result < 0 ) MEM_Free( list );
	return result;
}

void *DG_FreeTextureCache( void *buf )
{
	int		i ;
	void		*res ;

	for ( i = 0 ; i < DG_MaxTextures ; i++ ){
		if ( DG_TextureList[ i ]->header == buf ){
			res = DG_TextureList[ i ] ;
			GS_NativeTextureUnregisterTri( res ) ;
			for ( ; i < ( DG_MaxTextures - 1 ) ; i++ ){
				DG_TextureList[ i ] = DG_TextureList[ i + 1 ] ;
			}
			DG_MaxTextures-- ;
			return res ;
		}
	}
	return NULL ;
}

void DG_SetTextureTmpClut( int which )
{
	int			i ;
	DG_TEXTURE_LIST		*tex_list, **tex_list_p ;

	tex_list_p = DG_TextureList ;
	for ( i = DG_MaxTextures ; i > 0 ; i--, tex_list_p++ ){

		tex_list = *tex_list_p ;
		if ( tex_list->tmp_clut_image == NULL ||
		     tex_list->header->compress_flag & TRI_FLAG_STATIC ){
			tex_list->tex_packet[ which ].clut.dmatag1.addr = GS_NativeDmaAddress( tex_list->clut_image ) ;
		} else {
			tex_list->tex_packet[ which ].clut.dmatag1.addr = GS_NativeDmaAddress( tex_list->tmp_clut_image ) ;
		}
	}
}

void DG_ResetTextureTmpClut( void )
{
	int i ;

	for ( i = 0 ; i < DG_MaxTextures ; i++ ){
		DG_TextureList[ i ]->tmp_clut_image = NULL ;
	}
}

DG_TEX *DG_GetTexture( unsigned int code )
{
	int		i, j ;
	DG_TEX	*tex ;

	for ( i = 0 ; i < DG_MaxTextures ; i++ ){
		if ( DG_TextureList[ i ]->header->compress_flag & TRI_FLAG_TRANS ){
			tex = DG_TextureList[ i ]->textures ;
			for ( j = DG_TextureList[ i ]->header->n_textures ; j > 0 ; j--, tex++ ){
				if ( tex->tex_id == code ) return tex ;
			}
		}
	}

	for ( i = 0 ; i < DG_MaxTextures ; i++ ){
		if ( !( DG_TextureList[ i ]->header->compress_flag & TRI_FLAG_TRANS ) ){
			tex = DG_TextureList[ i ]->textures ;
			for ( j = DG_TextureList[ i ]->header->n_textures ; j > 0 ; j--, tex++ ){
				if ( tex->tex_id == code ) return tex ;
			}
		}
	}
	if ( DG_MaxTextures != 0 ) return DG_TextureList[ 0 ]->textures ;
	return NULL ;
}

DG_TEX *DG_GetTexture2( unsigned int tri_code, unsigned int code )
{
	int		i, j ;
	DG_TEX		*tex ;

	for ( i = 0 ; i < DG_MaxTextures ; i++ ){
		if ( (unsigned int)DG_TextureList[ i ]->code != tri_code ) continue ;
		tex = DG_TextureList[ i ]->textures ;
		for ( j = DG_TextureList[ i ]->header->n_textures ; j > 0 ; j--, tex++ ){
			if ( tex->tex_id == code ) return tex ;
		}
	}

	for ( i = 0 ; i < DG_MaxTextures ; i++ ){
		if ( !( DG_TextureList[ i ]->header->compress_flag & TRI_FLAG_TRANS ) ) continue ;
		tex = DG_TextureList[ i ]->textures ;
		for ( j = DG_TextureList[ i ]->header->n_textures ; j > 0 ; j--, tex++ ){
			if ( tex->tex_id == code ) return tex ;
		}
	}
	if ( DG_MaxTextures != 0 ) return DG_TextureList[ 0 ]->textures ;
	return NULL ;
}

DG_TEX_PACKET *DG_GetTexturePacket( unsigned int code )
{
	int			i ;
	DG_TEXTURE_LIST		**tex_list_p ;

	tex_list_p = DG_TextureList ;
	for ( i = DG_MaxTextures ; i > 0 ; i--, tex_list_p++ ){
		if ( ( unsigned int )( *tex_list_p )->code == code ){
			return &( *tex_list_p )->tex_packet[ DG_Clock ] ;
		}
	}
	return NULL ;
}

DG_TEXTURE_LIST *DG_GetTextureList( unsigned int code )
{
	int			i ;
	DG_TEXTURE_LIST		**tex_list_p ;

	tex_list_p = DG_TextureList ;
	for ( i = DG_MaxTextures ; i > 0 ; i--, tex_list_p++ ){
		if ( ( ( unsigned int )( *tex_list_p )->code & STR_STRCODE_MASK ) == code ){
			return *tex_list_p ;
		}
	}
	return NULL ;
}

int DG_IndexTextureObject( int id )
{
	int		i ;
	DG_TEXTURE_LIST		*tex_list ;

	for ( i = 0 ; i < DG_MaxTextures ; i++ ){
		tex_list = DG_TextureList[ i ] ;
		if ( tex_list->header->compress_flag & TRI_FLAG_TRANS ) continue ;
		if ( tex_list->code == id ) return i ;
	}
	return i ;
}

int DG_SearchTriFromKms( DG_KMS_DEF *def )
{
	return def->texture ;
}

int DG_SearchTriFromTex( DG_TEX *org )
{
	return org->tri_id ;
}
