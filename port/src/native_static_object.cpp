#include "native_static_object.h"

#include "pc_libdg_texture.h"

#include <cstring>

namespace
{
	constexpr unsigned int MaxCommandBytes = 3u * 1024u * 1024u;
	constexpr unsigned int AnVertexBlockAa1 = 0x00000002u;
	constexpr unsigned int AnVertexBlockNoFog = 0x00000004u;
	constexpr unsigned int AnPrimTriStrip = 0x04u;
	constexpr unsigned int AnPrimIip = 0x08u;
	constexpr unsigned int AnPrimTme = 0x10u;
	constexpr unsigned int AnPrimFge = 0x20u;
	constexpr unsigned int AnPrimAa1 = 0x40u;
	constexpr unsigned long long AnGifTagEop = 1ull << 15;
	constexpr unsigned long long AnGifTagPre = 1ull << 46;
	constexpr unsigned long long AnGifTagPackedNreg3 = 3ull << 60;
	constexpr unsigned long long AnGifTagPrimShift = 47ull;
	constexpr unsigned long long AnGifTagRegsStRgbaqXyzf2 = 0x412ull;

	unsigned long long ReadU64( unsigned int const *qword, unsigned int word )
	{
		unsigned long long value = 0;
		std::memcpy( &value, qword + word, sizeof( value ) );
		return value;
	}

	bool Sizes( unsigned int matrixUploadQwc, unsigned int matrixCount,
		unsigned int *uploadBytes, unsigned int *streamBytes,
		unsigned int *totalBytes )
	{
		if( uploadBytes == nullptr || streamBytes == nullptr ||
			totalBytes == nullptr ) return false;
		if( matrixUploadQwc > MaxCommandBytes / GS_NATIVE_STATIC_OBJECT_QWORD_BYTES ||
			matrixCount > MaxCommandBytes / GS_NATIVE_STATIC_OBJECT_MATRIX_BYTES ){
			return false;
		}
		unsigned int const upload = matrixUploadQwc * GS_NATIVE_STATIC_OBJECT_QWORD_BYTES;
		unsigned int const stream = matrixCount * GS_NATIVE_STATIC_OBJECT_MATRIX_BYTES;
		if( upload > MaxCommandBytes - sizeof( GS_NATIVE_STATIC_OBJECT_COMMAND ) ||
			stream > MaxCommandBytes - sizeof( GS_NATIVE_STATIC_OBJECT_COMMAND ) - upload ){
			return false;
		}
		*uploadBytes = upload;
		*streamBytes = stream;
		*totalBytes = static_cast<unsigned int>( sizeof( GS_NATIVE_STATIC_OBJECT_COMMAND ) ) +
			upload + stream;
		return true;
	}
}

extern "C" int GS_NativeValidateStaticObjectSource(
	GS_NATIVE_STATIC_OBJECT_SOURCE const *source )
{
	unsigned int uploadBytes, streamBytes, totalBytes;
	if( source == nullptr || source->texture_state == nullptr ||
		source->vu_packet == nullptr ||
		!Sizes( source->matrix_upload_qwc, source->matrix_count, &uploadBytes,
			&streamBytes, &totalBytes ) ) return 0;
	if( ( uploadBytes != 0 && source->matrix_upload == nullptr ) ||
		( streamBytes != 0 && source->matrix_stream == nullptr ) ) return 0;

	return 1;
}

extern "C" unsigned int GS_NativeStaticObjectResolveTextureHandle(
	DG_TEX const *textures, unsigned int textureCount,
	DG_TEX_TRANS const *textureState )
{
	if( textures == nullptr || textureState == nullptr ) return 0;
	for( unsigned int index = 0; index < textureCount; index++ ){
		DG_TEX const *texture = &textures[ index ];
		if( texture->tex_trans.tex0.data == textureState->tex0.data &&
			texture->tex_trans.vec1.vx == textureState->vec1.vx &&
			texture->tex_trans.vec1.vy == textureState->vec1.vy &&
			texture->tex_trans.vec2.vx == textureState->vec2.vx &&
			texture->tex_trans.vec2.vy == textureState->vec2.vy ){
			return texture->texture_handle;
		}
	}
	return 0;
}

extern "C" unsigned int GS_NativeStaticObjectCommandSize(
	GS_NATIVE_STATIC_OBJECT_SOURCE const *source )
{
	unsigned int uploadBytes, streamBytes, totalBytes;
	if( !GS_NativeValidateStaticObjectSource( source ) ||
		!Sizes( source->matrix_upload_qwc, source->matrix_count, &uploadBytes,
			&streamBytes, &totalBytes ) ) return 0;
	return totalBytes;
}

extern "C" int GS_NativeDecodeStaticObjectCommand(
	GS_NATIVE_STATIC_OBJECT_COMMAND const *command, unsigned int availableBytes,
	GS_NATIVE_STATIC_OBJECT_VIEW *view )
{
	unsigned int uploadBytes, streamBytes, totalBytes;
	if( command == nullptr || view == nullptr ||
		availableBytes < sizeof( GS_NATIVE_STATIC_OBJECT_COMMAND ) ||
		!Sizes( command->matrix_upload_qwc, command->matrix_count, &uploadBytes,
			&streamBytes, &totalBytes ) || command->size != totalBytes ||
		availableBytes < totalBytes || command->matrix_upload_bytes != uploadBytes ||
		command->matrix_stream_bytes != streamBytes ||
		command->subtype != GS_NATIVE_STATIC_OBJECT_SUBTYPE ||
		command->version != GS_NATIVE_STATIC_OBJECT_VERSION ) return 0;
	unsigned char const *tail = reinterpret_cast<unsigned char const *>( command + 1 );
	view->flags = command->flags;
	view->texture_id = command->texture_id;
	view->texture_handle = command->texture_handle;
	view->pass = command->pass;
	view->matrix_upload_qwc = command->matrix_upload_qwc;
	view->matrix_count = command->matrix_count;
	view->texture_state = &command->texture_state[ 0 ][ 0 ];
	view->vu_packet = &command->vu_packet[ 0 ][ 0 ];
	view->matrix_upload = uploadBytes != 0 ? tail : nullptr;
	view->matrix_stream = streamBytes != 0 ? tail + uploadBytes : nullptr;
	return 1;
}

extern "C" int GS_NativeDecodeStaticObjectAnVertexBlock(
	GS_NATIVE_STATIC_OBJECT_COMMAND const *command, unsigned int availableBytes,
	GS_NATIVE_STATIC_OBJECT_AN_VERTEX_BLOCK_VIEW *view )
{
	GS_NATIVE_STATIC_OBJECT_VIEW generic;
	unsigned int const *tagQword;
	unsigned int vertexCount;
	unsigned int expectedQwc;
	unsigned int prim;
	unsigned long long expectedTag;

	if( view == nullptr ||
		!GS_NativeDecodeStaticObjectCommand( command, availableBytes, &generic ) ||
		generic.matrix_upload_qwc == 0 || generic.matrix_upload == nullptr ) return 0;
	tagQword = static_cast<unsigned int const *>( generic.matrix_upload );
	vertexCount = static_cast<unsigned int>( ReadU64( tagQword, 0 ) & 0x7fffull );
	if( vertexCount > GS_NATIVE_STATIC_OBJECT_AN_MAX_VERTICES ) return 0;
	expectedQwc = 1u + vertexCount * 3u;
	if( generic.matrix_upload_qwc != expectedQwc ||
		command->matrix_upload_bytes != GS_NATIVE_STATIC_OBJECT_AN_GIFTAG_BYTES +
			vertexCount * GS_NATIVE_STATIC_OBJECT_AN_VERTEX_BYTES ) return 0;
	prim = AnPrimTriStrip | AnPrimIip | AnPrimTme;
	if( ( generic.flags & AnVertexBlockNoFog ) == 0 ) prim |= AnPrimFge;
	if( ( generic.flags & AnVertexBlockAa1 ) != 0 ) prim |= AnPrimAa1;
	expectedTag = static_cast<unsigned long long>( vertexCount ) | AnGifTagEop |
		AnGifTagPre | ( static_cast<unsigned long long>( prim ) << AnGifTagPrimShift ) |
		AnGifTagPackedNreg3;
	if( ReadU64( tagQword, 0 ) != expectedTag ||
		ReadU64( tagQword, 2 ) != AnGifTagRegsStRgbaqXyzf2 ) return 0;
	view->flags = generic.flags;
	view->texture_id = generic.texture_id;
	view->texture_handle = generic.texture_handle;
	view->pass = generic.pass;
	view->vertex_count = vertexCount;
	view->vertex_qwc = expectedQwc;
	view->matrix_count = generic.matrix_count;
	view->texture_state = generic.texture_state;
	view->vu_packet = generic.vu_packet;
	view->vertices = vertexCount != 0 ? tagQword + 4 : nullptr;
	view->matrices = generic.matrix_stream;
	return 1;
}
