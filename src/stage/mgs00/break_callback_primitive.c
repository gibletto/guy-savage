#include "../../system/libgv/libgv.h"
#include "../../system/libgcl/libgcl.h"
#include "../../system/libdg/libdg.h"
#include <math.h>

#include "break_callback_primitive.h"

#define MGS00_PRIMITIVE_VERTICES	4
#define MGS00_PRIMITIVE_VERTEX_COUNT	1024
#define MGS00_PRIMITIVE_ACTOR_KIND	4
#define MGS00_PRIMITIVE_ACTOR_PRIORITY	0x80
#define MGS00_PRIMITIVE_MESH_FLAGS	0x000b0005U
#define MGS00_PRIMITIVE_LIVE		0x10000000U
#define MGS00_PRIMITIVE_LIVE_CLEAR	0xefffffffU
#define MGS00_PRIMITIVE_HIDE		0x00003000U
#define MGS00_PRIMITIVE_SHOW		0x0000cfffU
#define MGS00_PRIMITIVE_FIRST_AGE	1
#define MGS00_PRIMITIVE_LAST_AGE	64
#define MGS00_PRIMITIVE_INITIAL_ALPHA	12
#define MGS00_PRIMITIVE_EARLY_AGE	8
#define MGS00_PRIMITIVE_EARLY_ALPHA_RATE	12
#define MGS00_PRIMITIVE_LATE_ALPHA_START	99
#define MGS00_PRIMITIVE_LATE_ALPHA_RATE	1.7678572F
#define MGS00_PRIMITIVE_INITIAL_SCALE	16.0F
#define MGS00_PRIMITIVE_TEX_SCALE	4096.0F
#define MGS00_PRIMITIVE_PACKET_WORD	0x0000008000000044ULL
#define MGS00_PRIMITIVE_DEFAULT_COLOR	0x00a0a0a0U
#define MGS00_PRIMITIVE_PI		3.1415927F
#define MGS00_PRIMITIVE_HALF_PI		1.5707964F
#define MGS00_PRIMITIVE_ANGLE_STEP	0.00390625F

static void Act( void *actorContext ) ;
static void Die( void *actorContext, u_long flags ) ;

static ACT_VTABLE const PrimitiveVtable = {
	.destroy = Die,
	.update = Act
} ;

static void PrimitiveConstruct( MGS00_PRIMITIVE_WORK *work )

{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &PrimitiveVtable ;
	work->part = NULL ;
}

static u_long *primitive_handle( void )
{
	static u_long handle ;
	return &handle ;
}

void MGS00_ResetBreakPrimitiveData( void )
{
	*primitive_handle() = 0 ;
}

MGS00_PRIMITIVE_WORK *MGS00_GetBreakPrimitive( void )
{
	return ( MGS00_PRIMITIVE_WORK * )ACT_ResolveHandle( *primitive_handle() ) ;
}

static int mesh_buffer_index( GS_MESH_PART *part )
{
	return ( int )part->bufferClock ;
}

static void set_mesh_buffer_index( GS_MESH_PART *part, int index )
{
	part->bufferClock = ( u_int )index ;
}

static int primitive_round( float value )
{
	return ( int )lrintf( value ) ;
}

static float primitive_sine_polynomial( float value )
{
	float value2 ;
	float value3 ;
	float value5 ;
	float value7 ;
	float value9 ;
	float result ;

	value2 = value * value ;
	value3 = value * value2 ;
	value5 = value3 * value2 ;
	value7 = value5 * value2 ;
	value9 = value7 * value2 ;
	result = value + value3 * -0.16666657F ;
	result += value5 * 0.0083330255F ;
	result += value7 * -0.00019807414F ;
	result += value9 * 2.601887E-06F ;
	return result ;
}

static float primitive_sine( float angle )
{
	union {
		float value ;
		u_int bits ;
	} input ;
	float value ;

	input.value = angle ;
	value = angle ;
	if( ( input.bits & 0x7fffffffU ) > 0x3fc90fdbU ){
		if( ( input.bits & 0x80000000U ) != 0 ){
			input.bits &= 0x7fffffffU ;
			value = input.value - MGS00_PRIMITIVE_PI ;
		}else{
			value = MGS00_PRIMITIVE_PI - angle ;
		}
	}
	return primitive_sine_polynomial( value ) ;
}

static float primitive_cosine( float angle )
{
	union {
		float value ;
		u_int bits ;
	} input ;

	input.value = angle ;
	if( ( input.bits & 0x80000000U ) != 0 ){
		return primitive_sine_polynomial(
			MGS00_PRIMITIVE_HALF_PI + angle ) ;
	}
	return primitive_sine_polynomial(
		MGS00_PRIMITIVE_HALF_PI - angle ) ;
}

static int wrapped_phase( int phase )
{
	if( phase >= MGS00_PRIMITIVE_SLOT_COUNT ){
		phase -= MGS00_PRIMITIVE_SLOT_COUNT ;
	}
	return phase ;
}

static void initialize_slot_attributes( MGS00_PRIMITIVE_ATTRIBUTE *attribute,
	u_int state, float const wave[ MGS00_PRIMITIVE_SLOT_COUNT ][ 2 ] )

{
	int phase ;
	int alpha ;
	int vertex ;

	phase = ( int )( ( state >> 16 ) + state ) & 0xff ;
	for( vertex = 0 ; vertex < MGS00_PRIMITIVE_VERTICES ; vertex++ ){
		phase = wrapped_phase( phase ) ;
		alpha = MGS00_PRIMITIVE_INITIAL_ALPHA - vertex ;
		attribute->a = ( short )( alpha < 0 ? 0 : alpha ) ;
		if( ( vertex & 1 ) != 0 ){
			attribute->scaleX = ( short )primitive_round(
				wave[ 255 - phase ][ 0 ] *
				MGS00_PRIMITIVE_INITIAL_SCALE ) ;
			attribute->scaleY = ( short )primitive_round(
				wave[ 255 - phase ][ 1 ] *
				MGS00_PRIMITIVE_INITIAL_SCALE ) ;
		}else{
			attribute->scaleX = ( short )primitive_round(
				wave[ phase ][ 0 ] *
				MGS00_PRIMITIVE_INITIAL_SCALE ) ;
			attribute->scaleY = ( short )primitive_round(
				wave[ phase ][ 1 ] *
				MGS00_PRIMITIVE_INITIAL_SCALE ) ;
		}
		attribute++ ;
	}
}

static void advance_slot( FVECTOR *current, FVECTOR const *previous,
	MGS00_PRIMITIVE_ATTRIBUTE *attribute, u_int state,
	float const wave[ MGS00_PRIMITIVE_SLOT_COUNT ][ 2 ] )

{
	FVECTOR delta ;
	float scale ;
	int phase ;
	int alphaBase ;
	int alpha ;
	int age ;
	int vertex ;

	age = ( int )( state & 0xffffU ) ;
	phase = ( int )( ( state >> 16 ) + state ) & 0xff ;
	scale = ( ( float )( age - 1 ) * MGS00_PRIMITIVE_INITIAL_SCALE ) +
		MGS00_PRIMITIVE_INITIAL_SCALE ;
	if( age < MGS00_PRIMITIVE_EARLY_AGE ){
		alphaBase = age * MGS00_PRIMITIVE_EARLY_ALPHA_RATE ;
	}else{
		alphaBase = MGS00_PRIMITIVE_LATE_ALPHA_START - primitive_round(
			( float )( age - MGS00_PRIMITIVE_EARLY_AGE ) *
			MGS00_PRIMITIVE_LATE_ALPHA_RATE ) ;
	}

	for( vertex = 0 ; vertex < MGS00_PRIMITIVE_VERTICES ; vertex++ ){
		phase = wrapped_phase( phase ) ;
		delta.vx = previous->vx - current->vx ;
		delta.vy = previous->vy - current->vy ;
		delta.vz = previous->vz - current->vz ;
		delta.vw = previous->vw - current->vw ;
		current->vx = previous->vx + delta.vx ;
		current->vy = previous->vy + delta.vy ;
		current->vz = previous->vz + delta.vz ;
		current->vw = previous->vw + delta.vw ;
		alpha = alphaBase - vertex ;
		attribute->a = ( short )( alpha < 0 ? 0 : alpha ) ;
		if( ( vertex & 1 ) != 0 ){
			attribute->scaleX = ( short )primitive_round(
				wave[ 255 - phase ][ 0 ] * scale ) ;
			attribute->scaleY = ( short )primitive_round(
				wave[ 255 - phase ][ 1 ] * scale ) ;
		}else{
			attribute->scaleX = ( short )primitive_round(
				wave[ phase ][ 0 ] * scale ) ;
			attribute->scaleY = ( short )primitive_round(
				wave[ phase ][ 1 ] * scale ) ;
		}
		current++ ;
		previous++ ;
		attribute++ ;
	}
}

static void Act( void *actorContext )
{
	MGS00_PRIMITIVE_WORK *work = actorContext ;

	GS_MESH_ROW *current ;
	GS_MESH_ROW *previous ;
	u_int state ;
	int buffer ;
	int age ;
	int slot ;

	buffer = 1 - mesh_buffer_index( work->part ) ;
	set_mesh_buffer_index( work->part, buffer ) ;
	for( slot = 0 ; slot < MGS00_PRIMITIVE_SLOT_COUNT ; slot++ ){
		current = &work->part->row[ buffer ][ slot ] ;
		previous = &work->part->row[ 1 - buffer ][ slot ] ;
		state = work->slot[ slot ] ;
		if( ( state & MGS00_PRIMITIVE_LIVE ) == 0 ){
			current->flags |= MGS00_PRIMITIVE_HIDE ;
			continue ;
		}

		state++ ;
		age = ( int )( state & 0xffffU ) ;
		current->flags &= MGS00_PRIMITIVE_SHOW ;
		if( age == MGS00_PRIMITIVE_FIRST_AGE ){
			initialize_slot_attributes(
				( MGS00_PRIMITIVE_ATTRIBUTE * )current->attributeStream,
				state, work->wave ) ;
		}else if( age == MGS00_PRIMITIVE_LAST_AGE ){
			state &= MGS00_PRIMITIVE_LIVE_CLEAR ;
		}else{
			advance_slot( ( FVECTOR * )current->vertexStream,
				( FVECTOR const * )previous->vertexStream,
				( MGS00_PRIMITIVE_ATTRIBUTE * )current->attributeStream,
				state, work->wave ) ;
		}
		work->slot[ slot ] = state ;
	}
}

static void release_mesh( MGS00_PRIMITIVE_WORK *work )
{
	if( work->part != NULL ){
		TEX_ReleaseTexturePage( work->part ) ;
		GS_FreeMeshPart( work->part ) ;
	}
	*primitive_handle() = 0 ;
}

static void initialize_mesh_streams( GS_MESH_PART *part,
	DG_TEX const *texture, u_int color )
{
	FVECTOR *vertex0 ;
	FVECTOR *vertex1 ;
	MGS00_PRIMITIVE_ATTRIBUTE *attribute0 ;
	MGS00_PRIMITIVE_ATTRIBUTE *attribute1 ;
	short u0, v0, u1, v1 ;
	int vertex ;

	u0 = ( short )primitive_round(
		texture->u_offset * MGS00_PRIMITIVE_TEX_SCALE ) ;
	v0 = ( short )primitive_round(
		texture->v_offset * MGS00_PRIMITIVE_TEX_SCALE ) ;
	u1 = ( short )primitive_round(
		( texture->u_scale + texture->u_offset ) *
		MGS00_PRIMITIVE_TEX_SCALE ) ;
	v1 = ( short )primitive_round(
		( texture->v_scale + texture->v_offset ) *
		MGS00_PRIMITIVE_TEX_SCALE ) ;
	vertex0 = part->vertexBuf[ 0 ] ;
	vertex1 = part->vertexBuf[ 1 ] ;
	attribute0 = ( MGS00_PRIMITIVE_ATTRIBUTE * )part->attributeBuf[ 0 ] ;
	attribute1 = ( MGS00_PRIMITIVE_ATTRIBUTE * )part->attributeBuf[ 1 ] ;
	for( vertex = 0 ; vertex < MGS00_PRIMITIVE_VERTEX_COUNT ; vertex++ ){
		vertex0[ vertex ].vx = 0.0F ;
		vertex0[ vertex ].vy = 0.0F ;
		vertex0[ vertex ].vz = 0.0F ;
		vertex0[ vertex ].vw = 0.0F ;
		vertex1[ vertex ] = vertex0[ vertex ] ;
		attribute0[ vertex ].r = ( short )( color & 0xffU ) ;
		attribute0[ vertex ].g =
			( short )( ( color >> 8 ) & 0xffU ) ;
		attribute0[ vertex ].b =
			( short )( ( color >> 16 ) & 0xffU ) ;
		attribute0[ vertex ].a =
			( short )( ( color >> 24 ) & 0xffU ) ;
		attribute0[ vertex ].u0 = u0 ;
		attribute0[ vertex ].v0 = v0 ;
		attribute0[ vertex ].q0 = 4096 ;
		attribute0[ vertex ].adc0 = -28673 ;
		attribute0[ vertex ].scaleX = 0 ;
		attribute0[ vertex ].scaleY = 0 ;
		attribute0[ vertex ].u1 = u1 ;
		attribute0[ vertex ].v1 = v1 ;
		attribute0[ vertex ].q1 = 4096 ;
		attribute0[ vertex ].adc1 = 4095 ;
		attribute1[ vertex ] = attribute0[ vertex ] ;
	}
}

static int initialize( MGS00_PRIMITIVE_WORK *work,
	u_int color )
{
	DG_TEX *texture ;
	float angle ;
	int slot ;

	work->part = NULL ;
	work->defaultColor = color ;
	texture = DG_GetTexture( STR_Strcode(
		( u_char const * )"fog_gas01_alp" ) ) ;
	work->part = GS_CreateMeshPart( MGS00_PRIMITIVE_MESH_FLAGS,
		MGS00_PRIMITIVE_SLOT_COUNT, MGS00_PRIMITIVE_VERTICES ) ;
	if( work->part != NULL ){
		TEX_AcquireTexturePage( work->part, 0 ) ;
	}
	if( work->part == NULL ){
		DBG_Printf( "ERR!! MAKE PRIM!!<eft_put_dustsmoke.cc>\n" ) ;
		return -1 ;
	}
	TEX_BindMeshTexture( work->part, texture ) ;
	work->part->texture.alpha.data = MGS00_PRIMITIVE_PACKET_WORD ;
	initialize_mesh_streams( work->part, texture, color ) ;

	for( slot = 0 ; slot < MGS00_PRIMITIVE_SLOT_COUNT ; slot++ ){
		work->slot[ slot ] = 0 ;
	}
	for( slot = 0 ; slot < MGS00_PRIMITIVE_SLOT_COUNT ; slot++ ){
		angle = ( float )slot * ( 2.0F * MGS00_PRIMITIVE_PI ) *
			MGS00_PRIMITIVE_ANGLE_STEP - MGS00_PRIMITIVE_PI ;
		work->wave[ slot ][ 0 ] = primitive_sine( angle ) ;
		work->wave[ slot ][ 1 ] = primitive_cosine( angle ) ;
	}
	return 0 ;
}

u_long MGS00_NewBreakPrimitive( void )
{
	MGS00_PRIMITIVE_WORK *work ;
	u_long handle ;
	u_int color ;

	color = MGS00_PRIMITIVE_DEFAULT_COLOR ;
	if( GCL_GetOption( 'c' ) != NULL ){
		color = ( u_int )GCL_GetNextInt() & 0xffU ;
		color |= ( ( u_int )GCL_GetNextInt() & 0xffU ) << 8 ;
		color |= ( ( u_int )GCL_GetNextInt() & 0xffU ) << 16 ;
	}
	work = ( MGS00_PRIMITIVE_WORK * )MEM_Alloc(
		sizeof( MGS00_PRIMITIVE_WORK ), 2, 0x10 ) ;
	if( work != NULL ){
		PrimitiveConstruct( work ) ;
	}
	if( work == NULL ){
		*primitive_handle() = 0 ;
		return 0 ;
	}
	handle = ACT_CreateNode( &work->actor, MGS00_PRIMITIVE_ACTOR_KIND,
		MGS00_PRIMITIVE_ACTOR_PRIORITY, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		*primitive_handle() = 0 ;
		return 0 ;
	}
	if( initialize( work, color ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		handle = 0 ;
	}
	*primitive_handle() = handle ;
	return *primitive_handle() ;
}

static void Die( void *actorContext,
	u_long flags )
{
	MGS00_PRIMITIVE_WORK *work = actorContext ;

	work->actor.vtable = &PrimitiveVtable ;
	release_mesh( work ) ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( work ) ;
	}
}
