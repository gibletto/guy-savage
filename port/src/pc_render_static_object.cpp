/* The AN_VERTEX_BLOCK static-object consumer: this game's own command 80,
   validated and run through the VU1 mirror before it reaches the submitter. */

#include "pc_renderer_internal.hpp"

namespace gs::render
{
	bool Renderer::ConsumeStaticObjectCapture(
		GS_NATIVE_STATIC_OBJECT_COMMAND const *command, unsigned int ordinal )
	{
		GS_NATIVE_STATIC_OBJECT_VIEW view{};

		bool const valid = command != nullptr &&
			GS_NativeDecodeStaticObjectCommand( command, command->size, &view ) != 0;
		if( valid ){
			counters.staticObjectValidatedCount++;
		}else{
			counters.staticObjectRejectedCount++;
		}
		counters.staticObjectLastCaptureFrame = ACT_FrameCount;
		if( StaticRuntimeTraceThisFrame() &&
			counters.staticObjectTraceCount < StaticRuntimeTraceLimit() ){
			counters.staticObjectTraceCount++;
			if( valid ){
				std::fprintf( stderr,
					"[static-host] frame=%u ordinal=%u event=capture id=%u "
					"valid=1 flags=%08x texture=%d handle=%u pass=%u upload_qwc=%u matrices=%u\n",
					ACT_FrameCount, ordinal, GS_RCMD_GUY_STATIC_OBJECT,
					view.flags, view.texture_id, view.texture_handle, view.pass,
					view.matrix_upload_qwc, view.matrix_count );
			}else{
				std::fprintf( stderr,
					"[static-host] frame=%u ordinal=%u event=capture id=%u valid=0\n",
					ACT_FrameCount, ordinal, GS_RCMD_GUY_STATIC_OBJECT );
			}
		}
		if( !valid ) return false;

		GS_NATIVE_STATIC_OBJECT_AN_VERTEX_BLOCK_VIEW an{};
		if( !gsState.objectStateValid || GS_NativeDecodeStaticObjectAnVertexBlock(
			command, command->size, &an ) == 0 ){
			counters.staticObjectDrawRejectedCount++;
			return true;
		}
		DumpStaticObjectPayload( an, ordinal );

		if( GS_NativePrimTextureStateApply(
			reinterpret_cast<unsigned char const *>( an.texture_state ),
			gsState.gsRegisters.data(), static_cast<unsigned int>( gsState.gsRegisters.size() ) ) == 0 ||
			an.texture_handle == 0u ){
			counters.staticObjectDrawRejectedCount++;
			return true;
		}

		std::vector<GS_NATIVE_STATIC_OBJECT_VU_VERTEX> transformed;
		std::vector<std::uint32_t> triangles;
		if( !GS_NativeStaticObjectVuExecute( an, gsState.objectState, &transformed,
			DirectVertexUploadCapacity / 3u ) || !GS_NativeStaticObjectVuBuildTriangleList(
			transformed, an.vertex_count, &triangles ) || triangles.empty() ){
			counters.staticObjectDrawRejectedCount++;
			return true;
		}
		GS_NATIVE_TEXTURE_INFO textureInfo{};
		if( GS_NativeTextureCopyInfo( an.texture_handle, &textureInfo ) == 0 ||
			textureInfo.texel_width == 0u || textureInfo.texel_height == 0u ){
			counters.staticObjectDrawRejectedCount++;
			return true;
		}
		unsigned long long tag = 0u;
		std::memcpy( &tag, command + 1, sizeof( tag ) );
		unsigned long long primitive = ( tag >> 47u ) & 0x7ffu;

		primitive = ( primitive & ~7ull ) | 3ull;
		if( ( primitive & 0x10u ) != 0u ) primitive |= 0x100u;
		gsState.gsRegisters[ GS_NATIVE_GS_PRIM ] = primitive;
		unsigned long long const tex0 = gsState.gsRegisters[ GS_NATIVE_GS_TEX0_1 ];
		unsigned int const width_shift = static_cast<unsigned int>(
			( tex0 >> 26u ) & 0x0fu );
		unsigned int const height_shift = static_cast<unsigned int>(
			( tex0 >> 30u ) & 0x0fu );
		float const texture_width = static_cast<float>( 1u << width_shift );
		float const texture_height = static_cast<float>( 1u << height_shift );
		direct.directVertices.clear();
		direct.directVertices.reserve( triangles.size() );
		for( std::uint32_t index : triangles ){
			if( index >= transformed.size() ||
				!std::isfinite( transformed[ index ].reciprocal_w ) ||
				std::fabs( transformed[ index ].reciprocal_w ) < 1.0e-20F ||
				!std::isfinite( transformed[ index ].stq[ 2 ] ) ||
				std::fabs( transformed[ index ].stq[ 2 ] ) < 1.0e-20F ){
				direct.directVertices.clear();
				break;
			}
			GS_NATIVE_STATIC_OBJECT_VU_VERTEX const &source = transformed[ index ];
			DirectVertex vertex = MakeDirectVertex( source.position );
			float const clip_w = 1.0F / source.reciprocal_w;
			float const x_ndc = vertex.position[ 0 ] * ( 2.0F / targets.logicalWidth ) - 1.0F;
			float const y_ndc = 1.0F - vertex.position[ 1 ] *
				( 2.0F / targets.logicalHeight );
			vertex.position[ 0 ] = x_ndc * clip_w;
			vertex.position[ 1 ] = y_ndc * clip_w;
			vertex.position[ 2 ] *= clip_w;
			vertex.position[ 3 ] = clip_w;

			vertex.uv[ 0 ] = source.stq[ 0 ] / source.stq[ 2 ] * texture_width;
			vertex.uv[ 1 ] = source.stq[ 1 ] / source.stq[ 2 ] * texture_height;
			for( unsigned int lane = 0u; lane < 4u; lane++ ){
				vertex.color[ lane ] = static_cast<float>(
					( source.rgba >> ( lane * 8u ) ) & 0xffu ) / 255.0F;
			}
			vertex.fog = std::clamp( static_cast<float>( source.fog ) /
				( 255.0F * 16.0F ), 0.0F, 1.0F );
			direct.directVertices.push_back( vertex );
		}
		if( direct.directVertices.empty() ){
			counters.staticObjectDrawRejectedCount++;
			return true;
		}
		float const ignored_fog_parameters[ 4 ] = { 0.0F, 0.0F, 0.0F, 1.0F };
		bool const fog_enabled = ( primitive & 0x20u ) != 0u;
		unsigned int const submitted_vertex_count = static_cast<unsigned int>(
			direct.directVertices.size() );
		bool const submitted = DrawDirectVertices( true, an.texture_handle, true,
			true, true, false, fog_enabled, ignored_fog_parameters, gsState.frameFogColor,
			0u, DirectVertexUploadCapacity, true );
		if( submitted ){
			counters.staticObjectSubmittedCount++;
			counters.staticObjectVertexCount += submitted_vertex_count;
			counters.staticObjectTriangleCount += triangles.size() / 3u;
		}else{
			counters.staticObjectDrawRejectedCount++;
		}
		return true;
	}
}
