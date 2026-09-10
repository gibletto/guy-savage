#include "mgs_type.h"
#include "libsnd.h"

void SD_SendCmdCD( int channel, void *buffer )
{
	JSIFMAN_ProcessCmd( SD_CMD_PCM_CD | ( ( u_int )channel & 0x7f ), buffer, 0, 0 ) ;
}

void SD_SendCmdD1( int channel )
{
	JSIFMAN_ProcessCmd( SD_CMD_PCM_D1 | ( ( u_int )channel & 0x7f ), 0, 0, 0 ) ;
}

long SD_SendCmdC8( int channel )
{
	return JSIFMAN_ProcessCmd( SD_CMD_PCM_C8 | ( ( u_int )channel & 0x7f ), 0, 0, 0 ) ;
}

void SD_SendCmdC3( int channel )
{
	JSIFMAN_ProcessCmd( SD_CMD_PCM_C3 | ( ( u_int )channel & 0x7f ), 0, 0, 0 ) ;
}

void SD_SendCmdC4( int channel )
{
	JSIFMAN_ProcessCmd( SD_CMD_PCM_C4 | ( ( u_int )channel & 0x7f ), 0, 0, 0 ) ;
}

void SD_SendCmdC5( int channel, int mode )
{
	JSIFMAN_SendCmd( SD_CMD_PCM_C5 | ( ( u_int )channel & 0x7f ),
						( u_int )mode & 0x7f, 0, 0 ) ;
}

void SD_SendCmdC6( int channel, int lo, int hi )
{
	u_int	value ;

	value = ( ( u_int )lo & 0x7f ) << 14 ;
	value |= ( ( u_int )hi & 0x7f ) << 7 ;
	JSIFMAN_SendCmd( SD_CMD_PCM_C6 | ( ( u_int )channel & 0x7f ),
						value, 0, 0 ) ;
}

int SD_SendCmdC9( int channel )
{
	return ( int )JSIFMAN_ProcessCmd( SD_CMD_PCM_C9 |
										( ( u_int )channel & 0x7f ), 0, 0, 0 ) ;
}

int SD_SendCmdD4( int channel )
{
	return ( int )JSIFMAN_ProcessCmd( SD_CMD_PCM_D4 | ( ( u_int )channel & 0x7f ), 0, 0, 0 ) ;
}

int SD_SendCmdD5( int channel )
{
	return ( int )JSIFMAN_ProcessCmd( SD_CMD_PCM_D5 | ( ( u_int )channel & 0x7f ), 0, 0, 0 ) ;
}

void SD_SendCmdD2( int channel, void *buffer, u_int size )
{
	JSIFMAN_ProcessCmd( SD_CMD_PCM_D2 | ( ( u_int )channel & 0x7f ), buffer, size, 0 ) ;
}

void SD_SendCmd92( int channel, void *buffer )
{
	( void )channel ;
	JSIFMAN_ProcessCmd( SD_CMD_PCM_92, buffer, 0, 0 ) ;
}

void SD_SendCmd96( int channel )
{
	( void )channel ;
	JSIFMAN_ProcessCmd( SD_CMD_PCM_96, 0, 0, 0 ) ;
}

long SD_SendCmd8A( int channel )
{
	( void )channel ;
	return JSIFMAN_ProcessCmd( SD_CMD_PCM_8A, 0, 0, 0 ) ;
}

void SD_SendCmd83( int channel )
{
	( void )channel ;
	JSIFMAN_ProcessCmd( SD_CMD_PCM_83, 0, 0, 0 ) ;
}

void SD_SendCmd84( int channel )
{
	( void )channel ;
	JSIFMAN_ProcessCmd( SD_CMD_PCM_84, 0, 0, 0 ) ;
}

void SD_SendCmd85( int channel, int mode )
{
	( void )channel ;
	JSIFMAN_SendCmd( SD_CMD_PCM_85, ( u_int )mode & 0x7f, 0, 0 ) ;
}

void SD_SendCmd86( int channel, int lo, int hi )
{
	( void )channel ;
	JSIFMAN_SendCmd( SD_CMD_PCM_86,
						( ( u_int )lo & 0x7f ) << 14,
						( ( u_int )hi & 0x7f ) << 7, 0 ) ;
}

int SD_SendCmd8B( int channel )
{
	( void )channel ;
	return ( int )JSIFMAN_ProcessCmd( SD_CMD_PCM_8B, 0, 0, 0 ) ;
}

int SD_SendCmd99( int channel )
{
	( void )channel ;
	return ( int )JSIFMAN_ProcessCmd( SD_CMD_PCM_99, 0, 0, 0 ) ;
}

int SD_SendCmd9A( int channel )
{
	( void )channel ;
	return ( int )JSIFMAN_ProcessCmd( SD_CMD_PCM_9A, 0, 0, 0 ) ;
}

void SD_SendCmd97( int channel, void *buffer, u_int size )
{
	( void )channel ;
	JSIFMAN_ProcessCmd( SD_CMD_PCM_97, buffer, size, 0 ) ;
}
