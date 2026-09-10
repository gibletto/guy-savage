#include "native_model_registry.h"

#include <cstdint>
#include <cstring>
#include <deque>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace
{
	struct SourceKey
	{
		std::uintptr_t address;
		unsigned int size;

		bool operator==( SourceKey const &other ) const
		{
			return address == other.address && size == other.size;
		}
	};

	struct SourceKeyHash
	{
		std::size_t operator()( SourceKey const &key ) const
		{
			return static_cast<std::size_t>( key.address ) ^
				( static_cast<std::size_t>( key.size ) * 0x9e3779b1u );
		}
	};

	struct MeshRecord
	{
		unsigned int handle;
		unsigned int hash;
		std::vector<unsigned char> data;
	};

	std::mutex RegistryMutex;
	std::deque<MeshRecord> Meshes;
	std::unordered_map<SourceKey, std::size_t, SourceKeyHash> CurrentBySource;
	std::unordered_multimap<std::uint64_t, std::size_t> ByContent;
	unsigned int NextHandle = 1;

	unsigned int HashBytes( unsigned char const *data, unsigned int size )
	{
		unsigned int hash = 2166136261u;
		for( unsigned int index = 0; index < size; index++ ){
			hash ^= data[ index ];
			hash *= 16777619u;
		}
		return hash;
	}
}

extern "C" void GS_NativeModelMeshReset( void )
{
	std::lock_guard<std::mutex> lock( RegistryMutex );
	Meshes.clear();
	CurrentBySource.clear();
	ByContent.clear();
	NextHandle = 1;
}

extern "C" unsigned int GS_NativeModelMeshRegister( void const *source,
	unsigned int data_size )
{
	if( source == nullptr || data_size == 0 ) return 0;
	auto const *bytes = static_cast<unsigned char const *>( source );
	unsigned int const hash = HashBytes( bytes, data_size );
	SourceKey const key{ reinterpret_cast<std::uintptr_t>( source ), data_size };
	std::lock_guard<std::mutex> lock( RegistryMutex );
	auto const found = CurrentBySource.find( key );
	if( found != CurrentBySource.end() ){
		MeshRecord const &record = Meshes[ found->second ];
		if( record.hash == hash && record.data.size() == data_size &&
			std::memcmp( record.data.data(), source, data_size ) == 0 ){
			return record.handle;
		}
	}
	std::uint64_t const contentKey =
		( static_cast<std::uint64_t>( data_size ) << 32 ) | hash;
	auto const contentRange = ByContent.equal_range( contentKey );
	for( auto candidate = contentRange.first; candidate != contentRange.second;
		candidate++ ){
		MeshRecord const &record = Meshes[ candidate->second ];
		if( record.data.size() == data_size &&
			std::memcmp( record.data.data(), source, data_size ) == 0 ){
			CurrentBySource[ key ] = candidate->second;
			return record.handle;
		}
	}
	MeshRecord record;
	record.handle = NextHandle++;
	record.hash = hash;
	record.data.assign( bytes, bytes + data_size );
	Meshes.push_back( std::move( record ) );
	CurrentBySource[ key ] = Meshes.size() - 1;
	ByContent.emplace( contentKey, Meshes.size() - 1 );
	return Meshes.back().handle;
}

extern "C" int GS_NativeModelMeshGet( unsigned int handle,
	GS_NATIVE_MODEL_MESH_INFO *destination )
{
	if( handle == 0 || destination == nullptr ) return 0;
	std::lock_guard<std::mutex> lock( RegistryMutex );
	for( MeshRecord const &record : Meshes ){
		if( record.handle != handle ) continue;
		destination->handle = record.handle;
		destination->data_size = static_cast<unsigned int>( record.data.size() );
		destination->content_hash = record.hash;
		destination->data = record.data.data();
		return 1;
	}
	return 0;
}
