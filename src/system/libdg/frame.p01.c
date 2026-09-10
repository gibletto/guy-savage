#include "mgs_type.h"
#include "libdg.h"
#include "native_display.h"
#include "native_dma_bridge.h"

#include <math.h>
#include "camera.h"

#define DG_DEFAULT_FOG_NEAR		( 20.0F * 65536.0F )
#define DG_DEFAULT_FOG_FAR		( 21.0F * 65536.0F )
#define DG_DEFAULT_CLIP_NEAR		50.0F
#define DG_DEFAULT_CLIP_FAR		( 20.0F * 65536.0F )
#define DG_INITIAL_FOG_FAR		80000.0F
#define DG_FOG_DEPTH_RANGE		255.0F
#define DG_CAMERA_NORM_EPSILON		1.0e-12F

#define DG_CLEAR_X			0x700
#define DG_CLEAR_Y			0x720
#define DG_CLEAR_WIDTH			0x200
#define DG_CLEAR_HEIGHT			0x1c0
#define DG_CLEAR_ZTEST			2
#define DG_CLEAR_REGISTER_COUNT		6

#define DG_GIFTAG_EOP			0x0000000000008000ULL
#define DG_GIFTAG_NREG_ONE		0x1000000000000000ULL
#define DG_DRAWENV_VIEW_CENTER		2048
#define DG_DRAWENV_FRAME_BASE		0x00080000ULL
#define DG_DRAWENV_FRAME_PAGE_SHIFT	7
#define DG_DRAWENV_ZBUF_DEFAULT		0x31000100ULL
#define DG_DRAWENV_TEST_DEFAULT		0x0005140bULL
#define DG_DRAWENV_TEXA_DEFAULT		0x0000008000008080ULL
#define DG_DRAWENV_DIMX_DEFAULT		0x4253061753421706ULL
#define DG_DRAWENV_TEX1_DEFAULT		0x0000000000000061ULL
#define DG_DRAWENV_TEX2_DEFAULT		0x8000000001300000ULL
#define DG_DRAWENV_DEFAULT_ACTIVE	0x000000000000f7ffULL

int		DG_Clock ;
int		DG_DisplayStatus ;
u_char		DG_FogRed ;
u_char		DG_FogGreen ;
u_char		DG_FogBlue ;
float		DG_FogSlope ;
float		DG_FogIntercept = DG_FOG_DEPTH_RANGE ;
float		DG_ClipNear = DG_DEFAULT_CLIP_NEAR ;
float		DG_ClipFar = DG_DEFAULT_CLIP_FAR ;
int		DG_FrameSkipCount ;
int		DG_DeferredBuffer = -1 ;
FVECTOR		DG_WorldUp = { 0.0F, 1.0F, 0.0F, 1.0F } ;
float		DG_FogNear ;
float		DG_FogFar = DG_INITIAL_FOG_FAR ;
DG_DRAWENV	DG_DefaultDrawEnv[ 2 ] ;
DG_CLEAR_PACKET	DG_ClearPacket ;
FVECTOR		DG_LastCameraXAxis ;
u_int		DG_FogColor ;
DG_DRAWENV	DG_SavedDrawEnv ;

void DG_SetFogColor( int r, int g, int b )
{
	DG_FogColor = ( u_int )r | ( ( u_int )g << 8 ) | ( ( u_int )b << 16 ) ;
	DG_FogBlue = b ;
	DG_FogRed = r ;
	DG_FogGreen = g ;
}

void DG_SetFogParam( float near_z, float far_z )
{
	union {
		float	f ;
		u_int	u ;
	} value ;
	volatile u_int	*renderParam ;
	float	intercept ;
	float	slope ;

	renderParam = CAM_Cameras[ 0 ].renderParam ;
	DG_FogNear = near_z ;
	slope = DG_FOG_DEPTH_RANGE / ( near_z - far_z ) ;
	DG_FogFar = far_z ;
	DG_FogSlope = slope ;
	value.f = slope ;
	renderParam[ 0 ] = value.u ;
	intercept = DG_FOG_DEPTH_RANGE - slope * near_z ;
	value.f = intercept ;
	renderParam[ 1 ] = value.u ;
	GS_MEMORY_BARRIER() ;
	DG_FogIntercept = intercept ;
}

void DG_SetClipParam( float near_z, float far_z )
{
	DG_ClipNear = near_z ;
	DG_ClipFar = far_z ;
}

void DG_DmaStart( int which )
{
	DG_DmaStartChain( which ) ;
}

void DG_DmaClear( int which )
{
	DG_DmaClearBuffer( which ) ;
}

void DG_DmaSkip( int which )
{
	DG_DmaSkipBuffer( which ) ;
}

void DG_InitFrameSystem( void )
{
	DG_DmaClear( 0 ) ;
	DG_DmaClear( 1 ) ;
	DG_ResetTextureTmpClut() ;
	DG_SetFogColor( 0, 0, 0 ) ;
	DG_SetFogParam( DG_DEFAULT_FOG_NEAR, DG_DEFAULT_FOG_FAR ) ;
	DG_SetClipParam( DG_DEFAULT_CLIP_NEAR, DG_DEFAULT_CLIP_FAR ) ;
	DG_DisplayStatus = 0 ;
	CAM_InitAll() ;
	GS_BuildDrawEnv( &DG_DefaultDrawEnv[ 0 ], &CAM_Cameras[ 0 ], 0 ) ;
	GS_BuildDrawEnv( &DG_DefaultDrawEnv[ 1 ], &CAM_Cameras[ 0 ], 1 ) ;

	DG_ClearPacket.giftag.tag = DG_GIFTAG_NREG_ONE | DG_GIFTAG_EOP | DG_CLEAR_REGISTER_COUNT ;
	DG_ClearPacket.giftag.regs = GS_GIF_REG_AD ;
	sceGsSetDefClear( &DG_ClearPacket.clear, DG_CLEAR_ZTEST,
		DG_CLEAR_X, DG_CLEAR_Y, DG_CLEAR_WIDTH, DG_CLEAR_HEIGHT,
		0, 0, 0, 0, 0 ) ;
}

void DG_InitFrameHook( int unused )
{
	( void )unused ;
}

void DG_StartFrame( void )
{
	int	which ;
	GS_NativeDisplayBeginFrame() ;

	which = 1 - DG_Clock ;
	DG_Clock = which ;

	if( DG_FrameSkipCount != 0 ){
		if( DG_DeferredBuffer < 0 ){
			DG_DeferredBuffer = which ;
		}
		DG_FrameSkipCount-- ;
		DG_DmaSkip( 1 - which ) ;
	}else if( DG_DeferredBuffer >= 0 && which == DG_DeferredBuffer ){
		DG_DmaSkip( 1 - which ) ;
	}else{
		DG_DmaStart( 1 - which ) ;
		DG_DeferredBuffer = -1 ;
	}

	DG_DmaClear( which ) ;
	DG_ClearTmpLight() ;
}

void DG_EndFrame( void )
{
	DG_DMATAG	*clearTag ;
	GS_QWORD	*packet ;
	int		packetSize ;
	int		which ;

	GS_NativeRenderQueueFrameFirst() ;

	which = DG_Clock ;
	DG_SetTextureTmpClut( which ) ;
	DG_LightReshadeChanl( which ) ;
	DG_TmpLightPreshadeChanl( which ) ;
	DG_OpenDmaTask( DG_DMA_VIF1, NULL, 0 ) ;

	packet = DG_CurrentDmaAddr ;
	packetSize = DG_PackDrawEnv( packet, &DG_DefaultDrawEnv[ which ], 0 ) ;
	clearTag = ( DG_DMATAG * )( packet + packetSize ) ;
	clearTag->qwcTag = GS_DMA_TAG( GS_DMA_ID_REF,
		sizeof( DG_CLEAR_PACKET ) / sizeof( GS_QWORD ) ) ;
	clearTag->addr = GS_NativeDmaAddress( &DG_ClearPacket ) ;
	clearTag->vif[ 1 ] = GS_VIF_CODE( sizeof( DG_CLEAR_PACKET ) / sizeof( GS_QWORD ),
		0, GS_VIF_CMD_DIRECT, 0 ) ;
	clearTag->vif[ 0 ] = 0 ;
	DG_CurrentDmaAddr = ( GS_QWORD * )( clearTag + 1 ) ;
	DG_CloseDmaTask() ;

	GS_UpdateModelList( which ) ;
	DG_ResetTextureTmpClut() ;
	DG_RefreshVAnimeChanl( which ) ;
}

void DG_MakeCameraMatrix( FMATRIX *mat, FVECTOR const *from, FVECTOR const *to )
{
	FVECTOR	x_vec ;
	FVECTOR	y_vec ;
	FVECTOR	z_vec ;
	float	invLength ;
	float	lengthSquared ;

	mat->m[ 3 ][ 0 ] = from->vx ;
	mat->m[ 3 ][ 1 ] = from->vy ;
	mat->m[ 3 ][ 2 ] = from->vz ;
	mat->m[ 3 ][ 3 ] = 1.0F ;

	z_vec.vx = to->vx - from->vx ;
	z_vec.vy = to->vy - from->vy ;
	z_vec.vz = to->vz - from->vz ;

	x_vec.vx = DG_WorldUp.vy * z_vec.vz - DG_WorldUp.vz * z_vec.vy ;
	x_vec.vy = DG_WorldUp.vz * z_vec.vx - DG_WorldUp.vx * z_vec.vz ;
	x_vec.vz = DG_WorldUp.vx * z_vec.vy - DG_WorldUp.vy * z_vec.vx ;

	if( x_vec.vx == 0.0F && x_vec.vy == 0.0F && x_vec.vz == 0.0F ){
		x_vec = DG_LastCameraXAxis ;
	}else{
		DG_LastCameraXAxis = x_vec ;
	}

	lengthSquared = x_vec.vx * x_vec.vx + x_vec.vy * x_vec.vy +
		x_vec.vz * x_vec.vz ;
	if( DG_CAMERA_NORM_EPSILON < lengthSquared ){
		invLength = 1.0F / sqrtf( lengthSquared ) ;
		x_vec.vx *= invLength ;
		x_vec.vy *= invLength ;
		x_vec.vz *= invLength ;
	}

	lengthSquared = z_vec.vx * z_vec.vx + z_vec.vy * z_vec.vy +
		z_vec.vz * z_vec.vz ;
	if( DG_CAMERA_NORM_EPSILON < lengthSquared ){
		invLength = 1.0F / sqrtf( lengthSquared ) ;
		z_vec.vx *= invLength ;
		z_vec.vy *= invLength ;
		z_vec.vz *= invLength ;
	}

	y_vec.vx = z_vec.vy * x_vec.vz - z_vec.vz * x_vec.vy ;
	y_vec.vy = z_vec.vz * x_vec.vx - z_vec.vx * x_vec.vz ;
	y_vec.vz = z_vec.vx * x_vec.vy - z_vec.vy * x_vec.vx ;

	mat->m[ 0 ][ 0 ] = x_vec.vx ;
	mat->m[ 0 ][ 1 ] = x_vec.vy ;
	mat->m[ 0 ][ 2 ] = x_vec.vz ;
	mat->m[ 1 ][ 0 ] = y_vec.vx ;
	mat->m[ 1 ][ 1 ] = y_vec.vy ;
	mat->m[ 1 ][ 2 ] = y_vec.vz ;
	mat->m[ 2 ][ 0 ] = z_vec.vx ;
	mat->m[ 2 ][ 1 ] = z_vec.vy ;
	mat->m[ 2 ][ 2 ] = z_vec.vz ;
	mat->m[ 2 ][ 3 ] = 0.0F ;
	mat->m[ 0 ][ 3 ] = 0.0F ;
	mat->m[ 1 ][ 3 ] = 0.0F ;
}

void DG_SaveDrawEnv( DG_DRAWENV const *env )
{
	DG_SavedDrawEnv = *env ;
}

void DG_RestoreDrawEnv( DG_DRAWENV *env )
{
	*env = DG_SavedDrawEnv ;
}

int DG_PackDrawEnv( GS_QWORD *dst, DG_DRAWENV const *env, int mode )
{
	DG_DMATAG	*dmaTag ;
	DG_GIFTAG	*gifTag ;
	DG_GSREG	*packet ;
	u_long64	active ;
	int		nRegs ;
	int		qwc ;

	active = env->active ;
	packet = ( DG_GSREG * )( dst + 2 ) ;

#define DG_PACK_DRAW_REG( _mask, _field ) \
	if( active & ( _mask ) ){ \
		packet->data = env->_field.data ; \
		packet->reg = env->_field.reg ; \
		packet++ ; \
	}

	DG_PACK_DRAW_REG( DG_DRAWENV_FRAME, frame ) ;
	DG_PACK_DRAW_REG( DG_DRAWENV_ZBUF, zbuf ) ;
	DG_PACK_DRAW_REG( DG_DRAWENV_XYOFFSET, xyoffset ) ;
	DG_PACK_DRAW_REG( DG_DRAWENV_SCISSOR, scissor ) ;
	DG_PACK_DRAW_REG( DG_DRAWENV_PRMODECONT, prmodecont ) ;
	DG_PACK_DRAW_REG( DG_DRAWENV_COLCLAMP, colclamp ) ;
	DG_PACK_DRAW_REG( DG_DRAWENV_TEST, test ) ;
	DG_PACK_DRAW_REG( DG_DRAWENV_PABE, pabe ) ;
	DG_PACK_DRAW_REG( DG_DRAWENV_TEXA, texa ) ;
	DG_PACK_DRAW_REG( DG_DRAWENV_DTHE, dthe ) ;
	DG_PACK_DRAW_REG( DG_DRAWENV_DIMX, dimx ) ;
	DG_PACK_DRAW_REG( DG_DRAWENV_FOGCOL, fogcol ) ;
	DG_PACK_DRAW_REG( DG_DRAWENV_TEX1, tex1 ) ;
	DG_PACK_DRAW_REG( DG_DRAWENV_TEX2, tex2 ) ;
	DG_PACK_DRAW_REG( DG_DRAWENV_SCANMSK, scanmsk ) ;

#undef DG_PACK_DRAW_REG

	nRegs = ( int )( packet - ( DG_GSREG * )( dst + 2 ) ) ;
	qwc = nRegs + 1 ;
	dmaTag = ( DG_DMATAG * )dst ;
	gifTag = ( DG_GIFTAG * )( dst + 1 ) ;
	dmaTag->qwcTag = GS_DMA_TAG( mode ? GS_DMA_ID_RET : GS_DMA_ID_CNT, qwc ) ;
	dmaTag->vif[ 0 ] = GS_VIF_CODE( 0, 0, GS_VIF_CMD_FLUSH, 0 ) ;
	gifTag->regs = GS_GIF_REG_AD ;
	dmaTag->vif[ 1 ] = GS_VIF_CODE( qwc, 0, GS_VIF_CMD_DIRECTHL, 0 ) ;
	gifTag->tag = DG_GIFTAG_NREG_ONE | DG_GIFTAG_EOP | nRegs ;

	return nRegs + 2 ;
}

void GS_BuildDrawEnv( DG_DRAWENV *env, GS_RENDER_CONTEXT const *ctx, int page )
{
	int	centerX ;
	int	centerY ;

	env->frame.data = ( ( u_long64 )page << DG_DRAWENV_FRAME_PAGE_SHIFT ) | DG_DRAWENV_FRAME_BASE ;
	env->frame.reg = GS_REG_FRAME_1 ;
	env->zbuf.data = DG_DRAWENV_ZBUF_DEFAULT ;
	env->zbuf.reg = GS_REG_ZBUF_1 ;

	centerX = ( ctx->rectX0 + ctx->rectX1 ) / 2 ;
	centerY = ( ctx->rectY0 + ctx->rectY1 ) / 2 ;
	env->xyoffset.data = ( u_long64 )( ( DG_DRAWENV_VIEW_CENTER - centerX ) << 4 ) |
		( ( u_long64 )( ( DG_DRAWENV_VIEW_CENTER - centerY ) << 4 ) << 32 ) ;
	env->xyoffset.reg = GS_REG_XYOFFSET_1 ;
	env->scissor.data = ( u_long64 )ctx->rectX0 |
		( ( u_long64 )( ctx->rectX1 - 1 ) << 16 ) |
		( ( u_long64 )ctx->rectY0 << 32 ) |
		( ( u_long64 )( ctx->rectY1 - 1 ) << 48 ) ;
	env->scissor.reg = GS_REG_SCISSOR_1 ;

	env->prmodecont.data = 1 ;
	env->prmodecont.reg = GS_REG_PRMODECONT ;
	env->colclamp.data = 1 ;
	env->colclamp.reg = GS_REG_COLCLAMP ;
	env->test.data = DG_DRAWENV_TEST_DEFAULT ;
	env->test.reg = GS_REG_TEST_1 ;
	env->pabe.data = 0 ;
	env->pabe.reg = GS_REG_PABE ;
	env->texa.data = DG_DRAWENV_TEXA_DEFAULT ;
	env->texa.reg = GS_REG_TEXA ;
	env->dthe.data = 0 ;
	env->dthe.reg = GS_REG_DTHE ;
	env->dimx.data = DG_DRAWENV_DIMX_DEFAULT ;
	env->dimx.reg = GS_REG_DIMX ;
	env->fogcol.data = ctx->drawColor ;
	env->fogcol.reg = GS_REG_FOGCOL ;
	env->tex1.data = DG_DRAWENV_TEX1_DEFAULT ;
	env->tex1.reg = GS_REG_TEX1_1 ;
	env->tex2.data = DG_DRAWENV_TEX2_DEFAULT ;
	env->tex2.reg = GS_REG_TEX2_1 ;
	env->scanmsk.data = 0 ;
	env->scanmsk.reg = GS_REG_SCANMSK ;
	env->active = DG_DRAWENV_DEFAULT_ACTIVE ;
}

void DG_ResetDrawEnv( DG_DRAWENV *env )
{
	env->active = 0 ;
}
