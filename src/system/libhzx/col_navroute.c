#include "mgs_type.h"
#include "libhzx.h"

#include <stdint.h>
#include <stdlib.h>

#define COL_HEAVY_PENALTY	16000.0f

typedef struct {
	COL_LEAFNODE *leaf;
	float best;
	int next;
	int queued;
} COL_ROUTE_ENTRY;

typedef struct {
	COL_LEAFNODE **nodes;
	COL_LEAFNODE **seen;
	size_t count;
	size_t capacity;
} COL_ROUTE_TREE;

struct _COL_ROUTE_PLAN {
	COL_ROUTE_ENTRY *entries;
	int n_polys;
};

static size_t route_hash( COL_LEAFNODE const *node, size_t capacity )
{
	uintptr_t bits = ( uintptr_t )node;
	return ( ( bits >> 4 ) ^ ( bits >> 13 ) ) & ( capacity * 2 - 1 );
}

static int route_add_tree_node( COL_ROUTE_TREE *tree, COL_LEAFNODE *node )
{
	size_t slot, i;
	if( tree->count == tree->capacity ){
		COL_LEAFNODE **nodes, **seen;
		size_t capacity = tree->capacity ? tree->capacity * 2 : 16;
		if( capacity < tree->capacity || capacity > SIZE_MAX / ( 2 * sizeof *seen ) ) return 0;
		nodes = realloc( tree->nodes, capacity * sizeof *nodes );
		if( nodes == NULL ) return 0;
		tree->nodes = nodes;
		seen = calloc( capacity * 2, sizeof *seen );
		if( seen == NULL ) return 0;
		for( i = 0; i < tree->count; i++ ){
			slot = route_hash( nodes[i], capacity );
			while( seen[slot] != NULL ) slot = ( slot + 1 ) & ( capacity * 2 - 1 );
			seen[slot] = nodes[i];
		}
		free( tree->seen );
		tree->seen = seen;
		tree->capacity = capacity;
	}
	slot = route_hash( node, tree->capacity );
	while( tree->seen[slot] != NULL ){
		if( tree->seen[slot] == node ) return 0;
		slot = ( slot + 1 ) & ( tree->capacity * 2 - 1 );
	}
	tree->seen[slot] = node;
	tree->nodes[tree->count++] = node;
	return 1;
}

/* All allocations and graph validation precede the first distance-table write. */
static COL_ROUTE_ENTRY *route_prepare( COL_NAVREGION *owner )
{
	COL_ROUTE_TREE tree = { 0 };
	COL_ROUTE_ENTRY *entries = NULL;
	size_t cursor;
	int i, leaves = 0, valid = 0;
	if( owner == NULL || owner->n_polys <= 0 || owner->n_polys > 32768 || owner->poly_tree == NULL ) return NULL;
	entries = calloc( ( size_t )owner->n_polys, sizeof *entries );
	if( entries == NULL || !route_add_tree_node( &tree, owner->poly_tree ) ) goto done;
	for( cursor = 0; cursor < tree.count; cursor++ ){
		COL_LEAFNODE *leaf = tree.nodes[cursor];
		if( leaf->plane == NULL ){
			if( leaf->owner != owner || leaf->key < 0 || leaf->key >= owner->n_polys ||
				entries[leaf->key].leaf != NULL || leaf->n_edges < 0 ||
				( leaf->n_edges != 0 && leaf->edges == NULL ) ) goto done;
			entries[leaf->key].leaf = leaf;
			leaves++;
		}
		if( leaf->left != NULL && !route_add_tree_node( &tree, leaf->left ) ) goto done;
		if( leaf->right != NULL && !route_add_tree_node( &tree, leaf->right ) ) goto done;
	}
	if( leaves != owner->n_polys ) goto done;
	for( i = 0; i < owner->n_polys; i++ ){
		COL_LEAFNODE *leaf = entries[i].leaf;
		int j;
		for( j = 0; j < leaf->n_edges; j++ ){
			COL_LEAFEDGE *edge = &leaf->edges[j];
			COL_LEAFNODE *peer = edge->neighbour;
			size_t slot;
			int cost;
			if( peer == NULL ) goto done;
			slot = route_hash( peer, tree.capacity );
			while( tree.seen[slot] != peer ){
				if( tree.seen[slot] == NULL ) goto done;
				slot = ( slot + 1 ) & ( tree.capacity * 2 - 1 );
			}
			if( peer->plane != NULL || peer->owner != owner || peer->key < 0 ||
				peer->key >= owner->n_polys || entries[peer->key].leaf != peer ) goto done;
			cost = edge->dist;
			if( ( leaf->flags | peer->flags ) & COL_LEAF_HEAVY ) cost += ( int )COL_HEAVY_PENALTY;
			if( cost < 0 ) goto done;
		}
	}
	valid = 1;
done:
	free( tree.nodes );
	free( tree.seen );
	if( !valid ){
		free( entries );
		entries = NULL;
	}
	return entries;
}

int COL_TriangularNumber( u_int n )
{
	int	total ;

	total = n * ( ( (int)n + 1 ) / 2 ) ;
	if( ( n & 1 ) == 0 ){
		total += (int)n / 2 ;
	}
	return total ;
}

float *COL_GetPairRowPtr( float *base, int row, int n )
{
	int	total ;
	int	skip ;

	total = COL_TriangularNumber( n - 1 ) ;
	skip  = COL_TriangularNumber( ( n - 1 ) - row ) ;
	return base + ( total - skip ) ;
}

int COL_PairCount( int n )
{
	return n * ( ( n - 1 ) / 2 ) + n / 2 ;
}

float COL_GetPolyPairValue( COL_LEAFNODE *polyA, COL_LEAFNODE *polyB )
{
	COL_NAVREGION	*owner ;
	float			*row ;
	int				diff ;

	if( polyA == polyB ){
		return 0.0f ;
	}

	owner = polyA->owner ;
	if( polyA->key < polyB->key ){
		row  = COL_GetPairRowPtr( owner->dist_table, polyA->key, owner->n_polys ) ;
		diff = polyB->key - polyA->key ;
	}else{
		row  = COL_GetPairRowPtr( owner->dist_table, polyB->key, owner->n_polys ) ;
		diff = polyA->key - polyB->key ;
	}
	return row[ diff - 1 ] ;
}

COL_LEAFNODE *COL_FindLeafNode( COL_LEAFNODE *node, short key )
{
	COL_LEAFNODE	*found ;

	if( node == NULL ) return NULL ;
	if( node->plane == NULL && node->key == key ){
		return node ;
	}
	if( node->left != NULL ){
		found = COL_FindLeafNode( node->left, key ) ;
		if( found != NULL ) return found ;
	}
	if( node->right != NULL ){
		found = COL_FindLeafNode( node->right, key ) ;
		if( found != NULL ) return found ;
	}
	return NULL ;
}

COL_LEAFNODE *COL_FindLeafNodeWrapper( COL_LEAFNODE *node, short key )
{
	return COL_FindLeafNode( node, key ) ;
}

static void route_build( COL_ROUTE_ENTRY *entries, int ownKey, int n_polys, float *table )
{
	int i, head = ownKey, tail = ownKey;
	float *row = COL_GetPairRowPtr( table, ownKey, n_polys );
	for( i = 0; i < n_polys; i++ ){
		entries[i].best = -1.0f;
		entries[i].next = -1;
		entries[i].queued = 0;
	}
	entries[ownKey].best = 0.0f;
	entries[ownKey].queued = 1;
	while( head != -1 ){
		COL_ROUTE_ENTRY *entry = &entries[head];
		COL_LEAFNODE *leaf = entry->leaf;
		float fromDist = entry->best;
		int j;
		head = entry->next;
		if( head == -1 ) tail = -1;
		entry->queued = 0;
		for( j = 0; j < leaf->n_edges; j++ ){
			COL_LEAFEDGE *edge = &leaf->edges[j];
			COL_LEAFNODE *peer;
			COL_ROUTE_ENTRY *target;
			float dist, *cell;
			int peerKey;
			if( edge->flags & COL_EDGE_DISABLED ) continue;
			peer = edge->neighbour;
			peerKey = peer->key;
			dist = ( float )edge->dist + fromDist;
			if( ( leaf->flags | peer->flags ) & COL_LEAF_HEAVY ) dist += COL_HEAVY_PENALTY;
			if( peerKey == ownKey ) continue;
			if( ownKey < peerKey ) cell = row + ( peerKey - ownKey - 1 );
			else cell = COL_GetPairRowPtr( table, peerKey, n_polys ) + ( ownKey - peerKey - 1 );
			if( *cell >= 0.0f && *cell < dist ) continue;
			target = &entries[peerKey];
			/* Equal pre-existing table values still propagate on the first visit from this source. */
			if( target->best >= 0.0f && target->best <= dist ) continue;
			*cell = dist;
			target->best = dist;
			if( !target->queued ){
				target->queued = 1;
				target->next = -1;
				if( tail == -1 ) head = peerKey;
				else entries[tail].next = peerKey;
				tail = peerKey;
			}
		}
	}
}

void COL_BuildPolyDistanceTable( COL_LEAFNODE *node, float *table )
{
	COL_ROUTE_PLAN *plan;
	COL_NAVREGION *owner;
	if( node == NULL || table == NULL || node->owner == NULL ) return;
	owner = node->owner;
	if( node->plane != NULL || node->key < 0 || node->key >= owner->n_polys ) return;
	plan = COL_PrepareRoute( owner );
	if( plan == NULL ) return;
	if( plan->entries[node->key].leaf == node ) route_build( plan->entries, node->key, plan->n_polys, table );
	COL_FreeRoute( plan );
}

COL_ROUTE_PLAN *COL_PrepareRoute( COL_NAVREGION *node )
{
	COL_ROUTE_PLAN *plan;
	if( node == NULL || node->n_polys < 0 || node->n_polys > 32768 ) return NULL;
	plan = malloc( sizeof *plan );
	if( plan == NULL ) return NULL;
	plan->n_polys = node->n_polys;
	plan->entries = node->n_polys ? route_prepare( node ) : NULL;
	if( node->n_polys != 0 && plan->entries == NULL ){
		free( plan );
		return NULL;
	}
	return plan;
}

void COL_RebuildPreparedRoute( COL_ROUTE_PLAN *plan, float *table )
{
	int n_pairs, i;
	if( plan == NULL || table == NULL ) return;
	n_pairs = COL_PairCount( plan->n_polys );
	for( i = 0; i < n_pairs; i++ ) table[i] = COL_DIST_UNVISITED;
	for( i = 0; i < plan->n_polys; i++ ){
		if( plan->entries[i].leaf->n_edges != 0 ) route_build( plan->entries, i, plan->n_polys, table );
	}
}

void COL_FreeRoute( COL_ROUTE_PLAN *plan )
{
	if( plan != NULL ){
		free( plan->entries );
		free( plan );
	}
}

void COL_RebuildNodeDistanceTable( COL_NAVREGION *node, float *table )
{
	COL_ROUTE_PLAN *plan;
	if( table == NULL ) return;
	plan = COL_PrepareRoute( node );
	if( plan == NULL ) return;
	COL_RebuildPreparedRoute( plan, table );
	COL_FreeRoute( plan );
}
