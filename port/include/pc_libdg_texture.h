#ifndef GS_PC_LIBDG_TEXTURE_H
#define GS_PC_LIBDG_TEXTURE_H

#include <stddef.h>

#include "mgs_type.h"

#define STR_STRCODE_MASK		0x00ffffffU
#define TRI_FLAG_TRANS		0x00000002
#define TRI_FLAG_STATIC		0x00000004
#define TEXTURE_TOP_PAGE()	0x000c0000
#define DG_SYSTEM_TEXTURE_COUNT 14

#if defined( _MSC_VER )
#define GS_PC_ALIGN16	__declspec( align( 16 ) )
#else
#define GS_PC_ALIGN16	__attribute__( ( aligned( 16 ) ) )
#endif

/* Must stay word-for-word the game's GS_DMATAG (src/system/libdg/libdg.h):
   addr is the tag's 32-bit address word, encoded by GS_NativeDmaAddress. */
typedef GS_PC_ALIGN16 struct _DG_DMATAG {
	u_int	qwcTag ;
	u_int	addr ;
	u_int	vif[ 2 ] ;
} DG_DMATAG ;

typedef GS_PC_ALIGN16 struct _DG_GIFTAG {
	u_long64	tag ;
	u_long64	regs ;
} DG_GIFTAG ;

typedef GS_PC_ALIGN16 struct _DG_GSREG {
	u_long64	data ;
	u_long64	reg ;
} DG_GSREG ;

typedef struct _TRI_FILEHEADER {
	u_int	tex_offset ;
	u_int	tex_size ;
	u_int	clut_offset ;
	u_int	clut_size ;
	u_int	n_textures ;
	u_int	compress_flag ;
	u_int	texel_addr ;
	u_int	clut_addr ;
} TRI_FILEHEADER ;

typedef struct _DG_LOADIMAGE {
	DG_DMATAG	dmatag0 ;
	DG_GIFTAG	giftag0 ;
	DG_GSREG	bitbltbuf ;
	DG_GSREG	trxpos ;
	DG_GSREG	trxreg ;
	DG_GSREG	trxdir ;
	DG_GIFTAG	giftag1 ;
	DG_DMATAG	dmatag1 ;
} DG_LOADIMAGE ;

typedef struct _DG_TEX_TRANS {
	DG_GIFTAG	giftag ;
	DG_GSREG	sampler_or_test ;
	DG_GSREG	tex2 ;
	DG_GSREG	tex0 ;
	DG_GSREG	alpha ;
	DG_GSREG	clamp ;
	FVECTOR		vec1 ;
	FVECTOR		vec2 ;
} DG_TEX_TRANS ;

typedef struct _DG_TEX {
	float		u_offset ;
	float		v_offset ;
	float		u_scale ;
	float		v_scale ;
	u_int		tex_id ;
	u_int		tri_id ;
	int		flags ;
	u_int		texture_handle ;
	DG_TEX_TRANS	tex_trans ;
} DG_TEX ;

typedef struct _DG_TEX_PACKET {
	DG_LOADIMAGE	texel0 ;
	DG_LOADIMAGE	texel1 ;
	DG_LOADIMAGE	clut ;
	DG_DMATAG	rettag ;
} DG_TEX_PACKET ;

typedef struct _DG_TEXTURE_LIST {
	DG_TEX_PACKET	tex_packet[ 2 ] ;
	u_long64	load_tex0 ;
	int		code ;
	int		load_tex_base ;
	int		load_clut_base ;
	TRI_FILEHEADER	*header ;
	DG_TEX		*textures ;
	int		*texture_image ;
	int		*clut_image ;
	int		*tmp_clut_image ;
	int		tex_size ;
	short		texture_dirty ;
	short		prio ;
	void		*load_link ;
	void		*move_link ;
	int		pad[ 2 ] ;
} DG_TEXTURE_LIST ;

typedef struct _DG_TEX_LOADREPLACE {
	DG_LOADIMAGE texel_load;
	DG_LOADIMAGE clut_load;
	DG_DMATAG rettag;
	DG_TEXTURE_LIST *tex_list;
	struct _DG_TEX_LOADREPLACE *prev;
	struct _DG_TEX_LOADREPLACE *next;
} DG_TEX_LOADREPLACE;

typedef struct _DG_MOVEIMAGE {
	DG_DMATAG dmatag;
	DG_GIFTAG giftag;
	DG_GSREG bitbltbuf;
	DG_GSREG trxpos;
	DG_GSREG trxreg;
	DG_GSREG trxdir;
} DG_MOVEIMAGE;

typedef struct _DG_TEX_MOVEREPLACE {
	DG_MOVEIMAGE texel_move;
	DG_MOVEIMAGE clut_move;
	DG_DMATAG rettag;
	DG_TEXTURE_LIST *tex_list;
	struct _DG_TEX_MOVEREPLACE *prev;
	struct _DG_TEX_MOVEREPLACE *next;
} DG_TEX_MOVEREPLACE;

typedef char GS_PC_TRI_FILEHEADER_size_check[
	sizeof( TRI_FILEHEADER ) == 0x20 ? 1 : -1 ] ;
typedef char GS_PC_DG_TEX_size_check[
	sizeof( DG_TEX ) == 0xa0 ? 1 : -1 ] ;
typedef char GS_PC_DG_TEX_tex0_check[
	offsetof( DG_TEX, tex_trans.tex0 ) == 0x50 ? 1 : -1 ] ;
/* These three carry bookkeeping pointers, so their sizes move with pointer
   width. The constants are the same ones libdg.h pins, offsets included, which
   is what keeps this mirror byte-for-byte the game's own declaration. */
typedef char GS_PC_DG_TEXTURE_LIST_size_check[
	sizeof( DG_TEXTURE_LIST ) == 0x340 + 8 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_PC_DG_TEXTURE_LIST_tex0_check[
	offsetof( DG_TEXTURE_LIST, load_tex0 ) == 0x320 ? 1 : -1 ] ;
typedef char GS_PC_DG_TEXTURE_LIST_header_check[
	offsetof( DG_TEXTURE_LIST, header ) == 0x330 + sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_PC_DG_TEXTURE_LIST_links_check[
	offsetof( DG_TEXTURE_LIST, load_link ) == 0x338 + 6 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_PC_DG_TEX_LOADREPLACE_size_check[
	sizeof( DG_TEX_LOADREPLACE ) == 0x110 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_PC_DG_TEX_LOADREPLACE_links_check[
	offsetof( DG_TEX_LOADREPLACE, tex_list ) == 0x110 ? 1 : -1 ] ;
typedef char GS_PC_DG_TEX_MOVEREPLACE_size_check[
	sizeof( DG_TEX_MOVEREPLACE ) == 0xd0 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char GS_PC_DG_TEX_MOVEREPLACE_links_check[
	offsetof( DG_TEX_MOVEREPLACE, tex_list ) == 0xd0 ? 1 : -1 ] ;

extern int		DG_MaxTextures ;
extern int		DG_MaxTexBuffer ;
extern int		DG_SemiTransTextureBase ;
extern int		DG_PermanentTextureBase ;
extern u_int		DG_LastLoadTexture ;
extern DG_TEXTURE_LIST	*DG_TextureList[ 128 ] ;
extern DG_TEX		DG_SystemTexture[ DG_SYSTEM_TEXTURE_COUNT ] ;
extern int		DG_Clock ;

void	*MEM_Alloc( u_int size, u_int heapId, u_int align ) ;
void	MEM_Free( void *ptr ) ;
int	DBG_Printf( char const *format, ... ) ;

void	DG_InitTextureCache( void ) ;
int	DG_LoadInitTri( void *buf, int code ) ;
DG_TEX	*DG_GetTexture( unsigned int code ) ;
DG_TEX	*DG_GetSystemTexture( int index ) ;

#endif
