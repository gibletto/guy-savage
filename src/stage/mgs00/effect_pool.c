#include "effect_pool.h"
#include "overlay_helpers.h"
#include "../../system/libgv/libgv.h"

#define MGS00_EFFECT_POOL_ACTOR_KIND	6
#define MGS00_EFFECT_POOL_PRIORITY	0x80
#define MGS00_EFFECT_POOL_MESH_FLAGS	0x000b0002U
#define MGS00_EFFECT_POOL_VERTICES	32
#define MGS00_EFFECT_POOL_TEX_SCALE	4096.0F
#define MGS00_EFFECT_POOL_PACKET_WORD	0x0000008000000044ULL
#define MGS00_EFFECT_POOL_HIDDEN		0x00003000U
#define MGS00_EFFECT_POOL_ADC_RESTART	( ( short )-28673 )
#define MGS00_EFFECT_POOL_ADC_CONTINUE	( ( short )4095 )



static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;

static ACT_VTABLE const EffectPoolVtable = {
	.destroy = Die,
	.update = Act
} ;

static MGS00_EFFECT_POOL_WORK *EffectPool ;

static void Construct( MGS00_EFFECT_POOL_WORK *work )

{
	int index ;

	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &EffectPoolVtable ;
	EffectPool = work ;
	work->bitmapWordCount = 2 ;
	for( index = 0 ; index < work->bitmapWordCount ; index++ ){
		work->usedBitmap[ index ] = 0 ;
	}
	work->clientHead = NULL ;
	work->clientTail = NULL ;
	work->freeCount = MGS00_EFFECT_POOL_COUNT ;
	for( index = MGS00_EFFECT_POOL_COUNT - 1 ; index >= 0 ; index-- ){
		work->primitive[ index ] = NULL ;
	}
}

static void Die( void *actorContext,
	u_long flags )
{
	MGS00_EFFECT_POOL_WORK *work = actorContext ;

	GS_MESH_PART *part ;
	int index ;

	work->actor.vtable = &EffectPoolVtable ;
	EffectPool = NULL ;
	for( index = 0 ; index < MGS00_EFFECT_POOL_COUNT ; index++ ){
		part = work->primitive[ index ] ;
		if( part != NULL ){
			TEX_ReleaseTexturePage( part ) ;
			GS_FreeMeshPart( part ) ;
		}
	}
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( work ) ;
	}
}

static void Act( void *actorContext )
{
	MGS00_EFFECT_POOL_WORK *work = actorContext ;

	u_long64 bits ;
	u_long64 mask ;
	int remaining ;
	int word ;
	int bit ;

	remaining = MGS00_EFFECT_POOL_COUNT ;
	work->freeCount = 0 ;
	for( word = 0 ; word < work->bitmapWordCount ; word++ ){
		bits = work->usedBitmap[ word ] ;
		if( bits != 0 ){
			for( bit = 0 ; bit < remaining && bit < 64 ; bit++ ){
				mask = ( u_long64 )1 << bit ;
				if( ( bits & mask ) == 0 ) work->freeCount++ ;
			}
		}
		remaining -= 64 ;
	}
}

static int Build( MGS00_EFFECT_POOL_WORK *work )
{
	FVECTOR vertices[ MGS00_EFFECT_POOL_VERTICES ] ;
	MGS00_EFFECT_POOL_ATTRIBUTE attributes[ MGS00_EFFECT_POOL_VERTICES ] ;
	FVECTOR *vertex ;
	MGS00_EFFECT_POOL_ATTRIBUTE *attribute ;
	GS_MESH_PART *part ;
	DG_TEX *texture ;
	short u, v0, v1 ;
	int primitive ;
	int pair ;

	texture = DG_GetTexture( STR_Strcode(
		( u_char const * )"inside03_alp" ) ) ;
	for( primitive = 0 ; primitive < MGS00_EFFECT_POOL_COUNT ;
		primitive++ ){
		part = GS_CreateMeshPart( MGS00_EFFECT_POOL_MESH_FLAGS, 1,
			MGS00_EFFECT_POOL_VERTICES ) ;
		if( part != NULL ) TEX_AcquireTexturePage( part, 0 ) ;
		work->primitive[ primitive ] = part ;
		if( part == NULL ) return -1 ;
		TEX_BindMeshTexture( part, texture ) ;
		part->texture.alpha.data = MGS00_EFFECT_POOL_PACKET_WORD ;

		vertex = vertices ;
		attribute = attributes ;
		for( pair = 0 ; pair < MGS00_EFFECT_POOL_PAIR_COUNT ; pair++ ){
			u = ( short )( ( texture->u_offset +
				( float )( pair & 1 ) * texture->u_scale ) *
				MGS00_EFFECT_POOL_TEX_SCALE ) ;
			v0 = ( short )( texture->v_offset *
				MGS00_EFFECT_POOL_TEX_SCALE ) ;
			v1 = ( short )( ( texture->v_offset + texture->v_scale ) *
				MGS00_EFFECT_POOL_TEX_SCALE ) ;

			vertex[ 0 ].vx = 0.0F ;
			vertex[ 0 ].vy = 0.0F ;
			vertex[ 0 ].vz = 0.0F ;
			vertex[ 0 ].vw = 0.0F ;
			vertex[ 1 ] = vertex[ 0 ] ;
			attribute[ 0 ].r = 100 ;
			attribute[ 0 ].g = 60 ;
			attribute[ 0 ].b = 80 ;
			attribute[ 0 ].a = 0 ;
			attribute[ 0 ].u = u ;
			attribute[ 0 ].v = v0 ;
			attribute[ 0 ].q = 4096 ;
			attribute[ 0 ].adc = pair == 0 ?
				MGS00_EFFECT_POOL_ADC_RESTART :
				MGS00_EFFECT_POOL_ADC_CONTINUE ;
			attribute[ 1 ] = attribute[ 0 ] ;
			attribute[ 1 ].v = v1 ;
			vertex += 2 ;
			attribute += 2 ;
		}

		MGS00_CopyMeshStream( part->vertexBuf[ 0 ],
			vertices, sizeof( *vertices ), MGS00_EFFECT_POOL_VERTICES ) ;
		MGS00_CopyMeshStream( part->vertexBuf[ 1 ],
			vertices, sizeof( *vertices ), MGS00_EFFECT_POOL_VERTICES ) ;
		MGS00_CopyMeshStream( part->attributeBuf[ 0 ],
			attributes, sizeof( *attributes ), MGS00_EFFECT_POOL_VERTICES ) ;
		MGS00_CopyMeshStream( part->attributeBuf[ 1 ],
			attributes, sizeof( *attributes ), MGS00_EFFECT_POOL_VERTICES ) ;
		part->flags |= MGS00_EFFECT_POOL_HIDDEN ;
	}
	return 1 ;
}

void MGS00_EffectPoolRegisterClient( MGS00_EFFECT_POOL_CLIENT *client )
{
	MGS00_EFFECT_POOL_WORK *pool ;

	pool = EffectPool ;
	if( pool->clientHead == NULL ) pool->clientTail = client ;
	client->next = pool->clientHead ;
	pool->clientHead = client ;
}

void MGS00_EffectPoolUnregisterClient( MGS00_EFFECT_POOL_CLIENT *client )
{
	MGS00_EFFECT_POOL_WORK *pool ;
	MGS00_EFFECT_POOL_CLIENT *current ;
	MGS00_EFFECT_POOL_CLIENT *previous ;

	pool = EffectPool ;
	if( pool == NULL ) return ;
	current = pool->clientHead ;
	if( current == NULL ){
		pool->clientTail = NULL ;
		return ;
	}
	if( current == client ){
		pool->clientHead = current->next ;
	}else{
		previous = current ;
		current = current->next ;
		while( current != NULL && current != client ){
			previous = current ;
			current = current->next ;
		}
		if( current != NULL ){
			previous->next = current->next ;
		}
	}

	current = pool->clientHead ;
	if( current == NULL ){
		pool->clientTail = NULL ;
		return ;
	}
	while( current->next != NULL ){
		current = current->next ;
	}
	pool->clientTail = current ;
}

int MGS00_EffectPoolAvailable( void )
{
	MGS00_EFFECT_POOL_WORK *pool ;

	pool = EffectPool ;
	return pool != NULL ? pool->freeCount : 0 ;
}

int MGS00_EffectPoolIsTail( MGS00_EFFECT_POOL_CLIENT const *client )
{
	MGS00_EFFECT_POOL_WORK *pool ;

	pool = EffectPool ;
	return pool != NULL && pool->clientTail == client ;
}

int MGS00_EffectPoolFindFree( void )
{
	MGS00_EFFECT_POOL_WORK *pool ;
	u_long64 bits ;
	u_long64 mask ;
	int remaining ;
	int base ;
	int word ;
	int bit ;

	pool = EffectPool ;
	remaining = MGS00_EFFECT_POOL_COUNT ;
	base = 0 ;
	for( word = 0 ; word < pool->bitmapWordCount ; word++ ){
		bits = pool->usedBitmap[ word ] ;
		for( bit = 0 ; bit < remaining && bit < 64 ; bit++ ){
			mask = ( u_long64 )1 << bit ;
			if( ( bits & mask ) == 0 ) return base + bit ;
		}
		base += 64 ;
		remaining -= 64 ;
	}
	return -1 ;
}

GS_MESH_PART *MGS00_EffectPoolAcquire( int index )
{
	MGS00_EFFECT_POOL_WORK *pool ;
	int word ;
	int bit ;

	pool = EffectPool ;
	word = index / 64 ;
	bit = index - word * 64 ;
	pool->usedBitmap[ word ] |= ( u_long64 )1 << bit ;
	return pool->primitive[ index ] ;
}

void MGS00_EffectPoolRelease( int index )
{
	MGS00_EFFECT_POOL_WORK *pool ;
	GS_MESH_PART *part ;
	int word ;
	int bit ;

	if( index < 0 ) return ;
	pool = EffectPool ;
	if( pool == NULL ) return ;
	part = pool->primitive[ index ] ;
	word = index / 64 ;
	bit = index - word * 64 ;
	part->flags |= MGS00_EFFECT_POOL_HIDDEN ;
	pool->usedBitmap[ word ] &= ~( ( u_long64 )1 << bit ) ;
}

void MGS00_EffectPoolSetPairCount( GS_MESH_PART *part, int count,
	short alpha )
{
	MGS00_EFFECT_POOL_ATTRIBUTE *attribute ;
	int buffer ;
	int pair ;

	for( buffer = 0 ; buffer < 2 ; buffer++ ){
		attribute = ( MGS00_EFFECT_POOL_ATTRIBUTE * )
			part->attributeBuf[ buffer ] ;
		for( pair = 0 ; pair < MGS00_EFFECT_POOL_PAIR_COUNT ; pair++ ){
			if( pair < count ){
				attribute[ 0 ].a = alpha ;
				attribute[ 1 ].a = alpha ;
				attribute[ 0 ].adc = pair == 0 ?
					MGS00_EFFECT_POOL_ADC_RESTART :
					MGS00_EFFECT_POOL_ADC_CONTINUE ;
				attribute[ 1 ].adc = pair == 0 ?
					MGS00_EFFECT_POOL_ADC_RESTART :
					MGS00_EFFECT_POOL_ADC_CONTINUE ;
			}else{
				attribute[ 0 ].adc = MGS00_EFFECT_POOL_ADC_RESTART ;
				attribute[ 1 ].adc = MGS00_EFFECT_POOL_ADC_RESTART ;
			}
			attribute += 2 ;
		}
	}
}

u_long MGS00_NewEffectPool( void )
{
	MGS00_EFFECT_POOL_WORK *work ;
	u_long handle ;

	work = ( MGS00_EFFECT_POOL_WORK * )MEM_Alloc(
		sizeof( MGS00_EFFECT_POOL_WORK ), 2, 0x10 ) ;
	if( work != NULL ) Construct( work ) ;
	if( work == NULL ) return 0 ;
	handle = ACT_CreateNode( &work->actor, MGS00_EFFECT_POOL_ACTOR_KIND,
		MGS00_EFFECT_POOL_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( Build( work ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}
