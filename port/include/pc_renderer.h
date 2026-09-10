#ifndef GUY_SAVAGE_PC_RENDERER_H
#define GUY_SAVAGE_PC_RENDERER_H

#ifdef __cplusplus
extern "C" {
#endif

/* The host side of the process: main() creates the window and device, starts
   the game thread, then hands this thread to the display loop and returns
   whatever exit code it reports. */
int GS_RendererInitialize( void );
int GS_RendererRun( void );

#ifdef __cplusplus
}
#endif

#endif
