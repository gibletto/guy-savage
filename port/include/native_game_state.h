#ifndef GUY_SAVAGE_NATIVE_GAME_STATE_H
#define GUY_SAVAGE_NATIVE_GAME_STATE_H

#ifdef __cplusplus
extern "C" {
#endif

void GS_NativeSetContentMode( unsigned int mode );
void GS_NativeTraceSceneLists( int trace_owners );
void GS_NativeTraceActor( unsigned int host_vblank );
void GS_NativeApplyGameRequests( void );

#ifdef __cplusplus
}
#endif

#endif
