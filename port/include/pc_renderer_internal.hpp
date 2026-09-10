#pragma once

/* struct Renderer: the sub-objects above, plus the methods that drive them.
   The methods live beside the state they mostly touch, one file per command
   family.  Only those files include this. */

#include "pc_render_state.hpp"

namespace gs::render
{
	struct Renderer : CharacterSkinTarget
	{
		RenderDevice dev;
		FramebufferSet targets;
		GsState gsState;
		DirectSubmitter direct;
		PrimConsumer prim;
		DmapackConsumer dmapack;
		ModelMeshCache meshes;
		MdbConsumer mdb;
		EvmConsumer evm;
		PostFx postFx;
		FrameConsumer frame;
		RenderDiagnostics diag;
		RenderStats counters;
		CharacterSkinDraw characterSkin;

		void ReleaseDirectPipeline();
		bool InitializeMonoPipeline();
		bool InitializeDirectPipeline();
		bool UploadDirectVertices( DirectVertex const *vertices,
			unsigned int count, unsigned int *baseVertex );
		void SetDirectConstants( DirectShaderConstants const &constants );
		void BindDirectBlend( ID3D11BlendState *state, float fixedFactor );
		gs::ModelMesh const *FindDecodedMesh( unsigned int modelHandle,
			unsigned int unitIndex, unsigned int packetIndex );
		static unsigned long long HashEvmBytes( void const *data, std::size_t size );
		EvmGpuMesh *FindEvmGpuMesh( unsigned long long key,
			gs::ModelMesh const &mesh );
		EvmGpuMesh *FindEvmGpuRangeMesh( unsigned int modelHandle,
			unsigned int unitIndex );
		bool FindEvmGpuRange( unsigned int modelHandle, unsigned int unitIndex,
			unsigned int firstPacket, unsigned int packetCount,
			EvmGpuMesh **meshOutput, unsigned int *firstIndexOutput,
			unsigned int *indexCountOutput );
		ID3D11DepthStencilState *GsDepthState( GS_NATIVE_GS_TEST const &test,
			bool writeDepth ) const;
		ID3D11DepthStencilState *GsAlwaysDepthState( bool writeDepth = false ) const;
		bool DrawEvmGpuMesh( unsigned long long meshKey,
			gs::ModelMesh const &sourceMesh,
			GS_NATIVE_MDB_TEXTURE const &passTexture, unsigned long long passTex0,
			bool texturesEnabled, bool generatedShadeUv, bool opaqueSmap,
			unsigned int drawMode, bool cullCounterClockwise,
			float const fogParameters[ 4 ], unsigned int fogColor,
			unsigned int scanMask, EvmGpuMesh *rangeMesh = nullptr,
			unsigned int rangeFirstIndex = 0u, unsigned int rangeIndexCount = 0u );
		MdbGpuMesh *FindMdbGpuMesh( unsigned long long key,
			gs::ModelMesh const &mesh );
		MdbGpuMesh *FindMdbGpuRangeMesh( unsigned int modelHandle,
			unsigned int unitIndex );
		bool FindMdbGpuRange( unsigned int modelHandle, unsigned int unitIndex,
			unsigned int firstPacket, unsigned int packetCount,
			MdbGpuMesh **meshOutput, unsigned int *firstIndexOutput,
			unsigned int *indexCountOutput );
		bool DrawMdbGpuMesh( unsigned long long meshKey,
			gs::ModelMesh const &sourceMesh,
			GS_NATIVE_MDB_TEXTURE const &passTexture, unsigned long long passTex0,
			bool cullCounterClockwise, bool fogEnabled,
			float const fogParameters[ 4 ], unsigned int fogColor,
			MdbGpuMesh *rangeMesh = nullptr, unsigned int rangeFirstIndex = 0u,
			unsigned int rangeIndexCount = 0u );
		static unsigned int ScaleFramebufferDimension( unsigned int output,
			unsigned int logical, unsigned int logicalBase );
		void ReleaseFramebufferResources();
		bool CreateColorFramebuffer( GS_NATIVE_FRAMEBUFFER_SURFACE surface,
			unsigned int width, unsigned int height );
		bool CreateDepthFramebuffer( ID3D11Texture2D **texture,
			ID3D11DepthStencilView **depth, ID3D11ShaderResourceView **shader );
		bool CreateFramebufferResources();
		FramebufferResource *ColorFramebuffer(
			GS_NATIVE_FRAMEBUFFER_SURFACE surface );
		void TraceColorSurface( char const *label,
			FramebufferResource const *surface );
		void DumpColorSurface( char const *label,
			FramebufferResource const *surface );
		void TraceSceneLists();
		ID3D11ShaderResourceView *FramebufferShaderView(
			GS_NATIVE_FRAMEBUFFER_SURFACE surface );
		bool ResolveFramebufferSample( unsigned long long tex0,
			int frameTexturePage, FramebufferSampleResource *resolved );
		bool BindFramebufferTarget( GS_NATIVE_FRAMEBUFFER_TARGET const &target );
		bool CopyCurrentFramebufferToBackbuffer();
		void ReleaseRenderTarget();
		bool CreateRenderTarget();
		bool Resize( UINT width, UINT height );
		void ToggleFullscreen();
		/* A removed device fails every Map and Create silently, so the
		   consumers would only tick reject counters while the loop spun.
		   Re-creating a DX11 device would mean rebuilding every cached mesh,
		   texture and state object: report it and stop instead. */
		bool DeviceLost( HRESULT result );
		bool CheckDeviceRemoved();
		void ReportDeviceRemoved();
		void Shutdown();
		void ReportUnsupported( unsigned int id );
		void SetViewport( GS_NATIVE_SET_VIEWPORT const *packet );
		void ClearViewport( GS_NATIVE_CLEAR_VIEWPORT const *packet );
		void FrameInit( GS_NATIVE_FRAME_INIT_PACKET const *packet );
		void ObjectInit( GS_NATIVE_OBJ_INIT_PACKET const *packet );
		void PrimInit( GS_NATIVE_PRIM_INIT_PACKET const *packet );
		void PrimLocal( GS_NATIVE_PRIM_LOCAL_PARAM const *packet );
		static unsigned short ReadPrimUShort( unsigned char const *source );
		static short ReadPrimShort( unsigned char const *source );
		static bool PrimBlendUsesSourceAlpha( unsigned long long alpha );
		bool PrimRender( GS_NATIVE_PRIM_RENDER_PACKET const *packet );
		void MdbLocal( GS_NATIVE_MDB_LOCAL_PARAM const *packet );
		void EvmInit( GS_NATIVE_EVM_INIT_PACKET const *packet );
		void EvmLocal( GS_NATIVE_EVM_LOCAL_PARAM const *packet );
		EvmSmapOwnerTrace *TraceEvmSmapOwner( GS_NATIVE_EVM_RENDER const *packet,
			bool smapMaterial, bool wantsBasePass, bool wantsShadePass );
		void TraceSmapOwners();
		bool RejectEvm( GS_NATIVE_EVM_RENDER const *packet, unsigned int reason );
		bool EvmRenderImmediate( GS_NATIVE_EVM_RENDER const *packet );
		bool EvmRenderStream( GS_NATIVE_EVM_RENDER const *packet,
			EvmRenderPlan const &plan );
		bool SameEvmSourceRun( GS_NATIVE_EVM_RENDER const &first,
			GS_NATIVE_EVM_RENDER const &next, unsigned int expectedPacket );
		bool EvmRender( GS_NATIVE_EVM_RENDER const *packet );
		bool IsEvmRangeProbe( GS_NATIVE_EVM_RENDER const &packet,
			std::size_t packetCount );
		/* --- gs::render::CharacterSkinTarget --------------------------- */
		std::vector<std::array<float, 16>> const &SkinSkeleton() const override;
		bool SkinUploadJoints( std::array<float, 16> const *matrices,
			std::size_t count )override;
		bool SkinRestoreJoints() override;
		bool SkinDrawMesh( unsigned long long key, gs::ModelMesh const &mesh,
			GS_NATIVE_MDB_TEXTURE const &texture )override;
		void FlushPendingEvmRenders();
		void MdbWrap( GS_NATIVE_MDB_WRAP_PACKET const *packet );
		static void TransformMdbPoint( float const matrix[ 4 ][ 4 ],
			float const input[ 4 ], float output[ 4 ] );
		static std::int16_t ReadMdbShort( unsigned char const *source );
		bool MdbRenderImmediate( GS_NATIVE_MDB_RENDER const *packet,
			MdbGpuMesh *rangeMesh = nullptr, unsigned int rangeFirstIndex = 0u,
			unsigned int rangeIndexCount = 0u, bool *rangeSubmitted = nullptr );
		bool SameMdbSourceRun( GS_NATIVE_MDB_RENDER const &first,
			GS_NATIVE_MDB_RENDER const &next, unsigned int expectedPacket );
		bool MdbRender( GS_NATIVE_MDB_RENDER const *packet );
		void FlushPendingMdbRenders();
		void TraceMdbState();
		void TraceNoSubmissionSummary();
		void TraceAutoState();
		void TraceFramebufferState();
		void TraceDmaCensus();
		bool StaticRuntimeTraceThisFrame() const;
		unsigned int StaticRuntimeTraceLimit() const;
		void TraceStaticObjectInit( unsigned int ordinal );
		void DumpStaticObjectPayload(
			GS_NATIVE_STATIC_OBJECT_AN_VERTEX_BLOCK_VIEW const &view,
			unsigned int ordinal );
		bool ConsumeStaticObjectCapture(
			GS_NATIVE_STATIC_OBJECT_COMMAND const *command, unsigned int ordinal );
		void TraceStaticObjectRawDma( GS_NATIVE_DMA_TASK_COMMAND const *task,
			unsigned int ordinal );
		void TraceStaticObjectCensus();
		DirectVertex MakeDirectVertex( unsigned long long position,
			bool suppressKick = false ) const;
		static D3D11_BLEND DirectBlendFactor( unsigned char factor );
		static D3D11_BLEND_OP DirectBlendOperation( unsigned char operation );
		DirectTextureResource *GetDirectTexture( unsigned int handle );
		static int DirectSamplerIndex( unsigned long long clamp,
			unsigned long long tex1 );
		ID3D11SamplerState *GetDirectSampler( int index );
		bool SetDirectBlend( GS_NATIVE_GS_BLEND_PASS const &pass,
			unsigned long long alpha, unsigned int passIndex, float fixedFactor,
			bool writeColor, bool writeAlpha, bool premultiplySource = false );
		bool ExecutePreparedDirectDraw( PreparedDirectDraw const &draw,
			unsigned int baseVertex );
		bool FlushPendingPrimDraws();
		bool DrawDirectVertices( bool executeDraw,
			unsigned int forcedTextureHandle = 0, bool modelDepth = false,
			bool depthWrite = true, bool clipPosition = false,
			bool cullCounterClockwise = false, bool useFog = false,
			float const *fogParameters = nullptr, unsigned int fogColor = 0u,
			unsigned int scanMask = 0u,
			unsigned int maximumVertexCount = DirectVertexCapacity,
			bool precomputedFog = false );
		bool PostFxMono( GS_NATIVE_POSTFX_MONO const *packet );
		AutoImageResource *FindGsImage( unsigned long long tex0, float u, float v );
		AutoImageResource *FindGsPalette( unsigned long long tex0 );
		bool CreateAutoImageView( AutoImageResource &image,
			unsigned long long tex0 );
		bool EnsureAutoImageView( AutoImageResource &image,
			unsigned long long tex0 );
		bool ApplyDynamicTexture( void const *payload, unsigned int qwords );
		bool StoreGsImage( GS_NATIVE_GS_TRANSFER const &transfer,
			void const *data, unsigned int qwords );
		bool DrawAutoBatch( GS_NATIVE_AUTO_DRAW_BATCH const *batch );
		bool UploadAutoImage( GS_NATIVE_AUTO_DRAW_IMAGE const *image );
		void SetAutoViewport( int x, int y, int width, int height );
		struct AutoExecuteContext
		{
			Renderer *host;
			bool drawFailed;
		};
		static void AutoDraw( void *user, GS_NATIVE_AUTO_DRAW_BATCH const *batch );
		static void AutoViewport( void *user, int x, int y, int width, int height );
		static void AutoImage( void *user, GS_NATIVE_AUTO_DRAW_IMAGE const *image );
		static void AutoRenderBuffer( void *user, int page );
		bool DecodeAutoPacket( GS_NATIVE_RENDER_DMAPACK const *packet,
			GS_NATIVE_AUTO_DRAW_STATS *stats );
		struct DirectDecodeContext
		{
			Renderer *host;
			bool sawVertices;
			bool drawFailed;
			bool executeDraw;
			unsigned int failureReason;
			unsigned int failureVertexCount;
			unsigned long long failurePrimitive;
			unsigned long long failureTex0;
			unsigned long long failureTex1;
			unsigned long long failureClamp;
			unsigned long long failureAlpha;
			unsigned long long failureTest;
			float failureU;
			float failureV;
			bool traceFrameFeedback;
			unsigned int frameFeedbackDraw;
		};
		static bool FlushDirect( DirectDecodeContext *decode );
		static bool IsVertexRegister( unsigned int descriptor );
		static void DirectGifBegin( void *user, GS_NATIVE_GIF_TAG const *tag );
		static void StoreDirectRegister( DirectDecodeContext *decode,
			unsigned int target, unsigned long long value, bool packedAdc = false );
		static void DirectPackedRegister( void *user, unsigned int descriptor,
			unsigned long long const value[ 2 ] );
		static void DirectRegisterList( void *user, unsigned int descriptor,
			unsigned long long value );
		static void DirectDynamicTexture( void *user, void const *data,
			unsigned int qwords );
		static void DirectImage( void *user, void const *data, unsigned int qwords );
		bool DecodeDirectPacket( GS_NATIVE_RENDER_DMAPACK const *packet,
			GS_NATIVE_DIRECT_STATS *stats, bool executeDraw, bool *sawVertices,
			bool *drawComplete );
		void TraceNormalizedDmaTags( GS_NATIVE_DMA_TASK_COMMAND const *task );
		bool ConsumeNextFrame();
		bool Initialize( HINSTANCE instance );
		int Run();
		static LRESULT CALLBACK WindowProcedure( HWND window, UINT message,
			WPARAM wparam, LPARAM lparam );
	};
}
