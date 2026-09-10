#include "mgs_type.h"
#include "libdg.h"

void AN_UpdateSkinOutput( GS_MESH_PART *part, FVECTOR *vertex0, FVECTOR *vertex1,
						  void *attribute0, void *attribute1 )
{
	if( part->flags & AN_SKIN_F_INTERLACED ){
		GS_InitMeshPartRowsClamped( part, vertex0, vertex1, attribute0, attribute1 ) ;
		return ;
	}

	GS_InitMeshPartRows( part, vertex0, vertex1, attribute0, attribute1 ) ;
}

void AN_UpdateSkinOutputAlt( GS_MESH_PART *part, FVECTOR *vertex0, FVECTOR *vertex1,
							 void *attribute0, void *attribute1 )
{
	GS_InitMeshPartRowsClamped( part, vertex0, vertex1, attribute0, attribute1 ) ;
}

void AN_UpdateSkinOutputOther( GS_MESH_PART *part, GS_MESH_PART *newPart )
{
	GS_AttachMeshPart( part, newPart ) ;
}

void AN_CommitSkinBufferA( GS_MESH_PART *part )
{
	AN_CopyPrevToCurr( part ) ;
}

void AN_CommitSkinBufferB( GS_MESH_PART *part )
{
	AN_CopyCurrToPrev( part ) ;
}

void AN_CopyPrevToCurr( GS_MESH_PART *part )
{
	int		rowBytes ;
	int		vertBytes ;
	int		attributeBytes ;
	int		side, other ;

	rowBytes = ( part->format > 3 ) ? 0x20 : 0x10 ;

	if( part->flags & AN_SKIN_F_INTERLACED ){
		vertBytes = part->cols << 4 ;
		attributeBytes = rowBytes * part->cols ;
	}else{
		vertBytes = part->cols * part->rows * 0x10 ;
		attributeBytes = rowBytes * part->cols * part->rows ;
	}

	side = part->bufferClock ;
	other = 1 - side ;

	memcpy( part->vertexBuf[ other ], part->vertexBuf[ side ], vertBytes ) ;
	memcpy( part->attributeBuf[ other ], part->attributeBuf[ side ], attributeBytes ) ;
}

void AN_CopyCurrToPrev( GS_MESH_PART *part )
{
	int		rowBytes ;
	int		vertBytes ;
	int		attributeBytes ;
	int		side, other ;

	rowBytes = ( part->format > 3 ) ? 0x20 : 0x10 ;

	if( part->flags & AN_SKIN_F_INTERLACED ){
		vertBytes = part->cols << 4 ;
		attributeBytes = rowBytes * part->cols ;
	}else{
		vertBytes = part->cols * part->rows * 0x10 ;
		attributeBytes = rowBytes * part->cols * part->rows ;
	}

	side = part->bufferClock ;
	other = 1 - side ;

	memcpy( part->vertexBuf[ side ], part->vertexBuf[ other ], vertBytes ) ;
	memcpy( part->attributeBuf[ side ], part->attributeBuf[ other ], attributeBytes ) ;
}
