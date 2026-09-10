#include "pc_runtime.h"
#include "stage_math.h"
#include "John.h"
#include "John_reaction_effects.h"
#include "break_callback_splatter.h"
#include "frame_feedback_effects.h"
#include "frame_feedback_joint.h"
#include "player.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libhzx/libhzx.h"
#include "../../system/libsnd/libsnd.h"

#include <float.h>
#include <stdio.h>
#include <stdlib.h>

#define MGS00_JOHN_MODEL_EFFECT_HEAP		2
#define MGS00_JOHN_MODEL_EFFECT_ALIGN		16
#define MGS00_JOHN_MODEL_EFFECT_KIND		4
#define MGS00_JOHN_MODEL_EFFECT_PRIORITY	128
#define MGS00_JOHN_MODEL_EFFECT_LIFE		700

typedef struct _MGS00_JOHN_MODEL_EFFECT_WORK {
	ACT_NODE			actor ;
	AN_MODEL			*model ;
	int				life ;
	MGS00_JOHN_MODEL_EFFECT	*effect ;
	u_int				lastMessage ;
	u_int				stopRequested ;
	u_int				playedStartSound ;
	u_char				reserved58[ 8 ] ;
} MGS00_JOHN_MODEL_EFFECT_WORK ;

typedef char mgs00_john_model_effect_work_check[
	sizeof( MGS00_JOHN_MODEL_EFFECT_WORK ) == 0x28 + 14 * sizeof( void * ) ? 1 : -1 ] ;

static void john_model_effect_update( void *object ) ;
static void john_model_effect_destroy( void *object,
	u_long flags ) ;

#if defined( _MSC_VER )
#pragma warning( push )
#pragma warning( disable : 4152 )
#endif
static ACT_VTABLE const JohnModelEffectVtable = {
	.destroy = john_model_effect_destroy,
	.update = john_model_effect_update
} ;
#if defined( _MSC_VER )
#pragma warning( pop )
#endif

static void JohnModelEffectConstruct( MGS00_JOHN_MODEL_EFFECT_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &JohnModelEffectVtable ;
}

void MGS00_JohnStopModelEffect( u_long64 handle )
{
	MGS00_JOHN_MODEL_EFFECT_WORK *work ;

	work = ( MGS00_JOHN_MODEL_EFFECT_WORK * )ACT_ResolveHandle( handle ) ;
	if( work != NULL ) work->stopRequested = 1 ;
}

static u_int john_model_effect_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static int john_model_effect_trace_enabled( void )
{
	static int enabled = -1 ;

	if( enabled < 0 ){
		enabled = GS_Environment( "GS_TRACE_JOHN_MODEL_EFFECT" ) != NULL ;
	}
	return enabled ;
}

static int john_model_effect_matrix_finite( FMATRIX const *matrix )
{
	int row, column ;
	float value ;

	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			value = matrix->m[ row ][ column ] ;
			if( value != value || value < -FLT_MAX || value > FLT_MAX ){
				return 0 ;
			}
		}
	}
	return 1 ;
}

static float john_model_effect_random_signed( void )
{
	union {
		u_int	bits ;
		float	value ;
	} random ;

	random.bits = ( john_model_effect_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static float john_model_effect_random_unit( void )
{
	union {
		u_int	bits ;
		float	value ;
	} random ;

	random.bits = ( john_model_effect_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static void john_model_effect_scale( FVECTOR *result, FVECTOR const *input,
	float scale )
{
	result->vx = input->vx * scale ;
	result->vy = input->vy * scale ;
	result->vz = input->vz * scale ;
	result->vw = input->vw * scale ;
}

static void john_model_effect_add( FVECTOR *result, FVECTOR const *left,
	FVECTOR const *right )
{
	result->vx = left->vx + right->vx ;
	result->vy = left->vy + right->vy ;
	result->vz = left->vz + right->vz ;
	result->vw = left->vw + right->vw ;
}

static int john_model_effect_init( MGS00_JOHN_MODEL_EFFECT_WORK *work,
	AN_MODEL *model, MGS00_JOHN_MODEL_EFFECT *effect )
{
	work->model = model ;
	work->life = MGS00_JOHN_MODEL_EFFECT_LIFE ;
	work->effect = effect ;
	work->lastMessage = effect->attachmentFlags ;
	work->playedStartSound = 0 ;
	work->stopRequested = 0 ;
	if( john_model_effect_trace_enabled() ){
		fprintf( stderr,
			"[john-model-effect] frame=%u event=init model=%p effect=%p message=%08x\n",
			ACT_FrameCount, ( void * )model, ( void * )effect,
			effect->attachmentFlags ) ;
	}
	return 0 ;
}

static void john_model_effect_release(
	MGS00_JOHN_MODEL_EFFECT_WORK *work )
{
	( void )work ;
}

static void john_model_effect_destroy( void *object,
	u_long flags )
{
	MGS00_JOHN_MODEL_EFFECT_WORK *work = object ;

	work->actor.vtable = &JohnModelEffectVtable ;
	john_model_effect_release( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

static void john_model_effect_update( void *object )
{
	MGS00_JOHN_MODEL_EFFECT_WORK *work = object ;

	FVECTOR			position ;
	FVECTOR			direction ;
	FVECTOR			velocity ;
	FVECTOR			rotated ;
	FVECTOR			line[ 3 ] ;
	COL_POLY			*polygon ;
	u_int			message ;
	u_int			random ;
	float			range ;
	float			impactScale ;
	int			threshold ;

	if( work->stopRequested != 0 ) return ;
	message = work->effect->attachmentFlags ;
	if( work->lastMessage != message ){
		if( john_model_effect_trace_enabled() ){
			fprintf( stderr,
				"[john-model-effect] frame=%u event=message model=%p old=%08x new=%08x life=%d\n",
				ACT_FrameCount, ( void * )work->model, work->lastMessage,
				message, work->life ) ;
		}
		if( !( ( ( message & 1U ) != 0 &&
			( work->lastMessage & 1U ) != 0 ) ||
			( message & 8U ) != 0 || ( message & 0x10U ) != 0 ) ){
			work->life = MGS00_JOHN_MODEL_EFFECT_LIFE ;
		}
		work->lastMessage = message ;
	}
	if( work->life < 0 ) return ;

	if( john_model_effect_trace_enabled() &&
		( !john_model_effect_matrix_finite( &work->model->worldMats[ 2 ] ) ||
		  !john_model_effect_matrix_finite( &work->model->worldMats[ 3 ] ) ) ){
		fprintf( stderr,
			"[john-model-effect] frame=%u event=nonfinite-model model=%p message=%08x life=%d joint2-pos=(%g,%g,%g,%g) joint3-pos=(%g,%g,%g,%g)\n",
			ACT_FrameCount, ( void * )work->model, message, work->life,
			work->model->worldMats[ 2 ].m[ 3 ][ 0 ],
			work->model->worldMats[ 2 ].m[ 3 ][ 1 ],
			work->model->worldMats[ 2 ].m[ 3 ][ 2 ],
			work->model->worldMats[ 2 ].m[ 3 ][ 3 ],
			work->model->worldMats[ 3 ].m[ 3 ][ 0 ],
			work->model->worldMats[ 3 ].m[ 3 ][ 1 ],
			work->model->worldMats[ 3 ].m[ 3 ][ 2 ],
			work->model->worldMats[ 3 ].m[ 3 ][ 3 ] ) ;
	}

	if( ( message & 0x18U ) != 0 ){
		position = work->model->worldMats[ 2 ].row[ 3 ] ;
		direction = work->model->worldMats[ 2 ].row[ 1 ] ;
		john_model_effect_scale( &direction, &direction, 100.0F ) ;
		john_model_effect_add( &position, &position, &direction ) ;
		velocity = work->model->worldMats[ 2 ].row[ 2 ] ;
		john_model_effect_scale( &velocity, &velocity, 200.0F ) ;
		range = 100.0F ;
		impactScale = 1.0F ;
		threshold = 400 ;
	}else{
		if( ( message & 1U ) == 0 ) return ;
		position = work->model->worldMats[ 3 ].row[ 3 ] ;
		direction = work->model->worldMats[ 3 ].row[ 1 ] ;
		range = 20.0F ;
		impactScale = 0.6F ;
		threshold = 630 ;
	}

	position.vx += john_model_effect_random_signed() * range ;
	position.vy += john_model_effect_random_signed() * range ;
	position.vz += john_model_effect_random_signed() * range ;

	if( work->life > threshold ){
		random = john_model_effect_random() ;
		if( ( ( random >> 16 ) % 32U ) == 0 ){
			MGS00_NewJointBurst( impactScale * 100.0F, &position,
				&direction, 1 ) ;
			if( work->playedStartSound == 0 ){
				SD_Play3DObject( 0x1006, NULL, NULL, &position, NULL ) ;
				work->playedStartSound = 1 ;
			}else{
				SD_Play3DObject( 0x000e10fc, NULL, NULL, &position,
					NULL ) ;
			}
		}
	}else{
		if( work->life < 301 ){
			random = john_model_effect_random() ;
			if( ( ( random >> 16 ) & 31U ) == 0 ){
				MGS00_RandomRotateVector( 1.57079637F, &rotated, &direction ) ;
				MGS00_NewJohnAction11Debris(
					&work->model->worldMats[ 2 ], &position, &rotated ) ;
				SD_Play3DObject( 0x000e10fc, NULL, NULL, &position,
					NULL ) ;
			}
		}else{
			random = john_model_effect_random() ;
			if( ( ( random >> 16 ) % 100U ) == 0 ){
				MGS00_NewJointBurst( impactScale * 30.0F, &position,
					&direction, 1 ) ;
				SD_Play3DObject( 0x000e10fc, NULL, NULL, &position,
					NULL ) ;
			}
		}
		random = john_model_effect_random() ;
		if( ( ( random >> 16 ) % 40U ) == 0 ){
			MGS00_BloodWaveCreateMode0(
				john_model_effect_random_unit() * 50.0F, &position,
				( FVECTOR const * )&work->model->worldMats[ 2 ].m[ 1 ], 68,
				0x80202064U, STR_Strcode( ( u_char const * )
					"blood_17_alp" ) ) ;
		}
		random = john_model_effect_random() ;
		if( ( random >> 16 & 15U ) == 0 ){
			velocity.vx = john_model_effect_random_signed() ;
			velocity.vy = john_model_effect_random_unit() - 0.7F ;
			if( velocity.vy == 0.0F ) velocity.vy = 0.01F ;
			velocity.vz = john_model_effect_random_signed() ;
			MGS00_NewReactionParticle( 8.0F, NULL, &position, &velocity,
				0, 1 ) ;
		}
	}

	random = john_model_effect_random() ;
	if( ( random >> 16 & 31U ) == 0 ){
		if( john_model_effect_trace_enabled() ){
			fprintf( stderr,
				"[john-model-effect] frame=%u event=splatter model=%p message=%08x life=%d position=(%g,%g,%g,%g) direction=(%g,%g,%g,%g)\n",
				ACT_FrameCount, ( void * )work->model, message, work->life,
				position.vx, position.vy, position.vz, position.vw,
				direction.vx, direction.vy, direction.vz, direction.vw ) ;
		}
		MGS00_NewJointSplatter( &position, &direction, 0xdc001078U,
			0xdc001078U ) ;
		MGS00_NewImpactMist( &position, &direction ) ;
		random = john_model_effect_random() ;
		if( ( random >> 16 & 3U ) == 0 ){
			direction.vy = -50.0F ;
			john_model_effect_scale( &direction, &direction,
				impactScale * 10.0F ) ;
			MGS00_RandomRotateVector( 0.78539819F, &rotated,
				&direction ) ;
			line[ 0 ] = position ;
			john_model_effect_add( &line[ 1 ], &position, &rotated ) ;
			line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
			line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
			line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
			line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
			polygon = COL_LineCheck( line, NULL, 0 ) ;
			if( polygon != NULL ){
				MGS00_NewBloodDecal( 500.0F, &position, &direction,
					polygon, 8, 1, 1, 0,
					STR_Strcode( ( u_char const * )
						"blood_03_alp" ) ) ;
			}
		}
		SD_Play3DObject( 0x000e10fc, NULL, NULL, &position, NULL ) ;
	}
	work->life-- ;
	if( work->life < 0 && john_model_effect_trace_enabled() )
		fprintf( stderr, "[john-model-effect] frame=%u event=expired model=%p message=%08x life=%d\n",
			ACT_FrameCount, ( void * )work->model, message, work->life ) ;
}

u_long64 MGS00_JohnCreateModelEffect( AN_MODEL *model,
	MGS00_JOHN_MODEL_EFFECT *effect )
{
	MGS00_JOHN_MODEL_EFFECT_WORK	*work ;
	u_long				handle ;
	float				available ;
	float				total ;

	available = ( float )( u_int )GV_GetFreeMemorySize(
		MGS00_JOHN_MODEL_EFFECT_HEAP ) ;
	total = ( float )MEM_GetTotalMemorySize( MGS00_JOHN_MODEL_EFFECT_HEAP ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;
	work = ( MGS00_JOHN_MODEL_EFFECT_WORK * )MEM_Alloc( sizeof( *work ),
		MGS00_JOHN_MODEL_EFFECT_HEAP, MGS00_JOHN_MODEL_EFFECT_ALIGN ) ;
	if( work == NULL ) return 0 ;
	JohnModelEffectConstruct( work ) ;
	handle = ACT_CreateNode( &work->actor, MGS00_JOHN_MODEL_EFFECT_KIND,
		MGS00_JOHN_MODEL_EFFECT_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( john_model_effect_init( work, model, effect ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}
