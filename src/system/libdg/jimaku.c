#include "mgs_type.h"
#include "libdg.h"
#include "../../game/game_state.h"
#include <string.h>

HUD_CAPTION_OBJECT *HUD_CaptionObject ;
int HUD_CaptionCurrentId = -1 ;
u_long64 GS_CaptionInitReg ;

static void destroy_caption_object( void *object, u_long flags )
{
	HUD_CAPTION_OBJECT *caption = object ;
	HUD_CaptionObjectDestroy( caption, ( u_int )flags ) ;
}

ACT_VTABLE const HUD_CaptionObjectVTable = {
	.destroy = destroy_caption_object,
	.update = HUD_CaptionObjectUpdate
} ;

#define HUD_CAPTION_GLYPH_BUF_SIZE	( HUD_FontKanjiRowCount * 0xfc + 0x47dc )

#define HUD_CAPTION_VIS_HIDDEN		0x10
#define HUD_CAPTION_VIS_HIDDEN2	0x20
#define HUD_CAPTION_VIS_MASK		( HUD_CAPTION_VIS_HIDDEN | HUD_CAPTION_VIS_HIDDEN2 )

#define HUD_CAPTION_FORCE_TALLBOX_MASK	0x02000292

void HUD_CaptionObjectInit( HUD_CAPTION_OBJECT *obj )
{
	int	i;

	ACT_InitNodeBase( &obj->node );

	obj->glyphBuffer = NULL;
	obj->disabled = 0;
	obj->node.vtable = &HUD_CaptionObjectVTable;

	for( i = 0; i < 5; i++ ){
		memset( obj->quad[ i ].reserved14, 0, sizeof( obj->quad[ i ].reserved14 ) );
		memset( obj->quad[ i ].reserved24, 0, sizeof( obj->quad[ i ].reserved24 ) );
	}

	obj->captionFlag = 0;
	obj->charCount = 1;
	GS_CaptionInitReg = 0x30000000;
}

void HUD_CaptionObjectUpdate( void *obj )
{
	( void )obj ;
}

void HUD_CaptionObjectDestroy( HUD_CAPTION_OBJECT *obj, u_int flags )
{
	obj->node.vtable = &HUD_CaptionObjectVTable;

	MEM_Free( HUD_CaptionObject->glyphBuffer );
	DG_DequeueDmapack( HUD_CaptionObject->gridNode );
	DG_FreeDmapack( HUD_CaptionObject->gridNode );
	HUD_CaptionObject = NULL;

	ACT_ReleaseNode( &obj->node, 0 );

	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 && ( obj->node.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( obj );
	}
}

static signed char const HUD_CaptionShadowOffset[ 5 ][ 2 ] =
{
	{ -1,  0 },
	{  0, -1 },
	{  1,  0 },
	{  0,  1 },
	{  0,  0 },
} ;

void HUD_CaptionLayoutBuild( HUD_CAPTION_OBJECT *obj, int tallBox )
{
	HUD_CAPTION_QUAD	*quad;
	signed char const	*offs;
	int			heightOff, widthScale, rateOff, rowOff;
	int			yBase, xBase, y;
	signed char	xOff, yOff;
	int			i;

	heightOff = ( obj->height * 0xc ) / 0x100;
	yBase = obj->posY - heightOff;
	xBase = yBase + ( tallBox ? 0x30 : 0xc );

	widthScale = ( ( ( ( obj->textWidth / 2 ) * 0x16 ) / 0x18 ) << 9 ) / 0x280 * obj->rate;
	widthScale /= 0x100;

	offs = &HUD_CaptionShadowOffset[ 0 ][ 1 ];
	quad = obj->quad;

	for( i = 0; i < 5; i++ ){
		xOff = offs[ 0 ];
		yOff = offs[ -1 ];
		offs += 2;

		quad[ i ].rgba = ( i == 4 ) ? 0x80808080 : 0x80101010;

		y = ( 0x100 - widthScale ) + yOff;
		rateOff = ( obj->rate * 0x171 ) / 0x100;

		quad[ i ].x0 = ( xBase + xOff + 0x720 ) * 0x10;
		quad[ i ].y0 = ( y + 0x700 ) * 0x10;
		quad[ i ].y1 = ( y + rateOff + 0x700 ) * 0x10;

		quad[ i ].u0 = 8;
		quad[ i ].v0 = 8;
		quad[ i ].u1 = 0x1f78;

		rowOff = ( ( HUD_FontKanjiRowCount * 0x16 + 0x646 ) / 0x18 ) * obj->height;
		rowOff /= 0x100;

		quad[ i ].x1 = ( xBase + xOff + rowOff + 0x720 ) * 0x10;
		quad[ i ].v1 = ( HUD_FontKanjiRowCount << 4 ) + 0x488;
	}
}

void HUD_CaptionBuildGsPacket( HUD_CAPTION_OBJECT *obj )
{
	HUD_CAPTION_GS_TAIL	*tail;

	tail = &obj->glyphPacket.tail;

	tail->gifTagW3 = 0x50000016;
	tail->gifTagW0 = 0x60000016;
	tail->gifTagW1 = 0;
	tail->gifTagW2 = 0;

	tail->reg98 = ( tail->reg98 & 0xfffffffffffffff0ULL ) | 0xe;
	tail->reg90 = ( tail->reg90 & 0x03ffffffffff8000ULL ) | 0x1000000000000007ULL;
	tail->regE0 = 0x61;
	tail->regB0 = 0x30000;
	tail->regE8 = 0x14;
	tail->reg100 = ( tail->reg100 & 0xfffffffffffff950ULL ) | 0x156;
	tail->regC8 = 8;
	tail->regC0 = ( tail->regC0 & 0xfffffffffffffff0ULL ) | 5;
	tail->regD8 = 0x42;
	tail->regD0 = ( tail->regD0 & 0xffffffffffffff00ULL ) | 0x44;
	tail->regA8 = 0x3f;
	tail->regB8 = 0x47;
	tail->regF0 = 0x2007ffa626c22000ULL;
	tail->regF8 = 6;
	tail->reg108 = 0;
	tail->reg110 = ( tail->reg110 & 0x03ffffffffff8000ULL ) | 0x5400000000008005ULL;
	tail->reg118 = ( tail->reg118 & 0xfffffffffff00000ULL ) | 0x53531;

	HUD_CaptionLayoutBuild( obj, 0 );
}

int HUD_CaptionObjectAlloc( HUD_CAPTION_OBJECT *obj )
{
	DG_DMAPACK			*dmapack;
	DG_LOADIMAGE			*pkt;

	obj->glyphBuffer = MEM_Alloc( HUD_CAPTION_GLYPH_BUF_SIZE, 2, 0x10 );

	dmapack = DG_MakeDmapack2( 2, 3, 0xdc );
	obj->gridNode = dmapack;
	if( dmapack == NULL ){
		return -1;
	}

	DG_QueueDmapack( dmapack, 0 );
	dmapack->flag |= HUD_CAPTION_VIS_MASK;

	HUD_FontContextInit( &obj->ctx, obj->glyphBuffer, 0x1f8, HUD_FontKanjiRowCount + 0x49, 0, 0xc, 0 );

	HUD_BuildGradientColors( obj->gradient, 0, 0x80b4b4b4, 0x80000000 );
	obj->gradient[ 0 ] = 0;

	memset( obj->glyphBuffer, 0, HUD_CAPTION_GLYPH_BUF_SIZE );

	obj->posY = 0x13c;
	obj->height = 0x100;
	obj->rate = 0x100;
	obj->textWidth = 0;

	pkt = &obj->clutPacket;
	dmapack->packet[ 1 ] = pkt;
	dmapack->packet[ 0 ] = pkt;

	DG_MakeLoadImagePacket( pkt, 0, 8, 2, 0xfff40, 0x40, obj->gradient );
	DG_MakeLoadImagePacket( &obj->glyphPacket.loadImage, 0x2c, 0x1f8,
		HUD_FontKanjiRowCount + 0x49, 0x80000, 0x200, obj->glyphBuffer );

	HUD_CaptionBuildGsPacket( obj );
	return 0;
}

HUD_CAPTION_OBJECT *HUD_CaptionObjectCreate( void )
{
	HUD_CAPTION_OBJECT	*newObj;
	HUD_CAPTION_OBJECT	*finalObj;
	HUD_CAPTION_OBJECT	*result;
	u_long				handle;

	newObj = ( HUD_CAPTION_OBJECT * )MEM_Alloc( sizeof( HUD_CAPTION_OBJECT ), 2, 0x10 );
	if( newObj != NULL ){
		HUD_CaptionObjectInit( newObj );
	}

	handle = 0;
	if( ( newObj != NULL ) && ( ( handle = ACT_CreateNode( &newObj->node, 7, 0x80, 0 ) ) == 0 ) ){
		ACT_DestroyNode( &newObj->node );
	}

	result = NULL;
	if( handle != 0 ){
		finalObj = ( HUD_CAPTION_OBJECT * )ACT_ResolveHandle( handle );
		result = finalObj;
		if( HUD_CaptionObjectAlloc( finalObj ) < 0 ){
			ACT_DestroyActor( handle );
			result = NULL;
		} else {
			HUD_CaptionObject = finalObj;
		}
	}

	return result;
}

void HUD_CaptionDrawText( int id, u_char const *text )
{
	HUD_CAPTION_OBJECT	*obj;
	HUD_FONT_DRAWINFO	wrap;
	int					tallBox;

	obj = HUD_CaptionObject;
	if( obj->disabled == 0 ){
		memset( obj->glyphBuffer, 0, HUD_CAPTION_GLYPH_BUF_SIZE );

		HUD_TextWrapStateInit( &wrap, &obj->ctx );
		HUD_FontDrawString( &wrap, text );

		tallBox = ( HUD_FontGetCharCount() == 1 ) ||
				  ( ( ( CAM_ViewState.flags3 | CAM_ViewState.flags2 ) & HUD_CAPTION_FORCE_TALLBOX_MASK ) != 0 );

		obj->charCount = HUD_FontGetCharCount();
		obj->textWidth = wrap.ctx->maxWidth;

		HUD_CaptionLayoutBuild( obj, tallBox );

		HUD_CaptionCurrentId = id;
		obj->gridNode->flag &= ~HUD_CAPTION_VIS_MASK;
	}
}

void HUD_CaptionClear( void )
{
	HUD_CaptionCurrentId = -1;
	HUD_CaptionObject->gridNode->flag |= HUD_CAPTION_VIS_MASK;
}

void HUD_CaptionSetPosition( int posY )
{
	HUD_CAPTION_OBJECT	*obj;

	obj = HUD_CaptionObject;
	obj->posY = posY;
	HUD_CaptionLayoutBuild( obj, 0 );
}

void HUD_CaptionSetSize( int width, int height )
{
	HUD_CAPTION_OBJECT	*obj;

	obj = HUD_CaptionObject;
	obj->rate = width;
	if( height != 0 ){
		width = height;
	}
	obj->height = width;
	HUD_CaptionLayoutBuild( obj, 0 );
}

void HUD_CaptionDisable( void )
{
	HUD_CaptionObject->disabled = 1;
	HUD_CaptionClear();
}

void HUD_CaptionRender( int id, u_char const *text )
{
	HUD_CaptionDrawText( id, text );
}
