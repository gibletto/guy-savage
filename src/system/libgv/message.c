#include "mgs_type.h"
#include "libgv.h"

#include <string.h>

typedef struct {
	ACT_MSG	messages[ ACT_MAX_MESSAGES ] ;
	int		num ;
	int		work[ ACT_MAX_MESSAGE_PARAM ] ;
	int		*ptr ;
	int		use ;
	int		dummy ;
} MESSAGE_LIST ;

#if defined( _MSC_VER )
static __declspec( align( 16 ) ) MESSAGE_LIST message_list[ 2 ] ;
#else
DECL_ALIGN16 static MESSAGE_LIST	message_list[ 2 ] ALIGN16 ;
#endif
static int			which_buffer ;

static int *set_message_param( MESSAGE_LIST *list, int const *message, int message_len )
{
	int	*p, *res ;
	int	i ;

	if( message_len >= ACT_MAX_MESSAGE_PARAM - list->use ){
		return NULL ;
	}
	res = p = list->ptr ;
	for( i = message_len; i > 0; i-- ){
		*( p++ ) = *( message++ ) ;
	}
	list->ptr = p ;
	list->use += message_len ;

	return res ;
}

static void slide_message_forward( ACT_MSG *ptr, int n_ptr )
{
	memmove( ptr + 1, ptr, sizeof( ACT_MSG ) * n_ptr ) ;
}

static int msg_check( int madd, int cadd )
{
	if( ( madd & 0xFF000000 ) == 0 ){
		if( madd == ( cadd & 0x00FFFFFF ) ){
			return 1 ;
		}
	} else if( madd == cadd ){
		return 1 ;
	}
	return 0 ;
}

void ACT_MsgInit( void )
{
	int i ;
	for( i = 0; i < 2; i++ ){
		message_list[ i ].num = 0 ;
		message_list[ i ].use = 0 ;
		message_list[ i ].ptr = message_list[ i ].work ;
	}
	which_buffer = 0 ;
}

void ACT_MsgSwapBuffers( void )
{
	MESSAGE_LIST	*list ;
	int				old ;

	old = which_buffer ;
	which_buffer = 1 - old ;

	list = &message_list[ old ] ;
	list->use = 0 ;
	list->ptr = list->work ;
	list->num = 0 ;
}

int ACT_MsgSend( ACT_MSG const *send )
{
	MESSAGE_LIST	*list ;
	ACT_MSG			*msg ;
	int				*param ;
	int				address, length, num, i ;
	u_short			flag ;
	if( send == NULL || send->message_len < 0 ||
		( send->message_len > 0 && send->message == NULL ) ) return -1 ;

	list = &message_list[ 1 - which_buffer ] ;

	num = list->num ;
	if( num >= ACT_MAX_MESSAGES ){
		DBG_Printf( "message bufffer full\n" ) ;
		return -1 ;
	}
	list->num = num + 1 ;

	param = set_message_param( list, send->message, send->message_len ) ;
	if( param == NULL ){
		DBG_Printf( "message param full\n" ) ;
		list->num = num ;
		return -1 ;
	}

	msg = list->messages ;
	address = send->address ;
	length = 0 ;
	flag = 0 ;
	for( i = num; i > 0; i-- ){
		if( msg->address == address ){
			length = msg->length ;
			flag = msg->flag ;
			slide_message_forward( msg, i ) ;
			break ;
		}
		msg++ ;
	}
	msg->address = address ;
	msg->length = ( short )( length + 1 ) ;
	msg->message_len = send->message_len ;
	msg->message = param ;
	msg->flag = flag ;
	if( send->message_len > 0 && param[ 0 ] == ACT_MSG_KILL_ID ){
		msg->flag |= ACT_MSG_FLAG_KILL ;
	}
	return 0 ;
}

long ACT_MsgGet( u_int id, ACT_MSG **out )
{
	MESSAGE_LIST	*list ;
	ACT_MSG			*msg ;
	long			len ;
	int				num ;

	len = 0 ;
	if( out == NULL ) return 0 ;
	if( ACT_PauseMask != 0 ) return 0 ;

	list = &message_list[ which_buffer ] ;
	if( ( num = list->num ) == 0 ) return 0 ;
	msg = list->messages ;

	if( ( id & 0xFF000000 ) == 0 ){

		while( --num >= 0 ){
			if( ( u_int )msg->address == id ){
				*out = msg ;
				msg->flag = ACT_MSG_FLAG_RECEIVED ;
				return msg->length ;
			}
			msg++ ;
		}
	} else {

#if defined( _MSC_VER )
		static __declspec( align( 16 ) ) ACT_MSG buf[ ACT_MAX_MESSAGES ] ;
#else
		DECL_ALIGN16 static ACT_MSG	buf[ ACT_MAX_MESSAGES ] ALIGN16 ;
#endif
		ACT_MSG			*top ;

		top = buf ;
		while( num > 0 ){
			if( msg_check( msg->address, id ) ){
				msg->flag = ACT_MSG_FLAG_RECEIVED ;
				memcpy( top, msg, sizeof( ACT_MSG ) * msg->length ) ;
				top += msg->length ;
				len += msg->length ;
			}
			num -= msg->length ;
			msg += msg->length ;
		}
		if( len > 0 ){
			*out = buf ;
		} else {
			len = 0 ;
		}
	}
	return len ;
}
