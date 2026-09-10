#include "mgs_type.h"
#include "libdg.h"

#define GS_CLEAR_PRIM_SPRITE		6
#define GS_CLEAR_RGBAQ_ONE		0x3f80000000000000ULL
#define GS_CLEAR_TEST_DISABLE		0x00030000ULL
#define GS_CLEAR_TEST_ENABLE		0x00010000ULL

int sceGsSetDefClear( sceGsClear *clear, short ztst,
	short x, short y, short w, short h,
	u_char r, u_char g, u_char b, u_char a, u_int z )
{
	u_long64	rgbaq, xyz0, xyz1, test ;

	rgbaq = GS_CLEAR_RGBAQ_ONE |
		( u_long64 )r | ( ( u_long64 )g << 8 ) |
		( ( u_long64 )b << 16 ) | ( ( u_long64 )a << 24 ) ;

	xyz0 = ( u_long64 )( x * 16 ) |
		( ( u_long64 )( y * 16 ) << 16 ) |
		( ( u_long64 )z << 32 ) ;
	xyz1 = ( u_long64 )( ( x + w ) * 16 ) |
		( ( u_long64 )( ( y + h ) * 16 ) << 16 ) |
		( ( u_long64 )z << 32 ) ;

	clear->testa.data = GS_CLEAR_TEST_DISABLE ;
	clear->testa.reg = GS_REG_TEST_1 ;
	clear->prim.data = GS_CLEAR_PRIM_SPRITE ;
	clear->prim.reg = GS_GIF_REG_PRIM ;
	clear->rgbaq.data = rgbaq ;
	clear->rgbaq.reg = GS_GIF_REG_RGBAQ ;
	clear->xyz2a.data = xyz0 ;
	clear->xyz2a.reg = GS_GIF_REG_XYZ2 ;
	clear->xyz2b.data = xyz1 ;
	clear->xyz2b.reg = GS_GIF_REG_XYZ2 ;

	if( ztst == 0 ){
		test = GS_CLEAR_TEST_DISABLE ;
	}else{
		test = ( ( u_long64 )( ztst & 3 ) << 17 ) | GS_CLEAR_TEST_ENABLE ;
	}
	clear->testb.data = test ;
	clear->testb.reg = GS_REG_TEST_1 ;

	GS_MEMORY_BARRIER() ;
	return 6 ;
}
