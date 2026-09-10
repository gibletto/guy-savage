#ifndef GUY_SAVAGE_PC_MEMORY_H
#define GUY_SAVAGE_PC_MEMORY_H

#ifdef __cplusplus
extern "C" {
#endif

/* PS2 cache maintenance, kept because the call sites mark exactly the points
   where the game hands a buffer to (or takes one back from) the emulated DMA
   engine, which runs on its own thread here.  port/src/pc_memory.c implements
   each as a memory barrier - the ordering still matters, the cache flush does
   not. */
void FlushCache( int mode );
void SyncDCache( void *start, void *end );
void InvalidDCache( void *start, void *end );
void iInvalidDCache( void *start, void *end );

#ifdef __cplusplus
}
#endif

#endif
