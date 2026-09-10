#include "pc_runtime.h"
#include <stdlib.h>

#include "mgs_type.h"
#include "libgcl.h"
#include "libsnd.h"

#include <stdio.h>
#include "pc_audio.h"
#include "libgv.h"

u_int SD_NextVoiceHandle = 0x100 ;
u_int random_seed = 1 ;

static SD_SOUND_DEF SD_SoundDefTable[ SD_SOUND_DEF_COUNT ] ;

static u_int	pick_voice( u_int sound_id ) ;
static u_int	next_voice_handle( void ) ;
static u_short	make_pan_mode( u_int flags ) ;

static u_int pick_voice( u_int sound_id )
{
	if( ( ( sound_id >> SD_SOUND_GROUP_SHIFT ) & SD_SOUND_GROUP_MASK ) != 0 ){
		if( ( ( sound_id >> SD_SOUND_PICKMODE_SHIFT ) & 1 ) == 0 ){
			sound_id = SD_PickVoiceRoundRobin( sound_id ) ;
		}else{
			sound_id = SD_PickVoiceRandom( sound_id ) ;
		}
	}

	return sound_id ;
}

static u_int next_voice_handle( void )
{
	u_int	handle ;

	handle = SD_NextVoiceHandle ;
	SD_NextVoiceHandle++ ;
	if( SD_NextVoiceHandle == 0 ) SD_NextVoiceHandle = 0x100 ;

	return handle ;
}

static u_short make_pan_mode( u_int flags )
{
	u_short	mode ;

	mode = 0 ;
	if( ( flags & SD_FLAG_SUPPRESS_CONE ) == 0 )  mode |= SD_PAN_MODE_CONE ;
	if( ( flags & SD_FLAG_SUPPRESS_POINT ) == 0 ) mode |= SD_PAN_MODE_POINT ;

	return mode ;
}

int SD_Play( u_int sound_id )
{
	u_int	handle ;

	sound_id = pick_voice( sound_id ) ;
	handle = next_voice_handle() ;
	JSIFMAN_ProcessCmd( SD_CMD_VOICE_PLAY | ( sound_id & SD_VOICE_ID_MASK ), 0, 0, handle ) ;
	if( GS_Environment( "GS_TRACE_AUDIO" ) != NULL ){
		fprintf( stderr,
			"[audio] frame=%u 2d play id=%08X handle=%08X\n",
			ACT_FrameCount, sound_id, handle ) ;
	}
	GS_PC_AudioPlaySoundTracked( sound_id & SD_VOICE_ID_MASK, 0, handle ) ;

	return handle ;
}

int SD_PlayWithVolume( u_int sound_id, int unused, int volume )
{
	u_int	handle ;

	( void )unused ;
	sound_id = pick_voice( sound_id ) ;
	handle = next_voice_handle() ;

	if( volume < 0 ){
		volume = 0 ;
	}else if( volume >= 128 ){
		volume = 127 ;
	}

	JSIFMAN_SendCmd( SD_CMD_VOICE_PLAY | ( sound_id & SD_VOICE_ID_MASK ),
		( u_int )( ( ( ~volume ) & 0x7f ) << 7 ), 0, handle ) ;

	GS_PC_AudioPlaySoundTracked( sound_id & SD_VOICE_ID_MASK,
		( ~volume ) & 0x7f, handle ) ;

	return handle ;
}

void SD_PlaySound( u_int sound_id )
{
	SD_Play( sound_id ) ;
}

int SD_PlaySound2D( void *unused, u_int flags, void *userdata )
{
	u_int	handle ;

	( void )unused ;
	handle = next_voice_handle() ;
	SD_AllocChannel( handle, 0, ( u_short )flags, 0, make_pan_mode( flags ), userdata ) ;

	return handle ;
}

void SD_LoadSoundDef( SD_VOICE_REQUEST *req, u_int def_index )
{
	SD_SOUND_DEF	*def ;

	if( def_index < SD_SOUND_DEF_COUNT ){
		def = &SD_SoundDefTable[ def_index ] ;

		req->orient.vx = 0.0f ;
		req->orient.vy = 0.0f ;
		req->orient.vz = 1.0f ;

		req->def.pitch = def->pitch ;
		req->def.vol = def->vol ;
		req->def.pan = def->pan ;
		req->def.dist_near = def->dist_near ;
		req->def.dist_far = def->dist_far ;
		req->def.flags = def->flags ;
		req->def.priority = def->priority ;
	}
}

int SD_PlaySound3D( u_int sound_id, void *unused, void *aux, void *data )
{
	u_int	handle ;

	( void )unused ;
	sound_id = pick_voice( sound_id ) ;
	handle = next_voice_handle() ;
	/* aux is a 16-bit field the caller passes through a spare pointer slot. */
	SD_AllocChannel( handle, 0, ( u_short )sound_id, ( u_short )( uintptr_t )aux,
		make_pan_mode( sound_id ), data ) ;
	if( GS_Environment( "GS_TRACE_AUDIO" ) != NULL ){
		fprintf( stderr,
			"[audio] frame=%u 3d enqueue id=%08X handle=%08X\n",
			ACT_FrameCount, sound_id, handle ) ;
	}

	return handle ;
}

int SD_Play3DObject( u_int sound_id, void *p2, void *p3, FVECTOR *position, FVECTOR *orientation )
{
	SD_VOICE_REQUEST	req = { 0 } ;
	u_int			def_index ;

	def_index = ( sound_id >> SD_SOUND_DEFIDX_SHIFT ) & SD_SOUND_DEFIDX_MASK ;
	if( def_index >= SD_SOUND_DEF_COUNT ) return 0 ;
	SD_LoadSoundDef( &req, def_index ) ;

	req.pos = *position ;
	req.pos.vw = 1.0f ;
	if( orientation != 0 ){
		req.orient = *orientation ;
	}

	return SD_PlaySound3D( sound_id, p2, p3, &req ) ;
}

void SD_Stop( u_int handle )
{
	JSIFMAN_ProcessCmd( SD_CMD_VOICE_STOP, 0, 0, handle ) ;
	GS_PC_AudioStopSound( handle ) ;
}

void SD_ParseSoundDefs( void )
{
	SD_SOUND_DEF	*def ;
	int			option ;
	int			index ;

	while( ( option = GCL_GetNextOption() ) != 0 ){
		if( option != 'd' ) continue ;

		index = GCL_GetNextInt() ;
		if( ( u_int )index >= SD_SOUND_DEF_COUNT ) return ;

		def = &SD_SoundDefTable[ index ] ;
		def->dist_near = GCL_GetNextInt() ;
		def->dist_far = GCL_GetNextInt() ;
		def->priority = ( u_char )GCL_GetNextInt() ;
		def->vol = ( u_short )GCL_GetNextInt() ;
		def->pan = ( u_short )GCL_GetNextInt() ;
		def->pitch = ( float )GCL_GetNextInt() / 100.0f ;
		def->flags = ( u_char )GCL_GetNextInt() ;
	}
}

u_int SD_PickVoiceRandom( u_int key )
{
	u_int				group_size ;
	u_int				base_key ;
	u_int				pick ;
	int					i ;
	SD_COOLDOWN_ENTRY	*entry ;

	group_size = ( ( key >> SD_SOUND_GROUP_SHIFT ) & SD_SOUND_GROUP_MASK ) + 1 ;
	base_key = key & SD_SOUND_KEY_MASK ;
	entry = 0 ;

	for( i = 0 ; i < SD_MainState.voiceA_count ; i++ ){
		if( SD_MainState.cooldownA[ i ].key == base_key ){
			random_seed = random_seed * SD_VOICE_RNG_MULT + 1 ;
			pick = ( random_seed >> 8 ) % group_size ;
			if( SD_MainState.cooldownA[ i ].slot == pick ) pick = ( pick + 1 ) % group_size ;

			SD_MainState.cooldownA[ i ].ticks = SD_COOLDOWN_TICKS_RANDOM ;
			SD_MainState.cooldownA[ i ].slot = ( u_short )pick ;

			return ( key & ~SD_SOUND_KEY_MASK ) | ( base_key + pick ) ;
		}
	}

	random_seed = random_seed * SD_VOICE_RNG_MULT + 1 ;
	pick = ( random_seed >> 8 ) % group_size ;

	if( SD_MainState.voiceA_count < SD_COOLDOWN_POOL_SIZE ){
		entry = &SD_MainState.cooldownA[ SD_MainState.voiceA_count ] ;
		SD_MainState.voiceA_count++ ;
	}else{
		for( i = 0 ; i < SD_MainState.voiceA_count ; i++ ){
			if( entry == 0 || SD_MainState.cooldownA[ i ].ticks < entry->ticks ){
				entry = &SD_MainState.cooldownA[ i ] ;
			}
		}
	}

	if( entry != 0 ){
		entry->key = ( u_short )base_key ;
		entry->ticks = SD_COOLDOWN_TICKS_RANDOM ;
		entry->slot = ( u_short )pick ;
		key = ( key & ~SD_SOUND_KEY_MASK ) | ( base_key + pick ) ;
	}

	return key ;
}

u_int SD_PickVoiceRoundRobin( u_int key )
{
	u_int				group_size ;
	u_int				base_key ;
	u_int				pick ;
	int					i ;
	SD_COOLDOWN_ENTRY	*entry ;

	group_size = ( ( key >> SD_SOUND_GROUP_SHIFT ) & SD_SOUND_GROUP_MASK ) + 1 ;
	base_key = key & SD_SOUND_KEY_MASK ;
	entry = 0 ;

	for( i = 0 ; i < SD_MainState.voiceB_count ; i++ ){
		if( SD_MainState.cooldownB[ i ].key == base_key ){
			pick = ( SD_MainState.cooldownB[ i ].slot + 1 ) % group_size ;

			SD_MainState.cooldownB[ i ].slot = ( u_short )pick ;
			SD_MainState.cooldownB[ i ].ticks = SD_COOLDOWN_TICKS_ROUNDROBIN ;

			return ( key & ~SD_SOUND_KEY_MASK ) | ( base_key + pick ) ;
		}
	}

	if( SD_MainState.voiceB_count < SD_COOLDOWN_POOL_SIZE ){
		entry = &SD_MainState.cooldownB[ SD_MainState.voiceB_count ] ;
		SD_MainState.voiceB_count++ ;
	}else{
		for( i = 0 ; i < SD_MainState.voiceB_count ; i++ ){
			if( entry == 0 || SD_MainState.cooldownB[ i ].ticks < entry->ticks ){
				entry = &SD_MainState.cooldownB[ i ] ;
			}
		}
	}

	if( entry != 0 ){
		entry->key = ( u_short )base_key ;
		entry->ticks = SD_COOLDOWN_TICKS_ROUNDROBIN ;
		entry->slot = 0 ;
	}

	return key ;
}

void SD_AllocChannel( u_int handle, u_short vol, u_short pan, u_short aux, u_short flags, SD_VOICE_REQUEST *data )
{
	int					group ;
	int					chan ;
	SD_VOICE_CHANNEL	*ch ;

	ch = 0 ;
	for( group = 0 ; group < SD_VOICE_CHANNEL_GROUPS ; group++ ){
		if( SD_MainState.group_used[ group ] == 0xff ) continue ;

		for( chan = 0 ; chan < SD_VOICE_CHANNELS_PER_GROUP ; chan++ ){
			if( ( SD_MainState.group_used[ group ] & ( 1 << chan ) ) == 0 ){
				SD_MainState.group_used[ group ] |= ( 1 << chan ) ;
				ch = &SD_MainState.channels[ group ][ chan ] ;
				break ;
			}
		}
		if( ch != 0 ) break ;
	}

	if( ch != 0 ){
		ch->req = *data ;
		ch->req.orient.vx = -ch->req.orient.vx ;
		ch->req.orient.vy = -ch->req.orient.vy ;

		ch->flags = flags | SD_VOICE_FLAG_ACTIVE ;
		ch->aux = aux ;
		ch->vol = vol ;
		ch->pan = pan ;
		ch->handle = handle ;
	}
}

void SD_UpdateVoiceTransform( u_int handle, FVECTOR const *position, FVECTOR const *orientation )
{
	SD_VOICE_CHANNEL	*channel ;
	u_char				used ;
	int					group ;
	int					index ;

	for( group = 0 ; group < SD_VOICE_CHANNEL_GROUPS ; group++ ){
		used = SD_MainState.group_used[ group ] ;
		if( used == 0 ) continue ;

		for( index = 0 ; index < SD_VOICE_CHANNELS_PER_GROUP ; index++ ){
			if( ( used & ( 1 << index ) ) == 0 ) continue ;

			channel = &SD_MainState.channels[ group ][ index ] ;
			if( channel->handle != handle ) continue ;

			if( position != NULL ) channel->req.pos = *position ;
			if( orientation != NULL ) channel->req.orient = *orientation ;
			return ;
		}
	}
}
