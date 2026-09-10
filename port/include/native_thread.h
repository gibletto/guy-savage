#ifndef GUY_SAVAGE_NATIVE_THREAD_H
#define GUY_SAVAGE_NATIVE_THREAD_H

#ifdef __cplusplus
extern "C" {
#endif

typedef void ( *GS_THREAD_ENTRY )( void *argument );

typedef struct GS_SEMAPHORE GS_SEMAPHORE;

/* Starts a detached host thread; name is only a debugger label. */
int GS_NativeStartThread( char const *name, GS_THREAD_ENTRY entry, void *argument );

/* One process-wide recursive lock.  It stands in for the interrupt disable the
   PS2 build wrapped shared state in, and guards what the game and the stage
   decoder thread both touch. */
void GS_NativeLock( void );
void GS_NativeUnlock( void );

GS_SEMAPHORE *GS_NativeCreateSema( int initialCount, int maximumCount );
void GS_NativeDeleteSema( GS_SEMAPHORE *semaphore );
int GS_NativeWaitSema( GS_SEMAPHORE *semaphore );
int GS_NativeSignalSema( GS_SEMAPHORE *semaphore );

#ifdef __cplusplus
}
#endif

#endif
