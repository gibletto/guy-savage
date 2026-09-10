#include "pc_runtime.h"
#include "frame_feedback_impact.h"
#include "break_callback_splatter.h"
#include "frame_feedback_arc.h"
#include "frame_feedback_effects.h"
#include "overlay_helpers.h"
#include "stage_math.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libhzx/libhzx.h"
#include "../../system/libmt/libmt.h"
#include "../../system/libsnd/libsnd.h"

#include <math.h>
#include <limits.h>
#include <stddef.h>
#include <string.h>

#include "script_lists.h"
#include <stdio.h>
#include <stdlib.h>

#define MGS00_IMPACT_NORMAL_EPSILON	1.0e-12F
#define MGS00_IMPACT_PI			3.1415927F
#define MGS00_IMPACT_TWO_PI		6.2831855F
#define MGS00_DEBRIS_WORK_SIZE		( 0x30 + 12 * sizeof( void * ) )
#define MGS00_DEBRIS_RECORD_SIZE	0x50

typedef struct _MGS00_DEBRIS_RECORD {
	FVECTOR position ;
	FVECTOR velocity ;
	FVECTOR rotation ;
	FVECTOR angularVelocity ;
	float scaleX, scaleY, scaleZ ;
	u_int color ;
} MGS00_DEBRIS_RECORD ;

typedef struct _MGS00_DEBRIS_WORK {
	ACT_NODE actor ;
	AN_VERTEX_BLOCK *vertexBlock ;
	int count ;
	u_int flags ;
	float gravity ;
	float damping ;
	int life ;
	int initialLife ;
	MGS00_DEBRIS_RECORD *record ;
} MGS00_DEBRIS_WORK ;

static int MGS00_NativeStaticTraceInitialized ;
static int MGS00_NativeStaticTraceEnabled ;
static u_int MGS00_NativeStaticTraceFrom ;
static u_int MGS00_NativeStaticTraceTo ;
static u_int MGS00_NativeStaticTraceLimit ;
static u_int MGS00_NativeStaticTraceCount ;

static int MGS00_NativeStaticTraceTake( void )
{
	char const *fromText, *toText, *limitText ;
	if( MGS00_NativeStaticTraceInitialized == 0 ){
		MGS00_NativeStaticTraceInitialized = 1 ;
		MGS00_NativeStaticTraceEnabled = GS_Environment(
			"GS_TRACE_STATIC_RUNTIME" ) != NULL ;
		fromText = GS_Environment( "GS_TRACE_STATIC_RUNTIME_FROM" ) ;
		toText = GS_Environment( "GS_TRACE_STATIC_RUNTIME_TO" ) ;
		limitText = GS_Environment( "GS_TRACE_STATIC_RUNTIME_LIMIT" ) ;
		MGS00_NativeStaticTraceFrom = fromText != NULL ?
			( u_int )strtoul( fromText, NULL, 0 ) : 0U ;
		MGS00_NativeStaticTraceTo = toText != NULL ?
			( u_int )strtoul( toText, NULL, 0 ) : 0xffffffffU ;
		MGS00_NativeStaticTraceLimit = limitText != NULL ?
			( u_int )strtoul( limitText, NULL, 0 ) : 512U ;
	}
	if( MGS00_NativeStaticTraceEnabled == 0 ||
		ACT_FrameCount < MGS00_NativeStaticTraceFrom ||
		ACT_FrameCount > MGS00_NativeStaticTraceTo ||
		MGS00_NativeStaticTraceCount >= MGS00_NativeStaticTraceLimit ) return 0 ;
	MGS00_NativeStaticTraceCount++ ;
	return 1 ;
}

static void MGS00_NativeStaticTraceDebris( char const *event,
	MGS00_DEBRIS_WORK const *work, u_int modelId, int reason )
{
	if( !MGS00_NativeStaticTraceTake() ) return ;
	fprintf( stderr,
		"[static] frame=%u event=debris-%s model=%08x reason=%d "
		"count=%d life=%d initial=%d flags=%08x block=%p qwc=%d\n",
		ACT_FrameCount, event, modelId, reason,
		work != NULL ? work->count : 0,
		work != NULL ? work->life : 0,
		work != NULL ? work->initialLife : 0,
		work != NULL ? work->flags : 0,
		work != NULL ? work->vertexBlock : NULL,
		work != NULL && work->vertexBlock != NULL ? work->vertexBlock->qwc : 0 ) ;
}

typedef char mgs00_debris_record_layout_check[
	sizeof( MGS00_DEBRIS_RECORD ) == MGS00_DEBRIS_RECORD_SIZE &&
	offsetof( MGS00_DEBRIS_RECORD, angularVelocity ) == 0x30 &&
	offsetof( MGS00_DEBRIS_RECORD, color ) == 0x4c ? 1 : -1 ] ;
typedef char mgs00_debris_work_layout_check[
	sizeof( MGS00_DEBRIS_WORK ) == MGS00_DEBRIS_WORK_SIZE &&
	offsetof( MGS00_DEBRIS_WORK, vertexBlock ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_DEBRIS_WORK, record ) == 0x30 + 11 * sizeof( void * ) ? 1 : -1 ] ;

static void DebrisAct( void *actorContext ) ;
static void DebrisDie( void *actorContext, u_long flags ) ;

static ACT_VTABLE const DebrisVtable = {
	.destroy = DebrisDie,
	.update = DebrisAct
} ;

static void DebrisConstruct( MGS00_DEBRIS_WORK *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &DebrisVtable ;
	work->record = NULL ;
	work->vertexBlock = NULL ;
}

static void *impact_scratch( u_int offset )
{
	return GS_NativeScratchpad + offset ;
}

static u_int impact_random( void )
{
	random_seed = random_seed * MGS00_RANDOM_MULTIPLIER + 1U ;
	return random_seed ;
}

static float impact_random_word_unit( u_int word )
{
	union { u_int word ; float value ; } random ;

	random.word = ( word & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_ONE ;
	return random.value - 1.0F ;
}

static float impact_random_unit( void )
{
	return impact_random_word_unit( impact_random() ) ;
}

static float impact_random_signed( void )
{
	union { u_int word ; float value ; } random ;

	random.word = ( impact_random() & MGS00_RANDOM_MANTISSA ) |
		MGS00_RANDOM_TWO ;
	return random.value - 3.0F ;
}

static void impact_unit_matrix( FMATRIX *matrix )
{
	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ; matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ; matrix->m[ 3 ][ 3 ] = 1.0F ;
}

static void impact_transform_direction( FVECTOR *destination,
	FMATRIX const *matrix, FVECTOR const *source )
{
	FVECTOR input ;

	input = *source ;
	destination->vx = matrix->m[ 0 ][ 0 ] * input.vx +
		matrix->m[ 1 ][ 0 ] * input.vy + matrix->m[ 2 ][ 0 ] * input.vz ;
	destination->vy = matrix->m[ 0 ][ 1 ] * input.vx +
		matrix->m[ 1 ][ 1 ] * input.vy + matrix->m[ 2 ][ 1 ] * input.vz ;
	destination->vz = matrix->m[ 0 ][ 2 ] * input.vx +
		matrix->m[ 1 ][ 2 ] * input.vy + matrix->m[ 2 ][ 2 ] * input.vz ;
	destination->vw = matrix->m[ 0 ][ 3 ] * input.vx +
		matrix->m[ 1 ][ 3 ] * input.vy + matrix->m[ 2 ][ 3 ] * input.vz ;
}

static void DebrisBuildInitialMatrix( FMATRIX *matrix,
	MGS00_DEBRIS_RECORD const *record )
{
	impact_unit_matrix( matrix ) ;
	MT_RotMatrixZ( matrix, matrix, record->rotation.vz ) ;
	MT_RotMatrixX( matrix, matrix, record->rotation.vx ) ;
	MT_RotMatrixY( matrix, matrix, record->rotation.vy ) ;
	matrix->m[ 3 ][ 0 ] = record->position.vx ;
	matrix->m[ 3 ][ 1 ] = record->position.vy ;
	matrix->m[ 3 ][ 2 ] = record->position.vz ;
	matrix->m[ 3 ][ 3 ] = 128.0F ;
	matrix->m[ 0 ][ 0 ] *= record->scaleX ;
	matrix->m[ 0 ][ 1 ] *= record->scaleX ;
	matrix->m[ 0 ][ 2 ] *= record->scaleX ;
	matrix->m[ 0 ][ 3 ] *= record->scaleX ;
	matrix->m[ 1 ][ 0 ] *= record->scaleY ;
	matrix->m[ 1 ][ 1 ] *= record->scaleY ;
	matrix->m[ 1 ][ 2 ] *= record->scaleY ;
	matrix->m[ 1 ][ 3 ] *= record->scaleY ;
	matrix->m[ 2 ][ 0 ] *= record->scaleZ ;
	matrix->m[ 2 ][ 1 ] *= record->scaleZ ;
	matrix->m[ 2 ][ 2 ] *= record->scaleZ ;
	matrix->m[ 2 ][ 3 ] *= record->scaleZ ;
	matrix->m[ 0 ][ 3 ] = ( float )( record->color & 0xffU ) ;
	matrix->m[ 1 ][ 3 ] = ( float )( record->color >> 8 & 0xffU ) ;
	matrix->m[ 2 ][ 3 ] = ( float )( record->color >> 16 & 0xffU ) ;
}

static int DebrisInit( float gravity, float damping,
	MGS00_DEBRIS_WORK *work, u_int modelId, u_int flags, int count,
	int life, int initialLife, MGS00_DEBRIS_RECORD const *source )
{
	FS_RESOURCE resource ;
	FMATRIX *matrix ;
	FVECTOR upper, lower ;
	int i ;

	work->flags = flags ; work->life = life ; work->initialLife = initialLife ;
	work->gravity = gravity ; work->damping = damping ;
	work->record = NULL ; work->vertexBlock = NULL ; work->count = count ;
	if( count < 0 || count > INT_MAX / ( int )sizeof( MGS00_DEBRIS_RECORD ) ||
		( count != 0 && source == NULL ) ) return -1 ;
	work->record = ( MGS00_DEBRIS_RECORD * )MEM_Alloc(
		count * sizeof( MGS00_DEBRIS_RECORD ), 2, 0x10 ) ;
	if( work->record == NULL ){
		MGS00_NativeStaticTraceDebris( "init-fail", work, modelId, 1 ) ;
		return -1 ;
	}
	MGS00_CopyMeshStream( work->record, source,
		sizeof( MGS00_DEBRIS_RECORD ), count ) ;
	resource = FS_GetResource(
		( modelId & 0x00ffffffU ) | 0x22000000U ) ;
	if( resource.data == NULL ){
		MGS00_NativeStaticTraceDebris( "init-fail", work, modelId, 2 ) ;
		return -1 ;
	}
	work->vertexBlock = AN_CreateVertexClone( resource.data, resource.size, 10, count ) ;
	if( work->vertexBlock == NULL ){
		MGS00_NativeStaticTraceDebris( "init-fail", work, modelId, 3 ) ;
		return -1 ;
	}
	AN_RegisterVertexBlock( work->vertexBlock, 0 ) ;
	matrix = work->vertexBlock->slots ;
	for( i = 0 ; i < count ; i++ ){
		DebrisBuildInitialMatrix( &matrix[ i ], &work->record[ i ] ) ;
		if( ( flags & 3U ) == 3U && ( i & 1 ) != 0 ){
			upper = work->record[ i ].position ; upper.vy += 20.0F ;
			upper.vw = 1.0F ;
			lower = work->record[ i ].position ; lower.vy -= 40.0F ;
			lower.vw = 1.0F ;
			MGS00_NewJointArc( &matrix[ i ], &upper, &lower ) ;
		}
	}
	MGS00_NativeStaticTraceDebris( "init-ok", work, modelId, 0 ) ;
	return 0 ;
}

static void DebrisAct( void *actorContext )
{
	MGS00_DEBRIS_WORK *work = actorContext ;

	MGS00_DEBRIS_RECORD *record ;
	FMATRIX *matrix, reflection ;
	FVECTOR line[ 3 ], hit, axisAngle ;
	COL_POLY *polygon ;
	u_int textureId ;
	float scale ;
	int i ;

	matrix = work->vertexBlock->slots ;
	record = work->record ;
	for( i = 0 ; i < work->count ; i++, record++, matrix++ ){
		if( ( work->flags & 2U ) == 0 || record->rotation.vw < 1.0F ){
			impact_unit_matrix( matrix ) ;
			MT_RotMatrixZ( matrix, matrix, record->rotation.vz ) ;
			MT_RotMatrixX( matrix, matrix, record->rotation.vx ) ;
			MT_RotMatrixY( matrix, matrix, record->rotation.vy ) ;
			line[ 0 ] = record->position ;
			matrix->m[ 3 ][ 0 ] = record->position.vx ;
			matrix->m[ 3 ][ 1 ] = record->position.vy ;
			matrix->m[ 3 ][ 2 ] = record->position.vz ;
			matrix->m[ 3 ][ 3 ] = record->position.vw ;
			matrix->m[ 0 ][ 0 ] *= record->scaleX ;
			matrix->m[ 0 ][ 1 ] *= record->scaleX ;
			matrix->m[ 0 ][ 2 ] *= record->scaleX ;
			matrix->m[ 0 ][ 3 ] *= record->scaleX ;
			matrix->m[ 1 ][ 0 ] *= record->scaleY ;
			matrix->m[ 1 ][ 1 ] *= record->scaleY ;
			matrix->m[ 1 ][ 2 ] *= record->scaleY ;
			matrix->m[ 1 ][ 3 ] *= record->scaleY ;
			matrix->m[ 2 ][ 0 ] *= record->scaleZ ;
			matrix->m[ 2 ][ 1 ] *= record->scaleZ ;
			matrix->m[ 2 ][ 2 ] *= record->scaleZ ;
			matrix->m[ 2 ][ 3 ] *= record->scaleZ ;
			record->position.vx += record->velocity.vx ;
			record->position.vy += record->velocity.vy ;
			record->position.vz += record->velocity.vz ;
			record->position.vw += record->velocity.vw ;
			record->velocity.vx *= work->damping ;
			record->velocity.vy *= work->damping ;
			record->velocity.vz *= work->damping ;
			record->velocity.vw *= work->damping ;
			record->velocity.vy += work->gravity ;
			record->rotation.vx += record->angularVelocity.vx ;
			record->rotation.vy += record->angularVelocity.vy ;
			record->rotation.vz += record->angularVelocity.vz ;
			record->rotation.vw += record->angularVelocity.vw ;
			if( record->rotation.vx > MGS00_IMPACT_PI ) record->rotation.vx -= MGS00_IMPACT_TWO_PI ;
			else if( record->rotation.vx < -MGS00_IMPACT_PI ) record->rotation.vx += MGS00_IMPACT_TWO_PI ;
			if( record->rotation.vy > MGS00_IMPACT_PI ) record->rotation.vy -= MGS00_IMPACT_TWO_PI ;
			else if( record->rotation.vy < -MGS00_IMPACT_PI ) record->rotation.vy += MGS00_IMPACT_TWO_PI ;
			if( record->rotation.vz > MGS00_IMPACT_PI ) record->rotation.vz -= MGS00_IMPACT_TWO_PI ;
			else if( record->rotation.vz < -MGS00_IMPACT_PI ) record->rotation.vz += MGS00_IMPACT_TWO_PI ;
		if( work->flags & 1U ){
			line[ 1 ] = record->position ;
			line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
			line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
			line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
			line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
				polygon = COL_LineCheck( line, &hit, 0x80U ) ;
				if( polygon != NULL ){
					record->position = hit ;
					matrix->m[ 3 ][ 0 ] = hit.vx ;
					matrix->m[ 3 ][ 1 ] = hit.vy ;
					matrix->m[ 3 ][ 2 ] = hit.vz ;
					matrix->m[ 3 ][ 3 ] = hit.vw ;
					axisAngle = polygon->normal ;
					axisAngle.vw = MGS00_IMPACT_PI ;
					MGS00_QuatSetValue( &axisAngle, &axisAngle ) ;
					MT_QuatToMatrix( &reflection, &axisAngle ) ;
					impact_transform_direction( &record->velocity,
						&reflection, &record->velocity ) ;
					if( ( work->flags & 2U ) == 0 ){
						scale = -0.4F ;
					}else{
						record->rotation.vw += impact_random_unit() * 2.0F ;
						scale = impact_random_unit() * -0.1F ;
					}
					record->velocity.vx *= scale ;
					record->velocity.vy *= scale ;
					record->velocity.vz *= scale ;
					record->velocity.vw *= scale ;
					textureId = STR_Strcode( ( u_char const * )"blood_03_alp" ) ;
					MGS00_NewBloodDecal( 300.0F, &record->position,
						&record->velocity, polygon, 1, 8, 1, 0, textureId ) ;
				}
			}
		}
		matrix->m[ 3 ][ 3 ] = 128.0F ;
		matrix->m[ 0 ][ 3 ] = ( float )( record->color & 0xffU ) ;
		matrix->m[ 1 ][ 3 ] = ( float )( record->color >> 8 & 0xffU ) ;
		matrix->m[ 2 ][ 3 ] = ( float )( record->color >> 16 & 0xffU ) ;
		if( work->life < work->initialLife ){
			matrix->m[ 3 ][ 3 ] = ( ( float )work->life * 128.0F ) /
				( float )work->initialLife ;
		}
	}
	work->life -= 6 ;
	if( work->life < 0 ) ACT_DestroyNode( &work->actor ) ;
}

static void DebrisRelease( MGS00_DEBRIS_WORK *work )
{
	if( work->record != NULL ){
		MEM_Free( work->record ) ;
		work->record = NULL ;
	}
	if( work->vertexBlock != NULL ){
		AN_UnregisterVertexBlock( work->vertexBlock ) ;
		AN_FreeVertexBlock( work->vertexBlock ) ;
		work->vertexBlock = NULL ;
	}
}

static void DebrisDie( void *actorContext, u_long flags )
{
	MGS00_DEBRIS_WORK *work = actorContext ;

	work->actor.vtable = &DebrisVtable ;
	DebrisRelease( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ) MEM_Free( work ) ;
}

static u_long NewDebris( float gravity, float damping, u_int modelId,
	u_int flags, int count, int life, int initialLife,
	MGS00_DEBRIS_RECORD const *record )
{
	MGS00_DEBRIS_WORK *work ;
	u_long handle ;

	work = ( MGS00_DEBRIS_WORK * )MEM_Alloc( sizeof( *work ), 2, 0x10 ) ;
	if( work != NULL ) DebrisConstruct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, 4, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	if( DebrisInit( gravity, damping, work, modelId, flags, count,
		life, initialLife, record ) < 0 ){
		ACT_DestroyNode( &work->actor ) ; return 0 ;
	}
	return handle ;
}

void MGS00_NewDebrisScatter( float speed, float speedScale,
	float angleDegrees, float gravity, float damping, FVECTOR const *position,
	FVECTOR const *direction, FVECTOR const *scaleBase,
	FVECTOR const *scaleRange, u_int colorBase, u_int colorRange,
	int life, int initialLife, u_int modelId, u_int flags,
	int count )
{
	MGS00_DEBRIS_RECORD *record ;
	FVECTOR axis, quaternion ;
	FMATRIX rotation ;
	u_int redRange, greenRange, blueRange ;
	u_int redBase, greenBase, blueBase ;
	u_int randomRed, randomGreen, randomBlue ;
	float lengthSquared, inverse, radians ;
	int i ;

	if( count < 0 || ( u_int )count > GS_SCRATCHPAD_SIZE / sizeof( MGS00_DEBRIS_RECORD ) ||
		position == NULL || direction == NULL || scaleBase == NULL ||
		scaleRange == NULL ) return ;

	if( GS_Environment( "GS_TRACE_REACTION_CONSTRUCTORS" ) != NULL ){
		fprintf( stderr, "[reaction-ctor] frame=%u type=debris-scatter "
			"position=(%g,%g,%g) model=%08x count=%d life=%d flags=%08x\n",
			ACT_FrameCount, position->vx, position->vy, position->vz,
			modelId, count, life, flags ) ;
	}

	redRange = colorRange & 0xffU ;
	greenRange = colorRange >> 8 & 0xffU ;
	blueRange = colorRange >> 16 & 0xffU ;
	if( redRange == 0 ) redRange = 1 ;
	if( greenRange == 0 ) greenRange = 1 ;
	if( blueRange == 0 ) blueRange = 1 ;
	redBase = colorBase & 0xffU ;
	greenBase = colorBase >> 8 & 0xffU ;
	blueBase = colorBase >> 16 & 0xffU ;
	record = ( MGS00_DEBRIS_RECORD * )impact_scratch( 0 ) ;
	speed *= speedScale ;
	for( i = 0 ; i < count ; i++, record++ ){
		randomRed = impact_random() ;
		randomGreen = impact_random() ;
		randomBlue = impact_random() ;
		record->position = *position ;
		record->scaleX = scaleBase->vx + scaleRange->vx * impact_random_unit() ;
		record->scaleY = scaleBase->vy + scaleRange->vy * impact_random_unit() ;
		record->scaleZ = scaleBase->vz + scaleRange->vz * impact_random_unit() ;
		record->color =
			( ( redBase + ( randomRed >> 8 ) % redRange ) & 0xffU ) |
			( ( ( greenBase + ( randomGreen >> 8 ) % greenRange ) & 0xffU ) << 8 ) |
			( ( ( blueBase + ( randomBlue >> 8 ) % blueRange ) & 0xffU ) << 16 ) |
			0x80000000U ;
		record->rotation.vx = impact_random_signed() * MGS00_IMPACT_PI ;
		record->rotation.vy = impact_random_signed() * MGS00_IMPACT_PI ;
		record->rotation.vz = impact_random_signed() * MGS00_IMPACT_PI ;
		record->rotation.vw = 0.0F ;
		record->angularVelocity.vx =
			impact_random_signed() * MGS00_IMPACT_PI * 0.1F ;
		record->angularVelocity.vy =
			impact_random_signed() * MGS00_IMPACT_PI * 0.1F ;
		record->angularVelocity.vz =
			impact_random_signed() * MGS00_IMPACT_PI * 0.1F ;
		record->angularVelocity.vw = 0.0F ;
		lengthSquared = direction->vx * direction->vx +
			direction->vy * direction->vy + direction->vz * direction->vz ;
		if( lengthSquared > MGS00_IMPACT_NORMAL_EPSILON ){
			inverse = 1.0F / sqrtf( lengthSquared ) ;
			record->velocity.vx = direction->vx * inverse ;
			record->velocity.vy = direction->vy * inverse ;
			record->velocity.vz = direction->vz * inverse ;
			record->velocity.vw = direction->vw * inverse ;
		}
		axis.vx = impact_random_signed() ;
		axis.vy = impact_random_signed() ;
		axis.vz = impact_random_signed() ;
		axis.vw = 0.0F ;
		if( axis.vx == 0.0F && axis.vy == 0.0F && axis.vz == 0.0F ){
			axis.vz = 1.0F ;
		}
		lengthSquared = axis.vx * axis.vx + axis.vy * axis.vy +
			axis.vz * axis.vz ;
		if( lengthSquared > MGS00_IMPACT_NORMAL_EPSILON ){
			inverse = 1.0F / sqrtf( lengthSquared ) ;
			axis.vx *= inverse ; axis.vy *= inverse ; axis.vz *= inverse ;
			axis.vw *= inverse ;
		}
		radians = impact_random_signed() *
			( angleDegrees * MGS00_IMPACT_PI / 180.0F ) ;
		axis.vw = radians ;
		MGS00_QuatSetValue( &quaternion, &axis ) ;
		MT_QuatNormalize( &quaternion, &quaternion ) ;
		MT_QuatToMatrix( &rotation, &quaternion ) ;
		impact_transform_direction( &record->velocity, &rotation,
			&record->velocity ) ;
		inverse = speed * impact_random_unit() ;
		record->velocity.vx *= inverse ;
		record->velocity.vy *= inverse ;
		record->velocity.vz *= inverse ;
		record->velocity.vw *= inverse ;
		record->velocity.vw = 0.0F ;
	}
	NewDebris( gravity, damping, modelId, flags, count, life,
		initialLife, ( MGS00_DEBRIS_RECORD * )impact_scratch( 0 ) ) ;
}

void MGS00_NewAttachImpact( u_int modelId, FVECTOR *position,
	FVECTOR *velocity, int life )
{
	FVECTOR scaleBase = { 0.8F, 0.8F, 0.8F, 0.0F } ;
	FVECTOR scaleRange = { 0.8F, 0.8F, 0.8F, 0.0F } ;
	FVECTOR scatter, line[ 3 ], hit ;
	COL_POLY *polygon ;
	u_int color, textureId ;
	int itemCount, item, i ;

	itemCount = MGS00_GetScriptListDebrisCount( ( int )modelId ) ;
	if( itemCount == 0 ){
		DBG_Printf( "warning : head fragment not registered\n" ) ;
		return ;
	}
	for( i = 0 ; i < life ; i++ ){
		item = MGS00_GetScriptListDebrisItem( ( int )modelId,
			( int )( impact_random() % ( u_int )itemCount ) ) ;
		color = ( i & 1 ) == 0 ? MGS00_GetImpactColor() : 0x8031a2c2U ;
		MGS00_NewDebrisScatter( 16.0F, 4.0F, 45.0F, -2.7222223F, 0.98F,
			position, velocity, &scaleBase, &scaleRange, color,
			0x01010101U, 1200, 300, ( u_int )item, 3U, 2 ) ;
	}
	for( i = 0 ; i < 16 ; i++ ){
		memset( &scatter, 0, sizeof( scatter ) ) ;
		scatter.vx = impact_random_signed() * 32.0F ;
		scatter.vz = impact_random_signed() * 32.0F ;
		scatter.vx += velocity->vx ;
		scatter.vy += velocity->vy ;
		scatter.vz += velocity->vz ;
		if( ( i & 2 ) == 0 ){
			MGS00_NewJointSplatter( position, &scatter,
				0x80ce5d3dU, 0x80ce5d3dU ) ;
		}
	}
	line[ 0 ] = *position ; line[ 0 ].vy += 100.0F ;
	line[ 1 ] = *position ; line[ 1 ].vy -= 3000.0F ;
	line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
	line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
	line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
	line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
	polygon = COL_LineCheck( line, &hit, 0 ) ;
	if( polygon != NULL ){
		hit.vy += 32.0F ;
		textureId = STR_Strcode( ( u_char const * )"blood_03_alp" ) ;
		MGS00_NewBloodDecal( 250.0F, &hit, velocity, polygon,
			1, 16, 4, 1, textureId ) ;
	}
	SD_Play3DObject( 0x1012U, NULL, NULL, position, NULL ) ;
}
