#ifndef __MGS00_FRAME_FEEDBACK_H__
#define __MGS00_FRAME_FEEDBACK_H__

#include "mgs_type.h"
#include "overlay_collision.h"

struct _AN_MODEL ;
struct _MGS00_TEST_MODEL_LINK ;

u_long MGS00_NewFrameFeedback( void ) ;
u_long MGS00_FrameFeedbackTestModel( int type, u_int modelId,
	struct _AN_MODEL *sourceModel, FVECTOR const *velocity,
	FVECTOR const *angularVelocity, float radius ) ;
u_long MGS00_FrameFeedbackTestPair( int type,
	struct _AN_MODEL *sourceModel, u_int flags, FVECTOR const velocity[ 2 ],
	FVECTOR const angularVelocity[ 2 ] ) ;
void MGS00_FrameFeedbackSetTransition( FVECTOR const *subtract,
	FVECTOR const *add, int duration ) ;
u_long MGS00_FrameFeedbackTestAttach( int handle,
	struct _AN_MODEL *model, int flags, FVECTOR const *velocity,
	FVECTOR const *angularVelocity, u_int *status ) ;
void MGS00_QuatToAxisAngle( FVECTOR *out, FVECTOR const *quat ) ;
void MGS00_QuatInverse( FVECTOR *out, FVECTOR const *quat ) ;
void MGS00_QuatBetween( FVECTOR *out, FVECTOR const *from,
	FVECTOR const *to ) ;
struct _AN_MODEL *MGS00_FrameFeedbackTestPairGetModel( u_long handle,
	int side ) ;
void MGS00_QuatToEuler( FVECTOR *out, FVECTOR *quat ) ;
void MGS00_EulerToQuat( FVECTOR *out, FVECTOR const *euler ) ;
void MGS00_CollisionInitHitCache( MGS00_COLLISION_HIT **hits,
	MGS00_COLLISION_HIT *first, int reserved, int count ) ;
MGS00_COLLISION_HIT *MGS00_CollisionGetCachedHit( u_int index ) ;
int MGS00_TestModelCollision( float radius, FVECTOR const *position,
	u_int mask ) ;
void MGS00_TestModelBuildMatrices( FMATRIX *worldMats,
	struct _MGS00_TEST_MODEL_LINK *links, int selected, int count ) ;

int MGS00_TestModelMatrixToEuler( FVECTOR *out,
	FMATRIX const *matrix ) ;

#endif
