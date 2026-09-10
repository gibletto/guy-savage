#include "pc_character_skin_draw.hpp"

#include "character_skin.h"
#include "pc_io.h"
#include "pc_model.h"
#include "pc_runtime.h"
#include "pc_startup.h"

#include <cstdio>
#include <cstring>
#include <filesystem>

namespace gs::render
{
	bool CharacterSkinDraw::Load()
	{
		ready = false;
		if( GS_StartupOptions()->raiden == 0 ) return true;
		std::filesystem::path path;
		if( wchar_t const *overridePath = GS_EnvironmentWide(
			L"GUY_SAVAGE_CHARACTER_SKIN" ) ){
			path = overridePath;
		}else if( wchar_t const *root = GS_NativeGameDataRoot() ){
			path = std::filesystem::path( root ) / L"pc/characters/raiden.skin";
		}
		ready = !path.empty() && skin.Load( path );
		/* Name the file either way: a modder building a skin of their own has
		   no other way to tell which path answered, or which one did not. */
		if( !ready ){
			std::fprintf( stderr, "[skin] no usable character skin at %ls\n",
				path.empty() ? L"<no data root>" : path.c_str() );
			GS_StartupFailGame( "Could not load Raiden: prepare "
				"pc/characters/raiden.skin in the assets folder." );
		}else{
			std::fprintf( stderr, "[skin] loaded %zu parts from %ls\n",
				skin.parts.size(), path.c_str() );
		}
		return ready;
	}

	CharacterSkinDraw::Verdict CharacterSkinDraw::Disable( char const *what )
	{
		std::fprintf( stderr, "[skin] disabled: %s\n", what );
		ready = false;
		roles.clear();
		player.descriptor.handle = 0u;
		drawnGeneration = ~0ull;
		return Verdict::NotHandled;
	}

	CharacterSkinDraw::Role CharacterSkinDraw::Classify( unsigned int modelHandle )
	{
		/* Both the model table and the level's weapon pair are rebuilt on a
		   stage load, so either moving retires every cached classification. */
		unsigned long long const generation = GS_PC_GetModelGeneration();
		unsigned long long const weapons = GS_CharacterSkinWeaponPair();
		if( generation != rolesGeneration || weapons != rolesWeapons ){
			rolesGeneration = generation;
			rolesWeapons = weapons;
			roles.clear();
			player.descriptor.handle = 0u;
		}
		auto const cached = roles.find( modelHandle );
		if( cached != roles.end() ) return cached->second;

		Role role = Role::Other;
		int const count = GS_PC_GetModelResourceCount();
		for( int index = 0; index < count; index++ ){
			GS_PC_MODEL_RESOURCE_DESC descriptor{};
			if( !GS_PC_CopyModelResourceDescriptor( index, &descriptor ) ) continue;
			if( descriptor.handle != modelHandle ) continue;
			if( GS_CharacterSkinReplacesWeapon( descriptor.id ) ){
				role = Role::Weapon;
			}else if( ( descriptor.id & ModelResourceIdMask ) ==
				PlayerBodyResourceId ){
				role = Role::Player;
			}
			break;
		}
		roles.emplace( modelHandle, role );
		return role;
	}

	CharacterSkinDraw::Verdict CharacterSkinDraw::Consume(
		GS_NATIVE_EVM_RENDER const &packet, CharacterSkinTarget &target,
		unsigned long long localGeneration )
	{
		if( !ready ) return Verdict::NotHandled;

		Role const role = Classify( packet.model_handle );
		if( role == Role::Weapon ) return Verdict::Skip;
		if( role != Role::Player ) return Verdict::NotHandled;
		if( player.descriptor.handle != packet.model_handle &&
			!CopyDecodedModel( packet.model_handle, player ) ){
			return Verdict::NotHandled;
		}

		auto const &skeleton = target.SkinSkeleton();
		if( player.joints.size() != PlayerJointCount ||
			skeleton.size() < PlayerJointCount ) return Verdict::NotHandled;

		/* One skin draw per animation update: the game submits the player's
		   packets several times a frame, all against the same palette. */
		if( drawnGeneration == localGeneration ) return Verdict::Drawn;

		unsigned int partIndex = 0;
		for( SkinPart const &part : skin.parts ){
			palette.resize( part.joints.size() );
			for( std::size_t index = 0; index < part.joints.size(); index++ ){
				SkinJoint const &binding = part.joints[ index ];
				ModelJoint const &joint = player.joints[ binding.target ];
				ModelMatrix translation{};
				for( int axis = 0; axis < 4; axis++ ) translation.m[ axis ][ axis ] = 1.0F;
				translation.m[ 3 ][ 0 ] = joint.bound_x;
				translation.m[ 3 ][ 1 ] = joint.bound_y;
				translation.m[ 3 ][ 2 ] = joint.bound_z;
				ModelMatrix animated;
				std::memcpy( &animated, skeleton[ binding.target ].data(),
					sizeof( animated ) );
				ModelMatrix const matrix = MultiplyModelMatrices(
					MultiplyModelMatrices( binding.correction, translation ),
					animated );
				std::memcpy( palette[ index ].data(), &matrix, sizeof( matrix ) );
			}
			if( !target.SkinUploadJoints( palette.data(), palette.size() ) ){
				( void )target.SkinRestoreJoints();
				return Disable( "joint palette upload" );
			}
			unsigned int meshIndex = 0;
			for( SkinMesh const &mesh : part.meshes ){
				GS_NATIVE_MDB_TEXTURE texture{};
				if( !skin.Texture( mesh.texture, texture ) ){
					( void )target.SkinRestoreJoints();
					return Disable( "texture upload" );
				}
				unsigned long long const key = SkinMeshKeyBase |
					( static_cast<unsigned long long>( partIndex ) << 32u ) |
					meshIndex++;
				if( !target.SkinDrawMesh( key, mesh.mesh, texture ) ){
					( void )target.SkinRestoreJoints();
					return Disable( "mesh draw rejected" );
				}
			}
			partIndex++;
		}
		if( !target.SkinRestoreJoints() ) return Disable( "joint palette restore" );
		drawnGeneration = localGeneration;
		return Verdict::Drawn;
	}
}
