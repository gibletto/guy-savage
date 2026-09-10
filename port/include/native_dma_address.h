#ifndef GUY_SAVAGE_NATIVE_DMA_ADDRESS_H
#define GUY_SAVAGE_NATIVE_DMA_ADDRESS_H

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The address word of a PS2 DMA tag is 32 bits, because the tag is one 16-byte
 * qword: word 0 is the id and QWC, word 1 is the address, words 2 and 3 are the
 * VIF codes the tag transfers.  A host pointer no longer fits that word off a
 * 32-bit target, so every producer stores GS_NativeDmaAddress( pointer ) and
 * the one consumer that walks a live chain - FlattenDmaChain in
 * native_dma_bridge.cpp - turns it back with GS_NativeDmaPointer.  The tag
 * keeps its wire size and every packet built around it keeps its byte offsets.
 *
 * The word is a slot in a table of 64 MiB address windows plus the offset
 * inside that window.  Registration is by window, not by pointer, so the table
 * stays tiny (the game heaps, the DMA buffer, the scratchpad and the module
 * image are a handful of windows between them) and encoding is a short scan of
 * live slots with no allocation.  Slot 0 is reserved so the null pointer
 * encodes as the zero word, the value a tag with no address already carries.
 *
 * A word no live window covers decodes to NULL rather than to a wild pointer:
 * FlattenDmaChain then refuses the chain and the packet is dropped, which is a
 * missing draw rather than a read through a fabricated address.
 */
unsigned int GS_NativeDmaAddress( void const *pointer );
void *GS_NativeDmaPointer( unsigned int address );

/* Live window count (slot 0 included) and the number of encodes that found no
 * free slot.  Diagnostics and the unit test; the packet path does not use them. */
unsigned int GS_NativeDmaAddressWindowCount( void );
unsigned int GS_NativeDmaAddressOverflowCount( void );

#ifdef __cplusplus
}
#endif

#endif
