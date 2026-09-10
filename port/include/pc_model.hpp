#pragma once

#include "pc_model.h"
#include "pc_motion.hpp"

#include <cstdint>
#include <vector>

namespace gs
{
	struct ModelVertex
	{
		float x;
		float y;
		float z;
		float nx;
		float ny;
		float nz;
		float u;
		float v;
		std::uint32_t color;
		std::uint32_t joints[4]{};
		float weights[4]{};
	};

	struct ModelJoint
	{
		int parent = -1;
		float x = 0.0F;
		float y = 0.0F;
		float z = 0.0F;
		float bound_x = 0.0F;
		float bound_y = 0.0F;
		float bound_z = 0.0F;
	};

	struct ModelPart
	{
		std::uint32_t joint_id = 0;
		std::uint32_t flags = 0;
		int parent = -1;
		bool initially_hidden = false;
	};

	struct ModelMesh
	{
		std::uint32_t unit_index = 0;
		std::uint32_t packet_index = 0;
		std::uint32_t texture_ids[3]{};
		std::uint32_t flags = 0;
		int part_index = -1;
		std::vector<ModelVertex> vertices;
		std::vector<std::uint32_t> indices;
	};

	struct DecodedModel
	{
		GS_PC_MODEL_RESOURCE_DESC descriptor;
		float bound_min[3];
		float bound_max[3];
		std::vector<ModelPart> parts;
		std::vector<ModelJoint> joints;
		std::vector<ModelMesh> meshes;
	};

	struct ModelMatrix
	{
		float m[4][4]{};
	};

	struct ModelPoint
	{
		float x = 0.0F;
		float y = 0.0F;
		float z = 0.0F;
	};

	bool CopyDecodedModel(std::uint32_t handle, DecodedModel& model);
	bool CopyDecodedMesh(std::uint32_t handle, std::uint32_t unit_index,
		std::uint32_t packet_index, ModelMesh& mesh);
	ModelMatrix MultiplyModelMatrices(const ModelMatrix& first,
		const ModelMatrix& second);
	ModelMatrix BuildModelInstanceMatrix(float scale, float yaw,
		float x, float y, float z);
	void BuildJointWorldMatrices(const std::vector<ModelJoint>& joints,
		const std::vector<MotionQuaternion>& rotations,
		std::vector<ModelMatrix>& joint_worlds);
	ModelPoint TransformModelPoint(const ModelMatrix& matrix,
		const ModelPoint& point);
}
