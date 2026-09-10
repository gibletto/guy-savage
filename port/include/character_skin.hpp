#pragma once

#include "pc_model.hpp"
#include "native_render_buffer.h"
#include <array>
#include <filesystem>

namespace gs
{
	/* The live player skeleton every .skin binding targets. */
	constexpr unsigned int PlayerJointCount = 44;

	struct SkinJoint
	{
		unsigned int target;
		ModelMatrix correction;
	};

	struct SkinMesh
	{
		ModelMesh mesh;
		unsigned int texture;
	};

	struct SkinPart
	{
		std::vector<SkinJoint> joints;
		std::vector<SkinMesh> meshes;
	};

	struct SkinTexture
	{
		unsigned int width, height, handle = 0;
		std::vector<unsigned char> pixels;
	};

	class CharacterSkin
	{
	public:
		bool Load( std::filesystem::path const &path );
		bool Texture( unsigned int index, GS_NATIVE_MDB_TEXTURE &texture );
		std::vector<SkinPart> parts;

	private:
		std::vector<SkinTexture> textures;
	};
}
