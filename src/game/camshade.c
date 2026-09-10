#include "mgs_type.h"
#include "camera.h"

void CAM_SetCameraClearColor( u_char r, u_char g, u_char b )
{
	u_int color = (u_int)r | ((u_int)g << 8) | ((u_int)b << 16) | 0x80000000u;
	GS_SetModelExtra( CAM_Cameras, color ) ;
}

void CAM_InitRenderSystem( void )
{
	DG_StartDaemon() ;
}
