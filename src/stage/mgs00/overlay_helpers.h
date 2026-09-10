#ifndef __MGS00_OVERLAY_HELPERS_H__
#define __MGS00_OVERLAY_HELPERS_H__

#include "mgs_type.h"

void MGS00_CopyQwords( void *dst, void const *src, int qwordCount ) ;
void MGS00_FinishMeshCopy( void ) ;
void MGS00_CopyMeshStream( void *dst, void const *src, int stride,
	int count ) ;
void MGS00_LoadBezier6( FVECTOR const *control ) ;
void MGS00_EvaluateBezier6( FVECTOR *result, float rate ) ;

#endif
