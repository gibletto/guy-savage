#include "pc_runtime.h"
#include "mgs_type.h"
#include "libeft.h"
#include "../libgv/libgv.h"
#include "../libgv/native_handle.h"

#include <stdio.h>
#include <stdlib.h>

#define FX_OBJTAG_ERR_NO_HANDLER	( (u64)-9999 )
#define FX_OBJTAG_ERR_INVALID		( (u64)-9998 )
#define FX_OBJTAG_ERR_BAD_HANDLE	( (u64)-9997 )
#define FX_OBJTAG_ERR_NO_TASK		( (u64)-9996 )


FX_OBJTAG_METHOD_TABLE const FX_ObjTagVTable = {
	.destroy = FX_ObjTagDestruct
} ;

void FX_ObjTagConstruct( FX_OBJTAG *obj )
{
	obj->vtable = &FX_ObjTagVTable;
	FX_LevelNodeInit( &obj->node );
	FX_ObjTagClearFields( obj );

	obj->tag = GS_HandleRegisterEffect( obj );

	FX_LevelNodeInitOwner( &obj->node, obj );
}

void FX_ObjTagDestruct( FX_OBJTAG *obj, u32 freeFlag )
{
	GS_HandleRetire( obj->tag, obj );
	obj->vtable = &FX_ObjTagVTable;
	DBG_Printf( "//+++++++++++++ OBJ_TAG DESTRUCT START +++++++++++++" );

	if( obj->flags & FX_OBJTAG_F_LINKED ){
		FX_LevelNodeUnlink( &obj->node );
	}

	obj->tag = 0;
	DBG_Printf( "//+++++++++++++ OBJ_TAG DESTRUCT END +++++++++++++" );

	if( freeFlag & 1 ){
		MEM_Free( obj );
	}
}

void FX_ObjTagInit( FX_OBJTAG *obj, u64 handle, FMATRIX *matrix,
	FVECTOR *position, void *desc, u32 a6, char category )
{
	obj->matrix = matrix;
	obj->position = position;
	obj->handle = handle;
	obj->field30 = a6;
	obj->desc = desc;
	obj->handler = NULL;

	switch( category ){
	case 1:
		FX_LevelNodeLink( &obj->node, 0 );
		break;
	case 2:
		FX_LevelNodeLink( &obj->node, 1 );
		break;
	case 3:
		FX_LevelNodeLink( &obj->node, 2 );
		break;
	case 4:
		FX_LevelNodeLink( &obj->node, 3 );
		break;
	default:
		return;
	}

	obj->flags |= FX_OBJTAG_F_LINKED;
}

void FX_ObjTagClearFields( FX_OBJTAG *obj )
{
	obj->desc = NULL;
	obj->tag = 0;
	obj->matrix = NULL;
	obj->position = NULL;
	obj->handle = 0;
	obj->flags = 0;
}

FX_OBJTAG *FX_ResolveTag( u_long64 tag )
{
	return GS_HandleResolveEffect( tag );
}

u32 FX_ObjTagIsValid( u_long64 tag )
{
	return FX_ResolveTag( tag ) != NULL;
}

u64 FX_ObjTagDispatch( u_long64 tag, int operation, FX_OBJTAG const *source,
	void const *data, void const *extra, void const *context )
{
	FX_OBJTAG	*self;
	ACT_NODE	*task;
	u64		result;

	if( !FX_ObjTagIsValid( tag ) ){
		result = FX_OBJTAG_ERR_INVALID;
		if( GS_Environment( "GS_TRACE_FX_DISPATCH" ) != NULL ){
			fprintf( stderr, "[fx-dispatch] op=%u tag=%016llx result=%lld "
				"stage=invalid\n", ( u_int )operation,
				( unsigned long long )tag, ( long long )result ) ;
		}
		return result;
	}

	self = FX_ResolveTag( tag );
	if( self->handler == NULL ){
		result = FX_OBJTAG_ERR_NO_HANDLER;
		if( GS_Environment( "GS_TRACE_FX_DISPATCH" ) != NULL ){
			fprintf( stderr, "[fx-dispatch] op=%u tag=%016llx result=%lld "
				"stage=no-handler self=%p\n", ( u_int )operation,
				( unsigned long long )tag, ( long long )result,
				( void * )self ) ;
		}
		return result;
	}

	if( !ACT_IsHandleValid( self->handle ) ){
		result = FX_OBJTAG_ERR_BAD_HANDLE;
		if( GS_Environment( "GS_TRACE_FX_DISPATCH" ) != NULL ){
			fprintf( stderr, "[fx-dispatch] op=%u tag=%016llx result=%lld "
				"stage=bad-handle self=%p handle=%016llx\n", ( u_int )operation,
				( unsigned long long )tag, ( long long )result,
				( void * )self, ( unsigned long long )self->handle ) ;
		}
		return result;
	}

	task = ACT_ResolveHandle( self->handle );
	if( task == NULL ){
		result = FX_OBJTAG_ERR_NO_TASK;
		if( GS_Environment( "GS_TRACE_FX_DISPATCH" ) != NULL ){
			fprintf( stderr, "[fx-dispatch] op=%u tag=%016llx result=%lld "
				"stage=no-task self=%p handle=%016llx\n", ( u_int )operation,
				( unsigned long long )tag, ( long long )result,
				( void * )self, ( unsigned long long )self->handle ) ;
		}
		return result;
	}

	result = self->handler( operation, task, source, data, extra, context );
	if( GS_Environment( "GS_TRACE_FX_DISPATCH" ) != NULL ){
		fprintf( stderr, "[fx-dispatch] op=%u tag=%016llx result=%lld "
			"stage=called self=%p handle=%016llx task=%p\n", ( u_int )operation,
			( unsigned long long )tag, ( long long )result, ( void * )self,
			( unsigned long long )self->handle, ( void * )task ) ;
	}
	return result;
}
