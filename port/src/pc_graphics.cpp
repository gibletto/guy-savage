#include "pc_graphics.h"
#include "native_display.h"
#include "native_dma_bridge.h"
#include "native_render_buffer.h"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <mutex>

namespace
{

	constexpr int DmaChannelCount = 10;
	constexpr int Mgs3RenderBufferSize = 3 * 1024 * 1024;
	constexpr int NativeRenderBufferLimit = 64 * 1024 * 1024;
	constexpr int DmaVif1 = 0;
	constexpr int DmaGif = 1;

	std::array<GS_DMA_CHANNEL, DmaChannelCount> DmaChannels{};
	std::once_flag RenderBufferInit;
	std::atomic<float> RequestedDisplayScaleX = 1.0F;
	float FrameDisplayScaleX = 1.0F;

	std::mutex FrameMutex;
	std::condition_variable FrameOpened;
	std::condition_variable FrameEnded;
	unsigned long long OpenedFrames = 0;
	unsigned long long TakenFrames = 0;
	bool GameInFrame = false;

	void InitializeRenderBuffer()
	{
		std::call_once( RenderBufferInit, [] {
			if( !GS_NativeRenderBufferInitExpandable( Mgs3RenderBufferSize,
				NativeRenderBufferLimit ) ){
				std::fprintf( stderr, "[game] Failed to initialize native render arenas\n" );
				std::abort();
			}
		} );
	}
}

extern "C" void GS_NativeDisplaySetSize( unsigned int width, unsigned int height )
{
	RequestedDisplayScaleX.store( GS_NativeDisplayAspectScale( width, height ) );
}

extern "C" void GS_NativeDisplayBeginFrame( void )
{
	FrameDisplayScaleX = RequestedDisplayScaleX.load();
}

extern "C" float GS_NativeDisplayScaleX( void )
{
	return FrameDisplayScaleX;
}

extern "C" void GS_NativeGraphicsOpenFrame( void )
{
	{
		std::lock_guard<std::mutex> lock( FrameMutex );
		OpenedFrames++;
	}
	FrameOpened.notify_all();
}

extern "C" int GS_NativeGraphicsWaitFrameEnd( unsigned int milliseconds )
{
	std::unique_lock<std::mutex> lock( FrameMutex );
	return FrameEnded.wait_for( lock, std::chrono::milliseconds( milliseconds ),
		[] { return !GameInFrame; } ) ? 1 : 0;
}

extern "C" void GS_NativeGraphicsTakeFrame( void )
{
	std::unique_lock<std::mutex> lock( FrameMutex );
	GameInFrame = false;
	FrameEnded.notify_all();
	// Frames opened while the game was not in its update loop collapse into one:
	// the game never owes the host more than the frame it is about to run.
	FrameOpened.wait( lock, [] { return OpenedFrames != TakenFrames; } );
	TakenFrames = OpenedFrames;
	GameInFrame = true;
}

extern "C" void GS_NativeGraphicsReset( void )
{
	InitializeRenderBuffer();
	DmaChannels = {};
}

extern "C" GS_DMA_CHANNEL *sceDmaGetChan( int channel )
{
	if( channel < 0 || channel >= DmaChannelCount ) return nullptr;
	return &DmaChannels[ channel ];
}

extern "C" void sceDmaSend( GS_DMA_CHANNEL *channel, void *tag )
{
	if( channel == nullptr || tag == nullptr ) return;
	channel->tadr = tag;
	channel->chcr |= 0x100u;
	int const channelIndex = static_cast<int>( channel - DmaChannels.data() );
	int const dmaType = channelIndex == 2 ? DmaGif : DmaVif1;
	GS_NativeRenderQueueDmaTask( dmaType, tag, 0, nullptr, 0 );
	channel->chcr &= ~0x100u;
}

extern "C" int sceGsResetGraph( short mode, short interlace, short outputMode, short frameMode )
{
	( void )mode;
	( void )interlace;
	( void )outputMode;
	( void )frameMode;
	InitializeRenderBuffer();
	return 0;
}

extern "C" unsigned int sceGsSyncPath( int mode, unsigned int timeout )
{
	( void )mode;
	( void )timeout;
	return 0;
}
