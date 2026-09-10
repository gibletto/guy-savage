/* Swapping the player's model when the form changes: resync the hem cloth to
   the new skeleton and reset the chain that hangs off it. */
#include "player_model_swap.h"

#include "../../system/libgv/libgv.h"
#include "../../system/libsnd/libsnd.h"
#include <string.h>
#include "player.h"

static int player_hem_can_sync( MGS00_WAVING_CLOTH_WORK const *work,
	AN_MODEL const *model )
{
	MGS00_CLOTH_ATTACHMENT const *preset ;
	int i, from, to ;

	if( model == NULL || work->model == NULL || model->worldMats == NULL ||
	    work->targetJoint[ 0 ] < 0 ||
	    work->targetJoint[ 0 ] >= model->matrixCount ||
	    work->mappingCount < 0 ) return 0 ;
	if( work->mappingCount == 0 ) return 1 ;
	if( work->mapping == NULL || work->model->skeleton == NULL ||
	    model->skeleton == NULL ) return 0 ;

	for( i = 0 ; i < MGS00_CLOTH_ATTACHMENT_COUNT ; i++ ){
		preset = MGS00_ClothAttachment( i ) ;
		if( work->mapping == preset->mapping &&
		    work->mappingCount == preset->mappingCount ) break ;
	}
	if( i == MGS00_CLOTH_ATTACHMENT_COUNT ) return 0 ;
	for( i = 0 ; i < work->mappingCount ; i++ ){
		from = work->mapping[ i ].sourceJoint ;
		to = work->mapping[ i ].targetJoint ;
		if( from >= ( int )( sizeof( work->attachment ) /
		    sizeof( work->attachment[ 0 ] ) ) ||
		    from >= work->model->matrixCount || to >= model->matrixCount ) return 0 ;
	}
	return 1 ;
}

void MGS00_PlayerHemSyncModel( u_long handle, AN_MODEL *model )

{
	MGS00_WAVING_CLOTH	*cloth ;
	MGS00_WAVING_CLOTH_WORK	*work ;
	AN_SKELETON const	*sourceJoint, *modelJoint ;
	FMATRIX			*matrix ;
	int			index, from, to ;

	cloth = ( MGS00_WAVING_CLOTH * )ACT_ResolveHandle( handle ) ;
	if( cloth == NULL || cloth->actor.vtable != &MGS00_WavingClothMethodTable ) return ;
	work = &cloth->work ;
	if( !player_hem_can_sync( work, model ) ) return ;
	work->target = model ;
	work->model->light = model->light ;
	work->attachment[ 0 ] = &model->worldMats[ work->targetJoint[ 0 ] ] ;
	for( index = 0 ; index < work->mappingCount ; index++ ){
		from = work->mapping[ index ].sourceJoint ;
		to = work->mapping[ index ].targetJoint ;
		work->targetJoint[ from ] = to ;
		work->attachment[ from ] = &work->mappedWorld[ from ] ;
		matrix = &work->mappedLocal[ from ] ;
		memset( matrix, 0, sizeof( *matrix ) ) ;
		matrix->m[ 0 ][ 0 ] = 1.0F ;
		matrix->m[ 1 ][ 1 ] = 1.0F ;
		matrix->m[ 2 ][ 2 ] = 1.0F ;
		matrix->m[ 3 ][ 3 ] = 1.0F ;

		sourceJoint = &work->model->skeleton[ from ] ;
		modelJoint = &model->skeleton[ to ] ;
		matrix->m[ 3 ][ 0 ] =
			sourceJoint->boundOffset.vx - modelJoint->boundOffset.vx ;
		matrix->m[ 3 ][ 1 ] =
			sourceJoint->boundOffset.vy - modelJoint->boundOffset.vy ;
		matrix->m[ 3 ][ 2 ] =
			sourceJoint->boundOffset.vz - modelJoint->boundOffset.vz ;
		matrix->m[ 3 ][ 3 ] = 1.0F ;
	}
}

void MGS00_PlayerSwapActionModel( MGS00_PLAYER *player )

{
	MGS00_CHARACTER	*character ;
	AN_MODEL		*model ;

	character = &player->character ;
	if( character->model == player->bodyModel ){
		player->bodyModel->createFlags |= DG_EVMOBJ_INVISIBLE ;
		player->wolfModel->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
		ACT_SignalActor( player->oozeBlood[ 1 ], 0, ACT_SignalNumber( 0 ) ) ;
		character->model = player->wolfModel ;
		player->bladeModel[ 0 ]->createFlags |= DG_EVMOBJ_INVISIBLE ;
		player->bladeModel[ 1 ]->createFlags |= DG_EVMOBJ_INVISIBLE ;
	}else{
		player->wolfModel->createFlags |= DG_EVMOBJ_INVISIBLE ;
		player->bodyModel->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
		ACT_SignalActor( player->oozeBlood[ 0 ], 0, ACT_SignalNumber( 0 ) ) ;
		character->model = player->bodyModel ;
		player->bladeModel[ 0 ]->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
		player->bladeModel[ 1 ]->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
	}
	ACT_SignalActor( player->hem, 0x4008, ACT_SignalData( character->model ) ) ;
	MGS00_PlayerHemSyncModel( player->hem, character->model ) ;
	model = character->model ;
	if( model != NULL ){
		character->origin = character->knockbackDirection ;
		model->local = character->modelMatrix ;
	}
	MGS00_MotionSync( character->motion, model ) ;
	MGS00_PlayerLocalMatrix = &model->local ;
	MGS00_PlayerWorldMatrices = model->worldMats ;
	MGS00_PlayerBody = model ;
	MGS00_PlayerShadowSetModel( player->shadow, model ) ;
}

void MGS00_PlayerResetChainState( MGS00_PLAYER *player )

{
	MGS00_PLAYER_CHAIN	*chain ;

	if( player->chainAttached == 0 ) return ;
	chain = player->character.playerChain ;
	player->targetCollision = NULL ;
	player->candidateCollision = NULL ;
	player->chainTargetHandle = 0 ;
	player->chainTargetDistance = 0 ;
	player->chainAttached = 0 ;
	chain->statePending = 1 ;
	chain->nextState = 0 ;
	SD_Play( 0x1086 ) ;
}
