#include "frame_feedback_arc.h"
#include "overlay_helpers.h"
#include "player.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libmt/libmt.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#define MGS00_JOINT_ARC_WORK_SIZE	( 0x240 + 16 * sizeof( void * ) )
#define MGS00_JOINT_ARC_CONTROL_COUNT	7
#define MGS00_JOINT_ARC_SAMPLE_COUNT	17
#define MGS00_JOINT_ARC_VERTEX_COUNT	34
#define MGS00_JOINT_ARC_SPEED_LIMIT	32.0F
#define MGS00_JOINT_ARC_FADE_OUT	0x0001U
#define MGS00_JOINT_ARC_CONTROL_FLAG	0x1000U

typedef struct _MGS00_JOINT_ARC_ATTRIBUTE {
	short r, g, b, a ;
	short u, v, q, adc ;
} MGS00_JOINT_ARC_ATTRIBUTE ;

typedef struct _MGS00_JOINT_ARC {
	ACT_NODE actor ;
	FVECTOR control[ 2 ][ MGS00_JOINT_ARC_CONTROL_COUNT ] ;
	FVECTOR velocity[ 2 ][ MGS00_JOINT_ARC_CONTROL_COUNT ] ;
	FVECTOR previous[ 2 ] ;
	FVECTOR current[ 2 ] ;
	FVECTOR local[ 2 ] ;
	FMATRIX *matrix ;
	GS_MESH_PART *part ;
	int frame ;
	int count ;
	float alpha ;
	u_int flags ;
	u_int reserved278[ 2 ] ;
} MGS00_JOINT_ARC ;

typedef char mgs00_joint_arc_layout_check[
	sizeof( MGS00_JOINT_ARC ) == MGS00_JOINT_ARC_WORK_SIZE &&
	offsetof( MGS00_JOINT_ARC, velocity ) == 0xf0 + 12 * sizeof( void * ) &&
	offsetof( MGS00_JOINT_ARC, previous ) == 0x1d0 + 12 * sizeof( void * ) &&
	offsetof( MGS00_JOINT_ARC, local ) == 0x210 + 12 * sizeof( void * ) &&
	offsetof( MGS00_JOINT_ARC, part ) == 0x230 + 13 * sizeof( void * ) &&
	offsetof( MGS00_JOINT_ARC, flags ) == 0x23c + 14 * sizeof( void * ) ? 1 : -1 ] ;

static void JointArcAct( void *actorContext ) ;
static void JointArcDie( void *actorContext, u_long flags ) ;

static ACT_VTABLE const JointArcVtable = {
	.destroy = JointArcDie,
	.update = JointArcAct
} ;

static void JointArcConstruct( MGS00_JOINT_ARC *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &JointArcVtable ;
}

static void arc_transform( FVECTOR *destination, FMATRIX const *matrix,
	FVECTOR const *source )
{
	FVECTOR input ;

	input = *source ;
	destination->vx = matrix->m[ 0 ][ 0 ] * input.vx +
		matrix->m[ 1 ][ 0 ] * input.vy +
		matrix->m[ 2 ][ 0 ] * input.vz + matrix->m[ 3 ][ 0 ] ;
	destination->vy = matrix->m[ 0 ][ 1 ] * input.vx +
		matrix->m[ 1 ][ 1 ] * input.vy +
		matrix->m[ 2 ][ 1 ] * input.vz + matrix->m[ 3 ][ 1 ] ;
	destination->vz = matrix->m[ 0 ][ 2 ] * input.vx +
		matrix->m[ 1 ][ 2 ] * input.vy +
		matrix->m[ 2 ][ 2 ] * input.vz + matrix->m[ 3 ][ 2 ] ;
	destination->vw = matrix->m[ 0 ][ 3 ] * input.vx +
		matrix->m[ 1 ][ 3 ] * input.vy +
		matrix->m[ 2 ][ 3 ] * input.vz + matrix->m[ 3 ][ 3 ] ;
}

static float arc_length( FVECTOR const *vector )
{
	return sqrtf( vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ) ;
}

static void arc_limit( FVECTOR *vector, float length )
{
	float scale ;

	if( fabsf( vector->vx ) < 1.0e-6F &&
		fabsf( vector->vy ) < 1.0e-6F &&
		fabsf( vector->vz ) < 1.0e-6F ) return ;
	if( length < MGS00_JOINT_ARC_SPEED_LIMIT ) length =
		( float )( int )length ;
	else length = MGS00_JOINT_ARC_SPEED_LIMIT ;
	scale = length / arc_length( vector ) ;
	vector->vx *= scale ; vector->vy *= scale ; vector->vz *= scale ;
	vector->vw *= scale ;
}

static int arc_mesh_buffer( GS_MESH_PART *part )
{
	return ( int )part->bufferClock ;
}

static void arc_set_mesh_buffer( GS_MESH_PART *part, int buffer )
{
	part->bufferClock = ( u_int )buffer ;
}

static void *arc_scratch( u_int offset )
{
	return GS_NativeScratchpad + offset ;
}

static void JointArcBuildMesh( GS_MESH_PART *part, DG_TEX *texture,
	FVECTOR const *position )
{
	FVECTOR *vertex ;
	MGS00_JOINT_ARC_ATTRIBUTE *attribute ;
	short red, green, blue, alpha, u0, u1, v ;
	int i ;

	TEX_BindMeshTexture( part, texture ) ;
	if( MGS00_PlayerWork->combat.form == 1 ){
		red = 0x80 ; green = 0x20 ; blue = 0x20 ; alpha = 0xff ;
		part->texture.alpha.data = 0x44 ;
	}else{
		red = 0x10 ; green = 0x50 ; blue = 0x4b ; alpha = 0x80 ;
		part->texture.alpha.data = 0x42 ;
	}
	vertex = ( FVECTOR * )arc_scratch( 0 ) ;
	attribute = ( MGS00_JOINT_ARC_ATTRIBUTE * )arc_scratch( 0x1000 ) ;
	u0 = ( short )( int )( texture->u_offset * 4096.0F ) ;
	u1 = ( short )( int )( ( texture->u_offset + texture->u_scale ) *
		4096.0F ) ;
	for( i = 0 ; i < MGS00_JOINT_ARC_SAMPLE_COUNT ; i++ ){
		v = ( short )( int )( ( ( 1.0F - ( float )i * 0.0625F ) *
			texture->v_scale + texture->v_offset ) * 4096.0F ) ;
		vertex[ i * 2 ] = *position ; vertex[ i * 2 + 1 ] = *position ;
		attribute[ i * 2 ].r = red ; attribute[ i * 2 ].g = green ;
		attribute[ i * 2 ].b = blue ; attribute[ i * 2 ].a = alpha ;
		attribute[ i * 2 ].u = u0 ; attribute[ i * 2 ].v = v ;
		attribute[ i * 2 ].q = 0x1000 ;
		attribute[ i * 2 ].adc = i == 0 ?
			( short )( u_short )0x8fff : 0x0fff ;
		attribute[ i * 2 + 1 ] = attribute[ i * 2 ] ;
		attribute[ i * 2 + 1 ].u = u1 ;
	}
	MGS00_CopyMeshStream( part->vertexBuf[ 0 ], vertex, 0x10,
		MGS00_JOINT_ARC_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->vertexBuf[ 1 ], vertex, 0x10,
		MGS00_JOINT_ARC_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 0 ], attribute, 0x10,
		MGS00_JOINT_ARC_VERTEX_COUNT ) ;
	MGS00_CopyMeshStream( part->attributeBuf[ 1 ], attribute, 0x10,
		MGS00_JOINT_ARC_VERTEX_COUNT ) ;
}

static int JointArcInit( MGS00_JOINT_ARC *work, FMATRIX *matrix,
	FVECTOR const *first, FVECTOR const *second )
{
	FMATRIX inverse ;
	DG_TEX *texture ;
	int i ;

	work->part = GS_CreateMeshPartSimple( 0x000b0002U,
		MGS00_JOINT_ARC_VERTEX_COUNT ) ;
	if( work->part != NULL ) TEX_AcquireTexturePage( work->part, 0 ) ;
	if( work->part == NULL ){
		DBG_Printf( "prim null." ) ; return -1 ;
	}
	texture = DG_GetTexture( STR_Strcode( ( u_char const * )"blood_28_alp" ) ) ;
	JointArcBuildMesh( work->part, texture,
		( FVECTOR const * )&matrix->m[ 3 ][ 0 ] ) ;
	work->matrix = matrix ;
	MT_InversMatrix( &inverse, matrix ) ;
	arc_transform( &work->local[ 0 ], &inverse, first ) ;
	arc_transform( &work->local[ 1 ], &inverse, second ) ;
	work->previous[ 0 ] = work->current[ 0 ] = work->local[ 0 ] ;
	work->previous[ 1 ] = work->current[ 1 ] = work->local[ 1 ] ;
	for( i = 0 ; i < MGS00_JOINT_ARC_CONTROL_COUNT ; i++ ){
		work->control[ 0 ][ i ] = *first ;
		work->control[ 1 ][ i ] = *second ;
		memset( &work->velocity[ 0 ][ i ], 0, sizeof( FVECTOR ) ) ;
		memset( &work->velocity[ 1 ][ i ], 0, sizeof( FVECTOR ) ) ;
	}
	work->flags = 0 ; work->alpha = 128.0F ;
	work->frame = 0 ; work->count = 0 ;
	return 1 ;
}

static void JointArcUpdateEndpoint( MGS00_JOINT_ARC *work, int side,
	FVECTOR *samples )
{
	FVECTOR oldDelta, newDelta, difference ;
	float length ;
	int i, slot ;

	oldDelta.vx = work->current[ side ].vx - work->previous[ side ].vx ;
	oldDelta.vy = work->current[ side ].vy - work->previous[ side ].vy ;
	oldDelta.vz = work->current[ side ].vz - work->previous[ side ].vz ;
	oldDelta.vw = work->current[ side ].vw - work->previous[ side ].vw ;
	work->previous[ side ] = work->current[ side ] ;
	arc_transform( &work->current[ side ], work->matrix,
		&work->local[ side ] ) ;
	newDelta.vx = work->current[ side ].vx - work->previous[ side ].vx ;
	newDelta.vy = work->current[ side ].vy - work->previous[ side ].vy ;
	newDelta.vz = work->current[ side ].vz - work->previous[ side ].vz ;
	newDelta.vw = work->current[ side ].vw - work->previous[ side ].vw ;
	if( work->count < MGS00_JOINT_ARC_CONTROL_COUNT ){
		slot = work->count ;
		work->velocity[ side ][ slot ].vx = oldDelta.vx - newDelta.vx ;
		work->velocity[ side ][ slot ].vy = oldDelta.vy - newDelta.vy ;
		work->velocity[ side ][ slot ].vz = oldDelta.vz - newDelta.vz ;
		work->velocity[ side ][ slot ].vw = oldDelta.vw - newDelta.vw ;
		length = arc_length( &work->velocity[ side ][ slot ] ) ;
		arc_limit( &work->velocity[ side ][ slot ], length ) ;
	}
	if( work->count == MGS00_JOINT_ARC_CONTROL_COUNT ){
		for( i = 0 ; i < MGS00_JOINT_ARC_CONTROL_COUNT - 1 ; i++ ){
			AN_VecLerp( 0.8F, &work->control[ side ][ i ],
				&work->control[ side ][ i ], &work->control[ side ][ i + 1 ] ) ;
			work->velocity[ side ][ i ] = work->velocity[ side ][ i + 1 ] ;
		}
		difference.vx = oldDelta.vx - newDelta.vx ;
		difference.vy = oldDelta.vy - newDelta.vy ;
		difference.vz = oldDelta.vz - newDelta.vz ;
		difference.vw = oldDelta.vw - newDelta.vw ;
		length = arc_length( &difference ) ; arc_limit( &difference, length ) ;
		work->velocity[ side ][ MGS00_JOINT_ARC_CONTROL_COUNT - 1 ] =
			difference ;
		work->control[ side ][ MGS00_JOINT_ARC_CONTROL_COUNT - 1 ] =
			work->current[ side ] ;
		for( i = 0 ; i < MGS00_JOINT_ARC_CONTROL_COUNT - 1 ; i++ ){
			work->control[ side ][ i ].vx += work->velocity[ side ][ i ].vx ;
			work->control[ side ][ i ].vy += work->velocity[ side ][ i ].vy ;
			work->control[ side ][ i ].vz += work->velocity[ side ][ i ].vz ;
			work->control[ side ][ i ].vw += work->velocity[ side ][ i ].vw ;
			work->velocity[ side ][ i ].vx *= 0.98F ;
			work->velocity[ side ][ i ].vy *= 0.98F ;
			work->velocity[ side ][ i ].vz *= 0.98F ;
			work->velocity[ side ][ i ].vw *= 0.98F ;
		}
	}else{
		for( i = 0 ; i < work->count ; i++ ){
			work->control[ side ][ i ].vx += work->velocity[ side ][ i ].vx ;
			work->control[ side ][ i ].vy += work->velocity[ side ][ i ].vy ;
			work->control[ side ][ i ].vz += work->velocity[ side ][ i ].vz ;
			work->control[ side ][ i ].vw += work->velocity[ side ][ i ].vw ;
			work->velocity[ side ][ i ].vx *= 0.98F ;
			work->velocity[ side ][ i ].vy *= 0.98F ;
			work->velocity[ side ][ i ].vz *= 0.98F ;
			work->velocity[ side ][ i ].vw *= 0.98F ;
		}
		for( i = work->count ; i < MGS00_JOINT_ARC_CONTROL_COUNT ; i++ ){
			work->control[ side ][ i ] = work->current[ side ] ;
			memset( &work->velocity[ side ][ i ], 0, sizeof( FVECTOR ) ) ;
		}
	}
	MGS00_LoadBezier6( work->control[ side ] ) ;
	for( i = 0 ; i < MGS00_JOINT_ARC_SAMPLE_COUNT ; i++ )
		MGS00_EvaluateBezier6( &samples[ i ], ( float )i * 0.0625F ) ;
}

static void JointArcAct( void *actorContext )
{
	MGS00_JOINT_ARC *work = actorContext ;

	FVECTOR sample[ 2 ][ MGS00_JOINT_ARC_SAMPLE_COUNT ] ;
	FVECTOR *vertex ;
	MGS00_JOINT_ARC_ATTRIBUTE *attribute ;
	int i, buffer ;

	if( work->flags & 0x8000U ){
		work->part->flags |= DG_PRIM2_INVISIBLE ; ACT_DestroyNode( &work->actor ) ;
	}
	if( work->count < MGS00_JOINT_ARC_CONTROL_COUNT ) work->count++ ;
	JointArcUpdateEndpoint( work, 0, sample[ 0 ] ) ;
	JointArcUpdateEndpoint( work, 1, sample[ 1 ] ) ;
	work->alpha -= 1.4222223F ; if( work->alpha < 0.0F ) work->alpha = 0.0F ;
	arc_set_mesh_buffer( work->part, 1 - arc_mesh_buffer( work->part ) ) ;
	buffer = arc_mesh_buffer( work->part ) ;
	vertex = work->part->vertexBuf[ buffer ] ;
	attribute = ( MGS00_JOINT_ARC_ATTRIBUTE * )
		work->part->attributeBuf[ buffer ] ;
	for( i = 0 ; i < MGS00_JOINT_ARC_SAMPLE_COUNT ; i++ ){
		vertex[ i * 2 ] = sample[ 0 ][ i ] ;
		vertex[ i * 2 + 1 ] = sample[ 1 ][ i ] ;
		attribute[ i * 2 ].a = ( short )( int )work->alpha ;
		attribute[ i * 2 + 1 ].a = ( short )( int )work->alpha ;
	}
	if( work->frame > 90 ||
		( ( work->flags & MGS00_JOINT_ARC_FADE_OUT ) &&
		work->alpha <= 0.0F ) ){
		ACT_DestroyNode( &work->actor ) ;
	}
	work->frame++ ;
}

static void JointArcRelease( MGS00_JOINT_ARC *work )
{
	if( work->part != NULL ){
		TEX_ReleaseTexturePage( work->part ) ; GS_FreeMeshPart( work->part ) ;
	}
}

u_long MGS00_NewJointArc( FMATRIX *matrix, FVECTOR *first,
	FVECTOR *second )
{
	MGS00_JOINT_ARC *work ;
	u_long handle ;
	float available, total ;

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;
	work = ( MGS00_JOINT_ARC * )MEM_Alloc( sizeof( *work ), 2, 0x10 ) ;
	if( work != NULL ){
		JointArcConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 6, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	if( JointArcInit( work, matrix, first, second ) < 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	return handle ;
}

void MGS00_JointArcSetControlFlag( u_long handle )
{
	MGS00_JOINT_ARC *work ;

	work = ( MGS00_JOINT_ARC * )ACT_ResolveHandle( handle ) ;
	if( work != NULL ) work->flags |= MGS00_JOINT_ARC_CONTROL_FLAG ;
}

void MGS00_JointArcRequestFadeOut( u_long handle )
{
	MGS00_JOINT_ARC *work ;

	work = ( MGS00_JOINT_ARC * )ACT_ResolveHandle( handle ) ;
	if( work != NULL ) work->flags |= MGS00_JOINT_ARC_FADE_OUT ;
}

static void JointArcDie( void *actorContext,
	u_long flags )
{
	MGS00_JOINT_ARC *work = actorContext ;

	work->actor.vtable = &JointArcVtable ; JointArcRelease( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}
