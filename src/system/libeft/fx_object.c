#include "mgs_type.h"
#include "libeft.h"
#include <string.h>
#include "libgv.h"

FX_SPRITE *FX_CreateSprite( u32 ownerA, u32 ownerB )
{
	FX_SPRITE *obj;

	obj = ( FX_SPRITE * )MEM_Alloc( sizeof( FX_SPRITE ), 2, 0x10 );
	if( obj != NULL ){
		memset( obj, 0, sizeof( FX_SPRITE ) );
		obj->ownerA = ownerA;
		obj->ownerB = ownerB;
		FX_SetSpriteDefaults( 0.5f, 0.5f, 0.5f, 0.5f, -0.03125f, -0x1.24924ap-5f, obj );
		FX_SetSpriteColor( obj, 0x80808080 );
	}

	return obj;
}

void FX_DestroySprite( FX_SPRITE *obj )
{
	MEM_Free( obj );
}

void FX_SetSpriteDefaults( float sx, float sy, float gx, float gy, float dx, float dy, FX_SPRITE *obj )
{
	obj->scaleX = sx;
	obj->scaleY = sy;
	obj->growX = 0.0f;
	obj->growY = 0.0f;
	obj->growRateX = gx;
	obj->growRateY = gy;
	obj->reserved28 = 0.0f;
	obj->reserved2c = 0.0f;
	obj->decayRateX = dx;
	obj->decayRateY = dy;
	obj->reserved38 = 0.0f;
	obj->reserved3c = 0.0f;
	obj->colorR = 128.0f;
	obj->colorG = 128.0f;
	obj->colorB = 128.0f;
	obj->colorA = 128.0f;
}

void FX_SetSpriteColor( FX_SPRITE *obj, u32 rgba )
{
	obj->colorR = ( float )( rgba & 0xff );
	obj->colorG = ( float )( ( rgba >> 8 ) & 0xff );
	obj->colorB = ( float )( ( rgba >> 0x10 ) & 0xff );
	obj->colorA = ( float )( rgba >> 0x18 );
}
