/* The host: the window and its message loop, the D3D11 device and swap
   chain, the vblank-paced frame loop and the startup handshake with the game
   thread. */

#include "pc_renderer_internal.hpp"
#include "pc_renderer.h"

namespace
{
	constexpr wchar_t WindowClassName[] = L"GuySavageWindow";

	constexpr wchar_t WindowTitle[] = L"Guy Savage";

	// How long the host will hold a frame back for the game thread before
	// giving up on it, so a thread that has stopped taking frames at all
	// (start-up, shutdown, a hang) cannot stall the host for good.
	constexpr unsigned int GameFrameWaitSliceMs = 8;

	constexpr unsigned int GameFrameWaitLimitMs = 96;

	std::mutex StartupMutex;

	std::condition_variable StartupCondition;

	bool StartupComplete;

	bool StartupSucceeded;

	std::thread HostThread;
}

namespace gs::render
{
	void Renderer::ReleaseDirectPipeline()
	{
		for( auto &entry : evm.evmGpuMeshCache ) entry.second.Release();
		evm.evmGpuMeshCache.clear();
		for( auto &entry : evm.evmGpuRangeMeshCache ) entry.second.Release();
		evm.evmGpuRangeMeshCache.clear();
		for( auto &entry : mdb.mdbGpuMeshCache ) entry.second.Release();
		mdb.mdbGpuMeshCache.clear();
		for( auto &entry : mdb.mdbGpuRangeMeshCache ) entry.second.Release();
		mdb.mdbGpuRangeMeshCache.clear();
		meshes.decodedMeshCache.clear();
		if( mdb.mdbConstants != nullptr ) mdb.mdbConstants->Release();
		if( evm.evmDrawConstants != nullptr ) evm.evmDrawConstants->Release();
		if( evm.evmLocalConstants != nullptr ) evm.evmLocalConstants->Release();
		if( evm.evmInitConstants != nullptr ) evm.evmInitConstants->Release();
		if( evm.evmJointConstants != nullptr ) evm.evmJointConstants->Release();
		if( evm.evmInputLayout != nullptr ) evm.evmInputLayout->Release();
		if( mdb.mdbInputLayout != nullptr ) mdb.mdbInputLayout->Release();
		if( evm.evmVertexShader != nullptr ) evm.evmVertexShader->Release();
		if( evm.evmPixelShader != nullptr ) evm.evmPixelShader->Release();
		if( mdb.mdbVertexShader != nullptr ) mdb.mdbVertexShader->Release();
		if( postFx.monoPaletteSampler != nullptr ) postFx.monoPaletteSampler->Release();
		if( postFx.monoSourceSampler != nullptr ) postFx.monoSourceSampler->Release();
		if( postFx.monoPaletteView != nullptr ) postFx.monoPaletteView->Release();
		if( postFx.monoPaletteTexture != nullptr ) postFx.monoPaletteTexture->Release();
		if( postFx.monoConstants != nullptr ) postFx.monoConstants->Release();
		if( postFx.monoPixelShader != nullptr ) postFx.monoPixelShader->Release();
		postFx.monoPaletteSampler = nullptr;
		mdb.mdbConstants = nullptr;
		evm.evmDrawConstants = nullptr;
		evm.evmLocalConstants = nullptr;
		evm.evmInitConstants = nullptr;
		evm.evmJointConstants = nullptr;
		evm.evmInputLayout = nullptr;
		mdb.mdbInputLayout = nullptr;
		evm.evmVertexShader = nullptr;
		evm.evmPixelShader = nullptr;
		mdb.mdbVertexShader = nullptr;
		postFx.monoSourceSampler = nullptr;
		postFx.monoPaletteView = nullptr;
		postFx.monoPaletteTexture = nullptr;
		postFx.monoConstants = nullptr;
		postFx.monoPixelShader = nullptr;
		for( AutoImageResource &image : dmapack.autoImages ){
			if( image.view != nullptr ) image.view->Release();
			image.view = nullptr;
		}
		dmapack.autoImages.clear();
		for( DirectTextureResource &texture : direct.directTextures ){
			if( texture.view != nullptr ) texture.view->Release();
			texture.view = nullptr;
		}
		direct.directTextures.clear();
		for( ID3D11SamplerState *&sampler : gsState.directSamplers ){
			if( sampler != nullptr ) sampler->Release();
			sampler = nullptr;
		}
		for( ID3D11BlendState *&blendState : gsState.directBlendStates ){
			if( blendState != nullptr ) blendState->Release();
			blendState = nullptr;
		}
		if( gsState.directRasterizer != nullptr ) gsState.directRasterizer->Release();
		if( gsState.mdbCullRasterizer != nullptr ) gsState.mdbCullRasterizer->Release();
		for( auto &functions : gsState.gsDepthStates ){
			for( ID3D11DepthStencilState *&state : functions ){
				if( state != nullptr ) state->Release();
				state = nullptr;
			}
		}
		if( gsState.directConstants != nullptr ) gsState.directConstants->Release();
		if( direct.directVertexBuffer != nullptr ) direct.directVertexBuffer->Release();
		if( direct.directInputLayout != nullptr ) direct.directInputLayout->Release();
		if( direct.directPixelShader != nullptr ) direct.directPixelShader->Release();
		if( direct.directVertexShader != nullptr ) direct.directVertexShader->Release();
		gsState.directRasterizer = nullptr;
		gsState.mdbCullRasterizer = nullptr;
		gsState.directConstants = nullptr;
		direct.directVertexBuffer = nullptr;
		direct.directInputLayout = nullptr;
		direct.directPixelShader = nullptr;
		direct.directVertexShader = nullptr;
	}

	bool Renderer::InitializeDirectPipeline()
	{
		ID3DBlob *vertexCode = nullptr;
		ID3DBlob *evmVertexCode = nullptr;
		ID3DBlob *mdbVertexCode = nullptr;
		ID3DBlob *pixelCode = nullptr;
		ID3DBlob *evmPixelCode = nullptr;
		using gs::render::CompileShader;
		using Program = gs::render::ShaderProgram;
		ID3DBlob **const blobs[] = { &vertexCode, &mdbVertexCode,
			&evmVertexCode, &pixelCode, &evmPixelCode };
		struct Entry
		{
			Program program;
			char const *entry;
			char const *profile;
		};
		constexpr Entry entries[] = {
			{ Program::Direct, "VSMain", "vs_4_0" },
			{ Program::Mdb, "MdbVSMain", "vs_4_0" },
			{ Program::Evm, "EvmVSMain", "vs_4_0" },
			{ Program::Direct, "PSMain", "ps_4_0" },
			{ Program::Evm, "EvmPSMain", "ps_4_0" }
		};
		for( unsigned int index = 0; index < std::size( entries ); index++ ){
			if( CompileShader( entries[ index ].program,
				entries[ index ].entry, entries[ index ].profile,
				blobs[ index ] ) ) continue;
			for( unsigned int done = 0; done < index; done++ ){
				( *blobs[ done ] )->Release();
				*blobs[ done ] = nullptr;
			}
			return false;
		}
		HRESULT result = dev.device->CreateVertexShader(
			vertexCode->GetBufferPointer(),
			vertexCode->GetBufferSize(), nullptr, &direct.directVertexShader );
		if( SUCCEEDED( result ) ){
			result = dev.device->CreatePixelShader( pixelCode->GetBufferPointer(),
				pixelCode->GetBufferSize(), nullptr, &direct.directPixelShader );
		}
		if( SUCCEEDED( result ) ){
			result = dev.device->CreatePixelShader( evmPixelCode->GetBufferPointer(),
				evmPixelCode->GetBufferSize(), nullptr, &evm.evmPixelShader );
		}
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateVertexShader( evmVertexCode->GetBufferPointer(),
				evmVertexCode->GetBufferSize(), nullptr, &evm.evmVertexShader );
		}
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateVertexShader( mdbVertexCode->GetBufferPointer(),
				mdbVertexCode->GetBufferSize(), nullptr, &mdb.mdbVertexShader );
		}
		D3D11_INPUT_ELEMENT_DESC const elements[] = {
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0,
				D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 16,
				D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 24,
				D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT, 0, 40,
				D3D11_INPUT_PER_VERTEX_DATA, 0 }
		};
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateInputLayout( elements,
				static_cast<UINT>( std::size( elements ) ),
				vertexCode->GetBufferPointer(), vertexCode->GetBufferSize(),
				&direct.directInputLayout );
		}
		D3D11_INPUT_ELEMENT_DESC const evmElements[] = {
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
				D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12,
				D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24,
				D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "BLENDINDICES", 0, DXGI_FORMAT_R32G32B32A32_UINT, 0, 32,
				D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "BLENDWEIGHT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 48,
				D3D11_INPUT_PER_VERTEX_DATA, 0 }
		};
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateInputLayout( evmElements,
				static_cast<UINT>( std::size( evmElements ) ),
				evmVertexCode->GetBufferPointer(), evmVertexCode->GetBufferSize(),
				&evm.evmInputLayout );
		}
		D3D11_INPUT_ELEMENT_DESC const mdbElements[] = {
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
				D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12,
				D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24,
				D3D11_INPUT_PER_VERTEX_DATA, 0 }
		};
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateInputLayout( mdbElements,
				static_cast<UINT>( std::size( mdbElements ) ),
				mdbVertexCode->GetBufferPointer(), mdbVertexCode->GetBufferSize(),
				&mdb.mdbInputLayout );
		}
		vertexCode->Release();
		evmVertexCode->Release();
		mdbVertexCode->Release();
		pixelCode->Release();
		evmPixelCode->Release();
		D3D11_BUFFER_DESC buffer{};
		buffer.ByteWidth = sizeof( DirectVertex ) * DirectVertexUploadCapacity;
		buffer.Usage = D3D11_USAGE_DYNAMIC;
		buffer.BindFlags = D3D11_BIND_VERTEX_BUFFER;
		buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateBuffer( &buffer, nullptr, &direct.directVertexBuffer );
		}
		buffer = {};
		buffer.ByteWidth = sizeof( DirectShaderConstants );
		buffer.Usage = D3D11_USAGE_DEFAULT;
		buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateBuffer( &buffer, nullptr, &gsState.directConstants );
		}
		buffer = {};
		buffer.ByteWidth = sizeof( EvmJointShaderConstants );
		buffer.Usage = D3D11_USAGE_DYNAMIC;
		buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateBuffer( &buffer, nullptr, &evm.evmJointConstants );
		}
		buffer = {};
		buffer.Usage = D3D11_USAGE_DEFAULT;
		buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		buffer.ByteWidth = sizeof( EvmInitShaderConstants );
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateBuffer( &buffer, nullptr, &evm.evmInitConstants );
		}
		buffer.ByteWidth = sizeof( EvmLocalShaderConstants );
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateBuffer( &buffer, nullptr, &evm.evmLocalConstants );
		}
		buffer.ByteWidth = sizeof( EvmDrawShaderConstants );
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateBuffer( &buffer, nullptr, &evm.evmDrawConstants );
		}
		buffer.ByteWidth = sizeof( MdbShaderConstants );
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateBuffer( &buffer, nullptr, &mdb.mdbConstants );
		}
		D3D11_DEPTH_STENCIL_DESC depth{};
		depth.DepthEnable = TRUE;
		D3D11_COMPARISON_FUNC const comparison[ 4 ] = {
			D3D11_COMPARISON_NEVER, D3D11_COMPARISON_ALWAYS,
			D3D11_COMPARISON_GREATER_EQUAL, D3D11_COMPARISON_GREATER
		};
		for( unsigned int function = 0; function < 4u && SUCCEEDED( result );
			function++ ){
			depth.DepthFunc = comparison[ function ];
			for( unsigned int write = 0; write < 2u && SUCCEEDED( result );
				write++ ){
				depth.DepthWriteMask = write != 0u ?
					D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
				result = dev.device->CreateDepthStencilState( &depth,
					&gsState.gsDepthStates[ function ][ write ] );
			}
		}
		D3D11_RASTERIZER_DESC rasterizer{};
		rasterizer.FillMode = D3D11_FILL_SOLID;
		rasterizer.CullMode = D3D11_CULL_NONE;
		rasterizer.DepthClipEnable = TRUE;
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateRasterizerState( &rasterizer,
				&gsState.directRasterizer );
		}

		rasterizer.CullMode = D3D11_CULL_BACK;
		rasterizer.FrontCounterClockwise = FALSE;
		if( SUCCEEDED( result ) ){
			result = dev.device->CreateRasterizerState( &rasterizer,
				&gsState.mdbCullRasterizer );
		}
		if( SUCCEEDED( result ) && !InitializeMonoPipeline() ){
			result = E_FAIL;
		}
		if( FAILED( result ) ){
			ReleaseDirectPipeline();
			return false;
		}
		direct.directVertices.reserve( DirectVertexCapacity );
		direct.directOutputScratch.reserve( DirectVertexCapacity );
		prim.decodedPrimScratch.reserve( DirectVertexCapacity );
		direct.pendingPrimVertices.reserve( DirectVertexUploadCapacity );
		direct.pendingPrimDraws.reserve( 2048u );
		return true;
	}

	bool Renderer::CopyCurrentFramebufferToBackbuffer()
	{
		GS_NATIVE_FRAMEBUFFER_SURFACE const surface =
			targets.currentMainFramebuffer == 0 ? GS_NATIVE_FRAMEBUFFER_MAIN_0 :
				GS_NATIVE_FRAMEBUFFER_MAIN_1;
		FramebufferResource *source = ColorFramebuffer( surface );
		if( source == nullptr || source->texture == nullptr ||
			dev.backTexture == nullptr || source->physicalWidth != dev.backWidth ||
			source->physicalHeight != dev.backHeight ) return false;
		if( dev.manualSurfaceDumpRequested ){
			DumpColorSurface( "hotkey-present", source );
			dev.manualSurfaceDumpRequested = false;
		}
		char const *dumpFrameText = GS_Environment( "GS_DUMP_FRAME" );
		if( !dev.presentSurfaceDumped && dumpFrameText != nullptr &&
			ACT_FrameCount >= static_cast<unsigned int>(
				std::strtoul( dumpFrameText, nullptr, 0 ) ) ){
			DumpColorSurface( "present", source );
			dev.presentSurfaceDumped = true;
		}
		ID3D11ShaderResourceView *empty[ 2 ] = {};
		dev.context->PSSetShaderResources( 0, 2, empty );
		dev.context->OMSetRenderTargets( 0, nullptr, nullptr );
		dev.context->CopyResource( dev.backTexture, source->texture );
		return true;
	}

	void Renderer::ReleaseRenderTarget()
	{
		ReleaseFramebufferResources();
		if( targets.depthShaderView != nullptr ){
			targets.depthShaderView->Release();
			targets.depthShaderView = nullptr;
		}
		if( targets.depthView != nullptr ){
			targets.depthView->Release();
			targets.depthView = nullptr;
		}
		if( targets.depthTexture != nullptr ){
			targets.depthTexture->Release();
			targets.depthTexture = nullptr;
		}
		if( dev.renderTarget != nullptr ){
			dev.renderTarget->Release();
			dev.renderTarget = nullptr;
		}
		if( dev.backTexture != nullptr ){
			dev.backTexture->Release();
			dev.backTexture = nullptr;
		}
	}

	bool Renderer::CreateRenderTarget()
	{
		HRESULT const result = dev.swapChain->GetBuffer( 0,
			__uuidof( ID3D11Texture2D ),
			reinterpret_cast<void **>( &dev.backTexture ) );
		if( FAILED( result ) ) return false;
		D3D11_TEXTURE2D_DESC backDescription{};
		dev.backTexture->GetDesc( &backDescription );
		dev.backWidth = backDescription.Width;
		dev.backHeight = backDescription.Height;
		GS_NativeDisplaySetSize( dev.backWidth, dev.backHeight );
		HRESULT const viewResult = dev.device->CreateRenderTargetView(
			dev.backTexture, nullptr, &dev.renderTarget );
		if( FAILED( viewResult ) ) return false;
		if( !CreateDepthFramebuffer( &targets.depthTexture, &targets.depthView,
			&targets.depthShaderView ) || !CreateFramebufferResources() ){
			ReleaseRenderTarget();
			return false;
		}
		float const black[ 4 ] = { 0.0F, 0.0F, 0.0F, 0.0F };
		dev.context->ClearRenderTargetView( dev.renderTarget, black );
		dev.context->ClearDepthStencilView( targets.depthView,
			D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 0.0F, 0 );
		targets.activeFramebuffer = { GS_NATIVE_FRAMEBUFFER_MAIN_0,
			GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH, 512, 448 };
		targets.currentMainFramebuffer = 0;
		return BindFramebufferTarget( targets.activeFramebuffer );
	}

	bool Renderer::Resize( UINT width, UINT height )
	{
		if( dev.swapChain == nullptr || width == 0 || height == 0 ) return true;
		if( width == dev.backWidth && height == dev.backHeight ) return true;
		ID3D11ShaderResourceView *empty[ 2 ] = {};
		dev.context->PSSetShaderResources( 0, 2, empty );
		dev.context->OMSetRenderTargets( 0, nullptr, nullptr );
		ReleaseRenderTarget();
		HRESULT const result = dev.swapChain->ResizeBuffers( 0, width, height,
			DXGI_FORMAT_UNKNOWN, 0 );
		if( FAILED( result ) || !CreateRenderTarget() ){
			std::fprintf( stderr, "[display] resize failed %ux%u hr=%08x\n",
				width, height, static_cast<unsigned int>( result ) );
			return false;
		}
		std::fprintf( stderr, "[display] frame=%u size=%ux%u fullscreen=%u scale-x=%g\n",
			ACT_FrameCount, dev.backWidth, dev.backHeight, dev.fullscreen ? 1u : 0u,
			GS_NativeDisplayAspectScale( dev.backWidth, dev.backHeight ) );
		return true;
	}

	void Renderer::ToggleFullscreen()
	{
		if( !dev.fullscreen ){
			MONITORINFO monitor{ sizeof( MONITORINFO ) };
			if( !GetWindowPlacement( dev.window, &dev.windowedPlacement ) ||
				!GetMonitorInfoW( MonitorFromWindow( dev.window,
					MONITOR_DEFAULTTONEAREST ), &monitor ) ) return;
			dev.fullscreen = true;
			dev.windowedStyle = GetWindowLongPtrW( dev.window, GWL_STYLE );

			SetWindowLongPtrW( dev.window, GWL_STYLE, ( dev.windowedStyle &
				~( WS_OVERLAPPEDWINDOW | WS_MINIMIZE | WS_MAXIMIZE ) ) | WS_POPUP );
			SetWindowPos( dev.window, HWND_TOP, monitor.rcMonitor.left,
				monitor.rcMonitor.top, monitor.rcMonitor.right - monitor.rcMonitor.left,
				monitor.rcMonitor.bottom - monitor.rcMonitor.top,
				SWP_FRAMECHANGED | SWP_NOACTIVATE );
		}else{
			dev.fullscreen = false;
			SetWindowLongPtrW( dev.window, GWL_STYLE, dev.windowedStyle );
			SetWindowPlacement( dev.window, &dev.windowedPlacement );
			SetWindowPos( dev.window, nullptr, 0, 0, 0, 0, SWP_NOMOVE |
				SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED );
		}
	}

	/* A removed device fails every Map and Create silently, so the
		   consumers would only tick reject counters while the loop spun.
		   Re-creating a DX11 device would mean rebuilding every cached mesh,
		   texture and state object: report it and stop instead. */
	bool Renderer::DeviceLost( HRESULT result )
	{
		if( result != DXGI_ERROR_DEVICE_REMOVED &&
			result != DXGI_ERROR_DEVICE_RESET ) return false;
		dev.deviceRemovedReason = dev.device != nullptr ?
			dev.device->GetDeviceRemovedReason() : result;
		return true;
	}

	bool Renderer::CheckDeviceRemoved()
	{
		if( dev.device == nullptr ) return false;
		HRESULT const reason = dev.device->GetDeviceRemovedReason();
		if( SUCCEEDED( reason ) ) return false;
		dev.deviceRemovedReason = reason;
		return true;
	}

	void Renderer::ReportDeviceRemoved()
	{
		std::fprintf( stderr, "[dx11] graphics device removed: %08X\n",
			static_cast<unsigned int>( dev.deviceRemovedReason ) );
		GS_StartupFailGame( "The graphics device was removed or reset." );
	}

	void Renderer::Shutdown()
	{
		GS_PC_AudioShutdown();
		if( dev.context != nullptr ) dev.context->ClearState();
		ReleaseDirectPipeline();
		ReleaseRenderTarget();
		if( dev.swapChain != nullptr ) dev.swapChain->Release();
		if( dev.context != nullptr ) dev.context->Release();
		if( dev.device != nullptr ) dev.device->Release();
		dev.swapChain = nullptr;
		dev.context = nullptr;
		dev.device = nullptr;
	}

	bool Renderer::Initialize( HINSTANCE instance )
	{
		auto initialDimension = []( char const *name, UINT fallback ){
			char const *text = GS_Environment( name );
			if( text == nullptr ) return fallback;
			char *end = nullptr;
			unsigned long const value = std::strtoul( text, &end, 10 );
			return end != text && *end == '\0' && value >= 240 && value <= 7680 ?
				static_cast<UINT>( value ) : fallback;
		};
		UINT const width = initialDimension( "GUY_SAVAGE_WINDOW_WIDTH", InitialWidth );
		UINT const height = initialDimension( "GUY_SAVAGE_WINDOW_HEIGHT", InitialHeight );
		GS_NativeAutoDrawInitState( &dmapack.autoDrawState );
		wchar_t const *dataRoot = GS_NativeGameDataRoot();
		if( dataRoot == nullptr ) return false;
		std::filesystem::path cookedRoot = std::filesystem::path( dataRoot ) / L"pc/textures";
		if( wchar_t const *overrideRoot = GS_EnvironmentWide(
			L"GUY_SAVAGE_TEXTURE_ROOT" ) ){
			cookedRoot = overrideRoot;
		}else if( wchar_t const *overrideRoot = GS_EnvironmentWide(
			L"GS_TEXTURE_ROOT" ) ){
			cookedRoot = overrideRoot;
		}
		GS_NativeTextureSetCookedRoot(
			cookedRoot.lexically_normal().c_str() );
		GS_NativeModelMeshReset();

		WNDCLASSEXW windowClass{};
		windowClass.cbSize = sizeof( windowClass );
		windowClass.style = CS_HREDRAW | CS_VREDRAW;
		windowClass.lpfnWndProc = WindowProcedure;
		windowClass.hInstance = instance;
		windowClass.hCursor = LoadCursorW( nullptr,
			MAKEINTRESOURCEW( 32512 ) );
		windowClass.lpszClassName = WindowClassName;
		if( RegisterClassExW( &windowClass ) == 0 ) return false;

		RECT rectangle{ 0, 0, static_cast<LONG>( width ),
			static_cast<LONG>( height ) };
		AdjustWindowRect( &rectangle, WS_OVERLAPPEDWINDOW, FALSE );
		dev.window = CreateWindowExW( 0, WindowClassName, WindowTitle,
			WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
			rectangle.right - rectangle.left,
			rectangle.bottom - rectangle.top, nullptr, nullptr,
			instance, this );
		if( dev.window == nullptr ) return false;

		DXGI_SWAP_CHAIN_DESC description{};
		description.BufferDesc.Width = width;
		description.BufferDesc.Height = height;
		description.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		description.SampleDesc.Count = 1;
		description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
		description.BufferCount = 2;
		description.OutputWindow = dev.window;
		description.Windowed = TRUE;
		description.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
	std::array<D3D_FEATURE_LEVEL, 3> const featureLevels = {
		D3D_FEATURE_LEVEL_11_0,
		D3D_FEATURE_LEVEL_10_1,
		D3D_FEATURE_LEVEL_10_0
	};
	D3D_FEATURE_LEVEL selectedLevel{};
	HRESULT result = D3D11CreateDeviceAndSwapChain( nullptr,
		D3D_DRIVER_TYPE_HARDWARE, nullptr,
		D3D11_CREATE_DEVICE_BGRA_SUPPORT,
		featureLevels.data(), static_cast<UINT>( featureLevels.size() ),
		D3D11_SDK_VERSION, &description, &dev.swapChain, &dev.device,
		&selectedLevel, &dev.context );
	if( FAILED( result ) ){
		result = D3D11CreateDeviceAndSwapChain( nullptr,
			D3D_DRIVER_TYPE_WARP, nullptr,
			D3D11_CREATE_DEVICE_BGRA_SUPPORT,
			featureLevels.data(), static_cast<UINT>( featureLevels.size() ),
			D3D11_SDK_VERSION, &description, &dev.swapChain, &dev.device,
			&selectedLevel, &dev.context );
	}
	if( FAILED( result ) || !CreateRenderTarget() ||
		!InitializeDirectPipeline() ) return false;
		IDXGIFactory *factory = nullptr;
		if( FAILED( dev.swapChain->GetParent( __uuidof( IDXGIFactory ),
			reinterpret_cast<void **>( &factory ) ) ) ) return false;
		result = factory->MakeWindowAssociation( dev.window,
			DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES );
		factory->Release();
		if( FAILED( result ) ) return false;
		dev.hidden = GS_Environment( "GS_HOST_HIDDEN" ) != nullptr;
		if( !dev.hidden ){
			ShowWindow( dev.window, SW_SHOWNOACTIVATE );
			UpdateWindow( dev.window );
		}
		// A replacement character is loaded here, not on the first EVM
		// packet, so a missing .skin is reported before the game starts.
		( void )characterSkin.Load();
	return true;
	}

	int Renderer::Run()
	{
		using Clock = std::chrono::steady_clock;
		char const *atrociousFlagsText = GS_Environment(
			"GS_DIAG_ATROCIOUS_FLAGS" );
		bool const overrideAtrociousFlags = atrociousFlagsText != nullptr;
		unsigned int const atrociousFlags = overrideAtrociousFlags ?
			static_cast<unsigned int>( std::strtoul(
				atrociousFlagsText, nullptr, 0 ) ) : 0u;
		unsigned int const maxHostVblanks = []() {
			char const *value = GS_Environment( "GS_HOST_MAX_VBLANKS" );
			if( value == nullptr || value[ 0 ] == '\0' ) return 0u;
			return static_cast<unsigned int>( std::strtoul( value, nullptr, 10 ) );
		}();
		// Diagnostic: GS_FRAME_CAP=<fps> overrides the 60 Hz logic pacer with a
		// fixed cadence, to test whether combat timing is frame-rate sensitive.
		double const frameCapFps = []() {
			char const *value = GS_Environment( "GS_FRAME_CAP" );
			if( value == nullptr || value[ 0 ] == '\0' ) return 0.0;
			return std::strtod( value, nullptr );
		}();
		auto const frameCapPeriod = std::chrono::duration_cast<Clock::duration>(
			std::chrono::duration<double>( frameCapFps > 0.0 ? 1.0 / frameCapFps : 0.0 ) );
		Clock::time_point frameCapNext = Clock::now();
		gs::timing::NtscDeadline<Clock> vblankClock;
		vblankClock.Reset( Clock::now() );
		while( dev.running ){
			if( GS_StartupReturnRequested() != 0 ){
				if( GS_Environment( "GS_STARTUP_TRACE" ) != nullptr ){
					std::fputs( "[startup] DX11 owner accepted return request\n",
						stderr );
					std::fflush( stderr );
				}
				dev.running = false;
				break;
			}
			vblankClock.Advance();
			MSG message{};
			while( PeekMessageW( &message, nullptr, 0, 0, PM_REMOVE ) ){
				if( message.message == WM_QUIT ){
					if( GS_Environment( "GS_TRACE_DBG" ) != nullptr ){
						std::fprintf( stderr, "[dx11] received WM_QUIT\n" );
					}
					dev.running = false;
					break;
				}
				TranslateMessage( &message );
				DispatchMessageW( &message );
			}
			if( !dev.running ) break;
			if( dev.pendingWidth != 0 && dev.pendingHeight != 0 ){
				if( !Resize( dev.pendingWidth, dev.pendingHeight ) ){
					if( CheckDeviceRemoved() ) ReportDeviceRemoved();
					else GS_StartupFailGame(
						"The swap chain could not be resized." );
					break;
				}
				dev.pendingWidth = dev.pendingHeight = 0;
			}
			if( CheckDeviceRemoved() ){
				ReportDeviceRemoved();
				break;
			}

			BindFramebufferTarget( targets.activeFramebuffer );
			bool const consumedFrame = ConsumeNextFrame();

			char const *dumpFrameText = GS_Environment( "GS_DUMP_FRAME" );
			bool const dumpPresent = consumedFrame && !dev.presentSurfaceDumped &&
				dumpFrameText != nullptr &&
				ACT_FrameCount >= static_cast<unsigned int>( std::strtoul(
					dumpFrameText, nullptr, 0 ) );
			if( consumedFrame && ( !dev.hidden || dumpPresent ||
				dev.manualSurfaceDumpRequested ) ){
				if( !CopyCurrentFramebufferToBackbuffer() ){
					if( CheckDeviceRemoved() ) ReportDeviceRemoved();
					else{
						std::fputs( "[dx11] framebuffer present copy "
							"failed\n", stderr );
						GS_StartupFailGame(
							"The frame could not be presented." );
					}
					break;
				}
			}
			if( !dev.hidden && consumedFrame ){
				HRESULT const presentResult = dev.swapChain->Present( 1, 0 );
				if( GS_Environment( "GS_TRACE_DISPLAY" ) != nullptr ){
					std::fprintf( stderr, "[display-present] frame=%u "
						"size=%ux%u fullscreen=%u visible=%u hr=%08X\n",
						ACT_FrameCount, dev.backWidth, dev.backHeight, dev.fullscreen ? 1u : 0u,
						IsWindowVisible( dev.window ) ? 1u : 0u,
						static_cast<unsigned int>( presentResult ) );
				}
				if( FAILED( presentResult ) ){
					if( DeviceLost( presentResult ) ) ReportDeviceRemoved();
					else{
						std::fprintf( stderr,
							"[dx11] Present failed: %08X\n",
							static_cast<unsigned int>( presentResult ) );
						GS_StartupFailGame(
							"The frame could not be presented." );
					}
					break;
				}
			}
			if( frameCapFps > 0.0 ){
				frameCapNext += frameCapPeriod;
				if( frameCapNext < Clock::now() ) frameCapNext = Clock::now();
				std::this_thread::sleep_until( frameCapNext );
			}else{
				std::this_thread::sleep_until( vblankClock.Next() );
			}

			// Lockstep: one host frame is one game frame, so the game
			// thread never skips a frame it could not service in time.
			for( unsigned int waited = 0; waited < GameFrameWaitLimitMs;
				waited += GameFrameWaitSliceMs ){
				if( GS_NativeGraphicsWaitFrameEnd(
					GameFrameWaitSliceMs ) ) break;
				if( GS_StartupReturnRequested() != 0 ) break;
			}

			if( overrideAtrociousFlags ){
				GS_NativeSetContentMode( atrociousFlags );
			}
			GS_NativeGraphicsOpenFrame();
			dev.hostVblankCount++;
			if( GS_Environment( "GS_TRACE_FPS" ) != nullptr ){
				static auto fpsBase = Clock::now();
				static unsigned int fpsBaseFrame = 0;
				if( ( dev.hostVblankCount % 120u ) == 0u ){
					auto const nowFps = Clock::now();
					double const secs = std::chrono::duration<double>(
						nowFps - fpsBase ).count();
					unsigned int const frames = dev.hostVblankCount - fpsBaseFrame;
					std::fprintf( stderr, "[fps] frames=%u seconds=%.3f fps=%.2f\n",
						frames, secs, secs > 0.0 ? frames / secs : 0.0 );
					fpsBase = nowFps;
					fpsBaseFrame = dev.hostVblankCount;
				}
			}
			if( maxHostVblanks != 0 && dev.hostVblankCount >= maxHostVblanks ){
				dev.running = false;
			}
			if( GS_Environment( "GS_TRACE_ACTOR" ) != nullptr &&
				( dev.hostVblankCount % 60 ) == 0 ){
				GS_NativeTraceActor( dev.hostVblankCount );
			}

			if( Clock::now() - vblankClock.Next() >
				vblankClock.FrameDurationFloor() * 2 ){
				vblankClock.Reset( Clock::now() );
			}
		}
		GS_StartupStopGameThread();
		TraceNoSubmissionSummary();
		Shutdown();
		return 0;
	}

	LRESULT CALLBACK Renderer::WindowProcedure( HWND window, UINT message,
		WPARAM wparam, LPARAM lparam )
	{
		Renderer *host = reinterpret_cast<Renderer *>(
			GetWindowLongPtrW( window, GWLP_USERDATA ) );
		if( message == WM_NCCREATE ){
			auto const *create = reinterpret_cast<CREATESTRUCTW *>( lparam );
			host = static_cast<Renderer *>( create->lpCreateParams );
			SetWindowLongPtrW( window, GWLP_USERDATA,
				reinterpret_cast<LONG_PTR>( host ) );
		}
		switch( message ){
		case WM_SYSKEYDOWN:
			if( host != nullptr && wparam == VK_RETURN &&
				( lparam & ( 1L << 29 ) ) != 0 ){
				if( ( lparam & ( 1L << 30 ) ) == 0 ) host->ToggleFullscreen();
				return 0;
			}
			break;
		case WM_SYSCHAR:
			if( wparam == VK_RETURN ) return 0;
			break;
		case WM_KEYDOWN:
			if( host != nullptr && wparam == 'M' && ( lparam & ( 1L << 30 ) ) == 0 ){
				GS_ToggleNightmare();
				return 0;
			}
			if( host != nullptr && wparam == VK_F12 &&
				( lparam & ( 1L << 30 ) ) == 0 ){
				host->dev.manualSurfaceDumpRequested = true;
				return 0;
			}
			/* Diagnostic: G cycles the character overbright dial so the
			   wolf glow can be matched against the PS2 live. */
			if( host != nullptr && wparam == 'G' && ( lparam & ( 1L << 30 ) ) == 0 ){
				static float const steps[] = { 1.0F, 1.25F, 1.5F, 2.0F, 2.5F, 3.0F };
				static unsigned int stepIndex = 0;
				stepIndex = ( stepIndex + 1u ) % static_cast<unsigned int>( std::size( steps ) );
				host->diag.glowBoost = steps[ stepIndex ];
				std::fprintf( stderr, "[glow-boost] %.2f\n", host->diag.glowBoost );
				return 0;
			}
			break;
		case WM_SIZE:
			if( host != nullptr && host->dev.device != nullptr &&
				wparam != SIZE_MINIMIZED ){
				host->dev.pendingWidth = LOWORD( lparam );
				host->dev.pendingHeight = HIWORD( lparam );
			}
			return 0;
		case WM_CLOSE:
			if( GS_Environment( "GS_TRACE_DBG" ) != nullptr ){
				std::fprintf( stderr, "[dx11] received WM_CLOSE\n" );
			}
			DestroyWindow( window );
			return 0;
		case WM_DESTROY:
			if( GS_Environment( "GS_TRACE_DBG" ) != nullptr ){
				std::fprintf( stderr, "[dx11] received WM_DESTROY\n" );
			}
			PostQuitMessage( 0 );
			return 0;
		}
		return DefWindowProcW( window, message, wparam, lparam );
	}
}

namespace
{
	void HostThreadMain()
	{
		gs::render::Renderer host;
		bool const initialized = host.Initialize( GetModuleHandleW( nullptr ) );
		if( GS_Environment( "GS_TRACE_DBG" ) != nullptr ){
			std::fprintf( stderr, "[dx11] host initialize=%d\n",
				initialized ? 1 : 0 );
		}
		{
			std::lock_guard<std::mutex> lock( StartupMutex );
			StartupSucceeded = initialized;
			StartupComplete = true;
		}
		StartupCondition.notify_one();
		if( !initialized ){
			host.Shutdown();
			return;
		}
		host.Run();
		if( GS_Environment( "GS_STARTUP_TRACE" ) != nullptr ){
			std::fputs( "[startup] DX11 shutdown complete\n", stderr );
			std::fflush( stderr );
		}
	}
}

extern "C" int GS_RendererInitialize()
{

	if( char const *flags = GS_Environment( "GS_DIAG_ATROCIOUS_FLAGS" ) ){
		GS_NativeSetContentMode( static_cast<unsigned int>( std::strtoul( flags, nullptr, 0 ) ) );
	}
	std::unique_lock<std::mutex> lock( StartupMutex );
	if( StartupComplete ) return StartupSucceeded ? 1 : 0;
	HostThread = std::thread( HostThreadMain );
	StartupCondition.wait( lock, [] { return StartupComplete; } );
	/* A failed startup returns to a caller that will not call GS_RendererRun,
	   so join here: a still-joinable std::thread destroyed at CRT exit calls
	   terminate(), and a child process owes MGS3 an exit code, not 0xC0000409. */
	if( !StartupSucceeded && HostThread.joinable() ) HostThread.join();
	return StartupSucceeded ? 1 : 0;
}

/* Blocks until the host loop has stopped and the game thread has quiesced, so
   main() can hand the exit code back to the shell instead of ExitProcess. */
extern "C" int GS_RendererRun()
{
	if( HostThread.joinable() ) HostThread.join();
	return static_cast<int>( GS_StartupExitCode() );
}
