#pragma once

#include "character_skin.hpp"
#include "native_render_buffer.h"
#include "pc_model.hpp"

#include <array>
#include <cstddef>
#include <unordered_map>
#include <vector>

namespace gs::render
{
	/* The live player skeleton the game animates.  Every .skin joint binding
	   names a target in it, and the loader bounds targets to the same range. */
	constexpr unsigned int PlayerJointCount = 44;

	/* The model resource whose EVM packets the skin replaces.  00ed281a is one
	   of the four 44-joint "model boundary" MDC assets the decomp knows about
	   (guy-savage-decomp tools/pc_quality/cvd_loader/generate.py); only the low
	   24 bits of a resource id reach the renderer. */
	constexpr unsigned int PlayerBodyResourceId = 0x00ed281au;
	constexpr unsigned int ModelResourceIdMask = 0x00ffffffu;

	/* Skin meshes get their own corner of the EVM mesh cache.  Ordinary keys
	   are (model handle << 32 | unit << 16 | packet) and handles count up from
	   one, so no real model can reach this tag. */
	constexpr unsigned long long SkinMeshKeyBase = 0xffff000000000000ull;

	/* What one skin mesh needs back from the EVM path.  One virtual call per
	   part and per mesh, a few hundred a frame, so the indirection is free. */
	class CharacterSkinTarget
	{
	public:
		virtual ~CharacterSkinTarget() = default;

		/* The frame's joint matrices, still holding the real skeleton. */
		virtual std::vector<std::array<float, 16>> const &SkinSkeleton() const = 0;

		/* Binds a joint palette for the draws that follow. */
		virtual bool SkinUploadJoints( std::array<float, 16> const *matrices,
			std::size_t count ) = 0;

		/* Draws one skinned mesh as an alpha-tested cut-out with depth writes
		   on, blended with the texture's own ALPHA equation. */
		virtual bool SkinDrawMesh( unsigned long long key, ModelMesh const &mesh,
			GS_NATIVE_MDB_TEXTURE const &texture ) = 0;

		/* Puts the real skeleton back in the joint palette. */
		virtual bool SkinRestoreJoints() = 0;
	};

	/* Replaces the player's EVM model with a prepared .skin, and suppresses the
	   weapon models the skin carries itself.  Never throws: the render loop it
	   runs on has no handler, so a failure disables the hook for the process
	   and lets the original model draw. */
	class CharacterSkinDraw
	{
	public:
		enum class Verdict
		{
			NotHandled,	/* draw the packet the ordinary way */
			Skip,		/* the skin replaces this model; draw nothing */
			Drawn		/* the skin drew in this packet's place */
		};

		/* Loads the skin on the host thread, before the game starts, so a
		   missing file is reported once instead of on the render path. */
		bool Load();
		bool Ready() const { return ready; }

		Verdict Consume( GS_NATIVE_EVM_RENDER const &packet,
			CharacterSkinTarget &target, unsigned long long localGeneration );

	private:
		enum class Role { Other, Player, Weapon };

		Role Classify( unsigned int modelHandle );
		Verdict Disable( char const *what );

		CharacterSkin skin;
		DecodedModel player{};
		std::unordered_map<unsigned int, Role> roles;
		unsigned long long rolesGeneration = ~0ull;
		unsigned long long rolesWeapons = ~0ull;
		std::vector<std::array<float, 16>> palette;
		unsigned long long drawnGeneration = ~0ull;
		bool ready = false;
	};
}
