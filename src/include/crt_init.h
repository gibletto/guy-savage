#ifndef __CRT_INIT_H__
#define __CRT_INIT_H__

/* src/crt_init.c stands in for the PS2 toolchain's C runtime startup: it runs
   the subsystem constructor list once, and registers the matching destructor
   list with atexit.  main() calls it before anything else. */
void __main( void ) ;

#endif
