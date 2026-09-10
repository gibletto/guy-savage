#ifndef GUY_SAVAGE_PC_IO_H
#define GUY_SAVAGE_PC_IO_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* DECI2, the PS2's host-debugger link.  Both are stubs on PC: kprintf goes to
   the diagnostic log and Deci2Call always returns 0. */
int kprintf( char const *format, ... );
int Deci2Call( int protocol, void *packet );

void *GS_NativeMemoryPoolRegion( unsigned int heapId );
unsigned int GS_NativeMemoryPoolSize( unsigned int heapId );
void *GS_NativeStreamHeapRegion( void );
unsigned int GS_NativeStreamHeapSize( void );
void *GS_NativeAllocStageOverlay( size_t size );
void GS_NativeFreeStageOverlay( void *buffer );
size_t GS_NativeStageOverlayCapacity( void );
int GS_NativeIsStageOverlayPointer( void const *pointer );
void GS_NativeSoundDriverLoaded( void );
void GS_NativeSoundDriverCommand( unsigned int command );
unsigned int GS_NativeDiscSearchFile( char const *path );
int GS_NativeDiscRead( unsigned int lsn, void *destination, unsigned int size );
wchar_t const *GS_NativeGameDataRoot( void );
wchar_t const *GS_NativeGameDataSearchPath( void );

#ifdef __cplusplus
}
#endif

#endif
