#include "pc_runtime.h"
#include "break_callback_splatter.h"
#include "overlay_helpers.h"
#include "stage_math.h"
#include "../../game/camera.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libmt/libmt.h"
#include <math.h>

#include <stdio.h>
#include <stdlib.h>
#include "libsnd.h"

#define MGS00_SPLATTER_ACTOR_KIND	4
#define MGS00_SPLATTER_ACTOR_PRIORITY	0x80
#define MGS00_SPLATTER_CONTROL_COUNT	7
#define MGS00_SPLATTER_CURVE_COUNT	9
#define MGS00_SPLATTER_RIBBON_VERTICES	18
#define MGS00_SPLATTER_DROP_VERTICES	14
#define MGS00_SPLATTER_MESH_VISIBLE	0x00003000U
#define MGS00_SPLATTER_RIBBON_FLAGS	0x000b0002U
#define MGS00_SPLATTER_DROP_FLAGS	0x000b0004U
#define MGS00_SPLATTER_AXIS_EPSILON	1.0e-12F
#define MGS00_SPLATTER_AXIS_ANGLE_RATE	0.5235988F
#define MGS00_SPLATTER_DAMPING		0.88F
#define MGS00_SPLATTER_CHAIN_RATE	0.7F
#define MGS00_SPLATTER_GRAVITY		3.0F
#define MGS00_SPLATTER_WIDTH		50.0F
#define MGS00_SPLATTER_ALPHA_START	128.0F
#define MGS00_SPLATTER_ALPHA_STEP	8.0F
#define MGS00_SPLATTER_LIFETIME		17
#define MGS00_SPLATTER_TEX_SCALE	4096.0F
#define MGS00_SPLATTER_DROP_SPREAD	100.0F
#define MGS00_ATTACH_BURST_COLOR		0x80001040U
#define MGS00_ATTACH_BURST_SIZE		68

typedef struct _MGS00_SPLATTER_ATTRIBUTE {
	short r ;
	short g ;
	short b ;
	short a ;
	short u ;
	short v ;
	short q ;
	short adc ;
} MGS00_SPLATTER_ATTRIBUTE ;

typedef struct _MGS00_SPLATTER_DROP_ATTRIBUTE {
	MGS00_SPLATTER_ATTRIBUTE colorUv0 ;
	short tangentX ;
	short tangentY ;
	short tangentZ ;
	short tangentW ;
	short u1 ;
	short v1 ;
	short q1 ;
	short adc1 ;
} MGS00_SPLATTER_DROP_ATTRIBUTE ;

typedef struct {
	FVECTOR vertices[ MGS00_SPLATTER_RIBBON_VERTICES ] ;
	union {
		MGS00_SPLATTER_ATTRIBUTE ribbon[ MGS00_SPLATTER_RIBBON_VERTICES ] ;
		MGS00_SPLATTER_DROP_ATTRIBUTE drops[ MGS00_SPLATTER_DROP_VERTICES ] ;
	} attributes ;
} MGS00_SPLATTER_SCRATCH ;

typedef struct _MGS00_SPLATTER_WORK {
	ACT_NODE actor ;
	GS_MESH_PART *ribbon ;
	GS_MESH_PART *drops ;
	u_int reserved48[ 2 ] ;
	FVECTOR control[ MGS00_SPLATTER_CONTROL_COUNT ] ;
	FVECTOR velocity[ MGS00_SPLATTER_CONTROL_COUNT ] ;
	int frame ;
	float alpha ;
	u_int reserved138[ 2 ] ;
} MGS00_SPLATTER_WORK ;

typedef char mgs00_splatter_attribute_size_check[
	sizeof( MGS00_SPLATTER_ATTRIBUTE ) == 0x10 ? 1 : -1 ] ;
typedef char mgs00_splatter_drop_attribute_size_check[
	sizeof( MGS00_SPLATTER_DROP_ATTRIBUTE ) == 0x20 ? 1 : -1 ] ;
typedef char mgs00_splatter_work_size_check[
	sizeof( MGS00_SPLATTER_WORK ) == 0x110 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_splatter_work_offset_check[
	offsetof( MGS00_SPLATTER_WORK, ribbon ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_SPLATTER_WORK, drops ) == 0x18 + 11 * sizeof( void * ) &&
	offsetof( MGS00_SPLATTER_WORK, control ) == 0x20 + 12 * sizeof( void * ) &&
	offsetof( MGS00_SPLATTER_WORK, velocity ) == 0x90 + 12 * sizeof( void * ) &&
	offsetof( MGS00_SPLATTER_WORK, frame ) == 0x100 + 12 * sizeof( void * ) &&
	offsetof( MGS00_SPLATTER_WORK, alpha ) == 0x104 + 12 * sizeof( void * ) ? 1 : -1 ] ;

static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;

static ACT_VTABLE const SplatterVtable = {
	.destroy = Die,
	.update = Act
} ;

static void SplatterConstruct( MGS00_SPLATTER_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &SplatterVtable ;
}

static MGS00_SPLATTER_SCRATCH splatterScratch ;

static int mesh_buffer_index( GS_MESH_PART *part )
{
	return ( int )part->bufferClock ;
}

static void set_mesh_buffer_index( GS_MESH_PART *part, int index )
{
	part->bufferClock = ( u_int )index ;
}

static u_int splatter_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float splatter_random_signed( void )
{
	union {
		u_int bits ;
		float value ;
	} random ;

	random.bits = ( splatter_random() & MGS00_RANDOM_MANTISSA ) | MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static float splatter_rsqrt( float value )
{
	return 1.0F / sqrtf( value ) ;
}

static void normalize_axis_angle( FVECTOR *axisAngle )
{
	float lengthSq ;
	float scale ;

	lengthSq = axisAngle->vx * axisAngle->vx +
		axisAngle->vy * axisAngle->vy +
		axisAngle->vz * axisAngle->vz ;
	if( lengthSq <= MGS00_SPLATTER_AXIS_EPSILON ) return ;
	scale = splatter_rsqrt( lengthSq ) ;
	axisAngle->vx *= scale ;
	axisAngle->vy *= scale ;
	axisAngle->vz *= scale ;
	axisAngle->vw *= scale ;
}

static short texture_fixed( float value )
{
	return ( short )( int )( value * MGS00_SPLATTER_TEX_SCALE ) ;
}

static u_short alpha_fixed( float value )
{
	return ( u_short )( u_int )( int )value ;
}

static void add_vector( FVECTOR *result, FVECTOR const *left,
	FVECTOR const *right )
{
	result->vx = left->vx + right->vx ;
	result->vy = left->vy + right->vy ;
	result->vz = left->vz + right->vz ;
	result->vw = left->vw + right->vw ;
}

static void subtract_vector( FVECTOR *result, FVECTOR const *left,
	FVECTOR const *right )
{
	result->vx = left->vx - right->vx ;
	result->vy = left->vy - right->vy ;
	result->vz = left->vz - right->vz ;
	result->vw = left->vw - right->vw ;
}

static void build_ribbon_streams( GS_MESH_PART *part, DG_TEX const *texture,
	u_int color, u_long64 size )
{
	FVECTOR *vertices ;
	MGS00_SPLATTER_ATTRIBUTE *attributes ;
	MGS00_SPLATTER_ATTRIBUTE *attribute ;
	short u0, u1, v ;
	short adc ;
	int i ;

	vertices = splatterScratch.vertices ;
	attributes = splatterScratch.attributes.ribbon ;
	TEX_BindMeshTexture( part, texture ) ;
	part->texture.alpha.data = size ;
	u0 = texture_fixed( texture->u_offset ) ;
	u1 = texture_fixed( texture->u_scale + texture->u_offset ) ;
	attribute = attributes ;
	for( i = 0 ; i < MGS00_SPLATTER_CURVE_COUNT ; i++ ){
		vertices[ i * 2 + 0 ].vx = 0.0F ;
		vertices[ i * 2 + 0 ].vy = 0.0F ;
		vertices[ i * 2 + 0 ].vz = 0.0F ;
		vertices[ i * 2 + 0 ].vw = 1.0F ;
		v = texture_fixed( texture->v_offset +
			( float )i * 0.125F * texture->v_scale ) ;
		adc = ( short )( i == 0 ? -28673 : 4095 ) ;

#define SET_RIBBON_ATTRIBUTE( _u ) \
		attribute->r = ( short )( color & 0xffU ) ; \
		attribute->g = ( short )( ( color >> 8 ) & 0xffU ) ; \
		attribute->b = ( short )( ( color >> 16 ) & 0xffU ) ; \
		attribute->a = 128 ; attribute->u = ( _u ) ; \
		attribute->v = v ; attribute->q = 4096 ; \
		attribute->adc = adc ; attribute++
		SET_RIBBON_ATTRIBUTE( u0 ) ;
		SET_RIBBON_ATTRIBUTE( u1 ) ;
#undef SET_RIBBON_ATTRIBUTE
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertices,
		16, MGS00_SPLATTER_RIBBON_VERTICES ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertices,
		16, MGS00_SPLATTER_RIBBON_VERTICES ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attributes,
		16, MGS00_SPLATTER_RIBBON_VERTICES ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attributes,
		16, MGS00_SPLATTER_RIBBON_VERTICES ) ;
	part->flags |= MGS00_SPLATTER_MESH_VISIBLE ;
}

static void build_drop_streams( GS_MESH_PART *part, DG_TEX const *texture,
	FVECTOR const *position, u_int color,
	u_long64 size )
{
	FVECTOR *vertices ;
	MGS00_SPLATTER_DROP_ATTRIBUTE *attributes ;
	MGS00_SPLATTER_DROP_ATTRIBUTE *attribute ;
	short u0, u1, v0, v1 ;
	int i ;

	vertices = splatterScratch.vertices ;
	attributes = splatterScratch.attributes.drops ;
	TEX_BindMeshTexture( part, texture ) ;
	part->texture.alpha.data = size ;
	u0 = texture_fixed( texture->u_offset ) ;
	v0 = texture_fixed( texture->v_offset ) ;
	u1 = texture_fixed( texture->u_scale + texture->u_offset ) ;
	v1 = texture_fixed( texture->v_scale + texture->v_offset ) ;
	attribute = attributes ;
	for( i = 0 ; i < MGS00_SPLATTER_DROP_VERTICES ; i++ ){
		vertices[ i ] = *position ;
		vertices[ i ].vx += splatter_random_signed() *
			MGS00_SPLATTER_DROP_SPREAD ;
		vertices[ i ].vy += splatter_random_signed() *
			MGS00_SPLATTER_DROP_SPREAD ;
		vertices[ i ].vz += splatter_random_signed() *
			MGS00_SPLATTER_DROP_SPREAD ;

		attribute->colorUv0.r = ( short )( color & 0xffU ) ;
		attribute->colorUv0.g = ( short )( ( color >> 8 ) & 0xffU ) ;
		attribute->colorUv0.b = ( short )( ( color >> 16 ) & 0xffU ) ;
		attribute->colorUv0.a = 128 ;
		attribute->colorUv0.u = u0 ;
		attribute->colorUv0.v = v0 ;
		attribute->colorUv0.q = 4096 ;
		attribute->colorUv0.adc = 4095 ;
		attribute->tangentX = 50 ;
		attribute->tangentY = 50 ;
		attribute->u1 = u1 ;
		attribute->v1 = v1 ;
		attribute->q1 = 4096 ;
		attribute->adc1 = 4095 ;
		attribute++ ;
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertices,
		16, MGS00_SPLATTER_DROP_VERTICES ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertices,
		16, MGS00_SPLATTER_DROP_VERTICES ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attributes,
		32, MGS00_SPLATTER_DROP_VERTICES ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attributes,
		32, MGS00_SPLATTER_DROP_VERTICES ) ;
	part->flags |= MGS00_SPLATTER_MESH_VISIBLE ;
}

static void release_meshes( MGS00_SPLATTER_WORK *work )
{
	if( work->ribbon != NULL ){
		TEX_ReleaseTexturePage( work->ribbon ) ;
		GS_FreeMeshPart( work->ribbon ) ;
	}
	if( work->drops != NULL ){
		TEX_ReleaseTexturePage( work->drops ) ;
		GS_FreeMeshPart( work->drops ) ;
	}
}

static void Act( void *actorContext )
{
	MGS00_SPLATTER_WORK *work = actorContext ;

	FVECTOR curve[ MGS00_SPLATTER_CURVE_COUNT ] ;
	FVECTOR *vertex ;
	MGS00_SPLATTER_ATTRIBUTE *attribute ;
	FVECTOR normal ;
	FVECTOR *velocity ;
	int buffer ;
	int i, repeat ;
	float rate ;
	u_short alpha ;

	velocity = work->velocity ;
	for( i = 0 ; i < MGS00_SPLATTER_CONTROL_COUNT ; i++ ){
		velocity[ i ].vy -= ( 1.0F - ( float )i / 6.0F ) *
			MGS00_SPLATTER_GRAVITY ;
		velocity[ i ].vx *= MGS00_SPLATTER_DAMPING ;
		velocity[ i ].vy *= MGS00_SPLATTER_DAMPING ;
		velocity[ i ].vz *= MGS00_SPLATTER_DAMPING ;
		work->control[ i ].vx += velocity[ i ].vx ;
		work->control[ i ].vy += velocity[ i ].vy ;
		work->control[ i ].vz += velocity[ i ].vz ;
		work->control[ i ].vw += velocity[ i ].vw ;
	}

	MGS00_LoadBezier6( work->control ) ;
	for( i = 0 ; i < MGS00_SPLATTER_CURVE_COUNT ; i++ ){
		MGS00_EvaluateBezier6( &curve[ i ], ( float )i * 0.125F ) ;
	}

	buffer = 1 - mesh_buffer_index( work->ribbon ) ;
	set_mesh_buffer_index( work->ribbon, buffer ) ;
	work->alpha -= MGS00_SPLATTER_ALPHA_STEP ;
	if( work->alpha < 0.0F ) work->alpha = 0.0F ;
	vertex = work->ribbon->vertexBuf[ buffer ] ;
	attribute = ( MGS00_SPLATTER_ATTRIBUTE * )
		work->ribbon->attributeBuf[ buffer ] ;
	CAM_ComputeFacingNormal( MGS00_SPLATTER_WIDTH, &normal,
		&curve[ 0 ], &curve[ MGS00_SPLATTER_CURVE_COUNT - 1 ] ) ;
	for( i = 0 ; i < MGS00_SPLATTER_CURVE_COUNT ; i++ ){
		rate = 1.0F - ( float )i * 0.125F ;
		alpha = alpha_fixed( work->alpha * rate ) ;
		add_vector( &vertex[ 0 ], &curve[ i ], &normal ) ;
		attribute[ 0 ].a = ( short )alpha ;
		subtract_vector( &vertex[ 1 ], &curve[ i ], &normal ) ;
		attribute[ 1 ].a = ( short )alpha ;
		vertex += 2 ;
		attribute += 2 ;
	}
	work->ribbon->flags &= ~MGS00_SPLATTER_MESH_VISIBLE ;

	buffer = mesh_buffer_index( work->drops ) ;
	vertex = work->drops->vertexBuf[ buffer ] ;
	attribute = ( MGS00_SPLATTER_ATTRIBUTE * )
		work->drops->attributeBuf[ buffer ] ;
	for( i = 0 ; i < MGS00_SPLATTER_CONTROL_COUNT ; i++ ){
		rate = ( float )i / 7.0F ;
		alpha = alpha_fixed( work->alpha * rate ) ;
		for( repeat = 1 ; repeat >= 0 ; repeat-- ){
			add_vector( vertex, vertex, &work->velocity[ i ] ) ;
			attribute->a = ( short )alpha ;
			vertex++ ;
		}
	}
	work->drops->flags &= ~MGS00_SPLATTER_MESH_VISIBLE ;

	if( work->frame >= MGS00_SPLATTER_LIFETIME ){
		ACT_DestroyNode( &work->actor ) ;
	}
	work->frame++ ;
}

static int initialize( MGS00_SPLATTER_WORK *work,
	FVECTOR const *position, FVECTOR const *baseVelocity,
	u_int color0, u_int color1, u_long64 size,
	u_int texture0, u_int texture1 )
{
	DG_TEX *texture ;
	FVECTOR axisAngle ;
	FVECTOR velocity ;
	FVECTOR rotated ;
	FMATRIX rotation ;
	int i ;

	work->ribbon = NULL ;
	work->ribbon = GS_CreateMeshPartSimple(
		MGS00_SPLATTER_RIBBON_FLAGS, MGS00_SPLATTER_RIBBON_VERTICES ) ;
	if( work->ribbon != NULL ){
		TEX_AcquireTexturePage( work->ribbon, 0 ) ;
	}
	if( work->ribbon == NULL ){
		DBG_Printf( "prim null.\n" ) ;
		return -1 ;
	}
	texture = DG_GetTexture( texture0 ) ;
	build_ribbon_streams( work->ribbon, texture, color0, size ) ;

	work->drops = NULL ;
	work->drops = GS_CreateMeshPartSimple(
		MGS00_SPLATTER_DROP_FLAGS, MGS00_SPLATTER_DROP_VERTICES ) ;
	if( work->drops != NULL ){
		TEX_AcquireTexturePage( work->drops, 0 ) ;
	}
	if( work->drops == NULL ){
		DBG_Printf( "prim null.\n" ) ;
		return -1 ;
	}
	texture = DG_GetTexture( texture1 ) ;
	build_drop_streams( work->drops, texture, position, color1, size ) ;

	work->alpha = MGS00_SPLATTER_ALPHA_START ;
	velocity = *baseVelocity ;
	for( i = 0 ; i < MGS00_SPLATTER_CONTROL_COUNT ; i++ ){
		work->control[ i ] = *position ;
		axisAngle.vx = splatter_random_signed() ;
		axisAngle.vy = splatter_random_signed() ;
		axisAngle.vz = splatter_random_signed() ;
		if( axisAngle.vx == 0.0F && axisAngle.vy == 0.0F &&
			axisAngle.vz == 0.0F ){
			axisAngle.vz = 1.0F ;
		}
		axisAngle.vw = splatter_random_signed() *
			MGS00_SPLATTER_AXIS_ANGLE_RATE ;
		normalize_axis_angle( &axisAngle ) ;
		MGS00_QuatSetValue( &axisAngle, &axisAngle ) ;
		MT_QuatNormalize( &axisAngle, &axisAngle ) ;
		MT_QuatToMatrix( &rotation, &axisAngle ) ;
		rotated = rotation.row[ 0 ] ;
		rotated.vx = rotation.m[ 0 ][ 0 ] * velocity.vx +
			rotation.m[ 1 ][ 0 ] * velocity.vy +
			rotation.m[ 2 ][ 0 ] * velocity.vz ;
		rotated.vy = rotation.m[ 0 ][ 1 ] * velocity.vx +
			rotation.m[ 1 ][ 1 ] * velocity.vy +
			rotation.m[ 2 ][ 1 ] * velocity.vz ;
		rotated.vz = rotation.m[ 0 ][ 2 ] * velocity.vx +
			rotation.m[ 1 ][ 2 ] * velocity.vy +
			rotation.m[ 2 ][ 2 ] * velocity.vz ;
		work->velocity[ i ] = rotated ;
		velocity.vx *= MGS00_SPLATTER_CHAIN_RATE ;
		velocity.vy *= MGS00_SPLATTER_CHAIN_RATE ;
		velocity.vz *= MGS00_SPLATTER_CHAIN_RATE ;
		velocity.vw *= MGS00_SPLATTER_CHAIN_RATE ;
	}
	work->frame = 0 ;
	return 1 ;
}

u_long MGS00_NewAttachBurstParticle( FVECTOR *position,
	FVECTOR *velocity )
{
	MGS00_SPLATTER_WORK *work ;
	u_long handle ;
	u_int texture0, texture1 ;
	float available ;
	float total ;

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;

	work = ( MGS00_SPLATTER_WORK * )MEM_Alloc(
		sizeof( MGS00_SPLATTER_WORK ), 2, 0x10 ) ;
	if( work != NULL ){
		SplatterConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, MGS00_SPLATTER_ACTOR_KIND,
		MGS00_SPLATTER_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	texture0 = STR_Strcode( ( u_char const * )"blood_17_alp" ) ;
	texture1 = STR_Strcode( ( u_char const * )"blood_21_alp" ) ;
	if( initialize( work, position, velocity,
		MGS00_ATTACH_BURST_COLOR, MGS00_ATTACH_BURST_COLOR,
		MGS00_ATTACH_BURST_SIZE, texture0, texture1 ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

u_long MGS00_NewJointSplatter( FVECTOR *position, FVECTOR *velocity,
	u_int color0, u_int color1 )
{
	MGS00_SPLATTER_WORK *work ;
	u_long handle ;
	u_int texture0, texture1 ;
	float available ;
	float total ;

	if( GS_Environment( "GS_TRACE_REACTION_CONSTRUCTORS" ) != NULL ){
		fprintf( stderr, "[reaction-ctor] frame=%u type=joint-splatter "
			"position=(%g,%g,%g) color=%08x/%08x\n", ACT_FrameCount,
			position->vx, position->vy, position->vz, color0, color1 ) ;
	}

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;

	work = ( MGS00_SPLATTER_WORK * )MEM_Alloc(
		sizeof( MGS00_SPLATTER_WORK ), 2, 0x10 ) ;
	if( work != NULL ){
		SplatterConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, MGS00_SPLATTER_ACTOR_KIND,
		MGS00_SPLATTER_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	texture0 = STR_Strcode( ( u_char const * )"blood_17_alp" ) ;
	texture1 = STR_Strcode( ( u_char const * )"blood_21_alp" ) ;
	if( initialize( work, position, velocity, color0, color1,
		MGS00_ATTACH_BURST_SIZE, texture0, texture1 ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

u_long MGS00_NewSplatter( FVECTOR *position, FVECTOR *velocity,
	u_int color0, u_int color1, int size )
{
	MGS00_SPLATTER_WORK *work ;
	u_long handle ;
	u_int texture0, texture1 ;
	float available ;
	float total ;

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;

	work = ( MGS00_SPLATTER_WORK * )MEM_Alloc(
		sizeof( MGS00_SPLATTER_WORK ), 2, 0x10 ) ;
	if( work != NULL ){
		SplatterConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, MGS00_SPLATTER_ACTOR_KIND,
		MGS00_SPLATTER_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	texture0 = STR_Strcode( ( u_char const * )"blood_17_alp" ) ;
	texture1 = STR_Strcode( ( u_char const * )"blood_21_alp" ) ;
	if( initialize( work, position, velocity, color0, color1,
		( u_long64 )( u_int )size, texture0, texture1 ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

u_long MGS00_NewBreakSplatter( FVECTOR *position,
	FVECTOR *velocity, u_int color0, u_int color1, int size,
	u_int texture0, u_int texture1 )
{
	MGS00_SPLATTER_WORK *work ;
	u_long handle ;
	float available ;
	float total ;

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;

	work = ( MGS00_SPLATTER_WORK * )MEM_Alloc(
		sizeof( MGS00_SPLATTER_WORK ), 2, 0x10 ) ;
	if( work != NULL ){
		SplatterConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, MGS00_SPLATTER_ACTOR_KIND,
		MGS00_SPLATTER_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( initialize( work, position, velocity, color0, color1,
		( u_long64 )( u_int )size, texture0, texture1 ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void Die( void *actorContext,
	u_long flags )
{
	MGS00_SPLATTER_WORK *work = actorContext ;

	work->actor.vtable = &SplatterVtable ;
	release_meshes( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( work ) ;
	}
}
