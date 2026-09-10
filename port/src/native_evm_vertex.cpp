#include "native_evm_vertex.h"

#include <algorithm>
#include <cstring>
#include <limits>

namespace
{
	constexpr std::uint32_t MagicMdc = 0x2043444du;
	constexpr std::uint32_t MagicMdcl = 0x6c43444du;
	constexpr std::uint32_t MagicMdcz = 0x7a43444du;
	constexpr std::uint32_t MagicMdcZ = 0x5a43444du;
	constexpr unsigned char NoMatrix = 0xffu;

	std::int16_t ReadShort( unsigned char const *source )
	{
		std::int16_t value;
		std::memcpy( &value, source, sizeof( value ) );
		return value;
	}
}

bool GS_NativeDecodeEvmOrdinaryVertex( void const *stream_data,
	std::size_t stream_size, std::uint32_t vertex_index,
	std::uint32_t vertex_count, std::uint32_t stream_width,
	std::uint32_t model_magic, bool blend_enabled,
	std::uint32_t palette_count, unsigned char const palette[ 8 ],
	GS_NATIVE_EVM_VERTEX *output )
{

	if( stream_data == nullptr || output == nullptr || palette == nullptr ||
		vertex_count < 3u || vertex_index >= vertex_count || stream_width != 3u ||
		palette_count == 0u || palette_count > 8u ) return false;
	if( model_magic != MagicMdc && model_magic != MagicMdcl &&
		model_magic != MagicMdcz && model_magic != MagicMdcZ ) return false;

	std::size_t const stride = static_cast<std::size_t>( stream_width ) * 8u;
	if( vertex_count > std::numeric_limits<std::size_t>::max() / stride ){
		return false;
	}
	std::size_t const required = static_cast<std::size_t>( vertex_count ) * stride;
	if( stream_size < required ) return false;
	auto const *input = static_cast<unsigned char const *>( stream_data ) +
		static_cast<std::size_t>( vertex_index ) * stride;

	float const position_scale = model_magic == MagicMdcl ? 1.0F : 1.0F / 16.0F;
	output->position[ 0 ] = static_cast<float>( ReadShort( input + 0 ) ) *
		position_scale;
	output->position[ 1 ] = static_cast<float>( ReadShort( input + 2 ) ) *
		position_scale;
	output->position[ 2 ] = static_cast<float>( ReadShort( input + 4 ) ) *
		position_scale;
	output->control = static_cast<std::uint16_t>( ReadShort( input + 6 ) );
	output->normal[ 0 ] = static_cast<float>( ReadShort( input + 8 ) ) / 4096.0F;
	output->normal[ 1 ] = static_cast<float>( ReadShort( input + 10 ) ) / 4096.0F;
	output->normal[ 2 ] = static_cast<float>( ReadShort( input + 12 ) ) / 4096.0F;
	output->uv[ 0 ] = static_cast<float>( ReadShort( input + 16 ) ) / 4096.0F;
	output->uv[ 1 ] = static_cast<float>( ReadShort( input + 18 ) ) / 4096.0F;
	output->uv1[ 0 ] = 0.0F;
	output->uv1[ 1 ] = 0.0F;

	unsigned int const first_matrix = palette[ 0 ];
	if( first_matrix == NoMatrix ) return false;
	output->matrix_index[ 0 ] = first_matrix;
	output->matrix_index[ 1 ] = first_matrix;
	output->matrix_index[ 2 ] = first_matrix;
	output->matrix_index[ 3 ] = first_matrix;
	output->weight[ 0 ] = 1.0F;
	output->weight[ 1 ] = 0.0F;
	output->weight[ 2 ] = 0.0F;
	output->weight[ 3 ] = 0.0F;
	if( blend_enabled ){
		unsigned int const local_matrix =
			static_cast<std::uint16_t>( ReadShort( input + 22 ) ) >> 2;
		if( local_matrix >= palette_count || palette[ local_matrix ] == NoMatrix ){
			return false;
		}
		output->matrix_index[ 1 ] = palette[ local_matrix ];
		output->weight[ 0 ] = std::clamp(
			static_cast<float>( ReadShort( input + 14 ) ) / 4096.0F,
			0.0F, 1.0F );
		output->weight[ 1 ] = 1.0F - output->weight[ 0 ];
	}
	return true;
}

bool GS_NativeDecodeEvmBlendedVertex( void const *stream_data,
	std::size_t stream_size, std::uint32_t vertex_index,
	std::uint32_t vertex_count, std::uint32_t stream_width,
	std::uint32_t model_magic, std::uint32_t influence_count,
	unsigned char const record_palette[ 8 ], GS_NATIVE_EVM_VERTEX *output )
{

	if( stream_data == nullptr || output == nullptr || record_palette == nullptr ||
		vertex_count < 3u || vertex_index >= vertex_count || stream_width != 6u ||
		influence_count == 0u || influence_count > 4u ) return false;
	if( model_magic != MagicMdc && model_magic != MagicMdcl &&
		model_magic != MagicMdcz && model_magic != MagicMdcZ ) return false;

	std::size_t const stride = static_cast<std::size_t>( stream_width ) * 8u;
	if( vertex_count > std::numeric_limits<std::size_t>::max() / stride ||
		stream_size < static_cast<std::size_t>( vertex_count ) * stride ){
		return false;
	}
	auto const *input = static_cast<unsigned char const *>( stream_data ) +
		static_cast<std::size_t>( vertex_index ) * stride;
	float const position_scale = model_magic == MagicMdcl ? 1.0F : 1.0F / 16.0F;
	output->position[ 0 ] = static_cast<float>( ReadShort( input + 0 ) ) *
		position_scale;
	output->position[ 1 ] = static_cast<float>( ReadShort( input + 2 ) ) *
		position_scale;
	output->position[ 2 ] = static_cast<float>( ReadShort( input + 4 ) ) *
		position_scale;
	output->control = static_cast<std::uint16_t>( ReadShort( input + 6 ) );
	output->normal[ 0 ] = static_cast<float>( ReadShort( input + 8 ) ) / 4096.0F;
	output->normal[ 1 ] = static_cast<float>( ReadShort( input + 10 ) ) / 4096.0F;
	output->normal[ 2 ] = static_cast<float>( ReadShort( input + 12 ) ) / 4096.0F;
	output->uv[ 0 ] = static_cast<float>( ReadShort( input + 16 ) ) / 4096.0F;
	output->uv[ 1 ] = static_cast<float>( ReadShort( input + 18 ) ) / 4096.0F;
	output->uv1[ 0 ] = static_cast<float>( ReadShort( input + 24 ) ) / 4096.0F;
	output->uv1[ 1 ] = static_cast<float>( ReadShort( input + 26 ) ) / 4096.0F;

	static unsigned int const index_offset[ 4 ] = { 14u, 22u, 30u, 38u };
	for( unsigned int influence = 0; influence < 4u; influence++ ){
		output->weight[ influence ] = influence < influence_count ?
			static_cast<float>( ReadShort( input + 40u + influence * 2u ) ) /
				4096.0F : 0.0F;
		unsigned int const local_index =
			static_cast<std::uint16_t>( ReadShort( input + index_offset[ influence ] ) ) >> 2;
		if( influence < influence_count &&
			( local_index >= 8u || record_palette[ local_index ] == NoMatrix ) ){
			return false;
		}
		output->matrix_index[ influence ] = local_index < 8u &&
			record_palette[ local_index ] != NoMatrix ?
			record_palette[ local_index ] : 0u;
	}
	return true;
}

bool GS_NativeDecodeEvmColor( void const *stream_data,
	std::size_t stream_size, std::uint32_t vertex_index,
	std::uint32_t vertex_count, float output[ 4 ] )
{
	if( stream_data == nullptr || output == nullptr || vertex_count < 3u ||
		vertex_index >= vertex_count ||
		vertex_count > std::numeric_limits<std::size_t>::max() / 4u ||
		stream_size < static_cast<std::size_t>( vertex_count ) * 4u ) return false;
	auto const *color = static_cast<unsigned char const *>( stream_data ) +
		static_cast<std::size_t>( vertex_index ) * 4u;

	for( unsigned int lane = 0; lane < 3u; lane++ ){
		output[ lane ] = static_cast<float>( color[ lane ] ) / 128.0F;
	}
	output[ 3 ] = static_cast<float>( color[ 3 ] ) / 255.0F;
	return true;
}

bool GS_NativeOverlayEvmStreamC( void const *stream_a,
	std::size_t stream_a_size, void const *stream_c,
	std::size_t stream_c_size, std::uint32_t vertex_count,
	std::uint32_t record_stream_width, std::uint32_t unit_stream_width,
	std::uint32_t stream_dest, std::vector<std::uint8_t> *output )
{

	if( stream_a == nullptr || stream_c == nullptr || output == nullptr ||
		vertex_count < 3u || ( record_stream_width != 3u &&
		record_stream_width != 6u ) || unit_stream_width != 1u ||
		stream_dest != 0u ) return false;
	std::size_t const record_bytes = static_cast<std::size_t>( record_stream_width ) * 8u;
	if( vertex_count > std::numeric_limits<std::size_t>::max() / record_bytes ){
		return false;
	}
	std::size_t const source_bytes = static_cast<std::size_t>( vertex_count ) * record_bytes;

	std::size_t const vector_count = static_cast<std::size_t>( vertex_count );
	if( vector_count > ( std::numeric_limits<std::size_t>::max() - 1u ) / 8u ){
		return false;
	}
	std::size_t const stream_c_bytes = ( ( vector_count + 1u ) / 2u ) * 16u;
	if( stream_a_size < source_bytes || stream_c_size < stream_c_bytes ) return false;

	auto const *source_a = static_cast<unsigned char const *>( stream_a );
	auto const *source_c = static_cast<unsigned char const *>( stream_c );
	output->assign( source_a, source_a + source_bytes );
	for( std::uint32_t vertex = 0u; vertex < vertex_count; vertex++ ){
		unsigned char *destination = output->data() +
			static_cast<std::size_t>( vertex ) * record_bytes;

		std::memcpy( destination, source_c + static_cast<std::size_t>( vertex ) * 8u,
			8u );
	}
	return true;
}

void GS_NativeBuildEvmTriangleList( std::uint16_t const *control,
	std::uint32_t vertex_count, bool cull_enabled,
	std::vector<std::uint32_t> *triangles )
{
	if( triangles == nullptr ) return;
	triangles->clear();
	if( control == nullptr || vertex_count < 3u ) return;

	std::vector<std::uint32_t> strip;
	strip.reserve( static_cast<std::size_t>( vertex_count ) * 2u );
	strip.push_back( 0u );
	strip.push_back( 1u );
	unsigned int cullFlag = 0u;
	for( std::uint32_t index = 2u; index < vertex_count; index++ ){
		unsigned int const controlValue = control[ index ];
		if( ( controlValue & 0x8000u ) != 0u ){
			strip.push_back( index - 1u );
			if( cull_enabled ) cullFlag = 0x20u - cullFlag;
		}else if( cull_enabled && ( controlValue & 0xffu ) == cullFlag ){
			strip.back() = index - 2u;
			strip.push_back( index - 1u );
			cullFlag = 0x20u - cullFlag;
		}
		strip.push_back( index );
		if( cull_enabled ) cullFlag = 0x20u - cullFlag;
	}
	triangles->reserve( strip.size() * 3u );
	for( std::size_t index = 2u; index < strip.size(); index++ ){
		std::uint32_t first = strip[ index - 2u ];
		std::uint32_t second = strip[ index - 1u ];
		std::uint32_t const third = strip[ index ];
		if( first == second || first == third || second == third ) continue;
		if( ( index & 1u ) != 0u ) std::swap( first, second );
		triangles->push_back( first );
		triangles->push_back( second );
		triangles->push_back( third );
	}
}

void GS_NativeBuildMdbTriangleList( std::uint16_t const *control,
	std::uint32_t vertex_count, bool cull_enabled,
	std::vector<std::uint32_t> *triangles )
{
	if( triangles == nullptr ) return;
	triangles->clear();
	if( control == nullptr || vertex_count < 3u ) return;

	std::vector<std::uint32_t> strip;
	strip.reserve( static_cast<std::size_t>( vertex_count ) * 2u );
	strip.push_back( 0u );
	strip.push_back( 1u );
	unsigned int cullFlag = 0u;
	for( std::uint32_t index = 2u; index < vertex_count; index++ ){
		unsigned int const value = control[ index ];
		if( ( value & 0x8000u ) != 0u ){
			strip.push_back( index - 1u );
			if( cull_enabled ) cullFlag = 0x20u - cullFlag;
		}else if( cull_enabled && ( value & 0xffu ) == cullFlag ){
			strip.back() = index - 2u;
			strip.push_back( index - 1u );
			cullFlag = 0x20u - cullFlag;
		}
		strip.push_back( index );
		if( cull_enabled ) cullFlag = 0x20u - cullFlag;
	}
	triangles->reserve( strip.size() * 3u );
	for( std::size_t index = 2u; index < strip.size(); index++ ){
		std::uint32_t first = strip[ index - 2u ];
		std::uint32_t second = strip[ index - 1u ];
		std::uint32_t const third = strip[ index ];
		if( first == second || first == third || second == third ) continue;
		if( ( index & 1u ) != 0u ) std::swap( first, second );
		triangles->push_back( first );
		triangles->push_back( second );
		triangles->push_back( third );
	}
}
