#include "libdg.h"
#include "model_loader.h"
#include "model_file.h"
#include "pc_model.h"
#include <limits.h>
#include <stdint.h>

typedef struct _MODEL_FILE {
	u_int magic, textureId ;
	int matrixCount, partCount, unitCount ;
	u_int skeletonOffset, partOffset, unitOffset ;
} MODEL_FILE ;

static MODEL_FILE_UNIT ModelReadUnit( u_char const *data,
	MODEL_FILE const *file, int index )
{
	MODEL_FILE_UNIT unit ;
	memcpy( &unit, data + file->unitOffset + ( u_int )index * sizeof( unit ), sizeof( unit ) ) ;
	return unit ;
}

static int ModelRangeValid( u_int size, u_int offset, int count,
	u_int stride, u_int alignment )
{
	if( count < 0 || stride == 0 ) return 0 ;
	if( offset == 0 ) return count == 0 ;
	return offset <= size && offset % alignment == 0 &&
		( u_int )count <= ( size - offset ) / stride ;
}

static int ModelRangesOverlap( u_int first, u_int firstSize,
	u_int second, u_int secondSize )
{
	return firstSize != 0 && secondSize != 0 &&
		first < second + secondSize && second < first + firstSize ;
}

static int ModelOverlapsHeader( MODEL_FILE const *file,
	u_int offset, u_int length )
{
	return ModelRangesOverlap( offset, length, 0, sizeof( MDC_FILE_HEADER ) ) ||
		ModelRangesOverlap( offset, length, file->skeletonOffset,
			file->matrixCount * sizeof( MODEL_FILE_SKELETON ) ) ||
		ModelRangesOverlap( offset, length, file->partOffset,
			file->partCount * sizeof( MODEL_FILE_PART ) ) ||
		ModelRangesOverlap( offset, length, file->unitOffset,
			file->unitCount * sizeof( MODEL_FILE_UNIT ) ) ;
}

static int ModelMetadataValid( u_char const *data, u_int size,
	MODEL_FILE const *file )
{
	MODEL_FILE_UNIT unit, previous ;
	u_int offsets[ 3 ], lengths[ 3 ], packetSize ;
	int i, j ;

	if( !ModelRangeValid( size, file->skeletonOffset, file->matrixCount, sizeof( MODEL_FILE_SKELETON ), 16 ) ||
		!ModelRangeValid( size, file->partOffset, file->partCount, sizeof( MODEL_FILE_PART ), 4 ) ||
		!ModelRangeValid( size, file->unitOffset, file->unitCount, sizeof( MODEL_FILE_UNIT ), 16 ) ) return 0 ;
	offsets[ 0 ] = file->skeletonOffset ;
	offsets[ 1 ] = file->partOffset ;
	offsets[ 2 ] = file->unitOffset ;
	lengths[ 0 ] = file->matrixCount * sizeof( MODEL_FILE_SKELETON ) ;
	lengths[ 1 ] = file->partCount * sizeof( MODEL_FILE_PART ) ;
	lengths[ 2 ] = file->unitCount * sizeof( MODEL_FILE_UNIT ) ;
	for( i = 0 ; i < 3 ; i++ ){
		if( ModelRangesOverlap( offsets[ i ], lengths[ i ], 0, sizeof( MDC_FILE_HEADER ) ) ) return 0 ;
		for( j = 0 ; j < i ; j++ ){
			if( ModelRangesOverlap( offsets[ i ], lengths[ i ], offsets[ j ], lengths[ j ] ) ) return 0 ;
		}
	}
	for( i = 0 ; i < file->unitCount ; i++ ){
		unit = ModelReadUnit( data, file, i ) ;
		if( !ModelRangeValid( size, unit.packetOffset, unit.packetCount,
			sizeof( MODEL_FILE_MESH_PACKET ), 4 ) ) return 0 ;
		packetSize = unit.packetCount * sizeof( MODEL_FILE_MESH_PACKET ) ;
		if( ModelOverlapsHeader( file, unit.packetOffset, packetSize ) ) return 0 ;
		for( j = 0 ; j < i ; j++ ){
			previous = ModelReadUnit( data, file, j ) ;
			if( ModelRangesOverlap( unit.packetOffset, packetSize, previous.packetOffset,
				previous.packetCount * sizeof( MODEL_FILE_MESH_PACKET ) ) ) return 0 ;
		}
	}
	return 1 ;
}

static int ModelPayloadValid( u_char const *data, u_int size,
	MODEL_FILE const *file, u_int offset, int count, u_int stride,
	u_int alignment )
{
	MODEL_FILE_UNIT unit ;
	u_int length ;
	int i ;

	if( !ModelRangeValid( size, offset, count, stride, alignment ) ) return 0 ;
	length = ( u_int )count * stride ;
	if( ModelOverlapsHeader( file, offset, length ) ) return 0 ;
	for( i = 0 ; i < file->unitCount ; i++ ){
		unit = ModelReadUnit( data, file, i ) ;
		if( ModelRangesOverlap( offset, length, unit.packetOffset,
			unit.packetCount * sizeof( MODEL_FILE_MESH_PACKET ) ) ) return 0 ;
	}
	return 1 ;
}

static int ModelTexturesValid( MODEL_FILE const *file,
	u_int const textureId[ 3 ], u_int flags, int count )
{
	int i ;
	if( count == 0 ) return 1 ;
	for( i = 0 ; i < 3 ; i++ ){
		if( ( flags & ( AN_UVANIM_APPLY_0 << i ) ) == 0 ) continue ;
		if( textureId[ i ] == 0 ||
			( file->magic == AN_MAGIC_MDB && textureId[ i ] == AN_MODEL_TEXTURE_DEFAULT ) ||
			DG_GetTexture2( file->textureId, textureId[ i ] ) == NULL ) return 0 ;
	}
	return 1 ;
}

static int ModelPacketsValid( u_char const *data, u_int size,
	MODEL_FILE const *file )
{
	MODEL_FILE_UNIT unit ;
	MODEL_FILE_MESH_PACKET mesh ;
	MODEL_FILE_SKIN_PACKET skin ;
	u_int type, offset, stride, uvSize, colorCount ;
	int i, j ;

	for( i = 0 ; i < file->unitCount ; i++ ){
		unit = ModelReadUnit( data, file, i ) ;
		type = file->magic == AN_MAGIC_MDB ? 0 : unit.flags & 15U ;
		for( j = 0 ; j < unit.packetCount ; j++ ){
			offset = unit.packetOffset + ( u_int )j * sizeof( mesh ) ;
			if( type == 0 ){
				memcpy( &mesh, data + offset, sizeof( mesh ) ) ;
				if( mesh.vertexCount < 0 || mesh.stride < 0 ||
					( u_int )mesh.stride > UINT_MAX / 8 ) return 0 ;
				stride = ( u_int )mesh.stride * 8 ;
				uvSize = mesh.flags & AN_UVANIM_APPLY_2 ? 36 :
					mesh.flags & AN_UVANIM_APPLY_1 ? 28 :
					mesh.flags & AN_UVANIM_APPLY_0 ? 20 : 0 ;
				if( mesh.vertexCount != 0 && ( stride < sizeof( AN_MESH_VERTEX ) || stride < uvSize ) ) return 0 ;
				colorCount = ( ( u_int )mesh.vertexCount + 3U ) & ~3U ;
				if( colorCount > INT_MAX ) return 0 ;
				if( !ModelPayloadValid( data, size, file, mesh.vertexOffset,
					mesh.vertexCount, stride == 0 ? 1 : stride, 2 ) ||
					( mesh.colorOffset != 0 && !ModelPayloadValid( data, size, file,
						mesh.colorOffset, ( int )colorCount, sizeof( u_int ), 4 ) ) ||
					!ModelTexturesValid( file, mesh.textureId, mesh.flags, mesh.vertexCount ) ) return 0 ;
			}else if( type == 1 ){
				memcpy( &skin, data + offset, sizeof( skin ) ) ;
				if( !ModelPayloadValid( data, size, file, skin.vertexOffset,
					skin.vertexCount, sizeof( AN_SKIN_VERTEX ), 2 ) ||
					!ModelTexturesValid( file, skin.textureId, skin.flags, skin.vertexCount ) ) return 0 ;
			}
		}
	}
	return 1 ;
}

static int ModelValidate( u_char const *data, u_int size, MODEL_FILE *file )
{
	MDC_FILE_HEADER mdc ;
	MDB_FILE_HEADER mdb ;
	u_int magic ;

	if( data == NULL || ( uintptr_t )data % 16 != 0 || size < sizeof( mdc ) ||
		( uintptr_t )data > UINTPTR_MAX - size ) return 0 ;
	memcpy( &magic, data, sizeof( magic ) ) ;
	memset( file, 0, sizeof( *file ) ) ;
	file->magic = magic ;
	if( magic == AN_MAGIC_MDC || magic == AN_MAGIC_MDCL ){
		memcpy( &mdc, data, sizeof( mdc ) ) ;
		file->matrixCount = mdc.matrixCount ;
		file->partCount = mdc.partCount ;
		file->unitCount = mdc.unitCount ;
		file->textureId = mdc.textureId ;
		file->skeletonOffset = mdc.skeletonOffset ;
		file->partOffset = mdc.partOffset ;
		file->unitOffset = mdc.unitOffset ;
	}else if( magic == AN_MAGIC_MDB ){
		memcpy( &mdb, data, sizeof( mdb ) ) ;
		file->partCount = mdb.partCount ;
		file->unitCount = mdb.unitCount ;
		file->textureId = mdb.textureId ;
		file->partOffset = mdb.partOffset ;
		file->unitOffset = mdb.unitOffset ;
	}else return 0 ;
	return ModelMetadataValid( data, size, file ) && ModelPacketsValid( data, size, file ) ;
}

static void ModelResolveTextures( AN_MODEL_TEXTURE textures[ 3 ],
	MODEL_FILE const *file, u_int const ids[ 3 ] )
{
	int i;
	for( i = 0; i < 3; ++i ){
		if( file->magic == AN_MAGIC_MDB && ids[i] == AN_MODEL_TEXTURE_DEFAULT ){
			textures[i].marker = AN_MODEL_TEXTURE_DEFAULT;
		}else{
			textures[i].texture = ids[i] == 0 ? NULL : DG_GetTexture2( file->textureId, ids[i] );
		}
	}
}

struct _AN_MODEL_RESOURCE {
	AN_MODEL_DEFINITION definition;
	u_int references;
	u_int format;
	u_int renderHandle;
	u_long64 renderGeneration;
	void const *source;
	u_int sourceSize;
};

static u_long64 ModelAlign( u_long64 size )
{
	return (size + 15U) & ~(u_long64)15U;
}

static void ModelIncludeSpan( u_int offset, u_int length, u_int *start, u_int *end )
{
	if( offset == 0 ) return;
	if( offset < *start ) *start = offset;
	if( offset + length > *end ) *end = offset + length;
}

static u_int ModelPacketSize( MODEL_FILE const *file, MODEL_FILE_UNIT const *unit )
{
	u_int type = file->magic == AN_MAGIC_MDB ? 0 : unit->flags & 15U;
	return type == 0 ? sizeof(AN_MESH_PACKET) :
		type == 1 ? sizeof(AN_SKIN_PACKET) : sizeof(AN_MODEL_PACKET);
}

static void *ModelStreamPointer( u_char *arena, u_int base, u_int offset )
{
	return offset == 0 ? NULL : arena + (offset - base);
}

AN_MODEL_RESOURCE *AN_ImportModel( void const *data, u_int id, u_int size )
{
	u_char const *bytes = data;
	MODEL_FILE file;
	MODEL_FILE_UNIT unit;
	MODEL_FILE_MESH_PACKET mesh;
	MODEL_FILE_SKIN_PACKET skin;
	MDC_FILE_HEADER mdcFile;
	MDB_FILE_HEADER mdbFile;
	AN_MODEL_RESOURCE *resource;
	AN_MDC_DEF *mdc;
	AN_MDL_DEF *mdb;
	AN_SKELETON *skeleton;
	AN_MODEL_PART *parts;
	u_char *cursor, *arena;
	u_long64 allocationSize;
	u_int streamStart = size, streamEnd = 0, type, offset;
	int i, j;

	if( !ModelValidate( bytes, size, &file ) ) return NULL;
	allocationSize = ModelAlign(sizeof(*resource)) +
		ModelAlign((u_long64)file.matrixCount * sizeof(*skeleton)) +
		ModelAlign((u_long64)file.partCount * sizeof(*parts)) +
		ModelAlign((u_long64)file.unitCount * (file.magic == AN_MAGIC_MDB ?
			sizeof(AN_MDL_DEF_UNIT) : sizeof(AN_MDC_UNIT_SRC)));
	for( i = 0; i < file.unitCount; ++i ){
		unit = ModelReadUnit( bytes, &file, i );
		allocationSize += ModelAlign((u_long64)unit.packetCount * ModelPacketSize(&file, &unit));
		type = file.magic == AN_MAGIC_MDB ? 0 : unit.flags & 15U;
		for( j = 0; j < unit.packetCount; ++j ){
			offset = unit.packetOffset + (u_int)j * sizeof(mesh);
			if( type == 0 ){
				memcpy( &mesh, bytes + offset, sizeof(mesh) );
				ModelIncludeSpan( mesh.vertexOffset, (u_int)mesh.vertexCount * (u_int)mesh.stride * 8U,
					&streamStart, &streamEnd );
				ModelIncludeSpan( mesh.colorOffset, (((u_int)mesh.vertexCount + 3U) & ~3U) * sizeof(u_int),
					&streamStart, &streamEnd );
			}else if( type == 1 ){
				memcpy( &skin, bytes + offset, sizeof(skin) );
				ModelIncludeSpan( skin.vertexOffset, skin.vertexCount * sizeof(AN_SKIN_VERTEX),
					&streamStart, &streamEnd );
			}
		}
	}
	if( streamEnd < streamStart ) streamStart = streamEnd = 0;
	streamStart &= ~15U;
	allocationSize += ModelAlign((u_long64)streamEnd - streamStart + 1);
	if( allocationSize > UINT_MAX ) return NULL;
	resource = MEM_Alloc( (u_int)allocationSize, 2, 16 );
	if( resource == NULL ) return NULL;
	memset( resource, 0, (size_t)allocationSize );
	resource->references = 1;
	resource->format = file.magic;
	resource->source = data;
	resource->sourceSize = size;
	mdc = &resource->definition.mdc;
	mdb = &resource->definition.mdb;
	cursor = (u_char *)resource + ModelAlign(sizeof(*resource));
	skeleton = (AN_SKELETON *)cursor;
	cursor += ModelAlign((u_long64)file.matrixCount * sizeof(*skeleton));
	parts = (AN_MODEL_PART *)cursor;
	cursor += ModelAlign((u_long64)file.partCount * sizeof(*parts));
	if( file.matrixCount != 0 )
		memcpy( skeleton, bytes + file.skeletonOffset, file.matrixCount * sizeof(*skeleton) );
	if( file.partCount != 0 )
		memcpy( parts, bytes + file.partOffset, file.partCount * sizeof(*parts) );
	if( file.magic == AN_MAGIC_MDB ){
		memcpy( &mdbFile, bytes, sizeof(mdbFile) );
		mdb->magic = file.magic;
		mdb->reserved04 = mdbFile.unknown04;
		mdb->n_x_models = file.partCount;
		mdb->n_models = file.unitCount;
		mdb->primaryTexId = file.textureId;
		mdb->x_models = file.partOffset == 0 ? NULL : parts;
		mdb->models = file.unitOffset == 0 ? NULL : (AN_MDL_DEF_UNIT *)cursor;
		memcpy( mdb->reserved1c, &mdbFile.unknown1c, sizeof(mdb->reserved1c) );
		mdb->bound_min = mdbFile.boundMin;
		mdb->bound_max = mdbFile.boundMax;
		mdb->resource = resource;
	}else{
		memcpy( &mdcFile, bytes, sizeof(mdcFile) );
		mdc->magic = file.magic;
		mdc->matrixCount = file.matrixCount;
		mdc->n_parts = file.partCount;
		mdc->n_units = file.unitCount;
		mdc->primaryTexId = file.textureId;
		mdc->skeleton = file.skeletonOffset == 0 ? NULL : skeleton;
		mdc->partSrc = file.partOffset == 0 ? NULL : parts;
		mdc->unitSrc = file.unitOffset == 0 ? NULL : (AN_MDC_UNIT_SRC *)cursor;
		mdc->bound_min = mdcFile.boundMin;
		mdc->bound_max = mdcFile.boundMax;
		mdc->resource = resource;
	}
	cursor += ModelAlign((u_long64)file.unitCount * (file.magic == AN_MAGIC_MDB ?
		sizeof(AN_MDL_DEF_UNIT) : sizeof(AN_MDC_UNIT_SRC)));
	arena = (u_char *)resource + (size_t)allocationSize -
		(size_t)ModelAlign((u_long64)streamEnd - streamStart + 1);
	if( streamEnd != streamStart ) memcpy( arena, bytes + streamStart, streamEnd - streamStart );
	for( i = 0; i < file.unitCount; ++i ){
		unit = ModelReadUnit( bytes, &file, i );
		type = file.magic == AN_MAGIC_MDB ? 0 : unit.flags & 15U;
		if( file.magic == AN_MAGIC_MDB ){
			MDB_FILE_UNIT_ATTRIBUTES attributes;
			AN_MDL_DEF_UNIT *native = &mdb->models[i];
			memcpy( &attributes, unit.attributes, sizeof(attributes) );
			native->jointId = unit.jointId;
			native->mdlFlags = unit.flags;
			native->n_packs = unit.packetCount;
			native->packs = unit.packetOffset == 0 ? NULL : (AN_MODEL_PACKET *)cursor;
			native->lx = attributes.boundMin.vx;
			native->ly = attributes.boundMin.vy;
			native->lz = attributes.boundMin.vz;
			native->reserved1c = attributes.boundMin.vw;
			native->ux = attributes.boundMax.vx;
			native->uy = attributes.boundMax.vy;
			native->uz = attributes.boundMax.vz;
			native->reserved2c = attributes.boundMax.vw;
			native->normalScale = attributes.translation;
		}else{
			MDC_FILE_UNIT_ATTRIBUTES attributes;
			AN_MDC_UNIT_SRC *native = &mdc->unitSrc[i];
			memcpy( &attributes, unit.attributes, sizeof(attributes) );
			native->jointId = unit.jointId;
			native->mdlFlags = unit.flags;
			native->n_packs = unit.packetCount;
			native->packs = unit.packetOffset == 0 ? NULL : (AN_MODEL_PACKET *)cursor;
			native->paletteCount = attributes.paletteCount;
			native->reserved14 = attributes.unknown;
			memcpy( native->paletteIndex, attributes.paletteIndex, sizeof(native->paletteIndex) );
			memcpy( native->reserved20, attributes.reserved, sizeof(native->reserved20) );
		}
		for( j = 0; j < unit.packetCount; ++j ){
			offset = unit.packetOffset + (u_int)j * sizeof(mesh);
			if( type == 0 ){
				AN_MESH_PACKET *native = &((AN_MESH_PACKET *)cursor)[j];
				memcpy( &mesh, bytes + offset, sizeof(mesh) );
				native->flags = mesh.flags;
				native->vertexCount = mesh.vertexCount;
				native->stride = mesh.stride;
				native->stream = ModelStreamPointer( arena, streamStart, mesh.vertexOffset );
				native->colors = ModelStreamPointer( arena, streamStart, mesh.colorOffset );
				ModelResolveTextures( native->textures, &file, mesh.textureId );
				if( file.magic != AN_MAGIC_MDB && (mesh.flags & AN_UVANIM_F_UPGRADE) ){
					if( mdc->magic == AN_MAGIC_MDC ) mdc->magic = AN_MAGIC_MDCZ;
					else if( mdc->magic == AN_MAGIC_MDCL ) mdc->magic = AN_MAGIC_MDCZU;
				}
			}else if( type == 1 ){
				AN_SKIN_PACKET *native = &((AN_SKIN_PACKET *)cursor)[j];
				memcpy( &skin, bytes + offset, sizeof(skin) );
				native->flags = skin.flags;
				native->influenceCount = skin.influenceCount;
				memcpy( native->paletteIndex, skin.paletteIndex, sizeof(native->paletteIndex) );
				native->vertexCount = skin.vertexCount;
				native->stride = skin.stride;
				native->stream = ModelStreamPointer( arena, streamStart, skin.vertexOffset );
				ModelResolveTextures( native->textures, &file, skin.textureId );
			}else{
				memcpy( ((AN_MODEL_PACKET *)cursor)[j].opaque, bytes + offset, sizeof(mesh) );
			}
		}
		cursor += ModelAlign((u_long64)unit.packetCount * ModelPacketSize(&file, &unit));
	}
	if( GS_PC_RegisterModelResource( data, id & 0x7fffffffU, size ) <= 0 ){
		MEM_Free( resource );
		return NULL;
	}
	resource->renderHandle = GS_PC_GetModelResourceIdentity( data, &resource->renderGeneration );
	if( file.magic == AN_MAGIC_MDB ) TEX_ApplyMdbTextures( mdb );
	else TEX_ApplyMdcTextures( mdc );
	MEM_LockBlock( resource );
	return resource;
}

void AN_RetainModelResource( AN_MODEL_RESOURCE *resource )
{
	if( resource != NULL ) ++resource->references;
}

void AN_ReleaseModelResource( AN_MODEL_RESOURCE *resource )
{
	if( resource != NULL && --resource->references == 0 ){
		MEM_UnlockBlock( resource );
		MEM_Free( resource );
	}
}

AN_MODEL_DEFINITION *AN_ModelDefinition( AN_MODEL_RESOURCE *resource )
{
	return resource == NULL ? NULL : &resource->definition;
}

u_int AN_ModelResourceHandle( AN_MODEL_RESOURCE const *resource )
{
	return resource == NULL ? 0 : GS_PC_CheckModelResourceHandle(
		resource->renderHandle, resource->renderGeneration );
}

u_int AN_ModelFormat( AN_MODEL_RESOURCE const *resource )
{
	if( resource == NULL ) return 0;
	return resource->format == AN_MAGIC_MDB ? resource->definition.mdb.magic : resource->definition.mdc.magic;
}

u_int AN_ModelTextureId( AN_MODEL_RESOURCE const *resource )
{
	if( resource == NULL ) return 0;
	return resource->format == AN_MAGIC_MDB ? resource->definition.mdb.primaryTexId : resource->definition.mdc.primaryTexId;
}

int AN_ModelPartCount( AN_MODEL_RESOURCE const *resource )
{
	if( resource == NULL ) return 0;
	return resource->format == AN_MAGIC_MDB ? resource->definition.mdb.n_x_models : resource->definition.mdc.n_parts;
}

int AN_ModelUnitCount( AN_MODEL_RESOURCE const *resource )
{
	if( resource == NULL ) return 0;
	return resource->format == AN_MAGIC_MDB ? resource->definition.mdb.n_models : resource->definition.mdc.n_units;
}

FVECTOR const *AN_ModelBoundsMinimum( AN_MODEL_RESOURCE const *resource )
{
	if( resource == NULL ) return NULL;
	return resource->format == AN_MAGIC_MDB ? &resource->definition.mdb.bound_min : &resource->definition.mdc.bound_min;
}

FVECTOR const *AN_ModelBoundsMaximum( AN_MODEL_RESOURCE const *resource )
{
	if( resource == NULL ) return NULL;
	return resource->format == AN_MAGIC_MDB ? &resource->definition.mdb.bound_max : &resource->definition.mdc.bound_max;
}

static void ModelRetain( void *resource )
{
	AN_RetainModelResource( resource );
}

static void ModelRelease( void *resource )
{
	AN_ReleaseModelResource( resource );
}

int FS_LoadModel( void *data, u_int id, int mode, u_int size )
{
	MODEL_FILE file;
	(void)mode;
	if( id & 0x80000000U ) return 1;
	return ModelValidate( data, size, &file ) ? 1 : -1;
}

int AN_LoadModelResource( void const *data, u_int id, int mode, u_int size,
	FS_RESOURCE_OWNER *owner )
{
	AN_MODEL_RESOURCE *resource = NULL;
	if( mode == 3 || (id & 0x80000000U) != 0 ){
		resource = FS_GetResourceAttachment( id );
		if( resource != NULL && resource->source == data && resource->sourceSize == size )
			AN_RetainModelResource( resource );
		else resource = NULL;
	}
	if( resource == NULL ) resource = AN_ImportModel( data, id, size );
	if( resource == NULL ) return -1;
	*owner = (FS_RESOURCE_OWNER){ resource, ModelRetain, ModelRelease };
	return 1;
}

AN_MODEL_RESOURCE *AN_GetModelResource( u_int key )
{
	if( ((key >> 24) & 0x7fU) != 0x0d && ((key >> 24) & 0x7fU) != 0x0e ) return NULL;
	FS_RESOURCE packed = FS_GetResource( key );
	AN_MODEL_RESOURCE *resource = FS_GetResourceAttachment( key );
	if( resource != NULL ) return resource;
	resource = AN_ImportModel( packed.data, key, packed.size );
	if( resource == NULL ) return NULL;
	if( FS_SetResourceAttachment( key, packed.data, resource, ModelRelease ) < 0 ){
		AN_ReleaseModelResource( resource );
		return NULL;
	}
	return resource;
}

AN_MDC_DEF *AN_GetMdcDefinition( u_int key )
{
	AN_MODEL_RESOURCE *resource = AN_GetModelResource( key );
	if( resource == NULL || resource->format == AN_MAGIC_MDB ) return NULL;
	return &resource->definition.mdc;
}

AN_MDL_DEF *AN_GetMdbDefinition( u_int key )
{
	AN_MODEL_RESOURCE *resource = AN_GetModelResource( key );
	if( resource == NULL || resource->format != AN_MAGIC_MDB ) return NULL;
	return &resource->definition.mdb;
}
