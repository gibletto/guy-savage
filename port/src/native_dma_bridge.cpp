#include "pc_runtime.h"
#include "native_dma_address.h"
#include "native_dma_bridge.h"
#include "native_vu_capture.h"
#include "native_auto_packet.h"
#include "native_gs_transfer.h"
#include "native_texture_registry.h"
#include "pc_libdg_texture.h"
#include "mgs3_dmapack_abi.h"

#include <array>
#include <algorithm>
#include <cstddef>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <deque>
#include <limits>
#include <mutex>
#include <unordered_map>
#include <vector>


namespace
{
	std::array<bool, 2> Published{};
	std::array<bool, 2> Acquired{};
	std::mutex StateMutex;
	std::condition_variable BufferAvailable;
	std::deque<int> PublishedOrder;
	thread_local std::vector<unsigned char> AutoPacketData;
	thread_local void *AutoPacketOwner;
	thread_local int AutoPacketSkipDefault;
	thread_local bool AutoPacketActive;
	thread_local bool SuppressNextDmaTask;
	thread_local int CurrentDmaProducer;
	thread_local bool DmaTaskConversionActive;
	thread_local bool DmaTaskConversionFailed;
	thread_local unsigned long long DmaTaskCheckpoint;
	thread_local unsigned long long DmaTaskOwner;
	thread_local bool DmaTaskRawCommandQueued;
	thread_local unsigned int DmaTaskTypedCommandCount;
	thread_local unsigned int DmaTaskConversionFailureCode;
	thread_local unsigned int DmaTaskPrimLocalCount;
	thread_local unsigned int DmaTaskPrimRenderCount;
	thread_local unsigned int DmaTaskTraceFrame;
	unsigned int SkinQueueTraceCount;
	unsigned int PrimQueueTraceCount;
	struct ActiveReplacement
	{
		unsigned int operation;
		unsigned int sourceHandle;
		unsigned int destinationHandle;
		unsigned long long tex0;
	};
	thread_local std::unordered_map<void const *, ActiveReplacement>
		ActiveReplacements;
	struct DmapackCallback
	{
		GS_NATIVE_DMAPACK_RENDER_CALLBACK function;
		void *parameter;
	};
	thread_local std::unordered_map<void const *, DmapackCallback>
		DmapackCallbacks;
	constexpr unsigned int DmaTagIdMask = 0x70000000u;
	constexpr unsigned int DmaTagCnt = 0x10000000u;
	constexpr unsigned int DmaTagNext = 0x20000000u;
	constexpr unsigned int DmaTagRef = 0x30000000u;
	constexpr unsigned int DmaTagRefs = 0x40000000u;
	constexpr unsigned int DmaTagNativeDynamicTexture = DmaTagRefs;
	constexpr unsigned int DmaTagCall = 0x50000000u;
	constexpr unsigned int DmaTagRet = 0x60000000u;
	constexpr unsigned int DmaTagEnd = 0x70000000u;
	constexpr std::size_t DmaQwordSize = 16;
	constexpr std::size_t MaxFlattenedDmaBytes = 3 * 1024 * 1024;
	constexpr int MaxDmaTags = 131072;

	bool IsValidIndex( int index )
	{
		return index >= 0 && index < static_cast<int>( Published.size() );
	}

	int RecordTypedCommandResult( int result )
	{
		if( DmaTaskConversionActive ){
			DmaTaskTypedCommandCount++;
			if( result == 0 ){
				DmaTaskConversionFailed = true;
				if( DmaTaskConversionFailureCode == 0 ){
					DmaTaskConversionFailureCode = 1;
				}
			}
		}
		return result;
	}

	void ResetDmaTaskConversion()
	{
		if( DmaTaskCheckpoint != 0 ) GS_NativeRenderBufferRollback( DmaTaskCheckpoint );
		DmaTaskCheckpoint = 0;
		DmaTaskRawCommandQueued = false;
		DmaTaskConversionActive = false;
		DmaTaskConversionFailed = false;
		DmaTaskTypedCommandCount = 0;
		DmaTaskConversionFailureCode = 0;
		DmaTaskPrimLocalCount = 0;
		DmaTaskPrimRenderCount = 0;
	}

	bool SkinQueueTraceEnvPresent( char const *name )
	{
#if defined( _MSC_VER )
		char *value = nullptr;
		size_t length = 0;
		int const result = _dupenv_s( &value, &length, name );
		bool const present = result == 0 && value != nullptr && value[ 0 ] != '\0';
		if( value != nullptr ) std::free( value );
		return present;
#else
		char const *value = GS_Environment( name );
		return value != nullptr && value[ 0 ] != '\0';
#endif
	}

	unsigned int SkinQueueTraceEnvUnsigned( char const *name,
		unsigned int fallback )
	{
#if defined( _MSC_VER )
		char *value = nullptr;
		size_t length = 0;
		int const result = _dupenv_s( &value, &length, name );
		unsigned int parsed = fallback;
		if( result == 0 && value != nullptr && value[ 0 ] != '\0' ){
			parsed = static_cast<unsigned int>( std::strtoul( value, nullptr, 0 ) );
		}
		if( value != nullptr ) std::free( value );
		return parsed;
#else
		char const *value = GS_Environment( name );
		return value != nullptr && value[ 0 ] != '\0' ?
			static_cast<unsigned int>( std::strtoul( value, nullptr, 0 ) ) : fallback;
#endif
	}

	bool SkinQueueTraceThisFrame()
	{
		if( !SkinQueueTraceEnvPresent( "GS_TRACE_SKINQUEUE" ) ){
			return false;
		}
		unsigned int const from = SkinQueueTraceEnvUnsigned(
			"GS_TRACE_SKINQUEUE_FROM", 0u );
		unsigned int const to = SkinQueueTraceEnvUnsigned(
			"GS_TRACE_SKINQUEUE_TO",
			std::numeric_limits<unsigned int>::max() );
		return DmaTaskTraceFrame >= from && DmaTaskTraceFrame <= to;
	}

	void TraceSkinQueueDecision( bool rawSuppressed, int dmaSize,
		unsigned int typedCommandCount, unsigned int conversionFailureCode )
	{
		if( CurrentDmaProducer != GS_NATIVE_DMA_PRODUCER_SKINNED_OBJECTS ||
			!SkinQueueTraceThisFrame() ) return;
		unsigned int const requested = SkinQueueTraceEnvUnsigned(
			"GS_TRACE_SKINQUEUE_LIMIT", 64u );
		unsigned int const limit = std::min( requested, 512u );
		if( SkinQueueTraceCount >= limit ) return;
		SkinQueueTraceCount++;
		std::fprintf( stderr,
			"[skinqueue] frame=%u producer=%d local=%u render=%u "
			"typed=%u conversion=%u raw=%s bytes=%d\n",
			DmaTaskTraceFrame, CurrentDmaProducer, DmaTaskPrimLocalCount,
			DmaTaskPrimRenderCount, typedCommandCount, conversionFailureCode,
			rawSuppressed ? "suppressed" : "retained", dmaSize );
	}

	void TracePrimQueueDecision( bool rawSuppressed, int dmaSize,
		unsigned int typedCommandCount, unsigned int conversionFailureCode )
	{
		if( CurrentDmaProducer != GS_NATIVE_DMA_PRODUCER_MODEL_PARTS ||
			!SkinQueueTraceEnvPresent( "GS_TRACE_PRIMQUEUE" ) ) return;
		unsigned int const from = SkinQueueTraceEnvUnsigned(
			"GS_TRACE_PRIMQUEUE_FROM", 0u );
		unsigned int const to = SkinQueueTraceEnvUnsigned(
			"GS_TRACE_PRIMQUEUE_TO",
			std::numeric_limits<unsigned int>::max() );
		if( DmaTaskTraceFrame < from || DmaTaskTraceFrame > to ) return;
		unsigned int const requested = SkinQueueTraceEnvUnsigned(
			"GS_TRACE_PRIMQUEUE_LIMIT", 64u );
		unsigned int const limit = std::min( requested, 512u );
		if( PrimQueueTraceCount >= limit ) return;
		PrimQueueTraceCount++;
		std::fprintf( stderr,
			"[primqueue] frame=%u producer=%d local=%u render=%u "
			"typed=%u conversion=%u raw=%s bytes=%d\n",
			DmaTaskTraceFrame, CurrentDmaProducer, DmaTaskPrimLocalCount,
			DmaTaskPrimRenderCount, typedCommandCount, conversionFailureCode,
			rawSuppressed ? "suppressed" : "retained", dmaSize );
	}

	void ResetAutoPacket()
	{
		AutoPacketData.clear();
		AutoPacketOwner = nullptr;
		AutoPacketSkipDefault = 0;
		AutoPacketActive = false;
	}

	bool AppendBytes( std::vector<unsigned char> &output,
		void const *source, std::size_t size )
	{
		if( source == nullptr || size > MaxFlattenedDmaBytes - output.size() ){
			return false;
		}
		auto const *bytes = static_cast<unsigned char const *>( source );
		output.insert( output.end(), bytes, bytes + size );
		return true;
	}

	bool AppendNormalizedTag( std::vector<unsigned char> &output,
		unsigned int const *tag, unsigned int normalizedId,
		void const *payload, std::size_t payloadSize )
	{
		unsigned int normalized[ 4 ] = {
			( tag[ 0 ] & ~DmaTagIdMask ) | normalizedId,
			0,
			tag[ 2 ],
			tag[ 3 ]
		};
		return AppendBytes( output, normalized, sizeof( normalized ) ) &&
			( payloadSize == 0 || AppendBytes( output, payload, payloadSize ) );
	}

	bool AppendTerminalTag( std::vector<unsigned char> &output,
		unsigned int const *tag, void const *payload, std::size_t payloadSize )
	{
		if( payloadSize != 0 || tag[ 2 ] != 0 || tag[ 3 ] != 0 ){
			if( !AppendNormalizedTag( output, tag, DmaTagCnt,
				payload, payloadSize ) ) return false;
		}
		unsigned int const endTag[ 4 ] = { DmaTagEnd, 0, 0, 0 };
		return AppendBytes( output, endTag, sizeof( endTag ) );
	}

	bool DecodeLoadTransfer( DG_LOADIMAGE const &packet,
		GS_NATIVE_GS_TRANSFER &transfer )
	{
		return GS_NativeDecodeGsTransfer( packet.bitbltbuf.data,
			packet.trxpos.data, packet.trxreg.data, packet.trxdir.data,
			&transfer ) != 0;
	}

	bool DecodeMoveTransfer( DG_MOVEIMAGE const &packet,
		GS_NATIVE_GS_TRANSFER &transfer )
	{
		return GS_NativeDecodeGsTransfer( packet.bitbltbuf.data,
			packet.trxpos.data, packet.trxreg.data, packet.trxdir.data,
			&transfer ) != 0;
	}

	bool AppendReplacement( std::vector<unsigned char> &output,
		void const *replacement, ActiveReplacement const &active )
	{
		GS_NATIVE_UPDATE_DYNAMIC_TEXTURE command{};
		command.operation = active.operation;
		command.source_handle = active.sourceHandle;
		command.destination_handle = active.destinationHandle;
		command.tex0 = active.tex0;
		void const *texelData = nullptr;
		void const *paletteData = nullptr;
		if( active.operation == GS_NATIVE_DYNAMIC_TEXTURE_LOAD ){
			auto const *load = static_cast<DG_TEX_LOADREPLACE const *>( replacement );
			GS_NATIVE_GS_TRANSFER texel{};
			GS_NATIVE_GS_TRANSFER palette{};
			if( !DecodeLoadTransfer( load->texel_load, texel ) ||
				!DecodeLoadTransfer( load->clut_load, palette ) ) return false;
			unsigned int const texelQwords = load->texel_load.dmatag1.qwcTag & 0xffffu;
			unsigned int const paletteQwords =
				load->clut_load.dmatag1.qwcTag & 0xffffu;
			if( texelQwords != GS_NativeGsTransferExpectedQwords( &texel ) ||
				paletteQwords != GS_NativeGsTransferExpectedQwords( &palette ) ){
				return false;
			}
			command.texel_data_size = texelQwords * 16u;
			command.palette_data_size = paletteQwords * 16u;
			command.texel_width = texel.width;
			command.texel_height = texel.height;
			command.texel_format = texel.destination_format;
			command.palette_width = palette.width;
			command.palette_height = palette.height;
			command.palette_format = palette.destination_format;
			texelData = GS_NativeDmaPointer( load->texel_load.dmatag1.addr );
			paletteData = GS_NativeDmaPointer( load->clut_load.dmatag1.addr );
			if( ( command.texel_data_size != 0 && texelData == nullptr ) ||
				( command.palette_data_size != 0 && paletteData == nullptr ) ){
				return false;
			}
		}
		std::size_t const payloadSize = sizeof( command ) +
			command.texel_data_size + command.palette_data_size;
		if( ( payloadSize & ( DmaQwordSize - 1u ) ) != 0 ||
			payloadSize / DmaQwordSize > 0xffffu ) return false;
		unsigned int const tag[ 4 ] = {
			DmaTagNativeDynamicTexture |
				static_cast<unsigned int>( payloadSize / DmaQwordSize ),
			0, 0, 0
		};
		return AppendBytes( output, tag, sizeof( tag ) ) &&
			AppendBytes( output, &command, sizeof( command ) ) &&
			( command.texel_data_size == 0 || AppendBytes( output, texelData,
				command.texel_data_size ) ) &&
			( command.palette_data_size == 0 || AppendBytes( output, paletteData,
				command.palette_data_size ) );
	}

	bool FlattenDmaChain( void const *root, std::vector<unsigned char> &output )
	{
		auto const *tag = static_cast<unsigned int const *>( root );
		std::vector<unsigned int const *> returnStack;
		output.clear();
		for( int tagCount = 0; tag != nullptr && tagCount < MaxDmaTags;
			tagCount++ ){
			unsigned int const qwc = tag[ 0 ] & 0xffffu;
			unsigned int const id = tag[ 0 ] & DmaTagIdMask;
			std::size_t const payloadSize =
				static_cast<std::size_t>( qwc ) * DmaQwordSize;
			auto const *inlinePayload = reinterpret_cast<unsigned char const *>(
				tag + 4 );
			/* Only the tags that reference memory carry an address word; a
			   CNT tag's word 1 is whatever the producer left there. */
			auto const *addressPayload = id == DmaTagCnt ? nullptr :
				static_cast<unsigned char const *>(
					GS_NativeDmaPointer( tag[ 1 ] ) );

			switch( id ){
			case DmaTagCnt:
				if( !AppendNormalizedTag( output, tag, DmaTagCnt,
					inlinePayload, payloadSize ) ) return false;
				tag = reinterpret_cast<unsigned int const *>(
					inlinePayload + payloadSize );
				break;
			case DmaTagNext:
				if( !AppendNormalizedTag( output, tag, DmaTagCnt,
					inlinePayload, payloadSize ) ) return false;
				tag = reinterpret_cast<unsigned int const *>( addressPayload );
				break;
			case DmaTagRef:
			case DmaTagRefs:
				if( !AppendNormalizedTag( output, tag, DmaTagCnt,
					addressPayload, payloadSize ) ) return false;
				tag += 4;
				break;
			case DmaTagCall:
				{
					auto const active = ActiveReplacements.find( addressPayload );
					if( active != ActiveReplacements.end() ){
						if( payloadSize != 0 && !AppendNormalizedTag( output, tag,
							DmaTagCnt, inlinePayload, payloadSize ) ) return false;
						if( !AppendReplacement( output, addressPayload,
							active->second ) ) return false;
						tag = reinterpret_cast<unsigned int const *>(
							inlinePayload + payloadSize );
						break;
					}
				}
				if( !AppendNormalizedTag( output, tag, DmaTagCnt,
					inlinePayload, payloadSize ) ) return false;
				returnStack.push_back( reinterpret_cast<unsigned int const *>(
					inlinePayload + payloadSize ) );
				tag = reinterpret_cast<unsigned int const *>( addressPayload );
				break;
			case DmaTagRet:
				if( returnStack.empty() ){
					return AppendTerminalTag( output, tag, inlinePayload,
						payloadSize );
				}
				if( !AppendNormalizedTag( output, tag, DmaTagCnt,
					inlinePayload, payloadSize ) ) return false;
				tag = returnStack.back();
				returnStack.pop_back();
				break;
			case DmaTagEnd:
				return AppendTerminalTag( output, tag,
					inlinePayload, payloadSize );
			default:
				return AppendTerminalTag( output, tag,
					addressPayload, payloadSize );
			}
		}
		return false;
	}
}

extern "C" int GS_NativeRenderBeginDmaFrame( int buffer_index )
{
	int result;

	std::unique_lock<std::mutex> lock( StateMutex );
	if( !IsValidIndex( buffer_index ) ){
		return 0;
	}
	BufferAvailable.wait( lock, [buffer_index] {
		return !Published[ buffer_index ] && !Acquired[ buffer_index ];
	} );
	GS_NativeRenderBufferSetWriterThread();
	SuppressNextDmaTask = false;
	SkinQueueTraceCount = 0;
	ResetDmaTaskConversion();
	result = GS_NativeRenderBufferSetWritable( buffer_index ) &&
		GS_NativeRenderBufferClear();
	if( result ) GS_NativeVuCaptureBeginFrame( buffer_index );
	return result;
}

extern "C" int GS_NativeRenderQueueFrameFirst( void )
{
	return GS_NativeRenderBufferAddCommand( GS_RCMD_FRAME_FIRST_PACKET,
		nullptr );
}

extern "C" int GS_NativeRenderQueueViewport( int x, int y,
	int width, int height )
{
	GS_NATIVE_SET_VIEWPORT *packet = static_cast<GS_NATIVE_SET_VIEWPORT *>(
		GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_SET_VIEWPORT ) ) );
	if( packet == nullptr ) return 0;
	packet->x = x;
	packet->y = y;
	packet->width = width;
	packet->height = height;
	return GS_NativeRenderBufferAddCommand( GS_RCMD_SET_VIEWPORT, packet );
}

extern "C" int GS_NativeRenderQueueClearViewport(
	unsigned int clear_color, int clear_flags )
{
	GS_NATIVE_CLEAR_VIEWPORT *packet =
		static_cast<GS_NATIVE_CLEAR_VIEWPORT *>( GS_NativeRenderBufferAlloc(
			sizeof( GS_NATIVE_CLEAR_VIEWPORT ) ) );
	if( packet == nullptr ) return 0;
	packet->clear_color = clear_color;
	packet->clear_flags = clear_flags;
	return GS_NativeRenderBufferAddCommand( GS_RCMD_CLEAR_VIEWPORT, packet );
}

extern "C" int GS_NativeRenderQueueFrameInit(
	unsigned long long test_value, unsigned long long tex1_value,
	unsigned long long zbuf_value, unsigned int fog_color )
{
	GS_NATIVE_FRAME_INIT_PACKET *packet =
		static_cast<GS_NATIVE_FRAME_INIT_PACKET *>( GS_NativeRenderBufferAlloc(
			sizeof( GS_NATIVE_FRAME_INIT_PACKET ) ) );
	if( packet == nullptr ) return 0;
	packet->test_value = test_value;
	packet->tex1_value = tex1_value;
	packet->zbuf_value = zbuf_value;
	packet->fog_color = fog_color;
	packet->reserved = 0;
	return GS_NativeRenderBufferAddCommand( GS_RCMD_FRAME_INIT_PACKET,
		packet );
}

extern "C" int GS_NativeRenderQueuePostFxMono(
	GS_NATIVE_POSTFX_MONO const *source )
{
	if( source == nullptr ) return 0;
	auto *packet = static_cast<GS_NATIVE_POSTFX_MONO *>(
		GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_POSTFX_MONO ) ) );
	if( packet == nullptr ) return 0;
	std::memcpy( packet, source, sizeof( *packet ) );
	return GS_NativeRenderBufferAddCommand( GS_RCMD_POSTFX_MONO, packet );
}

extern "C" int GS_NativeRenderSetDmapackCallback( void const *dmapack,
	GS_NATIVE_DMAPACK_RENDER_CALLBACK callback, void *parameter )
{
	if( dmapack == nullptr || callback == nullptr ) return 0;
	DmapackCallbacks[ dmapack ] = { callback, parameter };
	return 1;
}

extern "C" void GS_NativeRenderClearDmapackCallback(
	void const *dmapack )
{
	if( dmapack != nullptr ) DmapackCallbacks.erase( dmapack );
}

extern "C" int GS_NativeRenderQueueDmapackCallback(
	void const *dmapack )
{
	auto const callback = DmapackCallbacks.find( dmapack );
	if( callback == DmapackCallbacks.end() ) return 0;
	return callback->second.function( callback->second.parameter ) ? 1 : -1;
}

extern "C" int GS_NativeRenderQueueObjInit(
	GS_NATIVE_OBJ_INIT_PACKET const *source )
{
	if( source == nullptr ) return RecordTypedCommandResult( 0 );
	auto *packet = static_cast<GS_NATIVE_OBJ_INIT_PACKET *>(
		GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_OBJ_INIT_PACKET ) ) );
	if( packet == nullptr ) return RecordTypedCommandResult( 0 );
	std::memcpy( packet, source, sizeof( *packet ) );
	return RecordTypedCommandResult( GS_NativeRenderBufferAddCommand(
		GS_RCMD_OBJ_INIT_PACKET, packet ) );
}

extern "C" int GS_NativeRenderQueueStaticObject(
	GS_NATIVE_STATIC_OBJECT_SOURCE const *source )
{
	unsigned int const size = GS_NativeStaticObjectCommandSize( source );
	if( size == 0 ) return RecordTypedCommandResult( 0 );
	auto *command = static_cast<GS_NATIVE_STATIC_OBJECT_COMMAND *>(
		GS_NativeRenderBufferAlloc( static_cast<int>( size ) ) );
	if( command == nullptr ) return RecordTypedCommandResult( 0 );
	command->size = size;
	command->subtype = GS_NATIVE_STATIC_OBJECT_SUBTYPE;
	command->version = GS_NATIVE_STATIC_OBJECT_VERSION;
	command->flags = source->flags;
	command->texture_id = source->texture_id;
	command->texture_handle = source->texture_handle;
	command->pass = source->pass;
	command->matrix_upload_qwc = source->matrix_upload_qwc;
	command->matrix_count = source->matrix_count;
	command->matrix_upload_bytes = source->matrix_upload_qwc * 16u;
	command->matrix_stream_bytes = source->matrix_count * 64u;
	std::memcpy( command->texture_state, source->texture_state,
		sizeof( command->texture_state ) );
	std::memcpy( command->vu_packet, source->vu_packet,
		sizeof( command->vu_packet ) );
	auto *tail = reinterpret_cast<unsigned char *>( command + 1 );
	if( command->matrix_upload_bytes != 0 ){
		std::memcpy( tail, source->matrix_upload, command->matrix_upload_bytes );
	}
	if( command->matrix_stream_bytes != 0 ){
		std::memcpy( tail + command->matrix_upload_bytes, source->matrix_stream,
			command->matrix_stream_bytes );
	}
	return RecordTypedCommandResult( GS_NativeRenderBufferAddCommand(
		GS_RCMD_GUY_STATIC_OBJECT, command ) );
}

extern "C" void GS_NativeRenderSetDmaProducer( int producer_id )
{
	CurrentDmaProducer = producer_id;
}

extern "C" void GS_NativeRenderSetDmaTraceFrame( unsigned int frame )
{
	DmaTaskTraceFrame = frame;
}

extern "C" void GS_NativeRenderBeginDmaTaskConversion( void )
{
	ResetDmaTaskConversion();
	DmaTaskOwner = 0;
	DmaTaskConversionActive = true;
	DmaTaskConversionFailed = false;
	DmaTaskTypedCommandCount = 0;
	DmaTaskConversionFailureCode = 0;
}

extern "C" int GS_NativeRenderBeginDmaTaskTransaction( unsigned long long *owner )
{
	if( owner == nullptr || !DmaTaskConversionActive || DmaTaskCheckpoint != 0 ||
		!GS_NativeRenderBufferCheckpoint( &DmaTaskCheckpoint ) ) return 0;
	DmaTaskOwner = DmaTaskCheckpoint;
	*owner = DmaTaskOwner;
	return 1;
}

extern "C" int GS_NativeRenderOwnsDmaTaskTransaction( unsigned long long owner )
{
	return owner != 0 && owner == DmaTaskOwner;
}

extern "C" int GS_NativeRenderCommitDmaTaskTransaction( void )
{
	if( !DmaTaskConversionActive || DmaTaskConversionFailed ||
		!GS_NativeRenderBufferCommit( DmaTaskCheckpoint ) ) return 0;
	DmaTaskCheckpoint = 0;
	SuppressNextDmaTask = true;
	return 1;
}

extern "C" int GS_NativeRenderCommitRawDmaTaskTransaction(
	unsigned long long owner )
{
	if( owner == 0 || owner != DmaTaskOwner || !DmaTaskConversionActive ||
		DmaTaskCheckpoint == 0 || !DmaTaskRawCommandQueued ||
		DmaTaskConversionFailed || !GS_NativeRenderBufferCommit( DmaTaskCheckpoint ) ) return 0;
	DmaTaskCheckpoint = 0;
	SuppressNextDmaTask = false;
	ResetDmaTaskConversion();
	DmaTaskOwner = 0;
	return 1;
}

extern "C" void GS_NativeRenderCancelDmaTaskConversion( void )
{
	ResetDmaTaskConversion();
	SuppressNextDmaTask = false;
}

extern "C" int GS_NativeRenderAbortDmaTaskTransaction( void )
{
	if( !GS_NativeRenderBufferRollback( DmaTaskCheckpoint ) ) return 0;
	DmaTaskCheckpoint = 0;
	SuppressNextDmaTask = false;
	ResetDmaTaskConversion();
	return 1;
}

extern "C" void GS_NativeRenderMarkDmaTaskConversionFailureAt(
	unsigned int code )
{
	if( DmaTaskConversionActive ){
		DmaTaskConversionFailed = true;
		if( DmaTaskConversionFailureCode == 0 ){
			DmaTaskConversionFailureCode = code != 0 ? code : 2;
		}
	}
}

extern "C" int GS_NativeRenderSuppressConvertedDmaTask( void )
{
	if( !DmaTaskConversionActive || DmaTaskConversionFailed ) return 0;
	SuppressNextDmaTask = true;
	return 1;
}

extern "C" int GS_NativeRenderQueueInlineGsPacket( void const *source,
	unsigned int qword_count )
{
	if( source == nullptr || qword_count < 2u || qword_count > 65536u ){
		return RecordTypedCommandResult( 0 );
	}
	unsigned int header[ 4 ];
	std::memcpy( header, source, sizeof( header ) );
	unsigned int const id = header[ 0 ] & DmaTagIdMask;
	unsigned int const vif = ( header[ 3 ] >> 24u ) & 0x7fu;
	unsigned int const flush = ( header[ 2 ] >> 24u ) & 0x7fu;
	if( ( id != DmaTagCnt && id != DmaTagRet && id != DmaTagEnd ) ||
		( header[ 0 ] & 0xffffu ) != qword_count - 1u ||
		( vif != 0x50u && vif != 0x51u ) ||
		( header[ 3 ] & 0xffffu ) != qword_count - 1u ||
		( flush != 0u && flush != 0x10u && flush != 0x11u && flush != 0x13u ) ){
		return RecordTypedCommandResult( 0 );
	}
	int const bytes = static_cast<int>( ( qword_count + 1u ) * DmaQwordSize );
	auto *owned = static_cast<unsigned int *>( GS_NativeRenderBufferAlloc( bytes ) );
	auto *task = static_cast<GS_NATIVE_DMA_TASK_COMMAND *>(
		GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_DMA_TASK_COMMAND ) ) );
	auto *packet = static_cast<GS_NATIVE_RENDER_DMAPACK *>(
		GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_RENDER_DMAPACK ) ) );
	if( owned == nullptr || task == nullptr || packet == nullptr ){
		return RecordTypedCommandResult( 0 );
	}
	std::memcpy( owned, source, qword_count * DmaQwordSize );
	owned[ 0 ] = DmaTagCnt | ( qword_count - 1u );
	owned[ 1 ] = 0u;
	unsigned int const end[ 4 ] = { DmaTagEnd, 0u, 0u, 0u };
	std::memcpy( owned + qword_count * 4u, end, sizeof( end ) );
	*task = {};
	task->producer_id = CurrentDmaProducer;
	task->dma_ptr = owned;
	task->dma_size = bytes;
	task->typed_command_count = 1u;
	*packet = { task, owned, bytes, 0u };
	return RecordTypedCommandResult( GS_NativeRenderBufferAddCommand(
		GS_RCMD_DMAPACK_DIRECT, packet ) );
}

extern "C" int GS_NativeRenderQueuePrimInit(
	GS_NATIVE_PRIM_INIT_PACKET const *source )
{
	if( source == nullptr ) return RecordTypedCommandResult( 0 );
	auto *packet = static_cast<GS_NATIVE_PRIM_INIT_PACKET *>(
		GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_PRIM_INIT_PACKET ) ) );
	if( packet == nullptr ) return RecordTypedCommandResult( 0 );
	std::memcpy( packet, source, sizeof( *packet ) );
	return RecordTypedCommandResult( GS_NativeRenderBufferAddCommand(
		GS_RCMD_PRIM_INIT_PACKET, packet ) );
}

extern "C" int GS_NativeRenderQueuePrimLocal(
	GS_NATIVE_PRIM_LOCAL_PARAM const *source )
{
	if( source == nullptr ) return RecordTypedCommandResult( 0 );
	auto *packet = static_cast<GS_NATIVE_PRIM_LOCAL_PARAM *>(
		GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_PRIM_LOCAL_PARAM ) ) );
	if( packet == nullptr ) return RecordTypedCommandResult( 0 );
	std::memcpy( packet, source, sizeof( *packet ) );
	int const queued = GS_NativeRenderBufferAddCommand(
		GS_RCMD_PRIM_LOCAL_PARAM, packet );
	if( queued && DmaTaskConversionActive ) DmaTaskPrimLocalCount++;
	return RecordTypedCommandResult( queued );
}

extern "C" int GS_NativeRenderQueuePrimRender(
	GS_NATIVE_PRIM_RENDER_PACKET const *source,
	void const *position_data, void const *attribute_data )
{
	if( source == nullptr || source->position_data_size == 0 ||
		source->attribute_data_size == 0 || position_data == nullptr ||
		attribute_data == nullptr ) return RecordTypedCommandResult( 0 );
	std::size_t totalSize = sizeof( GS_NATIVE_PRIM_RENDER_PACKET );
	if( source->position_data_size > std::numeric_limits<std::size_t>::max() -
		totalSize ) return RecordTypedCommandResult( 0 );
	totalSize += source->position_data_size;
	if( source->attribute_data_size > std::numeric_limits<std::size_t>::max() -
		totalSize ) return RecordTypedCommandResult( 0 );
	totalSize += source->attribute_data_size;
	if( totalSize > static_cast<std::size_t>(
		std::numeric_limits<int>::max() ) ) return RecordTypedCommandResult( 0 );
	auto *packet = static_cast<GS_NATIVE_PRIM_RENDER_PACKET *>(
		GS_NativeRenderBufferAlloc( static_cast<int>( totalSize ) ) );
	if( packet == nullptr ) return RecordTypedCommandResult( 0 );
	std::memcpy( packet, source, sizeof( *packet ) );
	auto *payload = reinterpret_cast<unsigned char *>( packet + 1 );
	std::memcpy( payload, position_data, source->position_data_size );
	std::memcpy( payload + source->position_data_size, attribute_data,
		source->attribute_data_size );
	int const queued = GS_NativeRenderBufferAddCommand(
		GS_RCMD_PRIM_RENDER_PACKET, packet );
	if( queued && DmaTaskConversionActive ) DmaTaskPrimRenderCount++;
	return RecordTypedCommandResult( queued );
}

extern "C" int GS_NativeRenderQueueMdbLocal(
	GS_NATIVE_MDB_LOCAL_PARAM const *source )
{
	if( source == nullptr ) return RecordTypedCommandResult( 0 );
	auto *packet = static_cast<GS_NATIVE_MDB_LOCAL_PARAM *>(
		GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_MDB_LOCAL_PARAM ) ) );
	if( packet == nullptr ) return RecordTypedCommandResult( 0 );
	std::memcpy( packet, source, sizeof( *packet ) );
	return RecordTypedCommandResult( GS_NativeRenderBufferAddCommand(
		GS_RCMD_MDB_LOCAL_PARAM, packet ) );
}

extern "C" int GS_NativeRenderQueueMdbWrap(
	GS_NATIVE_MDB_WRAP_PACKET const *source )
{
	if( source == nullptr ) return RecordTypedCommandResult( 0 );
	auto *packet = static_cast<GS_NATIVE_MDB_WRAP_PACKET *>(
		GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_MDB_WRAP_PACKET ) ) );
	if( packet == nullptr ) return RecordTypedCommandResult( 0 );
	std::memcpy( packet, source, sizeof( *packet ) );
	return RecordTypedCommandResult( GS_NativeRenderBufferAddCommand(
		GS_RCMD_MDB_WRAP_PACKET, packet ) );
}

extern "C" int GS_NativeRenderQueueMdbRender(
	GS_NATIVE_MDB_RENDER const *source, void const *vertex_data )
{
	return GS_NativeRenderQueueMdbRenderColors( source, vertex_data, nullptr );
}

extern "C" int GS_NativeRenderQueueMdbRenderColors(
	GS_NATIVE_MDB_RENDER const *source, void const *vertex_data, void const *color_data )
{
	std::size_t totalSize;
	GS_NATIVE_MDB_RENDER *packet;
	if( source == nullptr || source->vertex_data_size == 0 ||
		source->vertex_data_size > static_cast<unsigned int>(
			std::numeric_limits<int>::max() ) - sizeof( GS_NATIVE_MDB_RENDER ) ){
		return RecordTypedCommandResult( 0 );
	}
	if( source->mesh_handle == 0 && vertex_data == nullptr ){
		return RecordTypedCommandResult( 0 );
	}
	if( source->color_data_size != 0 && ( color_data == nullptr ||
		source->vertex_count > 65535u ||
		source->color_data_size != source->vertex_count * 4u ) ){
		return RecordTypedCommandResult( 0 );
	}
	totalSize = sizeof( GS_NATIVE_MDB_RENDER );
	if( source->mesh_handle == 0 ) totalSize += source->vertex_data_size;
	if( source->color_data_size > std::numeric_limits<std::size_t>::max() - totalSize ){
		return RecordTypedCommandResult( 0 );
	}
	totalSize += source->color_data_size;
	if( totalSize > static_cast<std::size_t>(
		std::numeric_limits<int>::max() ) ) return RecordTypedCommandResult( 0 );
	packet = static_cast<GS_NATIVE_MDB_RENDER *>(
		GS_NativeRenderBufferAlloc( static_cast<int>( totalSize ) ) );
	if( packet == nullptr ) return RecordTypedCommandResult( 0 );
	std::memcpy( packet, source, sizeof( *packet ) );
	if( source->mesh_handle == 0 ){
		std::memcpy( packet + 1, vertex_data, source->vertex_data_size );
	}
	if( source->color_data_size != 0 ){
		auto *colors = reinterpret_cast<unsigned char *>( packet + 1 ) +
			( source->mesh_handle == 0 ? source->vertex_data_size : 0u );
		std::memcpy( colors, color_data, source->color_data_size );
	}
	return RecordTypedCommandResult( GS_NativeRenderBufferAddCommand(
		GS_RCMD_MDB_RENDER, packet ) );
}

extern "C" int GS_NativeRenderQueueEvmInit(
	GS_NATIVE_EVM_INIT_PACKET const *source )
{
	if( source == nullptr ) return RecordTypedCommandResult( 0 );
	auto *packet = static_cast<GS_NATIVE_EVM_INIT_PACKET *>(
		GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_EVM_INIT_PACKET ) ) );
	if( packet == nullptr ) return RecordTypedCommandResult( 0 );
	std::memcpy( packet, source, sizeof( *packet ) );
	return RecordTypedCommandResult( GS_NativeRenderBufferAddCommand(
		GS_RCMD_EVM_INIT_PACKET, packet ) );
}

extern "C" int GS_NativeRenderQueueEvmLocal(
	GS_NATIVE_EVM_LOCAL_PARAM const *source, void const *matrix_data )
{
	if( source == nullptr || source->matrix_count == 0 ||
		source->matrix_data_size == 0 || matrix_data == nullptr ){
		return RecordTypedCommandResult( 0 );
	}
	std::size_t totalSize = sizeof( GS_NATIVE_EVM_LOCAL_PARAM );
	if( source->matrix_data_size > std::numeric_limits<std::size_t>::max() -
		totalSize ) return RecordTypedCommandResult( 0 );
	totalSize += source->matrix_data_size;
	if( totalSize > static_cast<std::size_t>(
		std::numeric_limits<int>::max() ) ) return RecordTypedCommandResult( 0 );
	auto *packet = static_cast<GS_NATIVE_EVM_LOCAL_PARAM *>(
		GS_NativeRenderBufferAlloc( static_cast<int>( totalSize ) ) );
	if( packet == nullptr ) return RecordTypedCommandResult( 0 );
	std::memcpy( packet, source, sizeof( *packet ) );
	std::memcpy( packet + 1, matrix_data, source->matrix_data_size );
	return RecordTypedCommandResult( GS_NativeRenderBufferAddCommand(
		GS_RCMD_EVM_LOCAL_PARAM, packet ) );
}

extern "C" int GS_NativeRenderQueueEvmRender(
	GS_NATIVE_EVM_RENDER const *source )
{
	if( source == nullptr ) return RecordTypedCommandResult( 0 );
	auto *packet = static_cast<GS_NATIVE_EVM_RENDER *>(
		GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_EVM_RENDER ) ) );
	if( packet == nullptr ) return RecordTypedCommandResult( 0 );
	std::memcpy( packet, source, sizeof( *packet ) );
	return RecordTypedCommandResult( GS_NativeRenderBufferAddCommand(
		GS_RCMD_EVM_RENDER, packet ) );
}

extern "C" int GS_NativeRenderQueueEvmRenderMulti(
	GS_NATIVE_EVM_RENDER const *source )
{
	if( source == nullptr ) return RecordTypedCommandResult( 0 );
	auto *packet = static_cast<GS_NATIVE_EVM_RENDER *>(
		GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_EVM_RENDER ) ) );
	if( packet == nullptr ) return RecordTypedCommandResult( 0 );
	std::memcpy( packet, source, sizeof( *packet ) );
	return RecordTypedCommandResult( GS_NativeRenderBufferAddCommand(
		GS_RCMD_EVM_RENDER_MULTI, packet ) );
}

extern "C" void GS_NativeRenderSuppressNextDmaTask( void )
{
	SuppressNextDmaTask = true;
}

extern "C" int GS_NativeRenderActivateMoveReplacement(
	void const *replacement )
{
	auto const *move = static_cast<DG_TEX_MOVEREPLACE const *>( replacement );
	if( move == nullptr ) return 0;
	GS_NATIVE_GS_TRANSFER transfer{};
	if( !DecodeMoveTransfer( move->texel_move, transfer ) ||
		transfer.transfer_direction != 2u ) return 0;
	unsigned int const sourceHandle = GS_NativeTextureFindByGsRegion(
		transfer.source_base_64, transfer.source_format, transfer.source_x,
		transfer.source_y, transfer.width, transfer.height );
	unsigned int const destinationHandle = GS_NativeTextureFindByGsRegion(
		transfer.destination_base_64, transfer.destination_format,
		transfer.destination_x, transfer.destination_y, transfer.width,
		transfer.height );
	GS_NATIVE_TEXTURE_INFO destination{};
	if( sourceHandle == 0 || destinationHandle == 0 ||
		!GS_NativeTextureCopyInfo( destinationHandle, &destination ) ) return 0;
	ActiveReplacements[ replacement ] = { GS_NATIVE_DYNAMIC_TEXTURE_MOVE,
		sourceHandle, destinationHandle, destination.tex0 };
	return 1;
}

extern "C" int GS_NativeRenderActivateLoadReplacement(
	void const *replacement )
{
	auto const *load = static_cast<DG_TEX_LOADREPLACE const *>( replacement );
	if( load == nullptr ) return 0;
	GS_NATIVE_GS_TRANSFER transfer{};
	if( !DecodeLoadTransfer( load->texel_load, transfer ) ||
		transfer.transfer_direction != 0u ) return 0;
	unsigned int const destinationHandle = GS_NativeTextureFindByGsRegion(
		transfer.destination_base_64, transfer.destination_format,
		transfer.destination_x, transfer.destination_y, transfer.width,
		transfer.height );
	GS_NATIVE_TEXTURE_INFO destination{};
	if( destinationHandle == 0 ||
		!GS_NativeTextureCopyInfo( destinationHandle, &destination ) ) return 0;
	ActiveReplacements[ replacement ] = { GS_NATIVE_DYNAMIC_TEXTURE_LOAD,
		0, destinationHandle, destination.tex0 };
	return 1;
}

extern "C" void GS_NativeRenderDeactivateReplacement(
	void const *replacement )
{
	if( replacement != nullptr ) ActiveReplacements.erase( replacement );
}

static int QueueRawDmaTask( int dma_type, void *dma_ptr, int dma_size,
	void *store_addr, int store_qwc, unsigned int typedCommandCount,
	unsigned int conversionFailureCode )
{
	void *owned_dma = dma_ptr;
	if( dma_ptr != nullptr && dma_size > 0 ){
		std::vector<unsigned char> flattened;
		if( !FlattenDmaChain( dma_ptr, flattened ) ) return 0;
		dma_size = static_cast<int>( flattened.size() );
		owned_dma = GS_NativeRenderBufferAlloc( dma_size );
		if( owned_dma == nullptr ){
			return 0;
		}
		std::memcpy( owned_dma, flattened.data(), flattened.size() );
	}

	GS_NATIVE_DMA_TASK_COMMAND *task =
		static_cast<GS_NATIVE_DMA_TASK_COMMAND *>(
			GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_DMA_TASK_COMMAND ) ) );
	GS_NATIVE_RENDER_DMAPACK *packet =
		static_cast<GS_NATIVE_RENDER_DMAPACK *>(
			GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_RENDER_DMAPACK ) ) );
	if( task == nullptr || packet == nullptr ){
		return 0;
	}

	task->dma_type = dma_type;
	task->producer_id = CurrentDmaProducer;
	task->dma_ptr = owned_dma;
	task->dma_size = dma_size;
	task->store_addr = store_addr;
	task->store_qwc = store_qwc;
	task->typed_command_count = typedCommandCount;
	task->conversion_failure_code = conversionFailureCode;
	task->source_owner = nullptr;
	task->source_phase = 0;
	task->source_priority = 0;
	task->source_flags = 0;
	packet->dmapack = task;
	packet->data = owned_dma;
	packet->data_size = dma_size;
	packet->flags = 0;
	return GS_NativeRenderBufferAddCommand( GS_RCMD_DMAPACK_DIRECT, packet );
}

extern "C" int GS_NativeRenderQueueDmaTask( int dma_type, void *dma_ptr,
	int dma_size, void *store_addr, int store_qwc )
{
	unsigned int const typedCommandCount = DmaTaskTypedCommandCount;
	unsigned int const conversionFailureCode = DmaTaskConversionFailureCode;
	if( SuppressNextDmaTask ){
		TraceSkinQueueDecision( true, dma_size, typedCommandCount,
			conversionFailureCode );
		TracePrimQueueDecision( true, dma_size, typedCommandCount,
			conversionFailureCode );
		SuppressNextDmaTask = false;
		ResetDmaTaskConversion();
		return 1;
	}
	TraceSkinQueueDecision( false, dma_size, typedCommandCount,
		conversionFailureCode );
	TracePrimQueueDecision( false, dma_size, typedCommandCount,
		conversionFailureCode );
	ResetDmaTaskConversion();
	return QueueRawDmaTask( dma_type, dma_ptr, dma_size, store_addr,
		store_qwc, typedCommandCount, conversionFailureCode );
}

extern "C" int GS_NativeRenderQueueRawDmaTaskTransaction(
	unsigned long long owner, int dma_type, void *dma_ptr, int dma_size,
	void *store_addr, int store_qwc )
{
	if( owner == 0 || owner != DmaTaskOwner || !DmaTaskConversionActive ||
		DmaTaskCheckpoint == 0 || DmaTaskRawCommandQueued ||
		DmaTaskConversionFailed ||
		!GS_NativeRenderBufferOwnsCheckpoint( DmaTaskCheckpoint ) ) return 0;
	if( !QueueRawDmaTask( dma_type, dma_ptr, dma_size, store_addr, store_qwc,
		DmaTaskTypedCommandCount, DmaTaskConversionFailureCode ) ){
		GS_NativeRenderMarkDmaTaskConversionFailureAt( 1 );
		return 0;
	}
	DmaTaskRawCommandQueued = true;
	return 1;
}

extern "C" int GS_NativeRenderQueueDmaPair( void const *source_packet,
	void const *context_packet )
{
	return GS_NativeRenderQueueDmaPairOwned( source_packet, context_packet,
		nullptr, 0, 0, 0 );
}

extern "C" int GS_NativeRenderQueueDmaPairOwned(
	void const *source_packet, void const *context_packet, void const *owner,
	unsigned int phase, unsigned int priority, unsigned int flags )
{

	if( source_packet == nullptr || context_packet == nullptr ) return 0;
	std::vector<unsigned char> source;
	std::vector<unsigned char> context;
	if( !FlattenDmaChain( source_packet, source ) ||
		!FlattenDmaChain( context_packet, context ) ||
		source.size() < DmaQwordSize || context.size() < DmaQwordSize ) return 0;
	auto const *sourceEnd = reinterpret_cast<unsigned int const *>(
		source.data() + source.size() - DmaQwordSize );
	auto const *contextEnd = reinterpret_cast<unsigned int const *>(
		context.data() + context.size() - DmaQwordSize );
	if( ( sourceEnd[ 0 ] & DmaTagIdMask ) != DmaTagEnd ||
		( contextEnd[ 0 ] & DmaTagIdMask ) != DmaTagEnd ||
		context.size() > MaxFlattenedDmaBytes -
			( source.size() - DmaQwordSize ) ) return 0;
	source.resize( source.size() - DmaQwordSize );
	source.insert( source.end(), context.begin(), context.end() );

	void *owned = GS_NativeRenderBufferAlloc( static_cast<int>( source.size() ) );
	auto *task = static_cast<GS_NATIVE_DMA_TASK_COMMAND *>(
		GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_DMA_TASK_COMMAND ) ) );
	auto *packet = static_cast<GS_NATIVE_RENDER_DMAPACK *>(
		GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_RENDER_DMAPACK ) ) );
	if( owned == nullptr || task == nullptr || packet == nullptr ) return 0;
	std::memcpy( owned, source.data(), source.size() );
	task->dma_type = 0;
	task->producer_id = CurrentDmaProducer;
	task->dma_ptr = owned;
	task->dma_size = static_cast<int>( source.size() );
	task->store_addr = nullptr;
	task->store_qwc = 0;
	task->typed_command_count = 0;
	task->conversion_failure_code = 0;
	task->source_owner = owner;
	task->source_phase = phase;
	task->source_priority = priority;
	task->source_flags = flags;
	packet->dmapack = task;
	packet->data = owned;
	packet->data_size = static_cast<int>( source.size() );
	packet->flags = 0;
	return GS_NativeRenderBufferAddCommand( GS_RCMD_DMAPACK_DIRECT, packet );
}

extern "C" int GS_NativeRenderBeginAutoPacket( void *dmapack,
	int skip_default )
{
	if( AutoPacketActive ){
		return 0;
	}
	AutoPacketData.clear();
	AutoPacketOwner = dmapack;
	AutoPacketSkipDefault = skip_default;
	AutoPacketActive = true;
	return 1;
}

extern "C" int GS_NativeRenderAppendAutoPacket( void const *data, int size )
{
	if( !AutoPacketActive || data == nullptr || size <= 0 ){
		return 0;
	}
	auto const *first = static_cast<unsigned char const *>( data );
	AutoPacketData.insert( AutoPacketData.end(), first, first + size );
	return 1;
}

extern "C" int GS_NativeRenderAppendAutoImage(
	void const *command_header, void const *image )
{
	if( !AutoPacketActive || command_header == nullptr ) return 0;
	auto const *source = static_cast<GS_MGS3_DMAPACK_LOADIMAGE_RECORD const *>(
		command_header );
	if( source->header.opcode != GS_MGS3_DMAPACK_LOADIMAGE ) return 0;
	unsigned int divisor = 4;
	switch( source->format ){
	case 2:
	case 10:
		divisor = 8;
		break;
	case 19:
	case 27:
		divisor = 16;
		break;
	case 20:
	case 36:
	case 44:
		divisor = 32;
		break;
	default:
		break;
	}
	std::uint32_t const area = source->width * source->height;
	std::uint64_t const byteCount = static_cast<std::uint64_t>(
		area / divisor ) * DmaQwordSize;
	if( byteCount > MaxFlattenedDmaBytes || ( byteCount != 0 && image == nullptr ) ){
		return 0;
	}
	GS_NATIVE_AUTO_IMAGE_COMMAND record{};
	std::memcpy( &record, source, offsetof( GS_NATIVE_AUTO_IMAGE_COMMAND,
		data_size ) );
	record.data_size = static_cast<unsigned int>( byteCount );
	return AppendBytes( AutoPacketData, &record, sizeof( record ) ) &&
		( byteCount == 0 || AppendBytes( AutoPacketData, image,
			static_cast<std::size_t>( byteCount ) ) );
}

extern "C" int GS_NativeRenderAppendAutoTexture(
	void const *command_header, void const *texture, int texture_size )
{
	if( !AutoPacketActive || command_header == nullptr ||
		( texture != nullptr &&
			texture_size != GS_NATIVE_AUTO_TEXTURE_BYTES ) ){
		return 0;
	}
	GS_NATIVE_AUTO_TEXTURE_COMMAND record{};
	std::memcpy( &record, command_header, 4 );
	if( texture != nullptr ){
		record.has_texture = 1;
		std::memcpy( &record.texture, texture, sizeof( record.texture ) );
	}
	auto const *first = reinterpret_cast<unsigned char const *>( &record );
	AutoPacketData.insert( AutoPacketData.end(), first,
		first + sizeof( record ) );
	return 1;
}

extern "C" int GS_NativeRenderAppendAutoPreset(
	void const *command_header, void const *preset, int preset_size )
{
	if( !AutoPacketActive || command_header == nullptr || preset == nullptr ||
		preset_size != GS_NATIVE_AUTO_TEXTURE_BYTES ) return 0;
	GS_NATIVE_AUTO_PRESET_COMMAND record{};
	std::memcpy( &record, command_header, 8 );
	std::memcpy( &record.preset, preset, sizeof( record.preset ) );
	auto const *first = reinterpret_cast<unsigned char const *>( &record );
	AutoPacketData.insert( AutoPacketData.end(), first,
		first + sizeof( record ) );
	return 1;
}

extern "C" int GS_NativeRenderEndAutoPacket( void )
{
	if( !AutoPacketActive || AutoPacketData.empty() ){
		ResetAutoPacket();
		return 0;
	}

	void *owned_data = GS_NativeRenderBufferAlloc(
		static_cast<int>( AutoPacketData.size() ) );
	GS_NATIVE_RENDER_DMAPACK *packet =
		static_cast<GS_NATIVE_RENDER_DMAPACK *>(
			GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_RENDER_DMAPACK ) ) );
	if( owned_data == nullptr || packet == nullptr ){
		ResetAutoPacket();
		return 0;
	}
	std::memcpy( owned_data, AutoPacketData.data(), AutoPacketData.size() );
	packet->dmapack = AutoPacketOwner;
	packet->data = owned_data;
	packet->data_size = static_cast<int>( AutoPacketData.size() );
	packet->flags = AutoPacketSkipDefault != 0 ?
		GS_NATIVE_DMAPACK_SKIP_DEFAULT : 0;
	int const queued = GS_NativeRenderBufferAddCommand(
		GS_RCMD_DMAPACK_AUTO_PACKET, packet );
	ResetAutoPacket();
	return queued;
}

extern "C" void GS_NativeRenderCancelAutoPacket( void )
{
	ResetAutoPacket();
}

extern "C" int GS_NativeRenderPublishDmaFrame( int buffer_index )
{
	std::lock_guard<std::mutex> lock( StateMutex );
	if( !IsValidIndex( buffer_index ) || Published[ buffer_index ] ||
		Acquired[ buffer_index ] ||
		!GS_NativeRenderBufferLockForRead( buffer_index ) ){
		return 0;
	}
	Published[ buffer_index ] = true;
	PublishedOrder.push_back( buffer_index );
	return 1;
}

extern "C" GS_NATIVE_RENDER_COMMAND_NODE *GS_NativeRenderAcquireDmaFrame(
	int buffer_index )
{
	std::lock_guard<std::mutex> lock( StateMutex );
	if( !IsValidIndex( buffer_index ) || !Published[ buffer_index ] ||
		Acquired[ buffer_index ] ){
		return nullptr;
	}
	Published[ buffer_index ] = false;
	Acquired[ buffer_index ] = true;
	auto const position = std::find( PublishedOrder.begin(),
		PublishedOrder.end(), buffer_index );
	if( position != PublishedOrder.end() ) PublishedOrder.erase( position );
	return GS_NativeRenderBufferFirst( buffer_index );
}

extern "C" GS_NATIVE_RENDER_COMMAND_NODE *GS_NativeRenderAcquireNextDmaFrame(
	int *buffer_index )
{
	std::lock_guard<std::mutex> lock( StateMutex );
	if( buffer_index == nullptr || PublishedOrder.empty() ) return nullptr;
	int const index = PublishedOrder.front();
	PublishedOrder.pop_front();
	if( !IsValidIndex( index ) || !Published[ index ] || Acquired[ index ] ){
		return nullptr;
	}
	Published[ index ] = false;
	Acquired[ index ] = true;
	*buffer_index = index;
	return GS_NativeRenderBufferFirst( index );
}

extern "C" int GS_NativeRenderReleaseDmaFrame( int buffer_index )
{
	std::lock_guard<std::mutex> lock( StateMutex );
	if( !IsValidIndex( buffer_index ) || !Acquired[ buffer_index ] ||
		!GS_NativeRenderBufferUnlockForRead( buffer_index ) ){
		return 0;
	}
	Acquired[ buffer_index ] = false;
	BufferAvailable.notify_all();
	return 1;
}
