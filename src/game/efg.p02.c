#include <math.h>
#include <string.h>

#include "mgs_type.h"
#include "game.h"

#define STG_EFG_LENSQ_EPSILON	1e-12f
#define STG_EFG_PARAM_SCALE	128.0f
#define STG_EFG_VECTOR_MAX	64
#define STG_EFG_RANGE_MAX	64

typedef struct {
	float x, y, z ;
	int id ;
} STG_EFG_VECTOR_ENTRY ;

typedef struct {
	STG_EFG_RANGE range ;
	int id ;
} STG_EFG_RANGE_ENTRY ;

typedef char STG_EFG_VECTOR_ENTRY_size_check[
	sizeof( STG_EFG_VECTOR_ENTRY ) == 16 &&
	offsetof( STG_EFG_VECTOR_ENTRY, id ) == 12 ? 1 : -1 ] ;
typedef char STG_EFG_RANGE_ENTRY_size_check[
	sizeof( STG_EFG_RANGE_ENTRY ) == 12 &&
	offsetof( STG_EFG_RANGE_ENTRY, id ) == 8 ? 1 : -1 ] ;

static int STG_EfgVectorCount ;
static STG_EFG_VECTOR_ENTRY STG_EfgVectors[ STG_EFG_VECTOR_MAX ] ;
static int STG_EfgRangeCount ;
static STG_EFG_RANGE_ENTRY STG_EfgRanges[ STG_EFG_RANGE_MAX ] ;
static FVECTOR STG_EfgDefaultVector = { 1.0f, 0.0f, 0.0f, 0.0f } ;
static STG_EFG_RANGE STG_EfgDefaultRange = { 18000.0f, 6000.0f } ;

static STG_EFG_VECTOR_ENTRY *STG_EfgFindVector( int id )
{
	STG_EFG_VECTOR_ENTRY *entry ;
	int count ;

	entry = STG_EfgVectors ;
	/* The original includes the next-free slot, even after a count reset. */
	count = STG_EfgVectorCount < STG_EFG_VECTOR_MAX ?
		STG_EfgVectorCount : STG_EFG_VECTOR_MAX - 1 ;
	while( count >= 0 ){
		if( entry->id == id ){
			return entry ;
		}
		entry++ ;
		count-- ;
	}
	return NULL ;
}

static void STG_EfgAddVector( FVECTOR const *vector, int id )
{
	STG_EFG_VECTOR_ENTRY *entry ;

	if( STG_EfgVectorCount >= STG_EFG_VECTOR_MAX ){
		return ;
	}
	entry = &STG_EfgVectors[ STG_EfgVectorCount ] ;
	entry->x = vector->vx ;
	entry->y = vector->vy ;
	entry->z = vector->vz ;
	entry->id = id ;
	STG_EfgVectorCount++ ;
}

void STG_EfgGetVector( FVECTOR *out, int id )
{
	STG_EFG_VECTOR_ENTRY *entry ;
	void const *source ;

	entry = NULL ;
	if( id != 0 ){
		entry = STG_EfgFindVector( id ) ;
	}
	if( entry != NULL ){
		source = entry ;
	}else{
		source = &STG_EfgDefaultVector ;
	}
	memcpy( out, source, sizeof( *out ) ) ;
}

static __attribute__(( noinline, noclone, noipa )) float EFG_SafeSqrt( float value )
{
	value = sqrtf( value ) ;
	return value ;
}

static __attribute__(( noinline, noclone, noipa )) float EFG_SafeInvSqrt( float value )
{
	return 1.0f / sqrtf( value ) ;
}

void STG_EfgSetVector( FVECTOR *vector, int id )
{
	STG_EFG_VECTOR_ENTRY	*entry ;
	float			lengthSquared ;
	float			length ;
	float			inverseLength ;

	if( id == 0 || vector == NULL ){
		return ;
	}

	lengthSquared = vector->vx * vector->vx +
		vector->vy * vector->vy + vector->vz * vector->vz ;
	length = EFG_SafeSqrt( lengthSquared ) ;
	if( length == 0.0f ){
		return ;
	}

	if( STG_EFG_LENSQ_EPSILON < lengthSquared ){
		inverseLength = EFG_SafeInvSqrt( lengthSquared ) ;
		vector->vx *= inverseLength ;
		vector->vy *= inverseLength ;
		vector->vz *= inverseLength ;
		vector->vw *= inverseLength ;
	}

	entry = STG_EfgFindVector( id ) ;
	if( entry != NULL ){
		memcpy( entry, vector, sizeof( *entry ) ) ;
	}else{
		STG_EfgAddVector( vector, id ) ;
	}
}

void STG_EfgSetVectorDefault( FVECTOR const *value )
{
	STG_EfgDefaultVector = *value ;

	STG_EfgDefaultVector.vw = 0.0f ;
}

void STG_EfgResetVectorDefault( void )
{
	STG_EfgDefaultVector.vx = 1.0f ;
	STG_EfgDefaultVector.vy = 0.0f ;
	STG_EfgDefaultVector.vz = 0.0f ;
	STG_EfgDefaultVector.vw = 0.0f ;
}

static STG_EFG_RANGE_ENTRY *STG_EfgFindRange( int id )
{
	STG_EFG_RANGE_ENTRY	*entry ;
	int			count ;

	entry = STG_EfgRanges ;
	count = STG_EfgRangeCount < STG_EFG_RANGE_MAX ?
		STG_EfgRangeCount : STG_EFG_RANGE_MAX - 1 ;
	while( count >= 0 ){
		if( entry->id == id ){
			return entry ;
		}
		entry++ ;
		count-- ;
	}
	return NULL ;
}

static void STG_EfgAddRange( float value0, float value1, int id )
{
	STG_EFG_RANGE_ENTRY	*entry ;

	if( STG_EfgRangeCount >= STG_EFG_RANGE_MAX ){
		return ;
	}
	entry = &STG_EfgRanges[ STG_EfgRangeCount ] ;
	entry->range.value0 = value0 ;
	entry->range.value1 = value1 ;
	entry->id = id ;
	STG_EfgRangeCount++ ;
}

void STG_EfgResetRangeDefault( void )
{
	STG_EfgDefaultRange.value0 = 18000.0f ;
	STG_EfgDefaultRange.value1 = 6000.0f ;
}

void STG_EfgSetRangeDefault( float value0, float value1 )
{
	STG_EfgDefaultRange.value0 = value0 ;
	STG_EfgDefaultRange.value1 = value1 ;
}

STG_EFG_RANGE *STG_EfgGetRange( int id )
{
	STG_EFG_RANGE_ENTRY	*entry ;

	entry = STG_EfgFindRange( id ) ;
	if( entry != NULL ){
		return &entry->range ;
	}
	return &STG_EfgDefaultRange ;
}

void STG_EfgSetRange( float value0, float value1, int id )
{
	STG_EFG_RANGE_ENTRY	*entry ;

	entry = STG_EfgFindRange( id ) ;
	if( entry != NULL ){
		entry->range.value0 = value0 ;
		entry->range.value1 = value1 ;
	}else{
		STG_EfgAddRange( value0, value1, id ) ;
	}
}

float STG_EfgGetScale( void )
{
	return STG_EFG_PARAM_SCALE ;
}

void STG_EfgResetTables( void )
{
	STG_EfgVectorCount = 0 ;
	STG_EfgResetVectorDefault() ;
	STG_EfgRangeCount = 0 ;
	STG_EfgResetRangeDefault() ;
}
