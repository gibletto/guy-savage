#include "mgs_type.h"
#include "game.h"
#include "../system/libeft/libeft.h"
#include "../system/libhzx/libhzx.h"

void STG_InitOrReset( int mode )
{
	FX_Update( mode ) ;
	if( mode != 0 ){
		COL_ClearCurrentLevelBase() ;
	}else{
		COL_CheckNodeOverflow() ;
	}
}
