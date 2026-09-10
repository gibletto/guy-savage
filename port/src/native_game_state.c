#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>

#include "native_game_state.h"
#include "../../src/game/camera.h"
#include "../../src/stage/mgs00/player.h"
#include "../../src/system/libsnd/libsnd.h"

#include <stdio.h>

enum {
	REQUEST_CONTENT_MODE = 1,
	REQUEST_SCENE_TRACE = 2,
	REQUEST_OWNER_TRACE = 4,
	REQUEST_ACTOR_TRACE = 8
};

typedef struct GAME_REQUESTS {
	unsigned int flags;
	unsigned int content_mode;
	unsigned int host_vblank;
} GAME_REQUESTS;

static SRWLOCK RequestLock = SRWLOCK_INIT;
static GAME_REQUESTS PendingRequests;
static unsigned int LastSceneTraceFrame = ~0u;

void GS_NativeSetContentMode( unsigned int mode )
{
	AcquireSRWLockExclusive( &RequestLock );
	PendingRequests.content_mode = mode;
	PendingRequests.flags |= REQUEST_CONTENT_MODE;
	ReleaseSRWLockExclusive( &RequestLock );
}

void GS_NativeTraceSceneLists( int trace_owners )
{
	AcquireSRWLockExclusive( &RequestLock );
	PendingRequests.flags |= REQUEST_SCENE_TRACE;
	if( trace_owners ) PendingRequests.flags |= REQUEST_OWNER_TRACE;
	ReleaseSRWLockExclusive( &RequestLock );
}

void GS_NativeTraceActor( unsigned int host_vblank )
{
	AcquireSRWLockExclusive( &RequestLock );
	PendingRequests.host_vblank = host_vblank;
	PendingRequests.flags |= REQUEST_ACTOR_TRACE;
	ReleaseSRWLockExclusive( &RequestLock );
}

static void trace_scene_owners( void )
{
	static int const lists[] = {
		GS_SCENE_LIST_PRIM2_OPAQUE, GS_SCENE_LIST_BONE_CHAIN,
		GS_SCENE_LIST_SHARED_BONE, GS_SCENE_LIST_SKINNED_MODELS,
		GS_SCENE_LIST_TEXTURE_BOUND
	};
	MGS00_PLAYER_BLADE_EFFECT *blade[ 2 ] = { NULL, NULL };
	GS_MESH_PART *blade_part[ 2 ] = { NULL, NULL };
	unsigned int scene_index;
	unsigned int list_index;
	unsigned int side;

	if( MGS00_PlayerWork != NULL ){
		for( side = 0; side < NELEMS( blade ); side++ ){
			blade[ side ] = ( MGS00_PLAYER_BLADE_EFFECT * )ACT_ResolveHandle(
				MGS00_PlayerWork->bladeEffect[ side ] );
			if( blade[ side ] != NULL ) blade_part[ side ] = blade[ side ]->part;
		}
	}
	for( scene_index = 0; scene_index < NELEMS( CAM_DefaultScenes ); scene_index++ ){
		CAM_SCENE const *scene = &CAM_DefaultScenes[ scene_index ];
		for( list_index = 0; list_index < NELEMS( lists ); list_index++ ){
			int list = lists[ list_index ];
			CAM_LIST const *bucket = &scene->lists[ list ];
			CAM_NODE_LINK const *node = bucket->head.next;
			unsigned int type_count[ 6 ] = { 0 };
			int index;

			fprintf( stderr, "[scene-owner] frame=%u scene=%u list=%d count=%d",
				ACT_FrameCount, scene_index, list, bucket->count );
			for( index = 0; node != NULL && node != &bucket->tail && index < bucket->count;
				index++, node = node->next ){
				if( list == GS_SCENE_LIST_PRIM2_OPAQUE ){
					GS_MESH_PART const *prim = ( GS_MESH_PART const * )node;
					if( prim->format >= 0 && prim->format < NELEMS( type_count ) ){
						type_count[ prim->format ]++;
					}
					if( index < 8 ){
						fprintf( stderr, " prim2[%d]=%p flag=%08x tex=%08x type=%d packets=%d root=%p",
							index, ( void const * )prim, prim->flags, prim->textureId,
							prim->format, prim->rows, ( void const * )prim->root );
					}
				}else if( list == GS_SCENE_LIST_TEXTURE_BOUND ){
					GS_MESH_PART const *part = ( GS_MESH_PART const * )node;
					char const *owner = "unattributed";
					for( side = 0; side < NELEMS( blade_part ); side++ ){
						if( part == blade_part[ side ] ){
							owner = side == 0 ? "player-blade-effect-0" : "player-blade-effect-1";
						}
					}
					fprintf( stderr, " mesh[%d]=%p owner=%s flags=%08x tex=%08x format=%d rows=%d cols=%d root=%p",
						index, ( void const * )part, owner, part->flags, part->textureId,
						part->format, part->rows, part->cols, ( void const * )part->root );
				}
			}
			if( list == GS_SCENE_LIST_PRIM2_OPAQUE ){
				fprintf( stderr, " types=(line=%u poly=%u cull=%u sprite=%u rsprite=%u)",
					type_count[ 1 ], type_count[ 2 ], type_count[ 3 ], type_count[ 4 ], type_count[ 5 ] );
			}
			fputc( '\n', stderr );
		}
	}
	fprintf( stderr, "[scene-owner] frame=%u blade-actors=%p,%p blade-parts=%p,%p\n",
		ACT_FrameCount, ( void * )blade[ 0 ], ( void * )blade[ 1 ],
		( void * )blade_part[ 0 ], ( void * )blade_part[ 1 ] );
}

static void trace_scene_lists( int trace_owners )
{
	CAM_CAMERA const *camera = &CAM_Cameras[ 0 ];
	unsigned int scene_index;
	unsigned int list;
	unsigned int row;

	for( scene_index = 0; scene_index < NELEMS( CAM_DefaultScenes ); scene_index++ ){
		CAM_SCENE const *scene = &CAM_DefaultScenes[ scene_index ];
		fprintf( stderr, "[scene] frame=%u scene=%u id=%d counts=",
			ACT_FrameCount, scene_index, scene->id );
		for( list = 0; list < NELEMS( scene->lists ); list++ ){
			fprintf( stderr, "%s%d", list == 0 ? "" : ",", scene->lists[ list ].count );
		}
		fputc( '\n', stderr );
	}
	fprintf( stderr, "[scene] frame=%u master-count=%d next-id=%d\n",
		ACT_FrameCount, CAM_MasterList.count, CAM_NextId );
	fprintf( stderr, "[camera] frame=%u priority=%d", ACT_FrameCount, CAM_ActivePriority );
	for( row = 0; row < NELEMS( camera->viewMatrix.m ); row++ ){
		float const *values = camera->viewMatrix.m[ row ];
		fprintf( stderr, " r%u=(%.4g,%.4g,%.4g,%.4g)", row,
			values[ 0 ], values[ 1 ], values[ 2 ], values[ 3 ] );
	}
	fprintf( stderr, " projection=%.4g flags=%08x\n", camera->projectionScale, camera->flags );
	if( trace_owners ) trace_scene_owners();
}

static void trace_actor( unsigned int host_vblank )
{
	ACT_NODE const *node = ACT_UpdateCursor;

	fprintf( stderr, "[dx11] host-vblank=%u actor-frame=%u cursor=%p"
		" kind=%u priority=%u has-update=%u flags=%04x kill-mask=%08x bgm=%d\n",
		host_vblank, ACT_FrameCount, ( void const * )node,
		node != NULL ? node->kind : 0, node != NULL ? node->priority : 0,
		node != NULL && node->vtable != NULL && node->vtable->update != NULL,
		node != NULL ? node->flags : 0, node != NULL ? node->killMask : 0,
		SD_BgmPlayback );
}

void GS_NativeApplyGameRequests( void )
{
	GAME_REQUESTS requests;

	AcquireSRWLockExclusive( &RequestLock );
	requests = PendingRequests;
	PendingRequests.flags = 0;
	ReleaseSRWLockExclusive( &RequestLock );

	if( requests.flags & REQUEST_CONTENT_MODE ){
		CAM_ViewState.mode = requests.content_mode;
	}
	if( ( requests.flags & REQUEST_SCENE_TRACE ) &&
		ACT_FrameCount != LastSceneTraceFrame && ( ACT_FrameCount % 60u ) == 0 ){
		LastSceneTraceFrame = ACT_FrameCount;
		trace_scene_lists( ( requests.flags & REQUEST_OWNER_TRACE ) != 0 );
	}
	if( requests.flags & REQUEST_ACTOR_TRACE ) trace_actor( requests.host_vblank );
}
