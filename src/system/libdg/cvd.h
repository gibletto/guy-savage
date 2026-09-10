#ifndef __CVD_H__
#define __CVD_H__

#include "../../include/mgs_type.h"

#define AN_MAGIC_CVD		0x20445643U
#define AN_CVD_VERTEX_INTEGER	0x00000100U
#define AN_CVD_INDEX_MASK		0x00007fffU

typedef struct _AN_CVD_INFLUENCE {
	u_char matrixIndex ;
	u_char weight ;
} AN_CVD_INFLUENCE ;

typedef struct _AN_CVD_SKIN {
	AN_CVD_INFLUENCE influences[ 4 ] ;
} AN_CVD_SKIN ;

typedef struct _AN_CVD_MODEL {
	int id ;
	int vertexCount ;
	SVECTOR const *vertices ;
	SVECTOR const *normals ;
	void const *unknown[ 3 ] ;
	AN_CVD_SKIN const *skin ;
} AN_CVD_MODEL ;

typedef struct _AN_CVD_PACKET {
	int indexCount ;
	u_short const *indices ;
} AN_CVD_PACKET ;

typedef struct _AN_CVD_MAP {
	u_int unknown ;
	int modelId ;
	int packetCount ;
	AN_CVD_PACKET const *packets ;
} AN_CVD_MAP ;

typedef struct _AN_CVD {
	u_int magic ;
	u_int flags ;
	int modelCount ;
	int mapCount ;
	AN_CVD_MODEL const *models ;
	AN_CVD_MAP const *maps ;
} AN_CVD ;

int FS_LoadCvd( void *data, u_int id, int mode, u_int size ) ;
AN_CVD const *DG_GetCvd( u_int modelId ) ;

#endif
