#include "fog.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libdg/libdg.h"
#include "../../game/camera.h"
#include "libgv.h"

#define MGS00_FOG_FULL_VALUE	255.0F
#define MGS00_FOG_RATE_SCALE	0.01F

int MGS00_NewFogSet( void )
{
	IVECTOR	color ;
	float	near_z ;
	float	far_z ;
	float	near_value ;
	float	far_value ;
	int	changed ;

	if( GCL_GetOption( 'c' ) != NULL ){
		GCL_GetNextIV( &color.vx ) ;
		DG_SetFogColor( color.vx, color.vy, color.vz ) ;
	}

	near_z = DG_FogNear ;
	far_z = DG_FogFar ;
	near_value = MGS00_FOG_FULL_VALUE ;
	far_value = 0.0F ;
	changed = 0 ;

	if( GCL_GetOption( 'n' ) != NULL ){
		near_z = ( float )GCL_GetNextInt() ;
		changed = 1 ;
	}
	if( GCL_GetOption( 'f' ) != NULL ){
		far_z = ( float )GCL_GetNextInt() ;
		changed = 1 ;
	}
	if( GCL_GetOption( 'r' ) != NULL ){
		near_value = ( 100 - GCL_GetNextInt() ) * MGS00_FOG_RATE_SCALE * MGS00_FOG_FULL_VALUE ;
		far_value = ( 100 - GCL_GetNextInt() ) * MGS00_FOG_RATE_SCALE * MGS00_FOG_FULL_VALUE ;
		DBG_Printf( "fog_rate = %f, %f\n", near_value, far_value ) ;
		changed = 1 ;
	}

	if( changed ){
		CAM_SetFogRange( near_z, far_z, near_value, far_value ) ;
	}
	return 0 ;
}
