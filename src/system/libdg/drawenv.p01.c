#include "mgs_type.h"
#include "libdg.h"

#define DG_DRAWENV_FRAME_BASE		0x00080000ULL
#define DG_DRAWENV_FRAME_PAGE_SHIFT	7

void DG_SetDrawEnvFramePage( DG_DRAWENV *env, int page )
{
	env->frame.data = ( page << DG_DRAWENV_FRAME_PAGE_SHIFT ) |
		DG_DRAWENV_FRAME_BASE ;
	env->frame.reg = GS_REG_FRAME_1 ;
}

void DG_SetDrawEnvFrame( DG_DRAWENV *env, u_long64 data )
{
	env->frame.data = data ;
	env->frame.reg = GS_REG_FRAME_1 ;
	env->active |= DG_DRAWENV_FRAME ;
}

void DG_SetDrawEnvZBuf( DG_DRAWENV *env, u_long64 data )
{
	env->zbuf.data = data ;
	env->zbuf.reg = GS_REG_ZBUF_1 ;
	env->active |= DG_DRAWENV_ZBUF ;
}

void DG_SetDrawEnvXYOffset( DG_DRAWENV *env, u_long64 data )
{
	env->xyoffset.data = data ;
	env->xyoffset.reg = GS_REG_XYOFFSET_1 ;
	env->active |= DG_DRAWENV_XYOFFSET ;
}

void DG_SetDrawEnvScissor( DG_DRAWENV *env, u_long64 data )
{
	env->scissor.data = data ;
	env->scissor.reg = GS_REG_SCISSOR_1 ;
	env->active |= DG_DRAWENV_SCISSOR ;
}

void DG_SetDrawEnvPrmodecont( DG_DRAWENV *env, u_long64 data )
{
	env->prmodecont.data = data ;
	env->prmodecont.reg = GS_REG_PRMODECONT ;
	env->active |= DG_DRAWENV_PRMODECONT ;
}

void DG_SetDrawEnvColclamp( DG_DRAWENV *env, u_long64 data )
{
	env->colclamp.data = data ;
	env->colclamp.reg = GS_REG_COLCLAMP ;
	env->active |= DG_DRAWENV_COLCLAMP ;
}

void DG_SetDrawEnvTest( DG_DRAWENV *env, u_long64 data )
{
	env->test.data = data ;
	env->test.reg = GS_REG_TEST_1 ;
	env->active |= DG_DRAWENV_TEST ;
}

void DG_SetDrawEnvPabe( DG_DRAWENV *env, u_long64 data )
{
	env->pabe.data = data ;
	env->pabe.reg = GS_REG_PABE ;
	env->active |= DG_DRAWENV_PABE ;
}

void DG_SetDrawEnvTexa( DG_DRAWENV *env, u_long64 data )
{
	env->texa.data = data ;
	env->texa.reg = GS_REG_TEXA ;
	env->active |= DG_DRAWENV_TEXA ;
}

void DG_SetDrawEnvDthe( DG_DRAWENV *env, u_long64 data )
{
	env->dthe.data = data ;
	env->dthe.reg = GS_REG_DTHE ;
	env->active |= DG_DRAWENV_DTHE ;
}

void DG_SetDrawEnvDimx( DG_DRAWENV *env, u_long64 data )
{
	env->dimx.data = data ;
	env->dimx.reg = GS_REG_DIMX ;
	env->active |= DG_DRAWENV_DIMX ;
}
