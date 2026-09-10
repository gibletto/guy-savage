#ifndef GUY_SAVAGE_NATIVE_PRIM_MATERIAL_KEY_HPP
#define GUY_SAVAGE_NATIVE_PRIM_MATERIAL_KEY_HPP

#include <functional>

struct _GS_MESH_PART;

struct GS_NATIVE_PRIM_MATERIAL_KEY
{
	const _GS_MESH_PART *owner = nullptr;
	unsigned short pass = 0;

	bool empty() const
	{
		return owner == nullptr && pass == 0;
	}

	bool operator==(const GS_NATIVE_PRIM_MATERIAL_KEY &other) const
	{
		return owner == other.owner && pass == other.pass;
	}
};

struct GS_NATIVE_PRIM_MATERIAL_KEY_HASH
{
	std::size_t operator()(const GS_NATIVE_PRIM_MATERIAL_KEY &key) const
	{
		std::size_t owner = std::hash<const _GS_MESH_PART *>{}(key.owner);
		return owner ^ (std::hash<unsigned short>{}(key.pass) +
			0x9e3779b9u + (owner << 6) + (owner >> 2));
	}
};

#endif
