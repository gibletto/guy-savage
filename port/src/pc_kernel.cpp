#include "native_thread.h"

#include <condition_variable>
#include <mutex>
#include <new>
#include <string>
#include <system_error>
#include <thread>

#include <windows.h>

namespace
{
	std::recursive_mutex StateLock;
}

/* A counting semaphore with a ceiling: signalling a full semaphore is refused
   rather than queued, which is what the request/decode handshakes in
   libfs/stagezcd.c were written against. */
struct GS_SEMAPHORE
{
	std::mutex mutex;
	std::condition_variable ready;
	int count;
	int maximum;
};

extern "C" int GS_NativeStartThread( char const *name, GS_THREAD_ENTRY entry,
	void *argument )
{
	if( entry == nullptr ) return -1;

	std::wstring label;
	for( char const *c = name; c != nullptr && *c != '\0'; c++ ){
		label.push_back( static_cast<wchar_t>( *c ) );
	}

	try {
		std::thread( [ label, entry, argument ] {
			if( !label.empty() ){
				SetThreadDescription( GetCurrentThread(), label.c_str() );
			}
			entry( argument );
		} ).detach();
	} catch( std::system_error const & ){
		return -1;
	}
	return 0;
}

extern "C" void GS_NativeLock()
{
	StateLock.lock();
}

extern "C" void GS_NativeUnlock()
{
	StateLock.unlock();
}

extern "C" GS_SEMAPHORE *GS_NativeCreateSema( int initialCount, int maximumCount )
{
	if( maximumCount < 1 || initialCount < 0 || initialCount > maximumCount ){
		return nullptr;
	}
	auto *semaphore = new ( std::nothrow ) GS_SEMAPHORE;
	if( semaphore == nullptr ) return nullptr;
	semaphore->count = initialCount;
	semaphore->maximum = maximumCount;
	return semaphore;
}

extern "C" void GS_NativeDeleteSema( GS_SEMAPHORE *semaphore )
{
	delete semaphore;
}

extern "C" int GS_NativeWaitSema( GS_SEMAPHORE *semaphore )
{
	if( semaphore == nullptr ) return -1;
	std::unique_lock<std::mutex> lock( semaphore->mutex );
	semaphore->ready.wait( lock, [ semaphore ] { return semaphore->count > 0; } );
	semaphore->count--;
	return 0;
}

extern "C" int GS_NativeSignalSema( GS_SEMAPHORE *semaphore )
{
	if( semaphore == nullptr ) return -1;
	/* Notify under the lock: the waiter may be the owner about to delete this
	   semaphore, and it must not run ahead of us out of the object. */
	std::lock_guard<std::mutex> lock( semaphore->mutex );
	if( semaphore->count >= semaphore->maximum ) return -1;
	semaphore->count++;
	semaphore->ready.notify_one();
	return 0;
}
