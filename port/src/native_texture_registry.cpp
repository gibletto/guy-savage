#include "native_texture_registry.h"

#include "native_cooked_texture.h"
#include "pc_libdg_texture.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <mutex>
#include <vector>

namespace
{
	struct TextureRecord
	{
		GS_NATIVE_TEXTURE_INFO info{};
		void *owner = nullptr;
		std::vector<std::uint8_t> bgra;
	};

	std::mutex RegistryMutex;
	std::filesystem::path CookedRoot;
	std::vector<TextureRecord> Textures;
	unsigned int NextHandle = 1;

	TextureRecord *FindHandle( unsigned int handle )
	{
		auto const found = std::find_if( Textures.begin(), Textures.end(),
			[handle]( TextureRecord const &record ){
				return record.info.handle == handle;
			} );
		return found == Textures.end() ? nullptr : &*found;
	}

	bool ContainsUv( GS_NATIVE_TEXTURE_INFO const &info, float u, float v )
	{
		if( info.texel_width == 0 || info.texel_height == 0 ) return false;
		float const epsilon = 1.0F / 16.0F;
		return u >= static_cast<float>( info.texel_offset_x ) - epsilon &&
			u <= static_cast<float>( info.texel_offset_x ) +
				info.texel_width + epsilon &&
			v >= static_cast<float>( info.texel_offset_y ) - epsilon &&
			v <= static_cast<float>( info.texel_offset_y ) +
				info.texel_height + epsilon;
	}

	void SetTexelMetrics( GS_NATIVE_TEXTURE_INFO &info )
	{
		unsigned int const fullWidth = 1U << static_cast<unsigned int>(
			( info.tex0 >> 26 ) & 0x0fU );
		unsigned int const fullHeight = 1U << static_cast<unsigned int>(
			( info.tex0 >> 30 ) & 0x0fU );
		int const fixedU = static_cast<int>( static_cast<float>( fullWidth ) *
			info.u_offset * 16.0F + 0.5F );
		int const fixedV = static_cast<int>( static_cast<float>( fullHeight ) *
			info.v_offset * 16.0F + 0.5F );
		info.texel_width = static_cast<unsigned int>( static_cast<int>(
			static_cast<float>( fullWidth ) * info.u_scale + 0.5F ) );
		info.texel_height = static_cast<unsigned int>( static_cast<int>(
			static_cast<float>( fullHeight ) * info.v_scale + 0.5F ) );
		if( ( fixedU & 0x0f ) != 0 || ( fixedV & 0x0f ) != 0 ){
			info.texel_width++;
			info.texel_height++;
		}
		info.texel_offset_x = fixedU >> 4;
		info.texel_offset_y = fixedV >> 4;
	}
}

extern "C" void GS_NativeTextureSetCookedRoot( wchar_t const *root )
{
	std::lock_guard<std::mutex> lock( RegistryMutex );
	CookedRoot = root != nullptr ? std::filesystem::path( root ) :
		std::filesystem::path();
}

extern "C" void GS_NativeTextureReset( void )
{
	std::lock_guard<std::mutex> lock( RegistryMutex );
	Textures.clear();
}

extern "C" unsigned int GS_NativeTextureRegisterPixels( unsigned int width,
	unsigned int height, void const *bgra, size_t size )
{
	if( !bgra || !width || !height || width > 4096 || height > 4096 ||
		size != static_cast<size_t>( width ) * height * 4 ) return 0;
	TextureRecord record;
	record.info.width = record.info.texel_width = width;
	record.info.height = record.info.texel_height = height;
	record.info.u_scale = record.info.v_scale = 1.0F;
	record.info.generation = 1;
	unsigned int w = 0, h = 0;
	while( ( 1u << w ) < width ) ++w;
	while( ( 1u << h ) < height ) ++h;
	record.info.tex0 = ( static_cast<unsigned long long>( w ) << 26 ) |
		( static_cast<unsigned long long>( h ) << 30 );
	auto const *bytes = static_cast<unsigned char const *>( bgra );
	record.bgra.assign( bytes, bytes + size );
	std::lock_guard<std::mutex> lock( RegistryMutex );
	record.info.handle = NextHandle++;
	Textures.push_back( std::move( record ) );
	return Textures.back().info.handle;
}

extern "C" int GS_NativeTextureRegisterTri( void *texture_list )
{
	auto *list = static_cast<DG_TEXTURE_LIST *>( texture_list );
	if( list == nullptr || list->header == nullptr || list->textures == nullptr )
		return 0;

	std::lock_guard<std::mutex> lock( RegistryMutex );
	if( CookedRoot.empty() ) return 0;
	std::vector<TextureRecord> pending;
	pending.reserve( list->header->n_textures );
	for( unsigned int index = 0; index < list->header->n_textures; index++ ){
		DG_TEX &texture = list->textures[ index ];
		std::uint32_t const triId = texture.tri_id & 0x00ffffffU;
		gs::native::CookedTextureImage image;
		if( !gs::native::LoadCookedTexture(
			gs::native::CookedTexturePath( CookedRoot, triId,
				texture.tex_id ), image ) ) return 0;
		TextureRecord record;
		record.info.handle = NextHandle++;
		record.info.tri_id = texture.tri_id;
		record.info.texture_id = texture.tex_id;
		record.info.width = image.width;
		record.info.height = image.height;
		record.info.generation = 1;
		record.info.tex0 = texture.tex_trans.tex0.data;
		record.info.u_offset = texture.u_offset;
		record.info.v_offset = texture.v_offset;
		record.info.u_scale = texture.u_scale;
		record.info.v_scale = texture.v_scale;
		SetTexelMetrics( record.info );
		if( record.info.texel_width == 0 || record.info.texel_height == 0 ){
			return 0;
		}
		record.bgra = std::move( image.bgra );
		record.owner = list;
		pending.push_back( std::move( record ) );
	}

	for( std::size_t index = 0; index < pending.size(); index++ ){
		list->textures[ index ].texture_handle = pending[ index ].info.handle;
	}
	Textures.insert( Textures.end(),
		std::make_move_iterator( pending.begin() ),
		std::make_move_iterator( pending.end() ) );
	return 1;
}

extern "C" void GS_NativeTextureUnregisterTri( void *texture_list )
{
	if( texture_list == nullptr ) return;
	std::lock_guard<std::mutex> lock( RegistryMutex );
	Textures.erase( std::remove_if( Textures.begin(), Textures.end(),
		[texture_list]( TextureRecord const &record ){
			return record.owner == texture_list;
		} ), Textures.end() );
}

extern "C" int GS_NativeTextureCopyInfo( unsigned int handle,
	GS_NATIVE_TEXTURE_INFO *destination )
{
	if( destination == nullptr ) return 0;
	std::lock_guard<std::mutex> lock( RegistryMutex );
	TextureRecord const *record = FindHandle( handle );
	if( record == nullptr ) return 0;
	*destination = record->info;
	return 1;
}

extern "C" int GS_NativeTextureCopyPixels( unsigned int handle,
	void *destination, size_t capacity )
{
	if( destination == nullptr ) return 0;
	std::lock_guard<std::mutex> lock( RegistryMutex );
	TextureRecord const *record = FindHandle( handle );
	if( record == nullptr || capacity < record->bgra.size() ) return 0;
	std::memcpy( destination, record->bgra.data(), record->bgra.size() );
	return 1;
}

extern "C" int GS_NativeTextureUpdatePixels( unsigned int handle,
	void const *source, size_t size )
{
	if( source == nullptr ) return 0;
	std::lock_guard<std::mutex> lock( RegistryMutex );
	TextureRecord *record = FindHandle( handle );
	if( record == nullptr || size != record->bgra.size() ) return 0;
	std::memcpy( record->bgra.data(), source, size );
	record->info.generation++;
	if( record->info.generation == 0 ) record->info.generation = 1;
	return 1;
}

extern "C" unsigned int GS_NativeTextureFindByTex0Uv(
	unsigned long long tex0, float u, float v )
{
	std::lock_guard<std::mutex> lock( RegistryMutex );
	TextureRecord const *match = nullptr;
	for( TextureRecord const &record : Textures ){
		if( record.info.tex0 != tex0 ) continue;
		if( !ContainsUv( record.info, u, v ) ) continue;
		if( match != nullptr ) return 0;
		match = &record;
	}
	return match != nullptr ? match->info.handle : 0;
}

extern "C" unsigned int GS_NativeTextureFindByGsRegion(
	unsigned int base_64, unsigned int format, int x, int y,
	unsigned int width, unsigned int height )
{
	std::lock_guard<std::mutex> lock( RegistryMutex );
	TextureRecord const *match = nullptr;
	for( TextureRecord const &record : Textures ){
		if( ( record.info.tex0 & 0x3fffu ) != base_64 ||
			( ( record.info.tex0 >> 20 ) & 0x3fu ) != format ||
			record.info.texel_offset_x != x || record.info.texel_offset_y != y ||
			record.info.texel_width != width ||
			record.info.texel_height != height ) continue;
		if( match != nullptr ) return 0;
		match = &record;
	}
	return match != nullptr ? match->info.handle : 0;
}
