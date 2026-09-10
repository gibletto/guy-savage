#pragma once

/* Types the renderer's paths share: the vertex the submitter takes, the
   constant-buffer layouts, the GPU mesh and framebuffer resources, and the
   small GS helpers that go with them. */

#include "pc_graphics.h"
#include "pc_io.h"
#include "pc_runtime.h"
#include "pc_startup.h"
#include "pc_character_skin_draw.hpp"
#include "pc_render_shader.hpp"
#include "native_auto_draw.h"
#include "native_direct_packet.h"
#include "native_display.h"
#include "native_game_state.h"
#include "native_dma_bridge.h"
#include "native_evm_texture_state.h"
#include "native_evm_vertex.h"
#include "native_gs_blend.h"
#include "native_gs_framebuffer.h"
#include "native_gs_image.h"
#include "native_gs_register.h"
#include "native_gs_test.h"
#include "native_gs_transfer.h"
#include "native_model_registry.h"
#include "native_prim_texture_state.h"
#include "native_prim_material_key.hpp"
#include "native_render_buffer.h"
#include "native_static_object.h"
#include "native_static_object_math.h"
#include "native_texture_registry.h"
#include "pc_audio.h"
#include "pc_model.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>

#include "frame_clock.hpp"

extern "C" unsigned int ACT_FrameCount;

namespace gs::render
{
	
	
	constexpr UINT InitialWidth = 960;
	constexpr UINT InitialHeight = 720;
	
	
	constexpr unsigned int DirectVertexCapacity = 4096;

	constexpr unsigned int DirectVertexUploadCapacity = 131072;

	constexpr unsigned int PrimFlagFog = 0x00040000u;
	constexpr unsigned int PrimPacketBlackFog = 0x0010u;

	constexpr unsigned int ModelFlagNoFog = 0x00000004u;

	inline void ConvertPs2FogParameters( float const source[ 4 ], float output[ 4 ] )
	{
		output[ 0 ] = -source[ 0 ] / 255.0F;
		output[ 1 ] = 1.0F - source[ 1 ] / 255.0F;
		output[ 2 ] = 0.0F;
		output[ 3 ] = 1.0F;
	}

	struct DirectVertex
	{
		float position[ 4 ];
		float uv[ 2 ];
		float color[ 4 ];

		float fog = 0.0F;

		unsigned int suppressKick = 0u;
	};

	struct DecodedPrimVertex
	{
		DirectVertex vertex{};
		float view[ 3 ]{};
		unsigned short control = 0;
		bool valid = false;
	};

	constexpr unsigned int EvmJointCapacity = 512;
	struct EvmGpuVertex
	{
		float position[ 3 ];
		float normal[ 3 ];
		float uv[ 2 ];
		unsigned int joints[ 4 ];
		float weights[ 4 ];
	};

	struct EvmJointShaderConstants
	{
		float joints[ EvmJointCapacity ][ 16 ];
	};

	struct EvmInitShaderConstants
	{
		float eyePerspective[ 16 ];
	};

	struct EvmLocalShaderConstants
	{
		float lightDirection[ 16 ];
		float lightColor[ 16 ];
	};

	struct EvmDrawShaderConstants
	{
		float uvTransform[ 4 ];
		float texelOrigin[ 4 ];
		float texelSize[ 4 ];
		float polyAlpha[ 4 ];
		float shadeParam[ 4 ];
	};

	struct MdbShaderConstants
	{
		float model[ 16 ];
		float world[ 16 ];
		float perspective[ 16 ];
		float lightDirection[ 16 ];
		float lightColor[ 16 ];
		float uvTransform[ 4 ];
		float textureExtent[ 4 ];
		float texelOrigin[ 4 ];
		float texelSize[ 4 ];
		float polyAlpha[ 4 ];
	};

	static_assert( sizeof( EvmGpuVertex ) == 64 );
	static_assert( ( sizeof( EvmJointShaderConstants ) & 15u ) == 0u );
	static_assert( ( sizeof( EvmInitShaderConstants ) & 15u ) == 0u );
	static_assert( ( sizeof( EvmLocalShaderConstants ) & 15u ) == 0u );
	static_assert( ( sizeof( EvmDrawShaderConstants ) & 15u ) == 0u );
	static_assert( ( sizeof( MdbShaderConstants ) & 15u ) == 0u );

	struct EvmSmapOwnerTrace
	{
		unsigned int modelHandle = 0u;
		unsigned int modelId = 0u;
		unsigned int unitIndex = 0u;
		unsigned int packetIndex = 0u;
		unsigned long long packetCount = 0u;
		unsigned long long basePlannedCount = 0u;
		unsigned long long shadePlannedCount = 0u;
		unsigned long long baseAcceptedCount = 0u;
		unsigned long long shadeAcceptedCount = 0u;
	};

	/* What EvmRenderImmediate settles before it picks a path: which textures the
	   packet really uses, which passes it wants, and the fog and scan mask the
	   GS state implies.  The raw-stream fallback needs all of it. */
	struct EvmRenderPlan
	{
		unsigned int activeTextureMask = 0u;
		int multiTextureType = 0;
		bool diagnosticColorEvmUnits = false;
		bool smapMaterial = false;
		unsigned int evmScanMask = 0u;
		bool wantsBasePass = false;
		bool wantsTex1Pass = false;
		bool wantsShadePass = false;
		unsigned int evmPasses[ 3 ]{};
		unsigned int evmPassCount = 0u;
		EvmSmapOwnerTrace *smapOwner = nullptr;
		bool evmTexturesEnabled = false;
		float evmFogParameters[ 4 ]{};
		gs::ModelMesh const *cookedMeshPtr = nullptr;
	};

	struct EvmGpuMesh
	{
		struct Range
		{
			unsigned int packetIndex = 0;
			unsigned int firstIndex = 0;
			unsigned int indexCount = 0;
			unsigned long long vertexHash = 0u;
			unsigned long long indexHash = 0u;
		};
		ID3D11Buffer *vertices = nullptr;
		ID3D11Buffer *indices = nullptr;
		unsigned int indexCount = 0;
		unsigned int highestJointIndex = 0;
		unsigned long long vertexHash = 0u;
		unsigned long long indexHash = 0u;
		std::vector<Range> ranges;

		void Release()
		{
			if( indices != nullptr ) indices->Release();
			if( vertices != nullptr ) vertices->Release();
			indices = nullptr;
			vertices = nullptr;
			indexCount = 0;
			highestJointIndex = 0;
			vertexHash = 0u;
			indexHash = 0u;
			ranges.clear();
		}
	};

	struct MdbGpuVertex
	{
		float position[ 3 ];
		float normal[ 3 ];
		float uv[ 2 ];
	};

	struct MdbGpuMesh
	{
		struct Range
		{
			unsigned int packetIndex = 0;
			unsigned int firstIndex = 0;
			unsigned int indexCount = 0;
		};

		ID3D11Buffer *vertices = nullptr;
		ID3D11Buffer *indices = nullptr;
		unsigned int indexCount = 0;
		std::vector<Range> ranges;

		void Release()
		{
			if( indices != nullptr ) indices->Release();
			if( vertices != nullptr ) vertices->Release();
			indices = nullptr;
			vertices = nullptr;
			indexCount = 0;
			ranges.clear();
		}
	};

	static_assert( sizeof( MdbGpuVertex ) == 32 );

	/* Constant buffer b0, shared by every GS program.  Field order and size are
	   the contract with port/shaders/gs_common.hlsli: move one and the other
	   has to move with it, which is what the static_assert below is for. */
	struct DirectShaderConstants
	{
		float logicalSize[ 2 ];
		float forceRgbWhite;
		float useTexture;
		float alphaReference;
		unsigned int alphaFunction;
		unsigned int alphaSelection;
		unsigned int textureFunction;
		unsigned int textureAlpha;
		unsigned int positionMode;
		unsigned int screenFilterMode;
		unsigned int sourceContribution;
		float fogColor[ 4 ];
		float fogParameters[ 4 ];
		unsigned int useFog;
		unsigned int precomputedFog;
		unsigned int scanMask;
		unsigned int physicalHeight;
		unsigned int filterDepthTest;
		unsigned int filterDepthFunction;
		float glowBoost;
		unsigned int evmLightMode;
	};

	static_assert( sizeof( DirectShaderConstants ) == 112 );

	struct MonoShaderConstants
	{
		float colorWeighting[ 4 ];
	};

	struct DirectTextureResource
	{
		unsigned int handle = 0;
		GS_NATIVE_TEXTURE_INFO info{};
		ID3D11ShaderResourceView *view = nullptr;
	};

	struct AutoImageResource
	{
		unsigned int vramAddress64 = 0;
		unsigned int vramWidth64 = 0;
		unsigned int width = 0;
		unsigned int height = 0;
		unsigned int format = 0;
		unsigned int originX = 0;
		unsigned int originY = 0;
		unsigned int serial = 0;
		unsigned long long decodedTex0 = 0;
		std::vector<unsigned char> raw;
		ID3D11ShaderResourceView *view = nullptr;
	};

	struct FramebufferResource
	{
		ID3D11Texture2D *texture = nullptr;
		ID3D11RenderTargetView *renderView = nullptr;
		ID3D11ShaderResourceView *shaderView = nullptr;
		unsigned int logicalWidth = 0;
		unsigned int logicalHeight = 0;
		unsigned int physicalWidth = 0;
		unsigned int physicalHeight = 0;
	};

	struct FramebufferSampleResource
	{
		GS_NATIVE_FRAMEBUFFER_SAMPLE mapping{};
		ID3D11ShaderResourceView *view = nullptr;
	};

	struct PreparedDirectDraw
	{
		unsigned int vertexOffset = 0;
		unsigned int vertexCount = 0;
		D3D11_PRIMITIVE_TOPOLOGY topology =
			D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
		ID3D11ShaderResourceView *textureView = nullptr;
		ID3D11SamplerState *sampler = nullptr;
		ID3D11DepthStencilState *depthState = nullptr;
		ID3D11DepthStencilState *depthStateNoWrite = nullptr;
		ID3D11RasterizerState *rasterizerState = nullptr;
		GS_NATIVE_GS_TEST test{};
		GS_NATIVE_GS_TEST_COLOR_PASS testPasses[ 2 ]{};
		unsigned int testPassCount = 0;
		GS_NATIVE_GS_BLEND blend{};
		unsigned long long alphaRegister = 0;
		float logicalWidth = 0.0F;
		float logicalHeight = 0.0F;
		unsigned int textureFunction = 0;
		unsigned int textureColorComponent = 0;
		unsigned int screenFilterMode = 0;
		unsigned int sourceContribution = 0;
		bool textured = false;
		bool clipPosition = false;
		bool diagnosticDisableAlpha = false;
		bool diagnosticDisableTexture = false;
		bool screenFilterDepthCapture = false;
		bool fogEnabled = false;
		bool precomputedFog = false;
		unsigned int scanMask = 0;
		unsigned int physicalHeight = 1;
		bool filterDepthTest = false;
		float fogColor[ 3 ]{};
		float fogParameters[ 4 ]{};
	};

	struct PrimMaterialCache
	{
		bool valid = false;
		GS_NATIVE_PRIM_MATERIAL_KEY ownerKey{};
		unsigned long long primitive = 0;
		unsigned long long tex0 = 0;
		unsigned long long tex1 = 0;
		unsigned long long clamp = 0;
		unsigned long long alpha = 0;
		unsigned long long testValue = 0;
		unsigned int forcedTextureHandle = 0;
		unsigned int textureColorComponent = 0;
		unsigned int textureFunction = 0;
		GS_NATIVE_TEXTURE_INFO textureInfo{};
		ID3D11ShaderResourceView *textureView = nullptr;
		ID3D11SamplerState *sampler = nullptr;
		GS_NATIVE_GS_TEST test{};
		GS_NATIVE_GS_TEST_COLOR_PASS testPasses[ 2 ]{};
		unsigned int testPassCount = 0;
		GS_NATIVE_GS_BLEND blend{};
		bool textured = false;
		bool staticTexture = false;
	};

	inline bool IsIndexedAutoFormat( unsigned int format )
	{
		return format == GS_NATIVE_PSMT8 || format == GS_NATIVE_PSMT4 ||
			format == GS_NATIVE_PSMT8H || format == GS_NATIVE_PSMT4HL ||
			format == GS_NATIVE_PSMT4HH;
	}

	
	
	
	
	

	/* TEST_1 for a cut-out pass: keep the frame's depth test but force an
	   alpha test of "alpha > 1/255" so transparent texels drop out. */
	constexpr unsigned long long GsTestAlphaFields = 0xffffull;
	constexpr unsigned long long GsZbufNoWriteBit = 1ull << 32;

	inline unsigned long long CutoutAlphaTest( unsigned long long frameTest )
	{
		return ( frameTest & ~GsTestAlphaFields ) | 1ull |
			( static_cast<unsigned long long>(
				GS_NATIVE_ALPHA_TEST_GREATER ) << 1u ) | ( 1ull << 4u );
	}

}
