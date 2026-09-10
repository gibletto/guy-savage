#ifndef __GAME_RESOURCE_H__
#define __GAME_RESOURCE_H__

#ifdef __LIBGCL_H__
void	GM_SetResourceInfo( GCL_STRING_RESOURCE *res ) ;
void	GM_SetResourceId( int ref_id, int res_id ) ;
#endif
void	*GM_GetResource( int ref_id, int offset ) ;

#endif
