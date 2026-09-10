/* The strip meshes that stream off the player: the after-image trail, the blade
   mesh and its glow, the chain ribbon, and the chain-weapon physics that swings
   the ribbon around.  All four build GS_MESH_PARTs from a moving anchor and
   share the scratch buffers and helpers below. */

#include "player_ribbons.h"
#include "pc_runtime.h"
#include "player.h"
#include "player_effect_math.h"
#include "player_camera_input.h"
#include "character_skin.h"
#include "model_binding.h"
#include "stage_math.h"
#include "overlay_collision.h"
#include "overlay_helpers.h"
#include "../../include/packed_math.h"
#include "../../game/camera.h"
#include "../../game/game.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"

#include <math.h>
#include "mgs_mathf.h"
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static void player_trail_destruct_callback( void *object, u_long flags )
{
	MGS00_PlayerTrailDestruct( object, flags ) ;
}

static void player_trail_update_callback( void *object )
{
	MGS00_PlayerTrailUpdate( object ) ;
}

static void player_blade_destruct_callback( void *object, u_long flags )
{
	MGS00_PlayerBladeDestruct( object, flags ) ;
}

static void player_blade_update_callback( void *object )
{
	MGS00_PlayerBladeUpdate( object ) ;
}

static void player_blade_effect_destruct_callback( void *object, u_long flags )
{
	MGS00_PlayerBladeEffectDestruct( object, flags ) ;
}

static void player_blade_effect_update_callback( void *object )
{
	MGS00_PlayerBladeEffectUpdate( object ) ;
}

static void player_chain_ribbon_destruct_callback( void *object, u_long flags )
{
	MGS00_PlayerChainRibbonDestruct( object, flags ) ;
}

static void player_chain_ribbon_update_callback( void *object )
{
	MGS00_PlayerChainRibbonUpdate( object ) ;
}


ACT_VTABLE const MGS00_PlayerTrailMethodTable = {
	.destroy = player_trail_destruct_callback,
	.update = player_trail_update_callback
} ;

static MGS00_PLAYER_TRAIL MGS00_PlayerTrailPrototype ;

void MGS00_PlayerTrailGlobalLifecycle( int construct,
	u_int selector )
{
	if( selector != 0xffffU ) return ;
	if( construct == 1 ){
		ACT_InitNodeBase( &MGS00_PlayerTrailPrototype.actor ) ;
		MGS00_PlayerTrailPrototype.actor.vtable =
			&MGS00_PlayerTrailMethodTable ;
	}else if( construct == 0 ){
		MGS00_PlayerTrailPrototype.actor.vtable =
			&MGS00_PlayerTrailMethodTable ;
		MGS00_PlayerTrailReleasePart( &MGS00_PlayerTrailPrototype ) ;
		ACT_ReleaseNode( &MGS00_PlayerTrailPrototype.actor, 0 ) ;
	}
}

void MGS00_PlayerTrailGlobalConstruct( void )
{
	MGS00_PlayerTrailGlobalLifecycle( 1, 0xffffU ) ;
}

void MGS00_PlayerTrailGlobalDestruct( void )
{
	MGS00_PlayerTrailGlobalLifecycle( 0, 0xffffU ) ;
}

ACT_VTABLE const MGS00_PlayerBladeMethodTable = {
	.destroy = player_blade_destruct_callback,
	.update = player_blade_update_callback
} ;

ACT_VTABLE const MGS00_PlayerBladeEffectMethodTable = {
	.destroy = player_blade_effect_destruct_callback,
	.update = player_blade_effect_update_callback
} ;

ACT_VTABLE const MGS00_PlayerChainRibbonMethodTable = {
	.destroy = player_chain_ribbon_destruct_callback,
	.update = player_chain_ribbon_update_callback
} ;


static void MGS00_PlayerChainRibbonConstruct(
	MGS00_PLAYER_CHAIN_RIBBON *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &MGS00_PlayerChainRibbonMethodTable ;
}

static void MGS00_PlayerBladeEffectConstruct(
	MGS00_PLAYER_BLADE_EFFECT *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &MGS00_PlayerBladeEffectMethodTable ;
}

static void MGS00_PlayerBladeConstruct(
	MGS00_PLAYER_BLADE *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &MGS00_PlayerBladeMethodTable ;
}


static void MGS00_PlayerTrailConstruct(
	MGS00_PLAYER_TRAIL *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &MGS00_PlayerTrailMethodTable ;
}


static FVECTOR const PlayerChainLocalOffsets[ 6 ] = {
	{ -58.0F, 14.941F, -37.015F, 1.0F },
	{ -4.594F, -45.211F, -49.022F, 1.0F },
	{ 58.0F, 14.941F, -37.015F, 1.0F },
	{ 4.594F, -45.211F, -49.022F, 1.0F },
	{ -40.0F, -36.413F, -88.68F, 1.0F },
	{ 50.0F, -36.413F, -120.993F, 1.0F }
} ;


static FVECTOR mgs00_blade_curve_scratch[
	MGS00_PLAYER_BLADE_CURVE_COUNT * MGS00_PLAYER_BLADE_POINT_COUNT ] ;
static FVECTOR mgs00_blade_vertex_scratch[
	MGS00_PLAYER_BLADE_VERTEX_COUNT ] ;
static MGS00_PLAYER_BLADE_ATTRIBUTE mgs00_blade_attribute_scratch[
	MGS00_PLAYER_BLADE_VERTEX_COUNT ] ;
static FVECTOR mgs00_blade_effect_vertex_scratch[
	MGS00_PLAYER_BLADE_EFFECT_VERTEX_COUNT ] ;
static MGS00_PLAYER_BLADE_ATTRIBUTE mgs00_blade_effect_attribute_scratch[
	MGS00_PLAYER_BLADE_EFFECT_VERTEX_COUNT ] ;
static FVECTOR mgs00_chain_ribbon_vertex_scratch[
	MGS00_PLAYER_CHAIN_VERTEX_COUNT ] ;
static MGS00_PLAYER_BLADE_ATTRIBUTE mgs00_chain_ribbon_attribute_scratch[
	MGS00_PLAYER_CHAIN_VERTEX_COUNT ] ;

void MGS00_PlayerTrailReleasePart(
	MGS00_PLAYER_TRAIL *trail )
{
	if( trail->part != NULL ){
		TEX_ReleaseTexturePage( trail->part ) ;
		GS_FreeMeshPart( trail->part ) ;
	}
}

void MGS00_PlayerTrailDestruct( MGS00_PLAYER_TRAIL *trail,
	u_long flags )
{
	trail->actor.vtable = &MGS00_PlayerTrailMethodTable ;
	MGS00_PlayerTrailReleasePart( trail ) ;
	ACT_ReleaseNode( &trail->actor, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		if( ( trail->actor.flags & ACT_NODE_STATIC ) == 0 ){
			MEM_Free( trail ) ;
		}
	}
}

void MGS00_PlayerTrailUpdate(
	MGS00_PLAYER_TRAIL *trail )
{
	FMATRIX		camera ;
	FMATRIX		inverseCamera ;
	FVECTOR		difference ;
	FVECTOR		cameraDirection ;
	FVECTOR		cameraPosition ;
	FVECTOR		cameraPerpendicular ;
	FVECTOR		cyclicDirection ;
	FVECTOR		basis0 ;
	FVECTOR		basis1 ;
	FVECTOR		offset0 ;
	FVECTOR		offset1 ;
	FVECTOR		facingNormal ;
	FVECTOR		nearOffset ;
	FVECTOR		farOffset ;
	FVECTOR		*scratch ;
	FVECTOR		*vertices ;
	GS_MESH_PART	*part ;
	float		distanceSquared ;
	float		directionLength ;
	float		width ;
	float		angle ;
	float		foldedAngle ;
	float		oppositeAngle ;
	float		radius ;
	float		factor ;
	int		count ;
	int		current ;
	int		i ;
	FVECTOR		nativeScratch[ 2 ] ;

	part = trail->part ;
	if( trail->active != NULL && *trail->active == 0 ){
		part->flags |= MGS00_PLAYER_TRAIL_HIDE ;
		MGS00_PlayerFxSetBufferIndex( part, 1 - MGS00_PlayerFxBufferIndex( part ) ) ;
		trail->previousPosition = *trail->position ;
		trail->distanceSquared = 0.0F ;
		trail->remaining = MGS00_PLAYER_TRAIL_LIFE ;
		trail->delay = 0 ;
		return ;
	}

	MGS00_PlayerFxSubtract( &difference, trail->position,
		&trail->previousPosition ) ;
	difference.vw = 1.0F ;
	distanceSquared = MGS00_PlayerFxDot( &difference, &difference ) ;
	if( trail->distanceSquared < distanceSquared &&
	    distanceSquared > MGS00_PLAYER_TRAIL_DISTANCE_SQ ){
		trail->distanceSquared = distanceSquared ;
		if( trail->delay > 0 ){
			trail->delay-- ;
		}else{
			part->flags |= MGS00_PLAYER_TRAIL_HIDE ;
			trail->previousPosition = *trail->position ;
			return ;
		}
	}else{
		trail->distanceSquared = distanceSquared ;
		trail->delay = MGS00_PLAYER_TRAIL_DELAY ;
		trail->remaining-- ;
		if( trail->remaining < 0 ){
			trail->remaining = 0 ;
		}
	}

	part->flags &= ~MGS00_PLAYER_TRAIL_HIDE ;
	current = 1 - MGS00_PlayerFxBufferIndex( part ) ;
	MGS00_PlayerFxSetBufferIndex( part, current ) ;

	camera = *( FMATRIX * )CAM_GetMatrixPtr() ;
	MT_InversMatrix( &inverseCamera, &camera ) ;
	MGS00_PlayerFxTransformDirection( &cameraDirection, &inverseCamera,
		&difference ) ;
	cameraDirection.vz = 0.0F ;
	cameraDirection.vw = 1.0F ;
	MGS00_PlayerFxTransformPoint( &cameraPosition, &inverseCamera,
		trail->position ) ;
	directionLength = sqrtf( MGS00_PlayerFxDot( &cameraDirection,
		&cameraDirection ) ) ;
	MGS00_PlayerFxNormalize( &cameraDirection ) ;

	width = trail->width * ( 1.0F + ( float )trail->delay *
		MGS00_PLAYER_TRAIL_WIDTH_RATE * MGS00_PlayerFxRandomUnit() ) ;
	MGS00_PlayerFxScale( &cameraDirection, &cameraDirection,
		width + directionLength ) ;
	cameraPerpendicular.vx = -cameraDirection.vy ;
	cameraPerpendicular.vy = cameraDirection.vx ;
	cameraPerpendicular.vz = 0.0F ;
	cameraPerpendicular.vw = 1.0F ;
	MGS00_PlayerFxScale( &cameraPerpendicular, &cameraPerpendicular, width ) ;
	( void )cameraPosition ;

	if( trail->remaining > 0 ){
		MGS00_PlayerFxNormalize( &difference ) ;
		cyclicDirection.vx = difference.vy ;
		cyclicDirection.vy = difference.vz ;
		cyclicDirection.vz = difference.vx ;
		cyclicDirection.vw = 1.0F ;
		MGS00_PlayerFxCross( &basis0, &difference, &cyclicDirection ) ;
		MGS00_PlayerFxCross( &basis1, &difference, &basis0 ) ;
	}

	count = ( trail->remaining * MGS00_PLAYER_TRAIL_COUNT ) /
		MGS00_PLAYER_TRAIL_LIFE ;
	vertices = part->vertexBuf[ current ] ;
	scratch = nativeScratch ;
	scratch[ 0 ].vx = 0.0F ;
	scratch[ 0 ].vy = 0.0F ;
	scratch[ 0 ].vz = 0.0F ;
	scratch[ 0 ].vw = 1.0F ;

	for( i = 0 ; i < count ; i++ ){
		angle = MGS00_PlayerFxRandomSigned() * MGS00_PLAYER_TRAIL_PI ;
		radius = width * MGS00_PlayerFxRandomUnit() ;
		foldedAngle = angle ;
		if( fabsf( angle ) > MGS00_PLAYER_TRAIL_HALF_PI ){
			if( angle < 0.0F ){
				foldedAngle = fabsf( angle ) -
					MGS00_PLAYER_TRAIL_PI ;
			}else{
				foldedAngle = MGS00_PLAYER_TRAIL_PI - angle ;
			}
		}
		factor = radius * MGS00_PlayerFxSine( foldedAngle ) ;
		MGS00_PlayerFxScale( &offset0, &basis1, factor ) ;

		if( angle < 0.0F ){
			oppositeAngle = MGS00_PLAYER_TRAIL_PI + angle ;
		}else{
			oppositeAngle = MGS00_PLAYER_TRAIL_PI - angle ;
		}
		factor = radius * MGS00_PlayerFxSine( oppositeAngle ) ;
		MGS00_PlayerFxScale( &offset1, &basis0, factor ) ;
		MGS00_PlayerFxAdd( &scratch[ 0 ], &offset0, &offset1 ) ;
		MGS00_PlayerFxAdd( &scratch[ 0 ], &scratch[ 0 ], trail->position ) ;

		factor = width * MGS00_PLAYER_TRAIL_NEAR_SCALE *
			MGS00_PlayerFxRandomUnit() ;
		MGS00_PlayerFxScale( &nearOffset, &difference, factor ) ;
		MGS00_PlayerFxSubtract( &scratch[ 1 ], &scratch[ 0 ], &nearOffset ) ;

		factor = width * MGS00_PLAYER_TRAIL_FAR_SCALE *
			( MGS00_PlayerFxRandomUnit() * 0.5F + 0.5F ) ;
		MGS00_PlayerFxScale( &farOffset, &difference, factor ) ;
		MGS00_PlayerFxSubtract( &scratch[ 1 ], &scratch[ 0 ], &farOffset ) ;

		CAM_ComputeFacingNormal( 3.0F, &cameraPerpendicular,
			&scratch[ 0 ], &scratch[ 1 ] ) ;
		facingNormal = cameraPerpendicular ;
		MGS00_PlayerFxAdd( vertices++, &scratch[ 0 ], &facingNormal ) ;
		MGS00_PlayerFxSubtract( vertices++, &scratch[ 0 ], &facingNormal ) ;
		MGS00_PlayerFxAdd( vertices++, &scratch[ 1 ], &facingNormal ) ;
		MGS00_PlayerFxSubtract( vertices++, &scratch[ 1 ], &facingNormal ) ;
	}

	for( ; i < MGS00_PLAYER_TRAIL_COUNT ; i++ ){
		*vertices++ = scratch[ 0 ] ;
		*vertices++ = scratch[ 0 ] ;
		*vertices++ = scratch[ 0 ] ;
		*vertices++ = scratch[ 0 ] ;
	}
	if( trail->remaining <= 0 ){
		part->flags |= MGS00_PLAYER_TRAIL_HIDE ;
	}
	trail->previousPosition = *trail->position ;
}

int MGS00_PlayerTrailInit( MGS00_PLAYER_TRAIL *trail,
	FVECTOR *position, int *colorSource, int *active,
	float width )
{
	MGS00_PLAYER_TRAIL_ATTRIBUTE	*attribute ;
	MGS00_PLAYER_TRAIL_ATTRIBUTE	*attributes ;
	GS_MESH_PART			*part ;
	DG_TEX				*texture ;
	u_long64			packetWord ;
	int				u0, v0, u1, v1 ;
	int				i, row, column ;
	MGS00_PLAYER_TRAIL_ATTRIBUTE	nativeAttributes[
		MGS00_PLAYER_TRAIL_VERTEX_COUNT ] ;

	trail->position = position ;
	trail->colorSource = colorSource ;
	trail->width = width ;
	trail->active = active ;
	part = GS_CreateMeshPartSimple( 0x000b0002,
		MGS00_PLAYER_TRAIL_VERTEX_COUNT ) ;
	if( part != NULL ){
		TEX_AcquireTexturePage( part, 0 ) ;
	}
	trail->part = part ;
	part->flags |= MGS00_PLAYER_TRAIL_HIDE ;

	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			part->local.m[ row ][ column ] = 0.0F ;
		}
		part->local.m[ row ][ row ] = 1.0F ;
	}
	texture = DG_GetTexture( STR_Strcode(
		( u_char const * )"banno01_alp" ) ) ;
	TEX_BindMeshTexture( part, texture ) ;
	part->flags |= MGS00_PLAYER_TRAIL_TEXTURED ;
	memcpy( &part->sortPoint,
		part->vertexBuf[ MGS00_PlayerFxBufferIndex( part ) ], 16 ) ;
	trail->delay = 0 ;
	trail->distanceSquared = 0.0F ;
	trail->previousPosition = *position ;

	attributes = nativeAttributes ;
	u0 = MGS00_PlayerFxFloatToInt( texture->u_offset * 4096.0F ) ;
	v0 = MGS00_PlayerFxFloatToInt( texture->v_offset * 4096.0F ) ;
	u1 = MGS00_PlayerFxFloatToInt(
		( texture->u_scale + texture->u_offset ) * 4096.0F ) ;
	v1 = MGS00_PlayerFxFloatToInt(
		( texture->v_scale + texture->v_offset ) * 4096.0F ) ;
	attribute = attributes ;
	for( i = 0 ; i < MGS00_PLAYER_TRAIL_COUNT ; i++ ){
#define SET_TRAIL_ATTRIBUTE( _u, _v, _adc ) \
		attribute->r = 40 ; attribute->g = 40 ; \
		attribute->b = 40 ; attribute->a = 128 ; \
		attribute->u = ( short )( _u ) ; \
		attribute->v = ( short )( _v ) ; \
		attribute->q = 4096 ; attribute->adc = ( short )( _adc ) ; \
		attribute++
		SET_TRAIL_ATTRIBUTE( u0, v0, -28673 ) ;
		SET_TRAIL_ATTRIBUTE( u0, v1, -28673 ) ;
		SET_TRAIL_ATTRIBUTE( u1, v0, 4095 ) ;
		SET_TRAIL_ATTRIBUTE( u1, v1, 4095 ) ;
#undef SET_TRAIL_ATTRIBUTE
	}
	packetWord = 72 ;
	memcpy( &part->texture.alpha.data,
		&packetWord,
		sizeof( packetWord ) ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attributes,
		MGS00_PLAYER_TRAIL_STREAM_STRIDE,
		MGS00_PLAYER_TRAIL_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attributes,
		MGS00_PLAYER_TRAIL_STREAM_STRIDE,
		MGS00_PLAYER_TRAIL_VERTEX_COUNT ) ;
	trail->remaining = 0 ;
	return 0 ;
}

u_long MGS00_PlayerTrailCreate( FVECTOR *position, int *colorSource,
	int *active, float width )
{
	MGS00_PLAYER_TRAIL	*trail ;
	u_long			handle ;
	float			available ;
	float			total ;

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;

	trail = ( MGS00_PLAYER_TRAIL * )MEM_Alloc(
		sizeof( MGS00_PLAYER_TRAIL ), 2, 16 ) ;
	if( trail != NULL ) MGS00_PlayerTrailConstruct( trail ) ;
	if( trail == NULL ) return 0 ;

	handle = ACT_CreateNode( trail, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &trail->actor ) ;
		return 0 ;
	}
	if( MGS00_PlayerTrailInit( trail, position, colorSource, active,
		width ) < 0 ){
		ACT_DestroyNode( &trail->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void player_blade_transform_direction( FVECTOR *result,
	FMATRIX const *matrix, FVECTOR const *vector )
{
	result->vx = matrix->m[ 0 ][ 0 ] * vector->vx +
		matrix->m[ 1 ][ 0 ] * vector->vy +
		matrix->m[ 2 ][ 0 ] * vector->vz ;
	result->vy = matrix->m[ 0 ][ 1 ] * vector->vx +
		matrix->m[ 1 ][ 1 ] * vector->vy +
		matrix->m[ 2 ][ 1 ] * vector->vz ;
	result->vz = matrix->m[ 0 ][ 2 ] * vector->vx +
		matrix->m[ 1 ][ 2 ] * vector->vy +
		matrix->m[ 2 ][ 2 ] * vector->vz ;
	result->vw = matrix->m[ 0 ][ 3 ] * vector->vx +
		matrix->m[ 1 ][ 3 ] * vector->vy +
		matrix->m[ 2 ][ 3 ] * vector->vz ;
}

void MGS00_PlayerBladeBuildMesh( GS_MESH_PART *part,
	float const *samples )
{
	MGS00_PLAYER_BLADE_ATTRIBUTE	*attribute ;
	FVECTOR				*control ;
	FVECTOR				*vertex ;
	FVECTOR				normal ;
	float				alphaRate ;
	float				alpha ;
	int				alphaIndex ;
	int				buffer ;
	int				curve ;
	int				i ;
	FVECTOR				*curveScratch ;

	curveScratch = mgs00_blade_curve_scratch ;

	buffer = 1 - MGS00_PlayerFxBufferIndex( part ) ;
	MGS00_PlayerFxSetBufferIndex( part, buffer ) ;
	vertex = part->vertexBuf[ buffer ] ;
	attribute = ( MGS00_PLAYER_BLADE_ATTRIBUTE * )
		part->attributeBuf[ buffer ] ;
	control = curveScratch ;

	for( curve = 0 ; curve < MGS00_PLAYER_BLADE_CURVE_COUNT ; curve++ ){
		CAM_ComputeFacingNormal( MGS00_PLAYER_BLADE_WIDTH, &normal,
			&control[ 1 ], &control[ 0 ] ) ;
		MGS00_PlayerFxAdd( &vertex[ 0 ], &control[ 0 ], &normal ) ;
		MGS00_PlayerFxSubtract( &vertex[ 1 ], &control[ 0 ], &normal ) ;
		alpha = samples[ 0 ] ;
		attribute[ 0 ].a = ( short )( int )alpha ;
		attribute[ 1 ].a = ( short )( int )alpha ;
		vertex += 2 ;
		attribute += 2 ;

		for( i = 1 ; i < MGS00_PLAYER_BLADE_POINT_COUNT ; i++ ){
			alphaRate = ( float )i * 7.0F / 15.0F ;
			alphaIndex = ( int )alphaRate ;
			alpha = samples[ alphaIndex ] +
				( samples[ alphaIndex + 1 ] -
				  samples[ alphaIndex ] ) *
				( alphaRate - ( float )alphaIndex ) ;
			CAM_ComputeFacingNormal( MGS00_PLAYER_BLADE_WIDTH,
				&normal, &control[ i ], &control[ i - 1 ] ) ;
			MGS00_PlayerFxAdd( &vertex[ 0 ], &control[ i ], &normal ) ;
			MGS00_PlayerFxSubtract( &vertex[ 1 ], &control[ i ], &normal ) ;
			attribute[ 0 ].a = ( short )( int )alpha ;
			attribute[ 1 ].a = ( short )( int )alpha ;
			vertex += 2 ;
			attribute += 2 ;
		}
		control += MGS00_PLAYER_BLADE_POINT_COUNT ;
	}
}

void MGS00_PlayerBladeReleasePart(
	MGS00_PLAYER_BLADE *blade )
{
	if( blade->part != NULL ){
		TEX_ReleaseTexturePage( blade->part ) ;
		GS_FreeMeshPart( blade->part ) ;
	}
}

void MGS00_PlayerBladeDestruct( MGS00_PLAYER_BLADE *blade,
	u_long flags )
{
	blade->actor.vtable = &MGS00_PlayerBladeMethodTable ;
	MGS00_PlayerBladeReleasePart( blade ) ;
	ACT_ReleaseNode( &blade->actor, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		if( ( blade->actor.flags & ACT_NODE_STATIC ) == 0 ){
			MEM_Free( blade ) ;
		}
	}
}

void MGS00_PlayerBladeUpdate(
	MGS00_PLAYER_BLADE *blade )
{
	FVECTOR	transformed[ MGS00_PLAYER_BLADE_CURVE_COUNT ] ;
	FVECTOR	direction ;
	FVECTOR	difference ;
	FVECTOR	*control ;
	FVECTOR	*velocity ;
	FVECTOR	*curveScratch ;
	float	length ;
	float	rate ;
	int	activeSample ;
	int	curve ;
	int	i ;

	if( blade->flags & MGS00_PLAYER_BLADE_SUSPEND ) return ;

	for( curve = 0 ; curve < MGS00_PLAYER_BLADE_CURVE_COUNT ; curve++ ){
		control = blade->control[ curve ] ;
		velocity = blade->velocity[ curve ] ;
		MGS00_ApplyMatrix( &transformed[ curve ],
			blade->matrix, &blade->attachment[ curve ] ) ;
		player_blade_transform_direction( &direction, blade->matrix,
			&blade->attachment[ curve ] ) ;
		MGS00_PlayerFxSubtract( &difference, &transformed[ curve ],
			&control[ 0 ] ) ;
		control[ 0 ] = transformed[ curve ] ;
		length = sqrtf( MGS00_PlayerFxDot( &difference, &difference ) ) ;
		MGS00_PlayerFxScale( &difference, &difference,
			MGS00_PLAYER_BLADE_POSITION_RATE ) ;
		MGS00_PlayerFxScale( &direction, &direction,
			MGS00_PLAYER_BLADE_MATRIX_RATE ) ;
		MGS00_PlayerFxAdd( &direction, &direction, &difference ) ;
		MGS00_PlayerFxScale( &velocity[ 0 ], &direction,
			length * MGS00_PLAYER_BLADE_LENGTH_RATE ) ;

		for( i = 1 ; i < MGS00_PLAYER_BLADE_CONTROL_COUNT ; i++ ){
			MGS00_PlayerFxAdd( &control[ i ], &control[ i ],
				&velocity[ i ] ) ;
			MGS00_PlayerFxSubtract( &difference, &control[ i - 1 ],
				&control[ i ] ) ;
			MGS00_PlayerFxScale( &difference, &difference,
				MGS00_PLAYER_BLADE_CHAIN_RATE ) ;
			rate = ( 1.0F - ( ( float )i / 7.0F ) *
				( ( float )i / 7.0F ) ) *
				MGS00_PLAYER_BLADE_CURVE_RATE ;
			AN_VecLerp( rate, &velocity[ i ], &velocity[ i - 1 ],
				&velocity[ i ] ) ;
			AN_VecLerp( rate, &velocity[ i ], &difference,
				&velocity[ i ] ) ;
		}
	}

	if( blade->flags & MGS00_PLAYER_BLADE_IDLE ){
		if( *blade->source != 0.0F ){
			blade->flags |= MGS00_PLAYER_BLADE_RESET ;
			blade->flags &= ~MGS00_PLAYER_BLADE_IDLE ;
			blade->part->flags &= ~MGS00_PLAYER_BLADE_HIDE ;
		}
	}
	if( blade->flags & MGS00_PLAYER_BLADE_RESET ){
		for( curve = 0 ; curve < MGS00_PLAYER_BLADE_CURVE_COUNT ;
		     curve++ ){
			for( i = 1 ; i < MGS00_PLAYER_BLADE_CONTROL_COUNT ; i++ ){
				blade->control[ curve ][ i ] = transformed[ curve ] ;
				blade->velocity[ curve ][ i ].vx = 0.0F ;
				blade->velocity[ curve ][ i ].vy = 0.0F ;
				blade->velocity[ curve ][ i ].vz = 0.0F ;
				blade->velocity[ curve ][ i ].vw = 0.0F ;
			}
		}
		blade->flags &= ~MGS00_PLAYER_BLADE_RESET ;
	}

	if( ( blade->flags & MGS00_PLAYER_BLADE_IDLE ) == 0 ){
		activeSample = 0 ;
		for( i = MGS00_PLAYER_BLADE_SAMPLE_COUNT - 1 ; i > 0 ; i-- ){
			blade->samples[ i ] = blade->samples[ i - 1 ] ;
			if( blade->samples[ i ] != 0.0F ) activeSample = 1 ;
		}
		blade->samples[ 0 ] = *blade->source ;
		if( ( int )blade->samples[ 0 ] == 0 && activeSample == 0 ){
			blade->flags |= MGS00_PLAYER_BLADE_IDLE ;
			blade->part->flags |= MGS00_PLAYER_BLADE_HIDE ;
		}
	}

	curveScratch = mgs00_blade_curve_scratch ;
	for( curve = 0 ; curve < MGS00_PLAYER_BLADE_CURVE_COUNT ; curve++ ){
		MGS00_LoadBezier6( blade->control[ curve ] ) ;
		for( i = 0 ; i < MGS00_PLAYER_BLADE_POINT_COUNT ; i++ ){
			MGS00_EvaluateBezier6( curveScratch++,
				( float )i / 15.0F ) ;
		}
	}
	MGS00_PlayerBladeBuildMesh( blade->part, blade->samples ) ;
	if( GS_CharacterSkinActive() ) blade->part->flags |= MGS00_PLAYER_BLADE_HIDE ;
}

void MGS00_PlayerBladeInitStreams( GS_MESH_PART *part,
	DG_TEX const *texture, u_int color )
{
	MGS00_PLAYER_BLADE_ATTRIBUTE	*attribute ;
	MGS00_PLAYER_BLADE_ATTRIBUTE	*attributes ;
	FVECTOR				*position ;
	FVECTOR				*positions ;
	int				u, v0, v1 ;
	int				curve ;
	int				i ;
	positions = mgs00_blade_vertex_scratch ;
	attributes = mgs00_blade_attribute_scratch ;

	v0 = ( int )( texture->v_offset * 4096.0F ) ;
	v1 = ( int )( ( texture->v_scale + texture->v_offset ) * 4096.0F ) ;
	position = positions ;
	attribute = attributes ;
	for( curve = 0 ; curve < MGS00_PLAYER_BLADE_CURVE_COUNT ; curve++ ){
		for( i = 0 ; i < MGS00_PLAYER_BLADE_POINT_COUNT ; i++ ){
			u = ( int )( ( ( ( float )i / 15.0F ) *
				texture->u_scale + texture->u_offset ) * 4096.0F ) ;
			position[ 0 ].vx = 0.0F ;
			position[ 0 ].vy = 0.0F ;
			position[ 0 ].vz = 0.0F ;
			position[ 0 ].vw = 0.0F ;
			position[ 1 ] = position[ 0 ] ;

#define SET_BLADE_ATTRIBUTE( _v, _adc ) \
			attribute->r = ( short )( color & 0xff ) ; \
			attribute->g = ( short )( ( color >> 8 ) & 0xff ) ; \
			attribute->b = ( short )( ( color >> 16 ) & 0xff ) ; \
			attribute->a = 0 ; attribute->u = ( short )u ; \
			attribute->v = ( short )( _v ) ; attribute->q = 4096 ; \
			attribute->adc = ( short )( _adc ) ; attribute++
			SET_BLADE_ATTRIBUTE( v0, i == 0 ? -28673 : 4095 ) ;
			SET_BLADE_ATTRIBUTE( v1, i == 0 ? -28673 : 4095 ) ;
#undef SET_BLADE_ATTRIBUTE
			position += 2 ;
		}
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], positions,
		MGS00_PLAYER_BLADE_STREAM_STRIDE,
		MGS00_PLAYER_BLADE_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], positions,
		MGS00_PLAYER_BLADE_STREAM_STRIDE,
		MGS00_PLAYER_BLADE_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attributes,
		MGS00_PLAYER_BLADE_STREAM_STRIDE,
		MGS00_PLAYER_BLADE_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attributes,
		MGS00_PLAYER_BLADE_STREAM_STRIDE,
		MGS00_PLAYER_BLADE_VERTEX_COUNT ) ;
}

int MGS00_PlayerBladeInit( MGS00_PLAYER_BLADE *blade, FMATRIX *matrix,
	FVECTOR const *attachment, u_int color,
	float *source )
{
	DG_TEX		*texture ;
	u_long64	packetWord ;
	FVECTOR		transformed ;
	int		curve ;
	int		i ;

	blade->source = source ;
	blade->matrix = matrix ;
	blade->part = NULL ;
	texture = DG_GetTexture( STR_Strcode(
		( u_char const * )"banno01_alp" ) ) ;
	blade->part = GS_CreateMeshPart( 0x000b0002,
		MGS00_PLAYER_BLADE_CURVE_COUNT,
		MGS00_PLAYER_BLADE_POINT_COUNT * 2 ) ;
	if( blade->part != NULL ){
		TEX_AcquireTexturePage( blade->part, 0 ) ;
	}
	if( blade->part == NULL ) return -1 ;

	TEX_BindMeshTexture( blade->part, texture ) ;
	packetWord = MGS00_PLAYER_BLADE_PACKET_WORD ;
	memcpy( &blade->part->texture.alpha.data,
		&packetWord, sizeof( packetWord ) ) ;
	MGS00_PlayerBladeInitStreams( blade->part, texture, color ) ;

	for( curve = 0 ; curve < MGS00_PLAYER_BLADE_CURVE_COUNT ; curve++ ){
		blade->attachment[ curve ] = attachment[ curve ] ;
		MGS00_ApplyMatrix( &transformed, matrix,
			&attachment[ curve ] ) ;
		for( i = 0 ; i < MGS00_PLAYER_BLADE_CONTROL_COUNT ; i++ ){
			blade->velocity[ curve ][ i ].vx = 0.0F ;
			blade->velocity[ curve ][ i ].vy = 0.0F ;
			blade->velocity[ curve ][ i ].vz = 0.0F ;
			blade->velocity[ curve ][ i ].vw = 0.0F ;
			blade->control[ curve ][ i ] = transformed ;
		}
	}
	for( i = 0 ; i < MGS00_PLAYER_BLADE_SAMPLE_COUNT ; i++ ){
		blade->samples[ i ] = 0.0F ;
	}
	return 0 ;
}

u_long MGS00_PlayerBladeCreate( FMATRIX *matrix,
	FVECTOR const *attachment, u_int color,
	float *source )
{
	MGS00_PLAYER_BLADE	*blade ;
	u_long			handle ;

	blade = ( MGS00_PLAYER_BLADE * )MEM_Alloc(
		sizeof( MGS00_PLAYER_BLADE ), 2, 16 ) ;
	if( blade != NULL ) MGS00_PlayerBladeConstruct( blade ) ;
	if( blade == NULL ) return 0 ;

	handle = ACT_CreateNode( blade, 6, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &blade->actor ) ;
		return 0 ;
	}
	if( MGS00_PlayerBladeInit( blade, matrix, attachment, color,
		source ) < 0 ){
		ACT_DestroyNode( &blade->actor ) ;
		return 0 ;
	}
	return handle ;
}

void MGS00_PlayerChainRibbonBuildAlternate( GS_MESH_PART *part,
	float width, FVECTOR const *point, u_int color )
{
	MGS00_PLAYER_BLADE_ATTRIBUTE	*attribute ;
	FVECTOR				*position ;
	FVECTOR				normal ;
	float				fade ;
	int				buffer ;
	int				i ;
	short				r, g, b ;

	buffer = 1 - MGS00_PlayerFxBufferIndex( part ) ;
	MGS00_PlayerFxSetBufferIndex( part, buffer ) ;
	position = part->vertexBuf[ buffer ] ;
	attribute = ( MGS00_PLAYER_BLADE_ATTRIBUTE * )
		part->attributeBuf[ buffer ] ;
	fade = 1.0F - MGS00_PlayerWork->chainFade ;
	r = ( short )( ( int )( fade * ( float )( color & 0xff ) ) +
		MGS00_PLAYER_CHAIN_COLOR_BIAS ) ;
	g = ( short )( ( int )( fade * ( float )( ( color >> 8 ) & 0xff ) ) +
		MGS00_PLAYER_CHAIN_COLOR_BIAS ) ;
	b = ( short )( ( int )( fade * ( float )( ( color >> 16 ) & 0xff ) ) +
		MGS00_PLAYER_CHAIN_COLOR_BIAS ) ;

	CAM_ComputeFacingNormal( width, &normal,
		( FVECTOR * )&point[ 0 ], ( FVECTOR * )&point[ 1 ] ) ;
	MGS00_PlayerFxAdd( &position[ 0 ], &point[ 0 ], &normal ) ;
	MGS00_PlayerFxSubtract( &position[ 1 ], &point[ 0 ], &normal ) ;
	attribute[ 0 ].r = attribute[ 1 ].r = r ;
	attribute[ 0 ].g = attribute[ 1 ].g = g ;
	attribute[ 0 ].b = attribute[ 1 ].b = b ;
	position += 2 ;
	attribute += 2 ;
	for( i = 1 ; i < MGS00_PLAYER_CHAIN_SEGMENT_COUNT ; i++ ){
		CAM_ComputeFacingNormal( width, &normal,
			( FVECTOR * )&point[ i - 1 ],
			( FVECTOR * )&point[ i ] ) ;
		MGS00_PlayerFxAdd( &position[ 0 ], &point[ i ], &normal ) ;
		MGS00_PlayerFxSubtract( &position[ 1 ], &point[ i ], &normal ) ;
		attribute[ 0 ].r = attribute[ 1 ].r = r ;
		attribute[ 0 ].g = attribute[ 1 ].g = g ;
		attribute[ 0 ].b = attribute[ 1 ].b = b ;
		position += 2 ;
		attribute += 2 ;
	}
	CAM_ComputeFacingNormal( width, &normal,
		( FVECTOR * )&point[ MGS00_PLAYER_CHAIN_SEGMENT_COUNT - 1 ],
		( FVECTOR * )&point[ MGS00_PLAYER_CHAIN_SEGMENT_COUNT ] ) ;
	MGS00_PlayerFxAdd( &position[ 0 ],
		&point[ MGS00_PLAYER_CHAIN_SEGMENT_COUNT ], &normal ) ;
	MGS00_PlayerFxSubtract( &position[ 1 ],
		&point[ MGS00_PLAYER_CHAIN_SEGMENT_COUNT ], &normal ) ;
	attribute[ 0 ].r = attribute[ 1 ].r = r ;
	attribute[ 0 ].g = attribute[ 1 ].g = g ;
	attribute[ 0 ].b = attribute[ 1 ].b = b ;
}

void MGS00_PlayerChainRibbonBuild( GS_MESH_PART *part,
	float width, FVECTOR const *point )
{
	FVECTOR	*position ;
	FVECTOR	normal ;
	int	buffer ;
	int	i ;

	buffer = 1 - MGS00_PlayerFxBufferIndex( part ) ;
	MGS00_PlayerFxSetBufferIndex( part, buffer ) ;
	position = part->vertexBuf[ buffer ] ;
	CAM_ComputeFacingNormal( width, &normal,
		( FVECTOR * )&point[ 0 ], ( FVECTOR * )&point[ 1 ] ) ;
	MGS00_PlayerFxAdd( &position[ 0 ], &point[ 0 ], &normal ) ;
	MGS00_PlayerFxSubtract( &position[ 1 ], &point[ 0 ], &normal ) ;
	position += 2 ;
	for( i = 1 ; i < MGS00_PLAYER_CHAIN_SEGMENT_COUNT ; i++ ){
		CAM_ComputeFacingNormal( width, &normal,
			( FVECTOR * )&point[ i - 1 ],
			( FVECTOR * )&point[ i ] ) ;
		MGS00_PlayerFxAdd( &position[ 0 ], &point[ i ], &normal ) ;
		MGS00_PlayerFxSubtract( &position[ 1 ], &point[ i ], &normal ) ;
		position += 2 ;
	}
	CAM_ComputeFacingNormal( width, &normal,
		( FVECTOR * )&point[ MGS00_PLAYER_CHAIN_SEGMENT_COUNT - 1 ],
		( FVECTOR * )&point[ MGS00_PLAYER_CHAIN_SEGMENT_COUNT ] ) ;
	MGS00_PlayerFxAdd( &position[ 0 ],
		&point[ MGS00_PLAYER_CHAIN_SEGMENT_COUNT ], &normal ) ;
	MGS00_PlayerFxSubtract( &position[ 1 ],
		&point[ MGS00_PLAYER_CHAIN_SEGMENT_COUNT ], &normal ) ;
}

static float player_chain_length_squared( FVECTOR const *vector )
{
	return vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
}

static void player_chain_normalize( FVECTOR *vector )
{
	float lengthSquared ;

	lengthSquared = player_chain_length_squared( vector ) ;
	if( lengthSquared > MGS00_PLAYER_CHAIN_EPSILON ){
		MGS00_PlayerFxScale( vector, vector, 1.0F / sqrtf( lengthSquared ) ) ;
	}
}

static int player_chain_ribbon_trace_enabled( void )
{
	char const	*enabledText ;
	char const	*fromText ;
	char const	*toText ;
	u_int		from, to ;

	enabledText = GS_Environment( "GS_TRACE_CHAIN_RIBBON" ) ;
	if( enabledText == NULL ) return 0 ;
	fromText = GS_Environment( "GS_TRACE_CHAIN_RIBBON_FROM" ) ;
	toText = GS_Environment( "GS_TRACE_CHAIN_RIBBON_TO" ) ;
	from = fromText != NULL ? ( u_int )strtoul( fromText, NULL, 0 ) : 0 ;
	to = toText != NULL ? ( u_int )strtoul( toText, NULL, 0 ) : 180 ;
	return from <= ACT_FrameCount && ACT_FrameCount <= to ;
}

static void player_chain_ribbon_trace(
	MGS00_PLAYER_CHAIN_RIBBON const *ribbon, FVECTOR const *endpoint )
{
	FVECTOR delta0, delta1, segment ;
	float endpointMotion0, endpointMotion1, velocityLength, maximumVelocity ;
	float segmentLength, maximumStretch ;
	int i ;

	if( !player_chain_ribbon_trace_enabled() ) return ;
	MGS00_PlayerFxSubtract( &delta0, &endpoint[ 0 ], &ribbon->previousEndpoint[ 0 ] ) ;
	MGS00_PlayerFxSubtract( &delta1, &endpoint[ 1 ], &ribbon->previousEndpoint[ 1 ] ) ;
	endpointMotion0 = sqrtf( player_chain_length_squared( &delta0 ) ) ;
	endpointMotion1 = sqrtf( player_chain_length_squared( &delta1 ) ) ;
	maximumVelocity = 0.0F ;
	maximumStretch = 0.0F ;
	segmentLength = ribbon->length /
		( float )MGS00_PLAYER_CHAIN_SEGMENT_COUNT ;
	for( i = 0 ; i < MGS00_PLAYER_CHAIN_POINT_COUNT ; i++ ){
		velocityLength = sqrtf( player_chain_length_squared(
			&ribbon->velocity[ i ] ) ) ;
		if( maximumVelocity < velocityLength ){
			maximumVelocity = velocityLength ;
		}
		if( i != 0 ){
			MGS00_PlayerFxSubtract( &segment, &ribbon->point[ i ],
				&ribbon->point[ i - 1 ] ) ;
			velocityLength = sqrtf( player_chain_length_squared( &segment ) ) -
				segmentLength ;
			if( maximumStretch < velocityLength ) maximumStretch = velocityLength ;
		}
	}
	fprintf( stderr, "[chain-ribbon] frame=%u ribbon=%p matrices=%p,%p "
		"length=%g flags=%04x loose=%d motion=%g,%g maxvel=%g stretch=%g "
		"end0=(%g,%g,%g) end1=(%g,%g,%g) p4=(%g,%g,%g)\n",
		ACT_FrameCount, ( void const * )ribbon,
		( void const * )ribbon->matrix[ 0 ], ( void const * )ribbon->matrix[ 1 ],
		ribbon->length, ribbon->flags, ribbon->looseEndpoint,
		endpointMotion0, endpointMotion1, maximumVelocity, maximumStretch,
		endpoint[ 0 ].vx, endpoint[ 0 ].vy, endpoint[ 0 ].vz,
		endpoint[ 1 ].vx, endpoint[ 1 ].vy, endpoint[ 1 ].vz,
		ribbon->point[ 4 ].vx, ribbon->point[ 4 ].vy,
		ribbon->point[ 4 ].vz ) ;
}

int MGS00_PlayerChainRibbonSolve( float length, FVECTOR *point,
	FVECTOR *velocity, FVECTOR const *endpoint,
	FVECTOR const *previousEndpoint )
{
	FVECTOR	candidate[ MGS00_PLAYER_CHAIN_POINT_COUNT ] ;
	FVECTOR	endpointMotion[ 2 ] ;
	FVECTOR	force ;
	FVECTOR	correction ;
	float	endpointMotionLength[ 2 ] ;
	float	segmentLength ;
	float	rate ;
	int	i ;

	MGS00_PlayerFxSubtract( &force, &endpoint[ 0 ], &endpoint[ 1 ] ) ;
	if( length * length < player_chain_length_squared( &force ) ){
		point[ 0 ] = endpoint[ 0 ] ;
		point[ MGS00_PLAYER_CHAIN_SEGMENT_COUNT ] = endpoint[ 1 ] ;
		for( i = 1 ; i < MGS00_PLAYER_CHAIN_SEGMENT_COUNT ; i++ ){
			rate = ( float )i /
				( float )MGS00_PLAYER_CHAIN_SEGMENT_COUNT ;
			AN_VecLerp( rate, &point[ i ],
				( FVECTOR * )&endpoint[ 1 ],
				( FVECTOR * )&endpoint[ 0 ] ) ;
			velocity[ i ].vx = 0.0F ;
			velocity[ i ].vy = 0.0F ;
			velocity[ i ].vz = 0.0F ;
			velocity[ i ].vw = 0.0F ;
		}
		return 1 ;
	}

	point[ 0 ] = endpoint[ 0 ] ;
	point[ MGS00_PLAYER_CHAIN_SEGMENT_COUNT ] = endpoint[ 1 ] ;
	candidate[ 0 ] = endpoint[ 0 ] ;
	candidate[ MGS00_PLAYER_CHAIN_SEGMENT_COUNT ] = endpoint[ 1 ] ;
	MGS00_PlayerFxSubtract( &endpointMotion[ 0 ], &endpoint[ 0 ],
		&previousEndpoint[ 0 ] ) ;
	MGS00_PlayerFxSubtract( &endpointMotion[ 1 ], &endpoint[ 1 ],
		&previousEndpoint[ 1 ] ) ;
	endpointMotionLength[ 0 ] = sqrtf(
		player_chain_length_squared( &endpointMotion[ 0 ] ) ) ;
	endpointMotionLength[ 1 ] = sqrtf(
		player_chain_length_squared( &endpointMotion[ 1 ] ) ) ;
	segmentLength = length / ( float )MGS00_PLAYER_CHAIN_SEGMENT_COUNT ;

	for( i = 1 ; i < MGS00_PLAYER_CHAIN_SEGMENT_COUNT ; i++ ){
		rate = ( float )i /
			( float )MGS00_PLAYER_CHAIN_SEGMENT_COUNT ;
		MGS00_PlayerFxSubtract( &force, &candidate[ i - 1 ], &point[ i ] ) ;
		player_chain_normalize( &force ) ;
		MGS00_PlayerFxScale( &force, &force,
			endpointMotionLength[ 0 ] * ( 1.0F - rate ) ) ;
		AN_VecLerp( MGS00_PLAYER_CHAIN_VELOCITY_RATE,
			&velocity[ i ], &force, &velocity[ i ] ) ;
		MGS00_PlayerFxAdd( &candidate[ i ], &point[ i ], &velocity[ i ] ) ;
		velocity[ i ].vy += MGS00_PLAYER_CHAIN_POINT_GRAVITY ;
		MGS00_PlayerFxSubtract( &force, &candidate[ i - 1 ], &candidate[ i ] ) ;
		if( segmentLength < sqrtf(
		    player_chain_length_squared( &force ) ) ){
			MGS00_PlayerFxSubtract( &force, &candidate[ i ],
				&candidate[ i - 1 ] ) ;
			player_chain_normalize( &force ) ;
			MGS00_PlayerFxScale( &force, &force, segmentLength ) ;
			MGS00_PlayerFxAdd( &candidate[ i ], &candidate[ i - 1 ], &force ) ;
			MGS00_PlayerFxSubtract( &correction, &candidate[ i ], &point[ i ] ) ;
			MGS00_PlayerFxScale( &correction, &correction,
				MGS00_PLAYER_CHAIN_SPRING ) ;
			MGS00_PlayerFxAdd( &velocity[ i ], &velocity[ i ], &correction ) ;
			MGS00_PlayerFxScale( &velocity[ i ], &velocity[ i ],
				MGS00_PLAYER_CHAIN_DAMPING ) ;
		}
		point[ i ] = candidate[ i ] ;
	}

	for( i = MGS00_PLAYER_CHAIN_SEGMENT_COUNT - 1 ; i > 0 ; i-- ){
		rate = ( float )i /
			( float )MGS00_PLAYER_CHAIN_SEGMENT_COUNT ;
		MGS00_PlayerFxSubtract( &force, &candidate[ i + 1 ], &point[ i ] ) ;
		player_chain_normalize( &force ) ;
		MGS00_PlayerFxScale( &force, &force,
			endpointMotionLength[ 1 ] * rate ) ;
		AN_VecLerp( MGS00_PLAYER_CHAIN_VELOCITY_RATE,
			&velocity[ i ], &force, &velocity[ i ] ) ;
		MGS00_PlayerFxAdd( &candidate[ i ], &point[ i ], &velocity[ i ] ) ;
		velocity[ i ].vy += MGS00_PLAYER_CHAIN_POINT_GRAVITY ;
		MGS00_PlayerFxSubtract( &force, &candidate[ i + 1 ], &candidate[ i ] ) ;
		if( segmentLength < sqrtf(
		    player_chain_length_squared( &force ) ) ){
			MGS00_PlayerFxSubtract( &force, &candidate[ i ],
				&candidate[ i + 1 ] ) ;
			player_chain_normalize( &force ) ;
			MGS00_PlayerFxScale( &force, &force, segmentLength ) ;
			MGS00_PlayerFxAdd( &candidate[ i ], &candidate[ i + 1 ], &force ) ;
			MGS00_PlayerFxSubtract( &correction, &candidate[ i ], &point[ i ] ) ;
			MGS00_PlayerFxScale( &correction, &correction,
				MGS00_PLAYER_CHAIN_SPRING ) ;
			MGS00_PlayerFxAdd( &velocity[ i ], &velocity[ i ], &correction ) ;
			MGS00_PlayerFxScale( &velocity[ i ], &velocity[ i ],
				MGS00_PLAYER_CHAIN_DAMPING ) ;
		}
		point[ i ] = candidate[ i ] ;
	}
	return 0 ;
}

void MGS00_PlayerChainRibbonUpdate(
	MGS00_PLAYER_CHAIN_RIBBON *ribbon )
{
	FVECTOR	endpoint[ 2 ] ;
	FVECTOR	direction ;
	FVECTOR	correction ;
	FVECTOR	*point ;
	FVECTOR	*velocity ;
	float	maximumLength ;
	int	loose ;
	int	fixed ;

	MGS00_ApplyMatrix( &endpoint[ 0 ], ribbon->matrix[ 0 ],
		&ribbon->localEndpoint[ 0 ] ) ;
	MGS00_ApplyMatrix( &endpoint[ 1 ], ribbon->matrix[ 1 ],
		&ribbon->localEndpoint[ 1 ] ) ;
	if( ribbon->flags & MGS00_PLAYER_CHAIN_ACTIVE ){
		loose = ribbon->looseEndpoint ;
		fixed = 1 - loose ;
		point = &ribbon->point[ loose *
			MGS00_PLAYER_CHAIN_SEGMENT_COUNT ] ;
		velocity = &ribbon->velocity[ loose *
			MGS00_PLAYER_CHAIN_SEGMENT_COUNT ] ;
		MGS00_PlayerFxAdd( point, point, velocity ) ;
		velocity->vy += MGS00_PLAYER_CHAIN_ENDPOINT_GRAVITY ;
		endpoint[ loose ] = *point ;
		MGS00_PlayerFxSubtract( &direction, &endpoint[ 0 ], &endpoint[ 1 ] ) ;
		maximumLength = ribbon->length - MGS00_PLAYER_CHAIN_HIDE_LENGTH ;
		if( maximumLength * maximumLength <
		    player_chain_length_squared( &direction ) ){
			MGS00_PlayerFxSubtract( &direction, &endpoint[ loose ],
				&endpoint[ fixed ] ) ;
			player_chain_normalize( &direction ) ;
			MGS00_PlayerFxScale( &direction, &direction, maximumLength ) ;
			MGS00_PlayerFxAdd( &endpoint[ loose ], &endpoint[ fixed ],
				&direction ) ;
			MGS00_PlayerFxSubtract( &correction, &endpoint[ fixed ],
				&endpoint[ loose ] ) ;
			MGS00_PlayerFxScale( &correction, &correction,
				MGS00_PLAYER_CHAIN_ENDPOINT_SPRING ) ;
			MGS00_PlayerFxAdd( velocity, velocity, &correction ) ;
			MGS00_PlayerFxScale( velocity, velocity,
				MGS00_PLAYER_CHAIN_ENDPOINT_DAMPING ) ;
		}
	}
	if( MGS00_PlayerChainRibbonSolve( ribbon->length, ribbon->point,
	    ribbon->velocity, endpoint, ribbon->previousEndpoint ) != 0 &&
	    ( ribbon->flags & MGS00_PLAYER_CHAIN_LOCKED ) == 0 ){
		ribbon->flags |= MGS00_PLAYER_CHAIN_ACTIVE ;
	}
	if( ribbon->flags & MGS00_PLAYER_CHAIN_ALTERNATE_DRAW ){
		MGS00_PlayerChainRibbonBuildAlternate( ribbon->part,
			ribbon->width, ribbon->point, 0x80646464U ) ;
	}else{
		MGS00_PlayerChainRibbonBuild( ribbon->part,
			ribbon->width, ribbon->point ) ;
	}
	player_chain_ribbon_trace( ribbon, endpoint ) ;
	ribbon->previousEndpoint[ 0 ] = endpoint[ 0 ] ;
	ribbon->previousEndpoint[ 1 ] = endpoint[ 1 ] ;
}

void MGS00_PlayerChainRibbonReleasePart(
	MGS00_PLAYER_CHAIN_RIBBON *ribbon )
{
	if( ribbon->part != NULL ){
		TEX_ReleaseTexturePage( ribbon->part ) ;
		GS_FreeMeshPart( ribbon->part ) ;
	}
}

void MGS00_PlayerChainRibbonDestruct( MGS00_PLAYER_CHAIN_RIBBON *ribbon,
	u_long flags )
{
	ribbon->actor.vtable = &MGS00_PlayerChainRibbonMethodTable ;
	MGS00_PlayerChainRibbonReleasePart( ribbon ) ;
	ACT_ReleaseNode( &ribbon->actor, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		if( ( ribbon->actor.flags & ACT_NODE_STATIC ) == 0 ){
			MEM_Free( ribbon ) ;
		}
	}
}

static void player_chain_ribbon_init_streams( GS_MESH_PART *part,
	DG_TEX const *texture, u_int color, int alternate )
{
	MGS00_PLAYER_BLADE_ATTRIBUTE	*attribute ;
	MGS00_PLAYER_BLADE_ATTRIBUTE	*attributes ;
	FVECTOR				*positions ;
	float				uRate ;
	float				vRate ;
	float				randomRate ;
	u_int				seedBits ;
	int				u0, u1, v ;
	int				i ;
	short				r, g, b, a ;

	positions = mgs00_chain_ribbon_vertex_scratch ;
	attributes = mgs00_chain_ribbon_attribute_scratch ;
	r = ( short )( color & 0xff ) ;
	g = ( short )( ( color >> 8 ) & 0xff ) ;
	b = ( short )( ( color >> 16 ) & 0xff ) ;
	a = ( short )( color >> 24 ) ;
	attribute = attributes ;

	if( alternate ){
		u0 = ( int )( texture->u_offset *
			MGS00_PLAYER_CHAIN_TEX_SCALE ) ;
		u1 = ( int )( ( texture->u_scale + texture->u_offset ) *
			MGS00_PLAYER_CHAIN_TEX_SCALE ) ;
		for( i = 0 ; i < MGS00_PLAYER_CHAIN_POINT_COUNT ; i++ ){
			vRate = ( ( float )i * 0.5F - 2.0F ) *
				texture->v_scale + texture->v_offset ;
			v = ( int )( vRate * MGS00_PLAYER_CHAIN_TEX_SCALE ) ;
			positions[ i * 2 ].vx = 0.0F ;
			positions[ i * 2 ].vy = 0.0F ;
			positions[ i * 2 ].vz = 0.0F ;
			positions[ i * 2 ].vw = 0.0F ;
			positions[ i * 2 + 1 ] = positions[ i * 2 ] ;
#define SET_CHAIN_ALT_ATTRIBUTE( _u ) \
			attribute->r = r ; attribute->g = g ; \
			attribute->b = b ; attribute->a = a ; \
			attribute->u = ( short )( _u ) ; \
			attribute->v = ( short )v ; attribute->q = 4096 ; \
			attribute->adc = i == 0 ? -28673 : 4095 ; attribute++
			SET_CHAIN_ALT_ATTRIBUTE( u0 ) ;
			SET_CHAIN_ALT_ATTRIBUTE( u1 ) ;
#undef SET_CHAIN_ALT_ATTRIBUTE
		}
	}else{
		random_seed++ ;
		seedBits = ( random_seed & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
		memcpy( &randomRate, &seedBits, sizeof( randomRate ) ) ;
		randomRate = ( randomRate - 1.0F ) * 0.5F ;
		u0 = ( int )( ( randomRate * texture->v_scale +
			texture->v_offset ) * MGS00_PLAYER_CHAIN_TEX_SCALE ) ;
		u1 = ( int )( ( ( randomRate + 0.5F ) * texture->v_scale +
			texture->v_offset ) * MGS00_PLAYER_CHAIN_TEX_SCALE ) ;
		for( i = 0 ; i < MGS00_PLAYER_CHAIN_POINT_COUNT ; i++ ){
			uRate = ( float )i /
				( float )MGS00_PLAYER_CHAIN_SEGMENT_COUNT ;
			v = ( int )( ( uRate * texture->u_scale +
				texture->u_offset ) * MGS00_PLAYER_CHAIN_TEX_SCALE ) ;
			positions[ i * 2 ].vx = 0.0F ;
			positions[ i * 2 ].vy = 0.0F ;
			positions[ i * 2 ].vz = 0.0F ;
			positions[ i * 2 ].vw = 0.0F ;
			positions[ i * 2 + 1 ] = positions[ i * 2 ] ;
#define SET_CHAIN_ATTRIBUTE( _v ) \
			attribute->r = r ; attribute->g = g ; \
			attribute->b = b ; attribute->a = a ; \
			attribute->u = ( short )v ; \
			attribute->v = ( short )( _v ) ; attribute->q = 4096 ; \
			attribute->adc = i == 0 ? -28673 : 4095 ; attribute++
			SET_CHAIN_ATTRIBUTE( u0 ) ;
			SET_CHAIN_ATTRIBUTE( u1 ) ;
#undef SET_CHAIN_ATTRIBUTE
		}
	}

	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], positions,
		MGS00_PLAYER_CHAIN_STREAM_STRIDE, MGS00_PLAYER_CHAIN_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], positions,
		MGS00_PLAYER_CHAIN_STREAM_STRIDE, MGS00_PLAYER_CHAIN_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attributes,
		MGS00_PLAYER_CHAIN_STREAM_STRIDE, MGS00_PLAYER_CHAIN_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attributes,
		MGS00_PLAYER_CHAIN_STREAM_STRIDE, MGS00_PLAYER_CHAIN_VERTEX_COUNT ) ;
}

void MGS00_PlayerChainRibbonInitNormal( GS_MESH_PART *part,
	DG_TEX const *texture, FVECTOR const *point,
	u_int color )
{
	( void )point ;
	player_chain_ribbon_init_streams( part, texture, color, 0 ) ;
}

void MGS00_PlayerChainRibbonInitAlternate( GS_MESH_PART *part,
	DG_TEX const *texture, FVECTOR const *point,
	u_int color )
{
	( void )point ;
	player_chain_ribbon_init_streams( part, texture, color, 1 ) ;
}

int MGS00_PlayerChainRibbonInit( float length, float width,
	MGS00_PLAYER_CHAIN_RIBBON *ribbon, FMATRIX *matrix0,
	FVECTOR const *local0, FMATRIX *matrix1, FVECTOR const *local1,
	short looseEndpoint, u_int textureCode,
	u_short flags )
{
	DG_TEX		*texture ;
	u_long64	packetWord ;
	int		i ;

	ribbon->matrix[ 0 ] = matrix0 ;
	ribbon->matrix[ 1 ] = matrix1 ;
	ribbon->localEndpoint[ 0 ] = *local0 ;
	ribbon->localEndpoint[ 1 ] = *local1 ;
	ribbon->length = length ;
	ribbon->width = width ;
	ribbon->reserved1b0 = 10.0F ;
	ribbon->looseEndpoint = looseEndpoint ;
	ribbon->flags = flags ;
	texture = DG_GetTexture( textureCode ) ;
	ribbon->part = GS_CreateMeshPart( MGS00_PLAYER_CHAIN_MESH_FLAGS,
		1, MGS00_PLAYER_CHAIN_VERTEX_COUNT ) ;
	if( ribbon->part != NULL ){
		TEX_AcquireTexturePage( ribbon->part, 0 ) ;
	}
	if( ribbon->part == NULL ) return -1 ;

	TEX_BindMeshTexture( ribbon->part, texture ) ;
	packetWord = MGS00_PLAYER_CHAIN_PACKET_WORD ;
	memcpy( &ribbon->part->texture.alpha.data, &packetWord,
		sizeof( packetWord ) ) ;
	MGS00_ApplyMatrix( &ribbon->previousEndpoint[ 0 ],
		matrix0, local0 ) ;
	MGS00_ApplyMatrix( &ribbon->previousEndpoint[ 1 ],
		matrix1, local1 ) ;
	ribbon->point[ 0 ] = ribbon->previousEndpoint[ 0 ] ;
	ribbon->point[ MGS00_PLAYER_CHAIN_SEGMENT_COUNT ] =
		ribbon->previousEndpoint[ 1 ] ;
	for( i = 0 ; i < MGS00_PLAYER_CHAIN_POINT_COUNT ; i++ ){
		ribbon->velocity[ i ].vx = 0.0F ;
		ribbon->velocity[ i ].vy = 0.0F ;
		ribbon->velocity[ i ].vz = 0.0F ;
		ribbon->velocity[ i ].vw = 0.0F ;
	}
	for( i = 1 ; i < MGS00_PLAYER_CHAIN_SEGMENT_COUNT ; i++ ){
		AN_VecLerp( ( float )i /
			( float )MGS00_PLAYER_CHAIN_SEGMENT_COUNT,
			&ribbon->point[ i ], &ribbon->previousEndpoint[ 1 ],
			&ribbon->previousEndpoint[ 0 ] ) ;
	}
	if( flags & MGS00_PLAYER_CHAIN_ALTERNATE_INIT ){
		MGS00_PlayerChainRibbonInitAlternate( ribbon->part, texture,
			ribbon->point, 0x80646464U ) ;
	}else{
		MGS00_PlayerChainRibbonInitNormal( ribbon->part, texture,
			ribbon->point, 0x80202040U ) ;
	}
	return 0 ;
}

void MGS00_PlayerChainRibbonActivate( u_long handle )
{
	MGS00_PLAYER_CHAIN_RIBBON *ribbon ;

	ribbon = ( MGS00_PLAYER_CHAIN_RIBBON * )ACT_ResolveHandle( handle ) ;
	if( ribbon != NULL &&
	    ( ribbon->flags & ( MGS00_PLAYER_CHAIN_ACTIVE |
	      MGS00_PLAYER_CHAIN_LOCKED ) ) == 0 ){
		ribbon->flags |= MGS00_PLAYER_CHAIN_ACTIVE ;
	}
}

u_long MGS00_PlayerChainRibbonCreate( float length, float width,
	FMATRIX *matrix0, FVECTOR const *local0, FMATRIX *matrix1,
	FVECTOR const *local1, short looseEndpoint, u_int textureCode,
	u_short flags )
{
	MGS00_PLAYER_CHAIN_RIBBON	*ribbon ;
	u_long				handle ;

	ribbon = ( MGS00_PLAYER_CHAIN_RIBBON * )MEM_Alloc(
		sizeof( MGS00_PLAYER_CHAIN_RIBBON ), 2, 16 ) ;
	if( ribbon != NULL ) MGS00_PlayerChainRibbonConstruct( ribbon ) ;
	handle = 0 ;
	if( ribbon != NULL ){
		handle = ACT_CreateNode( ribbon, 6, 0x80, 0 ) ;
		if( handle == 0 ){
			ACT_DestroyNode( &ribbon->actor ) ;
		}else if( MGS00_PlayerChainRibbonInit( length, width, ribbon,
		    matrix0, local0, matrix1, local1, looseEndpoint,
		    textureCode, flags ) < 0 ){
			ACT_DestroyNode( &ribbon->actor ) ;
			handle = 0 ;
		}
	}
	return handle ;
}

u_long MGS00_NewJohnInsideChainRibbon( float length,
	FMATRIX *matrix0, FVECTOR const *local0, FMATRIX *matrix1,
	FVECTOR const *local1, short looseEndpoint )
{
	MGS00_PLAYER_CHAIN_RIBBON	*ribbon ;
	u_long				handle ;
	u_int				textureCode ;

	ribbon = ( MGS00_PLAYER_CHAIN_RIBBON * )MEM_Alloc(
		sizeof( MGS00_PLAYER_CHAIN_RIBBON ), 2, 16 ) ;
	if( ribbon != NULL ) MGS00_PlayerChainRibbonConstruct( ribbon ) ;
	if( ribbon == NULL ) return 0 ;
	handle = ACT_CreateNode( ribbon, 6, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &ribbon->actor ) ;
		return 0 ;
	}
	textureCode = STR_Strcode( ( u_char const * )"inside02_alp" ) ;
	if( MGS00_PlayerChainRibbonInit( length, 20.0F, ribbon,
		matrix0, local0, matrix1, local1, looseEndpoint,
		textureCode, 0 ) < 0 ){
		ACT_DestroyNode( &ribbon->actor ) ;
		return 0 ;
	}
	return handle ;
}

u_long MGS00_PlayerChainRibbonCreatePlayerSet( void )
{
	FVECTOR const	*local0 ;
	FVECTOR const	*local1 ;
	FVECTOR const	*local2 ;
	FVECTOR const	*local3 ;
	FVECTOR const	*local4 ;
	FVECTOR const	*local5 ;
	FMATRIX		*world ;
	u_long		handle ;

	local0 = &PlayerChainLocalOffsets[ 0 ] ;
	local1 = &PlayerChainLocalOffsets[ 1 ] ;
	local2 = &PlayerChainLocalOffsets[ 2 ] ;
	local3 = &PlayerChainLocalOffsets[ 3 ] ;
	local4 = &PlayerChainLocalOffsets[ 4 ] ;
	local5 = &PlayerChainLocalOffsets[ 5 ] ;
	world = MGS00_PlayerBody->worldMats ;
	MGS00_PlayerChainRibbonCreate( 800.0F, 60.0F, world, local4,
		&world[ 14 ], local3, 1, STR_Strcode( ( u_char const * )"chain_alp_rep" ), 15 ) ;
	MGS00_PlayerChainRibbonCreate( 600.0F, 60.0F, world, local5,
		&world[ 14 ], local3, 1, STR_Strcode( ( u_char const * )"chain_alp_rep" ), 15 ) ;
	MGS00_PlayerChainRibbonCreate( 800.0F, 60.0F, &world[ 13 ], local2,
		&world[ 14 ], local3, 0, STR_Strcode( ( u_char const * )"chain_alp_rep" ), 14 ) ;
	handle = MGS00_PlayerChainRibbonCreate( 800.0F, 60.0F,
		&world[ 8 ], local0, &world[ 9 ], local1, 0,
		STR_Strcode( ( u_char const * )"chain_alp_rep" ), 14 ) ;
	return handle ;
}

void MGS00_PlayerChainRibbonCreateAttachedSet( u_long parentHandle,
	AN_MODEL *body )
{
	FVECTOR const	*local0 ;
	FVECTOR const	*local1 ;
	FVECTOR const	*local2 ;
	FVECTOR const	*local3 ;
	FVECTOR const	*local4 ;
	FVECTOR const	*local5 ;
	FMATRIX		*world ;
	u_long		handle ;

	local0 = &PlayerChainLocalOffsets[ 0 ] ;
	local1 = &PlayerChainLocalOffsets[ 1 ] ;
	local2 = &PlayerChainLocalOffsets[ 2 ] ;
	local3 = &PlayerChainLocalOffsets[ 3 ] ;
	local4 = &PlayerChainLocalOffsets[ 4 ] ;
	local5 = &PlayerChainLocalOffsets[ 5 ] ;
	world = body->worldMats ;

	handle = MGS00_PlayerChainRibbonCreate( 800.0F, 60.0F, world, local4,
		&world[ 14 ], local3, 1, STR_Strcode( ( u_char const * )"chain_alp_rep" ), 15 ) ;
	ACT_AddChildActor( parentHandle, handle ) ;
	handle = MGS00_PlayerChainRibbonCreate( 600.0F, 60.0F, world, local5,
		&world[ 14 ], local3, 1, STR_Strcode( ( u_char const * )"chain_alp_rep" ), 15 ) ;
	ACT_AddChildActor( parentHandle, handle ) ;
	handle = MGS00_PlayerChainRibbonCreate( 800.0F, 60.0F,
		&world[ 13 ], local2, &world[ 14 ], local3, 0,
		STR_Strcode( ( u_char const * )"chain_alp_rep" ), 14 ) ;
	ACT_AddChildActor( parentHandle, handle ) ;
	handle = MGS00_PlayerChainRibbonCreate( 800.0F, 60.0F,
		&world[ 8 ], local0, &world[ 9 ], local1, 0,
		STR_Strcode( ( u_char const * )"chain_alp_rep" ), 14 ) ;
	ACT_AddChildActor( parentHandle, handle ) ;
}

void MGS00_PlayerBladeEffectBuildAlternate( GS_MESH_PART *part,
	FVECTOR const *current, FVECTOR const *previous,
	FVECTOR const *velocity, int count, float const *samples,
	short flags, u_int color )
{
	MGS00_PLAYER_BLADE_ATTRIBUTE	*attribute ;
	MGS00_PLAYER_BLADE_ATTRIBUTE	*attributes ;
	MGS00_PLAYER_BLADE_ATTRIBUTE	*oldAttributes ;
	FVECTOR				*position ;
	FVECTOR				*positions ;
	FVECTOR				*oldPositions ;
	FVECTOR				curve0, curve1 ;
	FVECTOR				temporary ;
	FVECTOR				velocity0, velocity1 ;
	FVECTOR				difference0, difference1 ;
	float				inverseCount ;
	float				ratio, inverseRatio ;
	float				widthRate, inverseWidthRate ;
	float				alpha, alphaStep ;
	float				newRate, oldRate ;
	float				newRoot, oldRoot, rightRate, leftRate ;
	int				oldBuffer, buffer ;
	int				vertexCount ;
	int				segment, pair, index ;
	short				r, g, b ;

	positions = mgs00_blade_effect_vertex_scratch ;
	attributes = mgs00_blade_effect_attribute_scratch ;
	oldBuffer = MGS00_PlayerFxBufferIndex( part ) ;
	buffer = 1 - oldBuffer ;
	MGS00_PlayerFxSetBufferIndex( part, buffer ) ;
	oldPositions = part->vertexBuf[ oldBuffer ] ;
	oldAttributes = ( MGS00_PLAYER_BLADE_ATTRIBUTE * )
		part->attributeBuf[ oldBuffer ] ;
	vertexCount = count * MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT ;
	inverseCount = 1.0F / ( float )count ;
	r = ( short )( color & 0xff ) ;
	g = ( short )( ( color >> 8 ) & 0xff ) ;
	b = ( short )( ( color >> 16 ) & 0xff ) ;

	MGS00_CopyQwords( &positions[
		MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT ],
		oldPositions, vertexCount -
		MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT ) ;
	MGS00_CopyQwords( &attributes[
		MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT ],
		oldAttributes, vertexCount -
		MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT ) ;
	MGS00_CopyQwords( attributes,
		&oldAttributes[ vertexCount -
		MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT ],
		MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT ) ;

	position = &positions[ MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT - 2 ] ;
	attribute = &attributes[
		MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT - 2 ] ;
	position[ 0 ] = previous[ 0 ] ;
	position[ 1 ] = previous[ 1 ] ;
	alpha = samples[ 1 ] ;
	attribute[ 0 ].a = ( short )( int )alpha ;
	attribute[ 1 ].a = ( short )( int )alpha ;
	attribute[ 0 ].r = attribute[ 1 ].r = r ;
	attribute[ 0 ].g = attribute[ 1 ].g = g ;
	attribute[ 0 ].b = attribute[ 1 ].b = b ;
	widthRate = sqrtf( inverseCount ) ;
	inverseWidthRate = 1.0F - widthRate ;
	MGS00_PlayerFxScale( &curve0, &position[ 0 ], widthRate ) ;
	MGS00_PlayerFxScale( &curve1, &position[ 1 ], inverseWidthRate ) ;
	MGS00_PlayerFxAdd( &position[ 1 ], &curve0, &curve1 ) ;

	MGS00_PlayerFxScale( &velocity0, &velocity[ 0 ],
		MGS00_PLAYER_BLADE_EFFECT_VELOCITY_RATE ) ;
	MGS00_PlayerFxScale( &velocity1, &velocity[ 1 ],
		MGS00_PLAYER_BLADE_EFFECT_VELOCITY_RATE ) ;
	MGS00_PlayerFxSubtract( &difference0, &current[ 0 ], &previous[ 0 ] ) ;
	MGS00_PlayerFxSubtract( &difference1, &current[ 1 ], &previous[ 1 ] ) ;
	alphaStep = samples[ 0 ] - samples[ 1 ] ;

	for( pair = 1 ; pair < MGS00_PLAYER_BLADE_EFFECT_INTERPOLATION_COUNT ;
	     pair++ ){
		ratio = ( float )pair /
			( float )MGS00_PLAYER_BLADE_EFFECT_INTERPOLATION_COUNT ;
		inverseRatio = 1.0F - ratio ;
		MGS00_PlayerFxScale( &curve0, &velocity0, ratio * inverseRatio ) ;
		MGS00_PlayerFxScale( &curve1, &difference0, ratio * ratio ) ;
		MGS00_PlayerFxAdd( &curve0, &curve0, &curve1 ) ;
		MGS00_PlayerFxAdd( &curve0, &curve0, &previous[ 0 ] ) ;
		MGS00_PlayerFxScale( &curve1, &velocity1, ratio * inverseRatio ) ;
		MGS00_PlayerFxScale( &temporary, &difference1, ratio * ratio ) ;
		MGS00_PlayerFxAdd( &curve1, &curve1, &temporary ) ;
		MGS00_PlayerFxAdd( &curve1, &curve1, &previous[ 1 ] ) ;

		widthRate = sqrtf( inverseCount * inverseRatio ) ;
		inverseWidthRate = 1.0F - widthRate ;
		position -= 2 ;
		position[ 0 ] = curve0 ;
		MGS00_PlayerFxScale( &position[ 1 ], &curve0, widthRate ) ;
		MGS00_PlayerFxScale( &curve1, &curve1, inverseWidthRate ) ;
		MGS00_PlayerFxAdd( &position[ 1 ], &position[ 1 ], &curve1 ) ;
		attribute -= 2 ;
		alpha = samples[ 1 ] + alphaStep * ratio ;
		attribute[ 0 ].a = ( short )( int )alpha ;
		attribute[ 1 ].a = ( short )( int )alpha ;
		attribute[ 0 ].r = attribute[ 1 ].r = r ;
		attribute[ 0 ].g = attribute[ 1 ].g = g ;
		attribute[ 0 ].b = attribute[ 1 ].b = b ;
	}
	positions[ 0 ] = current[ 0 ] ;
	positions[ 1 ] = current[ 1 ] ;
	attributes[ 0 ].a = ( short )( int )samples[ 0 ] ;
	attributes[ 1 ].a = ( short )( int )samples[ 0 ] ;

	if( flags & MGS00_PLAYER_BLADE_EFFECT_RESET ){
		for( segment = 1 ; segment < count ; segment++ ){
			for( pair = 0 ; pair < MGS00_PLAYER_BLADE_EFFECT_PAIR_COUNT ;
			     pair++ ){
				index = segment *
					MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT +
					pair * 2 ;
				positions[ index ] = previous[ 0 ] ;
				positions[ index + 1 ] = previous[ 1 ] ;
				attributes[ index ].r = attributes[ index + 1 ].r = r ;
				attributes[ index ].g = attributes[ index + 1 ].g = g ;
				attributes[ index ].b = attributes[ index + 1 ].b = b ;
			}
		}
	}else{
		for( segment = 1 ; segment < count ; segment++ ){
			for( pair = 0 ; pair < MGS00_PLAYER_BLADE_EFFECT_PAIR_COUNT ;
			     pair++ ){
				index = segment *
					MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT +
					pair * 2 ;
				newRate = ( ( float )segment +
					( float )pair / 7.0F ) * inverseCount ;
				oldRate = ( ( float )( segment - 1 ) +
					( float )pair / 7.0F ) * inverseCount ;
				newRoot = sqrtf( newRate ) ;
				oldRoot = sqrtf( oldRate ) ;
				rightRate = ( 1.0F - newRoot ) /
					( 1.0F - oldRoot ) ;
				leftRate = newRoot - oldRoot * rightRate ;
				MGS00_PlayerFxScale( &curve0, &positions[ index ], leftRate ) ;
				MGS00_PlayerFxScale( &curve1, &positions[ index + 1 ],
					rightRate ) ;
				MGS00_PlayerFxAdd( &positions[ index + 1 ], &curve0, &curve1 ) ;
				positions[ index + 1 ].vw = 1.0F ;
				attributes[ index ].r = attributes[ index + 1 ].r = r ;
				attributes[ index ].g = attributes[ index + 1 ].g = g ;
				attributes[ index ].b = attributes[ index + 1 ].b = b ;
			}
		}
	}

	MGS00_CopyMeshStream( part->vertexBuf[ buffer ], positions,
		MGS00_PLAYER_BLADE_EFFECT_STREAM_STRIDE, vertexCount ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ buffer ], attributes,
		MGS00_PLAYER_BLADE_EFFECT_STREAM_STRIDE, vertexCount ) ;
}

void MGS00_PlayerBladeEffectBuild( GS_MESH_PART *part,
	FVECTOR const *current, FVECTOR const *previous,
	FVECTOR const *velocity, int count, float const *samples,
	short flags )
{
	MGS00_PLAYER_BLADE_ATTRIBUTE	*attribute ;
	MGS00_PLAYER_BLADE_ATTRIBUTE	*attributes ;
	MGS00_PLAYER_BLADE_ATTRIBUTE	*oldAttributes ;
	FVECTOR				*position ;
	FVECTOR				*positions ;
	FVECTOR				*oldPositions ;
	FVECTOR				curve0, curve1 ;
	FVECTOR				temporary ;
	FVECTOR				velocity0, velocity1 ;
	FVECTOR				difference0, difference1 ;
	float				inverseCount ;
	float				ratio, inverseRatio ;
	float				widthRate, inverseWidthRate ;
	float				alpha, alphaStep ;
	float				newRate, oldRate ;
	float				newRoot, oldRoot, rightRate, leftRate ;
	int				oldBuffer, buffer ;
	int				vertexCount ;
	int				segment, pair, index ;

	positions = mgs00_blade_effect_vertex_scratch ;
	attributes = mgs00_blade_effect_attribute_scratch ;
	oldBuffer = MGS00_PlayerFxBufferIndex( part ) ;
	buffer = 1 - oldBuffer ;
	MGS00_PlayerFxSetBufferIndex( part, buffer ) ;
	oldPositions = part->vertexBuf[ oldBuffer ] ;
	oldAttributes = ( MGS00_PLAYER_BLADE_ATTRIBUTE * )
		part->attributeBuf[ oldBuffer ] ;
	vertexCount = count * MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT ;
	inverseCount = 1.0F / ( float )count ;

	MGS00_CopyQwords( &positions[
		MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT ],
		oldPositions, vertexCount -
		MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT ) ;
	MGS00_CopyQwords( &attributes[
		MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT ],
		oldAttributes, vertexCount -
		MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT ) ;
	MGS00_CopyQwords( attributes,
		&oldAttributes[ vertexCount -
		MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT ],
		MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT ) ;

	position = &positions[ MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT - 2 ] ;
	attribute = &attributes[
		MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT - 2 ] ;
	position[ 0 ] = previous[ 0 ] ;
	position[ 1 ] = previous[ 1 ] ;
	alpha = samples[ 1 ] ;
	attribute[ 0 ].a = ( short )( int )alpha ;
	attribute[ 1 ].a = ( short )( int )alpha ;
	widthRate = sqrtf( inverseCount ) ;
	inverseWidthRate = 1.0F - widthRate ;
	MGS00_PlayerFxScale( &curve0, &position[ 0 ], widthRate ) ;
	MGS00_PlayerFxScale( &curve1, &position[ 1 ], inverseWidthRate ) ;
	MGS00_PlayerFxAdd( &position[ 1 ], &curve0, &curve1 ) ;

	MGS00_PlayerFxScale( &velocity0, &velocity[ 0 ],
		MGS00_PLAYER_BLADE_EFFECT_VELOCITY_RATE ) ;
	MGS00_PlayerFxScale( &velocity1, &velocity[ 1 ],
		MGS00_PLAYER_BLADE_EFFECT_VELOCITY_RATE ) ;
	MGS00_PlayerFxSubtract( &difference0, &current[ 0 ], &previous[ 0 ] ) ;
	MGS00_PlayerFxSubtract( &difference1, &current[ 1 ], &previous[ 1 ] ) ;
	alphaStep = samples[ 0 ] - samples[ 1 ] ;

	for( pair = 1 ; pair < MGS00_PLAYER_BLADE_EFFECT_INTERPOLATION_COUNT ;
	     pair++ ){
		ratio = ( float )pair /
			( float )MGS00_PLAYER_BLADE_EFFECT_INTERPOLATION_COUNT ;
		inverseRatio = 1.0F - ratio ;
		MGS00_PlayerFxScale( &curve0, &velocity0, ratio * inverseRatio ) ;
		MGS00_PlayerFxScale( &curve1, &difference0, ratio * ratio ) ;
		MGS00_PlayerFxAdd( &curve0, &curve0, &curve1 ) ;
		MGS00_PlayerFxAdd( &curve0, &curve0, &previous[ 0 ] ) ;
		MGS00_PlayerFxScale( &curve1, &velocity1, ratio * inverseRatio ) ;
		MGS00_PlayerFxScale( &temporary, &difference1, ratio * ratio ) ;
		MGS00_PlayerFxAdd( &curve1, &curve1, &temporary ) ;
		MGS00_PlayerFxAdd( &curve1, &curve1, &previous[ 1 ] ) ;

		widthRate = sqrtf( inverseCount * inverseRatio ) ;
		inverseWidthRate = 1.0F - widthRate ;
		position -= 2 ;
		position[ 0 ] = curve0 ;
		MGS00_PlayerFxScale( &position[ 1 ], &curve0, widthRate ) ;
		MGS00_PlayerFxScale( &curve1, &curve1, inverseWidthRate ) ;
		MGS00_PlayerFxAdd( &position[ 1 ], &position[ 1 ], &curve1 ) ;
		attribute -= 2 ;
		alpha = samples[ 1 ] + alphaStep * ratio ;
		attribute[ 0 ].a = ( short )( int )alpha ;
		attribute[ 1 ].a = ( short )( int )alpha ;
	}
	positions[ 0 ] = current[ 0 ] ;
	positions[ 1 ] = current[ 1 ] ;
	attributes[ 0 ].a = ( short )( int )samples[ 0 ] ;
	attributes[ 1 ].a = ( short )( int )samples[ 0 ] ;

	if( flags & MGS00_PLAYER_BLADE_EFFECT_RESET ){
		for( segment = 1 ; segment < count ; segment++ ){
			for( pair = 0 ; pair < MGS00_PLAYER_BLADE_EFFECT_PAIR_COUNT ;
			     pair++ ){
				index = segment *
					MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT +
					pair * 2 ;
				positions[ index ] = previous[ 0 ] ;
				positions[ index + 1 ] = previous[ 1 ] ;
			}
		}
	}else{
		for( segment = 1 ; segment < count ; segment++ ){
			for( pair = 0 ; pair < MGS00_PLAYER_BLADE_EFFECT_PAIR_COUNT ;
			     pair++ ){
				index = segment *
					MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT +
					pair * 2 ;
				newRate = ( ( float )segment +
					( float )pair / 7.0F ) * inverseCount ;
				oldRate = ( ( float )( segment - 1 ) +
					( float )pair / 7.0F ) * inverseCount ;
				newRoot = sqrtf( newRate ) ;
				oldRoot = sqrtf( oldRate ) ;
				rightRate = ( 1.0F - newRoot ) /
					( 1.0F - oldRoot ) ;
				leftRate = newRoot - oldRoot * rightRate ;
				MGS00_PlayerFxScale( &curve0, &positions[ index ], leftRate ) ;
				MGS00_PlayerFxScale( &curve1, &positions[ index + 1 ],
					rightRate ) ;
				MGS00_PlayerFxAdd( &positions[ index + 1 ], &curve0, &curve1 ) ;
				positions[ index + 1 ].vw = 1.0F ;
			}
		}
	}

	MGS00_CopyMeshStream( part->vertexBuf[ buffer ], positions,
		MGS00_PLAYER_BLADE_EFFECT_STREAM_STRIDE, vertexCount ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ buffer ], attributes,
		MGS00_PLAYER_BLADE_EFFECT_STREAM_STRIDE, vertexCount ) ;
}

void MGS00_PlayerBladeEffectUpdate(
	MGS00_PLAYER_BLADE_EFFECT *effect )
{
	FVECTOR	current[ 2 ] ;
	int	activeSample ;
	int	i ;

	if( effect->flags & MGS00_PLAYER_BLADE_EFFECT_SUSPEND ) return ;
	MGS00_ApplyMatrix( &current[ 0 ], effect->matrix,
		&effect->offset[ 0 ] ) ;
	MGS00_ApplyMatrix( &current[ 1 ], effect->matrix,
		&effect->offset[ 1 ] ) ;

	if( effect->flags & MGS00_PLAYER_BLADE_EFFECT_IDLE ){
		if( *effect->source != 0.0F ){
			effect->flags |= MGS00_PLAYER_BLADE_EFFECT_RESET ;
			effect->flags &= ~MGS00_PLAYER_BLADE_EFFECT_IDLE ;
			effect->part->flags &= ~DG_PRIM2_INVISIBLE ;
		}
	}
	if( ( effect->flags & MGS00_PLAYER_BLADE_EFFECT_IDLE ) == 0 ){
		activeSample = 0 ;
		for( i = effect->count - 1 ; i >= 0 ; i-- ){
			effect->samples[ i + 1 ] = effect->samples[ i ] ;
			if( effect->samples[ i + 1 ] != 0.0F ) activeSample = 1 ;
		}
		effect->samples[ 0 ] = *effect->source ;
		if( effect->samples[ 0 ] == 0.0F && activeSample == 0 ){
			effect->flags |= MGS00_PLAYER_BLADE_EFFECT_IDLE ;
			effect->part->flags |= DG_PRIM2_INVISIBLE ;
		}

		if( effect->flags & MGS00_PLAYER_BLADE_EFFECT_ALTERNATE ){
			if( effect->flags & MGS00_PLAYER_BLADE_EFFECT_PHASE ){
				effect->flags &= ~MGS00_PLAYER_BLADE_EFFECT_ALTERNATE ;
			}
			effect->flags |= MGS00_PLAYER_BLADE_EFFECT_PHASE ;
			MGS00_PlayerBladeEffectBuildAlternate( effect->part,
				current, effect->previous, effect->velocity,
				effect->count, effect->samples, ( short )effect->flags,
				effect->alternateColor ) ;
		}else{
			MGS00_PlayerBladeEffectBuild( effect->part, current,
				effect->previous, effect->velocity, effect->count,
				effect->samples, ( short )effect->flags ) ;
		}
		effect->flags &= ~MGS00_PLAYER_BLADE_EFFECT_RESET ;
	}

	MGS00_PlayerFxSubtract( &effect->velocity[ 0 ], &current[ 0 ],
		&effect->previous[ 0 ] ) ;
	MGS00_PlayerFxSubtract( &effect->velocity[ 1 ], &current[ 1 ],
		&effect->previous[ 1 ] ) ;
	effect->previous[ 0 ] = current[ 0 ] ;
	effect->previous[ 1 ] = current[ 1 ] ;
}

void MGS00_PlayerBladeEffectReleasePart(
	MGS00_PLAYER_BLADE_EFFECT *effect )
{
	if( effect->part != NULL ){
		TEX_ReleaseTexturePage( effect->part ) ;
		GS_FreeMeshPart( effect->part ) ;
	}
}

void MGS00_PlayerBladeEffectInitStreams( GS_MESH_PART *part,
	DG_TEX const *texture, FVECTOR const *position, int count,
	int verticesPerSegment, u_int color )
{
	MGS00_PLAYER_BLADE_ATTRIBUTE	*attribute ;
	MGS00_PLAYER_BLADE_ATTRIBUTE	*attributes ;
	FVECTOR				*positions ;
	float				inverseCount ;
	float				uRate ;
	int				u, v0, v1 ;
	int				pairCount ;
	int				vertexCount ;
	int				segment, pair ;
	short				r, g, b, a ;

	positions = mgs00_blade_effect_vertex_scratch ;
	attributes = mgs00_blade_effect_attribute_scratch ;
	pairCount = verticesPerSegment / 2 ;
	vertexCount = count * verticesPerSegment ;
	inverseCount = 0.0F ;
	if( count > 0 ) inverseCount = 1.0F / ( float )count ;
	r = ( short )( color & 0xff ) ;
	g = ( short )( ( color >> 8 ) & 0xff ) ;
	b = ( short )( ( color >> 16 ) & 0xff ) ;
	a = ( short )( color >> 24 ) ;
	v0 = ( int )( texture->v_offset * 4096.0F ) ;
	v1 = ( int )( ( texture->v_scale + texture->v_offset ) * 4096.0F ) ;
	attribute = attributes ;

	for( segment = 0 ; segment < count ; segment++ ){
		for( pair = 0 ; pair < pairCount ; pair++ ){
			uRate = ( ( float )segment +
				( float )pair / ( float )( pairCount - 1 ) ) *
				inverseCount ;
			u = ( int )( ( uRate * texture->u_scale +
				texture->u_offset ) * 4096.0F ) ;
			*positions++ = position[ 0 ] ;
			*positions++ = position[ 1 ] ;
#define SET_BLADE_EFFECT_ATTRIBUTE( _v ) \
			attribute->r = r ; attribute->g = g ; \
			attribute->b = b ; attribute->a = a ; \
			attribute->u = ( short )u ; \
			attribute->v = ( short )( _v ) ; \
			attribute->q = 4096 ; \
			attribute->adc = pair == 0 ? -28673 : 4095 ; \
			attribute++
			SET_BLADE_EFFECT_ATTRIBUTE( v0 ) ;
			SET_BLADE_EFFECT_ATTRIBUTE( v1 ) ;
#undef SET_BLADE_EFFECT_ATTRIBUTE
		}
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ],
		mgs00_blade_effect_vertex_scratch,
		MGS00_PLAYER_BLADE_EFFECT_STREAM_STRIDE, vertexCount ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ],
		mgs00_blade_effect_vertex_scratch,
		MGS00_PLAYER_BLADE_EFFECT_STREAM_STRIDE, vertexCount ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attributes,
		MGS00_PLAYER_BLADE_EFFECT_STREAM_STRIDE, vertexCount ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attributes,
		MGS00_PLAYER_BLADE_EFFECT_STREAM_STRIDE, vertexCount ) ;
}

int MGS00_PlayerBladeEffectInit( MGS00_PLAYER_BLADE_EFFECT *effect,
	FMATRIX *matrix, FVECTOR const *offset0, FVECTOR const *offset1,
	int count, u_int color, float *source )
{
	DG_TEX		*texture ;
	FVECTOR		position[ 2 ] ;
	u_long64	packetWord ;
	int		i ;

	effect->part = NULL ;
	effect->matrix = matrix ;
	effect->offset[ 0 ] = *offset0 ;
	effect->offset[ 1 ] = *offset1 ;
	effect->source = source ;
	effect->count = ( short )count ;
	effect->flags = 0 ;
	effect->velocity[ 0 ].vx = 0.0F ;
	effect->velocity[ 0 ].vy = 0.0F ;
	effect->velocity[ 0 ].vz = 0.0F ;
	effect->velocity[ 0 ].vw = 0.0F ;
	effect->alternateColor = 0 ;
	effect->velocity[ 1 ] = effect->velocity[ 0 ] ;
	MGS00_ApplyMatrix( &position[ 0 ], matrix, offset0 ) ;
	MGS00_ApplyMatrix( &position[ 1 ], matrix, offset1 ) ;
	effect->previous[ 0 ] = position[ 0 ] ;
	effect->previous[ 1 ] = position[ 1 ] ;

	texture = DG_GetTexture( STR_Strcode(
		( u_char const * )"bas_sdw04_alp" ) ) ;
	effect->part = GS_CreateMeshPart( 0x000b0002, count,
		MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT ) ;
	if( effect->part != NULL ){
		TEX_AcquireTexturePage( effect->part, 0 ) ;
	}
	if( effect->part == NULL ) return -1 ;

	TEX_BindMeshTexture( effect->part, texture ) ;
	packetWord = MGS00_PLAYER_BLADE_EFFECT_PACKET_WORD ;
	memcpy( &effect->part->texture.alpha.data, &packetWord,
		sizeof( packetWord ) ) ;
	MGS00_PlayerBladeEffectInitStreams( effect->part, texture, position,
		count, MGS00_PLAYER_BLADE_EFFECT_VERTICES_PER_SEGMENT, color ) ;
	for( i = 0 ; i < 33 ; i++ ){
		effect->samples[ i ] = 0.0F ;
	}
	return 0 ;
}

u_long MGS00_PlayerBladeEffectCreate( FMATRIX *matrix,
	FVECTOR const *offset0, FVECTOR const *offset1, int count,
	u_int color, float *source )
{
	MGS00_PLAYER_BLADE_EFFECT	*effect ;
	u_long				handle ;

	if( count > MGS00_PLAYER_BLADE_EFFECT_MAX_COUNT ){
		DBG_Printf( "blade effect: too many requested, maximum is %d\n",
			MGS00_PLAYER_BLADE_EFFECT_MAX_COUNT ) ;
		count = MGS00_PLAYER_BLADE_EFFECT_MAX_COUNT ;
	}
	effect = ( MGS00_PLAYER_BLADE_EFFECT * )MEM_Alloc(
		sizeof( MGS00_PLAYER_BLADE_EFFECT ), 2, 16 ) ;
	if( effect != NULL ) MGS00_PlayerBladeEffectConstruct( effect ) ;
	if( effect == NULL ) return 0 ;

	handle = ACT_CreateNode( effect, 6, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &effect->actor ) ;
		return 0 ;
	}
	if( MGS00_PlayerBladeEffectInit( effect, matrix, offset0, offset1,
		count, color, source ) < 0 ){
		ACT_DestroyNode( &effect->actor ) ;
		return 0 ;
	}
	return handle ;
}

void MGS00_PlayerBladeEffectReset( u_long handle )
{
	MGS00_PLAYER_BLADE_EFFECT *effect ;
	int i ;

	effect = ( MGS00_PLAYER_BLADE_EFFECT * )ACT_ResolveHandle( handle ) ;
	if( effect == NULL ) return ;
	effect->flags |= MGS00_PLAYER_BLADE_EFFECT_RESET ;
	for( i = 32 ; i >= 0 ; i-- ){
		effect->samples[ i ] = 0.0F ;
	}
}

void MGS00_PlayerBladeEffectSetColor( u_long handle,
	u_int color )
{
	MGS00_PLAYER_BLADE_EFFECT *effect ;

	effect = ( MGS00_PLAYER_BLADE_EFFECT * )ACT_ResolveHandle( handle ) ;
	if( effect == NULL ) return ;
	effect->alternateColor = color ;
	effect->flags |= 4U ;
}

void MGS00_PlayerBladeEffectAttachTexture(
	u_long handle )
{
	MGS00_PLAYER_BLADE_EFFECT *effect ;

	effect = ( MGS00_PLAYER_BLADE_EFFECT * )ACT_ResolveHandle( handle ) ;
	if( effect == NULL ) return ;
	TEX_ReleaseTexturePage( effect->part ) ;
	effect->part->flags |= 0x40000000U ;
	TEX_AcquireTexturePage( effect->part, 0 ) ;
}

void MGS00_PlayerBladeEffectDetachTexture(
	u_long handle )
{
	MGS00_PLAYER_BLADE_EFFECT *effect ;

	effect = ( MGS00_PLAYER_BLADE_EFFECT * )ACT_ResolveHandle( handle ) ;
	if( effect == NULL ) return ;
	TEX_ReleaseTexturePage( effect->part ) ;
	effect->part->flags &= ~0x40000000U ;
	TEX_AcquireTexturePage( effect->part, 0 ) ;
}

void MGS00_PlayerBladeEffectDestruct( MGS00_PLAYER_BLADE_EFFECT *effect,
	u_long flags )
{
	effect->actor.vtable = &MGS00_PlayerBladeEffectMethodTable ;
	MGS00_PlayerBladeEffectReleasePart( effect ) ;
	ACT_ReleaseNode( &effect->actor, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		if( ( effect->actor.flags & ACT_NODE_STATIC ) == 0 ){
			MEM_Free( effect ) ;
		}
	}
}


static void player_chain_reset_vector( FVECTOR *vector )
{
	vector->vx = 0.0F ;
	vector->vy = 0.0F ;
	vector->vz = 0.0F ;
	vector->vw = 1.0F ;
}

static void player_chain_reset_matrix( FMATRIX *matrix )
{
	int	row, column ;

	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			matrix->m[ row ][ column ] = row == column ? 1.0F : 0.0F ;
		}
	}
}

void MGS00_PlayerChainConstruct( MGS00_PLAYER_CHAIN *chain )
{
	int	i ;

	chain->mode = 0 ;
	chain->state = 0 ;
	chain->nextState = 0 ;
	chain->stateTime = 0 ;
	chain->statePending = 0 ;
	chain->flags = 0 ;
	chain->idleTime = 0 ;
	chain->owner = NULL ;
	chain->ownerMatrix = NULL ;

	player_chain_reset_vector( &chain->reservedVector ) ;
	player_chain_reset_vector( &chain->anchor ) ;
	player_chain_reset_vector( &chain->lockPoint ) ;
	player_chain_reset_matrix( &chain->camera ) ;
	player_chain_reset_matrix( &chain->targetCamera ) ;
	player_chain_reset_matrix( &chain->previousCamera ) ;
	player_chain_reset_matrix( &chain->inputCamera ) ;
	player_chain_reset_matrix( &chain->basis ) ;
	player_chain_reset_matrix( &chain->targetBasis ) ;
	player_chain_reset_vector( &chain->eye ) ;
	player_chain_reset_vector( &chain->previousEye ) ;
	player_chain_reset_vector( &chain->eyeTarget ) ;
	player_chain_reset_vector( &chain->lookAt ) ;
	player_chain_reset_vector( &chain->previousLookAt ) ;
	player_chain_reset_vector( &chain->lookAtTarget ) ;
	for( i = 0 ; i < 2 ; i++ ){
		chain->limits[ i ].vx = 0.0F ;
		chain->limits[ i ].vy = 0.0F ;
		chain->limits[ i ].vz = MGS00_PLAYER_CHAIN_LIMIT_Z ;
		chain->limits[ i ].vw = 1.0F ;
	}
	chain->values[ 6 ] = 0.0F ;
	chain->weights[ 6 ] = 1.0F ;
	for( i = 0 ; i < 6 ; i++ ){
		chain->weights[ i ] = 1.0F ;
	}
	for( i = 0 ; i < 6 ; i++ ){
		chain->values[ i ] = 0.0F ;
	}
}

void MGS00_PlayerChainDestruct( MGS00_PLAYER_CHAIN *chain,
	u_long flags )
{
	if( flags & ACT_RELEASE_FREEMEM ){
		MEM_Free( chain ) ;
	}
}

int MGS00_PlayerChainInit( MGS00_PLAYER_CHAIN *chain,
	MGS00_PLAYER *player )
{
	chain->owner = player ;
	chain->ownerMatrix = &player->character.worldMatrix ;
	chain->anchor.vx = player->character.worldMatrix.m[ 3 ][ 0 ] ;
	chain->anchor.vy = player->character.worldMatrix.m[ 3 ][ 1 ] ;
	chain->anchor.vz = player->character.worldMatrix.m[ 3 ][ 2 ] ;
	chain->basis = *chain->ownerMatrix ;
	chain->targetBasis = chain->basis ;
	return 1 ;
}

MGS00_PLAYER_CHAIN *MGS00_PlayerChainCreate(
	MGS00_PLAYER *player )
{
	MGS00_PLAYER_CHAIN	*chain ;

	chain = ( MGS00_PLAYER_CHAIN * )MEM_Alloc(
		sizeof( MGS00_PLAYER_CHAIN ), 2, 16 ) ;
	if( chain != NULL ){
		MGS00_PlayerChainConstruct( chain ) ;
	}
	if( chain != NULL ){
		MGS00_PlayerChainInit( chain, player ) ;
	}
	return chain ;
}

static void player_chain_action0( MGS00_PLAYER_CHAIN *chain ) ;
static void player_chain_action1( MGS00_PLAYER_CHAIN *chain ) ;
static void player_chain_solve_anchor( MGS00_PLAYER_CHAIN *chain ) ;
static void player_chain_update_dynamics( MGS00_PLAYER_CHAIN *chain ) ;
static void player_chain_update_left( MGS00_PLAYER_CHAIN *chain ) ;
static void player_chain_update_middle( MGS00_PLAYER_CHAIN *chain ) ;
static void player_chain_update_right( MGS00_PLAYER_CHAIN *chain ) ;

static int player_chain_vector_is_zero( FVECTOR const *vector )
{
	return fabsf( vector->vx ) < 1.0e-6F &&
		fabsf( vector->vy ) < 1.0e-6F &&
		fabsf( vector->vz ) < 1.0e-6F ;
}

static int player_chain_collision_trace_enabled( void )
{
	char const	*fromText ;
	char const	*toText ;
	u_int		from, to ;

	fromText = GS_Environment( "GS_TRACE_PLAYER_CHAIN_COLLISION_FROM" ) ;
	if( fromText == NULL ) return 0 ;
	from = ( u_int )strtoul( fromText, NULL, 0 ) ;
	toText = GS_Environment( "GS_TRACE_PLAYER_CHAIN_COLLISION_TO" ) ;
	to = toText != NULL ? ( u_int )strtoul( toText, NULL, 0 ) : from ;
	return from <= ACT_FrameCount && ACT_FrameCount <= to ;
}

static void player_chain_trace_collision_query( char const *phase,
	MGS00_COLLISION_SEGMENT_QUERY const *query, int count )
{
	MGS00_COLLISION_HIT	*hit ;
	COL_POLY			*polygon ;
	int				i ;

	if( !player_chain_collision_trace_enabled() ) return ;
	fprintf( stderr, "[player-chain-collision] frame=%u phase=%s "
		"radius=%g start=(%g,%g,%g,%g) end=(%g,%g,%g,%g) count=%d\n",
		ACT_FrameCount, phase, query->radius,
		query->start.vx, query->start.vy, query->start.vz, query->start.vw,
		query->end.vx, query->end.vy, query->end.vz, query->end.vw, count ) ;
	for( i = 0 ; i < count ; i++ ){
		hit = MGS00_CollisionGetContact(
			( u_int )i ) ;
		if( hit == NULL ) continue ;
		polygon = ( COL_POLY * )hit->polygon ;
		fprintf( stderr, "[player-chain-collision-hit] frame=%u phase=%s "
			"index=%d poly=%p mask=%08x flags=%08x type=%08x "
			"distance=%g point=(%g,%g,%g,%g) normal=(%g,%g,%g,%g)\n",
			ACT_FrameCount, phase, i, ( void * )polygon,
			polygon != NULL ? polygon->mask : 0,
			polygon != NULL ? polygon->flags : 0, hit->type, hit->distance,
			hit->point.vx, hit->point.vy, hit->point.vz, hit->point.vw,
			hit->normal.vx, hit->normal.vy, hit->normal.vz, hit->normal.vw ) ;
	}
}

static void player_chain_trace_collision_correction( char const *phase,
	int selected, FVECTOR const *point, FVECTOR const *normal,
	FVECTOR const *correction )
{
	if( !player_chain_collision_trace_enabled() ) return ;
	fprintf( stderr, "[player-chain-correction] frame=%u phase=%s selected=%d "
		"point=(%g,%g,%g,%g) normal=(%g,%g,%g,%g) "
		"correction=(%g,%g,%g,%g)\n", ACT_FrameCount, phase, selected,
		point->vx, point->vy, point->vz, point->vw,
		normal->vx, normal->vy, normal->vz, normal->vw,
		correction->vx, correction->vy, correction->vz, correction->vw ) ;
}

static void player_chain_trace_camera( MGS00_PLAYER_CHAIN const *chain )
{
	MGS00_CHARACTER const *owner ;

	if( !player_chain_collision_trace_enabled() ) return ;
	owner = &chain->owner->character ;
	fprintf( stderr, "[player-camera] frame=%u flags=%08x "
		"stick=(%g,%g) motion=(%g,%g) pitch=%g velocity=(%g,%g) "
		"slope=%g weights=(%g,%g) eye=(%g,%g,%g) forward=(%g,%g,%g)\n",
		ACT_FrameCount, chain->flags, owner->cameraInput.vx, owner->cameraInput.vz,
		owner->actualVelocity.vx, owner->actualVelocity.vz, chain->values[ 3 ],
		chain->values[ 4 ], chain->values[ 5 ], chain->values[ 2 ],
		chain->weights[ 0 ], chain->weights[ 4 ],
		chain->camera.m[ 3 ][ 0 ], chain->camera.m[ 3 ][ 1 ],
		chain->camera.m[ 3 ][ 2 ], chain->camera.m[ 2 ][ 0 ],
		chain->camera.m[ 2 ][ 1 ], chain->camera.m[ 2 ][ 2 ] ) ;
}

static void player_chain_cross( FVECTOR *result, FVECTOR const *left,
	FVECTOR const *right )
{
	result->vx = left->vy * right->vz - left->vz * right->vy ;
	result->vy = left->vz * right->vx - left->vx * right->vz ;
	result->vz = left->vx * right->vy - left->vy * right->vx ;
	result->vw = 0.0F ;
}

static void player_chain_identity( FMATRIX *matrix )
{
	int row, column ;

	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			matrix->m[ row ][ column ] = 0.0F ;
		}
		matrix->m[ row ][ row ] = 1.0F ;
	}
}

static void player_chain_lerp( FVECTOR *result, FVECTOR const *from,
	FVECTOR const *to, float rate )
{
	result->vx = from->vx * ( 1.0F - rate ) + to->vx * rate ;
	result->vy = from->vy * ( 1.0F - rate ) + to->vy * rate ;
	result->vz = from->vz * ( 1.0F - rate ) + to->vz * rate ;
	result->vw = from->vw * ( 1.0F - rate ) + to->vw * rate ;
}

static void player_chain_transform_point( FVECTOR *result,
	FMATRIX const *matrix, FVECTOR const *point )
{
	FVECTOR transformed ;

	transformed.vx = matrix->m[ 0 ][ 0 ] * point->vx +
		matrix->m[ 1 ][ 0 ] * point->vy +
		matrix->m[ 2 ][ 0 ] * point->vz + matrix->m[ 3 ][ 0 ] ;
	transformed.vy = matrix->m[ 0 ][ 1 ] * point->vx +
		matrix->m[ 1 ][ 1 ] * point->vy +
		matrix->m[ 2 ][ 1 ] * point->vz + matrix->m[ 3 ][ 1 ] ;
	transformed.vz = matrix->m[ 0 ][ 2 ] * point->vx +
		matrix->m[ 1 ][ 2 ] * point->vy +
		matrix->m[ 2 ][ 2 ] * point->vz + matrix->m[ 3 ][ 2 ] ;
	transformed.vw = point->vw ;
	*result = transformed ;
}

static float player_chain_dot( FVECTOR const *left, FVECTOR const *right )
{
	return left->vx * right->vx + left->vy * right->vy +
		left->vz * right->vz ;
}

static void player_chain_build_orientation_up( FMATRIX *matrix,
	FVECTOR const *direction, FVECTOR const *referenceUp )
{
	FVECTOR up, side, correctedUp, forward ;

	forward = *direction ;
	forward.vw = 0.0F ;
	player_chain_normalize( &forward ) ;
	up = *referenceUp ;
	up.vw = 0.0F ;
	player_chain_cross( &side, &up, &forward ) ;
	if( player_chain_vector_is_zero( &side ) ){
		player_chain_identity( matrix ) ;
		return ;
	}
	player_chain_normalize( &side ) ;
	player_chain_cross( &correctedUp, &forward, &side ) ;
	player_chain_normalize( &correctedUp ) ;
	player_chain_identity( matrix ) ;
	matrix->row[ 0 ] = side ;
	matrix->row[ 1 ] = correctedUp ;
	matrix->row[ 2 ] = forward ;
}

static void player_chain_build_orientation( FMATRIX *matrix,
	FVECTOR const *direction )
{
	FVECTOR up, forward, side ;

	up.vx = 0.0F ;
	up.vy = 1.0F ;
	up.vz = 0.0F ;
	up.vw = 0.0F ;
	forward = *direction ;
	forward.vw = 0.0F ;
	player_chain_cross( &side, &up, &forward ) ;
	if( player_chain_vector_is_zero( &side ) ){
		player_chain_identity( matrix ) ;
		return ;
	}
	player_chain_normalize( &side ) ;
	player_chain_cross( &forward, &side, &up ) ;
	player_chain_normalize( &forward ) ;
	player_chain_identity( matrix ) ;
	matrix->row[ 0 ] = side ;
	matrix->row[ 1 ] = up ;
	matrix->row[ 2 ] = forward ;
}

static void player_chain_slerp_matrix( FMATRIX *destination,
	FMATRIX const *target, float rate )
{
	FVECTOR translation, from, to, result ;

	if( rate > 1.0F ) rate = 1.0F ;
	translation = destination->row[ 3 ] ;
	MT_MatrixToQuat( &from, destination ) ;
	MT_MatrixToQuat( &to, ( FMATRIX * )target ) ;
	MT_QuatSlerp( rate, &result, &from, &to ) ;
	MT_QuatNormalize( &result, &result ) ;
	MT_QuatToMatrix( destination, &result ) ;
	destination->row[ 3 ] = translation ;
}

static void player_chain_multiply_matrix( FMATRIX *destination,
	FMATRIX const *left, FMATRIX const *right )
{
	FMATRIX result ;
	int row, column, component ;

	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			result.m[ row ][ column ] = 0.0F ;
			for( component = 0 ; component < 4 ; component++ ){
				result.m[ row ][ column ] +=
					left->m[ component ][ column ] *
					right->m[ row ][ component ] ;
			}
		}
	}
	*destination = result ;
}

static void player_chain_rotate_matrix( FMATRIX *matrix,
	FVECTOR const *axis, float angle )
{
	FVECTOR axisAngle, quaternion, translation ;
	FMATRIX rotation, result ;

	axisAngle = *axis ;
	axisAngle.vw = angle ;
	MGS00_QuatSetValue( &quaternion, &axisAngle ) ;
	MT_QuatToMatrix( &rotation, &quaternion ) ;
	translation = matrix->row[ 3 ] ;
	matrix->row[ 3 ] =
		rotation.row[ 3 ] ;
	player_chain_multiply_matrix( &result, &rotation, matrix ) ;
	*matrix = result ;
	matrix->row[ 3 ] = translation ;
}

static float const player_chain_atan_coefficients[ 8 ] = {
	0.99999934F, -0.33329856F, 0.19946447F, -0.13908534F,
	0.09642004F, -0.055909887F, 0.02186123F, -0.004054058F
} ;

static float player_chain_atan2( float a, float b )
{
	int negA, negB, swap ;
	float numerator, denominator, ratio, ratioSquared, result ;

	negA = a < 0.0F ;
	if( negA ) a = -a ;
	negB = b < 0.0F ;
	if( negB ) b = -b ;
	if( b < a ){
		swap = 1 ;
		numerator = b - a ;
	}else{
		swap = 0 ;
		numerator = a - b ;
	}
	denominator = a + b ;
	ratio = numerator / denominator ;
	ratioSquared = ratio * ratio ;
	result = player_chain_atan_coefficients[ 7 ] ;
	result = result * ratioSquared + player_chain_atan_coefficients[ 6 ] ;
	result = result * ratioSquared + player_chain_atan_coefficients[ 5 ] ;
	result = result * ratioSquared + player_chain_atan_coefficients[ 4 ] ;
	result = result * ratioSquared + player_chain_atan_coefficients[ 3 ] ;
	result = result * ratioSquared + player_chain_atan_coefficients[ 2 ] ;
	result = result * ratioSquared + player_chain_atan_coefficients[ 1 ] ;
	result = result * ratioSquared + player_chain_atan_coefficients[ 0 ] ;
	result = result * ratio + 0.7853982F ;
	if( swap ) result = 1.5707964F - result ;
	if( negB ) result = 3.1415927F - result ;
	if( negA ) result = -result ;
	return result ;
}

static int player_chain_count_nearby( MGS00_PLAYER_CHAIN *chain )
{
	COL_OBJ *nearby ;
	FVECTOR difference ;
	int count ;

	count = 0 ;
	ACT_ResetCategory5() ;
	nearby = ACT_DrainCategory5UntilKind3() ;
	while( nearby != NULL ){
		if( ( nearby->frame_flags & MGS00_COL_FRAME_TARGET_REJECT ) == 0 &&
		    ( nearby->flags & 2U ) != 0 &&
		    ( nearby->flags & 0x2000U ) == 0 ){
			difference.vx = chain->anchor.vx -
				nearby->xform.row[ 3 ].vx ;
			difference.vy = chain->anchor.vy -
				nearby->xform.row[ 3 ].vy ;
			difference.vz = chain->anchor.vz -
				nearby->xform.row[ 3 ].vz ;
			if( player_chain_length_squared( &difference ) <
			    100000000.0F ) count++ ;
		}
		nearby = ACT_DrainCategory5UntilKind3() ;
	}
	return count ;
}

static void player_chain_solve_anchor(
	MGS00_PLAYER_CHAIN *chain )
{
	MGS00_CHARACTER *owner ;
	FVECTOR direction, ownerPoint, targetPoint ;
	FVECTOR cameraOwner, cameraTarget ;
	FMATRIX target, inverseCamera ;
	float dot, rate, distanceSquared, amount ;
	int bend, state, transition ;

	owner = &chain->owner->character ;
	state = chain->state ;
	transition = 0 ;
	dot = player_chain_dot( &owner->moveDirection,
		&chain->targetBasis.row[ 2 ] ) ;
	if( dot < 0.9848F ) chain->flags &= ~0x40U ;

	if( ( chain->flags & MGS00_PLAYER_CHAIN_LOCKED ) == 0 ){
		switch( state ){
		case 0:
			if( chain->stateTime == 0 ){
				chain->idleTime = 0 ;
				chain->values[ 1 ] = 0.0F ;
			}
			chain->values[ 0 ] *= 0.9F ;
			if( owner->moveInputNeutral != 0 && owner->cameraInputNeutral != 0 &&
			    owner->currentAction == MGS00_PLAYER_ACTION_GROUND && owner->groundBlocked == 0 &&
			    owner->groundLatch == 0 &&
			    owner->input->currentButtons == 0 ){
				chain->idleTime += 5 ;
			}else{
				chain->idleTime = 0 ;
			}
			if( ( chain->flags & MGS00_PLAYER_CHAIN_ALTERNATE_INIT ) != 0 &&
			    player_chain_dot(
				&chain->ownerMatrix->row[ 2 ],
				&chain->basis.row[ 2 ] ) <
			    0.999F ){
				chain->nextState = 1 ;
				transition = 1 ;
			}
			if( owner->moveInputNeutral != 0 || chain->idleTime < 150 ){
				chain->flags &= ~0x40U ;
			}
			if( ( chain->flags & 0x800U ) == 0 &&
			    chain->idleTime >= 50 ){
				chain->weights[ 4 ] =
					chain->weights[ 4 ] * 0.9F + 0.1F ;
			}
			break ;

		case 1:
			if( chain->stateTime == 0 ){
				chain->targetBasis = *chain->ownerMatrix ;
				chain->flags |= 0x40U ;
				chain->weights[ 4 ] = 1.0F ;
				chain->values[ 0 ] = 0.15F ;
			}
			chain->flags |= 0x18U ;
			chain->weights[ 0 ] = 1.0F ;
			chain->weights[ 1 ] = 1.0F ;
			if( owner->moveInputNeutral != 0 || owner->groundBlocked != 0 ||
			    owner->groundLatch != 0 ){
				chain->nextState = 2 ;
				transition = 1 ;
			}else{
				targetPoint =
					chain->ownerMatrix->row[ 3 ] ;
				if( owner->grounded != 0 ){
					targetPoint.vy += owner->motionBaseHeight -
						owner->motion->rootHeight ;
				}else if( owner->groundDistanceRaw <
				         owner->motionBaseHeight ){
					targetPoint.vy += owner->motionBaseHeight -
						owner->groundDistanceRaw ;
				}
				targetPoint.vy += 300.0F ;
				player_chain_lerp( &chain->anchor,
					&chain->anchor, &targetPoint, 0.5F ) ;
			}
			if( owner->moveInputNeutral != 0 ) chain->flags &= ~0x40U ;
			if( player_chain_dot(
			    &chain->ownerMatrix->row[ 2 ],
			    &chain->targetBasis.row[ 2 ] ) >
			    0.999F ){
				chain->nextState = 0 ;
				transition = 1 ;
			}
			break ;

		case 2:
			if( owner->moveInputNeutral != 0 ) chain->flags &= ~0x40U ;
			chain->flags |= 0x18U ;
			if( player_chain_dot(
			    &chain->ownerMatrix->row[ 2 ],
			    &chain->targetBasis.row[ 2 ] ) >
			    0.999F ){
				chain->nextState = 0 ;
				transition = 1 ;
			}
			break ;

		case 3:
			if( chain->stateTime == 0 ){
				chain->targetBasis = *chain->ownerMatrix ;
				chain->weights[ 4 ] = 1.0F ;
				chain->values[ 0 ] = 0.04F ;
			}
			chain->flags |= 0x28U ;
			chain->weights[ 0 ] = 1.0F ;
			chain->weights[ 1 ] = 1.0F ;
			targetPoint = chain->ownerMatrix->row[ 3 ] ;
			player_chain_lerp( &chain->anchor,
				&chain->anchor, &targetPoint, 0.03F ) ;
			if( owner->moveInputNeutral != 0 && owner->cameraInputNeutral != 0 &&
			    owner->groundBlocked == 0 && owner->groundLatch == 0 &&
			    owner->input->currentButtons == 0 &&
			    player_chain_dot(
				&chain->ownerMatrix->row[ 2 ],
				&chain->targetBasis.row[ 2 ] ) >
			    0.99985F ){
				chain->nextState = 0 ;
				transition = 1 ;
			}else if( ( chain->flags &
				MGS00_PLAYER_CHAIN_ALTERNATE_INIT ) != 0 ){
				chain->nextState = 1 ;
				transition = 1 ;
			}
			break ;
		}
	}else{
		chain->flags &= ~0x40U ;
		if( state == 0 ){
			if( chain->stateTime == 0 ){
				chain->weights[ 4 ] = 0.0F ;
				chain->values[ 0 ] = 0.15F ;
				chain->weights[ 5 ] = 0.0F ;
				if( CAM_ClipTestPoint(
				    chain->lockPoint.component ) != 0 ){
					chain->values[ 0 ] = 0.0F ;
					chain->nextState = 1 ;
					transition = 1 ;
				}
			}
			MGS00_PlayerFxSubtract( &direction, &chain->lockPoint,
				&chain->ownerMatrix->row[ 3 ] ) ;
			if( !player_chain_vector_is_zero( &direction ) ){
				player_chain_build_orientation(
					&chain->targetBasis, &direction ) ;
			}
			chain->weights[ 4 ] =
				chain->weights[ 4 ] * 0.8F + 0.2F ;
			chain->flags |= 0x8U ;
			if( player_chain_dot(
			    &chain->basis.row[ 2 ],
			    &chain->targetBasis.row[ 2 ] ) >
			    0.99985F ){
				chain->nextState = 1 ;
				chain->weights[ 5 ] = 0.05F ;
				transition = 1 ;
			}
		}else if( state == 1 ){
			bend = ( chain->flags & 0x8000U ) == 0 ;
			if( chain->stateTime == 0 ) chain->values[ 1 ] = 0.0F ;
			MGS00_PlayerFxSubtract( &direction, &chain->lockPoint,
				&chain->ownerMatrix->row[ 3 ] ) ;
			if( !player_chain_vector_is_zero( &direction ) ){
				player_chain_normalize( &direction ) ;
				ownerPoint = chain->ownerMatrix->row[ 3 ] ;
				targetPoint = chain->lockPoint ;
				ownerPoint.vy = 0.0F ;
				targetPoint.vy = 0.0F ;
				MT_InversMatrix( &inverseCamera,
					( FMATRIX * )CAM_GetMatrixPtr() ) ;
				player_chain_transform_point( &cameraTarget,
					&inverseCamera, &targetPoint ) ;
				player_chain_transform_point( &cameraOwner,
					&inverseCamera, &ownerPoint ) ;
				MGS00_PlayerFxSubtract( &ownerPoint, &cameraTarget,
					&cameraOwner ) ;
				distanceSquared =
					player_chain_length_squared( &ownerPoint ) ;
				if( cameraTarget.vz < 2000.0F ||
				    player_chain_dot( &direction,
					&chain->basis.row[ 2 ] ) <
				    0.0F || ( chain->flags & 0x8000U ) == 0 ){
					bend = 1 ;
				}
				player_chain_build_orientation(
					&chain->targetBasis, &direction ) ;
				if( owner->moveInputNeutral == 0 ) chain->stateTime = 0 ;
				if( chain->stateTime >= 300 ){
					direction.vx = -direction.vx ;
					direction.vy = -direction.vy ;
					direction.vz = -direction.vz ;
					ownerPoint = chain->camera.row[ 2 ] ;
					player_chain_build_orientation_up( &target,
						&direction, &ownerPoint ) ;
					chain->values[ 1 ] =
						chain->values[ 1 ] *
						0.98F + 0.002F ;
					player_chain_slerp_matrix(
						&chain->targetBasis, &target,
						chain->values[ 1 ] ) ;
				}
				if( bend ){
					amount = distanceSquared * 1.0e-8F ;
					if( amount < 0.005F ) amount = 0.0F ;
					if( amount > 0.2F ) amount = 0.2F ;
					chain->values[ 0 ] = chain->values[ 0 ] *
						0.8F + amount * 0.2F ;
					chain->weights[ 4 ] = 0.1F ;
				}else{
					chain->values[ 0 ] *= 0.95F ;
					chain->weights[ 4 ] = 0.1F ;
				}
			}
		}
	}
	if( transition ) chain->statePending = 1 ;

	if( ( chain->flags & 0x1000U ) != 0 ){
		chain->values[ 1 ] = chain->values[ 1 ] * 0.95F + 0.0005F ;
	}else{
		chain->values[ 1 ] = 0.0F ;
	}
	if( chain->values[ 1 ] > 0.0F ){
		direction = owner->actualVelocity ;
		direction.vy = 0.0F ;
		direction.vw = 1.0F ;
		if( !player_chain_vector_is_zero( &direction ) ){
			player_chain_normalize( &direction ) ;
			if( player_chain_dot(
			    &chain->basis.row[ 2 ],
			    &direction ) > -0.93969F ){
				player_chain_build_orientation( &target,
					&direction ) ;
				rate = chain->values[ 1 ] ;
				player_chain_slerp_matrix(
					&chain->basis, &target, rate ) ;
				player_chain_slerp_matrix(
					&chain->targetBasis, &target, rate ) ;
			}
		}
	}
	rate = chain->values[ 0 ] ;
	player_chain_slerp_matrix( &chain->basis,
		&chain->targetBasis, rate ) ;
}

static void player_chain_update_middle(
	MGS00_PLAYER_CHAIN *chain )
{
	FVECTOR axis, axisAngle, offset, quaternion, rotatedOffset ;
	FMATRIX rotation, rotated ;
	float angle, degrees, rate ;

	player_chain_update_input( chain ) ;
	if( chain->values[ 5 ] != 0.0F ){
		axis = chain->ownerMatrix->row[ 1 ] ;
		angle = chain->values[ 5 ] * 0.017453292F ;
		player_chain_rotate_matrix( &chain->basis,
			&axis, angle ) ;
		player_chain_rotate_matrix( &chain->targetBasis,
			&axis, angle ) ;
	}

	if( chain->values[ 3 ] != 0.0F ){
		angle = player_chain_limit_pitch( chain ) ;
		axis = chain->targetCamera.row[ 0 ] ;
		degrees = angle ;
		angle *= 0.017453292F ;
		MGS00_PlayerFxSubtract( &offset,
			&chain->targetCamera.row[ 3 ],
			&chain->anchor ) ;
		axisAngle = axis ;
		axisAngle.vw = angle ;
		MGS00_QuatSetValue( &quaternion, &axisAngle ) ;
		MT_QuatToMatrix( &rotation, &quaternion ) ;
		MGS00_PlayerFxTransformDirection( &rotatedOffset,
			&rotation, &offset ) ;
		player_chain_multiply_matrix( &rotated, &rotation,
			&chain->targetCamera ) ;
		chain->targetCamera = rotated ;
		MGS00_PlayerFxAdd( &chain->targetCamera.row[ 3 ],
			&chain->anchor, &rotatedOffset ) ;
		player_chain_normalize( &rotatedOffset ) ;
		if( MGS00_PlayerWork->timerReset == 4 ){
			rate = fabsf( degrees - 60.0F ) * 0.7F - 10.0F ;
		}else{
			rate = fabsf( degrees - 60.0F ) * 0.7F + 10.0F ;
		}
		MGS00_PlayerFxScale( &rotatedOffset, &rotatedOffset,
			degrees * rate ) ;
		MGS00_PlayerFxAdd( &chain->targetCamera.row[ 3 ],
			&chain->targetCamera.row[ 3 ],
			&rotatedOffset ) ;
	}
}

static void player_chain_update_left(
	MGS00_PLAYER_CHAIN *chain )
{
	MGS00_CHARACTER *owner ;
	MGS00_COLLISION_SEGMENT_QUERY query ;
	MGS00_COLLISION_HIT *hit, *specialHit ;
	COL_POLY *ground ;
	FVECTOR up, direction, local, push, axis, axisAngle, quaternion, offset ;
	FMATRIX basis, inverse, rotation, rotated ;
	float targetAngle, rate, angle ;
	int count, i, special ;

	owner = &chain->owner->character ;
	targetAngle = 0.2617994F ;
	rate = 1.0F ;
	if( owner->grounded != 0 &&
	    ( chain->flags & 0x01000000U ) == 0 ){
		up.vx = 0.0F ;
		up.vy = 1.0F ;
		up.vz = 0.0F ;
		up.vw = 0.0F ;
		player_chain_build_orientation( &basis,
			&chain->camera.row[ 2 ] ) ;
		query.start = chain->ownerMatrix->row[ 3 ] ;
		query.start.vx += basis.m[ 2 ][ 0 ] * 1000.0F ;
		query.start.vy += basis.m[ 2 ][ 1 ] * 1000.0F ;
		query.start.vz += basis.m[ 2 ][ 2 ] * 1000.0F ;
		query.start.vx += up.vx * 500.0F ;
		query.start.vy += up.vy * 500.0F ;
		query.start.vz += up.vz * 500.0F ;
		query.end = query.start ;
		query.end.vx -= up.vx * 1600.0F ;
		query.end.vy -= up.vy * 1600.0F ;
		query.end.vz -= up.vz * 1600.0F ;
		query.radius = 20.0F ;
		count = MGS00_CollisionTestSegment( &query, 0 ) ;
		special = 0 ;
		specialHit = NULL ;
		if( count > 0 ){
			MGS00_CollisionFinalize( &push, NULL ) ;
			for( i = 0 ; i < count ; i++ ){
				hit = MGS00_CollisionGetContact( ( u_int )i ) ;
				if( ( ( COL_POLY * )hit->polygon )->flags &
				    0x08000c00U ){
					special = 1 ;
					specialHit = hit ;
				}
			}
		}
		ground = owner->groundNode ;
		if( ground != NULL ){
			MT_InversMatrix( &inverse, &basis ) ;
			if( special ){
				direction.vx = specialHit->normal.vx +
					ground->normal.vx ;
				direction.vy = specialHit->normal.vy +
					ground->normal.vy ;
				direction.vz = specialHit->normal.vz +
					ground->normal.vz ;
				direction.vw = 0.0F ;
			}else{
				direction = ground->normal ;
			}
			MGS00_PlayerFxTransformDirection( &local, &inverse, &direction ) ;
			local.vx = 0.0F ;
			player_chain_normalize( &local ) ;
			if( local.vy > 1.0F ) local.vy = 1.0F ;
			targetAngle = GS_Acosf( local.vy ) * 0.8F + 0.2617994F ;
		}
	}

	if( ( owner->flags & 1U ) != 0 ){
		rate = 1.0F ;
	}else if( ( chain->flags & 0x18U ) != 0 ){
		rate = 0.3F ;
	}else if( owner->cameraInput.vx == 0.0F ){
		angle = player_chain_length_squared( &owner->velocity ) ;
		if( angle > 10000.0F ) rate = 0.05F ;
		else if( angle > 2500.0F ) rate = 0.035F ;
		else rate = 0.02F ;
	}
	if( ( chain->flags & MGS00_PLAYER_CHAIN_LOCKED ) != 0 ){
		MT_InversMatrix( &inverse, &chain->targetCamera ) ;
		MGS00_PlayerFxTransformPoint( &local, &inverse, &chain->lockPoint ) ;
		player_chain_normalize( &local ) ;
		angle = player_chain_atan2( local.vy, fabsf( local.vz ) ) ;
		targetAngle -= angle ;
	}
	if( rate > 1.0F ) rate = 1.0F ;
	chain->values[ 2 ] = chain->values[ 2 ] * ( 1.0F - rate ) +
		targetAngle * rate ;
	if( chain->values[ 2 ] != 0.0F ){
		axis = chain->targetCamera.row[ 0 ] ;

		MGS00_PlayerFxSubtract( &offset,
			&chain->targetCamera.row[ 3 ],
			&chain->anchor ) ;
		axisAngle = axis ;
		axisAngle.vw = chain->values[ 2 ] ;
		MGS00_QuatSetValue( &quaternion, &axisAngle ) ;
		MT_QuatToMatrix( &rotation, &quaternion ) ;
		chain->targetCamera.row[ 3 ] = offset ;
		player_chain_multiply_matrix( &rotated, &rotation,
			&chain->targetCamera ) ;
		chain->targetCamera = rotated ;
		MGS00_PlayerFxAdd( &chain->targetCamera.row[ 3 ],
			&chain->anchor,
			&chain->targetCamera.row[ 3 ] ) ;
		chain->targetCamera.m[ 3 ][ 3 ] = 1.0F ;
	}
}

static void player_chain_update_right(
	MGS00_PLAYER_CHAIN *chain )
{
	MGS00_COLLISION_SEGMENT_QUERY query ;
	MGS00_COLLISION_HIT *hit ;
	COL_POLY *polygon ;
	FVECTOR direction, normal, point, projected, correction ;
	FVECTOR screen, referenceUp ;
	FMATRIX target ;
	float dot, bestDistance ;
	u_int originalFlags ;
	int count, i, selected, projectedOnce ;
	int correctionCount ;

	originalFlags = chain->flags ;
	query.radius = 20.0F ;
	query.start = chain->targetCamera.row[ 3 ] ;
	query.end = chain->anchor ;
	count = MGS00_CollisionTestSegment( &query, 0x04000000U ) ;
	selected = 0 ;
	projectedOnce = 0 ;
	bestDistance = 10000.0F ;
	point = query.start ;
	normal.vx = 0.0F ;
	normal.vy = 0.0F ;
	normal.vz = 0.0F ;
	normal.vw = 0.0F ;
	MGS00_PlayerFxSubtract( &direction, &chain->anchor,
		&chain->targetCamera.row[ 3 ] ) ;
	if( count > 0 ){
		MGS00_CollisionFinalize( &correction, NULL ) ;
		player_chain_trace_collision_query( "primary", &query, count ) ;
		for( i = 0 ; i < count ; i++ ){
			hit = MGS00_CollisionGetContact( ( u_int )i ) ;
			if( !selected ){
				point = hit->point ;
				normal = hit->normal ;
			}
			polygon = ( COL_POLY * )hit->polygon ;
			if( ( polygon->flags & 0x00040000U ) == 0 ){
				selected = 1 ;
				if( hit->distance < bestDistance )
					bestDistance = hit->distance ;
			}else if( ( polygon->flags & 0x00004000U ) == 0 &&
			          player_chain_dot( &direction, &hit->normal ) <
			          0.0F && !projectedOnce ){
				CAM_ProjectPoint(
					screen.component,
					chain->anchor.component ) ;
				projectedOnce = 1 ;
			}
		}
	}else{
		player_chain_trace_collision_query( "primary", &query, count ) ;
	}

	if( selected ){
		player_chain_trace_collision_correction( "primary-pre", selected,
			&point, &normal,
			&chain->targetCamera.row[ 3 ] ) ;
		player_chain_normalize( &normal ) ;
		MGS00_PlayerFxSubtract( &projected,
			&chain->targetCamera.row[ 3 ], &point ) ;
		dot = player_chain_dot( &projected, &normal ) ;
		projected.vx -= normal.vx * dot ;
		projected.vy -= normal.vy * dot ;
		projected.vz -= normal.vz * dot ;
		point.vx += normal.vx * 20.0F ;
		point.vy += normal.vy * 20.0F ;
		point.vz += normal.vz * 20.0F ;
		MGS00_PlayerFxAdd( &correction, &point, &projected ) ;
		query.start = point ;
		query.end = correction ;
		query.radius = 20.0F ;
		player_chain_trace_collision_correction( "primary-projected", selected,
			&point, &normal, &correction ) ;
		correctionCount = MGS00_CollisionTestSegment( &query, 0x00044000U ) ;
		if( correctionCount > 0 ){
			MGS00_CollisionFinalize( &projected, NULL ) ;
			player_chain_trace_collision_query( "secondary", &query,
				correctionCount ) ;
			MGS00_PlayerFxAdd( &correction, &correction, &projected ) ;
		}else{
			player_chain_trace_collision_query( "secondary", &query,
				correctionCount ) ;
		}
		chain->targetCamera.row[ 3 ] = correction ;
		chain->targetCamera.m[ 3 ][ 3 ] = 1.0F ;
		player_chain_trace_collision_correction( "post", selected, &point,
			&normal, &correction ) ;

		MGS00_PlayerFxSubtract( &direction, &chain->anchor,
			&chain->targetCamera.row[ 3 ] ) ;
		if( !player_chain_vector_is_zero( &direction ) ){
			referenceUp =
				chain->targetCamera.row[ 1 ] ;
			player_chain_build_orientation_up( &target, &direction,
				&referenceUp ) ;
			player_chain_slerp_matrix( &chain->targetCamera,
				&target, 0.4F ) ;
		}

		if( ( originalFlags & 0x10000U ) == 0 ){
			if( ( chain->flags & 0xc00U ) == 0 )
				chain->weights[ 0 ] = 0.3F ;
			else
				chain->weights[ 0 ] = 0.4F ;
		}
		chain->flags |= 0x10000U ;
	}else{
		player_chain_trace_collision_correction( "post", selected, &point,
			&normal, &chain->targetCamera.row[ 3 ] ) ;
		if( ( originalFlags & 0x10000U ) != 0 ){
			if( ( chain->flags & 0xc00U ) == 0 &&
			    fabsf( chain->values[ 5 ] ) < 0.00001F ){
				chain->weights[ 0 ] = 0.0F ;
			}else{
				chain->weights[ 0 ] = 0.5F ;
			}
		}
		chain->flags &= ~0x10000U ;
	}

	chain->weights[ 0 ] = player_chain_recovery_rate(
		chain->weights[ 0 ], chain->flags ) ;
}

static void player_chain_update_dynamics(
	MGS00_PLAYER_CHAIN *chain )
{
	MGS00_CHARACTER *owner ;
	FMATRIX basis, inverse ;
	FVECTOR up, side, forward ;
	FVECTOR desired, ownerLocal, anchorLocal ;
	FVECTOR force, target ;
	float rate, limit, difference ;
	int count ;

	owner = &chain->owner->character ;
	chain->flags &= ~0x3000U ;
	basis = chain->camera ;
	up.vx = 0.0F ;
	up.vy = 1.0F ;
	up.vz = 0.0F ;
	up.vw = 0.0F ;
	player_chain_cross( &side, &up,
		&basis.row[ 2 ] ) ;
	player_chain_cross( &forward, &side, &up ) ;
	if( !player_chain_vector_is_zero( &side ) ){
		player_chain_normalize( &side ) ;
		player_chain_normalize( &forward ) ;
		basis.row[ 0 ] = side ;
		basis.row[ 1 ] = up ;
		basis.row[ 2 ] = forward ;
	}
	MT_InversMatrix( &inverse, &basis ) ;
	player_chain_lerp( &chain->limits[ 0 ], &chain->limits[ 0 ],
		&chain->limits[ 1 ], 0.06F ) ;

	desired.vx = 0.0F ;
	desired.vy = 0.0F ;
	desired.vw = 1.0F ;
	if( ( chain->flags & MGS00_PLAYER_CHAIN_MODEL_SECONDARY ) != 0 ){
		desired.vz = -3000.0F ;
	}else if( ( chain->flags & MGS00_PLAYER_CHAIN_LOCKED ) == 0 ){
		if( ( chain->flags & MGS00_PLAYER_CHAIN_MODEL_PRIMARY ) != 0 ){
			desired.vz = -10000.0F ;
		}else{
			desired.vz = -5000.0F ;
		}
	}else{
		count = player_chain_count_nearby( chain ) ;
		desired.vz = -3000.0F - ( float )count * 200.0F ;
		if( ( ( chain->flags & 0x8000U ) == 0 ||
		      chain->state == 0 ) &&
		    desired.vz > -5000.0F ) desired.vz = -5000.0F ;
		if( desired.vz < -8000.0F ) desired.vz = -8000.0F ;
	}
	chain->limits[ 1 ] = desired ;

	chain->weights[ 2 ] =
		( owner->flags & 1U ) != 0 ? 1.0F : 0.3F ;
	chain->weights[ 3 ] =
		( owner->flags & 1U ) != 0 ? 1.0F : 0.8F ;
	desired.vx = 0.0F ;
	desired.vy = chain->ownerMatrix->m[ 3 ][ 1 ] ;
	if( owner->grounded != 0 ){
		desired.vy += owner->motionBaseHeight - owner->motion->rootHeight ;
	}else{
		if( owner->groundDistanceRaw < owner->motionBaseHeight ){
			desired.vy += owner->motionBaseHeight -
				owner->groundDistanceRaw ;
		}
	}
	desired.vy += 300.0F ;
	desired.vz = 0.0F ;
	desired.vw = 1.0F ;
	desired.vx += chain->basis.m[ 1 ][ 0 ] *
		chain->limits[ 0 ].vy ;
	desired.vy += chain->basis.m[ 1 ][ 1 ] *
		chain->limits[ 0 ].vy ;
	desired.vz += chain->basis.m[ 1 ][ 2 ] *
		chain->limits[ 0 ].vy ;
	rate = chain->weights[ 2 ] ;
	if( rate > 1.0F ) rate = 1.0F ;
	chain->anchor.vy = chain->anchor.vy *
		( 1.0F - rate ) + desired.vy * rate ;
	player_chain_transform_point( &ownerLocal, &inverse,
		&chain->ownerMatrix->row[ 3 ] ) ;
	player_chain_transform_point( &anchorLocal, &inverse,
		&chain->anchor ) ;

	limit = ( chain->flags & MGS00_PLAYER_CHAIN_LOCKED ) != 0 ?
		0.0F : 200.0F ;
	difference = ownerLocal.vx - anchorLocal.vx ;
	if( difference > limit ){
		target = ownerLocal ;
		target.vx = ownerLocal.vx - limit ;
		rate = chain->weights[ 3 ] ;
		if( rate > 1.0F ) rate = 1.0F ;
		anchorLocal.vx = anchorLocal.vx * ( 1.0F - rate ) +
			target.vx * rate ;
		if( difference > limit +
		    ( owner->moveInputNeutral != 0 ||
		      ( owner->flags & 0x00020000U ) != 0 ? 100.0F : 8.0F ) ){
			chain->flags |= 0x1000U ;
		}
	}else if( difference < -limit ){
		target = ownerLocal ;
		target.vx = ownerLocal.vx + limit ;
		rate = chain->weights[ 3 ] ;
		if( rate > 1.0F ) rate = 1.0F ;
		anchorLocal.vx = anchorLocal.vx * ( 1.0F - rate ) +
			target.vx * rate ;
		if( difference < -limit -
		    ( owner->moveInputNeutral != 0 ||
		      ( owner->flags & 0x00020000U ) != 0 ? 100.0F : 8.0F ) ){
			chain->flags |= 0x1000U ;
		}
	}

	limit = ( chain->flags & MGS00_PLAYER_CHAIN_LOCKED ) != 0 ?
		0.0F : 400.0F ;
	difference = ownerLocal.vz - anchorLocal.vz ;
	if( difference > limit ){
		target = ownerLocal ;
		target.vz = ownerLocal.vz - limit ;
		rate = chain->weights[ 3 ] ;
		if( rate > 1.0F ) rate = 1.0F ;
		anchorLocal.vz = anchorLocal.vz * ( 1.0F - rate ) +
			target.vz * rate ;
		if( difference > limit +
		    ( owner->moveInputNeutral != 0 ||
		      ( owner->flags & 0x00020000U ) != 0 ? 100.0F : 8.0F ) ){
			chain->flags |= 0x2000U ;
		}
	}else if( difference < -limit ){
		target = ownerLocal ;
		target.vz = ownerLocal.vz + limit ;
		rate = chain->weights[ 3 ] ;
		if( rate > 1.0F ) rate = 1.0F ;
		anchorLocal.vz = anchorLocal.vz * ( 1.0F - rate ) +
			target.vz * rate ;
		if( difference < -limit -
		    ( owner->moveInputNeutral != 0 ||
		      ( owner->flags & 0x00020000U ) != 0 ? 100.0F : 8.0F ) ){
			chain->flags |= 0x2000U ;
		}
	}
	player_chain_transform_point( &chain->anchor, &basis,
		&anchorLocal ) ;

	chain->previousEye = chain->eye ;
	if( ( chain->flags & 0x4000U ) == 0 ){
		force.vx = chain->basis.m[ 0 ][ 0 ] *
			chain->limits[ 0 ].vx +
			chain->basis.m[ 2 ][ 0 ] *
			chain->limits[ 0 ].vz ;
		force.vy = chain->basis.m[ 0 ][ 1 ] *
			chain->limits[ 0 ].vx +
			chain->basis.m[ 2 ][ 1 ] *
			chain->limits[ 0 ].vz ;
		force.vz = chain->basis.m[ 0 ][ 2 ] *
			chain->limits[ 0 ].vx +
			chain->basis.m[ 2 ][ 2 ] *
			chain->limits[ 0 ].vz ;
		force.vw = 0.0F ;

		target.vx = chain->anchor.vx + force.vx ;
		target.vy = chain->anchor.vy + force.vy ;
		target.vz = chain->anchor.vz + force.vz ;
		target.vw = chain->anchor.vw ;
		chain->eyeTarget = target ;
		rate = chain->weights[ 4 ] ;
		if( rate > 1.0F ) rate = 1.0F ;
		player_chain_lerp( &chain->eye,
			&chain->eye, &chain->eyeTarget, rate ) ;
	}

	chain->previousLookAt = chain->lookAt ;
	if( ( chain->flags & MGS00_PLAYER_CHAIN_LOCKED ) == 0 ){
		chain->lookAtTarget = chain->anchor ;
		chain->weights[ 6 ] = chain->weights[ 6 ] *
			0.99F + 0.003F ;
		rate = chain->weights[ 6 ] ;
		if( rate > 1.0F ) rate = 1.0F ;
		chain->weights[ 5 ] = chain->weights[ 5 ] * ( 1.0F - rate ) +
			rate ;
	}else if( chain->state == 1 ||
	         chain->nextState == 1 ){
		force.vx = chain->lockPoint.vx - chain->eye.vx ;
		force.vy = chain->lockPoint.vy - chain->eye.vy ;
		force.vz = chain->lockPoint.vz - chain->eye.vz ;
		rate = ( chain->flags & 0x8000U ) != 0 ? 0.5F : 0.2F ;
		force.vx *= rate ;
		force.vy *= rate ;
		force.vz *= rate ;
		if( chain->lockPoint.vy < chain->anchor.vy ){
			force.vy *= 0.1F ;
		}else{
			force.vy *= 0.5F ;
		}
		chain->lookAtTarget.vx = chain->eye.vx + force.vx ;
		chain->lookAtTarget.vy = chain->eye.vy + force.vy ;
		chain->lookAtTarget.vz = chain->eye.vz + force.vz ;
		chain->lookAtTarget.vw = chain->eye.vw ;
		rate = ( chain->flags & 0x8000U ) != 0 ? 0.06F : 0.2F ;
		if( owner->grounded == 0 ) rate = 0.2F ;
		chain->weights[ 5 ] = chain->weights[ 5 ] * 0.8F +
			rate * 0.2F ;
		chain->weights[ 6 ] = 0.005F ;
	}else{
		chain->lookAtTarget = chain->anchor ;
		chain->weights[ 5 ] = chain->weights[ 5 ] * 0.75F + 0.25F ;
	}
	rate = chain->weights[ 5 ] ;
	if( rate > 1.0F ) rate = 1.0F ;
	player_chain_lerp( &chain->lookAt,
		&chain->lookAt, &chain->lookAtTarget, rate ) ;
}

static void player_chain_action0(
	MGS00_PLAYER_CHAIN *chain )
{
	FVECTOR oldTranslation ;
	FVECTOR oldRotation ;
	FVECTOR newRotation ;
	FVECTOR row ;
	float rate ;

	chain->previousCamera = chain->camera ;
	player_chain_solve_anchor( chain ) ;
	player_chain_update_dynamics( chain ) ;

	player_chain_identity( &chain->targetCamera ) ;
	chain->targetCamera.row[ 1 ] =
		chain->basis.row[ 1 ] ;
	chain->targetCamera.row[ 3 ] =
		chain->eye ;
	row.vx = chain->lookAt.vx - chain->eye.vx ;
	row.vy = chain->lookAt.vy - chain->eye.vy ;
	row.vz = chain->lookAt.vz - chain->eye.vz ;
	row.vw = chain->lookAt.vw - chain->eye.vw ;
	player_chain_normalize( &row ) ;
	chain->targetCamera.row[ 2 ] = row ;
	player_chain_cross( &row,
		&chain->targetCamera.row[ 1 ],
		&chain->targetCamera.row[ 2 ] ) ;
	player_chain_normalize( &row ) ;
	chain->targetCamera.row[ 0 ] = row ;
	player_chain_cross( &row,
		&chain->targetCamera.row[ 2 ],
		&chain->targetCamera.row[ 0 ] ) ;
	if( player_chain_vector_is_zero( &row ) ){
		player_chain_identity( &chain->targetCamera ) ;
	}else{
		player_chain_normalize( &row ) ;
		chain->targetCamera.row[ 1 ] = row ;
	}

	player_chain_update_left( chain ) ;
	player_chain_update_middle( chain ) ;
	player_chain_update_right( chain ) ;
	if( ( chain->owner->character.flags & 1U ) != 0 ){
		chain->camera = chain->targetCamera ;
	}else{
		rate = chain->weights[ 0 ] ;
		if( rate > 1.0F ) rate = 1.0F ;
		player_chain_lerp(
			&chain->camera.row[ 3 ],
			&chain->camera.row[ 3 ],
			&chain->targetCamera.row[ 3 ], rate ) ;
		chain->camera.m[ 3 ][ 3 ] = 1.0F ;
		oldTranslation = chain->camera.row[ 3 ] ;
		MT_MatrixToQuat( &oldRotation, &chain->camera ) ;
		MT_MatrixToQuat( &newRotation, &chain->targetCamera ) ;
		rate = chain->weights[ 1 ] ;
		if( rate > 1.0F ) rate = 1.0F ;
		MT_QuatSlerp( rate, &newRotation, &oldRotation,
			&newRotation ) ;
		MT_QuatNormalize( &newRotation, &newRotation ) ;
		MT_QuatToMatrix( &chain->camera, &newRotation ) ;
		chain->camera.row[ 3 ] = oldTranslation ;
	}
	if( ( chain->flags & 0xc0U ) == 0 ){
		chain->inputCamera = chain->camera ;
	}
}

static void player_chain_action1(
	MGS00_PLAYER_CHAIN *chain )
{
	( void )chain ;
}

static void player_chain_clear_frame_flags(
	MGS00_PLAYER_CHAIN *chain )
{
	chain->flags &= 0xf8fdbc41U ;
}

void MGS00_PlayerChainUpdate(
	MGS00_PLAYER_CHAIN *chain )
{
	FVECTOR difference ;

	if( ( chain->flags & MGS00_PLAYER_CHAIN_LOCKED ) != 0 ){
		difference.vx = chain->ownerMatrix->m[ 3 ][ 0 ] -
			chain->lockPoint.vx ;
		difference.vy = chain->ownerMatrix->m[ 3 ][ 1 ] -
			chain->lockPoint.vy ;
		difference.vz = chain->ownerMatrix->m[ 3 ][ 2 ] -
			chain->lockPoint.vz ;
		chain->values[ 6 ] = difference.vx * difference.vx +
			difference.vy * difference.vy +
			difference.vz * difference.vz ;
		if( chain->values[ 6 ] < 16000000.0F ) chain->flags |= 0x8000U ;
		else chain->flags &= ~0x8000U ;
	}else{
		chain->values[ 6 ] = 1.0e14F ;
		chain->flags &= ~0x8000U ;
	}

	if( chain->statePending != 0 ){
		chain->state = chain->nextState ;
		chain->stateTime = 0 ;
		chain->statePending = 0 ;
	}
	if( chain->mode == 0 ){
		player_chain_action0( chain ) ;
	}else if( chain->mode == 1 ){
		player_chain_action1( chain ) ;
	}
	chain->stateTime += 5 ;
	if( ( chain->flags & MGS00_PLAYER_CHAIN_ACTIVE ) == 0 ){
		CAM_SetActiveDefault( &chain->camera ) ;
	}
	player_chain_trace_camera( chain ) ;
	player_chain_clear_frame_flags( chain ) ;
}
