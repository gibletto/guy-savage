/* The decoded cooked-mesh cache the EVM and MDB paths share, keyed on model
   handle, unit and packet and retired by model generation. */

#include "pc_renderer_internal.hpp"

namespace gs::render
{
	gs::ModelMesh const *Renderer::FindDecodedMesh( unsigned int modelHandle,
		unsigned int unitIndex, unsigned int packetIndex )
	{
		unsigned long long const key =
			( static_cast<unsigned long long>( modelHandle ) << 32u ) |
			( static_cast<unsigned long long>( unitIndex & 0xffffu ) << 16u ) |
			static_cast<unsigned long long>( packetIndex & 0xffffu );
		auto const cached = meshes.decodedMeshCache.find( key );
		if( cached != meshes.decodedMeshCache.end() ) return &cached->second;
		gs::ModelMesh mesh;
		if( !gs::CopyDecodedMesh( modelHandle, unitIndex, packetIndex,
			mesh ) ) return nullptr;
		auto const inserted = meshes.decodedMeshCache.emplace( key, std::move( mesh ) );
		return &inserted.first->second;
	}

	unsigned long long Renderer::HashEvmBytes( void const *data,
		std::size_t size )
	{
		auto const *bytes = static_cast<unsigned char const *>( data );
		unsigned long long hash = 1469598103934665603ull;
		for( std::size_t index = 0; index < size; index++ ){
			hash ^= bytes[ index ];
			hash *= 1099511628211ull;
		}
		return hash;
	}
}
