#ifndef __AN_MODEL_FILE_H__
#define __AN_MODEL_FILE_H__

#include "../../include/mgs_type.h"

typedef struct _MDC_FILE_HEADER {
	u_int magic ;
	int matrixCount, partCount, unitCount ;
	u_int textureId, skeletonOffset, partOffset, unitOffset ;
	FVECTOR boundMin, boundMax ;
} MDC_FILE_HEADER ;

typedef struct _MDB_FILE_HEADER {
	u_int magic, unknown04 ;
	int partCount, unitCount ;
	u_int textureId, partOffset, unitOffset, unknown1c ;
	FVECTOR boundMin, boundMax ;
} MDB_FILE_HEADER ;

typedef struct _MODEL_FILE_PART {
	int jointId ;
	u_int flags ;
	int parentIndex, unknown ;
} MODEL_FILE_PART ;

typedef struct _MODEL_FILE_SKELETON {
	u_int unknown[ 2 ] ;
	int parentIndex, reserved ;
	FVECTOR translation, boundOffset, boundMin, boundMax ;
} MODEL_FILE_SKELETON ;

typedef struct _MODEL_FILE_UNIT {
	int jointId ;
	u_int flags ;
	int packetCount ;
	u_int packetOffset ;
	u_char attributes[ 48 ] ;
} MODEL_FILE_UNIT ;

typedef struct _MDC_FILE_UNIT_ATTRIBUTES {
	int paletteCount ;
	u_int unknown ;
	u_char paletteIndex[ 8 ] ;
	u_char reserved[ 32 ] ;
} MDC_FILE_UNIT_ATTRIBUTES ;

typedef struct _MDB_FILE_UNIT_ATTRIBUTES {
	FVECTOR boundMin, boundMax, translation ;
} MDB_FILE_UNIT_ATTRIBUTES ;

typedef struct _MODEL_FILE_MESH_PACKET {
	u_int flags ;
	int vertexCount, stride ;
	u_int textureId[ 3 ], vertexOffset, colorOffset ;
} MODEL_FILE_MESH_PACKET ;

typedef struct _MODEL_FILE_SKIN_PACKET {
	u_short flags, influenceCount ;
	u_char paletteIndex[ 8 ] ;
	u_short vertexCount, stride ;
	u_int textureId[ 3 ], vertexOffset ;
} MODEL_FILE_SKIN_PACKET ;

typedef char model_serialized_layout_check[
	sizeof( MDC_FILE_HEADER ) == 64 && sizeof( MDB_FILE_HEADER ) == 64 &&
	sizeof( MODEL_FILE_PART ) == 16 && sizeof( MODEL_FILE_SKELETON ) == 80 &&
	sizeof( MODEL_FILE_UNIT ) == 64 &&
	sizeof( MDC_FILE_UNIT_ATTRIBUTES ) == 48 && sizeof( MDB_FILE_UNIT_ATTRIBUTES ) == 48 &&
	sizeof( MODEL_FILE_MESH_PACKET ) == 32 && sizeof( MODEL_FILE_SKIN_PACKET ) == 32 &&
	offsetof( MDC_FILE_HEADER, skeletonOffset ) == 20 &&
	offsetof( MDB_FILE_HEADER, partOffset ) == 20 &&
	offsetof( MODEL_FILE_SKELETON, translation ) == 16 &&
	offsetof( MODEL_FILE_UNIT, attributes ) == 16 &&
	offsetof( MDC_FILE_UNIT_ATTRIBUTES, paletteIndex ) == 8 &&
	offsetof( MODEL_FILE_MESH_PACKET, vertexOffset ) == 24 &&
	offsetof( MODEL_FILE_SKIN_PACKET, vertexOffset ) == 28 ? 1 : -1 ] ;

#endif
