#include "mgs_type.h"
#include "fx_draw.h"
#include <string.h>
#include "../libdg/native_clip.h"

u32 FX_ClipCode( FX_DRAW_WORK const *work )
{
	u32 all = work->clipFlags.andFlags ;
	u32 any = work->clipFlags.orFlags ;
	u32 code = 0 ;

	if( ( all & 0x3c0 ) != 0 ) code = FX_CLIP_FRUSTUM_A ;
	if( ( all & 0xc0f ) != 0 ) code |= FX_CLIP_FRUSTUM_B ;
	if( ( any & 0xc0f ) == 0 ){
		code |= FX_CLIP_NEAR ;
		if( ( any & 0x3c0 ) == 0 ) code |= FX_CLIP_FAR ;
	}else if( code == 0 ){
		code = FX_CLIP_ALLIN ;
	}
	return code ;
}

u32 FX_TransformVertexArray( FX_DRAW_WORK *work, AN_MODEL const *model,
	FMATRIX const *reference )
{
	FVECTOR scale ;
	u32 result = 0 ;
	int i, lane ;

	if( work->output.failed ) return 0 ;
	if( model == NULL || reference == NULL || model->matrixCount < 0 ||
		model->matrixCount > work->frameCount || work->frameCount > FX_DRAW_FRAME_CAPACITY ||
		( model->matrixCount > 0 && model->skeleton == NULL ) ){
		FX_FailDraw( work ) ;
		return 0 ;
	}

	scale.vx = work->halfSize.vx / 2000.0f ;
	scale.vy = work->halfSize.vy / 2000.0f ;
	scale.vz = 1.0f ;
	scale.vw = 1.0f ;
	for( i = 0 ; i < model->matrixCount ; i++ ){
		AN_SKELETON const *joint = &model->skeleton[ i ] ;
		FMATRIX *matrix = &work->frameRows[ i ] ;
		FMATRIX combined ;
		u_int mode ;

		for( lane = 0 ; lane < 4 ; lane++ ){
			matrix->m[ 3 ][ lane ] -=
				matrix->m[ 0 ][ lane ] * joint->boundOffset.vx +
				matrix->m[ 1 ][ lane ] * joint->boundOffset.vy +
				matrix->m[ 2 ][ lane ] * joint->boundOffset.vz ;
		}
		GS_NativeMulMatrix( &combined, reference, matrix ) ;
		work->clipFlags = GS_NativeClassifyAabb( &combined, &joint->boundMin,
			&joint->boundMax, &scale ) ;
		mode = GS_NativeMakeEvmBoundMode( work->clipFlags ) ;
		work->frameCodes[ i ] = ( u_char )mode ;
		if( mode <= GS_NATIVE_EVM_BOUND_MIXED ) result = 1 ;
	}
	return result ;
}

u32 FX_PrepareVertexTransform( FX_DRAW_WORK *work, AN_MODEL const *obj,
	FMATRIX const *alternate )
{
	if( work->output.failed ) return 0 ;
	if( obj == NULL || obj->matrixCount < 0 || obj->matrixCount > FX_DRAW_FRAME_CAPACITY ||
		( obj->matrixCount != 0 && ( obj->worldMats == NULL || obj->skeleton == NULL ) ) ){
		FX_FailDraw( work ) ;
		return 0 ;
	}
	work->frameCount = obj->matrixCount ;
	if( obj->matrixCount != 0 ){
		memcpy( work->frameRows, obj->worldMats,
			( size_t )obj->matrixCount * sizeof( FMATRIX ) ) ;
	}
	return FX_TransformVertexArray( work, obj,
		alternate != NULL ? alternate : &work->farClip ) ;
}

static inline
void clip_build_matrix( FX_DRAW_WORK *work, FMATRIX const *basisRows,
	AN_MODEL const *obj )
{
	FMATRIX	combined ;

	GS_NativeMulMatrix( &combined, basisRows, &obj->local ) ;
	work->clipMatrix = combined ;
	work->clipScaleActive = work->clipScale ;
	work->clipBiasActive = work->clipPlane ;
}

static inline
u32 clip_test_point( FX_DRAW_WORK *work, FVECTOR const bounds[ 2 ] )
{
	work->clipFlags = GS_NativeClassifyAabbScaleBias( &work->clipMatrix,
		&bounds[ 0 ], &bounds[ 1 ], &work->clipScaleActive, &work->clipBiasActive ) ;
	return FX_ClipCode( work ) ;
}

static inline
void clip_fill_default( FX_DRAW_WORK *work )
{
	s32	i ;

	for( i = 0 ; i < FX_DRAW_CLIP_CAPACITY ; i++ ){
		work->clipCodes[ i ] = FX_CLIP_ALLIN ;
	}
	work->clipCount = FX_DRAW_CLIP_CAPACITY ;
}

u32 FX_ClipTestAll( FX_DRAW_WORK *work, AN_MODEL const *model,
	FMATRIX const *basis, s32 mode )
{
	GS_BOUND const *link ;
	GS_BOUND_ARRAY_DATA const *bounds ;
	int i ;

	if( work->output.failed ) return 0 ;
	if( model == NULL || basis == NULL ){
		FX_FailDraw( work ) ;
		return 0 ;
	}
	if( mode < 0 || mode > 2 ) return 1 ;

	link = model->boundTree ;
	if( link == NULL ){
		clip_fill_default( work ) ;
		return 1 ;
	}
	if( mode != 1 && ( link->result & FX_CLIPLINK_READY_MASK ) == 0 ){
		return mode == 2 ? 0x70000000 : 0 ;
	}
	if( link->type != 1 ){
		clip_fill_default( work ) ;
		return 1 ;
	}

	bounds = link->data.array ;
	if( bounds == NULL || bounds->count < 0 ||
		bounds->count > FX_DRAW_CLIP_CAPACITY ||
		( bounds->count != 0 &&
			( ( mode != 2 && bounds->bound == NULL ) ||
			  ( mode != 1 && bounds->result == NULL ) ) ) ){
		FX_FailDraw( work ) ;
		return 0 ;
	}
	work->clipCount = bounds->count ;
	if( mode != 2 ) clip_build_matrix( work, basis, model ) ;

	for( i = 0 ; i < bounds->count ; i++ ){
		u_char code, previous ;

		if( mode == 1 ){
			work->clipCodes[ i ] = ( u_char )clip_test_point( work, bounds->bound[ i ] ) ;
			continue ;
		}
		previous = ( u_char )bounds->result[ i ] ;
		work->clipCodes[ i ] = previous ;
		if( mode == 2 || ( previous & FX_CLIP_FRUSTUM_MASK ) != 0 ) continue ;

		code = ( u_char )clip_test_point( work, bounds->bound[ i ] ) ;
		if( ( previous & FX_CLIP_ALLIN ) == 0 || ( code & FX_CLIP_FRUSTUM_MASK ) != 0 ){
			work->clipCodes[ i ] = code ;
		}
	}
	return 1 ;
}
