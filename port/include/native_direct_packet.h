#ifndef GUY_SAVAGE_NATIVE_DIRECT_PACKET_H
#define GUY_SAVAGE_NATIVE_DIRECT_PACKET_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct GS_NATIVE_GIF_TAG {
	unsigned int nloop;
	unsigned int eop;
	unsigned int pre;
	unsigned int prim;
	unsigned int format;
	unsigned int nreg;
	unsigned long long registers;
} GS_NATIVE_GIF_TAG;

typedef struct GS_NATIVE_DIRECT_STATS {
	unsigned int dma_tags;
	unsigned int direct_packets;
	unsigned int gif_packets;
	unsigned int packed_registers;
	unsigned int register_list_values;
	unsigned int image_qwords;
	unsigned int dynamic_texture_commands;
	unsigned int failure_offset;
	unsigned int failure_dma_id;
	unsigned int failure_vif_command;
} GS_NATIVE_DIRECT_STATS;

typedef struct GS_NATIVE_DIRECT_CALLBACKS {
	void ( *gif_begin )( void *user, GS_NATIVE_GIF_TAG const *tag );
	void ( *packed_register )( void *user, unsigned int descriptor,
		unsigned long long const value[ 2 ] );
	void ( *register_list )( void *user, unsigned int descriptor,
		unsigned long long value );
	void ( *image )( void *user, void const *data, unsigned int qwords );
	void ( *dynamic_texture )( void *user, void const *data,
		unsigned int qwords );
} GS_NATIVE_DIRECT_CALLBACKS;

int GS_NativeDecodeDirectDma( void const *data, int size,
	GS_NATIVE_DIRECT_CALLBACKS const *callbacks, void *user,
	GS_NATIVE_DIRECT_STATS *stats );

#ifdef __cplusplus
}
#endif

#endif
