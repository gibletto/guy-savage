#include "menuprim.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libdg/libdg.h"
#include "../../system/libeft/libeft.h"

#include "native_display.h"
#include <limits.h>

#define MGS00_MENU_BUFFER_SIZE		0x10000
#define MGS00_MENU_PACKET_LIMIT		0xffff
#define MGS00_MENU_TYPE_MASK		0x0f
#define MGS00_MENU_DISABLED		0x10
#define MGS00_MENU_TEXTURED		0x20
#define MGS00_MENU_CENTER		0x01
#define MGS00_MENU_RIGHT		0x02
#define MGS00_MENU_BOTTOM		0x04

#define MGS00_MENU_ALPHA_DEFAULT	0x0000008000000044ULL

typedef struct _MGS00_MENU_WORK {
	ACT_NODE		actor ;
	u_char			buffer[ MGS00_MENU_BUFFER_SIZE ] ;
	DG_DMAPACK		*dmapack ;
	u_int			reserved10044 ;
	int			size ;
	u_char			*last ;
} Work ;

typedef struct _MGS00_MENU_STATE {
	u_long			handle ;
	MGS00_MENU_PRIM	*head ;
} MGS00_MENU_STATE ;

typedef char mgs00_menu_prim_offset_check[
	offsetof( MGS00_MENU_PRIM, vertices ) == 0x24 + 2 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_menu_prim_fields_check[
	offsetof( MGS00_MENU_PRIM, texture ) == 0x8 + sizeof( void * ) &&
	offsetof( MGS00_MENU_PRIM, alpha ) == 0x8 + 2 * sizeof( void * ) &&
	offsetof( MGS00_MENU_PRIM, packetSize ) == 0x20 + 2 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_menu_rect_size_check[
	sizeof( MGS00_MENU_RECT_VERTEX ) == 0x20 ? 1 : -1 ] ;
typedef char mgs00_menu_work_size_check[
	sizeof( Work ) == 0x10020 + 12 * sizeof( void * ) &&
	offsetof( Work, buffer ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( Work, dmapack ) == 0x10018 + 10 * sizeof( void * ) &&
	offsetof( Work, size ) == 0x1001c + 11 * sizeof( void * ) &&
	offsetof( Work, last ) == 0x10020 + 11 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_menu_state_head_check[
	offsetof( MGS00_MENU_STATE, head ) == 8 ? 1 : -1 ] ;



static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;
static int menuprim_packet_size( MGS00_MENU_PRIM *prim ) ;

static ACT_VTABLE const MenuPrimVtable = {
	.destroy = Die,
	.update = Act
} ;

static MGS00_MENU_STATE MenuState ;

void MGS00_ResetMenuPrimData( void )
{
	MenuState = ( MGS00_MENU_STATE ){ 0 } ;
}

static MGS00_MENU_STATE *menuprim_state( void )
{
	return &MenuState ;
}

static u_char *compile_type_1( u_char *packet, MGS00_MENU_PRIM *prim )
{
	MGS00_MENU_STRIP_VERTEX	*vertex ;
	int				i ;

	packet = DG_SetDmapackTriangleStrip( packet, prim->count ) ;
	vertex = ( MGS00_MENU_STRIP_VERTEX * )prim->vertices ;

	for( i = 0 ; i < prim->count ; i++, vertex++ ){
		packet = DG_SetDmapackVertex( packet, vertex->x, vertex->y,
			vertex->u, vertex->v, vertex->rgba ) ;
	}
	return packet ;
}

static u_char *compile_type_2( u_char *packet, MGS00_MENU_PRIM *prim )
{
	MGS00_MENU_STRIP_VERTEX	*vertex ;
	int				i ;

	packet = DG_SetDmapackLineStrip( packet, prim->count ) ;
	vertex = ( MGS00_MENU_STRIP_VERTEX * )prim->vertices ;

	for( i = 0 ; i < prim->count ; i++, vertex++ ){
		packet = DG_SetDmapackVertex( packet, vertex->x, vertex->y,
			vertex->u, vertex->v, vertex->rgba ) ;
	}
	return packet ;
}

static void adjust_anchor( MGS00_MENU_RECT_VERTEX *vertex,
	short *x, short *y )
{
	if( vertex->anchor & MGS00_MENU_CENTER ){
		*x -= vertex->width >> 1 ;
		*y -= vertex->height >> 1 ;
	}else{
		if( vertex->anchor & MGS00_MENU_RIGHT ) *x -= vertex->width ;
		if( vertex->anchor & MGS00_MENU_BOTTOM ) *y -= vertex->height ;
	}
}

static u_char *compile_type_3_textured( u_char *packet,
	MGS00_MENU_PRIM *prim )
{
	MGS00_MENU_RECT_VERTEX	*vertex ;
	short				x, y ;
	int				i ;

	vertex = ( MGS00_MENU_RECT_VERTEX * )prim->vertices ;
	for( i = 0 ; i < prim->count ; i++, vertex++ ){
		x = vertex->x ;
		y = vertex->y ;
		adjust_anchor( vertex, &x, &y ) ;
		packet = DG_SetDmapackSprt( packet, x, y,
			x + vertex->width, y + vertex->height,
			vertex->u0, vertex->v0, vertex->u1, vertex->v1,
			vertex->rgba ) ;
	}
	return packet ;
}

static u_char *compile_type_3_flat( u_char *packet,
	MGS00_MENU_PRIM *prim )
{
	MGS00_MENU_RECT_VERTEX	*vertex ;
	short				x, y ;
	int				i ;

	vertex = ( MGS00_MENU_RECT_VERTEX * )prim->vertices ;
	for( i = 0 ; i < prim->count ; i++, vertex++ ){
		x = vertex->x ;
		y = vertex->y ;
		adjust_anchor( vertex, &x, &y ) ;
		packet = DG_SetDmapackBox( packet, x, y,
			vertex->width, vertex->height, vertex->rgba ) ;
	}
	return packet ;
}

static u_char *compile_type_4( u_char *packet,
	MGS00_MENU_PRIM *prim )
{
	MGS00_MENU_RECT_VERTEX	*vertex ;
	short				halfWidth, halfHeight ;
	int				i ;

	vertex = ( MGS00_MENU_RECT_VERTEX * )prim->vertices ;
	for( i = 0 ; i < prim->count ; i++, vertex++ ){
		halfWidth = vertex->width >> 1 ;
		halfHeight = vertex->height >> 1 ;
		packet = DG_SetDmapackRSprt( packet,
			vertex->x - halfWidth, vertex->y - halfHeight,
			vertex->x + halfHeight, vertex->y + halfWidth,
			vertex->x - halfHeight, vertex->y - halfWidth,
			vertex->x + halfWidth, vertex->y + halfHeight,
			vertex->u0, vertex->v0, vertex->u1, vertex->v1,
			vertex->rgba ) ;
	}
	return packet ;
}

static u_char *compile_prim( u_char *packet,
	MGS00_MENU_PRIM *prim )
{
	int type ;

	if( prim->flags & MGS00_MENU_TEXTURED ){
		packet = DG_SetDmapackTex( packet, prim->texture ) ;
	}
	packet = DG_SetDmapackAlpha( packet, prim->alpha ) ;

	type = prim->flags & MGS00_MENU_TYPE_MASK ;
	if( type == 1 ) return compile_type_1( packet, prim ) ;
	if( type == 2 ) return compile_type_2( packet, prim ) ;
	if( type == 3 ){
		if( prim->flags & MGS00_MENU_TEXTURED ){
			return compile_type_3_textured( packet, prim ) ;
		}
		return compile_type_3_flat( packet, prim ) ;
	}
	if( type == 4 ) return compile_type_4( packet, prim ) ;

	DBG_Printf( "menuprim: unknown primitive type\n" ) ;
	return packet ;
}

static void Act( void *actorContext )
{
	Work *work = actorContext ;

	MGS00_MENU_STATE	*state ;
	MGS00_MENU_PRIM		*prim ;
	u_char			*packet ;


	{
		float halfWidth = 256.0F / GS_NativeDisplayScaleX() ;
		packet = DG_SetDmapackWindow( work->buffer, 0, 0, 512, 448 ) ;
		DG_SetDmapackViewMapping( packet, 256.0F - halfWidth, 0.0F,
			256.0F + halfWidth, 448.0F ) ;
	}
	packet = work->last ;
	work->dmapack->flag |= DG_DMAPACK_INVISIBLE ;
	DG_SetDmapackEnd( packet ) ;

	state = menuprim_state() ;
	if( state->head == NULL ) return ;

	work->size = ( int )( packet - work->buffer ) ;
	work->dmapack->flag &= ~DG_DMAPACK_INVISIBLE ;

	for( prim = state->head ; prim != NULL ; prim = prim->next ){
		if( prim->flags & MGS00_MENU_DISABLED ) continue ;
		if( prim->count < 0 ) continue ;
		prim->packetSize = menuprim_packet_size( prim ) ;
		if( prim->packetSize > MGS00_MENU_PACKET_LIMIT - ( u_int )work->size ){
			DBG_Printf( "ERR!! EFT_MenuPrim Packet Size Over!!\n" ) ;
			continue ;
		}
		packet = compile_prim( packet, prim ) ;
		work->size = ( int )( packet - work->buffer ) ;
		DG_SetDmapackEnd( packet ) ;
	}
}

static int GetResources( Work *work )
{
	DG_DMAPACK *pack ;

	pack = DG_MakeDmapack2( DG_DMAPACK_MENU, 1, 128 ) ;
	work->dmapack = pack ;
	if( pack == NULL ) return -1 ;

	DG_QueueDmapack( pack, 1 ) ;
	pack->command = work->buffer ;
	pack->flag |= DG_DMAPACK_INVISIBLE ;
	return 0 ;
}

static void MenuPrimConstruct( Work *work )
{
	u_char *packet ;

	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &MenuPrimVtable ;
	work->dmapack = NULL ;
	packet = DG_SetDmapackWindow( work->buffer, 0, 0, 512, 448 ) ;
	packet = DG_SetDmapackViewMapping( packet, 0.0F, 0.0F,
		512.0F, 448.0F ) ;
	packet = GS_WriteCmdType12( packet, 1.0F, 0.0625F ) ;
	packet = GS_WriteCmdType19( packet, 0, 0, 0, 256 ) ;
	packet = GS_WriteCmdType13( packet,
		STR_Strcode( ( u_char const * )"eft_menuprim" ) ) ;
	work->last = packet ;
	DG_SetDmapackEnd( packet ) ;
	work->size = ( int )( packet - work->buffer ) ;
}

u_long GM_StartMenuPrimManager( void )
{
	MGS00_MENU_STATE	*state ;
	Work			*work ;
	u_long			handle ;

	state = menuprim_state() ;
	if( state->handle != 0 ) return 0 ;

	work = ( Work * )MEM_Alloc( sizeof( Work ), 2, 0x10 ) ;
	if( work == NULL ) return 0 ;

	MenuPrimConstruct( work ) ;

	handle = ACT_CreateNode( &work->actor, 7, 0xff, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		state->handle = 0 ;
		return 0 ;
	}

	if( GetResources( work ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		state->handle = 0 ;
		return 0 ;
	}

	state->handle = handle ;
	return handle ;
}

static int menuprim_packet_size( MGS00_MENU_PRIM *prim )
{
	int size ;
	int type ;

	size = 0 ;
	type = prim->flags & MGS00_MENU_TYPE_MASK ;
	if( type == 1 || type == 2 ){
		size = prim->count * 0x10 + 8 ;
	}else if( type == 3 ){
		if( prim->flags & MGS00_MENU_TEXTURED ){
			size = prim->count * 0x18 ;
		}else{
			size = prim->count * 0x10 ;
		}
	}else if( type == 4 ){
		size = prim->count * 0x20 ;
	}

	if( prim->flags & MGS00_MENU_TEXTURED ) size += 8 ;
	return size + 0x10 ;
}

MGS00_MENU_PRIM *MGS00_MenuPrimCreate( int flags, int count,
	int priority )
{
	MGS00_MENU_STATE	*state ;
	MGS00_MENU_PRIM		*prim, *current, *previous ;
	int			stride ;
	int			type ;

	if( count < 0 || count > SHRT_MAX ) return NULL ;
	state = menuprim_state() ;
	if( state->handle == 0 ){
		DBG_Printf( "menuprim: not initialised\n" ) ;
		return NULL ;
	}

	type = flags & MGS00_MENU_TYPE_MASK ;
	if( type == 1 || type == 2 ){
		stride = sizeof( MGS00_MENU_STRIP_VERTEX ) ;
	}else if( type == 3 || type == 4 ){
		stride = sizeof( MGS00_MENU_RECT_VERTEX ) ;
	}else{
		return NULL ;
	}

	prim = ( MGS00_MENU_PRIM * )MEM_Alloc( count * stride + sizeof( *prim ),
		2, 0x10 ) ;
	if( prim == NULL ) return NULL ;

	prim->flags = flags ;
	prim->priority = ( short )priority ;
	prim->count = ( short )count ;
	prim->texture = NULL ;
	prim->alpha = MGS00_MENU_ALPHA_DEFAULT ;
	prim->textureId = STR_Strcode( ( u_char const * )"eft_menuprim" ) ;
	prim->color.r = 0x80 ;
	prim->color.g = 0x80 ;
	prim->color.b = 0x80 ;
	prim->color.cd = 0x80 ;
	prim->packetSize = menuprim_packet_size( prim ) ;

	current = state->head ;
	if( current == NULL || prim->priority < current->priority ){
		prim->next = current ;
		state->head = prim ;
		return prim ;
	}

	previous = current ;
	current = current->next ;
	while( current != NULL && prim->priority >= current->priority ){
		previous = current ;
		current = current->next ;
	}
	prim->next = current ;
	previous->next = prim ;
	return prim ;
}

void MGS00_MenuPrimDestroy( MGS00_MENU_PRIM *prim )
{
	MGS00_MENU_PRIM **link ;

	if( prim == NULL ) return ;
	link = &MenuState.head ;
	while( *link != NULL && *link != prim ){
		link = &( *link )->next ;
	}
	if( *link == NULL ) return ;
	*link = prim->next ;
	MEM_Free( prim ) ;
}

void MGS00_MenuPrimSetTexture( MGS00_MENU_PRIM *prim,
	DG_TEX *texture )
{
	prim->texture = texture ;
	prim->flags |= MGS00_MENU_TEXTURED ;
	prim->alpha = texture->tex_trans.alpha.data ;
	prim->packetSize = menuprim_packet_size( prim ) ;
}

void MGS00_MenuPrimSetTexel( MGS00_MENU_RECT_VERTEX *vertex,
	DG_TEX *texture )
{
	int width, height ;
	int offsetX, offsetY ;

	DG_GetTexelInfo( &width, &height, &offsetX, &offsetY, texture ) ;
	vertex->width = ( short )width ;
	vertex->height = ( short )height ;
	vertex->u0 = ( short )( ( offsetX + 0.5F ) * 16.0F ) ;
	vertex->v0 = ( short )( ( offsetY + 0.5F ) * 16.0F ) ;
	vertex->u1 = ( short )( ( offsetX + width - 0.5F ) * 16.0F ) ;
	vertex->v1 = ( short )( ( offsetY + height - 0.5F ) * 16.0F ) ;
}

static void Die( void *actorContext, u_long flags )
{
	Work *work = actorContext ;

	MGS00_MENU_STATE *state ;

	work->actor.vtable = &MenuPrimVtable ;
	state = menuprim_state() ;
	state->handle = 0 ;
	state->head = NULL ;

	if( work->dmapack != NULL ){
		DG_DequeueDmapack( work->dmapack ) ;
		DG_FreeDmapack( work->dmapack ) ;
	}

	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) &&
		( ( work->actor.flags & ACT_NODE_STATIC ) == 0 ) ){
		MEM_Free( work ) ;
	}
}
