#include "mgs_type.h"
#include "libgv.h"
#include <string.h>

STR_EXT_TYPE STR_ExtTypeTable[] = {
	{ "trz", 26 },
	{ "mtl", 16 },
	{ "mtn", 27 },
	{ "tex", 19 },
	{ "mtfa", 10 },
	{ "efg", 33 },
	{ "flw", 17 },
	{ "sta", 36 },
	{ "fnt", 23 },
	{ "mts", 15 },
	{ "bin", 1 },
	{ "slot", 96 },
	{ "psq", 255 },
	{ "mtz", 28 },
	{ "row", 20 },
	{ "mtsq", 9 },
	{ "sar", 30 },
	{ "eft", 24 },
	{ "mdb", 14 },
	{ "mdc", 13 },
	{ "nhz", 25 },
	{ "mdh", 4 },
	{ "mtra", 31 },
	{ "cvd", 29 },
	{ "geom", 12 },
	{ "rpd", 37 },
	{ "cvg", 32 },
	{ "lt2", 6 },
	{ "hz2", 22 },
	{ "hzt", 21 },
	{ "mds", 5 },
	{ "cv2", 7 },
	{ "mtcm", 11 },
	{ "gnv", 35 },
	{ "mtar", 8 },
	{ "rcm", 34 },
	{ "mdz", 18 },
	{ "tri", 3 },
	{ "bhv", 38 },
	{ "gcx", 2 },
	{ 0 }
};

u_int STR_Strcode( u_char const *name )
{
	u_char	c;
	u_int	id, mask;

	id = 0;
	mask = STR_STRCODE_MASK;

	c = *( name++ );
	while( c != 0 ){
		if( c == '.' ){
			DBG_Printf( "strcode error : cannot use '.'" );
			*( int * )1 = 0;
		}
		id = ( ( id << 5 ) | ( id >> ( STR_STRCODE_BITS - 5 ) ) ) + c;
		id &= mask;
		c = *( name++ );
	}
	if( id == 0 ) id = 1;

	return id;
}

u_int STR_StrcodeExt( char const *name )
{
	STR_EXT_TYPE const	*entry;
	u_char const		*p;
	u_char				c;
	u_int				id, mask;

	if( name == NULL ) return 0;

	mask = STR_STRCODE_MASK;
	p = ( u_char const * )name;
	id = 0;

	c = *( p++ );
	if( c != 0 && c != '.' ){
		do{
			id = ( ( id << 5 ) | ( id >> ( STR_STRCODE_BITS - 5 ) ) ) + c;
			id &= mask;
			c = *( p++ );
		}while( c != 0 && c != '.' );
	}
	if( id == 0 ) id = 1;

	if( c == '.' ){
		for( entry = STR_ExtTypeTable ; entry->ext != NULL ; entry++ ){
			if( strcmp( ( char const * )p, entry->ext ) == 0 ){
				id |= entry->type_code << STR_STRCODE_BITS ;
			}
		}
	}

	return id;
}

u_int STR_GetExtType( u_int code )
{
	return code >> STR_STRCODE_BITS ;
}

MEM_HEAP *MEM_GetHeap( u_int heapId )
{
	return &MEM_ActiveHeap[ heapId & 0xff ] ;
}
