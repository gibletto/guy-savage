#include "mgs_type.h"
#include "libhzx.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define COL_REBUILD_INLINE_CAPACITY 8

typedef struct {
    COL_NAVREGION *region;
    COL_ROUTE_PLAN *plan;
} COL_REBUILD_ENTRY;

typedef struct {
    COL_REBUILD_ENTRY local[COL_REBUILD_INLINE_CAPACITY];
    COL_REBUILD_ENTRY *items;
    size_t count;
    size_t capacity;
    int allocation_failed;
} COL_REBUILD_LIST;

static const u_short COL_PolyMaskTable[] = {0, 1, 3, 7, 15, 31, 63};

static void begin_rebuild(COL_REBUILD_LIST *list)
{
    list->items = list->local;
    list->count = 0;
    list->capacity = COL_REBUILD_INLINE_CAPACITY;
    list->allocation_failed = 0;
}

static void queue_rebuild(COL_REBUILD_LIST *list, COL_NAVREGION *region)
{
    size_t i;
    if(list->allocation_failed) return;
    for(i = 0; i < list->count; ++i) {
        if(list->items[i].region == region) return;
    }
    if(list->count == list->capacity) {
        COL_REBUILD_ENTRY *items;
        size_t capacity;
        if(list->capacity > SIZE_MAX / (2 * sizeof *items)) {
            list->allocation_failed = 1;
            return;
        }
        capacity = list->capacity * 2;
        if(list->items == list->local) {
            items = malloc(capacity * sizeof *items);
            if(items != NULL) memcpy(items, list->local, list->count * sizeof *items);
        } else {
            items = realloc(list->items, capacity * sizeof *items);
        }
        if(items == NULL) {
            list->allocation_failed = 1;
            return;
        }
        list->items = items;
        list->capacity = capacity;
    }
    list->items[list->count++] = (COL_REBUILD_ENTRY){region, NULL};
}

static void queue_node(COL_NAVNODE *node, COL_REBUILD_LIST *list)
{
    u_int i;
    for(i = 0; i < node->n_subnodes; ++i)
        queue_rebuild(list, node->subnodes[i]->neighbour->owner);
}

static void set_node_edges(COL_NAVNODE *node, int disabled)
{
    u_int i;
    for(i = 0; i < node->n_subnodes; ++i) {
        if(disabled) node->subnodes[i]->flags |= COL_EDGE_DISABLED;
        else node->subnodes[i]->flags &= ~COL_EDGE_DISABLED;
    }
}

static int prepare_rebuild(COL_REBUILD_LIST *list)
{
    size_t i;
    if(list->allocation_failed) return 0;
    for(i = 0; i < list->count; ++i) {
        list->items[i].plan = COL_PrepareRoute(list->items[i].region);
        if(list->items[i].plan == NULL) return 0;
    }
    return 1;
}

static void free_rebuild(COL_REBUILD_LIST *list)
{
    size_t i;
    for(i = 0; i < list->count; ++i) COL_FreeRoute(list->items[i].plan);
    if(list->items != list->local) free(list->items);
}

static void finish_rebuild(COL_REBUILD_LIST *list)
{
    size_t i;
    for(i = 0; i < list->count; ++i)
        COL_RebuildPreparedRoute(list->items[i].plan, list->items[i].region->dist_table);
    free_rebuild(list);
}

static void visit_polygons(COL_LEVEL_HDR *level, int poly_id, COL_REBUILD_LIST *pending)
{
    int i, j, k;
    for(i = 0; i < level->n_poly_index; ++i) {
        COL_POLY_INDEX *entry = &level->poly_index[i];
        if(entry->poly_id != poly_id) continue;
        for(j = 0; j < entry->count; ++j) {
            COL_NAVNODE *node = entry->nodes[j];
            if(node->n_polys < 0 || node->n_polys > COL_NAV_POLY_CAPACITY) continue;
            for(k = 0; k < node->n_polys; ++k) {
                u_int mask;
                if(node->poly_ids[k] != poly_id) continue;
                mask = node->visited_mask | (1u << k);
                if(pending == NULL) node->visited_mask = mask;
                if(mask == COL_PolyMaskTable[node->n_polys]) {
                    if(pending != NULL) queue_node(node, pending);
                    else set_node_edges(node, 0);
                }
                break;
            }
        }
    }
}

void COL_MarkPolyVisited(int poly_id)
{
    COL_LEVEL_HDR *level = COL_GetCurrentLevelBase();
    COL_REBUILD_LIST list;
    if(level == NULL) return;
    begin_rebuild(&list);
    visit_polygons(level, poly_id, &list);
    if(!prepare_rebuild(&list)) {
        free_rebuild(&list);
        return;
    }
    visit_polygons(level, poly_id, NULL);
    finish_rebuild(&list);
}

void COL_CheckNodeOverflow(void)
{
    COL_LEVEL_HDR *level = COL_GetCurrentLevelBase();
    COL_REBUILD_LIST list;
    int i;
    if(level == NULL) return;
    begin_rebuild(&list);
    for(i = 0; i < level->n_navnodes; ++i) {
        COL_NAVNODE *node = &level->navnodes[i];
        if(node->n_polys < 0 || node->n_polys > COL_NAV_POLY_CAPACITY) continue;
        if(node->visited_mask == COL_PolyMaskTable[node->n_polys])
            queue_node(node, &list);
    }
    if(!prepare_rebuild(&list)) {
        free_rebuild(&list);
        return;
    }
    for(i = 0; i < level->n_navnodes; ++i) {
        COL_NAVNODE *node = &level->navnodes[i];
        if(node->n_polys < 0 || node->n_polys > COL_NAV_POLY_CAPACITY) continue;
        if(node->visited_mask == COL_PolyMaskTable[node->n_polys]) {
            set_node_edges(node, 1);
            node->visited_mask = 0;
        }
    }
    finish_rebuild(&list);
}

#define COL_HBAND_Y_RANGE	1000.0f

COL_LEAFNODE *COL_FindHeightLeaf( const float *pos )
{
	COL_LEVEL_HDR	*level ;
	COL_HEIGHTBAND	*bands ;
	COL_NAVREGION	*node ;
	COL_LEAFNODE	*bsp ;
	COL_HBAND_PLANE	*plane ;
	float			height ;
	int				n_bands ;
	int				band ;
	int				startBand ;
	int				i ;

	level = COL_GetCurrentLevelBase() ;
	if( level == NULL || pos == NULL || level->n_heightbands < 1 ) return NULL ;
	n_bands = level->n_heightbands ;
	bands = level->heightbands ;

	if( pos[ 1 ] - bands[ 0 ].min_y < COL_HBAND_Y_RANGE ){
		startBand = 0 ;
	}else{
		for( startBand = 1 ; startBand < n_bands ; startBand ++ ){
			if( pos[ 1 ] - bands[ startBand ].min_y < COL_HBAND_Y_RANGE ) break ;
		}
		if( startBand == n_bands ) startBand = n_bands - 1 ;
	}

	band = startBand ;
	for( ;; ){
		node = bands[ band ].nodes ;
		for( i = 0 ; i < bands[ band ].n_nodes ; i ++, node ++ ){
			if( node->min_x <= pos[ 0 ] && pos[ 0 ] < node->max_x &&
				node->min_z  <= pos[ 2 ] && pos[ 2 ] < node->max_z ) break ;
		}

		if( i != bands[ band ].n_nodes ){
			bsp = node->poly_tree ;
			if( bsp != NULL ){
				plane = bsp->plane ;
				while( plane != NULL ){
					height = plane->grad_x * ( pos[ 0 ] - plane->point_x )
						   + plane->grad_y * 0.0f
						   + plane->grad_z * ( pos[ 2 ] - plane->point_z ) ;
					if( height == 0.0f )      bsp = ( bsp->left != NULL ) ? bsp->left : bsp->right ;
					else if( height > 0.0f )  bsp = bsp->left ;
					else                      bsp = bsp->right ;
					if( bsp == NULL ) break ;
					plane = bsp->plane ;
				}

				if( bsp != NULL ) return bsp ;
			}
		}

		band -- ;
		if( band < 0 ) return NULL ;
		if( band < startBand - 2 ) return NULL ;
	}
}
