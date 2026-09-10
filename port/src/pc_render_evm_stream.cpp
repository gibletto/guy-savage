/* The EVM raw VIF-stream fallback: what the cooked-mesh path cannot serve --
   live preshade colours, an overlaid stream, a tex1 subset, or the diagnostics
   that switch the GPU path off.  Decodes the stream, skins and lights it on the
   CPU, and submits the passes the plan asked for.  The cooked-mesh path
   has no equivalent to this fallback. */

#include "pc_renderer_internal.hpp"

namespace gs::render
{
	bool Renderer::EvmRenderStream( GS_NATIVE_EVM_RENDER const *packet,
		EvmRenderPlan const &plan )
	{
		bool hasStream = false;
		unsigned long long streamBytes = 0;
		std::array<GS_NATIVE_MODEL_MESH_INFO, 3> streams{};
		for( unsigned int index = 0; index < 3u; index++ ){
			unsigned int const handle = packet->stream_handle[ index ];
			unsigned int const size = packet->stream_size[ index ];
			if( size == 0u ){
				if( handle != 0u ) return RejectEvm( packet, 2 );
				continue;
			}
			if( handle == 0u ) return RejectEvm( packet, 2 );
			GS_NATIVE_MODEL_MESH_INFO &mesh = streams[ index ];
			if( !GS_NativeModelMeshGet( handle, &mesh ) || mesh.data == nullptr ||
				mesh.data_size != size ){
				return RejectEvm( packet, 3 );
			}
			hasStream = true;
			streamBytes += size;
		}
		if( !hasStream ) return RejectEvm( packet, 4 );

		std::vector<std::uint8_t> transientPrimaryStream;
		void const *primaryStreamData = streams[ 0 ].data;
		std::size_t primaryStreamSize = streams[ 0 ].data_size;
		if( packet->stream_size[ 2 ] != 0u ){
			if( !GS_NativeOverlayEvmStreamC( streams[ 0 ].data,
				streams[ 0 ].data_size, streams[ 2 ].data,
				streams[ 2 ].data_size, packet->vertex_count,
				packet->stream_width, packet->unit_stream_width,
				packet->stream_dest, &transientPrimaryStream ) ) return RejectEvm( packet, 5 );
			primaryStreamData = transientPrimaryStream.data();
			primaryStreamSize = transientPrimaryStream.size();
			if( diag.traceEvmEnabled ){
				std::fprintf( stderr,
					"[evm-stream-c] frame=%u model=%u unit=%u packet=%u "
					"verts=%u record=%u width=%u dest=%u\n",
					ACT_FrameCount, packet->model_handle, packet->unit_index,
					packet->packet_index, packet->vertex_count,
					packet->stream_width, packet->unit_stream_width,
					packet->stream_dest );
			}
		}

		bool const ordinaryPacket =
			packet->packet_kind == 0u && packet->stream_width == 3u;
		bool const blendedPacket =
			packet->packet_kind == 1u && packet->stream_width == 6u;
		if( ( !ordinaryPacket && !blendedPacket ) ||
			packet->stream_size[ 0 ] == 0u ||
			plan.multiTextureType < 0 ||
			( !plan.wantsBasePass && !plan.wantsTex1Pass && !plan.wantsShadePass ) ||
			( plan.wantsBasePass && plan.evmTexturesEnabled &&
				evm.evmTextureState.texture[ 0 ].texture_handle == 0u ) ||
			( plan.wantsTex1Pass && plan.evmTexturesEnabled &&
				evm.evmTextureState.texture[ 1 ].texture_handle == 0u ) ||
			( plan.wantsShadePass && plan.evmTexturesEnabled &&
				evm.evmTextureState.texture[ 2 ].texture_handle == 0u ) ){
			static bool reportedUnsupported = false;
			if( !reportedUnsupported &&
				GS_Environment( "GS_TRACE_EVM" ) != nullptr ){
				reportedUnsupported = true;
				std::fprintf( stderr,
					"[evm-slice] unsupported kind=%u magic=%08x "
					"unit=%u packet=%u verts=%u width=%u streams=%u/%u/%u "
					"update=%x state=%x active=%x type=%d blend=%u uv=%u "
					"flags=%08x/%08x mscal=%d\n",
					packet->packet_kind, packet->model_magic,
					packet->unit_index, packet->packet_index,
					packet->vertex_count, packet->stream_width,
					packet->stream_size[ 0 ], packet->stream_size[ 1 ],
					packet->stream_size[ 2 ], packet->texture_mask,
					evm.evmTextureState.valid_mask, plan.activeTextureMask,
					plan.multiTextureType, packet->blend_enabled, packet->uv_slot,
					packet->draw_flags, packet->effective_draw_flags,
					packet->mscal_code );
				if( packet->packet_kind == 1u && streams[ 0 ].data != nullptr &&
					streams[ 0 ].data_size >= 48u ){
					auto const *raw = static_cast<unsigned char const *>(
						streams[ 0 ].data );
					std::fprintf( stderr,
						"[evm-blended-layout] param=%u unitpal="
						"%02x/%02x/%02x/%02x/%02x/%02x/%02x/%02x recordpal="
						"%02x/%02x/%02x/%02x/%02x/%02x/%02x/%02x raw=",
						packet->packet_param,
						packet->unit_palette_index[ 0 ], packet->unit_palette_index[ 1 ],
						packet->unit_palette_index[ 2 ], packet->unit_palette_index[ 3 ],
						packet->unit_palette_index[ 4 ], packet->unit_palette_index[ 5 ],
						packet->unit_palette_index[ 6 ], packet->unit_palette_index[ 7 ],
						packet->record_palette_index[ 0 ], packet->record_palette_index[ 1 ],
						packet->record_palette_index[ 2 ], packet->record_palette_index[ 3 ],
						packet->record_palette_index[ 4 ], packet->record_palette_index[ 5 ],
						packet->record_palette_index[ 6 ], packet->record_palette_index[ 7 ] );
					for( unsigned int lane = 0; lane < 24u; lane++ ){
						std::fprintf( stderr, "%s%d", lane == 0u ? "" : "/",
							ReadMdbShort( raw + lane * 2u ) );
					}
					if( streams[ 1 ].data != nullptr && streams[ 1 ].data_size != 0u ){
						auto const *indices = static_cast<unsigned char const *>(
							streams[ 1 ].data );
						std::fputs( " index=", stderr );
						unsigned int const count = std::min<unsigned int>(
							16u, static_cast<unsigned int>( streams[ 1 ].data_size ) );
						for( unsigned int lane = 0; lane < count; lane++ ){
							std::fprintf( stderr, "%s%02x", lane == 0u ? "" : "/",
								indices[ lane ] );
						}
					}
					std::fputc( '\n', stderr );
				}
			}
			return RejectEvm( packet, 5 );
		}

		struct EvmDecodedVertex {
			DirectVertex vertex;
			DirectVertex tex1Vertex;
			DirectVertex shadeVertex;
			float world[ 3 ];
			float weightSum;
			unsigned short control;
			bool valid;
		};
		std::vector<EvmDecodedVertex> decoded( packet->vertex_count );
		GS_NATIVE_MDB_TEXTURE const &texture = evm.evmTextureState.texture[ 0 ];
		GS_NATIVE_MDB_TEXTURE const &tex1Texture = evm.evmTextureState.texture[ 1 ];
		GS_NATIVE_MDB_TEXTURE const &shadeTexture = evm.evmTextureState.texture[ 2 ];
		unsigned long long const tex0 = texture.state.image.value;
		float const fullWidth = static_cast<float>( 1u <<
			static_cast<unsigned int>( ( tex0 >> 26 ) & 0x0fu ) );
		float const fullHeight = static_cast<float>( 1u <<
			static_cast<unsigned int>( ( tex0 >> 30 ) & 0x0fu ) );
		unsigned long long const tex1Tex0 = tex1Texture.state.image.value;
		float const tex1FullWidth = static_cast<float>( 1u <<
			static_cast<unsigned int>( ( tex1Tex0 >> 26 ) & 0x0fu ) );
		float const tex1FullHeight = static_cast<float>( 1u <<
			static_cast<unsigned int>( ( tex1Tex0 >> 30 ) & 0x0fu ) );
		unsigned long long const shadeTex0 = shadeTexture.state.image.value;
		float const shadeFullWidth = static_cast<float>( 1u <<
			static_cast<unsigned int>( ( shadeTex0 >> 26 ) & 0x0fu ) );
		float const shadeFullHeight = static_cast<float>( 1u <<
			static_cast<unsigned int>( ( shadeTex0 >> 30 ) & 0x0fu ) );
		GS_NATIVE_TEXTURE_INFO rawShadeTextureInfo{};
		if( diag.evmUvDiagnostic ){
			GS_NativeTextureCopyInfo( shadeTexture.texture_handle,
				&rawShadeTextureInfo );
		}
		auto traceVertexFailure = [&]( char const *phase, unsigned int index,
			GS_NATIVE_EVM_VERTEX const *vertex, float const *transformedNormal,
			float normalLength ){
			static unsigned int traceCount = 0;
			if( GS_Environment( "GS_TRACE_EVM" ) == nullptr ||
				traceCount >= 24u ) return;
			traceCount++;
			std::int16_t raw[ 12 ]{};
			std::size_t const byteOffset = static_cast<std::size_t>( index ) *
				packet->stream_width * 8u;
			if( primaryStreamData != nullptr &&
				byteOffset + sizeof( raw ) <= primaryStreamSize ){
				auto const *bytes = static_cast<unsigned char const *>(
					primaryStreamData ) + byteOffset;
				for( unsigned int lane = 0; lane < 12u; lane++ ){
					raw[ lane ] = ReadMdbShort( bytes + lane * 2u );
				}
			}
			unsigned int const matrix0 = vertex != nullptr ?
				vertex->matrix_index[ 0 ] : ~0u;
			unsigned int const matrix1 = vertex != nullptr ?
				vertex->matrix_index[ 1 ] : ~0u;
			float const weight0 = vertex != nullptr ? vertex->weight[ 0 ] : 0.0F;
			float const weight1 = vertex != nullptr ? vertex->weight[ 1 ] : 0.0F;
			float const normal0 = transformedNormal != nullptr ?
				transformedNormal[ 0 ] : 0.0F;
			float const normal1 = transformedNormal != nullptr ?
				transformedNormal[ 1 ] : 0.0F;
			float const normal2 = transformedNormal != nullptr ?
				transformedNormal[ 2 ] : 0.0F;
			std::fprintf( stderr,
				"[evm-vertex-reject] phase=%s unit=%u packet=%u "
				"vertex=%u/%u magic=%08x blend=%u stream=%u/%u "
				"palette=%u:[%02x,%02x,%02x,%02x,%02x,%02x,%02x,%02x] "
				"matrices=%zu resolved=%u/%u weight=%.6f/%.6f "
				"tnormal=%.6f/%.6f/%.6f length=%.9g "
				"raw=%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
				phase, packet->unit_index, packet->packet_index, index,
				packet->vertex_count, packet->model_magic,
				packet->blend_enabled, packet->stream_width,
				packet->stream_size[ 0 ], packet->unit_palette_count,
				packet->unit_palette_index[ 0 ], packet->unit_palette_index[ 1 ],
				packet->unit_palette_index[ 2 ], packet->unit_palette_index[ 3 ],
				packet->unit_palette_index[ 4 ], packet->unit_palette_index[ 5 ],
				packet->unit_palette_index[ 6 ], packet->unit_palette_index[ 7 ],
				evm.evmMatrices.size(), matrix0, matrix1, weight0, weight1,
				normal0, normal1, normal2, normalLength,
				raw[ 0 ], raw[ 1 ], raw[ 2 ], raw[ 3 ], raw[ 4 ], raw[ 5 ],
				raw[ 6 ], raw[ 7 ], raw[ 8 ], raw[ 9 ], raw[ 10 ], raw[ 11 ] );
		};
		bool const hasPreshadeColor = packet->stream_size[ 1 ] != 0u;
		bool const rawCompareRequested = diag.traceEvmCompare &&
			plan.cookedMeshPtr != nullptr &&
			plan.cookedMeshPtr->vertices.size() == packet->vertex_count &&
			( diag.traceEvmFrame == nullptr || ACT_FrameCount == std::strtoul(
				diag.traceEvmFrame, nullptr, 0 ) );
		unsigned int rawCompareDecoded = 0u;
		unsigned int rawCompareJointMismatch = 0u;
		unsigned int rawCompareWeightMismatch = 0u;
		float rawComparePositionMax = 0.0F;
		float rawCompareNormalMax = 0.0F;
		float rawCompareUvMax = 0.0F;
		float rawCompareMappedUvMax = 0.0F;
		float rawBaseUvMin[ 2 ] = {
			std::numeric_limits<float>::infinity(),
			std::numeric_limits<float>::infinity()
		};
		float rawBaseUvMax[ 2 ] = {
			-std::numeric_limits<float>::infinity(),
			-std::numeric_limits<float>::infinity()
		};
		float rawShadeUvMin[ 2 ] = {
			std::numeric_limits<float>::infinity(),
			std::numeric_limits<float>::infinity()
		};
		float rawShadeUvMax[ 2 ] = {
			-std::numeric_limits<float>::infinity(),
			-std::numeric_limits<float>::infinity()
		};
		float rawNormalMin[ 3 ] = { 1.0F, 1.0F, 1.0F };
		float rawNormalMax[ 3 ] = { -1.0F, -1.0F, -1.0F };
		float rawLightWeightMin[ 3 ] = {
			std::numeric_limits<float>::infinity(),
			std::numeric_limits<float>::infinity(),
			std::numeric_limits<float>::infinity()
		};
		float rawLightWeightMax[ 3 ] = {
			-std::numeric_limits<float>::infinity(),
			-std::numeric_limits<float>::infinity(),
			-std::numeric_limits<float>::infinity()
		};
		float rawLitColorMin[ 3 ] = {
			std::numeric_limits<float>::infinity(),
			std::numeric_limits<float>::infinity(),
			std::numeric_limits<float>::infinity()
		};
		float rawLitColorMax[ 3 ] = {
			-std::numeric_limits<float>::infinity(),
			-std::numeric_limits<float>::infinity(),
			-std::numeric_limits<float>::infinity()
		};
		bool rawShadeUvSeen = false;
		if( hasPreshadeColor ) counters.evmLiveColorPacketCount++;
		if( hasPreshadeColor && diag.traceEvmColorModel != nullptr &&
			packet->model_handle == std::strtoul(
				diag.traceEvmColorModel, nullptr, 0 ) &&
			( diag.traceEvmFrame == nullptr || ACT_FrameCount == std::strtoul(
				diag.traceEvmFrame, nullptr, 0 ) ) ){
			auto const *colors = static_cast<unsigned char const *>(
				streams[ 1 ].data );
			unsigned int minimum[ 4 ] = { 255u, 255u, 255u, 255u };
			unsigned int maximum[ 4 ]{};
			unsigned long long total[ 4 ]{};
			for( unsigned int vertex = 0; vertex < packet->vertex_count; vertex++ ){
				for( unsigned int lane = 0; lane < 4u; lane++ ){
					unsigned int const value = colors[ vertex * 4u + lane ];
					minimum[ lane ] = std::min( minimum[ lane ], value );
					maximum[ lane ] = std::max( maximum[ lane ], value );
					total[ lane ] += value;
				}
			}
			GS_NATIVE_TEXTURE_INFO colorTextureInfo{};
			GS_NativeTextureCopyInfo( texture.texture_handle,
				&colorTextureInfo );
			std::fprintf( stderr,
				"[evm-color] frame=%u model=%u unit=%u packet=%u "
				"texture=%08x count=%u rgba=%u..%u/%u..%u/%u..%u/%u..%u "
				"mean=%.3f/%.3f/%.3f/%.3f\n",
				ACT_FrameCount, packet->model_handle, packet->unit_index,
				packet->packet_index, colorTextureInfo.texture_id,
				packet->vertex_count,
				minimum[ 0 ], maximum[ 0 ], minimum[ 1 ], maximum[ 1 ],
				minimum[ 2 ], maximum[ 2 ], minimum[ 3 ], maximum[ 3 ],
				static_cast<double>( total[ 0 ] ) / packet->vertex_count,
				static_cast<double>( total[ 1 ] ) / packet->vertex_count,
				static_cast<double>( total[ 2 ] ) / packet->vertex_count,
				static_cast<double>( total[ 3 ] ) / packet->vertex_count );
		}
		for( unsigned int index = 0; index < packet->vertex_count; index++ ){
			GS_NATIVE_EVM_VERTEX source{};
			bool const decodedVertex = ordinaryPacket ?
				GS_NativeDecodeEvmOrdinaryVertex( primaryStreamData,
					primaryStreamSize, index, packet->vertex_count,
					packet->stream_width, packet->model_magic,
					packet->blend_enabled != 0u, packet->unit_palette_count,
					packet->unit_palette_index, &source ) :
				GS_NativeDecodeEvmBlendedVertex( primaryStreamData,
					primaryStreamSize, index, packet->vertex_count,
					packet->stream_width, packet->model_magic,
					packet->packet_param, packet->record_palette_index, &source );
			if( !decodedVertex ){
				traceVertexFailure( "decode", index, &source, nullptr, 0.0F );
				return RejectEvm( packet, 6 );
			}
			unsigned int const influenceCount = blendedPacket ?
				packet->packet_param : ( packet->blend_enabled != 0u ? 2u : 1u );
			if( rawCompareRequested ){
				gs::ModelVertex const &cooked = plan.cookedMeshPtr->vertices[ index ];
				rawCompareDecoded++;
				rawComparePositionMax = std::max( rawComparePositionMax,
					std::max( std::fabs( cooked.x - source.position[ 0 ] ),
						std::max( std::fabs( cooked.y - source.position[ 1 ] ),
							std::fabs( cooked.z - source.position[ 2 ] ) ) ) );
				rawCompareNormalMax = std::max( rawCompareNormalMax,
					std::max( std::fabs( cooked.nx - source.normal[ 0 ] ),
						std::max( std::fabs( cooked.ny - source.normal[ 1 ] ),
							std::fabs( cooked.nz - source.normal[ 2 ] ) ) ) );
				rawCompareUvMax = std::max( rawCompareUvMax,
					std::max( std::fabs( cooked.u - source.uv[ 0 ] ),
						std::fabs( cooked.v - source.uv[ 1 ] ) ) );
				float const mappedU = texture.u_offset + cooked.u * texture.u_scale;
				float const mappedV = texture.v_offset + cooked.v * texture.v_scale;
				rawCompareMappedUvMax = std::max( rawCompareMappedUvMax,
					std::max( std::fabs( mappedU - source.uv[ 0 ] ),
						std::fabs( mappedV - source.uv[ 1 ] ) ) );
				for( unsigned int influence = 0;
					influence < influenceCount && influence < 4u; influence++ ){
					if( cooked.joints[ influence ] !=
						source.matrix_index[ influence ] ) rawCompareJointMismatch++;
					if( std::fabs( cooked.weights[ influence ] -
						source.weight[ influence ] ) > 0.00001F ) rawCompareWeightMismatch++;
				}
			}
			bool matrixOutOfBounds = false;
			for( unsigned int influence = 0; influence < influenceCount; influence++ ){
				matrixOutOfBounds = matrixOutOfBounds ||
					source.matrix_index[ influence ] >= evm.evmMatrices.size();
			}
			if( matrixOutOfBounds ){
				traceVertexFailure( "matrix-oob", index, &source, nullptr, 0.0F );
				return RejectEvm( packet, 6 );
			}

			float local[ 4 ] = {
				source.position[ 0 ], source.position[ 1 ], source.position[ 2 ], 1.0F
			};
			float world[ 4 ]{};
			float worldNormal[ 3 ]{};
			float weightSum = 0.0F;
			for( unsigned int influence = 0; influence < influenceCount; influence++ ){
				float const weight = source.weight[ influence ];
				weightSum += weight;
				if( weight == 0.0F ) continue;
				auto const *matrix = reinterpret_cast<float const ( * )[ 4 ]>(
					evm.evmMatrices[ source.matrix_index[ influence ] ].data() );
				float transformed[ 4 ];
				TransformMdbPoint( matrix, local, transformed );
				for( unsigned int lane = 0; lane < 3u; lane++ ){
					world[ lane ] += transformed[ lane ] * weight;
				}
				for( unsigned int lane = 0; lane < 3u; lane++ ){
					worldNormal[ lane ] += ( matrix[ 0 ][ lane ] * source.normal[ 0 ] +
						matrix[ 1 ][ lane ] * source.normal[ 1 ] +
						matrix[ 2 ][ lane ] * source.normal[ 2 ] ) * weight;
				}
			}
			float const normalLength = std::sqrt(
				worldNormal[ 0 ] * worldNormal[ 0 ] +
				worldNormal[ 1 ] * worldNormal[ 1 ] +
				worldNormal[ 2 ] * worldNormal[ 2 ] );
			if( !std::isfinite( normalLength ) || normalLength <= 0.000001F ){
				traceVertexFailure( "normal", index, &source, worldNormal,
					normalLength );
				return RejectEvm( packet, 6 );
			}
			if( normalLength > 0.000001F ){
				for( float &lane : worldNormal ) lane /= normalLength;
			}
			for( unsigned int lane = 0; lane < 3u; lane++ ){
				rawNormalMin[ lane ] = std::min( rawNormalMin[ lane ],
					worldNormal[ lane ] );
				rawNormalMax[ lane ] = std::max( rawNormalMax[ lane ],
					worldNormal[ lane ] );
			}

			world[ 3 ] = 1.0F;

			float clip[ 4 ];
			TransformMdbPoint( evm.evmInitState.eye_pers, world, clip );
			EvmDecodedVertex &output = decoded[ index ];
			output.world[ 0 ] = world[ 0 ];
			output.world[ 1 ] = world[ 1 ];
			output.world[ 2 ] = world[ 2 ];
			output.weightSum = weightSum;
			output.control = source.control;
			output.valid = std::isfinite( clip[ 0 ] ) &&
				std::isfinite( clip[ 1 ] ) && std::isfinite( clip[ 2 ] ) &&
				std::isfinite( clip[ 3 ] );
			if( !output.valid ) continue;

			output.vertex.position[ 0 ] = clip[ 0 ];
			output.vertex.position[ 1 ] = -clip[ 1 ];
			output.vertex.position[ 2 ] = 0.5F * ( clip[ 2 ] + clip[ 3 ] );
			output.vertex.position[ 3 ] = clip[ 3 ];

			output.vertex.uv[ 0 ] = source.uv[ 0 ] * fullWidth;
			output.vertex.uv[ 1 ] = source.uv[ 1 ] * fullHeight;
			for( unsigned int lane = 0; lane < 2u; lane++ ){
				rawBaseUvMin[ lane ] = std::min( rawBaseUvMin[ lane ],
					output.vertex.uv[ lane ] );
				rawBaseUvMax[ lane ] = std::max( rawBaseUvMax[ lane ],
					output.vertex.uv[ lane ] );
			}

			float normalInput[ 4 ] = {
				worldNormal[ 0 ], worldNormal[ 1 ], worldNormal[ 2 ], 0.0F
			};
			float colorWeights[ 4 ];
			TransformMdbPoint( evm.evmLocalState.light_dir, normalInput, colorWeights );
			colorWeights[ 0 ] = std::max( 0.0F, colorWeights[ 0 ] );
			colorWeights[ 1 ] = std::max( 0.0F, colorWeights[ 1 ] );
			colorWeights[ 2 ] = std::max( 0.0F, colorWeights[ 2 ] );
			for( unsigned int lane = 0; lane < 3u; lane++ ){
				rawLightWeightMin[ lane ] = std::min( rawLightWeightMin[ lane ],
					colorWeights[ lane ] );
				rawLightWeightMax[ lane ] = std::max( rawLightWeightMax[ lane ],
					colorWeights[ lane ] );
			}
			colorWeights[ 3 ] = 1.0F;
			float litColor[ 4 ];
			TransformMdbPoint( evm.evmLocalState.light_col, colorWeights, litColor );
			for( unsigned int lane = 0; lane < 3u; lane++ ){
				rawLitColorMin[ lane ] = std::min( rawLitColorMin[ lane ],
					litColor[ lane ] );
				rawLitColorMax[ lane ] = std::max( rawLitColorMax[ lane ],
					litColor[ lane ] );
			}

			output.vertex.color[ 0 ] =
				std::min( litColor[ 0 ], 255.0F ) / 256.0F;
			output.vertex.color[ 1 ] =
				std::min( litColor[ 1 ], 255.0F ) / 256.0F;
			output.vertex.color[ 2 ] =
				std::min( litColor[ 2 ], 255.0F ) / 256.0F;
			output.vertex.color[ 3 ] = 1.0F;
			if( hasPreshadeColor ){
				float liveColor[ 4 ];
				if( !GS_NativeDecodeEvmColor( streams[ 1 ].data,
					streams[ 1 ].data_size, index, packet->vertex_count,
					liveColor ) ){
					traceVertexFailure( "preshade", index, &source, worldNormal,
						normalLength );
					return RejectEvm( packet, 6 );
				}
				output.vertex.color[ 0 ] *= liveColor[ 0 ];
				output.vertex.color[ 1 ] *= liveColor[ 1 ];
				output.vertex.color[ 2 ] *= liveColor[ 2 ];
				output.vertex.color[ 3 ] = liveColor[ 3 ];
			}

			if( plan.diagnosticColorEvmUnits ){
				float const hue = static_cast<float>( packet->unit_index & 31u ) *
					( 6.0F / 32.0F );
				unsigned int const sector = static_cast<unsigned int>( hue );
				float const fraction = hue - static_cast<float>( sector );
				float const rising = fraction;
				float const falling = 1.0F - fraction;
				switch( sector ){
				case 0: output.vertex.color[ 0 ] = 1.0F;
					output.vertex.color[ 1 ] = rising;
					output.vertex.color[ 2 ] = 0.0F; break;
				case 1: output.vertex.color[ 0 ] = falling;
					output.vertex.color[ 1 ] = 1.0F;
					output.vertex.color[ 2 ] = 0.0F; break;
				case 2: output.vertex.color[ 0 ] = 0.0F;
					output.vertex.color[ 1 ] = 1.0F;
					output.vertex.color[ 2 ] = rising; break;
				case 3: output.vertex.color[ 0 ] = 0.0F;
					output.vertex.color[ 1 ] = falling;
					output.vertex.color[ 2 ] = 1.0F; break;
				case 4: output.vertex.color[ 0 ] = rising;
					output.vertex.color[ 1 ] = 0.0F;
					output.vertex.color[ 2 ] = 1.0F; break;
				default: output.vertex.color[ 0 ] = 1.0F;
					output.vertex.color[ 1 ] = 0.0F;
					output.vertex.color[ 2 ] = falling; break;
				}
				output.vertex.color[ 3 ] = 0.5F;
			}
			output.tex1Vertex = output.vertex;
			if( plan.wantsTex1Pass ){

				output.tex1Vertex.uv[ 0 ] = source.uv1[ 0 ] * tex1FullWidth;
				output.tex1Vertex.uv[ 1 ] = source.uv1[ 1 ] * tex1FullHeight;
			}
			output.shadeVertex = output.vertex;
		if( plan.wantsShadePass ){

			output.shadeVertex.color[ 3 ] = std::clamp(
				static_cast<float>( evm.evmLocalState.poly_alpha ) / 256.0F,
				0.0F, 0.5F );
				float shadeUv[ 2 ];
				if( !GS_NativeEvmBuildShadeUv( evm.evmLocalState.light_dir,
					worldNormal, 1.0F -
						static_cast<float>( evm.evmLocalState.fade ) * 0.0078125F,
					packet->draw_mode, &shadeTexture, shadeUv ) ){
					traceVertexFailure( "shade-uv", index, &source, worldNormal,
						normalLength );
					return RejectEvm( packet, 6 );
				}
				output.shadeVertex.uv[ 0 ] = shadeUv[ 0 ] * shadeFullWidth;
				output.shadeVertex.uv[ 1 ] = shadeUv[ 1 ] * shadeFullHeight;
				if( diag.evmUvDiagnostic && rawShadeTextureInfo.texel_width != 0u &&
					rawShadeTextureInfo.texel_height != 0u ){
					output.shadeVertex.color[ 0 ] =
						( output.shadeVertex.uv[ 0 ] -
							rawShadeTextureInfo.texel_offset_x ) /
						rawShadeTextureInfo.texel_width;
					output.shadeVertex.color[ 1 ] =
						( output.shadeVertex.uv[ 1 ] -
							rawShadeTextureInfo.texel_offset_y ) /
						rawShadeTextureInfo.texel_height;
					output.shadeVertex.color[ 2 ] = 0.0F;
					output.shadeVertex.color[ 3 ] = 0.5F;
				}else if( diag.rawEvmTextureDiagnostic ){

					output.shadeVertex.color[ 0 ] = 0.5F;
					output.shadeVertex.color[ 1 ] = 0.5F;
					output.shadeVertex.color[ 2 ] = 0.5F;
				}
				for( unsigned int lane = 0; lane < 2u; lane++ ){
					rawShadeUvMin[ lane ] = std::min( rawShadeUvMin[ lane ],
						output.shadeVertex.uv[ lane ] );
					rawShadeUvMax[ lane ] = std::max( rawShadeUvMax[ lane ],
						output.shadeVertex.uv[ lane ] );
				}
				rawShadeUvSeen = true;
			}
			counters.evmVertexCount++;
		}
		if( GS_Environment( "GS_TRACE_EVM_LIGHTING" ) != nullptr ){
			char const *traceModelText = GS_Environment( "GS_TRACE_EVM_MODEL" );
			char const *traceUnitText = GS_Environment( "GS_TRACE_EVM_UNIT" );
			bool const selected =
				( diag.traceEvmFrame == nullptr || ACT_FrameCount == std::strtoul(
					diag.traceEvmFrame, nullptr, 0 ) ) &&
				( traceModelText == nullptr || packet->model_handle == std::strtoul(
					traceModelText, nullptr, 0 ) ) &&
				( traceUnitText == nullptr || packet->unit_index == std::strtoul(
					traceUnitText, nullptr, 0 ) );
			if( selected ){
				std::fprintf( stderr,
					"[evm-raw-lighting] frame=%u model=%u unit=%u packet=%u "
					"normal=(%.5g,%.5g,%.5g)-(%.5g,%.5g,%.5g) "
					"weight=(%.5g,%.5g,%.5g)-(%.5g,%.5g,%.5g) "
					"lit=(%.5g,%.5g,%.5g)-(%.5g,%.5g,%.5g)\n",
					ACT_FrameCount, packet->model_handle, packet->unit_index,
					packet->packet_index,
					rawNormalMin[ 0 ], rawNormalMin[ 1 ], rawNormalMin[ 2 ],
					rawNormalMax[ 0 ], rawNormalMax[ 1 ], rawNormalMax[ 2 ],
					rawLightWeightMin[ 0 ], rawLightWeightMin[ 1 ],
					rawLightWeightMin[ 2 ], rawLightWeightMax[ 0 ],
					rawLightWeightMax[ 1 ], rawLightWeightMax[ 2 ],
					rawLitColorMin[ 0 ], rawLitColorMin[ 1 ], rawLitColorMin[ 2 ],
					rawLitColorMax[ 0 ], rawLitColorMax[ 1 ], rawLitColorMax[ 2 ] );
			}
		}
		if( rawCompareRequested ){
			std::fprintf( stderr,
				"[evm-raw-compare] frame=%u model=%u unit=%u packet=%u "
				"kind=%u param=%u vertices=%u/%u position=%.9g normal=%.9g "
				"uv=%.9g mapped_uv=%.9g joint_mismatch=%u weight_mismatch=%u "
				"unitpal=%02x/%02x/%02x/%02x/%02x/%02x/%02x/%02x "
				"recordpal=%02x/%02x/%02x/%02x/%02x/%02x/%02x/%02x\n",
				ACT_FrameCount, packet->model_handle, packet->unit_index,
				packet->packet_index, packet->packet_kind, packet->packet_param,
				rawCompareDecoded, packet->vertex_count, rawComparePositionMax,
				rawCompareNormalMax, rawCompareUvMax, rawCompareMappedUvMax,
				rawCompareJointMismatch, rawCompareWeightMismatch,
				packet->unit_palette_index[ 0 ], packet->unit_palette_index[ 1 ],
				packet->unit_palette_index[ 2 ], packet->unit_palette_index[ 3 ],
				packet->unit_palette_index[ 4 ], packet->unit_palette_index[ 5 ],
				packet->unit_palette_index[ 6 ], packet->unit_palette_index[ 7 ],
				packet->record_palette_index[ 0 ], packet->record_palette_index[ 1 ],
				packet->record_palette_index[ 2 ], packet->record_palette_index[ 3 ],
				packet->record_palette_index[ 4 ], packet->record_palette_index[ 5 ],
				packet->record_palette_index[ 6 ], packet->record_palette_index[ 7 ] );
		}

		direct.directVertices.clear();
		std::vector<DirectVertex> tex1Vertices;
		std::vector<DirectVertex> shadeVertices;
		if( plan.wantsTex1Pass ) tex1Vertices.reserve( packet->vertex_count * 3u );
		if( plan.wantsShadePass ) shadeVertices.reserve( packet->vertex_count * 3u );
		std::vector<std::uint16_t> control( packet->vertex_count );
		for( unsigned int index = 0; index < packet->vertex_count; index++ ){
			control[ index ] = decoded[ index ].control;
		}
		std::vector<std::uint32_t> triangleIndices;
		GS_NativeBuildEvmTriangleList( control.data(), packet->vertex_count,
			( packet->effective_draw_flags & ( 0x0002u | 0x0004u ) ) != 0u,
			&triangleIndices );
		float rawWorldMin[ 3 ] = {
			std::numeric_limits<float>::infinity(),
			std::numeric_limits<float>::infinity(),
			std::numeric_limits<float>::infinity()
		};
		float rawWorldMax[ 3 ] = {
			-std::numeric_limits<float>::infinity(),
			-std::numeric_limits<float>::infinity(),
			-std::numeric_limits<float>::infinity()
		};
		float rawNdcMin[ 2 ] = {
			std::numeric_limits<float>::infinity(),
			std::numeric_limits<float>::infinity()
		};
		float rawNdcMax[ 2 ] = {
			-std::numeric_limits<float>::infinity(),
			-std::numeric_limits<float>::infinity()
		};
		float rawWeightMin = std::numeric_limits<float>::infinity();
		float rawWeightMax = -std::numeric_limits<float>::infinity();
		float maximumWorldEdge = 0.0F;
		float maximumNdcEdge = 0.0F;
		unsigned int rawValidVertices = 0u;
		for( EvmDecodedVertex const &vertex : decoded ){
			if( !vertex.valid ) continue;
			rawValidVertices++;
			rawWeightMin = std::min( rawWeightMin, vertex.weightSum );
			rawWeightMax = std::max( rawWeightMax, vertex.weightSum );
			for( unsigned int lane = 0; lane < 3u; lane++ ){
				rawWorldMin[ lane ] = std::min( rawWorldMin[ lane ], vertex.world[ lane ] );
				rawWorldMax[ lane ] = std::max( rawWorldMax[ lane ], vertex.world[ lane ] );
			}
			if( vertex.vertex.position[ 3 ] != 0.0F &&
				std::isfinite( vertex.vertex.position[ 3 ] ) ){
				for( unsigned int lane = 0; lane < 2u; lane++ ){
					float const ndc = vertex.vertex.position[ lane ] /
						vertex.vertex.position[ 3 ];
					rawNdcMin[ lane ] = std::min( rawNdcMin[ lane ], ndc );
					rawNdcMax[ lane ] = std::max( rawNdcMax[ lane ], ndc );
				}
			}
		}
		for( std::size_t triangle = 0; triangle + 2u < triangleIndices.size();
			triangle += 3u ){
			unsigned int const first = triangleIndices[ triangle ];
			unsigned int const second = triangleIndices[ triangle + 1u ];
			unsigned int const third = triangleIndices[ triangle + 2u ];
			if( !decoded[ first ].valid || !decoded[ second ].valid ||
				!decoded[ third ].valid ) continue;
			unsigned int const corners[ 3 ] = { first, second, third };
			for( unsigned int edge = 0; edge < 3u; edge++ ){
				EvmDecodedVertex const &a = decoded[ corners[ edge ] ];
				EvmDecodedVertex const &b = decoded[ corners[ ( edge + 1u ) % 3u ] ];
				float worldLengthSquared = 0.0F;
				for( unsigned int lane = 0; lane < 3u; lane++ ){
					float const delta = a.world[ lane ] - b.world[ lane ];
					worldLengthSquared += delta * delta;
				}
				maximumWorldEdge = std::max( maximumWorldEdge,
					std::sqrt( worldLengthSquared ) );
				if( a.vertex.position[ 3 ] != 0.0F && b.vertex.position[ 3 ] != 0.0F ){
					float const dx = a.vertex.position[ 0 ] / a.vertex.position[ 3 ] -
						b.vertex.position[ 0 ] / b.vertex.position[ 3 ];
					float const dy = a.vertex.position[ 1 ] / a.vertex.position[ 3 ] -
						b.vertex.position[ 1 ] / b.vertex.position[ 3 ];
					maximumNdcEdge = std::max( maximumNdcEdge,
						std::sqrt( dx * dx + dy * dy ) );
				}
			}
			if( direct.directVertices.size() + 3u > DirectVertexCapacity ){
				direct.directVertices.clear();
				return RejectEvm( packet, 7 );
			}
			direct.directVertices.push_back( decoded[ first ].vertex );
			direct.directVertices.push_back( decoded[ second ].vertex );
			direct.directVertices.push_back( decoded[ third ].vertex );
			if( plan.wantsTex1Pass ){
				tex1Vertices.push_back( decoded[ first ].tex1Vertex );
				tex1Vertices.push_back( decoded[ second ].tex1Vertex );
				tex1Vertices.push_back( decoded[ third ].tex1Vertex );
			}
			if( plan.wantsShadePass ){
				shadeVertices.push_back( decoded[ first ].shadeVertex );
				shadeVertices.push_back( decoded[ second ].shadeVertex );
				shadeVertices.push_back( decoded[ third ].shadeVertex );
			}
		}
		if( diag.traceEvmEnabled &&
			( diag.traceEvmFrame == nullptr || ACT_FrameCount == std::strtoul(
				diag.traceEvmFrame, nullptr, 0 ) ) ){
			char const *traceModelText = GS_Environment( "GS_TRACE_EVM_MODEL" );
			char const *traceUnitText = GS_Environment( "GS_TRACE_EVM_UNIT" );
			bool const selected =
				( traceModelText == nullptr || packet->model_handle ==
					std::strtoul( traceModelText, nullptr, 0 ) ) &&
				( traceUnitText == nullptr || packet->unit_index ==
					std::strtoul( traceUnitText, nullptr, 0 ) );
			if( selected ){
				GS_NATIVE_TEXTURE_INFO baseInfo{};
				GS_NativeTextureCopyInfo( texture.texture_handle, &baseInfo );
				std::fprintf( stderr,
					"[evm-raw-geometry] frame=%u model=%u unit=%u packet=%u "
					"texture=%08x active=%x vertices=%u/%u triangles=%zu "
					"world=(%.6g,%.6g,%.6g)-(%.6g,%.6g,%.6g) "
					"ndc=(%.6g,%.6g)-(%.6g,%.6g) weight=%.6g..%.6g "
					"edge_world=%.6g edge_ndc=%.6g "
					"base_uv=(%.6g,%.6g)-(%.6g,%.6g) "
					"shade_uv=(%.6g,%.6g)-(%.6g,%.6g) "
					"alpha=%016llx test=%016llx\n",
					ACT_FrameCount, packet->model_handle, packet->unit_index,
					packet->packet_index, baseInfo.texture_id, plan.activeTextureMask,
					rawValidVertices, packet->vertex_count, triangleIndices.size() / 3u,
					rawWorldMin[ 0 ], rawWorldMin[ 1 ], rawWorldMin[ 2 ],
					rawWorldMax[ 0 ], rawWorldMax[ 1 ], rawWorldMax[ 2 ],
					rawNdcMin[ 0 ], rawNdcMin[ 1 ], rawNdcMax[ 0 ], rawNdcMax[ 1 ],
					rawWeightMin, rawWeightMax, maximumWorldEdge, maximumNdcEdge,
					rawBaseUvMin[ 0 ], rawBaseUvMin[ 1 ],
					rawBaseUvMax[ 0 ], rawBaseUvMax[ 1 ],
					rawShadeUvSeen ? rawShadeUvMin[ 0 ] : 0.0F,
					rawShadeUvSeen ? rawShadeUvMin[ 1 ] : 0.0F,
					rawShadeUvSeen ? rawShadeUvMax[ 0 ] : 0.0F,
					rawShadeUvSeen ? rawShadeUvMax[ 1 ] : 0.0F,
					texture.state.blend.value, gsState.frameTestValue );
			}
		}
		if( direct.directVertices.empty() ){
			counters.evmRenderAcceptedCount++;
			return true;
		}
		counters.evmTriangleCount += direct.directVertices.size() / 3u;
		std::vector<DirectVertex> const baseVertices = direct.directVertices;
			auto drawPass = [&]( GS_NATIVE_MDB_TEXTURE const &passTexture,
				unsigned long long passTex0, bool shadePass ){
			bool const diagnosticShade = shadePass &&
				( diag.evmUvDiagnostic || diag.rawEvmTextureDiagnostic );
			bool const passTexturesEnabled = plan.evmTexturesEnabled &&
				!( shadePass && diag.evmUvDiagnostic );
			gsState.gsRegisters[ GS_NATIVE_GS_PRIM ] =
				GS_NATIVE_PRIM_TYPE_TRIANGLE | GS_NATIVE_PRIM_GOURAUD |
				GS_NATIVE_PRIM_FOG | GS_NATIVE_PRIM_UV_COORDINATES |
				( passTexturesEnabled ? GS_NATIVE_PRIM_TEXTURED |
					GS_NATIVE_PRIM_BLEND : 0u );
			gsState.gsRegisters[ GS_NATIVE_GS_TEX0_1 ] = passTex0;
			gsState.gsRegisters[ GS_NATIVE_GS_TEX1_1 ] = passTexture.state.sampling.value;
			gsState.gsRegisters[ GS_NATIVE_GS_CLAMP_1 ] = passTexture.state.wrap.value;
			gsState.gsRegisters[ GS_NATIVE_GS_ALPHA_1 ] = passTexture.state.blend.value;
			gsState.gsRegisters[ GS_NATIVE_GS_TEST_1 ] = gsState.frameTestValue;
			bool const cullCounterClockwise =
				( packet->effective_draw_flags & ( 0x0002u | 0x0004u ) ) != 0u;
			return DrawDirectVertices( true,
				passTexturesEnabled ? passTexture.texture_handle : 0u, true,
				true, true, cullCounterClockwise, !diagnosticShade, plan.evmFogParameters,
				gsState.frameFogColor, plan.evmScanMask );
		};
		for( unsigned int passIndex = 0; passIndex < plan.evmPassCount; passIndex++ ){
			if( plan.evmPasses[ passIndex ] == GS_NATIVE_EVM_PASS_BASE && plan.wantsBasePass ){
				direct.directVertices = baseVertices;
				if( !drawPass( texture, tex0, false ) ) return RejectEvm( packet, 7 );
				counters.evmFirstPassCount++;
				if( plan.smapOwner != nullptr ) plan.smapOwner->baseAcceptedCount++;
			}
			if( plan.evmPasses[ passIndex ] == GS_NATIVE_EVM_PASS_TEX1 && plan.wantsTex1Pass ){
				direct.directVertices = std::move( tex1Vertices );
				if( !drawPass( tex1Texture, tex1Tex0, false ) ) return RejectEvm( packet, 7 );
				counters.evmTex1PassCount++;
			}
			if( plan.evmPasses[ passIndex ] == GS_NATIVE_EVM_PASS_SHADE && plan.wantsShadePass ){
				direct.directVertices = std::move( shadeVertices );
				if( !drawPass( shadeTexture, shadeTex0, true ) ) return RejectEvm( packet, 7 );
				counters.evmShadePassCount++;
				if( plan.smapOwner != nullptr ) plan.smapOwner->shadeAcceptedCount++;
			}
		}
		counters.evmStreamByteCount += streamBytes;
		if( !plan.wantsTex1Pass && !plan.wantsShadePass && !plan.smapMaterial &&
			( plan.activeTextureMask & ~1u ) != 0u ){
			return RejectEvm( packet, 5 );
		}
		counters.evmRenderAcceptedCount++;
		return true;
	}
}
