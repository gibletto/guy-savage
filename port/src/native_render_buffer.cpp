#include "native_render_buffer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <algorithm>
#include <malloc.h>
#include <mutex>
#include <thread>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace
{
	struct RenderBuffer
	{
		char *start;
		char *end;
		char *current;
		char *committed_end;
		GS_NATIVE_RENDER_COMMAND_NODE *head;
		GS_NATIVE_RENDER_COMMAND_NODE *tail;
		bool locked_for_read;
		bool expandable;
		unsigned int failed_allocations;
		unsigned long long checkpoint;
		std::thread::id checkpoint_writer;
		char *saved_current;
		GS_NATIVE_RENDER_COMMAND_NODE *saved_head;
		GS_NATIVE_RENDER_COMMAND_NODE *saved_tail;
		GS_NATIVE_RENDER_COMMAND_NODE *saved_next;
		unsigned int saved_failed_allocations;
	};

	std::array<RenderBuffer, 2> Buffers{};
	std::recursive_mutex BufferMutex;
	thread_local bool IsWriterThread;
	int WritableBuffer;
	int Capacity;
	bool Initialized;
	std::size_t PageSize;
	unsigned long long NextCheckpoint;

	bool IsValidIndex( int index )
	{
		return index >= 0 && index < static_cast<int>( Buffers.size() );
	}

	RenderBuffer *GetWritableBuffer()
	{
		if( !Initialized || !IsWriterThread || !IsValidIndex( WritableBuffer ) ){
			return nullptr;
		}
		RenderBuffer *buffer = &Buffers[ WritableBuffer ];
		if( buffer->locked_for_read || ( buffer->checkpoint != 0 &&
			buffer->checkpoint_writer != std::this_thread::get_id() ) ) return nullptr;
		return buffer;
	}

	char *Align16( char *ptr )
	{
		const std::uintptr_t value = reinterpret_cast<std::uintptr_t>( ptr );
		return reinterpret_cast<char *>( ( value + 15u ) & ~std::uintptr_t( 15u ) );
	}

	bool EnsureCommitted( RenderBuffer *buffer, char *end )
	{
		if( end <= buffer->committed_end ) return true;
		if( !buffer->expandable || end > buffer->end ) return false;
		std::size_t const required = static_cast<std::size_t>( end - buffer->start );
		std::size_t const committed = static_cast<std::size_t>(
			buffer->committed_end - buffer->start );
		std::size_t const capacity = static_cast<std::size_t>( buffer->end - buffer->start );
		std::size_t const desired = std::min( capacity, std::max( required, committed * 2u ) );
		std::size_t const rounded = ( desired + PageSize - 1u ) / PageSize * PageSize;
		if( VirtualAlloc( buffer->start, rounded, MEM_COMMIT, PAGE_READWRITE ) == nullptr ){
			return false;
		}
		buffer->committed_end = buffer->start + std::min( capacity, rounded );
		return true;
	}

	void RecordAllocationFailure( RenderBuffer *buffer, int size )
	{
		if( buffer->failed_allocations++ == 0u ){
			std::fprintf( stderr, "[native-render-buffer-exhausted] index=%d "
				"used=%td capacity=%td requested=%d\n", WritableBuffer,
				buffer->current - buffer->start, buffer->end - buffer->start, size );
		}
	}

	void RestoreCheckpoint( RenderBuffer *buffer )
	{
		buffer->current = buffer->saved_current;
		buffer->head = buffer->saved_head;
		buffer->tail = buffer->saved_tail;
		if( buffer->tail != nullptr ) buffer->tail->next = buffer->saved_next;
		buffer->checkpoint = 0;
	}
}

extern "C" int GS_NativeRenderBufferInit( int buffer_size )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	if( Initialized || buffer_size <= 0 ){
		return 0;
	}

	for( RenderBuffer &buffer : Buffers ){
		buffer.start = static_cast<char *>( _aligned_malloc(
			static_cast<std::size_t>( buffer_size ), 128 ) );
		if( buffer.start == nullptr ){
			GS_NativeRenderBufferShutdown();
			return 0;
		}
		buffer.end = buffer.start + buffer_size;
		buffer.committed_end = buffer.end;
		buffer.current = buffer.start;
		buffer.head = nullptr;
		buffer.tail = nullptr;
		buffer.locked_for_read = false;
	}

	WritableBuffer = 0;
	Capacity = buffer_size;
	Initialized = true;
	IsWriterThread = true;
	return 1;
}

extern "C" int GS_NativeRenderBufferInitExpandable( int initial_size, int maximum_size )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	if( Initialized || initial_size <= 0 || maximum_size < initial_size ) return 0;
	SYSTEM_INFO system{};
	GetSystemInfo( &system );
	PageSize = system.dwPageSize;
	for( RenderBuffer &buffer : Buffers ){
		buffer.start = static_cast<char *>( VirtualAlloc( nullptr,
			static_cast<std::size_t>( maximum_size ), MEM_RESERVE, PAGE_READWRITE ) );
		buffer.expandable = true;
		if( buffer.start == nullptr ){
			GS_NativeRenderBufferShutdown();
			return 0;
		}
		buffer.current = buffer.committed_end = buffer.start;
		buffer.end = buffer.start + maximum_size;
		if( !EnsureCommitted( &buffer, buffer.start + initial_size ) ){
			GS_NativeRenderBufferShutdown();
			return 0;
		}
	}
	WritableBuffer = 0;
	Capacity = maximum_size;
	Initialized = true;
	IsWriterThread = true;
	return 1;
}

extern "C" void GS_NativeRenderBufferShutdown( void )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	for( RenderBuffer &buffer : Buffers ){
		if( buffer.expandable ){
			if( buffer.start != nullptr ) VirtualFree( buffer.start, 0, MEM_RELEASE );
		}else{
			_aligned_free( buffer.start );
		}
		buffer = {};
	}
	Capacity = 0;
	WritableBuffer = 0;
	Initialized = false;
	IsWriterThread = false;
}

extern "C" void GS_NativeRenderBufferSetWriterThread( void )
{
	IsWriterThread = true;
}

extern "C" void GS_NativeRenderBufferUnsetWriterThread( void )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	for( RenderBuffer &buffer : Buffers ){
		if( buffer.checkpoint != 0 &&
			buffer.checkpoint_writer == std::this_thread::get_id() ) RestoreCheckpoint( &buffer );
	}
	IsWriterThread = false;
}

extern "C" int GS_NativeRenderBufferSetWritable( int buffer_index )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	if( !Initialized || !IsWriterThread || !IsValidIndex( buffer_index ) ||
		Buffers[ buffer_index ].locked_for_read ){
		return 0;
	}
	if( WritableBuffer != buffer_index ){
		if( Buffers[ WritableBuffer ].checkpoint != 0 ||
			Buffers[ buffer_index ].checkpoint != 0 ) return 0;
	}
	WritableBuffer = buffer_index;
	return 1;
}

extern "C" int GS_NativeRenderBufferClear( void )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	RenderBuffer *buffer = GetWritableBuffer();
	if( buffer == nullptr ){
		return 0;
	}
	buffer->current = buffer->start;
	buffer->checkpoint = 0;
	buffer->head = nullptr;
	buffer->tail = nullptr;
	buffer->failed_allocations = 0;
	return 1;
}

extern "C" void *GS_NativeRenderBufferCurrent( void )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	RenderBuffer *buffer = GetWritableBuffer();
	return buffer != nullptr ? Align16( buffer->current ) : nullptr;
}

extern "C" int GS_NativeRenderBufferSetCurrent( void *ptr_ )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	RenderBuffer *buffer = GetWritableBuffer();
	char *ptr = static_cast<char *>( ptr_ );
	if( buffer == nullptr || ptr < buffer->start || ptr > buffer->end ){
		return 0;
	}
	if( !EnsureCommitted( buffer, ptr ) ) return 0;
	if( buffer->checkpoint != 0 && ptr < buffer->current ) return 0;
	buffer->current = ptr;
	return 1;
}

extern "C" void *GS_NativeRenderBufferAlloc( int size )
{
	if( size < 0 ){
		return nullptr;
	}
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	RenderBuffer *buffer = GetWritableBuffer();
	if( buffer == nullptr ){
		return nullptr;
	}
	char *address = Align16( buffer->current );
	if( address > buffer->end || size > buffer->end - address ){
		RecordAllocationFailure( buffer, size );
		return nullptr;
	}
	if( !EnsureCommitted( buffer, address + size ) ){
		RecordAllocationFailure( buffer, size );
		return nullptr;
	}
	buffer->current = address + size;
	return address;
}

extern "C" int GS_NativeRenderBufferAddCommand( unsigned int id, void *data )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	RenderBuffer *buffer = GetWritableBuffer();
	if( buffer == nullptr ){
		return 0;
	}
	GS_NATIVE_RENDER_COMMAND_NODE *command =
		static_cast<GS_NATIVE_RENDER_COMMAND_NODE *>(
			GS_NativeRenderBufferAlloc( sizeof( GS_NATIVE_RENDER_COMMAND_NODE ) ) );
	if( command == nullptr ){
		return 0;
	}

	command->id = id;
	command->data = static_cast<char *>( data );
	command->next = nullptr;
	if( buffer->head == nullptr ){
		buffer->head = command;
	}
	if( buffer->tail != nullptr ){
		buffer->tail->next = command;
	}
	buffer->tail = command;
	return 1;
}

extern "C" GS_NATIVE_RENDER_COMMAND_NODE *GS_NativeRenderBufferFirst(
	int buffer_index )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	return Initialized && IsValidIndex( buffer_index ) ?
		Buffers[ buffer_index ].head : nullptr;
}

extern "C" int GS_NativeRenderBufferCheckpoint( unsigned long long *token )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	RenderBuffer *buffer = GetWritableBuffer();
	if( token == nullptr || buffer == nullptr || buffer->checkpoint != 0 ||
		NextCheckpoint == ~0ULL ) return 0;
	buffer->checkpoint = ++NextCheckpoint;
	buffer->checkpoint_writer = std::this_thread::get_id();
	buffer->saved_current = buffer->current;
	buffer->saved_head = buffer->head;
	buffer->saved_tail = buffer->tail;
	buffer->saved_next = buffer->tail != nullptr ? buffer->tail->next : nullptr;
	buffer->saved_failed_allocations = buffer->failed_allocations;
	*token = buffer->checkpoint;
	return 1;
}

extern "C" int GS_NativeRenderBufferCommit( unsigned long long token )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	RenderBuffer *buffer = GetWritableBuffer();
	if( buffer == nullptr || token == 0 || token != buffer->checkpoint ||
		buffer->failed_allocations != buffer->saved_failed_allocations ) return 0;
	buffer->checkpoint = 0;
	return 1;
}

extern "C" int GS_NativeRenderBufferOwnsCheckpoint( unsigned long long token )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	RenderBuffer *buffer = GetWritableBuffer();
	return buffer != nullptr && token != 0 && token == buffer->checkpoint;
}

extern "C" int GS_NativeRenderBufferRollback( unsigned long long token )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	RenderBuffer *buffer = GetWritableBuffer();
	if( buffer == nullptr || token == 0 || token != buffer->checkpoint ) return 0;
	RestoreCheckpoint( buffer );
	return 1;
}

extern "C" int GS_NativeRenderBufferLockForRead( int buffer_index )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	if( !Initialized || !IsValidIndex( buffer_index ) ||
		Buffers[ buffer_index ].locked_for_read || Buffers[ buffer_index ].checkpoint != 0 ){
		return 0;
	}
	Buffers[ buffer_index ].locked_for_read = true;
	return 1;
}

extern "C" int GS_NativeRenderBufferUnlockForRead( int buffer_index )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	if( !Initialized || !IsValidIndex( buffer_index ) ||
		!Buffers[ buffer_index ].locked_for_read ){
		return 0;
	}
	Buffers[ buffer_index ].locked_for_read = false;
	return 1;
}

extern "C" int GS_NativeRenderBufferUsedSize( int buffer_index )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	if( !Initialized || !IsValidIndex( buffer_index ) ){
		return -1;
	}
	return static_cast<int>( Buffers[ buffer_index ].current -
		Buffers[ buffer_index ].start );
}

extern "C" int GS_NativeRenderBufferCapacity( void )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	return Capacity;
}

extern "C" int GS_NativeRenderBufferCommittedSize( int buffer_index )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	if( !Initialized || !IsValidIndex( buffer_index ) ) return -1;
	return static_cast<int>( Buffers[ buffer_index ].committed_end -
		Buffers[ buffer_index ].start );
}

extern "C" unsigned int GS_NativeRenderBufferFailedAllocations( int buffer_index )
{
	std::lock_guard<std::recursive_mutex> lock( BufferMutex );
	return Initialized && IsValidIndex( buffer_index ) ?
		Buffers[ buffer_index ].failed_allocations : 0u;
}
