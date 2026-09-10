#ifndef GUY_SAVAGE_NATIVE_STATIC_OBJECT_MATH_H
#define GUY_SAVAGE_NATIVE_STATIC_OBJECT_MATH_H

#include "native_render_buffer.h"
#include "native_static_object.h"

#include <cstdint>
#include <vector>

struct GS_NATIVE_STATIC_OBJECT_VU_VERTEX {

	std::uint64_t position = 0;

	std::uint32_t rgba = 0;

	float stq[ 3 ]{};

	float reciprocal_w = 0.0F;

	std::int32_t fog = 0;

	std::uint16_t control = 0;
};

bool GS_NativeStaticObjectVuExecute(
	GS_NATIVE_STATIC_OBJECT_AN_VERTEX_BLOCK_VIEW const &view,
	GS_NATIVE_OBJ_INIT_PACKET const &state,
	std::vector<GS_NATIVE_STATIC_OBJECT_VU_VERTEX> *vertices,
	unsigned int max_output_vertices = 131072u);

bool GS_NativeStaticObjectVuBuildTriangleList(
	std::vector<GS_NATIVE_STATIC_OBJECT_VU_VERTEX> const &vertices,
	unsigned int vertices_per_instance, std::vector<std::uint32_t> *triangles);

#endif
