#include "mgs_type.h"
#include "libfs.h"
#include "pc_startup.h"
#include <ctype.h>
#include <stdio.h>
#include "pc_memory.h"
#include "libgv.h"

void fs_str_toupper( char *str )
{
	for( ; *str != '\0' ; str++ ){
		*str = ( char )toupper( ( unsigned char )*str ) ;
	}
}

void FS_CdFileSetup( FS_FILE_INFO *fileTable )
{
	FS_FILE_INFO	*finfo;
	char			buf[ 64 ];
	int				length;

	for( finfo = fileTable; finfo->name != NULL; finfo++ ){
		if( finfo->layer != FS_CurrentLayer ) continue;

		switch( finfo->mode ){
		  case FS_FILE_MODE_CD:
			length = snprintf( buf, sizeof( buf ), "cdrom%u:\\ABC\\%s;1",
				( unsigned int )finfo->layer, finfo->name );
			break;
		  case FS_FILE_MODE_HDU:
			length = snprintf( buf, sizeof( buf ), "pfs0:/abc/%s", finfo->name );
			break;
		  case FS_FILE_MODE_DEV:
			length = snprintf( buf, sizeof( buf ), "host0:./%s", finfo->name );
			break;
		  default:
			finfo->pos = 0;
			continue;
		}
		if( length < 0 || ( size_t )length >= sizeof( buf ) ){
			finfo->pos = 0;
			continue;
		}
		if( finfo->mode == FS_FILE_MODE_CD ) fs_str_toupper( buf + 7 );

		finfo->pos = GMD_SearchFile( buf );
		DBG_Printf( "FILE %12s POS %08X (%s)\n", finfo->name, finfo->pos, buf );
	}
}

void FS_CdStageProgBinFix( void )
{
	FlushCache( 2 );
}

int GM_RebootFromMainArgs( void )
{
	GS_StartupExitGame();
	return 1;
}
