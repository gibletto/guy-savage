#include "mgs_type.h"
#include "libhzx.h"

static void MakeBound( FVECTOR *b1, FVECTOR *b2, FVECTOR *v1, FVECTOR *v2 )
	__attribute__(( used )) ;

static void MakeBound( FVECTOR *b1, FVECTOR *b2, FVECTOR *v1, FVECTOR *v2 )
{
	b1->vx = v1->vx < v2->vx ? v1->vx : v2->vx ;
	b1->vy = v1->vy < v2->vy ? v1->vy : v2->vy ;
	b1->vz = v1->vz < v2->vz ? v1->vz : v2->vz ;
	b1->vw = v1->vw < v2->vw ? v1->vw : v2->vw ;
	b2->vx = v1->vx > v2->vx ? v1->vx : v2->vx ;
	b2->vy = v1->vy > v2->vy ? v1->vy : v2->vy ;
	b2->vz = v1->vz > v2->vz ? v1->vz : v2->vz ;
	b2->vw = v1->vw > v2->vw ? v1->vw : v2->vw ;
}
