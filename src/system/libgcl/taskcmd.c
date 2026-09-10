#include "mgs_type.h"
#include "gcl_runtime.h"
#include "../libgv/libgv.h"
#include "../libhzx/libhzx.h"
#include "../../game/chara.h"
#include "libgcl.h"

static int hash_call_flag;

int hash_call_arg;

int ACT_ScriptExecByHash( void )
{
	int			hash;
	GM_NEWCHARA	*func;
	int			save;

	hash = GCL_GetNextInt();
	func = GM_GetCharaID( hash );
	if( func == NULL ){
		DBG_Printf( "command %X(%d) not found\n", hash, hash );
		return GCL_ERROR;
	}

	save = hash_call_flag;
	hash_call_flag = TRUE;
	GCL_Status = ( int )( u_int )func();
	hash_call_flag = save;

	return GCL_OK;
}

int ACT_ScriptCallByHash( void )
{
	int			hash;
	GM_NEWCHARA	*func;
	int			save;

	hash = GCL_GetNextInt();
	func = GM_GetCharaID( hash );
	if( func == NULL ) return GCL_ERROR;

	hash_call_arg = GCL_GetNextInt();
	save = hash_call_flag;
	hash_call_flag = TRUE;
	func();
	hash_call_flag = save;

	return GCL_OK;
}

int DBG_ScriptPrintArgs( void )
{
	ACT_MSG	msg = { 0 };
	int		arguments[ ACT_SCRIPT_MESSAGE_ARGS ];
	int		result;

	msg.address = GCL_GetNextInt();
	msg.message = arguments;

	while( GCL_NextStr() != NULL ){
		if( msg.message_len == ACT_SCRIPT_MESSAGE_ARGS ) return GCL_ERROR;
		arguments[ msg.message_len++ ] = GCL_GetNextInt();
	}

	result = ACT_MsgSend( &msg );

	return ( result < 0 ) ? GCL_ERROR : GCL_OK;
}

#define COL_HAZARD_STRCODE_1	0x54a56b
#define COL_HAZARD_STRCODE_2	0x0014c9
#define COL_HAZARD_STRCODE_3	0x61d56b
#define COL_HAZARD_STRCODE_4	0x670d6b

int ACT_RegisterEntityEventCmd( void )
{
	HZD_LISTENER		hazard = { 0 };
	int					entity_hash;
	int					msg_id;
	int					haz_type;
	GCL_WORD			param;

	entity_hash = GCL_GetNextInt();
	msg_id      = GCL_GetNextInt();
	haz_type    = GCL_GetNextInt();
	param       = GCL_GetNextWord();

	if( haz_type == COL_HAZARD_STRCODE_1 ){
		haz_type = 4;
	} else if( haz_type > COL_HAZARD_STRCODE_1 ){
		if( haz_type == COL_HAZARD_STRCODE_3 ){
			haz_type = 2;
		} else if( haz_type == COL_HAZARD_STRCODE_4 ){
			haz_type = 1;
		}
	} else {
		if( haz_type == COL_HAZARD_STRCODE_2 ){
			haz_type = 7;
		}
	}

	COL_InitHazardListener( &hazard, msg_id, 0, haz_type, ( u_char * )param );
	return COL_RegisterHazardListener( entity_hash, &hazard ) < 0 ? GCL_ERROR : GCL_OK;
}

int ACT_GetArgValue( u_char *stream )
{
	u_int type;
	GCL_WORD value;

	GCL_GetNextValue( stream, &type, &value );
	GCL_Status = ( int )value;

	return GCL_OK;
}

int ACT_PeekArgValue( char *top )
{
	( void )top;
	if( GCL_NextStr() == NULL ){
		GCL_Status = 0;
	} else {
		GCL_Status = GCL_GetNextInt();
	}

	return GCL_RETURN;
}

int DBG_PrintTaskArgs( u_char *stream )
{
	u_int type;
	GCL_WORD value;
	u_char *p;

	DBG_Printf( "print:" );

	while( stream != NULL ){
		stream = GCL_GetNextValue( stream, &type, &value );
		if( type == GCL_END ) break;

		if( type == GCL_STRING ){
			DBG_Printf( "%s ", ( char * )value );
		} else if( type == GCL_STRRES ){
			for( p = ( u_char * )value; *p != '\0'; p++ ){
				DBG_Printf( "%02X ", *p );
			}
		} else {
			DBG_Printf( "%d(%X) ", ( int )value, ( u_int )value );
		}
	}

	DBG_Printf( "\n" );

	return GCL_OK;
}

int ACT_CallProc( void )
{
	GCL_ARGS	args;
	GCL_WORD		argbuf[ GCL_PROC_MAX_ARGS ];
	u_char		*stream;
	int			proc_id;
	int			i;
	u_int		type;
	GCL_WORD	value;

	i = 0;
	proc_id = GCL_GetNextInt();
	stream = ( u_char * )GCL_NextStr();

	while( stream != NULL ){
		stream = GCL_GetNextValue( stream, &type, &value );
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

	return GCL_ExecProc( proc_id, &args );
}

static int get_arg_command( char *top )
{
	return ACT_GetArgValue( ( u_char * )top );
}

static int call_proc_command( char *top )
{
	( void )top;
	return ACT_CallProc();
}

static int print_args_command( char *top )
{
	return DBG_PrintTaskArgs( ( u_char * )top );
}

static GCL_COMMANDLIST taskcmd_commands[] =
{
	{ 0x000d86, GCL_CmdIf },
	{ 0xa65db5, GCL_CmdSwitch },
	{ 0x34648c, get_arg_command },
	{ 0x3311ec, call_proc_command },
	{ 0x8be398, ACT_PeekArgValue },
	{ 0x3ab23b, print_args_command },
};

static GCL_COMMANDDEF taskcmd_commanddef = GCL_COMMANDS( taskcmd_commands );

void ACT_RegisterProc( void )
{
	GCL_AddCommMulti( &taskcmd_commanddef );
}
