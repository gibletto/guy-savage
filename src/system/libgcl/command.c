#include "mgs_type.h"
#include "gcl_runtime.h"
#include <stdint.h>
#include <limits.h>
#include <string.h>
#include "libgv.h"
#include "libgcl.h"

static GCL_SCRIPT current_script;
static GCL_STRING_RESOURCE current_strres;
static GCL_ARGS gcl_null_args;
static int GCL_VariableVersion;

static GCL_COMMANDDEF *cmdscope_stack;

void GCL_ClearCmdScopeStack( void )
{
	cmdscope_stack = NULL;
}

int GCL_AddCommMulti( GCL_COMMANDDEF *def )
{
	def->next = cmdscope_stack;
	cmdscope_stack = def;

	return 0;
}

int GCL_DelCommMulti( GCL_COMMANDDEF *def )
{
	GCL_COMMANDDEF *p, *prev;

	if( cmdscope_stack == def ){
		cmdscope_stack = def->next;
	}
	p = prev = cmdscope_stack;
	for( ; p != NULL; prev = p, p = p->next ){
		if( p == def ){
			prev->next = p->next;
			return 0;
		}
	}
	return -1;
}

GCL_COMMANDLIST *GCL_FindCommand( int cmd_id )
{
	GCL_COMMANDDEF *def;
	GCL_COMMANDLIST *cl;
	int n;

	DBG_Printf( "FindCommand %X\n", cmd_id );

	for( def = cmdscope_stack; def != NULL; def = def->next ){
		cl = def->commlist;
		for( n = def->n_commlist; n > 0; n-- ){
			if( cl->id == cmd_id ) return cl;
			cl++;
		}
	}

	DBG_Printf( "command not found %x\n", cmd_id );
	return NULL;
}

int GCL_CallCommand( u_char *bytecode )
{
	GCL_COMMANDLIST *cl;
	u_char *p;
	u_short *next;
	u_int ofs;
	int ret;

	p = bytecode;
	cl = GCL_FindCommand( GCL_GetStrCode( ( char * )p ) );
	p += STRCODE_SIZE;

	next = GCL_GetShortSize( ( u_short * )p, &ofs );

	GCL_SetCommandLine( ( char * )next + ofs );
	GCL_SetArgTop( ( char * )next );

	DBG_Printf( "call %x\n", cl->func );
	ret = ( *cl->func )( ( char * )next );

	GCL_UnsetCommandLine();

	return ret;
}

void GCL_SetProcSelectNo( int no )
{
	GCL_WORK.proc_select_no = ( no << 24 );
}

u_char *GCL_GetProcAddr( u_int proc_id, u_int *out_local_argc )
{
	char *entry;
	u_int index = proc_id & 0x7fffffffU;

	if( out_local_argc == NULL ) return NULL;
	*out_local_argc = 0;
	if( index == 0 || index > (u_int)current_script.proc_num ) return NULL;
	entry = current_script.proc_table + ( index - 1 ) * 4;
	*out_local_argc = ( u_int )( u_char )entry[3];

	return ( u_char * )current_script.proc_body + GCL_Get3Bytes( entry );
}

int GCL_ExecProc( u_int proc_id, GCL_ARGS *args )
{
	u_char *p;
	int size;
	u_int local;

	p = GCL_GetProcAddr( proc_id, &local );
	if( p == NULL ) return GCL_ERROR;
	p = GCL_GetBlockSize( p, &size );

	return GCL_ExecProcBlock( p, args, local );
}

int GCL_CallProc( u_char *bytecode )
{
	GCL_WORD argbuf[ GCL_PROC_MAX_ARGS ];
	GCL_ARGS args;
	u_char *p;
	int id;
	int i;
	u_int type;
	GCL_WORD value;

	id = GCL_GetShort( ( char * )bytecode );
	p = bytecode + 2;
	DBG_Printf( "id %X\n", id );

	for( i = 0; ; ){
		p = GCL_GetNextValue( p, &type, &value );
		if( type == GCL_END ) break;
		if( i >= GCL_PROC_MAX_ARGS ){
			DBG_Printf( "TOO MANY ARGS PROC %d\n", GCL_PROC_MAX_ARGS );
			return GCL_ERROR;
		}
		argbuf[ i ] = value;
		i++;
	}
	args.argc = ( u_short )i;
	args.argv = argbuf;

	return GCL_ExecProc( id, &args );
}

u_int *MEM_BSearchU32( u_int *table, u_int key, int count )
{
	int low, high, mid;

	low = 0;
	high = count - 1;

	while( low < high ){
		mid = ( low + high ) / 2;
		if( table[ mid * 2 ] < key ){
			low = mid + 1;
		} else {
			high = mid;
		}
	}
	if( table[ low * 2 ] == key ){
		return &table[ low * 2 ];
	}
	return NULL;
}

char *GCL_GetStringResource( int id )
{
	return GCL_GetResourceFromInfo( &current_strres, id );
}

char *GCL_GetResourceFromInfo( GCL_STRING_RESOURCE const *cfr, int id )
{
	u_int offset;

	if( cfr == NULL || id < 0 || (u_int)id >= cfr->resource_count ||
		cfr->resource_table == NULL || cfr->string_table == NULL ) return NULL;
	offset = (u_int)GCL_GetLong( (char const *)cfr->resource_table + (u_int)id * 4 ) & 0x7fffffffU;
	return offset <= cfr->string_size ? cfr->string_table + offset : NULL;
}

static int ScriptRangeValid( u_int size, u_int offset, u_int length )
{
	return offset <= size && length <= size - offset;
}

static int ScriptBlockValid( u_char const *data, u_int size, u_int offset )
{
	u_int code, prefix, length;
	if( offset >= size || GCL_TAG( data[offset] ) != GCL_BLOCK ) return 0;
	code = data[offset] & 15;
	prefix = code < 13 ? 1 : code - 11;
	if( !ScriptRangeValid( size, offset, prefix ) ) return 0;
	length = code < 13 ? code : data[offset + 1];
	if( prefix > 2 ) length |= (u_int)data[offset + 2] << 8;
	if( prefix > 3 ) length |= (u_int)data[offset + 3] << 16;
	return length != 0 && ScriptRangeValid( size, offset + prefix, length ) &&
		data[offset + prefix + length - 1] == GCL_END;
}

int GCL_LoadScriptHeader( u_char *module, u_int size )
{
	GCL_SCRIPT script = {0};
	GCL_STRING_RESOURCE resources = {0};
	u_int cursor = 4, block, blockSize, table, strings, font, word = 0, offset, i;
	int version;
	if( module == NULL || size > INT_MAX || size < 8 ||
		(uintptr_t)module > UINTPTR_MAX - size ) return GCL_ERROR;
	version = GCL_GetLong( (char *)module );
	while( ScriptRangeValid( size, cursor, 4 ) ){
		word = (u_int)GCL_GetLong( (char *)module + cursor );
		cursor += 4;
		if( word == UINT_MAX ) break;
		++script.proc_num;
	}
	if( !ScriptRangeValid( size, cursor, 16 ) || word != UINT_MAX ) return GCL_ERROR;
	script.proc_table = (char *)module + 4;
	block = cursor;
	blockSize = (u_int)GCL_GetLong( (char *)module + block );
	table = (u_int)GCL_GetLong( (char *)module + block + 4 );
	strings = (u_int)GCL_GetLong( (char *)module + block + 8 );
	font = (u_int)GCL_GetLong( (char *)module + block + 12 );
	if( !ScriptRangeValid( size, block, blockSize ) || table < 16 ||
		strings < table || (strings - table) % 4 != 0 || font < strings ||
		!ScriptRangeValid( blockSize, font, 4 ) ) return GCL_ERROR;
	resources.block_top = (char *)module + block;
	resources.resource_table = module + block + table;
	resources.resource_count = (strings - table) / 4;
	resources.string_table = (char *)module + block + strings;
	resources.string_size = font - strings;
	resources.font_data = (char *)module + block + font;
	for( i = 0; i < resources.resource_count; ++i ){
		word = (u_int)GCL_GetLong( (char const *)resources.resource_table + i * 4 );
		offset = word & 0x7fffffffU;
		if( offset > resources.string_size || ((word & 0x80000000U) &&
			memchr( resources.string_table + offset, 0, resources.string_size - offset ) == NULL) ) return GCL_ERROR;
	}
	cursor = block + blockSize;
	if( !ScriptRangeValid( size, cursor, 4 ) ) return GCL_ERROR;
	script.proc_size = (u_int)GCL_GetLong( (char *)module + cursor );
	cursor += 4;
	if( !ScriptRangeValid( size, cursor, script.proc_size ) ) return GCL_ERROR;
	script.proc_body = (char *)module + cursor;
	for( i = 0; i < (u_int)script.proc_num; ++i ){
		offset = (u_int)GCL_Get3Bytes( script.proc_table + i * 4 );
		if( !ScriptBlockValid( (u_char *)script.proc_body, script.proc_size, offset ) ) return GCL_ERROR;
	}
	cursor += script.proc_size;
	if( !ScriptRangeValid( size, cursor, 4 ) ) return GCL_ERROR;
	script.script_size = (u_int)GCL_GetLong( (char *)module + cursor );
	cursor += 4;
	if( !ScriptRangeValid( size, cursor, script.script_size ) ||
		!ScriptBlockValid( module + cursor, script.script_size, 0 ) ) return GCL_ERROR;
	script.script_body = (char *)module + cursor;
	current_script = script;
	current_strres = resources;
	GCL_VariableVersion = version;
	DBG_Printf( "var version %X\n", version );
	return 0;
}

char *GCL_GetFontDataTop( void )
{
	return current_strres.font_data == NULL ? NULL : current_strres.font_data + sizeof( int );
}

void GCL_SaveCurrentEnvironment( GCL_ENVIRONMENT *gclenv )
{
	gclenv->script = current_script;
	gclenv->res = current_strres;
}

void GCL_RestoreEnvironment( GCL_ENVIRONMENT *gclenv )
{
	current_script = gclenv->script;
	current_strres = gclenv->res;
}

static inline int _GCL_ExecBlockBody( u_char *top )
{
	u_char *p;
	u_char *next;
	int size;

	DBG_Printf( "ExecBlock\n" );

	p = top;
	while( p != NULL ){
		switch( GCL_TAG( *p ) ){
		  case GCL_COMMAND:
			DBG_Printf( "Command\n" );
			next = GCL_GetBlockSize( p, &size );
			if( GCL_CallCommand( next ) == GCL_RETURN ){
				DBG_Printf( "RETURN\n" );
				return GCL_RETURN;
			}
			p = next + size;
			break;
		  case GCL_PROC:
			DBG_Printf( "Proc\n" );
			next = GCL_GetBlockSize( p, &size );
			GCL_Status = GCL_CallProc( next );
			p = next + size;
			break;
		  case GCL_EXPR:
			next = GCL_GetBlockSize( p, &size );
			GCL_Status = GCL_EvalExpr( next );
			p = next + size;
			break;
		  case GCL_END:
			DBG_Printf( "End\n" );
			return 0;
		  default:
			DBG_Printf( "SCRIPT COMMAND ERROR %x\n", *p );
			HANGUP();
		}
	}
	DBG_Printf( "ERROR in script\n" );
	HANGUP();
	return 0;
}

int GCL_ExecBlockBody( u_char *bytecode, GCL_ARGS *args, int local_num )
{
	GCL_ARG_SLOT *org_stack;
	int res;

	org_stack = GCL_SetArgStack( args, local_num );

	res = _GCL_ExecBlockBody( bytecode );

	GCL_UnsetArgStack( org_stack );

	return res;
}

int GCL_ExecBlock( u_char *bytecode, GCL_ARGS *args )
{
	if( GCL_ExecBlockBody( bytecode, args, 0 ) == GCL_RETURN ){
		return GCL_Status;
	}
	GCL_Status = 0;
	return 0;
}

int GCL_ExecProcBlock( u_char *bytecode, GCL_ARGS *args, int local_num )
{
	if( args == NULL ){
		args = &gcl_null_args;
	}
	if( GCL_ExecBlockBody( bytecode, args, local_num ) == GCL_RETURN ){
		return GCL_Status;
	}
	GCL_Status = 0;
	return 0;
}

void GCL_ExecScript( void )
{
	u_char *datatop;
	u_char *next;
	int size;

	datatop = ( u_char * )current_script.script_body;
	if( datatop == NULL ) return;
	DBG_Printf( "datatop = %X\n", datatop );

	if( GCL_TAG( *datatop ) != GCL_BLOCK ){
		DBG_Printf( "NOT SCRIPT DATA %X !!\n", *datatop );
		HANGUP();
	}

	next = GCL_GetBlockSize( datatop, &size );
	GCL_ExecBlock( next, &gcl_null_args );
}
