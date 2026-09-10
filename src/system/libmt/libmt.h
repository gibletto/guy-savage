#ifndef __LIBMT_H__
#define __LIBMT_H__

#include "../../include/mgs_type.h"
#include "../libhzx/libhzx.h"
#include "exchange_types.h"
#include "motion_types.h"

#define MT_BAM_HALF_TURN	32768

extern const float	MT_Atan2Coeffs[ 8 ] ;
extern const float	MT_Atan2Bias ;
extern const float	MT_Pi ;
extern const float	MT_HalfPi ;

#define MT_LENSQ_EPSILON		1e-12f
#define MT_COS_ANGLE_EPSILON	0x1.0624dep-10f

#define COL_SEG_INSIDE		0
#define COL_SEG_BEFORE_A	-1
#define COL_SEG_BEFORE_B	-2

#define MT_CLIP_OUTSIDE_MASK	0x3330

/* Matrix and vector primitives.  These carried PS2 SDK names (sceVu0MulMatrix
   and friends) but the implementation is the port's own, in port/src/pc_math.c;
   dst may alias any source. */
void	MT_MulMatrix( FMATRIX *dst, FMATRIX const *m1, FMATRIX const *m2 ) ;
void	MT_UnitMatrix( FMATRIX *dst ) ;
void	MT_TransposeMatrix( FMATRIX *dst, FMATRIX const *src ) ;
void	MT_InversMatrix( FMATRIX *dst, FMATRIX const *src ) ;
void	MT_TransMatrix( FMATRIX *dst, FMATRIX const *src, FVECTOR const *translation ) ;
void	MT_RotMatrixX( FMATRIX *dst, FMATRIX const *src, float angle ) ;
void	MT_RotMatrixY( FMATRIX *dst, FMATRIX const *src, float angle ) ;
void	MT_RotMatrixZ( FMATRIX *dst, FMATRIX const *src, float angle ) ;
void	MT_OuterProduct( FVECTOR *dst, FVECTOR const *a, FVECTOR const *b ) ;
void	MT_Normalize( FVECTOR *dst, FVECTOR const *src ) ;
void	MT_ScaleVector( FVECTOR *dst, float scale, FVECTOR const *src ) ;

void	MT_BamVecToRadianVec( FVECTOR *out, SVECTOR *packedAngles ) ;
void	MT_RadianVecToBamVec( SVECTOR *out, FVECTOR *radians ) ;
short	MT_Atan2BAM( FVECTOR *v ) ;
short	MT_VecToPitchBAM( FVECTOR *v ) ;
short	MT_VecSubToYawBAM( FVECTOR *a, FVECTOR *b ) ;
void	MT_VecToEulerBAM( FVECTOR *v, SVECTOR *outAngles3 ) ;
short	MT_Atan2BAM_Dup( FVECTOR *v ) ;
short	MT_VecToPitchBAM_Dup( FVECTOR *v ) ;
void	MT_AngleToDirScaled( FVECTOR *out, float scale, SVECTOR *angleSrc ) ;
void	MT_BamToXZDirScaled( FVECTOR *out, short angle, float scale ) ;
void	MT_BamToYZDirScaled( FVECTOR *out, short angle, float scale ) ;
void	MT_PointsToEulerBAM( SVECTOR *outAngles3, FVECTOR *a, FVECTOR *b ) ;
short	MT_VecSubToYawBAM_Dup( FVECTOR *a, FVECTOR *b ) ;
void	MT_AngleToDirScaledInt( SVECTOR *angleSrc, int scale, FVECTOR *out ) ;
void	MT_SetVec3( FVECTOR *out, float x, float y, float z ) ;
short	MT_ExtractYawBAM( FMATRIX *mat ) ;
short	MT_ExtractPitchBAM( FMATRIX *mat ) ;
void	MT_ToEulerBAM( SVECTOR *outAngles3, FMATRIX *mat ) ;

void	MT_GetMatrixTranslation( FVECTOR *out, FMATRIX *matrix ) ;
void	MT_SetMatrixTranslation( FMATRIX *matrix, FVECTOR *translation ) ;
int		MT_PackedVec3Length( SVECTOR *packedVec ) ;
float	MT_Vec3Length( FVECTOR *v ) ;
float	MT_VecSubToLength( FVECTOR *a, FVECTOR *b ) ;
void	MT_VecNormalizeScale( float scale, FVECTOR *in, FVECTOR *out ) ;
void	MT_PointsToDir( FVECTOR *a, FVECTOR *b, FVECTOR *out, float scale ) ;

void	MT_PointAlongLine( FVECTOR *a, FVECTOR *b, FVECTOR *out, float scale ) ;
float	MT_VecCosAngle( FVECTOR *a, FVECTOR *b ) ;
void	AN_VecLerp( float t, FVECTOR *out, FVECTOR *a, FVECTOR *b ) ;
void	MT_LoadHermiteCoefficients( void ) ;
void	MT_HermiteLerpVec( FVECTOR *res, FVECTOR *q0, FVECTOR *q1,
			FVECTOR *d0, FVECTOR *d1, float t ) ;

float	MT_PointLineDist( FVECTOR *pos, FVECTOR *lineA, FVECTOR *lineB ) ;
void	MT_BuildRotFromDir( FMATRIX *outMat, FVECTOR *dir ) ;
void	MT_BuildProjection( float x, float y, float z, float w, float unused,
			float zNear, float zFar, float param8, float param9,
			FMATRIX *outMatrix ) ;

void	GTE_MakeRotateAxis( FMATRIX *res, FVECTOR *axis, float angle ) ;
void	MT_BuildLookAtMatrix( FMATRIX *out, FVECTOR const *from,
			FVECTOR const *to, FVECTOR const *up ) ;
void	MT_BuildInverseBasis( FMATRIX *dst, FVECTOR *pos, FVECTOR *dirA, FVECTOR *dirB ) ;
void	MT_BuildBasis( FMATRIX *dst, FVECTOR *up, FVECTOR *dirA, FVECTOR *dirB ) ;

int		COL_SegmentProject( FVECTOR *out, FVECTOR *point, FVECTOR *segA, FVECTOR *segB ) ;
int		COL_PointInBounds( FVECTOR *point, FVECTOR *boundsA, FVECTOR *boundsB ) ;

void	MT_InitExchangeSeList( void ) ;
void	MT_GetExchangeSe( MT_EXCHANGE_SOUND *result, int se_code, int table_id,
			int hazard_type, int segment_type ) ;
void	MT_ResetExchangeSeWork( void ) ;

void	MT_QuatToMatrix( FMATRIX *outMatrix, FVECTOR *quat ) ;
void	MT_EulerToQuaternion( FVECTOR *quatOut, float eulerXYZ[ 3 ] ) ;
void	MT_MatrixToQuat( FVECTOR *quatOut, FMATRIX *mtx ) ;
void	MT_QuatSlerp( float t, FVECTOR *quatOut, FVECTOR *qa, FVECTOR *qb ) ;
void	MT_QuatNormalize( FVECTOR *out, FVECTOR *in ) ;
void	MT_QuatFromVectors( FVECTOR *quatOut, FVECTOR *va, FVECTOR *vb ) ;

void	MT_Sin4( FVECTOR *out, FVECTOR *angles ) ;
void	MT_Cos4( FVECTOR *out, FVECTOR *angles ) ;
void	MT_Atan2_4( FVECTOR *out, FVECTOR *y, FVECTOR *x ) ;

#endif
