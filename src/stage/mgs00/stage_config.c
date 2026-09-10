#include "stage_config.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libhzx/libhzx.h"
#include "../../game/camera.h"
#include "../../game/game.h"

#define MGS00_DEFAULT_TRAP_VERTICAL		0x00000002
#define MGS00_DEFAULT_TRAP_BOTTOM_VERTICAL	0x00000010

int MGS00_GetNextIntVector( IVECTOR *value )
{
	return GCL_GetNextIV( &value->vx ) ;
}

void MGS00_GetNextFloatVector( FVECTOR *value )
{
	IVECTOR	integer ;


	integer.vw = 0 ;
	GCL_GetNextIV( &integer.vx ) ;
	value->vx = ( float )integer.vx ;
	value->vy = ( float )integer.vy ;
	value->vz = ( float )integer.vz ;
	value->vw = ( float )integer.vw ;
}

int MGS00_SetCameraClearColor( void )
{
	IVECTOR	color ;

	if( GCL_GetOption( 'c' ) != NULL ){
		GCL_GetNextIV( &color.vx ) ;
		CAM_SetCameraClearColor( ( u_char )color.vx,
			( u_char )color.vy, ( u_char )color.vz ) ;
	}
	return 0 ;
}

int MGS00_SetDefaultLightAmbient( void )
{
	IVECTOR	color ;

	if( GCL_GetOption( 'c' ) != NULL ){
		GCL_GetNextIV( &color.vx ) ;
		DG_SetDefaultLightAmbient( color.vx, color.vy, color.vz ) ;
	}
	return 0 ;
}

int MGS00_SetEfgVector( void )
{
	FVECTOR	value ;
	int		id ;

	id = 0 ;
	if( GCL_GetOption( 'i' ) != NULL ){
		id = GCL_GetNextInt() ;
	}

	if( GCL_GetOption( 'd' ) != NULL ){
		MGS00_GetNextFloatVector( &value ) ;
		if( id == 0 ){
			STG_EfgSetVectorDefault( &value ) ;
		}else{
			STG_EfgSetVector( &value, id ) ;
		}
	}
	return 0 ;
}

int MGS00_SetDefaultLightDirection( void )
{
	FVECTOR	value ;

	if( GCL_GetOption( 'd' ) != NULL ){
		MGS00_GetNextFloatVector( &value ) ;
		DG_SetDefaultLightDirection( value.vx, value.vy, value.vz ) ;
	}
	return 0 ;
}

int MGS00_SetEfgRange( void )
{
	float	value0 ;
	float	value1 ;
	int		id ;

	id = 0 ;
	if( GCL_GetOption( 'i' ) != NULL ){
		id = GCL_GetNextInt() ;
	}

	if( GCL_GetOption( 'd' ) != NULL ){
		value0 = ( float )GCL_GetNextInt() ;
		value1 = ( float )GCL_GetNextInt() ;
		if( id == 0 ){
			STG_EfgSetRangeDefault( value0, value1 ) ;
		}else{
			STG_EfgSetRange( value0, value1, id ) ;
		}
	}
	return 0 ;
}

int MGS00_SetDefaultLightColor( void )
{
	IVECTOR	color ;

	if( GCL_GetOption( 'c' ) != NULL ){
		GCL_GetNextIV( &color.vx ) ;
		DG_SetDefaultLightColor( color.vx, color.vy, color.vz ) ;
	}
	return 0 ;
}

int MGS00_SetMainLight( void )
{
	IVECTOR	color ;
	FVECTOR	direction ;

	if( GCL_GetOption( 'c' ) != NULL ){
		GCL_GetNextIV( &color.vx ) ;
		DG_SetMainLightCol( color.vx, color.vy, color.vz ) ;
	}
	if( GCL_GetOption( 'd' ) != NULL ){
		MGS00_GetNextFloatVector( &direction ) ;
		DG_SetMainLightDir( direction.vx, direction.vy, direction.vz ) ;
	}
	return 0 ;
}

int MGS00_SetAmbient( void )
{
	IVECTOR color ;

	if( GCL_GetOption( 'c' ) != NULL ){
		GCL_GetNextIV( &color.vx ) ;
		DG_SetAmbient( color.vx, color.vy, color.vz ) ;
	}
	return 0 ;
}

int MGS00_SetDefaultTrapVerticalRange( void )
{
	volatile HZD_DEFAULT_TRAP	*trap ;
	int				top ;
	int				range ;

	top = GCL_GetOptionValue( 't', 0 ) ;
	range = GCL_GetOptionValue( 'r', 500 ) ;
	trap = HZD_CurrentDefaultTrap ;

	trap->bmax1.vy = ( float )top ;
	trap->flags |= MGS00_DEFAULT_TRAP_VERTICAL ;
	trap->bmax0.vy = ( float )top - ( float )range ;
	return 0 ;
}

int MGS00_ClearDefaultTrapVerticalRange( void )
{
	HZD_DEFAULT_TRAP *trap ;

	trap = HZD_CurrentDefaultTrap ;
	trap->flags &= ~MGS00_DEFAULT_TRAP_VERTICAL ;
	return 0 ;
}

int MGS00_SetDefaultTrapBottomRange( void )
{
	volatile HZD_DEFAULT_TRAP	*trap ;
	int				bottom ;
	int				range ;

	bottom = GCL_GetOptionValue( 'b', 0 ) ;
	range = GCL_GetOptionValue( 'r', 500 ) ;
	trap = HZD_CurrentDefaultTrap ;

	trap->bmin1.vy = ( float )bottom ;
	trap->flags |= MGS00_DEFAULT_TRAP_BOTTOM_VERTICAL ;
	trap->bmin0.vy = ( float )bottom + ( float )range ;
	return 0 ;
}

int MGS00_ClearDefaultTrapBottomRange( void )
{
	HZD_DEFAULT_TRAP *trap ;

	trap = HZD_CurrentDefaultTrap ;
	trap->flags &= ~MGS00_DEFAULT_TRAP_BOTTOM_VERTICAL ;
	return 0 ;
}
