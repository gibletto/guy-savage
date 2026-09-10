#ifndef GS_SHARED_H
#define GS_SHARED_H

#include "mgs_type.h"
#include "loader_types.h"

u_int	STR_Strcode( u_char const *name ) ;
void	GV_LenVec3( SVECTOR *vec1, SVECTOR *vec2, int len1, int len2 ) ;
int		GV_DiffDirU( int from, int to ) ;
int		GV_DiffDirS( int from, int to ) ;
int		GV_DiffDirAbs( int from, int to ) ;
extern int	MT_ExchangeListCount ;
void	MT_InitExchangeSeList( void ) ;
void	MT_Initialize( void ) ;
void	GS_PC_InitLoaderRegistry( void ) ;
void	GS_PC_ShutdownLoaderRegistry( void ) ;
int		GS_PC_InitMemorySystem( void ) ;
void	GS_PC_ShutdownMemorySystem( void ) ;
void	GS_PC_InitGameCommandScope( void ) ;
void	*MEM_Alloc( u_int size, u_int heapId, u_int align ) ;
void	MEM_Free( void *ptr ) ;
void	MEM_Update( void ) ;
int		GV_GetFreeMemorySize( int heapId ) ;
void	GCL_ExecScript( void ) ;

#endif
