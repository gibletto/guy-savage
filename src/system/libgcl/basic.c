#include "mgs_type.h"
#include "libgcl.h"

char *GCL_Parse_if( u_char *top )
{
	int type;
	GCL_WORD res, block_value;
	u_char *p, *block;

	p = top;

EXEC_IF:

	p = GCL_GetNextValue( p, ( u_int * )&type, &res );

EXEC_ELSE:
	p = GCL_GetNextValue( p, ( u_int * )&type, &block_value );
	block = ( u_char * )block_value;
	GCL_ASSERT( type == GCL_BLOCK );

	if( res ){
		return ( char * )block;
	} else {
		p = GCL_GetNextValue( p, ( u_int * )&type, &res );
		if( p != NULL ){
			GCL_ASSERT( GCL_TAG( type ) == GCL_OPTION );
			type = type >> 16;
			p = ( u_char * )res;
			if( type == 'e' ){

				res = 1;
				goto EXEC_ELSE;
			} else if( type == 'i' ){

				goto EXEC_IF;
			} else {
				GCL_ASSERT( 0 );
			}
		}
	}
	return NULL;
}

int GCL_CmdIf( char *top )
{
	char *block;

	block = GCL_Parse_if( ( u_char * )top );
	if( block != NULL ){
		return GCL_ExecBlockBody( ( u_char * )block, NULL, 0 );
	} else {
		return GCL_OK;
	}
}

int GCL_CmdSwitch( char *top )
{
	u_char *p = ( u_char * )top;
	u_char *block = NULL;
	int type;
	GCL_WORD value, block_value;

	p = GCL_GetNextValue( p, ( u_int * )&type, &value );
	GCL_SetArgTop( ( char * )p );

	for( ;; ){
		int opt;

		opt = GCL_GetNextOption();
		if( opt == 0 ){
			return GCL_OK;
		}
		if( opt == 'c' ){
			int c;

			c = GCL_GetNextInt();
			if( c == ( int )value ){
				GCL_GetNextValue( ( u_char * )GCL_NextStr(), ( u_int * )&type, &block_value );
				block = ( u_char * )block_value;
				break;
			}
		} else if( opt == 'd' ){
			GCL_GetNextValue( ( u_char * )GCL_NextStr(), ( u_int * )&type, &block_value );
			block = ( u_char * )block_value;
			break;
		}
	}
	return GCL_ExecBlockBody( block, NULL, 0 );
}
