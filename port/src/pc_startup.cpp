#include "pc_startup.h"
#include "pc_graphics.h"
#include "native_dma_bridge.h"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

#include <windows.h>

namespace
{
	GS_LAUNCH_OPTIONS LaunchOptions{};
	std::atomic<bool> NightmareEnabled{ true };
	std::atomic<bool> ReturnRequested{ false };
	std::atomic<unsigned int> ExitCode{ 0 };
	std::mutex ShutdownMutex;
	std::condition_variable ShutdownCondition;
	bool GameThreadQuiesced = false;
	bool GameThreadExpected = false;
	void ( *GameCleanup )( void ) = nullptr;
	thread_local bool Quiescing = false;

	bool NonEmpty( char const *value )
	{
		return value != nullptr && value[ 0 ] != '\0';
	}

	bool ReadConfiguration( char const *text, GS_LAUNCH_OPTIONS &options )
	{
		long values[ 4 ];
		for( long &value : values ){
			char *end;
			errno = 0;
			value = std::strtol( text, &end, 16 );
			if( end == text || errno == ERANGE ) return false;
			text = end;
		}
		while( *text == ' ' || *text == '\t' ) text++;
		if( *text != '\0' ) return false;
		options.configuration = static_cast<int>( values[ 0 ] );
		options.language = static_cast<int>( values[ 1 ] );
		options.screenX = static_cast<short>( values[ 2 ] );
		options.screenY = static_cast<short>( values[ 3 ] );
		return true;
	}

	/* Both accepted command lines - the flag list, and the caller's
	   return-entry / configuration / return-state trio - parse into locals, so
	   a line that is only half a match leaves the live launch state alone. */
	bool ParseArguments( int argc, char **argv, GS_LAUNCH_OPTIONS &options,
		bool &nightmare )
	{
		if( argv == nullptr || argc <= 0 || !NonEmpty( argv[ 0 ] ) ) return false;

		GS_LAUNCH_OPTIONS flags{};
		bool flagNightmare = true;
		bool allFlags = true;
		for( int i = 1; i < argc; ++i ){
			if( !NonEmpty( argv[i] ) ){ allFlags = false; break; }
			if( std::strcmp( argv[i], "--child" ) == 0 ) flags.child = 1;
			else if( std::strcmp( argv[i], "--raiden" ) == 0 ) flags.raiden = 1;
			else if( std::strcmp( argv[i], "--no-nightmare" ) == 0 ) flagNightmare = false;
			else { allFlags = false; break; }
		}
		if( allFlags ){
			options = flags;
			nightmare = flagNightmare;
			return true;
		}

		GS_LAUNCH_OPTIONS host{};
		if( argc == 4 && NonEmpty( argv[ 1 ] ) &&
			NonEmpty( argv[ 2 ] ) && NonEmpty( argv[ 3 ] ) &&
			std::strlen( argv[ 3 ] ) > 6 &&
			ReadConfiguration( argv[ 2 ], host ) ){
			host.child = 1;
			options = host;
			nightmare = true;
			return true;
		}
		return false;
	}
}

extern "C" int GS_StartupInitialize( int argc, char **argv )
{
	GS_LAUNCH_OPTIONS options{};
	bool nightmare = true;
	bool const valid = ParseArguments( argc, argv, options, nightmare );

	LaunchOptions = options;
	NightmareEnabled.store( nightmare );
	ReturnRequested.store( false, std::memory_order_relaxed );
	ExitCode.store( 0, std::memory_order_relaxed );
	GameThreadQuiesced = false;
	GameThreadExpected = false;
	GameCleanup = nullptr;

	if( valid ) return 1;

	std::fprintf( stderr,
		"Invalid arguments: use --raiden, --no-nightmare, --child or the return-entry, "
		"configuration and return-state arguments.\n" );
	return 0;
}

extern "C" GS_LAUNCH_OPTIONS const *GS_StartupOptions( void )
{
	return &LaunchOptions;
}

extern "C" int GS_NightmareEnabled( void )
{
	return NightmareEnabled.load() ? 1 : 0;
}

extern "C" void GS_ToggleNightmare( void )
{
	NightmareEnabled.store( !NightmareEnabled.load() );
}

extern "C" void GS_StartupExitGame( void )
{
	ReturnRequested.store( true, std::memory_order_release );
	GS_StartupQuiesceGameThread();
}

extern "C" void GS_StartupFailGame( char const *message )
{
	ExitCode.store( 1, std::memory_order_release );
	if( message != nullptr ){
		std::fprintf( stderr, "%s\n", message );
		std::fflush( stderr );
	}
	ReturnRequested.store( true, std::memory_order_release );
	ShutdownCondition.notify_all();
}

extern "C" int GS_StartupExpectGameThread( void )
{
	std::lock_guard<std::mutex> lock( ShutdownMutex );
	if( ReturnRequested.load( std::memory_order_acquire ) ) return 0;
	GameThreadExpected = true;
	return 1;
}

extern "C" void GS_StartupGameThreadStartFailed( void )
{
	{
		std::lock_guard<std::mutex> lock( ShutdownMutex );
		GameThreadExpected = false;
	}
	ShutdownCondition.notify_all();
}

extern "C" void GS_StartupSetGameCleanup( void ( *cleanup )( void ) )
{
	std::lock_guard<std::mutex> lock( ShutdownMutex );
	GameCleanup = cleanup;
}

extern "C" void GS_StartupQuiesceGameThread( void )
{
	if( !ReturnRequested.load( std::memory_order_acquire ) ) return;
	if( Quiescing ) return;
	Quiescing = true;
	void ( *cleanup )( void );
	{
		std::lock_guard<std::mutex> lock( ShutdownMutex );
		cleanup = GameCleanup;
		GameCleanup = nullptr;
	}
	if( cleanup != nullptr ) cleanup();
	{
		std::lock_guard<std::mutex> lock( ShutdownMutex );
		GameThreadQuiesced = true;
	}
	ShutdownCondition.notify_one();
	Sleep( INFINITE );
}

extern "C" void GS_StartupStopGameThread( void )
{
	ReturnRequested.store( true, std::memory_order_release );
	std::unique_lock<std::mutex> lock( ShutdownMutex );
	while( GameThreadExpected && !GameThreadQuiesced ){
		lock.unlock();
		for( int frame = 0; frame < 2; frame++ ){
			int bufferIndex = -1;
			GS_NativeRenderAcquireNextDmaFrame( &bufferIndex );
			if( bufferIndex < 0 ) break;
			GS_NativeRenderReleaseDmaFrame( bufferIndex );
		}
		GS_NativeGraphicsOpenFrame();
		lock.lock();
		ShutdownCondition.wait_for( lock, std::chrono::milliseconds( 16 ),
			[] { return !GameThreadExpected || GameThreadQuiesced; } );
	}
}

extern "C" int GS_StartupReturnRequested( void )
{
	return ReturnRequested.load( std::memory_order_acquire ) ? 1 : 0;
}

extern "C" unsigned int GS_StartupExitCode( void )
{
	return ExitCode.load( std::memory_order_acquire );
}
