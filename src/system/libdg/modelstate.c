#include "mgs_type.h"
#include "libdg.h"

AN_MODEL_PART *AN_FindModelPart( AN_MODEL *model, int jointId )
{
	AN_MODEL_PART	*part ;
	int			count ;

	count = model->n_parts ;
	part = model->parts ;
	while( count > 0 ){
		if( part->jointId == jointId ){
			return part ;
		}
		part++ ;
		count-- ;
	}
	return NULL ;
}

void AN_UpdateJointMatrices( AN_MODEL *model )
{
	AN_SKELETON	*skeleton ;
	FMATRIX		*world ;
	FMATRIX		*screen ;
	FMATRIX		*parent ;
	FMATRIX		result ;
	int		row, lane ;
	int			count ;

	count = model->matrixCount ;
	skeleton = model->skeleton ;
	world = model->worldMats ;
	screen = model->screenMats ;
	while( count > 0 ){
		if( skeleton->parentIndex < 0 ){
			*world = model->local ;
		}else{
			parent = model->worldMats + skeleton->parentIndex ;
			for( row = 0 ; row < 4 ; row++ ){
				for( lane = 0 ; lane < 4 ; lane++ ){
					result.m[ row ][ lane ] =
						parent->m[ 0 ][ lane ] * screen->m[ row ][ 0 ] +
						parent->m[ 1 ][ lane ] * screen->m[ row ][ 1 ] +
						parent->m[ 2 ][ lane ] * screen->m[ row ][ 2 ] +
						parent->m[ 3 ][ lane ] * screen->m[ row ][ 3 ] ;
				}
			}
			*world = result ;
		}
		skeleton++ ;
		world++ ;
		screen++ ;
		count-- ;
	}
}

void AN_ClearDrawMask0( AN_MODEL *model )
{
	model->flags &= ~AN_MODEL_DRAW_MASK0 ;
}

void AN_SetDrawMask0( AN_MODEL *model )
{
	model->flags |= AN_MODEL_DRAW_MASK0 ;
}

void AN_ClearDrawMask1( AN_MODEL *model )
{
	model->flags &= ~AN_MODEL_DRAW_MASK1 ;
}

void AN_SetDrawMask1( AN_MODEL *model )
{
	model->flags |= AN_MODEL_DRAW_MASK1 ;
}

void AN_ClearDrawMask2( AN_MODEL *model )
{
	model->flags &= ~AN_MODEL_DRAW_MASK2 ;
}

void AN_SetDrawMask2( AN_MODEL *model )
{
	model->flags |= AN_MODEL_DRAW_MASK2 ;
}
