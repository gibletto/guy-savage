#ifndef GS_PC_AUDIO_H
#define GS_PC_AUDIO_H

#include <stddef.h>

#include "mgs_type.h"

#ifdef __cplusplus
extern "C" {
#endif

int GS_PC_AudioLoadSoundPack( void const *data, u_int size, u_int pack_id ) ;
int GS_PC_AudioActivateSoundPack( u_int pack_id ) ;
int GS_PC_AudioLoadBgmTracks( wchar_t const *data_root ) ;
void GS_PC_AudioSetMasterVolume( float volume ) ;
void GS_PC_AudioSetReverb( u_int mode, u_int depth ) ;
void GS_PC_AudioPlaySound( u_int sound_id ) ;

void GS_PC_AudioPlaySoundWithVolume( u_int sound_id, u_int attenuation ) ;
void GS_PC_AudioPlaySoundTracked( u_int sound_id, u_int attenuation, u_int handle ) ;

void GS_PC_AudioPlaySound3D( u_int sound_id, u_int handle,
	u_int pan, u_int attenuation ) ;
void GS_PC_AudioPlaySound3DGrouped( u_int sound_id, u_int handle,
	u_int pan, u_int attenuation, u_int voice_group, u_int curve ) ;
void GS_PC_AudioUpdateSound3D( u_int handle, u_int pan,
	u_int attenuation ) ;
void GS_PC_AudioUpdateSound3DComplete( u_int handle, u_int pan,
	u_int attenuation, u_int curve ) ;
void GS_PC_AudioStopSound( u_int handle ) ;
int GS_PC_AudioPlayBgm( u_int vox_id ) ;
void GS_PC_AudioPauseBgm( void ) ;
void GS_PC_AudioResumeBgm( void ) ;
void GS_PC_AudioStopBgm( void ) ;
void GS_PC_AudioSetBgmAccessTime( u_long value ) ;
int GS_PC_AudioBgmStatus( void ) ;
void GS_PC_AudioStopAll( void ) ;
void GS_PC_AudioUpdate( void ) ;
void GS_PC_AudioPublishStatus( void ) ;
void GS_PC_AudioShutdown( void ) ;

#ifdef __cplusplus
}
#endif

#endif
