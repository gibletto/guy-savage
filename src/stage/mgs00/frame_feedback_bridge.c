#include "pc_runtime.h"
#include "stage_math.h"
#include "frame_feedback_bridge.h"
#include "frame_feedback_attach.h"
#include "frame_feedback_effects.h"
#include "frame_feedback_joint.h"
#include "break_callback_splatter.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libhzx/libhzx.h"

#include <math.h>
#include <stddef.h>

#include <stdio.h>
#include <stdlib.h>
#include "libsnd.h"

#define MGS00_ATTACH_BRIDGE_WORK_SIZE	( 0x20 + 12 * sizeof( void * ) )
#define MGS00_ATTACH_BRIDGE_ZERO_EPSILON 1.0e-6F
#define MGS00_ATTACH_BRIDGE_LENGTH_EPSILON 1.0e-12F
#define MGS00_ATTACH_BRIDGE_COLOR	0xdc001078U

typedef struct _MGS00_ATTACH_BRIDGE {
	ACT_NODE actor ;
	AN_MODEL *model ;
	int type ;
	int lifetime ;
	u_int reserved4c ;
} MGS00_ATTACH_BRIDGE ;

typedef char mgs00_attach_bridge_layout_check[
	sizeof( MGS00_ATTACH_BRIDGE ) == MGS00_ATTACH_BRIDGE_WORK_SIZE &&
	offsetof( MGS00_ATTACH_BRIDGE, model ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_ATTACH_BRIDGE, type ) == 0x18 + 11 * sizeof( void * ) &&
	offsetof( MGS00_ATTACH_BRIDGE, lifetime ) == 0x1c + 11 * sizeof( void * ) ? 1 : -1 ] ;

static void AttachBridgeAct( void *actorContext ) ;
static void AttachBridgeDie( void *actorContext, u_long flags ) ;

static ACT_VTABLE const AttachBridgeVtable = {
	.destroy = AttachBridgeDie,
	.update = AttachBridgeAct
} ;

static void AttachBridgeConstruct( MGS00_ATTACH_BRIDGE *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &AttachBridgeVtable ;
}

static u_int bridge_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1 ;
	return random_seed ;
}

static float bridge_random_unit( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( bridge_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float bridge_random_signed( void )
{
	union { u_int bits ; float value ; } random ;

	random.bits = ( bridge_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static void bridge_scale( FVECTOR *vector, float scale )
{
	vector->vx *= scale ;
	vector->vy *= scale ;
	vector->vz *= scale ;
	vector->vw *= scale ;
}

static void bridge_transform_direction( FVECTOR *output,
	FMATRIX const *matrix, FVECTOR const *input )
{
	output->vx = matrix->m[ 0 ][ 0 ] * input->vx +
		matrix->m[ 1 ][ 0 ] * input->vy +
		matrix->m[ 2 ][ 0 ] * input->vz ;
	output->vy = matrix->m[ 0 ][ 1 ] * input->vx +
		matrix->m[ 1 ][ 1 ] * input->vy +
		matrix->m[ 2 ][ 1 ] * input->vz ;
	output->vz = matrix->m[ 0 ][ 2 ] * input->vx +
		matrix->m[ 1 ][ 2 ] * input->vy +
		matrix->m[ 2 ][ 2 ] * input->vz ;
	output->vw = matrix->m[ 0 ][ 3 ] ;
}

static void bridge_transform_position( FVECTOR *output,
	FMATRIX const *matrix, FVECTOR const *input )
{
	output->vx = matrix->m[ 0 ][ 0 ] * input->vx +
		matrix->m[ 1 ][ 0 ] * input->vy +
		matrix->m[ 2 ][ 0 ] * input->vz + matrix->m[ 3 ][ 0 ] ;
	output->vy = matrix->m[ 0 ][ 1 ] * input->vx +
		matrix->m[ 1 ][ 1 ] * input->vy +
		matrix->m[ 2 ][ 1 ] * input->vz + matrix->m[ 3 ][ 1 ] ;
	output->vz = matrix->m[ 0 ][ 2 ] * input->vx +
		matrix->m[ 1 ][ 2 ] * input->vy +
		matrix->m[ 2 ][ 2 ] * input->vz + matrix->m[ 3 ][ 2 ] ;
	output->vw = matrix->m[ 3 ][ 3 ] ;
}

static void bridge_normalize( FVECTOR *vector )
{
	float lengthSquared, scale ;

	if( fabsf( vector->vx ) < MGS00_ATTACH_BRIDGE_ZERO_EPSILON &&
		fabsf( vector->vy ) < MGS00_ATTACH_BRIDGE_ZERO_EPSILON &&
		fabsf( vector->vz ) < MGS00_ATTACH_BRIDGE_ZERO_EPSILON ) return ;
	lengthSquared = vector->vx * vector->vx +
		vector->vy * vector->vy + vector->vz * vector->vz ;
	if( lengthSquared > MGS00_ATTACH_BRIDGE_LENGTH_EPSILON ){
		scale = 1.0F / sqrtf( lengthSquared ) ;
		bridge_scale( vector, scale ) ;
	}
}

static void BridgeTraceBlood( FVECTOR const *position )
{
	FVECTOR line[ 3 ], hit ;
	COL_POLY *polygon ;
	float radius ;

	if( ( bridge_random() >> 16 & 0x1fU ) == 0 ) return ;
	line[ 0 ] = *position ;
	line[ 1 ] = *position ;
	line[ 1 ].vy -= 1000.0F ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	polygon = COL_LineCheck( line, &hit, 0 ) ;
	if( polygon != NULL ){
		radius = bridge_random_unit() * 200.0F + 300.0F ;
		MGS00_NewBloodImpact( radius, &hit, polygon, 30, 0,
			STR_Strcode( ( u_char const * )"blood_03_alp" ) ) ;
	}
}

static void BridgeSpawnParticles( FVECTOR *position, FVECTOR *direction )
{
	if( ( bridge_random() >> 16 ) % 40 == 0 ){
		MGS00_NewJointSplatter( position, direction,
			MGS00_ATTACH_BRIDGE_COLOR, MGS00_ATTACH_BRIDGE_COLOR ) ;
	}
	if( ( bridge_random() >> 16 ) % 24 == 0 ){
		MGS00_NewImpactMist( position, direction ) ;
	}
}

static int BridgeMaybeBurst( MGS00_ATTACH_BRIDGE *work, float scale,
	FVECTOR *position, FVECTOR *direction, u_int randomMask )
{
	if( work->lifetime > 200 ){
		if( ( bridge_random() >> 16 & randomMask ) != 0 ) return 0 ;
		MGS00_NewJointBurst( scale, position, direction, 1 ) ;
	}
	return 1 ;
}

static FVECTOR *BridgeJointVector( MGS00_ATTACH_BRIDGE *work, int vectorIndex )
{
	int jointIndex ;

	jointIndex = vectorIndex / 4 ;
	jointIndex = MGS00_AttachModelResolveJoint( work->model, jointIndex ) ;
	if( GS_Environment( "GS_TRACE_ATTACH" ) != NULL && work->lifetime == 297 )
		fprintf( stderr, "[attach-effect-joint] frame=%u type=%d source=%d live=%d matrices=%d\n",
			ACT_FrameCount, work->type, vectorIndex / 4, jointIndex,
			work->model->matrixCount ) ;
	if( jointIndex < 0 ) return NULL ;
	return ( FVECTOR * )&work->model->worldMats[ jointIndex ].m[ vectorIndex % 4 ] ;
}

static void BridgeActJoint( MGS00_ATTACH_BRIDGE *work, int positionIndex,
	int directionIndex, float scale )
{
	FVECTOR *position, *axis ;
	FVECTOR direction ;

	position = BridgeJointVector( work, positionIndex ) ;
	axis = BridgeJointVector( work, directionIndex ) ;
	if( position == NULL || axis == NULL ) return ;
	if( !BridgeMaybeBurst( work, scale, position, axis, 0xfU ) ) return ;
	BridgeTraceBlood( position ) ;
	direction = *axis ;
	bridge_scale( &direction, 100.0F ) ;
	BridgeSpawnParticles( position, &direction ) ;
}

static void BridgeActOffsetJoint( MGS00_ATTACH_BRIDGE *work, float scale )
{
	FVECTOR *matrix ;
	FVECTOR position, direction ;

	matrix = BridgeJointVector( work, 8 ) ;
	if( matrix == NULL ) return ;
	direction.vx = matrix[ 0 ].vx + matrix[ 1 ].vx ;
	direction.vy = matrix[ 0 ].vy + matrix[ 1 ].vy ;
	direction.vz = matrix[ 0 ].vz + matrix[ 1 ].vz ;
	direction.vw = matrix[ 0 ].vw + matrix[ 1 ].vw ;
	position = matrix[ 3 ] ;
	position.vx += bridge_random_signed() * 50.0F ;
	position.vy += bridge_random_signed() * 50.0F ;
	position.vz += bridge_random_signed() * 50.0F ;
	if( !BridgeMaybeBurst( work, scale, &position, &direction, 0xfU ) ) return ;
	BridgeTraceBlood( &position ) ;
	direction = matrix[ 1 ] ;
	bridge_scale( &direction, 100.0F ) ;
	BridgeSpawnParticles( &position, &direction ) ;
}

static void BridgeActTransformed( MGS00_ATTACH_BRIDGE *work,
	int directionIndex, int positionIndex, float scale )
{
	FVECTOR *positionSource, *directionSource ;
	FMATRIX *matrix ;
	FVECTOR position, direction ;

	matrix = work->model->worldMats ;
	directionSource = BridgeJointVector( work, directionIndex ) ;
	positionSource = BridgeJointVector( work, positionIndex ) ;
	if( directionSource == NULL || positionSource == NULL ) return ;
	bridge_transform_direction( &direction, matrix, directionSource ) ;
	bridge_transform_position( &position, matrix, positionSource ) ;
	if( !BridgeMaybeBurst( work, scale, &position, &direction, 0xfU ) ) return ;
	BridgeTraceBlood( &position ) ;
	BridgeSpawnParticles( &position, &direction ) ;
}

static void BridgeActLongJoint( MGS00_ATTACH_BRIDGE *work )
{
	FVECTOR *position, *end ;
	FVECTOR direction ;

	position = BridgeJointVector( work, 3 ) ;
	end = BridgeJointVector( work, 19 ) ;
	if( position == NULL || end == NULL ) return ;
	direction.vx = position->vx - end->vx ;
	direction.vy = position->vy - end->vy ;
	direction.vz = position->vz - end->vz ;
	direction.vw = position->vw - end->vw ;
	bridge_normalize( &direction ) ;
	if( !BridgeMaybeBurst( work, 50.0F, position, &direction,
		0x1fU ) ) return ;
	BridgeTraceBlood( position ) ;
	BridgeSpawnParticles( position, &direction ) ;
}

static void AttachBridgeAct( void *actorContext )

{
	MGS00_ATTACH_BRIDGE *work = actorContext ;

	if( GS_Environment( "GS_TRACE_ATTACH" ) != NULL &&
		( ACT_FrameCount % 30 == 0 || work->lifetime < 0 ) )
		fprintf( stderr, "[attach-bridge] frame=%u type=%d life=%d\n",
			ACT_FrameCount, work->type, work->lifetime ) ;
	if( work->lifetime < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return ;
	}
	work->lifetime -= 3 ;
	switch( work->type ){
	case 0:
		BridgeActJoint( work, 19, 17, -20.0F ) ;
		break ;
	case 1:
		BridgeActJoint( work, 27, 25, 10.0F ) ;
		break ;
	case 2:
		BridgeActJoint( work, 47, 45, 10.0F ) ;
		break ;
	case 3:
		BridgeActOffsetJoint( work, -30.0F ) ;
		break ;
	case 4:
		BridgeActOffsetJoint( work, 30.0F ) ;
		break ;
	case 5:
		BridgeActTransformed( work, 62, 63, 30.0F ) ;
		break ;
	case 6:
		BridgeActTransformed( work, 78, 79, 18.0F ) ;
		break ;
	case 7:
		BridgeActLongJoint( work ) ;
		break ;
	default:
		break ;
	}
	bridge_random() ;
}

static void AttachBridgeRelease( MGS00_ATTACH_BRIDGE *work )

{
	( void )work ;
}

static int AttachBridgeInit( MGS00_ATTACH_BRIDGE *work, AN_MODEL *model,
	int type, int lifetime )
{
	work->lifetime = lifetime ;
	work->model = model ;
	work->type = type ;
	return 0 ;
}

u_long MGS00_NewAttachBridge( AN_MODEL *model, int type, int lifetime )

{
	MGS00_ATTACH_BRIDGE *work ;
	u_long handle ;
	float available, total ;

	available = ( float )( u_int )GV_GetFreeMemorySize( 2 ) ;
	total = ( float )MEM_GetTotalMemorySize( 2 ) ;
	if( !( MEM_GetDebugTag() < available / total ) ) return 0 ;
	work = ( MGS00_ATTACH_BRIDGE * )MEM_Alloc(
		MGS00_ATTACH_BRIDGE_WORK_SIZE, 2, 0x10 ) ;
	if( work != NULL ){
		AttachBridgeConstruct( work ) ;
	}
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( AttachBridgeInit( work, model, type, lifetime ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void AttachBridgeDie( void *actorContext,
	u_long flags )
{
	MGS00_ATTACH_BRIDGE *work = actorContext ;

	work->actor.vtable = &AttachBridgeVtable ;
	AttachBridgeRelease( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}
