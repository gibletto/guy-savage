#ifndef __MGS00_STAGE_CONFIG_H__
#define __MGS00_STAGE_CONFIG_H__

#include "../../include/mgs_type.h"

void MGS00_GetNextFloatVector( FVECTOR *value ) ;
int MGS00_GetNextIntVector( IVECTOR *value ) ;

int MGS00_SetCameraClearColor( void ) ;
int MGS00_SetDefaultLightAmbient( void ) ;
int MGS00_SetEfgVector( void ) ;
int MGS00_SetDefaultLightDirection( void ) ;
int MGS00_SetEfgRange( void ) ;
int MGS00_SetDefaultLightColor( void ) ;
int MGS00_SetMainLight( void ) ;
int MGS00_SetAmbient( void ) ;
int MGS00_SetDefaultTrapVerticalRange( void ) ;
int MGS00_ClearDefaultTrapVerticalRange( void ) ;
int MGS00_SetDefaultTrapBottomRange( void ) ;
int MGS00_ClearDefaultTrapBottomRange( void ) ;

#endif
