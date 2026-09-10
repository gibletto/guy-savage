#include "mgs_type.h"
#include "libdg.h"
#include "../../game/camera.h"
#include <limits.h>

static inline __attribute__(( always_inline )) float DG_BoundSafeDiv( float numerator, float denominator )
{
	return numerator / denominator ;
}

#include <math.h>
#include <string.h>

static void ColFillUnits( AN_MODEL *model, AN_MDC_UNIT_SRC *src, int n_units, u_int unitFlags )
{
	AN_MODEL_UNIT	*unit ;
	int				i, j ;

	unit = model->units ;
	for( i = 0 ; i < n_units ; i++ ){
		unit->flags = unitFlags ;
		unit->n_packs = src->n_packs ;
		unit->paletteCount = src->paletteCount ;
		memcpy( unit->paletteIndex, src->paletteIndex, sizeof( unit->paletteIndex ) ) ;
		unit->source.mdc = src ;
		unit->ownerModel = model ;
		unit->packs = src->packs ;
		unit->bindingStream = NULL ;
		unit->mdlFlags = src->mdlFlags ;
		if( src->n_packs == 0 ){
			unit->vertexStream = NULL ;
			unit->activeColors = NULL ;
		}else if( ( src->mdlFlags & 0xf ) == 0 ){
			unit->vertexStream = src->meshPackets->stream ;
			unit->activeColors = src->meshPackets->colors ;
		}else if( ( src->mdlFlags & 0xf ) == 1 ){
			unit->activeColors = NULL ;
			unit->vertexStream = src->skinPackets->stream ;
		}
		for( j = 0 ; j < model->n_parts ; j++ ){
			if( model->parts[ j ].jointId == src->jointId ){
				unit->matchedPart = j ;
			}
		}
		src++ ;
		unit++ ;
	}
}

#define COL_BOUND_MAX_CANDIDATES	64
#define COL_BOUND_MAX_LENGTH		4000.0f
#define COL_BOUND_SPLIT_RATIO		0x1.333334p-1f
#define COL_BOUND_SEED_MAX			(-1.0e11f)
#define COL_BOUND_SEED_MIN			( 1.0e11f)

typedef struct _COL_BOUND_CAND {
	int		lockX ;
	int		lockY ;
	int		lockZ ;
	FVECTOR	boxHi ;
	FVECTOR	boxLo ;
} COL_BOUND_CAND ;

int COL_BuildBoundTree( AN_MODEL *model )
{
	AN_MDL_DEF_UNIT		*corners ;
	AN_MDL_DEF			*def ;
	FVECTOR				( *packDest )[ 2 ] ;
	AN_MODEL_UNIT		*unit ;
	COL_BOUND_CAND		*cand ;
	COL_BOUND_CAND		*newHalf ;
	COL_BOUND_CAND		staging ;
	COL_BOUND_CAND		candidates[ COL_BOUND_MAX_CANDIDATES ] ;
	GS_BOUND			*bound ;
	GS_BOUND_ARRAY_DATA	*inner ;
	FVECTOR				nearCenter, farCenter ;
	FVECTOR				nearMax, nearMin, farMax, farMin, nearSpread, farSpread ;
	FVECTOR				unitCenter, delta ;
	int					nodeCount, bestIndex, bestAxis, halfMask, i ;
	float				bestSpan, span, mid, ratioX, ratioY, ratioZ ;
	float				distNear, distFar ;

	cand = candidates ;
	def = model->mdlData ;
	cand[ 0 ].lockX = 0 ;
	cand[ 0 ].lockY = 0 ;
	cand[ 0 ].lockZ = 0 ;
	cand[ 0 ].boxHi.vx = ( def->bound_min.vx > def->bound_max.vx ) ? def->bound_min.vx : def->bound_max.vx ;
	cand[ 0 ].boxHi.vy = ( def->bound_min.vy > def->bound_max.vy ) ? def->bound_min.vy : def->bound_max.vy ;
	cand[ 0 ].boxHi.vz = ( def->bound_min.vz > def->bound_max.vz ) ? def->bound_min.vz : def->bound_max.vz ;
	cand[ 0 ].boxHi.vw = ( def->bound_min.vw > def->bound_max.vw ) ? def->bound_min.vw : def->bound_max.vw ;
	cand[ 0 ].boxLo.vx = ( def->bound_min.vx < def->bound_max.vx ) ? def->bound_min.vx : def->bound_max.vx ;
	cand[ 0 ].boxLo.vy = ( def->bound_min.vy < def->bound_max.vy ) ? def->bound_min.vy : def->bound_max.vy ;
	cand[ 0 ].boxLo.vz = ( def->bound_min.vz < def->bound_max.vz ) ? def->bound_min.vz : def->bound_max.vz ;
	cand[ 0 ].boxLo.vw = ( def->bound_min.vw < def->bound_max.vw ) ? def->bound_min.vw : def->bound_max.vw ;
	nodeCount = 1 ;

	for( ;; ){
		bestIndex = -1 ;
		bestAxis = -1 ;
		bestSpan = COL_BOUND_MAX_LENGTH ;

		for( i = 0 ; i < nodeCount ; i++ ){
			if( cand[ i ].lockX == 0 ){
				span = (float)fabs( cand[ i ].boxHi.vx - cand[ i ].boxLo.vx ) ;
				if( bestSpan < span ){ bestAxis = 0 ; bestSpan = span ; bestIndex = i ; }
			}
			if( cand[ i ].lockY == 0 ){
				span = (float)fabs( cand[ i ].boxHi.vy - cand[ i ].boxLo.vy ) ;
				if( bestSpan < span ){ bestAxis = 1 ; bestSpan = span ; bestIndex = i ; }
			}
			if( cand[ i ].lockZ == 0 ){
				span = (float)fabs( cand[ i ].boxHi.vz - cand[ i ].boxLo.vz ) ;
				if( bestSpan < span ){ bestAxis = 2 ; bestSpan = span ; bestIndex = i ; }
			}
		}
		if( bestIndex == -1 ) break ;

		staging = cand[ bestIndex ] ;
		newHalf = &cand[ nodeCount ] ;
		*newHalf = cand[ bestIndex ] ;

		switch( bestAxis ){
		case 0:
			mid = ( newHalf->boxHi.vx + cand[ bestIndex ].boxLo.vx ) * 0.5f ;
			cand[ bestIndex ].boxHi.vx = mid ;
			newHalf->boxLo.vx = mid ;
			break ;
		case 1:
			mid = ( newHalf->boxHi.vy + cand[ bestIndex ].boxLo.vy ) * 0.5f ;
			cand[ bestIndex ].boxHi.vy = mid ;
			newHalf->boxLo.vy = mid ;
			break ;
		default:
			mid = ( newHalf->boxHi.vz + cand[ bestIndex ].boxLo.vz ) * 0.5f ;
			cand[ bestIndex ].boxHi.vz = mid ;
			newHalf->boxLo.vz = mid ;
			break ;
		}

		nearCenter.vx = ( cand[ bestIndex ].boxHi.vx + cand[ bestIndex ].boxLo.vx ) * 0.5f ;
		nearCenter.vy = ( cand[ bestIndex ].boxHi.vy + cand[ bestIndex ].boxLo.vy ) * 0.5f ;
		nearCenter.vz = ( cand[ bestIndex ].boxHi.vz + cand[ bestIndex ].boxLo.vz ) * 0.5f ;
		farCenter.vx = ( newHalf->boxHi.vx + newHalf->boxLo.vx ) * 0.5f ;
		farCenter.vy = ( newHalf->boxHi.vy + newHalf->boxLo.vy ) * 0.5f ;
		farCenter.vz = ( newHalf->boxHi.vz + newHalf->boxLo.vz ) * 0.5f ;

		nearMax.vx = nearMax.vy = nearMax.vz = COL_BOUND_SEED_MAX ;
		nearMin.vx = nearMin.vy = nearMin.vz = COL_BOUND_SEED_MIN ;
		farMax.vx = farMax.vy = farMax.vz = COL_BOUND_SEED_MAX ;
		farMin.vx = farMin.vy = farMin.vz = COL_BOUND_SEED_MIN ;
		nearSpread.vx = nearSpread.vy = nearSpread.vz = 0.0f ;
		farSpread.vx = farSpread.vy = farSpread.vz = 0.0f ;

		halfMask = 0 ;
		corners = def->models ;
		unit = model->units ;
		for( i = 0 ; i < def->n_models ; i++ ){
			if( unit->cullIndex == bestIndex ){
				unitCenter.vx = ( corners->lx + corners->ux ) * 0.5f ;
				unitCenter.vy = ( corners->ly + corners->uy ) * 0.5f ;
				unitCenter.vz = ( corners->lz + corners->uz ) * 0.5f ;

				delta.vx = nearCenter.vx - unitCenter.vx ;
				delta.vy = nearCenter.vy - unitCenter.vy ;
				delta.vz = nearCenter.vz - unitCenter.vz ;
				distNear = delta.vx * delta.vx + delta.vy * delta.vy + delta.vz * delta.vz ;

				delta.vx = farCenter.vx - unitCenter.vx ;
				delta.vy = farCenter.vy - unitCenter.vy ;
				delta.vz = farCenter.vz - unitCenter.vz ;
				distFar = delta.vx * delta.vx + delta.vy * delta.vy + delta.vz * delta.vz ;

				if( distNear < distFar ){
					halfMask |= 1 ;
					if( nearMax.vx < corners->lx ) nearMax.vx = corners->lx ;
					if( nearMax.vx < corners->ux ) nearMax.vx = corners->ux ;
					if( nearMax.vy < corners->ly ) nearMax.vy = corners->ly ;
					if( nearMax.vy < corners->uy ) nearMax.vy = corners->uy ;
					if( nearMax.vz < corners->lz ) nearMax.vz = corners->lz ;
					if( nearMax.vz < corners->uz ) nearMax.vz = corners->uz ;
					if( nearMin.vx > corners->lx ) nearMin.vx = corners->lx ;
					if( nearMin.vx > corners->ux ) nearMin.vx = corners->ux ;
					if( nearMin.vy > corners->ly ) nearMin.vy = corners->ly ;
					if( nearMin.vy > corners->uy ) nearMin.vy = corners->uy ;
					if( nearMin.vz > corners->lz ) nearMin.vz = corners->lz ;
					if( nearMin.vz > corners->uz ) nearMin.vz = corners->uz ;
					span = (float)fabs( corners->ux - corners->lx ) ;
					if( nearSpread.vx < span ) nearSpread.vx = span ;
					span = (float)fabs( corners->uy - corners->ly ) ;
					if( nearSpread.vy < span ) nearSpread.vy = span ;
					span = (float)fabs( corners->uz - corners->lz ) ;
					if( nearSpread.vz < span ) nearSpread.vz = span ;
				}else{
					unit->cullIndex = nodeCount ;
					halfMask |= 2 ;
					if( farMax.vx < corners->lx ) farMax.vx = corners->lx ;
					if( farMax.vx < corners->ux ) farMax.vx = corners->ux ;
					if( farMax.vy < corners->ly ) farMax.vy = corners->ly ;
					if( farMax.vy < corners->uy ) farMax.vy = corners->uy ;
					if( farMax.vz < corners->lz ) farMax.vz = corners->lz ;
					if( farMax.vz < corners->uz ) farMax.vz = corners->uz ;
					if( farMin.vx > corners->lx ) farMin.vx = corners->lx ;
					if( farMin.vx > corners->ux ) farMin.vx = corners->ux ;
					if( farMin.vy > corners->ly ) farMin.vy = corners->ly ;
					if( farMin.vy > corners->uy ) farMin.vy = corners->uy ;
					if( farMin.vz > corners->lz ) farMin.vz = corners->lz ;
					if( farMin.vz > corners->uz ) farMin.vz = corners->uz ;
					span = (float)fabs( corners->ux - corners->lx ) ;
					if( farSpread.vx < span ) farSpread.vx = span ;
					span = (float)fabs( corners->uy - corners->ly ) ;
					if( farSpread.vy < span ) farSpread.vy = span ;
					span = (float)fabs( corners->uz - corners->lz ) ;
					if( farSpread.vz < span ) farSpread.vz = span ;
				}
			}
			corners++ ;
			unit++ ;
		}

		if( halfMask != 3 ){
			ratioX = DG_BoundSafeDiv( nearSpread.vx, nearMax.vx - nearMin.vx ) ;
			DBG_Printf( "step div max_length = %f\n", (double)bestSpan ) ;

			cand[ bestIndex ] = staging ;
			unit = model->units ;
			for( i = 0 ; i < def->n_models ; i++ ){
				if( unit->cullIndex == nodeCount ) unit->cullIndex = bestIndex ;
				unit++ ;
			}
			break ;
		}

		nodeCount++ ;
		ratioX = DG_BoundSafeDiv( nearSpread.vx, nearMax.vx - nearMin.vx ) ;
		ratioY = DG_BoundSafeDiv( nearSpread.vy, nearMax.vy - nearMin.vy ) ;
		ratioZ = DG_BoundSafeDiv( nearSpread.vz, nearMax.vz - nearMin.vz ) ;
		cand[ bestIndex ].lockX = ( ratioX > COL_BOUND_SPLIT_RATIO ) ;
		cand[ bestIndex ].lockY = ( ratioY > COL_BOUND_SPLIT_RATIO ) ;
		cand[ bestIndex ].lockZ = ( ratioZ > COL_BOUND_SPLIT_RATIO ) ;
		cand[ bestIndex ].boxHi = nearMax ;
		cand[ bestIndex ].boxLo = nearMin ;

		ratioX = DG_BoundSafeDiv( farSpread.vx, farMax.vx - farMin.vx ) ;
		ratioY = DG_BoundSafeDiv( farSpread.vy, farMax.vy - farMin.vy ) ;
		ratioZ = DG_BoundSafeDiv( farSpread.vz, farMax.vz - farMin.vz ) ;
		newHalf->lockX = ( ratioX > COL_BOUND_SPLIT_RATIO ) ;
		newHalf->lockY = ( ratioY > COL_BOUND_SPLIT_RATIO ) ;
		newHalf->lockZ = ( ratioZ > COL_BOUND_SPLIT_RATIO ) ;
		newHalf->boxHi = farMax ;
		newHalf->boxLo = farMin ;

		if( nodeCount >= COL_BOUND_MAX_CANDIDATES ) break ;
	}

	DBG_Printf( " | total fix model bound : %d\n", nodeCount ) ;
	bound = COL_AllocBound( GS_BOUND_ARRAY, 0, nodeCount ) ;
	if( bound == NULL ) return 0 ;
	inner = bound->data.array ;
	packDest = inner->bound ;
	for( i = 0 ; i < nodeCount ; i++ ){
		packDest[ i ][ 0 ] = cand[ i ].boxLo ;
		packDest[ i ][ 1 ] = cand[ i ].boxHi ;
	}
	model->boundTree = bound ;
	inner->root = &model->local ;
	return 1 ;
}

static int ModelStorageSizes( int partCount, int unitCount, int matrixCount,
	u_int *modelSize, u_int *partsSize )
{
	u_long64 headerBytes, partBytes ;

	if( partCount < 0 || unitCount < 0 || matrixCount < 0 ) return 0 ;
	headerBytes = sizeof( AN_MODEL ) +
		( u_long64 )matrixCount * 2 * sizeof( FMATRIX ) ;
	partBytes = ( u_long64 )partCount * sizeof( AN_MODEL_PART ) +
		( u_long64 )unitCount * sizeof( AN_MODEL_UNIT ) ;
	if( headerBytes > UINT_MAX - 15U - MEM_BLOCK_HDR_SIZE ||
		partBytes > UINT_MAX - 15U - MEM_BLOCK_HDR_SIZE ) return 0 ;
	*modelSize = ( u_int )headerBytes ;
	*partsSize = ( u_int )partBytes ;
	return 1 ;
}

static int ModelHasPart( AN_MODEL_PART const *parts, int count, int jointId )
{
	int i ;
	for( i = 0 ; i < count ; i++ ){
		if( parts[ i ].jointId == jointId ) return 1 ;
	}
	return 0 ;
}

static int MdcUnitsValid( AN_MDC_DEF const *definition )
{
	AN_MDC_UNIT_SRC const *unit ;
	int i ;

	if( ( definition->matrixCount != 0 && definition->skeleton == NULL ) ||
		( definition->n_parts != 0 && definition->partSrc == NULL ) ||
		( definition->n_units != 0 && definition->unitSrc == NULL ) ) return 0 ;
	for( i = 0 ; i < definition->n_units ; i++ ){
		unit = &definition->unitSrc[ i ] ;
		if( unit->n_packs < 0 || ( unit->n_packs != 0 && unit->packs == NULL ) ||
			!ModelHasPart( definition->partSrc, definition->n_parts, unit->jointId ) ) return 0 ;
	}
	return 1 ;
}

static int MdbUnitsValid( AN_MDL_DEF const *definition )
{
	AN_MDL_DEF_UNIT const *unit ;
	int i ;

	if( ( definition->n_x_models != 0 && definition->x_models == NULL ) ||
		( definition->n_models != 0 && definition->models == NULL ) ) return 0 ;
	for( i = 0 ; i < definition->n_models ; i++ ){
		unit = &definition->models[ i ] ;
		if( unit->n_packs < 0 || ( unit->n_packs != 0 && unit->packs == NULL ) ||
			!ModelHasPart( definition->x_models, definition->n_x_models, unit->jointId ) ) return 0 ;
	}
	return 1 ;
}

AN_MODEL *AN_CreateModel( AN_MODEL_RESOURCE *resource, u_int flags )
{
	AN_MODEL			*model ;
	AN_MODEL_DEFINITION *fileData = AN_ModelDefinition( resource );
	AN_MODEL_PART		*partSrc, *part ;
	AN_MDL_DEF_UNIT		*unitSrc ;
	AN_MODEL_UNIT		*unit ;
	AN_MESH_PACKET		*meshScan ;
	AN_MDC_DEF			*mdcDef ;
	AN_MDL_DEF			*def ;
	FMATRIX				*worldMat, *screenMat ;
	int					n_parts, n_units, matrixCount, i, j ;
	u_int				unitFlags ;
	u_int				modelSize, partsSize ;

	if( fileData == NULL ) return NULL ;
	if( AN_ModelFormat( resource ) == AN_MAGIC_MDC || AN_ModelFormat( resource ) == AN_MAGIC_MDCL ||
		AN_ModelFormat( resource ) == AN_MAGIC_MDCZ || AN_ModelFormat( resource ) == AN_MAGIC_MDCZU ){
		mdcDef = &fileData->mdc;
		matrixCount = mdcDef->matrixCount ;
		n_parts = mdcDef->n_parts ;
		n_units = mdcDef->n_units ;

		if( !ModelStorageSizes( n_parts, n_units, matrixCount, &modelSize, &partsSize ) ||
			!MdcUnitsValid( mdcDef ) ) return NULL ;
		model = MEM_Alloc( modelSize, 2, 16 ) ;
		if( model == NULL ) return NULL ;
		memset( model, 0, sizeof( AN_MODEL ) ) ;
		model->local.m[ 0 ][ 0 ] = 1.0f ;
		model->local.m[ 1 ][ 1 ] = 1.0f ;
		model->local.m[ 2 ][ 2 ] = 1.0f ;
		model->local.m[ 3 ][ 3 ] = 1.0f ;
		model->light = &DG_LightMatrix ;

		unitFlags = flags | 0xc00 ;
		if( mdcDef->magic == AN_MAGIC_MDCZ || mdcDef->magic == AN_MAGIC_MDCZU ){
			unitFlags = flags | 0x1000c00 ;
		}
		model->createFlags = unitFlags ;
		model->poly_alpha = 0x80 ;
		model->groupMask = 0x7fffffff ;
		model->n_parts = n_parts ;
		model->n_units = n_units ;
		model->fileData = fileData ;
		model->resource = resource;
		model->bound_min = mdcDef->bound_min ;
		model->bound_max = mdcDef->bound_max ;
		model->flags = 0xffffffff ;
		if( mdcDef->magic == AN_MAGIC_MDCL ){

			model->createFlags |= AN_MODEL_F_MULTITEX_LORES ;
		}

		model->parts = MEM_Alloc( partsSize, 2, 16 ) ;
		if( model->parts == NULL ) goto allocFailed ;
		model->units = ( AN_MODEL_UNIT * )( model->parts + n_parts ) ;
		model->matrixCount = matrixCount ;
		model->skeleton = mdcDef->skeleton ;
		model->worldMats = ( FMATRIX * )( model + 1 ) ;
		model->screenMats = model->worldMats + matrixCount ;

		for( i = 0 ; i < matrixCount ; i++ ){
			worldMat = &model->worldMats[ i ] ;
			screenMat = &model->screenMats[ i ] ;
			memset( worldMat, 0, sizeof( FMATRIX ) ) ;
			worldMat->m[ 0 ][ 0 ] = 1.0f ;
			worldMat->m[ 1 ][ 1 ] = 1.0f ;
			worldMat->m[ 2 ][ 2 ] = 1.0f ;
			worldMat->m[ 3 ][ 3 ] = 1.0f ;
			memset( screenMat, 0, sizeof( FMATRIX ) ) ;
			screenMat->m[ 0 ][ 0 ] = 1.0f ;
			screenMat->m[ 1 ][ 1 ] = 1.0f ;
			screenMat->m[ 2 ][ 2 ] = 1.0f ;
			screenMat->m[ 3 ][ 3 ] = 1.0f ;
			screenMat->m[ 3 ][ 0 ] = mdcDef->skeleton[ i ].trans.vx ;
			screenMat->m[ 3 ][ 1 ] = mdcDef->skeleton[ i ].trans.vy ;
			screenMat->m[ 3 ][ 2 ] = mdcDef->skeleton[ i ].trans.vz ;
			screenMat->m[ 3 ][ 3 ] = mdcDef->skeleton[ i ].trans.vw ;
		}

		partSrc = mdcDef->partSrc ;
		part = model->parts ;
		for( i = 0 ; i < n_parts ; i++ ){
			part->jointId = partSrc->jointId ;
			part->flags = partSrc->flags ;
			part->parentIndex = partSrc->parentIndex ;
			part++ ;
			partSrc++ ;
		}

		model->jointMask = AN_ComputeJointMask( model ) ;
		ColFillUnits( model, mdcDef->unitSrc, n_units, unitFlags ) ;
		AN_RetainModelResource( resource );
		return model ;
	}

	if( AN_ModelFormat( resource ) != AN_MAGIC_MDB ){
		DBG_Printf( "no support file format (%d)\n", AN_ModelFormat( resource ) ) ;
		return NULL ;
	}

	def = &fileData->mdb;
	n_parts = def->n_x_models ;
	n_units = def->n_models ;

	if( !ModelStorageSizes( n_parts, n_units, 0, &modelSize, &partsSize ) ||
		!MdbUnitsValid( def ) ) return NULL ;
	model = MEM_Alloc( modelSize, 2, 16 ) ;
	if( model == NULL ) return NULL ;
	memset( model, 0, sizeof( AN_MODEL ) ) ;
	model->local.m[ 0 ][ 0 ] = 1.0f ;
	model->local.m[ 1 ][ 1 ] = 1.0f ;
	model->local.m[ 2 ][ 2 ] = 1.0f ;
	model->local.m[ 3 ][ 3 ] = 1.0f ;
	model->light = &DG_LightMatrix ;
	model->poly_alpha = 0x80 ;
	model->groupMask = 0x7fffffff ;
	model->createFlags = flags | 0x80000c00 ;
	model->n_units = n_units ;
	model->n_parts = n_parts ;
	model->fileData = fileData ;
	model->resource = resource;
	model->bound_min = def->bound_min ;
	model->bound_max = def->bound_max ;
	model->flags = 0xffffffff ;

	model->parts = MEM_Alloc( partsSize, 2, 16 ) ;
	if( model->parts == NULL ) goto allocFailed ;
	model->units = ( AN_MODEL_UNIT * )( model->parts + n_parts ) ;

	partSrc = def->x_models ;
	part = model->parts ;
	for( i = 0 ; i < n_parts ; i++ ){
		part->jointId = partSrc->jointId ;
		part->flags = partSrc->flags ;
		part->parentIndex = partSrc->parentIndex ;
		part++ ;
		partSrc++ ;
	}

	model->jointMask = AN_ComputeJointMask( model ) ;

	unitSrc = def->models ;
	unit = model->units ;
	for( i = 0 ; i < n_units ; i++ ){
		unit->flags = model->createFlags ;
		unit->source.mdl = unitSrc ;
		unit->n_packs = unitSrc->n_packs ;
		unit->ownerModel = model ;
		unit->packs = unitSrc->packs ;
		unit->bindingStream = NULL ;
		unit->mdlFlags = unitSrc->mdlFlags ;
		unit->vertexStream = unitSrc->n_packs > 0 ? unitSrc->meshPackets->stream : NULL ;
		unit->activeColors = NULL ;
		if( unitSrc->n_packs > 0 ){

			meshScan = unitSrc->meshPackets ;
			for( j = 0 ; j < unitSrc->n_packs ; j++ ){
				if( meshScan->colors != 0 ){
					unit->activeColors = meshScan->colors ;
					break ;
				}
				meshScan++ ;
			}
		}
		unit->cullIndex = 0 ;
		for( j = 0 ; j < n_parts ; j++ ){
			if( model->parts[ j ].jointId == unitSrc->jointId ){
				unit->matchedPart = j ;
			}
		}
		unitSrc++ ;
		unit++ ;
	}

	if( !COL_BuildBoundTree( model ) ) goto allocFailed ;
	AN_RetainModelResource( resource );
	return model ;

allocFailed:
	if( model->parts != NULL ) MEM_Free( model->parts ) ;
	MEM_Free( model ) ;
	return NULL ;
}

void AN_DestroyModel( AN_MODEL *model )
{
	if( model->boundTree != NULL ){
		COL_UnlinkBound( model->boundTree ) ;
		COL_FreeBound( model->boundTree ) ;
	}
	DG_FreePreshade( ( DG_OBJS * )model ) ;
	MEM_Free( model->parts ) ;
	AN_ReleaseModelResource( model->resource );
	MEM_Free( model ) ;
}

void AN_SetFrame( AN_MODEL *model, short frame )
{
	CAM_SCENE	*camList ;

	camList = CAM_FindById( frame ) ;
	if( camList == NULL ) return ;
	model->node.frame = frame ;
	model->node.priority = ( short )DG_IndexTextureObject(
		AN_ModelTextureId( model->resource ) ) ;

	if( model->createFlags & AN_MODEL_F_SINGLEPART ){
		if( model->createFlags & AN_MODEL_F_ATTACHTYPE1 ){
			CAM_ListInsertSorted( &camList->lists[ GS_SCENE_LIST_SKIN_0 ], &model->node ) ;
		}else if( model->createFlags & AN_MODEL_F_ATTACHTYPE2 ){
			CAM_ListInsertSorted( &camList->lists[ GS_SCENE_LIST_SKIN_2 ], &model->node ) ;
		}else{
			CAM_ListInsertSorted( &camList->lists[ GS_SCENE_LIST_SKIN_1 ], &model->node ) ;
		}
	}else{
		if( model->createFlags & AN_MODEL_F_MULTITEX ){
			CAM_ListInsertSorted( &camList->lists[ GS_SCENE_LIST_DRAW_D ], &model->node ) ;
		}else if( model->createFlags & AN_MODEL_F_ATTACHTYPE1 ){
			CAM_ListInsertSorted( &camList->lists[ GS_SCENE_LIST_DRAW_B ], &model->node ) ;
		}else if( model->createFlags & AN_MODEL_F_ATTACHTYPE2 ){
			CAM_ListInsertSorted( &camList->lists[ GS_SCENE_LIST_DRAW_C ], &model->node ) ;
		}else{
			CAM_ListInsertSorted( &camList->lists[ GS_SCENE_LIST_DRAW_A ], &model->node ) ;
		}
	}

	if( model->boundTree != NULL ){
		COL_LinkBound( model->boundTree, frame ) ;
	}
}

void AN_RefreshFrame( AN_MODEL *model )
{
	CAM_SCENE	*camList ;

	camList = CAM_FindById( model->node.frame ) ;
	if( camList == NULL ) return ;

	if( model->createFlags & AN_MODEL_F_SINGLEPART ){
		if( model->createFlags & AN_MODEL_F_ATTACHTYPE1 ){
			CAM_ListRemove( &camList->lists[ GS_SCENE_LIST_SKIN_0 ], &model->node ) ;
		}else if( model->createFlags & AN_MODEL_F_ATTACHTYPE2 ){
			CAM_ListRemove( &camList->lists[ GS_SCENE_LIST_SKIN_2 ], &model->node ) ;
		}else{
			CAM_ListRemove( &camList->lists[ GS_SCENE_LIST_SKIN_1 ], &model->node ) ;
		}
	}else{
		if( model->createFlags & AN_MODEL_F_MULTITEX ){
			CAM_ListRemove( &camList->lists[ GS_SCENE_LIST_DRAW_D ], &model->node ) ;
		}else if( model->createFlags & AN_MODEL_F_ATTACHTYPE1 ){
			CAM_ListRemove( &camList->lists[ GS_SCENE_LIST_DRAW_B ], &model->node ) ;
		}else if( model->createFlags & AN_MODEL_F_ATTACHTYPE2 ){
			CAM_ListRemove( &camList->lists[ GS_SCENE_LIST_DRAW_C ], &model->node ) ;
		}else{
			CAM_ListRemove( &camList->lists[ GS_SCENE_LIST_DRAW_A ], &model->node ) ;
		}
	}

	if( model->boundTree != NULL ){
		COL_UnlinkBound( model->boundTree ) ;
	}
}

u_long64 AN_ComputeJointMask( AN_MODEL *model )
{
	AN_MODEL_PART	*part ;
	u_long64		mask ;
	u_long64		bit ;
	int				i ;

	mask = 0 ;
	bit = 1 ;
	part = model->parts ;
	for( i = 0 ; i < model->n_parts ; i++ ){
		if( ( part->flags & AN_JOINT_ENABLE_MASK ) != 0 ){
			mask |= bit ;
		}
		if( part->parentIndex != -1 ){
			mask |= ( mask << ( i - part->parentIndex ) ) & bit ;
		}
		bit <<= 1 ;
		part++ ;
	}
	return mask ;
}

void AN_DisableJoint( AN_MODEL *model, int jointId )
{
	AN_MODEL_PART	*part ;
	int				i ;

	part = model->parts ;
	for( i = 0 ; i < model->n_parts ; i++ ){
		if( part->jointId == jointId ){
			part->flags &= ~AN_JOINT_ENABLE_MASK ;
			break ;
		}
		part++ ;
	}
	model->jointMask = AN_ComputeJointMask( model ) ;
}

void AN_EnableJoint( AN_MODEL *model, int jointId )
{
	AN_MODEL_PART	*part ;
	int				i ;

	part = model->parts ;
	for( i = 0 ; i < model->n_parts ; i++ ){
		if( part->jointId == jointId ){
			part->flags |= AN_JOINT_ENABLE_MASK ;
			break ;
		}
		part++ ;
	}
	model->jointMask = AN_ComputeJointMask( model ) ;
}

int AN_IsJointDisabled( AN_MODEL *model, int jointId, u_int mask )
{
	AN_MODEL_PART	*part ;
	int				i, parentIndex, nextIndex ;

	if( mask == 0 ) mask = AN_JOINT_ENABLE_MASK ;

	part = model->parts ;
	for( i = 0 ; i < model->n_parts ; i++ ){
		if( part->jointId == jointId ){
			if( ( part->flags & mask ) != 0 ) return 1 ;
			if( ( model->jointMask & ( (u_long64)1 << i ) ) != 0 ) return 1 ;
			break ;
		}
		part++ ;
	}
	if( i == model->n_parts ){
		DBG_Printf( "cannot fine mesh <%d><%08x>\n", jointId, jointId ) ;
		return 1 ;
	}

	parentIndex = part->parentIndex ;
	if( parentIndex != -1 ){
		do{
			nextIndex = model->parts[ parentIndex ].parentIndex ;
			if( ( model->parts[ parentIndex ].flags & mask ) != 0 ) return 1 ;
			parentIndex = nextIndex ;
			if( ( model->jointMask & ( (u_long64)1 << parentIndex ) ) != 0 ) return 1 ;
		}while( parentIndex != -1 ) ;
	}
	return 0 ;
}
