#include "native_direct_packet.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace
{
	constexpr std::uint32_t DmaTagIdMask = 0x70000000u;
	constexpr std::uint32_t DmaTagCnt = 0x10000000u;
	constexpr std::uint32_t DmaTagNativeDynamicTexture = 0x40000000u;
	constexpr std::uint32_t DmaTagEnd = 0x70000000u;
	constexpr std::size_t QwordSize = 16;
	constexpr std::uint32_t VifCommandMask = 0x7fu;
	constexpr std::uint32_t VifCommandFlushe = 0x10u;
	constexpr std::uint32_t VifCommandFlush = 0x11u;
	constexpr std::uint32_t VifCommandFlusha = 0x13u;
	constexpr std::uint32_t VifCommandDirect = 0x50u;
	constexpr std::uint32_t VifCommandDirectHl = 0x51u;
	constexpr std::uint32_t GifFormatPacked = 0u;
	constexpr std::uint32_t GifFormatRegisterList = 1u;
	constexpr std::uint32_t GifFormatImage = 2u;
	constexpr std::uint32_t GifFormatImage2 = 3u;

	struct GifDecodeState
	{
		std::size_t pendingImageQwords = 0;
		std::vector<unsigned char> imageData;
	};

	std::uint64_t Read64( unsigned char const *source )
	{
		std::uint64_t value;
		std::memcpy( &value, source, sizeof( value ) );
		return value;
	}

	bool ReadGifTag( unsigned char const *source, std::size_t available,
		GS_NATIVE_GIF_TAG &tag )
	{
		if( available < QwordSize ) return false;
		std::uint64_t const low = Read64( source );
		tag.nloop = static_cast<unsigned int>( low & 0x7fffu );
		tag.eop = static_cast<unsigned int>( ( low >> 15 ) & 1u );
		tag.pre = static_cast<unsigned int>( ( low >> 46 ) & 1u );
		tag.prim = static_cast<unsigned int>( ( low >> 47 ) & 0x7ffu );
		tag.format = static_cast<unsigned int>( ( low >> 58 ) & 3u );
		tag.nreg = static_cast<unsigned int>( ( low >> 60 ) & 0xfu );
		if( tag.nreg == 0 ) tag.nreg = 16;
		tag.registers = Read64( source + sizeof( std::uint64_t ) );
		return true;
	}

	bool DecodeGif( unsigned char const *data, std::size_t size,
		GS_NATIVE_DIRECT_CALLBACKS const *callbacks, void *user,
		GS_NATIVE_DIRECT_STATS &stats, GifDecodeState &state )
	{
		std::size_t offset = 0;
		if( state.pendingImageQwords != 0 ){
			std::size_t const availableQwords = size / QwordSize;
			std::size_t const take = std::min( state.pendingImageQwords,
				availableQwords );
			state.imageData.insert( state.imageData.end(), data,
				data + take * QwordSize );
			state.pendingImageQwords -= take;
			offset += take * QwordSize;
			stats.image_qwords += static_cast<unsigned int>( take );
			if( state.pendingImageQwords != 0 ) return offset == size;
			if( callbacks != nullptr && callbacks->image != nullptr ){
				callbacks->image( user, state.imageData.data(),
					static_cast<unsigned int>( state.imageData.size() / QwordSize ) );
			}
			state.imageData.clear();
		}
		while( offset < size ){
			GS_NATIVE_GIF_TAG tag{};
			if( !ReadGifTag( data + offset, size - offset, tag ) ) return false;
			offset += QwordSize;
			stats.gif_packets++;
			if( callbacks != nullptr && callbacks->gif_begin != nullptr ){
				callbacks->gif_begin( user, &tag );
			}

			std::size_t const valueCount =
				static_cast<std::size_t>( tag.nloop ) * tag.nreg;
			switch( tag.format ){
			case GifFormatPacked:
				if( valueCount > ( size - offset ) / QwordSize ) return false;
				for( std::size_t valueIndex = 0; valueIndex < valueCount;
					valueIndex++ ){
					unsigned long long value[ 2 ] = {
						Read64( data + offset ),
						Read64( data + offset + sizeof( std::uint64_t ) )
					};
					unsigned int const descriptor = static_cast<unsigned int>(
						( tag.registers >> ( ( valueIndex % tag.nreg ) * 4 ) ) & 0xfu );
					if( callbacks != nullptr &&
						callbacks->packed_register != nullptr ){
						callbacks->packed_register( user, descriptor, value );
					}
					offset += QwordSize;
					stats.packed_registers++;
				}
				break;
			case GifFormatRegisterList:
				if( valueCount > ( size - offset ) / sizeof( std::uint64_t ) ){
					return false;
				}
				for( std::size_t valueIndex = 0; valueIndex < valueCount;
					valueIndex++ ){
					unsigned int const descriptor = static_cast<unsigned int>(
						( tag.registers >> ( ( valueIndex % tag.nreg ) * 4 ) ) & 0xfu );
					if( callbacks != nullptr && callbacks->register_list != nullptr ){
						callbacks->register_list( user, descriptor,
							Read64( data + offset ) );
					}
					offset += sizeof( std::uint64_t );
					stats.register_list_values++;
				}
				offset = ( offset + QwordSize - 1 ) & ~( QwordSize - 1 );
				if( offset > size ) return false;
				break;
			case GifFormatImage:
			case GifFormatImage2:
				{
					std::size_t const availableQwords =
						( size - offset ) / QwordSize;
					std::size_t const take = std::min<std::size_t>(
						tag.nloop, availableQwords );
					if( take == tag.nloop ){
						if( callbacks != nullptr && callbacks->image != nullptr ){
							callbacks->image( user, data + offset, tag.nloop );
						}
					}else{
						state.imageData.assign( data + offset,
							data + offset + take * QwordSize );
						state.pendingImageQwords = tag.nloop - take;
					}
					offset += take * QwordSize;
					stats.image_qwords += static_cast<unsigned int>( take );
					if( state.pendingImageQwords != 0 ) return offset == size;
				}
				break;
			default:
				return false;
			}
		}
		return offset == size;
	}

	bool DecodeVif( std::uint32_t code, unsigned char const *data,
		std::size_t size, GS_NATIVE_DIRECT_CALLBACKS const *callbacks,
		void *user, GS_NATIVE_DIRECT_STATS &stats, GifDecodeState &state )
	{
		std::uint32_t const command = ( code >> 24 ) & VifCommandMask;
		if( command == 0 ) return true;
	if( command == VifCommandFlushe || command == VifCommandFlush ||
		command == VifCommandFlusha ){

		return size == 0 && ( code & 0xffffu ) == 0u;
	}
		if( command != VifCommandDirect && command != VifCommandDirectHl ){
			return false;
		}
		std::size_t const directSize =
			static_cast<std::size_t>( code & 0xffffu ) * QwordSize;
		if( directSize > size ) return false;
		stats.direct_packets++;
		return DecodeGif( data, directSize, callbacks, user, stats, state );
	}
}

extern "C" int GS_NativeDecodeDirectDma( void const *data, int size,
	GS_NATIVE_DIRECT_CALLBACKS const *callbacks, void *user,
	GS_NATIVE_DIRECT_STATS *stats )
{
	GS_NATIVE_DIRECT_STATS result{};
	auto const finish = [&]( int status ){
		if( stats != nullptr ) *stats = result;
		return status;
	};
	if( data == nullptr || size < 0 ) return finish( 0 );
	auto const *bytes = static_cast<unsigned char const *>( data );
	std::size_t offset = 0;
	std::size_t const totalSize = static_cast<std::size_t>( size );
	GifDecodeState gifState;

	while( offset + QwordSize <= totalSize ){
		std::size_t const tagOffset = offset;
		std::uint32_t words[ 4 ];
		std::memcpy( words, bytes + offset, sizeof( words ) );
		std::uint32_t const id = words[ 0 ] & DmaTagIdMask;
		std::size_t const payloadSize =
			static_cast<std::size_t>( words[ 0 ] & 0xffffu ) * QwordSize;
		result.dma_tags++;
		offset += QwordSize;
		if( id == DmaTagEnd ){
			if( payloadSize != 0 || offset != totalSize ||
				gifState.pendingImageQwords != 0 ){
				result.failure_offset = static_cast<unsigned int>( tagOffset );
				result.failure_dma_id = id;
				return finish( 0 );
			}
			return finish( 1 );
		}
		if( id == DmaTagNativeDynamicTexture ){
			if( payloadSize == 0 || payloadSize > totalSize - offset ){
				result.failure_offset = static_cast<unsigned int>( tagOffset );
				result.failure_dma_id = id;
				return finish( 0 );
			}
			if( callbacks != nullptr && callbacks->dynamic_texture != nullptr ){
				callbacks->dynamic_texture( user, bytes + offset,
					static_cast<unsigned int>( payloadSize / QwordSize ) );
			}
			result.dynamic_texture_commands++;
			offset += payloadSize;
			continue;
		}
		if( id != DmaTagCnt || payloadSize > totalSize - offset ){
			result.failure_offset = static_cast<unsigned int>( tagOffset );
			result.failure_dma_id = id;
			return finish( 0 );
		}
		if( !DecodeVif( words[ 3 ], bytes + offset, payloadSize,
			callbacks, user, result, gifState ) ){
			result.failure_offset = static_cast<unsigned int>( tagOffset );
			result.failure_dma_id = id;
			result.failure_vif_command = ( words[ 3 ] >> 24 ) & VifCommandMask;
			return finish( 0 );
		}
		offset += payloadSize;
	}
	result.failure_offset = static_cast<unsigned int>( offset );
	return finish( 0 );
}
