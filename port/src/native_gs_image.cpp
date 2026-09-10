#include "native_gs_image.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

namespace
{
	constexpr std::uint32_t ClutTableT32I4[ 16 ] = {
		0, 1, 4, 5, 8, 9, 12, 13,
		2, 3, 6, 7, 10, 11, 14, 15
	};
	constexpr std::uint32_t ClutTableT32I8Group[ 16 ] = {
		0, 64, 16, 80, 32, 96, 48, 112,
		128, 192, 144, 208, 160, 224, 176, 240
	};

	bool IsIndexed8( unsigned int format )
	{
		return format == 19u || format == 27u;
	}

	bool IsIndexed4( unsigned int format )
	{
		return format == 20u || format == 36u || format == 44u;
	}

	void Decode16( std::uint16_t value, bool useAlpha, std::uint8_t *rgba )
	{
		rgba[ 0 ] = static_cast<std::uint8_t>( ( value & 0x1fu ) * 255u / 31u );
		rgba[ 1 ] = static_cast<std::uint8_t>(
			( ( value >> 5 ) & 0x1fu ) * 255u / 31u );
		rgba[ 2 ] = static_cast<std::uint8_t>(
			( ( value >> 10 ) & 0x1fu ) * 255u / 31u );
		rgba[ 3 ] = useAlpha ?
			( ( value & 0x8000u ) != 0 ? 0x80u : 0u ) : 0xffu;
	}

	bool ReadPaletteColor( GS_NATIVE_GS_IMAGE_SOURCE const *palette,
		std::uint32_t paletteIndex, bool useAlpha, std::uint8_t *rgba )
	{
		if( palette == nullptr || palette->data == nullptr ) return false;
		if( palette->format == 0u ){
			std::uint32_t const physicalIndex = ( paletteIndex & ~255u ) +
				ClutTableT32I8Group[ ( paletteIndex >> 4u ) & 15u ] +
				ClutTableT32I4[ paletteIndex & 15u ];
			std::size_t const offset = static_cast<std::size_t>( physicalIndex ) * 4u;
			if( offset > palette->data_size || palette->data_size - offset < 4u )
				return false;
			auto const *source = static_cast<std::uint8_t const *>( palette->data ) +
				offset;
			std::memcpy( rgba, source, 3u );
			rgba[ 3 ] = useAlpha ? source[ 3 ] : 0xffu;
			return true;
		}
		if( palette->format == 2u || palette->format == 10u ){
			std::size_t const offset = static_cast<std::size_t>( paletteIndex ) * 2u;
			if( offset > palette->data_size || palette->data_size - offset < 2u )
				return false;
			auto const *source = static_cast<std::uint8_t const *>( palette->data );
			std::uint16_t const value = static_cast<std::uint16_t>(
				source[ offset ] | source[ offset + 1u ] << 8 );
			Decode16( value, useAlpha, rgba );
			return true;
		}
		return false;
	}
}

extern "C" int GS_NativeDecodeGsImageRgba(
	GS_NATIVE_GS_IMAGE_SOURCE const *texels,
	GS_NATIVE_GS_IMAGE_SOURCE const *palette, unsigned long long tex0,
	void *destination, size_t capacity )
{
	if( texels == nullptr || texels->data == nullptr || destination == nullptr ||
		texels->width == 0 || texels->height == 0 ) return 0;
	if( texels->width > std::numeric_limits<std::size_t>::max() /
		texels->height / 4u ) return 0;
	std::size_t const pixelCount = static_cast<std::size_t>( texels->width ) *
		texels->height;
	if( capacity < pixelCount * 4u ) return 0;
	auto *rgba = static_cast<std::uint8_t *>( destination );
	bool const useAlpha = ( ( tex0 >> 34 ) & 1u ) != 0;
	if( texels->format == 0u ){
		if( texels->data_size < pixelCount * 4u ) return 0;
		std::memcpy( rgba, texels->data, pixelCount * 4u );
		for( std::size_t index = 0; index < pixelCount; index++ ){
			rgba[ index * 4u + 3u ] = useAlpha ?
				rgba[ index * 4u + 3u ] : 0xffu;
		}
		return 1;
	}
	if( texels->format == 2u || texels->format == 10u ){
		if( texels->data_size < pixelCount * 2u ) return 0;
		auto const *source = static_cast<std::uint8_t const *>( texels->data );
		for( std::size_t index = 0; index < pixelCount; index++ ){
			std::uint16_t const value = static_cast<std::uint16_t>(
				source[ index * 2 ] | source[ index * 2 + 1 ] << 8 );
			Decode16( value, useAlpha, rgba + index * 4u );
		}
		return 1;
	}
	if( !IsIndexed8( texels->format ) && !IsIndexed4( texels->format ) ){
		return 0;
	}
	if( palette == nullptr || palette->data == nullptr ||
		( ( tex0 >> 55 ) & 1u ) != 0 ) return 0;
	std::uint32_t const csa = static_cast<std::uint32_t>(
		( tex0 >> 56 ) & 0x1fu );
	auto const *indices = static_cast<std::uint8_t const *>( texels->data );
	if( IsIndexed8( texels->format ) ){
		if( texels->data_size < pixelCount ) return 0;
		for( std::size_t index = 0; index < pixelCount; index++ ){
			if( !ReadPaletteColor( palette,
				csa * 256u + indices[ index ], useAlpha,
				rgba + index * 4u ) ) return 0;
		}
		return 1;
	}
	if( texels->data_size < ( pixelCount + 1u ) / 2u ){
		return 0;
	}
	std::uint32_t const paletteBase = ( csa & 15u ) * 16u;
	for( std::size_t index = 0; index < pixelCount; index++ ){
		unsigned int const packed = indices[ index / 2u ];
		unsigned int const paletteIndex = ( index & 1u ) == 0 ?
			( packed & 0x0fu ) : ( packed >> 4 );
		if( !ReadPaletteColor( palette, paletteBase + paletteIndex,
			useAlpha, rgba + index * 4u ) ) return 0;
	}
	return 1;
}
