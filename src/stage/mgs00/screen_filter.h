#ifndef __MGS00_SCREEN_FILTER_H__
#define __MGS00_SCREEN_FILTER_H__

#include "../../include/mgs_type.h"

void MGS00_ResetScreenFilterData( void ) ;
void MGS00_ResetScreenFilterBackup( void ) ;
void MGS00_ResetScreenFilterPacks( void ) ;

u_long	MGS00_NewScreenFilter( void ) ;
void	MGS00_ScreenFilterShow( void ) ;
void	MGS00_ScreenFilterShowFallback( void ) ;
void	MGS00_SetScreenFilterColor( int r, int g, int b, int a ) ;
void	MGS00_SetScreenFilterBlurColor( int r, int g, int b, int a ) ;

void	MGS00_ScreenFilterNewCommand( void ) ;
void	MGS00_ScreenFilterColorCommand( void ) ;
void	MGS00_ScreenFilterBlurColorCommand( void ) ;
void	MGS00_ScreenFilterResetColor( void ) ;
void	MGS00_ScreenFilterResetBlurColor( void ) ;
void	MGS00_ScreenFilterShowCommand( void ) ;
void	MGS00_ScreenFilterFallbackCommand( void ) ;

void	MGS00_ScreenFilterSuspendPackets( void ) ;
void	MGS00_ScreenFilterResumePackets( void ) ;

#endif
