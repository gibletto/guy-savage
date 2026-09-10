#include "mgs_type.h"
#include "libgv.h"
#include "pc_io.h"

#define DECI2_TTY_INIT_TAG	0x201F8FE8

void DBG_Deci2Send1( u_int a, u_int b, u_int c )
{
	struct {
		u_int	id ;
		u_int	arg2 ;
		u_int	arg3 ;
		u_int	tag ;
	} pkt ;

	pkt.id   = a & 0xffff ;
	pkt.arg2 = b ;
	pkt.arg3 = c ;
	pkt.tag  = DECI2_TTY_INIT_TAG ;

	Deci2Call( DECI2_CH_TTY_INIT, &pkt ) ;
}

void DBG_Deci2Send2( u_int a )
{
	u_int	value ;

	value = a ;

	Deci2Call( DECI2_CH_2, &value ) ;
}

void DBG_Deci2Send3( u_int a, char b )
{
	struct {
		u_int	value ;
		int		flag ;
	} pkt ;

	pkt.value = a ;
	pkt.flag  = b ;

	Deci2Call( DECI2_CH_TTY_PUTS_A, &pkt ) ;
}

void DBG_Deci2Send4( u_int a )
{
	u_int	value ;

	value = a ;

	Deci2Call( DECI2_CH_TTY_PUTS_B, &value ) ;
}

void DBG_Deci2SendNeg5( u_int a, u_int b, u_int c )
{
	struct {
		u_int	arg1 ;
		u_int	arg2 ;
		u_int	arg3 ;
	} pkt ;

	pkt.arg1 = a ;
	pkt.arg2 = b ;
	pkt.arg3 = c & 0xffff ;

	Deci2Call( DECI2_CH_TTY_CMD_A, &pkt ) ;
}

void DBG_Deci2SendNeg6( u_int a, u_int b, u_int c )
{
	struct {
		u_int	arg1 ;
		u_int	arg2 ;
		u_int	arg3 ;
	} pkt ;

	pkt.arg1 = a ;
	pkt.arg2 = b ;
	pkt.arg3 = c & 0xffff ;

	Deci2Call( DECI2_CH_TTY_CMD_B, &pkt ) ;
}

void DBG_Deci2SendNeg7( u_int a, char b )
{
	struct {
		u_int	value ;
		int		flag ;
	} pkt ;

	pkt.value = a ;
	pkt.flag  = b ;

	Deci2Call( DECI2_CH_7, &pkt ) ;
}

void DBG_Deci2SendNeg8( u_int a )
{
	u_int	value ;

	value = a ;

	Deci2Call( DECI2_CH_8, &value ) ;
}

void DBG_Deci2SendNeg9( u_int a )
{
	u_int	value ;

	value = a ;

	Deci2Call( DECI2_CH_9, &value ) ;
}

void DBG_Deci2Send16( u_int a )
{
	u_int	value ;

	value = a ;

	Deci2Call( DECI2_CH_KPRINTF, &value ) ;
}
