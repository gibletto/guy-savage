#ifndef HZD_TRAP_DATA_H
#define HZD_TRAP_DATA_H

#include "libhzx.h"
#include "../libfs/loader_types.h"
#include <stddef.h>

typedef struct { u_char bytes[2]; } HZD_TRAP_U16_DISK;
typedef struct { u_char bytes[4]; } HZD_TRAP_U32_DISK;
typedef struct { HZD_TRAP_U32_DISK component[4]; } HZD_TRAP_VECTOR_DISK;

typedef struct {
    HZD_TRAP_U16_DISK version, trapCount, pointCount, reserved;
    HZD_TRAP_U32_DISK pointsOffset, trapsOffset;
} HZD_TRAP_HEADER_DISK;

typedef struct {
    HZD_TRAP_VECTOR_DISK position, opaque;
} HZD_TRAP_POINT_DISK;

typedef struct {
    HZD_TRAP_VECTOR_DISK bmin, bmax;
    HZD_TRAP_U32_DISK nameHash, flags, opaque[2];
} HZD_TRAP_ENTRY_DISK;

typedef char HZD_TRAP_HEADER_DISK_check[(sizeof(HZD_TRAP_HEADER_DISK)==16 && offsetof(HZD_TRAP_HEADER_DISK,trapCount)==2 && offsetof(HZD_TRAP_HEADER_DISK,pointCount)==4 && offsetof(HZD_TRAP_HEADER_DISK,reserved)==6 && offsetof(HZD_TRAP_HEADER_DISK,pointsOffset)==8 && offsetof(HZD_TRAP_HEADER_DISK,trapsOffset)==12)?1:-1];
typedef char HZD_TRAP_POINT_DISK_check[(sizeof(HZD_TRAP_POINT_DISK)==32 && offsetof(HZD_TRAP_POINT_DISK,opaque)==16)?1:-1];
typedef char HZD_TRAP_ENTRY_DISK_check[(sizeof(HZD_TRAP_ENTRY_DISK)==48 && offsetof(HZD_TRAP_ENTRY_DISK,bmax)==16 && offsetof(HZD_TRAP_ENTRY_DISK,nameHash)==32 && offsetof(HZD_TRAP_ENTRY_DISK,flags)==36 && offsetof(HZD_TRAP_ENTRY_DISK,opaque)==40)?1:-1];

struct _HZD_TRAP_RESOURCE {
    HZD_HAZARD_REG registry;
    u_int references;
    const void *source;
    u_int sourceSize;
    u_short reservedHeader;
    u_short listenerCount;
    HZD_LISTENER listeners[HZD_MAX_LISTENERS];
};

int HZD_LoadTrapResource(const void *data,u_int id,int mode,u_int size,FS_RESOURCE_OWNER *owner);

#endif
