#include "mgs_type.h"
#include "libgv.h"
#include "pc_input.h"
#include <string.h>

#define InfoModeCurID		1
#define InfoModeCurExID		2
#define InfoModeCurMode		4

#define SCE_PADRup		( 1 << 4 )
#define SCE_PADRright	( 1 << 5 )
#define SCE_PADRdown	( 1 << 6 )
#define SCE_PADRleft	( 1 << 7 )

#define PARAM_MAX			6
#define PAD_ANALOG_MARGIN	47

__declspec( align( 64 ) ) GV_PAD GV_PadData[ GV_PAD_MAX ] = { 0 } ;
static PAD_RAWBUF PAD_ReadStaging[ 4 ] ;

static u_short const PAD_ButtonBitTable[ 12 ] = {
	0x0020, 0x0080, 0x0010, 0x0040,
	0x1000, 0x2000, 0x4000, 0x8000,
	0x0400, 0x0800, 0x0100, 0x0200
} ;
static u_char const PAD_ActAlignParam[ PARAM_MAX ] = {
	0, 1, 0xff, 0xff, 0xff, 0xff
} ;

static GV_PAD	*pad_get_port( int port ) ;
static u_char	pad_axis_delta( u_char raw, u_char *full ) ;
static u_char	pad_synth_digital_axis( u_short raw, u_short negBit, u_short posBit ) ;
static int		pad_reset_disconnect( GV_PAD *pad ) ;
static int		pad_reset_read( GV_PAD *pad, int port ) ;

static GV_PAD *pad_get_port( int port )
{
	if( port == 0 ){
		return &GV_PadData[ GV_PAD_1 ] ;
	}
	return &GV_PadData[ GV_PAD_2 ] ;
}

static u_char pad_axis_delta( u_char raw, u_char *full )
{
	int	delta ;

	delta = 127 - raw ;
	*full = ( u_char )delta ;
	if( ( u_char )( delta + PAD_ANALOG_MARGIN ) < PAD_ANALOG_MARGIN * 2 + 1 ){
		return 0 ;
	}
	return ( u_char )delta ;
}

static u_char pad_synth_digital_axis( u_short raw, u_short negBit, u_short posBit )
{
	u_char	v ;

	v = ( raw & negBit ) ? 0 : 0x7f ;
	if( raw & posBit ) return v ;
	return ( u_char )( v - 0x80 ) ;
}

void PAD_InitPad( void )
{
	GV_PAD	*direct ;

	if( scePadInit( 0 ) != 1 ){
		DBG_Printf( "GV_PAD::InitPad(void) : Init Failed\n" ) ;
	}

	direct = &GV_PadData[ GV_PAD_1_DIRECT ] ;
	while( scePadPortOpen( 0, 0, direct->sceBuf ) != 1 ) ;
	PAD_ClearState( direct ) ;
	PAD_ClearState( &GV_PadData[ GV_PAD_1 ] ) ;

	direct = &GV_PadData[ GV_PAD_2_DIRECT ] ;
	while( scePadPortOpen( 1, 0, direct->sceBuf ) != 1 ) ;
	PAD_ClearState( direct ) ;
	PAD_ClearState( &GV_PadData[ GV_PAD_2 ] ) ;

	GV_PadData[ GV_PAD_1_DIRECT ].overrideMask = 0 ;
	GV_PadData[ GV_PAD_2_DIRECT ].overrideMask = 0 ;
	GV_PadData[ GV_PAD_1 ].overrideMask = 0 ;
	GV_PadData[ GV_PAD_2 ].overrideMask = 0 ;

	GV_PadData[ GV_PAD_1_DIRECT ].configFlags = 0 ;
	GV_PadData[ GV_PAD_1_DIRECT ].neutralMask = 0 ;
	GV_PadData[ GV_PAD_2_DIRECT ].configFlags = 0 ;
	GV_PadData[ GV_PAD_2_DIRECT ].neutralMask = 0 ;
	GV_PadData[ GV_PAD_1 ].configFlags = 0 ;
	GV_PadData[ GV_PAD_1 ].neutralMask = 0 ;
	GV_PadData[ GV_PAD_2 ].configFlags = 0 ;
	GV_PadData[ GV_PAD_2 ].neutralMask = 0 ;
}

void PAD_UpdateVibration( GV_PAD *pad, int port )
{
	if( pad->id == 's' || pad->id == 'y' ){
		pad->actParam[ 0 ] = ( pad->vibMotor != 0 ) ? 1 : 0 ;
		pad->actParam[ 1 ] = ( u_char )pad->vibTime ;

		if( pad->actParam[ 0 ] != 0 || pad->actParam[ 1 ] != 0 ||
			pad->vibMotorPrev != 0 || pad->vibTimePrev != 0 ){
			scePadSetActDirect( port, 0, pad->actParam ) ;
		}

		pad->vibMotor = 0 ;
		pad->vibTime = 0 ;
		pad->vibMotorPrev = pad->actParam[ 0 ] ;
		pad->vibTimePrev = pad->actParam[ 1 ] ;
	}
}

void PAD_ComputeButtonState( GV_PAD *pad )
{
	PAD_RAWBUF	*buf ;
	u_int		rawMask ;
	u_short		bits ;
	u_short		oldStatus, newStatus ;
	int			i ;

	buf = &PAD_ReadStaging[ 0 ] ;

	if( !( pad->configFlags & PAD_CFGFLAG_DEMO ) ){
		if( pad->configFlags & ( PAD_CFGFLAG_1 | PAD_CFGFLAG_2 | PAD_CFGFLAG_4 | PAD_CFGFLAG_8 ) ){
			buf->button = 0xffff ;
			buf->analog[ 0 ] = buf->analog[ 1 ] = buf->analog[ 2 ] = buf->analog[ 3 ] = 0x7f ;
			memset( buf->pressure, 0, sizeof( buf->pressure ) ) ;
		}

		rawMask = pad->neutralMask | pad->overrideMask ;
		if( rawMask != 0 ){
			buf->button |= ( u_short )rawMask ;
			for( i = 0 ; i < 12 ; i++ ){
				if( ( buf->button & PAD_ButtonBitTable[ i ] ) == 0 ){
					buf->pressure[ i ] = 0 ;
				}
			}
		}
	}

	oldStatus = pad->digitalStatus ;
	newStatus = ( u_short )~buf->button ;
	pad->digitalStatusPrev = oldStatus ;
	pad->digitalRelease = buf->button & oldStatus ;
	pad->digitalPress = newStatus & ( u_short )~oldStatus ;
	pad->digitalStatus = pad->digitalStatusAlt = newStatus ;

	pad->id = buf->id ;
	if( pad->id == 'y' ){
		memcpy( pad->pressure, buf->pressure, sizeof( pad->pressure ) ) ;
	} else {
		for( i = 0 ; i < 12 ; i++ ){
			pad->pressure[ i ] = ( pad->digitalStatus & PAD_ButtonBitTable[ i ] ) ? 0xff : 0x00 ;
		}
	}

	if( pad->id == 'A' ){

		pad->rightDx = pad->rightDx2 = pad_synth_digital_axis( buf->button, SCE_PADRleft, SCE_PADRright ) ;
		pad->rightDy = pad->rightDy2 = pad_synth_digital_axis( buf->button, SCE_PADRup, SCE_PADRdown ) ;
		pad->leftDx = pad->leftDx2 = 0 ;
		pad->leftDy = pad->leftDy2 = 0 ;
		bits = 0 ;
	} else {
		pad->rightDx = pad_axis_delta( buf->analog[ 2 ], &pad->rightDx2 ) ;
		pad->rightDy = pad_axis_delta( buf->analog[ 3 ], &pad->rightDy2 ) ;
		pad->leftDx = pad_axis_delta( buf->analog[ 0 ], &pad->leftDx2 ) ;
		pad->leftDy = pad_axis_delta( buf->analog[ 1 ], &pad->leftDy2 ) ;

		bits = 0 ;
		if( ( signed char )pad->rightDx < -80 ) bits = SCE_PADRright ;
		else if( ( signed char )pad->rightDx > 80 ) bits = SCE_PADRleft ;
		if( ( signed char )pad->rightDy <= -81 ) bits |= SCE_PADRdown ;
		else if( ( signed char )pad->rightDy >= 81 ) bits |= SCE_PADRup ;
	}

	oldStatus = pad->status ;
	newStatus = bits | pad->digitalStatus ;
	pad->release = oldStatus & ( u_short )~newStatus ;
	pad->press = newStatus & ( u_short )~oldStatus ;
	pad->statusPrev = oldStatus ;
	pad->status = pad->statusAlt = newStatus ;
}

static int pad_reset_disconnect( GV_PAD *pad )
{
	PAD_ClearState( pad ) ;
	return 1 ;
}

static int pad_reset_read( GV_PAD *pad, int port )
{
	if( scePadRead( port, 0, &PAD_ReadStaging[ 0 ] ) == 0 ){
		DBG_Printf( "GV_PAD::Reset\n" ) ;
	} else {
		if( pad->id == 0 ) return 0 ;
		if( PAD_ReadStaging[ 0 ].id == pad->id ) return 0 ;
	}
	return pad_reset_disconnect( pad ) ;
}

int PAD_Reset( GV_PAD *pad, int port )
{
	int	state ;
	int	mode, exMode ;

	state = scePadGetState( port, 0 ) ;
	if( state == 0 ) return pad_reset_disconnect( pad ) ;

	switch( pad->state ){
	case PAD_RESET_CHECK_MODE:
		if( state != 6 && state != 2 ) return 2 ;
		pad->id = 0 ;
		mode = scePadInfoMode( port, 0, InfoModeCurID, 0 ) ;
		if( mode != 0 ){
			exMode = scePadInfoMode( port, 0, InfoModeCurExID, 0 ) ;
			if( exMode > 0 ) mode = exMode ;
			pad->state = ( mode == 4 ) ? PAD_RESET_CHECK_LOCKED : PAD_RESET_SET_ACT_ALIGN ;
		}
		break ;

	case PAD_RESET_CHECK_LOCKED:
		if( scePadInfoMode( port, 0, InfoModeCurMode, -1 ) != 0 ){
			pad->state = PAD_RESET_LOCK_MODE ;
		} else {
			DBG_Printf( " | port %d digital \n", port ) ;
			pad->state = PAD_RESET_DISCONNECTING ;
			break ;
		}

	case PAD_RESET_LOCK_MODE:
		if( scePadSetMainMode( port, 0, 1, 3 ) != 1 ) return 2 ;
		pad->state = PAD_RESET_WAIT_LOCK ;
		break ;

	case PAD_RESET_WAIT_LOCK:
		if( state == 5 ) return 2 ;
		pad->state = PAD_RESET_CHECK_MODE ;
		break ;

	case PAD_RESET_SET_ACT_ALIGN:
		if( scePadSetActAlign( port, 0, PAD_ActAlignParam ) != 0 ){
			pad->state = PAD_RESET_WAIT_ALIGN ;
		}
		break ;

	case PAD_RESET_WAIT_ALIGN:
		if( state == 5 ) return 2 ;
		if( scePadInfoPressMode( port, 0 ) != 1 ){
			DBG_Printf( " | port %d analog \n", port ) ;
			pad->state = PAD_RESET_DISCONNECTING ;
			break ;
		}
		scePadEnterPressMode( port, 0 ) ;
		pad->state = PAD_RESET_WAIT_PRESSMODE ;
		break ;

	case PAD_RESET_WAIT_PRESSMODE:
		if( state == 5 ) return 2 ;
		DBG_Printf( " | port %d dualshock2 \n", port ) ;
		pad->state = PAD_RESET_DISCONNECTING ;
		break ;

	case PAD_RESET_CONNECTED:
		return pad_reset_read( pad, port ) ;

	case PAD_RESET_DISCONNECTING:
		pad->needsReset = 0 ;
		memset( pad->actParam, 0, PARAM_MAX ) ;
		scePadSetActDirect( port, 0, pad->actParam ) ;
		pad->state = PAD_RESET_CONNECTED ;
		return pad_reset_read( pad, port ) ;
	}
	return 2 ;
}

void PAD_Update( void )
{
	GV_PAD	*pad, *direct ;
	int		port ;
	int		result ;

	for( port = 0 ; port < 2 ; port++ ){
		direct = &GV_PadData[ GV_PAD_1_DIRECT + port * 2 ] ;
		pad = &GV_PadData[ GV_PAD_1 + port * 2 ] ;

		result = PAD_Reset( direct, port ) ;
		if( result == 0 ){
			PAD_ReadStaging[ port + 1 ] = PAD_ReadStaging[ 0 ] ;
			PAD_ComputeButtonState( direct ) ;
			if( pad->configFlags & PAD_CFGFLAG_DEMO ){
				PAD_ReadStaging[ 0 ] = PAD_ReadStaging[ 3 ] ;
			}
			PAD_ComputeButtonState( pad ) ;
			PAD_UpdateVibration( pad, port ) ;
		} else if( result == 1 ){
			if( !( pad->configFlags & PAD_CFGFLAG_DEMO ) ){
				PAD_ClearState( pad ) ;
			} else {
				PAD_ReadStaging[ 0 ] = PAD_ReadStaging[ 3 ] ;
				PAD_ComputeButtonState( pad ) ;
			}
		}
		pad->configFlags &= ~PAD_CFGFLAG_DEMO ;
	}
}

void PAD_ClearState( GV_PAD *pad )
{
	pad->rightDx = pad->rightDy = pad->leftDx = pad->leftDy = 0 ;
	pad->rightDx2 = pad->rightDy2 = pad->leftDx2 = pad->leftDy2 = 0 ;
	memset( pad->pressure, 0, sizeof( pad->pressure ) ) ;

	pad->digitalStatus = pad->digitalStatusPrev = pad->digitalStatusAlt = 0 ;
	pad->digitalPress = pad->digitalRelease = 0 ;
	pad->status = pad->statusPrev = pad->statusAlt = 0 ;
	pad->press = pad->release = 0 ;

	pad->state = PAD_RESET_CHECK_MODE ;
	pad->id = 0 ;
	memset( pad->actParam, 0, PARAM_MAX ) ;

	pad->vibMotor = 0 ;
	pad->needsReset = 1 ;
	pad->vibTime = 0 ;
	pad->vibMotorPrev = 0 ;
	pad->vibTimePrev = 0 ;
}

void PAD_SetVibrationMotor( GV_PAD *pad, u_int value )
{
	pad->vibMotor = value ;
}

void PAD_SetVibrationTime( GV_PAD *pad, u_int value )
{
	if( value > 255 ) value = 255 ;
	pad->vibTime = value ;
}

void PAD_RefreshAxisConfig( int port )
{
	GV_PAD	*pad ;
	GV_PAD	*direct ;

	pad = pad_get_port( port ) ;
	if( pad->configFlags & PAD_CFGFLAG_DEMO ) return ;

	direct = ( port == 0 ) ? &GV_PadData[ GV_PAD_1_DIRECT ] : &GV_PadData[ GV_PAD_2_DIRECT ] ;
	if( direct->id == 0 ){
		PAD_ClearState( pad ) ;
		return ;
	}

	PAD_ReadStaging[ 0 ] = PAD_ReadStaging[ port + 1 ] ;
	PAD_ComputeButtonState( pad ) ;
}

void PAD_SetConfigFlag2( int port )
{
	GV_PAD	*pad ;

	pad = pad_get_port( port ) ;
	pad->configFlags |= PAD_CFGFLAG_2 ;
	PAD_RefreshAxisConfig( port ) ;
}

void PAD_SetConfigFlag8( int port )
{
	GV_PAD	*pad ;

	pad = pad_get_port( port ) ;
	pad->configFlags |= PAD_CFGFLAG_8 ;
	PAD_RefreshAxisConfig( port ) ;
}

void PAD_SetConfigFlag4( int port )
{
	GV_PAD	*pad ;

	pad = pad_get_port( port ) ;
	pad->configFlags |= PAD_CFGFLAG_4 ;
	PAD_RefreshAxisConfig( port ) ;
}

void PAD_SetConfigFlag1( int port )
{
	GV_PAD	*pad ;

	pad = pad_get_port( port ) ;
	pad->configFlags |= PAD_CFGFLAG_1 ;
	PAD_RefreshAxisConfig( port ) ;
}

void PAD_ClearConfigFlag2( int port )
{
	GV_PAD	*pad ;

	pad = pad_get_port( port ) ;
	pad->configFlags &= ~PAD_CFGFLAG_2 ;
}

void PAD_ClearConfigFlag8( int port )
{
	GV_PAD	*pad ;

	pad = pad_get_port( port ) ;
	pad->configFlags &= ~PAD_CFGFLAG_8 ;
}

void PAD_ClearConfigFlag4( int port )
{
	GV_PAD	*pad ;

	pad = pad_get_port( port ) ;
	pad->configFlags &= ~PAD_CFGFLAG_4 ;
}

void PAD_ClearConfigFlag1( int port )
{
	GV_PAD	*pad ;

	pad = pad_get_port( port ) ;
	pad->configFlags &= ~PAD_CFGFLAG_1 ;
}

void PAD_SetNeutralMask( int port, u_int mask )
{
	GV_PAD	*pad ;

	pad = pad_get_port( port ) ;
	pad->neutralMask |= mask ;
	PAD_RefreshAxisConfig( port ) ;
}

void PAD_SetOverrideMask( int port, u_int mask )
{
	GV_PAD	*pad ;

	pad = pad_get_port( port ) ;
	pad->overrideMask |= mask ;
	PAD_RefreshAxisConfig( port ) ;
}

void PAD_ClearNeutralMask( int port, u_int mask )
{
	GV_PAD	*pad ;

	pad = pad_get_port( port ) ;
	pad->neutralMask &= ~mask ;
}

void PAD_ClearOverrideMask( int port, u_int mask )
{
	GV_PAD	*pad ;

	pad = pad_get_port( port ) ;
	pad->overrideMask &= ~mask ;
}

void GV_PadSetDemoData( int port, void const *data )
{
	GV_PAD	*pad ;

	pad = pad_get_port( port ) ;
	pad->configFlags |= PAD_CFGFLAG_DEMO ;
	memcpy( &PAD_ReadStaging[ 3 ], data, sizeof( PAD_RAWBUF ) ) ;
}
