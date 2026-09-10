#ifndef __LIBGCL_H__
#define __LIBGCL_H__

#include "mgs_type.h"
#include <stdint.h>

/* The interpreter's one generic value slot. Bytecode puts integers in it,
   but also block bodies and string literals, which are real addresses. */
typedef intptr_t GCL_WORD ;

#define MAX_VAR_BUF			( 7 * 1024 )
#define GCL_MAX_LINKVAR_BUF	0x1060
#define GCL_MAX_SYSVAR_BUF	0x200

#define GCL_MAX_COMMAND_NEST	24
#define GCL_MAX_ARGS_BUF		32

#define GCL_MAX_ARGS		8
#define GCL_PROC_MAX_ARGS	16

#define STRCODE_SIZE	3

#define GCL_ASSERT( c )		( (void)0 )

#define HANGUP()		( (void)0 )

typedef struct {
	char *proc_table;

	int proc_num;
	char *proc_body;
	char *script_body;
	u_int proc_size;
	u_int script_size;
} GCL_SCRIPT;

typedef struct {
	char *block_top;
	u_char const *resource_table;
	char *string_table;
	char *font_data;
	u_int resource_count;
	u_int string_size;
} GCL_STRING_RESOURCE;

typedef struct {
	GCL_SCRIPT script;
	GCL_STRING_RESOURCE res;
} GCL_ENVIRONMENT;

typedef int GCL_COMMANDFUNC( char *top );

#define GCL_OK		0
#define GCL_RETURN	1
#define GCL_ERROR	-1

typedef struct {
	int id;
	GCL_COMMANDFUNC *func;
} GCL_COMMANDLIST;

typedef struct _gcl_commanddef {
	struct _gcl_commanddef *next;
	int n_commlist;
	GCL_COMMANDLIST *commlist;
} GCL_COMMANDDEF;

int GCL_DelCommMulti( GCL_COMMANDDEF *def );
void GCL_SetProcSelectNo( int no );
char *GCL_GetFontDataTop( void );
void GCL_SaveCurrentEnvironment( GCL_ENVIRONMENT *gclenv );
void GCL_RestoreEnvironment( GCL_ENVIRONMENT *gclenv );
void *GCL_GetLinkvarSaveAreaTop( void );
void *GCL_GetVarSaveAreaTop( void );

#define GCL_COMMANDS( a )	{ NULL, sizeof( a ) / sizeof( GCL_COMMANDLIST ), a }

typedef struct {
	u_short argc;
	GCL_WORD *argv;
} GCL_ARGS;

typedef struct _gcl_var_ref {
	unsigned char code[4];
	unsigned short max;
	unsigned short offset;
} GCL_VAR_REF;

#define GCL_END		0x00

#define GCL_SHORT	0x01
#define GCL_BYTE	0x02
#define GCL_CHAR	0x03
#define GCL_BOOL	0x04
#define GCL_VECTOR	0x05
#define GCL_STRID	0x06
#define GCL_STRING	0x07
#define GCL_PROCID	0x08
#define GCL_INT		0x09
#define GCL_SYMBOL	0x0a
#define GCL_SYMBOL2	0x0b
#define GCL_SYMBOL3	0x0c
#define GCL_STRID2	0x0d
#define GCL_STRRES	0x0e

#define GCL_TYPEMASK	0x0f
#define GCL_TYPE( a )	( (a) & GCL_TYPEMASK )

#define GCL_CONST	0x00
#define GCL_VAR		0x10
#define GCL_ARRAY	0x20

#define GCL_EXPR	0x30

#define GCL_ARG		0x40
#define GCL_OPTION	0x50
#define GCL_COMMAND	0x60
#define GCL_PROC	0x70
#define GCL_BLOCK	0x80
#define GCL_LOCAL	0x90

#define GCL_VALUE	0xc0
#define GCL_OP		0xa0
#define GCL_OP_MASK	0xe0

#define GCL_WILD	0xf0
#define GCL_REPEAT	0xe0

#define GCL_TAGMASK	0xf0
#define GCL_TAG( a )	( (a) & GCL_TAGMASK )

#define GCL_VAR_TYPE_GLOBAL	0x000000
#define GCL_VAR_TYPE_LOCAL	0x100000
#define GCL_VAR_TYPE_SYSTEM	0x400000
#define GCL_VAR_TYPE_LINK	0x800000
#define GCL_VAR_TYPE_MASK	0xf00000

extern char *linkvarbuf;
extern char *sv_linkvarbuf;
extern char *var_buf;
extern char *sv_var_buf;
extern char sysvarbuf[ GCL_MAX_SYSVAR_BUF ];

static inline int GCL_GetLong( char const *ptr )
{
	unsigned char const *p = ( unsigned char const * )ptr;
	return (int)( (u_int)p[3] << 24 | (u_int)p[2] << 16 | (u_int)p[1] << 8 | p[0] );
}

static inline int GCL_GetVarCode( char const *ptr )
{
	unsigned char const *p = ( unsigned char const * )ptr;

	return ( p[0] << 24 ) | ( p[1] << 16 ) | ( p[2] << 8 ) | ( p[3] );
}

static inline int GCL_Get3Bytes( char const *ptr )
{
	unsigned char const *p = ( unsigned char const * )ptr;
	return ( p[2] << 16 ) | ( p[1] << 8 ) | ( p[0] );
}

static inline int GCL_GetShort( char const *ptr )
{
	unsigned char const *p = ( unsigned char const * )ptr;
	return ( signed short )( ( p[1] << 8 ) | ( p[0] ) );
}

static inline unsigned int GCL_GetUShort( char const *ptr )
{
	unsigned char const *p = ( unsigned char const * )ptr;
	return ( unsigned short )( ( p[1] << 8 ) | ( p[0] ) );
}

static inline unsigned char GCL_GetByte( char const *ptr )
{
	return *( unsigned char const * )ptr;
}

static inline int GCL_GetStrCode( char const *ptr )
{
	unsigned char const *p = ( unsigned char const * )ptr;
	return ( p[2] << 16 ) | ( p[1] << 8 ) | ( p[0] );
}

void GCL_InitScenario( void );
void GCL_SetScenarioHandle( STRCODE handle );
void GCL_ResetSysVars( void );

void GCL_ClearCmdScopeStack( void );
int GCL_AddCommMulti( GCL_COMMANDDEF *def );
GCL_COMMANDLIST *GCL_FindCommand( int cmd_id );
int GCL_CallCommand( u_char *bytecode );
u_char *GCL_GetProcAddr( u_int proc_id, u_int *out_local_argc );
int GCL_ExecProc( u_int proc_id, GCL_ARGS *args );
int GCL_CallProc( u_char *bytecode );

u_int *MEM_BSearchU32( u_int *table, u_int key, int count );
char *GCL_GetStringResource( int id );
char *GCL_GetResourceFromInfo( GCL_STRING_RESOURCE const *resource, int id );
int GCL_LoadScriptHeader( u_char *module, u_int size );
int GCL_ExecBlockBody( u_char *bytecode, GCL_ARGS *args, int local_num );
int GCL_ExecBlock( u_char *bytecode, GCL_ARGS *args );
int GCL_ExecProcBlock( u_char *bytecode, GCL_ARGS *args, int local_num );
void GCL_ExecScript( void );

char *GCL_Parse_if( u_char *top );
int GCL_CmdIf( char *top );

int GCL_CmdSwitch( char *top );

u_int GCL_EvalOp( int op, u_int value1, u_int value2 );
int GCL_EvalExpr( u_char *data );

void GCL_InitVar( void );
void GCL_InitClearVar( void );
void GCL_SaveVar( void );
void GCL_RestoreVar( void );
void GCL_SaveLinkVar( void *ptr, u_int size );
void *GCL_GetSavedLinkVar( void *ptr );
void GCL_ClearSysVarPool( void );
void GCL_ReadTypedValue( void *base, u_int type_desc, int index, u_int *out );
char *GCL_GetVar( u_char *top, u_int *type_p, int *value_p );
void GCL_WriteTypedValue( void *base, u_int type_desc, int index, int value );
char *GCL_SetVar( u_char *top, int value );
char *GCL_GetVarRef( char *top, GCL_VAR_REF *ref );
void GCL_SetVarRef( GCL_VAR_REF *ref, int offset, int value );
int GCL_ReadVarRef( GCL_VAR_REF *ref, int offset );
char *GCL_VarSaveBuffer( char *top );
int GCL_ReadSavedVar( char *top );

u_char *GCL_GetBlockSize( u_char *top, int *size );
u_short *GCL_GetShortSize( u_short *top, u_int *size );
u_char *GCL_GetNextValue( u_char *top, u_int *type_p, GCL_WORD *value_p );
void GCL_InitArgStack( void );
GCL_WORD GCL_GetArgs( int argno );
GCL_WORD GCL_GetLocalArgs( int argno );
void GCL_SetLocalArgs( int argno, GCL_WORD value );
void GCL_InitCommandLineBuffer( void );
void GCL_SetCommandLine( char *argtop );
void GCL_UnsetCommandLine( void );
void GCL_SetArgTop( char *top );
char *GCL_GetOption( char c );
int GCL_GetNextOption( void );
int GCL_GetInt( char *ptr );
GCL_WORD GCL_GetWord( char *ptr );
GCL_WORD GCL_GetNextWord( void );
int GCL_GetIV( char *p, int *vec );
int GCL_GetSV( char *p, short *vec );
char *GCL_GetString( char *p );
void *GCL_GetResource_LE( char *p );
int GCL_GetResourceNo( char *p );
void GCL_GetNextVarRef( GCL_VAR_REF *ref );
char *GCL_SkipCommand( u_char *ptr );
char *GCL_NextStr( void );
int GCL_GetNextInt( void );
int GCL_GetNextIV( int *vec );
int GCL_GetNextSV( short *vec );
char *GCL_GetNextString( void );
void *GCL_GetNextResource_LE( void );
int GCL_GetNextResourceNo( void );
int GCL_GetOptionValue( char c, int default_value );
void GCL_ParseInit( void );

int ACT_ScriptExecByHash( void );
int ACT_ScriptCallByHash( void );
extern int hash_call_arg;
int DBG_ScriptPrintArgs( void );
int ACT_RegisterEntityEventCmd( void );
int ACT_GetArgValue( u_char *stream );
int ACT_PeekArgValue( char *top );
int DBG_PrintTaskArgs( u_char *stream );
int ACT_CallProc( void );
void ACT_RegisterProc( void );

#endif
