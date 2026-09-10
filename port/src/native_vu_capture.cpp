#include "pc_runtime.h"
#include "native_vu_capture.h"

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <string>

namespace
{
	constexpr unsigned int CaptureVersion = 1;
	constexpr unsigned int CaptureKindCount = 13;
	constexpr unsigned int DefaultFrameCount = 4;
	constexpr unsigned int DefaultRecordCount = 2048;
	constexpr unsigned int DefaultFrameBytes = 8u * 1024u * 1024u;
	constexpr unsigned int MaxFrameStart = 1000000u;
	constexpr unsigned int MaxFrameCount = 120;
	constexpr unsigned int MaxRecordCount = 65536;
	constexpr unsigned int MaxFrameBytes = 64u * 1024u * 1024u;
	constexpr unsigned int MaxRecordBytes = 4u * 1024u * 1024u;
	constexpr unsigned int QwordBytes = 16u;
	constexpr unsigned int VuStateQwords = 12u;
	constexpr unsigned int ShadowMaskDirectQwords = 8u;
	constexpr unsigned int ShadowMaskPacketQwords = 10u;
	constexpr unsigned int TypedCommandCapacity = 256u;

	struct CaptureFileHeader
	{
		char magic[ 8 ];
		unsigned int version;
		unsigned int header_size;
	};

	struct CaptureFrameHeader
	{
		char magic[ 4 ];
		unsigned int frame_index;
		unsigned int buffer_index;
		unsigned int filter_mask;
	};

	struct CaptureRecordHeader
	{
		char magic[ 4 ];
		unsigned int kind;
		unsigned int frame_index;
		unsigned int sequence;
		unsigned int byte_count;
	};

	struct CaptureDmaRange
	{
		unsigned int address;
		unsigned int byte_count;
	};

	struct CaptureState
	{
		bool initialized;
		bool enabled;
		bool frame_active;
		unsigned int frame_start;
		unsigned int frame_count;
		unsigned int record_limit;
		unsigned int byte_limit;
		unsigned int filter_mask;
		unsigned int frame_index;
		unsigned int record_count;
		unsigned int frame_bytes;
		std::ofstream output;
	};

	CaptureState State{};
	GS_NATIVE_VU_MASK_COVER_COMMAND TypedCommands[ TypedCommandCapacity ]{};
	unsigned int TypedCommandCount = 0;
	unsigned int TypedSequence = 0;
	GS_NATIVE_VU_TYPED_CAPTURE_STATS TypedStats{};

	std::string ReadEnvironmentText( char const *name )
	{
#if defined( _MSC_VER )
		char *text = nullptr;
		size_t length = 0;
		std::string value;

		if( _dupenv_s( &text, &length, name ) != 0 || text == nullptr ){
			return value;
		}
		value.assign( text, length != 0 ? length - 1 : 0 );
		std::free( text );
		return value;
#else
		char const *text = GS_Environment( name );
		return text != nullptr ? text : "";
#endif
	}

	unsigned int ReadBoundedEnvironment( char const *name,
		unsigned int default_value, unsigned int maximum )
	{
		std::string text;
		char *end;
		unsigned long value;

		text = ReadEnvironmentText( name );
		if( text.empty() ) return default_value;
		end = nullptr;
		value = std::strtoul( text.c_str(), &end, 0 );
		if( end == text.c_str() || *end != '\0' ||
			value > static_cast<unsigned long>( maximum ) ){
			return default_value;
		}
		return static_cast<unsigned int>( value );
	}

	void InitializeCapture()
	{
		std::string path;
		std::string output_path;

		if( State.initialized ) return;
		State.initialized = true;
		path = ReadEnvironmentText( "GS_NATIVE_VU_CAPTURE" );
		if( path.empty() ) return;
		output_path = path == "1" ?
			"native-vu-capture.bin" : path;
		State.frame_start = ReadBoundedEnvironment(
			"GS_NATIVE_VU_CAPTURE_FRAME_START", 0, MaxFrameStart );
		State.frame_count = ReadBoundedEnvironment(
			"GS_NATIVE_VU_CAPTURE_FRAME_COUNT", DefaultFrameCount,
			MaxFrameCount );
		State.record_limit = ReadBoundedEnvironment(
			"GS_NATIVE_VU_CAPTURE_MAX_RECORDS", DefaultRecordCount,
			MaxRecordCount );
		State.byte_limit = ReadBoundedEnvironment(
			"GS_NATIVE_VU_CAPTURE_MAX_BYTES", DefaultFrameBytes,
			MaxFrameBytes );
		State.filter_mask = ReadBoundedEnvironment(
			"GS_NATIVE_VU_CAPTURE_MASK",
			( 1u << ( CaptureKindCount + 1 ) ) - 2u,
			std::numeric_limits<unsigned int>::max() );
		if( State.frame_count == 0 || State.record_limit == 0 ||
			State.byte_limit == 0 ) return;
		State.output.open( output_path, std::ios::binary | std::ios::trunc );
		if( !State.output ) return;
		{
			CaptureFileHeader header = { { 'G', 'S', 'V', 'U', 'C', 'A', 'P', '\0' },
				CaptureVersion, sizeof( CaptureFileHeader ) };
			State.output.write( reinterpret_cast<char const *>( &header ),
				sizeof( header ) );
		}
		State.enabled = State.output.good();
	}

	bool IsSelectedKind( unsigned int kind )
	{
		if( kind == 0 || kind > CaptureKindCount ) return false;
		return ( State.filter_mask & ( 1u << kind ) ) != 0;
	}

	bool IsMaskCoverKind( unsigned int kind )
	{
		return kind == GS_NATIVE_VU_CAPTURE_MAKE_SPOT ||
			kind == GS_NATIVE_VU_CAPTURE_SHADOW_MASK_DIRECT ||
			kind == GS_NATIVE_VU_CAPTURE_SHADOW_MASK_PACKET ||
			kind == GS_NATIVE_VU_CAPTURE_COVER_SHADOW;
	}

	int DecodeMaskCoverCapture( unsigned int kind, void const *data,
		unsigned int byte_count, GS_NATIVE_VU_MASK_COVER_COMMAND &command )
	{
		std::memset( &command, 0, sizeof( command ) );
		command.kind = kind;
		command.packet_bytes = byte_count;
		if( !IsMaskCoverKind( kind ) )
			return GS_NATIVE_VU_MASK_COVER_DECODE_UNKNOWN_KIND;
		if( data == nullptr || byte_count == 0u )
			return GS_NATIVE_VU_MASK_COVER_DECODE_INVALID_ARGUMENT;
		if( byte_count % QwordBytes != 0u )
			return GS_NATIVE_VU_MASK_COVER_DECODE_TRUNCATED;
		if( ( kind == GS_NATIVE_VU_CAPTURE_MAKE_SPOT ||
			kind == GS_NATIVE_VU_CAPTURE_COVER_SHADOW ) &&
			byte_count < VuStateQwords * QwordBytes )
			return GS_NATIVE_VU_MASK_COVER_DECODE_TRUNCATED;
		if( kind == GS_NATIVE_VU_CAPTURE_SHADOW_MASK_DIRECT &&
			byte_count != ShadowMaskDirectQwords * QwordBytes )
			return GS_NATIVE_VU_MASK_COVER_DECODE_TRUNCATED;
		if( kind == GS_NATIVE_VU_CAPTURE_SHADOW_MASK_PACKET &&
			byte_count != ShadowMaskPacketQwords * QwordBytes )
			return GS_NATIVE_VU_MASK_COVER_DECODE_TRUNCATED;

		switch( kind ){
		case GS_NATIVE_VU_CAPTURE_MAKE_SPOT:

			command.state_qword_count = VuStateQwords;
			command.target_frame_page = 0x144u;
			command.target_zbuf_page = 0x140u;
			command.target_width = 256u;
			command.target_height = 256u;
			command.known_fields =
				GS_NATIVE_VU_MASK_COVER_FIELD_FIXED_TARGET |
				GS_NATIVE_VU_MASK_COVER_FIELD_VU_STATE;
			command.missing_fields =
				GS_NATIVE_VU_MASK_COVER_MISSING_VU_PROGRAM |
				GS_NATIVE_VU_MASK_COVER_MISSING_GEOMETRY |
				GS_NATIVE_VU_MASK_COVER_MISSING_GIF_LAYOUT;
			break;
		case GS_NATIVE_VU_CAPTURE_SHADOW_MASK_DIRECT:

			command.direct_qword_count = ShadowMaskDirectQwords;
			command.known_fields =
				GS_NATIVE_VU_MASK_COVER_FIELD_DIRECT_PAYLOAD;
			command.missing_fields =
				GS_NATIVE_VU_MASK_COVER_MISSING_GEOMETRY |
				GS_NATIVE_VU_MASK_COVER_MISSING_GIF_LAYOUT |
				GS_NATIVE_VU_MASK_COVER_MISSING_COMPANION;
			break;
		case GS_NATIVE_VU_CAPTURE_SHADOW_MASK_PACKET:

			command.direct_qword_count = ShadowMaskDirectQwords;
			command.known_fields =
				GS_NATIVE_VU_MASK_COVER_FIELD_FIXED_MASK_PACKET;
			command.missing_fields =
				GS_NATIVE_VU_MASK_COVER_MISSING_GEOMETRY |
				GS_NATIVE_VU_MASK_COVER_MISSING_COMPANION;
			break;
		case GS_NATIVE_VU_CAPTURE_COVER_SHADOW:
			command.state_qword_count = VuStateQwords;
			command.known_fields = GS_NATIVE_VU_MASK_COVER_FIELD_VU_STATE;
			command.missing_fields =
				GS_NATIVE_VU_MASK_COVER_MISSING_VU_PROGRAM |
				GS_NATIVE_VU_MASK_COVER_MISSING_GEOMETRY |
				GS_NATIVE_VU_MASK_COVER_MISSING_GIF_LAYOUT;
			break;
		default:
			return GS_NATIVE_VU_MASK_COVER_DECODE_UNKNOWN_KIND;
		}
		return GS_NATIVE_VU_MASK_COVER_DECODE_OK;
	}

	void QueueTypedMaskCoverCommand( unsigned int kind, void const *data,
		unsigned int byte_count, unsigned int sequence )
	{
		if( !IsMaskCoverKind( kind ) ) return;
		GS_NATIVE_VU_MASK_COVER_COMMAND command{};
		int const status = DecodeMaskCoverCapture( kind, data, byte_count,
			command );
		if( status != GS_NATIVE_VU_MASK_COVER_DECODE_OK ){
			TypedStats.rejected_commands++;
			return;
		}
		command.frame_index = State.frame_index;
		command.sequence = sequence;
		TypedStats.decoded_commands++;
		if( TypedCommandCount >= TypedCommandCapacity ){
			TypedStats.dropped_commands++;
			return;
		}
		TypedCommands[ TypedCommandCount++ ] = command;
	}
}

extern "C" void GS_NativeVuCaptureBeginFrame( int buffer_index )
{
	CaptureFrameHeader header;

	TypedCommandCount = 0;
	TypedSequence = 0;
	InitializeCapture();
	if( !State.enabled ) return;
	State.frame_active = false;
	State.record_count = 0;
	State.frame_bytes = 0;
	if( State.frame_index >= State.frame_start &&
		State.frame_index - State.frame_start < State.frame_count ){
		std::memcpy( header.magic, "VUFR", sizeof( header.magic ) );
		header.frame_index = State.frame_index;
		header.buffer_index = static_cast<unsigned int>( buffer_index );
		header.filter_mask = State.filter_mask;
		State.output.write( reinterpret_cast<char const *>( &header ),
			sizeof( header ) );
		State.frame_active = State.output.good();
	}
	State.frame_index++;
}

extern "C" void GS_NativeVuCaptureRecord( unsigned int kind,
	void const *data, unsigned int byte_count )
{
	CaptureRecordHeader header;
	unsigned int const sequence = TypedSequence++;

	QueueTypedMaskCoverCommand( kind, data, byte_count, sequence );
	if( !State.frame_active || !IsSelectedKind( kind ) ||
		( byte_count != 0 && data == nullptr ) ||
		byte_count > MaxRecordBytes || State.record_count >= State.record_limit ||
		byte_count > State.byte_limit - State.frame_bytes ){
		return;
	}
	std::memcpy( header.magic, "VURC", sizeof( header.magic ) );
	header.kind = kind;
	header.frame_index = State.frame_index - 1;
	header.sequence = State.record_count;
	header.byte_count = byte_count;
	State.output.write( reinterpret_cast<char const *>( &header ),
		sizeof( header ) );
	if( byte_count != 0 ){
		State.output.write( static_cast<char const *>( data ), byte_count );
	}
	if( !State.output.good() ){
		State.frame_active = false;
		State.enabled = false;
		return;
	}
	State.record_count++;
	State.frame_bytes += byte_count;
}

extern "C" void GS_NativeVuCaptureRecordDmaRange( unsigned int address,
	unsigned int byte_count )
{
	CaptureDmaRange range;

	range.address = address;
	range.byte_count = byte_count;
	GS_NativeVuCaptureRecord( GS_NATIVE_VU_CAPTURE_FX_DMA_RANGE, &range,
		sizeof( range ) );
}

extern "C" int GS_NativeVuDecodeMaskCoverCapture( unsigned int kind,
	void const *data, unsigned int byte_count,
	GS_NATIVE_VU_MASK_COVER_COMMAND *command )
{
	if( command == nullptr ) return GS_NATIVE_VU_MASK_COVER_DECODE_INVALID_ARGUMENT;
	return DecodeMaskCoverCapture( kind, data, byte_count, *command );
}

extern "C" unsigned int GS_NativeVuCaptureDrainMaskCoverCommands(
	GS_NATIVE_VU_MASK_COVER_COMMAND *commands, unsigned int capacity )
{
	unsigned int count;

	if( commands == nullptr || capacity == 0u ) return 0u;
	count = TypedCommandCount < capacity ? TypedCommandCount : capacity;
	std::memcpy( commands, TypedCommands,
		static_cast<std::size_t>( count ) * sizeof( *commands ) );
	if( count < TypedCommandCount ){
		std::memmove( TypedCommands, TypedCommands + count,
			static_cast<std::size_t>( TypedCommandCount - count ) *
				sizeof( *TypedCommands ) );
	}
	TypedCommandCount -= count;
	return count;
}

extern "C" void GS_NativeVuCaptureGetTypedStats(
	GS_NATIVE_VU_TYPED_CAPTURE_STATS *stats )
{
	if( stats != nullptr ) *stats = TypedStats;
}
