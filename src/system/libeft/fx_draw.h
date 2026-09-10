#ifndef __FX_DRAW_H__
#define __FX_DRAW_H__

#include "libeft.h"
#include "../libdg/draw_workspace.h"
#include "../libdg/native_clip.h"

#define FX_CLIP_FAR				0x01
#define FX_CLIP_NEAR			0x02
#define FX_CLIP_FRUSTUM_A		0x04
#define FX_CLIP_FRUSTUM_B		0x08
#define FX_CLIP_ALLIN			0x10
#define FX_CLIP_FRUSTUM_MASK	( FX_CLIP_FRUSTUM_A | FX_CLIP_FRUSTUM_B )
#define FX_CLIPLINK_READY_MASK	0x13

#define FX_DRAW_TYPE_SPRITE		0
#define FX_DRAW_TYPE_LAYERED	1

typedef struct _FX_DRAW_PARAMS {
	FVECTOR originBasis ;
	float rangeX0, rangeY0, rangeX1, rangeY1 ;
} FX_DRAW_PARAMS ;

typedef struct __attribute__(( may_alias )) _FX_DRAW_TEMPLATE {
	u32		dmaTag0 ;
	const void	*residentPacket ;
	u32		reserved08[ 2 ] ;
	void	*gsReg ;
	u32		reserved14 ;
	u32		flag18 ;
	u32		dmaTag1 ;
	u_char	reserved20[ 0x20 ] ;
	FVECTOR	screenRect ;
	u_char	reserved50[ 0x10 ] ;
	FVECTOR	basisRow0 ;
	FVECTOR	basisRow1 ;
	u_char	reserved80[ 0x10 ] ;
	float	viewScale ;
	float	aspectScale ;
	u_char	reserved98[ 8 ] ;
	FMATRIX	quadBasis ;
} FX_DRAW_TEMPLATE ;


#define FX_DRAW_PACKET_CAPACITY 64
#define FX_DRAW_FRAME_CAPACITY 128
#define FX_DRAW_CLIP_CAPACITY 64
#define FX_DRAW_PROGRAM_COUNT 24

typedef union _FX_DRAW_PACKET {
	GS_QWORD qwords[ FX_DRAW_PACKET_CAPACITY ] ;
	u32 words[ FX_DRAW_PACKET_CAPACITY * 4 ] ;
	u_long64 dwords[ FX_DRAW_PACKET_CAPACITY * 2 ] ;
	FX_DRAW_TEMPLATE drawTemplate ;
} FX_DRAW_PACKET ;

typedef union _FX_DRAW_LIGHT {
	FMATRIX matrices[ 2 ] ;
	FVECTOR vectors[ 8 ] ;
	u32 words[ 32 ] ;
	float values[ 32 ] ;
} FX_DRAW_LIGHT ;

typedef struct _FX_DRAW_WORK {
	FMATRIX farClip, drawMatrix ;
	FVECTOR halfSize, clipScale, clipPlane, translation ;
	FMATRIX billboardCameraBasis, billboardHeaderXform ;
	FX_DRAW_LIGHT light ;
	FX_DRAW_PACKET packet ;
	void const *animTexture ;
	u16 texProgram[ 32 ] ;
	int texProgramBase, resetMode ;
	FMATRIX frameRows[ FX_DRAW_FRAME_CAPACITY ] ;
	u_char frameCodes[ FX_DRAW_FRAME_CAPACITY ] ;
	int frameCount ;
	u_char clipCodes[ FX_DRAW_CLIP_CAPACITY ] ;
	int clipCount ;
	GS_NATIVE_CLIP_FLAGS clipFlags ;
	FMATRIX clipMatrix ;
	FVECTOR clipScaleActive, clipBiasActive ;
	GS_PACKET_OUTPUT output ;
} FX_DRAW_WORK ;

void FX_InitDrawWork( FX_DRAW_WORK *work, GS_RENDER_CONTEXT const *ctx,
	GS_QWORD *current, GS_QWORD *end ) ;
void FX_FailDraw( FX_DRAW_WORK *work ) ;
u32 FX_ClipCode( FX_DRAW_WORK const *work ) ;
u32 FX_TransformVertexArray( FX_DRAW_WORK *work, AN_MODEL const *obj,
	FMATRIX const *reference ) ;
u32 FX_PrepareVertexTransform( FX_DRAW_WORK *work, AN_MODEL const *obj,
	FMATRIX const *alternate ) ;
u32 FX_ClipTestAll( FX_DRAW_WORK *work, AN_MODEL const *obj,
	FMATRIX const *basis, s32 mode ) ;
u32 FX_InitDrawTemplate( FX_DRAW_WORK *work, FX_DRAW_TEMPLATE *out,
	GS_RENDER_CONTEXT const *ctx ) ;
u32 FX_InitTexIndexTable( FX_DRAW_WORK *work, GS_QWORD *out, int firstCall ) ;
void FX_ResetDrawBuffers( FX_DRAW_WORK *work, AN_MODEL const *system,
	FX_DRAW_PARAMS const *params ) ;
u32 FX_UpdateSpriteFrame( FX_DRAW_WORK *work, AN_MODEL_UNIT const *record ) ;
void FX_DrawSpriteQuad( FX_DRAW_WORK *work, AN_MODEL_UNIT const *record, int frameFlag ) ;
void FX_DrawLayeredSpriteQuad( FX_DRAW_WORK *work, AN_MODEL_UNIT const *record, int blendFlag ) ;
void FX_DrawBillboardQuad( FX_DRAW_WORK *work, AN_MODEL_UNIT const *record, u32 clipFlag ) ;
void FX_DrawBillboardQuadAlt( FX_DRAW_WORK *work, AN_MODEL_UNIT const *record, u32 clipFlag ) ;
void FX_DrawSpriteList( FX_DRAW_WORK *work, AN_MODEL const *system,
	FX_DRAW_PARAMS const *params ) ;
void FX_DrawBillboardList( FX_DRAW_WORK *work, AN_MODEL const *system,
	FX_DRAW_PARAMS const *params ) ;

#endif
