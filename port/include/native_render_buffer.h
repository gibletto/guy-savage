#ifndef GUY_SAVAGE_NATIVE_RENDER_BUFFER_H
#define GUY_SAVAGE_NATIVE_RENDER_BUFFER_H

#include "native_texture_state.h"

struct _GS_MESH_PART;

#ifdef __cplusplus
extern "C" {
#endif

enum GS_NATIVE_RENDER_COMMAND {
	GS_RCMD_LABEL = 0,
	GS_RCMD_PUSH_PROFILE_MARKER = 1,
	GS_RCMD_POP_PROFILE_MARKER = 2,
	GS_RCMD_PUSH_PROFILE_REGION_MARKER = 3,
	GS_RCMD_POP_PROFILE_REGION_MARKER = 4,
	GS_RCMD_FRAME_FIRST_PACKET = 5,
	GS_RCMD_FRAME_NEW_VIEWPORT_INFO_PACKET = 6,
	GS_RCMD_FRAME_INIT_PACKET = 7,
	GS_RCMD_FRAME_MSAA_END_PACKET = 8,
	GS_RCMD_PRIM_START_PASS = 9,
	GS_RCMD_PRIM_RENDER_DEPRECATED = 10,
	GS_RCMD_PRIM_INIT_PACKET = 11,
	GS_RCMD_PRIM_LOCAL_PARAM = 12,
	GS_RCMD_PRIM_RENDER_PACKET = 13,
	GS_RCMD_PRIM_BEGIN_OFFSCREEN = 14,
	GS_RCMD_PRIM_END_OFFSCREEN = 15,
	GS_RCMD_DMAPACK_AUTO_PACKET = 16,
	GS_RCMD_DMAPACK_DIRECT = 17,
	GS_RCMD_FRAME_STORE_BEGIN = 18,
	GS_RCMD_FRAME_STORE_END = 19,
	GS_RCMD_COPY_RENDER_TARGET_TO_QUARTER_TEMP = 20,
	GS_RCMD_RESTORE_FOG_COLOR = 21,
	GS_RCMD_SET_VIEWPORT = 22,
	GS_RCMD_SET_RASTER_MASK = 23,
	GS_RCMD_UPDATE_DYNAMIC_TEXTURE = 24,
	GS_RCMD_POSTFX_MONO = 25,
	GS_RCMD_POSTFX_BLINDS = 26,
	GS_RCMD_END_DEFAULT_COMMANDS = 27,
	GS_RCMD_DUMMY = 28,
	GS_RCMD_CLEAR_VIEWPORT = 29,
	GS_RCMD_OBJ_INIT_PACKET = 30,

	GS_RCMD_MDB_LOCAL_PARAM = 31,
	GS_RCMD_MDB_WRAP_PACKET = 32,
	GS_RCMD_MDB_RENDER = 33,

	GS_RCMD_EVM_INIT_PACKET = 53,
	GS_RCMD_EVM_LOCAL_PARAM = 54,
	GS_RCMD_EVM_RENDER = 55,
	GS_RCMD_EVM_RENDER_MULTI = 56,

	GS_RCMD_GUY_STATIC_OBJECT = 80
};

typedef struct GS_NATIVE_RENDER_COMMAND_NODE {
	unsigned int id;
	char *data;
	struct GS_NATIVE_RENDER_COMMAND_NODE *next;
} GS_NATIVE_RENDER_COMMAND_NODE;

typedef struct GS_NATIVE_RENDER_DMAPACK {
	void *dmapack;
	void *data;
	int data_size;
	unsigned int flags;
} GS_NATIVE_RENDER_DMAPACK;

#define GS_NATIVE_DMAPACK_SKIP_DEFAULT	0x00000001u

typedef struct GS_NATIVE_SET_VIEWPORT {
	int x;
	int y;
	int width;
	int height;
} GS_NATIVE_SET_VIEWPORT;

typedef struct GS_NATIVE_CLEAR_VIEWPORT {
	unsigned int clear_color;
	int clear_flags;
} GS_NATIVE_CLEAR_VIEWPORT;

typedef struct GS_NATIVE_FRAME_INIT_PACKET {
	unsigned long long test_value;
	unsigned long long tex1_value;
	unsigned long long zbuf_value;
	unsigned int fog_color;
	unsigned int reserved;
} GS_NATIVE_FRAME_INIT_PACKET;

enum GS_NATIVE_MONO_TYPE {
	GS_NATIVE_MONO_MINI = 0,
	GS_NATIVE_MONO_SCENE = 1,
	GS_NATIVE_MONO_MINI_GLARE = 2
};

typedef struct GS_NATIVE_POSTFX_MONO {
	float color_weighting[ 4 ];
	int mono_type;
	unsigned int palette[ 256 ];
} GS_NATIVE_POSTFX_MONO;

enum GS_NATIVE_DYNAMIC_TEXTURE_OPERATION {
	GS_NATIVE_DYNAMIC_TEXTURE_MOVE = 0,
	GS_NATIVE_DYNAMIC_TEXTURE_LOAD = 1
};

typedef struct GS_NATIVE_UPDATE_DYNAMIC_TEXTURE {
	unsigned int operation;
	unsigned int destination_handle;
	unsigned int source_handle;
	unsigned int texel_data_size;
	unsigned int palette_data_size;
	unsigned int texel_width;
	unsigned int texel_height;
	unsigned int texel_format;
	unsigned int palette_width;
	unsigned int palette_height;
	unsigned int palette_format;
	unsigned int reserved2c;
	unsigned long long tex0;
	unsigned int reserved38[ 2 ];
} GS_NATIVE_UPDATE_DYNAMIC_TEXTURE;

typedef struct GS_NATIVE_OBJ_INIT_PACKET {
	float clamp_min[ 4 ];
	float clamp_max[ 4 ];
	float fog_param[ 4 ];
	float color_clip;
	float poly_alpha;
	float specular_mul;
	float specular_clip;
	float scale[ 4 ];
	float offset[ 4 ];
	float param[ 4 ];
	float aspect[ 4 ];
	float perspective[ 4 ][ 4 ];
} GS_NATIVE_OBJ_INIT_PACKET;

typedef struct GS_NATIVE_PRIM_INIT_PACKET {
	float aspect[ 4 ];
	float perspective[ 4 ][ 4 ];
	float fog_param[ 4 ];
} GS_NATIVE_PRIM_INIT_PACKET;

typedef struct GS_NATIVE_PRIM_LOCAL_PARAM {
	float screen[ 4 ][ 4 ];
} GS_NATIVE_PRIM_LOCAL_PARAM;

typedef struct GS_NATIVE_PRIM_RENDER_PACKET {

	const struct _GS_MESH_PART *owner;
	unsigned short owner_packet_index;
	unsigned short owner_packet_count;
	unsigned int prim_flags;
	unsigned int packet_flags;
	unsigned int texture_id;
	unsigned int texture_handle;
	unsigned int position_data_size;
	unsigned int attribute_data_size;
	unsigned short type;
	unsigned short vertex_count;
	unsigned short stream_count;
	unsigned short pass;
	unsigned int giftag_normal[ 4 ];
	unsigned int giftag_clip[ 4 ];
	unsigned char texture_state[ 0x80 ];
} GS_NATIVE_PRIM_RENDER_PACKET;

typedef struct GS_NATIVE_MDB_LOCAL_PARAM {
	float model[ 4 ][ 4 ];
	float world[ 4 ][ 4 ];
	float perspective[ 4 ][ 4 ];
	float opt0[ 4 ][ 4 ];
	float light_dir[ 4 ][ 4 ];
	float light_col[ 4 ][ 4 ];
	unsigned int primary_tri_id;
	unsigned int model_flags;
	int poly_alpha;
	unsigned int reserved18c;
} GS_NATIVE_MDB_LOCAL_PARAM;

typedef struct GS_NATIVE_MDB_WRAP_PACKET {
	unsigned int qwords[ 8 ][ 4 ];
} GS_NATIVE_MDB_WRAP_PACKET;

typedef struct GS_NATIVE_MDB_RENDER {
	unsigned int model_handle;
	unsigned int unit_index;
	unsigned int packet_index;
	unsigned int mesh_handle;
	unsigned int packet_flags;
	unsigned int vertex_count;
	unsigned int stride_qwords;
	unsigned int vertex_data_size;
	unsigned int texture_ids[ 3 ];
	unsigned int texture_handles[ 3 ];
	unsigned int unit_flags;
	unsigned int draw_flags;
	float normal_scale[ 4 ];

	unsigned int color_data_size;
	unsigned int reserved44[ 2 ];
	float part_matrix[ 4 ][ 4 ];
	GS_NATIVE_MDB_TEXTURE textures[ 3 ];
} GS_NATIVE_MDB_RENDER;

typedef struct GS_NATIVE_EVM_INIT_PACKET {
	float eye_pers[ 4 ][ 4 ];
	float eye_inv[ 4 ][ 4 ];
	float fog_param[ 4 ];
} GS_NATIVE_EVM_INIT_PACKET;

typedef struct GS_NATIVE_EVM_LOCAL_PARAM {
	float light_dir[ 4 ][ 4 ];
	float light_col[ 4 ][ 4 ];
	unsigned int matrix_count;
	unsigned int matrix_data_size;
	unsigned int create_flags;
	unsigned int model_flags;
	int poly_alpha;
	unsigned int is_ir_mode;
	unsigned int fade;
	unsigned int model_handle;
} GS_NATIVE_EVM_LOCAL_PARAM;

typedef struct GS_NATIVE_EVM_RENDER {
	unsigned int model_handle;
	unsigned int packet_kind;
	unsigned int draw_mode;
	unsigned int unit_index;
	unsigned int packet_index;

	unsigned int packet_count;
	unsigned int reserved0;
	unsigned long long texture_source_identity[ 3 ];
	unsigned int primary_tri_id;
	unsigned int model_magic;
	unsigned int create_flags;
	unsigned int model_flags;
	unsigned int unit_flags;
	unsigned int draw_flags;
	unsigned int effective_draw_flags;
	unsigned int vertex_count;
	unsigned int stream_width;
	unsigned int unit_stream_width;
	unsigned int stream_dest;
	unsigned int blend_enabled;
	unsigned int packet_param;
	unsigned int uv_slot;
	int mscal_code;
	unsigned int texture_mask;
	unsigned int stream_handle[ 3 ];
	unsigned int stream_size[ 3 ];
	unsigned int unit_palette_count;
	unsigned char unit_palette_index[ 8 ];
	unsigned char record_palette_index[ 8 ];
	GS_NATIVE_MDB_TEXTURE textures[ 3 ];
} GS_NATIVE_EVM_RENDER;

#define GS_NATIVE_VIEWPORT_CLEAR_FRAME	0x00000002
#define GS_NATIVE_VIEWPORT_CLEAR_DEPTH	0x00000004

int GS_NativeRenderBufferInit( int buffer_size );
int GS_NativeRenderBufferInitExpandable( int initial_size, int maximum_size );
void GS_NativeRenderBufferShutdown( void );
void GS_NativeRenderBufferSetWriterThread( void );
void GS_NativeRenderBufferUnsetWriterThread( void );
int GS_NativeRenderBufferSetWritable( int buffer_index );
int GS_NativeRenderBufferClear( void );
void *GS_NativeRenderBufferAlloc( int size );
void *GS_NativeRenderBufferCurrent( void );
int GS_NativeRenderBufferSetCurrent( void *ptr );
int GS_NativeRenderBufferAddCommand( unsigned int id, void *data );
int GS_NativeRenderBufferCheckpoint( unsigned long long *token );
int GS_NativeRenderBufferOwnsCheckpoint( unsigned long long token );
int GS_NativeRenderBufferCommit( unsigned long long token );
int GS_NativeRenderBufferRollback( unsigned long long token );
GS_NATIVE_RENDER_COMMAND_NODE *GS_NativeRenderBufferFirst( int buffer_index );
int GS_NativeRenderBufferLockForRead( int buffer_index );
int GS_NativeRenderBufferUnlockForRead( int buffer_index );
int GS_NativeRenderBufferUsedSize( int buffer_index );
int GS_NativeRenderBufferCapacity( void );
int GS_NativeRenderBufferCommittedSize( int buffer_index );
unsigned int GS_NativeRenderBufferFailedAllocations( int buffer_index );

#ifdef __cplusplus
}
#endif

#endif
