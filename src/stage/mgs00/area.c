#include <limits.h>
#include "area.h"
#include "player.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libfs/libfs.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libdg/model_loader.h"
#include "../../system/libhzx/libhzx.h"
#include "../../system/libsnd/libsnd.h"

#include <string.h>
#include <stdint.h>
#include "libgv.h"
#include "pc_memory.h"

#define MGS00_AREA_HZT_LINKED		0x00010000

#define MGS00_AREA_SECTOR_SIZE		0x800
#define MGS00_AREA_READ_CHUNK		0x8000
#define MGS00_AREA_READ_OWN_BUFFER	0x01
#define MGS00_AREA_READ_ERROR		0x00010000U
#define MGS00_AREA_TIMER_MAX		8

typedef struct _MGS00_AREA_STATE {
	u_long	handle ;
} MGS00_AREA_STATE ;

typedef struct _MGS00_AREA_LOAD_STATE {
	u_long	handle ;
	MGS00_AREA_READ_STATE	*currentRead ;
	u_int	timerFrame ;
} MGS00_AREA_LOAD_STATE ;

typedef struct _MGS00_AREA_TIMER {
	int	id ;
	int	group ;
	int	duration ;
	u_int	frame ;
	int	wait ;
} MGS00_AREA_TIMER ;

typedef struct _MGS00_AREA_TIMER_STATE {
	int	count ;
	int	nextId ;
	int	busy ;
	MGS00_AREA_TIMER timers[ MGS00_AREA_TIMER_MAX ] ;
} MGS00_AREA_TIMER_STATE ;

typedef struct _MGS00_AREA_BLOCK_ENTRY {
	u_int	key ;
	u_int	offset ;
} MGS00_AREA_BLOCK_ENTRY ;

typedef struct _MGS00_AREA_BLOCK {
	int	count ;
	MGS00_AREA_BLOCK_ENTRY entries[ 1 ] ;
} MGS00_AREA_BLOCK ;

static void Act( void *object ) ;
static void Die( void *object, u_long flags ) ;
static void load_act( void *object ) ;
static void load_die( void *object, u_long flags ) ;
static void read_act( void *object ) ;
static void read_die( void *object, u_long flags ) ;
static int first_area_number( u_long64 areas ) ;
static void remove_hz2_cache( HZD_HDR *header ) ;

static ACT_VTABLE const AreaVtable = {
	.destroy = Die,
	.update = Act
} ;

static ACT_VTABLE const AreaLoadVtable = {
	.destroy = load_die,
	.update = load_act
} ;

static ACT_VTABLE const AreaReadVtable = {
	.destroy = read_die,
	.update = read_act
} ;

static MGS00_AREA_STATE AreaState ;
static MGS00_AREA_LOAD_STATE AreaLoadState = { .timerFrame = UINT_MAX } ;
static MGS00_AREA_TIMER_STATE AreaTimerState ;

void MGS00_ResetAreaData( void )
{
	AreaState = ( MGS00_AREA_STATE ){ 0 } ;
	AreaLoadState = ( MGS00_AREA_LOAD_STATE ){ .timerFrame = UINT_MAX } ;
}

void MGS00_ResetAreaBss( void )
{
	memset( &AreaTimerState, 0, sizeof( AreaTimerState ) ) ;
}

static MGS00_AREA_STATE *area_state( void )
{
	return &AreaState ;
}

static MGS00_AREA_LOAD_STATE *area_load_state( void )
{
	return &AreaLoadState ;
}

static MGS00_AREA_TIMER_STATE *area_timer_state( void )
{
	return &AreaTimerState ;
}

static void init_list( MGS00_AREA_LIST *list )
{
	memset( &list->head, 0, sizeof( list->head ) ) ;
	memset( &list->tail, 0, sizeof( list->tail ) ) ;
	memset( list->entries, 0, sizeof( list->entries ) ) ;
	list->count = 0 ;
	list->head.next = &list->tail ;
	list->tail.prev = &list->head ;
}

static MGS00_AREA_ENTRY *alloc_entry( MGS00_AREA_LIST *list )
{
	MGS00_AREA_ENTRY *entry ;
	int i ;

	entry = list->entries ;
	for( i = 0 ; i < MGS00_AREA_RESOURCE_MAX ; i++, entry++ ){
		if( entry->key == 0 ) return entry ;
	}
	return NULL ;
}

static MGS00_AREA_ENTRY *find_entry( MGS00_AREA_LIST *list, u_int key )
{
	MGS00_AREA_ENTRY *entry ;

	entry = list->head.next ;
	while( entry != NULL && entry != &list->tail ){
		if( entry->key == key ) return entry ;
		entry = entry->next ;
	}
	return NULL ;
}

static MGS00_AREA_ENTRY *insert_entry( MGS00_AREA_LIST *list,
	u_int key, void *resource )
{
	MGS00_AREA_ENTRY *entry ;
	MGS00_AREA_ENTRY *first ;

	entry = alloc_entry( list ) ;
	if( entry == NULL ) return NULL ;

	entry->key = key ;
	entry->resource = resource ;
	entry->release = NULL ;
	first = list->head.next ;
	first->prev = entry ;
	entry->next = first ;
	list->head.next = entry ;
	entry->prev = &list->head ;
	list->count++ ;
	return entry ;
}

static void remove_entry( MGS00_AREA_LIST *list,
	MGS00_AREA_ENTRY *entry )
{
	entry->prev->next = entry->next ;
	entry->next->prev = entry->prev ;
	list->count-- ;
	if( entry->release != NULL ) entry->release( entry->resource ) ;
	entry->release = NULL ;
	entry->resource = NULL ;
	entry->key = 0 ;
}

static void release_hzt( void *resource )
{
	COL_HzdRemoveTrapInstance( resource );
}

static void unlink_area_model( MGS00_AREA_WORK *work, AN_MODEL *model )
{
	MGS00_AREA_ENTRY *entry;
	HZD_TRAP_INST *trap;

	for( entry = work->hzt.head.next; entry != &work->hzt.tail; entry = entry->next ){
		trap = entry->resource;
		if( trap != NULL && trap->model == model ) COL_UnlinkModel( trap );
	}
	for( entry = work->hz2.head.next; entry != &work->hz2.tail; entry = entry->next ){
		if( entry->resource != NULL ) HZD_UnlinkModelFromPlanes( entry->resource, model );
	}
}

void MGS00_AreaRemoveModel( MGS00_AREA_WORK *work, int key )
{
	MGS00_AREA_ENTRY *entry;
	AN_MODEL *model;

	if( work == NULL ) return;
	entry = find_entry( &work->models, (u_int)key );
	if( entry == NULL ) return;
	model = entry->resource;
	if( model != NULL ){
		unlink_area_model( work, model );
		AN_RefreshFrame( model );
		AN_DestroyModel( model );
	}
	remove_entry( &work->models, entry );
}

void MGS00_AreaRemoveHazard( MGS00_AREA_WORK *work, int key )
{
	MGS00_AREA_ENTRY *entry;

	if( work == NULL ) return;
	entry = find_entry( &work->hzt, (u_int)key );
	if( entry != NULL ) remove_entry( &work->hzt, entry );
}

static int insert_hzt( MGS00_AREA_WORK *work, u_int id, HZD_NODE_RESOURCE *resource )
{
	MGS00_AREA_ENTRY *entry, *modelEntry;
	HZD_TRAP_INST *trap;

	trap = COL_HzdRegisterNode( id, resource );
	if( trap == NULL ) return 0;
	entry = insert_entry( &work->hzt, id, trap );
	if( entry == NULL ){
		COL_HzdRemoveTrapInstance( trap );
		return 0;
	}
	entry->release = release_hzt;
	trap->transformFlags |= MGS00_AREA_HZT_LINKED;
	modelEntry = find_entry( &work->models, id );
	if( modelEntry != NULL && modelEntry->resource != NULL ){
		COL_LinkModel( trap, modelEntry->resource );
	}
	return 1;
}

static void area_set_all_model_visibility( MGS00_AREA_WORK *work,
	int hidden )
{
	MGS00_AREA_ENTRY *entry ;
	AN_MODEL *model ;

	entry = work->models.head.next ;
	while( entry != NULL ){
		model = ( AN_MODEL * )entry->resource ;
		if( model != NULL ){
			if( hidden != 0 ) model->createFlags |= DG_EVMOBJ_INVISIBLE0 ;
			else model->createFlags &= ~DG_EVMOBJ_INVISIBLE0 ;
		}
		entry = entry->next ;
	}
}

static void area_hide_all_models( MGS00_AREA_WORK *work )

{
	area_set_all_model_visibility( work, 1 ) ;
}

static void area_show_all_models( MGS00_AREA_WORK *work )

{
	area_set_all_model_visibility( work, 0 ) ;
}

static void area_set_model_visibility( MGS00_AREA_WORK *work,
	u_int key, int hidden )
{
	MGS00_AREA_ENTRY *entry ;
	AN_MODEL *model ;

	entry = find_entry( &work->models, key ) ;
	model = entry != NULL ? ( AN_MODEL * )entry->resource : NULL ;
	if( model != NULL ){
		if( hidden != 0 ) model->createFlags |= DG_EVMOBJ_INVISIBLE0 ;
		else model->createFlags &= ~DG_EVMOBJ_INVISIBLE0 ;
	}
}

static void area_hide_model( MGS00_AREA_WORK *work, u_int key )

{
	area_set_model_visibility( work, key, 1 ) ;
}

static void area_show_model( MGS00_AREA_WORK *work, u_int key )

{
	area_set_model_visibility( work, key, 0 ) ;
}

static MGS00_AREA_WORK *area_resolve_work( void )
{
	return ( MGS00_AREA_WORK * )ACT_ResolveHandle( area_state()->handle ) ;
}

static MGS00_AREA_LOAD_WORK *area_resolve_load_work( void )
{
	return ( MGS00_AREA_LOAD_WORK * )ACT_ResolveHandle(
		area_load_state()->handle ) ;
}

static void area_reset_selection( MGS00_AREA_LOAD_WORK *work )
{
	memset( work->selectionIds, 0, sizeof( work->selectionIds ) ) ;
	work->selectionCount = 0 ;
}

static void area_cancel_load( MGS00_AREA_LOAD_WORK *work )
{
	work->loadActive = 0 ;
	work->loadingArea = 0 ;
	ACT_SignalActor( work->loadActor, 1, ACT_SignalNumber( 0 ) ) ;
}

static void area_hide_all( void )
{
	MGS00_AREA_WORK *work ;

	work = area_resolve_work() ;
	if( work != NULL ) area_hide_all_models( work ) ;
}

static void area_show_all( void )
{
	MGS00_AREA_WORK *work ;

	work = area_resolve_work() ;
	if( work != NULL ) area_show_all_models( work ) ;
}

static void area_hide_one( u_int key )
{
	MGS00_AREA_WORK *work ;

	work = area_resolve_work() ;
	if( work != NULL ) area_hide_model( work, key ) ;
}

static void area_show_one( u_int key )
{
	MGS00_AREA_WORK *work ;

	work = area_resolve_work() ;
	if( work != NULL ) area_show_model( work, key ) ;
}

AN_MODEL *MGS00_AreaFindModel( u_int key )
{
	MGS00_AREA_WORK	*work ;
	MGS00_AREA_ENTRY	*entry ;

	work = area_resolve_work() ;
	if( work == NULL ) return NULL ;
	entry = find_entry( &work->models, key ) ;
	return entry != NULL ? ( AN_MODEL * )entry->resource : NULL ;
}

int MGS00_AreaShowModelsCommand( void )
{
	int option ;

	if( GCL_GetOption( 'i' ) == NULL ){
		area_show_all() ;
	}else{
		option = 'i' ;
		do {
			if( option == 'i' ) area_show_one( ( u_int )GCL_GetNextInt() ) ;
			option = GCL_GetNextOption() ;
		} while( option != 0 ) ;
	}
	return 0 ;
}

int MGS00_AreaHideModelsCommand( void )
{
	int option ;

	if( GCL_GetOption( 'i' ) == NULL ){
		area_hide_all() ;
	}else{
		option = 'i' ;
		do {
			if( option == 'i' ) area_hide_one( ( u_int )GCL_GetNextInt() ) ;
			option = GCL_GetNextOption() ;
		} while( option != 0 ) ;
	}
	return 0 ;
}

static void construct( MGS00_AREA_WORK *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &AreaVtable ;
	init_list( &work->models ) ;
	init_list( &work->hzt ) ;
	init_list( &work->hz2 ) ;
	init_list( &work->lights ) ;
}

static void destroy_models( MGS00_AREA_WORK *work )
{
	MGS00_AREA_ENTRY *entry ;
	AN_MODEL *model ;

	entry = work->models.head.next ;
	while( entry != NULL ){
		model = ( AN_MODEL * )entry->resource ;
		if( model != NULL ){
			unlink_area_model( work, model );
			AN_RefreshFrame( model ) ;
			AN_DestroyModel( model ) ;
		}
		entry = entry->next ;
	}
}

static void Die( void *object, u_long flags )
{
	MGS00_AREA_WORK *work = object ;
	MGS00_AREA_ENTRY *entry ;

	MGS00_AREA_STATE *state ;

	work->actor.vtable = &AreaVtable ;
	state = area_state() ;
	state->handle = 0 ;
	while( work->hzt.head.next != &work->hzt.tail ){
		remove_entry( &work->hzt, work->hzt.head.next );
	}
	destroy_models( work ) ;
	while( work->hz2.head.next != &work->hz2.tail ){
		entry = work->hz2.head.next ;
		remove_hz2_cache( entry->resource ) ;
		remove_entry( &work->hz2, entry ) ;
	}
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

static void load_lights( MGS00_AREA_WORK *work )
{
	LIT_DEF *light ;
	u_int id ;
	int option ;

	option = 'l' ;
	while( option != 0 ){
		if( option == 'l' ){
			id = ( u_int )GCL_GetNextInt() ;
			light = FS_GetResource(
				FS_RESID_KEY( FS_RESID_LIGHT, id ) ).data ;
			if( light != NULL ) insert_entry( &work->lights, id, light ) ;
		}
		option = GCL_GetNextOption() ;
	}

	DG_ResetFixedLight() ;
	light = ( LIT_DEF * )work->lights.head.next->resource ;
	if( light != NULL ) DG_SetFixedLightMap( light, 1 ) ;
}

static AN_MODEL *load_model( u_int id,
	AN_MODEL *previous )
{
	u_int key ;
	AN_MODEL_RESOURCE *resource ;
	AN_MODEL *model ;

	key = id & FS_RESID_MASK ;
	resource = AN_GetModelResource(
		FS_RESID_KEY( FS_RESID_MODEL_B, key ) ) ;
	if( resource == NULL ){
		resource = AN_GetModelResource(
			FS_RESID_KEY( FS_RESID_MODEL_A, key ) ) ;
	}
	if( resource == NULL ) return NULL ;
	model = AN_CreateModel( resource, 0 ) ;
	if( model == NULL ) return NULL ;

	if( previous == NULL ){
		AN_SetFrame( model, 0 ) ;
	}else{
		AN_QueueAttachBindingAfter( model,
			&previous->node, 0 ) ;
	}
	return model ;
}

static void load_models( MGS00_AREA_WORK *work )
{
	MGS00_AREA_ENTRY *entry ;
	AN_MODEL *model ;
	AN_MODEL *previous ;
	IVECTOR position ;
	u_int resourceId ;
	u_int nameId ;
	int hasPosition ;
	int option ;

	previous = NULL ;
	option = 'm' ;
	while( option != 0 ){
		if( option == 'm' ){
			resourceId = ( u_int )GCL_GetNextInt() ;
			nameId = resourceId ;
			hasPosition = 0 ;
			if( GCL_NextStr() != NULL ){
				GCL_GetNextIV( &position.vx ) ;
				hasPosition = 1 ;
			}
			if( GCL_NextStr() != NULL ){
				nameId = ( u_int )GCL_GetNextInt() ;
				DBG_Printf( "name_id = %08x\n", nameId ) ;
			}

			model = load_model( resourceId, previous ) ;
			if( model != NULL && insert_entry( &work->models, nameId, model ) == NULL ){
				AN_RefreshFrame( model ) ;
				AN_DestroyModel( model ) ;
				model = NULL ;
			}
			if( model != NULL ){
				entry = work->hz2.head.next ;
				while( entry != &work->hz2.tail ){
					if( entry->resource != NULL ){
						HZD_SetupBreakablePlanes(
							( HZD_HDR * )entry->resource, model ) ;
					}
					entry = entry->next ;
				}
				previous = model ;
				if( hasPosition ){
					model->local.m[ 3 ][ 0 ] = ( float )position.vx ;
					model->local.m[ 3 ][ 1 ] = ( float )position.vy ;
					model->local.m[ 3 ][ 2 ] = ( float )position.vz ;
				}
			}
		}
		option = GCL_GetNextOption() ;
	}
}

static void release_hz2( void *resource )
{
	HZD_FreeHz2( resource ) ;
}

static int insert_hz2( MGS00_AREA_WORK *work, u_int id,
	HZD_HDR *header, int owned )
{
	MGS00_AREA_ENTRY *entry ;
	HZD_HDR_CACHE *cache = HZD_CurrentHdrCache ;
	if( cache->count >= MGS00_AREA_LOAD_MAX ) return 0 ;
	entry = insert_entry( &work->hz2, id, header ) ;
	if( entry == NULL ) return 0 ;
	entry->release = owned ? release_hz2 : NULL ;
	HZD_LinkPlaneNodes( header ) ;
	cache->headers[ cache->count ] = header ;
	cache->resourceIds[ cache->count ] = ( int )id ;
	cache->count++ ;
	return 1 ;
}

static void load_hz2( MGS00_AREA_WORK *work )
{
	HZD_HDR *header ;
	u_int id ;
	int option ;

	option = 'h' ;
	while( option != 0 ){
		if( option == 'h' ){
			id = ( u_int )GCL_GetNextInt() ;
			header = HZD_GetHz2( id ) ;
			if( header != NULL ) insert_hz2( work, id, header, 0 ) ;
		}
		option = GCL_GetNextOption() ;
	}
}

static void load_hzt( MGS00_AREA_WORK *work )
{
	HZD_NODE_RESOURCE *resource ;
	u_int id ;
	int option ;

	option = 't' ;
	while( option != 0 ){
		if( option == 't' ){
			id = ( u_int )GCL_GetNextInt() ;
			resource = HZD_GetNodeResource(
				FS_RESID_KEY( FS_RESID_HZT, id ) );
			if( resource != NULL ) insert_hzt( work, id, resource );
		}
		option = GCL_GetNextOption() ;
	}
}

static void apply_fixed_light( MGS00_AREA_WORK *work )
{
	MGS00_AREA_ENTRY *entry ;
	LIT_DEF *light ;
	AN_MODEL *model ;

	light = ( LIT_DEF * )work->lights.head.next->resource ;
	if( light == NULL ) return ;

	entry = work->models.head.next ;
	while( entry != NULL ){
		model = ( AN_MODEL * )entry->resource ;
		if( model != NULL ){
			DG_MakePreshade( ( DG_OBJS * )model, light ) ;
		}
		entry = entry->next ;
	}
}

void MGS00_AreaFillDefaultPreshade( MGS00_AREA_WORK *work )
{
	MGS00_AREA_ENTRY *entry ;
	AN_MODEL *model ;

	entry = work->models.head.next ;
	while( entry != NULL ){
		model = ( AN_MODEL * )entry->resource ;
		if( model != NULL ) AN_FillDefaultPreshade( model ) ;
		entry = entry->next ;
	}
}

void MGS00_AreaFillPreshadeColor( MGS00_AREA_WORK *work,
	u_int color )
{
	MGS00_AREA_ENTRY *entry ;
	AN_MODEL *model ;

	entry = work->models.head.next ;
	while( entry != NULL ){
		model = ( AN_MODEL * )entry->resource ;
		if( model != NULL ) AN_FillPreshadeColor( model, color ) ;
		entry = entry->next ;
	}
}

static MGS00_AREA_DESCRIPTOR *find_area( MGS00_AREA_LOAD_WORK *work,
	u_long64 id )
{
	MGS00_AREA_DESCRIPTOR *area ;
	int i ;

	area = work->layout->areas ;
	for( i = 0 ; i < work->layout->areaCount ; i++, area++ ){
		if( area->id == id ) return area ;
	}
	return NULL ;
}

static int find_free_buffer( MGS00_AREA_LOAD_WORK *work )
{
	int i ;

	for( i = 0 ; i < work->bufferCount ; i++ ){
		if( work->bufferArea[ i ] == 0 ) return i ;
	}
	return -1 ;
}

static FS_RESOURCE find_block_resource( u_int key, void *buffer, u_int size )
{
	FS_RESOURCE result = { NULL, 0 } ;
	MGS00_AREA_BLOCK_ENTRY entry ;
	u_char *bytes = buffer ;
	u_int offset, next, payloadSize ;
	int count, i, found ;

	if( buffer == NULL || size < MGS00_AREA_SECTOR_SIZE ||
		( uintptr_t )buffer > UINTPTR_MAX - size ) return result ;
	memcpy( &count, buffer, sizeof( count ) ) ;
	if( count < 0 || ( u_int )count > ( MGS00_AREA_SECTOR_SIZE - sizeof( count ) ) / sizeof( entry ) ) return result ;
	payloadSize = size - MGS00_AREA_SECTOR_SIZE ;
	found = 0 ;
	offset = 0 ;
	for( i = 0 ; i < count ; i++ ){
		memcpy( &entry, bytes + sizeof( count ) + ( u_int )i * sizeof( entry ), sizeof( entry ) ) ;
		if( entry.offset > payloadSize ) return result ;
		if( !found && entry.key == key ){
			offset = entry.offset ;
			found = 1 ;
		}
	}
	if( !found ) return result ;
	next = payloadSize ;
	for( i = 0 ; i < count ; i++ ){
		memcpy( &entry, bytes + sizeof( count ) + ( u_int )i * sizeof( entry ), sizeof( entry ) ) ;
		if( entry.offset > offset && entry.offset < next ) next = entry.offset ;
	}
	result.data = bytes + MGS00_AREA_SECTOR_SIZE + offset ;
	result.size = next - offset ;
	return result ;
}

static u_int area_block_size( u_int request, int capacity )
{
	u_int size ;
	if( request & 0x80000000U || capacity <= 0 ) return 0 ;
	size = ( request >> 20 ) * MGS00_AREA_SECTOR_SIZE ;
	return size <= ( u_int )capacity ? size : 0 ;
}

static int collect_area_resources( MGS00_AREA_DESCRIPTOR *area,
	void *buffer, u_int size, MGS00_AREA_RESOURCE_SET *set )
{
	int i ;
	if( area == NULL || area->resourceCount < 0 || area->resourceCount > MGS00_AREA_LOAD_MAX ) return 0 ;
	set->count = area->resourceCount ;
	for( i = 0 ; i < set->count ; i++ ){
		set->keys[ i ] = area->resourceIds[ i ] ;
		set->resources[ i ] = find_block_resource( set->keys[ i ], buffer, size ) ;
		if( set->resources[ i ].data == NULL ) return 0 ;
	}
	for( i = 0 ; i < set->count ; i++ ) area->resources[ i ] = set->resources[ i ].data ;
	return 1 ;
}

static void collect_cancel_resources( MGS00_AREA_DESCRIPTOR const *area,
	MGS00_AREA_RESOURCE_SET *set )
{
	int i ;
	set->count = area == NULL || area->resourceCount < 0 ||
		area->resourceCount > MGS00_AREA_LOAD_MAX ? 0 : area->resourceCount ;
	for( i = 0 ; i < set->count ; i++ ){
		set->keys[ i ] = area->resourceIds[ i ] ;
		set->resources[ i ].data = area->resources[ i ] ;
		set->resources[ i ].size = 0 ;
	}
}

static int load_block_sync( u_int request, void *buffer )

{
	u_int status ;
	int size ;
	int sector ;

	while( ( status = GMD_GetStat() ) != 0 ){
		if( status & MGS00_AREA_READ_ERROR ) return -1 ;
	}
	size = ( ( int )request >> 20 ) * MGS00_AREA_SECTOR_SIZE ;
	sector = FS_GET_FILE_POS( FS_FILE_SLOT ) + ( request & 0x000fffffU ) ;
	InvalidDCache( buffer, ( u_char * )buffer + size ) ;
	GMD_SendCmd1Default( buffer, sector, size ) ;
	while( ( status = GMD_GetStat() ) != 0 ){
		if( status & MGS00_AREA_READ_ERROR ) return -1 ;
	}
	if( GMD_GetReqState() != ( u_int )size ) return -1 ;
	return size ;
}

static void clear_area_load( MGS00_AREA_LOAD_WORK *work )
{
	work->loadingArea = 0 ;
	work->loadingSize = 0 ;
	work->loadingBuffer = NULL ;
	work->loadingData = NULL ;
	work->loadingSlot = -1 ;
	work->loadActor = 0 ;
	work->loadActive = 0 ;
	work->needAreas = 0 ;
}

static void load_area_blocks( MGS00_AREA_LOAD_WORK *work,
	u_long64 areas )
{
	MGS00_AREA_DESCRIPTOR *area ;
	MGS00_AREA_RESOURCE_SET resources ;
	u_long64 loaded ;
	void *buffer ;
	int areaNumber ;
	int slot ;

	work->needAreas = areas & ~work->onMemoryAreas ;
	while( work->needAreas != 0 ){
		areaNumber = first_area_number( work->needAreas ) ;
		loaded = 1ULL << areaNumber ;
		work->loadingArea = loaded ;
		area = find_area( work, loaded ) ;
		if( area != NULL ){
			if( areaNumber >= MGS00_AREA_SELECTION_MAX ){
				clear_area_load( work ) ;
				return ;
			}
			work->loadingSize = area_block_size( work->selectionIds[ areaNumber ], work->bufferSize ) ;
			if( work->loadingSize == 0 ){
				clear_area_load( work ) ;
				return ;
			}
			slot = find_free_buffer( work ) ;
			if( slot < 0 ){
				clear_area_load( work ) ;
				return ;
			}
			buffer = work->buffers[ slot ] ;
			if( buffer == NULL ){
				clear_area_load( work ) ;
				return ;
			}
			work->loadingSlot = slot ;
			work->loadingData = area ;
			if( load_block_sync( work->selectionIds[ areaNumber ], buffer ) != ( int )work->loadingSize ||
				!collect_area_resources( area, buffer, work->loadingSize, &resources ) ){
				clear_area_load( work ) ;
				return ;
			}
			work->bufferArea[ slot ] = loaded ;
			MGS00_AreaReceiveLoadComplete( work, &resources ) ;
		}else{
			clear_area_load( work ) ;
			return ;
		}
		work->loadingArea = 0 ;
		work->onMemoryAreas |= loaded ;
		work->needAreas &= ~work->onMemoryAreas ;
	}
}

int MGS00_AreaSetInitialCommand( void )
{
	MGS00_AREA_LOAD_WORK *work ;
	MGS00_AREA_DESCRIPTOR *area ;
	u_long64 id ;
	u_long64 need ;
	int areaNumber ;

	work = area_resolve_load_work() ;
	if( work != NULL ){
		areaNumber = GCL_GetNextInt() ;
		if( (u_int)areaNumber >= 64 ) return -1 ;
		id = 1ULL << areaNumber ;
		area = find_area( work, id ) ;
		need = area != NULL ? area->need & ~work->onMemoryAreas : 0 ;
		load_area_blocks( work, need ) ;
		work->currentArea = find_area( work, id ) ;
	}
	return 0 ;
}

int MGS00_AreaIsLoaded( int area )
{
	MGS00_AREA_LOAD_WORK *work ;

	work = area_resolve_load_work() ;
	if( work == NULL || (u_int)area >= 64 ) return 0 ;
	return ( work->onMemoryAreas & ( 1ULL << area ) ) != 0 ;
}

void MGS00_AreaLoadCurrentBlocks( MGS00_AREA_LOAD_WORK *work )

{
	if( work != NULL && work->currentArea != NULL )
		load_area_blocks( work, work->currentArea->need ) ;
}

static long load_signal( void *object,
	int signal, ACT_SIGNAL_VALUE value )
{
	MGS00_AREA_LOAD_WORK *work = object ;

	if( work == NULL ) return 0 ;

	if( signal == 0 ){
		DBG_Printf( "    #### receive load end signal %d, %d\n", signal, value.number ) ;
	}else if( signal == 1 ){
		DBG_Printf( "    #### receive load cancel signal %d, %d\n", signal, value.number ) ;
	}else{
		return 0 ;
	}
	if( signal == 1 || value.number < 0 || ( u_int )value.number != work->loadingSize ){
		clear_area_load( work ) ;
		return 0 ;
	}
	work->loadActive = 0 ;
	return 0 ;
}

static int allocate_area_buffers( MGS00_AREA_LOAD_WORK *work,
	int count, int size )
{
	void **buffer ;
	int i ;

	buffer = work->buffers ;
	for( i = 0 ; i < count ; i++, buffer++ ){
		*buffer = MEM_Alloc( size, 2, 0x40 ) ;
		if( *buffer == NULL ) return -1 ;
		work->bufferCount = i + 1 ;
	}
	work->bufferSize = size ;
	work->bufferCount = count ;
	return 0 ;
}

static void cleanup_area_load( MGS00_AREA_LOAD_WORK *work )
{
	MGS00_AREA_DESCRIPTOR *area ;
	void *allocation ;
	u_int key ;
	int i, j ;

	for( i = 0 ; i < work->bufferCount ; i++ ){
		if( work->bufferArea[ i ] == 0 ) continue ;
		area = find_area( work, work->bufferArea[ i ] ) ;
		if( area != NULL ){
			for( j = 0 ; j < area->resourceCount ; j++ ){
				key = area->resourceIds[ j ] ;
				DBG_Printf( " %d : %08x, %08x\n", j,
					area->resources[ j ],
					key & FS_RESID_MASK ) ;
				if( STR_GetExtType( key ) == FS_RESID_TRI ){
					allocation = DG_FreeTextureCache(
						area->resources[ j ] ) ;
					if( allocation != NULL ) MEM_Free( allocation ) ;
				}
			}
		}
		work->bufferArea[ i ] = 0 ;
	}

	for( i = 0 ; i < work->bufferCount ; i++ ){
		if( work->buffers[ i ] != NULL ) MEM_Free( work->buffers[ i ] ) ;
		work->buffers[ i ] = NULL ;
	}
	work->bufferCount = 0 ;
}

static void construct_area_load( MGS00_AREA_LOAD_WORK *work )
{
	memset( work, 0, sizeof( *work ) ) ;
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &AreaLoadVtable ;
	work->loadActor = 0 ;
	work->loadingSize = 0 ;
}

static void load_die( void *object,
	u_long flags )
{
	MGS00_AREA_LOAD_WORK *work = object ;

	MGS00_AREA_LOAD_STATE *state ;

	work->actor.vtable = &AreaLoadVtable ;
	DBG_Printf( "---- area manager destructor\n" ) ;
	cleanup_area_load( work ) ;
	MGS00_DestroyAreaLayout( work->layout ) ;
	work->layout = NULL ;
	work->currentArea = NULL ;
	state = area_load_state() ;
	state->handle = 0 ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

static MGS00_AREA_TIMER *find_timer( int id )
{
	MGS00_AREA_TIMER_STATE *state ;
	MGS00_AREA_TIMER *timer ;
	int i ;

	state = area_timer_state() ;
	timer = state->timers ;
	for( i = 0 ; i < MGS00_AREA_TIMER_MAX ; i++, timer++ ){
		if( timer->id == id ) return timer ;
	}
	return NULL ;
}

static MGS00_AREA_TIMER *find_free_timer( void )
{
	return find_timer( 0 ) ;
}

static int next_timer_id( void )
{
	MGS00_AREA_TIMER_STATE *state ;
	int id ;

	state = area_timer_state() ;
	id = state->nextId ;
	if( id == 0 ){
		id = 1 ;
		state->nextId = 1 ;
	}
	state->nextId = id + 1 ;
	return id ;
}

static int alloc_timer( int group, int duration )
{
	MGS00_AREA_TIMER_STATE *state ;
	MGS00_AREA_TIMER *timer ;

	state = area_timer_state() ;
	if( state->count >= 9 ) return 0 ;
	timer = find_free_timer() ;
	if( timer == NULL ) return 0 ;

	timer->id = next_timer_id() ;
	timer->group = group ;
	timer->duration = duration ;
	timer->frame = ACT_TimerFrameCount ;
	state->count++ ;
	return timer->id ;
}

static void free_timer( int id )
{
	MGS00_AREA_TIMER_STATE *state ;
	MGS00_AREA_TIMER *timer ;

	state = area_timer_state() ;
	timer = find_timer( id ) ;
	if( timer != NULL ){
		memset( timer, 0, sizeof( *timer ) ) ;
		state->count-- ;
	}
}

static int poll_timer( int id )
{
	MGS00_AREA_LOAD_STATE *loadState ;
	MGS00_AREA_TIMER_STATE *state ;
	MGS00_AREA_TIMER *timer ;
	MGS00_AREA_TIMER *scan ;
	int freeIndex, groupIndex, selected ;
	int freeTime, groupTime, remaining ;
	int i ;

	state = area_timer_state() ;
	if( state->count < 2 ) return ( int )GMD_GetStat() ;

	loadState = area_load_state() ;
	if( loadState->timerFrame != ACT_TimerFrameCount ){
		loadState->timerFrame = ACT_TimerFrameCount ;
		state->busy = ( int )GMD_GetStat() ;
		if( state->busy == 0 ){
			scan = state->timers ;
			for( i = 0 ; i < MGS00_AREA_TIMER_MAX ; i++, scan++ ){
				scan->wait = 1 ;
			}

			freeTime = 0x7fffffff ;
			groupTime = 0x7fffffff ;
			freeIndex = -1 ;
			groupIndex = -1 ;
			scan = state->timers ;
			for( i = 0 ; i < MGS00_AREA_TIMER_MAX ; i++, scan++ ){
				if( scan->id == 0 ) continue ;
				remaining = scan->duration + scan->frame -
					ACT_TimerFrameCount ;
				if( scan->group != 0 ){
					if( remaining < groupTime ){
						groupTime = remaining ;
						groupIndex = i ;
					}
				}else if( remaining < freeTime ){
					freeTime = remaining ;
					freeIndex = i ;
				}
			}

			if( freeIndex < 0 ){
				selected = groupIndex ;
			}else if( freeTime < 30 ){
				selected = freeIndex ;
			}else if( groupTime < freeTime ){
				selected = groupIndex ;
			}else{
				selected = freeIndex ;
			}
			state->timers[ selected ].wait = 0 ;
			state->timers[ selected ].frame = ACT_TimerFrameCount ;
		}
	}

	if( state->busy != 0 ) return state->busy ;
	timer = find_timer( id ) ;
	return timer->wait ;
}

static void area_read_callback( GMD_READ_STATUS *callback )
{
	MGS00_AREA_LOAD_STATE *loadState ;
	MGS00_AREA_READ_STATE *read ;
	int sectors ;

	loadState = area_load_state() ;
	read = loadState->currentRead ;
	callback->intr_size = read->chunkSize ;
	read->state = 6 ;
	sectors = read->chunkSize / MGS00_AREA_SECTOR_SIZE ;
	read->sector += sectors ;
	read->write = ( u_char * )read->write + read->chunkSize ;
	read->callbackSize = 0 ;
	read->readSize += callback->read_size ;
	if( read->readSize >= read->totalSize ){
		DBG_Printf( "    cdread_callback : read end (%d/%d)\n",
			read->readSize, read->totalSize ) ;
		read->state = 7 ;
	}else{
		iInvalidDCache( callback->buffer,
			( u_char * )callback->buffer + callback->intr_size ) ;
	}
}

static long read_signal( void *object,
	int signal, ACT_SIGNAL_VALUE value )
{
	MGS00_AREA_READ_WORK *work = object ;

	( void )value ;
	if( work == NULL || signal != 1 ) return 0 ;

	DBG_Printf( "    cdread cancel request\n" ) ;
	work->cancel = 1 ;
	if( work->read->state == 1 ) GMD_SendCmd4() ;
	return 0 ;
}

static int init_area_read( MGS00_AREA_READ_WORK *work,
	u_int request, void *buffer )
{
	MGS00_AREA_READ_STATE *read ;
	int size ;

	read = work->read ;
	size = ( ( int )request >> 20 ) << 11 ;
	read->request = request ;
	read->startSector = FS_GET_FILE_POS( FS_FILE_SLOT ) +
		( request & 0x000fffff ) ;
	DBG_Printf( "size = %d, offset = %d\n", size, read->startSector ) ;
	read->totalSize = ( size + MGS00_AREA_SECTOR_SIZE - 1 ) &
		~( MGS00_AREA_SECTOR_SIZE - 1 ) ;
	DBG_Printf( "sector_size = %d\n", read->totalSize ) ;

	read->buffer = buffer ;
	if( buffer == NULL ){
		read->buffer = MEM_Alloc( read->totalSize, 2, 0x40 ) ;
		read->flags |= MGS00_AREA_READ_OWN_BUFFER ;
	}
	if( read->buffer == NULL ){
		DBG_Printf( "read test : malloc failed\n" ) ;
		read->state = 0 ;
		return -1 ;
	}

	read->state = 0 ;
	GV_SetActorSignalFunc( &work->actor,
		read_signal ) ;
	return 0 ;
}

static void read_act( void *object )
{
	MGS00_AREA_READ_WORK *work = object ;

	MGS00_AREA_LOAD_STATE *loadState ;
	MGS00_AREA_READ_STATE *read ;
	int remaining ;

	read = work->read ;
	if( work->cancel != 0 ){
		switch( read->state ){
		case 0:
		case 1:
		case 4:
		case 6:
			read->state = 9 ;
			break ;
		case 3:
			DBG_Printf( "   ######## cdread canceled\n" ) ;
			read->state = 9 ;
			ACT_DestroyNode( &work->actor ) ;
			return ;
		}
	}

	switch( read->state ){
	case 0:
		read->sector = read->startSector ;
		read->state = 2 ;
		read->chunkSize = MGS00_AREA_READ_CHUNK ;
		if( read->totalSize < read->chunkSize ){
			read->chunkSize = read->totalSize ;
		}
		read->write = read->buffer ;
		read->timer = 0 ;
		break ;
	case 1:
		if( poll_timer( work->timer ) != 0 ) return ;
		loadState = area_load_state() ;
		loadState->currentRead = read ;
		read->sector = read->startSector +
			( ( read->readSize + MGS00_AREA_SECTOR_SIZE - 1 ) /
			MGS00_AREA_SECTOR_SIZE ) ;
		remaining = read->totalSize - read->readSize ;
		if( remaining < read->chunkSize ){
			read->chunkSize = ( remaining + MGS00_AREA_SECTOR_SIZE - 1 ) &
				~( MGS00_AREA_SECTOR_SIZE - 1 ) ;
		}
		InvalidDCache( read->write,
			( u_char * )read->write + read->chunkSize ) ;
		GMD_SendCmd1Deferred( read->write, read->sector,
			read->chunkSize, area_read_callback,
			read->chunkSize ) ;
		read->state = 3 ;
		read->timer = 0 ;
		break ;
	case 2:
		if( poll_timer( work->timer ) != 0 ) return ;
		read->timer += 5 ;
		if( read->timer >= 31 ){
			read->state = 1 ;
			read->timer = 0 ;
		}
		break ;
	case 4:
		read->timer += 5 ;
		if( read->timer >= 101 ){
			read->timer = 0 ;
			read->state = 6 ;
		}
		break ;
	case 6:
		if( poll_timer( work->timer ) == 0 ) read->state = 1 ;
		break ;
	case 7:
		ACT_SignalParent( work->actor.handle, 0, ACT_SignalNumber( read->totalSize ) ) ;
		ACT_DestroyNode( &work->actor ) ;
		break ;
	case 9:
		ACT_DestroyNode( &work->actor ) ;
		break ;
	}
}

static void read_die( void *object,
	u_long flags )
{
	MGS00_AREA_READ_WORK *work = object ;

	MGS00_AREA_READ_STATE *read ;

	work->actor.vtable = &AreaReadVtable ;
	free_timer( work->timer ) ;
	read = work->read ;
	if( read->buffer != NULL &&
		( read->flags & MGS00_AREA_READ_OWN_BUFFER ) != 0 ){
		MEM_Free( read->buffer ) ;
	}
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}

static void construct_area_read( MGS00_AREA_READ_WORK *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &AreaReadVtable ;
	work->timer = alloc_timer( 1, 60 ) ;
	work->cancel = 0 ;
	work->read = &work->state ;
	memset( &work->state, 0, sizeof( work->state ) ) ;
}

static u_long new_area_read( u_int request, void *buffer )
{
	MGS00_AREA_READ_WORK *work ;
	u_long handle ;

	work = ( MGS00_AREA_READ_WORK * )MEM_Alloc(
		sizeof( MGS00_AREA_READ_WORK ), 2, 0x10 ) ;
	if( work == NULL ) return 0 ;

	construct_area_read( work ) ;

	handle = ACT_CreateNode( &work->actor, 2, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( init_area_read( work, request, buffer ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void cancel_unused_areas( MGS00_AREA_LOAD_WORK *work )
{
	MGS00_AREA_DESCRIPTOR *area ;
	MGS00_AREA_RESOURCE_SET resources ;
	u_long64 currentNeed ;
	u_long64 id ;
	int i ;

	if( work->currentArea == NULL ) return ;
	currentNeed = work->currentArea->need ;
	for( i = 0 ; i < work->bufferCount ; i++ ){
		id = work->bufferArea[ i ] ;
		if( id != 0 && ( currentNeed & id ) == 0 ){
			work->onMemoryAreas &= ~id ;
			area = find_area( work, id ) ;
			collect_cancel_resources( area, &resources ) ;
			MGS00_AreaReceiveLoadCancel( work, &resources ) ;
			work->bufferArea[ i ] = 0 ;
		}
	}
}

static int first_area_number( u_long64 areas )
{
	u_long64 bit ;
	int area ;

	area = 0 ;
	bit = 1 ;
	while( ( areas & bit ) == 0 && area < 64 ){
		bit <<= 1 ;
		area++ ;
	}
	return area ;
}

static void start_area_load( MGS00_AREA_LOAD_WORK *work,
	u_long64 areas )
{
	MGS00_AREA_DESCRIPTOR *area ;
	u_long64 need ;
	int areaNumber ;
	int slot ;
	int i ;

	need = areas & ~work->onMemoryAreas ;
	if( need == 0 ){
		work->loadingArea = 0 ;
		work->needAreas = 0 ;
		return ;
	}

	work->needAreas = need ;
	areaNumber = first_area_number( need ) ;
	if( areaNumber >= MGS00_AREA_SELECTION_MAX ){
		clear_area_load( work ) ;
		return ;
	}
	work->loadingSize = area_block_size( work->selectionIds[ areaNumber ], work->bufferSize ) ;
	if( work->loadingSize == 0 ){
		clear_area_load( work ) ;
		return ;
	}
	work->loadingArea = 1ULL << areaNumber ;
	DBG_Printf( "area data load start\n" ) ;
	DBG_Printf( "    load_req       = %016llx\n", work->needAreas ) ;
	DBG_Printf( "    loading_area   = %016llx\n", work->loadingArea ) ;
	DBG_Printf( "    on_memory_area = %016llx\n", work->onMemoryAreas ) ;
	DBG_Printf( "    loading_area_num = %d\n", areaNumber ) ;

	area = find_area( work, work->loadingArea ) ;
	if( area == NULL ){
		clear_area_load( work ) ;
		return ;
	}

	slot = find_free_buffer( work ) ;
	if( slot < 0 ){
		DBG_Printf( "    ---- area buffer refresh!\n" ) ;
		cancel_unused_areas( work ) ;
		DBG_Printf( "    on_memory_area = %016llx\n",
			work->onMemoryAreas ) ;
		slot = find_free_buffer( work ) ;
		if( slot < 0 ){
			DBG_Printf( "    current_area: id   = %016llx\n",
				work->currentArea->id ) ;
			DBG_Printf( "    current_area: need = %016llx\n",
				work->currentArea->need ) ;
			DBG_Printf( "    buffer\n" ) ;
			for( i = 0 ; i < work->bufferCount ; i++ ){
				DBG_Printf( "      buf[%d] : %016llx\n",
					i, work->bufferArea[ i ] ) ;
			}
		}
	}

	if( slot < 0 || work->buffers[ slot ] == NULL ){
		clear_area_load( work ) ;
		return ;
	}
	work->loadingSlot = slot ;
	work->loadingData = area ;
	work->loadingBuffer = work->buffers[ slot ] ;
	work->loadActor = new_area_read(
		work->selectionIds[ areaNumber ], work->loadingBuffer ) ;
	if( work->loadActor != 0 ){
		ACT_AddChildActor( work->actor.handle, work->loadActor ) ;
		work->loadActive = 1 ;
	}else clear_area_load( work ) ;
}

static void area_start_current_load( MGS00_AREA_LOAD_WORK *work )
{
	if( work->currentArea == NULL ) return ;
	DBG_Printf( "LoadCurrentAreaStart %016llx\n", work->currentArea->need ) ;
	DBG_Printf( " on_memory_area_id = %016llx\n", work->onMemoryAreas ) ;
	start_area_load( work, work->currentArea->need ) ;
}

static int finish_area_load( MGS00_AREA_LOAD_WORK *work )
{
	MGS00_AREA_DESCRIPTOR *area ;
	MGS00_AREA_RESOURCE_SET resources ;
	u_long64 loaded ;
	int i ;

	loaded = work->loadingArea ;
	if( loaded == 0 ) return 1 ;
	if( work->loadActive != 0 ) return 0 ;

	area = find_area( work, loaded ) ;
	DBG_Printf( "    load end : loading_area_id = %016llx\n", loaded ) ;
	if( !collect_area_resources( area, work->loadingBuffer, work->loadingSize, &resources ) ){
		clear_area_load( work ) ;
		return 1 ;
	}
	for( i = 0 ; i < area->resourceCount ; i++ ){
		DBG_Printf( "      data_id[%d] = %08x\n",
			i, area->resourceIds[ i ] ) ;
	}
	MGS00_AreaReceiveLoadComplete( work, &resources ) ;
	work->bufferArea[ work->loadingSlot ] = loaded ;
	work->needAreas &= ~loaded ;
	work->loadingArea = 0 ;
	work->onMemoryAreas |= loaded ;
	if( work->needAreas != 0 ){
		DBG_Printf( "#### load_request again %016llx\n", work->needAreas ) ;
		start_area_load( work, work->needAreas ) ;
		return 0 ;
	}
	return 1 ;
}

static int crosses_area_gate( FVECTOR *from, FVECTOR *to,
	MGS00_AREA_GATE const *gate )
{
	FVECTOR first, second, point ;
	float firstDistance, secondDistance, ratio ;
	float length, radius ;

	first.vx = from->vx - gate->position.vx ;
	first.vy = 0.0f ;
	first.vz = from->vz - gate->position.vz ;
	first.vw = from->vw - gate->position.vw ;
	second.vx = to->vx - gate->position.vx ;
	second.vy = 0.0f ;
	second.vz = to->vz - gate->position.vz ;
	second.vw = to->vw - gate->position.vw ;

	firstDistance = first.vx * gate->normal.vx +
		first.vy * gate->normal.vy + first.vz * gate->normal.vz ;
	secondDistance = second.vx * gate->normal.vx +
		second.vy * gate->normal.vy + second.vz * gate->normal.vz ;
	if( firstDistance * secondDistance > 0.0f ) return 0 ;

	ratio = firstDistance < 0.0f ? -firstDistance : firstDistance ;
	length = secondDistance < 0.0f ? -secondDistance : secondDistance ;
	ratio /= ratio + length ;
	point.vx = from->vx + ( to->vx - from->vx ) * ratio -
		gate->position.vx ;
	point.vy = 0.0f ;
	point.vz = from->vz + ( to->vz - from->vz ) * ratio -
		gate->position.vz ;
	length = point.vx * point.vx + point.vy * point.vy +
		point.vz * point.vz ;
	radius = gate->radius * gate->radius ;
	return length <= radius ;
}

static MGS00_AREA_GATE const *find_crossed_gate( MGS00_AREA_LOAD_WORK *work,
	FVECTOR *from, FVECTOR *to,
	MGS00_AREA_DESCRIPTOR *area )
{
	MGS00_AREA_GATE const *gate ;
	int i ;

	( void )work ;
	gate = area->gates ;
	for( i = 0 ; i < area->gateCount ; i++, gate++ ){
		if( crosses_area_gate( from, to, gate ) ) return gate ;
	}
	return NULL ;
}

static void load_act( void *object )
{
	MGS00_AREA_LOAD_WORK *work = object ;

	MGS00_AREA_GATE const *gate ;
	MGS00_AREA_DESCRIPTOR *area ;
	u_long64 id ;
	int sameArea ;

	if( MGS00_PlayerWork == NULL || MGS00_PlayerWork->character.actor.handle == 0 ) return ;
	if( work->currentArea == NULL ) return ;

	work->timer++ ;
	if( ( u_int )work->timer < 10 ){
		work->position = *MGS00_PlayerPosition ;
	}else if( ( work->timer & 7 ) == 0 ){
		gate = find_crossed_gate( work, &work->position,
			MGS00_PlayerPosition, work->currentArea ) ;
		if( gate != NULL ){
			if( gate->type == 0 ){
				sameArea = 0 ;
				DBG_Printf( "---- area gate! set area %d\n", gate->area ) ;
				id = 1ULL << gate->area ;
				area = find_area( work, id ) ;
				work->currentArea = area ;
				if( work->loadActive != 0 ){
					DBG_Printf( "    #### now loading %016llx\n",
						work->loadingArea ) ;
					if( id == work->loadingArea ){
						DBG_Printf( "    #### loading same area ... break\n" ) ;
						sameArea = 1 ;
					}else{
						area_cancel_load( work ) ;
					}
				}
				if( sameArea == 0 ){
					area_start_current_load( work ) ;
					work->state = 1 ;
				}
			}else if( gate->type == 1 ){
				if( (u_int)gate->area >= 64 ||
					find_area( work, 1ULL << gate->area ) == NULL ){
					DBG_Printf( "LOAD_GATE ERROR %d / %d\n",
						gate->area, work->layout->areaCount ) ;
				}else{
					id = 1ULL << gate->area ;
					if( ( work->onMemoryAreas & id ) != 0 ){
						DBG_Printf( "---- gate pass! already on memory %d\n",
							gate->area ) ;
					}else{
						sameArea = 0 ;
						DBG_Printf( "---- load gate! load %d (%16llx)\n",
							gate->area, id ) ;
						if( work->loadActive != 0 ){
							DBG_Printf( "    #### now loading %016llx\n",
								work->loadingArea ) ;
							if( id == work->loadingArea ){
								DBG_Printf( "    #### loading same area ... break\n" ) ;
								sameArea = 1 ;
							}else{
								area_cancel_load( work ) ;
							}
						}
						if( sameArea == 0 ){
							cancel_unused_areas( work ) ;
							start_area_load( work, id ) ;
							work->state = 1 ;
						}
					}
				}
			}
		}
		work->position = *MGS00_PlayerPosition ;
	}

	if( work->state == 1 && finish_area_load( work ) != 0 ){
		DBG_Printf( "load end\n" ) ;
		work->state = 0 ;
	}
}

static int init_area_load( MGS00_AREA_LOAD_WORK *work,
	u_int layout, int bufferCount,
	int bufferSize )
{
	int option ;
	int count ;
	u_int id ;

	if( bufferCount < 0 || bufferCount > MGS00_AREA_BUFFER_MAX || bufferSize <= 0 )
		return -1 ;
	work->layout = MGS00_GetAreaLayout(
		FS_RESID_KEY( FS_RESID_AREA_LAYOUT, layout ) ) ;
	work->currentArea = NULL ;
	work->bufferCount = 0 ;
	memset( work->buffers, 0, sizeof( work->buffers ) ) ;
	memset( work->bufferArea, 0, sizeof( work->bufferArea ) ) ;
	work->onMemoryAreas = 0 ;
	work->loadingArea = 0 ;
	work->needAreas = 0 ;
	work->loadingData = NULL ;
	work->loadingBuffer = NULL ;
	work->loadActive = 0 ;
	work->state = 0 ;
	work->timer = 0 ;
	if( work->layout == NULL ) return -1 ;

	area_reset_selection( work ) ;
	if( GCL_GetOption( 's' ) != NULL ){
		option = 's' ;
		while( option != 0 ){
			if( option == 's' ){
				id = ( u_int )GCL_GetNextInt() ;
				count = work->selectionCount ;
				if( count == MGS00_AREA_SELECTION_MAX ) return -1 ;
				work->selectionIds[ count ] = id ;
				work->selectionCount = count + 1 ;
				DBG_Printf( "layout = %08x\n", id ) ;
			}
			option = GCL_GetNextOption() ;
		}
	}

	if( allocate_area_buffers( work, bufferCount, bufferSize ) < 0 ){
		cleanup_area_load( work ) ;
		return -1 ;
	}
	GV_SetActorSignalFunc( &work->actor,
		load_signal ) ;
	return 0 ;
}

static u_long new_area_load_manager( int layout,
	int bufferCount, int bufferSize )
{
	MGS00_AREA_LOAD_STATE *state ;
	MGS00_AREA_LOAD_WORK *work ;
	u_long handle ;

	state = area_load_state() ;
	if( state->handle != 0 ) return state->handle ;

	work = ( MGS00_AREA_LOAD_WORK * )MEM_Alloc(
		sizeof( MGS00_AREA_LOAD_WORK ), 2, 0x10 ) ;
	if( work != NULL ) construct_area_load( work ) ;
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, 3, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( init_area_load( work, ( u_int )layout,
		bufferCount, bufferSize ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	state->handle = handle ;
	return handle ;
}

static int get_resources( MGS00_AREA_WORK *work )
{
	int layout, bufferCount, bufferSize ;

	if( GCL_GetOption( 'l' ) != NULL ) load_lights( work ) ;
	if( GCL_GetOption( 'h' ) != NULL ) load_hz2( work ) ;
	if( GCL_GetOption( 'm' ) != NULL ){
		load_models( work ) ;
		apply_fixed_light( work ) ;
	}
	if( GCL_GetOption( 'a' ) != NULL ){
		layout = GCL_GetNextInt() ;
		bufferCount = GCL_GetNextInt() ;
		bufferSize = GCL_GetNextInt() ;
		DBG_Printf( "Area Manager Init : %08x, %d, %d\n",
			layout, bufferCount, bufferSize ) ;
		new_area_load_manager( layout, bufferCount, bufferSize ) ;
	}
	if( GCL_GetOption( 't' ) != NULL ) load_hzt( work ) ;
	return 0 ;
}

static void remove_hz2_cache( HZD_HDR *header )
{
	HZD_HDR_CACHE *cache ;
	int i, j ;

	cache = HZD_CurrentHdrCache ;
	for( i = 0 ; i < cache->count ; i++ ){
		if( cache->headers[ i ] == header ){
			cache->headers[ i ] = NULL ;
			cache->resourceIds[ i ] = 0 ;
			for( j = i ; j < cache->count - 1 ; j++ ){
				cache->resourceIds[ j ] = cache->resourceIds[ j + 1 ] ;
				cache->headers[ j ] = cache->headers[ j + 1 ] ;
			}
			cache->headers[ cache->count - 1 ] = NULL ;
			cache->resourceIds[ cache->count - 1 ] = 0 ;
			cache->count-- ;
			return ;
		}
	}
}

static void receive_load_complete( MGS00_AREA_WORK *work,
	MGS00_AREA_RESOURCE_SET *resources )
{
	AN_MODEL *model ;
	AN_MODEL_RESOURCE *modelResource ;
	HZD_NODE_RESOURCE *nodeResource ;
	LIT_DEF *light ;
	HZD_HDR *header ;
	u_int key ;
	void *data ;
	int type ;
	int i ;

	for( i = 0 ; i < resources->count ; i++ ){
		key = resources->keys[ i ] ;
		data = resources->resources[ i ].data ;
		type = ( int )STR_GetExtType( key ) ;
		if( type == FS_RESID_TRI ){
			DG_LoadInitTri( data, key & FS_RESID_MASK, resources->resources[ i ].size ) ;
		}
	}

	for( i = 0 ; i < resources->count ; i++ ){
		key = resources->keys[ i ] ;
		data = resources->resources[ i ].data ;
		type = ( int )STR_GetExtType( key ) ;
		key &= FS_RESID_MASK ;
		if( type == FS_RESID_MODEL_A ||
			type == FS_RESID_MODEL_B ){
			modelResource = AN_ImportModel( data, key, resources->resources[ i ].size ) ;
			if( modelResource == NULL ) continue ;
			model = AN_CreateModel( modelResource, 0 ) ;
			AN_ReleaseModelResource( modelResource ) ;
			if( model == NULL ) continue ;
			AN_SetFrame( model, 0 ) ;
			light = ( LIT_DEF * )work->lights.head.next->resource ;
			if( light != NULL ){
				DG_MakePreshade( ( DG_OBJS * )model, light ) ;
			}
			if( insert_entry( &work->models, key, model ) == NULL ){
				AN_RefreshFrame( model ) ;
				AN_DestroyModel( model ) ;
			}
		}else if( type == FS_RESID_HZ2 ){
			header = HZD_ImportHz2( data, resources->resources[ i ].size ) ;
			if( header == NULL ) continue ;
			if( !insert_hz2( work, key, header, 1 ) ) HZD_FreeHz2( header ) ;
		}
	}
	for( i = 0; i < resources->count; i++ ){
		key = resources->keys[ i ];
		if( STR_GetExtType( key ) != FS_RESID_HZT ) continue;
		nodeResource = HZD_ImportNodes( resources->resources[ i ].data,
			resources->resources[ i ].size );
		if( nodeResource == NULL ) continue;
		insert_hzt( work, key & FS_RESID_MASK, nodeResource );
		HZD_ReleaseNodeResource( nodeResource );
	}
}

static void destroy_resource_set( MGS00_AREA_WORK *work,
	MGS00_AREA_RESOURCE_SET *resources )
{
	MGS00_AREA_ENTRY *entry ;
	AN_MODEL *model ;
	u_int key ;
	void *data ;
	void *allocation ;
	int type ;
	int i ;

	if( resources == NULL ) return ;
	for( i = 0; i < resources->count; i++ ){
		key = resources->keys[ i ];
		if( STR_GetExtType( key ) == FS_RESID_HZT ){
			MGS00_AreaRemoveHazard( work, key & FS_RESID_MASK );
		}
	}

	DBG_Printf( "---- DestroyArea %08x start\n", resources ) ;
	for( i = 0 ; i < resources->count ; i++ ){
		key = resources->keys[ i ] ;
		data = resources->resources[ i ].data ;
		DBG_Printf( " %d : %08x, %08x\n", i, data,
			key & FS_RESID_MASK ) ;
		type = ( int )STR_GetExtType( key ) ;
		key &= FS_RESID_MASK ;

		if( type == FS_RESID_HZT ){
			DBG_Printf( " free HZT\n" ) ;
		}else if( type == FS_RESID_TRI ){
			DBG_Printf( " free TRI\n" ) ;
			allocation = DG_FreeTextureCache( data ) ;
			if( allocation != NULL ) MEM_Free( allocation ) ;
		}else if( type == FS_RESID_MODEL_A ||
			type == FS_RESID_MODEL_B ){
			DBG_Printf( " free MDB/MDC\n" ) ;
			entry = find_entry( &work->models, key ) ;
			if( entry != NULL ){
				model = ( AN_MODEL * )entry->resource ;
				if( model != NULL ){
					unlink_area_model( work, model );
					AN_RefreshFrame( model ) ;
					AN_DestroyModel( model ) ;
				}
				remove_entry( &work->models, entry ) ;
			}
		}else if( type == FS_RESID_HZ2 ){
			DBG_Printf( " free HZ2\n" ) ;
			entry = find_entry( &work->hz2, key ) ;
			if( entry != NULL ){
				remove_hz2_cache( ( HZD_HDR * )entry->resource ) ;
				remove_entry( &work->hz2, entry ) ;
			}
		}
	}
	DBG_Printf( "---- DestroyArea %08x end\n", resources ) ;
}

static void Act( void *object )
{
	MGS00_AREA_WORK *work = object ;

	( void )work ;
}

u_long MGS00_NewAreaManager( void )
{
	MGS00_AREA_STATE *state ;
	MGS00_AREA_WORK *work ;
	u_long handle ;

	state = area_state() ;
	if( state->handle != 0 ) return state->handle ;

	work = ( MGS00_AREA_WORK * )MEM_Alloc(
		sizeof( MGS00_AREA_WORK ), 2, 0x10 ) ;
	if( work != NULL ) construct( work ) ;
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, 3, 0x80, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( get_resources( work ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}

	state->handle = handle ;
	return handle ;
}

void MGS00_AreaReceiveLoadComplete( void *unused,
	MGS00_AREA_RESOURCE_SET *resources )
{
	MGS00_AREA_STATE *state ;
	MGS00_AREA_WORK *work ;

	( void )unused ;
	state = area_state() ;
	work = ( MGS00_AREA_WORK * )ACT_ResolveHandle( state->handle ) ;
	receive_load_complete( work, resources ) ;
}

void MGS00_AreaReceiveLoadCancel( void *unused,
	MGS00_AREA_RESOURCE_SET *resources )
{
	MGS00_AREA_STATE *state ;
	MGS00_AREA_WORK *work ;

	( void )unused ;
	state = area_state() ;
	work = ( MGS00_AREA_WORK * )ACT_ResolveHandle( state->handle ) ;
	destroy_resource_set( work, resources ) ;
}
