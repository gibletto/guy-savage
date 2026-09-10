#ifndef GS_NATIVE_HANDLE_H
#define GS_NATIVE_HANDLE_H

#include "../../include/mgs_type.h"

struct _ACT_NODE;
struct _COL_OBJ;
struct _CAM_ATTACH_CLIENT;
struct _CAM_ATTACH_TARGET;
struct _FX_OBJTAG;

#ifdef __cplusplus
extern "C" {
#endif

u_long64 GS_HandleRegisterActor( struct _ACT_NODE *owner );
u_long64 GS_HandleRegisterCollision( struct _COL_OBJ *owner );
u_long64 GS_HandleRegisterClient( struct _CAM_ATTACH_CLIENT *owner );
u_long64 GS_HandleRegisterTarget( struct _CAM_ATTACH_TARGET *owner );
u_long64 GS_HandleRegisterEffect( struct _FX_OBJTAG *owner );

/* Resolved objects are borrowed by the game thread, not pinned. */
struct _ACT_NODE *GS_HandleResolveActor( u_long64 handle );
struct _COL_OBJ *GS_HandleResolveCollision( u_long64 handle );
struct _CAM_ATTACH_CLIENT *GS_HandleResolveClient( u_long64 handle );
struct _CAM_ATTACH_TARGET *GS_HandleResolveTarget( u_long64 handle );
struct _FX_OBJTAG *GS_HandleResolveEffect( u_long64 handle );
int GS_HandleHasActor( struct _ACT_NODE const *owner );
int GS_HandleHasCollision( struct _COL_OBJ const *owner );

void GS_HandleRetire( u_long64 handle, void const *owner );
int GS_HandleRetireRange( void const *base, size_t size );

#ifdef __cplusplus
}
#endif

#endif
