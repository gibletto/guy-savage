/* The particle actors the player spawns: the ambient fog puffs, the skinned
   model-particle strips, the ooze-blood overlay that runs over the body's own
   vertices, and the blood waves and drops a hit throws off.  Each one cooks a
   GS_MESH_PART out of a scratch buffer and dies on a timer. */

#include "player_particles.h"
#include "pc_runtime.h"
#include "player.h"
#include "player_effect_math.h"
#include "model_binding.h"
#include "stage_math.h"
#include "break_callback.h"
#include "frame_feedback_effects.h"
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

static void MGS00_BloodWaveUpdate( MGS00_BLOOD_WAVE *work ) ;
static void MGS00_BloodWaveDestruct( MGS00_BLOOD_WAVE *work,
	u_long flags ) ;
static void MGS00_BloodDropUpdate( MGS00_BLOOD_DROP *work ) ;
static void MGS00_BloodDropDestruct( MGS00_BLOOD_DROP *work,
	u_long flags ) ;
static void MGS00_PlayerModelParticleDestruct(
	MGS00_PLAYER_MODEL_PARTICLE *work, u_long flags ) ;
static void MGS00_PlayerModelParticleUpdate(
	MGS00_PLAYER_MODEL_PARTICLE *work ) ;

static void blood_wave_destruct_callback( void *object, u_long flags )
{
	MGS00_BloodWaveDestruct( object, flags ) ;
}

static void blood_wave_update_callback( void *object )
{
	MGS00_BloodWaveUpdate( object ) ;
}

static void blood_drop_destruct_callback( void *object, u_long flags )
{
	MGS00_BloodDropDestruct( object, flags ) ;
}

static void blood_drop_update_callback( void *object )
{
	MGS00_BloodDropUpdate( object ) ;
}

static void player_fog_destruct_callback( void *object, u_long flags )
{
	MGS00_PlayerFogDestruct( object, flags ) ;
}

static void player_fog_update_callback( void *object )
{
	MGS00_PlayerFogUpdate( object ) ;
}

static void player_model_particle_destruct_callback( void *object, u_long flags )
{
	MGS00_PlayerModelParticleDestruct( object, flags ) ;
}

static void player_model_particle_update_callback( void *object )
{
	MGS00_PlayerModelParticleUpdate( object ) ;
}

static void player_ooze_blood_destruct_callback( void *object, u_long flags )
{
	MGS00_PlayerOozeBloodDestruct( object, flags ) ;
}

static void player_ooze_blood_update_callback( void *object )
{
	MGS00_PlayerOozeBloodUpdate( object ) ;
}


static ACT_VTABLE const MGS00_BloodWaveMethodTable = {
	.destroy = blood_wave_destruct_callback,
	.update = blood_wave_update_callback
} ;

static void MGS00_BloodWaveConstruct( MGS00_BLOOD_WAVE *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &MGS00_BloodWaveMethodTable ;
}

static ACT_VTABLE const MGS00_BloodDropMethodTable = {
	.destroy = blood_drop_destruct_callback,
	.update = blood_drop_update_callback
} ;

static void MGS00_BloodDropConstruct( MGS00_BLOOD_DROP *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &MGS00_BloodDropMethodTable ;
}

ACT_VTABLE const MGS00_PlayerFogMethodTable = {
	.destroy = player_fog_destruct_callback,
	.update = player_fog_update_callback
} ;

static ACT_VTABLE const MGS00_PlayerModelParticleMethodTable = {
	.destroy = player_model_particle_destruct_callback,
	.update = player_model_particle_update_callback
} ;

static void MGS00_PlayerFogConstruct(
	MGS00_PLAYER_FOG *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &MGS00_PlayerFogMethodTable ;
}

static void MGS00_PlayerModelParticleConstruct(
	MGS00_PLAYER_MODEL_PARTICLE *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &MGS00_PlayerModelParticleMethodTable ;
}

ACT_VTABLE const MGS00_PlayerOozeBloodMethodTable = {
	.destroy = player_ooze_blood_destruct_callback,
	.update = player_ooze_blood_update_callback
} ;


static FVECTOR mgs00_ooze_blood_vertex_scratch[
	MGS00_OOZE_BLOOD_VERTEX_BLOCK ] ;
static FMATRIX mgs00_ooze_blood_matrices[
	MGS00_OOZE_BLOOD_MATRIX_LIMIT ] ;
static MGS00_PLAYER_OOZE_BLOOD *OozeBloodBindings ;
static FVECTOR mgs00_player_fog_vertex_scratch[
	MGS00_PLAYER_FOG_PARTICLE_COUNT ] ;
static MGS00_PLAYER_FOG_ATTRIBUTE mgs00_player_fog_attribute_scratch[
	MGS00_PLAYER_FOG_PARTICLE_COUNT ] ;


static void player_fog_set_scale( MGS00_PLAYER_FOG_ATTRIBUTE *attribute,
	float scale, float angle )
{
	attribute->scaleX = ( short )( scale * MGS00_PlayerFxCosineAngle( angle ) ) ;
	attribute->scaleY = ( short )( scale * MGS00_PlayerFxSineAngle( angle ) ) ;
}


static void *player_model_particle_scratch( u_int offset )
{
	return GS_NativeScratchpad + offset ;
}

void MGS00_CopyMeshQwordsToScratch( void *destination,
	void const *source, int count )
{
	memcpy( destination, source, count * 16 ) ;
}

void MGS00_FinishMeshScratchCopy( void )
{
}

void MGS00_CopyMeshStreamToScratch( void *destination,
	void const *source, int stride, int count )
{
	MGS00_CopyMeshQwordsToScratch( destination, source,
		( stride * count ) >> 4 ) ;
	MGS00_FinishMeshScratchCopy() ;
}

static FVECTOR const *player_model_particle_curve ;

static void player_model_particle_load_curve(
	FVECTOR const *control )
{
	player_model_particle_curve = control ;
}

static void player_model_particle_evaluate_curve( FVECTOR *result,
	float rate )
{
	FVECTOR const *control ;
	float inverse ;
	float rate2, rate3, rate4, rate5, rate6 ;
	float inverse2, inverse3, inverse4, inverse5, inverse6 ;
	float weight[ MGS00_PLAYER_MODEL_PARTICLE_CURVE_COUNT ] ;
	int i ;

	control = player_model_particle_curve ;
	inverse = 1.0F - rate ;
	rate2 = rate * rate ;
	rate3 = rate2 * rate ;
	rate4 = rate2 * rate2 ;
	rate5 = rate4 * rate ;
	rate6 = rate4 * rate2 ;
	inverse2 = inverse * inverse ;
	inverse3 = inverse2 * inverse ;
	inverse4 = inverse2 * inverse2 ;
	inverse5 = inverse4 * inverse ;
	inverse6 = inverse4 * inverse2 ;
	weight[ 0 ] = inverse6 ;
	weight[ 1 ] = 6.0F * rate * inverse5 ;
	weight[ 2 ] = 15.0F * rate2 * inverse4 ;
	weight[ 3 ] = 20.0F * rate3 * inverse3 ;
	weight[ 4 ] = 15.0F * rate4 * inverse2 ;
	weight[ 5 ] = 6.0F * rate5 * inverse ;
	weight[ 6 ] = rate6 ;
	result->vx = 0.0F ;
	result->vy = 0.0F ;
	result->vz = 0.0F ;
	result->vw = 0.0F ;
	for( i = 0 ; i < MGS00_PLAYER_MODEL_PARTICLE_CURVE_COUNT ; i++ ){
		result->vx += control[ i ].vx * weight[ i ] ;
		result->vy += control[ i ].vy * weight[ i ] ;
		result->vz += control[ i ].vz * weight[ i ] ;
		result->vw += control[ i ].vw * weight[ i ] ;
	}
}

static void player_model_particle_release_part(
	MGS00_PLAYER_MODEL_PARTICLE *work )
{
	if( work->part != NULL ){
		TEX_ReleaseTexturePage( work->part ) ;
		GS_FreeMeshPart( work->part ) ;
	}
}

static void MGS00_PlayerModelParticleDestruct(
	MGS00_PLAYER_MODEL_PARTICLE *work,
	u_long flags )
{
	work->actor.vtable = &MGS00_PlayerModelParticleMethodTable ;
	player_model_particle_release_part( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		if( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
			MEM_Free( work ) ;
		}
	}
}

static int player_model_particle_init( float width,
	MGS00_PLAYER_MODEL_PARTICLE *work, FVECTOR const *position,
	FVECTOR const *origin, int mode )
{
	GS_MESH_PART				*part ;
	DG_TEX					*texture ;
	FVECTOR					*uvCurve ;
	FVECTOR					initial ;
	MGS00_PLAYER_MODEL_PARTICLE_ATTRIBUTE	*attribute ;
	u_int					flags ;
	int					red, green, blue, alpha ;
	int					u, v0, v1 ;
	int					buffer ;
	int					i ;

	flags = mode == 1 ? 0x000d0002U : 0x000f0002U ;
	part = GS_CreateMeshPartSimple( flags,
		MGS00_PLAYER_MODEL_PARTICLE_MESH_COUNT ) ;
	if( part != NULL ) TEX_AcquireTexturePage( part, 0 ) ;
	work->part = part ;
	if( part == NULL ) return -1 ;

	part->flags |= 0x00003000U ;
	part->texture.alpha.data = 68 ;
	texture = DG_GetTexture( STR_Strcode( ( u_char const * )"smoke01_alp" ) ) ;
	TEX_BindMeshTexture( part, texture ) ;
	memset( &part->local, 0, sizeof( part->local ) ) ;
	part->local.m[ 0 ][ 0 ] = 1.0F ;
	part->local.m[ 1 ][ 1 ] = 1.0F ;
	part->local.m[ 2 ][ 2 ] = 1.0F ;
	part->local.m[ 3 ][ 3 ] = 1.0F ;

	work->randomOffset.vx = MGS00_PlayerFxRandomSigned() * 10.0F ;
	work->randomOffset.vy = MGS00_PlayerFxRandomSigned() * 10.0F ;
	work->randomOffset.vz = MGS00_PlayerFxRandomSigned() * 10.0F ;
	work->randomOffset.vw = 0.0F ;
	work->startIndex = ( int )( ( MGS00_PlayerFxRandom() >> 8 ) & 0x1fU ) ;
	work->position = position ;
	work->origin = origin ;
	work->currentPosition = *position ;
	work->currentOrigin = *origin ;
	work->reserved410.vx = 0.0F ;
	work->reserved410.vy = 0.0F ;
	work->reserved410.vz = 0.0F ;
	work->reserved410.vw = 0.0F ;
	part->flags |= 0x10000000U ;
	buffer = MGS00_PlayerFxBufferIndex( part ) ;
	memcpy( &part->sortPoint, part->vertexBuf[ buffer ],
		sizeof( FVECTOR ) ) ;

	initial.vx = position->vx + work->randomOffset.vx ;
	initial.vy = position->vy + work->randomOffset.vy ;
	initial.vz = position->vz + work->randomOffset.vz ;
	initial.vw = 1.0F ;
	for( i = 0 ; i < MGS00_PLAYER_MODEL_PARTICLE_CONTROL_COUNT ; i++ ){
		work->positionHistory[ i ] = initial ;
		work->velocityHistory[ i ].vx = 0.0F ;
		work->velocityHistory[ i ].vy = 0.0F ;
		work->velocityHistory[ i ].vz = 0.0F ;
		work->velocityHistory[ i ].vw = 0.0F ;
	}

	uvCurve = ( FVECTOR * )player_model_particle_scratch( 0x1000 ) ;
	for( i = 0 ; i < MGS00_PLAYER_MODEL_PARTICLE_COUNT ; i++ ){
		( ( float * )uvCurve )[ i ] = texture->u_offset +
			( float )i * MGS00_PLAYER_MODEL_PARTICLE_UV_STEP *
			texture->u_scale ;
	}
	v0 = ( int )( texture->v_offset * 4096.0F ) ;
	v1 = ( int )( ( texture->v_offset + texture->v_scale ) * 4096.0F ) ;
	if( mode == 0 ){
		if( MGS00_PlayerFxRandomUnit() < 0.5F ){
			red = green = blue = 64 ;
		}else{
			red = green = blue = 128 ;
		}
		alpha = 40 ;
		work->width = 100.0F ;
	}else{
		red = 150 ;
		green = blue = 34 ;
		alpha = 20 ;
		work->width = width ;
	}

	attribute = ( MGS00_PLAYER_MODEL_PARTICLE_ATTRIBUTE * )
		part->attributeBuf[ buffer ] ;
	for( i = 0 ; i < MGS00_PLAYER_MODEL_PARTICLE_COUNT ; i++ ){
		u = ( int )( ( ( float * )uvCurve )[ i ] * 4096.0F ) ;
		attribute[ i * 2 ].r = ( short )red ;
		attribute[ i * 2 ].g = ( short )green ;
		attribute[ i * 2 ].b = ( short )blue ;
		attribute[ i * 2 ].a = ( short )alpha ;
		attribute[ i * 2 ].u = ( short )u ;
		attribute[ i * 2 ].v = ( short )v0 ;
		attribute[ i * 2 ].width = 4096 ;
		attribute[ i * 2 ].height = ( short )( i == 0 ? -28673 : 4095 ) ;
		attribute[ i * 2 + 1 ].r = ( short )red ;
		attribute[ i * 2 + 1 ].g = ( short )green ;
		attribute[ i * 2 + 1 ].b = ( short )blue ;
		attribute[ i * 2 + 1 ].a = ( short )alpha ;
		attribute[ i * 2 + 1 ].u = ( short )u ;
		attribute[ i * 2 + 1 ].v = ( short )v1 ;
		attribute[ i * 2 + 1 ].width = 4096 ;
		attribute[ i * 2 + 1 ].height =
			( short )( i == 0 ? -28673 : 4095 ) ;
	}
	AN_CommitSkinBufferA( part ) ;
	work->positionCount = 0 ;
	work->life = ( int )( ( MGS00_PlayerFxRandom() >> 8 ) & 0x0fU ) + 36 ;
	return 0 ;
}

static void MGS00_PlayerModelParticleUpdate(
	MGS00_PLAYER_MODEL_PARTICLE *work )
{
	GS_MESH_PART	*part ;
	FVECTOR		*positionHistory ;
	FVECTOR		*velocityHistory ;
	FVECTOR		*curve ;
	FVECTOR		*vertex ;
	FVECTOR		current ;
	FVECTOR		direction ;
	FVECTOR		originDirection ;
	FVECTOR		normal ;
	FVECTOR		previous ;
	FVECTOR		sum ;
	float		lengthSquared ;
	float		inverse ;
	float		step ;
	float		width ;
	int		buffer ;
	int		index ;
	int		group ;
	int		i ;

	part = work->part ;
	part->flags &= ~0x00003000U ;
	buffer = 1 - MGS00_PlayerFxBufferIndex( part ) ;
	MGS00_PlayerFxSetBufferIndex( part, buffer ) ;
	width = work->width ;
	if( work->life < 28 ){
		width = ( float )work->life * ( width / 30.0F ) ;
	}

	current.vx = work->position->vx + work->randomOffset.vx ;
	current.vy = work->position->vy + work->randomOffset.vy ;
	current.vz = work->position->vz + work->randomOffset.vz ;
	current.vw = work->position->vw + work->randomOffset.vw ;
	current = *work->position ;
	positionHistory = ( FVECTOR * )player_model_particle_scratch( 0x1000 ) ;
	velocityHistory = ( FVECTOR * )player_model_particle_scratch( 0x2800 ) ;
	MGS00_CopyMeshStreamToScratch( positionHistory,
		work->positionHistory, sizeof( FVECTOR ),
		MGS00_PLAYER_MODEL_PARTICLE_CONTROL_COUNT ) ;
	MGS00_CopyMeshStreamToScratch( velocityHistory,
		work->velocityHistory, sizeof( FVECTOR ),
		MGS00_PLAYER_MODEL_PARTICLE_CONTROL_COUNT ) ;

	if( work->positionCount < MGS00_PLAYER_MODEL_PARTICLE_CONTROL_COUNT ){
		index = work->positionCount ;
		direction.vx = current.vx - work->currentPosition.vx ;
		direction.vy = current.vy - work->currentPosition.vy ;
		direction.vz = current.vz - work->currentPosition.vz ;
		direction.vw = current.vw - work->currentPosition.vw ;
		lengthSquared = direction.vx * direction.vx +
			direction.vy * direction.vy +
			direction.vz * direction.vz ;
		step = sqrtf( lengthSquared ) * 16.0F ;
		if( step > 40.0F ) step = 40.0F ;
		if( fabsf( direction.vx ) >= 1.0e-6F ||
		    fabsf( direction.vy ) >= 1.0e-6F ||
		    fabsf( direction.vz ) >= 1.0e-6F ){
			if( lengthSquared > 1.0e-12F ){
				inverse = 1.0F / sqrtf( lengthSquared ) ;
				direction.vx *= inverse ;
				direction.vy *= inverse ;
				direction.vz *= inverse ;
				direction.vw *= inverse ;
			}
		}

		originDirection.vx = current.vx - work->origin->vx ;
		originDirection.vy = current.vy - work->origin->vy ;
		originDirection.vz = current.vz - work->origin->vz ;
		originDirection.vw = current.vw - work->origin->vw ;
		lengthSquared = originDirection.vx * originDirection.vx +
			originDirection.vy * originDirection.vy +
			originDirection.vz * originDirection.vz ;
		if( fabsf( originDirection.vx ) >= 1.0e-6F ||
		    fabsf( originDirection.vy ) >= 1.0e-6F ||
		    fabsf( originDirection.vz ) >= 1.0e-6F ){
			if( lengthSquared > 1.0e-12F ){
				inverse = 1.0F / sqrtf( lengthSquared ) ;
				originDirection.vx *= inverse ;
				originDirection.vy *= inverse ;
				originDirection.vz *= inverse ;
				originDirection.vw *= inverse ;
			}
		}
		originDirection.vx += MGS00_PlayerFxRandomSigned() * 10.0F ;
		originDirection.vy += MGS00_PlayerFxRandomSigned() * 10.0F ;
		originDirection.vz += MGS00_PlayerFxRandomSigned() * 10.0F ;
		direction.vx += originDirection.vx ;
		direction.vy += originDirection.vy ;
		direction.vz += originDirection.vz ;
		direction.vw += originDirection.vw ;
		step *= MGS00_PlayerFxRandomSigned() ;
		velocityHistory[ index ].vx = direction.vx * step ;
		velocityHistory[ index ].vy = direction.vy * step ;
		velocityHistory[ index ].vz = direction.vz * step ;
		velocityHistory[ index ].vw = direction.vw * step ;
		positionHistory[ index ] = current ;
		for( i = index + 1 ;
		     i < MGS00_PLAYER_MODEL_PARTICLE_CONTROL_COUNT ; i++ ){
			positionHistory[ i ] = current ;
		}
		work->positionCount++ ;
	}

	curve = ( FVECTOR * )player_model_particle_scratch( 0 ) ;
	index = 0 ;
	for( group = 0 ;
	     group < MGS00_PLAYER_MODEL_PARTICLE_CURVE_COUNT ; group++ ){
		sum.vx = 0.0F ;
		sum.vy = 0.0F ;
		sum.vz = 0.0F ;
		sum.vw = 0.0F ;
		for( i = 0 ; i < 4 ; i++, index++ ){
			velocityHistory[ index ].vx *=
				MGS00_PLAYER_MODEL_PARTICLE_DAMPING ;
			velocityHistory[ index ].vy *=
				MGS00_PLAYER_MODEL_PARTICLE_DAMPING ;
			velocityHistory[ index ].vz *=
				MGS00_PLAYER_MODEL_PARTICLE_DAMPING ;
			velocityHistory[ index ].vw *=
				MGS00_PLAYER_MODEL_PARTICLE_DAMPING ;
			positionHistory[ index ].vx += velocityHistory[ index ].vx ;
			positionHistory[ index ].vy += velocityHistory[ index ].vy ;
			positionHistory[ index ].vz += velocityHistory[ index ].vz ;
			positionHistory[ index ].vw += velocityHistory[ index ].vw ;
			sum.vx += positionHistory[ index ].vx ;
			sum.vy += positionHistory[ index ].vy ;
			sum.vz += positionHistory[ index ].vz ;
			sum.vw += positionHistory[ index ].vw ;
		}
		curve[ group ].vx = sum.vx * 0.5F ;
		curve[ group ].vy = sum.vy * 0.5F ;
		curve[ group ].vz = sum.vz * 0.5F ;
		curve[ group ].vw = 1.0F ;
	}
	MGS00_CopyMeshStream( work->positionHistory, positionHistory,
		sizeof( FVECTOR ), MGS00_PLAYER_MODEL_PARTICLE_CONTROL_COUNT ) ;
	MGS00_CopyMeshStream( work->velocityHistory, velocityHistory,
		sizeof( FVECTOR ), MGS00_PLAYER_MODEL_PARTICLE_CONTROL_COUNT ) ;

	vertex = part->vertexBuf[ buffer ] ;
	vertex[ 0 ] = curve[ 0 ] ;
	vertex[ 1 ] = curve[ 0 ] ;
	previous = vertex[ 0 ] ;
	player_model_particle_load_curve( curve ) ;
	for( i = 1 ; i < MGS00_PLAYER_MODEL_PARTICLE_COUNT ; i++ ){
		player_model_particle_evaluate_curve( &vertex[ i * 2 ],
			( float )i * MGS00_PLAYER_MODEL_PARTICLE_UV_STEP ) ;
		vertex[ i * 2 ].vw = 1.0F ;
		CAM_ComputeFacingNormal( width, &normal, &previous,
			&vertex[ i * 2 ] ) ;
		previous = vertex[ i * 2 ] ;
		vertex[ i * 2 + 1 ].vx = vertex[ i * 2 ].vx + normal.vx ;
		vertex[ i * 2 + 1 ].vy = vertex[ i * 2 ].vy + normal.vy ;
		vertex[ i * 2 + 1 ].vz = vertex[ i * 2 ].vz + normal.vz ;
		vertex[ i * 2 + 1 ].vw = vertex[ i * 2 ].vw + normal.vw ;
	}
	work->currentPosition = *work->position ;
	work->currentOrigin = *work->origin ;
	if( work->life-- <= 0 ) ACT_DestroyNode( &work->actor ) ;
}

u_long MGS00_PlayerEmitModelParticle( FVECTOR const *position,
	FVECTOR const *origin )
{
	MGS00_PLAYER_MODEL_PARTICLE	*work ;
	u_long				handle ;
	float				freeRatio ;

	freeRatio = ( float )( u_int )GV_GetFreeMemorySize( 2 ) /
		( float )MEM_GetTotalMemorySize( 2 ) ;
	if( MEM_GetDebugTag() >= freeRatio ) return 0 ;

	work = ( MGS00_PLAYER_MODEL_PARTICLE * )MEM_Alloc(
		sizeof( MGS00_PLAYER_MODEL_PARTICLE ), 2, 16 ) ;
	if( work != NULL ) MGS00_PlayerModelParticleConstruct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( work, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( player_model_particle_init( 100.0F, work, position,
		origin, 0 ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

u_long MGS00_PlayerEmitModelParticleAlt( FVECTOR const *position,
	FVECTOR const *origin )
{
	MGS00_PLAYER_MODEL_PARTICLE *work ;
	u_long handle ;
	float freeRatio ;

	freeRatio = ( float )( u_int )GV_GetFreeMemorySize( 2 ) /
		( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < freeRatio ) ) return 0 ;
	work = ( MGS00_PLAYER_MODEL_PARTICLE * )MEM_Alloc(
		sizeof( MGS00_PLAYER_MODEL_PARTICLE ), 2, 16 ) ;
	if( work != NULL ) MGS00_PlayerModelParticleConstruct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( work, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( player_model_particle_init( 50.0F, work, position,
		origin, 1 ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

void MGS00_PlayerFogInitGroup( GS_MESH_PART *part,
	DG_TEX const *texture,
	MGS00_PLAYER_FOG_GROUP *group )
{
	FVECTOR			*positions ;
	MGS00_PLAYER_FOG_ATTRIBUTE	*attributes ;
	MGS00_PLAYER_FOG_ATTRIBUTE	*attribute ;
	u_long64			packetWord ;
	float				scale ;
	float				angle ;
	int				u0, v0, u1, v1 ;
	int				orientation ;
	int				i ;

	positions = mgs00_player_fog_vertex_scratch ;
	attributes = mgs00_player_fog_attribute_scratch ;
	TEX_BindMeshTexture( part, texture ) ;
	packetWord = MGS00_PLAYER_FOG_PACKET_WORD ;
	memcpy( &part->texture.alpha.data,
		&packetWord, sizeof( packetWord ) ) ;
	group->count = 0 ;

	u0 = ( int )( texture->u_offset * MGS00_PLAYER_FOG_TEX_SCALE ) ;
	v0 = ( int )( texture->v_offset * MGS00_PLAYER_FOG_TEX_SCALE ) ;
	u1 = ( int )( ( texture->u_scale + texture->u_offset ) *
		MGS00_PLAYER_FOG_TEX_SCALE ) ;
	v1 = ( int )( ( texture->v_scale + texture->v_offset ) *
		MGS00_PLAYER_FOG_TEX_SCALE ) ;

	attribute = attributes ;
	for( i = 0 ; i < MGS00_PLAYER_FOG_PARTICLE_COUNT ; i++ ){
		positions[ i ].vx = 0.0F ;
		positions[ i ].vy = 0.0F ;
		positions[ i ].vz = 0.0F ;
		positions[ i ].vw = 1.0F ;
		orientation = ( int )( ( MGS00_PlayerFxRandom() >> 8 ) & 3U ) ;
		if( orientation == 0 ){
			attribute->u0 = ( short )u0 ;
			attribute->u1 = ( short )u1 ;
			attribute->v0 = ( short )v0 ;
			attribute->v1 = ( short )v1 ;
		}else if( orientation == 1 ){
			attribute->u0 = ( short )u1 ;
			attribute->u1 = ( short )u0 ;
			attribute->v0 = ( short )v0 ;
			attribute->v1 = ( short )v1 ;
		}else if( orientation == 2 ){
			attribute->u0 = ( short )u1 ;
			attribute->u1 = ( short )u0 ;
			attribute->v0 = ( short )v1 ;
			attribute->v1 = ( short )v0 ;
		}else{
			attribute->u0 = ( short )u0 ;
			attribute->u1 = ( short )u1 ;
			attribute->v0 = ( short )v1 ;
			attribute->v1 = ( short )v0 ;
		}
		attribute->q0 = 4096 ;
		attribute->q1 = 4096 ;
		attribute->adc0 = 4095 ;
		attribute->adc1 = 4095 ;

		group->velocity[ i ].vx = 0.0F ;
		group->velocity[ i ].vy = 0.0F ;
		group->velocity[ i ].vz = 0.0F ;
		group->velocity[ i ].vw = 1.0F ;
		scale = MGS00_PlayerFxRandomUnit() * 10.0F + 10.0F ;
		group->scale[ i ] = scale ;
		angle = MGS00_PlayerFxRandomSigned() * MGS00_PLAYER_FOG_PI ;
		group->angle[ i ] = angle ;
		player_fog_set_scale( attribute, scale, angle ) ;
		attribute->r = 95 ;
		attribute->g = 100 ;
		attribute->b = 64 ;
		group->alpha[ i ] = 0.0F ;
		attribute->a = 0 ;
		attribute++ ;
	}

	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], positions,
		sizeof( FVECTOR ), MGS00_PLAYER_FOG_PARTICLE_COUNT ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], positions,
		sizeof( FVECTOR ), MGS00_PLAYER_FOG_PARTICLE_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attributes,
		sizeof( MGS00_PLAYER_FOG_ATTRIBUTE ),
		MGS00_PLAYER_FOG_PARTICLE_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attributes,
		sizeof( MGS00_PLAYER_FOG_ATTRIBUTE ),
		MGS00_PLAYER_FOG_PARTICLE_COUNT ) ;
}

void MGS00_PlayerFogSpawn( MGS00_PLAYER_FOG_GROUP *group,
	FVECTOR *position, MGS00_PLAYER_FOG_ATTRIBUTE *attribute,
	int particle, int groupIndex,
	FVECTOR const *offset )
{
	FVECTOR	axisAngle ;
	FVECTOR	difference ;
	FVECTOR	rotated ;
	FVECTOR	*velocity ;
	FVECTOR	*motion ;
	FMATRIX	rotation ;
	float	scale ;
	float	angle ;
	float	alpha ;
	int	bone ;

	bone = ( particle + groupIndex ) % MGS00_PLAYER_FOG_BONE_COUNT ;
	*position = *( FVECTOR * )( void * )
		MGS00_PlayerBody->worldMats[ bone ].m[ 3 ] ;
	position->vx += offset->vx ;
	position->vy += offset->vy ;
	position->vz += offset->vz ;

	velocity = &group->velocity[ particle ] ;
	MGS00_PlayerFxSubtract( velocity, position, MGS00_PlayerPosition ) ;
	if( MGS00_PlayerFxVectorIsZero( velocity ) ){
		*velocity = *( FVECTOR * )( void * )MGS00_PlayerMatrix->m[ 2 ] ;
	}
	MGS00_PlayerFxNormalize( velocity ) ;
	if( ( particle % 10 ) < 3 ){
		MGS00_PlayerFxScale( velocity, velocity, MGS00_PLAYER_FOG_FAST_SCALE ) ;
	}else{
		MGS00_PlayerFxScale( velocity, velocity, MGS00_PLAYER_FOG_NORMAL_SCALE ) ;
	}

	axisAngle.vx = MGS00_PlayerFxRandomSigned() ;
	axisAngle.vy = MGS00_PlayerFxRandomSigned() ;
	axisAngle.vz = MGS00_PlayerFxRandomSigned() ;
	axisAngle.vw = 0.0F ;
	if( MGS00_PlayerFxVectorIsZero( &axisAngle ) ){
		axisAngle.vz = 1.0F ;
	}
	MGS00_PlayerFxNormalize( &axisAngle ) ;
	axisAngle.vw = MGS00_PlayerFxRandomSigned() * MGS00_PLAYER_FOG_ROTATION_RATE ;
	MGS00_QuatSetValue( &axisAngle, &axisAngle ) ;
	MT_QuatNormalize( &axisAngle, &axisAngle ) ;
	MT_QuatToMatrix( &rotation, &axisAngle ) ;
	rotated = *( FVECTOR * )( void * )rotation.m[ 0 ] ;
	rotated.vx = rotation.m[ 0 ][ 0 ] * velocity->vx +
		rotation.m[ 1 ][ 0 ] * velocity->vy +
		rotation.m[ 2 ][ 0 ] * velocity->vz ;
	rotated.vy = rotation.m[ 0 ][ 1 ] * velocity->vx +
		rotation.m[ 1 ][ 1 ] * velocity->vy +
		rotation.m[ 2 ][ 1 ] * velocity->vz ;
	rotated.vz = rotation.m[ 0 ][ 2 ] * velocity->vx +
		rotation.m[ 1 ][ 2 ] * velocity->vy +
		rotation.m[ 2 ][ 2 ] * velocity->vz ;
	*velocity = rotated ;
	motion = MGS00_GetPlayerBoneMotion( bone ) ;
	MGS00_PlayerFxSubtract( &difference, velocity, motion ) ;
	velocity->vx += difference.vx ;
	velocity->vy += difference.vy ;
	velocity->vz += difference.vz ;

	scale = MGS00_PlayerFxRandomUnit() * 10.0F + 10.0F ;
	group->scale[ particle ] = scale ;
	angle = MGS00_PlayerFxRandomSigned() * MGS00_PLAYER_FOG_PI ;
	group->angle[ particle ] = angle ;
	player_fog_set_scale( attribute, scale, angle ) ;
	attribute->r = 95 ;
	attribute->g = 100 ;
	attribute->b = 64 ;
	alpha = MGS00_PlayerFxRandomUnit() * 64.0F + 64.0F ;
	group->alpha[ particle ] = alpha ;
	attribute->a = ( short )alpha ;
}

void MGS00_PlayerFogUpdate( MGS00_PLAYER_FOG *fog )
{
	MGS00_PLAYER_FOG_GROUP		*group ;
	MGS00_PLAYER_FOG_ATTRIBUTE	*attributes ;
	FVECTOR				cameraOffset ;
	FVECTOR				*current ;
	FVECTOR				*previous ;
	FVECTOR				*velocity ;
	GS_MESH_PART			*part ;
	float				alpha ;
	float				limit ;
	int				buffer ;
	int				serial ;
	int				groupIndex ;
	int				particle ;

	MGS00_PlayerBoneMotionUpdate() ;
	cameraOffset = *( FVECTOR * )( void * )
		( ( FMATRIX * )CAM_GetMatrixPtr() )->m[ 3 ] ;
	MGS00_PlayerFxSubtract( &cameraOffset, &cameraOffset, MGS00_PlayerPosition ) ;
	if( !MGS00_PlayerFxVectorIsZero( &cameraOffset ) ){
		MGS00_PlayerFxNormalize( &cameraOffset ) ;
		MGS00_PlayerFxScale( &cameraOffset, &cameraOffset,
			MGS00_PLAYER_FOG_CAMERA_OFFSET ) ;
	}

	if( fog->emissionFrame >= MGS00_PLAYER_FOG_EMISSION_FRAMES ){
		fog->emissionFrame = 0 ;
	}else{
		fog->emissionFrame++ ;
	}

	group = fog->group ;
	for( groupIndex = 0 ; groupIndex < MGS00_PLAYER_FOG_GROUP_COUNT ;
		groupIndex++, group++ ){
		part = group->part ;
		if( group->count < MGS00_PLAYER_FOG_PARTICLE_COUNT &&
			fog->emissionFrame == 0 && *fog->source == 1 ){
			buffer = MGS00_PlayerFxBufferIndex( part ) ;
			MGS00_PlayerFogSpawn( group,
				&( part->vertexBuf[ buffer ] )[
					group->count ],
				&( ( MGS00_PLAYER_FOG_ATTRIBUTE * )
					part->attributeBuf[ buffer ] )[ group->count ],
				group->count, groupIndex, &cameraOffset ) ;
			group->count++ ;
		}

		buffer = 1 - MGS00_PlayerFxBufferIndex( part ) ;
		MGS00_PlayerFxSetBufferIndex( part, buffer ) ;
		current = part->vertexBuf[ buffer ] ;
		previous = part->vertexBuf[ 1 - buffer ] ;
		attributes = ( MGS00_PLAYER_FOG_ATTRIBUTE * )
			part->attributeBuf[ buffer ] ;
		serial = groupIndex * MGS00_PLAYER_FOG_PARTICLE_COUNT + 1 ;

		for( particle = 0 ; particle < group->count ; particle++,
			current++, previous++, attributes++, serial++ ){
			if( particle % 10 == 0 ){
				group->scale[ particle ] += 60.0F ;
				limit = 600.0F ;
			}else{
				group->scale[ particle ] += 40.0F ;
				limit = 400.0F ;
			}
			if( group->scale[ particle ] >= limit ){
				group->scale[ particle ] = limit ;
			}

			if( ( particle & 1 ) == 0 ){
				group->angle[ particle ] += MGS00_PlayerFxRandomUnit() *
					MGS00_PLAYER_FOG_PHASE_RATE ;
				if( MGS00_PLAYER_FOG_PI < group->angle[ particle ] ){
					group->angle[ particle ] -=
						2.0F * MGS00_PLAYER_FOG_PI ;
				}
			}else{
				group->angle[ particle ] -= MGS00_PlayerFxRandomUnit() *
					MGS00_PLAYER_FOG_PHASE_RATE ;
				if( group->angle[ particle ] < -MGS00_PLAYER_FOG_PI ){
					group->angle[ particle ] +=
						2.0F * MGS00_PLAYER_FOG_PI ;
				}
			}
			player_fog_set_scale( attributes, group->scale[ particle ],
				group->angle[ particle ] ) ;

			if( serial >= 129 ){
				group->alpha[ particle ] -=
					MGS00_PLAYER_FOG_ALPHA_RATE ;
			}else{
				group->alpha[ particle ] -=
					( ( float )serial *
					MGS00_PLAYER_FOG_ALPHA_INDEX_RATE + 0.5F ) *
					MGS00_PLAYER_FOG_ALPHA_RATE ;
			}
			alpha = group->alpha[ particle ] ;
			if( alpha <= 0.0F ){
				alpha = 0.0F ;
				group->alpha[ particle ] = alpha ;
			}
			attributes->a = ( short )alpha ;

			velocity = &group->velocity[ particle ] ;
			if( particle % 10 == 0 ){
				velocity->vy += 1.5F ;
			}else{
				velocity->vy -= 3.0F ;
			}
			velocity->vx *= 0.9F ;
			velocity->vz *= 0.9F ;
			velocity->vy *= 0.8F ;
			current->vx = previous->vx + velocity->vx ;
			current->vy = previous->vy + velocity->vy ;
			current->vz = previous->vz + velocity->vz ;

			if( group->alpha[ particle ] <= 0.0F &&
				*fog->source == 1 ){
				MGS00_PlayerFogSpawn( group, current, attributes,
					particle, groupIndex, &cameraOffset ) ;
			}
		}
	}
	fog->frame++ ;
}

void MGS00_PlayerFogReleaseParts(
	MGS00_PLAYER_FOG *fog )
{
	MGS00_PLAYER_FOG_GROUP	*group ;
	int			i ;

	group = fog->group ;
	for( i = 0 ; i < MGS00_PLAYER_FOG_GROUP_COUNT ; i++, group++ ){
		if( group->part != NULL ){
			TEX_ReleaseTexturePage( group->part ) ;
			GS_FreeMeshPart( group->part ) ;
		}
	}
}

int MGS00_PlayerFogInit( MGS00_PLAYER_FOG *fog,
	int *source )
{
	MGS00_PLAYER_FOG_GROUP	*group ;
	DG_TEX			*texture ;
	int			i ;

	fog->source = source ;
	fog->frame = 0 ;
	fog->emissionFrame = 0 ;
	texture = DG_GetTexture( STR_Strcode(
		( u_char const * )"fog_gas01_alp" ) ) ;
	for( i = 0 ; i < MGS00_PLAYER_FOG_GROUP_COUNT ; i++ ){
		fog->group[ i ].part = NULL ;
	}

	group = fog->group ;
	for( i = 0 ; i < MGS00_PLAYER_FOG_GROUP_COUNT ; i++, group++ ){
		group->part = GS_CreateMeshPart( MGS00_PLAYER_FOG_MESH_FLAGS,
			1, MGS00_PLAYER_FOG_PARTICLE_COUNT ) ;
		if( group->part != NULL ){
			TEX_AcquireTexturePage( group->part, 0 ) ;
		}
		if( group->part == NULL ){
			DBG_Printf( "null prim\n" ) ;
			return -1 ;
		}
		MGS00_PlayerFogInitGroup( group->part, texture, group ) ;
	}
	return 0 ;
}

u_long MGS00_PlayerFogCreate( int *source )
{
	MGS00_PLAYER_FOG	*fog ;
	u_long			handle ;
	float			available ;
	float			total ;

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;

	fog = ( MGS00_PLAYER_FOG * )MEM_Alloc( sizeof( MGS00_PLAYER_FOG ),
		2, 16 ) ;
	if( fog != NULL ) MGS00_PlayerFogConstruct( fog ) ;
	if( fog == NULL ) return 0 ;

	handle = ACT_CreateNode( fog, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &fog->actor ) ;
		return 0 ;
	}
	if( MGS00_PlayerFogInit( fog, source ) < 0 ){
		ACT_DestroyNode( &fog->actor ) ;
		return 0 ;
	}
	return handle ;
}

void MGS00_PlayerFogDestruct( MGS00_PLAYER_FOG *fog,
	u_long flags )
{
	fog->actor.vtable = &MGS00_PlayerFogMethodTable ;
	MGS00_PlayerFogReleaseParts( fog ) ;
	ACT_ReleaseNode( &fog->actor, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		if( ( fog->actor.flags & ACT_NODE_STATIC ) == 0 ){
			MEM_Free( fog ) ;
		}
	}
}

int MGS00_OozeBloodUnpackVertices( AN_CVD const *cvd,
	AN_CVD_MODEL const *model, FVECTOR *vertices, int first,
	int count )
{
	SVECTOR const *source ;
	float	scale ;
	int	i ;

	if( first < 0 || count <= 0 || first >= model->vertexCount ) return 0 ;
	if( model->vertexCount - first < count ){
		count = model->vertexCount - first ;
	}
	source = model->vertices + first ;
	scale = ( cvd->flags & AN_CVD_VERTEX_INTEGER ) ?
		1.0F : 0.0625F ;
	for( i = 0 ; i < count ; i++, source++, vertices++ ){
		vertices->vx = ( float )source->vx * scale ;
		vertices->vy = ( float )source->vy * scale ;
		vertices->vz = ( float )source->vz * scale ;
		vertices->vw = ( float )source->pad * scale ;
	}
	return count ;
}

void MGS00_OozeBloodLoadProgram( void )
{
}

void MGS00_OozeBloodPrepareMatrices( AN_MODEL *model )
{
	AN_SKELETON	*skeleton ;
	FMATRIX		*source ;
	FMATRIX		*matrix ;
	FVECTOR		*offset ;
	int		count ;
	int		i ;
	int		row, column ;

	if( ( int )model->createFlags < 0 ){
		mgs00_ooze_blood_matrices[ 0 ] = model->local ;
		return ;
	}

	count = model->matrixCount ;
	if( count > MGS00_OOZE_BLOOD_MATRIX_LIMIT ){
		count = MGS00_OOZE_BLOOD_MATRIX_LIMIT ;
	}
	skeleton = model->skeleton ;
	source = model->worldMats ;
	matrix = mgs00_ooze_blood_matrices ;
	for( i = 0 ; i < count ; i++, skeleton++, source++, matrix++ ){
		for( row = 0 ; row < 4 ; row++ ){
			for( column = 0 ; column < 4 ; column++ ){
				matrix->m[ row ][ column ] =
					source->m[ row ][ column ] ;
			}
		}
		offset = &skeleton->boundOffset ;
		for( column = 0 ; column < 4 ; column++ ){
			matrix->m[ 3 ][ column ] -=
				matrix->m[ 0 ][ column ] * offset->vx +
				matrix->m[ 1 ][ column ] * offset->vy +
				matrix->m[ 2 ][ column ] * offset->vz ;
		}
	}
}

int MGS00_OozeBloodSkinVertices( AN_CVD_MODEL const *model,
	FVECTOR *vertices, int first, int count )
{
	AN_CVD_SKIN const *skin ;
	FMATRIX		*matrix ;
	FVECTOR		vertex ;
	FVECTOR		transformed ;
	FVECTOR		result ;
	float		weight ;
	int		j ;
	int		i ;

	if( first < 0 || count <= 0 || first >= model->vertexCount ) return 0 ;
	if( model->vertexCount - first < count ){
		count = model->vertexCount - first ;
	}
	skin = model->skin + first ;
	for( i = 0 ; i < count ; i++, skin++, vertices++ ){
		vertex = *vertices ;
		result.vx = 0.0F ;
		result.vy = 0.0F ;
		result.vz = 0.0F ;
		result.vw = 0.0F ;
		for( j = 0 ; j < 4 ; j++ ){
			matrix = &mgs00_ooze_blood_matrices[ skin->influences[ j ].matrixIndex ] ;
			weight = ( float )skin->influences[ j ].weight *
				MGS00_OOZE_BLOOD_WEIGHT_SCALE ;
			MGS00_ApplyMatrix( &transformed, matrix,
				&vertex ) ;
			result.vx += transformed.vx * weight ;
			result.vy += transformed.vy * weight ;
			result.vz += transformed.vz * weight ;
			result.vw += transformed.vw * weight ;
		}
		*vertices = result ;
	}
	return count ;
}

long MGS00_PlayerOozeBloodSignal( void *actor, int signal,
	ACT_SIGNAL_VALUE value )
{
	MGS00_PLAYER_OOZE_BLOOD	*work ;

	work = ( MGS00_PLAYER_OOZE_BLOOD * )actor ;
	if( work == NULL ) return 0 ;

	if( signal == 0 ){
		MGS00_PlayerOozeBloodClear( work, 0.0F ) ;
	}else if( signal == 1 ){
		MGS00_PlayerOozeBloodAddSignal( work,
			value.data ) ;
	}else if( signal == 2 ){
		MGS00_PlayerOozeBloodClear( work,
			( float )value.number * MGS00_OOZE_BLOOD_SIGNAL_SCALE ) ;
	}
	return 0 ;
}

void MGS00_PlayerOozeBloodConstruct(
	MGS00_PLAYER_OOZE_BLOOD *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &MGS00_PlayerOozeBloodMethodTable ;
	work->model = NULL ;
	work->cvd = NULL ;
	work->colors = NULL ;
	work->weights = NULL ;
	work->bindings = NULL ;
	work->bindingCount = 0 ;
	work->next = NULL ;
	work->previousModelFlag = 0 ;
}

void MGS00_PlayerOozeBloodDetach( MGS00_PLAYER_OOZE_BLOOD *work )
{
	MGS00_PLAYER_OOZE_BLOOD **link, *other ;
	MGS00_OOZE_COLOR_BINDING *binding, *saved ;
	int i, j, hasBinding ;

	if( work == NULL || work->model == NULL || work->bindings == NULL ) return ;
	hasBinding = 0 ;
	for( link = &OozeBloodBindings ; *link != NULL ; ){
		other = *link ;
		if( other == work ){
			*link = other->next ; continue ;
		}
		if( other->model == work->model ){
			hasBinding = 1 ;
			other->previousModelFlag &= work->previousModelFlag ;
			for( i = 0 ; i < work->bindingCount ; i++ ){
				binding = &work->bindings[ i ] ;
				for( j = 0 ; j < other->bindingCount ; j++ ){
					saved = &other->bindings[ j ] ;
					if( saved->unit == binding->unit &&
					    saved->previous == binding->colors )
						saved->previous = binding->previous ;
				}
			}
		}
		link = &other->next ;
	}
	for( i = 0 ; i < work->bindingCount ; i++ ){
		binding = &work->bindings[ i ] ;
		if( binding->unit->activeColors == binding->colors )
			binding->unit->activeColors = binding->previous ;
	}
	if( !hasBinding ) work->model->createFlags =
		( work->model->createFlags & ~MGS00_OOZE_BLOOD_MODEL_FLAG ) |
		work->previousModelFlag ;
	work->model = NULL ;
	work->next = NULL ;
}

void MGS00_PlayerOozeBloodDestruct( MGS00_PLAYER_OOZE_BLOOD *work,
	u_long flags )
{
	work->actor.vtable = &MGS00_PlayerOozeBloodMethodTable ;
	MGS00_PlayerOozeBloodDetach( work ) ;
	if( work->colors != NULL ) MEM_Free( work->colors ) ;
	if( work->weights != NULL ) MEM_Free( work->weights ) ;
	if( work->bindings != NULL ) MEM_Free( work->bindings ) ;
	work->colors = NULL ; work->weights = NULL ; work->bindings = NULL ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		if( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
			MEM_Free( work ) ;
		}
	}
}

int MGS00_PlayerOozeBloodAllocBuffers(
	MGS00_PLAYER_OOZE_BLOOD *work, AN_MODEL *model )
{
	MGS00_OOZE_COLOR_BINDING *bindings ;
	AN_CVD_MODEL const *source ;
	AN_MODEL_UNIT *unit ;
	u_int *colors ;
	float *weights ;
	u_int colorCount, weightCount, offset ;
	int matrices, count, i, j, vertex, influence ;

	if( work == NULL || work->colors != NULL ||
	    !MGS00_ModelCvdMapValid( model, work->cvd ) ) return -1 ;
	matrices = ( int )model->createFlags < 0 ? 1 : model->matrixCount ;
	if( matrices <= 0 || ( ( int )model->createFlags >= 0 &&
	    ( model->worldMats == NULL || model->skeleton == NULL ) ) ) return -1 ;
	if( matrices > MGS00_OOZE_BLOOD_MATRIX_LIMIT ) matrices = MGS00_OOZE_BLOOD_MATRIX_LIMIT ;
	weightCount = 0 ;
	for( i = 0 ; i < work->cvd->modelCount ; i++ ){
		source = &work->cvd->models[ i ] ;
		if( source->vertexCount < 0 || ( source->vertexCount != 0 &&
		    ( source->vertices == NULL || source->skin == NULL ) ) ||
		    ( u_int )source->vertexCount > UINT_MAX / sizeof( float ) - weightCount ) return -1 ;
		weightCount += source->vertexCount ;
		for( vertex = 0 ; vertex < source->vertexCount ; vertex++ ){
			for( influence = 0 ; influence < 4 ; influence++ ){
				if( source->skin[ vertex ].influences[ influence ].matrixIndex >= matrices ) return -1 ;
			}
		}
	}
	colorCount = 0 ;
	for( i = 0 ; i < model->n_units ; i++ ){
		unit = &model->units[ i ] ;
		for( j = 0 ; j < unit->n_packs ; j++ ){
			count = MGS00_ModelPacketVertexCount( unit, j ) ;
			if( count < 0 || count > INT_MAX - 3 ) return -1 ;
			count = ( count + 3 ) & ~3 ;
			if( ( u_int )count > UINT_MAX / sizeof( u_int ) - colorCount ) return -1 ;
			colorCount += count ;
		}
	}
	if( colorCount == 0 || weightCount == 0 ||
	    ( u_int )model->n_units > UINT_MAX / sizeof( *bindings ) ) return -1 ;
	colors = MEM_Alloc( colorCount * sizeof( *colors ), 2, 16 ) ;
	if( colors == NULL ) return -1 ;
	weights = MEM_Alloc( weightCount * sizeof( *weights ), 2, 16 ) ;
	if( weights == NULL ){
		MEM_Free( colors ) ; return -1 ;
	}
	bindings = MEM_Alloc( model->n_units * sizeof( *bindings ), 2, 16 ) ;
	if( bindings == NULL ){
		MEM_Free( weights ) ; MEM_Free( colors ) ; return -1 ;
	}
	memset( colors, 0x80, colorCount * sizeof( *colors ) ) ;
	memset( weights, 0, weightCount * sizeof( *weights ) ) ;
	offset = 0 ;
	for( i = 0 ; i < model->n_units ; i++ ){
		unit = &model->units[ i ] ;
		bindings[ i ].unit = unit ;
		bindings[ i ].previous = unit->activeColors ;
		bindings[ i ].colors = colors + offset ;
		for( j = 0 ; j < unit->n_packs ; j++ )
			offset += ( MGS00_ModelPacketVertexCount( unit, j ) + 3 ) & ~3 ;
	}
	work->model = model ; work->colors = colors ; work->weights = weights ;
	work->bindings = bindings ; work->bindingCount = model->n_units ;
	work->previousModelFlag = model->createFlags & MGS00_OOZE_BLOOD_MODEL_FLAG ;
	for( i = 0 ; i < work->bindingCount ; i++ )
		bindings[ i ].unit->activeColors = bindings[ i ].colors ;
	work->next = OozeBloodBindings ; OozeBloodBindings = work ;
	return 0 ;
}

int MGS00_PlayerOozeBloodInit( MGS00_PLAYER_OOZE_BLOOD *work,
	AN_MODEL *model, int modelId )
{
	work->cvd = DG_GetCvd( (u_int)modelId ) ;
	if( work->cvd == NULL ) return -1 ;
	if( model == NULL ) return -1 ;
	if( MGS00_PlayerOozeBloodAllocBuffers( work, model ) < 0 ){
		return -1 ;
	}

	model->createFlags |= MGS00_OOZE_BLOOD_MODEL_FLAG ;
	work->color.r = 64 ;
	work->color.g = 0 ;
	work->color.b = 0 ;
	work->color.cd = 128 ;
	GV_SetActorSignalFunc( &work->actor,
		MGS00_PlayerOozeBloodSignal ) ;
	return 0 ;
}

void MGS00_PlayerOozeBloodAddSignal( MGS00_PLAYER_OOZE_BLOOD *work,
	FVECTOR *position )
{
	MGS00_PlayerOozeBloodAdd( work, position, position->vw ) ;
}

void MGS00_PlayerOozeBloodAdd( MGS00_PLAYER_OOZE_BLOOD *work,
	FVECTOR *position, float range )
{
	AN_CVD_MODEL const *cvdModel ;
	AN_CVD_MAP const *map ;
	AN_CVD_PACKET const *pack ;
	AN_MODEL_UNIT		*unit ;
	FVECTOR			*vertex ;
	float			*weightCursor ;
	float			*weightBase ;
	CVECTOR			*color ;
	CVECTOR			*colorBase ;
	u_short const *index ;
	float			rangeSquared ;
	float			inverseRange ;
	float			red, green, blue ;
	float			dx, dy, dz ;
	float			distanceSquared ;
	float			weight ;
	int			first ;
	int			count ;
	int			modelIndex, vertexIndex ;
	int			mapIndex, packIndex, indexIndex ;

	rangeSquared = range * range ;
	inverseRange = 1.0F / range ;
	if( work->model == NULL || work->cvd == NULL ||
		work->weights == NULL || work->colors == NULL ) return ;

	MGS00_OozeBloodLoadProgram() ;
	MGS00_OozeBloodPrepareMatrices( work->model ) ;
	weightCursor = work->weights ;
	red = ( float )( ( int )work->color.r - 128 ) ;
	green = ( float )( ( int )work->color.g - 128 ) ;
	blue = ( float )( ( int )work->color.b - 128 ) ;

	cvdModel = work->cvd->models ;
	for( modelIndex = 0 ; modelIndex < work->cvd->modelCount ;
		modelIndex++, cvdModel++ ){
		first = 0 ;
		weightBase = weightCursor ;
		while( first < cvdModel->vertexCount ){
			count = MGS00_OozeBloodUnpackVertices( work->cvd,
				cvdModel, mgs00_ooze_blood_vertex_scratch,
				first, MGS00_OOZE_BLOOD_VERTEX_BLOCK ) ;
			MGS00_OozeBloodSkinVertices( cvdModel,
				mgs00_ooze_blood_vertex_scratch, first,
				MGS00_OOZE_BLOOD_VERTEX_BLOCK ) ;

			vertex = mgs00_ooze_blood_vertex_scratch ;
			for( vertexIndex = 0 ; vertexIndex < count ;
				vertexIndex++, vertex++, weightCursor++ ){
				dx = vertex->vx - position->vx ;
				dy = vertex->vy - position->vy ;
				dz = vertex->vz - position->vz ;
				distanceSquared = dx * dx + dy * dy + dz * dz ;
				if( distanceSquared < rangeSquared ){
					weight = *weightCursor +
					( range - sqrtf( distanceSquared ) ) *
					inverseRange ;
					*weightCursor = weight < 1.0F ? weight : 1.0F ;
				}
			}
			first += count ;
		}

		map = work->cvd->maps ;
		unit = work->model->units ;
		for( mapIndex = 0 ; mapIndex < work->cvd->mapCount ;
			mapIndex++, map++, unit++ ){
			if( map->modelId != cvdModel->id ) continue ;
			color = ( CVECTOR * )unit->activeColors ;
			pack = map->packets ;
			for( packIndex = 0 ; packIndex < map->packetCount ;
				packIndex++, pack++ ){
				colorBase = color ;
				index = pack->indices ;
				for( indexIndex = 0 ;
					indexIndex < pack->indexCount ;
					indexIndex++, index++, color++ ){
					weight = weightBase[
					*index & MGS00_OOZE_BLOOD_INDEX_MASK ] ;
					if( weight == 0.0F ){
						*color = ( CVECTOR ){ 128, 128, 128, 128 } ;
					}else{
						color->b = ( u_char )( ( int )(
							weight * blue ) - 128 ) ;
						color->r = ( u_char )( ( int )(
							weight * red ) - 128 ) ;
						color->g = ( u_char )( ( int )(
							weight * green ) - 128 ) ;
					}
				}
				color = colorBase +
					( ( pack->indexCount + 3 ) & ~3 ) ;
			}
		}
	}
}

void MGS00_PlayerOozeBloodClear( MGS00_PLAYER_OOZE_BLOOD *work,
	float scale )
{
	AN_CVD_MODEL const *cvdModel ;
	AN_CVD_MAP const *map ;
	AN_CVD_PACKET const *pack ;
	AN_MODEL_UNIT		*unit ;
	float			*weightCursor ;
	float			*weightBase ;
	CVECTOR			*color ;
	CVECTOR			*colorBase ;
	u_short const *index ;
	float			red, green, blue ;
	float			weight ;
	int			modelIndex, vertexIndex ;
	int			mapIndex, packIndex, indexIndex ;

	if( work->model == NULL || work->cvd == NULL ||
		work->weights == NULL || work->colors == NULL ) return ;

	weightCursor = work->weights ;
	red = ( float )( ( int )work->color.r - 128 ) ;
	green = ( float )( ( int )work->color.g - 128 ) ;
	blue = ( float )( ( int )work->color.b - 128 ) ;
	cvdModel = work->cvd->models ;
	for( modelIndex = 0 ; modelIndex < work->cvd->modelCount ;
		modelIndex++, cvdModel++ ){
		weightBase = weightCursor ;
		for( vertexIndex = 0 ; vertexIndex < cvdModel->vertexCount ;
			vertexIndex++, weightCursor++ ){
			*weightCursor *= scale ;
		}

		map = work->cvd->maps ;
		unit = work->model->units ;
		for( mapIndex = 0 ; mapIndex < work->cvd->mapCount ;
			mapIndex++, map++, unit++ ){
			if( map->modelId != cvdModel->id ) continue ;
			color = ( CVECTOR * )unit->activeColors ;
			pack = map->packets ;
			for( packIndex = 0 ; packIndex < map->packetCount ;
				packIndex++, pack++ ){
				colorBase = color ;
				index = pack->indices ;
				for( indexIndex = 0 ; indexIndex < pack->indexCount ;
					indexIndex++, index++, color++ ){
					weight = weightBase[
					*index & MGS00_OOZE_BLOOD_INDEX_MASK ] ;
					if( weight > MGS00_OOZE_BLOOD_CLEAR_LIMIT ){
						color->b = ( u_char )( ( int )(
							weight * blue ) - 128 ) ;
						color->r = ( u_char )( ( int )(
							weight * red ) - 128 ) ;
						color->g = ( u_char )( ( int )(
							weight * green ) - 128 ) ;
					}else{
						*color = ( CVECTOR ){ 128, 128, 128, 128 } ;
					}
				}
				color = colorBase +
					( ( pack->indexCount + 3 ) & ~3 ) ;
			}
		}
	}
}

void MGS00_PlayerOozeBloodUpdate(
	MGS00_PLAYER_OOZE_BLOOD *work )
{
	( void )work ;
}

u_long MGS00_PlayerOozeBloodCreate( AN_MODEL *model,
	int modelId )
{
	MGS00_PLAYER_OOZE_BLOOD	*work ;
	u_long				handle ;

	work = ( MGS00_PLAYER_OOZE_BLOOD * )MEM_Alloc(
		sizeof( MGS00_PLAYER_OOZE_BLOOD ), 2, 16 ) ;
	if( work != NULL ) MGS00_PlayerOozeBloodConstruct( work ) ;
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( work, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( MGS00_PlayerOozeBloodInit( work, model, modelId ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}


static void *blood_scratch( u_int offset )
{
	return GS_NativeScratchpad + offset ;
}

static void blood_set_uv( MGS00_BLOOD_ATTRIBUTE *attribute,
	DG_TEX const *texture, u_int mode )
{
	short u0, u1, v0, v1, swap ;

	u0 = ( short )( int )( texture->u_offset * 4096.0F ) ;
	u1 = ( short )( int )( ( texture->u_offset + texture->u_scale ) *
		4096.0F ) ;
	v0 = ( short )( int )( texture->v_offset * 4096.0F ) ;
	v1 = ( short )( int )( ( texture->v_offset + texture->v_scale ) *
		4096.0F ) ;
	if( mode == 1 || mode == 2 ){
		swap = v0 ; v0 = v1 ; v1 = swap ;
	}
	if( mode == 1 || mode == 3 ){
		swap = u0 ; u0 = u1 ; u1 = swap ;
	}
	attribute[ 0 ].u = u0 ;
	attribute[ 0 ].v = v0 ;
	attribute[ 1 ].u = u0 ;
	attribute[ 1 ].v = v1 ;
	attribute[ 2 ].u = u1 ;
	attribute[ 2 ].v = v0 ;
	attribute[ 3 ].u = u1 ;
	attribute[ 3 ].v = v1 ;
}

static void MGS00_BloodWaveBuild( GS_MESH_PART *part, DG_TEX *texture,
	u_long64 packetWord, u_int color )
{
	FVECTOR			*vertices ;
	MGS00_BLOOD_ATTRIBUTE	*attribute ;
	u_int			mode ;
	int			i ;

	TEX_BindMeshTexture( part, texture ) ;
	part->texture.alpha.data = packetWord ;
	vertices = ( FVECTOR * )blood_scratch( 0 ) ;
	attribute = ( MGS00_BLOOD_ATTRIBUTE * )blood_scratch( 0x1000 ) ;
	mode = MGS00_PlayerFxRandom() >> 16 & 3U ;
	blood_set_uv( attribute, texture, mode ) ;
	for( i = 0 ; i < 4 ; i++ ){
		vertices[ i ].vx = 0.0F ;
		vertices[ i ].vy = 0.0F ;
		vertices[ i ].vz = 0.0F ;
		vertices[ i ].vw = 1.0F ;
		attribute[ i ].r = ( short )( color & 0xffU ) ;
		attribute[ i ].g = ( short )( color >> 8 & 0xffU ) ;
		attribute[ i ].b = ( short )( color >> 16 & 0xffU ) ;
		attribute[ i ].a = ( short )( color >> 24 ) ;
		attribute[ i ].q = 0x1000 ;
		attribute[ i ].adc = i < 2 ?
			( short )( u_short )0x8fff : 0x0fff ;
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertices, 0x10, 4 ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertices, 0x10, 4 ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attribute, 0x10, 4 ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 0x10, 4 ) ;
}

static int MGS00_BloodWaveInit( MGS00_BLOOD_WAVE *work,
	FVECTOR const *position, FVECTOR const *direction, float scale,
	u_long64 packetWord, u_int color, u_int textureId,
	int mode )
{
	DG_TEX		*texture ;
	GS_MESH_PART	*part ;

	work->position = *position ;
	work->direction = *direction ;
	MGS00_PlayerFxScale( &work->velocity, direction, scale ) ;
	work->position.vw = 1.0F ;
	work->direction.vw = 1.0F ;
	work->velocity.vw = 1.0F ;
	work->mode = mode ;
	work->part = NULL ;
	work->state = MEM_Alloc( sizeof( *work->state ), 2, 0x10 ) ;
	if( work->state == NULL ){
		DBG_Printf( "blood_drop.cc: null unit\n" ) ;
		return -1 ;
	}
	work->state->frame = 0 ;
	part = GS_CreateMeshPart( MGS00_BLOOD_WAVE_MESH_FLAGS, 1, 4 ) ;
	if( part != NULL ) TEX_AcquireTexturePage( part, 0 ) ;
	work->part = part ;
	if( part == NULL ){
		DBG_Printf( "null prim\n" ) ;
		return -1 ;
	}
	texture = DG_GetTexture( textureId ) ;
	MGS00_BloodWaveBuild( part, texture, packetWord, color ) ;
	return 1 ;
}

static void MGS00_BloodWaveRelease(
	MGS00_BLOOD_WAVE *work )
{
	if( work->state != NULL ) MEM_Free( work->state ) ;
	if( work->part != NULL ){
		TEX_ReleaseTexturePage( work->part ) ;
		GS_FreeMeshPart( work->part ) ;
	}
}

static void MGS00_BloodWaveDestruct( MGS00_BLOOD_WAVE *work,
	u_long flags )
{
	work->actor.vtable = &MGS00_BloodWaveMethodTable ;
	MGS00_BloodWaveRelease( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
	    ( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( work ) ;
	}
}

u_long MGS00_BloodWaveCreate( float scale, FVECTOR const *position,
	FVECTOR const *direction, int packetWord, u_int color,
	u_int textureId )
{
	MGS00_BLOOD_WAVE	*work ;
	u_long			handle ;
	float			available, total ;

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;
	work = ( MGS00_BLOOD_WAVE * )MEM_Alloc(
		sizeof( MGS00_BLOOD_WAVE ), 2, 0x10 ) ;
	if( work != NULL ){
		MGS00_BloodWaveConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( MGS00_BloodWaveInit( work, position, direction, scale,
		( u_int )packetWord, color, textureId, 1 ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

u_long MGS00_BloodWaveCreateMode0( float scale,
	FVECTOR const *position, FVECTOR const *direction, int packetWord,
	u_int color, u_int textureId )
{
	MGS00_BLOOD_WAVE	*work ;
	u_long			handle ;
	float			available, total ;

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;
	work = ( MGS00_BLOOD_WAVE * )MEM_Alloc(
		sizeof( MGS00_BLOOD_WAVE ), 2, 0x10 ) ;
	if( work != NULL ){
		MGS00_BloodWaveConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( MGS00_BloodWaveInit( work, position, direction, scale,
		( u_int )packetWord, color, textureId, 0 ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void MGS00_BloodDropBuild( GS_MESH_PART *part, DG_TEX *texture,
	int count, FVECTOR const *startPosition, FVECTOR const *startVelocity,
	float velocityRate, float baseSize,
	float unusedRate )
{
	FVECTOR			*vertices ;
	MGS00_BLOOD_ATTRIBUTE	*attribute ;
	FVECTOR			position, velocity, offset ;
	FVECTOR			*vertexStart ;
	MGS00_BLOOD_ATTRIBUTE	*attributeStart ;
	float			size, projection ;
	u_int			mode ;
	int			delay ;
	int			i, j ;

	( void )baseSize ;
	( void )unusedRate ;
	TEX_BindMeshTexture( part, texture ) ;
	part->texture.alpha.data = MGS00_BLOOD_DROP_PACKET_WORD ;

	vertexStart = part->vertexBuf[ 0 ] ;
	attributeStart = ( MGS00_BLOOD_ATTRIBUTE * )part->attributeBuf[ 0 ] ;
	vertices = vertexStart ;
	attribute = attributeStart ;
	position = *startPosition ;
	velocity = *startVelocity ;
	delay = 0 ;
	for( i = 0 ; i < count ; i++ ){
		if( ( MGS00_PlayerFxRandom() >> 16 ) % 10U <
		    MGS00_BLOOD_DROP_LARGE_CHANCE ){
			size = MGS00_PlayerFxRandomUnit() * MGS00_BLOOD_DROP_LARGE_SIZE +
				MGS00_BLOOD_DROP_LARGE_SIZE ;
			delay = ( int )( ( MGS00_PlayerFxRandom() >> 16 ) % 3U ) + 2 ;
		}else{
			size = MGS00_PlayerFxRandomUnit() * MGS00_BLOOD_DROP_SMALL_SIZE +
				MGS00_BLOOD_DROP_SMALL_SIZE ;
		}
		if( delay > 0 ){
			offset.vx = MGS00_PlayerFxRandomSigned() *
				MGS00_BLOOD_DROP_LARGE_RANGE ;
			offset.vy = MGS00_PlayerFxRandomSigned() *
				MGS00_BLOOD_DROP_LARGE_RANGE ;
		}else{
			offset.vx = MGS00_PlayerFxRandomSigned() *
				MGS00_BLOOD_DROP_SMALL_RANGE ;
			offset.vy = MGS00_PlayerFxRandomSigned() *
				MGS00_BLOOD_DROP_SMALL_RANGE ;
		}
		offset.vz = 0.0F ;
		offset.vw = 1.0F ;

		mode = MGS00_PlayerFxRandom() >> 16 & 3U ;
		blood_set_uv( attribute, texture, mode ) ;
		vertices[ 0 ].vx = position.vx ;
		vertices[ 0 ].vy = position.vy + size ;
		vertices[ 0 ].vz = MGS00_BLOOD_DROP_DEPTH ;
		vertices[ 0 ].vw = 1.0F ;
		vertices[ 1 ].vx = position.vx - size ;
		vertices[ 1 ].vy = position.vy ;
		vertices[ 1 ].vz = MGS00_BLOOD_DROP_DEPTH ;
		vertices[ 1 ].vw = 1.0F ;
		vertices[ 2 ].vx = position.vx + size ;
		vertices[ 2 ].vy = position.vy ;
		vertices[ 2 ].vz = MGS00_BLOOD_DROP_DEPTH ;
		vertices[ 2 ].vw = 1.0F ;
		vertices[ 3 ].vx = position.vx ;
		vertices[ 3 ].vy = position.vy - size ;
		vertices[ 3 ].vz = MGS00_BLOOD_DROP_DEPTH ;
		vertices[ 3 ].vw = 1.0F ;
		for( j = 0 ; j < 4 ; j++ ){
			MGS00_PlayerFxAdd( &vertices[ j ], &vertices[ j ], &offset ) ;
			projection = CAM_GetProjectionScale256() *
				MGS00_BLOOD_DROP_PROJECTION_RATE ;
			vertices[ j ].vx *= MGS00_BLOOD_DROP_PROJECTION_RATE ;
			vertices[ j ].vx *= MGS00_BLOOD_DROP_DEPTH / projection ;
			projection = CAM_GetProjectionScale256() *
				MGS00_BLOOD_DROP_PROJECTION_RATE ;
			vertices[ j ].vy = vertices[ j ].vy /
				MGS00_BLOOD_DROP_VIEW_HEIGHT *
				( MGS00_BLOOD_DROP_VIEW_SCALE / projection ) ;
			attribute[ j ].r = 60 ;
			attribute[ j ].g = 6 ;
			attribute[ j ].b = 2 ;
			attribute[ j ].a = 0 ;
			attribute[ j ].q = 0x1000 ;
			attribute[ j ].adc = j < 2 ?
				( short )( u_short )0x8fff : 0x0fff ;
		}
		vertices += 4 ;
		attribute += 4 ;
		if( delay > 0 ){
			delay-- ;
		}else{
			MGS00_PlayerFxScale( &velocity, &velocity, velocityRate ) ;
			MGS00_PlayerFxAdd( &position, &position, &velocity ) ;
		}
	}
	vertices = vertexStart ;
	attribute = attributeStart ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertices, 0x10,
		count * 4 ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 0x10,
		count * 4 ) ;
}

static int MGS00_BloodDropInit( MGS00_BLOOD_DROP *work,
	FVECTOR const *position, FVECTOR const *velocity, int count,
	float size )
{
	DG_TEX		*texture ;
	GS_MESH_PART	*part ;

	work->alpha = NULL ;
	part = GS_CreateMeshPartSimple( MGS00_BLOOD_DROP_MESH_FLAGS,
		count * 4 ) ;
	if( part != NULL ) TEX_AcquireTexturePage( part, 0 ) ;
	work->part = part ;
	if( part == NULL ){
		DBG_Printf( "prim null.\n" ) ;
		return -1 ;
	}
	work->alpha = ( float * )MEM_Alloc( count * sizeof( float ), 2,
		0x10 ) ;
	if( work->alpha == NULL ){
		DBG_Printf( "pfAlpha null.\n" ) ;
		return -1 ;
	}
	work->count = count ;
	texture = DG_GetTexture( STR_Strcode(
		( u_char const * )MGS00_BLOOD_DROP_TEXTURE ) ) ;
	MGS00_BloodDropBuild( part, texture, count, position, velocity,
		MGS00_BLOOD_DROP_VELOCITY_RATE, size,
		MGS00_BLOOD_DROP_UNUSED_RATE ) ;
	work->frame = 0 ;
	return 0 ;
}

static void MGS00_BloodDropRelease(
	MGS00_BLOOD_DROP *work )
{
	if( work->part != NULL ){
		TEX_ReleaseTexturePage( work->part ) ;
		GS_FreeMeshPart( work->part ) ;
	}
	if( work->alpha != NULL ) MEM_Free( work->alpha ) ;
}

static void MGS00_BloodDropDestruct( MGS00_BLOOD_DROP *work,
	u_long flags )
{
	work->actor.vtable = &MGS00_BloodDropMethodTable ;
	MGS00_BloodDropRelease( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
	    ( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( work ) ;
	}
}

u_long MGS00_BloodDropCreate( float size,
	FVECTOR const *position, FVECTOR const *velocity,
	int count )
{
	MGS00_BLOOD_DROP	*work ;
	u_long			handle ;

	work = ( MGS00_BLOOD_DROP * )MEM_Alloc(
		sizeof( MGS00_BLOOD_DROP ), 2, 0x10 ) ;
	if( work != NULL ){
		MGS00_BloodDropConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( MGS00_BloodDropInit( work, position, velocity, count,
		size ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( GS_Environment( "GS_TRACE_SCREEN_EFFECTS" ) != NULL ){
		fprintf( stderr, "[screen-blood] frame=%u count=%d size=%g "
			"part=%p position=%g,%g,%g velocity=%g,%g,%g\n",
			ACT_FrameCount, count, size, work->part,
			position->vx, position->vy, position->vz,
			velocity->vx, velocity->vy, velocity->vz ) ;
	}
	return handle ;
}

static void MGS00_BloodWaveUpdate(
	MGS00_BLOOD_WAVE *work )
{
	FVECTOR		line[ 3 ] ;
	FVECTOR		hit ;
	FVECTOR		velocity ;
	FVECTOR		target ;
	FVECTOR		middle ;
	FVECTOR		cameraPosition ;
	FMATRIX		inverseCamera ;
	FMATRIX		*camera ;
	COL_POLY	*polygon ;
	FVECTOR		*vertices ;
	float		distanceSquared ;
	int		buffer ;
	int		count ;
	u_int		textureId ;

	line[ 0 ] = work->position ;
	MGS00_PlayerFxAdd( &work->position, &work->position, &work->velocity ) ;
	work->velocity.vy -= MGS00_BLOOD_WAVE_GRAVITY ;
	MGS00_PlayerFxScale( &work->velocity, &work->velocity,
		MGS00_BLOOD_WAVE_DAMPING ) ;
	line[ 1 ] = work->position ;
	MGS00_PlayerFxSubtract( &line[ 2 ], &line[ 1 ], &line[ 0 ] ) ;
	polygon = COL_LineCheck( line, &hit, 0 ) ;
	if( polygon != NULL ){
		DBG_Printf( "Hzd hit\n" ) ;
		velocity = work->velocity ;
		velocity.vy = 0.0F ;
		if( !MGS00_PlayerFxVectorIsZero( &velocity ) ){
			MGS00_PlayerFxNormalize( &velocity ) ;
			MGS00_PlayerFxScale( &velocity, &velocity,
				MGS00_BLOOD_WAVE_HIT_SPEED ) ;
			count = ( int )( ( MGS00_PlayerFxRandom() >> 8 ) & 3U ) + 1 ;
			textureId = STR_Strcode( ( u_char const * )
				MGS00_BLOOD_WAVE_DEFAULT_TEXTURE ) ;
			MGS00_NewBloodDecal( MGS00_BLOOD_WAVE_DECAL_RADIUS,
				&hit, &velocity, polygon, 1, 5, count, 1,
				textureId ) ;
		}
		work->part->flags |= MGS00_BLOOD_WAVE_HIDE ;
		ACT_DestroyNode( &work->actor ) ;
		if( work->mode == 1 ){
			SD_Play3DObject( MGS00_BLOOD_WAVE_SOUND, NULL, NULL,
				&hit, NULL ) ;
		}
		return ;
	}

	camera = ( FMATRIX * )CAM_GetMatrixPtr() ;
	cameraPosition = camera->row[ 3 ] ;
	MGS00_PlayerFxSubtract( &velocity, &work->position, &cameraPosition ) ;
	distanceSquared = MGS00_PlayerFxDot( &velocity, &velocity ) ;
	if( distanceSquared < MGS00_BLOOD_WAVE_SCREEN_RANGE_SQ ){
		CAM_ProjectPoint(
			line[ 0 ].component,
			work->position.component ) ;
		MGS00_PlayerFxScale( &line[ 0 ], &line[ 0 ],
			MGS00_BLOOD_WAVE_PROJECT_SCALE ) ;
		line[ 0 ].vz = 0.0F ;
		MT_InversMatrix( &inverseCamera, camera ) ;
		MGS00_PlayerFxTransformDirection( &velocity, &inverseCamera,
			&work->velocity ) ;
		velocity.vw = inverseCamera.m[ 0 ][ 3 ] ;
		MGS00_BloodDropCreate( MGS00_BLOOD_WAVE_DROP_RADIUS,
			&line[ 0 ], &velocity, 8 ) ;
		work->part->flags |= MGS00_BLOOD_WAVE_HIDE ;
		ACT_DestroyNode( &work->actor ) ;
		return ;
	}

	work->state->frame++ ;
	buffer = 1 - MGS00_PlayerFxBufferIndex( work->part ) ;
	CAM_ComputeFacingNormal( MGS00_BLOOD_WAVE_FACE_LENGTH, &velocity,
		&line[ 0 ], &work->position ) ;
	MGS00_PlayerFxSetBufferIndex( work->part, buffer ) ;
	target = line[ 0 ] ;
	MGS00_PlayerFxSubtract( &line[ 0 ], &work->position, &target ) ;
	distanceSquared = MGS00_PlayerFxDot( &line[ 0 ], &line[ 0 ] ) ;
	if( distanceSquared < MGS00_BLOOD_WAVE_SEGMENT_LIMIT_SQ ){
		if( MGS00_PlayerFxVectorIsZero( &line[ 0 ] ) ){
			line[ 0 ].vx = 0.0F ;
			line[ 0 ].vy = 1.0F ;
			line[ 0 ].vz = 0.0F ;
			line[ 0 ].vw = 1.0F ;
		}
		MGS00_PlayerFxNormalize( &line[ 0 ] ) ;
		MGS00_PlayerFxScale( &line[ 0 ], &line[ 0 ],
			MGS00_BLOOD_WAVE_SEGMENT_LENGTH ) ;
		MGS00_PlayerFxAdd( &target, &work->position, &line[ 0 ] ) ;
	}
	AN_VecLerp( MGS00_BLOOD_WAVE_INTERPOLATION, &middle, &target,
		&work->position ) ;
	vertices = work->part->vertexBuf[ buffer ] ;
	vertices[ 0 ] = work->position ;
	MGS00_PlayerFxAdd( &vertices[ 1 ], &middle, &velocity ) ;
	MGS00_PlayerFxSubtract( &vertices[ 2 ], &middle, &velocity ) ;
	vertices[ 3 ] = target ;
}

static void MGS00_BloodDropUpdate(
	MGS00_BLOOD_DROP *work )
{
	FVECTOR			*current, *previous ;
	MGS00_BLOOD_ATTRIBUTE	*attribute ;
	float			alpha ;
	int			buffer, active, i, j ;

	buffer = 1 - MGS00_PlayerFxBufferIndex( work->part ) ;
	MGS00_PlayerFxSetBufferIndex( work->part, buffer ) ;
	current = work->part->vertexBuf[ buffer ] ;
	previous = work->part->vertexBuf[ 1 - buffer ] ;
	attribute = ( MGS00_BLOOD_ATTRIBUTE * )
		work->part->attributeBuf[ buffer ] ;
	if( work->frame < work->count ){
		work->alpha[ work->frame ] = MGS00_BLOOD_DROP_ALPHA ;
		active = work->frame ;
		for( i = 0 ; i < active ; i++ ){
			current[ 1 ].vy = previous[ 1 ].vy -
				MGS00_PlayerFxRandomUnit() * MGS00_BLOOD_DROP_SMALL_FALL ;
			current[ 2 ].vy = previous[ 2 ].vy -
				MGS00_PlayerFxRandomUnit() * MGS00_BLOOD_DROP_LARGE_FALL ;
			current[ 3 ].vy = previous[ 3 ].vy -
				MGS00_PlayerFxRandomUnit() * MGS00_BLOOD_DROP_LARGE_FALL ;
			alpha = work->alpha[ i ] ;
			for( j = 0 ; j < 4 ; j++ ){
				attribute[ j ].a = ( short )( int )alpha ;
			}
			current += 4 ;
			previous += 4 ;
			attribute += 4 ;
		}
	}else{
		active = work->count ;
		for( i = 0 ; i < active ; i++ ){
			work->alpha[ i ] -= MGS00_PlayerFxRandomUnit() * 2.0F +
				MGS00_BLOOD_DROP_FADE_BIAS ;
			if( work->alpha[ i ] < 0.0F ) work->alpha[ i ] = 0.0F ;
			current[ 1 ].vy = previous[ 1 ].vy -
				MGS00_PlayerFxRandomUnit() * MGS00_BLOOD_DROP_SMALL_FALL ;
			current[ 2 ].vy = previous[ 2 ].vy -
				MGS00_PlayerFxRandomUnit() * MGS00_BLOOD_DROP_LARGE_FALL ;
			current[ 3 ].vy = previous[ 3 ].vy -
				MGS00_PlayerFxRandomUnit() * MGS00_BLOOD_DROP_LARGE_FALL ;
			alpha = work->alpha[ i ] ;
			for( j = 0 ; j < 4 ; j++ ){
				attribute[ j ].a = ( short )( int )alpha ;
			}
			current += 4 ;
			previous += 4 ;
			attribute += 4 ;
		}
	}
	if( work->frame >= MGS00_BLOOD_DROP_END_FRAME + 1 ){
		work->part->flags |= MGS00_BLOOD_DROP_HIDE ;
		ACT_DestroyNode( &work->actor ) ;
	}
	work->frame++ ;
}
