#ifndef __GCL_RUNTIME_H__
#define __GCL_RUNTIME_H__

#include "libgcl.h"

typedef union {
	GCL_WORD value;
	GCL_ARGS *args;
} GCL_ARG_SLOT;

typedef struct {
	char *next_str_ptr;
	int status;
	int proc_select_no;
	char **commandline_p;
	char *commandlines[ GCL_MAX_COMMAND_NEST ];
	GCL_ARG_SLOT *argstack_p;
	GCL_ARG_SLOT argbuffer[ GCL_MAX_ARGS_BUF ];
} GCL_WORK_T;

extern GCL_WORK_T gcl_work;
#define GCL_WORK		( gcl_work )
#define GCL_Status		GCL_WORK.status
#define GCL_NextStrPtr	GCL_WORK.next_str_ptr

GCL_ARG_SLOT *GCL_SetArgStack( GCL_ARGS *args, int local_args_num );
void GCL_UnsetArgStack( GCL_ARG_SLOT *stack );

#endif
