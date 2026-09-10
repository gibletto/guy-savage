/* The typed PRIM2 packet consumer: per-type vertex decode, texture-state
   records and GIF PRIM synthesis. */

#include "pc_renderer_internal.hpp"

namespace gs::render
{
	void Renderer::PrimInit( GS_NATIVE_PRIM_INIT_PACKET const *packet )
	{
		if( packet == nullptr ) return;
		std::memcpy( &prim.primInitState, packet, sizeof( prim.primInitState ) );
		prim.primInitStateValid = true;
	}

	void Renderer::PrimLocal( GS_NATIVE_PRIM_LOCAL_PARAM const *packet )
	{
		if( packet == nullptr ) return;
		std::memcpy( &prim.primLocalState, packet, sizeof( prim.primLocalState ) );
		prim.primLocalStateValid = true;
	}

	unsigned short Renderer::ReadPrimUShort( unsigned char const *source )
	{
		unsigned short value;
		std::memcpy( &value, source, sizeof( value ) );
		return value;
	}

	short Renderer::ReadPrimShort( unsigned char const *source )
	{
		short value;
		std::memcpy( &value, source, sizeof( value ) );
		return value;
	}

	bool Renderer::PrimBlendUsesSourceAlpha( unsigned long long alpha )
	{

		switch( static_cast<unsigned int>( alpha & 0xffu ) ){
		case 0x41u:
		case 0x42u:
		case 0x44u:
		case 0x48u:
		case 0x84u:
		case 0x88u:
			return true;
		default:
			return false;
		}
	}

	bool Renderer::PrimRender( GS_NATIVE_PRIM_RENDER_PACKET const *packet )
	{
		counters.primRenderCount++;
		auto noSubmit = [&]( unsigned int reason ){
			if( diag.traceNoSubmissionEnabled && reason < counters.primNoSubmitCount.size() ){
				counters.primNoSubmitCount[ reason ]++;
			}
		};
		if( diag.diagnosticSkipPrim ){
			noSubmit( 4u );
			return true;
		}
		auto reject = [&]( unsigned int reason ){
			if( reason < counters.primRejectCount.size() ) counters.primRejectCount[ reason ]++;
			return false;
		};
		if( packet == nullptr || !prim.primInitStateValid || !prim.primLocalStateValid ||
			packet->type < 1u || packet->type > 5u || packet->vertex_count == 0u ){
			return reject( 0 );
		}
		bool const skipThisPrim = diag.skipPrimTextureHandle != nullptr &&
			packet->texture_handle ==
				std::strtoul( diag.skipPrimTextureHandle, nullptr, 0 );
		std::size_t const vertexCount = packet->vertex_count;
		std::size_t const attributeStride = packet->type < 4u ? 16u : 32u;
		if( packet->position_data_size != vertexCount * 16u ||
			packet->attribute_data_size != vertexCount * attributeStride ){
			return reject( 1 );
		}
		auto const *positions = reinterpret_cast<unsigned char const *>( packet + 1 );
		auto const *attributes = positions + packet->position_data_size;
		unsigned long long tex0 = 0;
		unsigned long long alphaState = 0;

		if( GS_NativePrimTextureStateFind( packet->texture_state,
				GS_NATIVE_PRIM_GS_TEX0_1, &tex0 ) == 0 ||
			GS_NativePrimTextureStateFind( packet->texture_state,
				GS_NATIVE_PRIM_GS_ALPHA_1, &alphaState ) == 0 ||
			GS_NativePrimTextureStateApply( packet->texture_state,
				gsState.gsRegisters.data(),
				static_cast<unsigned int>( gsState.gsRegisters.size() ) ) == 0 ){
			return reject( 0 );
		}
		float const textureWidth = static_cast<float>( 1u <<
			static_cast<unsigned int>( ( tex0 >> 26 ) & 0x0fu ) );
		float const textureHeight = static_cast<float>( 1u <<
			static_cast<unsigned int>( ( tex0 >> 30 ) & 0x0fu ) );
		bool const profilePrim = diag.traceCommandTimingEnabled;
		auto const primDecodeStarted = profilePrim ?
			std::chrono::steady_clock::now() :
			std::chrono::steady_clock::time_point{};

		auto decode = [&]( std::size_t index, float dx, float dy,
			float u, float v, unsigned char const *attribute ){
			DecodedPrimVertex output{};
			float local[ 4 ];
			std::memcpy( local, positions + index * 16u, sizeof( local ) );
			local[ 3 ] = 1.0F;
			float view[ 4 ], clip[ 4 ];
			TransformMdbPoint( prim.primLocalState.screen, local, view );
			TransformMdbPoint( prim.primInitState.perspective, view, clip );

			clip[ 0 ] += dx * prim.primInitState.aspect[ 0 ];
			clip[ 1 ] += dy * prim.primInitState.aspect[ 1 ];
			output.view[ 0 ] = view[ 0 ];
			output.view[ 1 ] = view[ 1 ];
			output.view[ 2 ] = view[ 2 ];
			output.valid = std::isfinite( clip[ 0 ] ) && std::isfinite( clip[ 1 ] ) &&
				std::isfinite( clip[ 2 ] ) && std::isfinite( clip[ 3 ] ) &&
				std::fabs( clip[ 3 ] ) > 0.000001F;
			if( !output.valid ) return output;

			output.vertex.position[ 0 ] = clip[ 0 ];
			output.vertex.position[ 1 ] = -clip[ 1 ];
			output.vertex.position[ 2 ] = 0.5F * ( clip[ 2 ] + clip[ 3 ] );
			output.vertex.position[ 3 ] = clip[ 3 ];
			output.vertex.uv[ 0 ] = u * textureWidth;
			output.vertex.uv[ 1 ] = v * textureHeight;
			for( unsigned int channel = 0; channel < 4; channel++ ){

				output.vertex.color[ channel ] = static_cast<float>(
					attribute[ channel * 2u ] ) / 255.0F;
			}
			return output;
		};

		direct.directVertices.clear();
		unsigned int sourceAlphaSkipped = 0u;
		unsigned int invalidGeometrySkipped = 0u;
		unsigned int topologySkipped = 0u;
		if( packet->type < 4u ){
			prim.decodedPrimScratch.clear();
			prim.decodedPrimScratch.resize( vertexCount );
			std::vector<DecodedPrimVertex> &decoded = prim.decodedPrimScratch;
			for( std::size_t index = 0; index < vertexCount; index++ ){
				auto const *attribute = attributes + index * attributeStride;

				short const q = ReadPrimShort( attribute + 12u );
				float const divisor = q != 0 ? static_cast<float>( q ) : 4096.0F;
				decoded[ index ] = decode( index, 0.0F, 0.0F,
					static_cast<float>( ReadPrimShort( attribute + 8u ) ) / divisor,
					static_cast<float>( ReadPrimShort( attribute + 10u ) ) / divisor,
					attribute );
				decoded[ index ].control = ReadPrimUShort( attribute + 14u );
			}
			if( packet->type == 1u ){
				for( std::size_t index = 1; index < vertexCount; index++ ){
					if( ( decoded[ index ].control & 0x8000u ) != 0 ){
						if( diag.traceNoSubmissionEnabled ) topologySkipped++;
						continue;
					}
					if( !decoded[ index - 1u ].valid || !decoded[ index ].valid ){
						if( diag.traceNoSubmissionEnabled ) invalidGeometrySkipped++;
						continue;
					}
					direct.directVertices.push_back( decoded[ index - 1u ].vertex );
					direct.directVertices.push_back( decoded[ index ].vertex );
				}
			}else{
				std::vector<std::uint16_t> control( vertexCount );
				for( std::size_t index = 0; index < vertexCount; index++ ){
					control[ index ] = decoded[ index ].control;
				}
				std::vector<std::uint32_t> triangleIndices;
				GS_NativeBuildEvmTriangleList( control.data(),
					static_cast<std::uint32_t>( vertexCount ), false,
					&triangleIndices );
				for( std::size_t triangle = 0;
					triangle + 2u < triangleIndices.size(); triangle += 3u ){
					std::size_t const first = triangleIndices[ triangle ];
					std::size_t const second = triangleIndices[ triangle + 1u ];
					std::size_t const third = triangleIndices[ triangle + 2u ];
					if( !decoded[ first ].valid || !decoded[ second ].valid ||
						!decoded[ third ].valid ){
						if( diag.traceNoSubmissionEnabled ) invalidGeometrySkipped++;
						continue;
					}

					direct.directVertices.push_back( decoded[ first ].vertex );
					direct.directVertices.push_back( decoded[ second ].vertex );
					direct.directVertices.push_back( decoded[ third ].vertex );
				}
			}
		}else{
			for( std::size_t index = 0; index < vertexCount; index++ ){
				auto const *attribute = attributes + index * attributeStride;
				if( PrimBlendUsesSourceAlpha( alphaState ) && attribute[ 6u ] == 0u ){
					if( diag.traceNoSubmissionEnabled ) sourceAlphaSkipped++;
					continue;
				}
				float const w = static_cast<float>( ReadPrimShort( attribute + 16u ) );
				float const h = static_cast<float>( ReadPrimShort( attribute + 18u ) );
				float offsets[ 4 ][ 2 ];
				if( packet->type == 4u ){
					float const source[ 4 ][ 2 ] = {
						{ -w, -h }, { w, -h }, { w, h }, { -w, h }
					};
					std::memcpy( offsets, source, sizeof( offsets ) );
				}else{
					float const source[ 4 ][ 2 ] = {
						{ -w, -h }, { h, -w }, { w, h }, { -h, w }
					};
					std::memcpy( offsets, source, sizeof( offsets ) );
				}
				float const u0 = static_cast<float>( ReadPrimShort( attribute + 8u ) ) / 4096.0F;
				float const v0 = static_cast<float>( ReadPrimShort( attribute + 10u ) ) / 4096.0F;
				float const u1 = static_cast<float>( ReadPrimShort( attribute + 24u ) ) / 4096.0F;
				float const v1 = static_cast<float>( ReadPrimShort( attribute + 26u ) ) / 4096.0F;
				DecodedPrimVertex corners[ 4 ] = {
					decode( index, offsets[ 0 ][ 0 ], offsets[ 0 ][ 1 ], u0, v0, attribute ),
					decode( index, offsets[ 1 ][ 0 ], offsets[ 1 ][ 1 ], u1, v0, attribute ),
					decode( index, offsets[ 2 ][ 0 ], offsets[ 2 ][ 1 ], u1, v1, attribute ),
					decode( index, offsets[ 3 ][ 0 ], offsets[ 3 ][ 1 ], u0, v1, attribute )
				};
				if( !corners[ 0 ].valid || !corners[ 1 ].valid ||
					!corners[ 2 ].valid || !corners[ 3 ].valid ){
					if( diag.traceNoSubmissionEnabled ) invalidGeometrySkipped++;
					continue;
				}
				unsigned int const order[ 6 ] = { 0, 1, 2, 0, 2, 3 };
				for( unsigned int corner : order ){
					direct.directVertices.push_back( corners[ corner ].vertex );
				}
			}
		}
		auto const primDecodeFinished = profilePrim ?
			std::chrono::steady_clock::now() :
			std::chrono::steady_clock::time_point{};
		if( direct.directVertices.empty() ){

			if( diag.traceNoSubmissionEnabled ){
				if( packet->type >= 4u && sourceAlphaSkipped == vertexCount ){
					noSubmit( 0u );
				}else if( invalidGeometrySkipped != 0u ){
					noSubmit( 1u );
				}else if( topologySkipped != 0u || packet->type < 4u ){
					noSubmit( 2u );
				}else{
					noSubmit( 3u );
				}
			}
			return true;
		}
		counters.primVertexCount += direct.directVertices.size();
		if( diag.tracePrimOutliersEnabled && packet->type >= 2u &&
			packet->type < 4u ){
			float maximumArea = 0.0F;
			float maximumEdge = 0.0F;
			for( std::size_t triangle = 0; triangle + 2u < direct.directVertices.size();
				triangle += 3u ){
				float point[ 3 ][ 2 ];
				bool valid = true;
				for( unsigned int corner = 0; corner < 3u; corner++ ){
					DirectVertex const &vertex = direct.directVertices[ triangle + corner ];
					if( !std::isfinite( vertex.position[ 3 ] ) ||
						std::fabs( vertex.position[ 3 ] ) <= 0.000001F ){
						valid = false;
						break;
					}
					point[ corner ][ 0 ] = vertex.position[ 0 ] / vertex.position[ 3 ];
					point[ corner ][ 1 ] = vertex.position[ 1 ] / vertex.position[ 3 ];
					valid = valid && std::isfinite( point[ corner ][ 0 ] ) &&
						std::isfinite( point[ corner ][ 1 ] );
				}
				if( !valid ) continue;
				float const twiceArea = std::fabs(
					( point[ 1 ][ 0 ] - point[ 0 ][ 0 ] ) *
						( point[ 2 ][ 1 ] - point[ 0 ][ 1 ] ) -
					( point[ 1 ][ 1 ] - point[ 0 ][ 1 ] ) *
						( point[ 2 ][ 0 ] - point[ 0 ][ 0 ] ) );
				maximumArea = std::max( maximumArea, twiceArea * 0.5F );
				for( unsigned int edge = 0; edge < 3u; edge++ ){
					unsigned int const next = ( edge + 1u ) % 3u;
					float const dx = point[ next ][ 0 ] - point[ edge ][ 0 ];
					float const dy = point[ next ][ 1 ] - point[ edge ][ 1 ];
					maximumEdge = std::max( maximumEdge,
						std::sqrt( dx * dx + dy * dy ) );
				}
			}

			if( maximumArea > 2.0F || maximumEdge > 4.0F ){
				std::fprintf( stderr,
					"[prim-outlier] frame=%u type=%u owner=%p "
					"packet=%u/%u texture=%08x handle=%u area=%.7g edge=%.7g\n",
					ACT_FrameCount, packet->type, static_cast<void const *>( packet->owner ),
					packet->owner_packet_index, packet->owner_packet_count,
					packet->texture_id, packet->texture_handle,
					maximumArea, maximumEdge );
			}
		}
		unsigned long long gifTag = 0;
		std::memcpy( &gifTag, packet->giftag_normal, sizeof( gifTag ) );
		unsigned long long primitive = ( gifTag >> 47u ) & 0x7ffu;
		primitive = ( primitive & ~7ull ) | ( packet->type == 1u ? 1ull : 3ull );
		if( ( primitive & 0x10u ) != 0 ) primitive |= 0x100u;
		gsState.gsRegisters[ GS_NATIVE_GS_PRIM ] = primitive;

		if( skipThisPrim ){
			noSubmit( 4u );
			return true;
		}

		bool const tracePrim = diag.tracePrimEnabled;
		bool const analyzePrim = true;
		unsigned int debugTextureHandle = packet->texture_handle;
		GS_NATIVE_TEXTURE_INFO debugTextureInfo{};
		float debugU = 0.0F, debugV = 0.0F;
		int debugTextureInfoValid = 0;
		int debugSampler = -1;
		GS_NATIVE_GS_BLEND debugBlend{};
		GS_NATIVE_GS_TEST debugTest{};
		int debugBlendValid = 0;
		int debugTestValid = 0;
		std::size_t debugVertexCount = 0u;
		if( analyzePrim ){
			for( DirectVertex const &vertex : direct.directVertices ){
				debugU += vertex.uv[ 0 ];
				debugV += vertex.uv[ 1 ];
			}
			debugU /= static_cast<float>( direct.directVertices.size() );
			debugV /= static_cast<float>( direct.directVertices.size() );
			if( debugTextureHandle == 0 ){
				debugTextureHandle = GS_NativeTextureFindByTex0Uv(
					tex0, debugU, debugV );
			}
			debugTextureInfoValid = debugTextureHandle != 0 &&
				GS_NativeTextureCopyInfo( debugTextureHandle, &debugTextureInfo );
			debugSampler = DirectSamplerIndex(
				gsState.gsRegisters[ GS_NATIVE_GS_CLAMP_1 ], gsState.gsRegisters[ GS_NATIVE_GS_TEX1_1 ] );
			debugBlendValid = ( primitive & 0x40u ) == 0 ||
				GS_NativeDecodeGsBlend( gsState.gsRegisters[ GS_NATIVE_GS_ALPHA_1 ], &debugBlend );
			debugTestValid = GS_NativeDecodeGsTest(
				gsState.gsRegisters[ GS_NATIVE_GS_TEST_1 ], &debugTest );
			debugVertexCount = direct.directVertices.size();
			if( tracePrim ){
			static unsigned int primTraceCount = 0;
				char const *traceFrameText = diag.tracePrimFrame;
			bool const traceFrameMatches = traceFrameText == nullptr ||
				ACT_FrameCount == static_cast<unsigned int>(
					std::strtoul( traceFrameText, nullptr, 0 ) );
			if( traceFrameMatches && primTraceCount < 4096u ){
				unsigned int const primTraceIndex = primTraceCount++;
				float ndcMin[ 3 ] = {
					std::numeric_limits<float>::infinity(),
					std::numeric_limits<float>::infinity(),
					std::numeric_limits<float>::infinity()
				};
				float ndcMax[ 3 ] = {
					-std::numeric_limits<float>::infinity(),
					-std::numeric_limits<float>::infinity(),
					-std::numeric_limits<float>::infinity()
				};
				float colorMin[ 4 ] = {
					std::numeric_limits<float>::infinity(),
					std::numeric_limits<float>::infinity(),
					std::numeric_limits<float>::infinity(),
					std::numeric_limits<float>::infinity()
				};
				float colorMax[ 4 ] = {
					-std::numeric_limits<float>::infinity(),
					-std::numeric_limits<float>::infinity(),
					-std::numeric_limits<float>::infinity(),
					-std::numeric_limits<float>::infinity()
				};
				float localMin[ 4 ] = {
					std::numeric_limits<float>::infinity(),
					std::numeric_limits<float>::infinity(),
					std::numeric_limits<float>::infinity(),
					std::numeric_limits<float>::infinity()
				};
				float localMax[ 4 ] = {
					-std::numeric_limits<float>::infinity(),
					-std::numeric_limits<float>::infinity(),
					-std::numeric_limits<float>::infinity(),
					-std::numeric_limits<float>::infinity()
				};
				float viewMin[ 4 ];
				float viewMax[ 4 ];
				float clipMin[ 4 ];
				float clipMax[ 4 ];
				for( unsigned int lane = 0; lane < 4u; lane++ ){
					viewMin[ lane ] = clipMin[ lane ] =
						std::numeric_limits<float>::infinity();
					viewMax[ lane ] = clipMax[ lane ] =
						-std::numeric_limits<float>::infinity();
				}
				for( std::size_t index = 0; index < vertexCount; index++ ){
					float local[ 4 ];
					std::memcpy( local, positions + index * 16u,
						sizeof( local ) );
					float const sourceW = local[ 3 ];
					local[ 3 ] = 1.0F;
					float view[ 4 ], clip[ 4 ];
					TransformMdbPoint( prim.primLocalState.screen, local, view );
					TransformMdbPoint( prim.primInitState.perspective, view, clip );
					for( unsigned int lane = 0; lane < 4u; lane++ ){
						float const rawValue = lane == 3u ? sourceW : local[ lane ];
						localMin[ lane ] = std::min( localMin[ lane ], rawValue );
						localMax[ lane ] = std::max( localMax[ lane ], rawValue );
						viewMin[ lane ] = std::min( viewMin[ lane ], view[ lane ] );
						viewMax[ lane ] = std::max( viewMax[ lane ], view[ lane ] );
						clipMin[ lane ] = std::min( clipMin[ lane ], clip[ lane ] );
						clipMax[ lane ] = std::max( clipMax[ lane ], clip[ lane ] );
					}
				}
				for( DirectVertex const &vertex : direct.directVertices ){
					if( vertex.position[ 3 ] != 0.0F ){
						for( unsigned int lane = 0; lane < 3u; lane++ ){
							float const value = vertex.position[ lane ] /
								vertex.position[ 3 ];
							ndcMin[ lane ] = std::min( ndcMin[ lane ], value );
							ndcMax[ lane ] = std::max( ndcMax[ lane ], value );
						}
					}
					for( unsigned int lane = 0; lane < 4u; lane++ ){
						colorMin[ lane ] = std::min( colorMin[ lane ],
							vertex.color[ lane ] );
						colorMax[ lane ] = std::max( colorMax[ lane ],
							vertex.color[ lane ] );
					}
				}
				std::fprintf( stderr,
					"[prim] frame=%u draw=%llu type=%u flags=%08x "
					"packet=%04x pass=%u owner=%p owner_packet=%u/%u "
					"stream=%u "
					"verts=%zu out=%zu gifprim=%03llx "
					"texture=%08x handle=%u resolved=%u tri=%08x texid=%08x "
					"size=%ux%u texels=%ux%u+%d,%d tex0=%016llx "
					"tex1=%016llx clamp=%016llx sampler=%d alpha=%016llx "
					"ndc=(%.5g,%.5g,%.5g)-(%.5g,%.5g,%.5g) "
					"rgba=(%.5g,%.5g,%.5g,%.5g)-(%.5g,%.5g,%.5g,%.5g) "
					"blend=%d:%u test=%d:%u/%u/%u depth=%u/%u zbuf=%016llx target=%u/%u\n",
					ACT_FrameCount, counters.primRenderCount, packet->type,
					packet->prim_flags, packet->packet_flags, packet->pass,
					static_cast<void const *>( packet->owner ), packet->owner_packet_index,
					packet->owner_packet_count, packet->stream_count,
					vertexCount, debugVertexCount, primitive, packet->texture_id,
					packet->texture_handle, debugTextureInfoValid,
					debugTextureInfoValid ? debugTextureInfo.tri_id : 0u,
					debugTextureInfoValid ? debugTextureInfo.texture_id : 0u,
					debugTextureInfoValid ? debugTextureInfo.width : 0u,
					debugTextureInfoValid ? debugTextureInfo.height : 0u,
					debugTextureInfoValid ? debugTextureInfo.texel_width : 0u,
					debugTextureInfoValid ? debugTextureInfo.texel_height : 0u,
					debugTextureInfoValid ? debugTextureInfo.texel_offset_x : 0,
					debugTextureInfoValid ? debugTextureInfo.texel_offset_y : 0,
					tex0, gsState.gsRegisters[ GS_NATIVE_GS_TEX1_1 ], gsState.gsRegisters[ GS_NATIVE_GS_CLAMP_1 ], debugSampler,
					gsState.gsRegisters[ GS_NATIVE_GS_ALPHA_1 ],
					ndcMin[ 0 ], ndcMin[ 1 ], ndcMin[ 2 ],
					ndcMax[ 0 ], ndcMax[ 1 ], ndcMax[ 2 ],
					colorMin[ 0 ], colorMin[ 1 ], colorMin[ 2 ], colorMin[ 3 ],
					colorMax[ 0 ], colorMax[ 1 ], colorMax[ 2 ], colorMax[ 3 ],
					debugBlendValid, debugBlend.pass_count, debugTestValid,
					debugTest.enabled, debugTest.function,
					debugTest.reference, debugTest.depth_enabled,
					debugTest.depth_function, gsState.gsRegisters[ GS_NATIVE_GS_ZBUF_1 ],
					static_cast<unsigned int>( targets.activeFramebuffer.color ),
					static_cast<unsigned int>( targets.activeFramebuffer.depth ) );
				if( packet->type < 4u && diag.tracePrimTextureHandle != nullptr &&
					packet->texture_handle == std::strtoul(
						diag.tracePrimTextureHandle, nullptr, 0 ) ){
					for( std::size_t index = 0; index < vertexCount; index++ ){
						auto const *attribute = attributes + index * attributeStride;
						float local[ 4 ];
						std::memcpy( local, positions + index * 16u,
							sizeof( local ) );
						short const q = ReadPrimShort( attribute + 12u );
						float const divisor = q != 0 ? static_cast<float>( q ) :
							4096.0F;
						float const mappedU = static_cast<float>(
							ReadPrimShort( attribute + 8u ) ) / divisor * textureWidth;
						float const mappedV = static_cast<float>(
							ReadPrimShort( attribute + 10u ) ) / divisor * textureHeight;
						std::fprintf( stderr,
							"[prim-selected-row] trace=%u packet=%u row=%zu "
							"pos=(%.7g,%.7g,%.7g,%.7g) rgba=%u,%u,%u,%u "
							"uvq=%d,%d,%d control=%04x mapped=(%.7g,%.7g)\n",
							primTraceIndex, packet->owner_packet_index, index,
							local[ 0 ], local[ 1 ], local[ 2 ], local[ 3 ],
							attribute[ 0 ], attribute[ 2 ], attribute[ 4 ],
							attribute[ 6 ], ReadPrimShort( attribute + 8u ),
							ReadPrimShort( attribute + 10u ),
							ReadPrimShort( attribute + 12u ),
							ReadPrimUShort( attribute + 14u ), mappedU, mappedV );
					}
				}
				std::fprintf( stderr,
					"[prim-space] frame=%u trace=%u "
					"local=(%.7g,%.7g,%.7g,%.7g)-(%.7g,%.7g,%.7g,%.7g) "
					"view=(%.7g,%.7g,%.7g,%.7g)-(%.7g,%.7g,%.7g,%.7g) "
					"clip=(%.7g,%.7g,%.7g,%.7g)-(%.7g,%.7g,%.7g,%.7g)\n",
					ACT_FrameCount, primTraceIndex,
					localMin[ 0 ], localMin[ 1 ], localMin[ 2 ], localMin[ 3 ],
					localMax[ 0 ], localMax[ 1 ], localMax[ 2 ], localMax[ 3 ],
					viewMin[ 0 ], viewMin[ 1 ], viewMin[ 2 ], viewMin[ 3 ],
					viewMax[ 0 ], viewMax[ 1 ], viewMax[ 2 ], viewMax[ 3 ],
					clipMin[ 0 ], clipMin[ 1 ], clipMin[ 2 ], clipMin[ 3 ],
					clipMax[ 0 ], clipMax[ 1 ], clipMax[ 2 ], clipMax[ 3 ] );
				if( packet->type >= 4u &&
					( ndcMax[ 0 ] - ndcMin[ 0 ] > 2.0F ||
						ndcMax[ 1 ] - ndcMin[ 1 ] > 2.0F ) ){
					for( std::size_t index = 0; index < vertexCount; index++ ){
						auto const *attribute = attributes + index * attributeStride;
						float local[ 4 ];
						std::memcpy( local, positions + index * 16u, sizeof( local ) );
						std::fprintf( stderr,
							"[prim-sprite-row] trace=%u index=%zu "
							"pos=(%.7g,%.7g,%.7g,%.7g) rgba=%u,%u,%u,%u "
							"uv0=%u,%u wh=%d,%d uv1=%u,%u\n",
							primTraceIndex, index, local[ 0 ], local[ 1 ],
							local[ 2 ], local[ 3 ], attribute[ 0 ], attribute[ 2 ],
							attribute[ 4 ], attribute[ 6 ],
							ReadPrimUShort( attribute + 8u ),
							ReadPrimUShort( attribute + 10u ),
							ReadPrimShort( attribute + 16u ),
							ReadPrimShort( attribute + 18u ),
							ReadPrimUShort( attribute + 24u ),
							ReadPrimUShort( attribute + 26u ) );
					}
				}else if( packet->type < 4u &&
					( ndcMax[ 0 ] - ndcMin[ 0 ] > 16.0F ||
						ndcMax[ 1 ] - ndcMin[ 1 ] > 16.0F ) ){
					for( std::size_t index = 0; index < vertexCount; index++ ){
						auto const *attribute = attributes + index * attributeStride;
						float local[ 4 ], view[ 4 ], clip[ 4 ];
						std::memcpy( local, positions + index * 16u, sizeof( local ) );
						local[ 3 ] = 1.0F;
						TransformMdbPoint( prim.primLocalState.screen, local, view );
						TransformMdbPoint( prim.primInitState.perspective, view, clip );
						std::fprintf( stderr,
							"[prim-poly-row] trace=%u index=%zu "
							"pos=(%.7g,%.7g,%.7g) view=(%.7g,%.7g,%.7g) "
							"clip=(%.7g,%.7g,%.7g,%.7g) rgba=%u,%u,%u,%u "
							"uvq=%u,%u,%u control=%04x\n",
							primTraceIndex, index, local[ 0 ], local[ 1 ], local[ 2 ],
							view[ 0 ], view[ 1 ], view[ 2 ], clip[ 0 ], clip[ 1 ],
							clip[ 2 ], clip[ 3 ], attribute[ 0 ], attribute[ 2 ],
							attribute[ 4 ], attribute[ 6 ],
							ReadPrimUShort( attribute + 8u ),
							ReadPrimUShort( attribute + 10u ),
							ReadPrimUShort( attribute + 12u ),
							ReadPrimUShort( attribute + 14u ) );
					}
				}
				if( primTraceIndex < 8u ){
					for( unsigned int row = 0; row < 4u; row++ ){
						std::fprintf( stderr,
							"[prim-matrix] frame=%u trace=%u row=%u "
							"screen=(%.9g %.9g %.9g %.9g) "
							"pers=(%.9g %.9g %.9g %.9g)\n",
							ACT_FrameCount, primTraceIndex, row,
							prim.primLocalState.screen[ row ][ 0 ],
							prim.primLocalState.screen[ row ][ 1 ],
							prim.primLocalState.screen[ row ][ 2 ],
							prim.primLocalState.screen[ row ][ 3 ],
							prim.primInitState.perspective[ row ][ 0 ],
							prim.primInitState.perspective[ row ][ 1 ],
							prim.primInitState.perspective[ row ][ 2 ],
							prim.primInitState.perspective[ row ][ 3 ] );
					}
				}
			}
			}
		}
		bool const fogEnabled =
			( packet->prim_flags & PrimFlagFog ) != 0u;
		unsigned int const fogColor =
			( packet->packet_flags & PrimPacketBlackFog ) != 0u ?
				0u : gsState.frameFogColor;
		float fogParameters[ 4 ];
		ConvertPs2FogParameters( prim.primInitState.fog_param, fogParameters );
		auto const primStateFinished = profilePrim ?
			std::chrono::steady_clock::now() :
			std::chrono::steady_clock::time_point{};
		direct.activePrimOwnerKey = { packet->owner, packet->pass };
		bool const submitted = DrawDirectVertices( true, packet->texture_handle,
			true, false, true, false, fogEnabled,
			fogParameters, fogColor );
		direct.activePrimOwnerKey = {};
		if( profilePrim ){
			auto const primPrepareFinished = std::chrono::steady_clock::now();
			counters.primDecodeTimeNs += static_cast<unsigned long long>(
				std::chrono::duration_cast<std::chrono::nanoseconds>(
					primDecodeFinished - primDecodeStarted ).count() );
			counters.primStateTimeNs += static_cast<unsigned long long>(
				std::chrono::duration_cast<std::chrono::nanoseconds>(
					primStateFinished - primDecodeFinished ).count() );
			counters.primPrepareTimeNs += static_cast<unsigned long long>(
				std::chrono::duration_cast<std::chrono::nanoseconds>(
					primPrepareFinished - primStateFinished ).count() );
			counters.primProfileCount++;
		}
		if( submitted ) counters.primSubmittedCount++;
		else{
			if( diag.tracePrimEnabled &&
				counters.primRejectCount[ 2u + direct.directDrawFailureReason ] < 8u ){
				std::fprintf( stderr,
					"[prim-reject] fail=%u type=%u flags=%08x packet=%04x "
					"gifprim=%03llx texlist=%08x tex0=%016llx handle=%u "
					"resolved=%u texinfo=%d sampler=%d blend=%d test=%d "
					"uv=(%.2f %.2f) verts=%zu cap=%u\n",
					direct.directDrawFailureReason, packet->type, packet->prim_flags,
					packet->packet_flags, primitive, packet->texture_id, tex0,
					packet->texture_handle, debugTextureHandle,
					debugTextureInfoValid, debugSampler, debugBlendValid,
					debugTestValid, debugU, debugV, debugVertexCount,
					DirectVertexCapacity );
			}
			return reject( 2u + direct.directDrawFailureReason );
		}
		return submitted;
	}
}
