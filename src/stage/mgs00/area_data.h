#ifndef MGS00_AREA_DATA_H
#define MGS00_AREA_DATA_H

#include "../../include/mgs_type.h"

typedef struct {
 int count;
 u_int unknown[3];
} MGS00_AREA_DATA_HEADER;

typedef struct {
 u_long64 id, need;
 u_int unknown10[6];
 int area, type;
 u_int unknown30;
 int gateCount, resourceCount;
 u_int gates;
 u_int resourceIds[16];
 u_int resources[16];
} MGS00_AREA_DATA_ENTRY;

typedef struct {
 FVECTOR position, normal;
 float radius;
 u_int unknown24;
 int area, type;
} MGS00_AREA_DATA_GATE;

typedef char mgs00_area_data_layout_check[
 sizeof(MGS00_AREA_DATA_HEADER) == 0x10 &&
 sizeof(MGS00_AREA_DATA_ENTRY) == 0xc0 &&
 offsetof(MGS00_AREA_DATA_ENTRY, gates) == 0x3c &&
 offsetof(MGS00_AREA_DATA_ENTRY, resourceIds) == 0x40 &&
 sizeof(MGS00_AREA_DATA_GATE) == 0x30 ? 1 : -1];

#endif
