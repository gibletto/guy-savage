#ifndef GUY_SAVAGE_PC_INPUT_H
#define GUY_SAVAGE_PC_INPUT_H

#ifdef __cplusplus
extern "C" {
#endif

/* The DualShock 2 pad API the game was written against, backed by SDL in
   port/src/pc_input.cpp.  src/system/libgv/pad.c is the only caller; the
   names are kept so that side still reads like the original. */
int scePadInit( int mode );
int scePadEnd( void );
int scePadPortOpen( int port, int slot, void *buffer );
int scePadGetState( int port, int slot );
int scePadRead( int port, int slot, void *data );
int scePadInfoMode( int port, int slot, int infoMode, int index );
int scePadSetMainMode( int port, int slot, int lock, int mode );
int scePadInfoPressMode( int port, int slot );
int scePadEnterPressMode( int port, int slot );
int scePadSetActAlign( int port, int slot, unsigned char const *parameters );
int scePadSetActDirect( int port, int slot, unsigned char *parameters );

#ifdef __cplusplus
}
#endif

#endif
