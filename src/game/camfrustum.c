#include "mgs_type.h"
#include "camera.h"
#include "native_display.h"

#include <math.h>
#include "libmt.h"

int CAM_ActivePriority;

static void	cam_transform_point( FVECTOR *out, float point[ 3 ], float *clipMtx ) ;
static void	cam_mul_matrix( FMATRIX *dst, FMATRIX *basis, FMATRIX *src ) ;

static inline __attribute__(( always_inline )) float CAM_SafeDiv( float numerator, float denominator )
{
	return numerator / denominator ;
}

float	CAM_FogFarValue ;
float	CAM_FogNearValue = 255.0f ;

static void cam_transform_point( FVECTOR *out, float point[ 3 ], float *clipMtx )
{
	FVECTOR	in ;

	in.vx = point[ 0 ] ;
	in.vy = point[ 1 ] ;
	in.vz = point[ 2 ] ;
	in.vw = 1.0f ;

	FMATRIX *matrix ;

	matrix = (FMATRIX *)clipMtx ;
	out->vx = matrix->m[0][0] * in.vx + matrix->m[1][0] * in.vy +
		matrix->m[2][0] * in.vz + matrix->m[3][0] * in.vw ;
	out->vy = matrix->m[0][1] * in.vx + matrix->m[1][1] * in.vy +
		matrix->m[2][1] * in.vz + matrix->m[3][1] * in.vw ;
	out->vz = matrix->m[0][2] * in.vx + matrix->m[1][2] * in.vy +
		matrix->m[2][2] * in.vz + matrix->m[3][2] * in.vw ;
	out->vw = matrix->m[0][3] * in.vx + matrix->m[1][3] * in.vy +
		matrix->m[2][3] * in.vz + matrix->m[3][3] * in.vw ;
}

int CAM_ClipTestPoint( float point[ 3 ] )
{
	FVECTOR	clip ;
	float	w ;

	cam_transform_point( &clip, point, CAM_GetProjMatrixPtr() ) ;

	w = ( float )fabs( ( double )clip.vw ) ;

	if( clip.vz > w || clip.vz < -w ) return FALSE ;
	if( clip.vx > w || clip.vx < -w ) return FALSE ;
	if( clip.vy > w || clip.vy < -w ) return FALSE ;

	return TRUE ;
}

int CAM_ProjectPoint( float *outScreen, float *point )
{
	FVECTOR	clip ;
	float	w ;
	float	invW2 ;
	int		visible ;

	cam_transform_point( &clip, point, CAM_GetProjMatrixPtr() ) ;

	w = ( float )fabs( ( double )clip.vw ) ;

	visible = FALSE ;
	if( clip.vz <= w && clip.vz >= -w && clip.vx <= w && clip.vx >= -w && clip.vy <= w ){
		visible = ( clip.vy >= -w ) ;
	}

	outScreen[ 0 ] = clip.vx ;
	outScreen[ 1 ] = clip.vy ;
	outScreen[ 2 ] = clip.vz ;
	outScreen[ 3 ] = w ;

	invW2 = CAM_SafeDiv( 0.5f, outScreen[ 3 ] ) ;
	outScreen[ 0 ] = -( outScreen[ 0 ] * invW2 ) * ( float )CAM_Cameras[ 0 ].width ;
	outScreen[ 1 ] = -( outScreen[ 1 ] * invW2 ) * ( float )CAM_Cameras[ 0 ].height ;
	outScreen[ 3 ] = 1.0f ;

	return visible ;
}

void CAM_SetProjectionScale256( float projectionScale )
{
	CAM_BuildFrustum( projectionScale * ( 1.0f / 256.0f ),
		&CAM_Cameras[ 0 ], &CAM_Cameras[ 0 ].viewMatrix ) ;
}

float CAM_GetProjectionScale256( void )
{
	return CAM_Cameras[ 0 ].projectionScale * 256.0f ;
}

void CAM_UpdateFrustum( float projectionScale )
{
	CAM_BuildFrustum( projectionScale, &CAM_Cameras[ 0 ],
		&CAM_Cameras[ 0 ].viewMatrix ) ;
}

float CAM_GetProjectionScale( void )
{
	return CAM_Cameras[ 0 ].projectionScale ;
}

void CAM_SetFogRange( float near_z, float far_z, float near_value, float far_value )
{
	union {
		float	f ;
		u_int	u ;
	} value ;
	float	range ;
	float	intercept ;
	float	slope ;

	range = far_z - near_z ;
	slope = CAM_SafeDiv( far_value - near_value, range ) ;
	intercept = CAM_SafeDiv( near_value * far_z - far_value * near_z, range ) ;

	CAM_FogFarValue = far_value ;
	CAM_FogNearValue = near_value ;
	DG_FogNear = near_z ;
	DG_FogFar = far_z ;
	DG_FogSlope = slope ;
	value.f = slope ;
	CAM_Cameras[ 0 ].renderParam[ 0 ] = value.u ;
	value.f = intercept ;
	CAM_Cameras[ 0 ].renderParam[ 1 ] = value.u ;
	DG_FogIntercept = intercept ;
}

void CAM_ComputeFacingNormal( float scale, FVECTOR *outNormal, FVECTOR *pointA, FVECTOR *pointB )
{
	float	*viewMtx ;

	viewMtx = CAM_GetMatrixPtr() ;

	{
		FMATRIX *view ;
		float ax, ay, az, bx, by, bz, nx, ny, nz ;
		float lengthSquared, invLength ;

		view = (FMATRIX *)viewMtx ;
		ax = pointA->vx - view->m[3][0] ;
		ay = pointA->vy - view->m[3][1] ;
		az = pointA->vz - view->m[3][2] ;
		bx = pointA->vx - pointB->vx ;
		by = pointA->vy - pointB->vy ;
		bz = pointA->vz - pointB->vz ;
		nx = ay * bz - az * by ;
		ny = az * bx - ax * bz ;
		nz = ax * by - ay * bx ;
		lengthSquared = nx * nx + ny * ny + nz * nz ;
		if( lengthSquared == 0.0F ) invLength = 1.0e+4F ;
		else invLength = scale / sqrtf( lengthSquared ) ;
		outNormal->vx = nx * invLength ;
		outNormal->vy = ny * invLength ;
		outNormal->vz = nz * invLength ;
		outNormal->vw = 1.0f ;
	}
}

void CAM_NullHookC( void )
{
}

void CAM_SetActiveDefault( FMATRIX *matrix )
{
	CAM_SetActive( matrix, 0 ) ;
}

void CAM_ResetPriority( void )
{
	CAM_ActivePriority = 0 ;
}

void CAM_SetActive( FMATRIX *matrix, int priority )
{
	if( CAM_ActivePriority <= priority ){
		CAM_ActivePriority = priority ;
	CAM_BuildFrustum( CAM_Cameras[ 0 ].projectionScale,
		&CAM_Cameras[ 0 ], matrix ) ;
	}
}

float *CAM_GetMatrixPtr( void )
{
	return &CAM_Cameras[ 0 ].viewMatrix.m[ 0 ][ 0 ] ;
}

float *CAM_GetMatrix( float *dest )
{
	if( dest != 0 ){
		*( FMATRIX * )dest = CAM_Cameras[ 0 ].viewMatrix ;
	}
	return &CAM_Cameras[ 0 ].viewMatrix.m[ 0 ][ 0 ] ;
}

float *CAM_GetInvMatrixPtr( void )
{
	return &CAM_Cameras[ 0 ].invMatrix.m[ 0 ][ 0 ] ;
}

float *CAM_GetInvMatrix( float *dest )
{
	if( dest != 0 ){
		*( FMATRIX * )dest = CAM_Cameras[ 0 ].invMatrix ;
	}
	return &CAM_Cameras[ 0 ].invMatrix.m[ 0 ][ 0 ] ;
}

float *CAM_GetNearProjMatrixPtr( void )
{
	return &CAM_Cameras[ 0 ].nearProjMatrix.m[ 0 ][ 0 ] ;
}

float *CAM_GetNearProjMatrix( float *dest )
{
	if( dest != 0 ){
		*( FMATRIX * )dest = CAM_Cameras[ 0 ].nearProjMatrix ;
	}
	return &CAM_Cameras[ 0 ].nearProjMatrix.m[ 0 ][ 0 ] ;
}

float *CAM_GetProjMatrixPtr( void )
{
	return &CAM_Cameras[ 0 ].clipTestMatrix.m[ 0 ][ 0 ] ;
}

float *CAM_GetProjMatrix( float *dest )
{
	if( dest != 0 ){
		*( FMATRIX * )dest = CAM_Cameras[ 0 ].clipTestMatrix ;
	}
	return &CAM_Cameras[ 0 ].clipTestMatrix.m[ 0 ][ 0 ] ;
}

static void cam_mul_matrix( FMATRIX *dst, FMATRIX *basis, FMATRIX *src )
{
	FMATRIX basisCopy, srcCopy ;
	int row, column ;

	basisCopy = *basis ;
	srcCopy = *src ;
	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			dst->m[row][column] = basisCopy.m[0][column] * srcCopy.m[row][0] +
				basisCopy.m[1][column] * srcCopy.m[row][1] +
				basisCopy.m[2][column] * srcCopy.m[row][2] +
				basisCopy.m[3][column] * srcCopy.m[row][3] ;
		}
	}
}

#define CAM_FRUSTUM_ASPECT_FUDGE		(-0x1.1ef9dcp+0f)
#define CAM_FRUSTUM_FAR_EPSILON			0x1.99999ap-5f
#define CAM_FRUSTUM_NORMALIZE_EPSILON	1e-12f

void CAM_BuildFrustum( float projectionScale, CAM_CAMERA *camera, FMATRIX *viewProjMtx )
{
	float	aspectZ ;
	int		i ;

	camera->viewMatrix = *viewProjMtx ;
	camera->projectionScale = projectionScale ;

	aspectZ = CAM_SafeDiv( ( float )camera->width * CAM_FRUSTUM_ASPECT_FUDGE,
			( float )camera->height ) ;

	MT_BuildProjection( projectionScale, -1.0f, aspectZ, 0.0f, 0.0f, -1.0f, 1.0f,
		camera->nearF, camera->farF, &camera->nearProjMatrix ) ;

	MT_BuildProjection( projectionScale, -1.0f, aspectZ, 0.0f, 0.0f, -1.0f, 1.0f,
		camera->nearF + CAM_FRUSTUM_FAR_EPSILON, camera->farF, &camera->farProjMatrix ) ;
	GS_NativeDisplayScaleProjection( camera->nearProjMatrix.m,
		GS_NativeDisplayScaleX() ) ;
	GS_NativeDisplayScaleProjection( camera->farProjMatrix.m,
		GS_NativeDisplayScaleX() ) ;

	MT_InversMatrix( &camera->invMatrix, &camera->viewMatrix ) ;

	cam_mul_matrix( &camera->clipTestMatrix, &camera->nearProjMatrix, &camera->invMatrix ) ;
	cam_mul_matrix( &camera->farClipData, &camera->farProjMatrix, &camera->invMatrix ) ;

	camera->frustumPlanes[ 0 ].vx = camera->clipTestMatrix.m[ 0 ][ 3 ] - camera->clipTestMatrix.m[ 0 ][ 0 ] ;
	camera->frustumPlanes[ 0 ].vy = camera->clipTestMatrix.m[ 1 ][ 3 ] - camera->clipTestMatrix.m[ 1 ][ 0 ] ;
	camera->frustumPlanes[ 0 ].vz = camera->clipTestMatrix.m[ 2 ][ 3 ] - camera->clipTestMatrix.m[ 2 ][ 0 ] ;
	camera->frustumPlanes[ 0 ].vw = camera->clipTestMatrix.m[ 3 ][ 3 ] - camera->clipTestMatrix.m[ 3 ][ 0 ] ;

	camera->frustumPlanes[ 1 ].vx = camera->clipTestMatrix.m[ 0 ][ 3 ] + camera->clipTestMatrix.m[ 0 ][ 0 ] ;
	camera->frustumPlanes[ 1 ].vy = camera->clipTestMatrix.m[ 1 ][ 3 ] + camera->clipTestMatrix.m[ 1 ][ 0 ] ;
	camera->frustumPlanes[ 1 ].vz = camera->clipTestMatrix.m[ 2 ][ 3 ] + camera->clipTestMatrix.m[ 2 ][ 0 ] ;
	camera->frustumPlanes[ 1 ].vw = camera->clipTestMatrix.m[ 3 ][ 3 ] + camera->clipTestMatrix.m[ 3 ][ 0 ] ;

	camera->frustumPlanes[ 2 ].vx = camera->clipTestMatrix.m[ 0 ][ 3 ] + camera->clipTestMatrix.m[ 0 ][ 1 ] ;
	camera->frustumPlanes[ 2 ].vy = camera->clipTestMatrix.m[ 1 ][ 3 ] + camera->clipTestMatrix.m[ 1 ][ 1 ] ;
	camera->frustumPlanes[ 2 ].vz = camera->clipTestMatrix.m[ 2 ][ 3 ] + camera->clipTestMatrix.m[ 2 ][ 1 ] ;
	camera->frustumPlanes[ 2 ].vw = camera->clipTestMatrix.m[ 3 ][ 3 ] + camera->clipTestMatrix.m[ 3 ][ 1 ] ;

	camera->frustumPlanes[ 3 ].vx = camera->clipTestMatrix.m[ 0 ][ 3 ] - camera->clipTestMatrix.m[ 0 ][ 1 ] ;
	camera->frustumPlanes[ 3 ].vy = camera->clipTestMatrix.m[ 1 ][ 3 ] - camera->clipTestMatrix.m[ 1 ][ 1 ] ;
	camera->frustumPlanes[ 3 ].vz = camera->clipTestMatrix.m[ 2 ][ 3 ] - camera->clipTestMatrix.m[ 2 ][ 1 ] ;
	camera->frustumPlanes[ 3 ].vw = camera->clipTestMatrix.m[ 3 ][ 3 ] - camera->clipTestMatrix.m[ 3 ][ 1 ] ;

	camera->frustumPlanes[ 4 ].vx = camera->clipTestMatrix.m[ 0 ][ 3 ] - camera->clipTestMatrix.m[ 0 ][ 2 ] ;
	camera->frustumPlanes[ 4 ].vy = camera->clipTestMatrix.m[ 1 ][ 3 ] - camera->clipTestMatrix.m[ 1 ][ 2 ] ;
	camera->frustumPlanes[ 4 ].vz = camera->clipTestMatrix.m[ 2 ][ 3 ] - camera->clipTestMatrix.m[ 2 ][ 2 ] ;
	camera->frustumPlanes[ 4 ].vw = camera->clipTestMatrix.m[ 3 ][ 3 ] - camera->clipTestMatrix.m[ 3 ][ 2 ] ;

	camera->frustumPlanes[ 5 ].vx = camera->clipTestMatrix.m[ 0 ][ 3 ] + camera->clipTestMatrix.m[ 0 ][ 2 ] ;
	camera->frustumPlanes[ 5 ].vy = camera->clipTestMatrix.m[ 1 ][ 3 ] + camera->clipTestMatrix.m[ 1 ][ 2 ] ;
	camera->frustumPlanes[ 5 ].vz = camera->clipTestMatrix.m[ 2 ][ 3 ] + camera->clipTestMatrix.m[ 2 ][ 2 ] ;
	camera->frustumPlanes[ 5 ].vw = camera->clipTestMatrix.m[ 3 ][ 3 ] + camera->clipTestMatrix.m[ 3 ][ 2 ] ;

	for( i = 0 ; i < 6 ; i++ ){
		FVECTOR	*plane ;
		float	lenSq ;

		plane = &camera->frustumPlanes[ i ] ;
		lenSq = plane->vx * plane->vx + plane->vy * plane->vy + plane->vz * plane->vz ;
		if( lenSq > CAM_FRUSTUM_NORMALIZE_EPSILON ){
			float	invLen ;

			invLen = ( float )( 1.0 / sqrt( ( double )lenSq ) ) ;
			plane->vx *= invLen ;
			plane->vy *= invLen ;
			plane->vz *= invLen ;
			plane->vw *= invLen ;
		}
	}
}

#define CAM_INIT_VIEWPORT_W			0x200
#define CAM_INIT_VIEWPORT_H			0x1c0
#define CAM_INIT_ZMIN				0x1000
#define CAM_INIT_ZMAX				0xfff000
#define CAM_INIT_NEAR				0x32
#define CAM_INIT_FAR				0x140000
#define CAM_DEFAULT_FOV_SCALE		0x1.f4448cp+0f
#define CAM_INIT_MODEL_FIELD_A		50.0f
#define CAM_INIT_MODEL_FIELD_COLOR	1310720.0f

void CAM_InitProjection( CAM_CAMERA *camera )
{
	CAM_SetViewport( camera, 0, 0, CAM_INIT_VIEWPORT_W, CAM_INIT_VIEWPORT_H ) ;
	CAM_SetDepthRange( camera, CAM_INIT_ZMIN, CAM_INIT_ZMAX, CAM_INIT_NEAR, CAM_INIT_FAR ) ;

	camera->flags = 0 ;
	camera->projectionScale = CAM_DEFAULT_FOV_SCALE ;

	GS_SetModelFields( camera, 0, CAM_INIT_MODEL_FIELD_A, CAM_INIT_MODEL_FIELD_COLOR ) ;

	camera->farClipFlag     = 0 ;
	camera->farClipDistance = 255.0f ;
}

void CAM_BuildProjMatrix( float a, float b, float c, float d, float e,
			float near, float far, float fov, float param9, FMATRIX *dst )
{
	FMATRIX	basis ;
	float	zScale ;
	float	zOffset ;

	zScale  = CAM_SafeDiv( param9 * fov * ( far - near ), param9 - fov ) ;
	zOffset = CAM_SafeDiv( near * param9 - far * fov, param9 - fov ) ;

	MT_UnitMatrix( dst ) ;
	dst->m[ 0 ][ 0 ] = a ;
	dst->m[ 1 ][ 1 ] = a ;
	dst->m[ 2 ][ 2 ] = 0.0f ;
	dst->m[ 2 ][ 3 ] = 1.0f ;
	dst->m[ 3 ][ 3 ] = 0.0f ;
	dst->m[ 3 ][ 2 ] = 1.0f ;

	MT_UnitMatrix( &basis ) ;
	basis.m[ 0 ][ 0 ] = b ;
	basis.m[ 1 ][ 1 ] = c ;
	basis.m[ 2 ][ 2 ] = zScale ;
	basis.m[ 3 ][ 0 ] = d ;
	basis.m[ 3 ][ 1 ] = e ;
	basis.m[ 3 ][ 2 ] = zOffset ;

	MT_MulMatrix( dst, &basis, dst ) ;
}
