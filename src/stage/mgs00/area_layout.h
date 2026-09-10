#ifndef MGS00_AREA_LAYOUT_H
#define MGS00_AREA_LAYOUT_H

#include "../../include/mgs_type.h"
#include "../../system/libfs/loader_types.h"

#define MGS00_AREA_LOAD_MAX 16

typedef struct _MGS00_AREA_RESOURCE MGS00_AREA_RESOURCE;

typedef struct {
 FVECTOR position, normal;
 float radius;
 int area, type;
} MGS00_AREA_GATE;

typedef struct {
 u_long64 id, need;
 int gateCount, resourceCount;
 MGS00_AREA_GATE const *gates;
 u_int resourceIds[MGS00_AREA_LOAD_MAX];
 void *resources[MGS00_AREA_LOAD_MAX];
} MGS00_AREA_DESCRIPTOR;

typedef struct {
 MGS00_AREA_RESOURCE *resource;
 int areaCount;
 MGS00_AREA_DESCRIPTOR *areas;
} MGS00_AREA_LAYOUT;

MGS00_AREA_RESOURCE *MGS00_ImportAreaLayout(void const *data, u_int size);
void MGS00_RetainAreaResource(MGS00_AREA_RESOURCE *resource);
void MGS00_ReleaseAreaResource(MGS00_AREA_RESOURCE *resource);
MGS00_AREA_LAYOUT *MGS00_CreateAreaLayout(MGS00_AREA_RESOURCE *resource);
void MGS00_DestroyAreaLayout(MGS00_AREA_LAYOUT *layout);
MGS00_AREA_LAYOUT *MGS00_GetAreaLayout(u_int key);
int MGS00_LoadAreaResource(void const *data, u_int id, int mode, u_int size,
 FS_RESOURCE_OWNER *owner);

#endif
