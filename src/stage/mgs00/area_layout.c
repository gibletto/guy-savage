#include "area_layout.h"
#include "area_data.h"
#include "../../system/libgv/libgv.h"
#include "../../system/libfs/libfs.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

struct _MGS00_AREA_RESOURCE {
 u_int refs;
 int count;
 MGS00_AREA_DESCRIPTOR *areas;
};

typedef struct {
 u_int start, end, first;
} GATE_RANGE;

static int compare_ranges(void const *a, void const *b)
{
 GATE_RANGE const *left = a, *right = b;
 return (left->start > right->start) - (left->start < right->start);
}

static int read_entry(void const *data, u_int size, int index,
 MGS00_AREA_DATA_ENTRY *entry)
{
 size_t offset = sizeof(MGS00_AREA_DATA_HEADER) +
  (size_t)index * sizeof(*entry);
 if (offset > size || sizeof(*entry) > size - offset) return 0;
 memcpy(entry, (u_char const *)data + offset, sizeof(*entry));
 return 1;
}

static MGS00_AREA_RESOURCE *import_area_layout(void const *data, u_int size,
 MGS00_AREA_DATA_HEADER header, GATE_RANGE *ranges)
{
 MGS00_AREA_DATA_ENTRY packedEntry;
 MGS00_AREA_RESOURCE *resource;
 MGS00_AREA_GATE *gates;
 size_t bytes, areaOffset, gateOffset;
 u_int directoryEnd, gateCount = 0;
 int rangeCount = 0, i, j;

 directoryEnd = sizeof(header) + header.count * sizeof(packedEntry);
 for (i = 0; i < header.count; ++i) {
  MGS00_AREA_DATA_ENTRY *entry = &packedEntry;
  GATE_RANGE range;
  if (!read_entry(data, size, i, entry)) return NULL;
  if (entry->resourceCount < 0 ||
   entry->resourceCount > MGS00_AREA_LOAD_MAX || entry->gateCount < 0)
   return NULL;
  if (entry->gateCount == 0) continue;
  if (entry->gates < directoryEnd || entry->gates > size ||
   (entry->gates & 3) != 0 ||
   (u_int)entry->gateCount > (size - entry->gates) / sizeof(MGS00_AREA_DATA_GATE))
   return NULL;
  range = (GATE_RANGE){entry->gates,
   entry->gates + entry->gateCount * sizeof(MGS00_AREA_DATA_GATE), 0};
  ranges[rangeCount++] = range;
 }
 qsort(ranges, rangeCount, sizeof(*ranges), compare_ranges);
 for (i = 0, j = 0; i < rangeCount; ++i) {
  GATE_RANGE *range = &ranges[i];
  if (j != 0 && range->start < ranges[j - 1].end) {
   GATE_RANGE *previous = &ranges[j - 1];
   if ((range->start - previous->start) % sizeof(MGS00_AREA_DATA_GATE)) return NULL;
   if (range->end > previous->end) previous->end = range->end;
  } else ranges[j++] = *range;
 }
 rangeCount = j;
 for (i = 0; i < rangeCount; ++i) {
  ranges[i].first = gateCount;
  gateCount += (ranges[i].end - ranges[i].start) / sizeof(MGS00_AREA_DATA_GATE);
 }
 areaOffset = (sizeof(*resource) + 15) & ~(size_t)15;
 gateOffset = (areaOffset + header.count * sizeof(MGS00_AREA_DESCRIPTOR) + 15) & ~(size_t)15;
 if (gateCount > (UINT_MAX - gateOffset) / sizeof(*gates)) return NULL;
 bytes = gateOffset + gateCount * sizeof(*gates);
 resource = MEM_Alloc((u_int)bytes, 2, 16);
 if (resource == NULL) return NULL;
 memset(resource, 0, bytes);
 resource->refs = 1;
 resource->count = header.count;
 resource->areas = (MGS00_AREA_DESCRIPTOR *)((u_char *)resource + areaOffset);
 gates = (MGS00_AREA_GATE *)((u_char *)resource + gateOffset);
 for (i = 0; i < rangeCount; ++i) {
  u_int offset, index = ranges[i].first;
  for (offset = ranges[i].start; offset < ranges[i].end;
   offset += sizeof(MGS00_AREA_DATA_GATE), ++index) {
   MGS00_AREA_DATA_GATE packed;
   memcpy(&packed, (u_char const *)data + offset, sizeof(packed));
   if ((packed.type == 0 || packed.type == 1) &&
    (u_int)packed.area >= 64) {
    MEM_Free(resource); return NULL;
   }
   gates[index].position = packed.position;
   gates[index].normal = packed.normal;
   gates[index].radius = packed.radius;
   gates[index].area = packed.area;
   gates[index].type = packed.type;
  }
 }
 for (i = 0; i < header.count; ++i) {
  MGS00_AREA_DATA_ENTRY const *entry = &packedEntry;
  MGS00_AREA_DESCRIPTOR *area = &resource->areas[i];
  read_entry(data, size, i, &packedEntry);
  area->id = entry->id; area->need = entry->need;
  area->gateCount = entry->gateCount; area->resourceCount = entry->resourceCount;
  memcpy(area->resourceIds, entry->resourceIds, sizeof(area->resourceIds));
  if (entry->gateCount == 0) continue;
  {
   int first = 0, last = rangeCount;
   while (first < last) {
    j = first + (last - first) / 2;
    if (ranges[j].start <= entry->gates) first = j + 1;
    else last = j;
   }
   j = first - 1;
   area->gates = gates + ranges[j].first +
    (entry->gates - ranges[j].start) / sizeof(MGS00_AREA_DATA_GATE);
  }
 }
 MEM_LockBlock(resource);
 return resource;
}

MGS00_AREA_RESOURCE *MGS00_ImportAreaLayout(void const *data, u_int size)
{
 MGS00_AREA_DATA_HEADER header;
 MGS00_AREA_RESOURCE *resource;
 GATE_RANGE *ranges;
 if (data == NULL || size < sizeof(header)) return NULL;
 memcpy(&header, data, sizeof(header));
 if (header.count < 0 || (u_int)header.count >
  (size - sizeof(header)) / sizeof(MGS00_AREA_DATA_ENTRY)) return NULL;
 ranges = malloc((header.count ? (size_t)header.count : 1) * sizeof(*ranges));
 if (ranges == NULL) return NULL;
 resource = import_area_layout(data, size, header, ranges);
 free(ranges);
 return resource;
}

void MGS00_RetainAreaResource(MGS00_AREA_RESOURCE *resource)
{
 if (resource != NULL) ++resource->refs;
}

void MGS00_ReleaseAreaResource(MGS00_AREA_RESOURCE *resource)
{
 if (resource != NULL && --resource->refs == 0) {
  MEM_UnlockBlock(resource);
  MEM_Free(resource);
 }
}

MGS00_AREA_LAYOUT *MGS00_CreateAreaLayout(MGS00_AREA_RESOURCE *resource)
{
 MGS00_AREA_LAYOUT *layout;
 size_t offset = (sizeof(*layout) + 15) & ~(size_t)15;
 size_t bytes;
 if (resource == NULL) return NULL;
 bytes = offset + resource->count * sizeof(*layout->areas);
 layout = MEM_Alloc((u_int)bytes, 2, 16);
 if (layout == NULL) return NULL;
 layout->resource = resource;
 layout->areaCount = resource->count;
 layout->areas = (MGS00_AREA_DESCRIPTOR *)((u_char *)layout + offset);
 memcpy(layout->areas, resource->areas, resource->count * sizeof(*layout->areas));
 MGS00_RetainAreaResource(resource);
 MEM_LockBlock(layout);
 return layout;
}

void MGS00_DestroyAreaLayout(MGS00_AREA_LAYOUT *layout)
{
 if (layout != NULL) {
  MGS00_ReleaseAreaResource(layout->resource);
  MEM_UnlockBlock(layout);
  MEM_Free(layout);
 }
}

MGS00_AREA_LAYOUT *MGS00_GetAreaLayout(u_int key)
{
 if( FS_RESID_TYPE( key ) != FS_RESID_AREA_LAYOUT ) return NULL ;
 return MGS00_CreateAreaLayout(FS_GetResourceAttachment(key));
}

static void retain_area(void *resource) { MGS00_RetainAreaResource(resource); }
static void release_area(void *resource) { MGS00_ReleaseAreaResource(resource); }

int MGS00_LoadAreaResource(void const *data, u_int id, int mode, u_int size,
 FS_RESOURCE_OWNER *owner)
{
 MGS00_AREA_RESOURCE *resource;
 (void)id; (void)mode;
 *owner = (FS_RESOURCE_OWNER){0};
 resource = MGS00_ImportAreaLayout(data, size);
 if (resource == NULL) return -1;
 *owner = (FS_RESOURCE_OWNER){resource, retain_area, release_area};
 return 1;
}
