#ifndef GS_PC_RUNTIME_H
#define GS_PC_RUNTIME_H

#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static inline char *GS_Environment( char const *name )
{
#if !defined( GS_ENABLE_DIAGNOSTICS )
    if( strncmp( name, "GUY_SAVAGE_", 11 ) != 0 ) return NULL;
#endif
    char *value = getenv( name );
    return value != NULL && value[ 0 ] != '\0' ? value : NULL;
}

static inline wchar_t *GS_EnvironmentWide( wchar_t const *name )
{
#if !defined( GS_ENABLE_DIAGNOSTICS )
    if( wcsncmp( name, L"GUY_SAVAGE_", 11 ) != 0 ) return NULL;
#endif
    wchar_t *value = _wgetenv( name );
    return value != NULL && value[ 0 ] != L'\0' ? value : NULL;
}

#ifdef __cplusplus
extern "C" {
#endif

void GS_PC_RuntimeInitialize( void );
void GS_PC_StartupError( void );
wchar_t const *GS_PC_UserDirectory( void );

/* Anchors GS_PAD_ORIGIN=player schedules on the player's first frame; a no-op
   in a build without diagnostics. */
void GS_PadScriptAnchorFrame( unsigned int frame );

#ifdef __cplusplus
}
#endif

#endif
