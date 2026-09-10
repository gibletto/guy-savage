#include "John_sword_attachment.h"

#include <stddef.h>
#include <string.h>
#include "libmt.h"

typedef struct _MGS00_JOHN_SWORD_ATTACHMENT {
	  ACT_NODE	actor ;
	  AN_MODEL	*sword ;
	  AN_MODEL	*owner ;
	  FMATRIX	*joint ;
	  u_int	reserved4c ;
	  FVECTOR	position ;
	  FVECTOR	rotation ;
	  u_int	*attachment ;
	  u_char	reserved74[ 0x0c ] ;
} MGS00_JOHN_SWORD_ATTACHMENT ;

typedef char mgs00_john_sword_attachment_layout_check[
	sizeof( MGS00_JOHN_SWORD_ATTACHMENT ) == 0x30 + 20 * sizeof( void * ) &&
	offsetof( MGS00_JOHN_SWORD_ATTACHMENT, sword ) == 0x18 + 10 * sizeof( void * ) &&
	offsetof( MGS00_JOHN_SWORD_ATTACHMENT, position ) == 0x10 + 16 * sizeof( void * ) &&
	offsetof( MGS00_JOHN_SWORD_ATTACHMENT, attachment ) == 0x30 + 16 * sizeof( void * ) ? 1 : -1 ] ;


static void john_sword_attachment_act( void *object ) ;
static void john_sword_attachment_die( void *object,
	u_long flags ) ;

static ACT_VTABLE const JohnSwordAttachmentVtable = {
	.destroy = john_sword_attachment_die,
	.update = john_sword_attachment_act
} ;

static void john_sword_attachment_construct(
	MGS00_JOHN_SWORD_ATTACHMENT *work )
{
	ACT_InitNodeBase( &work->actor ) ;
	work->actor.vtable = &JohnSwordAttachmentVtable ;
}

static void john_sword_unit_matrix( FMATRIX *matrix )
{
	memset( matrix, 0, sizeof( *matrix ) ) ;
	matrix->m[ 0 ][ 0 ] = 1.0F ;
	matrix->m[ 1 ][ 1 ] = 1.0F ;
	matrix->m[ 2 ][ 2 ] = 1.0F ;
	matrix->m[ 3 ][ 3 ] = 1.0F ;
}

static void john_sword_mul_matrix( FMATRIX *result,
	FMATRIX const *parent, FMATRIX const *local )
{
	FMATRIX output ;
	int row ;
	int column ;

	for( row = 0 ; row < 4 ; row++ ){
		for( column = 0 ; column < 4 ; column++ ){
			output.m[ row ][ column ] =
				local->m[ row ][ 0 ] * parent->m[ 0 ][ column ] +
				local->m[ row ][ 1 ] * parent->m[ 1 ][ column ] +
				local->m[ row ][ 2 ] * parent->m[ 2 ][ column ] +
				local->m[ row ][ 3 ] * parent->m[ 3 ][ column ] ;
		}
	}
	*result = output ;
}

static void john_sword_attachment_act( void *object )
{
	MGS00_JOHN_SWORD_ATTACHMENT *work = object ;

	FMATRIX local ;

	if( work->owner != NULL && work->attachment != NULL ){
		if( *( int * )work->attachment > 0 ){
			work->sword->createFlags &= ~DG_EVMOBJ_INVISIBLE ;
		}else if( *( int * )work->attachment < 0 ){
			work->sword->createFlags |= DG_EVMOBJ_INVISIBLE ;
		}
	}

	john_sword_unit_matrix( &local ) ;
	MT_RotMatrixZ( &local, &local, work->rotation.vz ) ;
	MT_RotMatrixX( &local, &local, work->rotation.vx ) ;
	MT_RotMatrixY( &local, &local, work->rotation.vy ) ;
	local.row[ 3 ] = work->position ;
	john_sword_mul_matrix( &work->sword->local, work->joint, &local ) ;
	AN_UpdateJointMatrices( work->sword ) ;
}

static int john_sword_attachment_init(
	MGS00_JOHN_SWORD_ATTACHMENT *work, AN_MODEL *sword,
	AN_MODEL *owner, FMATRIX *joint, FVECTOR const *position,
	FVECTOR const *rotation, u_int *attachment )
{
	work->sword = sword ;
	work->owner = owner ;
	work->joint = joint ;
	work->position = *position ;
	work->rotation = *rotation ;
	work->attachment = attachment ;
	return 0 ;
}

u_long MGS00_JohnCreateSwordAttachment( AN_MODEL *sword,
	AN_MODEL *owner, FMATRIX *joint, FVECTOR const *position,
	FVECTOR const *rotation, u_int *attachment, int kind,
	u_int priority )
{
	MGS00_JOHN_SWORD_ATTACHMENT *work ;
	u_long handle ;

	work = MEM_Alloc( sizeof( *work ), 2, 16 ) ;
	if( work != NULL ) john_sword_attachment_construct( work ) ;
	if( work == NULL ) return 0 ;

	handle = ACT_CreateNode( &work->actor, ( u_char )kind,
		( u_char )priority, 0 ) ;
	if( handle == 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	if( john_sword_attachment_init( work, sword, owner, joint,
		position, rotation, attachment ) < 0 ){
		ACT_DestroyNode( &work->actor ) ;
		return 0 ;
	}
	return handle ;
}

static void john_sword_attachment_die( void *object,
	u_long flags )
{
	MGS00_JOHN_SWORD_ATTACHMENT *work = object ;

	work->actor.vtable = &JohnSwordAttachmentVtable ;
	ACT_ReleaseNode( &work->actor, 0 ) ;
	if( ( flags & ACT_RELEASE_FREEMEM ) != 0 &&
		( work->actor.flags & ACT_NODE_STATIC ) == 0 ){
		MEM_Free( work ) ;
	}
}

/* The reaction code used to reach this through a MGS00_PLAYER_BLADE_EFFECT
   cast, whose previous[ 0 ] happened to sit at the same offset on the PS2.
   At 64 bits it lands on position instead, so the sword swings from the
   origin. Only this file knows the layout; keep it that way. */
void MGS00_JohnSwordAttachmentSetRotation( u_long64 handle,
	FVECTOR const *rotation )
{
	MGS00_JOHN_SWORD_ATTACHMENT	*work ;

	work = ( MGS00_JOHN_SWORD_ATTACHMENT * )ACT_ResolveHandle( handle ) ;
	if( work == NULL ) return ;
	work->rotation = *rotation ;
}

void MGS00_AttachModelEffect( u_long64 handle, AN_MODEL *sourceModel,
	AN_MODEL *targetModel, FMATRIX *targetMatrices )

{
	MGS00_JOHN_SWORD_ATTACHMENT	*work ;

	work = ( MGS00_JOHN_SWORD_ATTACHMENT * )ACT_ResolveHandle( handle ) ;
	if( work == 0 ) return ;
	work->joint = targetMatrices ;
	work->sword = sourceModel ;
	work->owner = targetModel ;
}
