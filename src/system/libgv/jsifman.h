#ifndef __JSIFMAN_H__
#define __JSIFMAN_H__

#include "libgv.h"

#define JSIFMAN_SEQUENCE_COUNT 44
#define JSIFMAN_CHANNEL_COUNT 2
#define JSIFMAN_PAIR_COUNT 8
#define JSIFMAN_STATUS24_COUNT 6
#define JSIFMAN_STATUS_WORD_COUNT 2051
#define JSIFMAN_SEQUENCE_INACTIVE 0x1fffU

typedef struct _JSIFMAN_STATUS_PAIR {
	u_short	first ;
	u_short	second ;
} JSIFMAN_STATUS_PAIR ;

typedef struct _JSIFMAN_STATUS_HEAD {
	union {
		u_int		word ;
		struct {
			signed char	value ;
			u_char		reserved01[ 3 ] ;
		} byte ;
	} status ;
	int			value04 ;
	int			value08 ;
	int			value0c ;
	int			value10 ;
	int			value14 ;
	int			value18 ;
	int			value1c ;
	int			scale ;
	int			value24 ;
	int			value28 ;
	JSIFMAN_STATUS_PAIR pair[ JSIFMAN_PAIR_COUNT ] ;
	u_int		readyBits ;
} JSIFMAN_STATUS_HEAD ;

typedef struct _JSIFMAN_SEQUENCE_STATUS {
	u_int	state ;
	u_int	handle ;
} JSIFMAN_SEQUENCE_STATUS ;

typedef struct _JSIFMAN_STATUS12 {
	u_int	value[ 3 ] ;
} JSIFMAN_STATUS12 ;

typedef struct _JSIFMAN_STATUS24 {
	u_int	value[ 6 ] ;
} JSIFMAN_STATUS24 ;

typedef struct _JSIFMAN_CHANNEL_STATUS {
	int	mode ;
	int	position ;
	int	value08 ;
	int	value0c ;
	int	value10 ;
	int	value14 ;
} JSIFMAN_CHANNEL_STATUS ;

typedef struct _JSIFMAN_SOUND_STATUS {
	JSIFMAN_STATUS_HEAD		head ;
	JSIFMAN_CHANNEL_STATUS	channel[ JSIFMAN_CHANNEL_COUNT ] ;
	int transferState ;
	u_int reserved84[ 4 ] ;
	JSIFMAN_SEQUENCE_STATUS	sequence[ JSIFMAN_SEQUENCE_COUNT ] ;
	JSIFMAN_STATUS12		status12[ JSIFMAN_SEQUENCE_COUNT ] ;
	JSIFMAN_STATUS24		status24[ JSIFMAN_STATUS24_COUNT ] ;
	u_int word[ JSIFMAN_STATUS_WORD_COUNT ] ;
} JSIFMAN_SOUND_STATUS ;

typedef char JSIFMAN_STATUS_HEAD_ready_check[
	__builtin_offsetof( JSIFMAN_STATUS_HEAD, readyBits ) == 0x4c ? 1 : -1 ] ;
typedef char JSIFMAN_STATUS_HEAD_transfer_check[
	__builtin_offsetof( JSIFMAN_SOUND_STATUS, transferState ) == 0x80 ? 1 : -1 ] ;
typedef char JSIFMAN_STATUS_PAIR_start_check[
	__builtin_offsetof( JSIFMAN_STATUS_HEAD, pair ) == 0x2c ? 1 : -1 ] ;
typedef char JSIFMAN_STATUS8_start_check[
	__builtin_offsetof( JSIFMAN_SOUND_STATUS, sequence ) == 0x94 ? 1 : -1 ] ;
typedef char JSIFMAN_STATUS12_start_check[
	__builtin_offsetof( JSIFMAN_SOUND_STATUS, status12 ) == 0x1f4 ? 1 : -1 ] ;
typedef char JSIFMAN_STATUS24_start_check[
	__builtin_offsetof( JSIFMAN_SOUND_STATUS, status24 ) == 0x404 ? 1 : -1 ] ;
typedef char JSIFMAN_STATUS_WORD_start_check[
	__builtin_offsetof( JSIFMAN_SOUND_STATUS, word ) == 0x494 ? 1 : -1 ] ;
typedef char JSIFMAN_CHANNEL_size_check[
	sizeof( JSIFMAN_CHANNEL_STATUS ) == 0x18 ? 1 : -1 ] ;
typedef char JSIFMAN_CHANNEL_start_check[
	__builtin_offsetof( JSIFMAN_SOUND_STATUS, channel ) == 0x50 ? 1 : -1 ] ;
typedef char JSIFMAN_SOUND_STATUS_size_check[
	sizeof( JSIFMAN_SOUND_STATUS ) == 0x24a0 ? 1 : -1 ] ;

#ifdef __cplusplus
extern "C" {
#endif
extern JSIFMAN_SOUND_STATUS JSIFMAN_SoundStatus ;
#ifdef __cplusplus
}
#endif

#endif
