#include "mgs_type.h"
#include "libhzx.h"
#include "hz2_data.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "../libdg/libdg.h"
#include "../libgv/libgv.h"
#include "../libfs/loader_types.h"

#define HZD_DATA_POLYGON 0x80000000U
#define HZD_DATA_VISITED 0x40000000U

struct _HZD_NODE_RESOURCE {
    u_int references;
    u_int count;
    const void *source;
    u_int sourceSize;
    HZD_PLANE *nodes;
};

typedef struct {
    uint32_t *owners;
    uint32_t *order;
    uint32_t *pending;
    size_t capacity;
    size_t pendingCount;
    size_t count;
} HZD_NODE_PLAN;

static int NodeDataSpan(uint32_t offset, size_t count, size_t stride, size_t size)
{
    return offset % 16 == 0 && offset <= size && count <= (size - offset) / stride;
}

static int NodeDataClaim(HZD_NODE_PLAN *plan, uint32_t offset, size_t slots, uint32_t type)
{
    size_t first = offset / 16, i;
    uint32_t owner = type | (uint32_t)(first + 1);
    for (i = first; i < first + slots; ++i) {
        if (plan->owners[i] && (plan->owners[i] & ~HZD_DATA_VISITED) != owner) return 0;
    }
    for (i = first; i < first + slots; ++i)
        if (!plan->owners[i]) plan->owners[i] = owner;
    return 1;
}

static int NodeDataReference(HZD_NODE_PLAN *plan, uint32_t offset, size_t size)
{
    return offset == UINT32_MAX ||
        (NodeDataSpan(offset, 1, sizeof(HZD_NODE_DATA), size) &&
         NodeDataClaim(plan, offset, sizeof(HZD_NODE_DATA) / 16, 0));
}

static int NodeDataPush(HZD_NODE_PLAN *plan, uint32_t offset)
{
    if (offset == UINT32_MAX) return 1;
    if (plan->pendingCount >= plan->capacity * 2 + 1) return 0;
    plan->pending[plan->pendingCount++] = offset;
    return 1;
}

static int NodeDataValidate(const unsigned char *data, size_t size, HZD_NODE_PLAN *plan)
{
    HZD_NODE_DATA node;
    uint32_t offset;
    size_t i;
    if (!NodeDataReference(plan, 0, size) || !NodeDataPush(plan, 0)) return 0;
    while (plan->pendingCount) {
        offset = plan->pending[--plan->pendingCount];
        if ((plan->owners[offset / 16] & HZD_DATA_VISITED) || plan->count == plan->capacity) return 0;
        plan->owners[offset / 16] |= HZD_DATA_VISITED;
        plan->order[plan->count++] = offset;
        memcpy(&node, data + offset, sizeof(node));
        if (!NodeDataReference(plan, node.child_a, size) ||
            !NodeDataReference(plan, node.child_b, size) ||
            !NodeDataReference(plan, node.next, size) ||
            !NodeDataReference(plan, node.break_from, size)) return 0;
        for (i = 0; i < 15; ++i)
            if (!NodeDataReference(plan, node.extra_links[i], size)) return 0;
        if (node.ptree == UINT32_MAX) {
            if (node.n_ptree != 0) return 0;
        } else {
            if (!NodeDataSpan(node.ptree, node.n_ptree, sizeof(HZ2_POLYGON), size)) return 0;
            for (i = 0; i < node.n_ptree; ++i) {
                if (!NodeDataClaim(plan, node.ptree + (uint32_t)(i * sizeof(HZ2_POLYGON)),
                                   sizeof(HZ2_POLYGON) / 16, HZD_DATA_POLYGON)) return 0;
            }
        }
        if (!NodeDataPush(plan, node.next) ||
            (!(node.flags2 & HZD_PLANE_JOINT_ENABLE) && !NodeDataPush(plan, node.child_b)) ||
            !NodeDataPush(plan, node.child_a)) return 0;
    }
    for (i = 0; i < size / 16; ++i) {
        uint32_t owner = plan->owners[i];
        if (owner == i + 1) return 0;
    }
    return 1;
}

static HZD_PLANE *NodeDataPointer(HZD_PLANE *nodes, const uint32_t *map, uint32_t offset)
{
    return offset == UINT32_MAX ? NULL : nodes + map[offset / 16] - 1;
}

static int NodeDataPlan(const void *source, u_int size, HZD_NODE_PLAN *plan)
{
    if (source == NULL || size < sizeof(HZD_NODE_DATA)) return 0;
    plan->capacity = size / sizeof(HZD_NODE_DATA);
    plan->owners = calloc(size / 16, sizeof(*plan->owners));
    plan->order = malloc((plan->capacity * 3 + 1) * sizeof(*plan->order));
    if (plan->owners == NULL || plan->order == NULL) return 0;
    plan->pending = plan->order + plan->capacity;
    return NodeDataValidate(source, size, plan);
}

int HZD_ValidateNodes(const void *source, u_int size)
{
    HZD_NODE_PLAN plan = {0};
    int result = NodeDataPlan(source, size, &plan);
    free(plan.order);
    free(plan.owners);
    return result ? 1 : -1;
}

HZD_NODE_RESOURCE *HZD_ImportNodes(const void *source, u_int size)
{
    HZD_NODE_PLAN plan = {0};
    HZD_NODE_RESOURCE *resource = NULL;
    const unsigned char *data = source;
    HZD_NODE_DATA packed;
    HZ2_POLYGON polygon;
    HZD_PTREE_ENTRY *polygons;
    HZD_PLANE *node;
    size_t i, j, count = 0, polygonCount = 0;
    uint64_t total;
    if (!NodeDataPlan(source, size, &plan) || HZD_CurrentTrapManager == NULL ||
        (int64_t)HZD_CurrentTrapManager->linkCount + plan.count > INT_MAX) goto done;
    for (i = 0; i < size / 16; ++i)
        if (plan.owners[i] == (HZD_DATA_POLYGON | (uint32_t)(i + 1))) ++polygonCount;
    total = ((sizeof(*resource) + 15) & ~(size_t)15) +
        (uint64_t)plan.count * sizeof(HZD_PLANE) +
        (uint64_t)(polygonCount + 1) * sizeof(HZD_PTREE_ENTRY);
    if (total > UINT_MAX) goto done;
    resource = MEM_Alloc((u_int)total, 2, 16);
    if (resource == NULL) goto done;
    memset(resource, 0, (size_t)total);
    resource->references = 1;
    resource->count = (u_int)plan.count;
    resource->source = source;
    resource->sourceSize = size;
    resource->nodes = (HZD_PLANE *)((unsigned char *)resource + ((sizeof(*resource) + 15) & ~(size_t)15));
    polygons = (HZD_PTREE_ENTRY *)(resource->nodes + plan.count);
    polygonCount = 0;
    for (i = 0; i < size / 16; ++i) {
        uint32_t claim = plan.owners[i];
        if (claim == (HZD_DATA_VISITED | (uint32_t)(i + 1))) {
            plan.owners[i] = (uint32_t)++count;
        } else if (claim == (HZD_DATA_POLYGON | (uint32_t)(i + 1))) {
            HZD_PTREE_ENTRY *entry = &polygons[polygonCount];
            memcpy(&polygon, data + i * 16, sizeof(polygon));
            entry->mask = polygon.mask;
            entry->reserved08 = polygon.reserved08;
            entry->flags = polygon.flags;
            memcpy(entry->vertices, polygon.vertices, sizeof(polygon.vertices));
            memcpy(&entry->normal, polygon.normal, sizeof(polygon.normal));
            plan.owners[i] = (uint32_t)++polygonCount;
        }
    }
    for (i = 0; i < plan.count; ++i) {
        memcpy(&packed, data + plan.order[i], sizeof(packed));
        node = NodeDataPointer(resource->nodes, plan.owners, plan.order[i]);
        memcpy(node->minPoint, packed.min_point, sizeof(packed.min_point));
        memcpy(node->maxPoint, packed.max_point, sizeof(packed.max_point));
        node->flags2 = packed.flags2;
        node->mask = packed.mask;
        node->plane_index = packed.plane_index;
        node->n_ptree = packed.n_ptree;
        node->damage = packed.damage;
        node->durability = packed.durability;
        node->break_flags = packed.break_flags;
        node->reserved41 = packed.reserved41;
        node->break_index = packed.break_index;
        node->id = packed.id;
        node->joint_id = packed.joint_id;
        node->group_key = packed.group_key;
        memcpy(node->reserved50, packed.reserved50, sizeof(packed.reserved50));
        memcpy(&node->transform, packed.transform, sizeof(packed.transform));
        node->child_a = NodeDataPointer(resource->nodes, plan.owners, packed.child_a);
        node->child_b = (packed.flags2 & HZD_PLANE_JOINT_ENABLE) ? NULL :
            NodeDataPointer(resource->nodes, plan.owners, packed.child_b);
        node->next = NodeDataPointer(resource->nodes, plan.owners, packed.next);
        node->break_from = NodeDataPointer(resource->nodes, plan.owners, packed.break_from);
        node->ptree = packed.ptree == UINT32_MAX ? NULL :
            packed.n_ptree == 0 ? polygons + polygonCount : polygons + plan.owners[packed.ptree / 16] - 1;
        for (j = 0; j < 15; ++j)
            node->extra_links[j] = NodeDataPointer(resource->nodes, plan.owners, packed.extra_links[j]);
        node->child_a_src = node->child_a;
        node->child_b_src = node->child_b;
    }
    for (i = 0; i < plan.count; ++i) {
        node = NodeDataPointer(resource->nodes, plan.owners, plan.order[i]);
        HZD_ResetPlaneState(node);
        if (node->flags2 & HZD_PLANE_JOINT_ENABLE) node->parent = NULL;
        if (node->child_a) node->child_a->parent = node;
        if (node->child_b) node->child_b->parent = node;
        for (j = 0; j < node->n_ptree; ++j) {
            node->ptree[j].mask |= HZD_PTREE_LINKED;
            node->ptree[j].treeNode = node;
        }
    }
    HZD_CurrentTrapManager->linkCount += (int)plan.count;
    MEM_LockBlock(resource);
done:
    free(plan.order);
    free(plan.owners);
    return resource;
}

void HZD_RetainNodeResource(HZD_NODE_RESOURCE *resource)
{
    if (resource != NULL) ++resource->references;
}

void HZD_ReleaseNodeResource(HZD_NODE_RESOURCE *resource)
{
    if (resource != NULL && --resource->references == 0) {
        HZD_RemoveNodeBreakEntries(resource);
        MEM_UnlockBlock(resource);
        MEM_Free(resource);
    }
}

HZD_PLANE *HZD_NodeRoot(HZD_NODE_RESOURCE *resource)
{
    return HZD_NodeAt(resource, 0);
}

u_int HZD_NodeCount(const HZD_NODE_RESOURCE *resource)
{
    return resource == NULL ? 0 : resource->count;
}

HZD_PLANE *HZD_NodeAt(HZD_NODE_RESOURCE *resource, u_int index)
{
    return resource == NULL || index >= resource->count ? NULL : resource->nodes + index;
}

static void NodeRetain(void *resource)
{
    HZD_RetainNodeResource(resource);
}

static void NodeRelease(void *resource)
{
    HZD_ReleaseNodeResource(resource);
}

int HZD_LoadNodeResource(const void *data, u_int id, int mode, u_int size, FS_RESOURCE_OWNER *owner)
{
    HZD_NODE_RESOURCE *resource = NULL;
    if (mode == 3 || (id & 0x80000000U) != 0) {
        resource = FS_GetResourceAttachment(id);
        if (resource != NULL && resource->source == data && resource->sourceSize == size)
            HZD_RetainNodeResource(resource);
        else resource = NULL;
    }
    if (resource == NULL) resource = HZD_ImportNodes(data, size);
    if (resource == NULL) return -1;
    *owner = (FS_RESOURCE_OWNER){resource, NodeRetain, NodeRelease};
    return 1;
}

HZD_NODE_RESOURCE *HZD_GetNodeResource(u_int key)
{
    HZD_NODE_RESOURCE *resource;
    FS_RESOURCE packed;
    u_int type = (key >> 24) & 0x7fU;
    if (type != 0x15 && type != 0x19) return NULL;
    resource = FS_GetResourceAttachment(key);
    if (resource != NULL) return resource;
    packed = FS_GetResource(key);
    resource = HZD_ImportNodes(packed.data, packed.size);
    if (resource == NULL) return NULL;
    if (FS_SetResourceAttachment(key, packed.data, resource, NodeRelease) < 0) {
        HZD_ReleaseNodeResource(resource);
        return NULL;
    }
    return resource;
}

void COL_LinkPlaneNode( HZD_TRAP_INST *instance, HZD_PLANE *pplane, AN_MODEL *model )
{
	AN_MODEL_PART	*material ;

	instance->nodeCount ++ ;

	if( ( pplane->flags2 & HZD_PLANE_JOINT_MASK ) != 0 ){
		material = AN_FindModelPart(
			model, pplane->joint_id ) ;
		pplane->material = material ;
		if( material != NULL ){
			pplane->anim_model = model ;
			if( ( pplane->flags2 & HZD_PLANE_JOINT_ENABLE ) != 0 ){
				AN_EnableJoint( model, pplane->joint_id ) ;
			}else{
				AN_DisableJoint( model, pplane->joint_id ) ;
			}
			HZD_RegisterBreakNode( pplane ) ;
		}
		if( ( pplane->flags2 & HZD_PLANE_JOINT_PRIMARY ) != 0 ){
			instance->breakNodeCount ++ ;
		}
	}

	pplane->child_a = pplane->child_a_src ;
	pplane->link_owner = ( instance->transformFlags & 0x10000 ) ? instance : NULL ;
	pplane->child_b = pplane->child_b_src ;
	if( pplane->child_a != NULL ) pplane->child_a->parent = pplane ;
	if( pplane->child_b != NULL ) pplane->child_b->parent = pplane ;

	HZD_ResetPlaneState( pplane ) ;

	if( pplane->child_a != NULL ) COL_LinkPlaneNode( instance, pplane->child_a, model ) ;
	if( pplane->child_b != NULL ) COL_LinkPlaneNode( instance, pplane->child_b, model ) ;
	if( pplane->next    != NULL ) COL_LinkPlaneNode( instance, pplane->next, model ) ;
}

void COL_InvokeCallbackEntry( HZD_CALLBACK *entry, int eventType, void *param3 )
{
	HZD_CALLBACK		*cb ;
	HZD_NODE_CALLBACK	*ncb ;
	FMATRIX				*src ;

	cb = entry ;
	if( cb->callback == NULL ){
		return ;
	}
	cb->callback( cb, cb->work1, eventType, param3 ) ;

	if( eventType != HZD_EVT_ENTER && eventType != HZD_EVT_LEAVE ){
		return ;
	}

	if( cb->tree != NULL ){
		src = &cb->tree->world ;
	}else if( cb->owner != NULL ){
		src = &cb->owner->transform ;
	}else{
		return ;
	}

	ncb = ( HZD_NODE_CALLBACK * )cb ;
	ncb->matrix = *src ;
}

void COL_DispatchPlaneCallbacks( HZD_TRAP_INST *plane, int eventType, void *node )
{
	HZD_BREAK_EVENT	*dnode ;
	HZD_CALLBACK		*entry ;
	HZD_NODE_CALLBACK	*nentry ;

	dnode = ( HZD_BREAK_EVENT * )node ;
	entry = plane->callbacks ;

	if( eventType == 3 || eventType == 4 ){
		if( ( dnode->flags & HZD_DISPATCH_ALL ) == 0 ){
			for( ; entry != NULL ; entry = entry->next ){
				nentry = ( HZD_NODE_CALLBACK * )entry ;
				if( nentry->node_ref->treeNode == dnode->plane ){
					COL_InvokeCallbackEntry( entry, eventType, node ) ;
				}
			}
			return ;
		}
	}

	for( ; entry != NULL ; entry = entry->next ){
		COL_InvokeCallbackEntry( entry, eventType, node ) ;
	}
}

void COL_AddTreeCallback( HZD_TRAP_INST *plane, HZD_CALLBACK *node )
{
	HZD_CALLBACK	*cb ;

	if( node == NULL ){
		return ;
	}
	cb = node ;

	if( plane->callbacks == NULL ){
		plane->callbacks = cb ;
		cb->next = NULL ;
	}else{
		cb->next = plane->callbacks ;
		plane->callbacks = cb ;
	}
	cb->tree = plane ;
	cb->owner = NULL ;
}

void COL_RemoveTreeCallback( HZD_TRAP_INST *plane, HZD_CALLBACK *callback )
{
	HZD_CALLBACK	*entry ;
	HZD_CALLBACK	*previous ;

	if( callback == NULL ) return ;

	previous = NULL ;
	for( entry = plane->callbacks ; entry != NULL ; entry = entry->next ){
		if( entry == callback ){
			if( previous == NULL ){
				plane->callbacks = entry->next ;
			}else{
				previous->next = entry->next ;
			}
			return ;
		}
		previous = entry ;
	}
}

void COL_DispatchCallbackList( HZD_DYNPLANE *plane, int eventType, void *param3 )
{
	HZD_CALLBACK	*entry ;

	for( entry = plane->callbacks ; entry != NULL ; entry = entry->next ){
		COL_InvokeCallbackEntry( entry, eventType, param3 ) ;
	}
}

void COL_AddCallback( HZD_DYNPLANE *owner, HZD_CALLBACK *callback )
{
	HZD_DYNPLANE	*plane ;

	if( callback == NULL ){
		return ;
	}
	if( callback->owner != NULL ){
		DBG_Printf( "addcallback : pdplane != NULL : %08x", callback->owner ) ;
		return ;
	}

	callback->owner = owner ;
	callback->tree = NULL ;

	plane = owner ;
	callback->next = plane->callbacks ;
	plane->callbacks = callback ;
}

void COL_RemoveCallback( HZD_DYNPLANE *owner, HZD_CALLBACK *callback )
{
	HZD_DYNPLANE	*plane ;
	HZD_CALLBACK	*entry, *prev ;

	if( callback == NULL ){
		return ;
	}
	if( callback->owner == NULL ){
		DBG_Printf( "removecallback : pdplane == NULL : %08x", 0 ) ;
		return ;
	}
	callback->owner = NULL ;

	plane = owner ;
	prev = NULL ;
	for( entry = plane->callbacks ; entry != NULL ; entry = entry->next ){
		if( entry == callback ){
			if( prev == NULL ){
				plane->callbacks = entry->next ;
			}else{
				prev->next = entry->next ;
			}
			return ;
		}
		prev = entry ;
	}
}

void COL_ActivateHazard( COL_PLANE_MGR *hazard, HZD_DEFAULT_NODE *list )
{
	if( ( hazard->state & HZD_HAZARD_ACTIVE ) == 0 ){
		if( list == NULL ){
			list = HZD_CurrentListNode ;
		}
		COL_LinkToActiveList( list, hazard ) ;
		hazard->state |= HZD_HAZARD_ACTIVE ;
	}
}

void COL_DeactivateHazard( COL_PLANE_MGR *hazard, HZD_DEFAULT_NODE *list )
{
	if( ( hazard->state & HZD_HAZARD_ACTIVE ) != 0 ){
		if( list == NULL ){
			list = HZD_CurrentListNode ;
		}
		COL_UnlinkFromActiveList( list, hazard ) ;
		hazard->state &= ~HZD_HAZARD_ACTIVE ;
	}
}

void COL_LinkPlaneToList( COL_PLANE_MGR *list, HZD_DYNPLANE *plane )
{
	plane->next = list->head ;
	list->head = plane ;
	list->count ++ ;
}

void COL_UnlinkPlaneFromList( COL_PLANE_MGR *list, HZD_DYNPLANE *plane )
{
	HZD_DYNPLANE	*node, *prev ;

	if( list->head == NULL || plane == NULL ){
		return ;
	}
	if( list->head == plane ){
		list->head = plane->next ;
		return ;
	}
	for( prev = list->head, node = prev->next ; node != NULL ; prev = node, node = node->next ){
		if( node == plane ){
			prev->next = node->next ;
			node->next = NULL ;
			return ;
		}
	}
}

void COL_AddPlane( HZD_DYNPLANE *plane, COL_PLANE_MGR *list )
{
	if( list == NULL ){
		list = &COL_DynamicPlaneList ;
	}
	COL_LinkPlaneToList( list, plane ) ;
}

void COL_RemovePlane( HZD_DYNPLANE *plane, COL_PLANE_MGR *list )
{
	if( list == NULL ){
		list = &COL_DynamicPlaneList ;
	}
	COL_UnlinkPlaneFromList( list, plane ) ;
}
