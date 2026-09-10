#include "mgs_type.h"
#include "libmt.h"
#include <math.h>

#include "mgs_mathf.h"

void MT_Sin4( FVECTOR *out, FVECTOR *angles )
{

	out->vx = GS_Sinf( angles->vx ) ;
	out->vy = GS_Sinf( angles->vy ) ;
	out->vz = GS_Sinf( angles->vz ) ;
	out->vw = GS_Sinf( angles->vw ) ;
}

void MT_Cos4( FVECTOR *out, FVECTOR *angles )
{

	out->vx = GS_Cosf( angles->vx ) ;
	out->vy = GS_Cosf( angles->vy ) ;
	out->vz = GS_Cosf( angles->vz ) ;
	out->vw = GS_Cosf( angles->vw ) ;
}

void MT_Atan2_4( FVECTOR *out, FVECTOR *y, FVECTOR *x )
{

	out->vx = GS_Atan2f( y->vx, x->vx ) ;
	out->vy = GS_Atan2f( y->vy, x->vy ) ;
	out->vz = GS_Atan2f( y->vz, x->vz ) ;
	out->vw = GS_Atan2f( y->vw, x->vw ) ;
}
