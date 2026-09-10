#ifndef GUY_SAVAGE_NATIVE_EVM_VERTEX_H
#define GUY_SAVAGE_NATIVE_EVM_VERTEX_H

#include <cstddef>
#include <cstdint>
#include <vector>

struct GS_NATIVE_EVM_VERTEX {
	float position[ 3 ];
	float normal[ 3 ];
	float uv[ 2 ];

	float uv1[ 2 ];
	float weight[ 4 ];
	std::uint32_t matrix_index[ 4 ];
	std::uint16_t control;
};

bool GS_NativeDecodeEvmOrdinaryVertex( void const *stream_data,
	std::size_t stream_size, std::uint32_t vertex_index,
	std::uint32_t vertex_count, std::uint32_t stream_width,
	std::uint32_t model_magic, bool blend_enabled,
	std::uint32_t palette_count, unsigned char const palette[ 8 ],
	GS_NATIVE_EVM_VERTEX *output );

bool GS_NativeDecodeEvmBlendedVertex( void const *stream_data,
	std::size_t stream_size, std::uint32_t vertex_index,
	std::uint32_t vertex_count, std::uint32_t stream_width,
	std::uint32_t model_magic, std::uint32_t influence_count,
	unsigned char const record_palette[ 8 ], GS_NATIVE_EVM_VERTEX *output );

bool GS_NativeDecodeEvmColor( void const *stream_data,
	std::size_t stream_size, std::uint32_t vertex_index,
	std::uint32_t vertex_count, float output[ 4 ] );

bool GS_NativeOverlayEvmStreamC( void const *stream_a,
	std::size_t stream_a_size, void const *stream_c,
	std::size_t stream_c_size, std::uint32_t vertex_count,
	std::uint32_t record_stream_width, std::uint32_t unit_stream_width,
	std::uint32_t stream_dest, std::vector<std::uint8_t> *output );

void GS_NativeBuildEvmTriangleList( std::uint16_t const *control,
	std::uint32_t vertex_count, bool cull_enabled,
	std::vector<std::uint32_t> *triangles );

void GS_NativeBuildMdbTriangleList( std::uint16_t const *control,
	std::uint32_t vertex_count, bool cull_enabled,
	std::vector<std::uint32_t> *triangles );

#endif
