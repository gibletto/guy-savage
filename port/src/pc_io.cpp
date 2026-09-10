#include "pc_runtime.h"
#include "pc_io.h"
#include "pc_audio.h"

#include "mgs_type.h"

#include <array>
#include <cstddef>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <malloc.h>
#include <string>
#include <vector>
#include <windows.h>
#include <shellapi.h>
#include <dbghelp.h>

extern "C" {
	#include "../../src/system/libgv/jsifman.h"
}

namespace
{
	constexpr unsigned int SectorSize = 2048;
	constexpr unsigned int FirstVirtualLsn = 0x1000;
	// Deliberate fixed budgets, not a share of host memory: the game measures
	// its own effect and load headroom as a fraction of the heap it is given,
	// so these sizes are gameplay and the game reads them back from here.
	constexpr std::size_t GameHeapCount = 4;
	constexpr std::size_t GameHeapSizes[ GameHeapCount ] = {
		0x0000f000,	// stage entry table
		0x00001000,	// resident
		0x012ff000,	// normal
		0			// packet, sized by the renderer if packet mode ever runs
	};
	constexpr std::size_t StreamHeapSize = 0x00080000;
	// A decompressed stage overlay has to fit the footprint the mgs00 overlay
	// was built for. Only that size ever mattered, never a load address.
	constexpr std::size_t StageOverlayCapacity = 0x000d3754;

	// The archives are addressed by sector, so a registered file claims a span
	// of virtual LSNs that resolve back to a byte offset in that file.
	struct VirtualDiscFile
	{
		std::filesystem::path path;
		unsigned int baseLsn = 0;
		unsigned int sectorCount = 0;
	};

	std::once_flag MemoryOnce;
	std::once_flag RootOnce;
	std::once_flag AudioOnce;
	std::array<unsigned char *, GameHeapCount> PoolRegions{};
	unsigned char *StreamHeapBuffer = nullptr;
	void *StageOverlayBuffer = nullptr;
	size_t StageOverlaySize = 0;
	std::mutex StageOverlayMutex;
	std::filesystem::path DataRoot;
	std::filesystem::path DataSearchPath;
	std::vector<VirtualDiscFile> DiscFiles;
	std::mutex FileMutex;
	unsigned int NextVirtualLsn = FirstVirtualLsn;

	LONG WINAPI ReportNativeCrash( EXCEPTION_POINTERS *exception )
	{
		std::uintptr_t address = reinterpret_cast<std::uintptr_t>( exception->ExceptionRecord->ExceptionAddress );
		std::uintptr_t image = reinterpret_cast<std::uintptr_t>( GetModuleHandleW( nullptr ) );
		char message[ 256 ];
		std::snprintf( message, sizeof( message ),
			"[game] exception %08X at %p (image+%08X), access=%llu address=%p\n",
			exception->ExceptionRecord->ExceptionCode,
			exception->ExceptionRecord->ExceptionAddress,
			static_cast<unsigned int>( address - image ),
			static_cast<unsigned long long>( exception->ExceptionRecord->NumberParameters > 0
				? exception->ExceptionRecord->ExceptionInformation[ 0 ] : 0 ),
			exception->ExceptionRecord->NumberParameters > 1
				? reinterpret_cast<void *>( exception->ExceptionRecord->ExceptionInformation[ 1 ] ) : nullptr );
		OutputDebugStringA( message );
		std::fputs( message, stderr );
		constexpr DWORD machine = IMAGE_FILE_MACHINE_AMD64;
		DWORD64 const pc = exception->ContextRecord->Rip;
		DWORD64 const frameBase = exception->ContextRecord->Rbp;
		DWORD64 const stack = exception->ContextRecord->Rsp;
		std::snprintf( message, sizeof( message ),
			"[game] registers rax=%016llX rbx=%016llX rcx=%016llX rdx=%016llX "
			"rsi=%016llX rdi=%016llX rbp=%016llX rsp=%016llX rip=%016llX\n",
			exception->ContextRecord->Rax, exception->ContextRecord->Rbx,
			exception->ContextRecord->Rcx, exception->ContextRecord->Rdx,
			exception->ContextRecord->Rsi, exception->ContextRecord->Rdi,
			frameBase, stack, pc );
		OutputDebugStringA( message );
		std::fputs( message, stderr );

		STACKFRAME64 frame{};
		frame.AddrPC.Offset = pc;
		frame.AddrPC.Mode = AddrModeFlat;
		frame.AddrFrame.Offset = frameBase;
		frame.AddrFrame.Mode = AddrModeFlat;
		frame.AddrStack.Offset = stack;
		frame.AddrStack.Mode = AddrModeFlat;
		for( int depth = 0; depth < 24 && frame.AddrPC.Offset != 0; ++depth ){
			std::array<unsigned char, sizeof( SYMBOL_INFO ) + MAX_SYM_NAME> symbolBuffer{};
			auto *symbol = reinterpret_cast<SYMBOL_INFO *>( symbolBuffer.data() );
			symbol->SizeOfStruct = sizeof( SYMBOL_INFO );
			symbol->MaxNameLen = MAX_SYM_NAME;
			DWORD64 displacement = 0;
			/* Line lookup needs a .pdb beside the exe; without one a frame still
			   reports its symbol, and failing that just its address. */
			IMAGEHLP_LINE64 line{};
			line.SizeOfStruct = sizeof( line );
			DWORD lineDisplacement = 0;
			bool const haveLine = SymGetLineFromAddr64( GetCurrentProcess(),
				frame.AddrPC.Offset, &lineDisplacement, &line ) != FALSE;
			if( SymFromAddr( GetCurrentProcess(), frame.AddrPC.Offset, &displacement, symbol ) ){
				if( haveLine ){
					std::snprintf( message, sizeof( message ),
						"[game]   %02d %08llX %s+%llX  %s:%lu\n", depth,
						frame.AddrPC.Offset, symbol->Name, displacement,
						line.FileName, line.LineNumber );
				}else{
					std::snprintf( message, sizeof( message ),
						"[game]   %02d %08llX %s+%llX\n", depth,
						frame.AddrPC.Offset, symbol->Name, displacement );
				}
			}else{
				std::snprintf( message, sizeof( message ), "[game]   %02d %08llX\n",
					depth, frame.AddrPC.Offset );
			}
			std::fputs( message, stderr );
			if( !StackWalk64( machine, GetCurrentProcess(), GetCurrentThread(),
				&frame, exception->ContextRecord, nullptr, SymFunctionTableAccess64,
				SymGetModuleBase64, nullptr ) ) break;
		}
		std::fflush( stderr );
		return EXCEPTION_EXECUTE_HANDLER;
	}

	LONG WINAPI ReportNativeFirstChance( EXCEPTION_POINTERS *exception )
	{
		static LONG reporting;
		DWORD const code = exception->ExceptionRecord->ExceptionCode;
		if( code != EXCEPTION_ACCESS_VIOLATION &&
			code != EXCEPTION_ILLEGAL_INSTRUCTION &&
			code != EXCEPTION_STACK_OVERFLOW ){
			return EXCEPTION_CONTINUE_SEARCH;
		}
		if( InterlockedCompareExchange( &reporting, 1, 0 ) == 0 ){
			ReportNativeCrash( exception );
		}
		return EXCEPTION_CONTINUE_SEARCH;
	}

	struct CrashReporter
	{
		CrashReporter()
		{
			SymSetOptions( SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS );
			SymInitialize( GetCurrentProcess(), nullptr, TRUE );
			AddVectoredExceptionHandler( 1, ReportNativeFirstChance );
			SetUnhandledExceptionFilter( ReportNativeCrash );
		}
	} InstallCrashReporter;

	void DebugText( char const *text )
	{
		OutputDebugStringA( text );
		std::fputs( text, stderr );
	}

	unsigned char *CommitRegion( std::size_t bytes )
	{
		return static_cast<unsigned char *>( VirtualAlloc( nullptr, bytes,
			MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE ) );
	}

	void InitializeMemory()
	{
		for( std::size_t heap = 0; heap < GameHeapCount; ++heap ){
			if( GameHeapSizes[ heap ] == 0 ) continue;
			PoolRegions[ heap ] = CommitRegion( GameHeapSizes[ heap ] );
			if( PoolRegions[ heap ] != nullptr ) continue;
			char message[ 256 ];
			std::snprintf( message, sizeof( message ),
				"[game] unable to allocate game heap %zu of %zu bytes: error=%lu\n",
				heap, GameHeapSizes[ heap ], GetLastError() );
			DebugText( message );
			TerminateProcess( GetCurrentProcess(), ERROR_NOT_ENOUGH_MEMORY );
		}
		StreamHeapBuffer = CommitRegion( StreamHeapSize );
		if( StreamHeapBuffer == nullptr ){
			char message[ 256 ];
			std::snprintf( message, sizeof( message ),
				"[game] unable to allocate the %zu byte stream heap: error=%lu\n",
				StreamHeapSize, GetLastError() );
			DebugText( message );
			TerminateProcess( GetCurrentProcess(), ERROR_NOT_ENOUGH_MEMORY );
		}
	}

	bool IsDataRoot( std::filesystem::path const &root )
	{
		std::error_code ec;
		return std::filesystem::is_regular_file( root / "STAGE.DAT", ec ) &&
			std::filesystem::is_regular_file( root / "VOX.DAT", ec ) &&
			std::filesystem::is_regular_file( root / "MODULE.IPK", ec ) &&
			std::filesystem::is_regular_file( root / "manifest.json", ec ) &&
			std::filesystem::is_regular_file( root / "pc/audio/mgs00/00000100.sdx", ec ) &&
			std::filesystem::is_directory( root / "pc/textures", ec );
	}

	/* An installed game keeps its prepared data in "data" beside the
	   executable, or directly beside it; GUY_SAVAGE_DATA_ROOT overrides both
	   for the test harness and for a player whose data lives elsewhere. */
	void InitializeDataRoot()
	{
		std::vector<std::filesystem::path> candidates;
		if( wchar_t const *environment = GS_EnvironmentWide( L"GUY_SAVAGE_DATA_ROOT" ) ){
			candidates.emplace_back( environment );
		}else{
			std::array<wchar_t, 32768> modulePath{};
			DWORD length = GetModuleFileNameW( nullptr, modulePath.data(),
				static_cast<DWORD>( modulePath.size() ) );
			if( length == 0 || length >= modulePath.size() ) return;
			std::filesystem::path const folder =
				std::filesystem::path( modulePath.data() ).parent_path();
			candidates.push_back( folder / L"data" );
			candidates.push_back( folder );
		}
		DataSearchPath = candidates.front();
		for( std::filesystem::path const &candidate : candidates ){
			if( !IsDataRoot( candidate ) ) continue;
			DataRoot = candidate;
			return;
		}
		std::fprintf( stderr, "Missing prepared game assets at %ls. "
			"Run tools/prepare_assets.py.\n", DataSearchPath.c_str() );
	}

	void InitializeAudio()
	{
		std::call_once( RootOnce, InitializeDataRoot );

		float masterVolume = 1.0F;
		if( wchar_t const *volumeText = GS_EnvironmentWide( L"GUY_SAVAGE_VOLUME" ) ){
			wchar_t *end = nullptr;
			float const parsed = std::wcstof( volumeText, &end );
			if( end != volumeText ) masterVolume = parsed;
		}
		GS_PC_AudioSetMasterVolume( masterVolume );
		std::vector<std::filesystem::path> candidates;
		/* GUY_SAVAGE_SOUND_PACK is the shipping name: GS_SOUND_PACK survives
		   for existing scripts but the prefix filter drops it in a build
		   without diagnostics, which is the build a player or modder has. */
		wchar_t const *overridePath = GS_EnvironmentWide( L"GUY_SAVAGE_SOUND_PACK" );
		if( overridePath == nullptr ) overridePath = GS_EnvironmentWide( L"GS_SOUND_PACK" );
		if( overridePath != nullptr ){
			candidates.emplace_back( overridePath );
		}
		if( !DataRoot.empty() ){
			candidates.push_back( DataRoot / L"pc" / L"audio" / L"mgs00" /
				L"00000100.sdx" );
		}

		bool packLoaded = false;
		for( std::filesystem::path const &candidate : candidates ){
			std::ifstream stream( candidate, std::ios::binary | std::ios::ate );
			if( !stream ) continue;
			std::streamsize const size = stream.tellg();
			if( size < 64 || size > static_cast<std::streamsize>( UINT_MAX ) ) continue;
			std::vector<unsigned char> data( static_cast<std::size_t>( size ) );
			stream.seekg( 0, std::ios::beg );
			if( !stream.read( reinterpret_cast<char *>( data.data() ), size ) ) continue;
			if( GS_PC_AudioLoadSoundPack( data.data(),
				static_cast<u_int>( data.size() ), 0x100U ) == 0 ){
				packLoaded = true;
				DebugText( "[audio] loaded IPSQ sound pack 0100\n" );
				break;
			}
		}
		if( !packLoaded ){
			DebugText( "[audio] IPSQ sound pack unavailable; set GUY_SAVAGE_SOUND_PACK\n" );
		}
		if( !DataRoot.empty() &&
			GS_PC_AudioLoadBgmTracks( DataRoot.c_str() ) == 0 ){
			DebugText( "[audio] decoded VOX/MTA BGM stems\n" );
		}else{
			DebugText( "[audio] VOX/MTA BGM unavailable\n" );
		}
	}

	std::filesystem::path ResolvePs2Path( char const *path )
	{
		std::call_once( RootOnce, InitializeDataRoot );
		if( path == nullptr ) return {};

		std::string normalized( path );
		for( char &c : normalized ){
			if( c == '\\' ) c = '/';
		}
		std::size_t semicolon = normalized.find( ';' );
		if( semicolon != std::string::npos ) normalized.resize( semicolon );
		std::size_t slash = normalized.find_last_of( '/' );
		std::string filename = slash == std::string::npos
			? normalized.substr( normalized.find( ':' ) + 1 )
			: normalized.substr( slash + 1 );
		for( char &c : filename ) c = static_cast<char>( std::toupper( static_cast<unsigned char>( c ) ) );
		return DataRoot.empty() ? std::filesystem::path{} : DataRoot / filename;
	}

	unsigned int RegisterDiscFile( char const *ps2Path )
	{
		std::filesystem::path path = ResolvePs2Path( ps2Path );
		std::error_code ec;
		std::uintmax_t byteSize = std::filesystem::file_size( path, ec );
		if( ec ){
			char message[ 1024 ];
			std::snprintf( message, sizeof( message ),
				"[game] GMD search failed: %s -> %s\n", ps2Path,
				path.string().c_str() );
			DebugText( message );
			return 0;
		}

		std::lock_guard lock( FileMutex );
		for( VirtualDiscFile const &file : DiscFiles ){
			if( std::filesystem::equivalent( file.path, path, ec ) ) return file.baseLsn;
		}

		VirtualDiscFile file;
		file.path = std::move( path );
		file.baseLsn = NextVirtualLsn;
		file.sectorCount = static_cast<unsigned int>( ( byteSize + SectorSize - 1 ) / SectorSize );
		NextVirtualLsn += file.sectorCount + 1;
		DiscFiles.push_back( file );
		return file.baseLsn;
	}

	bool ReadDisc( unsigned int lsn, void *destination, unsigned int size )
	{
		std::filesystem::path path;
		unsigned int byteOffset = 0;
		{
			std::lock_guard lock( FileMutex );
			for( VirtualDiscFile const &file : DiscFiles ){
				if( lsn >= file.baseLsn && lsn < file.baseLsn + file.sectorCount ){
					path = file.path;
					byteOffset = ( lsn - file.baseLsn ) * SectorSize;
					break;
				}
			}
		}
		if( path.empty() || destination == nullptr ){
			char message[ 256 ];
			std::snprintf( message, sizeof( message ),
				"[game] no virtual disc extent for LSN %08X size %X\n", lsn, size );
			DebugText( message );
			return false;
		}

		FILE *stream = _wfopen( path.c_str(), L"rb" );
		if( stream == nullptr ) return false;
		_fseeki64( stream, byteOffset, SEEK_SET );
		std::memset( destination, 0, size );
		std::size_t read = std::fread( destination, 1, size, stream );
		std::fclose( stream );
		if( read != size ){
			char message[ 512 ];
			std::snprintf( message, sizeof( message ),
				"[game] short disc read %s LSN %08X offset %X: %zu/%u\n",
				path.string().c_str(), lsn, byteOffset, read, size );
			DebugText( message );
		}
		return read == size;
	}

}

extern "C" unsigned int GS_NativeDiscSearchFile( char const *path )
{
	return RegisterDiscFile( path );
}

extern "C" int GS_NativeDiscRead( unsigned int lsn, void *destination,
	unsigned int size )
{
	return ReadDisc( lsn, destination, size ) ? 1 : 0;
}

extern "C" void GS_NativeSoundDriverCommand( unsigned int command )
{
	switch( command >> 24 ){
	case 0x4c:
		JSIFMAN_SoundStatus.transferState = 1;
		break;
	case 0x06:
		GS_PC_AudioSetReverb( command & 0x7fU, ( command >> 7 ) & 0x7fU );
		break;
	case 0x89:
		std::call_once( AudioOnce, InitializeAudio );
		GS_PC_AudioSetBgmAccessTime( command & 0x7fU );
		break;
	default:
		break;
	}
}

extern "C" wchar_t const *GS_NativeGameDataRoot( void )
{
	std::call_once( RootOnce, InitializeDataRoot );
	return DataRoot.empty() ? nullptr : DataRoot.c_str();
}

/* The folder the search started from, whether or not it held the data, so a
   failure can name it instead of telling the player to look somewhere. */
extern "C" wchar_t const *GS_NativeGameDataSearchPath( void )
{
	std::call_once( RootOnce, InitializeDataRoot );
	return DataSearchPath.empty() ? nullptr : DataSearchPath.c_str();
}

extern "C" void *GS_NativeMemoryPoolRegion( unsigned int heapId )
{
	std::call_once( MemoryOnce, InitializeMemory );
	return heapId < PoolRegions.size() ? PoolRegions[ heapId ] : nullptr;
}

extern "C" unsigned int GS_NativeMemoryPoolSize( unsigned int heapId )
{
	return heapId < GameHeapCount
		? static_cast<unsigned int>( GameHeapSizes[ heapId ] ) : 0;
}

extern "C" void *GS_NativeStreamHeapRegion( void )
{
	std::call_once( MemoryOnce, InitializeMemory );
	return StreamHeapBuffer;
}

extern "C" unsigned int GS_NativeStreamHeapSize( void )
{
	return static_cast<unsigned int>( StreamHeapSize );
}

extern "C" void *GS_NativeAllocStageOverlay( size_t size )
{
	std::lock_guard<std::mutex> lock( StageOverlayMutex );
	if( StageOverlayBuffer != nullptr || size == 0 || size > GS_NativeStageOverlayCapacity() ) return nullptr;
	StageOverlayBuffer = _aligned_malloc( size, 16 );
	if( StageOverlayBuffer != nullptr ) StageOverlaySize = size;
	return StageOverlayBuffer;
}

extern "C" void GS_NativeFreeStageOverlay( void *buffer )
{
	std::lock_guard<std::mutex> lock( StageOverlayMutex );
	if( buffer == nullptr || buffer != StageOverlayBuffer ) return;
	_aligned_free( StageOverlayBuffer );
	StageOverlayBuffer = nullptr;
	StageOverlaySize = 0;
}

extern "C" int GS_NativeIsStageOverlayPointer( void const *pointer )
{
	std::lock_guard<std::mutex> lock( StageOverlayMutex );
	auto const address = reinterpret_cast<std::uintptr_t>( pointer );
	auto const overlayBegin = reinterpret_cast<std::uintptr_t>(
		StageOverlayBuffer );
	return StageOverlayBuffer != nullptr && address >= overlayBegin &&
		address - overlayBegin < StageOverlaySize;
}

extern "C" size_t GS_NativeStageOverlayCapacity( void )
{
	return StageOverlayCapacity;
}

extern "C" void GS_NativeSoundDriverLoaded( void )
{
	JSIFMAN_SoundStatus = {};

	JSIFMAN_SoundStatus.head.readyBits = 3;
	GMD_InitReq.command.status = &JSIFMAN_SoundStatus;
	std::call_once( AudioOnce, InitializeAudio );
	GS_PC_AudioPublishStatus();
}

extern "C" int kprintf( char const *format, ... )
{
	char buffer[ 2048 ];
	va_list arguments;
	va_start( arguments, format );
	int written = std::vsnprintf( buffer, sizeof( buffer ), format, arguments );
	va_end( arguments );
	DebugText( buffer );
	return written;
}

extern "C" int Deci2Call( int, void * ) { return 0; }
