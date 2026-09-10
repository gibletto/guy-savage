#include "pc_runtime.h"
#include <SDL3/SDL.h>
#include "native_display.h"

#include <array>
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <mutex>
#include <windows.h>
#include "pc_input.h"

extern "C" unsigned int ACT_FrameCount;

namespace
{
	constexpr int PadPorts = 2;
	constexpr Sint16 TriggerThreshold = 4096;

	struct PadRawBuffer
	{
		unsigned char flag;
		unsigned char id;
		unsigned short button;
		unsigned char analog[ 4 ];
		unsigned char pressure[ 12 ];
		unsigned char reserved14[ 12 ];
	};

	static_assert( sizeof( PadRawBuffer ) == 0x20 );

	constexpr std::array<unsigned short, 12> PressureBits = {
		0x0020, 0x0080, 0x0010, 0x0040,
		0x1000, 0x2000, 0x4000, 0x8000,
		0x0400, 0x0800, 0x0100, 0x0200
	};

	std::array<SDL_Gamepad *, PadPorts> Gamepads{};
	std::mutex PadMutex;
	bool Initialized = false;

#if defined( GS_ENABLE_DIAGNOSTICS )
	/* Scripted pad.  A frame-keyed script replaces port 0's report so a
	   headless regression run reproduces its inputs exactly, whatever the
	   host frame timing does.  The grammar is the harness grammar:
	   "first-last:mask[,leftX,leftY,rightX,rightY]" segments joined by ';',
	   in strictly increasing, non-overlapping frame order. */
	constexpr size_t ScriptedScheduleMaxSegments = 128;

	struct ScriptedPadSegment
	{
		unsigned int first;
		unsigned int last;
		unsigned short digital;
		std::array<unsigned char, 4> analog;
		bool hasAnalog;
	};

	struct ScriptedPadSchedule
	{
		std::array<ScriptedPadSegment, ScriptedScheduleMaxSegments> segments{};
		size_t count = 0;
		bool configured = false;
		bool valid = false;
	};

	/* Schedule origin.  The async stage load costs a wall-clock-dependent
	   number of game frames, so ACT_FrameCount is not reproducible across runs;
	   the player's first frame is.  GS_PAD_ORIGIN=player keys the schedule on
	   that instead, which is what makes a recorded baseline replayable.
	   0 means the player has not appeared yet. */
	std::atomic<unsigned int> ScriptedPadOrigin{ 0u };

	bool ScriptedPadPlayerOrigin()
	{
		char const *text = GS_Environment( "GS_PAD_ORIGIN" );
		return text != nullptr && std::strcmp( text, "player" ) == 0;
	}

	/* False until the origin exists, which leaves the pad neutral for the
	   handful of load frames before the player spawns. */
	bool ScriptedPadScheduleFrame( unsigned int *frame )
	{
		if( !ScriptedPadPlayerOrigin() ){
			*frame = ACT_FrameCount;
			return true;
		}
		unsigned int const origin = ScriptedPadOrigin.load();
		if( origin == 0u || ACT_FrameCount < origin ) return false;
		*frame = ACT_FrameCount - origin;
		return true;
	}

	bool ScriptedPadEnabled( int port )
	{
		return port == 0 && ( GS_Environment( "GS_PAD_MASK" ) != nullptr ||
			GS_Environment( "GS_PAD_SCHEDULE" ) != nullptr );
	}

	unsigned long ScriptedPadValue( char const *name, unsigned long fallback )
	{
		char const *text = GS_Environment( name );
		return text != nullptr ? std::strtoul( text, nullptr, 0 ) : fallback;
	}

	unsigned char ScriptedPadAxis( char const *name )
	{
		return static_cast<unsigned char>( std::min(
			ScriptedPadValue( name, 128 ), 255ul ) );
	}

	bool ScriptedPadScheduleValue( char const *&text, unsigned long limit,
		int base, unsigned long *value )
	{
		char *end;
		unsigned long parsed;

		if( text == nullptr || value == nullptr || *text < '0' || *text > '9' )
			return false;
		errno = 0;
		parsed = std::strtoul( text, &end, base );
		if( end == text || errno == ERANGE || parsed > limit ) return false;
		text = end;
		*value = parsed;
		return true;
	}

	bool ParseScriptedPadSchedule( char const *text, ScriptedPadSchedule *schedule )
	{
		char const *cursor = text;
		unsigned int previousLast = 0;
		bool havePrevious = false;

		if( schedule == nullptr || text == nullptr || *text == '\0' ) return false;
		while( *cursor != '\0' ){
			ScriptedPadSegment segment{};
			unsigned long value;

			if( schedule->count == ScriptedScheduleMaxSegments ||
				!ScriptedPadScheduleValue( cursor,
					static_cast<unsigned long>( std::numeric_limits<unsigned int>::max() ),
					10, &value ) || *cursor++ != '-' ) return false;
			segment.first = static_cast<unsigned int>( value );
			if( !ScriptedPadScheduleValue( cursor,
					static_cast<unsigned long>( std::numeric_limits<unsigned int>::max() ),
					10, &value ) || *cursor++ != ':' ) return false;
			segment.last = static_cast<unsigned int>( value );
			if( !ScriptedPadScheduleValue( cursor, 0xfffful, 0, &value ) ) return false;
			segment.digital = static_cast<unsigned short>( value );
			if( segment.first > segment.last ||
				( havePrevious && segment.first <= previousLast ) ) return false;
			segment.analog.fill( 128 );
			if( *cursor == ',' ){
				std::array<unsigned char, 4> axes;

				segment.hasAnalog = true;
				for( size_t index = 0; index < axes.size(); index++ ){
					if( *cursor != ',' ) return false;
					cursor++;
					if( !ScriptedPadScheduleValue( cursor, 255ul, 10, &value ) )
						return false;
					axes[ index ] = static_cast<unsigned char>( value );
				}
				/* The schedule is written left-stick first; the DualShock wire
				   packet scePadRead fills stays RH,RV,LH,LV. */
				segment.analog = { axes[ 2 ], axes[ 3 ], axes[ 0 ], axes[ 1 ] };
			}
			if( *cursor == ';' ){
				cursor++;
				if( *cursor == '\0' ) return false;
			}else if( *cursor != '\0' ){
				return false;
			}
			schedule->segments[ schedule->count++ ] = segment;
			previousLast = segment.last;
			havePrevious = true;
		}
		return schedule->count != 0;
	}

	ScriptedPadSchedule const &GetScriptedPadSchedule()
	{
		static ScriptedPadSchedule schedule = []{
			ScriptedPadSchedule result;
			char const *text = GS_Environment( "GS_PAD_SCHEDULE" );

			result.configured = text != nullptr;
			result.valid = !result.configured ||
				ParseScriptedPadSchedule( text, &result );
			if( result.configured && !result.valid ){
				std::fprintf( stderr, "[pad] invalid GS_PAD_SCHEDULE\n" );
			}
			return result;
		}();
		return schedule;
	}

	bool ReadScriptedPad( int port, PadRawBuffer *output )
	{
		if( !ScriptedPadEnabled( port ) || output == nullptr ) return false;
		ScriptedPadSchedule const &schedule = GetScriptedPadSchedule();
		std::array<unsigned char, 4> analog = {
			ScriptedPadAxis( "GS_PAD_RIGHT_X" ),
			ScriptedPadAxis( "GS_PAD_RIGHT_Y" ),
			ScriptedPadAxis( "GS_PAD_LEFT_X" ),
			ScriptedPadAxis( "GS_PAD_LEFT_Y" )
		};
		bool inRange = false;
		unsigned short digital = 0;
		unsigned int scheduleFrame = 0;
		bool const haveFrame = ScriptedPadScheduleFrame( &scheduleFrame );
		if( schedule.configured ){
			if( schedule.valid && haveFrame ){
				for( size_t index = 0; index < schedule.count; index++ ){
					ScriptedPadSegment const &segment = schedule.segments[ index ];
					if( scheduleFrame < segment.first || scheduleFrame > segment.last )
						continue;
					inRange = true;
					digital = segment.digital;
					if( segment.hasAnalog ) analog = segment.analog;
					break;
				}
			}
		}else if( haveFrame ){
			unsigned long const first = ScriptedPadValue( "GS_PAD_FROM", 0 );
			unsigned long const last = ScriptedPadValue( "GS_PAD_TO", first );
			unsigned long const period = ScriptedPadValue( "GS_PAD_PERIOD", 0 );
			unsigned long const onFrames = std::min(
				ScriptedPadValue( "GS_PAD_ON", 1 ), period );
			inRange = scheduleFrame >= first && scheduleFrame <= last;
			if( inRange && ( period == 0 ||
				( scheduleFrame - first ) % period < onFrames ) ){
				digital = static_cast<unsigned short>(
					ScriptedPadValue( "GS_PAD_MASK", 0 ) );
			}
		}
		std::array<unsigned char, 4> const emittedAnalog = inRange ? analog :
			std::array<unsigned char, 4>{ 128, 128, 128, 128 };
		if( GS_Environment( "GS_TRACE_PAD" ) != nullptr ){
			static unsigned int tracedFrame = ~0u;
			if( tracedFrame != ACT_FrameCount ){
				tracedFrame = ACT_FrameCount;
				std::fprintf( stderr,
					"[pad] frame=%u digital=%04x packet-rh-rv-lh-lv=%u,%u,%u,%u\n",
					ACT_FrameCount, digital, emittedAnalog[ 0 ], emittedAnalog[ 1 ],
					emittedAnalog[ 2 ], emittedAnalog[ 3 ] );
			}
		}

		std::memset( output, 0, sizeof( *output ) );
		output->id = 'y';
		output->button = static_cast<unsigned short>( ~digital );
		for( unsigned char &axis : output->analog ) axis = 128;
		if( inRange ){
			for( size_t index = 0; index < emittedAnalog.size(); index++ ){
				output->analog[ index ] = emittedAnalog[ index ];
			}
		}
		for( int index = 0; index < 12; index++ ){
			output->pressure[ index ] =
				( digital & PressureBits[ index ] ) != 0 ? 0xff : 0;
		}
		return true;
	}
#endif

	unsigned short ButtonBit( SDL_Gamepad *gamepad, SDL_GamepadButton button, int bit )
	{
		return SDL_GetGamepadButton( gamepad, button ) ?
			static_cast<unsigned short>( 1u << bit ) : 0;
	}

	unsigned char AxisByte( Sint16 value )
	{
		int const wideValue = value;
		int result;
		if( wideValue < 0 ){
			result = 128 + static_cast<int>( wideValue * ( 128.0 / 32768.0 ) );
		}else{
			result = 128 + static_cast<int>( wideValue * ( 127.0 / 32767.0 ) );
		}
		return static_cast<unsigned char>( std::clamp( result, 0, 255 ) );
	}

	unsigned char TriggerPressure( Sint16 value )
	{
		if( value <= 0 ) return 0;
		return static_cast<unsigned char>(
			( static_cast<int>( value ) * 255 + 16383 ) / 32767 );
	}

	bool KeyDown( int key )
	{
		return ( GetAsyncKeyState( key ) & 0x8000 ) != 0;
	}

	bool ReadKeyboard( PadRawBuffer *output )
	{
		if( output == nullptr ) return false;
		static int suppressReturn = 0;
		bool const startPressed = GS_NativeDisplayStartPressed(
			KeyDown( VK_RETURN ), KeyDown( VK_MENU ), &suppressReturn ) != 0;

		std::memset( output, 0, sizeof( *output ) );
		output->id = 'y';
		output->button = 0xffff;
		for( unsigned char &axis : output->analog ) axis = 128;

		HWND const foreground = GetForegroundWindow();
		DWORD processId = 0;
		if( foreground != nullptr ){
			GetWindowThreadProcessId( foreground, &processId );
		}
		if( processId != GetCurrentProcessId() ) return true;

		unsigned short digital = 0;
		if( KeyDown( 'W' ) ) output->analog[ 3 ] = 0;
		if( KeyDown( 'S' ) ) output->analog[ 3 ] = 255;
		if( KeyDown( 'A' ) ) output->analog[ 2 ] = 0;
		if( KeyDown( 'D' ) ) output->analog[ 2 ] = 255;
		if( KeyDown( 'J' ) ) digital |= 0x8000;
		if( KeyDown( 'K' ) ) digital |= 0x2000;
		if( KeyDown( 'L' ) ) digital |= 0x1000;
		if( KeyDown( VK_SPACE ) ) digital |= 0x4000;
		if( startPressed ) digital |= 0x0008;
		if( KeyDown( 'Q' ) ) digital |= 0x0400;
		if( KeyDown( 'E' ) ) digital |= 0x0800;

		output->button = static_cast<unsigned short>( ~digital );
		for( int index = 0; index < 12; index++ ){
			output->pressure[ index ] =
				( digital & PressureBits[ index ] ) != 0 ? 0xff : 0;
		}
		return true;
	}

	void ClosePort( int port )
	{
		if( Gamepads[ port ] != nullptr ){
			SDL_CloseGamepad( Gamepads[ port ] );
			Gamepads[ port ] = nullptr;
		}
	}

	void RefreshGamepads()
	{
		for( int port = 0; port < PadPorts; port++ ){
			if( Gamepads[ port ] != nullptr && !SDL_GamepadConnected( Gamepads[ port ] ) ){
				ClosePort( port );
			}
		}

		int count = 0;
		SDL_JoystickID *ids = SDL_GetGamepads( &count );
		if( ids == nullptr ) return;
		for( int index = 0; index < count; index++ ){
			bool open = false;
			for( SDL_Gamepad *gamepad : Gamepads ){
				if( gamepad != nullptr && SDL_GetGamepadID( gamepad ) == ids[ index ] ){
					open = true;
					break;
				}
			}
			if( open ) continue;

			for( int port = 0; port < PadPorts; port++ ){
				if( Gamepads[ port ] == nullptr ){
					Gamepads[ port ] = SDL_OpenGamepad( ids[ index ] );
					break;
				}
			}
		}
		SDL_free( ids );
	}

	bool ReadPort( int port, PadRawBuffer *output )
	{
		if( port < 0 || port >= PadPorts || output == nullptr ) return false;
		SDL_PumpEvents();
		SDL_UpdateGamepads();
		RefreshGamepads();
		SDL_Gamepad *gamepad = Gamepads[ port ];
		if( gamepad == nullptr || !SDL_GamepadConnected( gamepad ) ){
			return port == 0 && ReadKeyboard( output );
		}

		unsigned short digital = 0;
		digital |= ButtonBit( gamepad, SDL_GAMEPAD_BUTTON_BACK, 0 );
		digital |= ButtonBit( gamepad, SDL_GAMEPAD_BUTTON_LEFT_STICK, 1 );
		digital |= ButtonBit( gamepad, SDL_GAMEPAD_BUTTON_RIGHT_STICK, 2 );
		digital |= ButtonBit( gamepad, SDL_GAMEPAD_BUTTON_START, 3 );
		digital |= ButtonBit( gamepad, SDL_GAMEPAD_BUTTON_DPAD_UP, 4 );
		digital |= ButtonBit( gamepad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 5 );
		digital |= ButtonBit( gamepad, SDL_GAMEPAD_BUTTON_DPAD_DOWN, 6 );
		digital |= ButtonBit( gamepad, SDL_GAMEPAD_BUTTON_DPAD_LEFT, 7 );
		digital |= ButtonBit( gamepad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 10 );
		digital |= ButtonBit( gamepad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 11 );
		digital |= ButtonBit( gamepad, SDL_GAMEPAD_BUTTON_NORTH, 12 );
		digital |= ButtonBit( gamepad, SDL_GAMEPAD_BUTTON_EAST, 13 );
		digital |= ButtonBit( gamepad, SDL_GAMEPAD_BUTTON_SOUTH, 14 );
		digital |= ButtonBit( gamepad, SDL_GAMEPAD_BUTTON_WEST, 15 );

		Sint16 const leftTrigger = SDL_GetGamepadAxis( gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER );
		Sint16 const rightTrigger = SDL_GetGamepadAxis( gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER );
		unsigned char const leftPressure = TriggerPressure( leftTrigger );
		unsigned char const rightPressure = TriggerPressure( rightTrigger );
		if( leftTrigger > TriggerThreshold ) digital |= 1u << 8;
		if( rightTrigger > TriggerThreshold ) digital |= 1u << 9;

		std::memset( output, 0, sizeof( *output ) );
		output->id = 'y';
		output->button = static_cast<unsigned short>( ~digital );

		output->analog[ 0 ] = AxisByte( SDL_GetGamepadAxis( gamepad, SDL_GAMEPAD_AXIS_RIGHTX ) );
		output->analog[ 1 ] = AxisByte( SDL_GetGamepadAxis( gamepad, SDL_GAMEPAD_AXIS_RIGHTY ) );
		output->analog[ 2 ] = AxisByte( SDL_GetGamepadAxis( gamepad, SDL_GAMEPAD_AXIS_LEFTX ) );
		output->analog[ 3 ] = AxisByte( SDL_GetGamepadAxis( gamepad, SDL_GAMEPAD_AXIS_LEFTY ) );
		for( int index = 0; index < 12; index++ ){
			output->pressure[ index ] = ( digital & PressureBits[ index ] ) != 0 ? 0xff : 0;
		}
		output->pressure[ 10 ] = leftPressure;
		output->pressure[ 11 ] = rightPressure;
		return true;
	}
}

/* Called on every player frame; only the first one counts.  Without
   diagnostics the scripted pad does not exist and this is empty. */
extern "C" void GS_PadScriptAnchorFrame( unsigned int frame )
{
#if defined( GS_ENABLE_DIAGNOSTICS )
	unsigned int expected = 0u;
	ScriptedPadOrigin.compare_exchange_strong( expected, frame );
#else
	( void )frame;
#endif
}

extern "C" int scePadInit( int mode )
{
	( void )mode;
	std::lock_guard<std::mutex> lock( PadMutex );
	if( Initialized ) return 1;
	if( !SDL_InitSubSystem( SDL_INIT_GAMEPAD ) ) return 0;
	SDL_SetGamepadEventsEnabled( false );
	Initialized = true;
	RefreshGamepads();
	return 1;
}

extern "C" int scePadEnd()
{
	std::lock_guard<std::mutex> lock( PadMutex );
	if( Initialized ){
		for( int port = 0; port < PadPorts; port++ ) ClosePort( port );
		SDL_QuitSubSystem( SDL_INIT_GAMEPAD );
		Initialized = false;
	}
	return 1;
}

extern "C" int scePadPortOpen( int port, int slot, void *buffer )
{
	( void )slot;
	( void )buffer;
	return port >= 0 && port < PadPorts ? 1 : 0;
}

extern "C" int scePadGetState( int port, int slot )
{
	( void )slot;
	std::lock_guard<std::mutex> lock( PadMutex );
	if( !Initialized || port < 0 || port >= PadPorts ) return 0;
	SDL_UpdateGamepads();
	RefreshGamepads();
	return ( Gamepads[ port ] != nullptr && SDL_GamepadConnected( Gamepads[ port ] ) ) ||
		port == 0 ? 6 : 0;
}

extern "C" int scePadInfoMode( int port, int slot, int infoMode, int argument )
{
	( void )port;
	( void )slot;
	( void )argument;
	if( infoMode == 1 || infoMode == 2 ) return 7;
	if( infoMode == 4 ) return 1;
	return 0;
}

extern "C" int scePadSetMainMode( int port, int slot, int lock, int mode )
{
	( void )port; ( void )slot; ( void )lock; ( void )mode;
	return 1;
}

extern "C" int scePadSetActAlign( int port, int slot, unsigned char const *parameters )
{
	( void )port; ( void )slot; ( void )parameters;
	return 1;
}

extern "C" int scePadInfoPressMode( int port, int slot )
{
	( void )port; ( void )slot;
	return 1;
}

extern "C" int scePadEnterPressMode( int port, int slot )
{
	( void )port; ( void )slot;
	return 1;
}

extern "C" int scePadRead( int port, int slot, void *data )
{
	( void )slot;
	std::lock_guard<std::mutex> lock( PadMutex );
#if defined( GS_ENABLE_DIAGNOSTICS )
	if( Initialized && ReadScriptedPad( port,
		static_cast<PadRawBuffer *>( data ) ) ) return 1;
#endif
	return Initialized && ReadPort( port, static_cast<PadRawBuffer *>( data ) ) ? 1 : 0;
}

extern "C" int scePadSetActDirect( int port, int slot, unsigned char *parameters )
{
	( void )slot;
	std::lock_guard<std::mutex> lock( PadMutex );
	if( !Initialized || port < 0 || port >= PadPorts || parameters == nullptr ||
		Gamepads[ port ] == nullptr ) return 0;
	unsigned short const low = static_cast<unsigned short>( parameters[ 1 ] * 257u );
	unsigned short const high = parameters[ 0 ] != 0 ? 0xffff : 0;
	return SDL_RumbleGamepad( Gamepads[ port ], low, high,
		low != 0 || high != 0 ? 1000u : 0u ) ? 1 : 0;
}
