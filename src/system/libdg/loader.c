#include "light_loader.h"
#include <stdint.h>
#include <string.h>

typedef struct _LIT_FILE_GROUP {
	int lightCount ;
	u_int type, lightOffset ;
} LIT_FILE_GROUP ;

enum { LIT_FILE_HEADER_SIZE = 0x20, LIT_FILE_GROUP_SIZE = 0x30 } ;

typedef char light_file_layout_check[
	sizeof( LIT_GRP ) == LIT_FILE_GROUP_SIZE &&
	sizeof( LIT_DEF ) == LIT_FILE_HEADER_SIZE &&
	offsetof( LIT_DEF, n_lit_group ) == 0x18 &&
	offsetof( LIT_GRP, n_lights ) == 0x20 &&
	offsetof( LIT_GRP, type ) == 0x24 &&
	offsetof( LIT_GRP, lit ) == 0x28 ? 1 : -1 ] ;

static u_int LightReadWord( u_char const *data )
{
	return ( u_int )data[ 0 ] | ( u_int )data[ 1 ] << 8 |
		( u_int )data[ 2 ] << 16 | ( u_int )data[ 3 ] << 24 ;
}

static int LightReadCount( u_char const *data )
{
	u_int bits = LightReadWord( data ) ;
	int count ;
	memcpy( &count, &bits, sizeof( count ) ) ;
	return count ;
}

static u_int LightRecordSize( u_int type )
{
	if( type & ( LIT_TYPE_SPOT | LIT_TYPE_LINE ) ) return sizeof( LIT_SPOT ) ;
	if( type & ( LIT_TYPE_BLACKPOINT | LIT_TYPE_PARALLEL ) ) return sizeof( LIT_BLACKPOINT ) ;
	if( type & LIT_TYPE_POINT ) return sizeof( LIT_POINT ) ;
	return 0 ;
}

static LIT_FILE_GROUP LightReadGroup( u_char const *data, int index )
{
	LIT_FILE_GROUP group ;
	data += LIT_FILE_HEADER_SIZE + ( u_int )index * LIT_FILE_GROUP_SIZE ;
	group.lightCount = LightReadCount( data + 0x20 ) ;
	group.type = LightReadWord( data + 0x24 ) ;
	group.lightOffset = LightReadWord( data + 0x28 ) ;
	return group ;
}

static int LightValidate( u_char const *data, u_int size,
	int *count )
{
	LIT_FILE_GROUP group ;
	u_int metadataSize, stride ;
	int i ;

	if( data == NULL || ( uintptr_t )data % 16 != 0 ||
	    size < LIT_FILE_HEADER_SIZE ||
	    ( uintptr_t )data > UINTPTR_MAX - size ) return 0 ;
	*count = LightReadCount( data + 0x18 ) ;
	if( *count <= 0 ) return 1 ;
	if( ( u_int )*count > ( size - LIT_FILE_HEADER_SIZE ) / LIT_FILE_GROUP_SIZE ) return 0 ;
	metadataSize = LIT_FILE_HEADER_SIZE + ( u_int )*count * LIT_FILE_GROUP_SIZE ;
	for( i = 0 ; i < *count ; i++ ){
		group = LightReadGroup( data, i ) ;
		if( group.lightOffset > size ) return 0 ;
		stride = LightRecordSize( group.type ) ;
		if( group.lightCount <= 0 || stride == 0 ) continue ;
		if( group.lightOffset < metadataSize || group.lightOffset % 16 != 0 ||
		    ( u_int )group.lightCount > ( size - group.lightOffset ) / stride ) return 0 ;
	}
	return 1 ;
}

int FS_LoadLight( void *data, u_int id, int mode, u_int size )
{
	u_char *bytes = data ;
	LIT_DEF *definition = data ;
	LIT_FILE_GROUP group ;
	int i, count ;

	( void )mode ;
	if( id & 0x80000000U ) return 1 ;
	if( !LightValidate( bytes, size, &count ) ) return -1 ;
	for( i = 0 ; i < count ; i++ ){
		group = LightReadGroup( bytes, i ) ;
		DG_LightGroups( definition )[ i ].lit = bytes + group.lightOffset ;
	}
	return 1 ;
}
