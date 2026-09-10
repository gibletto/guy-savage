#include "native_cooked_texture.h"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>

namespace gs::native
{
	bool DecodeCookedTexture( std::span<std::uint8_t const> bytes,
		CookedTextureImage &image )
	{
		image = {};
		if( bytes.size() < 18 || bytes[ 1 ] != 0 || bytes[ 2 ] != 2 ||
			bytes[ 16 ] != 32 || ( bytes[ 17 ] & 0xc0u ) != 0 ) return false;
		std::uint32_t const width = static_cast<std::uint32_t>( bytes[ 12 ] ) |
			( static_cast<std::uint32_t>( bytes[ 13 ] ) << 8 );
		std::uint32_t const height = static_cast<std::uint32_t>( bytes[ 14 ] ) |
			( static_cast<std::uint32_t>( bytes[ 15 ] ) << 8 );
		if( width == 0 || height == 0 || width >
			std::numeric_limits<std::size_t>::max() / height / 4u ) return false;
		std::size_t const pixelBytes =
			static_cast<std::size_t>( width ) * height * 4u;
		std::size_t const dataOffset = 18u + bytes[ 0 ];
		if( dataOffset > bytes.size() || pixelBytes > bytes.size() - dataOffset )
			return false;

		image.width = width;
		image.height = height;
		image.bgra.resize( pixelBytes );
		bool const originTop = ( bytes[ 17 ] & 0x20u ) != 0;
		bool const originRight = ( bytes[ 17 ] & 0x10u ) != 0;
		for( std::uint32_t outputY = 0; outputY < height; outputY++ ){
			std::uint32_t const sourceY = originTop ? outputY :
				height - 1u - outputY;
			for( std::uint32_t outputX = 0; outputX < width; outputX++ ){
				std::uint32_t const sourceX = originRight ?
					width - 1u - outputX : outputX;
				std::size_t const source = dataOffset +
					( static_cast<std::size_t>( sourceY ) * width + sourceX ) * 4u;
				std::size_t const destination =
					( static_cast<std::size_t>( outputY ) * width + outputX ) * 4u;
				std::copy_n( bytes.data() + source, 4,
					image.bgra.data() + destination );
			}
		}
		return true;
	}

	bool LoadCookedTexture( std::filesystem::path const &path,
		CookedTextureImage &image )
	{
		std::ifstream input( path, std::ios::binary | std::ios::ate );
		if( !input ) return false;
		auto const length = input.tellg();
		if( length < 0 || static_cast<unsigned long long>( length ) >
			std::numeric_limits<std::size_t>::max() ) return false;
		std::vector<std::uint8_t> bytes( static_cast<std::size_t>( length ) );
		input.seekg( 0, std::ios::beg );
		if( !bytes.empty() && !input.read( reinterpret_cast<char *>( bytes.data() ),
			static_cast<std::streamsize>( bytes.size() ) ) ) return false;
		return DecodeCookedTexture( bytes, image );
	}

	std::filesystem::path CookedTexturePath(
		std::filesystem::path const &root, std::uint32_t triId,
		std::uint32_t textureId )
	{
		auto hexId = []( std::uint32_t value ){
			std::ostringstream text;
			text << std::hex << std::nouppercase << std::setfill( '0' ) <<
				std::setw( 8 ) << value;
			return text.str();
		};
		return root / hexId( triId ) / ( hexId( textureId ) + ".tga" );
	}
}
