#include "sound_script.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libsnd/libsnd.h"

int MGS00_LoadSoundPack( void )
{
	return SD_RequestLoad() ;
}

int MGS00_SetSoundDaemonMode( void )
{
	if( GCL_GetOptionValue( 'm', 0 ) != 0 ){
		SD_DaemonCmd4() ;
	}else{
		SD_DaemonCmd5() ;
	}
	return 0 ;
}

int MGS00_ParseSoundDefs( void )
{
	SD_ParseSoundDefs() ;
	return 0 ;
}
