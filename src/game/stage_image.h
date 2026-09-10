#ifndef GUY_SAVAGE_STAGE_IMAGE_H
#define GUY_SAVAGE_STAGE_IMAGE_H

#include "../include/mgs_type.h"

int GM_LoadStageImage( void const *data, u_int size );
int GM_CommitStageImage( void const *data, u_int size );
int GM_ClearStageBss( void );
int GM_StageConstructors( int *count, u_int *offset );
int GM_ReadStageConstructor( u_int offset, u_int *class_id, u_int *address );
void GM_ResetStageConstructor( u_int offset );

#endif
