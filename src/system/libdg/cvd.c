#include "cvd.h"
#include "../libfs/loader_types.h"
#include "../libgv/libgv.h"
#include <limits.h>
#include <stdint.h>
#include <string.h>

typedef struct _CVD_FILE_HEADER {
	u_int magic, flags ;
	int modelCount, mapCount ;
	u_int modelOffset, mapOffset ;
} CVD_FILE_HEADER ;

typedef struct _CVD_FILE_MODEL {
	int id, vertexCount ;
	u_int vertexOffset, normalOffset ;
	u_int unknown[ 3 ] ;
	u_int skinOffset ;
} CVD_FILE_MODEL ;

typedef struct _CVD_FILE_MAP {
	u_int unknown ;
	int modelId, packetCount ;
	u_int packetOffset ;
} CVD_FILE_MAP ;

typedef struct _CVD_FILE_PACKET {
	int indexCount ;
	u_int indexOffset ;
} CVD_FILE_PACKET ;

typedef char cvd_layout_check[
	sizeof( CVD_FILE_HEADER ) == 24 && sizeof( CVD_FILE_MODEL ) == 32 &&
	sizeof( CVD_FILE_MAP ) == 16 && sizeof( CVD_FILE_PACKET ) == 8 &&
	sizeof( AN_CVD_INFLUENCE ) == 2 && sizeof( AN_CVD_SKIN ) == 8 ? 1 : -1 ] ;

static CVD_FILE_MODEL CvdReadModel( u_char const *data,
	CVD_FILE_HEADER const *header, int index )
{
	CVD_FILE_MODEL model ;
	memcpy( &model, data + header->modelOffset +
		( u_int )index * sizeof( model ), sizeof( model ) ) ;
	return model ;
}

static CVD_FILE_MAP CvdReadMap( u_char const *data,
	CVD_FILE_HEADER const *header, int index )
{
	CVD_FILE_MAP map ;
	memcpy( &map, data + header->mapOffset +
		( u_int )index * sizeof( map ), sizeof( map ) ) ;
	return map ;
}

static CVD_FILE_PACKET CvdReadPacket( u_char const *data,
	CVD_FILE_MAP const *map, int index )
{
	CVD_FILE_PACKET packet ;
	memcpy( &packet, data + map->packetOffset +
		( u_int )index * sizeof( packet ), sizeof( packet ) ) ;
	return packet ;
}

static int CvdRangeValid( u_int size, u_int offset, int count,
	u_int stride, u_int alignment )
{
	if( count < 0 ) return 0 ;
	if( offset == 0 ) return count == 0 ;
	return offset <= size && offset % alignment == 0 &&
		( u_int )count <= ( size - offset ) / stride ;
}

static int CvdRangesOverlap( u_int first, u_int firstSize,
	u_int second, u_int secondSize )
{
	return firstSize != 0 && secondSize != 0 &&
		first < second + secondSize && second < first + firstSize ;
}

static int CvdOverlapsHeader( CVD_FILE_HEADER const *header,
	u_int offset, u_int length )
{
	return CvdRangesOverlap( offset, length, 0, sizeof( *header ) ) ||
		CvdRangesOverlap( offset, length, header->modelOffset,
			header->modelCount * sizeof( CVD_FILE_MODEL ) ) ||
		CvdRangesOverlap( offset, length, header->mapOffset,
			header->mapCount * sizeof( CVD_FILE_MAP ) ) ;
}

static int CvdMetadataValid( u_char const *data, u_int size,
	CVD_FILE_HEADER const *header )
{
	CVD_FILE_MAP map, previous ;
	u_int modelSize, mapSize, packetSize ;
	int i, j ;

	if( !CvdRangeValid( size, header->modelOffset, header->modelCount,
		sizeof( CVD_FILE_MODEL ), 4 ) ||
		!CvdRangeValid( size, header->mapOffset, header->mapCount,
		sizeof( map ), 4 ) ) return 0 ;
	modelSize = header->modelCount * sizeof( CVD_FILE_MODEL ) ;
	mapSize = header->mapCount * sizeof( map ) ;
	if( CvdRangesOverlap( header->modelOffset, modelSize, 0, sizeof( *header ) ) ||
		CvdRangesOverlap( header->mapOffset, mapSize, 0, sizeof( *header ) ) ||
		CvdRangesOverlap( header->modelOffset, modelSize,
			header->mapOffset, mapSize ) ) return 0 ;
	for( i = 0 ; i < header->mapCount ; i++ ){
		map = CvdReadMap( data, header, i ) ;
		if( !CvdRangeValid( size, map.packetOffset, map.packetCount,
			sizeof( CVD_FILE_PACKET ), 4 ) ) return 0 ;
		packetSize = map.packetCount * sizeof( CVD_FILE_PACKET ) ;
		if( CvdOverlapsHeader( header, map.packetOffset, packetSize ) ) return 0 ;
		for( j = 0 ; j < i ; j++ ){
			previous = CvdReadMap( data, header, j ) ;
			if( CvdRangesOverlap( map.packetOffset, packetSize,
				previous.packetOffset,
				previous.packetCount * sizeof( CVD_FILE_PACKET ) ) ) return 0 ;
		}
	}
	return 1 ;
}

static int CvdDataRangeValid( u_char const *data, u_int size,
	CVD_FILE_HEADER const *header, u_int offset, int count,
	u_int stride, u_int alignment )
{
	CVD_FILE_MAP map ;
	u_int length ;
	int i ;

	if( !CvdRangeValid( size, offset, count, stride, alignment ) ) return 0 ;
	length = ( u_int )count * stride ;
	if( CvdOverlapsHeader( header, offset, length ) ) return 0 ;
	for( i = 0 ; i < header->mapCount ; i++ ){
		map = CvdReadMap( data, header, i ) ;
		if( CvdRangesOverlap( offset, length, map.packetOffset,
			map.packetCount * sizeof( CVD_FILE_PACKET ) ) ) return 0 ;
	}
	return 1 ;
}

static int CvdModelLimit( u_char const *data,
	CVD_FILE_HEADER const *header, int id )
{
	CVD_FILE_MODEL model ;
	int limit = -1 ;
	int i ;

	for( i = 0 ; i < header->modelCount ; i++ ){
		model = CvdReadModel( data, header, i ) ;
		if( model.id == id && ( limit < 0 || model.vertexCount < limit ) ){
			limit = model.vertexCount ;
		}
	}
	return limit ;
}

static int CvdValidate( u_char const *data, u_int size,
	CVD_FILE_HEADER *header )
{
	CVD_FILE_MODEL model ;
	CVD_FILE_MAP map ;
	CVD_FILE_PACKET packet ;
	u_short index ;
	int i, j, k, limit ;

	if( data == NULL || ( uintptr_t )data % 4 != 0 || size < sizeof( *header ) ||
		( uintptr_t )data > UINTPTR_MAX - size ) return 0 ;
	memcpy( header, data, sizeof( *header ) ) ;
	if( header->magic != AN_MAGIC_CVD || !CvdMetadataValid( data, size, header ) ) return 0 ;
	for( i = 0 ; i < header->modelCount ; i++ ){
		model = CvdReadModel( data, header, i ) ;
		if( model.vertexCount < 0 ) return 0 ;
		if( model.vertexOffset != 0 && !CvdDataRangeValid( data, size, header,
			model.vertexOffset, model.vertexCount, sizeof( SVECTOR ), 2 ) ) return 0 ;
		if( model.normalOffset != 0 && !CvdDataRangeValid( data, size, header,
			model.normalOffset, model.vertexCount, sizeof( SVECTOR ), 2 ) ) return 0 ;
		if( model.skinOffset != 0 && !CvdDataRangeValid( data, size, header,
			model.skinOffset, model.vertexCount, sizeof( AN_CVD_SKIN ), 1 ) ) return 0 ;
		for( j = 0 ; j < 3 ; j++ ){
			if( model.unknown[ j ] != 0 && !CvdDataRangeValid( data, size, header,
				model.unknown[ j ], 1, 1, 1 ) ) return 0 ;
		}
	}
	for( i = 0 ; i < header->mapCount ; i++ ){
		map = CvdReadMap( data, header, i ) ;
		limit = CvdModelLimit( data, header, map.modelId ) ;
		for( j = 0 ; j < map.packetCount ; j++ ){
			packet = CvdReadPacket( data, &map, j ) ;
			if( !CvdDataRangeValid( data, size, header, packet.indexOffset,
				packet.indexCount, sizeof( index ), 2 ) ) return 0 ;
			if( packet.indexCount != 0 && limit < 0 ) return 0 ;
			for( k = 0 ; k < packet.indexCount ; k++ ){
				memcpy( &index, data + packet.indexOffset + ( u_int )k * sizeof( index ),
					sizeof( index ) ) ;
				if( ( index & AN_CVD_INDEX_MASK ) >= ( u_int )limit ) return 0 ;
			}
		}
	}
	return 1 ;
}

static void const *CvdPointer( u_char const *data, u_int offset )
{
	return offset == 0 ? NULL : data + offset ;
}

int FS_LoadCvd( void *data, u_int id, int mode, u_int size )
{
	CVD_FILE_HEADER header;
	(void)mode;
	if( id & 0x80000000U ) return 1;
	return CvdValidate( data, size, &header ) ? 1 : -1;
}

static void CvdRelease( void *owner )
{
	MEM_Free( owner );
}

AN_CVD const *DG_GetCvd( u_int modelId )
{
	u_int key = (modelId & 0x00ffffffU) | 0x1d000000U;
	FS_RESOURCE resource = FS_GetResource( key );
	u_char const *bytes = resource.data;
	AN_CVD *cvd = FS_GetResourceAttachment( key );
	AN_CVD_MODEL *model ;
	AN_CVD_MAP *map ;
	AN_CVD_PACKET *packets;
	CVD_FILE_HEADER header ;
	CVD_FILE_MODEL modelFile ;
	CVD_FILE_MAP mapFile ;
	CVD_FILE_PACKET packet ;
	u_long64 packetCount = 0, allocationSize;
	int i, j ;

	if( cvd != NULL ) return cvd;
	if( !CvdValidate( bytes, resource.size, &header ) ) return NULL;
	for( i = 0; i < header.mapCount; ++i ) packetCount += CvdReadMap( bytes, &header, i ).packetCount;
	allocationSize = sizeof(*cvd) + (u_long64)header.modelCount * sizeof(*model) +
		(u_long64)header.mapCount * sizeof(*map) + packetCount * sizeof(*packets);
	if( allocationSize > UINT_MAX ) return NULL;
	cvd = MEM_Alloc( (u_int)allocationSize, 2, 16 );
	if( cvd == NULL ) return NULL;
	memset( cvd, 0, (size_t)allocationSize );
	model = (AN_CVD_MODEL *)(cvd + 1);
	map = (AN_CVD_MAP *)(model + header.modelCount);
	packets = (AN_CVD_PACKET *)(map + header.mapCount);
	cvd->magic = header.magic;
	cvd->flags = header.flags;
	cvd->modelCount = header.modelCount;
	cvd->mapCount = header.mapCount;
	cvd->models = header.modelOffset == 0 ? NULL : model;
	cvd->maps = header.mapOffset == 0 ? NULL : map;
	for( i = 0 ; i < header.modelCount ; i++ ){
		modelFile = CvdReadModel( bytes, &header, i ) ;
		model->id = modelFile.id;
		model->vertexCount = modelFile.vertexCount;
		model->vertices = CvdPointer( bytes, modelFile.vertexOffset ) ;
		model->normals = CvdPointer( bytes, modelFile.normalOffset ) ;
		model->skin = CvdPointer( bytes, modelFile.skinOffset ) ;
		for( j = 0 ; j < 3 ; j++ ){
			model->unknown[ j ] = CvdPointer( bytes, modelFile.unknown[ j ] ) ;
		}
		model++;
	}
	for( i = 0 ; i < header.mapCount ; i++ ){
		mapFile = CvdReadMap( bytes, &header, i ) ;
		map->unknown = mapFile.unknown;
		map->modelId = mapFile.modelId;
		map->packetCount = mapFile.packetCount;
		map->packets = mapFile.packetOffset == 0 ? NULL : packets;
		for( j = 0 ; j < mapFile.packetCount ; j++ ){
			packet = CvdReadPacket( bytes, &mapFile, j ) ;
			packets->indexCount = packet.indexCount;
			packets->indices = CvdPointer( bytes, packet.indexOffset ) ;
			packets++;
		}
		map++;
	}
	if( FS_SetResourceAttachment( key, resource.data, cvd, CvdRelease ) < 0 ){
		MEM_Free( cvd );
		return NULL;
	}
	return cvd;
}
