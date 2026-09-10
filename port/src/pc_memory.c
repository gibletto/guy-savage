#include "mgs_type.h"
#include "pc_memory.h"

void FlushCache( int mode )
{
	( void )mode;
	GS_MEMORY_BARRIER();
}

void SyncDCache( void *start, void *end )
{
	( void )start;
	( void )end;
	GS_MEMORY_BARRIER();
}

void InvalidDCache( void *start, void *end )
{
	( void )start;
	( void )end;
	GS_MEMORY_BARRIER();
}

void iInvalidDCache( void *start, void *end )
{
	( void )start;
	( void )end;
	GS_MEMORY_BARRIER();
}
