/* The cloth simulation: John's coat and hair, and anything else pinned to a
   model's joints.  Vertices accumulate gravity, wind and the wearer's own
   motion, get pushed back out of the ellipsoids that stand in for the body,
   and are solved back onto their links before becoming joint matrices.
   cloth_presets.c holds the authored parameters this reads. */

#include "pc_runtime.h"
#include "waving_cloth.h"
#include "frame_feedback.h"
#include "overlay_collision.h"
#include "overlay_helpers.h"
#include "cloth_presets.h"
#include "cloth_collision_direct.h"
#include "model_binding.h"
#include "stage_math.h"
#include "wind_manager.h"
#include "../../include/packed_math.h"
#include "../../game/game.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libmt/libmt.h"

#include <math.h>
#include "mgs_mathf.h"
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define MGS00_WAVING_CLOTH_DEFAULT_P		0.001F
#define MGS00_WAVING_CLOTH_DEFAULT_INVERSE	999.9999F
#define MGS00_WAVING_CLOTH_DEFAULT_RECOVER	-0.0001F
#define MGS00_WAVING_CLOTH_DEFAULT_K		-1.0F
#define MGS00_WAVING_CLOTH_DEFAULT_GRAVITY	100
#define MGS00_WAVING_CLOTH_DEFAULT_XLIMIT	0.1F
#define MGS00_WAVING_CLOTH_DEFAULT_OVAL		1.2F
#define MGS00_WAVING_CLOTH_LINK_LENGTH		-50.0F
#define MGS00_WAVING_CLOTH_LINK_STEP		-2.722222F
#define MGS00_WAVING_CLOTH_ANGLE_SCALE		9.58738e-5F
#define MGS00_WAVING_CLOTH_INITIAL_PASSES	1
#define MGS00_WAVING_CLOTH_MAPPED_PASSES	7
#define MGS00_WAVING_CLOTH_DEFAULT_FLAGS	0x00000300U
#define MGS00_WAVING_CLOTH_ACTOR_KIND		6
#define MGS00_WAVING_CLOTH_ACTOR_PRIORITY	0x80
#define MGS00_WAVING_CLOTH_MATRIX_LIMIT		16
#define MGS00_WAVING_CLOTH_SCRATCH_SIZE		0x4000

#define MGS00_WAVING_CLOTH_SIGNAL_MODE		0x4001
#define MGS00_WAVING_CLOTH_SIGNAL_BLOOD_CREATE	0x4002
#define MGS00_WAVING_CLOTH_SIGNAL_BLOOD_ON	0x4003
#define MGS00_WAVING_CLOTH_SIGNAL_BLOOD_OFF	0x4004
#define MGS00_WAVING_CLOTH_SIGNAL_BLOOD_ALT	0x4005
#define MGS00_WAVING_CLOTH_SIGNAL_HIDE		0x4006
#define MGS00_WAVING_CLOTH_SIGNAL_SHOW		0x4007
#define MGS00_WAVING_CLOTH_SIGNAL_COPY_TARGET	0x4008
#define MGS00_WAVING_CLOTH_SIGNAL_COPY_JOINT	0x4009
#define MGS00_WAVING_CLOTH_BLOOD_OFF_SIGNAL	0
#define MGS00_WAVING_CLOTH_BLOOD_ON_SIGNAL	1
#define MGS00_WAVING_CLOTH_BLOOD_ALT_SIGNAL	2

typedef struct _MGS00_WAVING_CLOTH_SCRATCH {
	 	FMATRIX	matrix[ MGS00_WAVING_CLOTH_MATRIX_LIMIT ] ;
	 	FVECTOR	vector400 ;
	 	FVECTOR	vector410 ;
	 	FVECTOR	vector420 ;
	 	FVECTOR	vector430 ;
	 	FVECTOR	baseRotation[ MGS00_WAVING_CLOTH_MATRIX_LIMIT ] ;
	 	FVECTOR	gravity ;
	 	FMATRIX	*targetInverse ;
	 	FVECTOR	*force ;
	 	FVECTOR	*parentForce ;
	 	FVECTOR	*residualForce ;
	 	FVECTOR	*position ;
	 	FVECTOR	*rotation ;
	 	FMATRIX	*resultMatrix ;
	 	float	groundHeight ;
	 	float	collisionHeight ;
	 	int	grounded ;
	 	u_char	reserved578[ 8 ] ;
} MGS00_WAVING_CLOTH_SCRATCH ;

typedef char mgs00_waving_cloth_model_param_layout_check[
	sizeof( MGS00_WAVING_CLOTH_MODEL_PARAM ) == 0x1c &&
	offsetof( MGS00_WAVING_CLOTH_MODEL_PARAM, springU ) == 0x00 &&
	offsetof( MGS00_WAVING_CLOTH_MODEL_PARAM, pa ) == 0x04 &&
	offsetof( MGS00_WAVING_CLOTH_MODEL_PARAM, inverseSpringU ) == 0x08 &&
	offsetof( MGS00_WAVING_CLOTH_MODEL_PARAM, recoverU ) == 0x0c &&
	offsetof( MGS00_WAVING_CLOTH_MODEL_PARAM, gravity ) == 0x14 &&
	offsetof( MGS00_WAVING_CLOTH_MODEL_PARAM, xlimit ) == 0x18 ? 1 : -1 ] ;
typedef char mgs00_waving_cloth_work_layout_check[
	sizeof( MGS00_WAVING_CLOTH_WORK ) == 0x9a0 + 40 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, light ) == 4 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, rotationMatrix ) == 0x90 + 4 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, attachment ) == 0xd0 + 4 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, target ) == 0xd0 + 20 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, targetJoint ) == 0xd0 + 21 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, simulationPasses ) == 0x110 + 21 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, modelParam ) == 0x118 + 30 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, collisionJointCount ) == 0x140 + 30 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, forceDisplay ) == 0x164 + 30 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, boundModel ) == 0x170 + 30 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, simulationMode ) == 0x174 + 31 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, mappedLocal ) == 0x180 + 32 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, mappedWorld ) == 0x580 + 32 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, mappingCount ) == 0x980 + 32 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, messageId ) == 0x984 + 35 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, firstUpdate ) == 0x994 + 35 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, oozeBloodHandle ) == 0x998 + 36 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_WORK, copyTarget ) == 0x9a0 + 36 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_waving_cloth_layout_check[
	sizeof( MGS00_WAVING_CLOTH ) == 0x9b0 + 52 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH, work ) == 0x10 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_waving_cloth_sample_layout_check[
	sizeof( MGS00_CLOTH_PRESET ) == 0x20 &&
	offsetof( MGS00_CLOTH_PRESET, gravity ) == 0x14 ? 1 : -1 ] ;
typedef char mgs00_waving_cloth_scratch_layout_check[
	sizeof( MGS00_WAVING_CLOTH_SCRATCH ) == 0x560 + 8 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_SCRATCH, baseRotation ) == 0x440 &&
	offsetof( MGS00_WAVING_CLOTH_SCRATCH, gravity ) == 0x540 &&
	offsetof( MGS00_WAVING_CLOTH_SCRATCH, targetInverse ) == 0x550 &&
	offsetof( MGS00_WAVING_CLOTH_SCRATCH, resultMatrix ) == 0x550 + 6 * sizeof( void * ) &&
	offsetof( MGS00_WAVING_CLOTH_SCRATCH, grounded ) == 0x558 + 7 * sizeof( void * ) ? 1 : -1 ] ;

static u_char *waving_cloth_scratch_low ;
static u_char *waving_cloth_scratch_high ;
static u_char *waving_cloth_scratch_mark[ 16 ] ;
static int waving_cloth_scratch_depth ;

static void waving_cloth_destruct_callback( void *object, u_long flags )
{
	MGS00_WavingClothDestruct( object, flags ) ;
}

static void waving_cloth_update_callback( void *object )
{
	MGS00_WavingClothUpdate( object ) ;
}

ACT_VTABLE const MGS00_WavingClothMethodTable = {
	.destroy = waving_cloth_destruct_callback,
	.update = waving_cloth_update_callback
} ;


static u_char *waving_cloth_scratch_base( void )
{
	return GS_NativeScratchpad ;
}

static void waving_cloth_scratch_begin( void )
{
	waving_cloth_scratch_low = waving_cloth_scratch_base() ;
	waving_cloth_scratch_high = waving_cloth_scratch_low +
		MGS00_WAVING_CLOTH_SCRATCH_SIZE ;
	waving_cloth_scratch_depth = 0 ;
}

void *MGS00_WavingClothScratchAllocLow( int size )
{
	u_char	*result ;
	int		aligned ;

	aligned = ( size + 15 ) & -16 ;
	result = waving_cloth_scratch_low ;
	if( result + aligned <= waving_cloth_scratch_high &&
	    waving_cloth_scratch_depth < 16 ){
		waving_cloth_scratch_mark[ waving_cloth_scratch_depth++ ] = result ;
		waving_cloth_scratch_low += aligned ;
		return result ;
	}
	return MEM_Alloc( size, 2, 16 ) ;
}

void MGS00_WavingClothScratchFreeLow( void *memory )
{
	int scratch ;

	scratch = ( u_char * )memory >= waving_cloth_scratch_base() &&
		( u_char * )memory < waving_cloth_scratch_base() +
		MGS00_WAVING_CLOTH_SCRATCH_SIZE ;
	if( !scratch ){
		MEM_Free( memory ) ;
		return ;
	}
	if( waving_cloth_scratch_depth > 0 ){
		waving_cloth_scratch_low = waving_cloth_scratch_mark[
			--waving_cloth_scratch_depth ] ;
	}
}

static void *waving_cloth_scratch_alloc( int size )
{
	u_char *result ;

	size = ( size + 15 ) & -16 ;
	result = waving_cloth_scratch_high - size ;
	if( result < waving_cloth_scratch_low ||
	    waving_cloth_scratch_depth >= 16 ) return NULL ;
	waving_cloth_scratch_mark[ waving_cloth_scratch_depth++ ] =
		waving_cloth_scratch_high ;
	waving_cloth_scratch_high = result ;
	return result ;
}

static void waving_cloth_scratch_release( void )
{
	if( waving_cloth_scratch_depth > 0 ){
		waving_cloth_scratch_high = waving_cloth_scratch_mark[
			--waving_cloth_scratch_depth ] ;
	}
}

static void cloth_multiply_matrix( FMATRIX *out, FMATRIX const *left,
	FMATRIX const *right )
{
	FMATRIX result ;
	int row, lane ;

	for( row = 0 ; row < 4 ; row++ ){
		for( lane = 0 ; lane < 4 ; lane++ ){
			result.m[ row ][ lane ] =
				left->m[ row ][ 0 ] * right->m[ 0 ][ lane ] +
				left->m[ row ][ 1 ] * right->m[ 1 ][ lane ] +
				left->m[ row ][ 2 ] * right->m[ 2 ][ lane ] +
				left->m[ row ][ 3 ] * right->m[ 3 ][ lane ] ;
		}
	}
	*out = result ;
}

static void cloth_add( FVECTOR *out, FVECTOR const *a,
	FVECTOR const *b )
{
	out->vx = a->vx + b->vx ;
	out->vy = a->vy + b->vy ;
	out->vz = a->vz + b->vz ;
	out->vw = a->vw ;
}

static void cloth_subtract( FVECTOR *out, FVECTOR const *a,
	FVECTOR const *b )
{
	out->vx = a->vx - b->vx ;
	out->vy = a->vy - b->vy ;
	out->vz = a->vz - b->vz ;
	out->vw = a->vw ;
}

static void cloth_scale_xyz( FVECTOR *out, FVECTOR const *vector,
	float scale )
{
	out->vx = vector->vx * scale ;
	out->vy = vector->vy * scale ;
	out->vz = vector->vz * scale ;
	out->vw = vector->vw ;
}

static float cloth_dot_xyz( FVECTOR const *a, FVECTOR const *b )
{
	return a->vx * b->vx + a->vy * b->vy + a->vz * b->vz ;
}

static void cloth_cross( FVECTOR *out, FVECTOR const *a,
	FVECTOR const *b )
{
	out->vx = a->vy * b->vz - a->vz * b->vy ;
	out->vy = a->vz * b->vx - a->vx * b->vz ;
	out->vz = a->vx * b->vy - a->vy * b->vx ;
	out->vw = 0.0F ;
}

static float cloth_length_squared( FVECTOR const *vector )
{
	return cloth_dot_xyz( vector, vector ) ;
}

static void cloth_normalize( FVECTOR *out, FVECTOR const *vector )
{
	float inverse, lengthSquared ;

	lengthSquared = cloth_length_squared( vector ) ;
	if( lengthSquared == 0.0F ){
		*out = *vector ;
		return ;
	}
	inverse = 1.0F / sqrtf( lengthSquared ) ;
	cloth_scale_xyz( out, vector, inverse ) ;
}

static int waving_cloth_collide_ellipsoid( FVECTOR *position,
	AN_SKELETON const *bound, FMATRIX const *inverse,
	FMATRIX const *world, float ovalParameter )
{
	FVECTOR center, extent, local, radial ;
	float xx, yy, zz, product, distance ;

	center.vx = bound->boundMax.vx + bound->boundMin.vx -
		2.0F * bound->boundOffset.vx ;
	center.vy = bound->boundMax.vy + bound->boundMin.vy -
		2.0F * bound->boundOffset.vy ;
	center.vz = bound->boundMax.vz + bound->boundMin.vz -
		2.0F * bound->boundOffset.vz ;
	center.vw = 0.0F ;
	extent.vx = bound->boundMin.vx - bound->boundMax.vx ;
	extent.vy = bound->boundMin.vy - bound->boundMax.vy ;
	extent.vz = bound->boundMin.vz - bound->boundMax.vz ;
	extent.vw = 0.0F ;
	MGS00_ApplyMatrix( &local, inverse, position ) ;
	center.vx *= 0.5F ;
	center.vy *= 0.5F ;
	center.vz *= 0.5F ;
	extent.vx *= 0.5F * ovalParameter ;
	extent.vy *= 0.5F * ovalParameter ;
	extent.vz *= 0.5F * ovalParameter ;
	cloth_subtract( &radial, &local, &center ) ;
	xx = extent.vx * extent.vx ;
	yy = extent.vy * extent.vy ;
	zz = extent.vz * extent.vz ;
	product = xx * yy * zz ;
	distance = yy * zz * radial.vx * radial.vx +
		zz * xx * radial.vy * radial.vy +
		xx * yy * radial.vz * radial.vz ;
	if( product <= distance ) return 0 ;

	if( distance != 0.0F ){
		cloth_scale_xyz( &radial, &radial,
			sqrtf( product / distance ) ) ;
	}
	cloth_add( &local, &radial, &center ) ;
	local.vw = 1.0F ;
	MGS00_ApplyMatrix( position, world, &local ) ;
	return 1 ;
}

static int waving_cloth_collide_all( FVECTOR *result,
	FVECTOR const *position, AN_MODEL *target, FMATRIX *inverse,
	float ovalParameter )
{
	int collided, i ;

	*result = *position ;
	collided = 0 ;
	for( i = 0 ; i < target->matrixCount ; i++ ){
		collided |= waving_cloth_collide_ellipsoid( result,
			&target->skeleton[ i ], &inverse[ i ],
			&target->worldMats[ i ], ovalParameter ) ;
	}
	return collided ;
}

static int waving_cloth_collide_all_bound( FVECTOR *result,
	FVECTOR const *position, AN_MDC_DEF const *boundModel,
	AN_MODEL *target, FMATRIX *inverse,
	float ovalParameter )
{
	int collided, i ;

	*result = *position ;
	collided = 0 ;
	for( i = 0 ; i < target->matrixCount ; i++ ){
		collided |= waving_cloth_collide_ellipsoid( result,
			&boundModel->skeleton[ i ], &inverse[ i ],
			&target->worldMats[ i ], ovalParameter ) ;
	}
	return collided ;
}

static int waving_cloth_collide_joint( FVECTOR *result,
	FVECTOR const *position, AN_MODEL *target, int joint,
	FMATRIX *inverse, float ovalParameter )
{
	*result = *position ;
	return waving_cloth_collide_ellipsoid( result,
		&target->skeleton[ joint ], &inverse[ joint ],
		&target->worldMats[ joint ], ovalParameter ) ;
}

static int waving_cloth_collide_joint_bound( FVECTOR *result,
	FVECTOR const *position, AN_MDC_DEF const *boundModel,
	AN_MODEL *target, int joint, FMATRIX *inverse,
	float ovalParameter )
{
	*result = *position ;
	return waving_cloth_collide_ellipsoid( result,
		&boundModel->skeleton[ joint ], &inverse[ joint ],
		&target->worldMats[ joint ], ovalParameter ) ;
}

void MGS00_WavingClothUpdateMappedMatrices(
	MGS00_WAVING_CLOTH_WORK *work )
{
	FMATRIX *target ;
	int sourceJoint ;
	int i ;
	char const *traceFrameText ;
	int traceMapped ;

	traceFrameText = GS_Environment( "GS_TRACE_CLOTH_SOLVER_FRAME" ) ;
	traceMapped = GS_Environment( "GS_TRACE_CLOTH_SOLVER" ) != NULL &&
		traceFrameText != NULL && ACT_FrameCount ==
		( u_int )strtoul( traceFrameText, NULL, 0 ) ;

	for( i = 0 ; i < work->mappingCount ; i++ ){
		sourceJoint = work->mapping[ i ].sourceJoint ;
		target = &work->target->worldMats[
			work->targetJoint[ sourceJoint ] ] ;
		cloth_multiply_matrix( &work->mappedWorld[ sourceJoint ],
			&work->mappedLocal[ sourceJoint ], target ) ;
		if( traceMapped ){
			fprintf( stderr, "[cloth-mapped-matrix] frame=%u source=%d target=%d "
				"target-r0=(%g,%g,%g,%g) target-r1=(%g,%g,%g,%g) "
				"target-r2=(%g,%g,%g,%g) target-r3=(%g,%g,%g,%g) "
				"local-r3=(%g,%g,%g,%g) output-r0=(%g,%g,%g,%g) "
				"output-r1=(%g,%g,%g,%g) output-r2=(%g,%g,%g,%g) "
				"output-r3=(%g,%g,%g,%g)\n", ACT_FrameCount,
				sourceJoint, work->targetJoint[ sourceJoint ],
				target->m[ 0 ][ 0 ], target->m[ 0 ][ 1 ],
				target->m[ 0 ][ 2 ], target->m[ 0 ][ 3 ],
				target->m[ 1 ][ 0 ], target->m[ 1 ][ 1 ],
				target->m[ 1 ][ 2 ], target->m[ 1 ][ 3 ],
				target->m[ 2 ][ 0 ], target->m[ 2 ][ 1 ],
				target->m[ 2 ][ 2 ], target->m[ 2 ][ 3 ],
				target->m[ 3 ][ 0 ], target->m[ 3 ][ 1 ],
				target->m[ 3 ][ 2 ], target->m[ 3 ][ 3 ],
				work->mappedLocal[ sourceJoint ].m[ 3 ][ 0 ],
				work->mappedLocal[ sourceJoint ].m[ 3 ][ 1 ],
				work->mappedLocal[ sourceJoint ].m[ 3 ][ 2 ],
				work->mappedLocal[ sourceJoint ].m[ 3 ][ 3 ],
				work->mappedWorld[ sourceJoint ].m[ 0 ][ 0 ],
				work->mappedWorld[ sourceJoint ].m[ 0 ][ 1 ],
				work->mappedWorld[ sourceJoint ].m[ 0 ][ 2 ],
				work->mappedWorld[ sourceJoint ].m[ 0 ][ 3 ],
				work->mappedWorld[ sourceJoint ].m[ 1 ][ 0 ],
				work->mappedWorld[ sourceJoint ].m[ 1 ][ 1 ],
				work->mappedWorld[ sourceJoint ].m[ 1 ][ 2 ],
				work->mappedWorld[ sourceJoint ].m[ 1 ][ 3 ],
				work->mappedWorld[ sourceJoint ].m[ 2 ][ 0 ],
				work->mappedWorld[ sourceJoint ].m[ 2 ][ 1 ],
				work->mappedWorld[ sourceJoint ].m[ 2 ][ 2 ],
				work->mappedWorld[ sourceJoint ].m[ 2 ][ 3 ],
				work->mappedWorld[ sourceJoint ].m[ 3 ][ 0 ],
				work->mappedWorld[ sourceJoint ].m[ 3 ][ 1 ],
				work->mappedWorld[ sourceJoint ].m[ 3 ][ 2 ],
				work->mappedWorld[ sourceJoint ].m[ 3 ][ 3 ] ) ;
		}
	}
}

static void waving_cloth_identity( FMATRIX *matrix )
{
	*matrix = MGS00_ClothIdentity ;
}

static void waving_cloth_add_link( MGS00_WAVING_CLOTH_WORK *work,
	int vertex, int parent )
{
	FVECTOR *base, *translation ;

	work->delta[ vertex ].vx = 0.0F ;
	work->delta[ vertex ].vy = 0.0F ;
	work->delta[ vertex ].vz = 0.0F ;
	work->delta[ vertex ].vw = 1.0F ;
	translation = &work->skeletonTranslation[ vertex ] ;
	translation->vx = 0.0F ;
	translation->vy = MGS00_WAVING_CLOTH_LINK_LENGTH ;
	translation->vz = 0.0F ;
	translation->vw = 1.0F ;
	base = &work->simulationBuffer[ vertex ] ;
	base->vx = work->simulationBuffer[ parent ].vx + translation->vx ;
	base->vy = work->simulationBuffer[ parent ].vy + translation->vy ;
	base->vz = work->simulationBuffer[ parent ].vz + translation->vz ;
	base->vw = 1.0F ;
	memset( &work->position[ vertex ], 0, sizeof( FVECTOR ) ) ;
	waving_cloth_identity( &work->baseMatrix[ vertex ] ) ;
	work->baseMatrix[ vertex ].row[ 3 ] = *base ;
	work->parentIndex[ vertex ] = parent ;
	work->jointRemap[ vertex ] = work->jointRemap[ parent ] ;
}

static void waving_cloth_calculate_base(
	MGS00_WAVING_CLOTH_WORK *work )
{
	AN_SKELETON *skeleton ;
	FMATRIX *attachment ;
	FVECTOR total, scaled ;
	int matrixCount, vertexCount ;
	int source, vertex, parent ;
	int hasChild, i, j ;
	float scale ;

	matrixCount = work->modelMatrixCount ;
	vertexCount = matrixCount ;
	skeleton = work->model->skeleton ;
	for( source = 0 ; source < matrixCount ; source++ ){
		parent = skeleton[ source ].parentIndex ;
		if( parent != source - 1 ){
			hasChild = 0 ;
			for( j = source + 1 ; j < matrixCount ; j++ ){
				if( skeleton[ j ].parentIndex == source - 1 ){
					hasChild = 1 ;
					break ;
				}
			}
			if( hasChild == 0 ){
				waving_cloth_add_link( work, vertexCount,
					source - 1 ) ;
				vertexCount++ ;
			}
		}

		work->delta[ source ].vx = 0.0F ;
		work->delta[ source ].vy = 0.0F ;
		work->delta[ source ].vz = 0.0F ;
		work->delta[ source ].vw = 1.0F ;
		work->skeletonTranslation[ source ].vx =
			skeleton[ source ].trans.vx ;
		work->skeletonTranslation[ source ].vy =
			skeleton[ source ].trans.vy ;
		work->skeletonTranslation[ source ].vz =
			skeleton[ source ].trans.vz ;
		work->skeletonTranslation[ source ].vw = 1.0F ;

		if( source < work->simulationPasses ){
			attachment = work->attachment[ source ] ;
			if( attachment != NULL ){
				work->simulationBuffer[ source ] =
					attachment->row[ 3 ] ;
			}else{
				work->simulationBuffer[ source ] =
					work->rotationMatrix.row[ 3 ] ;
			}
			work->jointRemap[ source ] = source ;
		}else{
			work->simulationBuffer[ source ].vx =
				work->simulationBuffer[ parent ].vx +
				work->skeletonTranslation[ source ].vx ;
			work->simulationBuffer[ source ].vy =
				work->simulationBuffer[ parent ].vy +
				work->skeletonTranslation[ source ].vy ;
			work->simulationBuffer[ source ].vz =
				work->simulationBuffer[ parent ].vz +
				work->skeletonTranslation[ source ].vz ;
			work->simulationBuffer[ source ].vw = 1.0F ;
			work->jointRemap[ source ] = work->jointRemap[ parent ] ;
		}
		memset( &work->position[ source ], 0, sizeof( FVECTOR ) ) ;
		waving_cloth_identity( &work->baseMatrix[ source ] ) ;
		work->baseMatrix[ source ].row[ 3 ] =
			work->simulationBuffer[ source ] ;
		work->parentIndex[ source ] = parent ;
	}

	waving_cloth_add_link( work, vertexCount, matrixCount - 1 ) ;
	for( i = matrixCount ; i < work->simulationVertexCount ; i++ ){
		total.vx = 0.0F ;
		total.vy = 0.0F ;
		total.vz = 0.0F ;
		total.vw = 0.0F ;
		vertex = i ;
		while( vertex >= 0 ){
			scaled = work->skeletonTranslation[ vertex ] ;
			total.vy += MGS00_WAVING_CLOTH_LINK_STEP ;
			if( scaled.vy == 0.0F ) scaled.vy = 0.00001F ;
			scale = total.vy / scaled.vy ;
			scaled.vx *= scale ;
			scaled.vy *= scale ;
			scaled.vz *= scale ;
			work->velocity[ vertex ].vx = scaled.vx - total.vx ;
			work->velocity[ vertex ].vy = 0.0F ;
			work->velocity[ vertex ].vz = scaled.vz - total.vz ;
			work->velocity[ vertex ].vw = 0.0F ;
			total = scaled ;
			vertex = work->parentIndex[ vertex ] ;
		}
	}
}

static void waving_cloth_follow_parent( MGS00_WAVING_CLOTH_WORK *work,
	int vertex )
{
	FMATRIX *matrix ;
	FVECTOR position ;
	int parent ;

	parent = work->parentIndex[ vertex ] ;
	matrix = &work->baseMatrix[ parent ] ;
	MGS00_ApplyMatrix( &position, matrix,
		&work->skeletonTranslation[ vertex ] ) ;
	work->baseMatrix[ vertex ] = *matrix ;
	work->simulationBuffer[ vertex ] = position ;
	work->baseMatrix[ vertex ].row[ 3 ] = position ;
}

static void waving_cloth_reset_base(
	MGS00_WAVING_CLOTH_WORK *work )
{
	FMATRIX *attachment ;
	int i ;

	if( work->attachment[ 0 ] != NULL ){
		for( i = 0 ; i < work->simulationPasses ; i++ ){
			attachment = work->attachment[ i ] ;
			if( attachment != NULL ){
				cloth_multiply_matrix( &work->baseMatrix[ i ],
					&work->rotationMatrix, attachment ) ;
				work->simulationBuffer[ i ] = work->baseMatrix[ i ].row[ 3 ] ;
			}else{
				waving_cloth_follow_parent( work, i ) ;
			}
			memset( &work->position[ i ], 0, sizeof( FVECTOR ) ) ;
		}
	}else{
		work->baseMatrix[ 0 ] = work->rotationMatrix ;
		work->simulationBuffer[ 0 ] = work->baseMatrix[ 0 ].row[ 3 ] ;
		memset( &work->position[ 0 ], 0, sizeof( FVECTOR ) ) ;
	}

	for( i = work->simulationPasses ;
	     i < work->simulationVertexCount ; i++ ){
		waving_cloth_follow_parent( work, i ) ;
		memset( &work->position[ i ], 0, sizeof( FVECTOR ) ) ;
	}
	if( work->target != NULL ){
		work->targetPosition =
			work->target->local.row[ 3 ] ;
	}
}

static float waving_cloth_vertex_y_scale(
	MGS00_WAVING_CLOTH_WORK *work, int vertex )
{
	MGS00_CLOTH_VERTEX_SCALE const *entry ;

	if( work->vertexYScale == NULL ) return work->collisionOffset ;
	entry = work->vertexYScale ;
	while( entry->vertex != -1 ){
		if( entry->vertex == vertex ) return entry->scale ;
		entry++ ;
	}
	return work->collisionOffset ;
}

static void waving_cloth_build_anchor_matrices(
	MGS00_WAVING_CLOTH_WORK *work,
	MGS00_WAVING_CLOTH_SCRATCH *scratch )
{
	FMATRIX *attachment ;
	FVECTOR position ;
	int parent, i ;

	if( work->attachment[ 0 ] != NULL ){
		for( i = 0 ; i < work->simulationPasses ; i++ ){
			attachment = work->attachment[ i ] ;
			if( attachment != NULL ){
				cloth_multiply_matrix( &scratch->matrix[ i ],
					&work->rotationMatrix, attachment ) ;
			}else{
				parent = work->parentIndex[ i ] ;
				scratch->matrix[ i ] = scratch->matrix[ parent ] ;
				MGS00_ApplyMatrix( &position,
					&scratch->matrix[ parent ],
					&work->skeletonTranslation[ i ] ) ;
				scratch->matrix[ i ].row[ 3 ] =
					position ;
			}
		}
	}else{
		scratch->matrix[ 0 ] = work->rotationMatrix ;
	}
	for( i = 0 ; i < work->simulationPasses ; i++ ){
		MT_MatrixToQuat( &scratch->baseRotation[ i ],
			&scratch->matrix[ i ] ) ;
	}
	{
		char const *traceFrameText = GS_Environment(
			"GS_TRACE_CLOTH_SOLVER_FRAME" ) ;
		int traceAnchor = GS_Environment( "GS_TRACE_CLOTH_SOLVER" ) != NULL &&
			traceFrameText != NULL && ACT_FrameCount ==
			( u_int )strtoul( traceFrameText, NULL, 0 ) ;
		if( traceAnchor ){
			fprintf( stderr, "[cloth-anchor-state] frame=%u model=%p "
				"target=%p targetMatrices=%p targetCount=%d targetJoint0=%d "
				"attachment0=%p mappingCount=%d\n", ACT_FrameCount,
				work->model, work->target,
				work->target != NULL ? work->target->worldMats : NULL,
				work->target != NULL ? work->target->matrixCount : -1,
				work->targetJoint[ 0 ], work->attachment[ 0 ],
				work->mappingCount ) ;
			for( i = 0 ; i < work->simulationPasses ; i++ ){
				fprintf( stderr, "[cloth-anchor-matrix] frame=%u index=%d "
					"parent=%d attachment=%p remap=%d "
					"r0=(%g,%g,%g,%g) r1=(%g,%g,%g,%g) "
					"r2=(%g,%g,%g,%g) r3=(%g,%g,%g,%g)\n",
					ACT_FrameCount, i, work->parentIndex[ i ],
					work->attachment[ i ], work->jointRemap[ i ],
					scratch->matrix[ i ].m[ 0 ][ 0 ],
					scratch->matrix[ i ].m[ 0 ][ 1 ],
					scratch->matrix[ i ].m[ 0 ][ 2 ],
					scratch->matrix[ i ].m[ 0 ][ 3 ],
					scratch->matrix[ i ].m[ 1 ][ 0 ],
					scratch->matrix[ i ].m[ 1 ][ 1 ],
					scratch->matrix[ i ].m[ 1 ][ 2 ],
					scratch->matrix[ i ].m[ 1 ][ 3 ],
					scratch->matrix[ i ].m[ 2 ][ 0 ],
					scratch->matrix[ i ].m[ 2 ][ 1 ],
					scratch->matrix[ i ].m[ 2 ][ 2 ],
					scratch->matrix[ i ].m[ 2 ][ 3 ],
					scratch->matrix[ i ].m[ 3 ][ 0 ],
					scratch->matrix[ i ].m[ 3 ][ 1 ],
					scratch->matrix[ i ].m[ 3 ][ 2 ],
					scratch->matrix[ i ].m[ 3 ][ 3 ] ) ;
			}
		}
	}
}

static void waving_cloth_prepare_target(
	MGS00_WAVING_CLOTH_WORK *work,
	MGS00_WAVING_CLOTH_SCRATCH *scratch )
{
	FVECTOR movement, scaled ;
	int i ;

	for( i = 0 ; i < work->simulationVertexCount ; i++ ){
		scratch->position[ i ] = work->simulationBuffer[ i ] ;
	}
	if( work->target == NULL ) return ;
	for( i = 0 ; i < work->target->matrixCount ; i++ ){
		MT_InversMatrix( &scratch->targetInverse[ i ],
			&work->target->worldMats[ i ] ) ;
	}
	cloth_subtract( &movement,
		&work->target->local.row[ 3 ],
		&work->targetPosition ) ;
	work->targetPosition =
		work->target->local.row[ 3 ] ;
	for( i = 0 ; i < work->simulationVertexCount ; i++ ){
		scaled.vx = movement.vx * work->collisionScale ;
		scaled.vy = movement.vy * waving_cloth_vertex_y_scale( work, i ) ;
		scaled.vz = movement.vz * work->collisionScale ;
		scaled.vw = 0.0F ;
		cloth_add( &scratch->position[ i ],
			&scratch->position[ i ], &scaled ) ;
		work->simulationBuffer[ i ] = scratch->position[ i ] ;
	}
}

static void waving_cloth_add_surface_force(
	MGS00_WAVING_CLOTH_WORK *work,
	MGS00_WAVING_CLOTH_SCRATCH *scratch, int vertex )
{
	FVECTOR axis, source, normal ;
	int parent, parentParent ;
	float scale ;
	FVECTOR sourceInput ;
	char const *traceFrameText ;
	int traceForce ;

	parent = work->parentIndex[ vertex ] ;
	if( parent < work->simulationPasses ) return ;
	cloth_subtract( &axis, &scratch->position[ vertex ],
		&scratch->position[ parent ] ) ;
	source = work->delta[ parent ] ;
	source.vw = 0.0F ;
	sourceInput = source ;
	parentParent = work->parentIndex[ parent ] ;
	MGS00_ApplyMatrix( &source, &work->baseMatrix[ parentParent ],
		&source ) ;
	cloth_cross( &normal, &axis, &source ) ;
	cloth_normalize( &normal, &normal ) ;
	scale = ( 1.0F - work->delta[ parent ].vw *
		work->delta[ parent ].vw ) * work->modelParam.xlimit ;
	cloth_scale_xyz( &normal, &normal, scale ) ;
	traceFrameText = GS_Environment( "GS_TRACE_CLOTH_SOLVER_FRAME" ) ;
	traceForce = GS_Environment( "GS_TRACE_CLOTH_SOLVER" ) != NULL &&
		traceFrameText != NULL && ACT_FrameCount ==
		( u_int )strtoul( traceFrameText, NULL, 0 ) ;
	if( traceForce ){
		fprintf( stderr, "[cloth-surface-force] frame=%u index=%d parent=%d "
			"parentParent=%d axis=(%g,%g,%g) delta=(%g,%g,%g,%g) "
			"source=(%g,%g,%g,%g) normal=(%g,%g,%g,%g) scale=%g\n",
			ACT_FrameCount, vertex, parent, parentParent,
			axis.vx, axis.vy, axis.vz, sourceInput.vx, sourceInput.vy,
			sourceInput.vz, sourceInput.vw, source.vx, source.vy,
			source.vz, source.vw, normal.vx, normal.vy, normal.vz,
			normal.vw, scale ) ;
	}
	cloth_add( &scratch->force[ vertex ],
		&scratch->force[ vertex ], &normal ) ;
}

static int waving_cloth_collide_target(
	MGS00_WAVING_CLOTH_WORK *work,
	MGS00_WAVING_CLOTH_SCRATCH *scratch, int vertex,
	FVECTOR *result )
{
	AN_MDC_DEF const *boundModel ;
	int count, collided, i ;

	boundModel = work->boundModel ;
	count = work->collisionJointCount ;
	collided = 0 ;
	if( count < 0 ){
		if( boundModel != NULL ){
			return waving_cloth_collide_all_bound( result,
				&scratch->position[ vertex ], boundModel,
				work->target, scratch->targetInverse,
				work->ovalParameter ) ;
		}
		return waving_cloth_collide_all( result,
			&scratch->position[ vertex ], work->target,
			scratch->targetInverse, work->ovalParameter ) ;
	}
	*result = scratch->position[ vertex ] ;
	for( i = 0 ; i < count ; i++ ){
		if( boundModel != NULL ){
			collided |= waving_cloth_collide_joint_bound( result,
				result, boundModel, work->target,
				work->collisionJoint[ i ],
				scratch->targetInverse, work->ovalParameter ) ;
		}else{
			collided |= waving_cloth_collide_joint( result, result,
				work->target, work->collisionJoint[ i ],
				scratch->targetInverse, work->ovalParameter ) ;
		}
	}
	return collided ;
}

static void waving_cloth_apply_collision_response(
	MGS00_WAVING_CLOTH_WORK *work,
	MGS00_WAVING_CLOTH_SCRATCH *scratch, int vertex,
	FVECTOR const *corrected )
{
	FVECTOR displacement, direction, impulse ;
	float length, projection ;
	char const *traceFrameText ;
	int traceResponse ;

	cloth_subtract( &displacement, corrected,
		&scratch->position[ vertex ] ) ;
	scratch->position[ vertex ] = *corrected ;
	cloth_add( &work->position[ vertex ], &work->position[ vertex ],
		&displacement ) ;
	length = sqrtf( cloth_length_squared( &displacement ) ) ;
	traceFrameText = GS_Environment( "GS_TRACE_CLOTH_SOLVER_FRAME" ) ;
	traceResponse = GS_Environment( "GS_TRACE_CLOTH_SOLVER" ) != NULL &&
		traceFrameText != NULL && ACT_FrameCount ==
		( u_int )strtoul( traceFrameText, NULL, 0 ) ;
	if( traceResponse ){
		fprintf( stderr, "[cloth-collision-response] frame=%u index=%d "
			"corrected=(%g,%g,%g,%g) displacement=(%g,%g,%g,%g) "
			"length=%g\n", ACT_FrameCount, vertex, corrected->vx,
			corrected->vy, corrected->vz, corrected->vw,
			displacement.vx, displacement.vy, displacement.vz,
			displacement.vw, length ) ;
	}

	if( length > 0.0F && isfinite( length ) ){
		cloth_scale_xyz( &direction, &displacement, 1.0F / length ) ;
	}else{
		direction = displacement ;
	}
	projection = cloth_dot_xyz( &direction,
		&work->position[ vertex ] ) * work->modelParam.springU *
		work->modelParam.k ;
	cloth_scale_xyz( &impulse, &direction, projection ) ;
	cloth_add( &scratch->force[ vertex ],
		&scratch->force[ vertex ], &impulse ) ;
}

static void waving_cloth_accumulate_forces(
	MGS00_WAVING_CLOTH_WORK *work,
	MGS00_WAVING_CLOTH_SCRATCH *scratch )
{
	FVECTOR wind, transformed, force, corrected, push ;
	FVECTOR line[ 3 ], hit ;
	int sourceMatrix, i ;
	float radius ;
	FVECTOR velocityForce, gravityForce, windForce, recoveryForce ;
	char const *traceFrameText ;
	int traceForce ;

	MGS00_CopyWindVector( &wind ) ;
	for( i = work->simulationPasses ;
	     i < work->simulationVertexCount ; i++ ){
		sourceMatrix = work->jointRemap[ i ] ;
		MGS00_ApplyMatrix( &transformed,
			&scratch->matrix[ sourceMatrix ], &work->velocity[ i ] ) ;
		cloth_scale_xyz( &force, &transformed,
			work->modelParam.springU ) ;
		velocityForce = force ;
		cloth_scale_xyz( &transformed, &scratch->gravity,
			work->modelParam.springU ) ;
		gravityForce = transformed ;
		cloth_add( &force, &force, &transformed ) ;
		cloth_scale_xyz( &transformed, &wind, work->modelParam.pa ) ;
		windForce = transformed ;
		cloth_add( &force, &force, &transformed ) ;
		cloth_scale_xyz( &transformed, &work->position[ i ],
			work->modelParam.recoverU ) ;
		recoveryForce = transformed ;
		cloth_add( &scratch->force[ i ], &force, &transformed ) ;
		traceFrameText = GS_Environment( "GS_TRACE_CLOTH_SOLVER_FRAME" ) ;
		traceForce = GS_Environment( "GS_TRACE_CLOTH_SOLVER" ) != NULL &&
			traceFrameText != NULL && ACT_FrameCount ==
			( u_int )strtoul( traceFrameText, NULL, 0 ) ;
		if( traceForce ){
			fprintf( stderr, "[cloth-base-force] frame=%u index=%d matrix=%d "
				"velocity=(%g,%g,%g,%g) vf=(%g,%g,%g,%g) "
				"gf=(%g,%g,%g,%g) wf=(%g,%g,%g,%g) "
				"rf=(%g,%g,%g,%g) total=(%g,%g,%g,%g)\n",
				ACT_FrameCount, i, sourceMatrix, work->velocity[ i ].vx,
				work->velocity[ i ].vy, work->velocity[ i ].vz,
				work->velocity[ i ].vw, velocityForce.vx,
				velocityForce.vy, velocityForce.vz, velocityForce.vw,
				gravityForce.vx, gravityForce.vy, gravityForce.vz,
				gravityForce.vw, windForce.vx, windForce.vy,
				windForce.vz, windForce.vw, recoveryForce.vx,
				recoveryForce.vy, recoveryForce.vz, recoveryForce.vw,
				scratch->force[ i ].vx, scratch->force[ i ].vy,
				scratch->force[ i ].vz, scratch->force[ i ].vw ) ;
		}
		waving_cloth_add_surface_force( work, scratch, i ) ;

		if( work->collisionJointCount != 0 ){
			if( work->target != NULL ){
				if( waving_cloth_collide_target( work, scratch,
					i, &corrected ) ){
					waving_cloth_apply_collision_response( work,
						scratch, i, &corrected ) ;
				}
			}else{
				radius = ( float )work->modelParam.gravity ;
				if( MGS00_TestModelCollision( radius,
					&scratch->position[ i ], 0 ) ){
					MGS00_CollisionGetAuxPush( &push ) ;
					cloth_add( &corrected,
						&scratch->position[ i ], &push ) ;
					waving_cloth_apply_collision_response( work,
						scratch, i, &corrected ) ;
				}
				line[ 0 ] = scratch->position[ i ] ;
				line[ 0 ].vy -= 2000.0F ;
				line[ 1 ] = scratch->position[ i ] ;
				line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
				line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
				line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
				line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
				if( COL_LineCheck( line, &hit, 0 ) != 0 ){
					corrected = scratch->position[ i ] ;
					corrected.vy = hit.vy +
						( float )work->modelParam.gravity ;
					if( scratch->position[ i ].vy < corrected.vy ){
						waving_cloth_apply_collision_response( work,
							scratch, i, &corrected ) ;
					}
				}
			}
		}
	}
}

static void waving_cloth_solve_links(
	MGS00_WAVING_CLOTH_WORK *work,
	MGS00_WAVING_CLOTH_SCRATCH *scratch )
{
	FVECTOR axis, projected ;
	int parent, i ;
	float lengthSquared, scale ;

	for( i = work->simulationVertexCount - 1 ;
	     i >= work->simulationPasses ; i-- ){
		parent = work->parentIndex[ i ] ;
		cloth_subtract( &axis, &scratch->position[ i ],
			&scratch->position[ parent ] ) ;
		lengthSquared = cloth_length_squared( &axis ) ;
		if( lengthSquared == 0.0F ) lengthSquared = 0.00001F ;
		scale = cloth_dot_xyz( &axis, &scratch->force[ i ] ) /
			lengthSquared ;
		cloth_scale_xyz( &projected, &axis, scale ) ;
		cloth_add( &scratch->force[ parent ],
			&scratch->force[ parent ], &projected ) ;
		scratch->parentForce[ parent ] = projected ;
		cloth_subtract( &scratch->residualForce[ i ],
			&scratch->force[ i ], &projected ) ;
	}
	for( i = work->simulationVertexCount - 1 ;
	     i >= work->simulationPasses ; i-- ){
		cloth_scale_xyz( &projected, &scratch->residualForce[ i ],
			work->modelParam.inverseSpringU ) ;
		cloth_add( &work->position[ i ], &work->position[ i ],
			&projected ) ;
		cloth_add( &scratch->position[ i ], &scratch->position[ i ],
			&work->position[ i ] ) ;
	}
}

static void waving_cloth_trace_solver(
	MGS00_WAVING_CLOTH_WORK *work,
	MGS00_WAVING_CLOTH_SCRATCH *scratch, char const *phase )
{
	static int enabled = -1 ;
	static int nonFiniteReported = 0 ;
	char const *frameText ;
	FVECTOR const *vector[ 3 ] ;
	char const *name[ 3 ] ;
	int traceFrame ;
	int i, j ;

	if( enabled < 0 ){
		enabled = GS_Environment( "GS_TRACE_CLOTH_SOLVER" ) != NULL ;
	}
	if( enabled == 0 ) return ;
	frameText = GS_Environment( "GS_TRACE_CLOTH_SOLVER_FRAME" ) ;
	traceFrame = frameText != NULL && ACT_FrameCount ==
		( u_int )strtoul( frameText, NULL, 0 ) ;
	if( traceFrame ){
		fprintf( stderr, "[cloth-solver-param] frame=%u phase=%s "
			"m=%g inv_m=%g pa=%g k=%g xlimit=%g vertices=%d anchors=%d\n",
			ACT_FrameCount, phase, work->modelParam.springU,
			work->modelParam.inverseSpringU, work->modelParam.pa,
			work->modelParam.k, work->modelParam.xlimit,
			work->simulationVertexCount, work->simulationPasses ) ;
	}
	for( i = work->simulationPasses ;
	     i < work->simulationVertexCount ; i++ ){
		vector[ 0 ] = &scratch->position[ i ] ;
		vector[ 1 ] = &work->position[ i ] ;
		vector[ 2 ] = &scratch->force[ i ] ;
		name[ 0 ] = "x" ;
		name[ 1 ] = "v" ;
		name[ 2 ] = "f" ;
		for( j = 0 ; j < 3 ; j++ ){
			int const finite = isfinite( vector[ j ]->vx ) &&
				isfinite( vector[ j ]->vy ) &&
				isfinite( vector[ j ]->vz ) ;
			if( traceFrame || ( finite == 0 && nonFiniteReported == 0 ) ){
				fprintf( stderr, "[cloth-solver] frame=%u phase=%s "
					"index=%d parent=%d %s=(%g,%g,%g,%g)\n",
					ACT_FrameCount, phase, i,
					work->parentIndex[ i ], name[ j ],
					vector[ j ]->vx, vector[ j ]->vy,
					vector[ j ]->vz, vector[ j ]->vw ) ;
				if( finite == 0 ) nonFiniteReported = 1 ;
			}
		}
	}
}

static void waving_cloth_build_result_matrices(
	MGS00_WAVING_CLOTH_WORK *work,
	MGS00_WAVING_CLOTH_SCRATCH *scratch )
{
	FVECTOR rest, restWorld, axis, cross, absoluteRotation ;
	FVECTOR inverseRotation, displacement, next ;
	int parent, parentParent, sourceMatrix, i ;
	float axisLengthSquared, restLengthSquared, cosine ;
	float crossLengthSquared, ratio, feedback ;
	float lengthProduct ;

	for( i = 0 ; i < work->simulationPasses ; i++ ){
		scratch->position[ i ] =
			scratch->matrix[ i ].row[ 3 ] ;
		work->simulationBuffer[ i ] = scratch->position[ i ] ;
		scratch->resultMatrix[ i ] = scratch->matrix[ i ] ;
		MT_MatrixToQuat( &scratch->rotation[ i ],
			&scratch->resultMatrix[ i ] ) ;
	}
	for( i = work->simulationPasses ;
	     i < work->simulationVertexCount ; i++ ){
		parent = work->parentIndex[ i ] ;
		rest = work->skeletonTranslation[ i ] ;
		sourceMatrix = work->jointRemap[ i ] ;
		if( parent < work->simulationPasses ){
			rest.vw = 1.0F ;
			MGS00_ApplyMatrix( &next, &scratch->matrix[ sourceMatrix ],
				&rest ) ;
			cloth_subtract( &displacement, &next,
				&scratch->position[ i ] ) ;
			next.vw = 1.0F ;
			displacement.vw = scratch->position[ i ].vw ;
			work->simulationBuffer[ i ] = next ;
			scratch->position[ i ] = next ;
			work->position[ i ] = displacement ;
			continue ;
		}

		parentParent = work->parentIndex[ parent ] ;
		cloth_subtract( &axis, &scratch->position[ i ],
			&scratch->position[ parent ] ) ;
		rest.vw = 0.0F ;
		MGS00_ApplyMatrix( &restWorld,
			&scratch->matrix[ sourceMatrix ], &rest ) ;
		axisLengthSquared = cloth_length_squared( &axis ) ;
		restLengthSquared = cloth_length_squared( &restWorld ) ;

		lengthProduct = axisLengthSquared * restLengthSquared ;
		if( lengthProduct > 0.0F && isfinite( lengthProduct ) ){
			cosine = cloth_dot_xyz( &axis, &restWorld ) /
				sqrtf( lengthProduct ) ;
		}else{
			cosine = 1.0F ;
		}
		cloth_cross( &cross, &restWorld, &axis ) ;
		crossLengthSquared = cloth_length_squared( &cross ) ;
		if( cosine > 1.0F ) cosine = 1.0F ;
		if( cosine < -1.0F ) cosine = -1.0F ;
		if( crossLengthSquared > 0.0F ){
			cloth_scale_xyz( &cross, &cross,
				sqrtf( ( 1.0F - cosine ) * 0.5F /
					crossLengthSquared ) ) ;
		}else{
			cross.vx = 0.0F ;
			cross.vy = 0.0F ;
			cross.vz = 0.0F ;
		}
		cross.vw = sqrtf( ( 1.0F + cosine ) * 0.5F ) ;
		MT_QuatFromVectors( &absoluteRotation, &cross,
			&scratch->baseRotation[ sourceMatrix ] ) ;
		scratch->rotation[ parent ] = absoluteRotation ;
		MGS00_QuatInverse( &inverseRotation,
			&scratch->rotation[ parentParent ] ) ;
		MT_QuatFromVectors( &work->delta[ parent ], &inverseRotation,
			&scratch->rotation[ parent ] ) ;
		MT_QuatToMatrix( &scratch->resultMatrix[ parent ],
			&absoluteRotation ) ;
		scratch->resultMatrix[ parent ].row[ 3 ] =
			scratch->position[ parent ] ;
		if( work->delta[ parent ].vw < 0.0F ){
			work->delta[ parent ].vx = -work->delta[ parent ].vx ;
			work->delta[ parent ].vy = -work->delta[ parent ].vy ;
			work->delta[ parent ].vz = -work->delta[ parent ].vz ;
			work->delta[ parent ].vw = -work->delta[ parent ].vw ;
		}

		ratio = restLengthSquared > 0.0F ?
			axisLengthSquared / restLengthSquared : 1.0F ;

		if( ratio == 0.0F ){
			scratch->position[ i ] = scratch->position[ parent ] ;
			feedback = 0.4F ;
		}else if( ratio > 1.0201F ){
			cloth_scale_xyz( &axis, &axis, 1.009F / sqrtf( ratio ) ) ;
			cloth_add( &scratch->position[ i ],
				&scratch->position[ parent ], &axis ) ;
			feedback = 0.4F ;
		}else if( ratio < 0.9801F ){
			cloth_scale_xyz( &axis, &axis, 0.991F / sqrtf( ratio ) ) ;
			cloth_add( &scratch->position[ i ],
				&scratch->position[ parent ], &axis ) ;
			feedback = 0.4F ;
		}else if( ratio > 1.01505625F ){
			feedback = ( 1.01F - sqrtf( ratio ) ) / 0.0025F ;
		}else if( ratio < 0.98505625F ){
			feedback = ( sqrtf( ratio ) - 0.99F ) / 0.0025F ;
		}else{
			feedback = 1.0F ;
		}
		next = scratch->position[ i ] ;
		cloth_subtract( &displacement, &next,
			&work->simulationBuffer[ i ] ) ;
		displacement.vw = work->simulationBuffer[ i ].vw ;
		cloth_scale_xyz( &work->position[ i ], &displacement, feedback ) ;
		next.vw = 1.0F ;
		work->simulationBuffer[ i ] = next ;
	}
	for( i = 0 ; i < work->modelMatrixCount ; i++ ){
		work->baseMatrix[ i ] = scratch->resultMatrix[ i ] ;
	}
	work->model->local = scratch->resultMatrix[ 0 ] ;
	for( i = 0 ; i < work->modelMatrixCount ; i++ ){
		work->model->worldMats[ i ] = scratch->resultMatrix[ i ] ;
	}
}

static void waving_cloth_simulate(
	MGS00_WAVING_CLOTH_WORK *work )
{
	MGS00_WAVING_CLOTH_SCRATCH *scratch ;
	u_char *arrays ;
	FVECTOR line[ 3 ], hit ;
	int count ;

	waving_cloth_scratch_begin() ;
	scratch = ( MGS00_WAVING_CLOTH_SCRATCH * )
		waving_cloth_scratch_alloc( sizeof( *scratch ) ) ;
	scratch->targetInverse = NULL ;
	if( work->target != NULL ){
		scratch->targetInverse = ( FMATRIX * )waving_cloth_scratch_alloc(
			work->target->matrixCount * sizeof( FMATRIX ) ) ;
	}
	count = work->simulationVertexCount ;
	arrays = ( u_char * )waving_cloth_scratch_alloc(
		count * ( 5 * sizeof( FVECTOR ) + sizeof( FMATRIX ) ) ) ;
	scratch->force = ( FVECTOR * )arrays ;
	scratch->parentForce = scratch->force + count ;
	scratch->residualForce = scratch->parentForce + count ;
	scratch->position = scratch->residualForce + count ;
	scratch->rotation = scratch->position + count ;
	scratch->resultMatrix = ( FMATRIX * )( scratch->rotation + count ) ;

	scratch->gravity.vx = 0.0F ;
	scratch->gravity.vy = MGS00_WAVING_CLOTH_LINK_STEP ;
	scratch->gravity.vz = 0.0F ;
	scratch->gravity.vw = 0.0F ;
	if( work->gravityHoldTime != 0 ){
		scratch->gravity.vy = -work->gravityOverride ;
	}
	waving_cloth_build_anchor_matrices( work, scratch ) ;
	memset( scratch->force, 0, count * sizeof( FVECTOR ) ) ;
	scratch->grounded = 0 ;
	if( work->collisionJointCount != 0 ){
		line[ 0 ] = scratch->matrix[ 0 ].row[ 3 ] ;
		line[ 1 ] = line[ 0 ] ;
		line[ 0 ].vy -= 3000.0F ;
		line[ 2 ].vx = line[ 1 ].vx - line[ 0 ].vx ;
		line[ 2 ].vy = line[ 1 ].vy - line[ 0 ].vy ;
		line[ 2 ].vz = line[ 1 ].vz - line[ 0 ].vz ;
		line[ 2 ].vw = line[ 1 ].vw - line[ 0 ].vw ;
		if( COL_LineCheck( line, &hit, 0 ) != 0 ){
			scratch->grounded = 1 ;
			scratch->groundHeight = hit.vy ;
		}
	}
	waving_cloth_prepare_target( work, scratch ) ;
	waving_cloth_trace_solver( work, scratch, "prepare" ) ;
	waving_cloth_accumulate_forces( work, scratch ) ;
	waving_cloth_trace_solver( work, scratch, "forces" ) ;
	waving_cloth_solve_links( work, scratch ) ;
	waving_cloth_trace_solver( work, scratch, "solve" ) ;
	waving_cloth_build_result_matrices( work, scratch ) ;
	waving_cloth_scratch_release() ;
	if( work->target != NULL ) waving_cloth_scratch_release() ;
	waving_cloth_scratch_release() ;
}

static void waving_cloth_set_rotation( MGS00_WAVING_CLOTH_WORK *work,
	short const *angle )
{
	float x, y, z ;

	x = ( float )angle[ 0 ] * MGS00_WAVING_CLOTH_ANGLE_SCALE ;
	y = ( float )angle[ 1 ] * MGS00_WAVING_CLOTH_ANGLE_SCALE ;
	z = ( float )angle[ 2 ] * MGS00_WAVING_CLOTH_ANGLE_SCALE ;
	waving_cloth_identity( &work->rotationMatrix ) ;
	MT_RotMatrixZ( &work->rotationMatrix, &work->rotationMatrix, z ) ;
	MT_RotMatrixX( &work->rotationMatrix, &work->rotationMatrix, x ) ;
	MT_RotMatrixY( &work->rotationMatrix, &work->rotationMatrix, y ) ;
}

static int waving_cloth_process_messages(
	MGS00_WAVING_CLOTH_WORK *work )
{
	MGS00_CLOTH_PRESET const *sample ;
	ACT_MSG *message ;
	ACT_MSG outgoing ;
	int outgoingData[ 2 ] ;
	int count, command, value, reset, i ;
	float speed ;
	short angle[ 3 ] ;

	reset = 0 ;
	count = ACT_MsgGet( work->messageId, &message ) ;
	for( i = 0 ; i < count ; i++, message++ ){
		if( message->message_len < 2 || message->message == NULL ) continue ;
		command = message->message[ 0 ] ;
		if( command >= 4 && command <= 8 && message->message_len < 4 ) continue ;
		value = message->message[ 1 ] ;
		switch( command ){
		case 0:
			if( value == -1 ) work->visible ^= 1 ;
			else if( value >= 0 && value < 2 ) work->visible = value ;
			break ;
		case 1:
			sample = MGS00_ClothPreset( value ) ;
			if( sample == NULL ) break ;
			DBG_Printf( "HairEvm : ParamChange %d\n",
				value ) ;
			work->modelParam.springU = sample->springU ;
			work->modelParam.pa = sample->pa ;
			work->modelParam.inverseSpringU = 1.0F / sample->springU ;
			work->modelParam.recoverU = -sample->recoverU ;
			work->modelParam.xlimit = sample->xlimit ;
			work->modelParam.k = -sample->k ;
			work->modelParam.gravity = sample->gravity ;
			work->collisionScale = sample->collisionScale ;
			work->collisionOffset = sample->collisionOffset ;
			work->sampleIndex = value ;
			break ;
		case 2:
			if( MGS00_ClothLightAdjustment( value ) != NULL )
				work->lightingMode = value ;
			break ;
		case 3:
			if( value == -1 ){
				work->simulationMode ^= 1 ;
			}else if( value == -2 ){
				reset = 1 ;
			}else if( value >= 0 && value < 2 ){
				work->simulationMode = value ;
			}
			if( work->simulationMode != 0 ) reset = 1 ;
			break ;
		case 4:
			if( message->message[ 2 ] == 0 ){
				work->gravityHoldTime = 0 ;
				work->gravityFadeTime = message->message[ 3 ] > 0 ?
					message->message[ 3 ] : 0 ;
				break ;
			}
			speed = value > 0 ? ( float )value * 0.01F : 10.0F ;
			work->gravityOverride = speed ;
			work->gravityHoldTime = message->message[ 2 ] < 0 ?
				-1 : message->message[ 2 ] ;
			work->gravityFadeTime = message->message[ 3 ] < 0 ?
				0 : message->message[ 3 ] ;
			break ;
		case 5:
			work->targetPosition.vx = ( float )value ;
			work->targetPosition.vy =
				( float )message->message[ 2 ] ;
			work->targetPosition.vz =
				( float )message->message[ 3 ] ;
			work->targetPosition.vw = 1.0F ;
			break ;
		case 6:
			work->targetPosition.vx += ( float )value ;
			work->targetPosition.vy +=
				( float )message->message[ 2 ] ;
			work->targetPosition.vz +=
				( float )message->message[ 3 ] ;
			break ;
		case 7:
		case 8:
			angle[ 0 ] = ( short )value ;
			angle[ 1 ] = ( short )message->message[ 2 ] ;
			angle[ 2 ] = ( short )message->message[ 3 ] ;
			waving_cloth_set_rotation( work, angle ) ;
			break ;
		case 9:
			outgoing.address = value ;
			outgoing.length = 1 ;
			outgoing.flag = 0 ;
			outgoing.message = outgoingData ;
			outgoing.message_len = 2 ;
			outgoingData[ 0 ] = ( int )work->messageId ;
			outgoingData[ 1 ] = work->sampleIndex ;
			ACT_MsgSend( &outgoing ) ;
			break ;
		}
	}
	return reset ;
}

static void waving_cloth_update_draw_state(
	MGS00_WAVING_CLOTH_WORK *work )
{
	u_int flags ;
	MGS00_CLOTH_LIGHT_ADJUSTMENT const *lightScale ;
	float old0, old1, old2, value ;
	int i ;

	if( work->target != NULL ){
		if( work->forceDisplay != 0 ){
			if( work->visible != 0 ){
				work->model->createFlags &= ~work->simulationFlags ;
			}else{
				work->model->createFlags |= work->simulationFlags ;
			}
		}else{
			flags = work->simulationFlags & work->visible ;
			flags &= 0x0f00 ;
			if( work->visible != 0 ){
				work->model->createFlags =
					( work->model->createFlags & ~work->simulationFlags ) |
					flags ;
			}else{
				work->model->createFlags |= work->simulationFlags ;
			}
		}
		work->light[ 0 ] = work->target->light[ 0 ] ;
		work->light[ 1 ] = work->target->light[ 1 ] ;
	}else{
		if( work->visible != 0 ) work->model->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
		else work->model->createFlags |= DG_EVMOBJ_INVISIBLE ;
		DG_GetLightMatrix( &work->targetPosition, work->light ) ;
	}
	if( work->lightingMode == 0 ) return ;
	lightScale = MGS00_ClothLightAdjustment( work->lightingMode ) ;
	if( lightScale == NULL ) return ;
	for( i = 0 ; i < 3 ; i++ ){
		old0 = work->light[ 1 ].m[ 0 ][ i ] ;
		old1 = work->light[ 1 ].m[ 1 ][ i ] ;
		old2 = work->light[ 1 ].m[ 2 ][ i ] ;
		work->light[ 1 ].m[ 0 ][ i ] = old0 * lightScale->diffuse ;
		work->light[ 1 ].m[ 1 ][ i ] = old1 * lightScale->diffuse ;
		work->light[ 1 ].m[ 2 ][ i ] = old2 * lightScale->diffuse ;
		value = work->light[ 1 ].m[ 3 ][ i ] +
			( old0 + old1 + old2 ) * lightScale->ambient ;
		work->light[ 1 ].m[ 3 ][ i ] = value > 255.0F ? 255.0F : value ;
	}
}

void MGS00_WavingClothMoveWithObject(
	MGS00_WAVING_CLOTH_WORK *work )
{
	int previousMode, reset ;

	previousMode = work->simulationMode ;
	reset = 0 ;
	if( previousMode == 2 ){
		reset = 1 ;
		previousMode = 0 ;
		work->simulationMode = 1 ;
	}
	reset |= waving_cloth_process_messages( work ) ;
	waving_cloth_update_draw_state( work ) ;
	if( reset != 0 ) waving_cloth_reset_base( work ) ;
	if( work->simulationMode != 0 ) waving_cloth_simulate( work ) ;
	if( work->gravityHoldTime > 0 ){
		work->gravityHoldTime-- ;
	}else if( work->gravityFadeTime > 0 ){
		work->gravityOverride -= work->gravityOverride /
			( float )work->gravityFadeTime ;
		work->gravityFadeTime-- ;
	}
	( void )previousMode ;
}

void MGS00_WavingClothInitSimulation(
	MGS00_WAVING_CLOTH_WORK *work )
{
	waving_cloth_calculate_base( work ) ;
	waving_cloth_reset_base( work ) ;
	MGS00_WavingClothMoveWithObject( work ) ;
}

int MGS00_WavingClothInitObject( MGS00_WAVING_CLOTH_WORK *work,
	u_int modelResourceId, int flags )
{
	AN_MDC_DEF const *file ;
	AN_SKELETON const *skeleton ;
	int matrixCount, vertexCount ;
	int i, j ;

	( void )flags ;
	file = AN_GetMdcDefinition(
		FS_RESID_KEY( FS_RESID_MODEL_A, modelResourceId ) );
	if( file == NULL ) return 0 ;

	matrixCount = file->matrixCount ;
	vertexCount = matrixCount ;
	skeleton = file->skeleton ;
	for( i = 0 ; i < matrixCount ; i++ ){
		if( skeleton[ i ].parentIndex == i - 1 ) continue ;
		for( j = i ; j < matrixCount ; j++ ){
			if( skeleton[ j ].parentIndex == i - 1 ) break ;
		}
		if( j == matrixCount ) vertexCount++ ;
	}
	vertexCount++ ;
	DBG_Printf( "n_ex_models %d\n", vertexCount ) ;

	work->model = AN_CreateModel( file->resource, 0 ) ;
	if( work->model == NULL ) return 0 ;
	AN_SetFrame( work->model, 0 ) ;
	if( work->target != NULL ){
		work->simulationBuffer = ( FVECTOR * )MEM_Alloc(
			vertexCount * ( 9 * sizeof( FVECTOR ) +
			2 * sizeof( int ) ), 2, 16 ) ;
		if( work->simulationBuffer == NULL ) return 0 ;
	}

	work->position = work->simulationBuffer + vertexCount ;
	work->velocity = work->position + vertexCount ;
	work->skeletonTranslation = work->velocity + vertexCount ;
	work->delta = work->skeletonTranslation + vertexCount ;
	work->baseMatrix = ( FMATRIX * )( work->delta + vertexCount ) ;
	work->parentIndex = ( int * )( work->baseMatrix + vertexCount ) ;
	work->jointRemap = work->parentIndex + vertexCount ;
	work->modelMatrixCount = matrixCount ;
	work->simulationVertexCount = vertexCount ;
	work->simulationFlags = MGS00_WAVING_CLOTH_DEFAULT_FLAGS ;
	return 1 ;
}

static void waving_cloth_exit_model(
	MGS00_WAVING_CLOTH_WORK *work )
{
	if( work->model != NULL ){
		AN_RefreshFrame( work->model ) ;
		AN_DestroyModel( work->model ) ;
	}
	if( work->simulationBuffer != NULL ){
		MEM_Free( work->simulationBuffer ) ;
	}
}

void MGS00_WavingClothExit(
	MGS00_WAVING_CLOTH_WORK *work )
{
	waving_cloth_exit_model( work ) ;
}

long MGS00_WavingClothSignal( void *actor, int signal,
	ACT_SIGNAL_VALUE value )
{
	MGS00_WAVING_CLOTH	*cloth ;
	MGS00_WAVING_CLOTH_WORK	*work ;
	u_long			handle ;
	int			bloodSignal ;

	cloth = ( MGS00_WAVING_CLOTH * )actor ;
	work = &cloth->work ;

	switch( signal ){
	case MGS00_WAVING_CLOTH_SIGNAL_MODE:
		if( work->simulationMode != 0 ){
			work->simulationMode = value.number ;
		}else if( value.number != 0 ){
			work->simulationMode = 2 ;
		}else{
			work->simulationMode = 0 ;
		}
		break ;

	case MGS00_WAVING_CLOTH_SIGNAL_BLOOD_CREATE:
		if( work->oozeBloodHandle == 0 ){
			handle = MGS00_PlayerOozeBloodCreate( work->model,
				work->modelResourceId ) ;
			work->oozeBloodHandle = handle ;
			ACT_AddChildActor( cloth->actor.handle, handle ) ;
		}
		break ;

	case MGS00_WAVING_CLOTH_SIGNAL_BLOOD_ON:
	case MGS00_WAVING_CLOTH_SIGNAL_BLOOD_OFF:
	case MGS00_WAVING_CLOTH_SIGNAL_BLOOD_ALT:
		if( work->oozeBloodHandle == 0 ){
			DBG_Printf( "hair.cc : ooze blood is not initialized.\n" ) ;
		}else{
			if( signal == MGS00_WAVING_CLOTH_SIGNAL_BLOOD_ON ){
				bloodSignal = MGS00_WAVING_CLOTH_BLOOD_ON_SIGNAL ;
			}else if( signal ==
				MGS00_WAVING_CLOTH_SIGNAL_BLOOD_OFF ){
				bloodSignal = MGS00_WAVING_CLOTH_BLOOD_OFF_SIGNAL ;
			}else{
				bloodSignal = MGS00_WAVING_CLOTH_BLOOD_ALT_SIGNAL ;
			}
			ACT_SignalActor( work->oozeBloodHandle,
				bloodSignal, value ) ;
		}
		break ;

	case MGS00_WAVING_CLOTH_SIGNAL_HIDE:
		if( work->forceDisplay != 0 ){
			work->visible = 0 ;
		}else{
			DBG_Printf( "waving cloth: hide signal ignored (follows parent state)\n" ) ;
		}
		break ;

	case MGS00_WAVING_CLOTH_SIGNAL_SHOW:
		if( work->forceDisplay != 0 ){
			work->visible = 1 ;
		}else{
			DBG_Printf( "waving cloth: show signal ignored (follows parent state)\n" ) ;
		}
		break ;

	case MGS00_WAVING_CLOTH_SIGNAL_COPY_TARGET:
		work->copyTarget = value.data ;
		break ;

	case MGS00_WAVING_CLOTH_SIGNAL_COPY_JOINT:
		work->copyTargetJoint = value.number ;
		break ;
	}
	return 0 ;
}

void MGS00_WavingClothCopyTargetMatrices(
	MGS00_WAVING_CLOTH *cloth )
{
	MGS00_WAVING_CLOTH_WORK *work ;
	FMATRIX *source, *target ;
	int i ;

	work = &cloth->work ;
	if( work->copyTarget == NULL || work->copyTargetJoint < 0 ) return ;

	source = work->model->worldMats ;
	target = &work->copyTarget->worldMats[ work->copyTargetJoint ] ;
	for( i = 0 ; i < work->model->matrixCount ; i++ ){
		*target++ = *source++ ;
	}
}

int MGS00_WavingClothSetModel( u_long handle,
	u_int modelId )
{
	MGS00_WAVING_CLOTH *cloth ;
	AN_MODEL *model ;
	AN_MODEL_RESOURCE *modelData ;

	cloth = ( MGS00_WAVING_CLOTH * )ACT_ResolveHandle( handle ) ;
	modelData = AN_GetModelResource(
		FS_RESID_KEY( FS_RESID_MODEL_A, modelId ) );
	if( cloth == NULL || modelData == NULL ) return -1 ;
	model = AN_CreateModel( modelData, 0 ) ;
	if( model == NULL ) return -1 ;
	MGS00_PlayerOozeBloodDetach( ( MGS00_PLAYER_OOZE_BLOOD * )
		ACT_ResolveHandle( cloth->work.oozeBloodHandle ) ) ;
	cloth->work.model->createFlags |= DG_EVMOBJ_INVISIBLE ;
	AN_RefreshFrame( cloth->work.model ) ;
	AN_DestroyModel( cloth->work.model ) ;
	AN_SetFrame( model, 0 ) ;
	cloth->work.model = model ;
	cloth->work.modelResourceId = modelId ;
	if( cloth->work.oozeBloodHandle != 0 )
		ACT_DestroyActor( cloth->work.oozeBloodHandle ) ;
	cloth->work.oozeBloodHandle =
		MGS00_PlayerOozeBloodCreate( model, modelId ) ;
	ACT_AddChildActor( cloth->actor.handle,
		cloth->work.oozeBloodHandle ) ;
	return 1 ;
}

MGS00_WAVING_CLOTH_WORK *MGS00_WavingClothGetWork(
	u_long handle )
{
	MGS00_WAVING_CLOTH *cloth ;

	cloth = ( MGS00_WAVING_CLOTH * )ACT_ResolveHandle( handle ) ;
	return &cloth->work ;
}

static int waving_cloth_attachment_valid( MGS00_WAVING_CLOTH_WORK const *work,
	MGS00_CLOTH_ATTACHMENT const *preset, AN_MODEL const *target, int targetJoint )
{
	int i, sourceJoint, mappedJoint ;

	if( work->model == NULL ) return 0 ;
	if( target != NULL && ( target->worldMats == NULL || target->light == NULL ||
	    targetJoint < 0 || targetJoint >= target->matrixCount ) ) return 0 ;
	if( preset->mappingCount != 0 && ( target == NULL ||
	    target->skeleton == NULL || work->model->skeleton == NULL ) ) return 0 ;
	for( i = 0 ; i < preset->mappingCount ; i++ ){
		sourceJoint = preset->mapping[ i ].sourceJoint ;
		mappedJoint = preset->mapping[ i ].targetJoint ;
		if( sourceJoint >= MGS00_WAVING_CLOTH_MATRIX_LIMIT ||
		    sourceJoint >= work->model->matrixCount ||
		    mappedJoint >= target->matrixCount ) return 0 ;
	}
	if( preset->collisionJoints != NULL &&
	    preset->collisionJointCount > ( int )sizeof( work->collisionJoint ) ) return 0 ;
	if( target != NULL && preset->collisionJointCount != 0 &&
	    work->simulationVertexCount > MGS00_WAVING_CLOTH_MAPPED_PASSES ){
		if( preset->collisionJoints == NULL || target->skeleton == NULL ||
		    preset->collisionJointCount > ( int )sizeof( work->collisionJoint ) ) return 0 ;
		for( i = 0 ; i < preset->collisionJointCount ; i++ ){
			if( preset->collisionJoints[ i ] >= target->matrixCount ) return 0 ;
		}
	}
	return 1 ;
}

static int MGS00_WavingClothGetOptionValue( float ovalParameter,
	MGS00_WAVING_CLOTH_WORK *work, int sampleIndex, AN_MODEL *target,
	int targetJoint, FVECTOR const *sourcePosition,
	SVECTOR const *sourceRotation, int reserved0, int reserved1,
	int forceDisplay, int lightingMode,
	u_int boundModelId )
{
	MGS00_CLOTH_PRESET const	*sample ;
	MGS00_CLOTH_ATTACHMENT const *preset ;
	u_char const	*collisionJoint ;
	AN_SKELETON	*modelSkeleton ;
	AN_SKELETON	*targetSkeleton ;
	FMATRIX		*matrix ;
	FVECTOR		position ;
	SVECTOR		rotation ;
	float		angleX, angleY, angleZ ;
	int		sourceJoint, mappedTargetJoint ;
	int		row ;
	int		i ;

	( void )reserved0 ;
	( void )reserved1 ;
	sample = MGS00_ClothPreset( sampleIndex ) ;
	preset = MGS00_ClothAttachment( sampleIndex ) ;
	if( sample == NULL || preset == NULL ||
	    MGS00_ClothLightAdjustment( lightingMode ) == NULL ||
	    !waving_cloth_attachment_valid( work, preset, target, targetJoint ) ) return 0 ;

	work->modelParam.springU = MGS00_WAVING_CLOTH_DEFAULT_P ;
	work->modelParam.pa = MGS00_WAVING_CLOTH_DEFAULT_P ;
	work->modelParam.inverseSpringU =
		MGS00_WAVING_CLOTH_DEFAULT_INVERSE ;
	work->modelParam.recoverU = MGS00_WAVING_CLOTH_DEFAULT_RECOVER ;
	work->modelParam.k = MGS00_WAVING_CLOTH_DEFAULT_K ;
	work->modelParam.gravity = MGS00_WAVING_CLOTH_DEFAULT_GRAVITY ;
	work->modelParam.xlimit = MGS00_WAVING_CLOTH_DEFAULT_XLIMIT ;
	work->ovalParameter = MGS00_WAVING_CLOTH_DEFAULT_OVAL ;
	work->collisionScale = 0.0F ;
	work->collisionOffset = 0.0F ;
	work->collisionJointCount = 0 ;
	work->forceDisplay = 0 ;
	work->visible = 1 ;
	work->lightingMode = 0 ;
	work->boundModel = NULL ;
	work->simulationMode = 1 ;
	work->gravityOverride = 0.0F ;
	work->gravityHoldTime = 0 ;
	work->gravityFadeTime = 0 ;

	memset( work->attachment, 0, sizeof( work->attachment ) ) ;
	work->rotationMatrix = MGS00_ClothIdentity ;
	work->simulationPasses = MGS00_WAVING_CLOTH_INITIAL_PASSES ;
	work->target = NULL ;
	work->targetJoint[ 0 ] = 0 ;
	work->mappingCount = 0 ;
	work->mapping = NULL ;
	work->vertexYScale = NULL ;

	work->modelParam.springU = sample->springU ;
	work->modelParam.pa = sample->pa ;
	work->modelParam.inverseSpringU = 1.0F / sample->springU ;
	work->modelParam.recoverU = -sample->recoverU ;
	work->modelParam.k = -sample->k ;
	work->modelParam.gravity = sample->gravity ;
	work->modelParam.xlimit = sample->xlimit ;
	work->collisionScale = sample->collisionScale ;
	work->collisionOffset = sample->collisionOffset ;

	work->vertexYScale = preset->vertexYScale ;
	work->collisionJointCount = preset->collisionJointCount ;
	collisionJoint = preset->collisionJoints ;
	work->sampleIndex = sampleIndex ;
	work->mappingCount = preset->mappingCount ;
	work->mapping = preset->mapping ;

	for( i = 0 ; i < work->mappingCount ; i++ ){
		sourceJoint = work->mapping[ i ].sourceJoint ;
		mappedTargetJoint = work->mapping[ i ].targetJoint ;
		work->targetJoint[ sourceJoint ] = mappedTargetJoint ;
		work->attachment[ sourceJoint ] =
			&work->mappedWorld[ sourceJoint ] ;

		matrix = &work->mappedLocal[ sourceJoint ] ;
		memset( matrix, 0, sizeof( *matrix ) ) ;
		for( row = 0 ; row < 4 ; row++ ){
			matrix->m[ row ][ row ] = 1.0F ;
		}

		modelSkeleton = &work->model->skeleton[ sourceJoint ] ;
		targetSkeleton = &target->skeleton[ mappedTargetJoint ] ;
		matrix->m[ 3 ][ 0 ] = modelSkeleton->boundOffset.vx -
			targetSkeleton->boundOffset.vx ;
		matrix->m[ 3 ][ 1 ] = modelSkeleton->boundOffset.vy -
			targetSkeleton->boundOffset.vy ;
		matrix->m[ 3 ][ 2 ] = modelSkeleton->boundOffset.vz -
			targetSkeleton->boundOffset.vz ;
		matrix->m[ 3 ][ 3 ] = 1.0F ;
	}
	work->simulationPasses = MGS00_WAVING_CLOTH_MAPPED_PASSES ;

	position.vx = 0.0F ;
	position.vy = 0.0F ;
	position.vz = 0.0F ;
	position.vw = 0.0F ;
	if( sourcePosition != NULL ) position = *sourcePosition ;
	position.vw = 1.0F ;

	work->target = target ;
	work->targetJoint[ 0 ] = targetJoint ;
	if( target != NULL ){
		work->attachment[ 0 ] = &target->worldMats[ targetJoint ] ;
		memcpy( &work->light[ 0 ], target->light,
			sizeof( work->light ) ) ;
	}else{
		DG_GetLightMatrix( &position, &work->light[ 0 ] ) ;
	}
	work->model->light = &work->light[ 0 ] ;

	work->ovalParameter = ovalParameter ;
	if( work->collisionJointCount > 0 && collisionJoint != NULL ){
		for( i = 0 ; i < work->collisionJointCount ; i++ ){
			work->collisionJoint[ i ] = collisionJoint[ i ] ;
		}
		if( work->target != NULL && work->collisionJointCount != 0 ){
			work->collisionJointCount = preset->collisionJointCount ;
		}
	}

	if( boundModelId != 0 ){
		work->boundModel = AN_GetMdcDefinition(
			FS_RESID_KEY( FS_RESID_MODEL_A, boundModelId ) );
	}
	work->forceDisplay = forceDisplay ;
	work->lightingMode = lightingMode ;

	rotation.vx = 0 ;
	rotation.vy = 0 ;
	rotation.vz = 0 ;
	rotation.pad = 0 ;
	if( sourceRotation != NULL ) rotation = *sourceRotation ;
	angleX = ( float )rotation.vx * MGS00_WAVING_CLOTH_ANGLE_SCALE ;
	angleY = ( float )rotation.vy * MGS00_WAVING_CLOTH_ANGLE_SCALE ;
	angleZ = ( float )rotation.vz * MGS00_WAVING_CLOTH_ANGLE_SCALE ;

	work->rotationMatrix = MGS00_ClothIdentity ;
	MT_RotMatrixZ( &work->rotationMatrix, &work->rotationMatrix,
		angleZ ) ;
	MT_RotMatrixX( &work->rotationMatrix, &work->rotationMatrix,
		angleX ) ;
	MT_RotMatrixY( &work->rotationMatrix, &work->rotationMatrix,
		angleY ) ;
	work->rotationMatrix.m[ 3 ][ 0 ] = position.vx ;
	work->rotationMatrix.m[ 3 ][ 1 ] = position.vy ;
	work->rotationMatrix.m[ 3 ][ 2 ] = position.vz ;
	work->rotationMatrix.m[ 3 ][ 3 ] = position.vw ;
	return 1 ;
}

static int MGS00_WavingClothGetResources( float ovalParameter,
	MGS00_WAVING_CLOTH_WORK *work, u_int modelResourceId,
	int sampleIndex, AN_MODEL *target, int targetJoint,
	FVECTOR const *position, SVECTOR const *rotation, int reserved0,
	int reserved1, int forceDisplay, int lightingMode,
	u_int boundModelId )
{
	MGS00_CLOTH_ATTACHMENT const *preset ;

	preset = MGS00_ClothAttachment( sampleIndex ) ;
	if( preset == NULL || MGS00_ClothLightAdjustment( lightingMode ) == NULL ||
	    ( preset->mappingCount != 0 && target == NULL ) ) return 0 ;
	work->target = target ;
	if( MGS00_WavingClothInitObject( work, modelResourceId, 0 ) == 0 ){
		return 0 ;
	}
	return MGS00_WavingClothGetOptionValue( ovalParameter, work, sampleIndex,
		target, targetJoint, position, rotation, reserved0, reserved1,
		forceDisplay, lightingMode, boundModelId ) ;
}

u_long MGS00_WavingClothCreate( float ovalParameter, u_int messageId,
	u_int modelResourceId, int sampleIndex, AN_MODEL *target,
	int targetJoint, FVECTOR const *position, SVECTOR const *rotation,
	int reserved0, int reserved1, int forceDisplay, int lightingMode,
	u_int boundModelId )
{
	MGS00_WAVING_CLOTH	*cloth ;
	MGS00_WAVING_CLOTH_WORK	*work ;
	u_long			handle ;

	if( MGS00_ClothAttachment( sampleIndex ) == NULL ||
	    MGS00_ClothLightAdjustment( lightingMode ) == NULL ) return 0 ;
	cloth = ( MGS00_WAVING_CLOTH * )MEM_Alloc(
		sizeof( MGS00_WAVING_CLOTH ), 2, 16 ) ;
	if( cloth != NULL ){
		ACT_InitNodeBase( &cloth->actor ) ;
		cloth->actor.vtable = &MGS00_WavingClothMethodTable ;
		cloth->work.model = NULL ;
		cloth->work.simulationBuffer = NULL ;
		cloth->work.copyTargetJoint = -1 ;
		cloth->work.firstUpdate = 1 ;
		cloth->work.oozeBloodHandle = 0 ;
		cloth->work.copyTarget = NULL ;
		GV_SetActorSignalFunc( &cloth->actor, MGS00_WavingClothSignal ) ;
	}

	handle = 0 ;
	if( cloth != NULL ){
		handle = ACT_CreateNode( cloth, MGS00_WAVING_CLOTH_ACTOR_KIND,
			MGS00_WAVING_CLOTH_ACTOR_PRIORITY, 0 ) ;
		if( handle == 0 ) ACT_DestroyNode( &cloth->actor ) ;
	}
	if( handle == 0 ) return 0 ;

	work = MGS00_WavingClothGetWork( handle ) ;
	if( work != NULL ){
		work->messageId = messageId ;
		work->sampleIndex = -1 ;
		if( MGS00_WavingClothGetResources( ovalParameter, work,
			modelResourceId, sampleIndex, target, targetJoint,
			position, rotation, reserved0, reserved1, forceDisplay,
			lightingMode, boundModelId ) == 0 ){
			ACT_DestroyActor( handle ) ;
			return 0 ;
		}
	}
	cloth = ( MGS00_WAVING_CLOTH * )ACT_ResolveHandle( handle ) ;
	cloth->work.modelResourceId = modelResourceId ;
	return handle ;
}

void MGS00_WavingClothUpdate(
	MGS00_WAVING_CLOTH *cloth )
{
	MGS00_WAVING_CLOTH_WORK	*work ;

	work = &cloth->work ;
	MGS00_WavingClothUpdateMappedMatrices( work ) ;
	if( work->firstUpdate != 0 ){
		work->firstUpdate = 0 ;
		MGS00_WavingClothInitSimulation( work ) ;
	}else{
		MGS00_WavingClothMoveWithObject( work ) ;
	}
	MGS00_WavingClothCopyTargetMatrices( cloth ) ;
	if( work->target != NULL ){
		work->model->fade = work->target->fade ;
		work->model->poly_alpha = work->target->poly_alpha ;
	}
}

void MGS00_WavingClothDestruct( MGS00_WAVING_CLOTH *cloth,
	u_long flags )
{
	cloth->actor.vtable = &MGS00_WavingClothMethodTable ;
	MGS00_WavingClothExit( &cloth->work ) ;
	ACT_ReleaseNode( &cloth->actor, 0 ) ;
	if( flags & ACT_RELEASE_FREEMEM ){
		if( ( cloth->actor.flags & ACT_NODE_STATIC ) == 0 ){
			MEM_Free( cloth ) ;
		}
	}
}
