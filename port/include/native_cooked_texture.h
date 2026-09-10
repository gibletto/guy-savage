#ifndef GUY_SAVAGE_NATIVE_COOKED_TEXTURE_H
#define GUY_SAVAGE_NATIVE_COOKED_TEXTURE_H

#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace gs::native
{
	struct CookedTextureImage
	{
		std::uint32_t width = 0;
		std::uint32_t height = 0;
		std::vector<std::uint8_t> bgra;
	};

	bool DecodeCookedTexture( std::span<std::uint8_t const> bytes,
		CookedTextureImage &image );

	bool LoadCookedTexture( std::filesystem::path const &path,
		CookedTextureImage &image );

	std::filesystem::path CookedTexturePath(
		std::filesystem::path const &root, std::uint32_t triId,
		std::uint32_t textureId );
}

#endif
