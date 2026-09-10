#include "ik_system.h"
#include "frame_feedback.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libmt/libmt.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#define MGS00_IK_VECTOR_EPSILON	1.0e-12F

typedef struct _MGS00_IK_WORKSPACE {
	FMATRIX	root ;
	FMATRIX	matrices[ MGS00_IK_MAX_JOINTS + 1 ] ;
	FVECTOR	rotations[ MGS00_IK_MAX_JOINTS + 1 ] ;
	FVECTOR	translations[ MGS00_IK_MAX_JOINTS + 1 ] ;
	float	weights[ MGS00_IK_MAX_JOINTS + 1 ] ;
} MGS00_IK_WORKSPACE ;

typedef char mgs00_ik_layout_check[
	sizeof( MGS00_IK_JOINT ) == 0x50 &&
	offsetof( MGS00_IK_JOINT, translation ) == 0x30 &&
	offsetof( MGS00_IK_JOINT, weight ) == 0x44 &&
	offsetof( MGS00_IK_CONTROL, targetPosition ) == 4 * sizeof( void * ) &&
	offsetof( MGS00_IK_CONTROL, baseWorld ) == 0x10 + 4 * sizeof( void * ) &&
	offsetof( MGS00_IK_CONTROL, joints ) == 0x50 + 4 * sizeof( void * ) ? 1 : -1 ] ;


static void ik_subtract( FVECTOR *result, FVECTOR const *left,
	FVECTOR const *right )
{
	result->vx = left->vx - right->vx ;
	result->vy = left->vy - right->vy ;
	result->vz = left->vz - right->vz ;
	result->vw = left->vw - right->vw ;
}

static void ik_apply_matrix( FVECTOR *result, FMATRIX const *matrix,
	FVECTOR const *vector )
{
	FVECTOR source ;

	source = *vector ;
	result->vx = source.vx * matrix->m[ 0 ][ 0 ] +
		source.vy * matrix->m[ 1 ][ 0 ] +
		source.vz * matrix->m[ 2 ][ 0 ] +
		source.vw * matrix->m[ 3 ][ 0 ] ;
	result->vy = source.vx * matrix->m[ 0 ][ 1 ] +
		source.vy * matrix->m[ 1 ][ 1 ] +
		source.vz * matrix->m[ 2 ][ 1 ] +
		source.vw * matrix->m[ 3 ][ 1 ] ;
	result->vz = source.vx * matrix->m[ 0 ][ 2 ] +
		source.vy * matrix->m[ 1 ][ 2 ] +
		source.vz * matrix->m[ 2 ][ 2 ] +
		source.vw * matrix->m[ 3 ][ 2 ] ;
	result->vw = source.vx * matrix->m[ 0 ][ 3 ] +
		source.vy * matrix->m[ 1 ][ 3 ] +
		source.vz * matrix->m[ 2 ][ 3 ] +
		source.vw * matrix->m[ 3 ][ 3 ] ;
}

static void ik_normalize( FVECTOR *vector )
{
	float lengthSquared, inverse ;

	lengthSquared = vector->vx * vector->vx + vector->vy * vector->vy +
		vector->vz * vector->vz ;
	if( lengthSquared > MGS00_IK_VECTOR_EPSILON ){
		inverse = 1.0F / sqrtf( lengthSquared ) ;
		vector->vx *= inverse ;
		vector->vy *= inverse ;
		vector->vz *= inverse ;
	}
}

static MGS00_IK_CONTROL *ik_make_control( int flags, int jointCount,
	AN_MODEL *model )
{
	MGS00_IK_CONTROL *control ;
	MGS00_IK_JOINT *joint ;
	u_int size ;
	int index ;

	if( jointCount < 0 || jointCount > MGS00_IK_MAX_JOINTS ) return NULL ;
	size = offsetof( MGS00_IK_CONTROL, joints ) +
		( jointCount + 1 ) * sizeof( MGS00_IK_JOINT ) ;
	control = ( MGS00_IK_CONTROL * )MEM_Alloc( size, 2, 16 ) ;
	if( control == NULL ) return NULL ;
	memset( control, 0, size ) ;
	control->flags = flags ;
	control->jointCount = jointCount ;
	control->loopCount = 1 ;
	control->model = model ;
	joint = control->joints ;
	for( index = jointCount ; index >= 0 ; index--, joint++ ){
		joint->rotate.vx = 0.0F ;
		joint->rotate.vy = 0.0F ;
		joint->rotate.vz = 0.0F ;
		joint->rotate.vw = 1.0F ;
		joint->weight = 1.0F ;
	}
	return control ;
}

MGS00_IK_CONTROL *MGS00_MakeIKControl( int flags, int jointCount,
	AN_MODEL *model )
{
	return ik_make_control( flags, jointCount, model ) ;
}

void MGS00_FreeIKControl( MGS00_IK_CONTROL *control )

{
	MEM_Free( control ) ;
}

void MGS00_ConfigIKJointModel( MGS00_IK_CONTROL *control,
	int joint, int modelJoint )
{
	MGS00_IK_JOINT *target ;

	if( control == NULL ) return ;
	target = &control->joints[ joint ] ;
	target->translation = control->model->skeleton[ modelJoint ].trans ;
	target->translation.vw = 1.0F ;
	target->modelJoint = modelJoint ;
}

void MGS00_ConfigIKJointLimits( MGS00_IK_CONTROL *control,
	int joint, FVECTOR const *maximum,
	FVECTOR const *minimum )
{
	if( control == NULL ) return ;
	control->joints[ joint ].maximum = *maximum ;
	control->joints[ joint ].minimum = *minimum ;
}

void MGS00_ConfigIKJointLimitX( float maximum, float minimum,
	MGS00_IK_CONTROL *control, int joint )
{
	if( control == NULL ) return ;
	control->joints[ joint ].maximum.vx = maximum ;
	control->joints[ joint ].minimum.vx = minimum ;
}

void MGS00_ConfigIKJointLimitY( float maximum, float minimum,
	MGS00_IK_CONTROL *control, int joint )
{
	if( control == NULL ) return ;
	control->joints[ joint ].maximum.vy = maximum ;
	control->joints[ joint ].minimum.vy = minimum ;
}

void MGS00_ConfigIKJointLimitZ( float maximum, float minimum,
	MGS00_IK_CONTROL *control, int joint )
{
	if( control == NULL ) return ;
	control->joints[ joint ].maximum.vz = maximum ;
	control->joints[ joint ].minimum.vz = minimum ;
}

void MGS00_CalculateInverseKinematics(
	MGS00_IK_CONTROL *control )
{
	MGS00_IK_WORKSPACE workspace ;
	MGS00_IK_JOINT *joint ;
	FMATRIX *matrix, *topMatrix, inverseMatrix ;
	FVECTOR *rotation, *translation ;
	FVECTOR direction, targetDirection, quaternion, composed, euler ;
	float *weight ;
	int jointCount, outer, index, rebuild ;

	if( control == NULL ) return ;
	jointCount = control->jointCount ;
	if( jointCount < 0 || jointCount > MGS00_IK_MAX_JOINTS ) return ;
	workspace.root = control->baseWorld ;
	matrix = workspace.matrices ;
	rotation = workspace.rotations ;
	translation = workspace.translations ;
	weight = workspace.weights ;
	joint = control->joints ;
	for( index = 0 ; index <= jointCount ; index++ ){
		*rotation = joint->rotate ;
		*translation = joint->translation ;
		*weight = joint->weight ;
		MT_QuatToMatrix( matrix, rotation ) ;
		matrix->row[ 3 ] = *translation ;
		MT_MulMatrix( matrix, index == 0 ? &workspace.root :
			&workspace.matrices[ index - 1 ], matrix ) ;
		joint++ ;
		matrix++ ;
		rotation++ ;
		translation++ ;
		weight++ ;
	}

	topMatrix = &workspace.matrices[ jointCount ] ;
	for( outer = 0 ; outer < control->loopCount ; outer++ ){
		for( index = jointCount - 1 ; index >= 0 ; index-- ){
			matrix = &workspace.matrices[ index ] ;
			rotation = &workspace.rotations[ index ] ;
			translation = &workspace.translations[ index ] ;
			weight = &workspace.weights[ index ] ;
			ik_subtract( &direction,
				&topMatrix->row[ 3 ],
				&matrix->row[ 3 ] ) ;
			ik_subtract( &targetDirection, &control->targetPosition,
				&matrix->row[ 3 ] ) ;
			MT_InversMatrix( &inverseMatrix, matrix ) ;
			direction.vw = 0.0F ;
			targetDirection.vw = 0.0F ;
			ik_apply_matrix( &direction, &inverseMatrix, &direction ) ;
			ik_apply_matrix( &targetDirection, &inverseMatrix,
				&targetDirection ) ;
			ik_normalize( &direction ) ;
			ik_normalize( &targetDirection ) ;
			MGS00_QuatBetween( &quaternion, &direction,
				&targetDirection ) ;
			if( *weight != 1.0F ){
				MT_QuatFromVectors( &composed, rotation, &quaternion ) ;
				MT_QuatSlerp( *weight, &quaternion, &quaternion,
					&composed ) ;
				MT_QuatNormalize( &quaternion, &quaternion ) ;
				*weight = 1.0F ;
			}else{
				MT_QuatFromVectors( &quaternion, rotation,
					&quaternion ) ;
			}
			MGS00_QuatToEuler( &euler, &quaternion ) ;
			joint = &control->joints[ index ] ;
			if( euler.vx > joint->maximum.vx )
				euler.vx = joint->maximum.vx ;
			if( euler.vy > joint->maximum.vy )
				euler.vy = joint->maximum.vy ;
			if( euler.vz > joint->maximum.vz )
				euler.vz = joint->maximum.vz ;
			if( euler.vx < joint->minimum.vx )
				euler.vx = joint->minimum.vx ;
			if( euler.vy < joint->minimum.vy )
				euler.vy = joint->minimum.vy ;
			if( euler.vz < joint->minimum.vz )
				euler.vz = joint->minimum.vz ;
			MGS00_EulerToQuat( &quaternion, &euler ) ;
			*rotation = quaternion ;
			matrix = &workspace.matrices[ index ] ;
			rotation = &workspace.rotations[ index ] ;
			translation = &workspace.translations[ index ] ;
			for( rebuild = index ; rebuild <= jointCount ; rebuild++ ){
				MT_QuatToMatrix( matrix, rotation ) ;
				matrix->row[ 3 ] = *translation ;
				MT_MulMatrix( matrix, rebuild == 0 ? &workspace.root :
					&workspace.matrices[ rebuild - 1 ], matrix ) ;
				matrix++ ;
				rotation++ ;
				translation++ ;
			}
		}
	}

	for( index = 0 ; index < jointCount ; index++ ){
		control->joints[ index ].rotate = workspace.rotations[ index ] ;
	}
}
