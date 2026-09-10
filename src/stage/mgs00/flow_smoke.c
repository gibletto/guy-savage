#include "flow_smoke.h"
#include "overlay_helpers.h"
#include "stage_math.h"
#include "wind_manager.h"
#include "../../game/camera.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libmt/libmt.h"

#include <math.h>
#include <string.h>
#include "libsnd.h"

#define MGS00_FLOW_ACTOR_KIND		4
#define MGS00_FLOW_ACTOR_PRIORITY	0x80
#define MGS00_FLOW_STRAND_COUNT		16
#define MGS00_FLOW_CONTROL_COUNT	7
#define MGS00_FLOW_SAMPLE_COUNT		10
#define MGS00_FLOW_BAND_COUNT		2
#define MGS00_FLOW_VERTICES_PER_STRAND	40
#define MGS00_FLOW_STREAM_STRIDE	16
#define MGS00_FLOW_MESH_FLAGS		0x000b0002U
#define MGS00_FLOW_ALPHA_STATE		0x0000008000000044ULL
#define MGS00_FLOW_COLOR		0x80606b3dU
#define MGS00_FLOW_VECTOR_EPSILON	1.0e-12F
#define MGS00_FLOW_TEXTURE_SCALE	4096.0F
#define MGS00_FLOW_CAMERA_RANGE	25000.0F
#define MGS00_FLOW_LOCAL_LENGTH	4600.0F
#define MGS00_FLOW_LOCAL_HALF_LENGTH	2300.0F
#define MGS00_FLOW_LOCAL_DEPTH		1200.0F
#define MGS00_FLOW_LOCAL_HEIGHT	10.0F
#define MGS00_FLOW_AXIS_Z_MINIMUM	0.01F
#define MGS00_FLOW_AXIS_ANGLE		0.13962634F
#define MGS00_FLOW_WIND_RATE		0.005F
#define MGS00_FLOW_NEAR_WIDTH		2.0F
#define MGS00_FLOW_FAR_WIDTH		8.0F
#define MGS00_FLOW_TEXTURE_RATE	0.002F
#define MGS00_FLOW_TEXTURE_WRAP	-0.1F
#define MGS00_FLOW_ALPHA_MAX		24.0F
#define MGS00_FLOW_FADE_MINIMUM	32
#define MGS00_FLOW_FADE_RANGE		32
#define MGS00_FLOW_INITIAL_WAIT	240
#define MGS00_FLOW_RESPAWN_WAIT	60
#define MGS00_FLOW_HOLD_WAIT		180

typedef struct _MGS00_FLOW_ATTRIBUTE {
	short	r ;
	short	g ;
	short	b ;
	short	a ;
	short	u ;
	short	v ;
	short	q ;
	short	adc ;
} MGS00_FLOW_ATTRIBUTE ;

typedef struct _MGS00_FLOW_STRAND {
	  FVECTOR	control[ MGS00_FLOW_CONTROL_COUNT ] ;
	  FVECTOR	velocity[ MGS00_FLOW_CONTROL_COUNT ] ;
	  FVECTOR	rotation[ MGS00_FLOW_CONTROL_COUNT ] ;
	  short	timer ;
	  short	duration ;
	  short	reserved154 ;
	  u_short	state ;
	  float	texturePhase ;
	  u_int	reserved15c ;
} MGS00_FLOW_STRAND ;

typedef struct _MGS00_FLOW_SAMPLE {
	FVECTOR center ;
	FVECTOR nearEdge ;
	FVECTOR farEdge ;
} MGS00_FLOW_SAMPLE ;

typedef struct _MGS00_FLOW_WORK {
	  ACT_NODE	actor ;
	  MGS00_FLOW_STRAND	strand[ MGS00_FLOW_STRAND_COUNT ] ;
	  short	reserved1640 ;
	  short	reserved1642 ;
	  GS_MESH_PART	*part ;
	  DG_TEX	*texture ;
	  u_int	reserved164c ;
} MGS00_FLOW_WORK ;

typedef char mgs00_flow_attribute_size_check[
	sizeof( MGS00_FLOW_ATTRIBUTE ) == 0x10 ? 1 : -1 ] ;
typedef char mgs00_flow_strand_size_check[
	sizeof( MGS00_FLOW_STRAND ) == 0x160 ? 1 : -1 ] ;
typedef char mgs00_flow_work_size_check[
	sizeof( MGS00_FLOW_WORK ) == 0x1610 + 16 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_flow_work_offset_check[
	offsetof( MGS00_FLOW_WORK, strand ) == 0x10 + 12 * sizeof( void * ) &&
	offsetof( MGS00_FLOW_WORK, reserved1640 ) == 0x1610 + 12 * sizeof( void * ) &&
	offsetof( MGS00_FLOW_WORK, part ) == 0x1610 + 13 * sizeof( void * ) &&
	offsetof( MGS00_FLOW_WORK, texture ) == 0x1610 + 14 * sizeof( void * ) ? 1 : -1 ] ;

static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;

static ACT_VTABLE const FlowSmokeVtable = {
	.destroy = Die,
	.update = Act
} ;

static void FlowSmokeConstruct( MGS00_FLOW_WORK *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &FlowSmokeVtable ;
}

static int mesh_buffer_index( GS_MESH_PART const *part )
{
	return ( int )part->bufferClock ;
}

static void set_mesh_buffer_index( GS_MESH_PART *part, int index )
{
	part->bufferClock = ( u_int )index ;
}

static u_int flow_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float flow_random_unit( void )
{
	union {
		u_int bits ;
		float value ;
	} random ;

	random.bits = ( flow_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float flow_random_signed( void )
{
	union {
		u_int bits ;
		float value ;
	} random ;

	random.bits = ( flow_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static int flow_random_time( int range )
{
	return ( int )( ( flow_random() >> 3 ) % ( u_int )range ) ;
}

static float flow_rsqrt( float value )
{
	return 1.0F / sqrtf( value ) ;
}

static short texture_fixed( float value )
{
	return ( short )( int )( value * MGS00_FLOW_TEXTURE_SCALE ) ;
}

static void vector_add( FVECTOR *result, FVECTOR const *left,
	FVECTOR const *right )
{
	result->vx = left->vx + right->vx ;
	result->vy = left->vy + right->vy ;
	result->vz = left->vz + right->vz ;
	result->vw = left->vw + right->vw ;
}

static void vector_subtract( FVECTOR *result, FVECTOR const *left,
	FVECTOR const *right )
{
	result->vx = left->vx - right->vx ;
	result->vy = left->vy - right->vy ;
	result->vz = left->vz - right->vz ;
	result->vw = left->vw - right->vw ;
}

static void vector_scale( FVECTOR *result, FVECTOR const *vector,
	float scale )
{
	result->vx = vector->vx * scale ;
	result->vy = vector->vy * scale ;
	result->vz = vector->vz * scale ;
	result->vw = vector->vw * scale ;
}

static void vector_cross( FVECTOR *result, FVECTOR const *left,
	FVECTOR const *right )
{
	FVECTOR value ;

	value.vx = left->vy * right->vz - left->vz * right->vy ;
	value.vy = left->vz * right->vx - left->vx * right->vz ;
	value.vz = left->vx * right->vy - left->vy * right->vx ;
	value.vw = left->vw ;
	*result = value ;
}

static void vector_normalize( FVECTOR *vector )
{
	float lengthSquared ;
	float scale ;

	lengthSquared = vector->vx * vector->vx +
		vector->vy * vector->vy + vector->vz * vector->vz ;
	if( lengthSquared > MGS00_FLOW_VECTOR_EPSILON ){
		scale = flow_rsqrt( lengthSquared ) ;
		vector->vx *= scale ;
		vector->vy *= scale ;
		vector->vz *= scale ;
		vector->vw *= scale ;
	}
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

static int seed_strand( MGS00_FLOW_STRAND *strand,
	float height )
{
	FMATRIX basis ;
	FMATRIX const *camera ;
	FVECTOR wind ;
	FVECTOR up ;
	FVECTOR cameraOffset ;
	FVECTOR origin ;
	FVECTOR local ;
	FVECTOR axisAngle ;
	FVECTOR transformed ;
	int i ;

	MGS00_CopyWindVector( &wind ) ;
	if( fabsf( wind.vx ) < 10.0F && fabsf( wind.vz ) < 10.0F ){
		return -1 ;
	}
	wind.vy = 0.0F ;

	memset( &basis, 0, sizeof( basis ) ) ;
	basis.m[ 0 ][ 0 ] = 1.0F ;
	basis.m[ 1 ][ 1 ] = 1.0F ;
	basis.m[ 2 ][ 2 ] = 1.0F ;
	basis.m[ 3 ][ 3 ] = 1.0F ;
	vector_normalize( &wind ) ;
	*( FVECTOR * )( void * )basis.m[ 2 ] = wind ;
	up.vx = 0.0F ;
	up.vy = 1.0F ;
	up.vz = 0.0F ;
	up.vw = 0.0F ;
	vector_cross( ( FVECTOR * )( void * )basis.m[ 0 ], &wind, &up ) ;

	cameraOffset.vx = flow_random_signed() * MGS00_FLOW_CAMERA_RANGE ;
	cameraOffset.vy = 0.0F ;
	cameraOffset.vz = flow_random_signed() * MGS00_FLOW_CAMERA_RANGE ;
	cameraOffset.vw = 0.0F ;
	camera = ( FMATRIX const * )( void const * )CAM_GetMatrixPtr() ;
	vector_add( &origin,
		( FVECTOR const * )( void const * )camera->m[ 3 ],
		&cameraOffset ) ;
	origin.vy = height ;

	for( i = 0 ; i < MGS00_FLOW_CONTROL_COUNT ; i++ ){
		local.vx = ( ( float )i / 6.0F ) * MGS00_FLOW_LOCAL_LENGTH -
			MGS00_FLOW_LOCAL_HALF_LENGTH ;
		local.vy = MGS00_FLOW_LOCAL_HEIGHT ;
		local.vz = flow_random_signed() * MGS00_FLOW_LOCAL_DEPTH ;
		local.vw = 1.0F ;
		transform_vector( &transformed, &basis, &local ) ;
		vector_add( &strand->control[ i ], &transformed, &origin ) ;

		memset( &strand->velocity[ i ], 0, sizeof( FVECTOR ) ) ;
		axisAngle.vx = flow_random_signed() ;
		axisAngle.vy = flow_random_signed() ;
		axisAngle.vz = flow_random_unit() + MGS00_FLOW_AXIS_Z_MINIMUM ;
		axisAngle.vw = 1.0F ;
		vector_normalize( &axisAngle ) ;
		axisAngle.vw = flow_random_unit() * MGS00_FLOW_AXIS_ANGLE ;
		MGS00_QuatSetValue( &strand->rotation[ i ], &axisAngle ) ;
	}
	strand->texturePhase = flow_random_unit() ;
	return 0 ;
}

static void update_strand_curve(
	MGS00_FLOW_STRAND *strand, MGS00_FLOW_SAMPLE *sample )
{
	FVECTOR wind ;
	FVECTOR rotatedWind ;
	FVECTOR width ;
	FMATRIX rotation ;
	int controlIndex ;
	int i ;
	float rate ;

	MGS00_CopyWindVector( &wind ) ;
	vector_scale( &wind, &wind, MGS00_FLOW_WIND_RATE ) ;
	strand->texturePhase -= MGS00_FLOW_TEXTURE_RATE ;
	if( strand->texturePhase < MGS00_FLOW_TEXTURE_WRAP ){
		strand->texturePhase += 1.0F ;
	}

	for( i = 0 ; i < MGS00_FLOW_CONTROL_COUNT ; i++ ){
		MT_QuatToMatrix( &rotation, &strand->rotation[ i ] ) ;
		transform_vector( &rotatedWind, &rotation, &wind ) ;
		vector_add( &strand->control[ i ], &strand->control[ i ],
			&strand->velocity[ i ] ) ;
		vector_add( &strand->velocity[ i ], &strand->velocity[ i ],
			&rotatedWind ) ;
	}

	MGS00_LoadBezier6( strand->control ) ;
	for( i = 0 ; i < MGS00_FLOW_SAMPLE_COUNT ; i++ ){
		rate = ( float )i / 9.0F ;
		controlIndex = ( int )( ( float )i * 0.7F ) ;
		MGS00_EvaluateBezier6( &sample->center, rate ) ;
		vector_scale( &width, &strand->velocity[ controlIndex ],
			-MGS00_FLOW_NEAR_WIDTH ) ;
		vector_subtract( &sample->nearEdge, &sample->center, &width ) ;
		vector_scale( &width, &strand->velocity[ controlIndex ],
			MGS00_FLOW_FAR_WIDTH ) ;
		vector_subtract( &sample->farEdge, &sample->center, &width ) ;
		sample++ ;
	}
}

static void write_strand_stream( FVECTOR *vertex,
	MGS00_FLOW_ATTRIBUTE *attribute, DG_TEX const *texture,
	short alpha, float phase, MGS00_FLOW_SAMPLE const *sample )
{
	FVECTOR *farVertex ;
	MGS00_FLOW_ATTRIBUTE *farAttribute ;
	float nearPhase ;
	float farPhase ;
	int i ;

	farVertex = vertex + MGS00_FLOW_SAMPLE_COUNT * 2 ;
	farAttribute = attribute + MGS00_FLOW_SAMPLE_COUNT * 2 ;
	nearPhase = phase - 0.04F ;
	farPhase = phase + 0.1F ;
	for( i = 0 ; i < MGS00_FLOW_SAMPLE_COUNT ; i++ ){
		vertex[ 0 ] = sample->nearEdge ;
		vertex[ 1 ] = sample->center ;
		farVertex[ 0 ] = sample->center ;
		farVertex[ 1 ] = sample->farEdge ;
		if( i != 0 && i != MGS00_FLOW_SAMPLE_COUNT - 1 ){
			attribute[ 1 ].a = alpha ;
			farAttribute[ 0 ].a = alpha ;
		}
		attribute[ 0 ].v = texture_fixed( texture->v_offset +
			nearPhase * texture->v_scale ) ;
		attribute[ 1 ].v = texture_fixed( texture->v_offset +
			phase * texture->v_scale ) ;
		farAttribute[ 0 ].v = texture_fixed( texture->v_offset +
			phase * texture->v_scale ) ;
		farAttribute[ 1 ].v = texture_fixed( texture->v_offset +
			farPhase * texture->v_scale ) ;
		vertex += 2 ;
		farVertex += 2 ;
		attribute += 2 ;
		farAttribute += 2 ;
		sample++ ;
	}
}

static void Act( void *actorContext )
{
	MGS00_FLOW_WORK *work = actorContext ;

	MGS00_FLOW_SAMPLE samples[ MGS00_FLOW_SAMPLE_COUNT ] ;
	MGS00_FLOW_STRAND *strand ;
	FVECTOR *vertex ;
	MGS00_FLOW_ATTRIBUTE *attribute ;
	int buffer ;
	int i ;
	float alpha ;

	buffer = 1 - mesh_buffer_index( work->part ) ;
	set_mesh_buffer_index( work->part, buffer ) ;
	vertex = work->part->vertexBuf[ buffer ] ;
	attribute = ( MGS00_FLOW_ATTRIBUTE * )
		work->part->attributeBuf[ buffer ] ;
	strand = work->strand ;
	for( i = 0 ; i < MGS00_FLOW_STRAND_COUNT ; i++, strand++ ){
		switch( strand->state ){
		case 0:
			strand->timer-- ;
			if( strand->timer < 0 ) strand->state++ ;
			break ;
		case 1:
			if( seed_strand( strand, 0.0F ) < 0 ){
				strand->state = 0 ;
				strand->timer = ( short )flow_random_time(
					MGS00_FLOW_RESPAWN_WAIT ) ;
			}else{
				strand->state++ ;
				strand->timer = ( short )( MGS00_FLOW_FADE_MINIMUM +
					( ( flow_random() >> 4 ) &
					  ( MGS00_FLOW_FADE_RANGE - 1 ) ) ) ;
				strand->duration = strand->timer ;
			}
			break ;
		case 2:
			alpha = ( 1.0F - ( float )strand->timer /
				( float )strand->duration ) * MGS00_FLOW_ALPHA_MAX ;
			update_strand_curve( strand, samples ) ;
			write_strand_stream( vertex, attribute, work->texture,
				( short )( int )alpha, strand->texturePhase, samples ) ;
			strand->timer-- ;
			if( strand->timer < 0 ){
				strand->state++ ;
				strand->timer = ( short )flow_random_time(
					MGS00_FLOW_HOLD_WAIT ) ;
			}
			break ;
		case 3:
			update_strand_curve( strand, samples ) ;
			write_strand_stream( vertex, attribute, work->texture,
				( short )MGS00_FLOW_ALPHA_MAX,
				strand->texturePhase, samples ) ;
			strand->timer-- ;
			if( strand->timer < 0 ){
				strand->state++ ;
				strand->timer = ( short )( MGS00_FLOW_FADE_MINIMUM +
					( ( flow_random() >> 4 ) &
					  ( MGS00_FLOW_FADE_RANGE - 1 ) ) ) ;
				strand->duration = strand->timer ;
			}
			break ;
		case 4:
			alpha = ( ( float )strand->timer /
				( float )strand->duration ) * MGS00_FLOW_ALPHA_MAX ;
			update_strand_curve( strand, samples ) ;
			write_strand_stream( vertex, attribute, work->texture,
				( short )( int )alpha, strand->texturePhase, samples ) ;
			strand->timer-- ;
			if( strand->timer < 0 ){
				strand->timer = 1 ;
				strand->state++ ;
			}
			break ;
		case 5:
			strand->timer-- ;
			if( strand->timer < 0 ){
				strand->timer = 0 ;
				strand->state = 0 ;
			}
			break ;
		}
		vertex += MGS00_FLOW_VERTICES_PER_STRAND ;
		attribute += MGS00_FLOW_VERTICES_PER_STRAND ;
	}
}

static void initialize_streams( GS_MESH_PART *part, DG_TEX const *texture,
	u_int color )
{
	MGS00_FLOW_ATTRIBUTE attributes[
		MGS00_FLOW_STRAND_COUNT * MGS00_FLOW_VERTICES_PER_STRAND ] ;
	FVECTOR *vertex[ 2 ] ;
	MGS00_FLOW_ATTRIBUTE *attribute ;
	MGS00_FLOW_ATTRIBUTE value ;
	float v0 ;
	float v1 ;
	float u ;
	int strand ;
	int band ;
	int sample ;
	int buffer ;

	vertex[ 0 ] = part->vertexBuf[ 0 ] ;
	vertex[ 1 ] = part->vertexBuf[ 1 ] ;
	attribute = attributes ;
	value.r = ( short )( color & 0xffU ) ;
	value.g = ( short )( ( color >> 8 ) & 0xffU ) ;
	value.b = ( short )( ( color >> 16 ) & 0xffU ) ;
	value.a = 0 ;
	value.q = 4096 ;
	for( strand = 0 ; strand < MGS00_FLOW_STRAND_COUNT ; strand++ ){
		v0 = flow_random_unit() * 0.8F ;
		v1 = v0 + 0.2F ;
		for( band = 0 ; band < MGS00_FLOW_BAND_COUNT ; band++ ){
			for( sample = 0 ; sample < MGS00_FLOW_SAMPLE_COUNT;
				sample++ ){
				for( buffer = 0 ; buffer < 2 ; buffer++ ){
					memset( vertex[ buffer ]++, 0,
						sizeof( FVECTOR ) ) ;
					memset( vertex[ buffer ]++, 0,
						sizeof( FVECTOR ) ) ;
				}
				u = ( float )sample / 9.0F - 0.5F ;
				value.adc = sample == 0 ?
					( short )-28673 : ( short )4095 ;
				value.u = texture_fixed( texture->u_offset +
					u * texture->u_scale ) ;
				value.v = texture_fixed( texture->v_offset +
					v0 * texture->v_scale ) ;
				*attribute++ = value ;
				value.v = texture_fixed( texture->v_offset +
					v1 * texture->v_scale ) ;
				*attribute++ = value ;
			}
		}
	}
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ],
		attributes,
		MGS00_FLOW_STREAM_STRIDE,
		MGS00_FLOW_STRAND_COUNT * MGS00_FLOW_VERTICES_PER_STRAND ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ],
		attributes,
		MGS00_FLOW_STREAM_STRIDE,
		MGS00_FLOW_STRAND_COUNT * MGS00_FLOW_VERTICES_PER_STRAND ) ;
}

static void release_resources( MGS00_FLOW_WORK *work )
{
	if( work->part != NULL ){
		TEX_ReleaseTexturePage( work->part ) ;
		GS_FreeMeshPart( work->part ) ;
	}
}

static int initialize( MGS00_FLOW_WORK *work )
{
	static u_char const TextureName[] = "flowsmoke01_alp_rep" ;
	MGS00_FLOW_STRAND *strand ;
	int i ;

	work->reserved1640 = 0 ;
	work->reserved1642 = 0 ;
	work->texture = DG_GetTexture( STR_Strcode( TextureName ) ) ;
	work->part = GS_CreateMeshPart( MGS00_FLOW_MESH_FLAGS,
		MGS00_FLOW_STRAND_COUNT, MGS00_FLOW_VERTICES_PER_STRAND ) ;
	if( work->part != NULL ) TEX_AcquireTexturePage( work->part, 0 ) ;
	if( work->part == NULL ) return -1 ;
	TEX_BindMeshTexture( work->part, work->texture ) ;
	work->part->texture.alpha.data = MGS00_FLOW_ALPHA_STATE ;
	initialize_streams( work->part, work->texture, MGS00_FLOW_COLOR ) ;

	strand = work->strand ;
	for( i = 0 ; i < MGS00_FLOW_STRAND_COUNT ; i++, strand++ ){
		strand->timer = ( short )flow_random_time(
			MGS00_FLOW_INITIAL_WAIT ) ;
		strand->duration = 1 ;
		strand->reserved154 = 0 ;
		strand->state = 0 ;
	}
	return 0 ;
}

static void Die( void *actorContext,
	u_long flags )
{
	MGS00_FLOW_WORK *work = actorContext ;

	work->actor.vtable = &FlowSmokeVtable ;
	release_resources( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

u_long MGS00_NewFlowSmoke( void )
{
	MGS00_FLOW_WORK *work ;
	u_long handle ;

	work = ( MGS00_FLOW_WORK * )MEM_Alloc(
		sizeof( MGS00_FLOW_WORK ), 2, 16 ) ;
	if( work == NULL ) return 0 ;
	FlowSmokeConstruct( work ) ;
	handle = ACT_CreateNode( &work->actor, MGS00_FLOW_ACTOR_KIND,
		MGS00_FLOW_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( initialize( work ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}
