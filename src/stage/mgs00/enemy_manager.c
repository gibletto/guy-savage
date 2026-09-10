#include "pc_runtime.h"
#include "enemy_manager.h"
#include "John.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libeft/libeft.h"

#include <string.h>

#include "pc_io.h"
#include <stdio.h>
#include <stdlib.h>

#define MGS00_ENEMY_RESPONSE_TABLE_COUNT	4
#define MGS00_ENEMY_RESPONSE_COUNT	10
#define MGS00_ENEMY_RESPONSE_INTERVAL	120
#define MGS00_ENEMY_TARGET_RESPONSE_FLAG	0x00000004

typedef struct _MGS00_ENEMY_RESPONSE {
	SVECTOR	position ;
	u_short	value ;
	u_short	reserved0a ;
	int	mode ;
} MGS00_ENEMY_RESPONSE ;

typedef struct _MGS00_ENEMY_RESPONSE_TABLE {
	u_int			count ;
	MGS00_ENEMY_RESPONSE	response[ MGS00_ENEMY_RESPONSE_COUNT ] ;
} MGS00_ENEMY_RESPONSE_TABLE ;

typedef struct _MGS00_ENEMY_ORDER_SETTING {
	int	mode ;
	int	value0 ;
	float	scale ;
	u_int	flags ;
	int	value3 ;
	int	value4 ;
	int	value5 ;
	int	value6 ;
	float	modeValue ;
} MGS00_ENEMY_ORDER_SETTING ;

typedef struct _MGS00_ENEMY_ORDER_SETTINGS {
	int	parameter ;
	MGS00_ENEMY_ORDER_SETTING	entry[ 8 ] ;
} MGS00_ENEMY_ORDER_SETTINGS ;

typedef char mgs00_enemy_manager_size_check[
	sizeof( MGS00_ENEMY_MANAGER ) == 0x50 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_enemy_response_size_check[
	sizeof( MGS00_ENEMY_RESPONSE ) == 0x10 ? 1 : -1 ] ;
typedef char mgs00_enemy_order_setting_size_check[
	sizeof( MGS00_ENEMY_ORDER_SETTING ) == 0x24 ? 1 : -1 ] ;
typedef char mgs00_enemy_order_settings_size_check[
	sizeof( MGS00_ENEMY_ORDER_SETTINGS ) == 0x124 ? 1 : -1 ] ;
MGS00_ENEMY_MANAGER *MGS00_EnemyManager ;

static MGS00_ENEMY_RESPONSE_TABLE const EnemyResponseTables[
	MGS00_ENEMY_RESPONSE_TABLE_COUNT ] = {
	{ MGS00_ENEMY_RESPONSE_COUNT, {
		{ { 2145, 430, 3730, 0 }, 0, 0, 1 },
		{ { 2217, 410, 3458, 0 }, 0, 0, 1 },
		{ { 1980, 420, 3832, 0 }, 0, 0, 1 },
		{ { 1830, 350, 3405, 0 }, 0, 0, 1 },
		{ { 1670, 365, 3716, 0 }, 0, 0, 1 },
		{ { 1900, 320, 3235, 0 }, 0, 0, 1 },
		{ { 2145, 430, 3730, 0 }, 0, 0, 1 },
		{ { 2217, 410, 3458, 0 }, 0, 0, 1 },
		{ { 1980, 420, 3832, 0 }, 0, 0, 1 },
		{ { 1830, 350, 3405, 0 }, 0, 0, 1 }
	} },
	{ MGS00_ENEMY_RESPONSE_COUNT, {
		{ { -1254, 100, 1751, 0 }, 0, 0, 1 },
		{ { -1220, 100, 1533, 0 }, 0, 0, 1 },
		{ { -1219, 100, 1332, 0 }, 0, 0, 1 },
		{ { -1334, 100, 1131, 0 }, 0, 0, 1 },
		{ { -1951, 100, 1300, 0 }, 0, 0, 1 },
		{ { -1920, 100, 1670, 0 }, 0, 0, 1 },
		{ { -1254, 100, 1751, 0 }, 0, 0, 1 },
		{ { -1220, 100, 1533, 0 }, 0, 0, 1 },
		{ { -1219, 100, 1332, 0 }, 0, 0, 1 },
		{ { -1334, 100, 1131, 0 }, 0, 0, 1 }
	} },
	{ MGS00_ENEMY_RESPONSE_COUNT, {
		{ { 0, 100, 3600, 0 }, 0, 0, 1 },
		{ { -320, 100, 3600, 0 }, 0, 0, 1 },
		{ { 280, 100, 3600, 0 }, 0, 0, 1 },
		{ { 0, 100, 3100, 0 }, 0, 0, 1 },
		{ { -320, 100, 3100, 0 }, 0, 0, 1 },
		{ { 280, 100, 3100, 0 }, 0, 0, 1 },
		{ { 0, 100, 3600, 0 }, 0, 0, 1 },
		{ { -320, 100, 3600, 0 }, 0, 0, 1 },
		{ { 280, 100, 3600, 0 }, 0, 0, 1 },
		{ { 0, 100, 3100, 0 }, 0, 0, 1 }
	} },
	{ MGS00_ENEMY_RESPONSE_COUNT, {
		{ { -31, 100, -1825, 0 }, 0, 0, 1 },
		{ { -31, 100, -1315, 0 }, 0, 0, 1 },
		{ { -31, 100, -880, 0 }, 0, 0, 1 },
		{ { -192, 100, -1260, 0 }, 0, 0, 1 },
		{ { 192, 100, -1260, 0 }, 0, 0, 1 },
		{ { -31, 100, -300, 0 }, 0, 0, 1 },
		{ { -31, 100, -1825, 0 }, 0, 0, 1 },
		{ { -31, 100, -1315, 0 }, 0, 0, 1 },
		{ { -31, 100, -880, 0 }, 0, 0, 1 },
		{ { -192, 100, -1260, 0 }, 0, 0, 1 }
	} }
} ;

static void EnemyManagerAct( void *actorContext ) ;
static void EnemyManagerDestroy( void *actorContext,
	u_long flags ) ;
static int EnemyManagerDispatch( MGS00_ENEMY_MANAGER *work ) ;

#if defined( _MSC_VER )
#pragma warning( push )
#pragma warning( disable : 4152 )
#endif
static ACT_VTABLE const EnemyManagerVtable = {
	.destroy = EnemyManagerDestroy,
	.update = EnemyManagerAct
} ;
#if defined( _MSC_VER )
#pragma warning( pop )
#endif

static MGS00_ENEMY_RESPONSE_TABLE const *enemy_response_table( u_int index )
{
	return &EnemyResponseTables[ index ] ;
}

static MGS00_JOHN_DAMAGE *enemy_target_desc( FX_OBJTAG *tag )
{
	if( tag == NULL || tag->desc == 0 ) return NULL ;
	return tag->desc ;
}

static void EnemyManagerConstruct( MGS00_ENEMY_MANAGER *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &EnemyManagerVtable ;
	DBG_Printf( "@@@@@@@@@@@@@@ ENE_MAN Construct @@@@@@@@@@@@@@@@\n" ) ;
	MGS00_EnemyManager = work ;
	work->callback = NULL ;
	work->frameCount = 0 ;
	work->tickCount = 0 ;
	work->responseIndex = 0 ;
	work->responseTable = 0 ;
	work->playerAction = 0 ;
	work->changedAction = 0 ;
	work->previousAction = 0 ;
}

static void EnemyManagerDestroy( void *actorContext,
	u_long flags )
{
	MGS00_ENEMY_MANAGER *work = actorContext ;

	work->actor.vtable = &EnemyManagerVtable ;
	DBG_Printf( "@@@@@@@@@@@@@@ ENE_MAN Destruct @@@@@@@@@@@@@@@@\n" ) ;
	MGS00_EnemyManager = NULL ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & 1 ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( work ) ;
	}
}

static int EnemyManagerInit( MGS00_ENEMY_MANAGER *work, int flags )
{
	( void )flags ;
	work->frameCount = 0 ;
	work->tickCount = 0 ;
	work->responseState = 0 ;
	work->responseIndex = 0 ;
	work->responseTable = 0 ;
	work->playerAction = 0 ;
	work->changedAction = 0 ;
	work->previousAction = 0 ;
	work->callback = NULL ;
	work->vectorTimer = 0 ;
	work->actor.reserved08 = hash_call_arg ;
	work->vector.vx = 0.0F ;
	work->vector.vy = 0.0F ;
	work->vector.vz = 0.0F ;
	work->vector.vw = 1.0F ;
	return 1 ;
}

u_long MGS00_NewEnemyManager( void )
{
	MGS00_ENEMY_MANAGER *work ;
	u_long handle ;
	int flags ;

	flags = 0 ;
	if( GCL_GetOption( 'f' ) != NULL ){
		flags = GCL_GetNextInt() ;
	}

	work = ( MGS00_ENEMY_MANAGER * )MEM_Alloc(
		sizeof( MGS00_ENEMY_MANAGER ), 2, 0x10 ) ;
	if( work != NULL ) EnemyManagerConstruct( work ) ;

	handle = 0 ;
	if( work != NULL ){
		handle = ACT_CreateNode( work, 4, 0x98, 0 ) ;
		if( handle == 0 ){
			ACT_DestroyNode( &work->actor ) ;
		}else if( EnemyManagerInit( work, flags ) < 0 ){
			handle = 0 ;
			ACT_DestroyNode( &work->actor ) ;
		}
	}
	return handle ;
}

int MGS00_SetJohnOrders( void )
{
	FX_OBJTAG *tag ;
	MGS00_ENEMY_ORDERS orders = { 0 } ;
	int declaredCount ;
	int actualCount ;
	int actorId ;

	actorId = GCL_GetOptionValue( 'n', 0 ) ;
	DBG_Printf( "SearchName id:0x%08x (%d)\n", actorId, actorId ) ;
	tag = FX_FindInLevel1( actorId ) ;
	if( tag == NULL ) return -1 ;

	if( GCL_GetOption( 'o' ) != NULL ){
		do {
			if( orders.wordCount == MGS00_ENEMY_ORDER_WORDS ) return -1 ;
			if( GCL_NextStr() == NULL ) return -1 ;
			declaredCount = GCL_GetNextInt() ;
			if( declaredCount < 0 ||
				( u_int )declaredCount >= MGS00_ENEMY_ORDER_WORDS - orders.wordCount ) return -1 ;
			orders.words[ orders.wordCount++ ] = declaredCount ;
			actualCount = 0 ;
			while( GCL_NextStr() != NULL ){
				if( orders.wordCount == MGS00_ENEMY_ORDER_WORDS ) return -1 ;
				orders.words[ orders.wordCount++ ] = GCL_GetNextInt() ;
				actualCount++ ;
			}
			if( actualCount != declaredCount ) return -1 ;
			orders.groupCount++ ;
			if( GCL_GetNextOption() != 'o' ){
				DBG_Printf( "order end\n" ) ;
				break ;
			}
		} while( 1 ) ;
	}
	FX_ObjTagDispatch( tag->tag, 15, NULL, &orders, NULL, NULL ) ;
	return 0 ;
}

int MGS00_SetJohnOrderSettings( void )
{
	MGS00_ENEMY_ORDER_SETTINGS settings ;
	MGS00_ENEMY_ORDER_SETTING *entry ;
	FX_OBJTAG *tag ;
	int flag0 ;
	int flag1 ;
	int count ;
	int i ;

	tag = FX_FindAcrossLevels( GCL_GetOptionValue( 'n', 0 ) ) ;
	if( tag == NULL ) return -1 ;

	settings.parameter = 0 ;
	for( i = 0 ; i < 8 ; i++ ){
		entry = &settings.entry[ i ] ;
		entry->mode = 0 ;
		entry->value0 = 0 ;
		entry->scale = 1.0F ;
		entry->flags = 1 ;
		entry->value3 = 30 ;
		entry->value4 = 0 ;
		entry->value5 = 0 ;
		entry->value6 = -1 ;
		entry->modeValue = 0.0F ;
	}
	settings.parameter = GCL_GetOptionValue( 'p', 0 ) ;

	count = 0 ;
	if( GCL_GetOption( 'o' ) != NULL ){
		DBG_Printf( "order start\n" ) ;
		for( i = 0 ; i < 8 ; i++ ){
			DBG_Printf( "%d\n", i ) ;
			entry = &settings.entry[ i ] ;
			entry->value0 = GCL_GetNextInt() ;
			entry->scale = ( float )GCL_GetNextInt() / 100.0F ;
			flag0 = GCL_GetNextInt() ;
			flag1 = GCL_GetNextInt() ;
			entry->flags = ( flag0 != 0 ? 2U : 0U ) |
				( flag1 != 0 ? 1U : 0U ) ;
			entry->value3 = GCL_GetNextInt() ;
			entry->value4 = GCL_GetNextInt() ;
			entry->value5 = GCL_GetNextInt() ;
			entry->value6 = GCL_GetNextInt() ;
			entry->mode = GCL_GetNextInt() ;
			switch( entry->mode ){
			case 1:
			case 2:
			case 4:
				entry->modeValue = ( float )GCL_GetNextInt() ;
				break ;
			case 3:
				entry->modeValue = ( float )GCL_GetNextInt() / 100.0F ;
				break ;
			default:
				entry->modeValue = 0.0F ;
				break ;
			}
			count++ ;
			if( GCL_GetNextOption() != 'o' ){
				DBG_Printf( "order end\n" ) ;
				break ;
			}
		}
	}

	FX_ObjTagDispatch( tag->tag, 17, NULL,
		&settings, &count, NULL ) ;
	return 0 ;
}

static int EnemyManagerDispatch( MGS00_ENEMY_MANAGER *work )
{
	MGS00_PLAYER *player ;
	MGS00_ENEMY_RESPONSE_TABLE const *table ;
	MGS00_ENEMY_RESPONSE const *response ;
	MGS00_JOHN_DAMAGE *desc ;
	MGS00_ENEMY_ACTIVATION activation ;
	FX_OBJTAG *tag ;

	if( work->responseState == 0 ){
		work->responseState = 1 ;
	}else if( work->responseState != 1 ){
		return 0 ;
	}

	player = MGS00_PlayerWork ;
	if( work->frameCount % MGS00_ENEMY_RESPONSE_INTERVAL != 0 ||
		player->combat.form == 1 ) return 0 ;

	if( GS_Environment( "GS_TRACE_ENEMY_RESPAWN" ) != NULL ){
		fprintf( stderr,
			"[enemy-respawn] frame=%u phase=dispatch manager-frame=%u "
			"state=%d table=%u index=%u\n",
			ACT_FrameCount, work->frameCount, work->responseState,
			work->responseTable, work->responseIndex ) ;
	}

	FX_SelectLevel1() ;
	for( ;; ){
		tag = FX_GetLevel1Next() ;
		if( tag == NULL ) return 0 ;
		if( tag->desc == 0 ) continue ;
		desc = tag->desc ;
		if( ( desc->base.state.flags &
			MGS00_ENEMY_TARGET_RESPONSE_FLAG ) == 0 ){
			continue ;
		}

		table = enemy_response_table( work->responseTable ) ;
		response = &table->response[ work->responseIndex ] ;
		activation.position = response->position ;
		activation.position.pad = 0 ;
		activation.placement.pitch = 0 ;
		activation.placement.yaw = ( short )response->value ;
		activation.placement.roll = 0 ;
		activation.placement.reserved06 = 0 ;
		activation.placement.mode = ( u_int )response->mode ;
		{
			int dispatchResult ;

			dispatchResult = ( int )FX_ObjTagDispatch( tag->tag, 20, NULL,
				&activation, NULL, NULL ) ;
			if( GS_Environment( "GS_TRACE_ENEMY_RESPAWN" ) != NULL ){
				fprintf( stderr,
					"[enemy-respawn] frame=%u phase=candidate tag=%08llx "
					"desc=%p flags=%08x result=%d position=(%d,%d,%d)\n",
					ACT_FrameCount, ( unsigned long long )tag->tag,
					( void * )desc, desc->base.state.flags, dispatchResult,
					activation.position.vx, activation.position.vy, activation.position.vz ) ;
			}
			if( dispatchResult == 1 ) break ;
		}
	}

	work->responseIndex++ ;
	DBG_Printf( "EM_AppBlkIndex : %d\n" ) ;
	table = enemy_response_table( work->responseTable ) ;
	if( work->responseIndex >= table->count ){
		work->responseIndex = 0 ;
		work->responseTable++ ;
		DBG_Printf( "EM_AppNowBlock : %d\n" ) ;
		if( work->responseTable >=
			MGS00_ENEMY_RESPONSE_TABLE_COUNT ){
			work->responseTable = 0 ;
		}
	}
	return 0 ;
}

int MGS00_EnableEnemyManager( void )
{
	MGS00_EnemyManager->callback = EnemyManagerDispatch ;
	return 1 ;
}

static void EnemyManagerUpdatePlayerAction( MGS00_ENEMY_MANAGER *work )
{
	int action ;
	int previous ;

	previous = work->previousAction ;
	action = MGS00_PlayerWork->character.currentAction ;
	work->previousAction = action ;
	work->changedAction = action != previous ? action : 0 ;
	work->playerAction = action ;
}

static void EnemyManagerUpdateState( MGS00_ENEMY_MANAGER *work )
{
	( void )work ;
}

static void EnemyManagerProcessMessages( MGS00_ENEMY_MANAGER *work )
{
	ACT_MSG *messages ;
	ACT_MSG *message ;
	FX_OBJTAG *tag ;
	MGS00_JOHN_DAMAGE *desc ;
	MGS00_ENEMY_MOVEMENT payload = { 0 } ;
	FVECTOR position ;
	u_int mask ;
	int index ;
	long count ;

	count = ACT_MsgGet( work->actor.reserved08, &messages ) ;
	if( count == 0 ) return ;
	message = messages + count ;
	while( count-- > 0 ){
		message-- ;
		if( message->message_len <= 0 || message->message == NULL ) continue ;
		switch( message->message[ 0 ] ){
		case 0:
			if( message->message_len < 3 ) break ;
			tag = FX_FindInLevel1( message->message[ 1 ] ) ;
			desc = enemy_target_desc( tag ) ;
			if( desc != NULL ){
				mask = ( u_int )message->message[ 2 ] ;
				desc->flags |= mask ;
				desc->state |= mask ;
			}
			break ;
		case 1:
			if( message->message_len < 3 ) break ;
			tag = FX_FindInLevel1( message->message[ 1 ] ) ;
			desc = enemy_target_desc( tag ) ;
			if( desc != NULL ){
				mask = ( u_int )message->message[ 2 ] ;
				desc->flags &= ~mask ;
				desc->state &= ~mask ;
			}
			break ;
		case 2:
			if( message->message_len < 3 ) break ;
			tag = FX_FindInLevel2( message->message[ 1 ] ) ;
			desc = enemy_target_desc( tag ) ;
			if( desc != NULL ){
				mask = ( u_int )message->message[ 2 ] ;
				desc->flags |= mask ;
				desc->state |= mask ;
			}
			break ;
		case 3:
			if( message->message_len < 3 ) break ;
			tag = FX_FindInLevel2( message->message[ 1 ] ) ;
			desc = enemy_target_desc( tag ) ;
			if( desc != NULL ){
				mask = ( u_int )message->message[ 2 ] ;
				desc->flags &= ~mask ;
				desc->state &= ~mask ;
			}
			break ;
		case 4:
			if( message->message_len < 5 ) break ;
			tag = NULL ;
			payload.stopDistance = 300.0F ;
			payload.distanceLimit0 = -1.0F ;
			payload.distanceLimit1 = -1.0F ;
			for( index = 1 ; index < message->message_len ; index++ ){
				switch( index ){
				case 1:
					tag = FX_FindAcrossLevels(
						message->message[ index ] ) ;
					break ;
				case 2:
					payload.target.vx =
						( float )message->message[ index ] ;
					break ;
				case 3:
					payload.target.vy =
						( float )message->message[ index ] ;
					break ;
				case 4:
					payload.target.vz =
						( float )message->message[ index ] ;
					break ;
				case 5:
					payload.stopDistance =
						( float )message->message[ index ] ;
					break ;
				case 6:
					payload.distanceLimit0 =
						( float )message->message[ index ] ;
					break ;
				case 7:
					payload.distanceLimit1 =
						( float )message->message[ index ] ;
					break ;
				default:
					break ;
				}
			}
			payload.target.vw = 1.0F ;
			payload.mode = 0 ;
			payload.procedure = 0 ;
			payload.speed = 0.8F ;
			payload.reserved0c = 1.0F ;
			if( tag != NULL ){
				FX_ObjTagDispatch( tag->tag, 9, NULL,
					&payload, NULL, NULL ) ;
			}
			break ;
		case 5:
			if( message->message_len < 3 ) break ;
			tag = FX_FindAcrossLevels( message->message[ 1 ] ) ;
			if( tag != NULL ){
				FX_ObjTagDispatch( tag->tag, 11, NULL,
					&message->message[ 2 ], NULL, NULL ) ;
			}
			break ;
		case 6:
			if( message->message_len < 4 ) break ;
			tag = FX_FindInLevel1( message->message[ 1 ] ) ;
			if( tag != NULL ){
				FX_ObjTagDispatch( tag->tag, 12, NULL,
					&message->message[ 2 ],
					&message->message[ 3 ], NULL ) ;
			}
			break ;
		case 7:
			if( message->message_len < 2 ) break ;
			tag = FX_FindInLevel2( message->message[ 1 ] ) ;
			if( tag != NULL ){
				FX_ObjTagDispatch( tag->tag, 13, NULL, NULL, NULL, NULL ) ;
			}
			break ;
		case 8:
			if( message->message_len < 2 ) break ;
			tag = FX_FindAcrossLevels( message->message[ 1 ] ) ;
			if( tag != NULL ){
				FX_ObjTagDispatch( tag->tag, 14, NULL, NULL, NULL, NULL ) ;
			}
			break ;
		case 10:
			if( message->message_len < 5 ) break ;
			tag = FX_FindAcrossLevels( message->message[ 1 ] ) ;
			position.vx = ( float )message->message[ 2 ] ;
			position.vy = ( float )message->message[ 3 ] ;
			position.vz = ( float )message->message[ 4 ] ;
			position.vw = 1.0F ;
			if( tag != NULL ){
				FX_ObjTagDispatch( tag->tag, 10, NULL,
					&position, NULL, NULL ) ;
			}
			break ;
		case 11:
			if( message->message_len < 2 ) break ;
			tag = FX_FindAcrossLevels( message->message[ 1 ] ) ;
			if( tag != NULL ){
				FX_ObjTagDispatch( tag->tag, 10, NULL, NULL, NULL, NULL ) ;
			}
			break ;
		default:
			break ;
		}
	}
}

static void EnemyManagerAct( void *actorContext )
{
	MGS00_ENEMY_MANAGER *work = actorContext ;

	work->tickCount += 5 ;
	work->frameCount++ ;
	EnemyManagerProcessMessages( work ) ;
	EnemyManagerUpdatePlayerAction( work ) ;
	EnemyManagerUpdateState( work ) ;
	if( work->callback != NULL ) work->callback( work ) ;
}

int MGS00_EnemyManagerGetChangedAction( void )
{
	return MGS00_EnemyManager->changedAction ;
}
