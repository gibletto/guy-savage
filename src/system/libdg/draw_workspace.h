#ifndef LIBDG_DRAW_WORKSPACE_H
#define LIBDG_DRAW_WORKSPACE_H

#include "libdg.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct _GS_DRAW_WORKSPACE {
	FMATRIX *matrices ;
	u_char *flags ;
	int matrixCapacity ;
	int flagCapacity ;
} GS_DRAW_WORKSPACE ;

typedef struct _GS_PACKET_OUTPUT {
	GS_QWORD *current ;
	GS_QWORD *end ;
	int failed ;
} GS_PACKET_OUTPUT ;

static inline int GS_TextureChangePacketFits( DG_TEXTURE_LIST const *texture,
	int capacity )
{
	DG_TEX_MOVEREPLACE const *move ;
	DG_TEX_LOADREPLACE const *load ;

	if( capacity < 2 ) return 0 ;
	capacity -= 2 ;
	for( move = texture->move_link ; move != NULL ; move = move->next ){
		if( capacity == 0 ) return 0 ;
		capacity-- ;
	}
	for( load = texture->load_link ; load != NULL ; load = load->next ){
		if( capacity == 0 ) return 0 ;
		capacity-- ;
	}
	return 1 ;
}

int GS_InitDrawWorkspace( GS_DRAW_WORKSPACE *work, int matrixCount, int flagCount ) ;
void GS_FreeDrawWorkspace( GS_DRAW_WORKSPACE *work ) ;
void GS_InitPacketOutput( GS_PACKET_OUTPUT *output, GS_QWORD *current, GS_QWORD *end ) ;
int GS_WritePacketOutput( GS_PACKET_OUTPUT *output, void const *packet, int count ) ;
u_int GS_PrepVertexBatch( GS_DRAW_WORKSPACE *work, AN_MODEL const *model,
	FMATRIX const *clipMatrix, FVECTOR const *viewport ) ;
u_int GS_UpdateCullFlags( GS_DRAW_WORKSPACE *work, AN_MODEL const *model,
	FMATRIX const *clipMatrix, FVECTOR const *scale, FVECTOR const *offset, int mode ) ;
int VU_TransformVectorBlock( GS_DRAW_WORKSPACE *work, AN_MODEL const *model,
	FMATRIX const *clipMatrix, FVECTOR const *viewport ) ;
u_int GS_InitFormatTable( GS_QWORD *out, short program[ 8 ], int mode ) ;
u_int GS_BuildObjectTemplate( GS_QWORD *out, GS_RENDER_CONTEXT const *ctx ) ;
u_int GS_InitFrameEnvelope( GS_QWORD *out, FMATRIX const *clipMatrix,
	FMATRIX const *inverse, GS_MODEL_BATCH_ITEM const *item ) ;

#ifdef __cplusplus
}
#endif

#endif
