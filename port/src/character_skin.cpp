#include "character_skin.hpp"
#include "character_skin.h"
#include "native_texture_registry.h"
#include <atomic>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace
{
	std::atomic<bool> Active{ false };

	/* Both 24-bit weapon ids in one word: the game thread writes the pair on a
	   stage load while the render thread reads it per model. */
	std::atomic<unsigned long long> Weapons{ 0 };

	constexpr unsigned int SkinResourceIdMask = 0x00ffffffu;
	constexpr unsigned int SkinFileMagic = 0x314e4b53u;	/* "SKN1" */

	/* An ALPHA register is ( A - B ) * C + D over the two-bit selectors below,
	   plus a FIX byte only read when C selects 2.  Every skin texture blends
	   as ( Cs - Cd ) * As + Cd, which is ordinary source-alpha blending. */
	constexpr unsigned long long GsAlphaSourceColor = 0ull;
	constexpr unsigned long long GsAlphaDestinationColor = 1ull;
	constexpr unsigned long long GsAlphaSourceAlpha = 0ull;
	constexpr unsigned long long SkinSourceAlphaBlend =
		GsAlphaSourceColor | ( GsAlphaDestinationColor << 2u ) |
		( GsAlphaSourceAlpha << 4u ) | ( GsAlphaDestinationColor << 6u ) |
		( 0x80ull << 32u );

	class Reader
	{
		std::ifstream stream;

	public:
		explicit Reader( std::filesystem::path const &path ) :
			stream( path, std::ios::binary ) {}

		void Read( void *destination, size_t size )
		{
			if( !stream.read( static_cast<char *>( destination ),
				static_cast<std::streamsize>( size ) ) ){
				throw std::runtime_error( "Truncated character skin" );
			}
		}

		unsigned int Count( unsigned int limit )
		{
			unsigned int count;
			Read( &count, sizeof( count ) );
			if( count > limit ){
				throw std::runtime_error( "Character skin limit exceeded" );
			}
			return count;
		}

		bool End() { return stream.peek() == std::char_traits<char>::eof(); }
	};
}

extern "C" int GS_CharacterSkinActive( void )
{
	return Active.load();
}

extern "C" void GS_CharacterSkinSetWeapons( unsigned int first,
	unsigned int second )
{
	Weapons = static_cast<unsigned long long>( first & SkinResourceIdMask ) |
		( static_cast<unsigned long long>( second & SkinResourceIdMask ) << 32u );
}

extern "C" unsigned long long GS_CharacterSkinWeaponPair( void )
{
	return Weapons.load();
}

extern "C" int GS_CharacterSkinReplacesWeapon( unsigned int resource )
{
	unsigned long long const pair = Weapons.load();
	resource &= SkinResourceIdMask;
	return Active && resource &&
		( resource == static_cast<unsigned int>( pair & SkinResourceIdMask ) ||
			resource == static_cast<unsigned int>( ( pair >> 32u ) &
				SkinResourceIdMask ) );
}

bool gs::CharacterSkin::Load( std::filesystem::path const &path )
{
	Active = false;
	parts.clear();
	textures.clear();
	struct Cleanup
	{
		CharacterSkin &skin;
		~Cleanup() { if( !Active ) skin.parts.clear(); }
	} cleanup{ *this };
	try{
		if( std::filesystem::file_size( path ) > 64u * 1024u * 1024u ) return false;
		Reader input( path );
		if( input.Count( 0xffffffffu ) != SkinFileMagic ) return false;
		unsigned int textureCount = input.Count( 256 ), partCount = input.Count( 16 );
		if( !textureCount || !partCount ) return false;
		size_t pixelBytes = 0;
		for( unsigned int i = 0; i < textureCount; ++i ){
			SkinTexture texture;
			texture.width = input.Count( 2048 );
			texture.height = input.Count( 2048 );
			if( !texture.width || !texture.height ) return false;
			pixelBytes += static_cast<size_t>( texture.width ) * texture.height * 4;
			if( pixelBytes > 32u * 1024u * 1024u ) return false;
			texture.pixels.resize(
				static_cast<size_t>( texture.width ) * texture.height * 4 );
			input.Read( texture.pixels.data(), texture.pixels.size() );
			textures.push_back( std::move( texture ) );
		}
		size_t totalVertices = 0;
		for( unsigned int i = 0; i < partCount; ++i ){
			SkinPart part;
			part.joints.resize( input.Count( 128 ) );
			unsigned int meshCount = input.Count( 1024 );
			if( part.joints.empty() || !meshCount ) return false;
			for( auto &joint : part.joints ){
				joint.target = input.Count( PlayerJointCount - 1u );
				input.Read( &joint.correction, sizeof( joint.correction ) );
				for( auto const &row : joint.correction.m ){
					for( float value : row ){
						if( !std::isfinite( value ) ) return false;
					}
				}
			}
			for( unsigned int m = 0; m < meshCount; ++m ){
				SkinMesh mesh;
				mesh.texture = input.Count( textureCount - 1 );
				unsigned int count = input.Count( 30000 );
				if( !count || count % 3 ||
					( totalVertices += count ) > 200000 ) return false;
				mesh.mesh.vertices.resize( count );
				for( unsigned int v = 0; v < count; ++v ){
					auto &vertex = mesh.mesh.vertices[ v ];
					float values[ 8 ];
					input.Read( values, sizeof( values ) );
					for( float value : values ){
						if( !std::isfinite( value ) ) return false;
					}
					vertex.x = values[ 0 ];
					vertex.y = values[ 1 ];
					vertex.z = values[ 2 ];
					vertex.nx = values[ 3 ];
					vertex.ny = values[ 4 ];
					vertex.nz = values[ 5 ];
					vertex.u = values[ 6 ];
					vertex.v = values[ 7 ];
					vertex.color = 0xffffffffu;
					float sum = 0;
					for( auto &joint : vertex.joints ){
						joint = input.Count( static_cast<unsigned int>(
							part.joints.size() - 1 ) );
					}
					input.Read( vertex.weights, sizeof( vertex.weights ) );
					for( float weight : vertex.weights ){
						if( !std::isfinite( weight ) || weight < 0 ||
							weight > 1 ) return false;
						sum += weight;
					}
					if( std::abs( sum - 1.0F ) > 0.001F ) return false;
					mesh.mesh.indices.push_back( v );
				}
				part.meshes.push_back( std::move( mesh ) );
			}
			parts.push_back( std::move( part ) );
		}
		if( !input.End() ) return false;
		Active = true;
		return true;
	}catch( std::exception const & ){
		parts.clear();
		textures.clear();
		return false;
	}
}

bool gs::CharacterSkin::Texture( unsigned int index,
	GS_NATIVE_MDB_TEXTURE &texture )
{
	if( index >= textures.size() ) return false;
	auto &source = textures[ index ];
	GS_NATIVE_TEXTURE_INFO info{};
	if( !GS_NativeTextureCopyInfo( source.handle, &info ) ){
		source.handle = GS_NativeTextureRegisterPixels( source.width,
			source.height, source.pixels.data(), source.pixels.size() );
		if( !GS_NativeTextureCopyInfo( source.handle, &info ) ) return false;
	}
	texture = {};
	texture.texture_handle = source.handle;
	texture.state.image.value = info.tex0;
	texture.state.blend.value = SkinSourceAlphaBlend;
	texture.u_scale = static_cast<float>( source.width ) /
		( 1u << ( ( info.tex0 >> 26 ) & 15 ) );
	texture.v_scale = static_cast<float>( source.height ) /
		( 1u << ( ( info.tex0 >> 30 ) & 15 ) );
	return true;
}
