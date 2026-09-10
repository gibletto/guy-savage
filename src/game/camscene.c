#include "mgs_type.h"
#include "camera.h"
#include <string.h>
#include "libgv.h"

CAM_LIST CAM_MasterList;
CAM_SCENE CAM_DefaultScenes[2];
CAM_CAMERA CAM_Cameras[CAM_NUM_CAMERAS];
CAM_CAMERA *CAM_DirtyListHead;
int CAM_NextId;

static FVECTOR const GS_ViewBasisPos = { 0.0f, 0.0f, 0.0f, 1.0f } ;
static FVECTOR const GS_ViewBasisDir = { 0.0f, 0.0f, 1.0f, 1.0f } ;

void CAM_InitScene( CAM_SCENE *scene )
{
	int	i ;

	memset( scene, 0, sizeof( CAM_SCENE ) ) ;
	for( i = 0 ; i < CAM_SCENE_NUM_LISTS ; i++ ){
		CAM_InitDrawList( &scene->lists[ i ] ) ;
	}
	DBG_Printf( "scene init!!!\n" ) ;
}

void CAM_ClearScene( CAM_SCENE *scene )
{
	int	i ;

	for( i = 0 ; i < CAM_SCENE_NUM_LISTS ; i++ ){
		CAM_ClearDrawList( &scene->lists[ i ] ) ;
	}
}

void CAM_InitDefaults( void )
{
	CAM_SCENE	*scene ;
	int			id ;

	CAM_InitDrawList( &CAM_MasterList ) ;

	scene = CAM_DefaultScenes ;
	for( id = 0 ; id < 2 ; id++ ){
		CAM_InitScene( scene ) ;
		scene->id = id ;
		scene->link.flags |= CAM_SCENE_F_STATIC ;
		CAM_ListInsert( &CAM_MasterList, &scene->link ) ;
		scene++ ;
	}
	CAM_NextId = 2 ;
	CAM_Renumber() ;
}

void CAM_Renumber( void )
{
	CAM_SCENE	*scene ;
	int			count ;
	int			nextId ;
	int			id ;

	CAM_ClearDrawList( &CAM_MasterList ) ;

	nextId = 0 ;
	count = CAM_MasterList.count ;
	scene = ( CAM_SCENE * )CAM_MasterList.head.next ;
	while( count > 0 ){
		count-- ;
		CAM_ClearScene( scene ) ;
		id = scene->id ;
		scene = ( CAM_SCENE * )scene->link.next ;
		if( nextId <= id ){
			nextId = id + 1 ;
		}
	}
	CAM_NextId = nextId ;
}

CAM_SCENE *CAM_FindById( int id )
{
	CAM_SCENE	*scene ;
	int			count ;

	scene = ( CAM_SCENE * )CAM_MasterList.head.next ;
	count = CAM_MasterList.count ;
	while( count > 0 ){
		if( scene->id == id ){
			return scene ;
		}
		count-- ;
		scene = ( CAM_SCENE * )scene->link.next ;
	}
	return 0 ;
}

CAM_SCENE *CAM_Create( void )
{
	CAM_SCENE	*scene ;

	scene = ( CAM_SCENE * )MEM_Alloc( sizeof( CAM_SCENE ), 2, 0x10 ) ;
	if( scene == NULL ) return NULL ;
	CAM_InitScene( scene ) ;
	scene->id = CAM_NextId ;
	CAM_NextId ++ ;
	CAM_ListInsert( &CAM_MasterList, &scene->link ) ;
	return scene ;
}

void CAM_Destroy( CAM_SCENE *scene )
{
	if( scene != 0 ){
		CAM_ListRemove( &CAM_MasterList, &scene->link ) ;
		MEM_Free( scene ) ;
	}
}

CAM_SCENE *CAM_Add( CAM_SCENE *scene )
{
	CAM_InitScene( scene ) ;
	scene->id = CAM_NextId ;
	CAM_NextId ++ ;
	CAM_ListInsert( &CAM_MasterList, &scene->link ) ;
	return scene ;
}

void CAM_Remove( CAM_SCENE *scene )
{
	if( scene != 0 ){
		CAM_ListRemove( &CAM_MasterList, &scene->link ) ;
	}
}

void CAM_NullHookD( void )
{
}

#define CAM_GS_XYZ_SCALE			1.0f
#define CAM_GS_SCREEN_OFFSET		2048.03125f
#define CAM_GS_ZCENTER_PLACEHOLDER	8388608.0f
#define CAM_GS_ZRANGE_PLACEHOLDER	8384512.0f

void CAM_SetViewport( CAM_CAMERA *camera, int x0, int y0, int x1, int y1 )
{
	camera->zHalfRange   = CAM_GS_ZRANGE_PLACEHOLDER ;
	camera->gsScaleConst = CAM_GS_XYZ_SCALE ;
	camera->gsOffsetY    = CAM_GS_SCREEN_OFFSET ;
	camera->halfWidth    = ( float )( x1 - x0 ) * 0.5f ;
	camera->halfHeight   = ( float )( y1 - y0 ) * 0.5f ;
	camera->zCenter      = CAM_GS_ZCENTER_PLACEHOLDER ;
	camera->gsOffsetZ    = 0.0f ;
	camera->rectX0 = x0 ;
	camera->rectY0 = y0 ;
	camera->rectX1 = x1 ;
	camera->rectY1 = y1 ;
	camera->width  = x1 - x0 ;
	camera->height = y1 - y0 ;
	camera->gsOffsetX = CAM_GS_SCREEN_OFFSET ;
}

void CAM_SetDepthRange( CAM_CAMERA *camera, int zMin, int zMax, int nearF, int farF )
{
	camera->zMin  = zMin ;
	camera->zMax  = zMax ;
	camera->nearF = ( float )nearF ;
	camera->farF  = ( float )farF ;
	camera->zHalfRange = ( float )( zMax - zMin ) * 0.5f ;
	camera->zCenter    = ( float )( zMin + zMax ) * 0.5f ;
}

#define CAM_RENDER_MASK_DEFAULT	0x1fffff
#define CAM_RENDER_MASK_SPECIAL	0x0f0000

void CAM_InitAll( void )
{
	CAM_CAMERA	*camera ;
	FMATRIX		viewBasis ;
	int			i ;

	CAM_DirtyListHead = 0 ;

	camera = CAM_Cameras ;
	for( i = 0 ; i < CAM_NUM_CAMERAS ; i++ ){
		CAM_InitProjection( camera ) ;
		camera->index = i ;
		camera->groupMask = 0x7fffffff ;

		DG_MakeCameraMatrix( &viewBasis, &GS_ViewBasisPos, &GS_ViewBasisDir ) ;
		CAM_BuildFrustum( camera->projectionScale, camera, &viewBasis ) ;
		GS_BuildDrawEnv( &camera->drawEnv, camera, 0 ) ;

		if( i == CAM_NUM_CAMERAS - 1 ){
			camera->layer = 0 ;
			camera->scene = &CAM_DefaultScenes[ 1 ] ;
			camera->renderMask = CAM_RENDER_MASK_SPECIAL ;
		}else{
			camera->layer = i ;
			camera->scene = &CAM_DefaultScenes[ 0 ] ;
			camera->renderMask = CAM_RENDER_MASK_DEFAULT ;
		}

		GS_InsertModelSorted( camera ) ;
		camera++ ;
	}

	CAM_Cameras[ 0 ].flags = 7 ;
	CAM_Cameras[ CAM_NUM_CAMERAS - 1 ].flags = CAM_CAMERA_F_DIRTY ;
}

void CAM_ClearDirtyFlags( void )
{
	CAM_CAMERA	*camera ;

	camera = CAM_DirtyListHead ;
	if( camera != 0 ){
		do {
			if( ( camera->flags & CAM_CAMERA_F_DIRTY ) != 0 ){
				camera->borderColor = 0 ;
			}
			camera = camera->next ;
		} while( camera != 0 ) ;
	}
}
