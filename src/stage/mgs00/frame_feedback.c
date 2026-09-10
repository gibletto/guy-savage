#include "pc_runtime.h"
#include "frame_feedback.h"
#include "frame_feedback_templates.h"
#include "frame_feedback_attach.h"
#include "frame_feedback_effects.h"
#include "frame_feedback_joint.h"
#include "frame_feedback_arc.h"
#include "frame_feedback_bridge.h"
#include "frame_feedback_ash.h"
#include "frame_feedback_impact.h"
#include "break_callback_splatter.h"
#include "overlay_collision.h"
#include "collision_workspace.h"
#include "player.h"
#include "stage_math.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libhzx/libhzx.h"
#include "../../system/libsnd/libsnd.h"

#include <math.h>

#include "mgs_mathf.h"
#include <string.h>
#include <stdlib.h>

#include <stdio.h>

#define MGS00_FEEDBACK_WORK_SIZE	( 0x100 + 20 * sizeof( void * ) )
#define MGS00_FEEDBACK_PACKET_SIZE	0x1750
#define MGS00_FEEDBACK_PACKET_ALLOC	0x2ea0
#define MGS00_FEEDBACK_PACKET_COUNT	2
#define MGS00_FEEDBACK_GRID_COUNT	16
#define MGS00_FEEDBACK_QUADRANT_COUNT	4
#define MGS00_FEEDBACK_DEBUG_SLOT_COUNT	9

#define MGS00_FEEDBACK_ACTOR_KIND	2
#define MGS00_FEEDBACK_ACTOR_PRIORITY	0x80
#define MGS00_FEEDBACK_DMAPACK_FLAGS	DG_DMAPACK_MENU
#define MGS00_FEEDBACK_DMAPACK_PHASE	3
#define MGS00_FEEDBACK_DMAPACK_PRIORITY	0x82
#define MGS00_FEEDBACK_CAMERA_ID	0

#define MGS00_FEEDBACK_FLAG_FLIP	0x00000001
#define MGS00_FEEDBACK_FLAG_TRANSITION	0x00000004
#define MGS00_FEEDBACK_FLAG_EDIT	0x00010000
#define MGS00_FEEDBACK_FLAG_TEST_MODEL	0x00020000
#define MGS00_FEEDBACK_FLAG_TEST_PAIR	0x00040000
#define MGS00_FEEDBACK_FLAG_TEST_ATTACH	0x00080000

#define MGS00_FEEDBACK_MODEL_DRAW_FLAG	0x00000100

#define MGS00_PAD_UP		0x0010
#define MGS00_PAD_RIGHT		0x0020
#define MGS00_PAD_DOWN		0x0040
#define MGS00_PAD_LEFT		0x0080
#define MGS00_PAD_TRIANGLE	0x1000
#define MGS00_PAD_SQUARE	0x8000

#define MGS00_FEEDBACK_NORMAL_EPSILON	1.0e-12F
#define MGS00_FEEDBACK_PI	3.1415927F
#define MGS00_FEEDBACK_MIN_ANGLE	0.05235988F

#define MGS00_TEST_MODEL_WORK_SIZE	( 0x60 + 16 * sizeof( void * ) )
#define MGS00_TEST_MODEL_LINK_SIZE	0x90
#define MGS00_TEST_MODEL_GRAVITY		-5.4444447F
#define MGS00_TEST_MODEL_DAMPING		0.98F
#define MGS00_TEST_MODEL_RESTITUTION	-0.4F
#define MGS00_TEST_MODEL_STOP_SPEED_SQ	81.0F
#define MGS00_TEST_MODEL_ACTOR_KIND	6
#define MGS00_TEST_MODEL_ACTOR_PRIORITY	0x80
#define MGS00_TEST_MODEL_FLAG_SLEEP	0x10
#define MGS00_TEST_MODEL_FLAG_DISABLE	0x20
#define MGS00_TEST_MODEL_LINK_IMMOBILE	0x01
#define MGS00_TEST_MODEL_COLLISION_MASK	0x80

#define MGS00_TEST_PAIR_WORK_SIZE	( 0xa0 + 20 * sizeof( void * ) )
#define MGS00_TEST_PAIR_SLEEP_0		0x10
#define MGS00_TEST_PAIR_DISABLE_0	0x20
#define MGS00_TEST_PAIR_SLEEP_1		0x40
#define MGS00_TEST_PAIR_DISABLE_1	0x80
#define MGS00_TEST_PAIR_FINISHED		0xa0

#define MGS00_TEST_ATTACH_WORK_SIZE	( 0xf0 + 16 * sizeof( void * ) )
#define MGS00_TEST_ATTACH_FLAG_SLEEP	0x10
#define MGS00_TEST_ATTACH_FLAG_DISABLE	0x20
#define MGS00_TEST_ATTACH_IMPACT_JOINT	4

#define MGS00_FEEDBACK_Q_ONE	0x3f80000000000000ULL
#define MGS00_GIFTAG_PACKED1( _count ) \
	SCE_GIF_SET_TAG( (_count), 1, 0, 0, SCE_GIF_PACKED, 1 )

typedef struct _MGS00_FEEDBACK_STATE_PACKET {
	u_long64	setup[ 12 ] ;
	u_long64	rgbaq ;
	u_long64	tail[ 3 ] ;
} MGS00_FEEDBACK_STATE_PACKET ;

typedef struct _MGS00_FEEDBACK_TEXTURE_STATE_PACKET {
	GS_GIFTAG	giftag ;
	GS_GSREG	state[ 8 ] ;
} MGS00_FEEDBACK_TEXTURE_STATE_PACKET ;

typedef struct _MGS00_GIF_AD_PAIR {
	u_long64 value ;
	u_long64 registerId ;
} MGS00_GIF_AD_PAIR ;

typedef struct _MGS00_GIF_XYZ2 {
	u_int x, y, z ;
	u_short adc, reserved0e ;
} MGS00_GIF_XYZ2 ;

typedef struct _MGS00_GIF_UV {
	u_int u, v ;
	u_int reserved08, reserved0c ;
} MGS00_GIF_UV ;

typedef struct _MGS00_FEEDBACK_GRID_COLUMN {
	MGS00_GIF_AD_PAIR vertex[ 4 ] ;
} MGS00_FEEDBACK_GRID_COLUMN ;

typedef struct _MGS00_FEEDBACK_STRIP_SEGMENT {
	MGS00_GIF_XYZ2 vertex[ 2 ] ;
} MGS00_FEEDBACK_STRIP_SEGMENT ;

typedef struct _MGS00_FEEDBACK_QUAD_VERTEX {
	MGS00_GIF_UV uv ;
	MGS00_GIF_XYZ2 xyz ;
} MGS00_FEEDBACK_QUAD_VERTEX ;

typedef struct _MGS00_FEEDBACK_QUAD_COLUMN {
	MGS00_FEEDBACK_QUAD_VERTEX vertex[ 2 ] ;
} MGS00_FEEDBACK_QUAD_COLUMN ;

typedef struct _MGS00_FEEDBACK_DMA_VIF_HEADER {
	u_int dmaTag ;
	u_int reserved04 ;
	u_int reserved08 ;
	u_int vifDirect ;
} MGS00_FEEDBACK_DMA_VIF_HEADER ;

typedef char mgs00_feedback_packet_type_size_check[
	sizeof( MGS00_GIF_AD_PAIR ) == 0x10 &&
	sizeof( MGS00_GIF_XYZ2 ) == 0x10 &&
	sizeof( MGS00_GIF_UV ) == 0x10 &&
	sizeof( MGS00_FEEDBACK_GRID_COLUMN ) == 0x40 &&
	sizeof( MGS00_FEEDBACK_STRIP_SEGMENT ) == 0x20 &&
	sizeof( MGS00_FEEDBACK_QUAD_VERTEX ) == 0x20 &&
	sizeof( MGS00_FEEDBACK_QUAD_COLUMN ) == 0x40 &&
	sizeof( MGS00_FEEDBACK_DMA_VIF_HEADER ) == 0x10 ? 1 : -1 ] ;

typedef struct _MGS00_FRAME_FEEDBACK_WORK {
	ACT_NODE	actor ;
	FVECTOR		subtractColor ;
	FVECTOR		addColor ;
	FVECTOR		transitionSubtract ;
	FVECTOR		transitionAdd ;
	DG_DMAPACK	*dmapack ;
	void		*packetMemory ;
	MGS00_FEEDBACK_STATE_PACKET
			*subtractPacket[ MGS00_FEEDBACK_PACKET_COUNT ] ;
	MGS00_FEEDBACK_STATE_PACKET
			*addPacket[ MGS00_FEEDBACK_PACKET_COUNT ] ;
	u_int		flags ;
	int		transitionTime ;
	int		transitionDuration ;
	int		editIndex ;
	int		debugHandle[ MGS00_FEEDBACK_DEBUG_SLOT_COUNT ] ;
	AN_MODEL	*debugModel ;
	FMATRIX		debugMatrix[ 2 ] ;
} MGS00_FRAME_FEEDBACK_WORK ;

typedef struct _MGS00_TEST_MODEL_LINK {
	FVECTOR	origin ;
	FVECTOR	offset ;
	FVECTOR	orientation ;
	FVECTOR	acceleration ;
	FVECTOR	angleMax ;
	FVECTOR	angleMin ;
	FVECTOR	boundUpper ;
	FVECTOR	boundLower ;
	float	radius ;
	short	parentIndex ;
	u_short	jointClass ;
	u_int	flags ;
	u_int	reserved8c ;
} MGS00_TEST_MODEL_LINK ;

typedef struct _MGS00_TEST_MODEL_WORK {
	ACT_NODE	actor ;
	FVECTOR		position ;
	FVECTOR		orientation ;
	FVECTOR		velocity ;
	FVECTOR		angularVelocity ;
	MGS00_TEST_MODEL_LINK
			*links ;
	AN_MODEL		*model ;
	int		linkCount ;
	u_int		flags ;
	int		selectedLink ;
	float		radius ;
	u_int		reserved98 ;
	u_int		reserved9c ;
} MGS00_TEST_MODEL_WORK ;

typedef struct _MGS00_TEST_PAIR_WORK {
	ACT_NODE	actor ;
	FVECTOR		position[ 2 ] ;
	FVECTOR		orientation[ 2 ] ;
	FVECTOR		velocity[ 2 ] ;
	FVECTOR		angularVelocity[ 2 ] ;
	void		*collisionObject[ 2 ] ;
	MGS00_TEST_MODEL_LINK *links[ 2 ] ;
	AN_MODEL	*model[ 2 ] ;
	u_int		flags ;
	int		linkCount ;
	int		finishTimer ;
	short		signalCount ;
	short		soundTimer ;
	u_int		reservedE8[ 2 ] ;
} MGS00_TEST_PAIR_WORK ;

typedef struct _MGS00_TEST_ATTACH_WORK {
	ACT_NODE	actor ;
	FMATRIX		light[ 2 ] ;
	FVECTOR		position ;
	FVECTOR		orientation ;
	FVECTOR		velocity ;
	FVECTOR		angularVelocity ;
	MGS00_TEST_MODEL_LINK *links ;
	u_int		reserved104 ;
	MGS00_ATTACHED_MODEL *attachModel ;
	int		linkCount ;
	u_int		flags ;
	int		type ;
	u_int		passFlags ;
	int		finishTimer ;
	u_int		reserved120 ;
	int		selectedLink ;
	u_int		linkMask ;
	int		destroyRequest ;
} MGS00_TEST_ATTACH_WORK ;

typedef char mgs00_feedback_work_size_check[
	sizeof( MGS00_FRAME_FEEDBACK_WORK ) == MGS00_FEEDBACK_WORK_SIZE ? 1 : -1 ] ;
typedef char mgs00_feedback_state_packet_size_check[
	sizeof( MGS00_FEEDBACK_STATE_PACKET ) == 0x80 &&
	offsetof( MGS00_FEEDBACK_STATE_PACKET, rgbaq ) == 0x60 ? 1 : -1 ] ;
typedef char mgs00_feedback_work_offset_check[
	offsetof( MGS00_FRAME_FEEDBACK_WORK, subtractColor ) == 0x10 + 12 * sizeof( void * ) &&
	offsetof( MGS00_FRAME_FEEDBACK_WORK, addColor ) == 0x20 + 12 * sizeof( void * ) &&
	offsetof( MGS00_FRAME_FEEDBACK_WORK, dmapack ) == 0x50 + 12 * sizeof( void * ) &&
	offsetof( MGS00_FRAME_FEEDBACK_WORK, subtractPacket ) == 0x50 + 14 * sizeof( void * ) &&
	offsetof( MGS00_FRAME_FEEDBACK_WORK, addPacket ) == 0x50 + 16 * sizeof( void * ) &&
	offsetof( MGS00_FRAME_FEEDBACK_WORK, flags ) == 0x50 + 18 * sizeof( void * ) &&
	offsetof( MGS00_FRAME_FEEDBACK_WORK, debugHandle ) == 0x60 + 18 * sizeof( void * ) &&
	offsetof( MGS00_FRAME_FEEDBACK_WORK, debugModel ) == 0x80 + 19 * sizeof( void * ) &&
	offsetof( MGS00_FRAME_FEEDBACK_WORK, debugMatrix ) == 0x80 + 20 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_test_model_template_size_check[
	sizeof( MGS00_TEST_MODEL_TEMPLATE ) == 0x40 ? 1 : -1 ] ;
typedef char mgs00_test_model_link_layout_check[
	sizeof( MGS00_TEST_MODEL_LINK ) == MGS00_TEST_MODEL_LINK_SIZE &&
	offsetof( MGS00_TEST_MODEL_LINK, orientation ) == 0x20 &&
	offsetof( MGS00_TEST_MODEL_LINK, boundUpper ) == 0x60 &&
	offsetof( MGS00_TEST_MODEL_LINK, radius ) == 0x80 &&
	offsetof( MGS00_TEST_MODEL_LINK, flags ) == 0x88 ? 1 : -1 ] ;
typedef char mgs00_test_model_work_layout_check[
	sizeof( MGS00_TEST_MODEL_WORK ) == MGS00_TEST_MODEL_WORK_SIZE &&
	offsetof( MGS00_TEST_MODEL_WORK, position ) == 0x10 + 12 * sizeof( void * ) &&
	offsetof( MGS00_TEST_MODEL_WORK, links ) == 0x50 + 12 * sizeof( void * ) &&
	offsetof( MGS00_TEST_MODEL_WORK, radius ) == 0x5c + 14 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_test_pair_work_layout_check[
	sizeof( MGS00_TEST_PAIR_WORK ) == MGS00_TEST_PAIR_WORK_SIZE &&
	offsetof( MGS00_TEST_PAIR_WORK, collisionObject ) == 0x90 + 12 * sizeof( void * ) &&
	offsetof( MGS00_TEST_PAIR_WORK, model ) == 0x90 + 16 * sizeof( void * ) &&
	offsetof( MGS00_TEST_PAIR_WORK, soundTimer ) == 0x9e + 18 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_test_attach_work_layout_check[
	sizeof( MGS00_TEST_ATTACH_WORK ) == MGS00_TEST_ATTACH_WORK_SIZE &&
	offsetof( MGS00_TEST_ATTACH_WORK, position ) == 0x90 + 12 * sizeof( void * ) &&
	offsetof( MGS00_TEST_ATTACH_WORK, links ) == 0xd0 + 12 * sizeof( void * ) &&
	offsetof( MGS00_TEST_ATTACH_WORK, destroyRequest ) == 0xf0 + 15 * sizeof( void * ) ? 1 : -1 ] ;

static u_int feedback_random( void ) ;
static float feedback_random_unit( void ) ;
static float feedback_random_signed( void ) ;
static void feedback_scale( FVECTOR *vector, float scale ) ;

static int test_model_pass_base( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count ) ;
static int test_model_pass_constraint( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count, int side ) ;
static int test_model_pass_collision( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count, int side ) ;

static void TestModelAct( void *actorContext ) ;
static void TestModelDie( void *actorContext, u_long flags ) ;

static ACT_VTABLE const TestModelVtable = {
	.destroy = TestModelDie,
	.update = TestModelAct
} ;

static void TestModelConstruct( MGS00_TEST_MODEL_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &TestModelVtable ;
}

int MGS00_TestModelCollision( float radius, FVECTOR const *position,
	u_int mask )
{
	MGS00_COLLISION_QUERY *query ;

	query = &MGS00_CollisionWorkspace.singleQuery.sphere ;
	query->radius = radius ;
	query->position = *position ;
	return MGS00_TestModelCollisionPrepared( query, mask ) ;
}

static void test_model_collision_begin( void )
{
	MGS00_CollisionBegin() ;
}

void MGS00_CollisionInitHitCache( MGS00_COLLISION_HIT **hits,
	MGS00_COLLISION_HIT *first, int reserved,
	int count )
{
	( void )reserved ;
	while( count > 0 ){
		*hits = first ;
		hits++ ;
		first++ ;
		count-- ;
	}
}

MGS00_COLLISION_HIT *MGS00_CollisionGetCachedHit(
	u_int index )
{
	MGS00_COLLISION_HIT **hits ;
	MGS00_COLLISION_HIT *entries ;
	int count ;

	hits = MGS00_CollisionWorkspace.cache ;
	entries = MGS00_CollisionWorkspace.hits ;
	count = MGS00_CollisionWorkspace.state.count ;
	if( hits[ 0 ] == NULL ){
		MGS00_CollisionInitHitCache( hits, entries, count, count ) ;
	}
	return hits[ index ] ;
}

void MGS00_TestModelBuildMatrices( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int selected, int count )
{
	( void )selected ;
	test_model_pass_base( worldMats, links, count ) ;
	test_model_pass_constraint( worldMats, links, count, 0 ) ;
	test_model_pass_constraint( worldMats, links, count, 1 ) ;
	test_model_pass_collision( worldMats, links, count, 0 ) ;
	test_model_pass_collision( worldMats, links, count, 1 ) ;
}

static void test_model_transform( FVECTOR *out, FMATRIX const *matrix,
	FVECTOR const *vector )
{
	FVECTOR result ;

	result.vx = matrix->m[ 0 ][ 0 ] * vector->vx +
		matrix->m[ 1 ][ 0 ] * vector->vy +
		matrix->m[ 2 ][ 0 ] * vector->vz +
		matrix->m[ 3 ][ 0 ] * vector->vw ;
	result.vy = matrix->m[ 0 ][ 1 ] * vector->vx +
		matrix->m[ 1 ][ 1 ] * vector->vy +
		matrix->m[ 2 ][ 1 ] * vector->vz +
		matrix->m[ 3 ][ 1 ] * vector->vw ;
	result.vz = matrix->m[ 0 ][ 2 ] * vector->vx +
		matrix->m[ 1 ][ 2 ] * vector->vy +
		matrix->m[ 2 ][ 2 ] * vector->vz +
		matrix->m[ 3 ][ 2 ] * vector->vw ;
	result.vw = matrix->m[ 0 ][ 3 ] * vector->vx +
		matrix->m[ 1 ][ 3 ] * vector->vy +
		matrix->m[ 2 ][ 3 ] * vector->vz +
		matrix->m[ 3 ][ 3 ] * vector->vw ;
	*out = result ;
}

static void test_model_mul_matrix( FMATRIX *out, FMATRIX const *left,
	FMATRIX const *right )
{
	FMATRIX result ;
	int i ;

	for( i = 0 ; i < 4 ; i++ ){
		test_model_transform( ( FVECTOR * )&result.m[ i ][ 0 ], left,
			( FVECTOR const * )&right->m[ i ][ 0 ] ) ;
	}
	*out = result ;
}

static float test_model_dot( FVECTOR const *a, FVECTOR const *b )
{
	return a->vx * b->vx + a->vy * b->vy + a->vz * b->vz ;
}

static float test_model_normalize( FVECTOR *vector )
{
	float lengthSq, inverse ;

	lengthSq = test_model_dot( vector, vector ) ;
	if( lengthSq > MGS00_FEEDBACK_NORMAL_EPSILON ){
		inverse = 1.0F / sqrtf( lengthSq ) ;
		vector->vx *= inverse ;
		vector->vy *= inverse ;
		vector->vz *= inverse ;
	}
	vector->vw = 0.0F ;
	return lengthSq ;
}

void MGS00_QuatBetween( FVECTOR *out, FVECTOR const *from,
	FVECTOR const *to )
{
	FVECTOR cross ;
	float dot, scale, length ;

	dot = test_model_dot( from, to ) ;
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
		test_model_normalize( &cross ) ;
		*out = cross ;
		out->vw = 0.0F ;
	}
}

static void test_model_align_quat( FVECTOR *out, FMATRIX const *reference,
	FMATRIX const *rotation, FVECTOR const *direction )
{
	FMATRIX inverse ;
	FVECTOR transformed, original ;

	MT_InversMatrix( &inverse, rotation ) ;
	test_model_transform( &transformed, reference, direction ) ;
	test_model_transform( &transformed, &inverse, &transformed ) ;
	original = *direction ;
	test_model_normalize( &transformed ) ;
	test_model_normalize( &original ) ;
	MGS00_QuatBetween( out, &original, &transformed ) ;
}

void MGS00_QuatToAxisAngle( FVECTOR *out,
	FVECTOR const *quat )
{
	float x, y, z, w, lengthSq, inverse ;

	x = quat->vx ;
	y = quat->vy ;
	z = quat->vz ;
	w = quat->vw ;
	if( w < 0.0F ){
		x = -x ;
		y = -y ;
		z = -z ;
		w = -w ;
	}
	lengthSq = x * x + y * y + z * z ;
	if( lengthSq > 1.0e-6F ){
		inverse = 1.0F / sqrtf( lengthSq ) ;
		out->vx = x * inverse ;
		out->vy = y * inverse ;
		out->vz = z * inverse ;
		out->vw = GS_Acosf( w ) * 2.0F ;
	}else{
		out->vx = 0.0F ;
		out->vy = 0.0F ;
		out->vz = 1.0F ;
		out->vw = 0.0F ;
	}
}

void MGS00_QuatInverse( FVECTOR *out,
	FVECTOR const *quat )
{
	float x, y, z, w, lengthSquared, inverse ;

	x = quat->vx ;
	y = quat->vy ;
	z = quat->vz ;
	w = quat->vw ;
	lengthSquared = x * x + y * y + z * z + w * w ;
	if( lengthSquared > 0.0001F ){
		inverse = 1.0F / lengthSquared ;
		out->vx = -x * inverse ;
		out->vy = -y * inverse ;
		out->vz = -z * inverse ;
		out->vw = w * inverse ;
	}else{
		out->vx = 0.0F ;
		out->vy = 0.0F ;
		out->vz = 0.0F ;
		out->vw = 0.0F ;
	}
}

void MGS00_QuatToEuler( FVECTOR *out,
	FVECTOR *quat )
{
	FMATRIX matrix ;
	FVECTOR y, x ;
	float sine, cosine, inverse ;

	MT_QuatToMatrix( &matrix, quat ) ;
	sine = -matrix.m[ 1 ][ 0 ] ;
	cosine = sqrtf( 1.0F - sine * sine ) ;
	if( sine == 1.0F || sine == -1.0F ){
		y.vx = -matrix.m[ 2 ][ 1 ] ;
		y.vy = 0.0F ;
		x.vx = matrix.m[ 0 ][ 1 ] ;
		x.vy = 1.0F ;
	}else{
		inverse = 1.0F / cosine ;
		y.vx = matrix.m[ 1 ][ 2 ] * inverse ;
		y.vy = matrix.m[ 2 ][ 0 ] * inverse ;
		x.vx = matrix.m[ 1 ][ 1 ] * inverse ;
		x.vy = matrix.m[ 0 ][ 0 ] * inverse ;
	}
	y.vz = sine ;
	x.vz = cosine ;
	out->vx = GS_Atan2f( y.vx, x.vx ) ;
	out->vy = GS_Atan2f( y.vy, x.vy ) ;
	out->vz = GS_Atan2f( y.vz, x.vz ) ;
}

void MGS00_EulerToQuat( FVECTOR *out,
	FVECTOR const *euler )
{
	float sx, sy, sz, cx, cy, cz ;

	sx = GS_Sinf( euler->vx * 0.5F ) ;
	sy = GS_Sinf( euler->vy * 0.5F ) ;
	sz = GS_Sinf( euler->vz * 0.5F ) ;
	cx = GS_Cosf( euler->vx * 0.5F ) ;
	cy = GS_Cosf( euler->vy * 0.5F ) ;
	cz = GS_Cosf( euler->vz * 0.5F ) ;
	out->vx = sx * cy * cz - cx * sy * sz ;
	out->vy = cx * sy * cz - sx * cy * sz ;
	out->vz = cx * cy * sz + sx * sy * cz ;
	out->vw = cx * cy * cz + sx * sy * sz ;
}

int MGS00_TestModelMatrixToEuler( FVECTOR *out,
	FMATRIX const *matrix )
{
	FMATRIX fmat ;

	*( FVECTOR * )&fmat.m[ 0 ][ 0 ] =
		*( FVECTOR const * )&matrix->m[ 0 ][ 0 ] ;
	*( FVECTOR * )&fmat.m[ 1 ][ 0 ] =
		*( FVECTOR const * )&matrix->m[ 1 ][ 0 ] ;
	*( FVECTOR * )&fmat.m[ 2 ][ 0 ] =
		*( FVECTOR const * )&matrix->m[ 2 ][ 0 ] ;
	test_model_normalize( ( FVECTOR * )&fmat.m[ 0 ][ 0 ] ) ;
	test_model_normalize( ( FVECTOR * )&fmat.m[ 1 ][ 0 ] ) ;
	test_model_normalize( ( FVECTOR * )&fmat.m[ 2 ][ 0 ] ) ;
	out->vx = 0.0F ;
	out->vy = 0.0F ;
	out->vz = 0.0F ;
	if( ( fmat.m[ 0 ][ 1 ] == 0.0F && fmat.m[ 1 ][ 1 ] == 0.0F ) ||
	    ( fmat.m[ 2 ][ 0 ] == 0.0F && fmat.m[ 2 ][ 2 ] == 0.0F ) ){
		DBG_Printf( "mega hit err!!\n" ) ;
		return -2 ;
	}
	if( -fmat.m[ 2 ][ 1 ] <= -1.0F ){
		out->vx = -MGS00_FEEDBACK_PI ;
		out->vy = GS_Atan2f( -fmat.m[ 2 ][ 0 ], fmat.m[ 2 ][ 2 ] ) ;
		return -1 ;
	}
	if( -fmat.m[ 2 ][ 1 ] >= 1.0F ){
		out->vx = MGS00_FEEDBACK_PI ;
		out->vy = -GS_Atan2f( -fmat.m[ 2 ][ 0 ], fmat.m[ 2 ][ 2 ] ) ;
		return 1 ;
	}
	out->vx = GS_Asinf( -fmat.m[ 2 ][ 1 ] ) ;
	out->vy = GS_Atan2f( fmat.m[ 2 ][ 0 ], fmat.m[ 2 ][ 2 ] ) ;
	out->vz = GS_Atan2f( fmat.m[ 0 ][ 1 ], fmat.m[ 1 ][ 1 ] ) ;
	return 0 ;
}

static void test_model_cross( FVECTOR *out, FVECTOR const *a,
	FVECTOR const *b )
{
	FVECTOR result ;

	result.vx = a->vy * b->vz - a->vz * b->vy ;
	result.vy = a->vz * b->vx - a->vx * b->vz ;
	result.vz = a->vx * b->vy - a->vy * b->vx ;
	result.vw = 0.0F ;
	*out = result ;
}

static void test_model_translate_matrices( FMATRIX *worldMats, int count,
	FVECTOR const *translation )
{
	int i ;

	for( i = 0 ; i < count ; i++ ){
		worldMats[ i ].m[ 3 ][ 0 ] += translation->vx ;
		worldMats[ i ].m[ 3 ][ 1 ] += translation->vy ;
		worldMats[ i ].m[ 3 ][ 2 ] += translation->vz ;
		worldMats[ i ].m[ 3 ][ 3 ] += translation->vw ;
	}
}

static void test_model_rebuild_children( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count, u_int changedMask )

{
	FMATRIX local ;
	int i, parentIndex ;

	for( i = 1 ; i < count ; i++ ){
		parentIndex = links[ i ].parentIndex ;
		if( ( changedMask >> ( parentIndex & 31 ) ) & 1 ){
			MT_QuatToMatrix( &local, &links[ i ].orientation ) ;
			*( FVECTOR * )&local.m[ 3 ][ 0 ] = links[ i ].offset ;
			test_model_mul_matrix( &worldMats[ i ],
				&worldMats[ parentIndex ], &local ) ;
			changedMask |= 1U << ( i & 31 ) ;
		}
	}
}

static void test_model_correct_contact_base( float radius, FVECTOR *out,
	FMATRIX const *reference, FVECTOR const *start, FVECTOR const *end,
	FVECTOR *hitPoint, FVECTOR const *normal )
{
	FVECTOR segment, hitDelta, projected, tangent, cross ;
	FVECTOR const *referenceAxis ;
	float penetration, tangentScale ;

	segment.vx = end->vx - start->vx ;
	segment.vy = end->vy - start->vy ;
	segment.vz = end->vz - start->vz ;
	segment.vw = end->vw - start->vw ;
	hitDelta.vx = hitPoint->vx - start->vx ;
	hitDelta.vy = hitPoint->vy - start->vy ;
	hitDelta.vz = hitPoint->vz - start->vz ;
	hitDelta.vw = hitPoint->vw - start->vw ;
	penetration = test_model_dot( normal, &hitDelta ) + radius ;
	hitPoint->vx += normal->vx * radius ;
	hitPoint->vy += normal->vy * radius ;
	hitPoint->vz += normal->vz * radius ;
	hitPoint->vw += normal->vw * radius ;
	projected.vx = start->vx + normal->vx * penetration ;
	projected.vy = start->vy + normal->vy * penetration ;
	projected.vz = start->vz + normal->vz * penetration ;
	projected.vw = start->vw + normal->vw * penetration ;
	referenceAxis = ( FVECTOR const * )&reference->m[ 1 ][ 0 ] ;
	if( fabsf( test_model_dot( normal, referenceAxis ) ) >= 0.99999F ){
		tangent.vx = hitPoint->vx - projected.vx ;
		tangent.vy = hitPoint->vy - projected.vy ;
		tangent.vz = hitPoint->vz - projected.vz ;
		tangent.vw = hitPoint->vw - projected.vw ;
	}else{
		test_model_cross( &cross, referenceAxis, normal ) ;
		test_model_cross( &tangent, normal, &cross ) ;
	}
	test_model_normalize( &tangent ) ;
	tangentScale = sqrtf( test_model_dot( &segment, &segment ) -
		penetration * penetration ) ;
	out->vx = projected.vx + tangent.vx * tangentScale ;
	out->vy = projected.vy + tangent.vy * tangentScale ;
	out->vz = projected.vz + tangent.vz * tangentScale ;
	out->vw = projected.vw + tangent.vw * tangentScale ;
}

static void test_model_correct_contact_y( float radius, FVECTOR *out,
	FMATRIX const *reference, FVECTOR const *start, FVECTOR const *end,
	FVECTOR *hitPoint, FVECTOR const *normal )
{
	FVECTOR segment, hitDelta, projected, radial, tangent, cross, discarded ;
	FVECTOR const *referenceAxis ;
	float penetration, tangentScale ;

	segment.vx = end->vx - start->vx ;
	segment.vy = end->vy - start->vy ;
	segment.vz = end->vz - start->vz ;
	segment.vw = end->vw - start->vw ;
	hitDelta.vx = hitPoint->vx - start->vx ;
	hitDelta.vy = hitPoint->vy - start->vy ;
	hitDelta.vz = hitPoint->vz - start->vz ;
	hitDelta.vw = hitPoint->vw - start->vw ;
	penetration = test_model_dot( normal, &hitDelta ) + radius ;
	hitPoint->vx += normal->vx * radius ;
	hitPoint->vy += normal->vy * radius ;
	hitPoint->vz += normal->vz * radius ;
	hitPoint->vw += normal->vw * radius ;
	projected.vx = start->vx + normal->vx * penetration ;
	projected.vy = start->vy + normal->vy * penetration ;
	projected.vz = start->vz + normal->vz * penetration ;
	projected.vw = start->vw + normal->vw * penetration ;
	radial.vx = hitPoint->vx - projected.vx ;
	radial.vy = hitPoint->vy - projected.vy ;
	radial.vz = hitPoint->vz - projected.vz ;
	radial.vw = hitPoint->vw - projected.vw ;
	referenceAxis = ( FVECTOR const * )&reference->m[ 1 ][ 0 ] ;
	test_model_cross( &discarded, &radial, referenceAxis ) ;
	test_model_cross( &discarded, &discarded, normal ) ;
	test_model_cross( &cross, &radial, normal ) ;
	test_model_cross( &tangent, normal, &cross ) ;
	test_model_normalize( &tangent ) ;
	tangentScale = sqrtf( test_model_dot( &segment, &segment ) -
		penetration * penetration ) ;
	out->vx = projected.vx + tangent.vx * tangentScale ;
	out->vy = projected.vy + tangent.vy * tangentScale ;
	out->vz = projected.vz + tangent.vz * tangentScale ;
	out->vw = projected.vw + tangent.vw * tangentScale ;
}

static void test_model_correct_contact_z( float radius, FVECTOR *out,
	FMATRIX const *reference, FVECTOR const *start, FVECTOR const *end,
	FVECTOR *hitPoint, FVECTOR const *normal )
{
	FVECTOR segment, hitDelta, projected, radial, tangent, cross, discarded ;
	FVECTOR const *referenceAxis ;
	float penetration, tangentScale ;

	segment.vx = end->vx - start->vx ;
	segment.vy = end->vy - start->vy ;
	segment.vz = end->vz - start->vz ;
	segment.vw = end->vw - start->vw ;
	hitDelta.vx = hitPoint->vx - start->vx ;
	hitDelta.vy = hitPoint->vy - start->vy ;
	hitDelta.vz = hitPoint->vz - start->vz ;
	hitDelta.vw = hitPoint->vw - start->vw ;
	penetration = test_model_dot( normal, &hitDelta ) + radius ;
	hitPoint->vx += normal->vx * radius ;
	hitPoint->vy += normal->vy * radius ;
	hitPoint->vz += normal->vz * radius ;
	hitPoint->vw += normal->vw * radius ;
	projected.vx = start->vx + normal->vx * penetration ;
	projected.vy = start->vy + normal->vy * penetration ;
	projected.vz = start->vz + normal->vz * penetration ;
	projected.vw = start->vw + normal->vw * penetration ;
	radial.vx = hitPoint->vx - projected.vx ;
	radial.vy = hitPoint->vy - projected.vy ;
	radial.vz = hitPoint->vz - projected.vz ;
	radial.vw = hitPoint->vw - projected.vw ;
	referenceAxis = ( FVECTOR const * )&reference->m[ 2 ][ 0 ] ;
	test_model_cross( &discarded, &radial, referenceAxis ) ;
	test_model_cross( &discarded, &discarded, normal ) ;
	test_model_cross( &cross, &radial, normal ) ;
	test_model_cross( &tangent, normal, &cross ) ;
	test_model_normalize( &tangent ) ;
	tangentScale = sqrtf( test_model_dot( &segment, &segment ) -
		penetration * penetration ) ;
	out->vx = projected.vx + tangent.vx * tangentScale ;
	out->vy = projected.vy + tangent.vy * tangentScale ;
	out->vz = projected.vz + tangent.vz * tangentScale ;
	out->vw = projected.vw + tangent.vw * tangentScale ;
}

static void test_model_apply_link_correction( MGS00_TEST_MODEL_LINK *link,
	FMATRIX *matrix, FVECTOR const *corrected, FVECTOR const *target,
	int ancestorIndex )
{
	FMATRIX inverse, rotation, local ;
	FMATRIX *parent ;
	FVECTOR targetDirection, correctedDirection, correction, angles ;

	if( ancestorIndex == 0 ){
		targetDirection = *target ;
		correctedDirection = *corrected ;
		test_model_normalize( &targetDirection ) ;
		test_model_normalize( &correctedDirection ) ;
		MGS00_QuatBetween( &correction, &targetDirection,
			&correctedDirection ) ;
		MGS00_QuatToAxisAngle( &correction, &correction ) ;
		correction.vw *= 0.5F ;
		MGS00_QuatSetValue( &correction, &correction ) ;
		MT_QuatToMatrix( &rotation, &correction ) ;
		test_model_mul_matrix( matrix, &rotation, matrix ) ;
	}else{
		parent = matrix + ( link->parentIndex - ancestorIndex ) ;
		MT_InversMatrix( &inverse, parent ) ;
		test_model_transform( &targetDirection, &inverse, target ) ;
		test_model_transform( &correctedDirection, &inverse, corrected ) ;
		test_model_normalize( &targetDirection ) ;
		test_model_normalize( &correctedDirection ) ;
		MGS00_QuatBetween( &correction, &targetDirection,
			&correctedDirection ) ;
		MGS00_QuatToAxisAngle( &correction, &correction ) ;
		correction.vw *= 0.5F ;
		MGS00_QuatSetValue( &correction, &correction ) ;
		MT_QuatFromVectors( &link->orientation, &link->orientation,
			&correction ) ;
		MGS00_QuatToEuler( &angles, &link->orientation ) ;
		if( angles.vx < link->angleMin.vx ) angles.vx = link->angleMin.vx ;
		if( angles.vy < link->angleMin.vy ) angles.vy = link->angleMin.vy ;
		if( angles.vz < link->angleMin.vz ) angles.vz = link->angleMin.vz ;
		if( angles.vx > link->angleMax.vx ) angles.vx = link->angleMax.vx ;
		if( angles.vy > link->angleMax.vy ) angles.vy = link->angleMax.vy ;
		if( angles.vz > link->angleMax.vz ) angles.vz = link->angleMax.vz ;
		MGS00_EulerToQuat( &link->orientation, &angles ) ;
		MT_QuatToMatrix( &local, &link->orientation ) ;
		*( FVECTOR * )&local.m[ 3 ][ 0 ] = link->offset ;
		test_model_mul_matrix( matrix, parent, &local ) ;
	}
	link->acceleration.vx = 0.0F ;
	link->acceleration.vy = 0.0F ;
	link->acceleration.vz = 0.0F ;
	link->acceleration.vw = 0.0F ;
}

static int test_model_apply_limited_correction( MGS00_TEST_MODEL_LINK *link,
	FMATRIX *matrix, FVECTOR const *corrected, FVECTOR const *target,
	int ancestorIndex )
{
	FMATRIX inverse, local ;
	FMATRIX *parent ;
	FVECTOR targetDirection, correctedDirection, correction, angles ;
	int limited ;

	parent = matrix + ( link->parentIndex - ancestorIndex ) ;
	MT_InversMatrix( &inverse, parent ) ;
	test_model_transform( &targetDirection, &inverse, target ) ;
	test_model_transform( &correctedDirection, &inverse, corrected ) ;
	test_model_normalize( &targetDirection ) ;
	test_model_normalize( &correctedDirection ) ;
	MGS00_QuatBetween( &correction, &targetDirection,
		&correctedDirection ) ;
	MGS00_QuatToAxisAngle( &correction, &correction ) ;
	correction.vw *= 0.5F ;
	MGS00_QuatSetValue( &correction, &correction ) ;
	MT_QuatFromVectors( &link->orientation, &link->orientation, &correction ) ;
	MGS00_QuatToEuler( &angles, &link->orientation ) ;
	limited = 0 ;
	if( angles.vx > link->angleMax.vx ){
		angles.vx = link->angleMax.vx ;
		limited++ ;
	}else if( angles.vx < link->angleMin.vx ){
		angles.vx = link->angleMin.vx ;
		limited++ ;
	}
	if( angles.vy > link->angleMax.vy ){
		angles.vy = link->angleMax.vy ;
		limited++ ;
	}else if( angles.vy < link->angleMin.vy ){
		angles.vy = link->angleMin.vy ;
		limited++ ;
	}
	if( angles.vz > link->angleMax.vz ){
		angles.vz = link->angleMax.vz ;
		limited++ ;
	}else if( angles.vz < link->angleMin.vz ){
		angles.vz = link->angleMin.vz ;
		limited++ ;
	}
	MGS00_EulerToQuat( &link->orientation, &angles ) ;
	MT_QuatToMatrix( &local, &link->orientation ) ;
	*( FVECTOR * )&local.m[ 3 ][ 0 ] = link->offset ;
	test_model_mul_matrix( matrix, parent, &local ) ;
	link->acceleration.vx = 0.0F ;
	link->acceleration.vy = 0.0F ;
	link->acceleration.vz = 0.0F ;
	link->acceleration.vw = 0.0F ;
	return limited ;
}

static int test_model_pass_base( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count )
{
	static int const chain[ 3 ] = { 1, 2, 4 } ;
	MGS00_COLLISION_HIT *sphereHit ;
	COL_POLY *object ;
	COL_POLY *polygon ;
	FVECTOR line[ 3 ], hitPoint, corrected, push ;
	FVECTOR const *normal ;
	int step, current, next ;

	if( MGS00_TestModelCollision( links[ 0 ].radius,
		( FVECTOR const * )&worldMats[ 0 ].m[ 3 ][ 0 ],
		MGS00_TEST_MODEL_COLLISION_MASK ) ){
		MGS00_CollisionGetAuxPush( &push ) ;
		push.vw = 0.0F ;
		test_model_translate_matrices( worldMats, count, &push ) ;
	}

	for( step = 0 ; step < 2 ; step++ ){
		current = chain[ step ] ;
		next = chain[ step + 1 ] ;
		line[ 0 ] = *( FVECTOR * )&worldMats[ current ].m[ 3 ][ 0 ] ;
		line[ 1 ] = *( FVECTOR * )&worldMats[ next ].m[ 3 ][ 0 ] ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		polygon = COL_LineCheck( line, &hitPoint,
			MGS00_TEST_MODEL_COLLISION_MASK ) ;
		if( polygon != NULL ){
			normal = &polygon->normal ;
			test_model_correct_contact_base( links[ next ].radius,
				&corrected, &worldMats[ current ], &line[ 0 ],
				&line[ 1 ], &hitPoint, normal ) ;
			test_model_apply_link_correction( &links[ current ],
				&worldMats[ current ], &corrected, &line[ 1 ], current ) ;
			test_model_rebuild_children( worldMats, links, count,
				1U << ( current & 31 ) ) ;
		}else{
			line[ 0 ] = *( FVECTOR * )&worldMats[ current ].m[ 3 ][ 0 ] ;
			line[ 1 ] = *( FVECTOR * )&worldMats[ next ].m[ 3 ][ 0 ] ;
			if( MGS00_TestModelCollision( links[ next ].radius, &line[ 1 ],
				MGS00_TEST_MODEL_COLLISION_MASK ) ){
				test_model_collision_begin() ;
				sphereHit = MGS00_CollisionGetCachedHit( 0 ) ;
				hitPoint = sphereHit->point ;
				object = sphereHit->polygon ;
				test_model_correct_contact_base( links[ next ].radius,
					&corrected, &worldMats[ current ], &line[ 0 ],
					&line[ 1 ], &hitPoint, &object->normal ) ;
				test_model_apply_link_correction( &links[ current ],
					&worldMats[ current ], &corrected, &line[ 1 ],
					current ) ;
				test_model_rebuild_children( worldMats, links, count,
					1U << ( current & 31 ) ) ;
			}
		}
	}
	return 0 ;
}

static int test_model_pass_constraint( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count, int side )
{
	static int const chains[ 2 ][ 3 ] = {
		{ 15, 16, 17 }, { 19, 20, 21 }
	} ;
	MGS00_COLLISION_HIT *sphereHit ;
	COL_POLY *object ;
	COL_POLY *polygon ;
	FVECTOR line[ 3 ], hitPoint, corrected ;
	int const *chain ;
	int step, current, next, limited ;

	chain = chains[ side ] ;
	limited = 0 ;
	for( step = 0 ; step < 2 ; step++ ){
		current = chain[ step ] ;
		next = chain[ step + 1 ] ;
		line[ 0 ] = *( FVECTOR * )&worldMats[ current ].m[ 3 ][ 0 ] ;
		line[ 1 ] = *( FVECTOR * )&worldMats[ next ].m[ 3 ][ 0 ] ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		polygon = COL_LineCheck( line, &hitPoint,
			MGS00_TEST_MODEL_COLLISION_MASK ) ;
		if( polygon != NULL ){
			test_model_correct_contact_y( links[ next ].radius, &corrected,
				worldMats, &line[ 0 ], &line[ 1 ], &hitPoint,
				&polygon->normal ) ;
			limited = test_model_apply_limited_correction( &links[ current ],
				&worldMats[ current ], &corrected, &line[ 1 ], current ) ;
			test_model_rebuild_children( worldMats, links, count,
				1U << ( current & 31 ) ) ;
		}else{
			line[ 0 ] = *( FVECTOR * )&worldMats[ current ].m[ 3 ][ 0 ] ;
			line[ 1 ] = *( FVECTOR * )&worldMats[ next ].m[ 3 ][ 0 ] ;
			if( MGS00_TestModelCollision( links[ next ].radius, &line[ 1 ],
				MGS00_TEST_MODEL_COLLISION_MASK ) ){
				test_model_collision_begin() ;
				sphereHit = MGS00_CollisionGetCachedHit( 0 ) ;
				hitPoint = sphereHit->point ;
				object = sphereHit->polygon ;
				test_model_correct_contact_y( links[ next ].radius,
					&corrected, worldMats, &line[ 0 ], &line[ 1 ],
					&hitPoint, &object->normal ) ;
				limited = test_model_apply_limited_correction(
					&links[ current ], &worldMats[ current ], &corrected,
					&line[ 1 ], current ) ;
				test_model_rebuild_children( worldMats, links, count,
					1U << ( current & 31 ) ) ;
			}
		}

		if( step != 0 && limited != 0 ){
			current = chain[ step - 1 ] ;
			next = chain[ step + 1 ] ;
			line[ 0 ] = *( FVECTOR * )&worldMats[ current ].m[ 3 ][ 0 ] ;
			line[ 1 ] = *( FVECTOR * )&worldMats[ next ].m[ 3 ][ 0 ] ;
			line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
			line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
			line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
			line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
			polygon = COL_LineCheck( line,
				&hitPoint, MGS00_TEST_MODEL_COLLISION_MASK ) ;
			if( polygon != NULL ){
				test_model_correct_contact_y( links[ next ].radius,
					&corrected, worldMats, &line[ 0 ], &line[ 1 ],
					&hitPoint, &polygon->normal ) ;
				limited = test_model_apply_limited_correction(
					&links[ current ], &worldMats[ current ], &corrected,
					&line[ 1 ], current ) ;
				test_model_rebuild_children( worldMats, links, count,
					1U << ( current & 31 ) ) ;
			}else{
				line[ 0 ] = *( FVECTOR * )&worldMats[ current ].m[ 3 ][ 0 ] ;
				line[ 1 ] = *( FVECTOR * )&worldMats[ next ].m[ 3 ][ 0 ] ;
				if( MGS00_TestModelCollision( links[ next ].radius, &line[ 1 ],
					MGS00_TEST_MODEL_COLLISION_MASK ) ){
					test_model_collision_begin() ;
					sphereHit = MGS00_CollisionGetCachedHit( 0 ) ;
					hitPoint = sphereHit->point ;
					object = sphereHit->polygon ;
					test_model_correct_contact_y( links[ next ].radius,
						&corrected, worldMats, &line[ 0 ], &line[ 1 ],
						&hitPoint, &object->normal ) ;
					limited = test_model_apply_limited_correction(
						&links[ current ], &worldMats[ current ],
						&corrected, &line[ 1 ], current ) ;
					test_model_rebuild_children( worldMats, links, count,
						1U << ( current & 31 ) ) ;
				}
			}
		}
	}
	return 0 ;
}

static int test_model_pass_collision( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count, int side )
{
	static int const chains[ 2 ][ 4 ] = {
		{ 5, 6, 7, 9 }, { 10, 11, 12, 14 }
	} ;
	MGS00_COLLISION_HIT *sphereHit ;
	COL_POLY *object ;
	COL_POLY *polygon ;
	FVECTOR line[ 3 ], hitPoint, corrected ;
	int const *chain ;
	int step, current, next, limited ;

	chain = chains[ side ] ;
	limited = 0 ;
	for( step = 0 ; step < 3 ; step++ ){
		current = chain[ step ] ;
		next = chain[ step + 1 ] ;
		line[ 0 ] = *( FVECTOR * )&worldMats[ current ].m[ 3 ][ 0 ] ;
		line[ 1 ] = *( FVECTOR * )&worldMats[ next ].m[ 3 ][ 0 ] ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		polygon = COL_LineCheck( line, &hitPoint,
			MGS00_TEST_MODEL_COLLISION_MASK ) ;
		if( polygon != NULL ){
			test_model_correct_contact_z( links[ next ].radius, &corrected,
				&worldMats[ 2 ], &line[ 0 ], &line[ 1 ], &hitPoint,
				&polygon->normal ) ;
			limited = test_model_apply_limited_correction( &links[ current ],
				&worldMats[ current ], &corrected, &line[ 1 ], current ) ;
			test_model_rebuild_children( worldMats, links, count,
				1U << ( current & 31 ) ) ;
		}else{
			line[ 0 ] = *( FVECTOR * )&worldMats[ current ].m[ 3 ][ 0 ] ;
			line[ 1 ] = *( FVECTOR * )&worldMats[ next ].m[ 3 ][ 0 ] ;
			if( MGS00_TestModelCollision( links[ next ].radius, &line[ 1 ],
				MGS00_TEST_MODEL_COLLISION_MASK ) ){
				test_model_collision_begin() ;
				sphereHit = MGS00_CollisionGetCachedHit( 0 ) ;
				hitPoint = sphereHit->point ;
				object = sphereHit->polygon ;
				test_model_correct_contact_z( links[ next ].radius,
					&corrected, &worldMats[ 2 ], &line[ 0 ], &line[ 1 ],
					&hitPoint, &object->normal ) ;
				limited = test_model_apply_limited_correction(
					&links[ current ], &worldMats[ current ], &corrected,
					&line[ 1 ], current ) ;
				test_model_rebuild_children( worldMats, links, count,
					1U << ( current & 31 ) ) ;
			}
		}

		if( step != 0 && limited != 0 ){
			current = chain[ step - 1 ] ;
			next = chain[ step + 1 ] ;
			line[ 0 ] = *( FVECTOR * )&worldMats[ current ].m[ 3 ][ 0 ] ;
			line[ 1 ] = *( FVECTOR * )&worldMats[ next ].m[ 3 ][ 0 ] ;
			line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
			line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
			line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
			line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
			polygon = COL_LineCheck( line,
				&hitPoint, MGS00_TEST_MODEL_COLLISION_MASK ) ;
			if( polygon != NULL ){
				test_model_correct_contact_z( links[ next ].radius,
					&corrected, &worldMats[ 2 ], &line[ 0 ], &line[ 1 ],
					&hitPoint, &polygon->normal ) ;
				limited = test_model_apply_limited_correction(
					&links[ current ], &worldMats[ current ], &corrected,
					&line[ 1 ], current ) ;
				test_model_rebuild_children( worldMats, links, count,
					1U << ( current & 31 ) ) ;
			}else{
				line[ 0 ] = *( FVECTOR * )&worldMats[ current ].m[ 3 ][ 0 ] ;
				line[ 1 ] = *( FVECTOR * )&worldMats[ next ].m[ 3 ][ 0 ] ;
				if( MGS00_TestModelCollision( links[ next ].radius, &line[ 1 ],
					MGS00_TEST_MODEL_COLLISION_MASK ) ){
					test_model_collision_begin() ;
					sphereHit = MGS00_CollisionGetCachedHit( 0 ) ;
					hitPoint = sphereHit->point ;
					object = sphereHit->polygon ;
					test_model_correct_contact_z( links[ next ].radius,
						&corrected, &worldMats[ 2 ], &line[ 0 ], &line[ 1 ],
						&hitPoint, &object->normal ) ;
					limited = test_model_apply_limited_correction(
						&links[ current ], &worldMats[ current ],
						&corrected, &line[ 1 ], current ) ;
					test_model_rebuild_children( worldMats, links, count,
						1U << ( current & 31 ) ) ;
				}
			}
		}
	}
	return 0 ;
}

static int TestModelGetResources( MGS00_TEST_MODEL_WORK *work, int type,
	u_int modelId, AN_MODEL *sourceModel, FVECTOR const *velocity,
	FVECTOR const *angularVelocity, float radius )
{
	static char const *const enableJoint[] = {
		"MESH_openhead", "MESH_neckU", "MESH_neckF", "MESH_LchestU",
		"MESH_LchestF", "MESH_RchestU", "MESH_RchestF",
		"MESH_LspineU", "MESH_LspineF", "MESH_RspineU",
		"MESH_RspineF", "MESH_waistU", "MESH_waistF", "MESH_LarmU",
		"MESH_LarmF", "MESH_RarmU", "MESH_RarmF", "MESH_LthighU",
		"MESH_LthighF", "MESH_RthighU", "MESH_RthighF",
		"MESH_RarmBLD", "MESH_LarmBLD", "MESH_headBLD", "MESH_inside"
	} ;
	MGS00_TEST_MODEL_TEMPLATE const *config ;
	MGS00_TEST_MODEL_LINK *link ;
	AN_SKELETON *skeleton, *parent ;
	AN_MODEL *model ;
	FMATRIX inverse, relative, matrix ;
	FVECTOR first, second ;
	u_int resource ;
	AN_MODEL_RESOURCE *fileData ;
	int i ;

	( void )type ;
	work->radius = radius ;
	work->reserved98 = 0 ;
	work->links = NULL ;
	work->model = NULL ;
	work->selectedLink = 0 ;
	work->flags = 0 ;
	work->velocity = *velocity ;
	work->angularVelocity = *angularVelocity ;

	resource = modelId & FS_RESID_MASK ;
	fileData = AN_GetModelResource(
		FS_RESID_KEY( FS_RESID_MODEL_A, resource ) );
	if( fileData == NULL ){
		DBG_Printf( "ERR NO MODEL MDC DATA<%d>\n", modelId ) ;
		fileData = AN_GetModelResource(
			FS_RESID_KEY( FS_RESID_MODEL_B, resource ) );
		if( fileData == NULL ){
			DBG_Printf( "ERR NO MODEL MDB DATA<%d>\n", modelId ) ;
		}
	}
	model = fileData != NULL ? AN_CreateModel( fileData, 0 ) : NULL ;
	if( model != NULL ) AN_SetFrame( model, 0 ) ;
	work->model = model ;
	if( model == NULL ) return -1 ;

	model->local = sourceModel->local ;
	model->light = sourceModel->light ;
	work->linkCount = model->matrixCount ;
	if( ( u_int )work->linkCount > NELEMS( TestModelJointTemplates ) ) return -1 ;
	model->fade = 0xff ;
	for( i = 0 ; i < ( int )NELEMS( enableJoint ) ; i++ ){
		AN_EnableJoint( model, STR_Strcode(
			( u_char const * )enableJoint[ i ] ) ) ;
	}

	work->links = ( MGS00_TEST_MODEL_LINK * )MEM_Alloc(
		work->linkCount * MGS00_TEST_MODEL_LINK_SIZE, 2, 0x10 ) ;
	if( work->links == NULL ) return -1 ;
	config = TestModelJointTemplates ;
	skeleton = model->skeleton ;
	for( i = 0 ; i < work->linkCount ; i++, config++, skeleton++ ){
		link = &work->links[ i ] ;
		model->worldMats[ i ] = sourceModel->worldMats[ i ] ;
		link->flags = 0 ;
		link->offset.vx = 0.0F ;
		link->offset.vy = 0.0F ;
		link->offset.vz = 0.0F ;
		link->offset.vw = 1.0F ;
		link->acceleration.vx = 0.0F ;
		link->acceleration.vy = 0.0F ;
		link->acceleration.vz = 0.0F ;
		link->acceleration.vw = 0.0F ;
		MT_MatrixToQuat( &link->orientation, &model->worldMats[ i ] ) ;
		if( skeleton->parentIndex >= 0 ){
			parent = &model->skeleton[ skeleton->parentIndex ] ;
			link->offset.vx = skeleton->boundOffset.vx - parent->boundOffset.vx ;
			link->offset.vy = skeleton->boundOffset.vy - parent->boundOffset.vy ;
			link->offset.vz = skeleton->boundOffset.vz - parent->boundOffset.vz ;
			link->offset.vw = 1.0F ;
			MT_InversMatrix( &inverse,
				&model->worldMats[ skeleton->parentIndex ] ) ;
			test_model_mul_matrix( &relative, &inverse,
				&model->worldMats[ i ] ) ;
			MT_MatrixToQuat( &link->orientation, &relative ) ;
		}else{
			link->orientation.vx = 0.0F ;
			link->orientation.vy = 0.0F ;
			link->orientation.vz = 0.0F ;
			link->orientation.vw = 1.0F ;
			link->acceleration.vw = 1.0F ;
		}
		link->radius = config->radius ;
		link->parentIndex = ( short )skeleton->parentIndex ;
		link->jointClass = config->jointClass ;
		link->angleMax = config->angleMax ;
		link->angleMin = config->angleMin ;
		link->origin = config->origin ;
		link->origin.vx *= 8.0F ;
		link->origin.vy *= 8.0F ;
		link->origin.vz *= 8.0F ;
		link->origin.vw *= 8.0F ;
		link->origin.vw = 1.0F ;

		MT_UnitMatrix( &matrix ) ;
		MT_RotMatrixZ( &matrix, &matrix, config->angleMax.vz ) ;
		MT_RotMatrixX( &matrix, &matrix, config->angleMax.vx ) ;
		MT_RotMatrixY( &matrix, &matrix, config->angleMax.vy ) ;
		MT_InversMatrix( &inverse, &matrix ) ;
		MGS00_TestModelMatrixToEuler( &first, &inverse ) ;
		MT_UnitMatrix( &matrix ) ;
		MT_RotMatrixZ( &matrix, &matrix, config->angleMin.vz ) ;
		MT_RotMatrixX( &matrix, &matrix, config->angleMin.vx ) ;
		MT_RotMatrixY( &matrix, &matrix, config->angleMin.vy ) ;
		MT_InversMatrix( &inverse, &matrix ) ;
		MGS00_TestModelMatrixToEuler( &second, &inverse ) ;
		link->boundUpper.vx = first.vx < second.vx ? second.vx : first.vx ;
		link->boundUpper.vy = first.vy < second.vy ? second.vy : first.vy ;
		link->boundUpper.vz = first.vz < second.vz ? second.vz : first.vz ;
		link->boundUpper.vw = 0.0F ;
		link->boundLower.vx = first.vx < second.vx ? first.vx : second.vx ;
		link->boundLower.vy = first.vy < second.vy ? first.vy : second.vy ;
		link->boundLower.vz = first.vz < second.vz ? first.vz : second.vz ;
		link->boundLower.vw = 0.0F ;
	}
	work->position = *( FVECTOR * )&model->worldMats[
		work->selectedLink ].m[ 3 ][ 0 ] ;
	MT_MatrixToQuat( &work->orientation,
		&model->worldMats[ work->selectedLink ] ) ;
	return 0 ;
}

static void TestModelReleaseResources(
	MGS00_TEST_MODEL_WORK *work )
{
	if( work->model != NULL ){
		AN_RefreshFrame( work->model ) ;
		AN_DestroyModel( work->model ) ;
	}
	if( work->links != NULL ) MEM_Free( work->links ) ;
}

static int TestModelSolveLinks( MGS00_TEST_MODEL_WORK *work,
	FMATRIX const *rootMatrix, int selected )
{
	MGS00_TEST_MODEL_LINK *link ;
	FMATRIX *world, *parent ;
	FMATRIX local, combined ;
	FVECTOR gravity, correction, angles, direction, perpendicular ;
	float projection ;
	int i ;

	gravity.vx = 0.0F ;
	gravity.vy = MGS00_TEST_MODEL_GRAVITY ;
	gravity.vz = 0.0F ;
	gravity.vw = 0.0F ;
	world = work->model->worldMats ;
	world[ selected ] = *rootMatrix ;
	work->links[ selected ].acceleration.vx = 0.0F ;
	work->links[ selected ].acceleration.vy = 0.0F ;
	work->links[ selected ].acceleration.vz = 0.0F ;
	work->links[ selected ].acceleration.vw = 0.0F ;

	for( i = 1 ; i < work->linkCount ; i++ ){
		link = &work->links[ i ] ;
		if( ( link->flags & MGS00_TEST_MODEL_LINK_IMMOBILE ) == 0 ){
			parent = &world[ link->parentIndex ] ;
			MT_QuatToMatrix( &local, &link->orientation ) ;
			*( FVECTOR * )&local.m[ 3 ][ 0 ] = link->offset ;
			test_model_mul_matrix( &combined, parent, &local ) ;
			( ( FVECTOR * )&combined.m[ 3 ][ 0 ] )->vx +=
				link->acceleration.vx ;
			( ( FVECTOR * )&combined.m[ 3 ][ 0 ] )->vy +=
				link->acceleration.vy ;
			( ( FVECTOR * )&combined.m[ 3 ][ 0 ] )->vz +=
				link->acceleration.vz ;
			( ( FVECTOR * )&combined.m[ 3 ][ 0 ] )->vw +=
				link->acceleration.vw ;

			test_model_align_quat( &correction, &world[ i ],
				&combined, &link->origin ) ;
			MT_QuatFromVectors( &link->orientation,
				&link->orientation, &correction ) ;
			MGS00_QuatToEuler( &angles, &link->orientation ) ;
			if( angles.vx > link->angleMax.vx ) angles.vx = link->angleMax.vx ;
			if( angles.vx < link->angleMin.vx ) angles.vx = link->angleMin.vx ;
			if( angles.vy > link->angleMax.vy ) angles.vy = link->angleMax.vy ;
			if( angles.vy < link->angleMin.vy ) angles.vy = link->angleMin.vy ;
			if( angles.vz > link->angleMax.vz ) angles.vz = link->angleMax.vz ;
			if( angles.vz < link->angleMin.vz ) angles.vz = link->angleMin.vz ;
			MGS00_EulerToQuat( &link->orientation, &angles ) ;

			MT_QuatToMatrix( &local, &link->orientation ) ;
			*( FVECTOR * )&local.m[ 3 ][ 0 ] = link->offset ;
			test_model_mul_matrix( &world[ i ], parent, &local ) ;
			direction.vx = parent->m[ 3 ][ 0 ] - world[ i ].m[ 3 ][ 0 ] ;
			direction.vy = parent->m[ 3 ][ 1 ] - world[ i ].m[ 3 ][ 1 ] ;
			direction.vz = parent->m[ 3 ][ 2 ] - world[ i ].m[ 3 ][ 2 ] ;
			direction.vw = parent->m[ 3 ][ 3 ] - world[ i ].m[ 3 ][ 3 ] ;
			test_model_normalize( &direction ) ;
			projection = -test_model_dot( &direction, &gravity ) ;
			perpendicular.vx = gravity.vx - direction.vx * projection ;
			perpendicular.vy = gravity.vy - direction.vy * projection ;
			perpendicular.vz = gravity.vz - direction.vz * projection ;
			perpendicular.vw = gravity.vw - direction.vw * projection ;
			link->acceleration.vx *= MGS00_TEST_MODEL_DAMPING ;
			link->acceleration.vy *= MGS00_TEST_MODEL_DAMPING ;
			link->acceleration.vz *= MGS00_TEST_MODEL_DAMPING ;
			link->acceleration.vw *= MGS00_TEST_MODEL_DAMPING ;
			perpendicular.vy = -perpendicular.vy ;
			link->acceleration.vx += perpendicular.vx ;
			link->acceleration.vy += perpendicular.vy ;
			link->acceleration.vz += perpendicular.vz ;
			link->acceleration.vw += perpendicular.vw ;
		}
		link->flags &= ~MGS00_TEST_MODEL_LINK_IMMOBILE ;
	}
	return 0 ;
}

static void TestModelAct(
	void *actorContext )
{
	MGS00_TEST_MODEL_WORK *work = actorContext ;

	MGS00_COLLISION_HIT *hit ;
	COL_POLY *object ;
	FVECTOR up, identityQuat, push, axisAngle, normal, angles ;
	FMATRIX matrix ;
	float speedSq ;

	if( work->flags & MGS00_TEST_MODEL_FLAG_DISABLE ) return ;
	if( ( work->flags & MGS00_TEST_MODEL_FLAG_SLEEP ) == 0 ){
		work->position.vx += work->velocity.vx ;
		work->position.vy += work->velocity.vy ;
		work->position.vz += work->velocity.vz ;
		work->position.vw += work->velocity.vw ;
		work->velocity.vy += MGS00_TEST_MODEL_GRAVITY ;
		work->velocity.vx *= MGS00_TEST_MODEL_DAMPING ;
		work->velocity.vy *= MGS00_TEST_MODEL_DAMPING ;
		work->velocity.vz *= MGS00_TEST_MODEL_DAMPING ;
		work->velocity.vw *= MGS00_TEST_MODEL_DAMPING ;
		MT_QuatFromVectors( &work->orientation, &work->orientation,
			&work->angularVelocity ) ;
	}
	if( MGS00_TestModelCollision( work->radius, &work->position,
	    MGS00_TEST_MODEL_COLLISION_MASK ) ){
		up.vx = 0.0F ;
		up.vy = 1.0F ;
		up.vz = 0.0F ;
		up.vw = 0.0F ;
		identityQuat.vx = 0.0F ;
		identityQuat.vy = 0.0F ;
		identityQuat.vz = 0.0F ;
		identityQuat.vw = 1.0F ;
		MGS00_CollisionGetAuxPush( &push ) ;
		push.vw = 0.0F ;
		test_model_collision_begin() ;
		hit = MGS00_CollisionGetCachedHit( 0 ) ;
		work->position.vx += push.vx ;
		work->position.vy += push.vy ;
		work->position.vz += push.vz ;
		work->position.vw += push.vw ;
		object = hit->polygon ;
		normal = object->normal ;
		axisAngle = normal ;
		axisAngle.vw = MGS00_FEEDBACK_PI ;
		MGS00_QuatSetValue( &axisAngle, &axisAngle ) ;
		MT_QuatToMatrix( &matrix, &axisAngle ) ;
		test_model_transform( &work->velocity, &matrix, &work->velocity ) ;

		if( test_model_dot( &normal,
		    ( FVECTOR const * )&work->model->local.m[ 2 ][ 0 ] ) <= 0.0F ){
			normal.vx = -normal.vx ;
			normal.vy = -normal.vy ;
			normal.vz = -normal.vz ;
			normal.vw = -normal.vw ;
		}
		MGS00_QuatBetween( &normal,
			( FVECTOR const * )&work->model->local.m[ 2 ][ 0 ], &normal ) ;
		MGS00_QuatToAxisAngle( &angles, &normal ) ;
		angles.vw *= 0.4F ;
		MGS00_QuatSetValue( &normal, &angles ) ;
		MT_QuatFromVectors( &work->orientation, &normal,
			&work->orientation ) ;
		MT_QuatSlerp( 0.8F, &work->angularVelocity,
			&work->angularVelocity, &identityQuat ) ;
		MT_QuatNormalize( &work->angularVelocity, &work->angularVelocity ) ;
		work->velocity.vx *= MGS00_TEST_MODEL_RESTITUTION ;
		work->velocity.vy *= MGS00_TEST_MODEL_RESTITUTION ;
		work->velocity.vz *= MGS00_TEST_MODEL_RESTITUTION ;
		work->velocity.vw *= MGS00_TEST_MODEL_RESTITUTION ;
		speedSq = test_model_dot( &work->velocity, &work->velocity ) ;
		if( speedSq < MGS00_TEST_MODEL_STOP_SPEED_SQ &&
		    test_model_dot( &object->normal, &up ) > 0.5F ){
			work->flags |= MGS00_TEST_MODEL_FLAG_SLEEP |
				MGS00_TEST_MODEL_FLAG_DISABLE ;
		}
	}

	MT_QuatToMatrix( &matrix, &work->orientation ) ;
	*( FVECTOR * )&matrix.m[ 3 ][ 0 ] = work->position ;
	TestModelSolveLinks( work, &matrix, work->selectedLink ) ;
	MGS00_TestModelBuildMatrices( work->model->worldMats, work->links,
		work->selectedLink, work->linkCount ) ;
	work->model->local = work->model->worldMats[ 0 ] ;
	work->position = *( FVECTOR * )&work->model->worldMats[
		work->selectedLink ].m[ 3 ][ 0 ] ;
	MT_MatrixToQuat( &work->orientation,
		&work->model->worldMats[ work->selectedLink ] ) ;
}

static void TestModelDie( void *actorContext,
	u_long flags )
{
	MGS00_TEST_MODEL_WORK *work = actorContext ;

	work->actor.vtable = &TestModelVtable ;
	TestModelReleaseResources( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
	    ( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

u_long MGS00_FrameFeedbackTestModel( int type, u_int modelId,
	AN_MODEL *sourceModel, FVECTOR const *velocity,
	FVECTOR const *angularVelocity, float radius )
{
	MGS00_TEST_MODEL_WORK *work ;
	u_long handle ;

	work = ( MGS00_TEST_MODEL_WORK * )MEM_Alloc(
		MGS00_TEST_MODEL_WORK_SIZE, 2, 0x10 ) ;
	if( work != NULL ){
		TestModelConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, MGS00_TEST_MODEL_ACTOR_KIND,
		MGS00_TEST_MODEL_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( TestModelGetResources( work, type, modelId, sourceModel,
	    velocity, angularVelocity, radius ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void test_model_set_link_bounds( MGS00_TEST_MODEL_LINK *link,
	MGS00_TEST_MODEL_TEMPLATE const *config )
{
	FMATRIX matrix, inverse ;
	FVECTOR first, second ;

	MT_UnitMatrix( &matrix ) ;
	MT_RotMatrixZ( &matrix, &matrix, config->angleMax.vz ) ;
	MT_RotMatrixX( &matrix, &matrix, config->angleMax.vx ) ;
	MT_RotMatrixY( &matrix, &matrix, config->angleMax.vy ) ;
	MT_InversMatrix( &inverse, &matrix ) ;
	MGS00_TestModelMatrixToEuler( &first, &inverse ) ;
	MT_UnitMatrix( &matrix ) ;
	MT_RotMatrixZ( &matrix, &matrix, config->angleMin.vz ) ;
	MT_RotMatrixX( &matrix, &matrix, config->angleMin.vx ) ;
	MT_RotMatrixY( &matrix, &matrix, config->angleMin.vy ) ;
	MT_InversMatrix( &inverse, &matrix ) ;
	MGS00_TestModelMatrixToEuler( &second, &inverse ) ;
	link->boundUpper.vx = first.vx < second.vx ? second.vx : first.vx ;
	link->boundUpper.vy = first.vy < second.vy ? second.vy : first.vy ;
	link->boundUpper.vz = first.vz < second.vz ? second.vz : first.vz ;
	link->boundUpper.vw = 0.0F ;
	link->boundLower.vx = first.vx < second.vx ? first.vx : second.vx ;
	link->boundLower.vy = first.vy < second.vy ? first.vy : second.vy ;
	link->boundLower.vz = first.vz < second.vz ? first.vz : second.vz ;
	link->boundLower.vw = 0.0F ;
}

static void TestPairReleaseResources( MGS00_TEST_PAIR_WORK *work )

{
	int side ;

	if( GS_Environment( "GS_TRACE_PAIR" ) != NULL )
		fprintf( stderr, "[pair-release] frame=%u actor=%x\n",
			ACT_FrameCount, ( u_int )work->actor.handle ) ;
	for( side = 0 ; side < 2 ; side++ ){
		if( work->model[ side ] != NULL ){
			AN_RefreshFrame( work->model[ side ] ) ;
			AN_DestroyModel( work->model[ side ] ) ;
		}
	}
	if( work->links[ 0 ] != NULL ) MEM_Free( work->links[ 0 ] ) ;
}

static long TestPairSignal( void *actor, int signal, ACT_SIGNAL_VALUE value )

{
	MGS00_TEST_PAIR_WORK *work ;

	( void )value ;
	work = ( MGS00_TEST_PAIR_WORK * )actor ;
	if( signal == 0 ){
		work->signalCount++ ;
		if( work->signalCount == 2 ) ACT_DestroyNode( &work->actor ) ;
	}
	return 0 ;
}

static void test_pair_align_quat( FVECTOR *out, FMATRIX const *reference,
	FMATRIX const *rotation, FVECTOR const *direction )
{
	FMATRIX inverse ;
	FVECTOR transformed, original ;

	MT_InversMatrix( &inverse, rotation ) ;
	test_model_transform( &transformed, reference, direction ) ;
	test_model_transform( &transformed, &inverse, &transformed ) ;
	original = *direction ;
	test_model_normalize( &transformed ) ;
	test_model_normalize( &original ) ;
	MGS00_QuatBetween( out, &original, &transformed ) ;
}

static int TestPairSolveLinks( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count, FMATRIX const *rootMatrix,
	int selected, u_int activeMask )
{
	MGS00_TEST_MODEL_LINK *link ;
	FMATRIX *parent ;
	FMATRIX local, combined ;
	FVECTOR gravity, correction, angles, direction, perpendicular ;
	float projection ;
	int i ;

	gravity.vx = 0.0F ;
	gravity.vy = MGS00_TEST_MODEL_GRAVITY ;
	gravity.vz = 0.0F ;
	gravity.vw = 0.0F ;
	worldMats[ selected ] = *rootMatrix ;
	links[ selected ].acceleration.vx = 0.0F ;
	links[ selected ].acceleration.vy = 0.0F ;
	links[ selected ].acceleration.vz = 0.0F ;
	links[ selected ].acceleration.vw = 0.0F ;
	links[ selected ].flags &= ~MGS00_TEST_MODEL_LINK_IMMOBILE ;
	for( i = 1 ; i < count ; i++ ){
		link = &links[ i ] ;
		if( ( link->flags & MGS00_TEST_MODEL_LINK_IMMOBILE ) == 0 &&
		    ( activeMask & ( 1U << ( i & 31 ) ) ) != 0 ){
			parent = &worldMats[ link->parentIndex ] ;
			MT_QuatToMatrix( &local, &link->orientation ) ;
			*( FVECTOR * )&local.m[ 3 ][ 0 ] = link->offset ;
			test_model_mul_matrix( &combined, parent, &local ) ;
			( ( FVECTOR * )&combined.m[ 3 ][ 0 ] )->vx +=
				link->acceleration.vx ;
			( ( FVECTOR * )&combined.m[ 3 ][ 0 ] )->vy +=
				link->acceleration.vy ;
			( ( FVECTOR * )&combined.m[ 3 ][ 0 ] )->vz +=
				link->acceleration.vz ;
			( ( FVECTOR * )&combined.m[ 3 ][ 0 ] )->vw +=
				link->acceleration.vw ;
			test_pair_align_quat( &correction, &worldMats[ i ],
				&combined, &link->origin ) ;
			MT_QuatFromVectors( &link->orientation,
				&link->orientation, &correction ) ;
			MGS00_QuatToEuler( &angles, &link->orientation ) ;
			if( angles.vx > link->angleMax.vx ) angles.vx = link->angleMax.vx ;
			if( angles.vx < link->angleMin.vx ) angles.vx = link->angleMin.vx ;
			if( angles.vy > link->angleMax.vy ) angles.vy = link->angleMax.vy ;
			if( angles.vy < link->angleMin.vy ) angles.vy = link->angleMin.vy ;
			if( angles.vz > link->angleMax.vz ) angles.vz = link->angleMax.vz ;
			if( angles.vz < link->angleMin.vz ) angles.vz = link->angleMin.vz ;
			MGS00_EulerToQuat( &link->orientation, &angles ) ;
			MT_QuatToMatrix( &local, &link->orientation ) ;
			*( FVECTOR * )&local.m[ 3 ][ 0 ] = link->offset ;
			test_model_mul_matrix( &worldMats[ i ], parent, &local ) ;
			direction.vx = parent->m[ 3 ][ 0 ] - worldMats[ i ].m[ 3 ][ 0 ] ;
			direction.vy = parent->m[ 3 ][ 1 ] - worldMats[ i ].m[ 3 ][ 1 ] ;
			direction.vz = parent->m[ 3 ][ 2 ] - worldMats[ i ].m[ 3 ][ 2 ] ;
			direction.vw = parent->m[ 3 ][ 3 ] - worldMats[ i ].m[ 3 ][ 3 ] ;
			test_model_normalize( &direction ) ;
			projection = -test_model_dot( &direction, &gravity ) ;
			perpendicular.vx = gravity.vx - direction.vx * projection ;
			perpendicular.vy = gravity.vy - direction.vy * projection ;
			perpendicular.vz = gravity.vz - direction.vz * projection ;
			perpendicular.vw = gravity.vw - direction.vw * projection ;
			link->acceleration.vx *= MGS00_TEST_MODEL_DAMPING ;
			link->acceleration.vy *= MGS00_TEST_MODEL_DAMPING ;
			link->acceleration.vz *= MGS00_TEST_MODEL_DAMPING ;
			link->acceleration.vw *= MGS00_TEST_MODEL_DAMPING ;
			perpendicular.vy = -perpendicular.vy ;
			link->acceleration.vx += perpendicular.vx ;
			link->acceleration.vy += perpendicular.vy ;
			link->acceleration.vz += perpendicular.vz ;
			link->acceleration.vw += perpendicular.vw ;
		}
		link->flags &= ~MGS00_TEST_MODEL_LINK_IMMOBILE ;
	}
	return 0 ;
}

static void test_pair_pass_0( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count )
{
	test_model_pass_base( worldMats, links, count ) ;
	test_model_pass_constraint( worldMats, links, count, 0 ) ;
	test_model_pass_collision( worldMats, links, count, 0 ) ;
}

static void test_pair_pass_1( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count )
{
	test_model_pass_base( worldMats, links, count ) ;
	test_model_pass_constraint( worldMats, links, count, 1 ) ;
	test_model_pass_collision( worldMats, links, count, 1 ) ;
}

static void test_pair_finish_model( MGS00_TEST_PAIR_WORK *work, int side )
{
	u_long child ;
	u_int modelId, textureId ;

	modelId = STR_Strcode( ( u_char const * )"police_test01" ) ;
	textureId = STR_Strcode( ( u_char const * )"ash02_alpx2" ) ;
	child = MGS00_NewModelAsh( work->model[ side ], modelId,
		textureId, 0x202020 ) ;
	ACT_AddChildActor( work->actor.handle, child ) ;
}

static void test_pair_collide_side( MGS00_TEST_PAIR_WORK *work, int side )
{
	static u_int const sleepFlag[ 2 ] = {
		MGS00_TEST_PAIR_SLEEP_0, MGS00_TEST_PAIR_SLEEP_1
	} ;
	static u_int const disableFlag[ 2 ] = {
		MGS00_TEST_PAIR_DISABLE_0, MGS00_TEST_PAIR_DISABLE_1
	} ;
	MGS00_COLLISION_HIT *hit ;
	COL_POLY *object ;
	FVECTOR up, identityQuat, push, normal, axisAngle, angles ;
	FMATRIX matrix ;
	float speedSq ;

	if( work->flags & disableFlag[ side ] ) return ;
	if( ( work->flags & sleepFlag[ side ] ) == 0 ){
		work->position[ side ].vx += work->velocity[ side ].vx ;
		work->position[ side ].vy += work->velocity[ side ].vy ;
		work->position[ side ].vz += work->velocity[ side ].vz ;
		work->position[ side ].vw += work->velocity[ side ].vw ;
		work->velocity[ side ].vy += MGS00_TEST_MODEL_GRAVITY ;
		work->velocity[ side ].vx *= MGS00_TEST_MODEL_DAMPING ;
		work->velocity[ side ].vy *= MGS00_TEST_MODEL_DAMPING ;
		work->velocity[ side ].vz *= MGS00_TEST_MODEL_DAMPING ;
		work->velocity[ side ].vw *= MGS00_TEST_MODEL_DAMPING ;
		MT_QuatFromVectors( &work->orientation[ side ],
			&work->orientation[ side ], &work->angularVelocity[ side ] ) ;
	}
	if( !MGS00_TestModelCollision( 200.0F, &work->position[ side ],
	    MGS00_TEST_MODEL_COLLISION_MASK ) ) return ;
	up.vx = 0.0F ; up.vy = 1.0F ; up.vz = 0.0F ; up.vw = 0.0F ;
	identityQuat.vx = 0.0F ; identityQuat.vy = 0.0F ;
	identityQuat.vz = 0.0F ; identityQuat.vw = 1.0F ;
	MGS00_CollisionGetAuxPush( &push ) ;
	push.vw = 0.0F ;
	test_model_collision_begin() ;
	hit = MGS00_CollisionGetCachedHit( 0 ) ;
	work->position[ side ].vx += push.vx ;
	work->position[ side ].vy += push.vy ;
	work->position[ side ].vz += push.vz ;
	object = hit->polygon ;
	normal = object->normal ;
	axisAngle = normal ;
	axisAngle.vw = MGS00_FEEDBACK_PI ;
	MGS00_QuatSetValue( &axisAngle, &axisAngle ) ;
	MT_QuatToMatrix( &matrix, &axisAngle ) ;
	test_model_transform( &work->velocity[ side ], &matrix,
		&work->velocity[ side ] ) ;
	if( test_model_dot( &normal,
	    ( FVECTOR const * )&work->model[ side ]->local.m[ 2 ][ 0 ] ) <= 0.0F ){
		normal.vx = -normal.vx ; normal.vy = -normal.vy ;
		normal.vz = -normal.vz ; normal.vw = -normal.vw ;
	}
	MGS00_QuatBetween( &normal,
		( FVECTOR const * )&work->model[ side ]->local.m[ 2 ][ 0 ], &normal ) ;
	MGS00_QuatToAxisAngle( &angles, &normal ) ;
	angles.vw *= 0.4F ;
	MGS00_QuatSetValue( &normal, &angles ) ;
	MT_QuatFromVectors( &work->orientation[ side ], &normal,
		&work->orientation[ side ] ) ;
	MT_QuatSlerp( 0.8F, &work->angularVelocity[ side ],
		&work->angularVelocity[ side ], &identityQuat ) ;
	MT_QuatNormalize( &work->angularVelocity[ side ],
		&work->angularVelocity[ side ] ) ;
	work->velocity[ side ].vx *= MGS00_TEST_MODEL_RESTITUTION ;
	work->velocity[ side ].vy *= MGS00_TEST_MODEL_RESTITUTION ;
	work->velocity[ side ].vz *= MGS00_TEST_MODEL_RESTITUTION ;
	work->velocity[ side ].vw *= MGS00_TEST_MODEL_RESTITUTION ;
	if( work->collisionObject[ side ] != hit->polygon ){
		work->collisionObject[ side ] = hit->polygon ;
		SD_Play3DObject( 0x1610a1, NULL, NULL,
			&work->position[ side ], NULL ) ;
	}
	speedSq = test_model_dot( &work->velocity[ side ],
		&work->velocity[ side ] ) ;
	if( speedSq < MGS00_TEST_MODEL_STOP_SPEED_SQ &&
	    test_model_dot( &object->normal, &up ) > 0.5F ){
		work->flags |= sleepFlag[ side ] | disableFlag[ side ] ;
	}
}

static void TestPairAct( void *actorContext )
{
	MGS00_TEST_PAIR_WORK *work = actorContext ;

	static u_int const activeMask[ 2 ] = { 0x000f83ff, 0x0078fc1f } ;
	FMATRIX root[ 2 ] ;
	FVECTOR line[ 3 ], hitPoint ;
	void *polygon ;
	u_long child ;
	u_int side, joint ;
	float direction ;

	if( GS_Environment( "GS_TRACE_PAIR" ) != NULL && ACT_FrameCount % 60 == 0 ){
		for( side = 0 ; side < 2 ; side++ ){
			int matrixIndex, component, nonfinite = 0 ;
			for( matrixIndex = 0 ; matrixIndex < work->linkCount ; matrixIndex++ ){
				float const *values = ( float const * )&work->model[ side ]->worldMats[ matrixIndex ] ;
				for( component = 0 ; component < 16 ; component++ )
					if( !isfinite( values[ component ] ) ) nonfinite++ ;
			}
			fprintf( stderr, "[pair] frame=%u actor=%x side=%u flags=%x finish=%d "
				"pos=(%.7g,%.7g,%.7g) vel=(%.7g,%.7g,%.7g) nonfinite=%d\n",
				ACT_FrameCount, ( u_int )work->actor.handle, side, work->flags,
				work->finishTimer, work->position[ side ].vx,
				work->position[ side ].vy, work->position[ side ].vz,
				work->velocity[ side ].vx, work->velocity[ side ].vy,
				work->velocity[ side ].vz, nonfinite ) ;
			for( joint = 0 ; GS_Environment( "GS_TRACE_PAIR_BONES" ) != NULL &&
				joint < ( u_int )work->linkCount ; joint++ ){
				FMATRIX const *bone = &work->model[ side ]->worldMats[ joint ] ;
				fprintf( stderr, "[pair-bone] frame=%u side=%u joint=%u parent=%d "
					"active=%u pos=(%.7g,%.7g,%.7g)\n", ACT_FrameCount, side,
					joint, work->links[ side ][ joint ].parentIndex,
					( activeMask[ side ] >> joint ) & 1U,
					bone->m[ 3 ][ 0 ], bone->m[ 3 ][ 1 ], bone->m[ 3 ][ 2 ] ) ;
			}
		}
	}
	if( ( work->flags & MGS00_TEST_PAIR_FINISHED ) ==
	    MGS00_TEST_PAIR_FINISHED ){
		work->finishTimer++ ;
		if( work->finishTimer == 600 ){
			test_pair_finish_model( work, 0 ) ;
			test_pair_finish_model( work, 1 ) ;
		}
		return ;
	}
	for( side = 0 ; side < 2 ; side++ ) test_pair_collide_side( work, side ) ;
	for( side = 0 ; side < 2 ; side++ ){
		MT_QuatToMatrix( &root[ side ], &work->orientation[ side ] ) ;
		*( FVECTOR * )&root[ side ].m[ 3 ][ 0 ] = work->position[ side ] ;
		TestPairSolveLinks( work->model[ side ]->worldMats,
			work->links[ side ], work->linkCount, &root[ side ], 0,
			activeMask[ side ] ) ;
		work->model[ side ]->local = root[ side ] ;
		if( side == 0 ){
			test_pair_pass_0( work->model[ side ]->worldMats,
				work->links[ side ], work->linkCount ) ;
		}else{
			test_pair_pass_1( work->model[ side ]->worldMats,
				work->links[ side ], work->linkCount ) ;
		}
	}
	if( ( feedback_random() >> 16 & 1U ) == 0 ){
		side = feedback_random() >> 16 & 1U ;
		joint = ( feedback_random() >> 16 ) % 5 ;
		direction = side == 0 ? -80.0F : 80.0F ;
		child = MGS00_NewJointBurst( direction,
			( FVECTOR * )&work->model[ side ]->worldMats[ joint ].m[ 3 ][ 0 ],
			( FVECTOR * )&work->model[ side ]->worldMats[ joint ].m[ 0 ][ 0 ],
			1 ) ;
		ACT_AddChildActor( work->actor.handle, child ) ;
	}
	if( ( feedback_random() >> 16 ) % 3 != 0 ){
		joint = ( feedback_random() >> 16 ) % 5 ;
		side = feedback_random() >> 16 & 1U ;
		direction = side == 0 ? -800.0F : 800.0F ;
		line[ 0 ] = *( FVECTOR * )&work->model[ side ]->worldMats[
			joint ].m[ 0 ][ 0 ] ;
		feedback_scale( &line[ 0 ], direction ) ;
		line[ 0 ].vx += work->model[ side ]->worldMats[ joint ].m[ 3 ][ 0 ] ;
		line[ 0 ].vy += work->model[ side ]->worldMats[ joint ].m[ 3 ][ 1 ] ;
		line[ 0 ].vz += work->model[ side ]->worldMats[ joint ].m[ 3 ][ 2 ] ;
		line[ 0 ].vy -= 1000.0F ;
		line[ 1 ] = *( FVECTOR * )&work->model[ side ]->worldMats[
			joint ].m[ 3 ][ 0 ] ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		polygon = ( void * )COL_LineCheck( line, &hitPoint, 0 ) ;
		if( polygon != NULL ){
			MGS00_NewBloodImpact( 300.0F, &hitPoint, polygon, 30, 1,
				STR_Strcode( ( u_char const * )"blood_03_alp" ) ) ;
		}
	}
	if( work->soundTimer >= 0 ){
		work->soundTimer++ ;
		if( work->soundTimer > 24 ){
			for( side = 0 ; side < 2 ; side++ ){
				SD_Play3DObject( 0x1210ef, NULL, NULL,
					( FVECTOR * )&work->model[ side ]->worldMats[ 0 ].m[ 3 ][ 0 ],
					NULL ) ;
			}
			work->soundTimer = -1 ;
		}
	}
}

static void TestPairDie( void *actorContext, u_long flags ) ;

static ACT_VTABLE const TestPairVtable = {
	.destroy = TestPairDie,
	.update = TestPairAct
} ;

static void TestPairConstruct( MGS00_TEST_PAIR_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &TestPairVtable ;
}

static void TestPairDie( void *actorContext,
	u_long flags )
{
	MGS00_TEST_PAIR_WORK *work = actorContext ;

	work->actor.vtable = &TestPairVtable ;
	TestPairReleaseResources( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
	    ( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

static int TestPairGetResources( MGS00_TEST_PAIR_WORK *work, int type,
	AN_MODEL *sourceModel, u_int flags, FVECTOR const *velocity,
	FVECTOR const *angularVelocity )
{
	static char const *const closedHead[] = {
		"MESH_Ropenhead", "MESH_Lopenhead",
		"MESH_RDopenhead", "MESH_LDopenhead"
	} ;
	static char const *const openHead[] = {
		"MESH_Rhead", "MESH_Lhead", "MESH_RDhead", "MESH_LDhead"
	} ;
	static char const *const rightHalf[] = {
		"MESH_Rleg", "MESH_Rbody", "MESH_Ropenhead", "MESH_Rhead",
		"MESH_RDhead", "MESH_RDopenhead", "MESH_RDbody", "MESH_RDleg"
	} ;
	static char const *const leftHalf[] = {
		"MESH_Lleg", "MESH_Lbody", "MESH_Lopenhead", "MESH_Lhead",
		"MESH_LDhead", "MESH_LDopenhead", "MESH_LDbody", "MESH_LDleg"
	} ;
	MGS00_TEST_MODEL_TEMPLATE const *config ;
	MGS00_TEST_MODEL_LINK *link ;
	AN_SKELETON *skeleton, *parent ;
	AN_MODEL *model ;
	FMATRIX inverse, relative ;
	u_int modelId, resource ;
	AN_MODEL_RESOURCE *fileData ;
	int side, i ;
	u_long child ;
	FVECTOR first, second ;

	( void )type ;
	modelId = STR_Strcode( ( u_char const * )"police_test01" ) ;
	work->links[ 0 ] = NULL ; work->links[ 1 ] = NULL ;
	work->model[ 0 ] = NULL ; work->model[ 1 ] = NULL ;
	work->flags = 0 ;
	work->linkCount = sourceModel->matrixCount ;
	if( ( u_int )work->linkCount > NELEMS( TestModelJointTemplates ) ) return -1 ;
	work->finishTimer = 0 ; work->signalCount = 0 ; work->soundTimer = 0 ;
	GV_SetActorSignalFunc( &work->actor, TestPairSignal ) ;
	work->links[ 0 ] = ( MGS00_TEST_MODEL_LINK * )MEM_Alloc(
		work->linkCount * MGS00_TEST_MODEL_LINK_SIZE * 2, 2, 0x10 ) ;
	if( work->links[ 0 ] == NULL ) return -1 ;
	work->links[ 1 ] = work->links[ 0 ] + work->linkCount ;
	resource = modelId & FS_RESID_MASK ;
	for( side = 0 ; side < 2 ; side++ ){
		work->velocity[ side ] = velocity[ side ] ;
		work->angularVelocity[ side ] = angularVelocity[ side ] ;
		work->collisionObject[ side ] = NULL ;
		fileData = AN_GetModelResource(
			FS_RESID_KEY( FS_RESID_MODEL_A, resource ) );
		if( fileData == NULL ){
			DBG_Printf( "ERR NO MODEL MDC DATA<%d>\n", modelId ) ;
			fileData = AN_GetModelResource(
				FS_RESID_KEY( FS_RESID_MODEL_B, resource ) );
			if( fileData == NULL ){
				DBG_Printf( "ERR NO MODEL MDB DATA<%d>\n", modelId ) ;
			}
		}
		model = fileData != NULL ? AN_CreateModel( fileData, 0 ) : NULL ;
		if( model != NULL ) AN_SetFrame( model, 0 ) ;
		work->model[ side ] = model ;
		if( model == NULL ) return -1 ;
		model->fade = sourceModel->fade ;
		model->light = sourceModel->light ;
		if( flags & 2 ) model->fade = 0xfa ;
		for( i = 0 ; i < 4 ; i++ ){
			AN_EnableJoint( model, STR_Strcode( ( u_char const * )
				( flags & 1 ? openHead[ i ] : closedHead[ i ] ) ) ) ;
		}
		for( i = 0 ; i < 8 ; i++ ){
			AN_EnableJoint( model, STR_Strcode( ( u_char const * )
				( side == 0 ? rightHalf[ i ] : leftHalf[ i ] ) ) ) ;
		}
		if( GS_Environment( "GS_TRACE_PAIR" ) != NULL ){
			for( i = 0 ; i < 8 ; i++ ){
				fprintf( stderr, "[pair-visibility] frame=%u side=%d part=%s hidden=%d\n",
					ACT_FrameCount, side, ( side == 0 ? rightHalf[ i ] : leftHalf[ i ] ),
					AN_IsJointDisabled( model, STR_Strcode( ( u_char const * )
						( side == 0 ? rightHalf[ i ] : leftHalf[ i ] ) ), 0 ) ) ;
			}
			fprintf( stderr, "[pair-launch] frame=%u side=%d vel=(%.7g,%.7g,%.7g) "
				"rotation=(%.7g,%.7g,%.7g,%.7g)\n", ACT_FrameCount, side,
				work->velocity[ side ].vx, work->velocity[ side ].vy,
				work->velocity[ side ].vz, work->angularVelocity[ side ].vx,
				work->angularVelocity[ side ].vy, work->angularVelocity[ side ].vz,
				work->angularVelocity[ side ].vw ) ;
		}
		model->local = sourceModel->local ;
		work->position[ side ] = *( FVECTOR * )&model->local.m[ 3 ][ 0 ] ;
		MT_MatrixToQuat( &work->orientation[ side ], &model->local ) ;
		config = TestModelJointTemplates ;
		skeleton = model->skeleton ;
		for( i = 0 ; i < work->linkCount ; i++, config++, skeleton++ ){
			link = &work->links[ side ][ i ] ;
			model->worldMats[ i ] = sourceModel->worldMats[ i ] ;
			link->flags = 0 ;
			link->offset.vx = 0.0F ; link->offset.vy = 0.0F ;
			link->offset.vz = 0.0F ; link->offset.vw = 1.0F ;
			link->acceleration.vx = 0.0F ; link->acceleration.vy = 0.0F ;
			link->acceleration.vz = 0.0F ; link->acceleration.vw = 0.0F ;
			MT_MatrixToQuat( &link->orientation, &model->worldMats[ i ] ) ;
			if( skeleton->parentIndex < 0 ){
				link->orientation.vx = 0.0F ; link->orientation.vy = 0.0F ;
				link->orientation.vz = 0.0F ; link->orientation.vw = 1.0F ;
				link->acceleration.vw = 1.0F ;
			}else{
				parent = &model->skeleton[ skeleton->parentIndex ] ;
				link->offset.vx = skeleton->boundOffset.vx - parent->boundOffset.vx ;
				link->offset.vy = skeleton->boundOffset.vy - parent->boundOffset.vy ;
				link->offset.vz = skeleton->boundOffset.vz - parent->boundOffset.vz ;
				link->offset.vw = 1.0F ;
				MT_InversMatrix( &inverse,
					&model->worldMats[ skeleton->parentIndex ] ) ;
				test_model_mul_matrix( &relative, &inverse,
					&model->worldMats[ i ] ) ;
				MT_MatrixToQuat( &link->orientation, &relative ) ;
			}
			link->radius = config->radius ;
			link->parentIndex = ( short )skeleton->parentIndex ;
			link->jointClass = config->jointClass ;
			link->angleMax = config->angleMax ;
			link->angleMin = config->angleMin ;
			link->origin = config->origin ;
			link->origin.vx *= 8.0F ;
			link->origin.vy *= 8.0F ;
			link->origin.vz *= 8.0F ;
			link->origin.vw *= 8.0F ;
			link->origin.vw = 1.0F ;
			if( i < 5 ) link->origin.vx += side == 0 ? 800.0F : -800.0F ;
			test_model_set_link_bounds( link, config ) ;
		}
	}
	for( i = 0 ; i < 5 ; i++ ){
		for( side = 0 ; side < 2 ; side++ ){
			if( ( feedback_random() >> 16 & 3U ) == 0 ){
				first = *( FVECTOR * )&work->model[ side ]->worldMats[
					i ].m[ 1 ][ 0 ] ;
				feedback_scale( &first, feedback_random_unit() * 20.0F + 10.0F ) ;
				first.vx += work->model[ side ]->worldMats[ i ].m[ 3 ][ 0 ] ;
				first.vy += work->model[ side ]->worldMats[ i ].m[ 3 ][ 1 ] ;
				first.vz += work->model[ side ]->worldMats[ i ].m[ 3 ][ 2 ] ;
				first.vw += work->model[ side ]->worldMats[ i ].m[ 3 ][ 3 ] ;
				second = *( FVECTOR * )&work->model[ side ]->worldMats[
					i ].m[ 1 ][ 0 ] ;
				feedback_scale( &second,
					-( feedback_random_unit() * 20.0F + 10.0F ) ) ;
				second.vx += work->model[ side ]->worldMats[ i ].m[ 3 ][ 0 ] ;
				second.vy += work->model[ side ]->worldMats[ i ].m[ 3 ][ 1 ] ;
				second.vz += work->model[ side ]->worldMats[ i ].m[ 3 ][ 2 ] ;
				second.vw += work->model[ side ]->worldMats[ i ].m[ 3 ][ 3 ] ;
				MGS00_NewJointArc( &work->model[ side ]->worldMats[ i ],
					&first, &second ) ;
			}
		}
	}
	child = MGS00_NewPairBridge( work->model[ 0 ], work->model[ 1 ], 300 ) ;
	ACT_AddChildActor( work->actor.handle, child ) ;
	i = ( int )( ( feedback_random() >> 16 ) % 3 ) ;
	for( side = 0 ; side < 2 ; side++ ){
		SD_Play3DObject( 0x100a + ( u_int )i, NULL, NULL,
			( FVECTOR * )&work->model[ side ]->worldMats[ 0 ].m[ 3 ][ 0 ],
			NULL ) ;
	}
	return 0 ;
}

u_long MGS00_FrameFeedbackTestPair( int type, AN_MODEL *sourceModel,
	u_int flags, FVECTOR const *velocity,
	FVECTOR const *angularVelocity )
{
	MGS00_TEST_PAIR_WORK *work ;
	u_long handle ;

	work = ( MGS00_TEST_PAIR_WORK * )MEM_Alloc(
		MGS00_TEST_PAIR_WORK_SIZE, 2, 0x10 ) ;
	if( work != NULL ){
		TestPairConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, MGS00_TEST_MODEL_ACTOR_KIND,
		MGS00_TEST_MODEL_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( TestPairGetResources( work, type, sourceModel, flags, velocity,
	    angularVelocity ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

AN_MODEL *MGS00_FrameFeedbackTestPairGetModel( u_long handle,
	int side )
{
	MGS00_TEST_PAIR_WORK *work ;

	work = ( MGS00_TEST_PAIR_WORK * )ACT_ResolveHandle( handle ) ;
	return work->model[ side & 1 ] ;
}

static int test_attach_contact_pair( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count, int firstIndex,
	int secondIndex, int limitedMode )
{
	MGS00_COLLISION_HIT *sphereHit ;
	COL_POLY *object ;
	FVECTOR line[ 3 ], hitPoint, corrected ;
	COL_POLY *polygon ;
	int limited ;

	line[ 0 ] = *( FVECTOR * )&worldMats[ firstIndex ].m[ 3 ][ 0 ] ;
	line[ 1 ] = *( FVECTOR * )&worldMats[ secondIndex ].m[ 3 ][ 0 ] ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	polygon = COL_LineCheck( line, &hitPoint,
		MGS00_TEST_MODEL_COLLISION_MASK ) ;
	if( polygon == NULL ){
		if( !MGS00_TestModelCollision( links[ secondIndex ].radius, &line[ 1 ],
		    MGS00_TEST_MODEL_COLLISION_MASK ) ) return 0 ;
		test_model_collision_begin() ;
		sphereHit = MGS00_CollisionGetCachedHit( 0 ) ;
		hitPoint = sphereHit->point ;
		object = sphereHit->polygon ;
	}else{
		object = polygon ;
	}
	if( limitedMode ){
		test_model_correct_contact_y( links[ secondIndex ].radius,
			&corrected, &worldMats[ firstIndex ], &line[ 0 ], &line[ 1 ],
			&hitPoint, &object->normal ) ;
		limited = test_model_apply_limited_correction( &links[ firstIndex ],
			&worldMats[ firstIndex ], &corrected, &line[ 1 ], firstIndex ) ;
	}else{
		test_model_correct_contact_base( links[ secondIndex ].radius,
			&corrected, &worldMats[ firstIndex ], &line[ 0 ], &line[ 1 ],
			&hitPoint, &object->normal ) ;
		test_model_apply_link_correction( &links[ firstIndex ],
			&worldMats[ firstIndex ], &corrected, &line[ 1 ], firstIndex ) ;
		limited = 0 ;
	}
	test_model_rebuild_children( worldMats, links, count,
		1U << ( firstIndex & 31 ) ) ;
	return limited ;
}

static int test_attach_pass_pair( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count )
{
	test_attach_contact_pair( worldMats, links, count, 3, 4, 0 ) ;
	return 0 ;
}

static int test_attach_pass_chain( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count, int group )
{
	static u_int const chain[ 2 ][ 3 ] = {
		{ 1, 2, 3 }, { 1, 2, 3 }
	} ;
	int i, limited ;

	limited = 0 ;
	for( i = 0 ; i < 2 ; i++ ){
		limited = test_attach_contact_pair( worldMats, links, count,
			( int )chain[ group ][ i ], ( int )chain[ group ][ i + 1 ], 1 ) ;
		if( i != 0 && limited != 0 ){
			test_attach_contact_pair( worldMats, links, count,
				( int )chain[ group ][ i - 1 ],
				( int )chain[ group ][ i + 1 ], 1 ) ;
		}
	}
	return 0 ;
}

static int test_attach_pass_split_chain( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count, int group )
{
	static u_int const chain[ 2 ][ 3 ] = {
		{ 1, 2, 3 }, { 5, 6, 7 }
	} ;
	int i, limited ;

	limited = 0 ;
	for( i = 0 ; i < 2 ; i++ ){
		limited = test_attach_contact_pair( worldMats, links, count,
			( int )chain[ group ][ i ], ( int )chain[ group ][ i + 1 ], 1 ) ;
		if( i != 0 && limited != 0 ){
			test_attach_contact_pair( worldMats, links, count,
				( int )chain[ group ][ i - 1 ],
				( int )chain[ group ][ i + 1 ], 1 ) ;
		}
	}
	return 0 ;
}

static void test_attach_pass_0( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count )
{
	test_attach_pass_pair( worldMats, links, count ) ;
}

static void test_attach_pass_1( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count )
{
	test_model_pass_collision( worldMats, links, count, 0 ) ;
}

static void test_attach_pass_2( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count )
{
	test_model_pass_collision( worldMats, links, count, 1 ) ;
}

static void test_attach_pass_3( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count )
{
	test_model_pass_base( worldMats, links, count ) ;
	test_model_pass_collision( worldMats, links, count, 0 ) ;
}

static void test_attach_pass_4( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count )
{
	test_model_pass_base( worldMats, links, count ) ;
	test_model_pass_collision( worldMats, links, count, 1 ) ;
}

static void test_attach_pass_5( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count )
{
	test_attach_pass_chain( worldMats, links, count, 0 ) ;
}

static void test_attach_pass_6( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count )
{
	test_attach_pass_chain( worldMats, links, count, 1 ) ;
}

static void test_attach_pass_7( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count )
{
	test_model_pass_base( worldMats, links, count ) ;
	test_model_pass_collision( worldMats, links, count, 0 ) ;
	test_model_pass_collision( worldMats, links, count, 1 ) ;
}

static void test_attach_pass_8( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count, u_int passFlags )

{
	if( passFlags & 1 )
		test_attach_pass_split_chain( worldMats, links, count, 0 ) ;
	if( passFlags & 2 )
		test_attach_pass_split_chain( worldMats, links, count, 1 ) ;
}

static void test_attach_align_quat( FVECTOR *out, FMATRIX const *reference,
	FMATRIX const *rotation, FVECTOR const *direction )
{
	FMATRIX inverse ;
	FVECTOR transformed, original ;

			MT_InversMatrix( &inverse, rotation ) ;
	test_model_transform( &transformed, reference, direction ) ;
	test_model_transform( &transformed, &inverse, &transformed ) ;
	original = *direction ;
	test_model_normalize( &transformed ) ;
	test_model_normalize( &original ) ;
	MGS00_QuatBetween( out, &original, &transformed ) ;
}

static int TestAttachSolveLinks( FMATRIX *worldMats,
	MGS00_TEST_MODEL_LINK *links, int count, FMATRIX const *rootMatrix,
	int selected, u_int activeMask )
{
	MGS00_TEST_MODEL_LINK *link ;
	FMATRIX *parent ;
	FMATRIX local, combined ;
	FVECTOR gravity, correction, angles, direction, perpendicular ;
	float projection ;
	int i ;

	gravity.vx = 0.0F ; gravity.vy = MGS00_TEST_MODEL_GRAVITY ;
	gravity.vz = 0.0F ; gravity.vw = 0.0F ;
	worldMats[ selected ] = *rootMatrix ;
	links[ selected ].acceleration.vx = 0.0F ;
	links[ selected ].acceleration.vy = 0.0F ;
	links[ selected ].acceleration.vz = 0.0F ;
	links[ selected ].acceleration.vw = 0.0F ;
	for( i = selected + 1 ; i < count ; i++ ){
		link = &links[ i ] ;
		if( ( link->flags & MGS00_TEST_MODEL_LINK_IMMOBILE ) == 0 &&
		    ( activeMask & ( 1U << ( i & 31 ) ) ) != 0 ){
			parent = &worldMats[ link->parentIndex ] ;
			MT_QuatToMatrix( &local, &link->orientation ) ;
			*( FVECTOR * )&local.m[ 3 ][ 0 ] = link->offset ;
			test_model_mul_matrix( &combined, parent, &local ) ;
			( ( FVECTOR * )&combined.m[ 3 ][ 0 ] )->vx +=
				link->acceleration.vx ;
			( ( FVECTOR * )&combined.m[ 3 ][ 0 ] )->vy +=
				link->acceleration.vy ;
			( ( FVECTOR * )&combined.m[ 3 ][ 0 ] )->vz +=
				link->acceleration.vz ;
			( ( FVECTOR * )&combined.m[ 3 ][ 0 ] )->vw +=
				link->acceleration.vw ;
			test_attach_align_quat( &correction, &worldMats[ i ],
				&combined, &link->origin ) ;
			MT_QuatFromVectors( &link->orientation,
				&link->orientation, &correction ) ;
			MGS00_QuatToEuler( &angles, &link->orientation ) ;
			if( angles.vx > link->angleMax.vx ) angles.vx = link->angleMax.vx ;
			if( angles.vx < link->angleMin.vx ) angles.vx = link->angleMin.vx ;
			if( angles.vy > link->angleMax.vy ) angles.vy = link->angleMax.vy ;
			if( angles.vy < link->angleMin.vy ) angles.vy = link->angleMin.vy ;
			if( angles.vz > link->angleMax.vz ) angles.vz = link->angleMax.vz ;
			if( angles.vz < link->angleMin.vz ) angles.vz = link->angleMin.vz ;
			MGS00_EulerToQuat( &link->orientation, &angles ) ;
			MT_QuatToMatrix( &local, &link->orientation ) ;
			*( FVECTOR * )&local.m[ 3 ][ 0 ] = link->offset ;
			test_model_mul_matrix( &worldMats[ i ], parent, &local ) ;
			direction.vx = parent->m[ 3 ][ 0 ] - worldMats[ i ].m[ 3 ][ 0 ] ;
			direction.vy = parent->m[ 3 ][ 1 ] - worldMats[ i ].m[ 3 ][ 1 ] ;
			direction.vz = parent->m[ 3 ][ 2 ] - worldMats[ i ].m[ 3 ][ 2 ] ;
			direction.vw = parent->m[ 3 ][ 3 ] - worldMats[ i ].m[ 3 ][ 3 ] ;
			test_model_normalize( &direction ) ;
			projection = -test_model_dot( &direction, &gravity ) ;
			perpendicular.vx = gravity.vx - direction.vx * projection ;
			perpendicular.vy = gravity.vy - direction.vy * projection ;
			perpendicular.vz = gravity.vz - direction.vz * projection ;
			perpendicular.vw = gravity.vw - direction.vw * projection ;
			link->acceleration.vx *= MGS00_TEST_MODEL_DAMPING ;
			link->acceleration.vy *= MGS00_TEST_MODEL_DAMPING ;
			link->acceleration.vz *= MGS00_TEST_MODEL_DAMPING ;
			link->acceleration.vw *= MGS00_TEST_MODEL_DAMPING ;
			perpendicular.vy = -perpendicular.vy ;
			link->acceleration.vx += perpendicular.vx ;
			link->acceleration.vy += perpendicular.vy ;
			link->acceleration.vz += perpendicular.vz ;
			link->acceleration.vw += perpendicular.vw ;
		}
		link->flags &= ~MGS00_TEST_MODEL_LINK_IMMOBILE ;
	}
	return 0 ;
}

static void TestAttachImpact( u_long parentHandle, void *target,
	COL_OBJ *collision, FVECTOR *position,
	FVECTOR *direction )
{
	FMATRIX rotation ;
	FVECTOR velocity ;
	float lengthSquared ;
	int i ;

	( void )parentHandle ; ( void )target ; ( void )collision ;
	velocity = *direction ;
	velocity.vy = 0.0F ;
	lengthSquared = test_model_dot( &velocity, &velocity ) ;
	if( lengthSquared < 100.0F ){
		MT_UnitMatrix( &rotation ) ;
		MT_RotMatrixY( &rotation, &rotation,
			feedback_random_signed() * MGS00_FEEDBACK_PI ) ;
		velocity = *( FVECTOR * )&rotation.m[ 2 ][ 0 ] ;
	}else{
		test_model_normalize( &velocity ) ;
	}
	feedback_scale( &velocity, 600.0F ) ;
	for( i = 0 ; i < 6 ; i++ )
		MGS00_NewAttachBurstParticle( position, &velocity ) ;
	velocity.vy += feedback_random_unit() * 16.0F + 28.0F ;
	MGS00_NewAttachImpact( STR_Strcode( ( u_char const * )"police_test00" ),
		position, &velocity, 16 ) ;
	SD_Play3DObject( 0x1007, NULL, NULL, position, NULL ) ;
}

static void TestAttachReleaseResources( MGS00_TEST_ATTACH_WORK *work )

{
	if( work->attachModel != NULL )
		MGS00_AttachModelDestroy( work->attachModel ) ;
	if( work->links != NULL ) MEM_Free( work->links ) ;
}

static long TestAttachSignal( void *actor, int signal, ACT_SIGNAL_VALUE value )

{
	MGS00_TEST_ATTACH_WORK *work ;

	( void )value ;
	work = ( MGS00_TEST_ATTACH_WORK * )actor ;
	if( signal == 0 ) ACT_DestroyNode( &work->actor ) ;
	return 0 ;
}

static void TestAttachAct( void *actorContext )
{
	MGS00_TEST_ATTACH_WORK *work = actorContext ;

	MGS00_COLLISION_HIT *hit ;
	COL_POLY *object ;
	AN_MODEL *model ;
	FVECTOR up, identityQuat, push, normal, axisAngle, angles ;
	FMATRIX root ;
	float speedSq ;
	u_long child ;

	model = work->attachModel->model ;
	if( GS_Environment( "GS_TRACE_ATTACH" ) != NULL && ACT_FrameCount % 30 == 0 ){
		int matrixIndex, component, nonfinite = 0 ;
		for( matrixIndex = 0 ; matrixIndex < model->matrixCount ; matrixIndex++ ){
			float const *values = ( float const * )&model->worldMats[ matrixIndex ] ;
			for( component = 0 ; component < 16 ; component++ ){
				if( !isfinite( values[ component ] ) ) nonfinite++ ;
			}
		}
		fprintf( stderr, "[attach] frame=%u actor=%x model=%p type=%d flags=%x "
			"selected=%d count=%d radius=%g pos=(%g,%g,%g) vel=(%g,%g,%g) "
			"joint=(%g,%g,%g) local=(%g,%g,%g) nonfinite=%d\n", ACT_FrameCount,
			( u_int )work->actor.handle, ( void * )model, work->type, work->flags,
			work->selectedLink, work->linkCount,
			work->links[ work->selectedLink ].radius,
			work->position.vx, work->position.vy, work->position.vz,
			work->velocity.vx, work->velocity.vy, work->velocity.vz,
			model->worldMats[ work->selectedLink ].m[ 3 ][ 0 ],
			model->worldMats[ work->selectedLink ].m[ 3 ][ 1 ],
			model->worldMats[ work->selectedLink ].m[ 3 ][ 2 ],
			model->local.m[ 3 ][ 0 ], model->local.m[ 3 ][ 1 ],
			model->local.m[ 3 ][ 2 ], nonfinite ) ;
	}
	if( work->destroyRequest > 0 ) ACT_DestroyNode( &work->actor ) ;
	if( work->flags & MGS00_TEST_ATTACH_FLAG_DISABLE ){
		work->finishTimer++ ;
		if( work->finishTimer == 600 ){
			child = MGS00_NewModelAsh( model,
				STR_Strcode( ( u_char const * )"police_test00" ),
				STR_Strcode( ( u_char const * )"ash02_alpx2" ), 0x202020 ) ;
			ACT_AddChildActor( work->actor.handle, child ) ;
			work->destroyRequest = -1 ;
		}
		return ;
	}
	if( ( work->flags & MGS00_TEST_ATTACH_FLAG_SLEEP ) == 0 ){
		work->position.vx += work->velocity.vx ;
		work->position.vy += work->velocity.vy ;
		work->position.vz += work->velocity.vz ;
		work->position.vw += work->velocity.vw ;
		work->velocity.vy += MGS00_TEST_MODEL_GRAVITY ;
		work->velocity.vx *= MGS00_TEST_MODEL_DAMPING ;
		work->velocity.vy *= MGS00_TEST_MODEL_DAMPING ;
		work->velocity.vz *= MGS00_TEST_MODEL_DAMPING ;
		work->velocity.vw *= MGS00_TEST_MODEL_DAMPING ;
		MT_QuatFromVectors( &work->orientation, &work->orientation,
			&work->angularVelocity ) ;
	}
	if( MGS00_TestModelCollision( work->links[ work->selectedLink ].radius,
	    &work->position, MGS00_TEST_MODEL_COLLISION_MASK ) ){
		up.vx = 0.0F ; up.vy = 1.0F ; up.vz = 0.0F ; up.vw = 0.0F ;
		identityQuat.vx = 0.0F ; identityQuat.vy = 0.0F ;
		identityQuat.vz = 0.0F ; identityQuat.vw = 1.0F ;
		MGS00_CollisionGetAuxPush( &push ) ;
		push.vw = 0.0F ;
		test_model_collision_begin() ;
		hit = MGS00_CollisionGetCachedHit( 0 ) ;
		work->position.vx += push.vx ;
		work->position.vy += push.vy ;
		work->position.vz += push.vz ;
		object = hit->polygon ;
		normal = object->normal ;
		axisAngle = normal ;
		axisAngle.vw = MGS00_FEEDBACK_PI ;
		MGS00_QuatSetValue( &axisAngle, &axisAngle ) ;
		MT_QuatToMatrix( &root, &axisAngle ) ;
		test_model_transform( &work->velocity, &root, &work->velocity ) ;

		if( test_model_dot( &normal,
		    ( FVECTOR const * )&model->local.m[ 2 ][ 0 ] ) <= 0.0F ){
			normal.vx = -normal.vx ; normal.vy = -normal.vy ;
			normal.vz = -normal.vz ; normal.vw = -normal.vw ;
		}
		MGS00_QuatBetween( &normal,
			( FVECTOR const * )&model->local.m[ 2 ][ 0 ], &normal ) ;
		MGS00_QuatToAxisAngle( &angles, &normal ) ;
		angles.vw *= 0.4F ;
		MGS00_QuatSetValue( &normal, &angles ) ;
		MT_QuatFromVectors( &work->orientation, &normal, &work->orientation ) ;
		MT_QuatSlerp( 0.8F, &work->angularVelocity,
			&work->angularVelocity, &identityQuat ) ;
		MT_QuatNormalize( &work->angularVelocity, &work->angularVelocity ) ;
		work->velocity.vx *= MGS00_TEST_MODEL_RESTITUTION ;
		work->velocity.vy *= MGS00_TEST_MODEL_RESTITUTION ;
		work->velocity.vz *= MGS00_TEST_MODEL_RESTITUTION ;
		work->velocity.vw *= MGS00_TEST_MODEL_RESTITUTION ;
		SD_Play3DObject( 0x1610a1, NULL, NULL, &work->position, NULL ) ;
		speedSq = test_model_dot( &work->velocity, &work->velocity ) ;
		if( speedSq < MGS00_TEST_MODEL_STOP_SPEED_SQ &&
		    test_model_dot( &object->normal, &up ) > 0.5F ){
			work->flags |= MGS00_TEST_ATTACH_FLAG_SLEEP |
				MGS00_TEST_ATTACH_FLAG_DISABLE ;
		}
	}
	MT_QuatToMatrix( &root, &work->orientation ) ;
	*( FVECTOR * )&root.m[ 3 ][ 0 ] = work->position ;
	TestAttachSolveLinks( model->worldMats, work->links, work->linkCount,
		&root, work->selectedLink, work->linkMask ) ;
	switch( work->type ){
	case 0: test_attach_pass_0( model->worldMats, work->links,
		work->linkCount ) ; break ;
	case 1: test_attach_pass_1( model->worldMats, work->links,
		work->linkCount ) ; break ;
	case 2: test_attach_pass_2( model->worldMats, work->links,
		work->linkCount ) ; break ;
	case 3: test_attach_pass_3( model->worldMats, work->links,
		work->linkCount ) ; break ;
	case 4: test_attach_pass_4( model->worldMats, work->links,
		work->linkCount ) ; break ;
	case 5: test_attach_pass_5( model->worldMats, work->links,
		work->linkCount ) ; break ;
	case 6: test_attach_pass_6( model->worldMats, work->links,
		work->linkCount ) ; break ;
	case 7: test_attach_pass_7( model->worldMats, work->links,
		work->linkCount ) ; break ;
	case 8: test_attach_pass_8( model->worldMats, work->links,
		work->linkCount, work->passFlags ) ; break ;
	}
	MGS00_AttachModelUpdate( work->attachModel, work->selectedLink,
		&model->worldMats[ work->selectedLink ] ) ;
	if( ( work->flags & MGS00_TEST_ATTACH_FLAG_DISABLE ) != 0 &&
	    work->type == 0 ){
		MGS00_NewActorSignalTimer( work->actor.handle,
			( FVECTOR * )&model->worldMats[
				MGS00_TEST_ATTACH_IMPACT_JOINT ].m[ 3 ][ 0 ],
			&work->destroyRequest, 0, TestAttachImpact, 6, 0x80 ) ;
	}
}

static void TestAttachDie( void *actorContext, u_long flags ) ;

static ACT_VTABLE const TestAttachVtable = {
	.destroy = TestAttachDie,
	.update = TestAttachAct
} ;

static void TestAttachConstruct( MGS00_TEST_ATTACH_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &TestAttachVtable ;
}

static void TestAttachDie( void *actorContext,
	u_long flags )
{
	MGS00_TEST_ATTACH_WORK *work = actorContext ;

	work->actor.vtable = &TestAttachVtable ;
	TestAttachReleaseResources( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
	    ( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

static int TestAttachGetResources( MGS00_TEST_ATTACH_WORK *work, int type,
	u_int modelId, AN_MODEL *sourceModel, u_int flags, int jointCount,
	int presentCount, int const *jointIds, int selectedLink, u_int linkMask,
	FVECTOR const *velocity,
	FVECTOR const *angularVelocity )
{
	MGS00_TEST_MODEL_TEMPLATE const *config, *baseConfig ;
	MGS00_TEST_MODEL_LINK *link ;
	MGS00_ATTACHED_MODEL *attachModel ;
	AN_SKELETON *skeleton, *parent ;
	AN_MODEL *model ;
	FMATRIX inverse, relative ;
	FVECTOR *sourceMatrix ;
	u_char *linkMap ;
	u_int availableMask, bit ;
	int sourceIndex, i ;
	u_long child ;

	( void )flags ;
	work->linkMask = linkMask ;
	work->selectedLink = selectedLink ;
	work->passFlags = 0 ;
	work->links = NULL ;
	work->reserved104 = 0 ;
	work->attachModel = NULL ;
	work->flags = 0 ;
	work->finishTimer = 0 ;
	work->reserved120 = 0 ;
	work->type = type ;
	GV_SetActorSignalFunc( &work->actor, TestAttachSignal ) ;
	memcpy( work->light, sourceModel->light, sizeof( work->light ) ) ;
	work->velocity = *velocity ;
	work->angularVelocity = *angularVelocity ;
	availableMask = 0xffffffffU ;
	for( i = 0 ; i < jointCount ; i++ ){
		bit = 1U << ( i & 31 ) ;
		if( i >= presentCount ||
		    AN_IsJointDisabled( sourceModel, jointIds[ i ], 0 ) == 0 ){
			availableMask &= ~bit ;
		}
		if( type == 3 || type == 4 ){
			if( jointIds[ i ] == 0x5f8fc0 &&
			    AN_IsJointDisabled( sourceModel, 0xe179f1, 0 ) == 0 ){
				availableMask |= bit ;
			}
			if( jointIds[ i ] == 0x5f8e40 &&
			    AN_IsJointDisabled( sourceModel, 0xe17871, 0 ) == 0 ){
				availableMask |= bit ;
			}
		}
	}
	if( availableMask == 0xffffffffU ) return -1 ;
	attachModel = MGS00_AttachModelCreate( modelId, jointCount, jointIds,
		availableMask, 1 ) ;
	work->attachModel = attachModel ;
	if( attachModel == NULL ) return -1 ;
	model = attachModel->model ;
	model->fade = sourceModel->fade ;
	model->light = work->light ;
	model->local = sourceModel->local ;
	work->linkCount = MGS00_AttachModelLinkCount() ;
	if( ( u_int )work->linkCount > NELEMS( TestModelJointTemplates ) ) return -1 ;
	linkMap = MGS00_AttachModelLinkMap() ;
	if( ( attachModel->flags & 0x10 ) == 0 ){
		work->selectedLink = 0 ;
		work->linkMask = 0 ;
		for( i = 0 ; i < work->linkCount ; i++ ){
			work->linkMask |= 1U << ( i & 31 ) ;
			if( type == 8 ){
				if( linkMap[ i ] == 0x10 ) work->passFlags |= 1 ;
				if( linkMap[ i ] == 0x14 ) work->passFlags |= 2 ;
			}
		}
		DBG_Printf( "check skl msk %d = %d mode %x\n",
			linkMask, work->linkMask, work->passFlags ) ;
	}
	work->links = ( MGS00_TEST_MODEL_LINK * )MEM_Alloc(
		work->linkCount * MGS00_TEST_MODEL_LINK_SIZE, 2, 0x10 ) ;
	if( work->links == NULL ) return -1 ;
	baseConfig = TestModelJointTemplates ;
	skeleton = model->skeleton ;
	for( i = 0 ; i < work->linkCount ; i++, skeleton++ ){
		link = &work->links[ i ] ;
		sourceIndex = ( attachModel->flags & 0x10 ) == 0 ? linkMap[ i ] : i ;
		if( ( u_int )sourceIndex >= NELEMS( TestModelJointTemplates ) ) return -1 ;
		model->worldMats[ i ] = sourceModel->worldMats[ sourceIndex ] ;
		link->flags = 0 ;
		link->offset.vx = 0.0F ; link->offset.vy = 0.0F ;
		link->offset.vz = 0.0F ; link->offset.vw = 1.0F ;
		link->acceleration.vx = 0.0F ; link->acceleration.vy = 0.0F ;
		link->acceleration.vz = 0.0F ; link->acceleration.vw = 0.0F ;
		MT_MatrixToQuat( &link->orientation, &model->worldMats[ i ] ) ;
		if( skeleton->parentIndex < 0 ){
			link->orientation.vx = 0.0F ; link->orientation.vy = 0.0F ;
			link->orientation.vz = 0.0F ; link->orientation.vw = 1.0F ;
			link->acceleration.vw = 1.0F ;
		}else{
			parent = &model->skeleton[ skeleton->parentIndex ] ;
			link->offset.vx = skeleton->boundOffset.vx - parent->boundOffset.vx ;
			link->offset.vy = skeleton->boundOffset.vy - parent->boundOffset.vy ;
			link->offset.vz = skeleton->boundOffset.vz - parent->boundOffset.vz ;
			link->offset.vw = 1.0F ;
			MT_InversMatrix( &inverse,
				&model->worldMats[ skeleton->parentIndex ] ) ;
			test_model_mul_matrix( &relative, &inverse,
				&model->worldMats[ i ] ) ;
			MT_MatrixToQuat( &link->orientation, &relative ) ;
		}
		config = baseConfig + ( ( attachModel->flags & 0x10 ) == 0 ?
			linkMap[ i ] : i ) ;
		link->radius = config->radius ;
		link->parentIndex = ( short )skeleton->parentIndex ;
		link->jointClass = config->jointClass ;
		link->angleMax = config->angleMax ;
		link->angleMin = config->angleMin ;
		link->origin = config->origin ;
		link->origin.vx *= 8.0F ;
		link->origin.vy *= 8.0F ;
		link->origin.vz *= 8.0F ;
		link->origin.vw *= 8.0F ;
		link->origin.vw = 1.0F ;
		test_model_set_link_bounds( link, config ) ;
	}
	sourceMatrix = ( FVECTOR * )&model->worldMats[
		work->selectedLink ].m[ 3 ][ 0 ] ;
	work->position = *sourceMatrix ;
	MT_MatrixToQuat( &work->orientation,
		&model->worldMats[ work->selectedLink ] ) ;
	work->destroyRequest = 0 ;
	child = MGS00_NewAttachBridge( model, type, 300 ) ;
	ACT_AddChildActor( work->actor.handle, child ) ;
	return 0 ;
}

static u_long TestAttachCreateActor( int type, u_int modelId,
	AN_MODEL *sourceModel, u_int flags, int jointCount, int presentCount,
	int const *jointIds, int selectedLink, u_int linkMask,
	FVECTOR const *velocity,
	FVECTOR const *angularVelocity )
{
	MGS00_TEST_ATTACH_WORK *work ;
	u_long handle ;

	work = ( MGS00_TEST_ATTACH_WORK * )MEM_Alloc(
		MGS00_TEST_ATTACH_WORK_SIZE, 2, 0x10 ) ;
	if( work != NULL ){
		TestAttachConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, MGS00_TEST_MODEL_ACTOR_KIND,
		MGS00_TEST_MODEL_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( TestAttachGetResources( work, type, modelId, sourceModel, flags,
	    jointCount, presentCount, jointIds, selectedLink, linkMask,
	    velocity, angularVelocity ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void test_attach_set_model_joints( AN_MODEL *model, int enableCount,
	int disableCount, int const *jointIds )
{
	int i ;

	for( i = 0 ; i < enableCount ; i++ )
		AN_EnableJoint( model, jointIds[ i ] ) ;
	jointIds += enableCount ;
	for( i = 0 ; i < disableCount ; i++ )
		AN_DisableJoint( model, jointIds[ i ] ) ;
}

static void test_attach_set_split_joints( AN_MODEL *model, int enableCount,
	int disableCount, int const *jointIds )
{
	int id, i ;

	for( i = 0 ; i < enableCount ; i++ )
		AN_EnableJoint( model, jointIds[ i ] ) ;
	jointIds += enableCount ;
	for( i = 0 ; i < disableCount ; i++, jointIds++ ){
		id = *jointIds ;
		AN_DisableJoint( model, id ) ;
		if( id == 0x5f8fb1 &&
		    AN_IsJointDisabled( model, 0xe179f1, 0 ) == 0 ){
			AN_EnableJoint( model, id ) ;
		}else if( id == 0x5f8e31 &&
		    AN_IsJointDisabled( model, 0xe17871, 0 ) == 0 ){
			AN_EnableJoint( model, id ) ;
		}
	}
}

u_long MGS00_FrameFeedbackTestAttach( int handle, AN_MODEL *model,
	int flags, FVECTOR const *velocity, FVECTOR const *angularVelocity,
	u_int *status )
{
	int const *jointIds ;
	u_int statusBits, modelId ;
	u_long actorHandle ;

	if( status != NULL && ( ( *status >> ( handle & 31 ) ) & 1U ) != 0 ){
		DBG_Printf( "status error\n" ) ;
		return 0 ;
	}
	actorHandle = 0 ;
	modelId = STR_Strcode( ( u_char const * )"police_test00" ) ;
	switch( handle ){
	case 0:
		jointIds = AttachmentType0Joints ;
		actorHandle = TestAttachCreateActor( handle, modelId, model,
			( u_int )flags, 3, 2, jointIds, 2, 0x1c,
			velocity, angularVelocity ) ;
		if( flags & 1 ) test_attach_set_model_joints( model, 3, 1, jointIds ) ;
		statusBits = 0x001 ;
		break ;
	case 1:
		jointIds = AttachmentType1Joints ;
		actorHandle = TestAttachCreateActor( handle, modelId, model,
			( u_int )flags, 2, 1, jointIds, 2, 0x3e4,
			velocity, angularVelocity ) ;
		if( flags & 1 ) test_attach_set_model_joints( model, 2, 1, jointIds ) ;
		statusBits = 0x002 ;
		break ;
	case 2:
		jointIds = AttachmentType2Joints ;
		actorHandle = TestAttachCreateActor( handle, modelId, model,
			( u_int )flags, 2, 1, jointIds, 2, 0x7c04,
			velocity, angularVelocity ) ;
		if( flags & 1 ) test_attach_set_model_joints( model, 2, 1, jointIds ) ;
		statusBits = 0x004 ;
		break ;
	case 3:
		jointIds = AttachmentType3Joints ;
		actorHandle = TestAttachCreateActor( handle, modelId, model,
			( u_int )flags, 10, 8, jointIds, 0, 0x7ff,
			velocity, angularVelocity ) ;
		if( flags & 1 ) test_attach_set_split_joints( model, 10, 2, jointIds ) ;
		statusBits = 0x00b ;
		break ;
	case 4:
		jointIds = AttachmentType4Joints ;
		actorHandle = TestAttachCreateActor( handle, modelId, model,
			( u_int )flags, 10, 8, jointIds, 0, 0x7c3f,
			velocity, angularVelocity ) ;
		if( flags & 1 ) test_attach_set_split_joints( model, 10, 2, jointIds ) ;
		statusBits = 0x015 ;
		break ;
	case 5:
		jointIds = AttachmentType5Joints ;
		actorHandle = TestAttachCreateActor( handle, modelId, model,
			( u_int )flags, 2, 1, jointIds, 0, 0x78001,
			velocity, angularVelocity ) ;
		if( flags & 1 ) test_attach_set_model_joints( model, 2, 1, jointIds ) ;
		statusBits = 0x020 ;
		break ;
	case 6:
		jointIds = AttachmentType6Joints ;
		actorHandle = TestAttachCreateActor( handle, modelId, model,
			( u_int )flags, 2, 1, jointIds, 0, 0x780001,
			velocity, angularVelocity ) ;
		if( flags & 1 ) test_attach_set_model_joints( model, 2, 1, jointIds ) ;
		statusBits = 0x040 ;
		break ;
	case 7:
		jointIds = AttachmentType7Joints ;
		actorHandle = TestAttachCreateActor( handle, modelId, model,
			( u_int )flags, 16, 15, jointIds, 0, 0x8ffff,
			velocity, angularVelocity ) ;
		if( flags & 1 ){
			test_attach_set_model_joints( model, 16, 1, jointIds ) ;
			AN_EnableJoint( model, STR_Strcode(
				( u_char const * )"MESH_waist_cloth" ) ) ;
			if( ( *status & 0x100 ) != 0 ){
				AN_EnableJoint( model, STR_Strcode(
					( u_char const * )"MESH_waistF" ) ) ;
			}
		}
		statusBits = 0x09f ;
		break ;
	case 8:
		jointIds = AttachmentType8Joints ;
		actorHandle = TestAttachCreateActor( handle, modelId, model,
			( u_int )flags, 6, 5, jointIds, 0, 0x7f8001,
			velocity, angularVelocity ) ;
		if( flags & 1 ){
			test_attach_set_model_joints( model, 6, 1, jointIds ) ;
			AN_EnableJoint( model, STR_Strcode(
				( u_char const * )"MESH_waist_cloth" ) ) ;
			if( ( *status & 0x80 ) != 0 ){
				AN_EnableJoint( model, STR_Strcode(
					( u_char const * )"MESH_waistU" ) ) ;
			}
		}
		statusBits = 0x160 ;
		break ;
	default:
		return 0 ;
	}
	if( status != NULL ) *status |= statusBits ;
	return actorHandle ;
}

static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;

static ACT_VTABLE const FrameFeedbackVtable = {
	.destroy = Die,
	.update = Act
} ;

static void FrameFeedbackConstruct( MGS00_FRAME_FEEDBACK_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &FrameFeedbackVtable ;
}

static u_long *feedback_handle( void )
{
	return &MGS00_ScreenTransitionHandle ;
}

/* The player used to reach these fields through its own copy of this
   layout, which only agreed with it at 32 bits. */
void MGS00_FrameFeedbackSetTransition( FVECTOR const *subtract,
	FVECTOR const *add, int duration )
{
	MGS00_FRAME_FEEDBACK_WORK *work ;
	float rate ;

	work = ( MGS00_FRAME_FEEDBACK_WORK * )ACT_ResolveHandle(
		MGS00_ScreenTransitionHandle ) ;
	if( work == NULL ) return ;
	work->flags |= MGS00_FEEDBACK_FLAG_TRANSITION ;
	if( work->transitionTime > 0 ){
		rate = 1.0F - ( float )work->transitionTime /
			( float )work->transitionDuration ;
		MGS00_InterpolateScreenTransition( &work->subtractColor,
			&work->addColor, &work->transitionSubtract,
			&work->transitionAdd, rate ) ;
	}
	work->transitionSubtract = work->subtractColor ;
	work->transitionAdd = work->addColor ;
	work->subtractColor = *subtract ;
	work->addColor = *add ;
	work->transitionDuration = duration ;
	work->transitionTime = duration ;
}

static u_long64 *make_zbuf( u_long64 *packet,
	u_long64 payload )
{
	packet[ 0 ] = MGS00_GIFTAG_PACKED1( 1 ) ;
	packet[ 1 ] = GS_GIF_REG_AD ;
	packet[ 2 ] = payload ;
	packet[ 3 ] = GS_REG_ZBUF_1 ;
	return packet + 4 ;
}

static u_long64 *make_frame( u_long64 *packet,
	u_long64 payload )
{
	packet[ 0 ] = MGS00_GIFTAG_PACKED1( 1 ) ;
	packet[ 1 ] = GS_GIF_REG_AD ;
	packet[ 2 ] = payload ;
	packet[ 3 ] = GS_REG_FRAME_1 ;
	return packet + 4 ;
}

static void make_screen_grid_vertices( MGS00_FEEDBACK_GRID_COLUMN *column,
	u_long64 depth )
{
	u_int u, x ;
	int i ;

	u = 8 ;
	x = 0x7000 ;
	for( i = 0 ; i < MGS00_FEEDBACK_GRID_COUNT ; i++ ){
		column[ i ].vertex[ 0 ].value = u | 0x0000000000080000ULL ;
		column[ i ].vertex[ 0 ].registerId = GS_GIF_REG_UV ;
		column[ i ].vertex[ 1 ].value = x | 0x0000000072000000ULL |
			( depth << 32 ) ;
		column[ i ].vertex[ 1 ].registerId = GS_GIF_REG_XYZ3 ;
		u += 0x200 ;
		x += 0x100 ;
		column[ i ].vertex[ 2 ].value = u | 0x000000001c000000ULL ;
		column[ i ].vertex[ 2 ].registerId = GS_GIF_REG_UV ;
		column[ i ].vertex[ 3 ].value = x | 0x0000000080000000ULL |
			( depth << 32 ) ;
		column[ i ].vertex[ 3 ].registerId = GS_GIF_REG_XYZ2 ;
	}
}

static u_long64 *make_screen_grid( u_long64 *packet,
	u_long64 prim, u_long64 alpha, u_long64 rgbaq, u_long64 tex0,
	u_long64 test, u_long64 clamp, u_long64 depth )
{
	packet[ 0 ] = MGS00_GIFTAG_PACKED1( 0x46 ) ;
	packet[ 1 ] = GS_GIF_REG_AD ;
	packet[ 2 ] = alpha ;
	packet[ 3 ] = GS_REG_ALPHA_1 ;
	packet[ 4 ] = tex0 ;
	packet[ 5 ] = GS_GIF_REG_TEX0_1 ;
	packet[ 6 ] = test ;
	packet[ 7 ] = GS_REG_TEST_1 ;
	packet[ 8 ] = clamp ;
	packet[ 9 ] = GS_GIF_REG_CLAMP_1 ;
	packet[ 10 ] = prim ;
	packet[ 11 ] = GS_GIF_REG_PRIM ;
	packet[ 12 ] = rgbaq ;
	packet[ 13 ] = GS_GIF_REG_RGBAQ ;

	make_screen_grid_vertices(
		( MGS00_FEEDBACK_GRID_COLUMN * )( void * )( packet + 14 ), depth ) ;
	return packet + 0x8e ;
}

static u_long64 *make_screen_state( u_long64 *packet,
	u_long64 prim, u_long64 alpha, u_long64 rgbaq, u_long64 tex0,
	u_long64 clamp, u_long64 test )
{
	packet[ 0 ] = MGS00_GIFTAG_PACKED1( 7 ) ;
	packet[ 1 ] = GS_GIF_REG_AD ;
	packet[ 2 ] = 0 ;
	packet[ 3 ] = GS_REG_TEXFLUSH ;
	packet[ 4 ] = test ;
	packet[ 5 ] = GS_REG_TEST_1 ;
	packet[ 6 ] = tex0 ;
	packet[ 7 ] = GS_GIF_REG_TEX0_1 ;
	packet[ 8 ] = clamp ;
	packet[ 9 ] = GS_GIF_REG_CLAMP_1 ;
	packet[ 10 ] = prim ;
	packet[ 11 ] = GS_GIF_REG_PRIM ;
	packet[ 12 ] = rgbaq ;
	packet[ 13 ] = GS_GIF_REG_RGBAQ ;
	packet[ 14 ] = alpha ;
	packet[ 15 ] = GS_REG_ALPHA_1 ;
	return packet + 16 ;
}

static u_long64 *make_feedback_strip( u_long64 *packet )
{
	MGS00_FEEDBACK_STRIP_SEGMENT *segment ;
	u_int x ;
	int i ;

	packet[ 0 ] = MGS00_GIFTAG_PACKED1( 0x10 ) ;
	packet[ 1 ] = GS_GIF_REG_XYZ2 ;
	segment = ( MGS00_FEEDBACK_STRIP_SEGMENT * )( void * )( packet + 2 ) ;
	x = 0x7000 ;
	for( i = 0 ; i < 8 ; i++ ){
		segment[ i ].vertex[ 0 ].x = x ;
		segment[ i ].vertex[ 0 ].y = 0x7200 ;
		segment[ i ].vertex[ 0 ].z = 0 ;
		segment[ i ].vertex[ 0 ].adc = 0x8000 ;
		x += 0x200 ;
		segment[ i ].vertex[ 1 ].x = x ;
		segment[ i ].vertex[ 1 ].y = 0x8000 ;
		segment[ i ].vertex[ 1 ].z = 0 ;
		segment[ i ].vertex[ 1 ].adc = 0 ;
	}
	return packet + 0x22 ;
}

static u_long64 *make_feedback_quadrants( u_long64 *packet,
	int offset )
{
	MGS00_FEEDBACK_QUAD_COLUMN ( *quadrantColumn )[ MGS00_FEEDBACK_GRID_COUNT ] ;
	MGS00_FEEDBACK_QUAD_COLUMN *column ;
	u_int quadrant, u, x0, x1, y0, y1 ;
	int i ;

	packet[ 0 ] = SCE_GIF_SET_TAG( 0x80, 1, 0, 0,
		SCE_GIF_PACKED, 2 ) ;
	packet[ 1 ] = GS_GIF_REG_UV | ( GS_GIF_REG_XYZ2 << 4 ) ;
	quadrantColumn = ( MGS00_FEEDBACK_QUAD_COLUMN ( * )[
		MGS00_FEEDBACK_GRID_COUNT ] )( void * )( packet + 2 ) ;
	for( quadrant = 0 ; quadrant < MGS00_FEEDBACK_QUADRANT_COUNT ;
	     quadrant++ ){
		u = 8 ;
		x0 = ( 0x700 - offset ) << 4 ;
		if( quadrant & 1 ) x0 = 0x7000 + offset * 16 ;
		y0 = ( 0x720 - offset ) << 4 ;
		y1 = ( 0x8e0 - offset ) << 4 ;
		if( quadrant & 2 ){
			y0 = 0x7200 + offset * 16 ;
			y1 = 0x8e00 + offset * 16 ;
		}
		for( i = 0 ; i < MGS00_FEEDBACK_GRID_COUNT ; i++ ){
			column = &quadrantColumn[ quadrant ][ i ] ;
			x1 = x0 + 0x200 ;
			column->vertex[ 0 ].uv.u = u ;
			column->vertex[ 0 ].uv.v = 8 ;
			column->vertex[ 0 ].xyz.x = x0 ;
			column->vertex[ 0 ].xyz.y = y0 ;
			column->vertex[ 0 ].xyz.z = 0 ;
			column->vertex[ 0 ].xyz.adc = 0x8000 ;
			u += 0x100 ;
			column->vertex[ 1 ].uv.u = u ;
			column->vertex[ 1 ].uv.v = 0x0e00 ;
			column->vertex[ 1 ].xyz.x = x1 ;
			column->vertex[ 1 ].xyz.y = y1 ;
			column->vertex[ 1 ].xyz.z = 0 ;
			column->vertex[ 1 ].xyz.adc = 0 ;
			x0 = x1 ;
		}
	}
	return packet + 0x202 ;
}

static u_int feedback_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float feedback_random_unit( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( feedback_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float feedback_random_signed( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( feedback_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static void feedback_normalize( FVECTOR *vector )
{
	float lengthSquared ;

	lengthSquared = vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
	if( lengthSquared > MGS00_FEEDBACK_NORMAL_EPSILON ){
		float scale ;

		scale = 1.0F / sqrtf( lengthSquared ) ;
		vector->vx *= scale ;
		vector->vy *= scale ;
		vector->vz *= scale ;
		vector->vw *= scale ;
	}
}

static void feedback_scale( FVECTOR *vector, float scale )
{
	vector->vx *= scale ;
	vector->vy *= scale ;
	vector->vz *= scale ;
	vector->vw *= scale ;
}

static void feedback_transform( FVECTOR *vector, FMATRIX const *matrix )
{
	FVECTOR source ;

	source = *vector ;
	vector->vx = matrix->m[ 0 ][ 0 ] * source.vx +
		matrix->m[ 1 ][ 0 ] * source.vy +
		matrix->m[ 2 ][ 0 ] * source.vz +
		matrix->m[ 3 ][ 0 ] * source.vw ;
	vector->vy = matrix->m[ 0 ][ 1 ] * source.vx +
		matrix->m[ 1 ][ 1 ] * source.vy +
		matrix->m[ 2 ][ 1 ] * source.vz +
		matrix->m[ 3 ][ 1 ] * source.vw ;
	vector->vz = matrix->m[ 0 ][ 2 ] * source.vx +
		matrix->m[ 1 ][ 2 ] * source.vy +
		matrix->m[ 2 ][ 2 ] * source.vz +
		matrix->m[ 3 ][ 2 ] * source.vw ;
	vector->vw = matrix->m[ 0 ][ 3 ] * source.vx +
		matrix->m[ 1 ][ 3 ] * source.vy +
		matrix->m[ 2 ][ 3 ] * source.vz +
		matrix->m[ 3 ][ 3 ] * source.vw ;
}

static void feedback_random_rotation( FVECTOR *rotation )
{
	rotation->vx = feedback_random_signed() ;
	rotation->vy = feedback_random_signed() ;
	rotation->vz = feedback_random_signed() ;
	rotation->vw = feedback_random_unit() * MGS00_FEEDBACK_PI / 60.0F +
		MGS00_FEEDBACK_MIN_ANGLE ;
	MGS00_QuatSetValue( rotation, rotation ) ;
}

static void feedback_adjust_channel( float *channel, u_short held,
	u_short pressed )
{
	int value, adjusted ;

	if( held & MGS00_PAD_SQUARE ) held = pressed ;
	value = ( int )*channel ;
	if( held & MGS00_PAD_RIGHT ){
		value++ ;
	}else if( held & MGS00_PAD_LEFT ){
		value += 0xff ;
	}else{
		return ;
	}
	adjusted = value ;
	if( adjusted < 0 ) adjusted += 0xff ;
	*channel = ( float )( value - ( adjusted >> 8 ) * 0x100 ) ;
}

static void feedback_edit_colors( MGS00_FRAME_FEEDBACK_WORK *work )
{
	GV_PAD *pad ;
	u_short pressed ;

	pad = &GV_PadData[ GV_PAD_2 ] ;
	pressed = pad->digitalPress ;
	if( pressed & MGS00_PAD_DOWN ){
		work->editIndex = ( work->editIndex + 1 ) % 9 ;
	}else if( pressed & MGS00_PAD_UP ){
		work->editIndex = ( work->editIndex + 8 ) % 9 ;
	}

	switch( work->editIndex ){
	case 0:
		feedback_adjust_channel( &work->subtractColor.vx,
			pad->digitalStatusAlt, pressed ) ;
		break ;
	case 1:
		feedback_adjust_channel( &work->subtractColor.vy,
			pad->digitalStatusAlt, pressed ) ;
		break ;
	case 2:
		feedback_adjust_channel( &work->subtractColor.vz,
			pad->digitalStatusAlt, pressed ) ;
		break ;
	case 3:
		feedback_adjust_channel( &work->subtractColor.vx,
			pad->digitalStatusAlt, pressed ) ;
		work->subtractColor.vy = work->subtractColor.vx ;
		work->subtractColor.vz = work->subtractColor.vx ;
		break ;
	case 4:
		feedback_adjust_channel( &work->addColor.vx,
			pad->digitalStatusAlt, pressed ) ;
		break ;
	case 5:
		feedback_adjust_channel( &work->addColor.vy,
			pad->digitalStatusAlt, pressed ) ;
		break ;
	case 6:
		feedback_adjust_channel( &work->addColor.vz,
			pad->digitalStatusAlt, pressed ) ;
		break ;
	case 7:
		feedback_adjust_channel( &work->addColor.vx,
			pad->digitalStatusAlt, pressed ) ;
		work->addColor.vy = work->addColor.vx ;
		work->addColor.vz = work->addColor.vx ;
		break ;
	case 8:
		feedback_adjust_channel( &work->addColor.vw,
			pad->digitalStatusAlt, pressed ) ;
		break ;
	}
}

static int feedback_test_pressed( void )
{
	return ( GV_PadData[ GV_PAD_1 ].digitalPress &
		MGS00_PAD_TRIANGLE ) != 0 ;
}

static void feedback_test_model( void )
{
	FVECTOR position, rotation ;
	u_int modelId ;

	position.vx = feedback_random_signed() ;
	position.vy = feedback_random_unit() + 0.0001F ;
	position.vz = feedback_random_unit() + 1.0F ;
	position.vw = 0.0F ;
	feedback_normalize( &position ) ;
	feedback_scale( &position, 400.0F ) ;
	feedback_transform( &position, MGS00_PlayerMatrix ) ;
	feedback_random_rotation( &rotation ) ;
	modelId = STR_Strcode( ( u_char const * )"police_test00" ) ;
	MGS00_FrameFeedbackTestModel( 0, modelId, MGS00_PlayerBody,
		&position, &rotation, 200.0F ) ;
}

static void feedback_test_pair( void )
{
	FVECTOR position[ 2 ], rotation[ 2 ] ;
	float scale ;

	position[ 0 ].vx = feedback_random_unit() + 0.1F ;
	position[ 0 ].vy = feedback_random_unit() ;
	position[ 0 ].vz = feedback_random_unit() + 1.0F ;
	position[ 0 ].vw = 0.0F ;
	feedback_normalize( &position[ 0 ] ) ;
	scale = feedback_random_unit() * 200.0F + 50.0F ;
	feedback_scale( &position[ 0 ], scale ) ;
	position[ 1 ] = position[ 0 ] ;
	position[ 1 ].vx = -position[ 1 ].vx ;
	feedback_transform( &position[ 0 ], MGS00_PlayerMatrix ) ;
	feedback_transform( &position[ 1 ], MGS00_PlayerMatrix ) ;
	feedback_random_rotation( &rotation[ 0 ] ) ;
	feedback_random_rotation( &rotation[ 1 ] ) ;
	MGS00_FrameFeedbackTestPair( 0, MGS00_PlayerBody, 2,
		position, rotation ) ;
}

static void feedback_copy_debug_model( MGS00_FRAME_FEEDBACK_WORK *work )
{
	static char const *const disableJoint[] = {
		"MESH_head", "MESH_Rsld", "MESH_Lsld", "MESH_Rarm",
		"MESH_Larm", "MESH_chest", "MESH_spine", "MESH_waist",
		"MESH_Lleg", "MESH_Rleg", "MESH_waist_cloth"
	} ;
	static char const *const enableJoint[] = {
		"MESH_openhead", "MESH_neckU", "MESH_neckF", "MESH_LchestU",
		"MESH_LchestF", "MESH_RchestU", "MESH_RchestF",
		"MESH_LspineU", "MESH_LspineF", "MESH_RspineU",
		"MESH_RspineF", "MESH_waistU", "MESH_waistF", "MESH_LarmU",
		"MESH_LarmF", "MESH_RarmU", "MESH_RarmF", "MESH_LthighU",
		"MESH_LthighF", "MESH_RthighU", "MESH_RthighF",
		"MESH_RarmBLD", "MESH_LarmBLD", "MESH_headBLD", "MESH_inside"
	} ;
	AN_MODEL *dst, *src ;
	int i ;

	dst = work->debugModel ;
	src = MGS00_PlayerBody ;
	for( i = 0 ; i < ( int )( sizeof( disableJoint ) /
	     sizeof( disableJoint[ 0 ] ) ) ; i++ ){
		AN_DisableJoint( dst, STR_Strcode(
			( u_char const * )disableJoint[ i ] ) ) ;
	}
	for( i = 0 ; i < ( int )( sizeof( enableJoint ) /
	     sizeof( enableJoint[ 0 ] ) ) ; i++ ){
		AN_EnableJoint( dst, STR_Strcode(
			( u_char const * )enableJoint[ i ] ) ) ;
	}
	memcpy( &dst->local, &src->local, sizeof( FMATRIX ) ) ;
	for( i = 0 ; i < dst->matrixCount ; i++ ){
		memcpy( &dst->worldMats[ i ], &src->worldMats[ i ],
			sizeof( FMATRIX ) ) ;
	}
	memcpy( dst->light, src->light, sizeof( FMATRIX ) * 2 ) ;
	dst->fade = ( u_char )-6 ;
}

static void feedback_test_attach( MGS00_FRAME_FEEDBACK_WORK *work )
{
	FVECTOR position, rotation ;
	u_int status ;
	int i ;

	status = 0 ;
	feedback_copy_debug_model( work ) ;
	for( i = 0 ; i < MGS00_FEEDBACK_DEBUG_SLOT_COUNT ; i++ ){
		if( work->debugHandle[ i ] >= 0 ){
			position.vx = feedback_random_signed() ;
			position.vy = feedback_random_unit() + 0.001F ;
			position.vz = feedback_random_unit() + 1.0F ;
			position.vw = 0.0F ;
			feedback_normalize( &position ) ;
			feedback_scale( &position, 300.0F ) ;
			feedback_transform( &position, MGS00_PlayerMatrix ) ;
			feedback_random_rotation( &rotation ) ;
			MGS00_FrameFeedbackTestAttach( work->debugHandle[ i ],
				work->debugModel, 1, &position, &rotation, &status ) ;
		}
		if( ( status & 0x180 ) == 0x180 ) break ;
	}
}

static u_long64 feedback_rgbaq( FVECTOR const *color, int alpha )
{
	return MGS00_FEEDBACK_Q_ONE |
		( u_long64 )( int )color->vx |
		( ( u_long64 )( int )color->vy << 8 ) |
		( ( u_long64 )( int )color->vz << 16 ) |
		( ( u_long64 )alpha << 24 ) ;
}

static void Act( void *actorContext )
{
	MGS00_FRAME_FEEDBACK_WORK *work = actorContext ;

	FVECTOR subtractColor, addColor ;
	MGS00_FEEDBACK_STATE_PACKET *packet ;
	float rate ;

	if( work->flags & MGS00_FEEDBACK_FLAG_EDIT ){
		feedback_edit_colors( work ) ;
	}
	if( ( work->flags & MGS00_FEEDBACK_FLAG_TEST_MODEL ) &&
	    feedback_test_pressed() ){
		feedback_test_model() ;
	}
	if( ( work->flags & MGS00_FEEDBACK_FLAG_TEST_PAIR ) &&
	    feedback_test_pressed() ){
		feedback_test_pair() ;
	}
	if( ( work->flags & MGS00_FEEDBACK_FLAG_TEST_ATTACH ) &&
	    feedback_test_pressed() ){
		feedback_test_attach( work ) ;
	}

	subtractColor = work->subtractColor ;
	addColor = work->addColor ;
	if( work->flags & MGS00_FEEDBACK_FLAG_TRANSITION ){
		work->transitionTime -= 5 ;
		if( work->transitionTime < 0 ){
			work->transitionTime = 0 ;
			work->flags &= ~MGS00_FEEDBACK_FLAG_TRANSITION ;
		}
		rate = 1.0F - ( float )work->transitionTime /
			( float )work->transitionDuration ;
		MGS00_InterpolateScreenTransition( &subtractColor, &addColor,
			&work->transitionSubtract, &work->transitionAdd, rate ) ;
	}

	if( addColor.vw == 0.0F ){
		work->dmapack->flag |= DG_DMAPACK_INVISIBLE0 ;
	}else{
		work->dmapack->flag &= ~DG_DMAPACK_INVISIBLE0 ;
	}
	packet = work->subtractPacket[ DG_Clock ] ;
	packet->rgbaq = feedback_rgbaq( &subtractColor, 128 ) ;
	packet = work->addPacket[ DG_Clock ] ;
	packet->rgbaq = feedback_rgbaq( &addColor,
			( int )addColor.vw ) ;
	if( GS_Environment( "GS_TRACE_SCREEN_EFFECTS" ) != NULL ){
		fprintf( stderr, "[screen-feedback] frame=%u time=%d/%d "
			"subtract=%g,%g,%g add=%g,%g,%g,%g\n", ACT_FrameCount,
			work->transitionTime, work->transitionTime < 0 ? 0 :
			work->transitionDuration,
			subtractColor.vx, subtractColor.vy, subtractColor.vz,
			addColor.vx, addColor.vy, addColor.vz, addColor.vw ) ;
	}
}

static void ReleaseResources( MGS00_FRAME_FEEDBACK_WORK *work )
{
	if( work->packetMemory != NULL ) MEM_Free( work->packetMemory ) ;
	if( work->dmapack != NULL ){
		DG_DequeueDmapack( work->dmapack ) ;
		DG_FreeDmapack( work->dmapack ) ;
	}
	*feedback_handle() = 0 ;
	if( work->debugModel != NULL ){
		AN_RefreshFrame( work->debugModel ) ;
		AN_DestroyModel( work->debugModel ) ;
	}
}

static int GetResources( MGS00_FRAME_FEEDBACK_WORK *work,
	FVECTOR const *subtractColor, FVECTOR const *addColor,
	int offset, u_int flags )
{
	u_char *packetMemory ;
	AN_MODEL_RESOURCE *debugResource;
	u_long64 *packet ;
	u_int resource, modelId ;
	int frame, sourceFrame, i ;

	work->dmapack = NULL ;
	work->packetMemory = NULL ;
	work->subtractColor = *subtractColor ;
	work->addColor = *addColor ;
	work->flags = flags ;
	work->transitionTime = -1 ;

	packetMemory = ( u_char * )MEM_Alloc( MGS00_FEEDBACK_PACKET_ALLOC,
		2, 0x10 ) ;
	work->packetMemory = packetMemory ;
	if( packetMemory == NULL ) return -1 ;

	work->dmapack = DG_MakeDmapack2( MGS00_FEEDBACK_DMAPACK_FLAGS,
		MGS00_FEEDBACK_DMAPACK_PHASE, MGS00_FEEDBACK_DMAPACK_PRIORITY ) ;
	if( work->dmapack != NULL ){
		DG_QueueDmapack( work->dmapack, MGS00_FEEDBACK_CAMERA_ID ) ;
	}
	if( work->dmapack == NULL ){
		DBG_Printf( "ERR!! MAKE DMAPACK!!\n" ) ;
		return -1 ;
	}
	work->dmapack->packet[ 0 ] = packetMemory ;
	work->dmapack->packet[ 1 ] = packetMemory + MGS00_FEEDBACK_PACKET_SIZE ;

	for( frame = 0 ; frame < MGS00_FEEDBACK_PACKET_COUNT ; frame++ ){
		MGS00_FEEDBACK_DMA_VIF_HEADER *head ;

		packet = ( u_long64 * )( packetMemory +
			frame * MGS00_FEEDBACK_PACKET_SIZE ) ;
		head = ( MGS00_FEEDBACK_DMA_VIF_HEADER * )( void * )packet ;
		head->dmaTag = GS_DMA_TAG( GS_DMA_ID_CNT, 0x173 ) ;
		head->reserved04 = 0 ;
		head->reserved08 = 0 ;
		head->vifDirect = SCE_VIF1_SET_DIRECT( 0x173, 0 ) ;
		packet = make_zbuf( packet + 2, 0x0000000131000100ULL ) ;
		packet = make_frame( packet, 0x0000000000080180ULL ) ;
		sourceFrame = ( flags & MGS00_FEEDBACK_FLAG_FLIP ) ?
			1 - frame : frame ;
		packet = make_screen_grid( packet, 0x116,
			0x000000800000006aULL, 0x3f80000080808080ULL,
			0x00000006a8020000ULL | ( ( u_long64 )sourceFrame << 12 ),
			0x0000000000030000ULL, 0x0000070000800000ULL, 0 ) ;
		work->subtractPacket[ frame ] =
			( MGS00_FEEDBACK_STATE_PACKET * )packet ;
		packet = make_screen_state( packet, 0x146,
			0x0000008000000042ULL, 0x3f800000805a5a5aULL,
			0, 0x0000070000800000ULL, 0x0000000000030000ULL ) ;
		packet = make_feedback_strip( packet ) ;
		work->addPacket[ frame ] =
			( MGS00_FEEDBACK_STATE_PACKET * )packet ;
		packet = make_screen_state( packet, 0x156,
			0x0000001800000048ULL, 0x3f80000020808080ULL,
			0x00000006a8023000ULL, 0x0000070000800000ULL,
			0x0000000000030000ULL ) ;
		packet = make_frame( packet,
			0x0000000000080000ULL | ( ( u_long64 )frame << 7 ) ) ;
		packet = make_feedback_quadrants( packet, offset ) ;
		packet[ 0 ] = MGS00_GIFTAG_PACKED1( 1 ) ;
		packet[ 1 ] = GS_GIF_REG_AD ;
		packet[ 2 ] = 0 ;
		packet[ 3 ] = GS_REG_TEXFLUSH ;
		packet = make_zbuf( packet + 4, 0x0000000031000100ULL ) ;
		head = ( MGS00_FEEDBACK_DMA_VIF_HEADER * )( void * )packet ;
		head->dmaTag = GS_DMA_TAG( GS_DMA_ID_RET, 0 ) ;
		head->reserved04 = 0 ;
		head->reserved08 = 0 ;
		head->vifDirect = 0 ;
	}

	work->editIndex = 0 ;
	work->debugModel = NULL ;
	modelId = STR_Strcode( ( u_char const * )"police_test00" ) ;
	resource = modelId & FS_RESID_MASK ;
	debugResource = AN_GetModelResource(
		FS_RESID_KEY( FS_RESID_MODEL_A, resource ) );
	if( debugResource == NULL ){
		DBG_Printf( "ERR NO MODEL MDC DATA<%d>\n", modelId ) ;
		debugResource = AN_GetModelResource(
			FS_RESID_KEY( FS_RESID_MODEL_B, resource ) );
		if( debugResource == NULL ){
			DBG_Printf( "ERR NO MODEL MDB DATA<%d>\n", modelId ) ;
		}
	}
	if( debugResource != NULL ){
		work->debugModel = AN_CreateModel( debugResource, 0 ) ;
		if( work->debugModel != NULL ) AN_SetFrame( work->debugModel, 0 ) ;
	}
	work->debugModel->localSource = &work->debugMatrix[ 0 ] ;
	work->debugModel->createFlags |= MGS00_FEEDBACK_MODEL_DRAW_FLAG ;
	for( i = 0 ; i < MGS00_FEEDBACK_DEBUG_SLOT_COUNT ; i++ ){
		work->debugHandle[ i ] = i ;
	}
	return 0 ;
}

static void Die( void *actorContext,
	u_long flags )
{
	MGS00_FRAME_FEEDBACK_WORK *work = actorContext ;

	work->actor.vtable = &FrameFeedbackVtable ;
	ReleaseResources( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
	    ( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

static u_long NewFrameFeedback( FVECTOR const *subtractColor,
	FVECTOR const *addColor, int offset, u_int flags )
{
	MGS00_FRAME_FEEDBACK_WORK *work ;
	u_long handle ;

	work = ( MGS00_FRAME_FEEDBACK_WORK * )MEM_Alloc(
		MGS00_FEEDBACK_WORK_SIZE, 2, 0x10 ) ;
	if( work != NULL ){
		FrameFeedbackConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, MGS00_FEEDBACK_ACTOR_KIND,
		MGS00_FEEDBACK_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( GetResources( work, subtractColor, addColor, offset, flags ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

u_long MGS00_NewFrameFeedback( void )
{
	FVECTOR subtractColor = { 128.0F, 128.0F, 128.0F, 0.0F } ;
	FVECTOR addColor = { 128.0F, 128.0F, 128.0F, 64.0F } ;
	u_long handle ;
	u_int flags ;
	int offset ;

	if( GCL_GetOption( 'c' ) != NULL ){
		subtractColor.vx = ( float )GCL_GetNextInt() ;
		subtractColor.vy = ( float )GCL_GetNextInt() ;
		subtractColor.vz = ( float )GCL_GetNextInt() ;
		addColor.vx = ( float )GCL_GetNextInt() ;
		addColor.vy = ( float )GCL_GetNextInt() ;
		addColor.vz = ( float )GCL_GetNextInt() ;
	}
	offset = GCL_GetOptionValue( 'p', 2 ) ;
	addColor.vw = ( float )GCL_GetOptionValue( 'a', 64 ) ;
	flags = GCL_GetOption( 'm' ) != NULL ? 2 : 0 ;
	if( GCL_GetOption( 'b' ) != NULL ) flags |= MGS00_FEEDBACK_FLAG_FLIP ;

	handle = 0 ;
	if( *feedback_handle() == 0 ){
		handle = NewFrameFeedback( &subtractColor, &addColor, offset, flags ) ;
		*feedback_handle() = handle ;
	}
	return handle ;
}
