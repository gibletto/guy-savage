#ifndef __MGS00_JOHN_GRAB_CROSS_H__
#define __MGS00_JOHN_GRAB_CROSS_H__

#include "John.h"

void MGS00_JohnGrabbedByPlayerAct( MGS00_CHARACTER *characterContext, int time ) ;

void MGS00_JohnCrossGrabAct( MGS00_CHARACTER *characterContext, int time ) ;

void MGS00_JohnCrossGrabDrillAct( MGS00_CHARACTER *characterContext, int time ) ;

void MGS00_JohnAction26Act( MGS00_CHARACTER *characterContext, int time ) ;

u_long MGS00_NewJohnCrossGrabSpray( FVECTOR const *position,
	FVECTOR const *direction, u_int color ) ;
u_long64 MGS00_NewPoseCopy( int mode, u_int modelResourceId,
	AN_MODEL *model ) ;
AN_MODEL *MGS00_GetPoseCopyModel( u_long64 handle ) ;

void MGS00_CopyModelPoseAndDestroy( u_long64 handle,
	FMATRIX *destination ) ;
void MGS00_CopyModelPose( u_long64 handle, FMATRIX *destination ) ;
void MGS00_SetPoseCopyModelFlag( u_long64 handle ) ;
void MGS00_ClearPoseCopyModelFlag( u_long64 handle ) ;

void MGS00_JohnCrossGrabEnter( MGS00_CHARACTER *characterContext ) ;

void MGS00_JohnCrossGrabExit( MGS00_CHARACTER *characterContext ) ;

void MGS00_JohnGrabbedByPlayerExit( MGS00_CHARACTER *characterContext ) ;

int MGS00_JohnGetLinkDirection( MGS00_JOHN_LINK_TARGET *target,
	FVECTOR *direction, FVECTOR const *position,
	FVECTOR const *fallback ) ;
void MGS00_JohnAction22Act( MGS00_CHARACTER *characterContext, int time ) ;

#endif
