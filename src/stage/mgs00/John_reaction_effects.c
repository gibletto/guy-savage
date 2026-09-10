#include "John_reaction_effects.h"
#include "stage_math.h"
#include "John_damage_reactions.h"
#include "frame_feedback.h"
#include "frame_feedback_ash.h"
#include "frame_feedback_effects.h"
#include "overlay_collision.h"
#include "overlay_helpers.h"
#include "../../game/camera.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libmt/libmt.h"

#include <math.h>
#include <string.h>
#include "John.h"
#include "John_reaction_projection.h"
#include "libsnd.h"

#define MGS00_EFFECT_HEAP		2
#define MGS00_EFFECT_ALIGN		16
#define MGS00_EFFECT_KIND		4
#define MGS00_EFFECT_PRIORITY		128
/* A polygon carrying either node-reference tag belongs to a hazard object, not
   to the static world: John smashes it instead of being pushed out of it. */
#define MGS00_CONTACT_HAZARD_MASK	HZD_NODEREF_TAG_MASK
#define MGS00_CONTACT_DISPLACE		0x00000c00U

typedef struct _MGS00_JOHN_ACTION11_CLOUD_WORK {
	ACT_NODE	actor ;
	FVECTOR		origin ;
	void		*particle ;
	int		life ;
	int		count ;
	int		timer ;
} MGS00_JOHN_ACTION11_CLOUD_WORK ;

typedef struct _MGS00_JOHN_ACTION11_SPRAY_WORK {
	ACT_NODE	actor ;
	FVECTOR		direction ;
	FVECTOR		position ;
	FVECTOR		axis ;
	void		*unit ;
	void		*primitive ;
	u_char		reserved78[ 8 ] ;
} MGS00_JOHN_ACTION11_SPRAY_WORK ;

typedef struct _MGS00_JOHN_ACTION11_SPRAY_STATE {
	u_char		reserved00[ 0x50 ] ;
	FVECTOR		origin ;
	short		reserved60 ;
	short		frame ;
	int		hit ;
	float		width ;
	float		normalScale ;
} MGS00_JOHN_ACTION11_SPRAY_STATE ;

typedef struct _MGS00_JOHN_ACTION11_SPRAY_ATTRIBUTE {
	short r, g, b, a ;
	short u, v, q, adc ;
} MGS00_JOHN_ACTION11_SPRAY_ATTRIBUTE ;

typedef struct _MGS00_JOHN_ACTION11_PULSE_WORK {
	ACT_NODE	actor ;
	FMATRIX		matrix ;
	void		*primitive ;
	float		scale ;
	float		state ;
	int		count ;
	float		alpha ;
	float		alphaStep ;
	u_char		reserved98[ 8 ] ;
} MGS00_JOHN_ACTION11_PULSE_WORK ;

typedef struct _MGS00_JOHN_ACTION11_PULSE_ATTRIBUTE {
	short r, g, b, a ;
	short u, v, q, adc ;
} MGS00_JOHN_ACTION11_PULSE_ATTRIBUTE ;

typedef struct _MGS00_JOHN_ACTION11_DEBRIS_WORK {
	ACT_NODE	actor ;
	FMATRIX const	*matrix ;
	FVECTOR		position ;
	FVECTOR		direction ;
	int		frame ;
	u_char		reserved74[ 0x0c ] ;
	struct _MGS00_JOHN_ACTION11_DEBRIS_PARTICLE {
		GS_MESH_PART	*part ;
		u_char		reserved04[ 0x0c ] ;
		FVECTOR		position[ 8 ] ;
		float		angle[ 8 ] ;
		float		size[ 8 ] ;
	} particle[ 16 ] ;
} MGS00_JOHN_ACTION11_DEBRIS_WORK ;

typedef struct _MGS00_JOHN_ACTION11_DEBRIS_ATTRIBUTE {
	short	r, g, b, a ;
	short	u0, v0, q0, adc0 ;
	short	width, height, reserved14, reserved16 ;
	short	u1, v1, q1, adc1 ;
} MGS00_JOHN_ACTION11_DEBRIS_ATTRIBUTE ;

typedef char mgs00_action11_cloud_size_check[
	sizeof( MGS00_JOHN_ACTION11_CLOUD_WORK ) == 0x20 + 16 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_action11_spray_size_check[
	sizeof( MGS00_JOHN_ACTION11_SPRAY_WORK ) == 0x40 + 16 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_action11_spray_state_size_check[
	sizeof( MGS00_JOHN_ACTION11_SPRAY_STATE ) == 0x70 ? 1 : -1 ] ;
typedef char mgs00_action11_spray_attribute_size_check[
	sizeof( MGS00_JOHN_ACTION11_SPRAY_ATTRIBUTE ) == 0x10 ? 1 : -1 ] ;
typedef char mgs00_action11_pulse_size_check[
	sizeof( MGS00_JOHN_ACTION11_PULSE_WORK ) == 0x60 + 16 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_action11_pulse_attribute_size_check[
	sizeof( MGS00_JOHN_ACTION11_PULSE_ATTRIBUTE ) == 0x10 ? 1 : -1 ] ;
typedef char mgs00_action11_debris_size_check[
	sizeof( MGS00_JOHN_ACTION11_DEBRIS_WORK ) == 0xc60 + 72 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_action11_debris_particle_size_check[
	sizeof( struct _MGS00_JOHN_ACTION11_DEBRIS_PARTICLE ) == 0xc0 + 4 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_action11_debris_attribute_size_check[
	sizeof( MGS00_JOHN_ACTION11_DEBRIS_ATTRIBUTE ) == 0x20 ? 1 : -1 ] ;

static u_int john_effect_random( void ) ;
static float john_effect_random_unit( void ) ;
static void john_effect_transform_point( FVECTOR *destination,
	FMATRIX const *matrix, FVECTOR const *source ) ;
static void john_action11_spray_update( void *object ) ;
static void john_action11_spray_destruct( void *object, u_long flags ) ;
static void john_action11_pulse_update( void *object ) ;
static void john_action11_pulse_destruct( void *object, u_long flags ) ;
static void JohnAction11DebrisConstruct( void *object ) ;

static ACT_VTABLE const JohnAction11SprayMethodTable = {
	.destroy = john_action11_spray_destruct,
	.update = john_action11_spray_update
} ;

static ACT_VTABLE const JohnAction11PulseMethodTable = {
	.destroy = john_action11_pulse_destruct,
	.update = john_action11_pulse_update
} ;

static void john_action11_spray_construct( void *object )
{
	MGS00_JOHN_ACTION11_SPRAY_WORK *work = object ;
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &JohnAction11SprayMethodTable ;
}

static void john_action11_pulse_construct( void *object )
{
	MGS00_JOHN_ACTION11_PULSE_WORK *work = object ;
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &JohnAction11PulseMethodTable ;
}

static FVECTOR ProjectionVertices[ MGS00_PROJECTION_VERTEX_LIMIT ] ;

void MGS00_JohnReleaseReactionProjectionData( FVECTOR *data )

{

	if( data != NULL && data != ProjectionVertices )
		MEM_Free( data ) ;
}

static AN_CHUNKC_ENTRY const *
john_effect_projection_find_points(
	AN_CHUNKC_HEADER const *file, int jointId )

{
	AN_CHUNKC_ENTRY const *entries = file->groups ;
	int i ;

	for( i = 0 ; i < file->count ; i++ ){
		if( entries[ i ].jointId == jointId ) return &entries[ i ] ;
	}
	return NULL ;
}

static void john_effect_projection_emit( FVECTOR *destination,
	AN_CHUNKC_ENTRY const *entry,
	FMATRIX const *matrix, int count )

{
	SVECTOR const *points ;
	FVECTOR first, second, point ;
	int i, firstIndex, secondIndex ;

	if( entry->pointCount <= 0 ) return ;
	points = entry->points ;
	for( i = 0 ; i < count ; i++, destination++ ){
		union { u_int bits ; float value ; } blend ;

		blend.bits = ( john_effect_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
		firstIndex = ( int )( ( john_effect_random() >> 3 ) %
			( u_int )entry->pointCount ) ;
		secondIndex = ( int )( ( john_effect_random() >> 5 ) %
			( u_int )entry->pointCount ) ;
		first.vx = ( float )points[ firstIndex ].vx * 0.0625F ;
		first.vy = ( float )points[ firstIndex ].vy * 0.0625F ;
		first.vz = ( float )points[ firstIndex ].vz * 0.0625F ;
		first.vw = 1.0F ;
		second.vx = ( float )points[ secondIndex ].vx * 0.0625F ;
		second.vy = ( float )points[ secondIndex ].vy * 0.0625F ;
		second.vz = ( float )points[ secondIndex ].vz * 0.0625F ;
		second.vw = 1.0F ;
		AN_VecLerp( blend.value - 1.0F, &point, &first, &second ) ;
		john_effect_transform_point( destination, matrix, &point ) ;
	}
}

FVECTOR *MGS00_CreateJohnReactionProjectionData( AN_MODEL *model,
	u_int modelId, int counts[ MGS00_PROJECTION_JOINT_LIMIT ], int allocate )

{
	AN_MDC_DEF const *projection ;
	AN_CHUNKC_HEADER const *pointFile ;
	AN_CHUNKC_ENTRY const *entries[ MGS00_PROJECTION_JOINT_LIMIT ] ;
	int jointCounts[ MGS00_PROJECTION_JOINT_LIMIT ] ;
	FVECTOR *output ;
	int i, total ;

	if( model == NULL || counts == NULL || model->worldMats == NULL ) return NULL ;
	projection = AN_GetMdcDefinition( FS_RESID_KEY( FS_RESID_MODEL_A, modelId ) );
	if( projection == NULL || projection->skeleton == NULL ||
	    projection->matrixCount <= 0 ||
	    projection->matrixCount > MGS00_PROJECTION_JOINT_LIMIT ||
	    projection->matrixCount != model->matrixCount ) return NULL ;
	pointFile = DG_GetVertexGroups( modelId ) ;
	if( pointFile == NULL || pointFile->count != projection->matrixCount ) return NULL ;

	total = 0 ;
	for( i = 0 ; i < projection->matrixCount ; i++ ){
		AN_SKELETON const *source = &projection->skeleton[ i ] ;
		AN_CHUNKC_ENTRY const *points ;
		float amount, count ;

		jointCounts[ i ] = 0 ;
		points = john_effect_projection_find_points( pointFile, i ) ;
		entries[ i ] = points ;
		if( points == NULL ) continue ;
		if( points->pointCount <= 0 || points->points == NULL ) return NULL ;
		amount = ( source->boundMin.vx - source->boundMax.vx ) *
			( source->boundMin.vy - source->boundMax.vy ) *
			( source->boundMin.vz - source->boundMax.vz ) ;
		count = amount * 0x1.65e9f8p-22F + 1.0F ;
		if( !( count >= 0.0F && count <
		    ( float )( MGS00_PROJECTION_VERTEX_LIMIT - total + 1 ) ) ) return NULL ;
		jointCounts[ i ] = ( int )count ;
		total += jointCounts[ i ] ;
	}
	memcpy( counts, jointCounts, projection->matrixCount * sizeof( *counts ) ) ;
	output = ProjectionVertices ;

	for( i = 0 ; i < projection->matrixCount ; i++ ){
		AN_SKELETON const *source ;
		AN_CHUNKC_ENTRY const *points ;
		FMATRIX matrix ;

		source = &projection->skeleton[ i ] ;
		points = entries[ i ] ;
		if( points != NULL && counts[ i ] > 0 ){
			matrix = model->worldMats[ i ] ;
			matrix.m[ 3 ][ 0 ] -= source->boundOffset.vx * matrix.m[ 0 ][ 0 ] ;
			matrix.m[ 3 ][ 1 ] -= source->boundOffset.vx * matrix.m[ 0 ][ 1 ] ;
			matrix.m[ 3 ][ 2 ] -= source->boundOffset.vx * matrix.m[ 0 ][ 2 ] ;
			matrix.m[ 3 ][ 3 ] -= source->boundOffset.vx * matrix.m[ 0 ][ 3 ] ;
			matrix.m[ 3 ][ 0 ] -= source->boundOffset.vy * matrix.m[ 1 ][ 0 ] ;
			matrix.m[ 3 ][ 1 ] -= source->boundOffset.vy * matrix.m[ 1 ][ 1 ] ;
			matrix.m[ 3 ][ 2 ] -= source->boundOffset.vy * matrix.m[ 1 ][ 2 ] ;
			matrix.m[ 3 ][ 3 ] -= source->boundOffset.vy * matrix.m[ 1 ][ 3 ] ;
			matrix.m[ 3 ][ 0 ] -= source->boundOffset.vz * matrix.m[ 2 ][ 0 ] ;
			matrix.m[ 3 ][ 1 ] -= source->boundOffset.vz * matrix.m[ 2 ][ 1 ] ;
			matrix.m[ 3 ][ 2 ] -= source->boundOffset.vz * matrix.m[ 2 ][ 2 ] ;
			matrix.m[ 3 ][ 3 ] -= source->boundOffset.vz * matrix.m[ 2 ][ 3 ] ;
			john_effect_projection_emit( output, points,
				&matrix, counts[ i ] ) ;
			output += counts[ i ] ;
		}
	}
	if( !allocate ) return ProjectionVertices ;
	output = MEM_Alloc( total * sizeof( *output ), 2, 16 ) ;
	if( output != NULL ) memcpy( output, ProjectionVertices, total * sizeof( *output ) ) ;
	return output ;
}

static u_int john_effect_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float john_effect_random_unit( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( john_effect_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float john_effect_random_signed( void )
{
	union { u_int bits ; float value ; } random ;

	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	random.bits = ( random_seed & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static void john_effect_transform_point( FVECTOR *destination,
	FMATRIX const *matrix, FVECTOR const *source )
{
	destination->vx = matrix->m[ 0 ][ 0 ] * source->vx +
		matrix->m[ 1 ][ 0 ] * source->vy +
		matrix->m[ 2 ][ 0 ] * source->vz +
		matrix->m[ 3 ][ 0 ] * source->vw ;
	destination->vy = matrix->m[ 0 ][ 1 ] * source->vx +
		matrix->m[ 1 ][ 1 ] * source->vy +
		matrix->m[ 2 ][ 1 ] * source->vz +
		matrix->m[ 3 ][ 1 ] * source->vw ;
	destination->vz = matrix->m[ 0 ][ 2 ] * source->vx +
		matrix->m[ 1 ][ 2 ] * source->vy +
		matrix->m[ 2 ][ 2 ] * source->vz +
		matrix->m[ 3 ][ 2 ] * source->vw ;
	destination->vw = matrix->m[ 0 ][ 3 ] * source->vx +
		matrix->m[ 1 ][ 3 ] * source->vy +
		matrix->m[ 2 ][ 3 ] * source->vz +
		matrix->m[ 3 ][ 3 ] * source->vw ;
}

static void john_effect_transform_direction( FVECTOR *destination,
	FMATRIX const *matrix, FVECTOR const *source )
{
	destination->vx = matrix->m[ 0 ][ 0 ] * source->vx +
		matrix->m[ 1 ][ 0 ] * source->vy +
		matrix->m[ 2 ][ 0 ] * source->vz ;
	destination->vy = matrix->m[ 0 ][ 1 ] * source->vx +
		matrix->m[ 1 ][ 1 ] * source->vy +
		matrix->m[ 2 ][ 1 ] * source->vz ;
	destination->vz = matrix->m[ 0 ][ 2 ] * source->vx +
		matrix->m[ 1 ][ 2 ] * source->vy +
		matrix->m[ 2 ][ 2 ] * source->vz ;
	destination->vw = source->vw ;
}

static float john_effect_sine_polynomial( float value )
{
	float square ;

	square = value * value ;
	return value + value * square * -0.166666567F +
		value * square * square * 0.0083330255F +
		value * square * square * square * -0.000198074136F +
		value * square * square * square * square * 2.60188699e-6F ;
}

static float john_effect_sine( float angle )
{
	if( fabsf( angle ) > 1.57079637F ){
		angle = angle < 0.0F ? 3.14159274F + angle :
			3.14159274F - angle ;
	}
	return john_effect_sine_polynomial( angle ) ;
}

static float john_effect_cosine( float angle )
{
	union {
		float value ;
		u_int word ;
	} bits ;

	bits.value = angle ;
	angle = ( bits.word & 0x80000000U ) != 0 ?
		1.57079637F + angle : 1.57079637F - angle ;
	return john_effect_sine( angle ) ;
}

static int john_effect_memory_available( void )
{
	float freeBytes ;
	float totalBytes ;

	freeBytes = ( float )( u_int )GV_GetFreeMemorySize( MGS00_EFFECT_HEAP ) ;
	totalBytes = ( float )MEM_GetTotalMemorySize( MGS00_EFFECT_HEAP ) ;
	return MEM_GetDebugTag() < freeBytes / totalBytes ;
}

static u_long john_effect_create( ACT_VTABLE const *vtable, u_int size,
	int kind, int priority, void ( *construct )( void * ),
	void **work )
{
	ACT_NODE *node ;
	u_long handle ;

	node = ( ACT_NODE * )MEM_Alloc( size, MGS00_EFFECT_HEAP,
		MGS00_EFFECT_ALIGN ) ;
	if( node == NULL ) return 0 ;
	if( construct != NULL ) construct( node ) ;
	else{
		ACT_InitNodeBase( node ) ;
		node->vtable = vtable ;
	}
	handle = ACT_CreateNode( node, ( u_char )kind, ( u_char )priority, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( node ) ;
		return 0 ;
	}
	*work = node ;
	return handle ;
}

static void john_action11_spray_build( GS_MESH_PART *part,
	DG_TEX const *texture, int textureState, u_int color )

{
	FVECTOR *vertex ;
	MGS00_JOHN_ACTION11_SPRAY_ATTRIBUTE *attribute ;
	short u0, v0, u1, v1, swap ;
	u_int mode ;
	int i ;

	static FVECTOR nativeVertex[ 4 ] ;
	static MGS00_JOHN_ACTION11_SPRAY_ATTRIBUTE nativeAttribute[ 4 ] ;
	vertex = nativeVertex ;
	attribute = nativeAttribute ;
	TEX_BindMeshTexture( part, texture ) ;
	part->texture.alpha.data = ( u_long64 )( u_int )textureState ;

	mode = ( random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ) >> 16 & 3U ;
	u0 = ( short )( int )( texture->u_offset * 4096.0F ) ;
	v0 = ( short )( int )( texture->v_offset * 4096.0F ) ;
	u1 = ( short )( int )( ( texture->u_offset + texture->u_scale ) *
		4096.0F ) ;
	v1 = ( short )( int )( ( texture->v_offset + texture->v_scale ) *
		4096.0F ) ;
	if( mode == 1 || mode == 3 ){
		swap = u0 ; u0 = u1 ; u1 = swap ;
	}
	if( mode == 1 || mode == 2 ){
		swap = v0 ; v0 = v1 ; v1 = swap ;
	}
	memset( vertex, 0, sizeof( FVECTOR ) * 4 ) ;
	for( i = 0 ; i < 4 ; i++ ){
		attribute[ i ].r = ( short )( color & 0xffU ) ;
		attribute[ i ].g = ( short )( color >> 8 & 0xffU ) ;
		attribute[ i ].b = ( short )( color >> 16 & 0xffU ) ;
		attribute[ i ].a = ( short )( color >> 24 & 0xffU ) ;
		attribute[ i ].q = 4096 ;
		attribute[ i ].adc = i < 2 ? ( short )0x8fff : 4095 ;
	}
	attribute[ 0 ].u = u0 ; attribute[ 0 ].v = v0 ;
	attribute[ 1 ].u = u0 ; attribute[ 1 ].v = v1 ;
	attribute[ 2 ].u = u1 ; attribute[ 2 ].v = v0 ;
	attribute[ 3 ].u = u1 ; attribute[ 3 ].v = v1 ;
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertex, 16, 4 ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertex, 16, 4 ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attribute, 16, 4 ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 16, 4 ) ;
}

static void john_action11_spray_update( void *object )
{
	MGS00_JOHN_ACTION11_SPRAY_WORK *work = object ;

	MGS00_JOHN_ACTION11_SPRAY_STATE *state ;
	GS_MESH_PART *part ;
	FMATRIX inverseCamera ;
	float *camera ;
	FVECTOR line[ 3 ] ;
	FVECTOR hitPoint, projected, cameraDirection, normal, side ;
	FVECTOR *vertex ;
	COL_POLY *polygon ;
	float distanceSquared, magnitudeSquared, scale ;
	u_int textureId ;
	int buffer ;

	state = ( MGS00_JOHN_ACTION11_SPRAY_STATE * )work->unit ;
	part = ( GS_MESH_PART * )work->primitive ;
	line[ 0 ] = work->position ;
	work->position.vx += work->direction.vx ;
	work->position.vy += work->direction.vy ;
	work->position.vz += work->direction.vz ;
	work->position.vw += work->direction.vw ;
	if( state->hit == 0 ){
		line[ 2 ].vx = work->position.vx - state->origin.vx ;
		line[ 2 ].vy = work->position.vy - state->origin.vy ;
		line[ 2 ].vz = work->position.vz - state->origin.vz ;
		distanceSquared = line[ 2 ].vx * line[ 2 ].vx +
			line[ 2 ].vy * line[ 2 ].vy + line[ 2 ].vz * line[ 2 ].vz ;
		if( distanceSquared > 4000000.0F ) state->hit = 1 ;
	}
	if( state->hit != 0 ) work->direction.vy -= 3.0F ;
	work->direction.vx *= 0.99F ;
	work->direction.vy *= 0.99F ;
	work->direction.vz *= 0.99F ;
	work->direction.vw *= 0.99F ;

	line[ 1 ] = work->position ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	polygon = COL_LineCheck( line, &hitPoint, 0 ) ;
	if( polygon != NULL ){
		textureId = STR_Strcode( ( u_char const * )"blood_03_alp" ) ;
		MGS00_NewBloodDecal( 140.0F, &hitPoint, &work->direction, polygon,
			1, 5, ( int )( ( ( random_seed =
			random_seed * MGS00_RANDOM_MULTIPLIER + 1 ) >> 8 ) & 3U ) + 1,
			1, textureId ) ;
		part->flags |= DG_PRIM2_INVISIBLE ;
		ACT_DestroyNode( &work->actor ) ;
		return ;
	}

	camera = CAM_GetMatrixPtr() ;
	line[ 2 ].vx = work->position.vx - camera[ 12 ] ;
	line[ 2 ].vy = work->position.vy - camera[ 13 ] ;
	line[ 2 ].vz = work->position.vz - camera[ 14 ] ;
	distanceSquared = line[ 2 ].vx * line[ 2 ].vx +
		line[ 2 ].vy * line[ 2 ].vy + line[ 2 ].vz * line[ 2 ].vz ;
	if( distanceSquared < 1000000.0F ){
		( void )CAM_ProjectPoint( &projected.vx,
			&work->position.vx ) ;
		projected.vx *= 0.256F ;
		projected.vy *= 0.256F ;
		projected.vz = 0.0F ;
		projected.vw *= 0.256F ;
		MT_InversMatrix( &inverseCamera,
			( FMATRIX const * )( void * )camera ) ;
		john_effect_transform_direction( &cameraDirection, &inverseCamera,
			&work->direction ) ;
		MGS00_BloodDropCreate( 100.0F, &projected, &cameraDirection, 8 ) ;
		part->flags |= DG_PRIM2_INVISIBLE ;
		ACT_DestroyNode( &work->actor ) ;
		return ;
	}
	state->frame++ ;
	if( state->frame >= 601 ){
		part->flags |= DG_PRIM2_INVISIBLE ;
		ACT_DestroyNode( &work->actor ) ;
		return ;
	}

	buffer = 1 - ( int )part->bufferClock ;
	part->bufferClock = ( u_int )buffer ;
	CAM_ComputeFacingNormal( state->normalScale, &normal,
		&line[ 0 ], &work->position ) ;
	state->normalScale *= 0.98F ;
	magnitudeSquared = work->direction.vx * work->direction.vx +
		work->direction.vy * work->direction.vy +
		work->direction.vz * work->direction.vz ;
	side = line[ 0 ] ;
	if( magnitudeSquared > 1.0e-12F ){
		scale = 1.0F / sqrtf( magnitudeSquared ) ;
		side.vx = work->direction.vx * scale ;
		side.vy = work->direction.vy * scale ;
		side.vz = work->direction.vz * scale ;
		side.vw = work->direction.vw * scale ;
	}
	scale = state->width + 80.0F ;
	side.vx *= scale ; side.vy *= scale ; side.vz *= scale ;
	side.vw *= scale ;
	if( state->hit != 0 ) state->width *= 0.95F ;
	side.vx *= 0.3F ; side.vy *= 0.3F ; side.vz *= 0.3F ;
	side.vw *= 0.3F ;
	vertex = part->vertexBuf[ buffer ] ;
	vertex[ 0 ].vx = work->position.vx + side.vx ;
	vertex[ 0 ].vy = work->position.vy + side.vy ;
	vertex[ 0 ].vz = work->position.vz + side.vz ;
	vertex[ 0 ].vw = work->position.vw + side.vw ;
	vertex[ 1 ].vx = work->position.vx + normal.vx ;
	vertex[ 1 ].vy = work->position.vy + normal.vy ;
	vertex[ 1 ].vz = work->position.vz + normal.vz ;
	vertex[ 1 ].vw = work->position.vw + normal.vw ;
	vertex[ 2 ].vx = work->position.vx - normal.vx ;
	vertex[ 2 ].vy = work->position.vy - normal.vy ;
	vertex[ 2 ].vz = work->position.vz - normal.vz ;
	vertex[ 2 ].vw = work->position.vw - normal.vw ;
	if( state->hit != 0 ){
		side.vx *= -0.7F ; side.vy *= -0.7F ;
		side.vz *= -0.7F ; side.vw *= -0.7F ;
		vertex[ 3 ].vx = work->position.vx + side.vx ;
		vertex[ 3 ].vy = work->position.vy + side.vy ;
		vertex[ 3 ].vz = work->position.vz + side.vz ;
		vertex[ 3 ].vw = work->position.vw + side.vw ;
	}else{
		vertex[ 3 ] = state->origin ;
	}
}

static void john_action11_spray_release(
	MGS00_JOHN_ACTION11_SPRAY_WORK *work )
{
	if( work->unit != NULL ) MEM_Free( work->unit ) ;
	if( work->primitive != NULL ){
		TEX_ReleaseTexturePage( ( GS_MESH_PART * )work->primitive ) ;
		GS_FreeMeshPart( ( GS_MESH_PART * )work->primitive ) ;
	}
}

static void john_action11_spray_destruct( void *object,
	u_long flags )
{
	MGS00_JOHN_ACTION11_SPRAY_WORK *work = object ;

	work->actor.vtable = &JohnAction11SprayMethodTable ;
	john_action11_spray_release( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

static int john_action11_spray_init( float scale,
	MGS00_JOHN_ACTION11_SPRAY_WORK *work, FVECTOR const *position,
	FMATRIX const *matrix, int life, u_int color, u_int textureId )

{
	MGS00_JOHN_ACTION11_SPRAY_STATE *state ;
	GS_MESH_PART *part ;
	DG_TEX *texture ;

	work->position = *position ;
	work->axis = matrix->row[ 2 ] ;
	work->direction = matrix->row[ 0 ] ;
	work->direction.vx *= scale ;
	work->direction.vy *= scale ;
	work->direction.vz *= scale ;
	work->direction.vw *= scale ;
	work->direction.vw = 1.0F ;
	work->position.vw = 1.0F ;
	work->axis.vw = 1.0F ;
	work->primitive = NULL ;
	state = ( MGS00_JOHN_ACTION11_SPRAY_STATE * )MEM_Alloc(
		sizeof( *state ), MGS00_EFFECT_HEAP, MGS00_EFFECT_ALIGN ) ;
	work->unit = state ;
	if( state == NULL ){
		DBG_Printf( "spray unit null.\n" ) ;
		return -1 ;
	}
	state->frame = 0 ;
	state->hit = 0 ;
	state->width = 2000.0F ;
	state->normalScale = 40.0F ;
	part = GS_CreateMeshPart( 0x000f0002U, 1, 4 ) ;
	if( part != NULL ) TEX_AcquireTexturePage( part, 0 ) ;
	work->primitive = part ;
	if( part == NULL ){
		DBG_Printf( "spray prim null.\n" ) ;
		return -1 ;
	}
	texture = DG_GetTexture( textureId ) ;
	john_action11_spray_build( part, texture, life, color ) ;
	return 1 ;
}

static void john_action11_pulse_build( GS_MESH_PART *part,
	DG_TEX const *texture, u_int color, FMATRIX const *matrix )

{
	FVECTOR up = { 0.0F, 0.0F, 1.0F, 1.0F } ;
	FVECTOR *vertex ;
	MGS00_JOHN_ACTION11_PULSE_ATTRIBUTE *attribute ;
	FVECTOR direction, half, side ;
	float lengthSquared, inverseLength, radius ;
	short u0, v0, u1, v1 ;
	int group, corner ;

	part->local = *matrix ;
	vertex = part->vertexBuf[ part->bufferClock ] ;
	attribute = ( MGS00_JOHN_ACTION11_PULSE_ATTRIBUTE * )
		part->attributeBuf[ part->bufferClock ] ;
	u0 = ( short )( int )( texture->u_offset * 4096.0F ) ;
	v0 = ( short )( int )( texture->v_offset * 4096.0F ) ;
	u1 = ( short )( int )( ( texture->u_offset + texture->u_scale ) *
		4096.0F ) ;
	v1 = ( short )( int )( ( texture->v_offset + texture->v_scale ) *
		4096.0F ) ;

	for( group = 0 ; group < 16 ; group++ ){
		vertex[ 0 ].vx = 0.0F ; vertex[ 0 ].vy = 0.0F ;
		vertex[ 0 ].vz = 0.0F ; vertex[ 0 ].vw = 0.0F ;
		radius = group < 4 ?
			( float )group * 0.020000001F + 0.7F :
			( float )group * 0.013333334F + 0.1F ;
		random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
		direction.vx = ( random_seed >> 16 & 1U ) != 0 ?
			-radius : radius ;
		direction.vy = radius * 0.2F ;
		direction.vz = 0.0F ;
		direction.vw = 1.0F ;
		MGS00_RandomRotateVector( group < 8 ? 0.5235988F : 0.87266463F,
			&direction, &direction ) ;
		direction.vw = 1.0F ;
		half.vx = direction.vx * 0.5F ;
		half.vy = direction.vy * 0.5F ;
		half.vz = direction.vz * 0.5F ;
		half.vw = direction.vw * 0.5F ;
		side.vx = direction.vy * up.vz - direction.vz * up.vy ;
		side.vy = direction.vz * up.vx - direction.vx * up.vz ;
		side.vz = direction.vx * up.vy - direction.vy * up.vx ;
		side.vw = direction.vw ;
		lengthSquared = side.vx * side.vx + side.vy * side.vy +
			side.vz * side.vz ;
		if( lengthSquared > 1.0e-12F ){
			inverseLength = 1.0F / sqrtf( lengthSquared ) ;
			side.vx *= inverseLength ; side.vy *= inverseLength ;
			side.vz *= inverseLength ; side.vw *= inverseLength ;
		}
		side.vx *= 0.2F ; side.vy *= 0.2F ;
		side.vz *= 0.2F ; side.vw *= 0.2F ;
		vertex[ 1 ].vx = half.vx + side.vx ;
		vertex[ 1 ].vy = half.vy + side.vy ;
		vertex[ 1 ].vz = half.vz + side.vz ;
		vertex[ 1 ].vw = 1.0F ;
		vertex[ 2 ].vx = half.vx - side.vx ;
		vertex[ 2 ].vy = half.vy - side.vy ;
		vertex[ 2 ].vz = half.vz - side.vz ;
		vertex[ 2 ].vw = 1.0F ;
		vertex[ 3 ] = direction ;

		for( corner = 0 ; corner < 4 ; corner++ ){
			attribute[ corner ].r = ( short )( color & 0xffU ) ;
			attribute[ corner ].g = ( short )( color >> 8 & 0xffU ) ;
			attribute[ corner ].b = ( short )( color >> 16 & 0xffU ) ;
			attribute[ corner ].a = ( short )( color >> 24 & 0xffU ) ;
			attribute[ corner ].u = corner < 2 ? u1 : u0 ;
			attribute[ corner ].v = ( corner & 1 ) != 0 ? v1 : v0 ;
			attribute[ corner ].q = 4096 ;
			attribute[ corner ].adc = corner < 2 ?
				( short )( u_short )0x8fff : 0x0fff ;
		}
		vertex += 4 ;
		attribute += 4 ;
	}
	AN_CopyPrevToCurr( part ) ;
}

static void john_action11_pulse_update( void *object )
{
	MGS00_JOHN_ACTION11_PULSE_WORK *work = object ;

	GS_MESH_PART *part ;
	MGS00_JOHN_ACTION11_PULSE_ATTRIBUTE *attribute ;
	int buffer, row, column, i ;

	part = ( GS_MESH_PART * )work->primitive ;
	buffer = 1 - ( int )part->bufferClock ;
	part->bufferClock = ( u_int )buffer ;
	work->state += work->scale ;
	part->local = work->matrix ;
	for( row = 0 ; row < 3 ; row++ ){
		for( column = 0 ; column < 3 ; column++ )
			part->local.m[ row ][ column ] *= work->state ;
	}
	work->alpha -= work->alphaStep ;
	if( work->alpha < 0.0F ) work->alpha = 0.0F ;
	attribute = ( MGS00_JOHN_ACTION11_PULSE_ATTRIBUTE * )
		part->attributeBuf[ buffer ] ;
	for( i = 0 ; i < 64 ; i++ )
		attribute[ i ].a = ( short )( int )work->alpha ;
	work->count-- ;
	if( work->count == 0 ) ACT_DestroyNode( &work->actor ) ;
}

static void john_action11_pulse_release(
	MGS00_JOHN_ACTION11_PULSE_WORK *work )
{
	if( work->primitive != NULL ){
		TEX_ReleaseTexturePage( ( GS_MESH_PART * )work->primitive ) ;
		GS_FreeMeshPart( ( GS_MESH_PART * )work->primitive ) ;
	}
}

static void john_action11_pulse_destruct( void *object,
	u_long flags )
{
	MGS00_JOHN_ACTION11_PULSE_WORK *work = object ;

	work->actor.vtable = &JohnAction11PulseMethodTable ;
	john_action11_pulse_release( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

static int john_action11_pulse_init( float scale,
	MGS00_JOHN_ACTION11_PULSE_WORK *work, FMATRIX const *matrix,
	int count, u_int color )

{
	GS_MESH_PART *part ;
	DG_TEX *texture ;

	if( count <= 0 ) return -1 ;
	work->matrix = *matrix ;
	work->primitive = NULL ;
	work->scale = scale ;
	work->state = 0.0F ;
	work->count = count ;
	work->alpha = ( float )( color >> 24 & 0xffU ) ;
	work->alphaStep = work->alpha / ( float )count ;
	part = GS_CreateMeshPartSimple( 0x000b0002U, 64 ) ;
	if( part != NULL ) TEX_AcquireTexturePage( part, 0 ) ;
	work->primitive = part ;
	if( part == NULL ){
		DBG_Printf( "null prim\n" ) ;
		return -1 ;
	}
	texture = DG_GetTexture( STR_Strcode(
		( u_char const * )"blood_20_alp" ) ) ;
	TEX_BindMeshTexture( part, texture ) ;
	part->texture.alpha.data = 0x44U ;
	john_action11_pulse_build( part, texture, color, matrix ) ;
	return 0 ;
}

int MGS00_CharacterProbeDirection( float radius,
	MGS00_CHARACTER *character, FVECTOR const *direction, int airborne )

{
	MGS00_COLLISION_QUERY query ;
	FVECTOR fallback ;
	MGS00_COLLISION_HIT *hit ;
	COL_POLY *polygon ;
	FVECTOR push ;
	int count ;
	int index ;
	int moved ;
	int blocked ;
	float dot ;

	query.radius = radius ;
	query.position = character->position ;
	count = MGS00_CollisionTestRadius( &query,
		character->collisionExtent | MGS00_CONTACT_DISPLACE ) ;
	if( count == 0 ) return 0 ;
	memset( &fallback, 0, sizeof( fallback ) ) ;
	( void )MGS00_CollisionFinalizeCurrent( &fallback, NULL ) ;
	memset( &push, 0, sizeof( push ) ) ;
	moved = 0 ;
	blocked = 0 ;
	for( index = 0 ; index < count ; index++ ){
		hit = MGS00_CollisionGetCachedHit( index ) ;
		if( hit == NULL || hit->polygon == NULL ) continue ;
		polygon = hit->polygon ;
		dot = direction->vx * hit->normal.vx +
			direction->vy * hit->normal.vy +
			direction->vz * hit->normal.vz ;
		if( dot >= 0.0F ) continue ;
		if( polygon->mask & MGS00_CONTACT_HAZARD_MASK ){
			blocked = 1 ;
			HZD_PlaneBreak( polygon, NULL, 0 ) ;
			continue ;
		}
		/* Unreachable while MGS00_CONTACT_HAZARD_MASK covers both node-reference
		   tags, exactly as in the PS2 build; narrowing that mask revives it. */
		if( HZD_PolyIsDynamicHazard( polygon ) && airborne != 0 ){
			blocked = 1 ;
			HZD_PlaneBreak( polygon, NULL, 0 ) ;
			continue ;
		}
		push.vx += hit->push.vx ;
		push.vy += hit->push.vy ;
		push.vz += hit->push.vz ;
		moved = 1 ;
	}
	if( moved != 0 ){
		character->position.vx += push.vx ;
		character->position.vy += push.vy ;
		character->position.vz += push.vz ;
		character->previousPosition = character->position ;
		if( character->model != NULL ){
			character->modelMatrix.m[ 3 ][ 0 ] = character->position.vx ;
			character->modelMatrix.m[ 3 ][ 1 ] = character->position.vy ;
			character->modelMatrix.m[ 3 ][ 2 ] = character->position.vz ;
			character->model->local = character->modelMatrix ;
			MGS00_MotionSync( character->motion, character->model ) ;
		}
	}
	return blocked != 0 ? 2 : moved != 0 ;
}

static u_long john_effect_new_fatal_ash( MGS00_JOHN *john )

{
	u_int textureId ;

	textureId = STR_Strcode( ( u_char const * )"ash02_alpx2" ) ;
	return MGS00_NewModelAsh( john->character.model,
		john->linkTarget.modelResourceId, textureId, 0x00202020U ) ;
}

static void john_effect_hide_collision( MGS00_JOHN *john )
{
	MGS00_JohnDisableDamageCollision( john ) ;
	john->character.collisionBody.frame_flags |= COL_FRAME_DISABLED ;
	john->character.collisionSensor.frame_flags |= COL_FRAME_DISABLED ;
}

int MGS00_JohnTryFatalEffect( float probability, MGS00_JOHN *john )

{
	MGS00_DAMAGE_STATE *damage ;

	if( ( john->character.model->createFlags & DG_EVMOBJ_INVISIBLE ) != 0 ) return 0 ;
	if( probability < john_effect_random_unit() ) return 0 ;
	if( john_effect_new_fatal_ash( john ) == 0 ) return 0 ;
	damage = &john->damage.base.state ;
	if( damage->current > 0 ){
		FX_ObjTagDispatch( john->rangeState.runtime.effectTag, 2,
			&john->character.fxTag,
			&john->character.collisionDamage,
			&john->rangeState.runtime.contactState.hitDirection, NULL ) ;
	}
	MGS00_JohnApplyDamage( &john->damage, -1, john->rangeState.runtime.sourceGroupId ) ;
	MGS00_JohnUpdateDamageFade( john ) ;
	john_effect_hide_collision( john ) ;
	john->character.collisionDamage.frame_flags =
		( john->character.collisionDamage.frame_flags & ~COL_FRAME_DISABLED ) | MGS00_COL_FRAME_TARGET_RETIRED ;
	john->damage.base.state.hitSuppressionTime = 1000000U ;
	john->damage.base.state.flags |= MGS00_DAMAGE_HIT_SUPPRESSED ;
	john->damage.base.state.flags =
		( john->damage.base.state.flags & ~0x38U ) | 0x10U ;
	return 1 ;
}

u_long MGS00_NewJohnAction11Cloud( float scale, FVECTOR const *position,
	int count, int life )

{
	MGS00_JOHN_ACTION11_CLOUD_WORK *work ;
	u_long handle ;
	void *allocated ;

	MGS00_EnsureReactionEffectSystem() ;
	if( !john_effect_memory_available() ) return 0 ;
	handle = john_effect_create(
		&MGS00_JohnReactionDistanceMethodTable, sizeof( *work ),
		MGS00_EFFECT_KIND, MGS00_EFFECT_PRIORITY,
		MGS00_JohnReactionDistanceConstruct,
		&allocated ) ;
	if( handle == 0 ) return 0 ;
	work = ( MGS00_JOHN_ACTION11_CLOUD_WORK * )allocated ;
	if( MGS00_InitJohnReactionDistanceEffect( scale, work, position,
		count, life ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

u_long MGS00_NewJohnAction11Spray( float scale, FVECTOR const *position,
	FMATRIX const *matrix, int life, u_int color, u_int textureId )

{
	MGS00_JOHN_ACTION11_SPRAY_WORK *work ;
	u_long handle ;
	void *allocated ;

	if( !john_effect_memory_available() ) return 0 ;
	handle = john_effect_create(
		&JohnAction11SprayMethodTable, sizeof( *work ),
		MGS00_EFFECT_KIND, MGS00_EFFECT_PRIORITY,
		john_action11_spray_construct,
		&allocated ) ;
	if( handle == 0 ) return 0 ;
	work = ( MGS00_JOHN_ACTION11_SPRAY_WORK * )allocated ;
	if( john_action11_spray_init( scale, work, position, matrix, life,
		color, textureId ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

u_long MGS00_NewJohnAction11Pulse( float scale, FMATRIX const *matrix,
	int count, u_int color )

{
	MGS00_JOHN_ACTION11_PULSE_WORK *work ;
	u_long handle ;
	void *allocated ;

	if( !john_effect_memory_available() ) return 0 ;
	handle = john_effect_create(
		&JohnAction11PulseMethodTable, sizeof( *work ),
		MGS00_EFFECT_KIND, MGS00_EFFECT_PRIORITY,
		john_action11_pulse_construct,
		&allocated ) ;
	if( handle == 0 ) return 0 ;
	work = ( MGS00_JOHN_ACTION11_PULSE_WORK * )allocated ;
	if( john_action11_pulse_init( scale, work, matrix, count, color ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void john_action11_debris_matrix( FMATRIX *matrix,
	FVECTOR const *position, short const angles[ 3 ] )
{
	float const scale = 3.14159274F / 2048.0F ;

	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ;
	matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ;
	matrix->m[ 3 ][ 3 ] = 1.0F ;
	MT_RotMatrixZ( matrix, matrix, ( float )angles[ 2 ] * scale ) ;
	MT_RotMatrixX( matrix, matrix, ( float )angles[ 0 ] * scale ) ;
	MT_RotMatrixY( matrix, matrix, ( float )angles[ 1 ] * scale ) ;
	matrix->m[ 3 ][ 0 ] = position->vx ;
	matrix->m[ 3 ][ 1 ] = position->vy ;
	matrix->m[ 3 ][ 2 ] = position->vz ;
}

static FMATRIX john_action11_debris_basis ;

static void john_action11_debris_rotate( FVECTOR const *translation,
	short const angles[ 3 ] )
{
	float const scale = 3.14159274F / 2048.0F ;

	memset( &john_action11_debris_basis, 0, sizeof( john_action11_debris_basis ) ) ;
	john_action11_debris_basis.m[ 0 ][ 0 ] = 1.0F ;
	john_action11_debris_basis.m[ 1 ][ 1 ] = 1.0F ;
	john_action11_debris_basis.m[ 2 ][ 2 ] = 1.0F ;
	john_action11_debris_basis.m[ 3 ][ 3 ] = 1.0F ;
	MT_RotMatrixZ( &john_action11_debris_basis, &john_action11_debris_basis,
		( float )angles[ 2 ] * scale ) ;
	MT_RotMatrixX( &john_action11_debris_basis, &john_action11_debris_basis,
		( float )angles[ 0 ] * scale ) ;
	MT_RotMatrixY( &john_action11_debris_basis, &john_action11_debris_basis,
		( float )angles[ 1 ] * scale ) ;
	john_action11_debris_basis.m[ 3 ][ 0 ] = translation->vx ;
	john_action11_debris_basis.m[ 3 ][ 1 ] = translation->vy ;
	john_action11_debris_basis.m[ 3 ][ 2 ] = translation->vz ;
}

static short john_action11_debris_angle( float x, float z )
{
	float ratio, square, cube, fourth, fifth, eleventh, result ;
	union {
		float value ;
		u_int word ;
	} xBits, zBits ;
	int flags, bam ;

	xBits.value = x ;
	zBits.value = z ;
	flags = 0 ;
	if( ( xBits.word & 0x80000000U ) != 0 ){
		xBits.value = fabsf( xBits.value ) ;
		flags |= 1 ;
	}
	if( ( zBits.word & 0x80000000U ) != 0 ){
		zBits.value = fabsf( zBits.value ) ;
		flags |= 2 ;
	}
	if( zBits.word < xBits.word ){
		ratio = ( zBits.value - xBits.value ) /
			( xBits.value + zBits.value ) ;
		flags |= 4 ;
	}else{
		ratio = ( xBits.value - zBits.value ) /
			( xBits.value + zBits.value ) ;
	}
	square = ratio * ratio ;
	cube = ratio * square ;
	fourth = cube * ratio ;
	fifth = square * cube ;
	eleventh = square * fifth * fourth ;
	result = MT_Atan2Bias + ratio * MT_Atan2Coeffs[ 0 ] +
		cube * MT_Atan2Coeffs[ 1 ] + fifth * MT_Atan2Coeffs[ 2 ] +
		fifth * square * MT_Atan2Coeffs[ 3 ] +
		fifth * fourth * MT_Atan2Coeffs[ 4 ] +
		eleventh * MT_Atan2Coeffs[ 5 ] +
		eleventh * square * MT_Atan2Coeffs[ 6 ] +
		eleventh * fourth * MT_Atan2Coeffs[ 7 ] ;
	if( flags & 4 ) result = MT_HalfPi - result ;
	if( flags & 2 ) result = MT_Pi - result ;
	if( flags & 1 ) result = -result ;
	bam = ( int )( result * 2048.0F / MT_Pi + 0.5F ) & 0x0fff ;
	return ( short )( bam & 0x0800 ? bam - 0x1000 : bam ) ;
}

static void john_action11_debris_euler( short angles[ 3 ],
	FVECTOR const *position, FVECTOR const *direction )
{
	FVECTOR delta, rotated, zeroTranslation ;
	short rotation[ 3 ] ;

	delta.vx = direction->vx - position->vx ;
	delta.vy = direction->vy - position->vy ;
	delta.vz = direction->vz - position->vz ;
	delta.vw = direction->vw - position->vw ;
	angles[ 1 ] = john_action11_debris_angle( delta.vx, delta.vz ) ;
	rotation[ 0 ] = 0 ; rotation[ 1 ] = -angles[ 1 ] ; rotation[ 2 ] = 0 ;
	zeroTranslation.vx = 0.0F ; zeroTranslation.vy = 0.0F ;
	zeroTranslation.vz = 0.0F ; zeroTranslation.vw = 1.0F ;
	john_action11_debris_rotate( &zeroTranslation, rotation ) ;
	john_effect_transform_point( &rotated, &john_action11_debris_basis, &delta ) ;
	angles[ 0 ] = -john_action11_debris_angle( rotated.vy, rotated.vz ) ;
	angles[ 2 ] = 0 ;
}

static void john_action11_debris_build(
	struct _MGS00_JOHN_ACTION11_DEBRIS_PARTICLE *particle,
	GS_MESH_PART *part, DG_TEX const *texture, u_int color )

{
	FVECTOR *vertex ;
	MGS00_JOHN_ACTION11_DEBRIS_ATTRIBUTE *attribute ;
	short u0, v0, u1, v1, swap ;
	u_int mode ;
	int i ;

	static FVECTOR nativeVertex[ 8 ] ;
	static MGS00_JOHN_ACTION11_DEBRIS_ATTRIBUTE nativeAttribute[ 8 ] ;
	vertex = nativeVertex ;
	attribute = nativeAttribute ;
	u0 = ( short )( int )( texture->u_offset * 4096.0F ) ;
	v0 = ( short )( int )( texture->v_offset * 4096.0F ) ;
	u1 = ( short )( int )( ( texture->u_offset + texture->u_scale ) *
		4096.0F ) ;
	v1 = ( short )( int )( ( texture->v_offset + texture->v_scale ) *
		4096.0F ) ;

	for( i = 0 ; i < 8 ; i++ ){
		mode = ( random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ) >> 8 & 3U ;
		vertex[ i ].vx = 0.0F ;
		vertex[ i ].vy = 0.0F ;
		vertex[ i ].vz = 0.0F ;
		vertex[ i ].vw = 0.0F ;
		attribute[ i ].u0 = u0 ;
		attribute[ i ].v0 = v0 ;
		attribute[ i ].u1 = u1 ;
		attribute[ i ].v1 = v1 ;
		if( mode == 1 || mode == 2 ){
			swap = attribute[ i ].u0 ;
			attribute[ i ].u0 = attribute[ i ].u1 ;
			attribute[ i ].u1 = swap ;
		}
		if( mode == 2 || mode == 3 ){
			swap = attribute[ i ].v0 ;
			attribute[ i ].v0 = attribute[ i ].v1 ;
			attribute[ i ].v1 = swap ;
		}
		attribute[ i ].q0 = 4096 ;
		attribute[ i ].adc0 = 4095 ;
		attribute[ i ].q1 = 4096 ;
		attribute[ i ].adc1 = 4095 ;
		particle->angle[ i ] = john_effect_random_signed() *
			3.14159274F ;
		particle->size[ i ] = john_effect_random_unit() * 60.0F + 5.0F ;
		particle->position[ i ] = vertex[ i ] ;
		attribute[ i ].width = ( short )( int )( particle->size[ i ] *
			john_effect_cosine( particle->angle[ i ] ) ) ;
		attribute[ i ].height = ( short )( int )( particle->size[ i ] *
			john_effect_sine( particle->angle[ i ] ) ) ;
		attribute[ i ].r = ( short )( color & 0xffU ) ;
		attribute[ i ].g = ( short )( color >> 8 & 0xffU ) ;
		attribute[ i ].b = ( short )( color >> 16 & 0xffU ) ;
		attribute[ i ].a = 0 ;
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertex, 16, 8 ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertex, 16, 8 ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attribute, 32, 8 ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 32, 8 ) ;
}

static int john_action11_debris_init( MGS00_JOHN_ACTION11_DEBRIS_WORK *work,
	FMATRIX const *matrix, FVECTOR const *position,
	FVECTOR const *direction )
{
	DG_TEX *texture ;
	FMATRIX inverse ;
	GS_MESH_PART *part ;
	u_int color ;
	int i ;

	work->frame = 0 ;
	if( matrix == NULL ){
		work->matrix = NULL ;
		work->position = *position ;
		work->direction = *direction ;
	}else{
		work->matrix = matrix ;
		MT_InversMatrix( &inverse, matrix ) ;
		john_effect_transform_point( &work->position, &inverse, position ) ;
		john_effect_transform_direction( &work->direction, &inverse,
			direction ) ;
	}
	texture = DG_GetTexture( STR_Strcode(
		( u_char const * )"blood_03_alp" ) ) ;
	for( i = 0 ; i < 16 ; i++ ) work->particle[ i ].part = NULL ;
	for( i = 0 ; i < 16 ; i++ ){
		part = GS_CreateMeshPartSimple( 0x000a0005U, 8 ) ;
		if( part != NULL ) TEX_AcquireTexturePage( part, 0 ) ;
		if( part == NULL ){
			DBG_Printf( "null prim\\n" ) ;
			return -1 ;
		}
		work->particle[ i ].part = part ;
		TEX_BindMeshTexture( part, texture ) ;
		if( ( i & 1 ) != 0 ){
			part->texture.alpha.data = 66 ;
			color = MGS00_GetEffectColor() ;
		}else{
			part->texture.alpha.data = 72 ;
			color = 4216 ;
		}
		john_action11_debris_build( &work->particle[ i ], part, texture,
			color ) ;
	}
	return 0 ;
}

static ACT_VTABLE const JohnAction11DebrisVtable ;

static void john_action11_debris_release(
	MGS00_JOHN_ACTION11_DEBRIS_WORK *work )
{
	int i ;

	for( i = 0 ; i < 16 ; i++ ){
		if( work->particle[ i ].part != NULL ){
			TEX_ReleaseTexturePage( work->particle[ i ].part ) ;
			GS_FreeMeshPart( work->particle[ i ].part ) ;
		}
	}
}

static void john_action11_debris_update( void *object )
{
	MGS00_JOHN_ACTION11_DEBRIS_WORK *work = object ;

	FMATRIX basis ;
	FVECTOR worldPosition, worldDirection, local, transformed, velocity ;
	short angles[ 3 ] ;
	int i, j, buffer ;

	if( work->frame < 8 ){
		if( work->matrix == NULL ){
			worldPosition = work->position ;
			worldDirection = work->direction ;
		}else{
			john_effect_transform_point( &worldPosition, work->matrix,
				&work->position ) ;
			john_effect_transform_direction( &worldDirection, work->matrix,
				&work->direction ) ;
		}
		john_action11_debris_euler( angles, &worldPosition, &worldDirection ) ;
		john_action11_debris_matrix( &basis, &worldPosition, angles ) ;
		for( i = 0 ; i < 16 ; i++ ){
			struct _MGS00_JOHN_ACTION11_DEBRIS_PARTICLE *particle ;
			MGS00_JOHN_ACTION11_DEBRIS_ATTRIBUTE *attribute ;
			GS_MESH_PART *part ;
			float distance ;
			u_int random ;

			particle = &work->particle[ i ] ;
			part = particle->part ;
			distance = john_effect_random_unit() * 200.0F *
				( float )( 8 - work->frame ) * 0.125F + 100.0F ;
			random = random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
			if( ( random >> 16 ) % 5U == 0 ) distance *= 1.5F ;
			local.vx = 0.0F ; local.vy = 0.0F ;
			local.vz = distance ; local.vw = 0.0F ;
			john_effect_transform_direction( &velocity, &basis, &local ) ;
			transformed = velocity ;
			transformed.vx += basis.m[ 3 ][ 0 ] ;
			transformed.vy += basis.m[ 3 ][ 1 ] ;
			transformed.vz += basis.m[ 3 ][ 2 ] ;
			transformed.vw = basis.m[ 3 ][ 3 ] ;
			buffer = ( int )part->bufferClock ;
			( part->vertexBuf[ buffer ] )[ work->frame ] =
				transformed ;
			particle->position[ work->frame ] = velocity ;
			attribute = ( MGS00_JOHN_ACTION11_DEBRIS_ATTRIBUTE * )
				part->attributeBuf[ buffer ] ;
			attribute[ work->frame ].a = 250 ;
		}
	}
	for( i = 0 ; i < 16 ; i++ ){
		struct _MGS00_JOHN_ACTION11_DEBRIS_PARTICLE *particle ;
		MGS00_JOHN_ACTION11_DEBRIS_ATTRIBUTE *sourceAttribute, *destinationAttribute ;
		FVECTOR *sourceVertex, *destinationVertex ;
		GS_MESH_PART *part ;

		particle = &work->particle[ i ] ;
		part = particle->part ;
		buffer = 1 - ( int )part->bufferClock ;
		part->bufferClock = ( u_int )buffer ;
		sourceVertex = part->vertexBuf[ 1 - buffer ] ;
		destinationVertex = part->vertexBuf[ buffer ] ;
		sourceAttribute = ( MGS00_JOHN_ACTION11_DEBRIS_ATTRIBUTE * )
			part->attributeBuf[ 1 - buffer ] ;
		destinationAttribute = ( MGS00_JOHN_ACTION11_DEBRIS_ATTRIBUTE * )
			part->attributeBuf[ buffer ] ;
		for( j = 0 ; j < 8 ; j++ ){
			float delta ;

			particle->position[ j ].vx *= 0.95F ;
			particle->position[ j ].vy *= 0.95F ;
			particle->position[ j ].vz *= 0.95F ;
			particle->position[ j ].vw *= 0.95F ;
			destinationVertex[ j ].vx = sourceVertex[ j ].vx +
				particle->position[ j ].vx ;
			destinationVertex[ j ].vy = sourceVertex[ j ].vy +
				particle->position[ j ].vy ;
			destinationVertex[ j ].vz = sourceVertex[ j ].vz +
				particle->position[ j ].vz ;
			particle->position[ j ].vy -= 32.0F ;
			destinationAttribute[ j ].a = sourceAttribute[ j ].a > 31 ?
				sourceAttribute[ j ].a - 31 : 0 ;
			if( ( j & 1 ) == 0 ){
				delta = john_effect_random_unit() * 0.000872664619F ;
				particle->angle[ j ] += delta ;
				if( particle->angle[ j ] >= 3.14159274F )
					particle->angle[ j ] -= 6.28318548F ;
			}else{
				delta = john_effect_random_unit() * 0.000872664619F ;
				particle->angle[ j ] -= delta ;
				if( particle->angle[ j ] <= -3.14159274F )
					particle->angle[ j ] += 6.28318548F ;
			}
			destinationAttribute[ j ].width = ( short )( int )(
				particle->size[ j ] * john_effect_cosine( particle->angle[ j ] ) ) ;
			destinationAttribute[ j ].height = ( short )( int )(
				particle->size[ j ] * john_effect_sine( particle->angle[ j ] ) ) ;
		}
	}
	if( work->frame >= 16 ){
		for( i = 0 ; i < 16 ; i++ )
			work->particle[ i ].part->flags |= DG_PRIM2_INVISIBLE ;
		ACT_DestroyNode( &work->actor ) ;
	}
	work->frame++ ;
}

static void john_action11_debris_destroy( void *object, u_long flags )
{
	MGS00_JOHN_ACTION11_DEBRIS_WORK *work = object ;

	work->actor.vtable = &JohnAction11DebrisVtable ;
	john_action11_debris_release( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

static ACT_VTABLE const JohnAction11DebrisVtable = {
	.destroy = john_action11_debris_destroy,
	.update = john_action11_debris_update
} ;

static void JohnAction11DebrisConstruct( void *object )
{
	MGS00_JOHN_ACTION11_DEBRIS_WORK *work = object ;
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &JohnAction11DebrisVtable ;
}

u_long MGS00_NewJohnAction11Debris( FMATRIX const *matrix,
	FVECTOR const *position, FVECTOR const *direction )

{
	MGS00_JOHN_ACTION11_DEBRIS_WORK *work ;
	FVECTOR mistPosition ;
	u_long handle ;
	void *allocated ;

	if( !john_effect_memory_available() ) return 0 ;
	handle = john_effect_create(
		&JohnAction11DebrisVtable, sizeof( *work ),
		MGS00_EFFECT_KIND, MGS00_EFFECT_PRIORITY,
		JohnAction11DebrisConstruct,
		&allocated ) ;
	if( handle == 0 ) return 0 ;
	work = ( MGS00_JOHN_ACTION11_DEBRIS_WORK * )allocated ;
	if( john_action11_debris_init( work, matrix, position, direction ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	mistPosition.vx = position->vx + direction->vx * 20.0F ;
	mistPosition.vy = position->vy + direction->vy * 20.0F ;
	mistPosition.vz = position->vz + direction->vz * 20.0F ;
	mistPosition.vw = direction->vw * 20.0F ;
	MGS00_NewImpactMist( &mistPosition, ( FVECTOR * )direction ) ;
	return handle ;
}

int MGS00_JohnSetHeadEffectState( MGS00_JOHN *john )

{
	FVECTOR direction, minimum, maximum ;
	u_long handle ;

	if( john->tail.effectHandle[ 0 ] != 0 ) return 0 ;
	direction = ( FVECTOR ){ 0.0F, 360.0F, 0.0F, 1.0F } ;
	minimum = ( FVECTOR ){ -1000.0F, -300.0F, -1000.0F, 1.0F } ;
	maximum = ( FVECTOR ){ 1000.0F, 600.0F, 1000.0F, 1.0F } ;
	handle = MGS00_NewJohnHeadEffect( john->character.model,
		john->linkTarget.modelResourceId, 37,
		STR_Strcode( ( u_char const * )"MESH_inside" ),
		&direction, &minimum, &maximum, 64.0F, 640.0F, 4, 166 ) ;
	john->tail.effectHandle[ 0 ] = handle ;
	return handle != 0 ? 1 : -1 ;
}
