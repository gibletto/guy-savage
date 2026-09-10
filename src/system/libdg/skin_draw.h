#ifndef LIBDG_SKIN_DRAW_H
#define LIBDG_SKIN_DRAW_H

#include "../../include/mgs_type.h"

struct _AN_MODEL_UNIT ;
struct _GS_RENDER_CONTEXT ;
struct _GS_SCENE_BUCKET ;

typedef struct _GS_SKIN_DRAW_QUEUE {
	struct _AN_MODEL_UNIT *buckets[ 64 ] ;
} GS_SKIN_DRAW_QUEUE ;

#ifdef __cplusplus
extern "C" {
#endif

void AN_DrawSkin( struct _GS_RENDER_CONTEXT *ctx, u_int pass,
	struct _GS_SCENE_BUCKET *list, GS_SKIN_DRAW_QUEUE *queue ) ;
void AN_DrawSkinSlot0( struct _GS_RENDER_CONTEXT *ctx, u_int pass,
	GS_SKIN_DRAW_QUEUE *queue ) ;
void AN_DrawSkinSlot1( struct _GS_RENDER_CONTEXT *ctx, u_int pass,
	GS_SKIN_DRAW_QUEUE *queue ) ;
void AN_DrawSkinSlot2( struct _GS_RENDER_CONTEXT *ctx, u_int pass,
	GS_SKIN_DRAW_QUEUE *queue ) ;
void GS_DrawModelList( struct _GS_RENDER_CONTEXT *ctx, u_int pass,
	GS_SKIN_DRAW_QUEUE *queue ) ;

#ifdef __cplusplus
}
#endif

#endif
