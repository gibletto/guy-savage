#ifndef __AN_MODEL_STREAM_H__
#define __AN_MODEL_STREAM_H__

#include "../../include/mgs_type.h"

typedef union _AN_PACKED_VECTOR {
	struct {
		short x, y, z ;
		union { short w ; u_short flags ; } ;
	} ;
	short component[ 4 ] ;
	u_short unsignedComponent[ 4 ] ;
} AN_PACKED_VECTOR ;

typedef struct _AN_MESH_VERTEX {
	AN_PACKED_VECTOR position ;
	AN_PACKED_VECTOR normalWeight ;
	AN_PACKED_VECTOR textureJoint ;
} AN_MESH_VERTEX ;

typedef struct _AN_SKIN_VERTEX {
	AN_PACKED_VECTOR position ;
	AN_PACKED_VECTOR influence[ 4 ] ;
	AN_PACKED_VECTOR weights ;
} AN_SKIN_VERTEX ;

typedef union _AN_MODEL_TEXTURE {
	struct _DG_TEX *texture ;
	u_int marker ;
} AN_MODEL_TEXTURE ;

#define AN_MODEL_TEXTURE_DEFAULT 1U

typedef struct _AN_MESH_PACKET {
	u_int flags ;
	int vertexCount ;
	int stride ;
	AN_MODEL_TEXTURE textures[ 3 ] ;
	u_char *stream ;
	u_int *colors ;
} AN_MESH_PACKET ;

typedef struct _AN_SKIN_PACKET {
	u_short flags ;
	u_short influenceCount ;
	u_char paletteIndex[ 8 ] ;
	u_short vertexCount ;
	u_short stride ;
	AN_MODEL_TEXTURE textures[ 3 ] ;
	u_char *stream ;
} AN_SKIN_PACKET ;

typedef union _AN_MODEL_PACKET {
	u_char opaque[32];
	AN_MESH_PACKET mesh ;
	AN_SKIN_PACKET skin ;
} AN_MODEL_PACKET ;

static inline int AN_MeshVertexJoint( u_char const palette[ 8 ],
	AN_MESH_VERTEX const *vertex )
{
	int joint, candidate ;
	float weight ;

	joint = palette[ 0 ] ;
	weight = ( float )vertex->normalWeight.w / 4096.0F ;
	if( weight <= 0.5F ){
		candidate = palette[ vertex->textureJoint.w / 4 ] ;
		if( weight < 0.5F || candidate < joint ) joint = candidate ;
	}
	return joint ;
}

static inline int AN_SkinVertexJoint( AN_SKIN_PACKET const *packet,
	AN_SKIN_VERTEX const *vertex )
{
	float maximum, weight ;
	int component, i ;

	maximum = 0.0F ;
	component = 0 ;
	for( i = 0 ; i < 4 ; i++ ){
		weight = ( float )vertex->weights.component[ i ] / 4096.0F ;
		if( maximum < weight ){
			maximum = weight ;
			component = i ;
		}
	}
	return packet->paletteIndex[ vertex->influence[ component ].w / 4 ] ;
}

typedef char AN_MODEL_STREAM_layout_check[
	sizeof( AN_PACKED_VECTOR ) == 8 &&
	sizeof( AN_MESH_VERTEX ) == 0x18 &&
	sizeof( AN_SKIN_VERTEX ) == 0x30 &&
	offsetof( AN_SKIN_PACKET, paletteIndex ) == 4 &&
	offsetof( AN_SKIN_VERTEX, weights ) == 0x28 ? 1 : -1 ] ;

#endif
