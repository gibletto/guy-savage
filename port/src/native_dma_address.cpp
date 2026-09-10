#include "native_dma_address.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>

namespace
{
	/* 64 MiB windows in 64 slots: slot 1..63 fits the top 6 bits of the word
	   and leaves 26 bits of offset, so 63 distinct windows are addressable. */
	constexpr unsigned int WindowShift = 26;
	constexpr std::uintptr_t WindowSize = std::uintptr_t{ 1 } << WindowShift;
	constexpr std::uintptr_t WindowMask = WindowSize - 1;
	constexpr unsigned int SlotCount = 1u << ( 32u - WindowShift );

	std::uintptr_t WindowBase[ SlotCount ];
	std::atomic<unsigned int> WindowCount{ 1 };
	std::atomic<unsigned int> OverflowCount{ 0 };
	std::mutex RegisterMutex;

	unsigned int FindSlot( std::uintptr_t base, unsigned int count )
	{
		for( unsigned int slot = 1; slot < count; slot++ ){
			if( WindowBase[ slot ] == base ) return slot;
		}
		return 0;
	}
}

extern "C" unsigned int GS_NativeDmaAddress( void const *pointer )
{
	if( pointer == nullptr ) return 0;
	std::uintptr_t const value = reinterpret_cast<std::uintptr_t>( pointer );
	std::uintptr_t const base = value & ~WindowMask;
	unsigned int const offset = static_cast<unsigned int>( value & WindowMask );
	unsigned int slot = FindSlot( base,
		WindowCount.load( std::memory_order_acquire ) );
	if( slot == 0 ){
		std::lock_guard<std::mutex> lock( RegisterMutex );
		unsigned int const count = WindowCount.load( std::memory_order_relaxed );
		slot = FindSlot( base, count );
		if( slot == 0 ){
			if( count >= SlotCount ){
				/* Every window is spoken for, so this pointer has no word and
				   the packet holding it will be dropped: say so once. */
				if( OverflowCount.fetch_add( 1, std::memory_order_relaxed ) == 0 ){
					std::fprintf( stderr, "[dma] no address window left for %p; "
						"packets referencing it will be dropped\n", pointer );
				}
				return 0;
			}
			WindowBase[ count ] = base;
			WindowCount.store( count + 1, std::memory_order_release );
			slot = count;
		}
	}
	return ( slot << WindowShift ) | offset;
}

extern "C" void *GS_NativeDmaPointer( unsigned int address )
{
	unsigned int const slot = address >> WindowShift;
	if( slot == 0 || slot >= WindowCount.load( std::memory_order_acquire ) ){
		return nullptr;
	}
	return reinterpret_cast<void *>( WindowBase[ slot ] +
		( address & WindowMask ) );
}

extern "C" unsigned int GS_NativeDmaAddressWindowCount( void )
{
	return WindowCount.load( std::memory_order_acquire );
}

extern "C" unsigned int GS_NativeDmaAddressOverflowCount( void )
{
	return OverflowCount.load( std::memory_order_relaxed );
}
