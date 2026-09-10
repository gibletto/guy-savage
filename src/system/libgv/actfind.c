#include "mgs_type.h"
#include "libgv.h"
#include "../libhzx/libhzx.h"

static int ACT_FindCategoryCursor;
static int ACT_FindOrderIndex;

void ACT_ResetSearchState( void )
{
	ACT_FindCategoryCursor = 0;
	ACT_FindOrderIndex = 0;
}

static int const ACT_FindKind3AOrder[] = { 5, 6, -1 } ;
static int const ACT_FindKind0Or2Order[] = { 0, 2, 3, -1 } ;
static int const ACT_FindKind6Order[] = { 4, 5, 6, 7, -1 } ;
static int const ACT_FindFirstKind6Order[] = { 5, 6, 7, -1 } ;


void ACT_SelectCategory5( void )
{
	COL_ListReset( 5 ) ;
}

void ACT_PeekCategory5( void )
{
	COL_ListNext( 5, 0 ) ;
}

void ACT_ResetCategory5( void )
{
	COL_ListReset( 5 ) ;
}

COL_OBJ *ACT_DrainCategory5UntilKind3( void )
{
	COL_OBJ	*obj ;

	do {
		obj = COL_ListNext( 5, 0 ) ;
		if( obj == NULL ) return NULL ;
	} while( obj->kind != ACT_CAT_KIND_3 || ( obj->flags & ACT_CAT_ACTIVE_FLAG ) == 0 ) ;

	return obj ;
}

void ACT_BeginFindKind3A( void )
{
	ACT_FindOrderIndex = 0 ;
	ACT_FindCategoryCursor = ACT_FindKind3AOrder[ 0 ] ;
	COL_ListReset( ACT_FindKind3AOrder[ 0 ] ) ;
}

COL_OBJ *ACT_FindNextKind3A( void )
{
	COL_OBJ	*obj ;
	int			category ;

	category = ACT_FindCategoryCursor ;
	while( category < ACT_FIND_CATEGORY_NONE ){
		while( ( obj = COL_ListNext( category, 0 ) ) != NULL ){
			if( obj->kind == ACT_CAT_KIND_3 && ( obj->flags & ACT_CAT_ACTIVE_FLAG ) != 0 ){
				return obj ;
			}
		}
		ACT_FindOrderIndex++ ;
		category = ACT_FindKind3AOrder[ ACT_FindOrderIndex ] ;
		if( category < 0 ){
			ACT_FindCategoryCursor = ACT_FIND_CATEGORY_NONE ;
			return NULL ;
		}
		ACT_FindCategoryCursor = category ;
		COL_ListReset( category ) ;
	}
	return NULL ;
}

void ACT_SelectCategory6( void )
{
	COL_ListReset( 6 ) ;
}

COL_OBJ *ACT_DrainCategory6UntilKind3( void )
{
	COL_OBJ	*obj ;

	do {
		obj = COL_ListNext( 6, 0 ) ;
		if( obj == NULL ) return NULL ;
	} while( obj->kind != ACT_CAT_KIND_3 || ( obj->flags & ACT_CAT_ACTIVE_FLAG ) == 0 ) ;

	return obj ;
}

void ACT_BeginFindGroup4A( void )
{
	ACT_FindCategoryCursor = 4 ;
	ACT_FindOrderIndex = 0 ;
	COL_ListReset( 4 ) ;
}


COL_OBJ *ACT_FindNextKind3B( void )
{
	COL_OBJ	*obj ;
	int			category ;

	category = ACT_FindCategoryCursor ;
	if( category >= ACT_FIND_CATEGORY_NONE ) return NULL ;

	for( ;; ){
		while( ( obj = COL_ListNext( ACT_FindCategoryCursor, 0 ) ) == NULL ){
			if( category != 4 ){
				ACT_FindCategoryCursor = ACT_FIND_CATEGORY_NONE ;
				return NULL ;
			}
			ACT_FindCategoryCursor = 6 ;
			COL_ListReset( 6 ) ;
			category = 6 ;
		}
		if( obj->kind == ACT_CAT_KIND_3 && ( obj->flags & ACT_CAT_ACTIVE_FLAG ) != 0 ){
			return obj ;
		}
	}
}

void ACT_BeginFindGroup4B( void )
{
	ACT_FindCategoryCursor = 4 ;
	ACT_FindOrderIndex = 0 ;
	COL_ListReset( 4 ) ;
}

COL_OBJ *ACT_FindNextKind3Or6( void )
{
	COL_OBJ	*obj ;
	int			category ;

	category = ACT_FindCategoryCursor ;
	if( category >= ACT_FIND_CATEGORY_NONE ) return NULL ;

	for( ;; ){
		while( ( obj = COL_ListNext( ACT_FindCategoryCursor, 0 ) ) == NULL ){
			category++ ;
			if( category >= ACT_FIND_CATEGORY_NONE ) return NULL ;
			ACT_FindCategoryCursor = category ;
			COL_ListReset( category ) ;
		}
		if( ( obj->kind == ACT_CAT_KIND_3 || obj->kind == ACT_CAT_KIND_6 ) &&
			( obj->flags & ACT_CAT_ACTIVE_FLAG ) != 0 ){
			return obj ;
		}
	}
}

void ACT_BeginFindKind0Or2( void )
{
	ACT_FindOrderIndex = 0 ;
	ACT_FindCategoryCursor = ACT_FindKind0Or2Order[ 0 ] ;
	COL_ListReset( ACT_FindKind0Or2Order[ 0 ] ) ;
}

COL_OBJ *ACT_FindNextKind0Or2( long altMask )
{
	COL_OBJ	*obj ;
	int			category ;
	int			bufferFlag ;

	bufferFlag = ~COL_FrameParity & 1 ;
	category = ACT_FindCategoryCursor ;

	for( ;; ){
		if( category >= ACT_FIND_CATEGORY_NONE ) return NULL ;

		while( ( obj = COL_ListNext( ACT_FindCategoryCursor, bufferFlag ) ) != NULL ){
			if( !COL_IsObjectValid( obj ) ) continue ;

			if( altMask == 0 ){
				if( obj->kind == ACT_CAT_KIND_0 && ( obj->group_id & ACT_AI_STATE_KIND0_MASK ) != 0 ){
					return obj ;
				}
			} else {
				if( ( obj->kind == ACT_CAT_KIND_0 || obj->kind == ACT_CAT_KIND_2 ) &&
					( obj->group_id & ACT_AI_STATE_KIND0OR2_MASK ) != 0 ){
					return obj ;
				}
			}
		}

		ACT_FindOrderIndex++ ;
		category = ACT_FindKind0Or2Order[ ACT_FindOrderIndex ] ;
		if( category < 0 ){
			ACT_FindCategoryCursor = ACT_FIND_CATEGORY_NONE ;
			return NULL ;
		}
		ACT_FindCategoryCursor = category ;
		COL_ListReset( category ) ;
	}
}

COL_OBJ *ACT_FindKind6ById( int id )
{
	COL_OBJ	*current ;
	int			category ;
	int			index ;

	category = ACT_FindKind6Order[ 0 ] ;
	if( category >= ACT_FIND_CATEGORY_NONE ) return NULL ;

	index = 0 ;
	do {
		COL_ListReset( category ) ;
		while( COL_ListNext( category, 0 ) != NULL ){
			current = COL_ObjectListHead[ category ] ;
			if( current->exclusionId == ( u_int )id && current->kind == ACT_CAT_KIND_6 ){
				return current ;
			}
		}
		index++ ;
		category = ACT_FindKind6Order[ index ] ;
		if( category < 0 ) return NULL ;
	} while( category < ACT_FIND_CATEGORY_NONE ) ;

	return NULL ;
}

void ACT_BeginFindKind3A2( void )
{
	ACT_FindOrderIndex = 0 ;
	ACT_FindCategoryCursor = ACT_FindKind3AOrder[ 0 ] ;
	COL_ListReset( ACT_FindKind3AOrder[ 0 ] ) ;
}

COL_OBJ *ACT_FindFirstKind6( void )
{
	COL_OBJ	*obj ;
	int			category ;

	category = ACT_FindCategoryCursor ;

	for( ;; ){
		if( category >= ACT_FIND_CATEGORY_NONE ) return NULL ;

		while( ( obj = COL_ListNext( ACT_FindCategoryCursor, 0 ) ) != NULL ){
			if( obj->kind == ACT_CAT_KIND_6 ) return obj ;
		}

		ACT_FindOrderIndex++ ;
		category = ACT_FindFirstKind6Order[ ACT_FindOrderIndex ] ;
		if( category < 0 ){
			ACT_FindCategoryCursor = ACT_FIND_CATEGORY_NONE ;
			return NULL ;
		}
		ACT_FindCategoryCursor = category ;
		COL_ListReset( category ) ;
	}
}
