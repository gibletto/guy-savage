#include "mgs_type.h"
#include "libhzx.h"
#include "hz2_data.h"
#include "../libfs/loader_types.h"
#include "../libgv/libgv.h"
#include <limits.h>
#include <math.h>
#include <string.h>
#include "../libdg/libdg.h"

static const FMATRIX	IdentityMatrix = {{
	{ 1.0F, 0.0F, 0.0F, 0.0F },
	{ 0.0F, 1.0F, 0.0F, 0.0F },
	{ 0.0F, 0.0F, 1.0F, 0.0F },
	{ 0.0F, 0.0F, 0.0F, 1.0F },
}} ;

void HZD_ResetTrapPool( HZD_TRAP_POOL *pool )
{
	while( pool->instanceCount != 0 ){
		HZD_RemoveTrapInstance( pool, pool->index[ pool->instanceCount - 1 ] ) ;
	}
	HZD_InitTrapPool( pool ) ;
}

void HZD_RemoveTrapInstance( HZD_TRAP_POOL *pool, HZD_TRAP_INST *instance )
{
	u_int	count ;
	u_int	i ;
	u_int other ;
	HZD_NODE_RESOURCE *resource ;
	AN_MODEL *sharedModel = NULL ;

	count = pool->instanceCount ;
	if( count == 0 ) return ;

	for( i = 0; i < count; i++ ){
		if( pool->index[ i ] == instance ) break ;
	}
	if( i == count ) return ;
	resource = instance->resource ;
	for( other = 0; other < count; ++other ){
		if( pool->index[ other ] != instance &&
			pool->index[ other ]->resource == resource &&
			pool->index[ other ]->model == instance->model ){
			sharedModel = instance->model ;
			break ;
		}
	}
	if( sharedModel != NULL ) instance->model = NULL ;
	COL_UnlinkModel( instance ) ;
	instance->root = NULL ;
	instance->resource = NULL ;

	for( ; i < count - 1; i++ ){
		pool->index[ i ] = pool->index[ i + 1 ] ;
	}
	pool->instanceCount = count - 1 ;
	pool->index[ count - 1 ] = NULL ;
	for( i = 0; i < pool->instanceCount; ++i ){
		if( pool->index[ i ]->resource == resource ) break ;
	}
	if( i == pool->instanceCount ) HZD_RemoveNodeBreakEntries( resource ) ;
	HZD_ReleaseNodeResource( resource ) ;
}

void HZD_InitTrapPool( HZD_TRAP_POOL *pool )
{
	HZD_TRAP_INST	*trap ;
	int				i ;

	for( i = 0; i < HZD_TRAP_POOL_SIZE; i++ ){
		trap = &pool->instances[ i ] ;
		trap->id = 0 ;
		trap->transformFlags = 1 ;
		trap->world = IdentityMatrix ;
		trap->inverse = IdentityMatrix ;
		trap->nodeCount = 0 ;
		trap->breakNodeCount = 0 ;
		trap->callbacks = NULL ;
		trap->root = NULL ;
		trap->model = NULL ;
		trap->breakCallback = NULL ;
		trap->breakData = NULL ;
		trap->resource = NULL ;
	}

	memset( pool->index, 0, sizeof( pool->index ) ) ;
	pool->state = 0 ;
	pool->instanceCount = 0 ;
}


static int Hz2Span(size_t offset, size_t count, size_t stride, size_t size)
{
    return offset <= size && count <= (size - offset) / stride;
}

static int Hz2Overlap(size_t a, size_t na, size_t b, size_t nb)
{
    return na != 0 && nb != 0 && a < b + nb && b < a + na;
}

static uint32_t Hz2Word(const unsigned char *data, size_t offset)
{
    uint32_t value;
    memcpy(&value, data + offset, sizeof(value));
    return value;
}

static uint16_t Hz2Halfword(const unsigned char *data, size_t offset)
{
    uint16_t value;
    memcpy(&value, data + offset, sizeof(value));
    return value;
}

static int Hz2Relative(size_t base, uint32_t relative, size_t size, size_t *offset)
{
    int64_t position = (int64_t)base + (int32_t)relative;
    if (position < 0 || (uint64_t)position > size) return 0;
    *offset = (size_t)position;
    return 1;
}

static int Hz2PlaneLink(uint32_t offset, unsigned count)
{
    return offset == UINT32_MAX ||
        (offset % sizeof(HZ2_PLANE) == 0 && offset / sizeof(HZ2_PLANE) < count);
}

static int Hz2PolygonSpan(const HZ2_HEADER *header, const HZ2_PLANE *plane,
                         size_t size, size_t gridEnd, size_t *offset)
{
    size_t bytes = plane->n_ptree * sizeof(HZ2_POLYGON);
    if (plane->ptree == UINT32_MAX) return plane->n_ptree == 0;
    if (!Hz2Relative(header->planes, plane->ptree, size, offset) ||
        *offset % 16 != 0 ||
        !Hz2Span(*offset, plane->n_ptree, sizeof(HZ2_POLYGON), size)) return 0;
    return !Hz2Overlap(*offset, bytes, 0, gridEnd) &&
        !Hz2Overlap(*offset, bytes, header->planes, header->n_planes * sizeof(HZ2_PLANE));
}

static int Hz2Cell(const unsigned char *data, const HZ2_HEADER *header,
                   size_t size, size_t gridEnd, uint32_t offset)
{
    size_t cursor = offset, count, i, bytes, polygonOffset = 0;
    uint16_t flags, index;
    HZ2_PLANE plane;
    if (offset == 0) return 1;
    if (offset % 2 != 0 || !Hz2Span(cursor, 1, 2, size)) return 0;
    flags = Hz2Halfword(data, cursor);
    cursor += 2;
    count = flags & 0x7fff;
    if (!Hz2Span(cursor, count, 2, size)) return 0;
    for (i = 0; i < count; ++i) {
        index = Hz2Halfword(data, cursor);
        if (index >= 0x8000 || index >= header->n_index_a) return 0;
        cursor += 2;
    }
    if (flags & 0x8000) {
        if (!Hz2Span(cursor, 1, 2, size)) return 0;
        count = Hz2Halfword(data, cursor);
        cursor += 2;
        if (count >= 0x8000 || !Hz2Span(cursor, count, 2, size)) return 0;
        for (i = 0; i < count; ++i) {
            index = Hz2Halfword(data, cursor);
            if (!header->has_planes || index >= 0x8000 || index >= header->n_planes) return 0;
            cursor += 2;
        }
    }
    bytes = cursor - offset;
    if (Hz2Overlap(offset, bytes, 0, gridEnd) ||
        Hz2Overlap(offset, bytes, header->planes, header->n_planes * sizeof(HZ2_PLANE)) ||
        Hz2Overlap(offset, bytes, header->index_a, header->n_index_a * sizeof(HZ2_POLYGON))) return 0;
    if (header->has_planes) {
        for (i = 0; i < header->n_planes; ++i) {
            memcpy(&plane, data + header->planes + i * sizeof(plane), sizeof(plane));
            if (plane.ptree == UINT32_MAX) continue;
            if (!Hz2Relative(header->planes, plane.ptree, size, &polygonOffset) ||
                Hz2Overlap(offset, bytes, polygonOffset, plane.n_ptree * sizeof(HZ2_POLYGON))) return 0;
        }
    }
    return 1;
}

static int Hz2Validate(const unsigned char *data, size_t size, HZ2_HEADER *header)
{
    size_t slab, gridCount = 0, gridEnd, i, j, z, row, offset = 0;
    size_t otherOffset = 0;
    HZ2_PLANE plane, other;
    if (data == NULL || (uintptr_t)data % 16 != 0 || size < sizeof(*header)) return 0;
    memcpy(header, data, sizeof(*header));
    if (!header->has_planes && header->n_planes) return 0;
    if (!(header->cell_size_x > 0.0f) || !isfinite(1.0f / header->cell_size_x) ||
        !(header->cell_size_y > 0.0f) || !isfinite(1.0f / header->cell_size_y) ||
        !(header->cell_size_z > 0.0f) || !isfinite(1.0f / header->cell_size_z) ||
        !isfinite(header->cell_size_x) || !isfinite(header->cell_size_y) ||
        !isfinite(header->cell_size_z)) return 0;
    slab = (size_t)header->grid_dim_x * header->grid_dim_y;
    if (slab && header->grid_dim_z) {
        if (header->grid_row_pitch < 0 ||
            (header->grid_dim_z > 1 && (size_t)header->grid_row_pitch < slab)) return 0;
        if ((uint64_t)(header->grid_dim_z - 1) * header->grid_row_pitch + slab >
            (size - sizeof(*header)) / sizeof(uint32_t)) return 0;
        gridCount = (size_t)(header->grid_dim_z - 1) * header->grid_row_pitch + slab;
    }
    gridEnd = sizeof(*header) + gridCount * sizeof(uint32_t);
    if (header->index_a % 16 != 0 || header->planes % 16 != 0 ||
        !Hz2Span(header->index_a, header->n_index_a, sizeof(HZ2_POLYGON), size) ||
        !Hz2Span(header->planes, header->n_planes, sizeof(HZ2_PLANE), size) ||
        Hz2Overlap(0, gridEnd, header->index_a, header->n_index_a * sizeof(HZ2_POLYGON)) ||
        Hz2Overlap(0, gridEnd, header->planes, header->n_planes * sizeof(HZ2_PLANE)) ||
        Hz2Overlap(header->index_a, header->n_index_a * sizeof(HZ2_POLYGON),
                   header->planes, header->n_planes * sizeof(HZ2_PLANE))) return 0;
    if (header->has_planes) {
        for (i = 0; i < header->n_planes; ++i) {
            memcpy(&plane, data + header->planes + i * sizeof(plane), sizeof(plane));
            if (!Hz2PlaneLink(plane.child_a, header->n_planes) ||
                !Hz2PlaneLink(plane.child_b, header->n_planes) ||
                !Hz2PlaneLink(plane.child_a_src, header->n_planes) ||
                !Hz2PlaneLink(plane.child_b_src, header->n_planes) ||
                !Hz2PlaneLink(plane.next, header->n_planes) ||
                !Hz2PlaneLink(plane.break_from, header->n_planes) ||
                !Hz2PolygonSpan(header, &plane, size, gridEnd, &offset)) return 0;
            for (j = 0; j < 15; ++j)
                if (!Hz2PlaneLink(plane.extra_links[j], header->n_planes)) return 0;
            if (plane.n_ptree) {
                if (Hz2Overlap(offset, plane.n_ptree * sizeof(HZ2_POLYGON),
                    header->index_a, header->n_index_a * sizeof(HZ2_POLYGON)) &&
                    offset % sizeof(HZ2_POLYGON) != header->index_a % sizeof(HZ2_POLYGON)) return 0;
                for (j = 0; j < i; ++j) {
                    memcpy(&other, data + header->planes + j * sizeof(other), sizeof(other));
                    if (!other.n_ptree) continue;
                    Hz2Relative(header->planes, other.ptree, size, &otherOffset);
                    if (Hz2Overlap(offset, plane.n_ptree * sizeof(HZ2_POLYGON),
                        otherOffset, other.n_ptree * sizeof(HZ2_POLYGON)) &&
                        offset % sizeof(HZ2_POLYGON) != otherOffset % sizeof(HZ2_POLYGON)) return 0;
                }
            }
        }
    }
    for (z = 0; z < header->grid_dim_z && slab != 0; ++z) {
        row = z * header->grid_row_pitch;
        for (i = 0; i < slab; ++i)
            if (!Hz2Cell(data, header, size, gridEnd,
                Hz2Word(data, sizeof(*header) + (row + i) * sizeof(uint32_t)))) return 0;
    }
    return 1;
}

static HZD_PLANE *Hz2PlanePointer(HZD_PLANE *base, uint32_t offset)
{
    return offset == UINT32_MAX ? NULL : base + offset / sizeof(HZ2_PLANE);
}

int HZD_ValidateHz2(const void *data, u_int size)
{
    HZ2_HEADER header;
    return Hz2Validate(data, size, &header) ? 1 : -1;
}

static size_t Hz2CellWords(const unsigned char *data, size_t offset)
{
    uint16_t flags = Hz2Halfword(data, offset);
    size_t words = 1 + (flags & 0x7fff);
    if (flags & 0x8000) words += 1 + Hz2Halfword(data, offset + words * 2);
    return words;
}

static int Hz2ClaimPolygons(uint32_t *map, size_t offset, size_t count)
{
    size_t i, j, slot;
    for (i = 0; i < count; ++i) {
        slot = offset / 16 + i * (sizeof(HZ2_POLYGON) / 16);
        if (map[slot] == 1) continue;
        for (j = 0; j < sizeof(HZ2_POLYGON) / 16; ++j)
            if (map[slot + j] != 0) return 0;
        map[slot] = 1;
        for (j = 1; j < sizeof(HZ2_POLYGON) / 16; ++j) map[slot + j] = UINT32_MAX;
    }
    return 1;
}

static void Hz2DecodePlane(HZD_PLANE *plane, const HZ2_PLANE *packed,
                          HZD_PLANE *planes)
{
    size_t j;
    memcpy(plane->minPoint, packed->min_point, sizeof(packed->min_point));
    memcpy(plane->maxPoint, packed->max_point, sizeof(packed->max_point));
    plane->child_a = Hz2PlanePointer(planes, packed->child_a);
    plane->child_b = Hz2PlanePointer(planes, packed->child_b);
    plane->child_a_src = Hz2PlanePointer(planes, packed->child_a_src);
    plane->child_b_src = Hz2PlanePointer(planes, packed->child_b_src);
    plane->next = Hz2PlanePointer(planes, packed->next);
    plane->break_from = Hz2PlanePointer(planes, packed->break_from);
    plane->flags2 = packed->flags2;
    plane->mask = packed->mask;
    plane->plane_index = packed->plane_index;
    plane->n_ptree = packed->n_ptree;
    plane->damage = packed->damage;
    plane->durability = packed->durability;
    plane->break_flags = packed->break_flags;
    plane->reserved41 = packed->reserved41;
    plane->break_index = packed->break_index;
    plane->id = packed->id;
    plane->joint_id = packed->joint_id;
    plane->group_key = packed->group_key;
    memcpy(plane->reserved50, packed->reserved50, sizeof(packed->reserved50));
    memcpy(&plane->transform, packed->transform, sizeof(packed->transform));
    for (j = 0; j < 15; ++j)
        plane->extra_links[j] = Hz2PlanePointer(planes, packed->extra_links[j]);
}

HZD_HDR *HZD_ImportHz2(const void *source, u_int size)
{
    const unsigned char *data = source;
    HZ2_HEADER header;
    HZ2_PLANE packed;
    HZ2_POLYGON polygon;
    HZD_HDR *runtime = NULL;
    HZD_PTREE_ENTRY *polygons;
    HZD_PLANE *plane;
    u_short *cells;
    uint32_t *map, *cellMap;
    size_t slots, words, slab, gridCount, i, j, z, index, offset = 0;
    size_t polygonCount = 0, cellCount = 0, gridOffset, cellOffset;
    u_long64 allocationSize, mapSize;
    uint32_t cell;
    if (!Hz2Validate(data, size, &header)) return NULL;
    slots = size / 16;
    words = size / 2;
    mapSize = ((u_long64)slots + words) * sizeof(*map);
    if (mapSize > UINT_MAX) return NULL;
    map = MEM_Alloc((u_int)mapSize, 2, 16);
    if (map == NULL) return NULL;
    memset(map, 0, (size_t)mapSize);
    cellMap = map + slots;
    if (!Hz2ClaimPolygons(map, header.index_a, header.n_index_a)) goto done;
    if (header.has_planes) {
        for (i = 0; i < header.n_planes; ++i) {
            memcpy(&packed, data + header.planes + i * sizeof(packed), sizeof(packed));
            if (packed.ptree == UINT32_MAX) continue;
            Hz2Relative(header.planes, packed.ptree, size, &offset);
            if (!Hz2ClaimPolygons(map, offset, packed.n_ptree)) goto done;
        }
    }
    for (i = 0; i < slots; ++i)
        if (map[i] == 1) map[i] = (uint32_t)++polygonCount;
    slab = (size_t)header.grid_dim_x * header.grid_dim_y;
    gridCount = slab && header.grid_dim_z ?
        (size_t)(header.grid_dim_z - 1) * header.grid_row_pitch + slab : 0;
    for (z = 0; z < header.grid_dim_z && slab; ++z) {
        for (i = 0; i < slab; ++i) {
            index = z * header.grid_row_pitch + i;
            cell = Hz2Word(data, sizeof(header) + index * sizeof(uint32_t));
            if (cell)
                for (j = 0; j < Hz2CellWords(data, cell); ++j) cellMap[cell / 2 + j] = 1;
        }
    }
    for (i = 0; i < words; ++i)
        if (cellMap[i]) cellMap[i] = (uint32_t)++cellCount;
    allocationSize = ((sizeof(*runtime) + 15) & ~(u_long64)15) +
        (u_long64)header.n_planes * sizeof(*plane) +
        (u_long64)(polygonCount + 1) * sizeof(*polygons);
    if (allocationSize > UINT_MAX) goto done;
    gridOffset = (size_t)allocationSize;
    allocationSize += (u_long64)gridCount * sizeof(*runtime->grid);
    if (allocationSize > UINT_MAX) goto done;
    cellOffset = (size_t)allocationSize;
    allocationSize += (u_long64)cellCount * sizeof(*cells);
    if (allocationSize > UINT_MAX) goto done;
    runtime = MEM_Alloc((u_int)allocationSize, 2, 16);
    if (runtime == NULL) goto done;
    memset(runtime, 0, (size_t)allocationSize);
    runtime->planes = (HZD_PLANE *)((unsigned char *)runtime + ((sizeof(*runtime) + 15) & ~(size_t)15));
    polygons = (HZD_PTREE_ENTRY *)(runtime->planes + header.n_planes);
    runtime->index_a = header.n_index_a ? polygons + map[header.index_a / 16] - 1 : polygons + polygonCount;
    runtime->grid = (u_short **)((unsigned char *)runtime + gridOffset);
    cells = (u_short *)((unsigned char *)runtime + cellOffset);
    runtime->has_planes = header.has_planes;
    runtime->n_planes = header.n_planes;
    runtime->n_index_a = header.n_index_a;
    runtime->grid_dim_x = header.grid_dim_x;
    runtime->grid_dim_y = header.grid_dim_y;
    runtime->grid_dim_z = header.grid_dim_z;
    runtime->grid_row_pitch = header.grid_row_pitch;
    runtime->grid_count = gridCount;
    memcpy(runtime->bounds_min, header.bounds_min, sizeof(header.bounds_min));
    memcpy(runtime->bounds_max, header.bounds_max, sizeof(header.bounds_max));
    memcpy(runtime->extent, header.extent, sizeof(header.extent));
    runtime->cell_size_x = 1.0f / header.cell_size_x;
    runtime->cell_size_y = 1.0f / header.cell_size_y;
    runtime->cell_size_z = 1.0f / header.cell_size_z;
    for (i = 0; i < slots; ++i) {
        if (!map[i] || map[i] == UINT32_MAX) continue;
        memcpy(&polygon, data + i * 16, sizeof(polygon));
        polygons[map[i] - 1].mask = polygon.mask;
        polygons[map[i] - 1].reserved08 = polygon.reserved08;
        polygons[map[i] - 1].flags = polygon.flags;
        memcpy(polygons[map[i] - 1].vertices, polygon.vertices, sizeof(polygon.vertices));
        memcpy(&polygons[map[i] - 1].normal, polygon.normal, sizeof(polygon.normal));
    }
    for (i = 0; i < header.n_index_a; ++i)
        runtime->index_a[i].mask &= ~HZD_PTREE_LINK_MASK;
    for (i = 0; i < words; ++i)
        if (cellMap[i]) cells[cellMap[i] - 1] = Hz2Halfword(data, i * 2);
    for (z = 0; z < header.grid_dim_z && slab; ++z) {
        for (i = 0; i < slab; ++i) {
            index = z * header.grid_row_pitch + i;
            cell = Hz2Word(data, sizeof(header) + index * sizeof(uint32_t));
            if (cell) runtime->grid[index] = cells + cellMap[cell / 2] - 1;
        }
    }
    if (header.has_planes) {
        for (i = 0; i < header.n_planes; ++i) {
            plane = runtime->planes + i;
            memcpy(&packed, data + header.planes + i * sizeof(packed), sizeof(packed));
            Hz2DecodePlane(plane, &packed, runtime->planes);
            if (packed.ptree != UINT32_MAX && !packed.n_ptree)
                plane->ptree = polygons + polygonCount;
            if (packed.ptree != UINT32_MAX && packed.n_ptree) {
                Hz2Relative(header.planes, packed.ptree, size, &offset);
                plane->ptree = polygons + map[offset / 16] - 1;
                for (j = 0; j < plane->n_ptree; ++j) {
                    plane->ptree[j].treeNode = plane;
                    plane->ptree[j].mask |= HZD_PTREE_LINKED;
                }
            }
        }
        for (i = 0; i < header.n_planes; ++i) {
            plane = runtime->planes + i;
            if (plane->child_a) plane->child_a->parent = plane;
            if (plane->child_b) plane->child_b->parent = plane;
        }
    }
done:
    MEM_Free(map);
    return runtime;
}

void HZD_FreeHz2(HZD_HDR *header)
{
    int index, next;
    if (header == NULL) return;
    for (index = 0; index < header->n_planes; ++index)
        HZD_RemovePlaneBreakEntries(&header->planes[index]);
    if (HZD_CurrentHdrCache != NULL) {
        for (index = 0; index < HZD_CurrentHdrCache->count;) {
            if (HZD_CurrentHdrCache->headers[index] != header) {
                ++index;
                continue;
            }
            for (next = index + 1; next < HZD_CurrentHdrCache->count; ++next) {
                HZD_CurrentHdrCache->headers[next - 1] = HZD_CurrentHdrCache->headers[next];
                HZD_CurrentHdrCache->resourceIds[next - 1] = HZD_CurrentHdrCache->resourceIds[next];
            }
            --HZD_CurrentHdrCache->count;
            HZD_CurrentHdrCache->headers[HZD_CurrentHdrCache->count] = NULL;
            HZD_CurrentHdrCache->resourceIds[HZD_CurrentHdrCache->count] = 0;
        }
    }
    MEM_Free(header);
}

static void Hz2Release(void *owner)
{
    HZD_FreeHz2(owner);
}

HZD_HDR *HZD_GetHz2(u_int id)
{
    u_int key = (id & 0x00ffffffU) | 0x16000000U;
    FS_RESOURCE resource = FS_GetResource(key);
    HZD_HDR *header = FS_GetResourceAttachment(key);
    if (header != NULL) return header;
    header = HZD_ImportHz2(resource.data, resource.size);
    if (header != NULL && FS_SetResourceAttachment(key, resource.data, header, Hz2Release) < 0) {
        HZD_FreeHz2(header);
        return NULL;
    }
    return header;
}

void HZD_LinkPlaneNodes( HZD_HDR *pHeader )
{
	HZD_PLANE	*plane ;
	int			i ;

	plane = pHeader->planes ;

	for( i = 0; i < pHeader->n_planes; i++ ){
		plane->link_owner = NULL ;
		plane->child_b = plane->child_b_src ;
		plane->material = NULL ;
		plane->anim_model = NULL ;
		plane->child_a = plane->child_a_src ;

		if( plane->child_a != NULL ) plane->child_a->parent = plane ;
		if( plane->child_b != NULL ) plane->child_b->parent = plane ;

		HZD_ResetPlaneState( plane ) ;
		plane++ ;
	}
}

HZD_PLANE *HZD_FindPlaneById( HZD_HDR *pHeader, u_int id )
{
	HZD_PLANE	*plane ;
	int			count ;

	count = pHeader->n_planes ;
	plane = pHeader->planes ;

	while( count > 0 ){
		if( plane->id == id ) return plane ;
		plane++ ;
		count-- ;
	}
	return NULL ;
}

void HZD_UnlinkModelFromPlanes( HZD_HDR *header, AN_MODEL *model )
{
	int index ;
	HZD_PLANE *plane ;
	if( header == NULL || model == NULL ) return ;
	for( index = 0; index < header->n_planes; ++index ){
		plane = &header->planes[ index ] ;
		if( plane->anim_model == model ){
			HZD_RemovePlaneBreakEntries( plane ) ;
			plane->anim_model = NULL ;
			plane->material = NULL ;
		}
	}
}

void HZD_SetupBreakablePlanes( HZD_HDR *pHeader, AN_MODEL *model )
{
	HZD_PLANE	*plane ;
	AN_MODEL_PART	*material ;
	int			count ;

	count = pHeader->n_planes ;
	plane = pHeader->planes ;

	while( count > 0 ){
		if( ( plane->flags2 & HZD_PLANE_JOINT_MASK ) != 0 && plane->anim_model == NULL ){
			material = AN_FindModelPart( model, plane->joint_id ) ;
			plane->material = material ;
			if( material != NULL ){
				plane->anim_model = model ;
				if( ( plane->flags2 & HZD_PLANE_JOINT_ENABLE ) != 0 ){
					AN_EnableJoint( model, plane->joint_id ) ;
				} else {
					AN_DisableJoint( model, plane->joint_id ) ;
				}
				HZD_RegisterBreakNode( plane ) ;
			}
		}
		plane++ ;
		count-- ;
	}
}
