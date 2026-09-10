#include "mgs_type.h"
#include "libgv.h"
#include "jsifman.h"
#include "pc_io.h"
#include <string.h>

JSIFMAN_SOUND_STATUS JSIFMAN_SoundStatus __attribute__((aligned(64))) ;

enum {
	JSIF_CMD_IDLE				= 0x00,
	JSIF_CMD_INIT_MODULE		= 0x01,
	JSIF_CMD_READY_BITS		= 0x05,
	JSIF_CMD_COPY_STATUS8		= 0x47,
	JSIF_CMD_COPY_STATUS12		= 0x48,
	JSIF_CMD_COPY_STATUS24		= 0x49,
	JSIF_CMD_QUEUE_TRANSFER		= 0x4c,
	JSIF_CMD_QUERY_TRANSFER		= 0x4d,
	JSIF_CMD_COPY_STATUS_WORD	= 0x4f,
	JSIF_CMD_STATUS_BYTE		= 0x8a,
	JSIF_CMD_VALUE14			= 0x8b,
	JSIF_CMD_VALUE18			= 0x8c,
	JSIF_CMD_VALUE14_SCALED		= 0x8d,
	JSIF_CMD_VALUE18_SCALED		= 0x8e,
	JSIF_CMD_PAIR_FIRST			= 0x8f,
	JSIF_CMD_PAIR_SECOND		= 0x90,
	JSIF_CMD_VALUE1C			= 0x93,
	JSIF_CMD_PRODUCT14			= 0x94,
	JSIF_CMD_PRODUCT18			= 0x95,
	JSIF_CMD_SCALE				= 0x96,
	JSIF_CMD_STATUS_SHIFT8		= 0x98,
	JSIF_CMD_VALUE04			= 0x99,
	JSIF_CMD_VALUE08			= 0x9a,
	JSIF_CMD_VALUE0C			= 0x9b,
	JSIF_CMD_VALUE10			= 0x9c,
	JSIF_CMD_VALUE24			= 0x9d,
	JSIF_CMD_VALUE28			= 0x9e,
	JSIF_CMD_CHANNEL_NIBBLE		= 0xc8,
	JSIF_CMD_CHANNEL_MODE		= 0xc9,
	JSIF_CMD_CHANNEL_VALUE08	= 0xce,
	JSIF_CMD_CHANNEL_VALUE0C	= 0xcf,
	JSIF_CMD_CHANNEL_POSITION	= 0xd0,
	JSIF_CMD_CHANNEL_FLAGS		= 0xd1,
	JSIF_CMD_CHANNEL_SIGNED		= 0xd3,
	JSIF_CMD_CHANNEL_VALUE10	= 0xd4,
	JSIF_CMD_CHANNEL_VALUE14	= 0xd5
} ;

#define JSIF_REQUEST_ACTIVE		1ULL
#define JSIF_REQUEST_BUSY		2ULL
#define JSIF_SEQUENCE_MASK		0x3fffffffU
#define JSIF_STATE_KEEP_MASK	0xffffffff00000003ULL

long JSIFMAN_SendCmd( u_long cmd, u_int payload, u_int arg3, u_int port )
{
	/* Nothing reads the request record back, so the payload the packet used
	   to carry has nowhere left to go. */
	( void )payload ;
	return JSIFMAN_ProcessCmd( cmd, NULL, arg3, port ) ;
}

long JSIFMAN_ProcessCmd( u_long cmd, void *dst, u_int arg3, u_int port )
{
	JSIFMAN_SOUND_STATUS	*status ;
	u_int					type ;
	u_int					index ;

	type = ( u_int )cmd >> 24 ;
	status = GMD_InitReq.command.status ;

	switch( type ){
	case JSIF_CMD_IDLE:
		return 0 ;

	case JSIF_CMD_INIT_MODULE:
		if( ( GMD_InitReq.command.stateWords[ 0 ] & JSIF_REQUEST_ACTIVE ) != 0 ) return 0 ;
		return GMD_Init( ( u_int )cmd & 0x7f ) < 0 ? -1 : 0 ;

	case JSIF_CMD_READY_BITS:
		if( ( GMD_InitReq.command.stateWords[ 0 ] & JSIF_REQUEST_ACTIVE ) == 0 ) return 0 ;
		index = ( u_int )cmd & 0x7f ;
		if( index == 2 ) return status->head.readyBits & 1 ;
		if( index == 4 ) return ( status->head.readyBits >> 1 ) & 1 ;
		return 0 ;

	case JSIF_CMD_COPY_STATUS8:
		{
			JSIFMAN_SEQUENCE_STATUS	*record ;
			int				result ;

			index = ( u_int )cmd & 0x7f ;
			if( index >= JSIFMAN_SEQUENCE_COUNT ) return 0 ;
			record = &status->sequence[ index ] ;
			result = ( int )( record->state << 19 ) >> 19 ;
			if( dst != NULL ) memcpy( dst, record, sizeof( *record ) ) ;
			return result ;
		}

	case JSIF_CMD_COPY_STATUS12:
		index = ( u_int )cmd & 0x7f ;
		if( index >= JSIFMAN_SEQUENCE_COUNT ) return 0 ;
		if( dst != NULL ){
			memcpy( dst, &status->status12[ index ],
						sizeof( status->status12[ index ] ) ) ;
		}
		return 0 ;

	case JSIF_CMD_COPY_STATUS24:
		index = ( u_int )cmd & 0x7f ;
		if( index >= JSIFMAN_STATUS24_COUNT ) return 0 ;
		if( dst != NULL ){
			memcpy( dst, &status->status24[ index ],
						sizeof( status->status24[ index ] ) ) ;
		}
		return 0 ;

	case JSIF_CMD_QUERY_TRANSFER:
		{
			volatile u_long64	*requestState ;
			u_long64			state ;

			requestState = &GMD_InitReq.ready ;
			if( status->transferState == 1 ){
				state = *requestState & ~JSIF_REQUEST_BUSY ;
				*requestState = state ;
				return -1 ;
			}
			if( status->transferState == 0 || status->transferState == 2 ){
				return ( *requestState & JSIF_REQUEST_BUSY ) != 0 ;
			}
			state = *requestState & ~JSIF_REQUEST_BUSY ;
			*requestState = state ;
			return 1 ;
		}

	case JSIF_CMD_QUEUE_TRANSFER:
		{
			volatile u_long64	*requestState ;
			u_long64	state ;
			u_int		sequence ;
			u_int		packetPort ;

			if( status->transferState != 0 &&
				status->transferState != 2 &&
				status->transferState != 1 ) return -1 ;

			requestState = &GMD_InitReq.ready ;
			state = *requestState ;
			if( ( state & JSIF_REQUEST_BUSY ) != 0 ) return -1 ;

			state |= JSIF_REQUEST_BUSY ;
			*requestState = state ;
			sequence = ( u_int )( state >> 2 ) & JSIF_SEQUENCE_MASK ;
			if( sequence == 0 ){
				state = ( state & JSIF_STATE_KEEP_MASK ) | 4ULL ;
				*requestState = state ;
			}

			state = *requestState ;
			sequence = ( ( ( u_int )( state >> 2 ) & JSIF_SEQUENCE_MASK ) + 1U ) &
					   JSIF_SEQUENCE_MASK ;
			state = ( state & JSIF_STATE_KEEP_MASK ) | ( ( u_long64 )sequence << 2 ) ;
			packetPort = ( port & 0xfffff800U ) | ( sequence << 21 ) ;

			GMD_InitReq.command.destination = dst ;
			GMD_InitReq.command.argument = arg3 ;
			GMD_InitReq.command.port = packetPort ;
			*requestState = state ;
			GMD_InitReq.command.command = ( u_int )cmd ;
			GS_NativeSoundDriverCommand( ( u_int )cmd ) ;
			return 0 ;
		}

	case JSIF_CMD_COPY_STATUS_WORD:
		if( dst != NULL ){
			index = ( u_int )cmd & 0xfff ;
			if( index >= JSIFMAN_STATUS_WORD_COUNT ) return 0 ;
			*( u_int * )dst = status->word[ index ] ;
		}
		return 0 ;

	case JSIF_CMD_STATUS_BYTE:
		return status->head.status.byte.value ;

	case JSIF_CMD_VALUE14:
		return status->head.value14 ;

	case JSIF_CMD_VALUE18:
		return status->head.value18 ;

	case JSIF_CMD_VALUE14_SCALED:
		return ( int )( ( u_int )status->head.value14 << 4 ) / 3 ;

	case JSIF_CMD_VALUE18_SCALED:
		return ( int )( ( u_int )status->head.value18 << 4 ) / 3 ;

	case JSIF_CMD_PAIR_FIRST:
		index = ( u_int )cmd & 0x7f ;
		if( index >= JSIFMAN_PAIR_COUNT ) return 0 ;
		return status->head.pair[ index ].first ;

	case JSIF_CMD_PAIR_SECOND:
		index = ( u_int )cmd & 0x7f ;
		if( index >= JSIFMAN_PAIR_COUNT ) return 0 ;
		return status->head.pair[ index ].second ;

	case JSIF_CMD_VALUE1C:
		return status->head.value1c ;

	case JSIF_CMD_PRODUCT14:
		return ( int )( ( u_int )status->head.value14 * ( u_int )status->head.scale ) ;

	case JSIF_CMD_PRODUCT18:
		return ( int )( ( u_int )status->head.value18 * ( u_int )status->head.scale ) ;

	case JSIF_CMD_SCALE:
		return status->head.scale ;

	case JSIF_CMD_STATUS_SHIFT8:
		return status->head.status.word >> 8 ;

	case JSIF_CMD_VALUE04:
		return status->head.value04 ;

	case JSIF_CMD_VALUE08:
		return status->head.value08 ;

	case JSIF_CMD_VALUE0C:
		return status->head.value0c ;

	case JSIF_CMD_VALUE10:
		return status->head.value10 ;

	case JSIF_CMD_VALUE24:
		return status->head.value24 ;

	case JSIF_CMD_VALUE28:
		return status->head.value28 ;

	case JSIF_CMD_CHANNEL_NIBBLE:
		{
			JSIFMAN_CHANNEL_STATUS *channel ;

			index = ( u_int )cmd & 0x7f ;
			if( index >= JSIFMAN_CHANNEL_COUNT ) return 0 ;
			channel = &status->channel[ index ] ;
			return ( int )( ( u_int )channel->mode << 28 ) >> 28 ;
		}

	case JSIF_CMD_CHANNEL_MODE:
		index = ( u_int )cmd & 0x7f ;
		if( index >= JSIFMAN_CHANNEL_COUNT ) return 0 ;
		return status->channel[ index ].mode >> 4 ;

	case JSIF_CMD_CHANNEL_VALUE08:
		index = ( u_int )cmd & 0x7f ;
		if( index >= JSIFMAN_CHANNEL_COUNT ) return 0 ;
		return status->channel[ index ].value08 ;

	case JSIF_CMD_CHANNEL_VALUE0C:
		index = ( u_int )cmd & 0x7f ;
		if( index >= JSIFMAN_CHANNEL_COUNT ) return 0 ;
		return status->channel[ index ].value0c ;

	case JSIF_CMD_CHANNEL_POSITION:
		index = ( u_int )cmd & 0x7f ;
		if( index >= JSIFMAN_CHANNEL_COUNT ) return 0 ;
		return ( u_int )status->channel[ index ].position & 0x3fff ;

	case JSIF_CMD_CHANNEL_FLAGS:
		index = ( u_int )cmd & 0x7f ;
		if( index >= JSIFMAN_CHANNEL_COUNT ) return 0 ;
		return ( u_int )status->channel[ index ].position >> 19 ;

	case JSIF_CMD_CHANNEL_SIGNED:
		index = ( u_int )cmd & 0x7f ;
		if( index >= JSIFMAN_CHANNEL_COUNT ) return 0 ;
		return ( int )( ( u_int )status->channel[ index ].position << 13 ) >> 27 ;

	case JSIF_CMD_CHANNEL_VALUE10:
		index = ( u_int )cmd & 0x7f ;
		if( index >= JSIFMAN_CHANNEL_COUNT ) return 0 ;
		return status->channel[ index ].value10 ;

	case JSIF_CMD_CHANNEL_VALUE14:
		index = ( u_int )cmd & 0x7f ;
		if( index >= JSIFMAN_CHANNEL_COUNT ) return 0 ;
		return status->channel[ index ].value14 ;

	default:
		GMD_InitReq.command.destination = dst ;
		GMD_InitReq.command.argument = arg3 ;
		GMD_InitReq.command.port = port ;
		GMD_InitReq.command.command = ( u_int )cmd ;
		GS_NativeSoundDriverCommand( ( u_int )cmd ) ;
		return 0 ;
	}
}
