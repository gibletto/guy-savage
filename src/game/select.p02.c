#include <string.h>

#include "mgs_type.h"
#include "game.h"
#include "../system/libgcl/libgcl.h"

static char GM_SonyCodeRaw[ 16 ] = "SLPS-99999" ;
static char GM_SonyCodeFormatted[ 16 ] = "SLPS_999.99" ;

#define DBG_ATROCIOUS_RULE	"----------------------------------------------\n"

#if defined( _MSC_VER )
static __forceinline float dbg_safe_div( float numerator, float denominator )
#else
static inline __attribute__(( always_inline )) float dbg_safe_div( float numerator, float denominator )
#endif
{
	return numerator / denominator ;
}

int DBG_ParseFadePercent( void )
{
	int	percent ;

	percent = GCL_GetNextInt() ;
	MEM_SetDebugTag( 1.0f - dbg_safe_div( ( float )percent, 100.0f ) ) ;
	return 0 ;
}

int GM_SetSonyCode( void )
{
	char	code[ 16 ] = "" ;

	strcpy( code, GCL_GetNextString() ) ;
	strcpy( GM_SonyCodeRaw, code ) ;

	code[ 10 ] = code[ 9 ] ;
	code[ 4 ] = '_' ;
	code[ 9 ] = code[ 8 ] ;
	code[ 8 ] = '.' ;
	code[ 11 ] = '\0' ;
	strcpy( GM_SonyCodeFormatted, code ) ;

	DBG_Printf( "-------- sony code set ---------- \n" ) ;
	DBG_Printf( "%s : %s\n", GM_SonyCodeRaw, GM_SonyCodeFormatted ) ;
	DBG_Printf( "----------------------------------\n" ) ;
	return 0 ;
}

int GM_ResetPlantClearCount( void )
{
	GM_GAME_INFO	*gameInfo ;

	gameInfo = ( GM_GAME_INFO * )linkvarbuf ;
	gameInfo->plantClearCount = 0 ;
	return 0 ;
}

int GM_SetGnoStatus( void )
{
	GM_GameStatus |= GM_STATUS_GNO ;
	return 0 ;
}

void STG_EnqueueLoadRequest( void )
{
	strcpy( STG_LoadStateQueue->name[ STG_LoadStateDepth ],
		GCL_GetNextString() ) ;
	STG_LoadStateDepth++ ;
}

u_int GM_GetAtrociousFlag( void )
{
	return GM_AtrociousBloodFlags ;
}

int GM_CheckAtrociousFlag( u_int mask )
{
	return ( GM_AtrociousBloodFlags & mask ) != 0 ;
}

int GM_GetBloodLevel( void )
{
	return GM_AtrociousBloodFlags & 0xf ;
}

int DBG_ParseAtrociousFlag( void )
{
	GM_AtrociousBloodFlags = GCL_GetOptionValue( 'f', -1 ) ;
	DBG_Printf( DBG_ATROCIOUS_RULE ) ;
	DBG_Printf( "Atrocious Flag : 0x%08x\n", GM_AtrociousBloodFlags ) ;
	DBG_Printf( DBG_ATROCIOUS_RULE ) ;
	return 0 ;
}

int DBG_ParseBloodLevel( void )
{
	int	level ;

	level = GCL_GetNextInt() ;
	GM_AtrociousBloodFlags =
		( GM_AtrociousBloodFlags & ~0xfu ) | ( level & 0xf ) ;
	DBG_Printf( DBG_ATROCIOUS_RULE ) ;
	DBG_Printf( "Blood level: %d\n", GM_AtrociousBloodFlags & 0xf ) ;
	DBG_Printf( DBG_ATROCIOUS_RULE ) ;
	return 0 ;
}
