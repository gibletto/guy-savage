#include "mgs_type.h"
#include "camera.h"

#include <string.h>

#define CAM_LIST_HEAD_CANARY	0x7961
#define CAM_LIST_TAIL_CANARY	( short )0x869f

void CAM_InitDrawList( CAM_LIST *list )
{
	memset( list, 0, sizeof( CAM_LIST ) );

	list->reserved00 = 0;
	list->count = 0;

	list->head.prev = NULL;
	list->head.next = &list->tail;
	list->head.priority = CAM_LIST_HEAD_CANARY;

	list->tail.prev = &list->head;
	list->tail.next = NULL;
	list->tail.priority = CAM_LIST_TAIL_CANARY;
}

void CAM_ClearDrawList( CAM_LIST *list )
{
	CAM_NODE_LINK	*node;
	CAM_NODE_LINK	*last;
	int				count;

	count = list->count;

	if( count != 0 ){
		list->count = 0;
		last = &list->head;
		node = list->head.next;

		for( ; count > 0; count-- ){
			if( ( node->flags & CAM_NODE_F_KEEPALIVE ) == 0 ){
				node->flags &= ~CAM_NODE_F_LINKED;
			}
			else{
				last->next = node;
				node->prev = last;
				list->count++;
				last = node;
			}
			node = node->next;
		}

		last->next = &list->tail;
		list->tail.prev = last;
	}
}

void CAM_ListInsert( CAM_LIST *list, CAM_NODE_LINK *node )
{
	CAM_NODE_LINK	*last;

	if( node != NULL ){
		last = list->tail.prev;

		last->next = node;
		node->prev = last;
		node->next = &list->tail;
		list->tail.prev = node;

		node->flags |= CAM_NODE_F_LINKED;
		list->count++;
	}
}

void CAM_ListInsertSorted( CAM_LIST *list, CAM_NODE_LINK *node )
{
	CAM_NODE_LINK	*next;
	CAM_NODE_LINK	*prev;

	if( node != NULL ){
		next = list->head.next;
		while( next != &list->tail && next->priority <= node->priority ){
			next = next->next;
		}
		prev = next->prev;

		prev->next = node;
		node->prev = prev;
		next->prev = node;
		node->next = next;

		node->flags |= CAM_NODE_F_LINKED;
		list->count++;
	}
}

void CAM_ListInsertAfter( CAM_LIST *list, CAM_NODE_LINK *node,
	CAM_NODE_LINK *anchor )
{
	CAM_NODE_LINK *next ;

	if( node == NULL ) return ;
	next = anchor->next ;
	node->prev = anchor ;
	node->next = next ;
	anchor->next = node ;
	next->prev = node ;
	node->flags |= CAM_NODE_F_LINKED ;
	list->count++ ;
}

void CAM_ListInsertBefore( CAM_LIST *list, CAM_NODE_LINK *node,
	CAM_NODE_LINK *anchor )
{
	CAM_NODE_LINK *previous ;

	if( node == NULL ) return ;
	previous = anchor->prev ;
	anchor->prev = node ;
	node->next = anchor ;
	node->prev = previous ;
	previous->next = node ;
	node->flags |= CAM_NODE_F_LINKED ;
	list->count++ ;
}

void CAM_ListRemove( CAM_LIST *list, CAM_NODE_LINK *node )
{
	CAM_NODE_LINK	*prev;
	CAM_NODE_LINK	*next;

	if( ( node != NULL ) && ( ( node->flags & CAM_NODE_F_LINKED ) != 0 ) ){
		next = node->next;
		prev = node->prev;

		prev->next = next;
		next->prev = prev;

		node->flags &= ~CAM_NODE_F_LINKED;
		list->count--;
	}
}

CAM_NODE_LINK *CAM_ListFind( CAM_LIST *list, CAM_NODE_LINK *node )
{
	CAM_NODE_LINK	*current ;

	current = list->head.next ;
	while( current->next != NULL ){
		if( current == node ){
			return current ;
		}
		current = current->next ;
	}
	return NULL ;
}
