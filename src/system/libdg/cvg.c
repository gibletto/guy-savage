#include "mgs_type.h"
#include "libdg.h"
#include "../libfs/loader_types.h"
#include "../libgv/libgv.h"
#include <limits.h>
#include <stdint.h>
#include <string.h>

typedef struct {
	int count;
	u_int flags;
	u_char reserved[8];
} CVG_FILE_HEADER;

typedef struct _CVG_FILE_GROUP {
	int jointId ;
	int subCount ;
	u_int subOffset ;
	int reserved0c ;
	int pointCount ;
	u_int pointOffset ;
	u_int extraOffset ;
	int reserved1c ;
} CVG_FILE_GROUP ;

typedef struct _CVG_FILE_SUBGROUP {
	u_int jointId ;
	int pointCount ;
	u_int pointOffset ;
	u_int extraOffset ;
} CVG_FILE_SUBGROUP ;

typedef char cvg_file_layout_check[
	sizeof( CVG_FILE_HEADER ) == 16 && sizeof( CVG_FILE_GROUP ) == 32 &&
	sizeof( CVG_FILE_SUBGROUP ) == 16 ? 1 : -1 ] ;

static CVG_FILE_GROUP CvgReadGroup( u_char const *data, int index )
{
	CVG_FILE_GROUP group ;
	memcpy( &group, data + sizeof( CVG_FILE_HEADER ) +
		index * sizeof( group ), sizeof( group ) ) ;
	return group ;
}

static CVG_FILE_SUBGROUP CvgReadSubgroup( u_char const *data,
	u_int offset, int index )
{
	CVG_FILE_SUBGROUP group ;
	memcpy( &group, data + offset + index * sizeof( group ), sizeof( group ) ) ;
	return group ;
}

static int CvgRangeValid( u_int size, u_int offset, int count,
	u_int stride, u_int alignment )
{
	if( count < 0 ) return 0 ;
	if( offset == 0 ) return count == 0 ;
	return offset <= size && offset % alignment == 0 &&
		( u_int )count <= ( size - offset ) / stride ;
}

static int CvgRangesOverlap( u_int first, u_int firstSize,
	u_int second, u_int secondSize )
{
	return firstSize != 0 && secondSize != 0 &&
		first < second + secondSize && second < first + firstSize ;
}

static int CvgDataRangeValid( u_char const *data, u_int size,
	int groupCount, u_int offset, int count, u_int stride, u_int alignment )
{
	CVG_FILE_GROUP group ;
	u_int length, headerSize ;
	int i ;

	if( !CvgRangeValid( size, offset, count, stride, alignment ) ) return 0 ;
	if( offset == 0 ) return 1 ;
	length = count * stride ;
	headerSize = sizeof( CVG_FILE_HEADER ) + groupCount * sizeof( group ) ;
	if( CvgRangesOverlap( offset, length, 0, headerSize ) ) return 0 ;
	for( i = 0 ; i < groupCount ; i++ ){
		group = CvgReadGroup( data, i ) ;
		if( CvgRangesOverlap( offset, length, group.subOffset,
			group.subCount * sizeof( CVG_FILE_SUBGROUP ) ) ) return 0 ;
	}
	return 1 ;
}

static int CvgValidate( u_char const *data, u_int size )
{
	CVG_FILE_HEADER header ;
	CVG_FILE_GROUP group, previous ;
	CVG_FILE_SUBGROUP sub ;
	u_int headerSize ;
	int i, j ;

	if( data == NULL || ( uintptr_t )data % 4 != 0 || size < sizeof( header ) ||
		(uintptr_t)data > UINTPTR_MAX - size ) return 0 ;
	memcpy( &header, data, sizeof( header ) ) ;
	if( !CvgRangeValid( size, sizeof( header ), header.count,
		sizeof( group ), 4 ) ) return 0 ;
	headerSize = sizeof( header ) + header.count * sizeof( group ) ;
	for( i = 0 ; i < header.count ; i++ ){
		group = CvgReadGroup( data, i ) ;
		if( !CvgRangeValid( size, group.subOffset, group.subCount,
			sizeof( sub ), 4 ) ) return 0 ;
		if( CvgRangesOverlap( group.subOffset, group.subCount * sizeof( sub ),
			0, headerSize ) ) return 0 ;
		for( j = 0 ; j < i ; j++ ){
			previous = CvgReadGroup( data, j ) ;
			if( CvgRangesOverlap( group.subOffset, group.subCount * sizeof( sub ),
				previous.subOffset, previous.subCount * sizeof( sub ) ) ) return 0 ;
		}
	}
	for( i = 0 ; i < header.count ; i++ ){
		group = CvgReadGroup( data, i ) ;
		if( !CvgDataRangeValid( data, size, header.count, group.pointOffset,
			group.pointCount, sizeof( SVECTOR ), 2 ) ||
			!CvgDataRangeValid( data, size, header.count, group.extraOffset,
			group.extraOffset != 0, 1, 1 ) ) return 0 ;
		for( j = 0 ; j < group.subCount ; j++ ){
			sub = CvgReadSubgroup( data, group.subOffset, j ) ;
			if( !CvgDataRangeValid( data, size, header.count, sub.pointOffset,
				sub.pointCount, sizeof( SVECTOR ), 2 ) ||
				!CvgDataRangeValid( data, size, header.count, sub.extraOffset,
				sub.extraOffset != 0, 1, 1 ) ) return 0 ;
		}
	}
	return 1 ;
}

static void const *CvgPointer( u_char const *data, u_int offset )
{
	return offset == 0 ? NULL : data + offset ;
}

int FS_LoadCvg( void *data, u_int id, int mode, u_int size )
{
	(void)id;
	(void)mode;
	return CvgValidate( data, size ) ? 1 : -1;
}

static void CvgRelease( void *owner )
{
	MEM_Free( owner );
}

AN_CHUNKC_HEADER const *DG_GetVertexGroups( u_int modelId )
{
	u_int key = (modelId & 0x00ffffffU) | 0x20000000U;
	FS_RESOURCE resource = FS_GetResource( key );
	u_char const *bytes = resource.data;
	AN_CHUNKC_HEADER *header = FS_GetResourceAttachment( key );
	CVG_FILE_HEADER file;
	AN_CHUNKC_ENTRY *entry ;
	AN_CHUNKC_SUBENTRY *sub ;
	CVG_FILE_GROUP group ;
	CVG_FILE_SUBGROUP subgroup ;
	u_long64 subCount = 0, allocationSize;
	int i, j ;

	if( header != NULL ) return header;
	if( !CvgValidate( bytes, resource.size ) ) return NULL;
	memcpy( &file, bytes, sizeof(file) );
	for( i = 0; i < file.count; ++i ) subCount += CvgReadGroup( bytes, i ).subCount;
	allocationSize = sizeof(*header) + (u_long64)file.count * sizeof(*entry) + subCount * sizeof(*sub);
	if( allocationSize > UINT_MAX ) return NULL;
	header = MEM_Alloc( (u_int)allocationSize, 2, 16 );
	if( header == NULL ) return NULL;
	memset( header, 0, (size_t)allocationSize );
	header->count = file.count;
	header->flags = file.flags;
	memcpy( header->reserved08, file.reserved, sizeof(file.reserved) );
	header->groups = (AN_CHUNKC_ENTRY *)(header + 1);
	entry = header->groups;
	sub = (AN_CHUNKC_SUBENTRY *)(entry + file.count);
	for( i = 0 ; i < header->count ; i++, entry++ ){
		group = CvgReadGroup( bytes, i ) ;
		entry->jointId = group.jointId;
		entry->subCount = group.subCount;
		entry->pointCount = group.pointCount;
		entry->reserved0c = group.reserved0c;
		entry->reserved1c = group.reserved1c;
		entry->points = CvgPointer( bytes, group.pointOffset ) ;
		entry->extra = CvgPointer( bytes, group.extraOffset ) ;
		entry->subEntries = group.subOffset == 0 ? NULL : sub;
		for( j = 0 ; j < group.subCount ; j++, sub++ ){
			subgroup = CvgReadSubgroup( bytes, group.subOffset, j ) ;
			sub->jointId = subgroup.jointId;
			sub->pointCount = subgroup.pointCount;
			sub->points = CvgPointer( bytes, subgroup.pointOffset ) ;
			sub->dataB = CvgPointer( bytes, subgroup.extraOffset ) ;
		}
	}
	if( FS_SetResourceAttachment( key, resource.data, header, CvgRelease ) < 0 ){
		MEM_Free( header );
		return NULL;
	}
	return header;
}
