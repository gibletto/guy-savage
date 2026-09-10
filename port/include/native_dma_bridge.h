#ifndef GUY_SAVAGE_NATIVE_DMA_BRIDGE_H
#define GUY_SAVAGE_NATIVE_DMA_BRIDGE_H

#include "native_render_buffer.h"
#include "native_static_object.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct GS_NATIVE_DMA_TASK_COMMAND {
	int dma_type;
	int producer_id;
	void *dma_ptr;
	int dma_size;
	void *store_addr;
	int store_qwc;
	unsigned int typed_command_count;
	unsigned int conversion_failure_code;
	void const *source_owner;
	unsigned int source_phase;
	unsigned int source_priority;
	unsigned int source_flags;
} GS_NATIVE_DMA_TASK_COMMAND;

enum GS_NATIVE_DMA_PRODUCER {
	GS_NATIVE_DMA_PRODUCER_UNKNOWN = 0,
	GS_NATIVE_DMA_PRODUCER_SCREEN = 1,
	GS_NATIVE_DMA_PRODUCER_DMAPACK_FIRST = 2,
	GS_NATIVE_DMA_PRODUCER_SKIN_SLOT0 = 3,
	GS_NATIVE_DMA_PRODUCER_LIST_B = 4,
	GS_NATIVE_DMA_PRODUCER_SKIN_SLOT1 = 5,
	GS_NATIVE_DMA_PRODUCER_LIST_A = 6,
	GS_NATIVE_DMA_PRODUCER_LIST_D = 7,
	GS_NATIVE_DMA_PRODUCER_SKIN_SLOT2 = 8,
	GS_NATIVE_DMA_PRODUCER_LIST_C = 9,
	GS_NATIVE_DMA_PRODUCER_STATIC = 10,
	GS_NATIVE_DMA_PRODUCER_OBJECT_LIST = 11,
	GS_NATIVE_DMA_PRODUCER_SKINNED_PASS = 12,
	GS_NATIVE_DMA_PRODUCER_BATCHED_MODELS = 13,
	GS_NATIVE_DMA_PRODUCER_MODEL_PARTS = 14,
	GS_NATIVE_DMA_PRODUCER_DMAPACK_NORMAL = 15,
	GS_NATIVE_DMA_PRODUCER_MODEL_LIST = 16,
	GS_NATIVE_DMA_PRODUCER_DMAPACK_AFTER = 17,
	GS_NATIVE_DMA_PRODUCER_SKINNED_OBJECTS = 18,
	GS_NATIVE_DMA_PRODUCER_DMAPACK_LAST = 19
};

typedef int ( *GS_NATIVE_DMAPACK_RENDER_CALLBACK )( void *parameter );

int GS_NativeRenderBeginDmaFrame( int buffer_index );
int GS_NativeRenderQueueFrameFirst( void );
int GS_NativeRenderQueueViewport( int x, int y, int width, int height );
int GS_NativeRenderQueueClearViewport( unsigned int clear_color,
	int clear_flags );
int GS_NativeRenderQueueFrameInit( unsigned long long test_value,
	unsigned long long tex1_value, unsigned long long zbuf_value,
	unsigned int fog_color );
int GS_NativeRenderQueuePostFxMono(
	GS_NATIVE_POSTFX_MONO const *source );
int GS_NativeRenderSetDmapackCallback( void const *dmapack,
	GS_NATIVE_DMAPACK_RENDER_CALLBACK callback, void *parameter );
void GS_NativeRenderClearDmapackCallback( void const *dmapack );

int GS_NativeRenderQueueDmapackCallback( void const *dmapack );
int GS_NativeRenderQueueObjInit( GS_NATIVE_OBJ_INIT_PACKET const *source );
int GS_NativeRenderQueueStaticObject(
	GS_NATIVE_STATIC_OBJECT_SOURCE const *source );
void GS_NativeRenderSetDmaProducer( int producer_id );

void GS_NativeRenderSetDmaTraceFrame( unsigned int frame );
void GS_NativeRenderBeginDmaTaskConversion( void );
int GS_NativeRenderBeginDmaTaskTransaction( unsigned long long *owner );
int GS_NativeRenderOwnsDmaTaskTransaction( unsigned long long owner );
int GS_NativeRenderCommitDmaTaskTransaction( void );
int GS_NativeRenderCommitRawDmaTaskTransaction( unsigned long long owner );
int GS_NativeRenderQueueRawDmaTaskTransaction( unsigned long long owner,
	int dma_type, void *dma_ptr, int dma_size, void *store_addr, int store_qwc );
int GS_NativeRenderAbortDmaTaskTransaction( void );
void GS_NativeRenderCancelDmaTaskConversion( void );
void GS_NativeRenderMarkDmaTaskConversionFailureAt( unsigned int code );
#define GS_NativeRenderMarkDmaTaskConversionFailure() \
	GS_NativeRenderMarkDmaTaskConversionFailureAt( __LINE__ )
int GS_NativeRenderSuppressConvertedDmaTask( void );

int GS_NativeRenderQueueInlineGsPacket( void const *source,
	unsigned int qword_count );
int GS_NativeRenderQueuePrimInit(
	GS_NATIVE_PRIM_INIT_PACKET const *source );
int GS_NativeRenderQueuePrimLocal(
	GS_NATIVE_PRIM_LOCAL_PARAM const *source );
int GS_NativeRenderQueuePrimRender(
	GS_NATIVE_PRIM_RENDER_PACKET const *source,
	void const *position_data, void const *attribute_data );
int GS_NativeRenderQueueMdbLocal(
	GS_NATIVE_MDB_LOCAL_PARAM const *source );
int GS_NativeRenderQueueMdbWrap(
	GS_NATIVE_MDB_WRAP_PACKET const *source );
int GS_NativeRenderQueueMdbRender( GS_NATIVE_MDB_RENDER const *source,
	void const *vertex_data );
int GS_NativeRenderQueueMdbRenderColors( GS_NATIVE_MDB_RENDER const *source,
	void const *vertex_data, void const *color_data );
int GS_NativeRenderQueueEvmInit(
	GS_NATIVE_EVM_INIT_PACKET const *source );
int GS_NativeRenderQueueEvmLocal(
	GS_NATIVE_EVM_LOCAL_PARAM const *source, void const *matrix_data );
int GS_NativeRenderQueueEvmRender(
	GS_NATIVE_EVM_RENDER const *source );
int GS_NativeRenderQueueEvmRenderMulti(
	GS_NATIVE_EVM_RENDER const *source );
void GS_NativeRenderSuppressNextDmaTask( void );
int GS_NativeRenderActivateMoveReplacement( void const *replacement );
int GS_NativeRenderActivateLoadReplacement( void const *replacement );
void GS_NativeRenderDeactivateReplacement( void const *replacement );
int GS_NativeRenderQueueDmaTask( int dma_type, void *dma_ptr, int dma_size,
	void *store_addr, int store_qwc );
int GS_NativeRenderQueueDmaPair( void const *packet,
	void const *context_packet );
int GS_NativeRenderQueueDmaPairOwned( void const *packet,
	void const *context_packet, void const *owner, unsigned int phase,
	unsigned int priority, unsigned int flags );
int GS_NativeRenderBeginAutoPacket( void *dmapack, int skip_default );
int GS_NativeRenderAppendAutoPacket( void const *data, int size );
int GS_NativeRenderAppendAutoImage( void const *command_header,
	void const *image );
int GS_NativeRenderAppendAutoTexture( void const *command_header,
	void const *texture, int texture_size );
int GS_NativeRenderAppendAutoPreset( void const *command_header,
	void const *preset, int preset_size );
int GS_NativeRenderEndAutoPacket( void );
void GS_NativeRenderCancelAutoPacket( void );
int GS_NativeRenderPublishDmaFrame( int buffer_index );
GS_NATIVE_RENDER_COMMAND_NODE *GS_NativeRenderAcquireDmaFrame(
	int buffer_index );
GS_NATIVE_RENDER_COMMAND_NODE *GS_NativeRenderAcquireNextDmaFrame(
	int *buffer_index );
int GS_NativeRenderReleaseDmaFrame( int buffer_index );

#ifdef __cplusplus
}
#endif

#endif
