#ifndef GUY_SAVAGE_NATIVE_AUTO_PACKET_H
#define GUY_SAVAGE_NATIVE_AUTO_PACKET_H

#include "native_texture_state.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct GS_NATIVE_AUTO_COMMAND
{
	unsigned int opcode;
	void const *data;
	int size;
} GS_NATIVE_AUTO_COMMAND;

#define GS_NATIVE_AUTO_TEXTURE_BYTES sizeof( GS_NATIVE_MDB_TEXTURE )

typedef struct GS_NATIVE_AUTO_TEXTURE_COMMAND
{
	unsigned char opcode;
	unsigned char reserved01[ 3 ];
	unsigned int has_texture;
	GS_NATIVE_MDB_TEXTURE texture;
} GS_NATIVE_AUTO_TEXTURE_COMMAND;

typedef struct GS_NATIVE_AUTO_TEXTURE_INFO
{
	float u_offset;
	float v_offset;
	float u_scale;
	float v_scale;
	unsigned int texture_id;
	unsigned int tri_id;
	unsigned int flags;
	unsigned int texture_handle;
	unsigned long long clamp;
	unsigned long long tex0;
	unsigned long long alpha;
} GS_NATIVE_AUTO_TEXTURE_INFO;

typedef struct GS_NATIVE_AUTO_IMAGE_COMMAND
{
	unsigned char opcode;
	unsigned char reserved01[ 3 ];
	unsigned int width;
	unsigned int height;
	unsigned short vram_address_64;
	unsigned short vram_width_64;
	unsigned short format;
	unsigned char reserved12[ 2 ];
	unsigned int data_size;
} GS_NATIVE_AUTO_IMAGE_COMMAND;

typedef struct GS_NATIVE_AUTO_IMAGE_INFO
{
	unsigned int width;
	unsigned int height;
	unsigned short vram_address_64;
	unsigned short vram_width_64;
	unsigned short format;
	void const *data;
	unsigned int data_size;
} GS_NATIVE_AUTO_IMAGE_INFO;

typedef struct GS_NATIVE_AUTO_PRESET_COMMAND
{
	unsigned char opcode;
	unsigned char reserved01[ 3 ];
	int mode;
	GS_NATIVE_MDB_TEXTURE preset;
} GS_NATIVE_AUTO_PRESET_COMMAND;

typedef struct GS_NATIVE_AUTO_PRESET_INFO
{
	int mode;
	unsigned long long clamp;
	unsigned long long tex0;
	unsigned long long alpha;
} GS_NATIVE_AUTO_PRESET_INFO;

typedef struct GS_NATIVE_AUTO_STATS
{
	unsigned int commands;
	unsigned int draw_commands;
	unsigned int texture_commands;
	unsigned int state_commands;
} GS_NATIVE_AUTO_STATS;

typedef struct GS_NATIVE_AUTO_CALLBACKS
{
	void ( *command )( void *user, GS_NATIVE_AUTO_COMMAND const *command );
} GS_NATIVE_AUTO_CALLBACKS;

int GS_NativeDecodeAutoPacket( void const *data, int size,
	GS_NATIVE_AUTO_CALLBACKS const *callbacks, void *user,
	GS_NATIVE_AUTO_STATS *stats );

int GS_NativeDecodeAutoTexture(
	GS_NATIVE_AUTO_TEXTURE_COMMAND const *command,
	GS_NATIVE_AUTO_TEXTURE_INFO *texture );
int GS_NativeDecodeAutoImage( GS_NATIVE_AUTO_COMMAND const *command,
	GS_NATIVE_AUTO_IMAGE_INFO *image );
int GS_NativeDecodeAutoPreset(
	GS_NATIVE_AUTO_PRESET_COMMAND const *command,
	GS_NATIVE_AUTO_PRESET_INFO *preset );

#ifdef __cplusplus
}
#endif

#endif
