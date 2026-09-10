#include "mgs_type.h"
#include "libfs.h"
#include <limits.h>
#include <stdint.h>

#define FS_TAG_EXT_GROUP 0x60
#define FS_TAG_ASYNC_BIT 0x80000000u
#define FS_TAG_HEADER_SIZE 4u
#define FS_TAG_ENTRY_SIZE 8u

typedef struct {
	u_char const *bytes;
	u_int count;
	u_int payload_offset;
	u_int payload_size;
} TAGGED_DIRECTORY;

static u_int read_u32( u_char const *bytes )
{
	return (u_int)bytes[0] | (u_int)bytes[1] << 8 |
		(u_int)bytes[2] << 16 | (u_int)bytes[3] << 24;
}

static int read_entry( TAGGED_DIRECTORY const *directory, u_int index,
	u_int *id, u_int *offset, u_int *size )
{
	u_char const *entry = directory->bytes + FS_TAG_HEADER_SIZE + index * FS_TAG_ENTRY_SIZE;
	u_int end;
	*id = read_u32( entry );
	if( STG_IS_SECTION_TAG( *id ) || STG_IS_END_TAG( *id ) ) return 0;
	if( index + 1 >= directory->count ) return -1;
	*offset = read_u32( entry + 4 );
	end = read_u32( entry + FS_TAG_ENTRY_SIZE + 4 );
	if( *offset > INT_MAX || end > INT_MAX || end < *offset ||
		end > directory->payload_size ) return -1;
	*size = end - *offset;
	return 1;
}

static int inspect_directory( void const *data, u_int size, TAGGED_DIRECTORY *directory )
{
	u_long64 table_size;
	u_int i, id, offset, length;
	if( data == NULL || (uintptr_t)data % FS_TAG_DIRECTORY_ALIGNMENT != 0 ||
		size < FS_TAG_HEADER_SIZE ) return 0;
	directory->bytes = data;
	directory->count = read_u32( data );
	if( directory->count > INT_MAX ||
		directory->count > (size - FS_TAG_HEADER_SIZE) / FS_TAG_ENTRY_SIZE ) return 0;
	table_size = FS_SECTOR_ALIGN( (u_long64)FS_TAG_HEADER_SIZE +
		(u_long64)directory->count * FS_TAG_ENTRY_SIZE );
	if( table_size > size ) return 0;
	directory->payload_offset = (u_int)table_size;
	directory->payload_size = size - (u_int)table_size;
	for( i = 0; i < directory->count; ++i ){
		if( read_entry( directory, i, &id, &offset, &length ) < 0 ) return 0;
	}
	return 1;
}

int FS_ValidateTaggedDirectory( void const *data, u_int size )
{
	TAGGED_DIRECTORY directory;
	return inspect_directory( data, size, &directory );
}

int FS_LoadTaggedEntries( void *data, u_int size, int mode )
{
	TAGGED_DIRECTORY directory;
	u_int i, id, offset, length;
	if( !inspect_directory( data, size, &directory ) ) return -1;
	for( i = 0; i < directory.count; ++i ){
		int result = read_entry( &directory, i, &id, &offset, &length );
		if( result < 0 ) return -1;
		if( result == 0 ) continue;
		if( mode == 3 ) id |= FS_TAG_ASYNC_BIT;
		if( FS_DispatchLoad( (u_char *)data + directory.payload_offset + offset,
			id, mode, length ) < 0 ) return -1;
	}
	return 0;
}

static int FS_ReleaseTagGroup( void *data, u_int id, int mode, u_int size )
{
	STG_BINARY_HDR const *group = data;
	u_int i;

	( void )id ;
	if( mode == 3 ){
		if( group == NULL || ( uintptr_t )group % _Alignof( STG_BINARY_HDR ) != 0 ||
			size < sizeof( *group ) || group->count >
			( size - sizeof( *group ) ) / sizeof( group->entries[ 0 ] ) ) return -1;
		for( i = 0 ; i < group->count ; i++ ){
			STG_BINTAB_ENTRY const *entry = &group->entries[ i ];
			if( entry->data_size > group->total_size / group->count ||
				!FS_ValidateTaggedDirectory( entry->directory, entry->data_size ) ) return -1;
		}
		for( i = 0 ; i < group->count ; i++ ){
			if( FS_LoadTaggedEntries( group->entries[ i ].directory,
				group->entries[ i ].data_size, mode ) < 0 ){
				return -1 ;
			}
		}
	}
	return 1 ;
}

void FS_RegisterTagHandler( void )
{
	FS_RegisterLoader( FS_TAG_EXT_GROUP, FS_ReleaseTagGroup, 0x80000000 ) ;
}
