#include "mgs_type.h"
#include "libfs.h"
#include "libgv.h"
#include "pc_memory.h"

FS_FILE_INFO FS_FileTable[] = {
	{ "stage.dat", 0, 0, 0, 0, 0 },
	{ "movie.dat", 0, 0, 0, 0, 0 },
	{ "vox.dat", 0, 0, 0, 0, 0 },
	{ "demo.dat", 0, 0, 0, 0, 0 },
	{ "stage.ada", 0, 0, 0, 0, 0 },
	{ "slot.dat", 0, 0, 0, 0, 0 },
	{ 0 }
};

int FS_CurrentLayer ;

void FS_StartDaemon( void )
{
	GMD_Open() ;
	FS_CurrentLayer = 0 ;
	FS_CdFileSetup( FS_FileTable ) ;
	DBG_Printf( "CD init" ) ;
	FS_CdInit() ;
	STG_LoadIndex( FS_FILE_STAGE ) ;
	FS_RegisterTagHandler() ;
}

void FS_CdStageSet( char *stage )
{
	( void )stage ;
}

int FS_GetDiscStatus( void )
{
	return GMD_GetStat() ;
}

int FS_MediaType( void )
{
	return FS_MEDIA_DISC ;
}

void FS_CdInit( void )
{
	GMD_Open() ;
}

void FS_LoadFileRequest( int fileno, int offset, int size, void *buffer )
{
	while( GMD_GetStat() != 0 ) ;

	SyncDCache( buffer, ( char * )buffer + size ) ;

	GMD_SendCmd1Default( buffer, FS_GET_FILE_POS( fileno ) + offset, size ) ;
}

int FS_LoadFileSync( void )
{
	return GMD_GetStat() ;
}
