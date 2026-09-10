#ifndef GUY_SAVAGE_NATIVE_AUTO_DRAW_H
#define GUY_SAVAGE_NATIVE_AUTO_DRAW_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct GS_NATIVE_AUTO_DRAW_STATE {
	float vertex_scale;
	float texture_scale;
	float matrix[ 6 ];
	float view_mapping[ 4 ];
	float base_color[ 4 ];
	float surface_width;
	float surface_height;
	float viewport_width;
	float viewport_height;
	float draw_z;
	unsigned int has_texture;
	unsigned int texture_handle;
	unsigned int filter_linear;

	int frame_texture_page;
	unsigned long long clamp;
	unsigned long long tex0;
	unsigned long long alpha;
	unsigned long long test;
} GS_NATIVE_AUTO_DRAW_STATE;

typedef struct GS_NATIVE_AUTO_DRAW_VERTEX {
	float x;
	float y;
	float z;
	float u;
	float v;
	float color[ 4 ];
} GS_NATIVE_AUTO_DRAW_VERTEX;

typedef struct GS_NATIVE_AUTO_DRAW_BATCH {
	GS_NATIVE_AUTO_DRAW_VERTEX const *vertices;
	unsigned int vertex_count;
	unsigned int textured;
	unsigned int texture_handle;
	unsigned int filter_linear;
	int frame_texture_page;
	unsigned long long clamp;
	unsigned long long tex0;
	unsigned long long alpha;
	unsigned long long test;
} GS_NATIVE_AUTO_DRAW_BATCH;

typedef struct GS_NATIVE_AUTO_DRAW_IMAGE {
	unsigned int width;
	unsigned int height;
	unsigned short vram_address_64;
	unsigned short vram_width_64;
	unsigned short format;
	void const *data;
	unsigned int data_size;
} GS_NATIVE_AUTO_DRAW_IMAGE;

typedef struct GS_NATIVE_AUTO_DRAW_STATS {
	unsigned int commands;
	unsigned int draws;
	unsigned int vertices;
	unsigned int unsupported_commands;
	unsigned int opcode_counts[ 30 ];
} GS_NATIVE_AUTO_DRAW_STATS;

typedef struct GS_NATIVE_AUTO_DRAW_CALLBACKS {
	void ( *draw )( void *user, GS_NATIVE_AUTO_DRAW_BATCH const *batch );
	void ( *viewport )( void *user, int x, int y, int width, int height );
	void ( *image )( void *user, GS_NATIVE_AUTO_DRAW_IMAGE const *image );
	void ( *render_buffer )( void *user, int page );
} GS_NATIVE_AUTO_DRAW_CALLBACKS;

void GS_NativeAutoDrawInitState( GS_NATIVE_AUTO_DRAW_STATE *state );
int GS_NativeExecuteAutoDraw( void const *data, int size,
	GS_NATIVE_AUTO_DRAW_STATE *state,
	GS_NATIVE_AUTO_DRAW_CALLBACKS const *callbacks, void *user,
	GS_NATIVE_AUTO_DRAW_STATS *stats );

#ifdef __cplusplus
}
#endif

#endif
