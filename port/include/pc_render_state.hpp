#pragma once

/* The renderer's state, partitioned by the path that owns it.  struct Renderer
   holds one of each; a method that reaches across paths has to say so. */

#include "pc_render_types.hpp"

namespace gs::render
{
	/* The window, the D3D11 device and swap chain, and the state of the host
	   frame loop.  Owned by pc_renderer_dx11.cpp. */
	struct RenderDevice
	{
		HWND window = nullptr;
		ID3D11Device *device = nullptr;
		ID3D11DeviceContext *context = nullptr;
		IDXGISwapChain *swapChain = nullptr;
		ID3D11Texture2D *backTexture = nullptr;
		ID3D11RenderTargetView *renderTarget = nullptr;
		unsigned int hostVblankCount = 0;
		bool presentSurfaceDumped = false;
		bool manualSurfaceDumpRequested = false;
		unsigned int backWidth = InitialWidth;
		unsigned int backHeight = InitialHeight;
		bool fullscreen = false;
		WINDOWPLACEMENT windowedPlacement{ sizeof( WINDOWPLACEMENT ) };
		LONG_PTR windowedStyle = WS_OVERLAPPEDWINDOW;
		UINT pendingWidth = 0;
		UINT pendingHeight = 0;
		bool hidden = false;
		bool running = true;
		HRESULT deviceRemovedReason = S_OK;
	};

	/* The GS render-target set: eight colour surfaces, two depth surfaces, and
	   which of them is bound.  Owned by pc_render_framebuffer.cpp. */
	struct FramebufferSet
	{
		ID3D11Texture2D *depthTexture = nullptr;
		ID3D11DepthStencilView *depthView = nullptr;
		ID3D11ShaderResourceView *depthShaderView = nullptr;
		ID3D11Texture2D *tempDepthTexture = nullptr;
		ID3D11DepthStencilView *tempDepthView = nullptr;
		ID3D11ShaderResourceView *tempDepthShaderView = nullptr;
		std::array<FramebufferResource,
			GS_NATIVE_FRAMEBUFFER_SURFACE_COUNT> framebuffers{};
		GS_NATIVE_FRAMEBUFFER_TARGET activeFramebuffer{
			GS_NATIVE_FRAMEBUFFER_MAIN_0,
			GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH, 512, 448
		};
		unsigned int currentMainFramebuffer = 0;
		float logicalWidth = 512.0F;
		float logicalHeight = 448.0F;
	};

	/* The GS register file and the D3D11 state objects it selects.  No geometry.
	   Owned by pc_render_gs.cpp. */
	struct GsState
	{
		ID3D11Buffer *directConstants = nullptr;
		ID3D11DepthStencilState *gsDepthStates[ 4 ][ 2 ]{};
		ID3D11RasterizerState *directRasterizer = nullptr;
		ID3D11RasterizerState *mdbCullRasterizer = nullptr;
		std::array<ID3D11BlendState *, 8192> directBlendStates{};
		std::array<ID3D11SamplerState *, 128> directSamplers{};
		unsigned long long frameTestValue = 0;
		unsigned long long frameTex1Value = 0;
		unsigned int frameFogColor = 0;
		std::array<unsigned long long, GS_NATIVE_GS_REGISTER_COUNT> gsRegisters{};
		DirectShaderConstants cachedDirectConstants{};
		bool cachedDirectConstantsValid = false;
		ID3D11BlendState *cachedBlendState = nullptr;
		float cachedBlendFactor = 0.0F;
		bool cachedBlendStateValid = false;
		GS_NATIVE_OBJ_INIT_PACKET objectState{};
		bool objectStateValid = false;
	};

	/* The immediate primitive submitter: its shaders, its vertex ring buffer, its
	   texture cache and the batch it is building.  Owned by pc_render_direct.cpp. */
	struct DirectSubmitter
	{
		ID3D11VertexShader *directVertexShader = nullptr;
		ID3D11PixelShader *directPixelShader = nullptr;
		ID3D11InputLayout *directInputLayout = nullptr;
		ID3D11Buffer *directVertexBuffer = nullptr;
		std::vector<DirectTextureResource> directTextures;
		unsigned int screenFilterModeExecuted = 0;
		unsigned int directDrawFailureReason = 0;
		std::vector<DirectVertex> directVertices;
		std::vector<DirectVertex> directOutputScratch;
		std::vector<DirectVertex> pendingPrimVertices;
		std::vector<PreparedDirectDraw> pendingPrimDraws;
		GS_NATIVE_PRIM_MATERIAL_KEY activePrimOwnerKey{};
		std::unordered_map<GS_NATIVE_PRIM_MATERIAL_KEY, PrimMaterialCache,
			GS_NATIVE_PRIM_MATERIAL_KEY_HASH> primMaterialCaches;
		std::vector<DirectVertex> transformedVertexScratch;
		unsigned int directVertexUploadCursor = 0;
	};

	/* The typed PRIM2 packet state.  Owned by pc_render_prim.cpp. */
	struct PrimConsumer
	{
		GS_NATIVE_PRIM_INIT_PACKET primInitState{};
		GS_NATIVE_PRIM_LOCAL_PARAM primLocalState{};
		bool primInitStateValid = false;
		bool primLocalStateValid = false;
		std::vector<DecodedPrimVertex> decodedPrimScratch;
	};

	/* GS local memory as the DMA paths see it, plus the automatic packet's draw
	   state.  Owned by pc_render_dmapack.cpp. */
	struct DmapackConsumer
	{
		std::vector<AutoImageResource> autoImages;
		unsigned int gsImageSerial = 0;
		GS_NATIVE_AUTO_DRAW_STATE autoDrawState{};
	};

	/* Decoded cooked meshes, keyed on model handle, unit and packet and retired by
	   model generation.  Owned by pc_render_model_cache.cpp. */
	struct ModelMeshCache
	{
		unsigned long long decodedMeshGeneration = 0;
		std::unordered_map<unsigned long long, gs::ModelMesh> decodedMeshCache;
	};

	/* Fixed-model state: the MDB program, the packet state and the GPU meshes.
	   Owned by pc_render_mdb.cpp. */
	struct MdbConsumer
	{
		ID3D11VertexShader *mdbVertexShader = nullptr;
		ID3D11InputLayout *mdbInputLayout = nullptr;
		ID3D11Buffer *mdbConstants = nullptr;
		GS_NATIVE_MDB_LOCAL_PARAM mdbLocalState{};
		GS_NATIVE_MDB_WRAP_PACKET mdbWrapState{};
		bool mdbLocalStateValid = false;
		bool mdbWrapStateValid = false;
		std::unordered_map<unsigned long long, MdbGpuMesh> mdbGpuMeshCache;
		std::unordered_map<unsigned long long, MdbGpuMesh> mdbGpuRangeMeshCache;
		std::vector<GS_NATIVE_MDB_RENDER> pendingMdbRenders;
	};

	/* Skinned-model state: the EVM program and its four constant buffers, the joint
	   palette, the GPU meshes and the coalesced-run cache.  Owned by
	   pc_render_evm.cpp. */
	struct EvmConsumer
	{
		ID3D11VertexShader *evmVertexShader = nullptr;
		ID3D11PixelShader *evmPixelShader = nullptr;
		ID3D11InputLayout *evmInputLayout = nullptr;
		ID3D11Buffer *evmJointConstants = nullptr;
		ID3D11Buffer *evmInitConstants = nullptr;
		ID3D11Buffer *evmLocalConstants = nullptr;
		ID3D11Buffer *evmDrawConstants = nullptr;
		GS_NATIVE_EVM_INIT_PACKET evmInitState{};
		GS_NATIVE_EVM_LOCAL_PARAM evmLocalState{};
		GS_NATIVE_EVM_TEXTURE_STATE evmTextureState{};
		bool evmInitStateValid = false;
		bool evmLocalStateValid = false;
		/* Counts accepted EVM_LOCAL packets: one animation update, which is
		   what a replacement skin draws against. */
		unsigned long long evmLocalGeneration = 0;
		/* Joints the EVM joint constant buffer currently holds.  Normally the
		   frame's skeleton; a replacement skin binds its own palette. */
		std::size_t boundJointCount = 0;
		std::vector<DirectVertex> transformedShadeScratch;
		std::vector<DirectVertex> shadeTriangleScratch;
		std::unordered_map<unsigned long long, EvmGpuMesh> evmGpuMeshCache;
		std::unordered_map<unsigned long long, EvmGpuMesh> evmGpuRangeMeshCache;
		std::vector<std::array<float, 16>> evmMatrices;
		std::vector<GS_NATIVE_EVM_RENDER> pendingEvmRenders;
		EvmGpuMesh *activeEvmGpuRangeMesh = nullptr;
		unsigned int activeEvmGpuRangeFirstIndex = 0u;
		unsigned int activeEvmGpuRangeIndexCount = 0u;
		bool activeEvmGpuRangeSubmitted = false;
		bool activeEvmGpuStateRun = false;
		bool evmGpuStateCacheValid = false;
		EvmDrawShaderConstants cachedEvmDrawConstants{};
		ID3D11ShaderResourceView *cachedEvmTextureView = nullptr;
		ID3D11SamplerState *cachedEvmSampler = nullptr;
		ID3D11DepthStencilState *cachedEvmDepthState = nullptr;
		ID3D11RasterizerState *cachedEvmRasterizer = nullptr;
	};

	/* The mono post effect and the palette it samples.  Owned by pc_render_fx.cpp. */
	struct PostFx
	{
		ID3D11PixelShader *monoPixelShader = nullptr;
		ID3D11Buffer *monoConstants = nullptr;
		ID3D11Texture2D *monoPaletteTexture = nullptr;
		ID3D11ShaderResourceView *monoPaletteView = nullptr;
		ID3D11SamplerState *monoSourceSampler = nullptr;
		ID3D11SamplerState *monoPaletteSampler = nullptr;
	};

	/* Which render command is executing: the submitter reads it to decide how to
	   batch, and the census to attribute its counters.  Owned by
	   pc_render_commands.cpp. */
	struct FrameConsumer
	{
		unsigned int activeRenderCommandId = std::numeric_limits<unsigned int>::max();
	};

	/* Every opt-in switch, read once at construction rather than per draw.
	   GS_Environment answers NULL for all of these unless the build defines
	   GS_ENABLE_DIAGNOSTICS, so a shipping build reads them all as off. */
	struct RenderDiagnostics
	{
		bool disableAlphaDiagnostic = GS_Environment(
			"GS_DIAG_DISABLE_ALPHA" ) != nullptr;
		bool disableDepthDiagnostic = GS_Environment(
			"GS_DIAG_DISABLE_DEPTH" ) != nullptr;
		bool disableTextureDiagnostic = GS_Environment(
			"GS_DIAG_DISABLE_TEXTURE" ) != nullptr;
		bool disableCullDiagnostic = GS_Environment(
			"GS_DIAG_DISABLE_CULL" ) != nullptr;
		bool disableEvmShadeDiagnostic = GS_Environment(
			"GS_DIAG_DISABLE_EVM_SHADE" ) != nullptr;
		bool disableEvmBaseDiagnostic = GS_Environment(
			"GS_DIAG_DISABLE_EVM_BASE" ) != nullptr;
		bool rawEvmTextureDiagnostic = GS_Environment(
			"GS_DIAG_RAW_EVM_TEXTURE" ) != nullptr;
		bool evmUvDiagnostic = GS_Environment(
			"GS_DIAG_EVM_UV" ) != nullptr;
		bool disablePrimBatch = GS_Environment(
			"GS_DISABLE_PRIM_BATCH" ) != nullptr;
		bool disablePrimMaterialCache = GS_Environment(
			"GS_DISABLE_PRIM_MATERIAL_CACHE" ) != nullptr;
		bool diagnosticSkipPrim = GS_Environment(
			"GS_DIAG_SKIP_PRIM" ) != nullptr;
		char const *skipPrimTextureHandle = GS_Environment(
			"GS_DIAG_SKIP_PRIM_TEXTURE_HANDLE" );
		bool tracePrimEnabled = GS_Environment( "GS_TRACE_PRIM" ) != nullptr;
		bool tracePrimOutliersEnabled = GS_Environment(
			"GS_TRACE_PRIM_OUTLIERS" ) != nullptr;
		bool traceNoSubmissionEnabled = GS_Environment(
			"GS_TRACE_NO_SUBMISSION" ) != nullptr;
		char const *tracePrimFrame = GS_Environment( "GS_TRACE_PRIM_FRAME" );
		char const *tracePrimTextureHandle = GS_Environment(
			"GS_TRACE_PRIM_TEXTURE_HANDLE" );
		bool traceCommandTimingEnabled = GS_Environment(
			"GS_TRACE_COMMAND_TIMING" ) != nullptr;
		bool traceEvmEnabled = GS_Environment( "GS_TRACE_EVM" ) != nullptr;
		char const *traceEvmFrame = GS_Environment( "GS_TRACE_EVM_FRAME" );
		/* Character overbright dial: GS_GLOW_BOOST env, cycled live with G. */
		float glowBoost = []() {
			char const *value = GS_Environment( "GS_GLOW_BOOST" );
			if( value == nullptr || value[ 0 ] == '\0' ) return 1.0F;
			float const parsed = static_cast<float>( std::strtod( value, nullptr ) );
			return parsed > 0.0F ? parsed : 1.0F;
		}();
		/* Experiment: light EVM models with all four PS2 light columns
		   (column 3 = camera-relative EFG) instead of forcing weight 4 to 1. */
		unsigned int evmLightMode =
			( GS_Environment( "GS_EVM_4TH_WEIGHT" ) != nullptr ? 1u : 0u ) |
			( GS_Environment( "GS_EVM_TFX" ) != nullptr ? 2u : 0u );
		char const *traceEvmColorModel = GS_Environment(
			"GS_TRACE_EVM_COLOR_MODEL" );
		char const *traceSmapOwnerFrame = GS_Environment(
			"GS_TRACE_SMAP_OWNERS_FRAME" );
		bool traceSmapOwnersEnabled = GS_Environment(
			"GS_TRACE_SMAP_OWNERS" ) != nullptr;
		bool traceEvmTrianglePointEnabled = GS_Environment(
			"GS_TRACE_EVM_TRIANGLE_POINT" ) != nullptr;
		bool disableEvmGpu = GS_Environment( "GS_DISABLE_EVM_GPU" ) != nullptr;
		bool traceEvmCompare = GS_Environment(
			"GS_TRACE_EVM_COMPARE" ) != nullptr;
		bool enableEvmGpuStateCache = GS_Environment(
			"GS_ENABLE_EVM_GPU_STATE_CACHE" ) != nullptr;
		bool disableEvmGpuStateCache = GS_Environment(
			"GS_DISABLE_EVM_GPU_STATE_CACHE" ) != nullptr;
		bool traceEvmRange = GS_Environment(
			"GS_TRACE_EVM_RANGE" ) != nullptr;
		bool disableEvmRangeGpu = GS_Environment(
			"GS_DISABLE_EVM_RANGE_GPU" ) != nullptr;
		bool dumpEvmRange = GS_Environment(
			"GS_DUMP_EVM_RANGE" ) != nullptr;
		char const *skipEvmModel = GS_Environment( "GS_DIAG_SKIP_EVM_MODEL" );
		char const *skipEvmUnit = GS_Environment( "GS_DIAG_SKIP_EVM_UNIT" );
		char const *skipEvmPacket = GS_Environment( "GS_DIAG_SKIP_EVM_PACKET" );
		char const *colorEvmUnitsModel = GS_Environment(
			"GS_DIAG_COLOR_EVM_UNITS_MODEL" );
		char const *evmRangeProbeModel = GS_Environment(
			"GS_EVM_RANGE_PROBE_MODEL" );
		char const *evmRangeProbeUnit = GS_Environment(
			"GS_EVM_RANGE_PROBE_UNIT" );
		char const *evmRangeProbePacket = GS_Environment(
			"GS_EVM_RANGE_PROBE_PACKET" );
		char const *evmRangeProbeFrame = GS_Environment(
			"GS_EVM_RANGE_PROBE_FRAME" );
		char const *evmRangeProbeCount = GS_Environment(
			"GS_EVM_RANGE_PROBE_COUNT" );
	};

	/* Counters and trace bookkeeping.  Read by pc_render_trace.cpp, incremented
	   wherever the work happens. */
	struct RenderStats
	{
		std::array<bool, GS_RCMD_END_DEFAULT_COMMANDS + 1> reported{};
		bool reportedUnknown = false;
		unsigned int directDmaTraceCount = 0;
		unsigned long long primRenderCount = 0;
		unsigned long long primSubmittedCount = 0;
		unsigned long long primVertexCount = 0;
		std::array<unsigned long long, 8> primRejectCount{};
		std::array<unsigned long long, 5> primNoSubmitCount{};
		unsigned int mdbTraceFrame = ~0u;
		unsigned long long mdbLocalCount = 0;
		unsigned long long mdbWrapCount = 0;
		unsigned long long mdbRenderCount = 0;
		unsigned long long mdbSubmittedCount = 0;
		unsigned long long mdbTriangleCount = 0;
		unsigned long long mdbVertexCount = 0;
		unsigned long long mdbViewportVertexCount = 0;
		std::array<unsigned long long, 8> mdbRejectCount{};
		std::array<unsigned long long, 4> mdbNoSubmitCount{};
		unsigned long long evmInitCount = 0;
		unsigned long long evmLocalCount = 0;
		unsigned long long evmLocalRejectCount = 0;
		unsigned long long evmRenderCount = 0;
		unsigned long long evmRenderAcceptedCount = 0;
		unsigned long long evmFirstPassCount = 0;
		unsigned long long evmTex1PassCount = 0;
		unsigned long long evmShadePassCount = 0;
		unsigned long long evmTriangleCount = 0;
		unsigned long long evmVertexCount = 0;
		unsigned long long evmStreamByteCount = 0;
		unsigned long long evmLiveColorPacketCount = 0;
		unsigned long long evmTextureCount = 0;
		unsigned int smapOwnerTraceFrame = ~0u;
		std::unordered_map<unsigned long long, EvmSmapOwnerTrace>
			smapOwnerTrace;
		unsigned long long autoPacketCount = 0;
		unsigned long long autoRejectedPacketCount = 0;
		unsigned long long autoDrawCount = 0;
		unsigned long long autoUnsupportedCount = 0;
		unsigned long long monoCommandCount = 0;
		unsigned long long monoRejectedCount = 0;
		unsigned int monoSurfaceTraceFrame = ~0u;
		bool monoSurfaceDumped = false;
		std::array<unsigned long long, 30> autoOpcodeCount{};
		unsigned int autoTraceFrame = ~0u;
		std::array<unsigned long long,
			GS_NATIVE_FRAMEBUFFER_SURFACE_COUNT> framebufferBindCount{};
		std::array<unsigned long long,
			GS_NATIVE_FRAMEBUFFER_SURFACE_COUNT> framebufferSampleCount{};
		unsigned long long framebufferSampleRejectCount = 0;
		std::array<unsigned long long, 2> mainFramebufferAcquireCount{};
		unsigned int framebufferTraceFrame = ~0u;
		bool commandOrderTraceComplete = false;
		static constexpr unsigned int DmaProducerCount = 20;
		std::array<unsigned long long, DmaProducerCount> directProducerTaskCount{};
		std::array<unsigned long long, DmaProducerCount> directProducerAcceptedCount{};
		std::array<unsigned long long, DmaProducerCount> directProducerTypedReplacementCount{};
		std::array<unsigned long long, DmaProducerCount> directProducerPartialVertexCount{};
		std::array<unsigned long long, DmaProducerCount> directProducerBytes{};
		std::array<unsigned long long, DmaProducerCount> directProducerVifDirectCount{};
		std::array<bool, DmaProducerCount> directProducerMixedReported{};
		unsigned int dmaCensusTraceFrame = ~0u;
		unsigned long long staticObjectValidatedCount = 0u;
		unsigned long long staticObjectRejectedCount = 0u;
		unsigned long long staticObjectSubmittedCount = 0u;
		unsigned long long staticObjectDrawRejectedCount = 0u;
		unsigned long long staticObjectTriangleCount = 0u;
		unsigned long long staticObjectVertexCount = 0u;
		bool staticObjectPayloadDumped = false;
		unsigned int staticObjectTraceCount = 0u;
		unsigned int staticObjectDmaTraceCount = 0u;
		unsigned int staticObjectCensusCount = 0u;
		unsigned int staticObjectCensusTraceFrame = ~0u;
		unsigned int staticObjectLastCaptureFrame = ~0u;
		std::array<unsigned long long, 8> evmRenderRejectCount{};
		static constexpr unsigned int RenderCommandCensusCapacity = 128u;
		std::array<unsigned long long, RenderCommandCensusCapacity>
			renderCommandCount{};
		std::array<unsigned long long, RenderCommandCensusCapacity>
			renderCommandTimeNs{};
		std::array<unsigned long long, RenderCommandCensusCapacity>
			renderCommandTimedCount{};
		std::array<unsigned long long, RenderCommandCensusCapacity>
			directVertexUploadMapCount{};
		std::array<unsigned long long, RenderCommandCensusCapacity>
			directVertexUploadVertexCount{};
		bool directVertexUploadCensus = false;
		unsigned long long evmFlushTimeNs = 0u;
		unsigned long long evmFlushTimedCount = 0u;
		unsigned long long evmGpuMaterialTimeNs = 0u;
		unsigned long long evmGpuUpdateTimeNs = 0u;
		unsigned long long evmGpuBindTimeNs = 0u;
		unsigned long long evmGpuDrawTimeNs = 0u;
		unsigned long long evmGpuProfileCount = 0u;
		unsigned long long mdbFlushTimeNs = 0u;
		unsigned long long mdbFlushTimedCount = 0u;
		unsigned long long mdbRangeDrawCount = 0u;
		unsigned long long mdbRangePacketCount = 0u;
		unsigned long long primDecodeTimeNs = 0u;
		unsigned long long primStateTimeNs = 0u;
		unsigned long long primPrepareTimeNs = 0u;
		unsigned long long primProfileCount = 0u;
		unsigned long long primMaterialCacheHitCount = 0u;
		unsigned long long primMaterialCacheMissCount = 0u;
		unsigned long long evmDrawConstantsUploadCount = 0u;
		unsigned long long evmDrawConstantsReuseCount = 0u;
		unsigned long long evmPipelineBindCount = 0u;
		unsigned long long evmPipelineReuseCount = 0u;
		float mdbMinX = std::numeric_limits<float>::max();
		float mdbMinY = std::numeric_limits<float>::max();
		float mdbMaxX = -std::numeric_limits<float>::max();
		float mdbMaxY = -std::numeric_limits<float>::max();
	};

}
