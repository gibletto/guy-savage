#include "pc_runtime.h"
#include <math.h>
#include <stdlib.h>

#include "mgs_type.h"
#include "libsnd.h"
#include "../libgv/jsifman.h"
#include <stdio.h>
#include "pc_audio.h"
#include "libmt.h"
#include "camera.h"
#include "libgcl.h"
#include "libgv.h"

static ACT_NODE const *SD_ListenerActor ;
static FVECTOR const *SD_ListenerPosition ;

SD_STATE SD_MainState ;

void SD_SetListener( ACT_NODE const *actor, FVECTOR const *position )
{
	SD_ListenerActor = actor ;
	SD_ListenerPosition = position ;
}

FVECTOR const *SD_GetListenerPosition( void )
{
	if( SD_ListenerActor == NULL || SD_ListenerActor->handle == 0 ) return NULL ;
	return SD_ListenerPosition ;
}

static float const SD_ATAN_COEF[ 8 ] = {
	 0.9999993443489075f,
	-0.33329856395721436f,
	 0.19946447014808655f,
	-0.1390853375196457f,
	 0x1.8aefbep-4f,
	-0.055909886956214905f,
	 0.021861229091882706f,
	-0x1.09afcep-8f,
} ;

#define SD_ATAN_QUARTER_PI		0x1.921fb6p-1f
#define SD_ATAN_HALF_PI			0x1.921fb6p+0f
#define SD_ATAN_PI				0x1.921fb6p+1f

static float	sd_atan_approx( float a, float b ) ;
static void		sd_normalize_or_leave( FVECTOR *v ) ;
static int		sd_aux_mode( u_short aux ) ;
static int		sd_calc_channel_pan_vol( SD_VOICE_CHANNEL *chan, FMATRIX *coneMtx, FMATRIX *pointMtx, u_char *outPanVol ) ;
static void		sd_send_reposition( SD_VOICE_CHANNEL *chan, u_char const *outPanVol, u_long cmd ) ;

static inline __attribute__(( always_inline )) float sd_update_safe_div( float numerator, float denominator )
{
	return numerator / denominator ;
}

static inline __attribute__(( always_inline )) float sd_update_safe_inv_sqrt( float value )
{
	return 1.0f / sqrtf( value ) ;
}

static float sd_atan_approx( float a, float b )
{
	int		negA, negB, swap ;
	float	r, r2, p ;

	negA = ( a < 0.0f ) ; if( negA ) a = -a ;
	negB = ( b < 0.0f ) ; if( negB ) b = -b ;

	if( b < a ){
		swap = TRUE ;
		r = sd_update_safe_div( b - a, a + b ) ;
	}else{
		swap = FALSE ;
		r = sd_update_safe_div( a - b, a + b ) ;
	}
	r2 = r * r ;

	p = SD_ATAN_COEF[ 7 ] ;
	p = p * r2 + SD_ATAN_COEF[ 6 ] ;
	p = p * r2 + SD_ATAN_COEF[ 5 ] ;
	p = p * r2 + SD_ATAN_COEF[ 4 ] ;
	p = p * r2 + SD_ATAN_COEF[ 3 ] ;
	p = p * r2 + SD_ATAN_COEF[ 2 ] ;
	p = p * r2 + SD_ATAN_COEF[ 1 ] ;
	p = p * r2 + SD_ATAN_COEF[ 0 ] ;
	p = p * r + SD_ATAN_QUARTER_PI ;

	if( swap ) p = SD_ATAN_HALF_PI - p ;
	if( negB )  p = SD_ATAN_PI - p ;
	if( negA )  p = -p ;

	return p ;
}

static void sd_normalize_or_leave( FVECTOR *v )
{
	float	lenSq ;
	float	scale ;

	lenSq = v->vx * v->vx + v->vy * v->vy + v->vz * v->vz ;
	if( lenSq > 1e-12f ){
		scale = sd_update_safe_inv_sqrt( lenSq ) ;
		v->vx *= scale ;
		v->vy *= scale ;
		v->vz *= scale ;
	}
}

static int sd_aux_mode( u_short aux )
{
	switch( aux ){
	case 0 :
	case 2 :
		return 1 ;
	case 3 :
		return 2 ;
	case 4 :
		return 3 ;
	default :
		return 0 ;
	}
}

static int sd_calc_channel_pan_vol( SD_VOICE_CHANNEL *chan, FMATRIX *coneMtx, FMATRIX *pointMtx, u_char *outPanVol )
{
	switch( sd_aux_mode( chan->aux ) ){
	case 1 :
		SD_Calc3DPositional( outPanVol, chan->flags, &chan->req, coneMtx ) ;
		return 1 ;
	case 2 :
		SD_Calc3DPositional( outPanVol, chan->flags, &chan->req, pointMtx ) ;
		return 1 ;
	case 3 :
		outPanVol[ 0 ] = 0x40 ;
		outPanVol[ 1 ] = 0 ;
		outPanVol[ 2 ] = 0 ;
		return 1 ;
	default :
		outPanVol[ 0 ] = 0x40 ;
		outPanVol[ 1 ] = 0 ;
		outPanVol[ 2 ] = 0 ;
		return 0 ;
	}
}

static void sd_send_reposition( SD_VOICE_CHANNEL *chan, u_char const *outPanVol, u_long cmd )
{
	u_int	payload ;

	cmd |= ( chan->pan & 0x7ff ) | ( ( u_long )( chan->vol & 0xfff ) << 12 ) ;
	payload = ( outPanVol[ 1 ] & 0x7f ) | ( ( outPanVol[ 0 ] & 0x7f ) << 7 ) | ( ( outPanVol[ 2 ] & 0x7f ) << 14 ) ;
	if( GS_Environment( "GS_TRACE_AUDIO" ) != NULL ){
		fprintf( stderr,
			"[audio] frame=%u 3d cmd=%08X handle=%08X payload=%08X\n",
			ACT_FrameCount, ( u_int )cmd, chan->handle, payload ) ;
	}
	if( ( ( u_int )cmd >> 24 ) == 0x43U ){
		GS_PC_AudioPlaySound3DGrouped( ( u_int )cmd & SD_VOICE_ID_MASK,
			chan->handle, outPanVol[ 1 ], outPanVol[ 0 ],
			( ( u_int )cmd >> 12 ) & 0xfff, outPanVol[ 2 ] ) ;
	}else if( ( ( u_int )cmd >> 24 ) == 0x45U ){
		GS_PC_AudioUpdateSound3DComplete( chan->handle,
			outPanVol[ 1 ], outPanVol[ 0 ], outPanVol[ 2 ] ) ;
	}
	JSIFMAN_SendCmd( cmd, payload, 0, chan->handle ) ;
}

void SD_Update3D( SD_STATE *state )
{
	FVECTOR const *listenerPosition ;
	FMATRIX		camMtx ;
	FMATRIX		coneMtx ;
	FMATRIX		pointMtx ;
	FVECTOR		crossAxis ;
	SD_VOICE_CHANNEL	*chan ;
	int			group, ch, i ;
	int			found ;
	u_char		outPanVol[ 3 ] ;

	listenerPosition = SD_GetListenerPosition() ;
	if( listenerPosition == NULL ) return ;

	CAM_GetMatrix( &camMtx.m[ 0 ][ 0 ] ) ;

	crossAxis.vx = camMtx.m[1][1] * camMtx.m[2][2] - camMtx.m[2][1] * camMtx.m[1][2] ;
	crossAxis.vy = camMtx.m[1][2] * camMtx.m[2][0] - camMtx.m[2][2] * camMtx.m[1][0] ;
	crossAxis.vz = camMtx.m[1][0] * camMtx.m[2][1] - camMtx.m[2][0] * camMtx.m[1][1] ;
	crossAxis.vw = 0.0f ;
	sd_normalize_or_leave( &crossAxis ) ;

	coneMtx.m[0][0] = crossAxis.vx ;    coneMtx.m[0][1] = crossAxis.vy ;    coneMtx.m[0][2] = crossAxis.vz ;    coneMtx.m[0][3] = crossAxis.vw ;
	coneMtx.m[1][0] = camMtx.m[1][0] ;  coneMtx.m[1][1] = camMtx.m[1][1] ;  coneMtx.m[1][2] = camMtx.m[1][2] ;  coneMtx.m[1][3] = camMtx.m[1][3] ;
	coneMtx.m[2][0] = camMtx.m[2][0] ;  coneMtx.m[2][1] = camMtx.m[2][1] ;  coneMtx.m[2][2] = camMtx.m[2][2] ;  coneMtx.m[2][3] = camMtx.m[2][3] ;
	coneMtx.m[3][0] = camMtx.m[3][0] ;  coneMtx.m[3][1] = camMtx.m[3][1] ;  coneMtx.m[3][2] = camMtx.m[3][2] ;  coneMtx.m[3][3] = 1.0f ;
	MT_InversMatrix( &coneMtx, &coneMtx ) ;

	pointMtx.m[0][0] = crossAxis.vx ;   pointMtx.m[0][1] = crossAxis.vy ;   pointMtx.m[0][2] = crossAxis.vz ;   pointMtx.m[0][3] = crossAxis.vw ;
	pointMtx.m[1][0] = camMtx.m[1][0] ; pointMtx.m[1][1] = camMtx.m[1][1] ; pointMtx.m[1][2] = camMtx.m[1][2] ; pointMtx.m[1][3] = camMtx.m[1][3] ;
	pointMtx.m[2][0] = camMtx.m[2][0] ; pointMtx.m[2][1] = camMtx.m[2][1] ; pointMtx.m[2][2] = camMtx.m[2][2] ; pointMtx.m[2][3] = camMtx.m[2][3] ;
	pointMtx.m[3][0] = listenerPosition->vx ; pointMtx.m[3][1] = listenerPosition->vy ; pointMtx.m[3][2] = listenerPosition->vz ; pointMtx.m[3][3] = 1.0f ;
	MT_InversMatrix( &pointMtx, &pointMtx ) ;

	for( group = 0 ; group < SD_VOICE_CHANNEL_GROUPS ; group++ ){
		if( state->group_used[ group ] == 0 ) continue ;

		for( ch = 0 ; ch < SD_VOICE_CHANNELS_PER_GROUP ; ch++ ){
			if( ( state->group_used[ group ] & ( 1 << ch ) ) == 0 ) continue ;

			chan = &state->channels[ group ][ ch ] ;

			if( chan->flags & SD_VOICE_FLAG_ACTIVE ){

				chan->flags &= ~SD_VOICE_FLAG_ACTIVE ;
				chan->hold = 8 ;
				if( sd_calc_channel_pan_vol( chan, &coneMtx, &pointMtx, outPanVol ) ){
					sd_send_reposition( chan, outPanVol, SD_CMD_VOICE3D_START ) ;
				}
			}else{
				if( chan->hold != 0 ) chan->hold-- ;

				found = 0 ;
				for( i = JSIFMAN_SEQUENCE_COUNT - 1 ; i >= 0 ; i-- ){
					if( JSIFMAN_SoundStatus.sequence[ i ].handle == chan->handle ){
						found = 1 ;
						break ;
					}
				}

				if( found ){
					sd_calc_channel_pan_vol( chan, &coneMtx, &pointMtx, outPanVol ) ;
					sd_send_reposition( chan, outPanVol, SD_CMD_VOICE3D_UPDATE ) ;
				}else if( chan->hold == 0 ){
					state->group_used[ group ] &= ~( 1 << ch ) ;
				}
			}
		}
	}
}

static int SoundLoadQueueIsValid( const SD_STATE *state )
{
	return state != NULL && state->load_count >= 0 &&
		state->load_count <= SD_LOAD_QUEUE_CAPACITY &&
		( state->load_state == 0 ||
		  ( state->load_state == 1 && state->load_count > 0 ) ) ;
}

int SD_ProcessLoadQueue( SD_STATE *state, int flush )
{
	int i ;

	if( flush == 0 ) return 1 ;
	if( !SoundLoadQueueIsValid( state ) ) return -1 ;

	while( state->load_count > 0 ){
		if( state->load_state == 0 ){
			DBG_Printf( "SoundLoadQueue\n" ) ;
			SD_RequestPack( state->load_queue[ 0 ] & 0x7fff ) ;
			state->load_state = 1 ;
		}
		SD_WaitBusy() ;
		DBG_Printf( "Sound Load end\n" ) ;

		state->load_count-- ;
		for( i = 0; i < state->load_count; ++i ){
			state->load_queue[ i ] = state->load_queue[ i + 1 ] ;
		}
		state->load_queue[ state->load_count ] = 0 ;
		state->load_state = 0 ;
	}
	return 1 ;
}

void SD_UpdateCooldownA( SD_STATE *state )
{
	SD_COOLDOWN_ENTRY	*read ;
	SD_COOLDOWN_ENTRY	*write ;
	int					i ;
	int					expired ;

	write = state->cooldownA ;
	expired = 0 ;
	if( state->voiceA_count != 0 ){
		read = state->cooldownA ;
		for( i = 0 ; i < state->voiceA_count ; i++ ){
			if( --read->ticks == 0 ){
				expired++ ;
			}else{
				*write = *read ;
				write++ ;
			}
			read++ ;
		}
	}
	state->voiceA_count -= expired ;
}

void SD_UpdateCooldownB( SD_STATE *state )
{
	SD_COOLDOWN_ENTRY	*read ;
	SD_COOLDOWN_ENTRY	*write ;
	int					i ;
	int					expired ;

	write = state->cooldownB ;
	expired = 0 ;
	if( state->voiceB_count != 0 ){
		read = state->cooldownB ;
		for( i = 0 ; i < state->voiceB_count ; i++ ){
			if( --read->ticks == 0 ){
				expired++ ;
			}else{
				*write = *read ;
				write++ ;
			}
			read++ ;
		}
	}
	state->voiceB_count -= expired ;
}

void SD_Update( void )
{
	static u_int nativeTraceTicks ;

	nativeTraceTicks++ ;
	if( GS_Environment( "GS_TRACE_AUDIO" ) != NULL &&
		( nativeTraceTicks % 60 ) == 0 ){
		fprintf( stderr, "[audio] frame=%u daemon tick=%u listener=%p handle=%llu groups=%02X,%02X,%02X,%02X,%02X,%02X\n",
			ACT_FrameCount, nativeTraceTicks, ( void const * )SD_ListenerActor,
			SD_ListenerActor != NULL ?
				( unsigned long long )SD_ListenerActor->handle : 0ULL,
			SD_MainState.group_used[ 0 ], SD_MainState.group_used[ 1 ],
			SD_MainState.group_used[ 2 ], SD_MainState.group_used[ 3 ],
			SD_MainState.group_used[ 4 ], SD_MainState.group_used[ 5 ] ) ;
	}
	SD_ProcessLoadQueue( &SD_MainState, 0 ) ;
	SD_Update3D( &SD_MainState ) ;
	SD_UpdateCooldownA( &SD_MainState ) ;
	SD_UpdateCooldownB( &SD_MainState ) ;
	GS_PC_AudioUpdate() ;
}

int SD_RequestLoad( void )
{
	if( GCL_GetOption( 'p' ) == NULL ) return -1 ;

	if( SD_EnqueueLoad( ( short )GCL_GetNextInt(), 0 ) < 0 ) return -1 ;

	if( GCL_GetOption( 'l' ) != NULL ){
		return SD_ProcessLoadQueue( &SD_MainState, 1 ) ;
	}
	return 1 ;
}

int SD_EnqueueLoad( short id, int flush )
{
	if( !SoundLoadQueueIsValid( &SD_MainState ) ||
		SD_MainState.load_count == SD_LOAD_QUEUE_CAPACITY ) return -1 ;

	SD_MainState.load_queue[ SD_MainState.load_count ] = id ;
	SD_MainState.load_count++ ;

	if( flush != 0 ){
		return SD_ProcessLoadQueue( &SD_MainState, 1 ) ;
	}
	return 1 ;
}

void SD_Calc3DPositional( u_char *out_pan_vol, u_long flags, const SD_VOICE_REQUEST *req, const FMATRIX *invMtx )
{
	FVECTOR				relPos ;
	FVECTOR				xformOrient ;
	float				dist ;
	float				level ;
	float				gain ;
	float				angle ;
	float				outerGain ;
	int					iDist ;
	int					iAngle ;
	int					minLevel ;
	int					pan ;

	out_pan_vol[ 2 ] = req->def.flags ;

	if( ( flags & ( SD_PAN_MODE_CONE | SD_PAN_MODE_POINT ) ) == 0 ){
		out_pan_vol[ 0 ] = 0 ;
		out_pan_vol[ 1 ] = 0 ;
		return ;
	}

	relPos.vx = invMtx->m[0][0]*req->pos.vx + invMtx->m[1][0]*req->pos.vy + invMtx->m[2][0]*req->pos.vz + invMtx->m[3][0] ;
	relPos.vy = invMtx->m[0][1]*req->pos.vx + invMtx->m[1][1]*req->pos.vy + invMtx->m[2][1]*req->pos.vz + invMtx->m[3][1] ;
	relPos.vz = invMtx->m[0][2]*req->pos.vx + invMtx->m[1][2]*req->pos.vy + invMtx->m[2][2]*req->pos.vz + invMtx->m[3][2] ;
	relPos.vw = 1.0f ;

	if( ( flags & SD_PAN_MODE_CONE ) == 0 ){
		out_pan_vol[ 1 ] = 0 ;
	}else{
		angle = sd_atan_approx( -relPos.vx, relPos.vz ) ;
		pan = ( ( int )sd_update_safe_div( angle * 32768.0f, SD_ATAN_PI ) >> 10 ) & 0x3f ;
		out_pan_vol[ 1 ] = ( u_char )pan ;
	}

	if( ( flags & SD_PAN_MODE_POINT ) == 0 ){
		out_pan_vol[ 0 ] = 0 ;
	}else{
		level = 64.0f ;
		dist = MT_Vec3Length( &relPos ) ;
		iDist = ( int )dist ;

		if( ( int )req->def.dist_near <= iDist ){
			minLevel = req->def.priority >> 1 ;
			if( ( int )req->def.dist_far < iDist ){
				level = ( float )minLevel ;
			}else{
				level = ( float )( 0x40 - minLevel ) * sd_update_safe_div(
					( float )( ( int )req->def.dist_far - iDist ),
					( float )( ( int )req->def.dist_far - ( int )req->def.dist_near ) ) + ( float )minLevel ;
			}
		}

		xformOrient.vx = invMtx->m[0][0]*req->orient.vx + invMtx->m[1][0]*req->orient.vy + invMtx->m[2][0]*req->orient.vz ;
		xformOrient.vy = invMtx->m[0][1]*req->orient.vx + invMtx->m[1][1]*req->orient.vy + invMtx->m[2][1]*req->orient.vz ;
		xformOrient.vz = invMtx->m[0][2]*req->orient.vx + invMtx->m[1][2]*req->orient.vy + invMtx->m[2][2]*req->orient.vz ;

		sd_normalize_or_leave( &relPos ) ;
		angle = ( float )acos( -( xformOrient.vx*relPos.vx + xformOrient.vy*relPos.vy + xformOrient.vz*relPos.vz ) ) ;
		iAngle = ( int )sd_update_safe_div( angle * 32768.0f, SD_ATAN_PI ) ;

		gain = 1.0f ;
		if( req->def.vol <= iAngle ){
			outerGain = req->def.pitch ;
			if( req->def.pan < iAngle ){
				gain = outerGain ;
			}else{
				gain = ( 1.0f - outerGain ) * sd_update_safe_div(
					( float )( ( int )req->def.pan - iAngle ),
					( float )( ( int )req->def.pan - req->def.vol ) ) + outerGain ;
			}
		}

		level = 64.0f - level * gain ;
		out_pan_vol[ 0 ] = ( u_char )level ;
	}
}
