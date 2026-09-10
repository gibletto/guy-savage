#ifndef __MGS00_PLAYER_REGISTRY_H__
#define __MGS00_PLAYER_REGISTRY_H__

#include "../../include/mgs_type.h"

struct _MGS00_PLAYER ;
struct _AN_MODEL ;
struct _COL_OBJ ;

#ifdef __cplusplus
extern "C" {
#endif

extern struct _MGS00_PLAYER *MGS00_PlayerWork ;
extern FMATRIX *MGS00_PlayerMatrix ;
extern FVECTOR *MGS00_PlayerPosition ;
extern FMATRIX *MGS00_PlayerLocalMatrix ;
extern FMATRIX *MGS00_PlayerWorldMatrices ;
extern struct _AN_MODEL *MGS00_PlayerBody ;
extern struct _COL_OBJ *MGS00_PlayerAuxiliary ;

#ifdef __cplusplus
}
#endif

#endif
