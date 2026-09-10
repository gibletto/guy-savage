#include "frame_feedback_attach.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libfs/libfs.h"

#include <string.h>
#include <limits.h>

#define MGS00_ATTACH_LINK_LIMIT		32
#define MGS00_ATTACH_CREATE_FLAGS	0x00000c00U
#define MGS00_ATTACH_CREATE_Z_FLAGS	0x01000c00U
#define MGS00_ATTACH_FORMAT_LORES	0x10000000U
#define MGS00_ATTACH_NO_SCREEN		0x00000001U
#define MGS00_ATTACH_IDENTITY_MAP	0x00000010U
#define MGS00_ATTACH_DIRECT_UNITS	0x00000020U
#define MGS00_ATTACH_ALIGN( size )	( ( ( size ) + 15U ) & ~( size_t )15U )

static u_char MGS00_AttachLinkMap[ MGS00_ATTACH_LINK_LIMIT ] ;
static u_char MGS00_AttachLinkCount ;

typedef char mgs00_attach_wrapper_size_check[
	sizeof( MGS00_ATTACHED_MODEL ) == 0x8 + 2 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_attach_unit_source_size_check[
	sizeof( AN_MDC_UNIT_SRC ) == 0x38 + 2 * sizeof( void * ) ? 1 : -1 ] ;

static int attach_joint_selected( int jointId, int jointCount,
	int const *jointIds, u_int omitMask )
{
	int i ;

	for( i = 0 ; i < jointCount ; i++ ){
		if( ( ( omitMask >> i ) & 1U ) == 0 && jointIds[ i ] == jointId ){
			return 1 ;
		}
	}
	return 0 ;
}

static void attach_identity_matrix( FMATRIX *matrix )
{
	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ;
	matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ;
	matrix->m[ 3 ][ 3 ] = 1.0F ;
}

MGS00_ATTACHED_MODEL *MGS00_AttachModelCreate( u_int modelId,
	int jointCount, int const *jointIds, u_int omitMask,
	int flags )
{
	MGS00_ATTACHED_MODEL	*attach ;
	AN_MDC_DEF	*source ;
	AN_MDC_UNIT_SRC *sourceUnit ;
	AN_MODEL		*model ;
	AN_MODEL_PART		*part ;
	AN_MODEL_UNIT		*unit ;
	AN_SKELETON		*skeleton ;
	FMATRIX			*world ;
	FMATRIX			*screen ;
	int			partMap[ MGS00_ATTACH_LINK_LIMIT ] ;
	u_char			linkList[ MGS00_ATTACH_LINK_LIMIT ] ;
	u_char			linkRemap[ MGS00_ATTACH_LINK_LIMIT ] ;
	u_char			*palette ;
	u_char			value ;
	int			partCount ;
	int			unitCount ;
	int			linkCount ;
	int			directUnits ;
	size_t			allocationSize ;
	size_t			modelOffset, partOffset, unitOffset, matrixOffset ;
	u_char			*base ;
	int			i, j, k, selectedPart ;
	u_int			createFlags ;

	if( jointCount <= 0 || jointCount > MGS00_ATTACH_LINK_LIMIT ||
		jointIds == NULL ) return NULL ;
	source = AN_GetMdcDefinition(
		FS_RESID_KEY( FS_RESID_MODEL_A, modelId ) );
	if( source == NULL || source->matrixCount <= 0 ||
		source->matrixCount > MGS00_ATTACH_LINK_LIMIT ||
		source->n_parts <= 0 || source->n_units <= 0 ||
		source->partSrc == NULL || source->unitSrc == NULL ||
		source->skeleton == NULL ) return NULL ;
	if( source->magic != AN_MAGIC_MDC && source->magic != AN_MAGIC_MDCL &&
		source->magic != AN_MAGIC_MDCZ && source->magic != AN_MAGIC_MDCZU ) return NULL ;
	for( i = 0 ; i < source->matrixCount ; i++ ){
		if( source->skeleton[ i ].parentIndex >= source->matrixCount ) return NULL ;
	}
	memset( linkList, 0xff, sizeof( linkList ) ) ;
	memset( linkRemap, 0xff, sizeof( linkRemap ) ) ;

	partCount = 0 ;
	for( i = 0 ; i < jointCount ; i++ ){
		partMap[ i ] = -1 ;
		if( ( ( omitMask >> i ) & 1U ) != 0 ) continue ;
		for( j = 0 ; j < i ; j++ ){
			if( partMap[ j ] >= 0 && jointIds[ j ] == jointIds[ i ] ) return NULL ;
		}
		for( j = 0 ; j < source->n_parts ; j++ ){
			if( source->partSrc[ j ].jointId == jointIds[ i ] ){
				partMap[ i ] = j ;
				break ;
			}
		}
		if( partMap[ i ] < 0 ) return NULL ;
		partCount++ ;
	}

	unitCount = 0 ;
	linkCount = 0 ;
	directUnits = 0 ;
	for( i = 0 ; i < source->n_units ; i++ ){
		sourceUnit = &source->unitSrc[ i ] ;
		if( !attach_joint_selected( sourceUnit->jointId, jointCount,
			jointIds, omitMask ) ) continue ;
		if( sourceUnit->n_packs <= 0 || sourceUnit->packs == NULL ) return NULL ;

		unitCount++ ;
		if( ( sourceUnit->mdlFlags & 0xf ) == 1 ){
			directUnits = 1 ;
			continue ;
		}

		palette = sourceUnit->paletteIndex ;
		if( sourceUnit->paletteCount < 0 ||
			sourceUnit->paletteCount > sizeof( sourceUnit->paletteIndex ) ) return NULL ;

		for( j = 0 ; j < sourceUnit->paletteCount ; j++ ){
			value = palette[ j ] ;
			if( value >= source->matrixCount ) return NULL ;
			for( k = 0 ; k < linkCount ; k++ ){
				if( linkList[ k ] == value ) break ;
			}
			if( k == linkCount ){
				linkList[ linkCount ] = value ;
				linkRemap[ value ] = ( u_char )linkCount ;
				linkCount++ ;
			}
		}
	}
	if( directUnits ) linkCount = source->matrixCount ;
	if( partCount == 0 || unitCount == 0 || linkCount == 0 ) return NULL ;

	if( linkCount == source->matrixCount ){
		for( i = 0 ; i < linkCount ; i++ ){
			linkList[ i ] = ( u_char )i ;
			linkRemap[ i ] = ( u_char )i ;
		}
	}else{
		for( i = 0 ; i < linkCount ; i++ ){
			k = i ;
			value = linkList[ i ] ;
			for( j = i + 1 ; j < linkCount ; j++ ){
				if( linkList[ j ] < value ){
					value = linkList[ j ] ;
					k = j ;
				}
			}
			if( k != i ){
				value = linkList[ i ] ;
				linkList[ i ] = linkList[ k ] ;
				linkList[ k ] = value ;
			}
		}
		for( i = 0 ; i < MGS00_ATTACH_LINK_LIMIT ; i++ ){
			if( linkRemap[ i ] == 0xff ) continue ;
			for( j = 0 ; j < linkCount ; j++ ){
				if( linkList[ j ] == i ) linkRemap[ i ] = ( u_char )j ;
			}
		}
	}

	if( unitCount > ( INT_MAX - sizeof( *attach ) - sizeof( *model ) -
		MGS00_ATTACH_LINK_LIMIT * ( sizeof( *part ) + 2 * sizeof( *world ) +
			sizeof( *skeleton ) ) ) / sizeof( *unit ) ) return NULL ;
	/* One allocation, each block on a 16-byte boundary: the header is 24
	   bytes at 64 bits, and the matrices behind it are read with aligned
	   loads. */
	modelOffset = MGS00_ATTACH_ALIGN( sizeof( *attach ) ) ;
	partOffset = MGS00_ATTACH_ALIGN( modelOffset + sizeof( *model ) ) ;
	unitOffset = MGS00_ATTACH_ALIGN( partOffset + partCount * sizeof( *part ) ) ;
	matrixOffset = MGS00_ATTACH_ALIGN( unitOffset + unitCount * sizeof( *unit ) ) ;
	allocationSize = matrixOffset + linkCount * sizeof( *world ) * 2 ;
	if( ( flags & MGS00_ATTACH_NO_SCREEN ) != 0 ){
		allocationSize -= linkCount * sizeof( *world ) ;
	}
	if( source->matrixCount != linkCount ){
		allocationSize += linkCount * sizeof( *skeleton ) ;
	}

	attach = ( MGS00_ATTACHED_MODEL * )MEM_Alloc(
		( u_int )allocationSize, 2, 0x10 ) ;
	if( attach == NULL ) return NULL ;
	base = ( u_char * )attach ;
	model = ( AN_MODEL * )( base + modelOffset ) ;
	memset( attach, 0, allocationSize ) ;
	attach_identity_matrix( &model->local ) ;

	createFlags = MGS00_ATTACH_CREATE_FLAGS ;
	if( source->magic == AN_MAGIC_MDCZ || source->magic == AN_MAGIC_MDCZU ){
		createFlags = MGS00_ATTACH_CREATE_Z_FLAGS ;
	}
	model->light = &DG_LightMatrix ;
	model->groupMask = 0x7fffffff ;
	model->poly_alpha = 0x80 ;
	model->flags = 0xffffffffU ;
	model->createFlags = createFlags ;
	model->n_parts = partCount ;
	model->n_units = unitCount ;
	model->fileData = AN_ModelDefinition( source->resource );
	model->resource = source->resource;
	model->parts = ( AN_MODEL_PART * )( base + partOffset ) ;
	model->units = ( AN_MODEL_UNIT * )( base + unitOffset ) ;
	if( source->magic == AN_MAGIC_MDCL ){
		model->createFlags |= MGS00_ATTACH_FORMAT_LORES ;
	}
	model->matrixCount = linkCount ;
	model->worldMats = ( FMATRIX * )( base + matrixOffset ) ;
	model->screenMats = ( flags & MGS00_ATTACH_NO_SCREEN ) != 0 ?
		NULL : model->worldMats + linkCount ;

	if( source->matrixCount == linkCount ){
		model->skeleton = source->skeleton ;
	}else{
		skeleton = ( AN_SKELETON * )( ( model->screenMats != NULL ?
			model->screenMats : model->worldMats ) + linkCount ) ;
		model->skeleton = skeleton ;
		for( i = 0 ; i < linkCount ; i++ ){
			skeleton[ i ] = source->skeleton[ linkList[ i ] ] ;
			if( skeleton[ i ].parentIndex >= 0 ){
				j = linkRemap[ skeleton[ i ].parentIndex ] ;
				skeleton[ i ].parentIndex = j == 0xff ? -1 : j ;
			}
			if( skeleton[ i ].parentIndex < 0 ){
				memset( &skeleton[ i ].trans, 0, sizeof( skeleton[ i ].trans ) ) ;
			}
		}
	}

	for( i = 0 ; i < linkCount ; i++ ){
		world = &model->worldMats[ i ] ;
		attach_identity_matrix( world ) ;
		if( model->screenMats != NULL ){
			screen = &model->screenMats[ i ] ;
			attach_identity_matrix( screen ) ;
			screen->m[ 3 ][ 0 ] = model->skeleton[ i ].trans.vx ;
			screen->m[ 3 ][ 1 ] = model->skeleton[ i ].trans.vy ;
			screen->m[ 3 ][ 2 ] = model->skeleton[ i ].trans.vz ;
			screen->m[ 3 ][ 3 ] = model->skeleton[ i ].trans.vw ;
		}
	}

	selectedPart = 0 ;
	for( i = 0 ; i < jointCount ; i++ ){
		if( ( ( omitMask >> i ) & 1U ) != 0 ) continue ;
		part = &model->parts[ selectedPart++ ] ;
		part->jointId = source->partSrc[ partMap[ i ] ].jointId ;
		part->flags = source->partSrc[ partMap[ i ] ].flags ;
		part->parentIndex = source->partSrc[ partMap[ i ] ].parentIndex ;
	}

	selectedPart = 0 ;
	unit = model->units ;
	for( i = 0 ; i < jointCount ; i++ ){
		if( ( ( omitMask >> i ) & 1U ) != 0 ) continue ;
		for( j = 0 ; j < source->n_units ; j++ ){
			sourceUnit = &source->unitSrc[ j ] ;
			if( sourceUnit->jointId != jointIds[ i ] ) continue ;

			unit->flags = createFlags ;
			unit->matchedPart = selectedPart ;
			unit->mdlFlags = sourceUnit->mdlFlags ;
			unit->source.mdc = sourceUnit ;
			unit->n_packs = sourceUnit->n_packs ;
			unit->packs = sourceUnit->packs ;
			unit->bindingStream = NULL ;
			unit->ownerModel = model ;
			unit->paletteCount = sourceUnit->paletteCount ;
			memcpy( unit->paletteIndex, sourceUnit->paletteIndex,
				sizeof( unit->paletteIndex ) ) ;
			if( source->matrixCount != linkCount ){
				palette = unit->paletteIndex ;
				for( k = 0 ; k < unit->paletteCount ; k++ ){
					palette[ k ] = linkRemap[ palette[ k ] ] ;
				}
			}
			if( ( sourceUnit->mdlFlags & 0xf ) == 0 ){
				unit->vertexStream = sourceUnit->meshPackets->stream ;
				unit->activeColors = sourceUnit->meshPackets->colors ;
			}else if( ( sourceUnit->mdlFlags & 0xf ) == 1 ){
				unit->vertexStream = sourceUnit->skinPackets->stream ;
				unit->activeColors = NULL ;
			}
			unit++ ;
		}
		selectedPart++ ;
	}
	model->jointMask = 0 ;

	attach->model = model ;
	attach->matrixBase = model->worldMats ;
	attach->flags = 0 ;
	if( source->matrixCount == linkCount ){
		attach->flags = MGS00_ATTACH_IDENTITY_MAP ;
	}
	if( directUnits ) attach->flags |= MGS00_ATTACH_DIRECT_UNITS ;
	AN_SetFrame( model, 0 ) ;

	MGS00_AttachLinkCount = ( u_char )linkCount ;
	memcpy( MGS00_AttachLinkMap, linkList, sizeof( MGS00_AttachLinkMap ) ) ;
	AN_RetainModelResource( model->resource );
	return attach ;
}

int MGS00_AttachModelLinkCount( void )
{
	return MGS00_AttachLinkCount ;
}


int MGS00_AttachModelResolveJoint( AN_MODEL const *model, int sourceIndex )
{
	AN_MDC_DEF const *source ;
	AN_MDC_UNIT_SRC const *sourceUnit ;
	AN_MODEL_UNIT const *unit ;
	u_char const *sourcePalette, *livePalette ;
	int i, j, index ;

	if( model == NULL || model->fileData == NULL || sourceIndex < 0 ) return -1 ;
	source = ( AN_MDC_DEF const * )model->fileData ;
	if( sourceIndex >= source->matrixCount ) return -1 ;
	if( model->matrixCount == source->matrixCount ) return sourceIndex ;
	for( i = 0 ; i < model->n_units ; i++ ){
		unit = &model->units[ i ] ;
		sourceUnit = unit->source.mdc ;
		sourcePalette = sourceUnit->paletteIndex ;
		livePalette = unit->paletteIndex ;
		for( j = 0 ; j < sourceUnit->paletteCount ; j++ ){
			if( sourcePalette[ j ] != sourceIndex ) continue ;
			index = livePalette[ j ] ;
			return index < model->matrixCount ? index : -1 ;
		}
	}
	return -1 ;
}

u_char *MGS00_AttachModelLinkMap( void )
{
	return MGS00_AttachLinkMap ;
}

void MGS00_AttachModelDestroy(
	MGS00_ATTACHED_MODEL *attach )
{
	AN_MODEL *model ;

	if( attach == NULL || attach->model == NULL ) return ;
	model = attach->model ;
	if( model->boundTree != NULL ){
		COL_UnlinkBound( model->boundTree ) ;
		COL_FreeBound( model->boundTree ) ;
	}
	DG_FreePreshade( ( DG_OBJS * )model ) ;
	AN_RefreshFrame( model ) ;
	AN_ReleaseModelResource( model->resource );
	MEM_Free( attach ) ;
}

static void attach_apply_matrix( FVECTOR *output, FMATRIX const *matrix,
	FVECTOR const *vector )
{
	FVECTOR result ;

	result.vx = matrix->m[ 0 ][ 0 ] * vector->vx +
		matrix->m[ 1 ][ 0 ] * vector->vy +
		matrix->m[ 2 ][ 0 ] * vector->vz + matrix->m[ 3 ][ 0 ] ;
	result.vy = matrix->m[ 0 ][ 1 ] * vector->vx +
		matrix->m[ 1 ][ 1 ] * vector->vy +
		matrix->m[ 2 ][ 1 ] * vector->vz + matrix->m[ 3 ][ 1 ] ;
	result.vz = matrix->m[ 0 ][ 2 ] * vector->vx +
		matrix->m[ 1 ][ 2 ] * vector->vy +
		matrix->m[ 2 ][ 2 ] * vector->vz + matrix->m[ 3 ][ 2 ] ;
	result.vw = matrix->m[ 3 ][ 3 ] ;
	*output = result ;
}

static void attach_multiply_matrix( FMATRIX *output, FMATRIX const *parent,
	FMATRIX const *local )
{
	FMATRIX result ;
	int row ;
	int lane ;

	for( row = 0 ; row < 4 ; row++ ){
		for( lane = 0 ; lane < 4 ; lane++ ){
			result.m[ row ][ lane ] =
				parent->m[ 0 ][ lane ] * local->m[ row ][ 0 ] +
				parent->m[ 1 ][ lane ] * local->m[ row ][ 1 ] +
				parent->m[ 2 ][ lane ] * local->m[ row ][ 2 ] +
				parent->m[ 3 ][ lane ] * local->m[ row ][ 3 ] ;
		}
	}
	*output = result ;
}

void MGS00_AttachModelUpdateAll( MGS00_ATTACHED_MODEL *attach,
	FMATRIX *matrix )
{
	AN_MODEL *model ;
	AN_SKELETON *skeleton ;
	FMATRIX *world ;
	FMATRIX *local ;
	FVECTOR offset ;
	int parent ;
	int i ;

	model = attach->model ;
	skeleton = model->skeleton ;
	world = model->worldMats ;
	local = model->screenMats ;
	for( i = 0 ; i < model->matrixCount ; i++, skeleton++, world++ ){
		parent = skeleton->parentIndex ;
		if( parent < 0 ){
			*world = *matrix ;
			offset.vx = -skeleton->boundOffset.vx ;
			offset.vy = -skeleton->boundOffset.vy ;
			offset.vz = -skeleton->boundOffset.vz ;
			model->local = *matrix ;
			attach_apply_matrix( ( FVECTOR * )model->local.m[ 3 ],
				matrix, &offset ) ;
		}else if( local != NULL ){
			attach_multiply_matrix( world, &model->worldMats[ parent ],
				local ) ;
			attach_apply_matrix( ( FVECTOR * )world->m[ 3 ],
				&model->worldMats[ parent ],
				( FVECTOR const * )local->m[ 3 ] ) ;
		}else{
			*world = model->worldMats[ parent ] ;
			attach_apply_matrix( ( FVECTOR * )world->m[ 3 ],
				&model->worldMats[ parent ], &skeleton->trans ) ;
		}
		if( local != NULL ) local++ ;
	}
}

void MGS00_AttachModelUpdate( MGS00_ATTACHED_MODEL *attach,
	int selected, FMATRIX *matrix )
{
	AN_MODEL *model ;
	FVECTOR offset ;
	FMATRIX *world ;
	int lane ;

	model = attach->model ;
	world = &model->worldMats[ selected ] ;
	*world = *matrix ;
	offset.vx = -model->skeleton[ selected ].boundOffset.vx ;
	offset.vy = -model->skeleton[ selected ].boundOffset.vy ;
	offset.vz = -model->skeleton[ selected ].boundOffset.vz ;
	offset.vw = 0.0F ;
	model->local = *matrix ;
	for( lane = 0 ; lane < 3 ; lane++ ){
		model->local.m[ 3 ][ lane ] = matrix->m[ 3 ][ lane ] +
			matrix->m[ 0 ][ lane ] * offset.vx +
			matrix->m[ 1 ][ lane ] * offset.vy +
			matrix->m[ 2 ][ lane ] * offset.vz ;
	}
}
