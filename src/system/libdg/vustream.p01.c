#include "pc_runtime.h"
#include "mgs_type.h"
#include "draw_workspace.h"
#include "native_clip.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <stdint.h>
#include "libdg.h"

#define VU_BOUND_SCREEN_SCALE		2000.0f

int VU_TransformVectorBlock( GS_DRAW_WORKSPACE *work, AN_MODEL const *model,
	FMATRIX const *clipMatrix, FVECTOR const *viewport )
{
	FMATRIX			*output ;
	AN_SKELETON		*skeleton ;
	FVECTOR			scale ;
	int			count, result, i ;

	if( model->matrixCount < 0 || model->matrixCount > work->matrixCapacity ||
		model->matrixCount > work->flagCapacity ) return 0 ;
	if( model->matrixCount != 0 && ( work->matrices == NULL ||
		work->flags == NULL || model->skeleton == NULL ) ) return 0 ;
	scale.vx = viewport->vx / VU_BOUND_SCREEN_SCALE ;
	scale.vy = viewport->vy / VU_BOUND_SCREEN_SCALE ;
	scale.vz = 1.0f ;
	scale.vw = 1.0f ;
	output = work->matrices ;
	skeleton = model->skeleton ;
	count = model->matrixCount ;

	int			disableCull ;

	disableCull = GS_Environment( "GS_DIAG_DISABLE_CULL" ) != NULL ;
	result = 0 ;
	i = 0 ;
	while( count-- > 0 ){
		FMATRIX clipOutput ;
		GS_NATIVE_CLIP_FLAGS flags ;
		u_int mode ;
		int lane ;

		for( lane = 0 ; lane < 4 ; lane++ ){
			output->m[ 3 ][ lane ] -=
				output->m[ 0 ][ lane ] * skeleton->boundOffset.vx +
				output->m[ 1 ][ lane ] * skeleton->boundOffset.vy +
				output->m[ 2 ][ lane ] * skeleton->boundOffset.vz ;
		}
		GS_NativeMulMatrix( &clipOutput, clipMatrix, output ) ;
		flags = GS_NativeClassifyAabb( &clipOutput, &skeleton->boundMin,
			&skeleton->boundMax, &scale ) ;
		mode = GS_NativeMakeEvmBoundMode( flags ) ;
		if( mode <= GS_NATIVE_EVM_BOUND_MIXED ) result = 1 ;

		if( disableCull ) mode = GS_NATIVE_EVM_BOUND_NEUTRAL ;
		work->flags[ i++ ] = ( u_char )mode ;
		output++ ;
		skeleton++ ;
	}
	return disableCull ? 1 : result ;
}

void VIF_StreamInit( DG_VIF_STREAM *state, void const *src, int remaining_qwc )
{
	if( src == NULL || remaining_qwc < 0 ||
		( size_t )remaining_qwc > SIZE_MAX / sizeof( GS_QWORD ) ) remaining_qwc = 0 ;
	state->remaining_qwc = remaining_qwc ;
	state->src = ( GS_QWORD const * )src ;
	state->bank = 0 ;
	state->read_qwc = 0 ;
	state->available_qwc = remaining_qwc ;
}

void VIF_WaitStreamDma( DG_VIF_STREAM *state )
{
	( void )state ;
	GS_MEMORY_BARRIER() ;
}

int VIF_StreamReadQwc( DG_VIF_STREAM *state, GS_QWORD *dst, int count )
{
	if( count <= 0 || state->remaining_qwc <= 0 ||
		state->src == NULL || dst == NULL || state->read_qwc < 0 ) return 0 ;
	if( count > state->remaining_qwc ) count = state->remaining_qwc ;
	if( ( size_t )count > SIZE_MAX / sizeof( GS_QWORD ) ||
		count > INT_MAX - state->read_qwc ) return 0 ;
	memcpy( dst, state->src, ( size_t )count * sizeof( GS_QWORD ) ) ;
	state->src += count ;
	state->remaining_qwc -= count ;
	state->available_qwc = state->remaining_qwc ;
	state->read_qwc += count ;
	return count ;
}
