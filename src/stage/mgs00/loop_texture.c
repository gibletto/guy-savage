#include "loop_texture.h"
#include "menuprim.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libdg/libdg.h"
#include "../../game/game.h"

#define MGS00_LOOP_PRIM_FLAGS		0x23
#define MGS00_LOOP_PRIM_HIDDEN		0x10
#define MGS00_LOOP_ACTOR_KIND		7
#define MGS00_LOOP_ACTOR_PRIORITY	0x80
#define MGS00_LOOP_STEP			5

#define MGS00_LOOP_DEFAULT_PERIOD	600
#define MGS00_LOOP_DEFAULT_VISIBLE	300

#define MGS00_LOOP_ALPHA	0x0000008000000044ULL
#define MGS00_LOOP_COLOR	0x80c8c8c8U

typedef struct _MGS00_LOOP_TEXTURE_WORK {
	ACT_NODE actor ;
	MGS00_MENU_PRIM *primitive ;
	int counter ;
	int period ;
	int visibleTime ;
} MGS00_LOOP_TEXTURE_WORK ;

typedef char mgs00_loop_texture_work_size_check[
	sizeof( MGS00_LOOP_TEXTURE_WORK ) == 0x20 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_loop_texture_work_offset_check[
	offsetof( MGS00_LOOP_TEXTURE_WORK, primitive ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_LOOP_TEXTURE_WORK, counter ) == 0x18 + 11 * sizeof( void * ) &&
	offsetof( MGS00_LOOP_TEXTURE_WORK, period ) == 0x1c + 11 * sizeof( void * ) &&
	offsetof( MGS00_LOOP_TEXTURE_WORK, visibleTime ) == 0x20 + 11 * sizeof( void * ) ? 1 : -1 ] ;


static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;

static ACT_VTABLE const LoopTextureVtable = {
	.destroy = Die,
	.update = Act
} ;

static void LoopTextureConstruct(
	MGS00_LOOP_TEXTURE_WORK *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &LoopTextureVtable ;
	work->primitive = NULL ;
	work->counter = 0 ;
}

static int get_resources( MGS00_LOOP_TEXTURE_WORK *work,
	u_int textureId, int period, int visibleTime )
{
	MGS00_MENU_RECT_VERTEX *vertex ;
	MGS00_MENU_PRIM *primitive ;
	DG_TEX *texture ;

	texture = DG_GetTexture( textureId ) ;
	primitive = MGS00_MenuPrimCreate( MGS00_LOOP_PRIM_FLAGS, 1, 0 ) ;
	work->primitive = primitive ;
	MGS00_MenuPrimSetTexture( primitive, texture ) ;

	vertex = ( MGS00_MENU_RECT_VERTEX * )primitive->vertices ;
	MGS00_MenuPrimSetTexel( vertex, texture ) ;
	primitive->alpha = MGS00_LOOP_ALPHA ;
	vertex->x = 256 ;
	vertex->y = 224 ;
	vertex->rgba = MGS00_LOOP_COLOR ;
	vertex->anchor = 1 ;
	primitive->flags |= MGS00_LOOP_PRIM_HIDDEN ;

	work->visibleTime = visibleTime ;
	work->period = period ;
	return 1 ;
}

static void Act( void *actorContext )
{
	MGS00_LOOP_TEXTURE_WORK *work = actorContext ;

	if( ( ACT_PauseMask & ACT_PAUSE_GAME ) == 0 || STG_IsLoadBusy() != 0 ){
		if( work->counter > 0 ){
			work->primitive->flags |= MGS00_LOOP_PRIM_HIDDEN ;
			work->counter = 0 ;
		}
		return ;
	}

	if( work->counter < work->visibleTime ){
		work->primitive->flags &= ~MGS00_LOOP_PRIM_HIDDEN ;
	}else{
		work->primitive->flags |= MGS00_LOOP_PRIM_HIDDEN ;
	}

	work->counter += MGS00_LOOP_STEP ;
	if( work->counter >= work->period ) work->counter = 0 ;
}

u_long MGS00_NewLoopTexture( void )
{
	MGS00_LOOP_TEXTURE_WORK *work ;
	u_long handle ;
	u_int textureId ;
	int period ;
	int visibleTime ;

	textureId = ( u_int )GCL_GetOptionValue( 't', 0 ) ;
	period = GCL_GetOptionValue( 'l', MGS00_LOOP_DEFAULT_PERIOD ) ;
	visibleTime = GCL_GetOptionValue( 'd', MGS00_LOOP_DEFAULT_VISIBLE ) ;
	if( period < visibleTime ) period = visibleTime ;

	work = ( MGS00_LOOP_TEXTURE_WORK * )MEM_Alloc(
		sizeof( MGS00_LOOP_TEXTURE_WORK ), 2, 0x10 ) ;
	if( work != NULL ) LoopTextureConstruct( work ) ;
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, MGS00_LOOP_ACTOR_KIND,
		MGS00_LOOP_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}

	if( get_resources( work, textureId, period, visibleTime ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void Die( void *actorContext,
	u_long flags )
{
	MGS00_LOOP_TEXTURE_WORK *work = actorContext ;

	work->actor.vtable = &LoopTextureVtable ;
	if( work->primitive != NULL ){
		MGS00_MenuPrimDestroy( work->primitive ) ;
	}
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}
