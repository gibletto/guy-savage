#include "pc_runtime.h"
#include "player_blade_impact.h"
#include "overlay_helpers.h"
#include "overlay_collision.h"
#include "frame_feedback.h"
#include "stage_math.h"

#include "../../system/libgv/libgv.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libhzx/libhzx.h"
#include "../../system/libmt/libmt.h"

#include <math.h>
#include <string.h>

#include <stdio.h>
#include <stdlib.h>

static int impact_trace_enabled( void )
{
	char const	*fromText ;
	char const	*toText ;
	u_int		from, to ;

	fromText = GS_Environment( "GS_TRACE_BREAKABLE_FROM" ) ;
	toText = GS_Environment( "GS_TRACE_BREAKABLE_TO" ) ;
	if( ( fromText == NULL ) || ( toText == NULL ) ) return 0 ;
	from = ( u_int )strtoul( fromText, NULL, 0 ) ;
	to = ( u_int )strtoul( toText, NULL, 0 ) ;
	return ( ACT_FrameCount >= from ) && ( ACT_FrameCount <= to ) ;
}

#define MGS00_BLADE_IMPACT_ACTOR_KIND 4
#define MGS00_BLADE_IMPACT_PRIORITY 0x80
#define MGS00_BLADE_IMPACT_COLLISION_COUNT 8
#define MGS00_BLADE_IMPACT_SMOKE_POINT_COUNT 17
#define MGS00_BLADE_IMPACT_SMOKE_STRIP_COUNT 3
#define MGS00_BLADE_IMPACT_SMOKE_STRIP_VERTICES 34
#define MGS00_BLADE_IMPACT_SMOKE_VERTEX_COUNT \
	( MGS00_BLADE_IMPACT_SMOKE_STRIP_COUNT * \
	  MGS00_BLADE_IMPACT_SMOKE_STRIP_VERTICES )
#define MGS00_BLADE_IMPACT_COLLISION_RADIUS 300.0F
#define MGS00_BLADE_IMPACT_ANGLE_STEP 0.7853982F
#define MGS00_BLADE_IMPACT_PHASE_STEP 0.2617994F
#define MGS00_BLADE_IMPACT_PI 3.1415927F
#define MGS00_BLADE_IMPACT_TWO_PI 6.28F
#define MGS00_BLADE_IMPACT_MESH_FLAGS 0x000b0002U
#define MGS00_BLADE_IMPACT_MESH_COUNT 0x66
#define MGS00_BLADE_IMPACT_PACKET_WORD 0x0000000000000048ULL
#define MGS00_BLADE_IMPACT_SMOKE_LIFE 300.0F
#define MGS00_BLADE_IMPACT_SMOKE_FADE 1000.0F

typedef struct _MGS00_BLADE_IMPACT_WORK {
	ACT_NODE actor ;
	FMATRIX transform ;
	COL_OBJ collision[ MGS00_BLADE_IMPACT_COLLISION_COUNT ] ;
	float radius ;
	float maximumRadius ;
	float radiusStep ;
	float phase ;
	int started ;
	int releaseDelay ;
} MGS00_BLADE_IMPACT_WORK ;

typedef struct _MGS00_BLADE_IMPACT_SMOKE_ATTRIBUTE {
	short r, g, b, a ;
	short u, v, q, adc ;
} MGS00_BLADE_IMPACT_SMOKE_ATTRIBUTE ;

typedef struct _MGS00_BLADE_IMPACT_SMOKE_WORK {
	ACT_NODE actor ;
	int life ;
	float alphaStep ;
	FVECTOR point[ MGS00_BLADE_IMPACT_SMOKE_POINT_COUNT ] ;
	FVECTOR velocity[ MGS00_BLADE_IMPACT_SMOKE_POINT_COUNT ] ;
	float radius ;
	float spread ;
	float alpha ;
	u_int reserved27c ;
	GS_MESH_PART *part ;
	u_char reserved284[ 0x0c ] ;
} MGS00_BLADE_IMPACT_SMOKE_WORK ;

typedef char mgs00_blade_impact_work_size_check[
	sizeof( MGS00_BLADE_IMPACT_WORK ) == 0xef0 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_blade_impact_smoke_work_size_check[
	sizeof( MGS00_BLADE_IMPACT_SMOKE_WORK ) == 0x260 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_blade_impact_smoke_attribute_size_check[
	sizeof( MGS00_BLADE_IMPACT_SMOKE_ATTRIBUTE ) == 0x10 ? 1 : -1 ] ;

static void ImpactAct( MGS00_BLADE_IMPACT_WORK *work ) ;
static void ImpactDie( MGS00_BLADE_IMPACT_WORK *work, u_long flags ) ;
static void SmokeAct( MGS00_BLADE_IMPACT_SMOKE_WORK *work ) ;
static void SmokeDie( MGS00_BLADE_IMPACT_SMOKE_WORK *work, u_long flags ) ;
static void ImpactDeletingDestructor( void *work,
	u_long flags ) ;
static void SmokeDeletingDestructor( void *work,
	u_long flags ) ;
static void ImpactConstruct( MGS00_BLADE_IMPACT_WORK *work ) ;

static void ImpactUpdate( void *work )
{
	ImpactAct( work ) ;
}

static void SmokeUpdate( void *work )
{
	SmokeAct( work ) ;
}

static ACT_VTABLE const ImpactVtable = {
	.destroy = ImpactDeletingDestructor,
	.update = ImpactUpdate
} ;

static ACT_VTABLE const SmokeVtable = {
	.destroy = SmokeDeletingDestructor,
	.update = SmokeUpdate
} ;

static void ImpactDeletingDestructor( void *work,
	u_long flags )
{
	ImpactDie( work, flags ) ;
}

static void SmokeDeletingDestructor( void *work,
	u_long flags )
{
	SmokeDie( work, flags ) ;
}

static void SmokeConstruct(
	MGS00_BLADE_IMPACT_SMOKE_WORK *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &SmokeVtable ;
}

static void ImpactConstruct( MGS00_BLADE_IMPACT_WORK *work )
{
	int i ;

	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &ImpactVtable ;
	for( i = 0 ; i < MGS00_BLADE_IMPACT_COLLISION_COUNT ; i++ )
		COL_ConstructObject( &work->collision[ i ] ) ;
}

static float impact_sine( float angle )
{
	union { float value ; u_int bits ; } input ;
	float x, x2, x3, x5, x7, x9 ;

	input.value = angle ;
	x = angle ;
	if( ( input.bits & 0x7fffffffU ) > 0x3fc90fdbU ){
		if( ( input.bits & 0x80000000U ) != 0 ){
			input.bits &= 0x7fffffffU ;
			x = input.value - MGS00_BLADE_IMPACT_PI ;
		}else x = MGS00_BLADE_IMPACT_PI - angle ;
	}
	x2 = x * x ; x3 = x * x2 ; x5 = x3 * x2 ;
	x7 = x5 * x2 ; x9 = x7 * x2 ;
	return x + x3 * -0.16666657F + x5 * 0.0083330255F +
		x7 * -0.00019807414F + x9 * 2.601887E-06F ;
}

static float impact_cosine( float angle )
{
	if( angle < 0.0F ) return impact_sine( 1.5707964F + angle ) ;
	return impact_sine( 1.5707964F - angle ) ;
}

static void impact_release_node( ACT_NODE *node, u_long flags )
{
	ACT_ReleaseNode( node, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( node->flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( node ) ;
}

static void ImpactDie( MGS00_BLADE_IMPACT_WORK *work, u_long flags )

{
	int i ;

	work->actor.vtable = &ImpactVtable ;
	for( i = MGS00_BLADE_IMPACT_COLLISION_COUNT - 1 ; i >= 0 ; i-- )
		COL_DestroyObject( &work->collision[ i ], 2 ) ;
	impact_release_node( &work->actor, flags ) ;
}

static int impact_surface_breakable(
	HZD_PTREE_ENTRY const *surface )
{
	return HZD_PolyIsDynamicHazard( surface ) ;
}

static void impact_trace_surface( FVECTOR const *start, FVECTOR *end )
{
	FVECTOR line[ 3 ], hit ;
	HZD_PTREE_ENTRY *surface ;
	FVECTOR delta ;
	float lengthSquared ;

	line[ 0 ] = *start ; line[ 1 ] = *end ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	surface = COL_LineCheck( line, &hit, 0 ) ;
	if( surface == NULL ) return ;
	if( impact_surface_breakable( surface ) )
		HZD_PlaneBreak( surface, NULL, 0 ) ;
	delta.vx = end->vx - start->vx ;
	delta.vy = end->vy - start->vy ;
	delta.vz = end->vz - start->vz ;
	lengthSquared = delta.vx * delta.vx + delta.vy * delta.vy +
		delta.vz * delta.vz ;
	if( lengthSquared < 90000.0F ){
		float scale = MGS00_BLADE_IMPACT_COLLISION_RADIUS /
			sqrtf( lengthSquared ) ;
		end->vx = hit.vx - delta.vx * scale ;
		end->vy = hit.vy - delta.vy * scale ;
		end->vz = hit.vz - delta.vz * scale ;
	}
}

static void impact_break_nearby_surfaces( MGS00_BLADE_IMPACT_WORK *work,
	FVECTOR const *center )
{
	MGS00_COLLISION_QUERY query ;
	MGS00_COLLISION_HIT *hit ;
	FVECTOR fallback ;
	HZD_PTREE_ENTRY *surface ;
	int count, i ;

	query.radius = work->radius ;
	query.position = *center ;
	count = MGS00_CollisionTestRadius( &query, 0 ) ;
	if( count <= 0 ) return ;
	MGS00_CollisionFinalizeCurrent( &fallback, NULL ) ;
	for( i = 0 ; i < count ; i++ ){
		hit = MGS00_CollisionGetCachedHit( i ) ;
		if( hit == NULL ) continue ;
		surface = ( HZD_PTREE_ENTRY * )hit->polygon ;
		if( impact_surface_breakable( surface ) )
			HZD_PlaneBreak( surface, NULL, 0 ) ;
	}
}

static void ImpactAct( MGS00_BLADE_IMPACT_WORK *work )

{
	FVECTOR center, endpoint ;
	float angle ;
	int i ;

	if( work->started == 0 ){
		if( work->radius < work->maximumRadius ){
			work->radius += work->radiusStep ;
			if( work->maximumRadius < work->radius )
				work->radius = work->maximumRadius ;
		}else work->started = 1 ;
	}else{
		if( work->releaseDelay > 9 ){
			ACT_DestroyNode( &work->actor ) ;
			return ;
		}
		work->releaseDelay += 5 ;
	}

	center.vx = work->transform.m[ 3 ][ 0 ] ;
	center.vy = work->transform.m[ 3 ][ 1 ] ;
	center.vz = work->transform.m[ 3 ][ 2 ] ;
	center.vw = work->transform.m[ 3 ][ 3 ] ;
	if( impact_trace_enabled() ){
		fprintf( stderr, "[break-impact] frame=%u phase=act center=(%.2f,%.2f,%.2f) radius=%.2f maximum=%.2f started=%d\n",
			ACT_FrameCount, center.vx, center.vy, center.vz, work->radius,
			work->maximumRadius, work->started ) ;
	}
	for( i = 0 ; i < MGS00_BLADE_IMPACT_COLLISION_COUNT ; i++ ){
		angle = work->phase + ( float )i * MGS00_BLADE_IMPACT_ANGLE_STEP ;
		if( MGS00_BLADE_IMPACT_PI <= angle ) angle -= MGS00_BLADE_IMPACT_TWO_PI ;
		endpoint.vx = center.vx + work->radius * impact_sine( angle ) ;
		endpoint.vy = center.vy ;
		endpoint.vz = center.vz + work->radius * impact_cosine( angle ) ;
		endpoint.vw = 1.0F ;
		impact_trace_surface( &center, &endpoint ) ;
		COL_SetCapsuleShape( MGS00_BLADE_IMPACT_COLLISION_RADIUS,
			&work->collision[ i ], &center, &endpoint ) ;
		COL_ClearOwner( &work->collision[ i ] ) ;
	}
	work->phase += MGS00_BLADE_IMPACT_PHASE_STEP ;
	impact_break_nearby_surfaces( work, &center ) ;
}

static int smoke_buffer_index( GS_MESH_PART *part )
{
	return part->bufferClock ;
}

static void smoke_set_buffer_index( GS_MESH_PART *part, int index )
{
	part->bufferClock = index ;
}

static void smoke_release_mesh( MGS00_BLADE_IMPACT_SMOKE_WORK *work )
{
	if( work->part != NULL ){
		TEX_ReleaseTexturePage( work->part ) ;
		GS_FreeMeshPart( work->part ) ;
	}
}

static void SmokeDie( MGS00_BLADE_IMPACT_SMOKE_WORK *work, u_long flags )

{
	work->actor.vtable = &SmokeVtable ;
	smoke_release_mesh( work ) ;
	impact_release_node( &work->actor, flags ) ;
}

static void smoke_write_stream( MGS00_BLADE_IMPACT_SMOKE_WORK *work,
	int buffer )
{
	FVECTOR *vertex ;
	MGS00_BLADE_IMPACT_SMOKE_ATTRIBUTE *attribute ;
	FVECTOR axisAngle, offset ;
	FMATRIX rotation ;
	float stripRadius ;
	float lengthSquared ;
	int i, strip ;

	vertex = work->part->vertexBuf[ buffer ] ;
	attribute = ( MGS00_BLADE_IMPACT_SMOKE_ATTRIBUTE * )
		work->part->attributeBuf[ buffer ] ;
	for( strip = 0 ; strip < 3 ; strip++ ){
		stripRadius = ( 1.0F - ( float )strip * 0.5F ) * work->spread +
			( float )strip * 0.5F * work->radius ;
		for( i = 0 ; i < MGS00_BLADE_IMPACT_SMOKE_POINT_COUNT ; i++ ){
			if( i == 0 ){
				axisAngle.vx = work->point[ 0 ].vx - work->point[ 1 ].vx ;
				axisAngle.vy = work->point[ 0 ].vy - work->point[ 1 ].vy ;
				axisAngle.vz = work->point[ 0 ].vz - work->point[ 1 ].vz ;
				axisAngle.vw = work->point[ 0 ].vw - work->point[ 1 ].vw ;
			}else{
				axisAngle.vx = work->point[ i - 1 ].vx - work->point[ i ].vx ;
				axisAngle.vy = work->point[ i - 1 ].vy - work->point[ i ].vy ;
				axisAngle.vz = work->point[ i - 1 ].vz - work->point[ i ].vz ;
				axisAngle.vw = work->point[ i - 1 ].vw - work->point[ i ].vw ;
			}
			lengthSquared = axisAngle.vx * axisAngle.vx +
				axisAngle.vy * axisAngle.vy + axisAngle.vz * axisAngle.vz ;
			if( lengthSquared > 1.0e-12F ){
				float scale = 1.0F / sqrtf( lengthSquared ) ;
				axisAngle.vx *= scale ; axisAngle.vy *= scale ;
				axisAngle.vz *= scale ; axisAngle.vw *= scale ;
			}
			axisAngle.vw = ( float )strip * -0.7853982F ;
			MGS00_QuatSetValue( &axisAngle, &axisAngle ) ;
			MT_QuatNormalize( &axisAngle, &axisAngle ) ;
			MT_QuatToMatrix( &rotation, &axisAngle ) ;
			offset = work->velocity[ i ] ;
			lengthSquared = offset.vx * offset.vx + offset.vy * offset.vy +
				offset.vz * offset.vz ;
			if( lengthSquared > 1.0e-12F ){
				float scale = 1.0F / sqrtf( lengthSquared ) ;
				offset.vx *= scale ; offset.vy *= scale ;
				offset.vz *= scale ; offset.vw *= scale ;
			}
			offset.vx *= stripRadius ; offset.vy *= stripRadius ;
			offset.vz *= stripRadius ; offset.vw *= stripRadius ;
			vertex->vx = work->point[ i ].vx + rotation.m[ 0 ][ 0 ] * offset.vx +
				rotation.m[ 1 ][ 0 ] * offset.vy +
				rotation.m[ 2 ][ 0 ] * offset.vz ;
			vertex->vy = work->point[ i ].vy + rotation.m[ 0 ][ 1 ] * offset.vx +
				rotation.m[ 1 ][ 1 ] * offset.vy +
				rotation.m[ 2 ][ 1 ] * offset.vz ;
			vertex->vz = work->point[ i ].vz + rotation.m[ 0 ][ 2 ] * offset.vx +
				rotation.m[ 1 ][ 2 ] * offset.vy +
				rotation.m[ 2 ][ 2 ] * offset.vz ;
			vertex->vw = work->point[ i ].vw ;
			vertex[ 1 ] = work->point[ i ] ;
			attribute->a = 0 ;
			attribute[ 1 ].a = ( short )( int )work->alpha ;
			vertex += 2 ;
			attribute += 2 ;
		}
	}
}

static void SmokeAct( MGS00_BLADE_IMPACT_SMOKE_WORK *work )

{
	int buffer, i ;

	buffer = 1 - smoke_buffer_index( work->part ) ;
	smoke_set_buffer_index( work->part, buffer ) ;
	for( i = 0 ; i < MGS00_BLADE_IMPACT_SMOKE_POINT_COUNT ; i++ ){
		work->point[ i ].vx += work->velocity[ i ].vx ;
		work->point[ i ].vy += work->velocity[ i ].vy ;
		work->point[ i ].vz += work->velocity[ i ].vz ;
	}
	work->alpha -= work->alphaStep ;
	smoke_write_stream( work, buffer ) ;
	if( --work->life < 1 ) ACT_DestroyNode( &work->actor ) ;
}

static void smoke_initialize_part( GS_MESH_PART *part,
	DG_TEX const *texture, FVECTOR const *position,
	u_int color )
{
	FVECTOR *vertex ;
	MGS00_BLADE_IMPACT_SMOKE_ATTRIBUTE *attribute ;
	FVECTOR vertexStorage[ MGS00_BLADE_IMPACT_SMOKE_VERTEX_COUNT ] ;
	MGS00_BLADE_IMPACT_SMOKE_ATTRIBUTE attributeStorage[
		MGS00_BLADE_IMPACT_SMOKE_VERTEX_COUNT ] ;
	short u[ 2 ] ;
	short v ;
	short r, g, b, a ;
	int strip, index, output ;

	vertex = vertexStorage ;
	attribute = attributeStorage ;
	TEX_BindMeshTexture( part, texture ) ;
	part->texture.alpha.data = MGS00_BLADE_IMPACT_PACKET_WORD ;
	u[ 0 ] = ( short )( int )( texture->u_offset * 4096.0F ) ;
	u[ 1 ] = ( short )( int )(
		( texture->u_offset + texture->u_scale ) * 4096.0F ) ;
	r = ( short )( color & 0xffU ) ;
	g = ( short )( ( color >> 8 ) & 0xffU ) ;
	b = ( short )( ( color >> 16 ) & 0xffU ) ;
	a = ( short )( color >> 24 ) ;
	output = 0 ;
	for( strip = 0 ; strip < MGS00_BLADE_IMPACT_SMOKE_STRIP_COUNT;
		strip++ ){
		for( index = 0 ;
			index < MGS00_BLADE_IMPACT_SMOKE_STRIP_VERTICES;
			index++, output++ ){
			vertex[ output ].vx = 0.0F ;
			vertex[ output ].vy = 0.0F ;
			vertex[ output ].vz = 0.0F ;
			vertex[ output ].vw = 0.0F ;
			attribute[ output ].r = r ;
			attribute[ output ].g = g ;
			attribute[ output ].b = b ;
			attribute[ output ].a = a ;
			attribute[ output ].u = u[ index & 1 ] ;
			v = ( short )( int )(
				( ( float )index / 34.0F * texture->v_scale +
				  texture->v_offset ) * 4096.0F ) ;
			attribute[ output ].v = v ;
			attribute[ output ].q = 4096 ;
			attribute[ output ].adc = index < 2 ? -28673 : 4095 ;
		}
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertex, 16,
		MGS00_BLADE_IMPACT_SMOKE_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertex, 16,
		MGS00_BLADE_IMPACT_SMOKE_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attribute, 16,
		MGS00_BLADE_IMPACT_SMOKE_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 16,
		MGS00_BLADE_IMPACT_SMOKE_VERTEX_COUNT ) ;
	( void )position ;
}

static int smoke_initialize( MGS00_BLADE_IMPACT_SMOKE_WORK *work,
	float radius, float radiusStep, FVECTOR const *direction, u_int color )

{
	DG_TEX *texture ;
	float angle ;
	int i ;

	work->life = ( int )( radius / radiusStep ) ;
	work->alphaStep = ( float )( ( color >> 24 ) & 0xffU ) /
		( float )work->life ;
	texture = DG_GetTexture( STR_Strcode(
		( u_char const * )"smoke03_alp" ) ) ;
	work->part = GS_CreateMeshPartSimple( MGS00_BLADE_IMPACT_MESH_FLAGS,
		MGS00_BLADE_IMPACT_MESH_COUNT ) ;
	if( work->part == NULL ){
		DBG_Printf( "null prim\n" ) ;
		return -1 ;
	}
	TEX_AcquireTexturePage( work->part, 0 ) ;
	smoke_initialize_part( work->part, texture, direction, color ) ;
	for( i = 0 ; i < MGS00_BLADE_IMPACT_SMOKE_POINT_COUNT ; i++ ){
		angle = ( float )i * 0.0625F * 6.2831855F - MGS00_BLADE_IMPACT_PI ;
		work->velocity[ i ].vx = radiusStep * impact_cosine( angle ) ;
		work->velocity[ i ].vy = 0.0F ;
		work->velocity[ i ].vz = radiusStep * impact_sine( angle ) ;
		work->velocity[ i ].vw = 1.0F ;
		work->point[ i ] = *direction ;
	}
	work->radius = MGS00_BLADE_IMPACT_SMOKE_LIFE ;
	work->spread = MGS00_BLADE_IMPACT_SMOKE_FADE ;
	work->alpha = ( float )( ( color >> 24 ) & 0xffU ) ;
	return 0 ;
}

static u_long smoke_create( float radius, float radiusStep,
	FVECTOR const *direction, u_int color )

{
	MGS00_BLADE_IMPACT_SMOKE_WORK *work ;
	u_long handle ;
	float allowance ;

	allowance = ( float )GV_GetFreeMemorySize( 2 ) /
		( float )MEM_GetTotalMemorySize( 2 ) ;
	if( allowance <= MEM_GetDebugTag() ) return 0 ;

	work = ( MGS00_BLADE_IMPACT_SMOKE_WORK * )MEM_Alloc( sizeof( *work ), 2, 16 ) ;
	if( work == NULL ) return 0 ;
	SmokeConstruct( work ) ;
	handle = ACT_CreateNode( &work->actor, MGS00_BLADE_IMPACT_ACTOR_KIND,
		MGS00_BLADE_IMPACT_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( smoke_initialize( work, radius, radiusStep, direction, color ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static int impact_initialize( MGS00_BLADE_IMPACT_WORK *work,
	FMATRIX const *transform, COL_OBJ const *damageSource,
	u_char mode, u_char weapon, u_int attackAttributes, u_int attackSubAttributes,
	float maximumRadius, float radiusStep, float damageAmount )

{
	u_long serial ;
	int i ;

	work->transform = *transform ;
	work->radius = 0.0F ;
	work->maximumRadius = maximumRadius ;
	work->radiusStep = radiusStep ;
	work->phase = 0.0F ;
	work->started = 0 ;
	work->releaseDelay = 0 ;
	for( i = 0 ; i < MGS00_BLADE_IMPACT_COLLISION_COUNT ; i++ ){
		serial = COL_NextSerial() ;
		COL_CreateObjectA( damageAmount, &work->collision[ i ],
			transform, serial, work->actor.handle, 0, mode, 6,
			1024, 0x400U, 15, weapon, NULL, 0x80, weapon,
			( u_int )-1, 0 ) ;
		work->collision[ i ].damageTag = damageSource->handle ;
		work->collision[ i ].link_flags |= 1U ;
		work->collision[ i ].attackAttributes = attackAttributes ;
		work->collision[ i ].attackSubAttributes = attackSubAttributes ;
		work->collision[ i ].priority = ( u_char )-128 ;
	}
	return 1 ;
}

u_long MGS00_PlayerBladeImpactCreate( FMATRIX const *transform,
	COL_OBJ const *damageSource, u_char mode, u_char weapon,
	u_int attackAttributes, u_int attackSubAttributes, int breakWalls, float radius,
	float maximumRadius, float radiusStep )
{
	MGS00_BLADE_IMPACT_WORK *work ;
	u_long handle ;

	( void )breakWalls ;
	work = ( MGS00_BLADE_IMPACT_WORK * )MEM_Alloc( sizeof( *work ), 2, 16 ) ;
	if( work != NULL ) ImpactConstruct( work ) ;
	if( work == NULL ) return 0 ;
	if( impact_trace_enabled() ){
		fprintf( stderr, "[break-impact] frame=%u phase=create center=(%.2f,%.2f,%.2f) radius=%.2f maximum=%.2f step=%.2f weapon=%u group=%u\n",
			ACT_FrameCount, transform->m[ 3 ][ 0 ], transform->m[ 3 ][ 1 ],
			transform->m[ 3 ][ 2 ], radius, maximumRadius, radiusStep, weapon,
			attackAttributes ) ;
	}
	handle = ACT_CreateNode( &work->actor, MGS00_BLADE_IMPACT_ACTOR_KIND,
		MGS00_BLADE_IMPACT_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	impact_initialize( work, transform, damageSource, mode, weapon,
		attackAttributes, attackSubAttributes, radius, maximumRadius, radiusStep ) ;

	( void )smoke_create( radius, maximumRadius,
		&transform->row[ 3 ], 0x60ffffffU ) ;
	return handle ;
}
