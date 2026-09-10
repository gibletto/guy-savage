#ifndef GUY_SAVAGE_PC_STARTUP_H
#define GUY_SAVAGE_PC_STARTUP_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct GS_LAUNCH_OPTIONS {
	int child;
	int raiden;
	int configuration;
	int language;
	short screenX;
	short screenY;
} GS_LAUNCH_OPTIONS;

int GS_StartupInitialize( int argc, char **argv );
GS_LAUNCH_OPTIONS const *GS_StartupOptions( void );
int GS_NightmareEnabled( void );
void GS_ToggleNightmare( void );
void GS_StartupExitGame( void );
void GS_StartupFailGame( char const *message );
int GS_StartupExpectGameThread( void );
void GS_StartupGameThreadStartFailed( void );
void GS_StartupSetGameCleanup( void ( *cleanup )( void ) );

void GS_StartupQuiesceGameThread( void );
void GS_StartupStopGameThread( void );

int GS_StartupReturnRequested( void );
unsigned int GS_StartupExitCode( void );

#ifdef __cplusplus
}
#endif

#endif
