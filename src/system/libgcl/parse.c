#include "mgs_type.h"
#include "gcl_runtime.h"
#include "libgv.h"
#include "libgcl.h"

GCL_WORK_T gcl_work;

u_char *GCL_GetBlockSize( u_char *top, int *size )
{

	int code;

	DBG_Printf( "GetBlock %02X\n", *top );
	code = *top & 0x0F;

	switch( code ){
	  case 0x0D:
		*size = *( top + 1 );
		return top + 2;
	  case 0x0E:
		*size = GCL_GetUShort( ( char * )( top + 1 ) );
		return top + 3;
	  case 0x0F:
		*size = GCL_Get3Bytes( ( char * )( top + 1 ) );
		return top + 4;
	  default:
		*size = code;
		return top + 1;
	}
}

u_short *GCL_GetShortSize( u_short *top, u_int *size )
{
	u_char *p;

	p = ( u_char * )top;
	if( *p & 0x80 ){
		*size = GCL_GetUShort( ( char * )p ) & 0x7FFF;
		return ( u_short * )( p + 2 );
	} else {
		*size = *p;
		return ( u_short * )( p + 1 );
	}
}

u_char *GCL_GetNextValue( u_char *top, u_int *type_p, GCL_WORD *value_p )
{
	u_int type, tag;
	u_char *p;

	p = top;
	type = *p;
	tag = GCL_TAG( type );

	if( ( tag & GCL_VALUE ) == GCL_VALUE ){

		*type_p = GCL_INT;
		*value_p = ( *p & ~GCL_VALUE ) - 1;
		p++;
	} else if( tag == GCL_CONST ){

		*type_p = type;
		p++;

		switch( type ){
		  case GCL_END:
			p = NULL;
			break;
		  case GCL_SHORT:
		  case GCL_PROCID:

			*value_p = GCL_GetShort( ( char * )p );
			p += 2;
			break;
		  case GCL_STRID2:
		  case GCL_INT:
		  case GCL_SYMBOL:

			*value_p = GCL_GetLong( ( char * )p );
			p += 4;
			break;
		  case GCL_STRID:

			*value_p = GCL_GetStrCode( ( char * )p );
			p += STRCODE_SIZE;
			break;
		  case GCL_BYTE:
		  case GCL_BOOL:
		  case GCL_CHAR:

			*value_p = GCL_GetByte( ( char * )p );
			p++;
			break;
		  case GCL_STRING:

			*value_p = ( GCL_WORD )( p + 1 );
			p += *p + 1;
			break;
		  case GCL_STRRES:

			*value_p = ( GCL_WORD )GCL_GetStringResource( GCL_GetUShort( ( char * )p ) );
			*type_p = GCL_STRING;
			p += 2;
			break;
		  default:
			DBG_Printf( "GCL:WRONG CODE %x\n", type );
			break;
		}
	} else {

		int size;
		u_char *next;

		*type_p = tag;

		switch( tag ){
		  case GCL_VAR:
		  case GCL_ARRAY:

			{
				/* Variables are 32-bit cells; widen on the way out. */
				int variable = 0;
				u_char *next;

				next = ( u_char * )GCL_GetVar( top, type_p, &variable );
				*value_p = variable;
				return next;
			}

		  case GCL_ARG:

			if( ( *p & 0x0F ) == 0x0F ){
				*value_p = GCL_GetArgs( *( p + 1 ) + 0x0F );
				p++;
			} else {
				*value_p = GCL_GetArgs( *p & 0x0F );
			}
			*type_p = GCL_INT;
			p++;
			break;
		  case GCL_LOCAL:

			*value_p = GCL_GetLocalArgs( *p & 0x0F );
			*type_p = GCL_INT;
			p++;
			break;

		  case GCL_BLOCK:

			next = GCL_GetBlockSize( p, &size );
			*value_p = ( GCL_WORD )next;
			p = next + size;
			break;
		  case GCL_EXPR:

			next = GCL_GetBlockSize( p, &size );
			*value_p = GCL_EvalExpr( next );
			p = next + size;
			break;
		  case GCL_OPTION:

			next = GCL_GetBlockSize( p, &size );
			*type_p |= ( *next << 16 );
			*value_p = ( GCL_WORD )( next + 1 );
			p = next + size;
			break;
		  default:
			DBG_Printf( "GCL:WRONG CODE %x\n", type );
			break;
		}
	}
	return p;
}

void GCL_InitArgStack( void )
{
	GCL_WORK.argstack_p = GCL_WORK.argbuffer;
}

GCL_ARG_SLOT *GCL_SetArgStack( GCL_ARGS *args, int local_args_num )
{
	GCL_ARG_SLOT *org;

	if( args == NULL ){
		return NULL;
	}
	DBG_Printf( "set args %d\n", args->argc );
	org = GCL_WORK.argstack_p;

	GCL_WORK.argstack_p = GCL_WORK.argstack_p + local_args_num;
	GCL_WORK.argstack_p->args = args;
	GCL_WORK.argstack_p++;

	GCL_ASSERT( GCL_WORK.argstack_p <= GCL_WORK.argbuffer + GCL_MAX_ARGS_BUF );

	return org;
}

void GCL_UnsetArgStack( GCL_ARG_SLOT *stack )
{
	if( stack != NULL ){
		GCL_WORK.argstack_p = stack;
	}
}

GCL_WORD GCL_GetArgs( int argno )
{
	DBG_Printf( "GetArgs %d Value %td Total %td\n", argno,
		GCL_WORK.argstack_p[ -1 - argno ].value, GCL_WORK.argstack_p[ -1 ].value );

	if( argno == 0 ){
		return GCL_Status;
	}
	GCL_ASSERT( GCL_WORK.argstack_p > GCL_WORK.argbuffer );
	GCL_ASSERT( argno <= GCL_WORK.argstack_p[ -1 ].args->argc );

	return GCL_WORK.argstack_p[ -1 ].args->argv[ argno - 1 ];
}

GCL_WORD GCL_GetLocalArgs( int argno )
{
	GCL_ASSERT( GCL_WORK.argstack_p > GCL_WORK.argbuffer );

	return GCL_WORK.argstack_p[ -1 - argno ].value;
}

void GCL_SetLocalArgs( int argno, GCL_WORD value )
{
	GCL_ASSERT( GCL_WORK.argstack_p > GCL_WORK.argbuffer );

	GCL_WORK.argstack_p[ -1 - argno ].value = value;
}

void GCL_InitCommandLineBuffer( void )
{
	GCL_WORK.commandline_p = GCL_WORK.commandlines;
}

void GCL_SetCommandLine( char *argtop )
{
	*( GCL_WORK.commandline_p++ ) = argtop;

	GCL_ASSERT( GCL_WORK.commandline_p <= GCL_WORK.commandlines + GCL_MAX_COMMAND_NEST );
}

void GCL_UnsetCommandLine( void )
{
	GCL_WORK.commandline_p--;

	GCL_ASSERT( GCL_WORK.commandline_p >= GCL_WORK.commandlines );
}

void GCL_SetArgTop( char *top )
{
	GCL_NextStrPtr = top;
}

char *GCL_GetOption( char c )
{
	char *p;

	p = GCL_WORK.commandline_p[ -1 ];

	for( ;; ){
		u_int type;
		GCL_WORD value;

		p = ( char * )GCL_GetNextValue( ( u_char * )p, &type, &value );
		if( type == GCL_END ) return NULL;
		if( GCL_TAG( type ) == GCL_OPTION ){
			if( ( ( int )type >> 16 ) == c ){
				GCL_NextStrPtr = ( char * )value;
				return ( char * )value;
			}
		}
	}
}

int GCL_GetNextOption( void )
{
	char *p;
	u_int type;
	GCL_WORD value;

	p = GCL_NextStrPtr;
	if( p == NULL || *p == GCL_END ) return 0;

	for( ;; ){
		p = ( char * )GCL_GetNextValue( ( u_char * )p, &type, &value );
		if( type == GCL_END ) return 0;

		if( GCL_TAG( type ) == GCL_OPTION ){
			GCL_NextStrPtr = ( char * )value;
			return ( (int)type >> 16 );
		}
	}
}

/* The word form keeps a string or block address whole; GCL_GetInt is the
   same read for the arguments that really are numbers. */
GCL_WORD GCL_GetWord( char *ptr )
{
	u_int type;
	GCL_WORD value;

	GCL_ASSERT( ptr != NULL );

	GCL_NextStrPtr = ( char * )GCL_GetNextValue( ( u_char * )ptr, &type, &value );

	return value;
}

int GCL_GetInt( char *ptr )
{
	return ( int )GCL_GetWord( ptr );
}

int GCL_GetIV( char *p, int *vec )
{
	int i;
	u_int type;
	GCL_WORD value;

	for( i = 2 ; i >= 0 ; i-- ){
		p = ( char * )GCL_GetNextValue( ( u_char * )p, &type, &value );
		*( vec++ ) = ( int )value;
	}
	GCL_NextStrPtr = p;

	return 0;
}

int GCL_GetSV( char *p, short *vec )
{
	int i;
	u_int type;
	GCL_WORD value;

	for( i = 2 ; i >= 0 ; i-- ){
		p = ( char * )GCL_GetNextValue( ( u_char * )p, &type, &value );
		*( vec++ ) = ( short )value;
	}
	GCL_NextStrPtr = p;

	return 0;
}

char *GCL_GetString( char *p )
{
	char *next;
	u_int type;
	GCL_WORD value;

	if( p == NULL ) return NULL;

	next = ( char * )GCL_GetNextValue( ( u_char * )p, &type, &value );
	GCL_NextStrPtr = next;

	if( next == NULL ) return NULL;

	return ( char * )value;
}

void *GCL_GetResource_LE( char *p )
{
	return ( void * )GCL_GetString( p );
}

int GCL_GetResourceNo( char *p )
{
	int no;

	no = GCL_GetShort( p + 1 );
	GCL_NextStrPtr = p + 3;

	return no;
}

void GCL_GetNextVarRef( GCL_VAR_REF *ref )
{
	char *top;

	top = GCL_NextStr();
	GCL_ASSERT( top != NULL );

	GCL_NextStrPtr = GCL_GetVarRef( top, ref );
}

char *GCL_SkipCommand( u_char *ptr )
{
	u_char *p;
	u_int type;
	GCL_WORD value;

	p = ptr;
	for( ;; ){
		p = GCL_GetNextValue( p, &type, &value );
		if( type == GCL_END ){
			GCL_NextStrPtr = NULL;
			return ( char * )p;
		}
	}
}

char *GCL_NextStr( void )
{
	if( GCL_NextStrPtr == NULL ) return NULL;
	if( *GCL_NextStrPtr == GCL_END || GCL_TAG( *GCL_NextStrPtr ) == GCL_OPTION ){
		return NULL;
	}
	return GCL_NextStrPtr;
}

int GCL_GetNextInt( void )
{
	return GCL_GetInt( GCL_NextStr() );
}

GCL_WORD GCL_GetNextWord( void )
{
	return GCL_GetWord( GCL_NextStr() );
}

int GCL_GetNextIV( int *vec )
{
	return GCL_GetIV( GCL_NextStr(), vec );
}

int GCL_GetNextSV( short *vec )
{
	return GCL_GetSV( GCL_NextStr(), vec );
}

char *GCL_GetNextString( void )
{
	return GCL_GetString( GCL_NextStr() );
}

void *GCL_GetNextResource_LE( void )
{
	return GCL_GetString( GCL_NextStr() );
}

int GCL_GetNextResourceNo( void )
{
	return GCL_GetResourceNo( GCL_NextStr() );
}

int GCL_GetOptionValue( char c, int default_value )
{
	if( GCL_GetOption( c ) != NULL ){
		return GCL_GetInt( GCL_NextStr() );
	} else {
		return default_value;
	}
}

void GCL_ParseInit( void )
{
	GCL_InitArgStack();
	GCL_InitCommandLineBuffer();
}
