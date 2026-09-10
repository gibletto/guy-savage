#include "pc_runtime.h"
#include "break_callback.h"
#include "break_callback_primitive.h"
#include "break_callback_splatter.h"
#include "stage_math.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libhzx/libhzx.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"
#include <math.h>

#include "pc_model.h"
#include <stdio.h>
#include <stdlib.h>

u_int MGS00_BreakModelHandle ;
void const *MGS00_BreakModelData ;
u_int MGS00_BreakModelCode ;

#define MGS00_BREAK_ACTOR_KIND		6
#define MGS00_BREAK_ACTOR_PRIORITY	0x80

#define MGS00_BREAK_RNG_TEST_MASK	0x00011101U
#define MGS00_BREAK_VECTOR_EPSILON	1.0e-12F
#define MGS00_BREAK_FALL_LIMIT		-1000.0F
#define MGS00_BREAK_FRAGMENT_Y_BIAS	2.0F
#define MGS00_BREAK_FRAGMENT_SPEED_BASE	30.0F
#define MGS00_BREAK_FRAGMENT_SPEED_RANGE	20.0F
#define MGS00_BREAK_SPLATTER_SPEED	600.0F
#define MGS00_BREAK_AXIS_RATE		4.0F
#define MGS00_BREAK_PI			3.1415927F
#define MGS00_BREAK_DEGREES_PER_TURN	180.0F

#define MGS00_BREAK_SPARK_DARK		0x00000001
#define MGS00_BREAK_SPLATTER		0x00000002
#define MGS00_BREAK_SPARK_LIGHT		0x00000004

#define MGS00_BREAK_EFFECT_SLOT_COUNT	256
#define MGS00_BREAK_EFFECT_LIVE		0x10000000U
#define MGS00_BREAK_EFFECT_PHASE_SHIFT	16

#define MGS00_BREAK_SOUND_FENCE		0x1019
#define MGS00_BREAK_SOUND_CONTAINER	0x1018
#define MGS00_BREAK_SOUND_WALL		0x1015
#define MGS00_BREAK_SOUND_CRATE		0x1016
#define MGS00_BREAK_SOUND_DRUM		0x1017

#define MGS00_BREAK_KEY_FENCE02		0x00133482U
#define MGS00_BREAK_KEY_FENCE03		0x00133484U
#define MGS00_BREAK_KEY_CONTAINER	0x00019aeeU
#define MGS00_BREAK_KEY_WALL_A		0x00d190e5U
#define MGS00_BREAK_KEY_WALL_B		0x00d190e6U
#define MGS00_BREAK_KEY_DRUM		0x0037c616U
#define MGS00_BREAK_KEY_CRATE		0x0041c978U

typedef struct _MGS00_BREAK_VELOCITY {
	FVECTOR linear ;
	FVECTOR angular ;
} MGS00_BREAK_VELOCITY ;

typedef struct _MGS00_BREAK_WORK {
	ACT_NODE actor ;
	FMATRIX light[ 2 ] ;
	FVECTOR axis[ 8 ] ;
	MGS00_BREAK_VELOCITY *velocity ;
	AN_MODEL *model ;
	int fragmentCount ;
	float gravity ;
	int frame ;
	u_int effectFlags ;
	u_int reserved158[ 2 ] ;
} MGS00_BREAK_WORK ;

typedef char mgs00_break_velocity_size_check[
	sizeof( MGS00_BREAK_VELOCITY ) == 0x20 ? 1 : -1 ] ;
typedef char mgs00_break_work_size_check[
	sizeof( MGS00_BREAK_WORK ) == 0x120 + 16 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_break_work_offset_check[
	offsetof( MGS00_BREAK_WORK, light ) == 0x10 + 12 * sizeof( void * ) &&
	offsetof( MGS00_BREAK_WORK, axis ) == 0x90 + 12 * sizeof( void * ) &&
	offsetof( MGS00_BREAK_WORK, velocity ) == 0x110 + 12 * sizeof( void * ) &&
	offsetof( MGS00_BREAK_WORK, model ) == 0x110 + 13 * sizeof( void * ) &&
	offsetof( MGS00_BREAK_WORK, fragmentCount ) == 0x110 + 14 * sizeof( void * ) &&
	offsetof( MGS00_BREAK_WORK, gravity ) == 0x114 + 14 * sizeof( void * ) &&
	offsetof( MGS00_BREAK_WORK, frame ) == 0x118 + 14 * sizeof( void * ) &&
	offsetof( MGS00_BREAK_WORK, effectFlags ) == 0x11c + 14 * sizeof( void * ) ? 1 : -1 ] ;

static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;

static ACT_VTABLE const BreakVtable = {
	.destroy = Die,
	.update = Act
} ;

static void BreakConstruct( MGS00_BREAK_WORK *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &BreakVtable ;
	work->model = NULL ;
	work->velocity = NULL ;
}

static u_int break_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float break_random_signed( void )
{
	union {
		u_int bits ;
		float value ;
	} random ;

	random.bits = ( break_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static float break_random_unit( void )
{
	union {
		u_int bits ;
		float value ;
	} random ;

	random.bits = ( break_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float break_rsqrt( float value )
{
	return 1.0F / sqrtf( value ) ;
}

static void normalize_vector( FVECTOR *vector )
{
	float lengthSq ;
	float scale ;

	lengthSq = vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
	if( lengthSq <= MGS00_BREAK_VECTOR_EPSILON ) return ;

	scale = break_rsqrt( lengthSq ) ;
	vector->vx *= scale ;
	vector->vy *= scale ;
	vector->vz *= scale ;
	vector->vw *= scale ;
}

static void transform_vector( FVECTOR *result, FMATRIX const *matrix,
	FVECTOR const *vector )
{
	FVECTOR value ;

	value.vx = matrix->m[ 0 ][ 0 ] * vector->vx +
		matrix->m[ 1 ][ 0 ] * vector->vy +
		matrix->m[ 2 ][ 0 ] * vector->vz +
		matrix->m[ 3 ][ 0 ] * vector->vw ;
	value.vy = matrix->m[ 0 ][ 1 ] * vector->vx +
		matrix->m[ 1 ][ 1 ] * vector->vy +
		matrix->m[ 2 ][ 1 ] * vector->vz +
		matrix->m[ 3 ][ 1 ] * vector->vw ;
	value.vz = matrix->m[ 0 ][ 2 ] * vector->vx +
		matrix->m[ 1 ][ 2 ] * vector->vy +
		matrix->m[ 2 ][ 2 ] * vector->vz +
		matrix->m[ 3 ][ 2 ] * vector->vw ;
	value.vw = matrix->m[ 0 ][ 3 ] * vector->vx +
		matrix->m[ 1 ][ 3 ] * vector->vy +
		matrix->m[ 2 ][ 3 ] * vector->vz +
		matrix->m[ 3 ][ 3 ] * vector->vw ;
	*result = value ;
}

static void multiply_matrix( FMATRIX *result, FMATRIX const *left,
	FMATRIX const *right )
{
	FMATRIX value ;
	int row ;
	int lane ;

	for( row = 0 ; row < 4 ; row++ ){
		for( lane = 0 ; lane < 4 ; lane++ ){
			value.m[ row ][ lane ] =
				left->m[ 0 ][ lane ] * right->m[ row ][ 0 ] +
				left->m[ 1 ][ lane ] * right->m[ row ][ 1 ] +
				left->m[ 2 ][ lane ] * right->m[ row ][ 2 ] +
				left->m[ 3 ][ lane ] * right->m[ row ][ 3 ] ;
		}
	}
	*result = value ;
}

static void set_fragment_matrices( AN_MODEL *model,
	FMATRIX const *local )
{
	AN_SKELETON *skeleton ;
	FMATRIX *world ;
	int count ;

	if( model == NULL ) return ;
	if( local != NULL ) model->local = *local ;
	if( ( int )model->createFlags < 0 ) return ;

	count = model->matrixCount ;
	skeleton = model->skeleton ;
	world = model->worldMats ;
	while( count > 0 ){
		*world = model->local ;
		transform_vector( ( FVECTOR * )world->m[ 3 ], &model->local,
			&skeleton->boundOffset ) ;
		skeleton++ ;
		world++ ;
		count-- ;
	}
}

void MGS00_UpdateModelMatrices( AN_MODEL *model, void const *unused,
	FVECTOR *rotations,
	FVECTOR const *translations )
{
	AN_SKELETON	*skeleton ;
	FMATRIX		*world ;
	FMATRIX const	*parent ;
	FVECTOR		translation ;
	int		count ;

	( void )unused ;
	if( model == NULL ) return ;
	if( ( int )model->createFlags < 0 ) return ;

	count = model->matrixCount ;
	skeleton = model->skeleton ;
	world = model->worldMats ;
	while( count > 0 ){
		if( skeleton->parentIndex == -1 ){
			parent = &model->local ;
		}else{
			parent = &model->worldMats[ skeleton->parentIndex ] ;
		}
		if( rotations == NULL ){
			world->m[ 0 ][ 0 ] = 1.0F ;
			world->m[ 0 ][ 1 ] = 0.0F ;
			world->m[ 0 ][ 2 ] = 0.0F ;
			world->m[ 0 ][ 3 ] = 0.0F ;
			world->m[ 1 ][ 0 ] = 0.0F ;
			world->m[ 1 ][ 1 ] = 1.0F ;
			world->m[ 1 ][ 2 ] = 0.0F ;
			world->m[ 1 ][ 3 ] = 0.0F ;
			world->m[ 2 ][ 0 ] = 0.0F ;
			world->m[ 2 ][ 1 ] = 0.0F ;
			world->m[ 2 ][ 2 ] = 1.0F ;
			world->m[ 2 ][ 3 ] = 0.0F ;
			world->m[ 3 ][ 0 ] = 0.0F ;
			world->m[ 3 ][ 1 ] = 0.0F ;
			world->m[ 3 ][ 2 ] = 0.0F ;
			world->m[ 3 ][ 3 ] = 1.0F ;
		}else{
			MT_QuatToMatrix( world, rotations ) ;
			rotations++ ;
		}
		multiply_matrix( world, parent, world ) ;
		if( translations == NULL ){
			translation = skeleton->trans ;
		}else{
			translation.vx = skeleton->trans.vx + translations->vx ;
			translation.vy = skeleton->trans.vy + translations->vy ;
			translation.vz = skeleton->trans.vz + translations->vz ;
			translation.vw = 1.0F ;
			translations++ ;
		}
		transform_vector( ( FVECTOR * )world->m[ 3 ], parent,
			&translation ) ;
		skeleton++ ;
		world++ ;
		count-- ;
	}
}

int MGS00_EmitFragmentMark( FVECTOR const *position,
	u_int color )
{
	MGS00_PRIMITIVE_WORK *work ;
	GS_MESH_PART *context ;
	GS_MESH_ROW *record0 ;
	GS_MESH_ROW *record1 ;
	FVECTOR *position0 ;
	FVECTOR *position1 ;
	MGS00_PRIMITIVE_ATTRIBUTE *color0 ;
	MGS00_PRIMITIVE_ATTRIBUTE *color1 ;
	u_int *slots ;
	FVECTOR direction ;
	u_int slot ;
	u_int value ;
	int clock ;
	int vertex ;

	work = MGS00_GetBreakPrimitive() ;
	if( work == NULL ) return -1 ;

	slots = work->slot ;
	for( slot = 0 ; slot < MGS00_BREAK_EFFECT_SLOT_COUNT ; slot++ ){
		if( ( slots[ slot ] & MGS00_BREAK_EFFECT_LIVE ) == 0 ) break ;
	}
	if( slot == MGS00_BREAK_EFFECT_SLOT_COUNT ){
		DBG_Printf( "ERR MAX EFFECT PRIM\n" ) ;
		return -1 ;
	}

	value = break_random() ;
	slots[ slot ] = MGS00_BREAK_EFFECT_LIVE |
		( ( ( value >> 5 ) & 0xffU ) << MGS00_BREAK_EFFECT_PHASE_SHIFT ) ;
	if( color == 0xffffffffU ){
		color = work->defaultColor ;
	}

	context = work->part ;
	clock = ( int )context->bufferClock ;
	record0 = &context->row[ clock ][ slot ] ;
	record1 = &context->row[ 1 - clock ][ slot ] ;

	position0 = record1->vertexStream ;
	position1 = record0->vertexStream ;
	color0 = record0->attributeStream ;
	color1 = record1->attributeStream ;

	for( vertex = 0 ; vertex < 4 ; vertex++ ){
		direction.vx = break_random_signed() ;
		direction.vz = break_random_signed() ;
		if( ( vertex & 1 ) != 0 ){
			direction.vy = break_random_unit() + 0.001F ;
		}else{
			direction.vy = -0.001F - break_random_unit() ;
		}
		direction.vw = 0.0F ;
		normalize_vector( &direction ) ;
		direction.vx *= 16.0F ;
		direction.vy *= 16.0F ;
		direction.vz *= 16.0F ;
		direction.vw *= 16.0F ;

		position0[ vertex ].vx = position->vx + direction.vx ;
		position0[ vertex ].vy = position->vy + direction.vy ;
		position0[ vertex ].vz = position->vz + direction.vz ;
		position0[ vertex ].vw = position->vw + direction.vw ;
		position1[ vertex ] = *position ;

		color0[ vertex ].r = ( short )( color & 0xffU ) ;
		color0[ vertex ].g = ( short )( ( color >> 8 ) & 0xffU ) ;
		color0[ vertex ].b = ( short )( ( color >> 16 ) & 0xffU ) ;
		color1[ vertex ].r = color0[ vertex ].r ;
		color1[ vertex ].g = color0[ vertex ].g ;
		color1[ vertex ].b = color0[ vertex ].b ;
	}
	return 0 ;
}

static void Act( void *actorContext )
{
	MGS00_BREAK_WORK *work = actorContext ;

	AN_MODEL *model ;
	MGS00_BREAK_VELOCITY *velocity ;
	FMATRIX *matrix ;
	FMATRIX rotation ;
	FVECTOR axisAngle ;
	FVECTOR splatterVelocity ;
	FVECTOR *position ;
	int activeCount ;
	int fragment ;

	model = work->model ;
	velocity = work->velocity ;
	activeCount = 0 ;
	if( work->fragmentCount > 1 ){
		matrix = model->worldMats + 1 ;
		for( fragment = 1 ; fragment < work->fragmentCount ; fragment++ ){
			position = ( FVECTOR * )matrix->m[ 3 ] ;
			if( position->vy < MGS00_BREAK_FALL_LIMIT ){
				matrix++ ;
				velocity++ ;
				continue ;
			}

			axisAngle = work->axis[ fragment & 7 ] ;
			axisAngle.vw = velocity->angular.vw ;
			MGS00_QuatSetValue( &axisAngle, &axisAngle ) ;
			MT_QuatToMatrix( &rotation, &axisAngle ) ;
			multiply_matrix( matrix, matrix, &rotation ) ;
			position->vx += velocity->linear.vx ;
			position->vy += velocity->linear.vy ;
			position->vz += velocity->linear.vz ;
			position->vw += velocity->linear.vw ;
			velocity->linear.vy += work->gravity ;

			if( ( work->effectFlags & MGS00_BREAK_SPARK_DARK ) != 0 &&
				( fragment & 8 ) != 0 && work->frame < 2 &&
				( break_random() & MGS00_BREAK_RNG_TEST_MASK ) != 0 ){
				MGS00_EmitFragmentMark( position, 0xffffffffU ) ;
			}
			if( ( work->effectFlags & MGS00_BREAK_SPARK_LIGHT ) != 0 &&
				( fragment & 8 ) != 0 && work->frame < 2 &&
				( break_random() & MGS00_BREAK_RNG_TEST_MASK ) != 0 ){
				MGS00_EmitFragmentMark( position, 0x28080808U ) ;
			}
			if( ( work->effectFlags & MGS00_BREAK_SPLATTER ) != 0 &&
				( fragment & 8 ) != 0 && work->frame < 2 &&
				( break_random() & MGS00_BREAK_RNG_TEST_MASK ) != 0 ){
				splatterVelocity.vx = break_random_signed() ;
				splatterVelocity.vy = break_random_unit() + 0.001F ;
				splatterVelocity.vz = break_random_signed() ;
				splatterVelocity.vw = 0.0F ;
				normalize_vector( &splatterVelocity ) ;
				splatterVelocity.vx *= MGS00_BREAK_SPLATTER_SPEED ;
				splatterVelocity.vy *= MGS00_BREAK_SPLATTER_SPEED ;
				splatterVelocity.vz *= MGS00_BREAK_SPLATTER_SPEED ;
				splatterVelocity.vw *= MGS00_BREAK_SPLATTER_SPEED ;
				MGS00_NewBreakSplatter( position, &splatterVelocity,
					0x00808080U, 0x00808080U, 66,
					STR_Strcode( ( u_char const * )"blood_07_alp" ),
					STR_Strcode( ( u_char const * )"blood_02_alp" ) ) ;
			}

			activeCount++ ;
			matrix++ ;
			velocity++ ;
		}
	}

	if( activeCount == 0 ) ACT_DestroyNode( &work->actor ) ;
	work->frame++ ;
}

static void cleanup( MGS00_BREAK_WORK *work )
{
	if( work->model != NULL ){
		AN_RefreshFrame( work->model ) ;
		AN_DestroyModel( work->model ) ;
	}
	if( work->velocity != NULL ) MEM_Free( work->velocity ) ;
}

static int initialize( MGS00_BREAK_WORK *work, FMATRIX const *world,
	FMATRIX const *light,
	u_int modelCode, u_int effectFlags,
	float gravity )
{
	AN_MODEL *model ;
	AN_SKELETON *skeleton ;
	MGS00_BREAK_VELOCITY *velocity ;
	u_int hash ;
	AN_MODEL_RESOURCE *data ;
	FVECTOR direction ;
	float speed ;
	int index ;

	work->gravity = gravity ;
	work->effectFlags = effectFlags ;
	work->velocity = NULL ;
	work->model = NULL ;
	work->frame = 0 ;

	hash = modelCode & FS_RESID_MASK ;
	data = AN_GetModelResource( FS_RESID_KEY( FS_RESID_MODEL_A, hash ) );
	if( data == NULL ){
		if( GS_Environment( "GS_TRACE_BREAK_RENDER" ) != NULL ){
			u_int mdcKey = FS_RESID_KEY( FS_RESID_MODEL_A, hash ) ;
			u_int mdbKey = FS_RESID_KEY( FS_RESID_MODEL_B, hash ) ;
			fprintf( stderr,
				"[break-render] frame=%u phase=model-miss code=%08x "
				"hash=%06x mdc=%08x mdb=%08x mdc-data=%p mdb-data=%p "
				"mdc-handle=%u mdb-handle=%u\n",
				ACT_FrameCount, modelCode, hash, mdcKey, mdbKey,
				( void const * )data,
				FS_GetResource( mdbKey ).data,
				GS_PC_FindModelResourceHandle( mdcKey ),
				GS_PC_FindModelResourceHandle( mdbKey ) ) ;
		}
		DBG_Printf( "ERR NO MODEL MDC DATA<%d>\n", modelCode ) ;
		data = AN_GetModelResource(
			FS_RESID_KEY( FS_RESID_MODEL_B, hash ) );
		if( data == NULL ){
			DBG_Printf( "ERR NO MODEL MDB DATA<%d>\n", modelCode ) ;
			return -1 ;
		}
	}

	model = AN_CreateModel( data, 0 ) ;
	if( model != NULL ) AN_SetFrame( model, 0 ) ;
	work->model = model ;
	MGS00_BreakModelData = data ;
	MGS00_BreakModelCode = modelCode ;
	MGS00_BreakModelHandle = AN_ModelResourceHandle( data ) ;
	if( GS_Environment( "GS_TRACE_BREAK_RENDER" ) != NULL ){
		fprintf( stderr,
			"[break-render] frame=%u phase=model-create actor=%p "
			"data=%p handle=%u code=%08x magic=%08x flags=%08x matrices=%d units=%d\n",
			ACT_FrameCount, ( void const * )work, ( void const * )data,
			MGS00_BreakModelHandle, modelCode,
			model != NULL ? AN_ModelFormat( model->resource ) : 0,
			model != NULL ? model->createFlags : 0,
			model != NULL ? model->matrixCount : 0,
			model != NULL ? model->n_units : 0 ) ;
	}
	if( model == NULL ) return -1 ;

	model->local = *world ;
	set_fragment_matrices( model, NULL ) ;
	if( light != NULL ){
		work->light[ 0 ] = light[ 0 ] ;
		work->light[ 1 ] = light[ 1 ] ;
		DG_SetLightMatrix( model, work->light ) ;
	}

	work->fragmentCount = model->matrixCount ;
	velocity = ( MGS00_BREAK_VELOCITY * )MEM_Alloc(
		work->fragmentCount * sizeof( MGS00_BREAK_VELOCITY ), 2, 0x10 ) ;
	work->velocity = velocity ;
	if( velocity == NULL ) return -1 ;

	skeleton = model->skeleton ;
	for( index = 0 ; index < work->fragmentCount ; index++ ){
		direction = skeleton->boundOffset ;
		direction.vw = 0.0F ;
		if( direction.vx == 0.0F && direction.vy == 0.0F &&
			direction.vz == 0.0F ){
			direction.vx = 0.0F ;
			direction.vy = 0.0F ;
			direction.vz = 0.0F ;
			direction.vw = 0.0F ;
		}else{
			normalize_vector( &direction ) ;
		}
		transform_vector( &velocity[ index ].linear, world, &direction ) ;
		velocity[ index ].linear.vy += MGS00_BREAK_FRAGMENT_Y_BIAS ;
		speed = MGS00_BREAK_FRAGMENT_SPEED_BASE +
			break_random_unit() * MGS00_BREAK_FRAGMENT_SPEED_RANGE ;
		velocity[ index ].linear.vx *= speed ;
		velocity[ index ].linear.vy *= speed ;
		velocity[ index ].linear.vz *= speed ;
		velocity[ index ].linear.vw *= speed ;
		velocity[ index ].angular.vx =
			skeleton->boundMin.vx - skeleton->boundMax.vx ;
		velocity[ index ].angular.vy =
			skeleton->boundMin.vy - skeleton->boundMax.vy ;
		velocity[ index ].angular.vz =
			skeleton->boundMin.vz - skeleton->boundMax.vz ;
		speed = break_random_unit() ;
		velocity[ index ].angular.vw = ( speed * MGS00_BREAK_AXIS_RATE ) *
			MGS00_BREAK_PI / MGS00_BREAK_DEGREES_PER_TURN ;
		skeleton++ ;
	}

	for( index = 0 ; index < 8 ; index++ ){
		work->axis[ index ].vx = break_random_signed() ;
		work->axis[ index ].vy = break_random_signed() ;
		work->axis[ index ].vz = break_random_signed() ;
		work->axis[ index ].vw = 0.0F ;
		if( work->axis[ index ].vx == 0.0F &&
			work->axis[ index ].vy == 0.0F &&
			work->axis[ index ].vz == 0.0F ){
			work->axis[ index ].vz = 1.0F ;
		}
		normalize_vector( &work->axis[ index ] ) ;
	}
	return 0 ;
}

u_long MGS00_NewBreakFragments( FMATRIX const *world,
	FMATRIX const *light,
	u_int modelCode, u_int effectFlags,
	float gravity )
{
	MGS00_BREAK_WORK *work ;
	u_long handle ;

	work = ( MGS00_BREAK_WORK * )MEM_Alloc(
		sizeof( MGS00_BREAK_WORK ), 2, 0x10 ) ;
	if( work != NULL ){
		BreakConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, MGS00_BREAK_ACTOR_KIND,
		MGS00_BREAK_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( initialize( work, world, light,
		modelCode, effectFlags, gravity ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void handle_break( HZD_BREAK_EVENT *event, char const *modelName,
	u_int soundId, u_int effectFlags )
{
	HZD_PLANE *plane ;
	FMATRIX *world ;
	u_int modelCode ;

	if( event->confirm != 1 ) return ;

	plane = event->plane ;
	world = event->transform ;
	SD_Play3DObject( soundId, NULL, NULL,
		&world->row[ 3 ], NULL ) ;
	modelCode = STR_Strcode( ( u_char const * )modelName ) ;
	if( GS_Environment( "GS_TRACE_BREAK_RENDER" ) != NULL ){
		fprintf( stderr,
			"[break-render] frame=%u phase=callback-enter name=%s "
			"code=%08x flags=%08x\n", ACT_FrameCount, modelName,
			modelCode, effectFlags ) ;
	}
	{
		u_long fragmentHandle = MGS00_NewBreakFragments( world, NULL,
		modelCode, effectFlags, -5.44444466F ) ;
		if( GS_Environment( "GS_TRACE_BREAK_RENDER" ) != NULL ){
			fprintf( stderr,
				"[break-render] frame=%u phase=callback-exit "
				"name=%s handle=%u\n", ACT_FrameCount, modelName,
				(unsigned int)fragmentHandle ) ;
		}
	}
	HZD_ChangeHazard( plane ) ;
	HZD_ChangeBreakModel( plane ) ;
}

static u_char break_callback( HZD_BREAK_EVENT *event )
{
	DBG_Printf( "Break!! ID<%d> KIND<%d>\n",
		event->plane_id, event->group_key ) ;

	switch( event->group_key ){
	case MGS00_BREAK_KEY_FENCE02:
		handle_break( event, "fence02_koware",
			MGS00_BREAK_SOUND_FENCE, MGS00_BREAK_SPARK_DARK ) ;
		break ;
	case MGS00_BREAK_KEY_FENCE03:
		handle_break( event, "fence03_koware",
			MGS00_BREAK_SOUND_FENCE, MGS00_BREAK_SPARK_DARK ) ;
		break ;
	case MGS00_BREAK_KEY_CONTAINER:
		handle_break( event, "contena_koware",
			MGS00_BREAK_SOUND_CONTAINER, MGS00_BREAK_SPARK_DARK ) ;
		break ;
	case MGS00_BREAK_KEY_WALL_A:
		handle_break( event, "kabea_koware",
			MGS00_BREAK_SOUND_WALL, MGS00_BREAK_SPARK_DARK ) ;
		break ;
	case MGS00_BREAK_KEY_WALL_B:
		handle_break( event, "kabeb_koware",
			MGS00_BREAK_SOUND_WALL, MGS00_BREAK_SPARK_DARK ) ;
		break ;
	case MGS00_BREAK_KEY_DRUM:
		handle_break( event, "dramcan_koware",
			MGS00_BREAK_SOUND_DRUM,
			MGS00_BREAK_SPLATTER | MGS00_BREAK_SPARK_LIGHT ) ;
		break ;
	case MGS00_BREAK_KEY_CRATE:
		handle_break( event, "kibakob_koware",
			MGS00_BREAK_SOUND_CRATE, MGS00_BREAK_SPARK_DARK ) ;
		break ;
	default:
		return HZD_DefaultBreakCallback( event ) ;
	}
	return event->confirm ;
}

void MGS00_RegisterBreakCallback( void )
{
	HZD_BreakCallback = break_callback ;
}

static void Die( void *actorContext,
	u_long flags )
{
	MGS00_BREAK_WORK *work = actorContext ;

	work->actor.vtable = &BreakVtable ;
	cleanup( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}
