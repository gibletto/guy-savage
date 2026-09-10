#ifndef GUY_SAVAGE_NATIVE_STATIC_OBJECT_H
#define GUY_SAVAGE_NATIVE_STATIC_OBJECT_H

#ifdef __cplusplus
extern "C" {
#endif

enum {
	GS_NATIVE_STATIC_OBJECT_QWORDS = 8,
	GS_NATIVE_STATIC_OBJECT_QWORD_BYTES = 16,
	GS_NATIVE_STATIC_OBJECT_MATRIX_BYTES = 64,

	GS_NATIVE_STATIC_OBJECT_SUBTYPE = 1,
	GS_NATIVE_STATIC_OBJECT_VERSION = 1,

	GS_NATIVE_STATIC_OBJECT_AN_GIFTAG_BYTES = 16,
	GS_NATIVE_STATIC_OBJECT_AN_VERTEX_BYTES = 0x30,
	GS_NATIVE_STATIC_OBJECT_AN_MAX_VERTICES = 99
};

typedef struct GS_NATIVE_STATIC_OBJECT_SOURCE {
	unsigned int flags;
	int texture_id;
	unsigned int texture_handle;
	unsigned int pass;
	unsigned int matrix_upload_qwc;
	void const *matrix_upload;
	unsigned int matrix_count;
	void const *matrix_stream;
	void const *texture_state;
	void const *vu_packet;
} GS_NATIVE_STATIC_OBJECT_SOURCE;

typedef struct GS_NATIVE_STATIC_OBJECT_COMMAND {
	unsigned int size;
	unsigned short subtype;
	unsigned short version;
	unsigned int flags;
	int texture_id;
	unsigned int texture_handle;
	unsigned int pass;
	unsigned int matrix_upload_qwc;
	unsigned int matrix_count;
	unsigned int matrix_upload_bytes;
	unsigned int matrix_stream_bytes;
	unsigned int texture_state[ GS_NATIVE_STATIC_OBJECT_QWORDS ][ 4 ];
	unsigned int vu_packet[ GS_NATIVE_STATIC_OBJECT_QWORDS ][ 4 ];
} GS_NATIVE_STATIC_OBJECT_COMMAND;

typedef struct GS_NATIVE_STATIC_OBJECT_VIEW {
	unsigned int flags;
	int texture_id;
	unsigned int texture_handle;
	unsigned int pass;
	unsigned int matrix_upload_qwc;
	unsigned int matrix_count;
	unsigned int const *texture_state;
	unsigned int const *vu_packet;
	void const *matrix_upload;
	void const *matrix_stream;
} GS_NATIVE_STATIC_OBJECT_VIEW;

typedef struct GS_NATIVE_STATIC_OBJECT_AN_VERTEX_BLOCK_VIEW {
	unsigned int flags;
	int texture_id;
	unsigned int texture_handle;
	unsigned int pass;
	unsigned int vertex_count;
	unsigned int vertex_qwc;
	unsigned int matrix_count;
	unsigned int const *texture_state;
	unsigned int const *vu_packet;
	void const *vertices;
	void const *matrices;
} GS_NATIVE_STATIC_OBJECT_AN_VERTEX_BLOCK_VIEW;

int GS_NativeValidateStaticObjectSource(
	GS_NATIVE_STATIC_OBJECT_SOURCE const *source);
unsigned int GS_NativeStaticObjectCommandSize(
	GS_NATIVE_STATIC_OBJECT_SOURCE const *source);

int GS_NativeDecodeStaticObjectCommand(
	GS_NATIVE_STATIC_OBJECT_COMMAND const *command, unsigned int available_bytes,
	GS_NATIVE_STATIC_OBJECT_VIEW *view);

int GS_NativeDecodeStaticObjectAnVertexBlock(
	GS_NATIVE_STATIC_OBJECT_COMMAND const *command, unsigned int available_bytes,
	GS_NATIVE_STATIC_OBJECT_AN_VERTEX_BLOCK_VIEW *view);

struct _DG_TEX;
struct _DG_TEX_TRANS;
unsigned int GS_NativeStaticObjectResolveTextureHandle(
	struct _DG_TEX const *textures, unsigned int texture_count,
	struct _DG_TEX_TRANS const *texture_state);

#ifdef __cplusplus
}
#endif

#endif
