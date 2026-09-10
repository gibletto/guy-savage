#ifndef __PACKED_MATH_H__
#define __PACKED_MATH_H__

#include "mgs_type.h"
#include <string.h>

static inline FVECTOR MT_LoadVector( float const source[ 4 ] )
{
	FVECTOR vector ;

	memcpy( &vector, source, sizeof( vector ) ) ;
	return vector ;
}

#endif
