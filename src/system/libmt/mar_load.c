#include "libmt.h"
#include "../libfs/loader_types.h"
#include "../libgv/libgv.h"
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "motion_types.h"

typedef struct _MAR_FILE_HEADER {
	int magic, joints, motionCount, headerSize ;
	u_int flags, jointTable, translationTable, motionTable ;
} MAR_FILE_HEADER ;

typedef struct _MAR_FILE_ENTRY {
	u_int offset ;
	int name ;
} MAR_FILE_ENTRY ;

typedef struct _MT3_FILE_RECORD {
	int name, flags, tick, length ;
	u_int archiveOffset ;
	int archiveShorts, joints ;
	u_int jointMask[ 4 ] ;
	u_char widths[ 4 ] ;
	int root, move, turn, fix ;
} MT3_FILE_RECORD ;

typedef struct _SAR_FILE_HEADER {
	int format, count, size, pad[ 5 ] ;
} SAR_FILE_HEADER ;

typedef struct _SAR_FILE_ENTRY {
	int id ;
	u_int offset ;
	int size, headerSize ;
} SAR_FILE_ENTRY ;

typedef struct _FAR_FILE_HEADER {
	int format, id, joints, pad0, patterns, masks, motions, pad1 ;
	u_int patternOffset ;
	int maskOffset ;
	u_int motionOffset ;
	int pad2 ;
} FAR_FILE_HEADER ;

typedef struct _FAR_FILE_MOTION {
	int id, frames ;
	u_int offset ;
	int pad ;
} FAR_FILE_MOTION ;

typedef struct _FPK_FILE_HEADER {
	int format, count, size ;
	u_int dataOffset ;
} FPK_FILE_HEADER ;

typedef struct _FPK_FILE_ENTRY {
	int id ;
	u_int offset ;
	int size, joints ;
} FPK_FILE_ENTRY ;

typedef struct _MOTION_SOURCE {
	u_char const *data ;
	u_int size, table, base, count ;
	int archive, ordered ;
} MOTION_SOURCE ;

typedef char motion_file_layout_check[
	sizeof( MAR_FILE_HEADER ) == 32 && sizeof( MAR_FILE_ENTRY ) == 8 &&
	sizeof( MT3_FILE_RECORD ) == 64 &&
	sizeof( SAR_FILE_HEADER ) == 32 &&
	sizeof( SAR_FILE_ENTRY ) == 16 && sizeof( FAR_FILE_HEADER ) == 48 &&
	sizeof( FAR_FILE_MOTION ) == 16 && sizeof( FPK_FILE_HEADER ) == 16 &&
	sizeof( FPK_FILE_ENTRY ) == 16 &&
	sizeof( MT_ROOT_KEY ) == 8 && offsetof( MT_ROOT_KEY, deltaX ) == 2 &&
	offsetof( MT_ROOT_KEY, height ) == 4 && offsetof( MT_ROOT_KEY, deltaZ ) == 6 ? 1 : -1 ] ;

static int MotionBufferValid( void const *data, u_int size, u_int minimum )
{
	return data != NULL && ( uintptr_t )data % 4 == 0 &&
		size >= minimum && ( uintptr_t )data <= UINTPTR_MAX - size ;
}

static int MotionRangeValid( u_int size, u_int offset, int count,
	u_int stride, u_int alignment )
{
	return count >= 0 && offset <= size && offset % alignment == 0 &&
		( u_int )count <= ( size - offset ) / stride ;
}

static u_int MotionWord( u_char const *data, u_int offset )
{
	u_int value ;
	memcpy( &value, data + offset, sizeof( value ) ) ;
	return value ;
}

static int MotionControlValid( MOTION_SOURCE const *source,
	u_long64 first, u_long64 last )
{
	u_long64 field ;
	u_int low, high, index ;

	if( !source->archive ) return last <= 16 || first >= 20 ;
	if( first < 32 && last > 20 ) return 0 ;
	if( first < source->table + source->count * sizeof( MAR_FILE_ENTRY ) &&
	    last > source->table ) return 0 ;
	low = 0 ;
	high = source->count ;
	if( source->ordered ){
		while( low < high ){
			index = low + ( high - low ) / 2 ;
			field = ( u_long64 )source->base + 16 +
				MotionWord( source->data, source->table + index * sizeof( MAR_FILE_ENTRY ) ) ;
			if( field + 4 <= first ) low = index + 1 ;
			else high = index ;
		}
		if( low == source->count ) return 1 ;
		field = ( u_long64 )source->base + 16 +
			MotionWord( source->data, source->table + low * sizeof( MAR_FILE_ENTRY ) ) ;
		return field >= last ;
	}
	for( index = 0 ; index < source->count ; index++ ){
		field = ( u_long64 )source->base + 16 +
			MotionWord( source->data, source->table + index * sizeof( MAR_FILE_ENTRY ) ) ;
		if( first < field + 4 && last > field ) return 0 ;
	}
	return 1 ;
}

static int MotionReadBits( MOTION_SOURCE const *source,
	u_long64 bit, u_int width, u_int *value )
{
	u_long64 offset = ( bit / 16 ) * 2 ;
	u_int shift = ( u_int )bit & 15 ;
	u_int count = shift + width > 32 ? 6 : 4 ;
	u_long64 packed = 0 ;

	if( offset > source->size || count > source->size - offset ) return 0 ;
	if( !MotionControlValid( source, bit / 8, ( bit + width + 7 ) / 8 ) ) return 0 ;
	memcpy( &packed, source->data + ( u_int )offset, count ) ;
	*value = ( u_int )( packed >> shift ) & ( ( 1U << width ) - 1 ) ;
	return 1 ;
}

static int MotionPackedTrackValid( MOTION_SOURCE const *source,
	u_int offset, int duration, u_int width, int quaternion )
{
	u_long64 bit = ( u_long64 )offset * 8 ;
	u_int time = 0, length, value ;
	int component ;

	while( time < ( u_int )duration ){
		if( !MotionReadBits( source, bit, 8, &length ) ) return 0 ;
		bit += 8 ;
		for( component = 0 ; component < 3 ; component++ ){
			if( !MotionReadBits( source, bit, width, &value ) ) return 0 ;
			bit += width ;
		}
		if( quaternion ){
			if( !MotionReadBits( source, bit, 3, &value ) ) return 0 ;
			bit += 3 ;
		}
		time += length ;
	}
	return 1 ;
}

static int MotionFixedTrackValid( MOTION_SOURCE const *source,
	u_int offset, int duration, u_int stride, int joints )
{
	u_short length ;
	short joint ;
	u_int time = 0 ;

	while( time < ( u_int )duration ){
		if( offset > source->size || stride > source->size - offset ||
		    !MotionControlValid( source, offset, ( u_long64 )offset + ( stride == 4 ? 4 : 2 ) ) ) return 0 ;
		memcpy( &length, source->data + offset, sizeof( length ) ) ;
		if( stride == 4 ){
			memcpy( &joint, source->data + offset + 2, sizeof( joint ) ) ;
			if( joint < -1 || joint >= joints ) return 0 ;
		}
		time += length ;
		offset += stride ;
	}
	return 1 ;
}

static int MotionStreamOffset( u_int size, u_int archive,
	int offset, u_int *result )
{
	if( offset < 0 || ( u_int )offset > ( size - archive ) / 2 ) return 0 ;
	*result = archive + ( u_int )offset * 2 ;
	return 1 ;
}

static int MotionMt3Valid( MOTION_SOURCE const *source,
	u_int offset, int jointLimit, u_int *headerEnd )
{
	MT3_FILE_RECORD file ;
	u_char const *data = source->data ;
	u_int size = source->size ;
	u_int count, table, archive, stream, index, width, field, frame ;
	u_int value, moveBits ;
	u_long64 bit ;

	if( !MotionRangeValid( size, offset, 1, sizeof( file ), 4 ) ) return 0 ;
	memcpy( &file, data + offset, sizeof( file ) ) ;
	if( file.joints < 0 || file.joints > jointLimit ||
	    file.tick <= 0 || file.length <= 0 || file.length > INT_MAX / file.tick ||
	    file.widths[ 0 ] == 0 || file.widths[ 0 ] > 31 ||
	    file.widths[ 1 ] == 0 || file.widths[ 1 ] > 31 ) return 0 ;
	count = ( u_int )file.joints ;
	if( file.flags & 0x40 ){
		if( count > INT_MAX / 2 ) return 0 ;
		count *= 2 ;
	}
	table = offset + sizeof( file ) ;
	if( !MotionRangeValid( size, table, ( int )count, sizeof( u_int ), 4 ) ) return 0 ;
	*headerEnd = table + count * sizeof( u_int ) ;
	if( file.archiveOffset > size - offset ||
	    file.archiveOffset < *headerEnd - offset ) return 0 ;
	archive = offset + file.archiveOffset ;
	if( !MotionRangeValid( size, archive, file.archiveShorts, 2, 2 ) ) return 0 ;
	for( index = 0 ; index < count ; index++ ){
		field = MotionWord( data, table + index * sizeof( u_int ) ) ;
		if( !MotionStreamOffset( size, archive, ( int )field, &stream ) ) return 0 ;
		if( index < ( u_int )file.joints ){
			if( !( file.flags & 2 ) ) continue ;
			width = index < 128 ? ( file.jointMask[ index / 32 ] >> ( index % 32 ) ) & 1 : 0 ;
			if( !MotionPackedTrackValid( source, stream, file.length,
				file.widths[ width ], 1 ) ) return 0 ;
		}else if( !MotionPackedTrackValid( source, stream, file.length, 16, 0 ) ){
			return 0 ;
		}
	}
	if( file.flags & ( 1 | 0x20 ) ){
		if( !MotionStreamOffset( size, archive, file.move, &stream ) ) return 0 ;
		if( file.flags & 1 ){
			if( !MotionRangeValid( size, stream, 2, 2, 2 ) ||
			    !MotionControlValid( source, stream, ( u_long64 )stream + 4 ) ) return 0 ;
			moveBits = MotionWord( data, stream ) >> 16 ;
			bit = ( u_long64 )( stream + 4 ) * 8 ;
			for( index = 0 ; index < 3 ; index++ ){
				if( ( ( moveBits >> ( index * 4 ) ) & 15 ) == 0 ) return 0 ;
			}
			for( frame = 0 ; frame <= ( u_int )file.length ; frame++ ){
				for( index = 0 ; index < 3 ; index++ ){
					width = ( moveBits >> ( index * 4 ) ) & 15 ;
					if( !MotionReadBits( source, bit, width, &value ) ) return 0 ;
					bit += width ;
				}
			}
		}
		if( file.flags & 0x20 ){
			if( !MotionRangeValid( size, stream, 3, 2, 2 ) ||
			    !MotionControlValid( source, stream, ( u_long64 )stream + 6 ) ||
			    !MotionPackedTrackValid( source, stream + 6, file.length, 16, 0 ) ) return 0 ;
		}
	}
	if( file.flags & 0x10 ){
		if( file.root < 0 || file.fix < file.root || file.fix > file.archiveShorts ||
		    ( file.fix - file.root ) % 4 != 0 ) return 0 ;
		if( !MotionStreamOffset( size, archive, file.root, &stream ) ) return 0 ;
		count = ( u_int )( file.fix - file.root ) / 4 ;
		for( index = 0 ; index < count ; index++ ){
			u_short duration ;
			memcpy( &duration, data + stream, sizeof( duration ) ) ;
			if( duration == 0 ) return 0 ;
			if( !MotionControlValid( source, stream, ( u_long64 )stream + sizeof( MT_ROOT_KEY ) ) ) return 0 ;
			stream += sizeof( MT_ROOT_KEY ) ;
		}
	}
	if( file.flags & 4 ){
		if( !MotionStreamOffset( size, archive, file.fix, &stream ) ||
		    !MotionFixedTrackValid( source, stream, file.length, 4, jointLimit ) ) return 0 ;
	}
	return 1 ;
}

static int MotionMarValid( u_char const *data, u_int size,
	MAR_FILE_HEADER *header, u_int *table )
{
	u_int index, previous, offset, end, other, otherEnd ;
	MOTION_SOURCE source = { data, size, 0, 0, 0, 0, 1 } ;

	if( !MotionBufferValid( data, size, sizeof( *header ) ) ) return 0 ;
	memcpy( header, data, sizeof( *header ) ) ;
	if( header->magic != MT_MAR_MAGIC ){
		return MotionMt3Valid( &source, 0, INT_MAX, &end ) ;
	}
	if( header->joints < 0 || header->motionCount < 0 || header->headerSize < 0 ||
	    ( u_int )header->headerSize > size ) return 0 ;
	*table = sizeof( *header ) ;
	if( header->flags & MT_MAR_SPLIT_TABLES ){
		if( !MotionRangeValid( size, *table, header->joints, 8, 4 ) ) return 0 ;
		*table += ( u_int )header->joints * 8 ;
	}
	if( !MotionRangeValid( size, *table, header->motionCount, sizeof( MAR_FILE_ENTRY ), 4 ) ||
	    ( u_int )header->headerSize < *table + ( u_int )header->motionCount * sizeof( MAR_FILE_ENTRY ) ) return 0 ;
	source.archive = 1 ;
	source.base = header->headerSize ;
	source.table = *table ;
	source.count = header->motionCount ;
	for( index = 1 ; index < source.count ; index++ ){
		if( MotionWord( data, *table + index * sizeof( MAR_FILE_ENTRY ) ) <
		    MotionWord( data, *table + ( index - 1 ) * sizeof( MAR_FILE_ENTRY ) ) ) source.ordered = 0 ;
	}
	for( index = 0 ; index < ( u_int )header->motionCount ; index++ ){
		offset = MotionWord( data, *table + index * sizeof( MAR_FILE_ENTRY ) ) ;
		if( offset > size - header->headerSize ) return 0 ;
		offset += header->headerSize ;
		if( !MotionMt3Valid( &source, offset, header->joints, &end ) ) return 0 ;
		for( previous = 0 ; previous < index ; previous++ ){
			other = header->headerSize + MotionWord( data, *table + previous * sizeof( MAR_FILE_ENTRY ) ) ;
			otherEnd = other + sizeof( MT3_FILE_RECORD ) +
				MotionWord( data, other + offsetof( MT3_FILE_RECORD, joints ) ) *
				( ( MotionWord( data, other + offsetof( MT3_FILE_RECORD, flags ) ) & 0x40 ) ? 8 : 4 ) ;
			if( offset < otherEnd && other < end ) return 0 ;
		}
	}
	return 1 ;
}

static MT_MAR_HEADER *MotionCreateArchive( FS_RESOURCE resource )
{
	MAR_FILE_HEADER header;
	u_char *bytes = resource.data;
	MT_MAR_HEADER *archive;
	MT_MAR_ENTRY *entries;
	MT3_FILE_HEADER *files;
	int *offsets;
	u_int *tables;
	u_int table = 0, i, j, offset, count;
	u_long64 offsetCount = 0, allocationSize;

	if( !MotionMarValid( bytes, resource.size, &header, &table ) ||
		header.magic != MT_MAR_MAGIC ) return NULL;
	for( i = 0; i < (u_int)header.motionCount; ++i ){
		offset = header.headerSize + MotionWord( bytes, table + i * sizeof(MAR_FILE_ENTRY) );
		count = MotionWord( bytes, offset + offsetof(MT3_FILE_RECORD, joints) );
		if( MotionWord( bytes, offset + offsetof(MT3_FILE_RECORD, flags) ) & 0x40 ) count *= 2;
		offsetCount += count;
	}
	allocationSize = sizeof(*archive) + (u_long64)header.motionCount *
		(sizeof(*entries) + sizeof(*files)) + offsetCount * sizeof(*offsets);
	if( header.flags & MT_MAR_SPLIT_TABLES ) allocationSize += (u_long64)header.joints * 2 * sizeof(*tables);
	if( allocationSize > UINT_MAX ) return NULL;
	archive = MEM_Alloc( (u_int)allocationSize, 2, 16 );
	if( archive == NULL ) return NULL;
	memset( archive, 0, (size_t)allocationSize );
	entries = (MT_MAR_ENTRY *)(archive + 1);
	files = (MT3_FILE_HEADER *)(entries + header.motionCount);
	offsets = (int *)(files + header.motionCount);
	tables = (u_int *)(offsets + (size_t)offsetCount);
	archive->mar_id = header.magic;
	archive->joints = header.joints;
	archive->n_motion = header.motionCount;
	archive->header_size = header.headerSize;
	archive->flags = header.flags;
	archive->data_table = entries;
	if( header.flags & MT_MAR_SPLIT_TABLES ){
		archive->joint_table = tables;
		archive->trans_table = tables + header.joints;
		for( i = 0; i < (u_int)header.joints * 2; ++i ) tables[i] = MotionWord( bytes, sizeof(header) + i * sizeof(*tables) );
	}
	for( i = 0; i < (u_int)header.motionCount; ++i ){
		MT3_FILE_RECORD packed;
		MT3_FILE_HEADER *file = &files[i];
		offset = header.headerSize + MotionWord( bytes, table + i * sizeof(MAR_FILE_ENTRY) );
		memcpy( &packed, bytes + offset, sizeof(packed) );
		file->name_id = packed.name;
		file->flag = packed.flags;
		file->motion_base_tick = packed.tick;
		file->motion_length = packed.length;
		file->archives_data = (short *)(bytes + offset + packed.archiveOffset);
		file->archives_size = packed.archiveShorts;
		file->rot_units = packed.joints;
		memcpy( file->joint_stream_mask, packed.jointMask, sizeof(file->joint_stream_mask) );
		memcpy( file->track_bits, packed.widths, sizeof(file->track_bits) );
		file->root_offset = packed.root;
		file->move_offset = packed.move;
		file->turn_offset = packed.turn;
		file->fix_offset = packed.fix;
		file->joint_offsets = offsets;
		count = (u_int)packed.joints * ((packed.flags & 0x40) ? 2 : 1);
		for( j = 0; j < count; ++j ) offsets[j] = (int)MotionWord( bytes, offset + sizeof(packed) + j * sizeof(*offsets) );
		offsets += count;
		entries[i].addr = file;
		entries[i].name_id = packed.name;
	}
	return archive;
}

static void MotionReleaseArchive( void *archive )
{
	MEM_Free( archive );
}

MT_MAR_HEADER *MT_GetMotionArchives( int motion_id )
{
	u_int key = (u_int)motion_id | 0x08000000U;
	FS_RESOURCE resource = FS_GetResource( key );
	MT_MAR_HEADER *archive = FS_GetResourceAttachment( key );
	if( archive != NULL ) return archive;
	archive = MotionCreateArchive( resource );
	if( archive != NULL && FS_SetResourceAttachment( key, resource.data, archive, MotionReleaseArchive ) < 0 ){
		MEM_Free( archive );
		return NULL;
	}
	return archive;
}

int MT_HasRootTrack( MT3_FILE_HEADER const *file )
{
	return MT_GetRootTrack( file ).count > 0 ;
}

MT_ROOT_TRACK MT_GetRootTrack( MT3_FILE_HEADER const *file )
{
	MT_ROOT_TRACK track = { NULL, 0 } ;
	uintptr_t base ;

	/* ROOT may remain set for an empty track. */
	if( file == NULL || ( file->flag & MT3_FLAG_ROOT_PART ) == 0 || file->archives_data == NULL ||
	    file->root_offset < 0 || file->fix_offset <= file->root_offset ||
	    file->fix_offset > file->archives_size ||
	    ( file->fix_offset - file->root_offset ) % 4 != 0 ) return track ;
	base = ( uintptr_t )file->archives_data ;
	if( base % 2 != 0 || ( u_int )file->fix_offset > ( UINTPTR_MAX - base ) / 2 ) return track ;
	track.keys = ( MT_ROOT_KEY const * )( file->archives_data + file->root_offset ) ;
	track.count = ( file->fix_offset - file->root_offset ) / 4 ;
	return track ;
}

int MT_LoadMar( void *data, u_int id, int mode, u_int size )
{
	MAR_FILE_HEADER header ;
	u_int table = 0 ;

	( void )mode ;
	if( id & MT_RESOURCE_RESIDENT ) return 1 ;
	return MotionMarValid( data, size, &header, &table ) ? 1 : -1 ;
}

static int MotionSarValid( void const *data, u_int size )
{
	SAR_FILE_HEADER header ;
	SAR_FILE_ENTRY entry ;
	u_char const *bytes = data ;
	u_int base ;
	int i ;

	if( !MotionBufferValid( data, size, sizeof( header ) ) ) return -1 ;
	memcpy( &header, data, sizeof( header ) ) ;
	if( !MotionRangeValid( size, sizeof( header ), header.count, sizeof( entry ), 4 ) ) return -1 ;
	base = sizeof( header ) + ( u_int )header.count * sizeof( entry ) ;
	for( i = 0 ; i < header.count ; i++ ){
		memcpy( &entry, bytes + sizeof( header ) + i * sizeof( entry ), sizeof( entry ) ) ;
		if( entry.offset > size - base || entry.headerSize < 0 ||
		    entry.size < entry.headerSize ||
		    !MotionRangeValid( size, base + entry.offset, entry.size, 1, 1 ) ) return -1 ;
	}
	return 1 ;
}

MT_SAR_HEADER *MT_GetSequenceArchive( u_int resource_id )
{
	u_int key = resource_id | 0x09000000U;
	FS_RESOURCE resource = FS_GetResource( key );
	MT_SAR_HEADER *archive = FS_GetResourceAttachment( key );
	SAR_FILE_HEADER header;
	SAR_FILE_ENTRY entry;
	u_char *bytes = resource.data;
	u_long64 allocationSize;
	u_int base;
	int i;

	if( archive != NULL ) return archive;
	if( MotionSarValid( bytes, resource.size ) < 0 ) return NULL;
	memcpy( &header, bytes, sizeof(header) );
	allocationSize = sizeof(*archive) + (u_long64)header.count * sizeof(*archive->list);
	if( allocationSize > UINT_MAX ) return NULL;
	archive = MEM_Alloc( (u_int)allocationSize, 2, 16 );
	if( archive == NULL ) return NULL;
	archive->format_id = header.format;
	archive->n_datas = header.count;
	archive->data_size = header.size;
	archive->list = (MT_SAR_LIST *)(archive + 1);
	base = sizeof(header) + (u_int)header.count * sizeof(entry);
	for( i = 0; i < header.count; ++i ){
		memcpy( &entry, bytes + sizeof(header) + i * sizeof(entry), sizeof(entry) );
		archive->list[i].id = entry.id;
		archive->list[i].data = bytes + base + entry.offset;
		archive->list[i].size = entry.size;
		archive->list[i].local_header_size = entry.headerSize;
	}
	if( FS_SetResourceAttachment( key, resource.data, archive, MotionReleaseArchive ) < 0 ){
		MEM_Free( archive );
		return NULL;
	}
	return archive;
}

int MT_LoadSar( void *data, u_int id, int mode, u_int size )
{
	(void)mode;
	if( id & MT_RESOURCE_RESIDENT ) return 1;
	return MotionSarValid( data, size );
}

int MT_LoadFar( void *data, u_int id, int mode, u_int size )
{
	FAR_FILE_HEADER header ;
	FPK_FILE_HEADER packed ;
	FPK_FILE_ENTRY entry ;
	u_char *bytes = data ;
	u_int magic, offset ;
	int i ;

	( void )mode ;
	if( id & MT_RESOURCE_RESIDENT ) return 1 ;
	if( !MotionBufferValid( data, size, sizeof( magic ) ) ) return -1 ;
	magic = MotionWord( bytes, 0 ) ;
	if( magic == MT_FAR_MAGIC ){
		if( size < sizeof( header ) ) return -1 ;
		memcpy( &header, data, sizeof( header ) ) ;
		if( header.patternOffset > size ||
		    !MotionRangeValid( size, header.motionOffset, header.motions, sizeof( FAR_FILE_MOTION ), 4 ) ||
		    ( header.motions > 0 && header.motionOffset < sizeof( header ) ) ) return -1 ;
		for( i = 0 ; i < header.motions ; i++ ){
			offset = MotionWord( bytes, header.motionOffset + i * sizeof( FAR_FILE_MOTION ) + offsetof( FAR_FILE_MOTION, offset ) ) ;
			if( offset > size ) return -1 ;
		}
	}else if( magic == MT_FPK_MAGIC ){
		if( size < sizeof( packed ) ) return -1 ;
		memcpy( &packed, data, sizeof( packed ) ) ;
		if( packed.dataOffset > size ||
		    !MotionRangeValid( size, sizeof( packed ), packed.count, sizeof( entry ), 4 ) ) return -1 ;
		for( i = 0 ; i < packed.count ; i++ ){
			memcpy( &entry, bytes + sizeof( packed ) + i * sizeof( entry ), sizeof( entry ) ) ;
			if( entry.offset > size - packed.dataOffset ||
			    !MotionRangeValid( size, packed.dataOffset + entry.offset, entry.size, 1, 2 ) ) return -1 ;
		}
	}
	return 1 ;
}

void MT_Initialize( void )
{
	FS_RegisterLoader( 8, MT_LoadMar, 0 ) ;
	FS_RegisterLoader( 9, MT_LoadSar, 0 ) ;
	FS_RegisterLoader( 10, MT_LoadFar, 0 ) ;
	MT_InitExchangeSeList() ;
}
