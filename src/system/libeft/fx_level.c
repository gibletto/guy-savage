#include "mgs_type.h"
#include "libeft.h"

typedef struct _FX_LEVEL {
	FX_LEVELNODE head ;
	FX_LEVELNODE *cursor ;
	FX_LEVELNODE detached ;
} FX_LEVEL ;

static FX_LEVEL levels[ 4 ] ;

void FX_ResetLevels( void )
{
	s32	i;

	for( i = 0 ; i < 4 ; i++ ){
		levels[ i ].head.next = NULL;
		levels[ i ].cursor = NULL;
	}
}

void FX_SelectLevelCursor( s32 level )
{
	if( ( u_int )level < NELEMS( levels ) ){
		levels[ level ].cursor = &levels[ level ].head;
	}
}

FX_LEVELNODE *FX_AdvanceLevelCursor( s32 level )
{
	FX_LEVELNODE	*node;

	if( ( u_int )level >= NELEMS( levels ) ) return NULL;
	node = levels[ level ].cursor;
	if( node == NULL ) return NULL;
	levels[ level ].cursor = node->next;
	return levels[ level ].cursor;
}

void FX_LevelNodeInit( FX_LEVELNODE *node )
{
	node->next  = NULL;
	node->level = 0xffffffff;
	node->owner = NULL;
}

void FX_LevelNodeInitOwner( FX_LEVELNODE *node, FX_OBJTAG *owner )
{
	node->next  = NULL;
	node->level = 0xffffffff;
	node->owner = owner;
}

void FX_LevelNodeLink( FX_LEVELNODE *node, u32 level )
{
	if( level < 4 ){
		node->next = levels[ level ].head.next;
		levels[ level ].head.next = node;
		node->level = level;
	}
}

void FX_LevelNodeUnlink( FX_LEVELNODE *node )
{
	FX_LEVELNODE	*walk;
	FX_LEVELNODE	*trail;

	if( node->level < 4 ){
		FX_SelectLevelCursor( node->level );
		walk = &levels[ node->level ].head;
		do {
			trail = walk;
			walk = FX_AdvanceLevelCursor( node->level );
			if( walk == NULL ) return;
		} while( walk != node );
		trail->next = node->next;
		/* Keep the continuation without retaining the removed node. */
		levels[ node->level ].detached.next = node->next;
		levels[ node->level ].cursor = &levels[ node->level ].detached;
	}
}

void FX_LevelListsRegister( s32 mode, s64 magic )
{
	u_int i;

	if( magic == 0xffff ){
		if( mode == 1 ){
			for( i = 0 ; i < NELEMS( levels ) ; i++ ){
				FX_LevelNodeInit( &levels[ i ].head );
			}
		}
	}
}

void FX_LevelListsAdd( void )
{
	FX_LevelListsRegister( 1, 0xffff );
}

void FX_LevelListsRemove( void )
{
	FX_LevelListsRegister( 0, 0xffff );
}
