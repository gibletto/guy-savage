#ifndef GUY_SAVAGE_NATIVE_VU_CAPTURE_H
#define GUY_SAVAGE_NATIVE_VU_CAPTURE_H

#ifdef __cplusplus
extern "C" {
#endif

enum GS_NATIVE_VU_CAPTURE_KIND {
	GS_NATIVE_VU_CAPTURE_FX_TEMPLATE = 1,
	GS_NATIVE_VU_CAPTURE_FX_TEXTURE_TABLE = 2,
	GS_NATIVE_VU_CAPTURE_FX_STATE = 3,
	GS_NATIVE_VU_CAPTURE_FX_FRAME_CHAIN = 4,
	GS_NATIVE_VU_CAPTURE_FX_SPRITE = 5,
	GS_NATIVE_VU_CAPTURE_FX_LAYERED = 6,
	GS_NATIVE_VU_CAPTURE_FX_BILLBOARD = 7,
	GS_NATIVE_VU_CAPTURE_FX_BILLBOARD_ALT = 8,
	GS_NATIVE_VU_CAPTURE_MAKE_SPOT = 9,
	GS_NATIVE_VU_CAPTURE_SHADOW_MASK_DIRECT = 10,
	GS_NATIVE_VU_CAPTURE_SHADOW_MASK_PACKET = 11,
	GS_NATIVE_VU_CAPTURE_COVER_SHADOW = 12,
	GS_NATIVE_VU_CAPTURE_FX_DMA_RANGE = 13
};

enum GS_NATIVE_VU_MASK_COVER_DECODE_STATUS {
	GS_NATIVE_VU_MASK_COVER_DECODE_OK = 0,
	GS_NATIVE_VU_MASK_COVER_DECODE_INVALID_ARGUMENT = 1,
	GS_NATIVE_VU_MASK_COVER_DECODE_UNKNOWN_KIND = 2,
	GS_NATIVE_VU_MASK_COVER_DECODE_TRUNCATED = 3
};

enum GS_NATIVE_VU_MASK_COVER_FIELDS {
	GS_NATIVE_VU_MASK_COVER_FIELD_FIXED_TARGET = 0x00000001u,
	GS_NATIVE_VU_MASK_COVER_FIELD_VU_STATE = 0x00000002u,
	GS_NATIVE_VU_MASK_COVER_FIELD_DIRECT_PAYLOAD = 0x00000004u,
	GS_NATIVE_VU_MASK_COVER_FIELD_FIXED_MASK_PACKET = 0x00000008u,
	GS_NATIVE_VU_MASK_COVER_MISSING_VU_PROGRAM = 0x00000100u,
	GS_NATIVE_VU_MASK_COVER_MISSING_GEOMETRY = 0x00000200u,
	GS_NATIVE_VU_MASK_COVER_MISSING_GIF_LAYOUT = 0x00000400u,
	GS_NATIVE_VU_MASK_COVER_MISSING_COMPANION = 0x00000800u
};

typedef struct GS_NATIVE_VU_MASK_COVER_COMMAND {
	unsigned int kind;
	unsigned int frame_index;
	unsigned int sequence;
	unsigned int packet_bytes;
	unsigned int state_qword_count;
	unsigned int direct_qword_count;
	unsigned int target_frame_page;
	unsigned int target_zbuf_page;
	unsigned int target_width;
	unsigned int target_height;
	unsigned int known_fields;
	unsigned int missing_fields;
	unsigned int ready_to_draw;
} GS_NATIVE_VU_MASK_COVER_COMMAND;

typedef struct GS_NATIVE_VU_TYPED_CAPTURE_STATS {
	unsigned int decoded_commands;
	unsigned int rejected_commands;
	unsigned int dropped_commands;
} GS_NATIVE_VU_TYPED_CAPTURE_STATS;

void GS_NativeVuCaptureBeginFrame( int buffer_index );
void GS_NativeVuCaptureRecord( unsigned int kind, void const *data,
	unsigned int byte_count );
void GS_NativeVuCaptureRecordDmaRange( unsigned int address,
	unsigned int byte_count );
int GS_NativeVuDecodeMaskCoverCapture( unsigned int kind,
	void const *data, unsigned int byte_count,
	GS_NATIVE_VU_MASK_COVER_COMMAND *command );
unsigned int GS_NativeVuCaptureDrainMaskCoverCommands(
	GS_NATIVE_VU_MASK_COVER_COMMAND *commands, unsigned int capacity );
void GS_NativeVuCaptureGetTypedStats(
	GS_NATIVE_VU_TYPED_CAPTURE_STATS *stats );

#ifdef __cplusplus
}
#endif

#endif
