/* Sticking the player to the floor: the blob shadow projected under the model,
   and the ground callback that orients the character to the surface it is
   standing on. */

#include "player_shadow.h"
#include "pc_runtime.h"
#include "player.h"
#include "player_effect_math.h"
#include "model_binding.h"
#include "stage_math.h"
#include "overlay_collision.h"
#include "overlay_helpers.h"
#include "../../include/packed_math.h"
#include "../../game/camera.h"
#include "../../game/game.h"
#include "../../system/libmt/libmt.h"

#include <math.h>
#include "mgs_mathf.h"
#include <stddef.h>
#include <string.h>

typedef char mgs00_player_shadow_layout_check[
	sizeof( MGS00_PLAYER_SHADOW_WORK ) == 0x8 + 10 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_SHADOW_WORK, flags ) == 0x8 + sizeof( void * ) &&
	offsetof( MGS00_PLAYER_SHADOW_WORK, part ) == 0x8 + 2 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_SHADOW_WORK, alpha ) == 0x8 + 6 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_SHADOW_WORK, model ) == 0x8 + 7 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_SHADOW_WORK, motion ) == 0x8 + 8 * sizeof( void * ) &&
	sizeof( MGS00_PLAYER_SHADOW ) == 0x20 + 20 * sizeof( void * ) &&
	offsetof( MGS00_PLAYER_SHADOW, work ) == 0x18 + 10 * sizeof( void * ) &&
	sizeof( MGS00_PLAYER_SHADOW_ATTRIBUTE ) == 0x10 ? 1 : -1 ] ;

static FVECTOR const PlayerGroundUp = { 0.0F, 1.0F, 0.0F, 0.0F } ;

static void player_shadow_destruct_callback( void *object, u_long flags )
{
	MGS00_PlayerShadowDestruct( object, flags ) ;
}

static void player_shadow_update_callback( void *object )
{
	MGS00_PlayerShadowUpdate( object ) ;
}


ACT_VTABLE const MGS00_PlayerShadowMethodTable = {
	.destroy = player_shadow_destruct_callback,
	.update = player_shadow_update_callback
} ;


static int player_shadow_buffer_index( GS_MESH_PART *part )
{
	return part->bufferClock ;
}

static void player_shadow_set_buffer_index( GS_MESH_PART *part, int index )
{
	part->bufferClock = index ;
}

static float player_shadow_dot( FVECTOR const *left,
	FVECTOR const *right )
{
	return left->vx * right->vx + left->vy * right->vy +
		left->vz * right->vz ;
}

static void player_shadow_normalize( FVECTOR *vector )
{
	float lengthSquared ;
	float inverse ;

	lengthSquared = player_shadow_dot( vector, vector ) ;
	if( lengthSquared > MGS00_PLAYER_SHADOW_EPSILON ){
		inverse = 1.0F / sqrtf( lengthSquared ) ;
		vector->vx *= inverse ;
		vector->vy *= inverse ;
		vector->vz *= inverse ;
		vector->vw *= inverse ;
	}
}

static void player_shadow_quaternion_between( FVECTOR *out,
	FVECTOR const *from, FVECTOR const *to )
{
	FVECTOR cross ;
	float dot, scale, length ;

	dot = player_shadow_dot( from, to ) ;
	if( dot > -0.99999F ){
		cross.vx = from->vy * to->vz - from->vz * to->vy ;
		cross.vy = from->vz * to->vx - from->vx * to->vz ;
		cross.vz = from->vx * to->vy - from->vy * to->vx ;
		length = sqrtf( ( dot + 1.0F ) * 2.0F ) ;
		scale = 1.0F / length ;
		out->vx = cross.vx * scale ;
		out->vy = cross.vy * scale ;
		out->vz = cross.vz * scale ;
		out->vw = length * 0.5F ;
	}else{
		if( from->vx * from->vx + from->vy * from->vy < 1.0e-6F ){
			cross.vx = -from->vz ;
			cross.vy = 0.0F ;
			cross.vz = from->vx ;
		}else{
			cross.vx = -from->vy ;
			cross.vy = from->vx ;
			cross.vz = 0.0F ;
		}
		cross.vw = 0.0F ;
		player_shadow_normalize( &cross ) ;
		*out = cross ;
		out->vw = 0.0F ;
	}
}

static void player_shadow_rotate( FVECTOR *out, FMATRIX const *matrix,
	FVECTOR const *vector )
{
	FVECTOR result ;

	result.vx = matrix->m[ 0 ][ 0 ] * vector->vx +
		matrix->m[ 1 ][ 0 ] * vector->vy +
		matrix->m[ 2 ][ 0 ] * vector->vz ;
	result.vy = matrix->m[ 0 ][ 1 ] * vector->vx +
		matrix->m[ 1 ][ 1 ] * vector->vy +
		matrix->m[ 2 ][ 1 ] * vector->vz ;
	result.vz = matrix->m[ 0 ][ 2 ] * vector->vx +
		matrix->m[ 1 ][ 2 ] * vector->vy +
		matrix->m[ 2 ][ 2 ] * vector->vz ;
	result.vw = vector->vw ;
	*out = result ;
}

static void player_shadow_rotate_y( FVECTOR *out, FVECTOR const *vector,
	float angle )
{
	float cosine, sine ;
	FVECTOR result ;

	cosine = GS_Cosf( angle ) ;
	sine = GS_Sinf( angle ) ;
	result.vx = vector->vx * cosine + vector->vz * sine ;
	result.vy = vector->vy ;
	result.vz = vector->vz * cosine - vector->vx * sine ;
	result.vw = vector->vw ;
	*out = result ;
}

static void player_shadow_set_visible( GS_MESH_PART *part, int visible )
{
	if( visible ){
		part->flags &= ~DG_PRIM2_INVISIBLE ;
	}else{
		part->flags |= DG_PRIM2_INVISIBLE ;
	}
}


void MGS00_PlayerShadowConstruct(
	MGS00_PLAYER_SHADOW *shadow )
{
	ACT_InitNodeBase( &shadow->actor ) ;
	shadow->actor.vtable = &MGS00_PlayerShadowMethodTable ;
	shadow->work.flags = NULL ;
	shadow->work.part[ 0 ] = NULL ;
	shadow->work.part[ 1 ] = NULL ;
	shadow->work.part[ 2 ] = NULL ;
	shadow->work.part[ 3 ] = NULL ;
	shadow->work.model = NULL ;
	shadow->work.motion = NULL ;
}

int MGS00_PlayerShadowUpdateWork(
	MGS00_PLAYER_SHADOW_WORK *work )
{
	static FVECTOR const forward = { 0.0F, 0.0F, -1.0F, 0.0F } ;
	static FVECTOR const up = { 0.0F, 1.0F, 0.0F, 0.0F } ;
	static FVECTOR const ambientShape[ 4 ] = {
		{ -200.0F, 0.0F,  200.0F, 0.0F },
		{  200.0F, 0.0F,  200.0F, 0.0F },
		{ -200.0F, 0.0F, -400.0F, 0.0F },
		{  200.0F, 0.0F, -400.0F, 0.0F }
	} ;
	static FVECTOR const localShape[ 4 ] = {
		{ -200.0F, 0.0F,  200.0F, 0.0F },
		{  200.0F, 0.0F,  200.0F, 0.0F },
		{ -200.0F, 0.0F, -200.0F, 0.0F },
		{  200.0F, 0.0F, -200.0F, 0.0F }
	} ;
	FVECTOR foot[ 2 ], root, hit[ 2 ], line[ 3 ] ;
	FVECTOR direction, quat, scaled, transformed[ 4 ] ;
	FVECTOR running, offset, rotatedOffset ;
	FMATRIX directionMatrix, floorMatrix ;
	COL_POLY *floor[ 2 ] ;
	GS_MESH_PART *part ;
	FVECTOR *vertices ;
	MGS00_PLAYER_SHADOW_ATTRIBUTE *attributes ;
	float height[ 2 ], size[ 2 ], alphaScale[ 2 ], alpha ;
	int flags, buffer, footIndex, row, vertex, i ;

	for( i = 0 ; i < 4 ; i++ ){
		part = work->part[ i ] ;
		player_shadow_set_buffer_index( part,
			1 - player_shadow_buffer_index( part ) ) ;
	}
	flags = *work->flags ;
	player_shadow_set_visible( work->part[ 0 ],
		( flags & MGS00_PLAYER_SHADOW_AMBIENT ) != 0 ) ;
	player_shadow_set_visible( work->part[ 1 ],
		( flags & MGS00_PLAYER_SHADOW_AMBIENT ) != 0 ) ;
	player_shadow_set_visible( work->part[ 2 ],
		( flags & MGS00_PLAYER_SHADOW_LOCAL ) != 0 ) ;
	player_shadow_set_visible( work->part[ 3 ],
		( flags & MGS00_PLAYER_SHADOW_LOCAL ) != 0 ) ;
	if( ( flags & 0x30 ) == 0 ) return 0 ;

	foot[ 0 ] = work->model->worldMats[ 17 ].row[ 3 ] ;
	foot[ 1 ] = work->model->worldMats[ 21 ].row[ 3 ] ;
	root = *( FVECTOR * )( void * )work->model->worldMats[ 1 ].m[ 0 ] ;
	root.vy -= work->motion->rootHeight ;

	for( footIndex = 0 ; footIndex < 2 ; footIndex++ ){
		line[ 0 ] = foot[ footIndex ] ;
		line[ 1 ] = foot[ footIndex ] ;
		line[ 0 ].vy += MGS00_PLAYER_SHADOW_PROBE_ABOVE ;
		line[ 1 ].vy -= MGS00_PLAYER_SHADOW_PROBE_BELOW ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		hit[ footIndex ].vx = 0.0F ;
		hit[ footIndex ].vy = MGS00_PLAYER_SHADOW_MISS_HEIGHT ;
		hit[ footIndex ].vz = 0.0F ;
		hit[ footIndex ].vw = 0.0F ;
		floor[ footIndex ] = COL_LineCheck(
			line, &hit[ footIndex ], 0 ) ;
		player_shadow_set_visible( work->part[ footIndex ],
			floor[ footIndex ] != NULL ) ;
		player_shadow_set_visible( work->part[ footIndex + 2 ],
			floor[ footIndex ] != NULL ) ;
	}
	if( ( work->part[ 0 ]->flags & DG_PRIM2_INVISIBLE ) != 0 &&
	    ( work->part[ 1 ]->flags & DG_PRIM2_INVISIBLE ) != 0 ){
		return 0 ;
	}
	for( footIndex = 0 ; footIndex < 2 ; footIndex++ ){
		height[ footIndex ] = foot[ footIndex ].vy - hit[ footIndex ].vy ;
		if( height[ footIndex ] < 0.0F ) height[ footIndex ] = 0.0F ;
		if( height[ footIndex ] < MGS00_PLAYER_SHADOW_HEIGHT_LIMIT ){
			size[ footIndex ] = 1.0F ;
			alphaScale[ footIndex ] = 1.0F ;
		}else{
			size[ footIndex ] = 1.0F + height[ footIndex ] *
				MGS00_PLAYER_SHADOW_SIZE_RATE ;
			alphaScale[ footIndex ] = 1.0F /
				( 1.0F + height[ footIndex ] *
				MGS00_PLAYER_SHADOW_ALPHA_RATE ) ;
		}
	}

	if( ( flags & MGS00_PLAYER_SHADOW_AMBIENT ) != 0 ){
		for( footIndex = 0 ; footIndex < 2 ; footIndex++ ){
			part = work->part[ footIndex ] ;
			if( ( part->flags & DG_PRIM2_INVISIBLE ) != 0 ) continue ;
			buffer = player_shadow_buffer_index( part ) ;
			vertices = part->vertexBuf[ buffer ] ;
			attributes = ( MGS00_PLAYER_SHADOW_ATTRIBUTE * )
				part->attributeBuf[ buffer ] ;
			direction.vx = root.vx - hit[ footIndex ].vx ;
			direction.vy = root.vy - hit[ footIndex ].vy ;
			direction.vz = root.vz - hit[ footIndex ].vz ;
			direction.vw = root.vw - hit[ footIndex ].vw ;
			player_shadow_normalize( &direction ) ;
			player_shadow_quaternion_between( &quat, &forward, &direction ) ;
			MT_QuatToMatrix( &directionMatrix, &quat ) ;
			player_shadow_quaternion_between( &quat, &up,
				&floor[ footIndex ]->normal ) ;
			MT_QuatToMatrix( &floorMatrix, &quat ) ;
			for( vertex = 0 ; vertex < 4 ; vertex++ ){
				scaled.vx = ambientShape[ vertex ].vx * size[ footIndex ] ;
				scaled.vy = ambientShape[ vertex ].vy * size[ footIndex ] ;
				scaled.vz = ambientShape[ vertex ].vz * size[ footIndex ] ;
				scaled.vw = ambientShape[ vertex ].vw * size[ footIndex ] ;
				player_shadow_rotate( &transformed[ vertex ],
					&directionMatrix, &scaled ) ;
				player_shadow_rotate( &transformed[ vertex ],
					&floorMatrix, &transformed[ vertex ] ) ;
			}
			running.vx = direction.vx * MGS00_PLAYER_SHADOW_DIRECTION ;
			running.vy = direction.vy * MGS00_PLAYER_SHADOW_DIRECTION ;
			running.vz = direction.vz * MGS00_PLAYER_SHADOW_DIRECTION ;
			running.vw = direction.vw * MGS00_PLAYER_SHADOW_DIRECTION ;
			alpha = work->alpha * MGS00_PLAYER_SHADOW_ALPHA *
				alphaScale[ footIndex ] ;
			for( row = 0 ; row < 3 ; row++ ){
				if( ( flags & MGS00_PLAYER_SHADOW_SPREAD ) != 0 ){
					offset.vx = 0.0F ; offset.vy = 0.0F ;
					offset.vz = height[ footIndex ] *
						MGS00_PLAYER_SHADOW_OFFSET_RATE ;
					offset.vw = 0.0F ;
					player_shadow_rotate_y( &rotatedOffset, &offset,
						row * MGS00_PLAYER_SHADOW_TWO_PI_OVER_THREE ) ;
					running.vx += rotatedOffset.vx ;
					running.vy += rotatedOffset.vy ;
					running.vz += rotatedOffset.vz ;
					running.vw += rotatedOffset.vw ;
				}
				for( vertex = 0 ; vertex < 4 ; vertex++ ){
					vertices->vx = transformed[ vertex ].vx +
						running.vx + hit[ footIndex ].vx ;
					vertices->vy = transformed[ vertex ].vy +
						running.vy + hit[ footIndex ].vy + 64.0F + row ;
					vertices->vz = transformed[ vertex ].vz +
						running.vz + hit[ footIndex ].vz ;
					vertices->vw = transformed[ vertex ].vw +
						running.vw + hit[ footIndex ].vw ;
					attributes->a = ( short )( int )alpha ;
					vertices++ ; attributes++ ;
				}
			}
		}
	}

	if( ( flags & MGS00_PLAYER_SHADOW_LOCAL ) != 0 ){
		for( footIndex = 0 ; footIndex < 2 ; footIndex++ ){
			part = work->part[ footIndex + 2 ] ;
			if( ( part->flags & DG_PRIM2_INVISIBLE ) != 0 ) continue ;
			buffer = player_shadow_buffer_index( part ) ;
			vertices = part->vertexBuf[ buffer ] ;
			attributes = ( MGS00_PLAYER_SHADOW_ATTRIBUTE * )
				part->attributeBuf[ buffer ] ;
			player_shadow_quaternion_between( &quat, &up,
				&floor[ footIndex ]->normal ) ;
			MT_QuatToMatrix( &floorMatrix, &quat ) ;
			for( vertex = 0 ; vertex < 4 ; vertex++ ){
				player_shadow_rotate( &transformed[ vertex ], &floorMatrix,
					&localShape[ vertex ] ) ;
			}
			alpha = work->alpha * MGS00_PLAYER_SHADOW_ALPHA *
				alphaScale[ footIndex ] ;
			for( row = 0 ; row < 3 ; row++ ){
				if( ( flags & MGS00_PLAYER_SHADOW_SPREAD ) != 0 &&
				    alphaScale[ footIndex ] != 1.0F ){
					direction.vx = work->model->light[ 0 ].m[ 0 ][ row ] ;
					direction.vy = work->model->light[ 0 ].m[ 1 ][ row ] ;
					direction.vz = work->model->light[ 0 ].m[ 2 ][ row ] ;
				}else{
					direction.vx = work->model->light[ 0 ].m[ 0 ][ 0 ] ;
					direction.vy = work->model->light[ 0 ].m[ 1 ][ 0 ] ;
					direction.vz = work->model->light[ 0 ].m[ 2 ][ 0 ] ;
				}
				direction.vw = 0.0F ;
				player_shadow_normalize( &direction ) ;
				running.vx = direction.vx * -100.0F ;
				running.vy = direction.vy * -100.0F ;
				running.vz = direction.vz * -100.0F ;
				running.vw = direction.vw * -100.0F ;
				if( ( flags & MGS00_PLAYER_SHADOW_SPREAD ) != 0 &&
				    alphaScale[ footIndex ] != 1.0F ){
					offset.vx = 0.0F ; offset.vy = 0.0F ;
					offset.vz = 0.0F ; offset.vw = 0.0F ;
					player_shadow_rotate_y( &rotatedOffset, &offset,
						8.3775806F ) ;
					running.vx += rotatedOffset.vx ;
					running.vy += rotatedOffset.vy ;
					running.vz += rotatedOffset.vz ;
					running.vw += rotatedOffset.vw ;
				}
				for( vertex = 0 ; vertex < 4 ; vertex++ ){
					vertices->vx = transformed[ vertex ].vx +
						running.vx + hit[ footIndex ].vx ;
					vertices->vy = transformed[ vertex ].vy +
						running.vy + hit[ footIndex ].vy + 64.0F + row ;
					vertices->vz = transformed[ vertex ].vz +
						running.vz + hit[ footIndex ].vz ;
					vertices->vw = transformed[ vertex ].vw +
						running.vw + hit[ footIndex ].vw ;
					attributes->a = ( short )( int )alpha ;
					vertices++ ; attributes++ ;
				}
			}
		}
	}
	return 0 ;
}

void MGS00_PlayerShadowUpdate(
	MGS00_PLAYER_SHADOW *shadow )
{
	if( MGS00_PlayerShadowUpdateWork( &shadow->work ) < 0 ){
		ACT_DestroyNode( &shadow->actor ) ;
	}
}

void MGS00_PlayerShadowReleaseParts(
	MGS00_PLAYER_SHADOW_WORK *work )
{
	int i ;

	for( i = 0 ; i < MGS00_PLAYER_SHADOW_PART_COUNT ; i++ ){
		TEX_ReleaseTexturePage( work->part[ i ] ) ;
		GS_FreeMeshPart( work->part[ i ] ) ;
	}
}

void MGS00_PlayerShadowDestruct( MGS00_PLAYER_SHADOW *shadow,
	u_long flags )
{
	shadow->actor.vtable = &MGS00_PlayerShadowMethodTable ;
	MGS00_PlayerShadowReleaseParts( &shadow->work ) ;
	ACT_ReleaseNode( &shadow->actor, 0 ) ;
	if( ( flags & 1 ) != 0 &&
	    ( shadow->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( shadow ) ;
	}
}

int MGS00_PlayerShadowInit( float alpha, MGS00_PLAYER_SHADOW_WORK *work,
	AN_MODEL *model, MGS00_MOTION *motion,
	int *flags )
{
	DG_TEX *texture ;
	GS_MESH_PART *part ;
	FVECTOR *vertices ;
	MGS00_PLAYER_SHADOW_ATTRIBUTE *attributes, *attribute ;
	u_long64 packetWord ;
	int u0, v0, u1, v1, initialAlpha ;
	int i, row, vertex ;

	work->model = model ;
	work->motion = motion ;
	work->alpha = alpha ;
	texture = DG_GetTexture( STR_Strcode(
		( u_char const * )"foot_shadow_alp_ovl" ) ) ;
	u0 = ( int )( texture->u_offset * MGS00_PLAYER_SHADOW_TEX_SCALE ) ;
	v0 = ( int )( texture->v_offset * MGS00_PLAYER_SHADOW_TEX_SCALE ) ;
	u1 = ( int )( ( texture->u_scale + texture->u_offset ) *
		MGS00_PLAYER_SHADOW_TEX_SCALE ) ;
	v1 = ( int )( ( texture->v_scale + texture->v_offset ) *
		MGS00_PLAYER_SHADOW_TEX_SCALE ) ;
	initialAlpha = ( int )( alpha * MGS00_PLAYER_SHADOW_ALPHA ) ;
	for( i = 0 ; i < MGS00_PLAYER_SHADOW_PART_COUNT ; i++ ){
		part = GS_CreateMeshPart( MGS00_PLAYER_SHADOW_MESH_FLAGS,
			MGS00_PLAYER_SHADOW_ROW_COUNT,
			MGS00_PLAYER_SHADOW_VERTEX_COUNT ) ;
		if( part == NULL ) return -1 ;
		TEX_BindMeshTexture( part, texture ) ;
		packetWord = 66 ;
		memcpy( &part->texture.alpha.data,
			&packetWord, sizeof( packetWord ) ) ;
		TEX_AcquireTexturePage( part, 0 ) ;
		vertices = part->vertexBuf[ 0 ] ;
		attributes = ( MGS00_PLAYER_SHADOW_ATTRIBUTE * )
			part->attributeBuf[ 0 ] ;
		for( row = 0 ; row < MGS00_PLAYER_SHADOW_ROW_COUNT ; row++ ){
			for( vertex = 0 ; vertex <
			     MGS00_PLAYER_SHADOW_VERTEX_COUNT ; vertex++ ){
				vertices->vx = 0.0F ; vertices->vy = 0.0F ;
				vertices->vz = 0.0F ; vertices->vw = 0.0F ;
				vertices++ ;
			}
			attribute = attributes +
				row * MGS00_PLAYER_SHADOW_VERTEX_COUNT ;
#define SET_SHADOW_ATTRIBUTE( _u, _v, _adc ) \
	attribute->r = MGS00_PLAYER_SHADOW_COLOR ; \
	attribute->g = MGS00_PLAYER_SHADOW_COLOR ; \
	attribute->b = MGS00_PLAYER_SHADOW_COLOR ; \
	attribute->a = ( short )initialAlpha ; \
	attribute->u = ( short )( _u ) ; attribute->v = ( short )( _v ) ; \
	attribute->q = 4096 ; attribute->adc = ( short )( _adc ) ; attribute++
			SET_SHADOW_ATTRIBUTE( u0, v0, -28673 ) ;
			SET_SHADOW_ATTRIBUTE( u1, v0, -28673 ) ;
			SET_SHADOW_ATTRIBUTE( u0, v1, 0 ) ;
			SET_SHADOW_ATTRIBUTE( u1, v1, 32 ) ;
#undef SET_SHADOW_ATTRIBUTE
		}
		part->flags |= MGS00_PLAYER_SHADOW_TEXTURED ;
		memcpy( part->vertexBuf[ 1 ], part->vertexBuf[ 0 ],
			MGS00_PLAYER_SHADOW_ROW_COUNT *
			MGS00_PLAYER_SHADOW_VERTEX_COUNT * sizeof( FVECTOR ) ) ;
		memcpy( part->attributeBuf[ 1 ], part->attributeBuf[ 0 ],
			MGS00_PLAYER_SHADOW_ROW_COUNT *
			MGS00_PLAYER_SHADOW_VERTEX_COUNT *
			sizeof( MGS00_PLAYER_SHADOW_ATTRIBUTE ) ) ;
		work->part[ i ] = part ;
	}
	work->flags = flags ;
	return 0 ;
}

static int player_shadow_post_create( MGS00_PLAYER_SHADOW *shadow,
	float alpha, AN_MODEL *model, MGS00_MOTION *motion,
	int *flags )
{
	shadow->work.handle = shadow->actor.handle ;
	if( MGS00_PlayerShadowInit( alpha, &shadow->work, model, motion,
		flags ) < 0 ) return -1 ;
	return 0 ;
}

u_long MGS00_PlayerShadowCreate( float alpha, AN_MODEL *model,
	MGS00_MOTION *motion, int *flags )
{
	MGS00_PLAYER_SHADOW *shadow ;
	u_long handle ;

	shadow = ( MGS00_PLAYER_SHADOW * )MEM_Alloc(
		sizeof( MGS00_PLAYER_SHADOW ), 2, 16 ) ;
	if( shadow != NULL ) MGS00_PlayerShadowConstruct( shadow ) ;
	if( shadow == NULL ) return 0 ;
	handle = ACT_CreateNode( shadow, 6, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &shadow->actor ) ;
		return 0 ;
	}
	if( player_shadow_post_create( shadow, alpha, model, motion,
		flags ) < 0 ){
		ACT_DestroyNode( &shadow->actor ) ;
		return 0 ;
	}
	return handle ;
}

void MGS00_PlayerShadowSetModel( u_long handle,
	AN_MODEL *model )
{
	MGS00_PLAYER_SHADOW *shadow ;

	shadow = ( MGS00_PLAYER_SHADOW * )ACT_ResolveHandle( handle ) ;
	if( shadow != NULL ) shadow->work.model = model ;
}


static FMATRIX *player_ground_source_matrix( HZD_CALLBACK *callback )
{
	if( callback->owner != NULL ){
		return &callback->owner->transform ;
	}
	if( callback->tree != NULL ){
		return &callback->tree->world ;
	}
	return NULL ;
}

static void player_ground_transform_point( FVECTOR *result,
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
	transformed.vw = 1.0F ;
	*result = transformed ;
}

static void player_ground_transform_direction( FVECTOR *result,
	FMATRIX const *matrix, FVECTOR const *direction )
{
	FVECTOR transformed ;

	transformed.vx = matrix->m[ 0 ][ 0 ] * direction->vx +
		matrix->m[ 1 ][ 0 ] * direction->vy +
		matrix->m[ 2 ][ 0 ] * direction->vz ;
	transformed.vy = matrix->m[ 0 ][ 1 ] * direction->vx +
		matrix->m[ 1 ][ 1 ] * direction->vy +
		matrix->m[ 2 ][ 1 ] * direction->vz ;
	transformed.vz = matrix->m[ 0 ][ 2 ] * direction->vx +
		matrix->m[ 1 ][ 2 ] * direction->vy +
		matrix->m[ 2 ][ 2 ] * direction->vz ;
	transformed.vw = direction->vw ;
	*result = transformed ;
}

static void player_ground_multiply_matrix( FMATRIX *result,
	FMATRIX const *left, FMATRIX const *right )
{
	FMATRIX product ;
	int row, column, index ;

	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			product.m[ row ][ column ] = 0.0F ;
			for( index = 0 ; index < 4 ; index++ ){
				product.m[ row ][ column ] +=
					left->m[ row ][ index ] *
					right->m[ index ][ column ] ;
			}
		}
	}
	*result = product ;
}

static void player_ground_cross( FVECTOR *result, FVECTOR const *left,
	FVECTOR const *right )
{
	result->vx = left->vy * right->vz - left->vz * right->vy ;
	result->vy = left->vz * right->vx - left->vx * right->vz ;
	result->vz = left->vx * right->vy - left->vy * right->vx ;
	result->vw = 0.0F ;
}

static void player_ground_normalize( FVECTOR *vector )
{
	float inverse ;

	inverse = 1.0F / sqrtf( vector->vx * vector->vx +
		vector->vy * vector->vy + vector->vz * vector->vz ) ;
	vector->vx *= inverse ;
	vector->vy *= inverse ;
	vector->vz *= inverse ;
}

static void player_ground_orthonormalize( FMATRIX *matrix,
	FVECTOR const *referenceVector )
{
	FMATRIX original ;
	FVECTOR reference ;
	FVECTOR side ;
	FVECTOR forward ;
	FVECTOR row2 ;
	int sideIsZero ;

	original = *matrix ;
	reference = *referenceVector ;
	row2 = matrix->row[ 2 ] ;
	player_ground_cross( &side, &reference, &row2 ) ;
	player_ground_cross( &forward, &side, &reference ) ;
	sideIsZero = side.vx == 0.0F && side.vy == 0.0F &&
		side.vz == 0.0F ;
	player_ground_normalize( &side ) ;
	player_ground_normalize( &forward ) ;
	if( sideIsZero ){
		*matrix = original ;
	}else{
		matrix->row[ 0 ] = side ;
		reference.vw = 0.0F ;
		matrix->row[ 1 ] = reference ;
		matrix->row[ 2 ] = forward ;
		matrix->row[ 3 ] =
			original.row[ 3 ] ;
	}
}

void MGS00_PlayerGroundCallback( HZD_CALLBACK *entryPointer, void *playerPointer,
	int eventType, void *param3 )
{
	MGS00_PLAYER *player = playerPointer ;
	HZD_NODE_CALLBACK	*nodeCallback ;
	HZD_CALLBACK		*callback ;
	FMATRIX			inverse ;
	FMATRIX			localMatrix ;
	FMATRIX			*source ;
	FVECTOR			local ;
	FVECTOR			offset ;
	FVECTOR			reference ;
	float			height ;

	( void )param3 ;
	nodeCallback = ( HZD_NODE_CALLBACK * )entryPointer ;
	callback = entryPointer ;
	if( callback->callback == NULL && callback->work1 == NULL ) return ;
	if( eventType <= 0 ) return ;

	if( eventType < 3 ){
		MT_InversMatrix( &inverse, &nodeCallback->matrix ) ;
		player_ground_transform_point( &local, &inverse,
			&player->character.groundPoint ) ;
		source = player_ground_source_matrix( callback ) ;
		player_ground_transform_point( &player->character.groundPoint,
			source, &local ) ;

		MT_InversMatrix( &inverse, &nodeCallback->matrix ) ;
		player_ground_multiply_matrix( &localMatrix, &inverse,
			&player->character.worldMatrix ) ;
		source = player_ground_source_matrix( callback ) ;
		player_ground_multiply_matrix( &player->character.worldMatrix,
			source, &localMatrix ) ;
		player_ground_orthonormalize( &player->character.worldMatrix,
			&PlayerGroundUp ) ;

		if( player->character.rigGroundValid == 0 ){
			height = player->character.rigGroundOffset ;
		}else{
			height = player->character.motion->rootHeight ;
		}
		reference = PlayerGroundUp ;
		offset.vx = reference.vx * height ;
		offset.vy = reference.vy * height ;
		offset.vz = reference.vz * height ;
		offset.vw = reference.vw ;
		player->character.position.vx = player->character.groundPoint.vx +
			offset.vx ;
		player->character.position.vy = player->character.groundPoint.vy +
			offset.vy ;
		player->character.position.vz = player->character.groundPoint.vz +
			offset.vz ;
		if( player->character.flags & MGS00_CHAR_MODEL_TRANSFORM_LOCK ){
			MGS00_CharacterUpdateGroundModel( &player->character ) ;
		}

		MT_InversMatrix( &inverse, &nodeCallback->matrix ) ;
		player_ground_transform_direction( &local, &inverse,
			&player->character.orientDirection ) ;
		source = player_ground_source_matrix( callback ) ;
		player_ground_transform_direction( &player->character.orientDirection,
			source, &local ) ;
	}else if( eventType == 4 ){
		DBG_Printf( "    #### Dynamic Hazard Break!!! %08x\n",
			callback->owner ) ;
		if( player->character.runtime.node_ref != ( void * )callback->owner ) return ;
		callback = &player->character.runtime.callback ;
		if( callback->tree != NULL ){
			COL_RemoveTreeCallback(
				callback->tree, callback ) ;
			callback->owner = NULL ;
		}else if( callback->owner != NULL ){
			COL_RemoveCallback( callback->owner, callback ) ;
			callback->owner = NULL ;
		}
		callback->tree = NULL ;
	}
}

void MGS00_CharacterUpdateGroundModel(
	MGS00_CHARACTER *character )
{
	COL_POLY	*node ;
	FMATRIX			target ;
	FVECTOR			translation ;
	FVECTOR			currentRotation ;
	FVECTOR			targetRotation ;

	node = ( COL_POLY * )character->groundNode ;
	if( node == NULL ) return ;
	if( ( node->mask & 0x00080800 ) == 0 ) return ;

	target = character->worldMatrix ;
	player_ground_orthonormalize( &target, &node->normal ) ;
	translation = character->modelMatrix.row[ 3 ] ;
	MT_MatrixToQuat( &currentRotation, &character->modelMatrix ) ;
	MT_MatrixToQuat( &targetRotation, &target ) ;
	MT_QuatSlerp( 0.2F, &targetRotation, &currentRotation,
		&targetRotation ) ;
	MT_QuatNormalize( &targetRotation, &targetRotation ) ;
	MT_QuatToMatrix( &character->modelMatrix, &targetRotation ) ;
	character->modelMatrix.row[ 3 ] = translation ;
	character->modelScale = 0.2F ;
	character->flags |= MGS00_CHAR_MODEL_TRANSFORM_LOCK ;
}
