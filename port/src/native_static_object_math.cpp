#include "native_static_object_math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>

namespace
{
	struct Vec4 {
		float x;
		float y;
		float z;
		float w;
	};

	using Matrix = std::array<Vec4, 4>;

	struct SourceVertex {
		Vec4 stq;
		Vec4 normal_control;
		Vec4 position;
	};

	static_assert( sizeof( SourceVertex ) == GS_NATIVE_STATIC_OBJECT_AN_VERTEX_BYTES );

	Vec4 Add( Vec4 const &left, Vec4 const &right )
	{
		return { left.x + right.x, left.y + right.y, left.z + right.z,
			left.w + right.w };
	}

	Vec4 Multiply( Vec4 const &left, float right )
	{
		return { left.x * right, left.y * right, left.z * right,
			left.w * right };
	}

	Vec4 VuMultiply( Matrix const &matrix, Vec4 const &value )
	{
		return Add( Add( Multiply( matrix[ 0 ], value.x ),
			Multiply( matrix[ 1 ], value.y ) ), Add(
			Multiply( matrix[ 2 ], value.z ), Multiply( matrix[ 3 ], value.w ) ) );
	}

	Vec4 VuMultiplyXyz( Matrix const &matrix, Vec4 const &value )
	{
		return Add( Add( Multiply( matrix[ 0 ], value.x ),
			Multiply( matrix[ 1 ], value.y ) ), Multiply( matrix[ 2 ], value.z ) );
	}

	Matrix ReadMatrix( float const *source )
	{
		Matrix result{};
		std::memcpy( result.data(), source, sizeof( result ) );
		return result;
	}

	std::int32_t VuFtoi( float value, unsigned int fraction_bits )
	{
		float const scaled = std::trunc( std::ldexp( value,
			static_cast<int>( fraction_bits ) ) );
		if( std::isnan( scaled ) ) return 0;
		if( scaled >= static_cast<float>( std::numeric_limits<std::int32_t>::max() ) ){
			return std::numeric_limits<std::int32_t>::max();
		}
		if( scaled <= static_cast<float>( std::numeric_limits<std::int32_t>::min() ) ){
			return std::numeric_limits<std::int32_t>::min();
		}
		return static_cast<std::int32_t>( scaled );
	}

	std::uint32_t PackRgba( Vec4 const &color )
	{
		std::uint32_t result = 0u;
		float const lanes[ 4 ] = { color.x, color.y, color.z, color.w };
		for( unsigned int lane = 0u; lane < 4u; lane++ ){
			result |= ( static_cast<std::uint32_t>( VuFtoi( lanes[ lane ], 0u ) ) &
				0xffu ) << ( lane * 8u );
		}
		return result;
	}

	std::uint64_t PackPosition( Vec4 const &screen )
	{
		std::uint32_t const x = static_cast<std::uint32_t>( VuFtoi( screen.x, 4u ) );
		std::uint32_t const y = static_cast<std::uint32_t>( VuFtoi( screen.y, 4u ) );
		std::uint32_t const z = static_cast<std::uint32_t>( VuFtoi( screen.z, 4u ) );
		return static_cast<std::uint64_t>( x & 0xffffu ) |
			( static_cast<std::uint64_t>( y & 0xffffu ) << 16u ) |
			( static_cast<std::uint64_t>( z & 0xffffffu ) << 32u );
	}

	Matrix Perspective( GS_NATIVE_OBJ_INIT_PACKET const &state )
	{
		return ReadMatrix( &state.perspective[ 0 ][ 0 ] );
	}

	Matrix PacketMatrix( unsigned int const *packet, unsigned int first_qword )
	{
		Matrix result{};
		std::memcpy( result.data(), packet + first_qword * 4u, sizeof( result ) );
		return result;
	}

	unsigned int ClipFlags( Vec4 const &clip )
	{

		unsigned int result = 0u;
		if( clip.x < -4.0F * clip.w ) result |= 1u << 0u;
		if( clip.x > 4.0F * clip.w ) result |= 1u << 1u;
		if( clip.y < -4.0F * clip.w ) result |= 1u << 2u;
		if( clip.y > 4.0F * clip.w ) result |= 1u << 3u;
		if( clip.z < -clip.w ) result |= 1u << 4u;
		if( clip.z > clip.w ) result |= 1u << 5u;
		return result;
	}
}

bool GS_NativeStaticObjectVuExecute(
	GS_NATIVE_STATIC_OBJECT_AN_VERTEX_BLOCK_VIEW const &view,
	GS_NATIVE_OBJ_INIT_PACKET const &state,
	std::vector<GS_NATIVE_STATIC_OBJECT_VU_VERTEX> *vertices,
	unsigned int max_output_vertices )
{
	if( vertices == nullptr || view.vertices == nullptr || view.matrices == nullptr ||
		view.vu_packet == nullptr || view.vertex_count == 0u ||
		view.matrix_count == 0u || view.vertex_count >
		GS_NATIVE_STATIC_OBJECT_AN_MAX_VERTICES ) return false;
	std::size_t const output_count = static_cast<std::size_t>( view.vertex_count ) *
		view.matrix_count;
	if( output_count > max_output_vertices ) return false;

	vertices->clear();
	vertices->reserve( output_count );
	Matrix const perspective = Perspective( state );
	Matrix const light = PacketMatrix( view.vu_packet, 0u );
	Matrix const color = PacketMatrix( view.vu_packet, 4u );
	auto const *source_vertices = static_cast<unsigned char const *>( view.vertices );
	auto const *source_matrices = static_cast<float const *>( view.matrices );
	bool const lit_entry = ( view.flags & 8u ) != 0u;

	for( unsigned int instance_index = 0u; instance_index < view.matrix_count;
		instance_index++ ){
		Matrix const instance = ReadMatrix( source_matrices + instance_index * 16u );

		Matrix projected{};
		for( unsigned int lane = 0u; lane < 4u; lane++ ){
			Vec4 const affine_lane = { instance[ lane ].x, instance[ lane ].y,
				instance[ lane ].z, lane == 3u ? 1.0F : 0.0F };
			projected[ lane ] = VuMultiply( perspective, affine_lane );
		}

		Matrix light_instance{};
		if( lit_entry ){

			for( unsigned int lane = 0u; lane < 3u; lane++ ){
				light_instance[ lane ] = VuMultiplyXyz( light, instance[ lane ] );
				light_instance[ lane ].w = instance[ lane ].w;
			}
		}

		float const fog_value = std::min( std::max(
			projected[ 3 ].w * state.fog_param[ 0 ] + state.fog_param[ 1 ],
			state.fog_param[ 3 ] ), state.fog_param[ 2 ] );
		std::int32_t const packed_fog = VuFtoi( fog_value, 4u );

		unsigned int clip_history = 0u;
		unsigned int const clip_history_mask = lit_entry ? 0x3ffffu : 0xffffffu;

		for( unsigned int vertex_index = 0u; vertex_index < view.vertex_count;
			vertex_index++ ){
			SourceVertex source{};
			std::memcpy( &source, source_vertices +
				static_cast<std::size_t>( vertex_index ) * sizeof( source ), sizeof( source ) );

			Vec4 const clip = VuMultiply( projected, source.position );
			float const reciprocal_w = 1.0F / clip.w;
			Vec4 const screen = {
				state.scale[ 0 ] * clip.x * reciprocal_w + state.offset[ 0 ],
				state.scale[ 1 ] * clip.y * reciprocal_w + state.offset[ 1 ],
				state.scale[ 2 ] * clip.z * reciprocal_w + state.offset[ 2 ],
				0.0F
			};

			GS_NATIVE_STATIC_OBJECT_VU_VERTEX output{};
			output.position = PackPosition( screen );
			output.stq[ 0 ] = source.stq.x * reciprocal_w;
			output.stq[ 1 ] = source.stq.y * reciprocal_w;
			output.stq[ 2 ] = source.stq.z * reciprocal_w;
			output.reciprocal_w = reciprocal_w;
			output.fog = packed_fog;
			std::uint32_t control = 0u;
			std::memcpy( &control, &source.normal_control.w, sizeof( control ) );
			output.control = static_cast<std::uint16_t>( control );

			clip_history = ( ( clip_history << 6u ) | ClipFlags( clip ) ) &
				clip_history_mask;
			if( clip_history != 0u ) output.control |= 0x8000u;

			if( lit_entry ){

				Vec4 const normal = { source.normal_control.x, source.normal_control.y,
					source.normal_control.z, 0.0F };
				Vec4 lit = VuMultiplyXyz( light_instance, normal );
				lit.x = std::max( lit.x, 0.0F );
				lit.y = std::max( lit.y, 0.0F );
				lit.z = std::max( lit.z, 0.0F );
				Vec4 shaded = VuMultiply( color, { lit.x, lit.y, lit.z, 1.0F } );
				Vec4 const modulation = { instance[ 0 ].w / 128.0F,
					instance[ 1 ].w / 128.0F, instance[ 2 ].w / 128.0F,
					instance[ 3 ].w };

				shaded.x = std::min( shaded.x * modulation.x, state.scale[ 3 ] );
				shaded.y = std::min( shaded.y * modulation.y, state.scale[ 3 ] );
				shaded.z = std::min( shaded.z * modulation.z, state.scale[ 3 ] );
				shaded.w = modulation.w;
				output.rgba = PackRgba( shaded );
			}else{

				output.rgba = PackRgba( { instance[ 0 ].w, instance[ 1 ].w,
					instance[ 2 ].w, instance[ 3 ].w } );
			}
			vertices->push_back( output );
		}
	}
	return true;
}

bool GS_NativeStaticObjectVuBuildTriangleList(
	std::vector<GS_NATIVE_STATIC_OBJECT_VU_VERTEX> const &vertices,
	unsigned int vertices_per_instance, std::vector<std::uint32_t> *triangles )
{
	if( triangles == nullptr || vertices_per_instance == 0u ||
		vertices.size() % vertices_per_instance != 0u ) return false;
	triangles->clear();
	if( vertices_per_instance < 3u ) return true;
	unsigned int const instance_count = static_cast<unsigned int>( vertices.size() /
		vertices_per_instance );
	for( unsigned int instance_index = 0u; instance_index < instance_count;
		instance_index++ ){
		std::uint32_t const base = instance_index * vertices_per_instance;
		for( std::uint32_t index = 2u; index < vertices_per_instance; index++ ){
			std::uint32_t const current = base + index;

			if( ( vertices[ current ].control & 0x8000u ) != 0u ) continue;
			std::uint32_t first = current - 2u;
			std::uint32_t second = current - 1u;
			std::uint32_t const third = current;
			if( ( index & 1u ) != 0u ) std::swap( first, second );
			triangles->push_back( first );
			triangles->push_back( second );
			triangles->push_back( third );
		}
	}
	return true;
}
