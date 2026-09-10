#include "native_auto_packet.h"

#include <cstdint>
#include <cstring>
#include <limits>

namespace
{
	int FixedCommandSize( unsigned int opcode )
	{
		static int const sizes[ 26 ] = {
			12, 20, 28, 36, 16, 24, 32, 0, 0, 0, 12, 20, 12,
			8, 24, 8, 8, sizeof( GS_NATIVE_AUTO_TEXTURE_COMMAND ),
			12, 12, 8, sizeof( GS_NATIVE_AUTO_PRESET_COMMAND ), 8, 8, 8, 4
		};
		return opcode < 26 ? sizes[ opcode ] : 0;
	}

	bool CommandSize( unsigned char const *data, int remaining,
		unsigned int opcode, int *size )
	{
		if( size == nullptr ) return false;
		if( opcode >= 7 && opcode <= 9 ){
			if( remaining < 8 ) return false;
			std::int32_t count = 0;
			std::memcpy( &count, data + 4, sizeof( count ) );

			std::int32_t const minimum = opcode == 7 ? 1 : 2;
			std::int32_t const vertexCount = count < minimum ? minimum : count;
			if( vertexCount >
				( std::numeric_limits<int>::max() - 8 ) / 16 ) return false;
			*size = 8 + vertexCount * 16;
			return true;
		}
		if( opcode == 14 ){
			if( remaining < static_cast<int>(
				sizeof( GS_NATIVE_AUTO_IMAGE_COMMAND ) ) ) return false;
			GS_NATIVE_AUTO_IMAGE_COMMAND image{};
			std::memcpy( &image, data, sizeof( image ) );
			if( image.data_size > static_cast<unsigned int>(
				std::numeric_limits<int>::max() - sizeof( image ) ) ) return false;
			*size = static_cast<int>( sizeof( image ) + image.data_size );
			return true;
		}
		*size = FixedCommandSize( opcode );
		return *size != 0;
	}
}

extern "C" int GS_NativeDecodeAutoImage(
	GS_NATIVE_AUTO_COMMAND const *command, GS_NATIVE_AUTO_IMAGE_INFO *image )
{
	if( image != nullptr ) std::memset( image, 0, sizeof( *image ) );
	if( command == nullptr || image == nullptr || command->opcode != 14 ||
		command->size < static_cast<int>( sizeof( GS_NATIVE_AUTO_IMAGE_COMMAND ) ) ){
		return 0;
	}
	auto const *record = static_cast<GS_NATIVE_AUTO_IMAGE_COMMAND const *>(
		command->data );
	if( record->data_size != static_cast<unsigned int>(
		command->size - sizeof( *record ) ) ) return 0;
	image->width = record->width;
	image->height = record->height;
	image->vram_address_64 = record->vram_address_64;
	image->vram_width_64 = record->vram_width_64;
	image->format = record->format;
	image->data = record + 1;
	image->data_size = record->data_size;
	return 1;
}

extern "C" int GS_NativeDecodeAutoPacket( void const *data, int size,
	GS_NATIVE_AUTO_CALLBACKS const *callbacks, void *user,
	GS_NATIVE_AUTO_STATS *stats )
{
	if( stats != nullptr ) std::memset( stats, 0, sizeof( *stats ) );
	if( data == nullptr || size < 4 ) return 0;
	auto const *bytes = static_cast<unsigned char const *>( data );
	int offset = 0;
	while( offset < size ){
		unsigned int const opcode = bytes[ offset ];
		if( opcode == 29 ) return offset + 4 == size ? 1 : 0;
		if( opcode >= 26 ) return 0;
		int commandSize = 0;
		if( !CommandSize( bytes + offset, size - offset, opcode,
			&commandSize ) || commandSize > size - offset ) return 0;
		if( stats != nullptr ){
			stats->commands++;
			if( opcode >= 1 && opcode <= 9 ) stats->draw_commands++;
			else if( opcode == 13 || opcode == 14 || opcode == 17 )
				stats->texture_commands++;
			else stats->state_commands++;
		}
		if( callbacks != nullptr && callbacks->command != nullptr ){
			GS_NATIVE_AUTO_COMMAND const command = {
				opcode, bytes + offset, commandSize
			};
			callbacks->command( user, &command );
		}
		offset += commandSize;
	}
	return 0;
}

extern "C" int GS_NativeDecodeAutoTexture(
	GS_NATIVE_AUTO_TEXTURE_COMMAND const *command,
	GS_NATIVE_AUTO_TEXTURE_INFO *texture )
{
	if( texture != nullptr ) std::memset( texture, 0, sizeof( *texture ) );
	if( command == nullptr || texture == nullptr || command->opcode != 17 ||
		command->has_texture == 0 ) return 0;
	texture->u_offset = command->texture.u_offset;
	texture->v_offset = command->texture.v_offset;
	texture->u_scale = command->texture.u_scale;
	texture->v_scale = command->texture.v_scale;
	texture->texture_id = command->texture.texture_id;
	texture->tri_id = command->texture.tri_id;
	texture->flags = command->texture.flags;
	texture->texture_handle = command->texture.texture_handle;
	texture->clamp = command->texture.state.wrap.value;
	texture->tex0 = command->texture.state.image.value;
	texture->alpha = command->texture.state.blend.value;
	return 1;
}

extern "C" int GS_NativeDecodeAutoPreset(
	GS_NATIVE_AUTO_PRESET_COMMAND const *command,
	GS_NATIVE_AUTO_PRESET_INFO *preset )
{
	if( preset != nullptr ) std::memset( preset, 0, sizeof( *preset ) );
	if( command == nullptr || preset == nullptr || command->opcode != 21 )
		return 0;
	preset->mode = command->mode;
	preset->clamp = command->preset.state.wrap.value;
	preset->tex0 = command->preset.state.image.value;
	preset->alpha = command->preset.state.blend.value;
	return 1;
}
