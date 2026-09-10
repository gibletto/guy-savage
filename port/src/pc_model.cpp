#include "pc_runtime.h"
#include "pc_model.hpp"
#include "native_evm_vertex.h"
#include "../../src/system/libdg/model_file.h"
#include "../../src/system/libdg/model_stream.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <span>
#include <type_traits>
#include <vector>
#include "pc_model.h"

extern "C" int DBG_Printf(const char* format, ...);

namespace
{
	struct ModelFileHeader
	{
		std::uint32_t magic, texture_id;
		int matrix_count, part_count, unit_count;
		std::uint32_t skeleton_offset, part_offset, unit_offset;
		FVECTOR bound_min, bound_max;
	};

	struct ModelResource
	{
		const void* source = nullptr;
		GS_PC_MODEL_RESOURCE_DESC descriptor;
		std::vector<std::uint8_t> bytes;
		ModelFileHeader header;
		gs::DecodedModel model;
	};

	std::mutex ModelMutex;
	std::vector<ModelResource> ModelResources;
	u_int NextModelHandle = 1;
	u_long64 ModelGeneration = 1;
	constexpr float SkinnedPositionScale = 1.0F / 16.0F;
	constexpr float PackedScale = 1.0F / 4096.0F;

	struct Vector3
	{
		float x;
		float y;
		float z;
	};

	struct SkinMatrix
	{
		float m[4][4];
	};

	template<class Record>
	class FileRecords
	{
		static_assert(std::is_trivially_copyable_v<Record>);
		std::span<const std::uint8_t> bytes;
		std::size_t count = 0;
		std::size_t stride = sizeof(Record);

	public:
		bool Reset(std::span<const std::uint8_t> source, std::size_t offset,
			std::size_t record_count, std::size_t record_stride = sizeof(Record))
		{
			if (record_stride < sizeof(Record) || offset > source.size() ||
				record_count > (source.size() - offset) / record_stride) return false;
			bytes = source.subspan(offset, record_count * record_stride);
			count = record_count;
			stride = record_stride;
			return true;
		}

		bool Get(std::size_t index, Record& record) const
		{
			if (index >= count) return false;
			std::memcpy(&record, bytes.data() + index * stride, sizeof(record));
			return true;
		}
	};

	template<class Record>
	bool ReadRecord(std::span<const std::uint8_t> bytes, Record& record)
	{
		FileRecords<Record> records;
		return records.Reset(bytes, 0, 1) && records.Get(0, record);
	}

	bool ReadHeader(std::span<const std::uint8_t> bytes, ModelFileHeader& header)
	{
		MDC_FILE_HEADER mdc;
		if (!ReadRecord(bytes, mdc)) return false;
		if (mdc.magic == GS_PC_MODEL_MAGIC_MDB)
		{
			MDB_FILE_HEADER mdb;
			if (!ReadRecord(bytes, mdb)) return false;
			header = {mdb.magic, mdb.textureId, 0, mdb.partCount, mdb.unitCount,
				0, mdb.partOffset, mdb.unitOffset, mdb.boundMin, mdb.boundMax};
		}
		else
		{
			header = {mdc.magic, mdc.textureId, mdc.matrixCount, mdc.partCount,
				mdc.unitCount, mdc.skeletonOffset, mdc.partOffset, mdc.unitOffset,
				mdc.boundMin, mdc.boundMax};
		}
		return true;
	}

	bool IsModelMagic(std::uint32_t magic)
	{
		return magic == GS_PC_MODEL_MAGIC_MDC ||
			magic == GS_PC_MODEL_MAGIC_MDCL ||
			magic == GS_PC_MODEL_MAGIC_MDB;
	}

	bool ValidOffset(std::uint32_t offset, std::uint32_t count,
		std::uint32_t size)
	{
		return count == 0 || (offset >= 0x20U && offset < size);
	}

	SkinMatrix IdentityMatrix()
	{
		SkinMatrix matrix{};
		for (int axis = 0; axis < 4; ++axis) matrix.m[axis][axis] = 1.0F;
		return matrix;
	}

	Vector3 TransformPoint(const SkinMatrix& matrix, const Vector3& point)
	{
		return {
			matrix.m[0][0] * point.x + matrix.m[1][0] * point.y +
				matrix.m[2][0] * point.z + matrix.m[3][0],
			matrix.m[0][1] * point.x + matrix.m[1][1] * point.y +
				matrix.m[2][1] * point.z + matrix.m[3][1],
			matrix.m[0][2] * point.x + matrix.m[1][2] * point.y +
				matrix.m[2][2] * point.z + matrix.m[3][2],
		};
	}

	Vector3 TransformNormal(const SkinMatrix& matrix, const Vector3& normal)
	{
		return {
			matrix.m[0][0] * normal.x + matrix.m[1][0] * normal.y +
				matrix.m[2][0] * normal.z,
			matrix.m[0][1] * normal.x + matrix.m[1][1] * normal.y +
				matrix.m[2][1] * normal.z,
			matrix.m[0][2] * normal.x + matrix.m[1][2] * normal.y +
				matrix.m[2][2] * normal.z,
		};
	}

	Vector3 Normalize(const Vector3& vector)
	{
		const float length_squared = vector.x * vector.x +
			vector.y * vector.y + vector.z * vector.z;
		if (length_squared <= 0.0F) return {0.0F, 1.0F, 0.0F};
		const float inverse_length = 1.0F / std::sqrt(length_squared);
		return {vector.x * inverse_length, vector.y * inverse_length,
			vector.z * inverse_length};
	}

	bool DecodeSkeleton(const ModelResource& resource,
		std::vector<gs::ModelJoint>& joints, std::vector<SkinMatrix>& matrices)
	{
		matrices.clear();
		joints.clear();
		if (resource.descriptor.magic == GS_PC_MODEL_MAGIC_MDB ||
			resource.descriptor.matrix_count <= 0)
		{
			return true;
		}

		FileRecords<MODEL_FILE_SKELETON> skeleton;
		if (!skeleton.Reset(resource.bytes, resource.header.skeleton_offset,
			resource.descriptor.matrix_count))
		{
			return false;
		}

		matrices.resize(static_cast<std::size_t>(resource.descriptor.matrix_count));
		joints.resize(matrices.size());
		std::vector<Vector3> joint_positions(matrices.size());
		bool trace_skeleton = false;
		if (const char* value = GS_Environment("GS_PC_TRACE_MODEL"))
		{
			trace_skeleton = static_cast<std::uint32_t>(
				std::strtoul(value, nullptr, 0)) == resource.descriptor.id;
		}
		for (std::size_t index = 0; index < matrices.size(); ++index)
		{
			MODEL_FILE_SKELETON source;
			if (!skeleton.Get(index, source)) return false;
			const int parent = source.parentIndex;
			gs::ModelJoint& joint = joints[index];
			joint.parent = parent;
			joint.x = source.translation.vx;
			joint.y = source.translation.vy;
			joint.z = source.translation.vz;
			joint.bound_x = source.boundOffset.vx;
			joint.bound_y = source.boundOffset.vy;
			joint.bound_z = source.boundOffset.vz;
			Vector3 position{
				joint.x,
				joint.y,
				joint.z,
			};
			if (parent >= 0 && static_cast<std::size_t>(parent) < index)
			{
				position.x += joint_positions[static_cast<std::size_t>(parent)].x;
				position.y += joint_positions[static_cast<std::size_t>(parent)].y;
				position.z += joint_positions[static_cast<std::size_t>(parent)].z;
			}
			joint_positions[index] = position;
			if (trace_skeleton)
			{
				DBG_Printf("PC DG: joint %08X[%u] parent:%d local:(%.3f %.3f %.3f) "
					"bound:(%.3f %.3f %.3f) world:(%.3f %.3f %.3f)\n",
					resource.descriptor.id, static_cast<unsigned int>(index), parent,
					joint.x, joint.y, joint.z, joint.bound_x, joint.bound_y,
					joint.bound_z, position.x, position.y, position.z);
			}
			SkinMatrix matrix = IdentityMatrix();
			matrix.m[3][0] = position.x - joint.bound_x;
			matrix.m[3][1] = position.y - joint.bound_y;
			matrix.m[3][2] = position.z - joint.bound_z;
			matrices[index] = matrix;
		}
		return true;
	}

	bool DecodeModel(ModelResource& resource)
	{
		const std::vector<std::uint8_t>& bytes = resource.bytes;
		gs::DecodedModel model{};
		model.descriptor = resource.descriptor;
		std::array<std::uint32_t, 16> unit_formats{};
		std::uint32_t culled_pack_count = 0;
		std::uint32_t two_sided_pack_count = 0;
		std::uint32_t prelit_pack_count = 0;
		float maximum_triangle_edge = 0.0F;
		std::vector<SkinMatrix> skin_matrices;
		if (!DecodeSkeleton(resource, model.joints, skin_matrices)) return false;

		const float position_scale =
			model.descriptor.magic == GS_PC_MODEL_MAGIC_MDB ||
			model.descriptor.magic == GS_PC_MODEL_MAGIC_MDCL ?
				1.0F : SkinnedPositionScale;
		for (int axis = 0; axis < 3; ++axis)
		{
			model.bound_min[axis] = resource.header.bound_min.component[axis];
			model.bound_max[axis] = resource.header.bound_max.component[axis];
		}

		FileRecords<MODEL_FILE_PART> parts;
		if (!parts.Reset(bytes, resource.header.part_offset, model.descriptor.part_count))
		{
			return false;
		}
		model.parts.reserve(static_cast<std::size_t>(model.descriptor.part_count));
		for (int part_index = 0; part_index < model.descriptor.part_count; ++part_index)
		{
			MODEL_FILE_PART part;
			if (!parts.Get(part_index, part)) return false;
			gs::ModelPart decoded_part{};
			decoded_part.joint_id = part.jointId;
			decoded_part.flags = part.flags;
			decoded_part.parent = part.parentIndex;
			decoded_part.initially_hidden =
				(decoded_part.flags & 0x00000003U) != 0;
			if (decoded_part.parent >= 0 && decoded_part.parent < part_index)
			{
				decoded_part.initially_hidden = decoded_part.initially_hidden ||
					model.parts[static_cast<std::size_t>(decoded_part.parent)].initially_hidden;
			}
			model.parts.push_back(decoded_part);
		}

		FileRecords<MODEL_FILE_UNIT> units;
		if (!units.Reset(bytes, resource.header.unit_offset, model.descriptor.unit_count))
		{
			return false;
		}
		bool trace_units = false;
		if (const char* value = GS_Environment("GS_PC_TRACE_MODEL"))
		{
			trace_units = static_cast<std::uint32_t>(
				std::strtoul(value, nullptr, 0)) == model.descriptor.id;
		}

		for (int unit_index = 0; unit_index < model.descriptor.unit_count; ++unit_index)
		{
			MODEL_FILE_UNIT unit;
			if (!units.Get(unit_index, unit)) return false;
			MDC_FILE_UNIT_ATTRIBUTES palette;
			MDB_FILE_UNIT_ATTRIBUTES attributes;
			std::memcpy(&palette, unit.attributes, sizeof(palette));
			std::memcpy(&attributes, unit.attributes, sizeof(attributes));
			const std::uint32_t unit_joint_id = unit.jointId;
			int unit_part_index = -1;
			for (std::size_t part_index = 0; part_index < model.parts.size(); ++part_index)
			{
				if (model.parts[part_index].joint_id == unit_joint_id)
				{
					unit_part_index = static_cast<int>(part_index);
				}
			}
			if (trace_units)
			{
				DBG_Printf("PC DG: unit %08X[%d] joint:%08X flags:%08X packs:%u "
					"bounds:(%.1f %.1f %.1f %.1f)-(%.1f %.1f %.1f %.1f) "
					"tail:(%.3f %.3f %.3f %.3f)\n",
					model.descriptor.id, unit_index, unit_joint_id,
					unit.flags, unit.packetCount,
					attributes.boundMin.vx, attributes.boundMin.vy, attributes.boundMin.vz, attributes.boundMin.vw,
					attributes.boundMax.vx, attributes.boundMax.vy, attributes.boundMax.vz, attributes.boundMax.vw,
					attributes.translation.vx, attributes.translation.vy, attributes.translation.vz, attributes.translation.vw);
			}
			const std::uint32_t unit_type = unit.flags & 0x0fU;

			const Vector3 unit_translation =
				model.descriptor.magic == GS_PC_MODEL_MAGIC_MDB ? Vector3{
					attributes.translation.vx,
					attributes.translation.vy,
					attributes.translation.vz,
				} : Vector3{0.0F, 0.0F, 0.0F};
			++unit_formats[unit_type];
			const std::uint32_t pack_count = unit.packetCount;
			FileRecords<MODEL_FILE_MESH_PACKET> packets;
			if (pack_count > 4096U || !packets.Reset(bytes, unit.packetOffset, pack_count))
			{
				return false;
			}
			if (pack_count == 0) continue;

			for (std::uint32_t pack_index = 0; pack_index < pack_count; ++pack_index)
			{
				MODEL_FILE_MESH_PACKET pack;
				if (!packets.Get(pack_index, pack)) return false;
				MODEL_FILE_SKIN_PACKET skin_pack;
				std::memcpy(&skin_pack, &pack, sizeof(skin_pack));
				const std::size_t vertex_cursor = unit_type == 1U ?
					skin_pack.vertexOffset : pack.vertexOffset;
				std::uint32_t vertex_count;
				std::uint32_t vertex_stride;
				FileRecords<AN_MESH_VERTEX> mesh_vertices;
				FileRecords<AN_SKIN_VERTEX> skin_vertices;
				if (unit_type == 0)
				{
					if (pack.stride < 0 || pack.stride > 32) return false;
					vertex_count = pack.vertexCount;
					vertex_stride = pack.stride * sizeof(AN_PACKED_VECTOR);
				}
				else if (unit_type == 1)
				{
					vertex_count = skin_pack.vertexCount;
					vertex_stride = sizeof(AN_SKIN_VERTEX);
				}
				else
				{
					continue;
				}

				if (vertex_count < 3U || vertex_count > 65535U ||
					vertex_stride < sizeof(AN_MESH_VERTEX) || vertex_stride > 0x100U ||
					(unit_type == 0U ?
						!mesh_vertices.Reset(bytes, vertex_cursor, vertex_count, vertex_stride) :
						!skin_vertices.Reset(bytes, vertex_cursor, vertex_count)))
				{
					return false;
				}

				gs::ModelMesh mesh{};
				mesh.unit_index = static_cast<std::uint32_t>(unit_index);
				mesh.packet_index = pack_index;
				mesh.flags = pack.flags;
				for (std::size_t texture_index = 0; texture_index < 3U;
					++texture_index)
				{
					mesh.texture_ids[texture_index] = unit_type == 1U ?
						skin_pack.textureId[texture_index] : pack.textureId[texture_index];
				}
				mesh.part_index = unit_part_index;
				if ((mesh.flags & 0x00000006U) != 0)
				{
					++culled_pack_count;
				}
				else
				{
					++two_sided_pack_count;
				}
				if ((mesh.flags & 0x00008000U) != 0) ++prelit_pack_count;
				mesh.vertices.reserve(vertex_count);
				mesh.indices.reserve(static_cast<std::size_t>(vertex_count - 2U) * 3U);
				std::vector<Vector3> topology_positions;
				topology_positions.reserve(vertex_count);
				std::vector<std::uint16_t> strip_flags;
				strip_flags.reserve(vertex_count);
				std::uint64_t bone_mask = 0;
				for (std::uint32_t vertex_index = 0; vertex_index < vertex_count;
					++vertex_index)
				{
					AN_MESH_VERTEX mesh_vertex{};
					AN_SKIN_VERTEX skin_vertex{};
					if (unit_type == 0U ? !mesh_vertices.Get(vertex_index, mesh_vertex) :
						!skin_vertices.Get(vertex_index, skin_vertex)) return false;
					const AN_PACKED_VECTOR& packed_position = unit_type == 0U ?
						mesh_vertex.position : skin_vertex.position;
					const AN_PACKED_VECTOR& packed_normal = unit_type == 0U ?
						mesh_vertex.normalWeight : skin_vertex.influence[0];
					const AN_PACKED_VECTOR& packed_texture = unit_type == 0U ?
						mesh_vertex.textureJoint : skin_vertex.influence[1];
					gs::ModelVertex output{};
					const Vector3 source_position{
						static_cast<float>(packed_position.x) * position_scale +
							unit_translation.x,
						static_cast<float>(packed_position.y) * position_scale +
							unit_translation.y,
						static_cast<float>(packed_position.z) * position_scale +
							unit_translation.z,
					};
					const Vector3 source_normal{
						static_cast<float>(packed_normal.x) * PackedScale,
						static_cast<float>(packed_normal.y) * PackedScale,
						static_cast<float>(packed_normal.z) * PackedScale,
					};
					Vector3 position = source_position;
					Vector3 normal = source_normal;
					if (unit_type == 0U && !skin_matrices.empty())
					{
						const std::uint32_t palette_count = palette.paletteCount;
						const std::uint32_t selected_slot =
							mesh_vertex.textureJoint.flags / 4U;
						if (palette_count != 0U && palette_count <= 8U &&
							selected_slot < palette_count)
						{
							const std::uint32_t first_matrix = palette.paletteIndex[0];
							const std::uint32_t selected_matrix =
								palette.paletteIndex[selected_slot];
							if (first_matrix < skin_matrices.size() &&
								selected_matrix < skin_matrices.size())
							{
								float const first_weight = palette_count > 1U ?
									(std::clamp)(static_cast<float>(mesh_vertex.normalWeight.w) * PackedScale,
										0.0F, 1.0F) : 1.0F;
								float const selected_weight = 1.0F - first_weight;
								if (first_matrix < 64U) bone_mask |= 1ULL << first_matrix;
								if (selected_matrix < 64U) bone_mask |= 1ULL << selected_matrix;
								output.joints[0] = first_matrix;
								output.joints[1] = selected_matrix;
								output.weights[0] = first_weight;
								output.weights[1] = selected_weight;
								const Vector3 first_position = TransformPoint(
									skin_matrices[first_matrix], source_position);
								const Vector3 selected_position = TransformPoint(
									skin_matrices[selected_matrix], source_position);
								const Vector3 first_normal = TransformNormal(
									skin_matrices[first_matrix], source_normal);
								const Vector3 selected_normal = TransformNormal(
									skin_matrices[selected_matrix], source_normal);
								position = {
									first_position.x * first_weight + selected_position.x * selected_weight,
									first_position.y * first_weight + selected_position.y * selected_weight,
									first_position.z * first_weight + selected_position.z * selected_weight,
								};
								normal = {
									first_normal.x * first_weight + selected_normal.x * selected_weight,
									first_normal.y * first_weight + selected_normal.y * selected_weight,
									first_normal.z * first_weight + selected_normal.z * selected_weight,
								};
							}
						}
					}
					else if (unit_type == 1U && !skin_matrices.empty())
					{
						position = {0.0F, 0.0F, 0.0F};
						normal = {0.0F, 0.0F, 0.0F};
						float total_weight = 0.0F;
						const std::uint32_t influence_count =
							(std::min)(4U, static_cast<std::uint32_t>(skin_pack.influenceCount));
						for (std::uint32_t influence = 0; influence < influence_count; ++influence)
						{
							const float weight = static_cast<float>(
								skin_vertex.weights.unsignedComponent[influence]) * PackedScale;

							const std::uint32_t slot = skin_vertex.influence[influence].flags / 4U;
							if (weight == 0.0F || slot >= 8U) continue;
							const std::uint32_t matrix_index = skin_pack.paletteIndex[slot];
							if (matrix_index >= skin_matrices.size()) continue;
							if (matrix_index < 64U) bone_mask |= 1ULL << matrix_index;
							output.joints[influence] = matrix_index;
							output.weights[influence] = weight;
							const Vector3 weighted_position =
								TransformPoint(skin_matrices[matrix_index], source_position);
							const Vector3 weighted_normal =
								TransformNormal(skin_matrices[matrix_index], source_normal);
							position.x += weighted_position.x * weight;
							position.y += weighted_position.y * weight;
							position.z += weighted_position.z * weight;
							normal.x += weighted_normal.x * weight;
							normal.y += weighted_normal.y * weight;
							normal.z += weighted_normal.z * weight;
							total_weight += weight;
						}
						if (total_weight == 0.0F)
						{
							position = source_position;
							normal = source_normal;
						}
					}
					normal = Normalize(normal);
					output.x = skin_matrices.empty() ? position.x : source_position.x;
					output.y = skin_matrices.empty() ? position.y : source_position.y;
					output.z = skin_matrices.empty() ? position.z : source_position.z;
					const Vector3 output_normal = skin_matrices.empty() ? normal :
						Normalize(source_normal);
					output.nx = output_normal.x;
					output.ny = output_normal.y;
					output.nz = output_normal.z;
					output.u = static_cast<float>(packed_texture.x) * PackedScale;
					output.v = static_cast<float>(packed_texture.y) * PackedScale;
					output.color = 0xffffffffU;
					mesh.vertices.push_back(output);

					topology_positions.push_back(source_position);

					strip_flags.push_back(packed_position.flags);
				}

				std::vector<std::uint32_t> strip_indices;

				if (model.descriptor.magic == GS_PC_MODEL_MAGIC_MDB)
				{
					GS_NativeBuildMdbTriangleList(strip_flags.data(), vertex_count,
						(mesh.flags & (0x0002U | 0x0004U)) != 0U, &strip_indices);
				}
				else
				{
					GS_NativeBuildEvmTriangleList(strip_flags.data(), vertex_count,
						(mesh.flags & (0x0002U | 0x0004U)) != 0U, &strip_indices);
				}
				for (std::size_t triangle = 0; triangle + 2U < strip_indices.size();
					triangle += 3U)
				{
					const std::uint32_t first = strip_indices[triangle];
					const std::uint32_t second = strip_indices[triangle + 1U];
					const std::uint32_t third = strip_indices[triangle + 2U];
					const Vector3& a = topology_positions[first];
					const Vector3& b = topology_positions[second];
					const Vector3& c = topology_positions[third];
					const auto edge_length = [](const Vector3& lhs, const Vector3& rhs)
					{
						const float x = lhs.x - rhs.x;
						const float y = lhs.y - rhs.y;
						const float z = lhs.z - rhs.z;
						return std::sqrt(x * x + y * y + z * z);
					};
					maximum_triangle_edge = (std::max)(maximum_triangle_edge,
						(std::max)(edge_length(a, b),
							(std::max)(edge_length(a, c), edge_length(b, c))));
					mesh.indices.push_back(first);
					mesh.indices.push_back(second);
					mesh.indices.push_back(third);
				}

				if (mesh.vertices.size() > static_cast<std::size_t>(INT_MAX - model.descriptor.vertex_count) ||
					mesh.indices.size() / 3U > static_cast<std::size_t>(INT_MAX - model.descriptor.triangle_count)) return false;
				model.descriptor.vertex_count += static_cast<int>(mesh.vertices.size());
				model.descriptor.triangle_count +=
					static_cast<int>(mesh.indices.size() / 3U);
				if (trace_units)
				{
					std::array<std::uint32_t, 8> packet_words;
					std::memcpy(packet_words.data(), &pack, sizeof(pack));
					Vector3 pack_min = topology_positions.front();
					Vector3 pack_max = topology_positions.front();
					float uv_min_u = mesh.vertices.front().u;
					float uv_min_v = mesh.vertices.front().v;
					float uv_max_u = uv_min_u;
					float uv_max_v = uv_min_v;
					std::uint32_t kick_count = 0;
					for (std::size_t index = 0; index < topology_positions.size(); ++index)
					{
						const Vector3& position = topology_positions[index];
						pack_min.x = (std::min)(pack_min.x, position.x);
						pack_min.y = (std::min)(pack_min.y, position.y);
						pack_min.z = (std::min)(pack_min.z, position.z);
						pack_max.x = (std::max)(pack_max.x, position.x);
						pack_max.y = (std::max)(pack_max.y, position.y);
						pack_max.z = (std::max)(pack_max.z, position.z);
						uv_min_u = (std::min)(uv_min_u, mesh.vertices[index].u);
						uv_min_v = (std::min)(uv_min_v, mesh.vertices[index].v);
						uv_max_u = (std::max)(uv_max_u, mesh.vertices[index].u);
						uv_max_v = (std::max)(uv_max_v, mesh.vertices[index].v);
						if ((strip_flags[index] & 0x8000U) != 0) ++kick_count;
					}
					DBG_Printf("PC DG: pack %08X[%d:%u] flags:%08X tex:%06X/%06X/%06X bones:%016llX "
						"verts:%u tris:%u kicks:%u pos:(%.0f %.0f %.0f)-(%.0f %.0f %.0f) "
						"uv:(%.3f %.3f)-(%.3f %.3f) raw:%08X/%08X/%08X/%08X/%08X\n",
						model.descriptor.id, unit_index, pack_index, mesh.flags,
						mesh.texture_ids[0], mesh.texture_ids[1], mesh.texture_ids[2],
						static_cast<unsigned long long>(bone_mask), vertex_count,
						static_cast<unsigned int>(mesh.indices.size() / 3U), kick_count,
						pack_min.x, pack_min.y, pack_min.z,
						pack_max.x, pack_max.y, pack_max.z,
						uv_min_u, uv_min_v, uv_max_u, uv_max_v,
						packet_words[3], packet_words[4], packet_words[5], packet_words[6], packet_words[7]);
				}
				model.meshes.push_back(std::move(mesh));
			}
		}
		model.descriptor.mesh_count = static_cast<int>(model.meshes.size());
		if (trace_units)
		{
			for (std::size_t part_index = 0; part_index < model.parts.size(); ++part_index)
			{
				const gs::ModelPart& part = model.parts[part_index];
				DBG_Printf("PC DG: part %08X[%u] joint:%08X flags:%08X parent:%d hidden:%d\n",
					model.descriptor.id, static_cast<unsigned int>(part_index),
					part.joint_id, part.flags, part.parent,
					part.initially_hidden ? 1 : 0);
			}
		}
		DBG_Printf("PC DG: decode %08X formats 0:%u 1:%u other:%u, "
			"packs cull:%u two-sided:%u prelit:%u, max edge %.1f\n",
			model.descriptor.id, unit_formats[0], unit_formats[1],
			model.descriptor.unit_count - unit_formats[0] - unit_formats[1],
			culled_pack_count, two_sided_pack_count, prelit_pack_count,
			maximum_triangle_edge);
		resource.descriptor = model.descriptor;
		resource.model = std::move(model);
		return true;
	}

	void TraceRawMdb(ModelResource const& resource, std::uint32_t handle)
	{
		char const* const requested = GS_Environment("GS_PC_TRACE_MDB_RAW_HANDLE");
		if (requested == nullptr || std::strtoul(requested, nullptr, 0) != handle ||
			resource.descriptor.magic != GS_PC_MODEL_MAGIC_MDB) return;
		MDB_FILE_HEADER header;
		FileRecords<MODEL_FILE_UNIT> units;
		if (!ReadRecord(resource.bytes, header) ||
			!units.Reset(resource.bytes, header.unitOffset, header.unitCount)) return;
		std::fprintf(stderr,
			"[pc-mdb-raw] handle=%u id=%08x size=%zu header="
			"%08x/%08x/%08x/%08x/%08x/%08x/%08x/%08x\n",
			handle, resource.descriptor.id, resource.bytes.size(), header.magic,
			header.unknown04, header.partCount, header.unitCount, header.textureId,
			header.partOffset, header.unitOffset, header.unknown1c);
		for (int unit_index = 0; unit_index < header.unitCount; ++unit_index)
		{
			MODEL_FILE_UNIT unit;
			if (!units.Get(unit_index, unit)) return;
			MDB_FILE_UNIT_ATTRIBUTES attributes;
			std::memcpy(&attributes, unit.attributes, sizeof(attributes));
			const std::uint32_t unit_type = unit.flags & 0x0fU;
			std::fprintf(stderr,
				"[pc-mdb-raw-unit] handle=%u unit=%d type=%u packs=%u table=%08x "
				"tail=%g/%g/%g/%g\n", handle, unit_index, unit_type, unit.packetCount,
				unit.packetOffset, attributes.translation.vx, attributes.translation.vy,
				attributes.translation.vz, attributes.translation.vw);
			FileRecords<MODEL_FILE_MESH_PACKET> packets;
			if (unit.packetCount < 0 || unit.packetCount > 4096 ||
				!packets.Reset(resource.bytes, unit.packetOffset, unit.packetCount)) continue;
			for (int pack_index = 0; pack_index < unit.packetCount; ++pack_index)
			{
				MODEL_FILE_MESH_PACKET pack;
				if (!packets.Get(pack_index, pack)) return;
				MODEL_FILE_SKIN_PACKET skin;
				std::array<std::uint32_t, 8> words;
				std::memcpy(&skin, &pack, sizeof(skin));
				std::memcpy(words.data(), &pack, sizeof(pack));
				const std::uint32_t vertex_count = unit_type == 0U ?
					pack.vertexCount : skin.vertexCount;
				const std::size_t vertex_stride = unit_type == 0U ?
					static_cast<std::size_t>(pack.stride) * sizeof(AN_PACKED_VECTOR) : sizeof(AN_SKIN_VERTEX);
				const std::uint32_t vertex_offset = unit_type == 1U ? skin.vertexOffset : pack.vertexOffset;
				std::fprintf(stderr,
					"[pc-mdb-raw-pack] handle=%u unit=%d packet=%u words="
					"%08x/%08x/%08x/%08x/%08x/%08x/%08x/%08x v=%u stride=%zu data=%08x",
					handle, unit_index, pack_index, words[0], words[1], words[2], words[3],
					words[4], words[5], words[6], words[7], vertex_count, vertex_stride, vertex_offset);
				FileRecords<AN_MESH_VERTEX> vertices;
				if (vertex_count > 0U && vertex_count <= 65535U &&
					vertices.Reset(resource.bytes, vertex_offset, vertex_count, vertex_stride))
				{
					std::fputs(" control=", stderr);
					for (std::uint32_t vertex_index = 0; vertex_index < vertex_count; ++vertex_index)
					{
						AN_MESH_VERTEX vertex;
						if (!vertices.Get(vertex_index, vertex)) return;
						std::fprintf(stderr, "%s%04x:%04x", vertex_index == 0 ? "" : ",",
							vertex.position.flags, vertex.normalWeight.flags);
					}
				}
				std::fputc('\n', stderr);
			}
		}
	}
}

extern "C" void GS_PC_ResetModelResources(void)
{
	const std::lock_guard lock(ModelMutex);
	ModelResources.clear();
	NextModelHandle = 1;
	++ModelGeneration;
	if (ModelGeneration == 0) ++ModelGeneration;
}

extern "C" int GS_PC_RegisterModelResource(const void* data, u_int id, u_int size)
{
	if (data == nullptr || size < sizeof(MDC_FILE_HEADER) ||
		reinterpret_cast<std::uintptr_t>(data) > UINTPTR_MAX - size) return 0;
	const std::span<const std::uint8_t> bytes(static_cast<const std::uint8_t*>(data), size);
	ModelFileHeader header;
	if (!ReadHeader(bytes, header)) return 0;

	GS_PC_MODEL_RESOURCE_DESC descriptor{};
	descriptor.id = id;
	descriptor.magic = header.magic;
	if (!IsModelMagic(descriptor.magic)) return 0;

	descriptor.size = size;
	descriptor.matrix_count = header.matrix_count;
	descriptor.part_count = header.part_count;
	descriptor.unit_count = header.unit_count;
	descriptor.primary_texture_id = header.texture_id;
	if (descriptor.matrix_count < 0 || descriptor.matrix_count > 4096 ||
		descriptor.part_count < 0 || descriptor.part_count > 4096 ||
		descriptor.unit_count < 0 || descriptor.unit_count > 4096)
	{
		return 0;
	}

	if (!ValidOffset(header.part_offset, descriptor.part_count, size) ||
		!ValidOffset(header.unit_offset, descriptor.unit_count, size))
	{
		return 0;
	}
	if (descriptor.magic != GS_PC_MODEL_MAGIC_MDB &&
		!ValidOffset(header.skeleton_offset, descriptor.matrix_count, size))
	{
		return 0;
	}

	try
	{
		ModelResource resource{};
		resource.source = data;
		resource.descriptor = descriptor;
		resource.header = header;
		resource.bytes.assign(static_cast<const std::uint8_t*>(data),
			static_cast<const std::uint8_t*>(data) + size);
		if (!DecodeModel(resource)) return 0;

		const std::lock_guard lock(ModelMutex);
		++ModelGeneration;
		if (ModelGeneration == 0) ++ModelGeneration;
		const auto existing = std::find_if(ModelResources.begin(), ModelResources.end(),
			[id](const ModelResource& candidate)
			{
				return candidate.descriptor.id == id;
			});
		const bool inserting = existing == ModelResources.end();
		if (inserting)
		{
			TraceRawMdb(resource, NextModelHandle);
			resource.descriptor.handle = NextModelHandle++;
			resource.descriptor.generation = ModelGeneration;
			resource.model.descriptor = resource.descriptor;
			ModelResources.push_back(std::move(resource));
		}
		else
		{
			resource.descriptor.handle = existing->descriptor.handle;
			resource.descriptor.generation = ModelGeneration;
			resource.model.descriptor = resource.descriptor;
			*existing = std::move(resource);
		}
		const ModelResource& stored = inserting ?
			ModelResources.back() : *existing;
		DBG_Printf("PC DG: model %08X magic %08X size %u, matrices %d parts %d "
			"units %d texture %06X, meshes %d vertices %d triangles %d "
			"bounds (%.1f %.1f %.1f)-(%.1f %.1f %.1f)\n",
			id, stored.descriptor.magic, size, stored.descriptor.matrix_count,
			stored.descriptor.part_count, stored.descriptor.unit_count,
			stored.descriptor.primary_texture_id, stored.descriptor.mesh_count,
			stored.descriptor.vertex_count, stored.descriptor.triangle_count,
			stored.model.bound_min[0], stored.model.bound_min[1], stored.model.bound_min[2],
			stored.model.bound_max[0], stored.model.bound_max[1], stored.model.bound_max[2]);
		return 1;
	}
	catch (const std::bad_alloc&)
	{
		return -1;
	}
}

bool gs::CopyDecodedModel(std::uint32_t handle, DecodedModel& model)
{
	const std::lock_guard lock(ModelMutex);
	const auto found = std::find_if(ModelResources.begin(), ModelResources.end(),
		[handle](const ModelResource& resource)
		{
			return resource.descriptor.handle == handle;
		});
	if (found == ModelResources.end() || found->model.meshes.empty()) return false;
	model = found->model;
	return true;
}

bool gs::CopyDecodedMesh(std::uint32_t handle, std::uint32_t unit_index,
	std::uint32_t packet_index, ModelMesh& mesh)
{
	const std::lock_guard lock(ModelMutex);
	const auto resource = std::find_if(ModelResources.begin(), ModelResources.end(),
		[handle](const ModelResource& candidate)
		{
			return candidate.descriptor.handle == handle;
		});
	if (resource == ModelResources.end()) return false;
	const auto found = std::find_if(resource->model.meshes.begin(),
		resource->model.meshes.end(),
		[unit_index, packet_index](const ModelMesh& candidate)
		{
			return candidate.unit_index == unit_index &&
				candidate.packet_index == packet_index;
		});
	if (found == resource->model.meshes.end()) return false;
	mesh = *found;
	return true;
}

gs::ModelMatrix gs::MultiplyModelMatrices(const ModelMatrix& first,
	const ModelMatrix& second)
{
	ModelMatrix result{};
	for (int row = 0; row < 4; ++row)
	{
		for (int column = 0; column < 4; ++column)
		{
			for (int inner = 0; inner < 4; ++inner)
			{
				result.m[row][column] +=
					first.m[row][inner] * second.m[inner][column];
			}
		}
	}
	return result;
}

gs::ModelMatrix gs::BuildModelInstanceMatrix(float scale, float yaw,
	float x, float y, float z)
{
	ModelMatrix result{};
	const float sine = std::sin(yaw);
	const float cosine = std::cos(yaw);
	result.m[0][0] = scale * cosine;
	result.m[0][2] = scale * -sine;
	result.m[1][1] = scale;
	result.m[2][0] = scale * sine;
	result.m[2][2] = scale * cosine;
	result.m[3][0] = x;
	result.m[3][1] = y;
	result.m[3][2] = z;
	result.m[3][3] = 1.0F;
	return result;
}

void gs::BuildJointWorldMatrices(const std::vector<ModelJoint>& joints,
	const std::vector<MotionQuaternion>& rotations,
	std::vector<ModelMatrix>& joint_worlds)
{
	joint_worlds.clear();
	joint_worlds.reserve(joints.size());
	for (std::size_t index = 0; index < joints.size(); ++index)
	{
		MotionQuaternion rotation;
		if (index < rotations.size()) rotation = rotations[index];
		const float length_squared = rotation.x * rotation.x +
			rotation.y * rotation.y + rotation.z * rotation.z +
			rotation.w * rotation.w;
		if (length_squared > 0.0F && std::isfinite(length_squared))
		{
			const float inverse_length = 1.0F / std::sqrt(length_squared);
			rotation.x *= inverse_length;
			rotation.y *= inverse_length;
			rotation.z *= inverse_length;
			rotation.w *= inverse_length;
		}
		else
		{
			rotation = {};
		}

		const float xx = rotation.x * rotation.x;
		const float yy = rotation.y * rotation.y;
		const float zz = rotation.z * rotation.z;
		const float xy = rotation.x * rotation.y;
		const float xz = rotation.x * rotation.z;
		const float yz = rotation.y * rotation.z;
		const float xw = rotation.x * rotation.w;
		const float yw = rotation.y * rotation.w;
		const float zw = rotation.z * rotation.w;

		ModelMatrix local{};
		local.m[0][0] = 1.0F - 2.0F * (yy + zz);
		local.m[0][1] = 2.0F * (xy + zw);
		local.m[0][2] = 2.0F * (xz - yw);
		local.m[1][0] = 2.0F * (xy - zw);
		local.m[1][1] = 1.0F - 2.0F * (xx + zz);
		local.m[1][2] = 2.0F * (yz + xw);
		local.m[2][0] = 2.0F * (xz + yw);
		local.m[2][1] = 2.0F * (yz - xw);
		local.m[2][2] = 1.0F - 2.0F * (xx + yy);
		local.m[3][0] = joints[index].x;
		local.m[3][1] = joints[index].y;
		local.m[3][2] = joints[index].z;
		local.m[3][3] = 1.0F;

		const int parent = joints[index].parent;
		joint_worlds.push_back(parent >= 0 &&
			static_cast<std::size_t>(parent) < index ?
				MultiplyModelMatrices(local,
					joint_worlds[static_cast<std::size_t>(parent)]) : local);
	}
}

gs::ModelPoint gs::TransformModelPoint(const ModelMatrix& matrix,
	const ModelPoint& point)
{
	return {
		point.x * matrix.m[0][0] + point.y * matrix.m[1][0] +
			point.z * matrix.m[2][0] + matrix.m[3][0],
		point.x * matrix.m[0][1] + point.y * matrix.m[1][1] +
			point.z * matrix.m[2][1] + matrix.m[3][1],
		point.x * matrix.m[0][2] + point.y * matrix.m[1][2] +
			point.z * matrix.m[2][2] + matrix.m[3][2],
	};
}

extern "C" int GS_PC_GetModelResourceCount(void)
{
	const std::lock_guard lock(ModelMutex);
	return static_cast<int>(ModelResources.size());
}

extern "C" u_long64 GS_PC_GetModelGeneration(void)
{
	const std::lock_guard lock(ModelMutex);
	return ModelGeneration;
}

extern "C" u_int GS_PC_FindModelResourceHandle(u_int id)
{
	const std::lock_guard lock(ModelMutex);
	const auto found = std::find_if(ModelResources.begin(), ModelResources.end(),
		[id](const ModelResource& resource)
		{
			return resource.descriptor.id == id;
		});
	return found == ModelResources.end() ? 0U : found->descriptor.handle;
}

extern "C" u_int GS_PC_FindModelResourceHandleByData(const void* data)
{
	if (data == nullptr) return 0;
	const std::lock_guard lock(ModelMutex);
	const auto found = std::find_if(ModelResources.begin(), ModelResources.end(),
		[data](const ModelResource& resource)
		{
			return resource.source == data;
		});
	return found == ModelResources.end() ? 0U : found->descriptor.handle;
}

extern "C" u_int GS_PC_CheckModelResourceHandle(u_int handle, u_long64 generation)
{
	const std::lock_guard lock(ModelMutex);
	const auto found = std::find_if(ModelResources.begin(), ModelResources.end(),
		[handle, generation](const ModelResource& resource) {
			return resource.descriptor.handle == handle && resource.descriptor.generation == generation;
		});
	return found == ModelResources.end() ? 0U : handle;
}

extern "C" u_int GS_PC_GetModelResourceIdentity(const void* data, u_long64* generation)
{
	if (generation == nullptr) return 0;
	*generation = 0;
	if (data == nullptr) return 0;
	const std::lock_guard lock(ModelMutex);
	const auto found = std::find_if(ModelResources.begin(), ModelResources.end(),
		[data](const ModelResource& resource) { return resource.source == data; });
	if (found == ModelResources.end()) return 0;
	*generation = found->descriptor.generation;
	return found->descriptor.handle;
}

extern "C" int GS_PC_SampleModelFloor(u_int handle, float x, float z,
	float maximum_y, float* height)
{
	if (height == nullptr) return 0;

	const std::lock_guard lock(ModelMutex);
	const auto found = std::find_if(ModelResources.begin(), ModelResources.end(),
		[handle](const ModelResource& resource)
		{
			return resource.descriptor.handle == handle;
		});
	if (found == ModelResources.end()) return 0;

	bool sampled = false;
	float best = 0.0F;
	for (const gs::ModelMesh& mesh : found->model.meshes)
	{
		for (std::size_t index = 0; index + 2U < mesh.indices.size(); index += 3U)
		{
			const std::uint32_t first_index = mesh.indices[index];
			const std::uint32_t second_index = mesh.indices[index + 1U];
			const std::uint32_t third_index = mesh.indices[index + 2U];
			if (first_index >= mesh.vertices.size() ||
				second_index >= mesh.vertices.size() ||
				third_index >= mesh.vertices.size())
			{
				continue;
			}

			const gs::ModelVertex& first = mesh.vertices[first_index];
			const gs::ModelVertex& second = mesh.vertices[second_index];
			const gs::ModelVertex& third = mesh.vertices[third_index];
			const float denominator =
				(second.z - third.z) * (first.x - third.x) +
				(third.x - second.x) * (first.z - third.z);
			if (std::abs(denominator) <= 1.0e-5F) continue;

			const float first_weight =
				((second.z - third.z) * (x - third.x) +
					(third.x - second.x) * (z - third.z)) / denominator;
			const float second_weight =
				((third.z - first.z) * (x - third.x) +
					(first.x - third.x) * (z - third.z)) / denominator;
			const float third_weight = 1.0F - first_weight - second_weight;
			constexpr float EdgeTolerance = -1.0e-4F;
			if (first_weight < EdgeTolerance || second_weight < EdgeTolerance ||
				third_weight < EdgeTolerance)
			{
				continue;
			}

			const float candidate = first.y * first_weight +
				second.y * second_weight + third.y * third_weight;
			if (candidate > maximum_y || (sampled && candidate <= best)) continue;
			best = candidate;
			sampled = true;
		}
	}
	if (!sampled) return 0;
	*height = best;
	return 1;
}

extern "C" int GS_PC_CopyModelResourceDescriptor(int index,
	GS_PC_MODEL_RESOURCE_DESC* descriptor)
{
	if (descriptor == nullptr || index < 0) return 0;

	const std::lock_guard lock(ModelMutex);
	if (static_cast<std::size_t>(index) >= ModelResources.size()) return 0;
	*descriptor = ModelResources[static_cast<std::size_t>(index)].descriptor;
	return 1;
}

extern "C" int GS_PC_CopyModelResourceBytes(u_int handle, u_int offset,
	void* output, u_int size)
{
	if (output == nullptr) return 0;

	const std::lock_guard lock(ModelMutex);
	const auto found = std::find_if(ModelResources.begin(), ModelResources.end(),
		[handle](const ModelResource& resource)
		{
			return resource.descriptor.handle == handle;
		});
	if (found == ModelResources.end() || offset > found->bytes.size() ||
		size > found->bytes.size() - offset)
	{
		return 0;
	}
	std::memcpy(output, found->bytes.data() + offset, size);
	return 1;
}
