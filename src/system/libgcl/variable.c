#include "mgs_type.h"
#include "libgcl.h"
#include <string.h>
#include "libgv.h"

static char gcl_variable_buf[ ( GCL_MAX_LINKVAR_BUF + MAX_VAR_BUF ) * 2 + 1024 ];

char *linkvarbuf    = gcl_variable_buf;
char *sv_linkvarbuf = gcl_variable_buf + GCL_MAX_LINKVAR_BUF;
char *var_buf       = gcl_variable_buf + GCL_MAX_LINKVAR_BUF * 2;
char *sv_var_buf    = gcl_variable_buf + GCL_MAX_LINKVAR_BUF * 2 + MAX_VAR_BUF;

char sysvarbuf[ GCL_MAX_SYSVAR_BUF ];

void GCL_InitVar( void )
{
	memset( var_buf, 0, MAX_VAR_BUF );
	memset( linkvarbuf, 0, GCL_MAX_LINKVAR_BUF );
}

void GCL_InitClearVar( void )
{
	memset( var_buf, 0, MAX_VAR_BUF );

	GCL_SaveVar();
}

void GCL_SaveVar( void )
{
	memcpy( sv_linkvarbuf, linkvarbuf, GCL_MAX_LINKVAR_BUF );
	memcpy( sv_var_buf, var_buf, MAX_VAR_BUF );
}

void GCL_RestoreVar( void )
{
	memcpy( linkvarbuf, sv_linkvarbuf, GCL_MAX_LINKVAR_BUF );
	memcpy( var_buf, sv_var_buf, MAX_VAR_BUF );
}

void GCL_SaveLinkVar( void *ptr, u_int size )
{
	ptrdiff_t diff;

	diff = ( u_char * )ptr - ( u_char * )linkvarbuf;
	memcpy( sv_linkvarbuf + diff, ptr, size );
}

void *GCL_GetSavedLinkVar( void *ptr )
{
	ptrdiff_t	diff ;

	diff = ( u_char * )ptr - ( u_char * )linkvarbuf ;
	return ( void * )( sv_linkvarbuf + diff ) ;
}

void GCL_ClearSysVarPool( void )
{
	memset( sysvarbuf, 0, GCL_MAX_SYSVAR_BUF );
}

void GCL_ReadTypedValue( void *base, u_int type_desc, int index, u_int *out )
{
	u_char *bufp;
	int bit, offset;

	bufp = ( u_char * )base;

	switch( GCL_TYPE( type_desc >> 24 ) ){
	  case GCL_SHORT:
		{
			short *sp = ( short * )bufp;
			*out = sp[ index ];
		}
		break;
	  case GCL_BYTE:
	  case GCL_CHAR:
		*out = bufp[ index ];
		break;
	  case GCL_BOOL:
		bit = ( type_desc >> 16 ) & 0x0f;
		offset = index + bit;
		*out = ( bufp[ offset / 8 ] & ( 1 << ( offset % 8 ) ) ) ? 1 : 0;
		break;
	  case GCL_STRID:
	  case GCL_INT:
		*out = GCL_GetLong( ( char * )bufp + index * sizeof( int ) );
		break;
	  case GCL_PROCID:
		*out = GCL_GetStrCode( ( char * )bufp + index * sizeof( int ) );
		break;
	}
}

char *GCL_GetVar( u_char *top, u_int *type_p, int *value_p )
{
	u_int code, bank, t;
	u_char *bufp, *next;
	GCL_WORD max, offset;

	code = ( u_int )GCL_GetVarCode( ( char * )top );
	*type_p = GCL_TYPE( code >> 24 );

	bank = code & GCL_VAR_TYPE_MASK;
	if( bank == GCL_VAR_TYPE_LINK ){
		bufp = ( u_char * )linkvarbuf;
	} else if( bank == GCL_VAR_TYPE_LOCAL ){
		bufp = ( u_char * )sysvarbuf;
	} else {
		bufp = ( u_char * )var_buf;
	}
	bufp += ( code & 0xffff );

	if( GCL_TAG( code >> 24 ) == GCL_ARRAY ){
		next = GCL_GetNextValue( top + 4, &t, &max );
		next = GCL_GetNextValue( next, &t, &offset );
		if( offset >= max ){
			DBG_Printf( "get ARRAY OFFSET OVER!! code %X offset %td max %td\n", code, offset, max );
		}
		DBG_Printf( "MAX = %td offset = %td\n", max, offset );
	} else {
		offset = 0;
		next = top + 4;
	}

	GCL_ReadTypedValue( bufp, code, ( int )offset, ( u_int * )value_p );

	return ( char * )next;
}

void GCL_WriteTypedValue( void *base, u_int type_desc, int index, int value )
{
	char	*bufp;
	u_char	*bp;
	int		bit;
	u_char	mask;

	bufp = ( char * )base;

	switch( ( type_desc >> 24 ) & GCL_TYPEMASK ){
	  case GCL_STRID:
	  case GCL_INT:
		*( ( int * )bufp + index ) = value;
		break;

	  case GCL_PROCID:
		bp = ( u_char * )bufp + index * sizeof( int );
		bp[ 0 ] = ( u_char )( value >> 0 );
		bp[ 1 ] = ( u_char )( value >> 8 );
		bp[ 2 ] = ( u_char )( value >> 16 );
		break;

	  case GCL_SHORT:
		*( ( short * )bufp + index ) = ( short )value;
		break;

	  case GCL_BYTE:
	  case GCL_CHAR:
		bufp[ index ] = ( char )value;
		break;

	  case GCL_BOOL:

		bit = index + ( ( type_desc >> 16 ) & 0x0f );
		bp = ( u_char * )bufp + ( bit / 8 );
		mask = 1 << ( bit % 8 );
		if( value ){
			*bp |= mask;
		} else {
			*bp &= ~mask;
		}
		break;
	}
}

char *GCL_SetVar( u_char *top, int value )
{
	char	*next;
	u_int	code, t;
	u_char	*bufp;
	GCL_WORD	max, offset;

	code = GCL_GetVarCode( ( char * )top );

	if( ( code & GCL_VAR_TYPE_MASK ) == GCL_VAR_TYPE_LINK ){
		bufp = ( u_char * )linkvarbuf;
	} else if( ( code & GCL_VAR_TYPE_MASK ) == GCL_VAR_TYPE_LOCAL ){
		bufp = ( u_char * )sysvarbuf;
	} else {
		bufp = ( u_char * )var_buf;
	}
	bufp += ( code & 0xffff );

	if( ( ( code >> 24 ) & GCL_TAGMASK ) == GCL_ARRAY ){
		next = ( char * )GCL_GetNextValue( top + 4, &t, &max );
		next = ( char * )GCL_GetNextValue( ( u_char * )next, &t, &offset );
		if( offset >= max ){
			DBG_Printf( "set ARRAY OFFSET OVER!! code %X offset %td max %td\n", code, offset, max );
		}
		DBG_Printf( "SET MAX = %td offset = %td\n", max, offset );
	} else {
		offset = 0;
		next = ( char * )top + 4;
	}
	GCL_WriteTypedValue( bufp, code, ( int )offset, value );

	return next;
}

char *GCL_GetVarRef( char *top, GCL_VAR_REF *ref )
{
	char	*next;
	u_int	t;
	GCL_WORD	max, offset;

	memcpy( ref->code, top, 4 );

	if( ( ref->code[ 0 ] & GCL_TAGMASK ) == GCL_ARRAY ){
		next = ( char * )GCL_GetNextValue( ( u_char * )top + 4, &t, &max );
		next = ( char * )GCL_GetNextValue( ( u_char * )next, &t, &offset );

		ref->max = ( u_short )max;
		ref->offset = ( u_short )offset;
	} else {
		next = top + 4;
		ref->max = 1;
		ref->offset = 0;
	}
	return next;
}

void GCL_SetVarRef( GCL_VAR_REF *ref, int offset, int value )
{
	u_int	code;
	u_char	*bufp;

	code = GCL_GetVarCode( ( char * )ref->code );

	if( ( code & GCL_VAR_TYPE_MASK ) == GCL_VAR_TYPE_LINK ){
		bufp = ( u_char * )linkvarbuf;
	} else if( ( code & GCL_VAR_TYPE_MASK ) == GCL_VAR_TYPE_LOCAL ){
		bufp = ( u_char * )sysvarbuf;
	} else {
		bufp = ( u_char * )var_buf;
	}
	bufp += ( code & 0xffff );

	if( ( ( code >> 24 ) & GCL_TAGMASK ) == GCL_ARRAY ){
		offset += ref->offset;
		if( offset >= ref->max ){
			DBG_Printf( "ref ARRAY OFFSET OVER!! code %X offset %d max %d\n", code, offset, ref->max );
		}
		DBG_Printf( "SET MAX = %d offset = %d\n", ref->max, offset );
	} else if( offset > 0 ){
		DBG_Printf( "SetVarRef var\n" );
	}
	GCL_WriteTypedValue( bufp, code, offset, value );
}

int GCL_ReadVarRef( GCL_VAR_REF *ref, int offset )
{
	u_int	code;
	u_char	*bufp;
	u_int	value;

	code = GCL_GetVarCode( ( char * )ref->code );

	if( ( code & GCL_VAR_TYPE_MASK ) == GCL_VAR_TYPE_LINK ){
		bufp = ( u_char * )linkvarbuf;
	} else if( ( code & GCL_VAR_TYPE_MASK ) == GCL_VAR_TYPE_LOCAL ){
		bufp = ( u_char * )sysvarbuf;
	} else {
		bufp = ( u_char * )var_buf;
	}
	bufp += ( code & 0xffff );

	if( ( ( code >> 24 ) & GCL_TAGMASK ) == GCL_ARRAY ){
		offset += ref->offset;
		if( offset >= ref->max ){
			DBG_Printf( "ARRAY OFFSET OVER!!\n" );
		}
		DBG_Printf( "MAX = %d offset = %d\n", ref->max, offset );
	} else if( offset > 0 ){
		DBG_Printf( "ReadVarRef var\n" );
	}
	GCL_ReadTypedValue( bufp, code, offset, &value );

	return value;
}

char *GCL_VarSaveBuffer( char *top )
{
	GCL_VAR_REF	ref;
	char		*next;
	u_int		code;
	u_char		*bufp;
	int			offset;
	int			value;

	next = GCL_GetVarRef( top, &ref );
	value = GCL_ReadVarRef( &ref, 0 );

	code = GCL_GetVarCode( ( char * )ref.code );
	GCL_ASSERT( ( code & GCL_VAR_TYPE_MASK ) != GCL_VAR_TYPE_LOCAL );

	if( ( code & GCL_VAR_TYPE_MASK ) == GCL_VAR_TYPE_LINK ){
		bufp = ( u_char * )sv_linkvarbuf;
	} else {
		bufp = ( u_char * )sv_var_buf;
	}
	bufp += ( code & 0xffff );

	offset = 0;
	if( ( ( code >> 24 ) & GCL_TAGMASK ) == GCL_ARRAY ){
		offset += ref.offset;
		if( offset >= ref.max ){
			DBG_Printf( "ARRAY OFFSET OVER!!\n" );
		}
		DBG_Printf( "SET MAX = %d offset = %d\n", ref.max, offset );
	}
	GCL_WriteTypedValue( bufp, code, offset, value );

	return next;
}

int GCL_ReadSavedVar( char *top )
{
	GCL_VAR_REF	ref;
	u_int		code;
	u_char		*bufp;
	int			offset;
	u_int		value;

	GCL_GetVarRef( top, &ref );

	code = GCL_GetVarCode( ( char * )ref.code );
	GCL_ASSERT( ( code & GCL_VAR_TYPE_MASK ) != GCL_VAR_TYPE_LOCAL );

	if( ( code & GCL_VAR_TYPE_MASK ) == GCL_VAR_TYPE_LINK ){
		bufp = ( u_char * )sv_linkvarbuf;
	} else {
		bufp = ( u_char * )sv_var_buf;
	}
	bufp += ( code & 0xffff );

	offset = 0;
	if( ( ( code >> 24 ) & GCL_TAGMASK ) == GCL_ARRAY ){
		offset += ref.offset;
		if( offset >= ref.max ){
			DBG_Printf( "ARRAY OFFSET OVER!!\n" );
		}
		DBG_Printf( "SET MAX = %d offset = %d\n", ref.max, offset );
	}
	GCL_ReadTypedValue( bufp, code, offset, &value );

	return value;
}

void *GCL_GetLinkvarSaveAreaTop( void )
{
	return sv_linkvarbuf;
}

void *GCL_GetVarSaveAreaTop( void )
{
	return sv_var_buf;
}
