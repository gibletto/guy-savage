#include "mgs_type.h"
#include "game.h"
#include "../system/libdg/libdg.h"

void GM_JimakuHide( void )
{
	HUD_CaptionClear() ;
}

void GM_JimakuSetDefaultPosY( void )
{
	HUD_CaptionSetPosition( 0x13c ) ;
}

void GM_JimakuSetPosY( int posY )
{
	HUD_CaptionSetPosition( posY ) ;
}

void GM_JimakuSetZoom( int rate, int height )
{
	HUD_CaptionSetSize( rate, height ) ;
}

int GM_JimakuGetStreamID( void )
{
	return HUD_CaptionCurrentId ;
}

void GM_JimakuDisable( void )
{
	HUD_CaptionDisable() ;
}

void GM_JimakuClearText_00109cd0( void )
{
	HUD_CaptionRender( 0, ( u_char const * )"" ) ;
}

void GM_JimakuHideCmd( void )
{
	GM_JimakuHide() ;
}

void GM_JimakuResetPosY_00109d18( void )
{
	GM_JimakuSetPosY( 0 ) ;
}

void GM_JimakuResetZoom_00109d38( void )
{
	GM_JimakuSetZoom( 0, 0 ) ;
}

void HUD_CaptionSetDefaultColor_00109d58( void )
{
	GS_CaptionInitReg = (long64)(int)0x80808080 ;
}

void HUD_CaptionSetFlag_00109d70( void )
{
	HUD_CaptionObject->captionFlag = 1 ;
}
