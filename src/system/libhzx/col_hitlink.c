#include "mgs_type.h"
#include "libhzx.h"

#include "../libgv/libgv.h"
#include "../../game/camera.h"

struct _COL_HIT_HISTORY {
	u_long64 entries[ 2 ][ COL_HIT_HISTORY_MAX ] ;
	int count[ 2 ] ;
	int write_side ;
} ;

u_long64 COL_ExchangeHitSource( COL_OBJ *actor, u_long64 newHandle )
{
	u_long64	oldHandle ;

	oldHandle = actor->hit_source ;
	actor->hit_source = newHandle ;

	return oldHandle ;
}

int COL_TryLinkHitTargets( COL_OBJ *actorA, COL_OBJ *actorB )
{
	CAM_ATTACH_CLIENT *target ;

	if( ( actorA->frame_flags & COL_FRAME_HIT_LINKED ) == 0 ){
		target = COL_ReleaseHitTarget( actorA ) ;
		if( ( target != NULL ) && ( CAM_AttachBindTarget( target, actorB->hit_source ) != 0 ) ){
			actorA->frame_flags |= COL_FRAME_HIT_LINKED ;
			return 1 ;
		}
	}
	return 0 ;
}

void COL_AllocHitHistory( COL_OBJ *actor )
{
	COL_HIT_HISTORY	*hist ;
	int				i ;

	if( actor->hit_history != NULL ) return ;
	if( actor->kind != 3 && actor->kind != 4 ) return ;

	hist = MEM_Alloc( sizeof *hist, 2, 16 ) ;
	actor->hit_history = hist ;
	if( hist == NULL ) return ;

	for( i = 0 ; i < COL_HIT_HISTORY_MAX ; i++ ){
		hist->entries[ 0 ][ i ] = 0 ;
		hist->entries[ 1 ][ i ] = 0 ;
	}
	hist->count[ 0 ] = 0 ;
	hist->count[ 1 ] = 0 ;
	hist->write_side = 0 ;
}

void COL_AdvanceHitHistory( COL_OBJ *actor )
{
	COL_HIT_HISTORY *hist = actor->hit_history ;
	int side, i ;

	if( hist == NULL ) return ;
	side = 1 - hist->write_side ;
	hist->write_side = side ;
	for( i = 0 ; i < COL_HIT_HISTORY_MAX ; i++ ){
		hist->entries[ side ][ i ] = 0 ;
	}
	hist->count[ side ] = 0 ;
}

int COL_GetCurrentHitCount( COL_OBJ const *actor )
{
	COL_HIT_HISTORY const *hist = actor->hit_history ;

	return hist != NULL ? hist->count[ hist->write_side ] : 0 ;
}

int COL_AddHitHistoryEntry( COL_OBJ *actor, u_long64 handle )
{
	COL_HIT_HISTORY	*hist ;
	int				side ;
	int				count ;

	hist = actor->hit_history ;
	if( hist == NULL ){
		return 0 ;
	}

	side = hist->write_side ;
	if( side < 0 || side > 1 ) return 0 ;
	count = hist->count[ side ] ;
	if( count < 0 || count >= COL_HIT_HISTORY_MAX ){
		return 0 ;
	}

	hist->entries[ side ][ count ] = handle ;
	hist->count[ side ] = count + 1 ;
	return 1 ;
}

COL_OBJ *COL_GetHitHistoryEntry( COL_OBJ *actor, int index )
{
	COL_HIT_HISTORY	*hist ;
	int				side ;

	hist = actor->hit_history ;
	if( hist == NULL || hist->write_side < 0 || hist->write_side > 1 ) return NULL ;
	side = 1 - hist->write_side ;

	if( index < 0 || index >= COL_HIT_HISTORY_MAX || index >= hist->count[ side ] ) return NULL ;

	return COL_ResolveHandle( hist->entries[ side ][ index ] ) ;
}
