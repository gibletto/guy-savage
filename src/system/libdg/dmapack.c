#include "mgs_type.h"
#include "libdg.h"
#include "../../game/camera.h"
#include "native_dma_bridge.h"
#include <string.h>

DG_DMAPACK *DG_MakeDmapack2( int flag, int phase, int priority )
{
	DG_DMAPACK	*dmapack ;

	flag |= DG_DMAPACK_BASEFLAGS ;
	dmapack = ( DG_DMAPACK * )MEM_Alloc( sizeof( DG_DMAPACK ), 2, 0x10 ) ;
	if( dmapack != NULL ){
		memset( dmapack, 0, sizeof( DG_DMAPACK ) ) ;
		dmapack->flag = flag ;
		dmapack->phase = phase ;
		dmapack->priority = ( u_short )priority ;
	}
	return dmapack ;
}

void DG_FreeDmapack( DG_DMAPACK *dmapack )
{
	GS_NativeRenderClearDmapackCallback( dmapack ) ;
	MEM_Free( dmapack ) ;
}

int DG_QueueDmapack( DG_DMAPACK *dmapack, int cameraId )
{
	CAM_SCENE	*camera ;
	CAM_LIST	*list ;

	if( dmapack == NULL ) return -1 ;
	if( dmapack->phase < 0 || dmapack->phase > 3 ) return -1 ;
	camera = CAM_FindById( cameraId ) ;
	if( camera == NULL ) return -1 ;

	dmapack->node.frame = ( short )cameraId ;
	dmapack->node.priority = ( short )dmapack->priority ;
	list = &camera->lists[ GS_SCENE_LIST_DMAPACK_FIRST + dmapack->phase ] ;
	CAM_ListInsertSorted( list, &dmapack->node ) ;

	return 0 ;
}

void DG_DequeueDmapack( DG_DMAPACK *dmapack )
{
	CAM_SCENE	*camera ;
	CAM_LIST	*list ;

	if( dmapack == NULL || dmapack->phase < 0 || dmapack->phase > 3 ) return ;
	camera = CAM_FindById( ( u_short )dmapack->node.frame ) ;
	if( camera == NULL ) return ;
	list = &camera->lists[ GS_SCENE_LIST_DMAPACK_FIRST + dmapack->phase ] ;
	CAM_ListRemove( list, &dmapack->node ) ;
}
