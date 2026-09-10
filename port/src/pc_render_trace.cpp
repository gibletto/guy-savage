/* Opt-in diagnostics: counters, per-frame summaries, packet traces and
   surface dumps.  GS_Environment answers NULL for every GS_* name unless the
   build defines GS_ENABLE_DIAGNOSTICS, so none of this runs when shipping. */

#include "pc_renderer_internal.hpp"

namespace gs::render
{
	void Renderer::TraceColorSurface( char const *label,
		FramebufferResource const *surface )
	{
		if( surface == nullptr || surface->texture == nullptr ) return;

		D3D11_TEXTURE2D_DESC description{};
		surface->texture->GetDesc( &description );
		description.Usage = D3D11_USAGE_STAGING;
		description.BindFlags = 0;
		description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		description.MiscFlags = 0;
		ID3D11Texture2D *staging = nullptr;
		if( FAILED( dev.device->CreateTexture2D( &description, nullptr,
			&staging ) ) ) return;

		dev.context->CopyResource( staging, surface->texture );
		D3D11_MAPPED_SUBRESOURCE mapped{};
		if( SUCCEEDED( dev.context->Map( staging, 0, D3D11_MAP_READ, 0,
			&mapped ) ) ){
			std::array<unsigned int, 4> minimum{ 255, 255, 255, 255 };
			std::array<unsigned int, 4> maximum{};
			std::array<unsigned long long, 4> total{};
			unsigned long long nonBlack = 0;
			unsigned long long nonWhite = 0;
			std::array<unsigned int, 4> reference{};
			unsigned long long differentFromReference = 0;
			for( unsigned int y = 0; y < description.Height; y++ ){
				auto const *row = static_cast<unsigned char const *>(
					mapped.pData ) + static_cast<std::size_t>( y ) *
					mapped.RowPitch;
				for( unsigned int x = 0; x < description.Width; x++ ){
					auto const *pixel = row + x * 4u;
					if( x == 0u && y == 0u ){
						for( unsigned int lane = 0; lane < 4; lane++ )
							reference[ lane ] = pixel[ lane ];
					}else if( pixel[ 0 ] != reference[ 0 ] ||
						pixel[ 1 ] != reference[ 1 ] ||
						pixel[ 2 ] != reference[ 2 ] ||
						pixel[ 3 ] != reference[ 3 ] ){
						differentFromReference++;
					}
					for( unsigned int lane = 0; lane < 4; lane++ ){
						minimum[ lane ] = std::min( minimum[ lane ],
							static_cast<unsigned int>( pixel[ lane ] ) );
						maximum[ lane ] = std::max( maximum[ lane ],
							static_cast<unsigned int>( pixel[ lane ] ) );
						total[ lane ] += pixel[ lane ];
					}
					if( pixel[ 0 ] != 0 || pixel[ 1 ] != 0 ||
						pixel[ 2 ] != 0 ) nonBlack++;
					if( pixel[ 0 ] != 255 || pixel[ 1 ] != 255 ||
						pixel[ 2 ] != 255 ) nonWhite++;
				}
			}
			unsigned long long const pixels =
				static_cast<unsigned long long>( description.Width ) *
				description.Height;
			std::fprintf( stderr,
				"[surface] frame=%u %s size=%ux%u "
				"min=%u,%u,%u,%u max=%u,%u,%u,%u "
				"avg=%.2f,%.2f,%.2f,%.2f nonblack=%llu nonwhite=%llu "
				"reference=%u,%u,%u,%u different=%llu\n",
				ACT_FrameCount, label, description.Width,
				description.Height, minimum[ 0 ], minimum[ 1 ],
				minimum[ 2 ], minimum[ 3 ], maximum[ 0 ], maximum[ 1 ],
				maximum[ 2 ], maximum[ 3 ],
				static_cast<double>( total[ 0 ] ) / pixels,
				static_cast<double>( total[ 1 ] ) / pixels,
				static_cast<double>( total[ 2 ] ) / pixels,
				static_cast<double>( total[ 3 ] ) / pixels,
				nonBlack, nonWhite, reference[ 0 ], reference[ 1 ],
				reference[ 2 ], reference[ 3 ], differentFromReference );
			dev.context->Unmap( staging, 0 );
		}
		staging->Release();
	}

	void Renderer::DumpColorSurface( char const *label,
		FramebufferResource const *surface )
	{
		if( label == nullptr || surface == nullptr ||
			surface->texture == nullptr ) return;

		D3D11_TEXTURE2D_DESC description{};
		surface->texture->GetDesc( &description );
		description.Usage = D3D11_USAGE_STAGING;
		description.BindFlags = 0;
		description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		description.MiscFlags = 0;
		ID3D11Texture2D *staging = nullptr;
		if( FAILED( dev.device->CreateTexture2D( &description, nullptr,
			&staging ) ) ) return;

		dev.context->CopyResource( staging, surface->texture );
		D3D11_MAPPED_SUBRESOURCE mapped{};
		if( SUCCEEDED( dev.context->Map( staging, 0, D3D11_MAP_READ, 0,
			&mapped ) ) ){
			std::filesystem::path root = std::filesystem::path(
				GS_PC_UserDirectory() ) / L"screenshots";
			if( wchar_t const *overrideRoot = GS_EnvironmentWide( L"GS_DUMP_ROOT" ) )
				root = overrideRoot;
			std::error_code error;
			std::filesystem::create_directories( root, error );
			char filename[ 128 ];
			std::snprintf( filename, sizeof( filename ),
				"guy-savage-%s-frame-%06u.bmp", label, ACT_FrameCount );
			std::filesystem::path const path = root / filename;
			FILE *file = _wfopen( path.c_str(), L"wb" );
			if( file != nullptr ){
				unsigned int const pixelBytes = description.Width *
					description.Height * 4u;
				unsigned char header[ 54 ]{};
				auto put16 = [&]( unsigned int offset, unsigned int value ){
					header[ offset ] = static_cast<unsigned char>( value );
					header[ offset + 1u ] = static_cast<unsigned char>( value >> 8 );
				};
				auto put32 = [&]( unsigned int offset, unsigned int value ){
					for( unsigned int byte = 0; byte < 4; byte++ )
						header[ offset + byte ] = static_cast<unsigned char>(
							value >> ( byte * 8u ) );
				};
				header[ 0 ] = 'B';
				header[ 1 ] = 'M';
				put32( 2, 54u + pixelBytes );
				put32( 10, 54u );
				put32( 14, 40u );
				put32( 18, description.Width );
				put32( 22, 0u - description.Height );
				put16( 26, 1u );
				put16( 28, 32u );
				put32( 34, pixelBytes );
				std::fwrite( header, 1, sizeof( header ), file );
				std::vector<unsigned char> row( description.Width * 4u );
				for( unsigned int y = 0; y < description.Height; y++ ){
					auto const *source = static_cast<unsigned char const *>(
						mapped.pData ) + static_cast<std::size_t>( y ) *
						mapped.RowPitch;
					for( unsigned int x = 0; x < description.Width; x++ ){
						row[ x * 4u + 0u ] = source[ x * 4u + 2u ];
						row[ x * 4u + 1u ] = source[ x * 4u + 1u ];
						row[ x * 4u + 2u ] = source[ x * 4u + 0u ];
						row[ x * 4u + 3u ] = source[ x * 4u + 3u ];
					}
					std::fwrite( row.data(), 1, row.size(), file );
				}
				std::fclose( file );
				std::fprintf( stderr,
					"[surface-dump] frame=%u label=%s path=%s\n",
					ACT_FrameCount, label, path.string().c_str() );
			}
			dev.context->Unmap( staging, 0 );
		}
		staging->Release();
	}

	void Renderer::TraceSceneLists()
	{
		if( GS_Environment( "GS_TRACE_SCENE_LISTS" ) == nullptr ) return;

		GS_NativeTraceSceneLists( GS_Environment( "GS_TRACE_SCENE_OWNERS" ) != nullptr );
	}

	void Renderer::ReportUnsupported( unsigned int id )
	{
		if( id <= GS_RCMD_END_DEFAULT_COMMANDS ){
			if( counters.reported[ id ] ) return;
			counters.reported[ id ] = true;
		}else{
			if( counters.reportedUnknown ) return;
			counters.reportedUnknown = true;
		}
		char message[ 160 ];
		std::snprintf( message, sizeof( message ),
			"[dx11] render command %u reached; consumer pending\n", id );
		std::fputs( message, stderr );
		OutputDebugStringA( message );
	}

	EvmSmapOwnerTrace *Renderer::TraceEvmSmapOwner(
		GS_NATIVE_EVM_RENDER const *packet, bool smapMaterial,
		bool wantsBasePass, bool wantsShadePass )
	{
		if( !diag.traceSmapOwnersEnabled || !smapMaterial || packet == nullptr ){
			return nullptr;
		}
		unsigned int const traceFrame = diag.traceSmapOwnerFrame != nullptr ?
			static_cast<unsigned int>( std::strtoul( diag.traceSmapOwnerFrame,
				nullptr, 0 ) ) : ACT_FrameCount;
		if( ACT_FrameCount != traceFrame ) return nullptr;
		if( counters.smapOwnerTraceFrame != ACT_FrameCount ){
			counters.smapOwnerTrace.clear();
			counters.smapOwnerTraceFrame = ACT_FrameCount;
		}
		unsigned long long const key =
			( static_cast<unsigned long long>( packet->model_handle ) << 32u ) |
			( static_cast<unsigned long long>( packet->unit_index & 0xffffu ) << 16u ) |
			static_cast<unsigned long long>( packet->packet_index & 0xffffu );
		auto const inserted = counters.smapOwnerTrace.emplace( key, EvmSmapOwnerTrace{} );
		EvmSmapOwnerTrace &trace = inserted.first->second;
		if( inserted.second ){
			trace.modelHandle = packet->model_handle;
			trace.unitIndex = packet->unit_index;
			trace.packetIndex = packet->packet_index;
			gs::DecodedModel model;
			if( gs::CopyDecodedModel( packet->model_handle, model ) ){
				trace.modelId = model.descriptor.id;
			}
		}
		trace.packetCount++;
		if( wantsBasePass ) trace.basePlannedCount++;
		if( wantsShadePass ) trace.shadePlannedCount++;
		return &trace;
	}

	void Renderer::TraceSmapOwners()
	{
		if( !diag.traceSmapOwnersEnabled || counters.smapOwnerTraceFrame != ACT_FrameCount ){
			return;
		}
		for( auto const &entry : counters.smapOwnerTrace ){
			EvmSmapOwnerTrace const &trace = entry.second;
			std::fprintf( stderr,
				"[smap-owner] frame=%u handle=%u id=%08x unit=%u packet=%u "
				"records=%llu base=%llu/%llu shade=%llu/%llu\n",
				ACT_FrameCount, trace.modelHandle, trace.modelId,
				trace.unitIndex, trace.packetIndex, trace.packetCount,
				trace.baseAcceptedCount, trace.basePlannedCount,
				trace.shadeAcceptedCount, trace.shadePlannedCount );
		}
	}

	void Renderer::TraceMdbState()
	{
		if( ( GS_Environment( "GS_TRACE_MDB" ) == nullptr &&
			!diag.tracePrimEnabled && !diag.traceEvmEnabled ) ||
			ACT_FrameCount == counters.mdbTraceFrame || ( ACT_FrameCount % 120u ) != 0 ){
			return;
		}
		counters.mdbTraceFrame = ACT_FrameCount;
		std::fprintf( stderr,
			"[mdb] frame=%u local=%llu wrap=%llu render=%llu "
			"submitted=%llu triangles=%llu vertices=%llu inside=%llu "
			"screen=(%.1f %.1f)-(%.1f %.1f) "
			"prim=%llu/%llu primverts=%llu primreject=%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu "
			"cmd11=%llu cmd12=%llu cmd13=%llu cmd16=%llu cmd17=%llu cmd30=%llu cmd31=%llu cmd33=%llu "
			"evm=%llu/%llu localreject=%llu matrices=%zu "
			"evmdraw=%llu/%llu firstpass=%llu tex1pass=%llu smappass=%llu evmtri=%llu evmverts=%llu evmbytes=%llu livecolor=%llu evmtex=%llu "
			"evmreject=%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu "
			"cmd53=%llu cmd54=%llu cmd55=%llu cmd56=%llu "
			"reject=%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu "
			"tex=%08x tri=%08x worldT=(%.3f %.3f %.3f) "
			"modelT=(%.3f %.3f %.3f)\n",
			ACT_FrameCount, counters.mdbLocalCount, counters.mdbWrapCount, counters.mdbRenderCount,
			counters.mdbSubmittedCount, counters.mdbTriangleCount, counters.mdbVertexCount,
			counters.mdbViewportVertexCount, counters.mdbMinX, counters.mdbMinY, counters.mdbMaxX, counters.mdbMaxY,
			counters.primRenderCount, counters.primSubmittedCount, counters.primVertexCount,
			counters.primRejectCount[ 0 ], counters.primRejectCount[ 1 ], counters.primRejectCount[ 2 ],
			counters.primRejectCount[ 3 ], counters.primRejectCount[ 4 ], counters.primRejectCount[ 5 ],
			counters.primRejectCount[ 6 ], counters.primRejectCount[ 7 ],
			counters.renderCommandCount[ 11 ], counters.renderCommandCount[ 12 ],
			counters.renderCommandCount[ 13 ], counters.renderCommandCount[ 16 ],
			counters.renderCommandCount[ 17 ],
			counters.renderCommandCount[ 30 ], counters.renderCommandCount[ 31 ],
			counters.renderCommandCount[ 33 ],
			counters.evmInitCount, counters.evmLocalCount, counters.evmLocalRejectCount,
			evm.evmMatrices.size(), counters.evmRenderAcceptedCount, counters.evmRenderCount,
			counters.evmFirstPassCount, counters.evmTex1PassCount, counters.evmShadePassCount,
			counters.evmTriangleCount, counters.evmVertexCount,
			counters.evmStreamByteCount, counters.evmLiveColorPacketCount, counters.evmTextureCount,
			counters.evmRenderRejectCount[ 0 ], counters.evmRenderRejectCount[ 1 ],
			counters.evmRenderRejectCount[ 2 ], counters.evmRenderRejectCount[ 3 ],
			counters.evmRenderRejectCount[ 4 ], counters.evmRenderRejectCount[ 5 ],
			counters.evmRenderRejectCount[ 6 ], counters.evmRenderRejectCount[ 7 ],
			counters.renderCommandCount[ 53 ],
			counters.renderCommandCount[ 54 ], counters.renderCommandCount[ 55 ],
			counters.renderCommandCount[ 56 ],
			counters.mdbRejectCount[ 0 ], counters.mdbRejectCount[ 1 ], counters.mdbRejectCount[ 2 ],
			counters.mdbRejectCount[ 3 ], counters.mdbRejectCount[ 4 ], counters.mdbRejectCount[ 5 ],
			counters.mdbRejectCount[ 6 ], counters.mdbRejectCount[ 7 ],
			mdb.mdbLocalState.primary_tri_id, mdb.mdbLocalState.model_flags,
			mdb.mdbLocalState.world[ 3 ][ 0 ], mdb.mdbLocalState.world[ 3 ][ 1 ],
			mdb.mdbLocalState.world[ 3 ][ 2 ], mdb.mdbLocalState.model[ 3 ][ 0 ],
			mdb.mdbLocalState.model[ 3 ][ 1 ], mdb.mdbLocalState.model[ 3 ][ 2 ] );
	}

	void Renderer::TraceNoSubmissionSummary()
	{
		if( !diag.traceNoSubmissionEnabled ) return;
		std::fprintf( stderr,
			"[no-submit] vblank=%u frame=%u "
			"prim(alpha=%llu clip=%llu topology=%llu other=%llu diagnostic=%llu) "
			"mdb(clip=%llu topology=%llu degenerate=%llu other=%llu)\n",
			dev.hostVblankCount, ACT_FrameCount,
			counters.primNoSubmitCount[ 0 ], counters.primNoSubmitCount[ 1 ],
			counters.primNoSubmitCount[ 2 ], counters.primNoSubmitCount[ 3 ],
			counters.primNoSubmitCount[ 4 ], counters.mdbNoSubmitCount[ 0 ],
			counters.mdbNoSubmitCount[ 1 ], counters.mdbNoSubmitCount[ 2 ],
			counters.mdbNoSubmitCount[ 3 ] );
	}

	void Renderer::TraceAutoState()
	{
		if( GS_Environment( "GS_TRACE_AUTO" ) == nullptr ||
			ACT_FrameCount == counters.autoTraceFrame || ( ACT_FrameCount % 60u ) != 0 ){
			return;
		}
		counters.autoTraceFrame = ACT_FrameCount;
		std::fprintf( stderr,
			"[auto] frame=%u packets=%llu rejected=%llu draws=%llu "
			"unsupported=%llu renderbuffer=%llu frametexture=%llu offset=%llu "
			"texture=%llu image=%llu sprt=%llu rsprt=%llu\n",
			ACT_FrameCount, counters.autoPacketCount, counters.autoRejectedPacketCount,
			counters.autoDrawCount, counters.autoUnsupportedCount,
			counters.autoOpcodeCount[ 15 ], counters.autoOpcodeCount[ 21 ],
			counters.autoOpcodeCount[ 23 ], counters.autoOpcodeCount[ 17 ],
			counters.autoOpcodeCount[ 14 ], counters.autoOpcodeCount[ 5 ],
			counters.autoOpcodeCount[ 6 ] );
		std::fprintf( stderr, "[auto-opcodes] frame=%u", ACT_FrameCount );
		for( unsigned int opcode = 0; opcode < counters.autoOpcodeCount.size(); opcode++ ){
			if( counters.autoOpcodeCount[ opcode ] != 0 ){
				std::fprintf( stderr, " %u=%llu", opcode,
					counters.autoOpcodeCount[ opcode ] );
			}
		}
		std::fputc( '\n', stderr );
	}

	void Renderer::TraceFramebufferState()
	{
		if( GS_Environment( "GS_TRACE_FRAMEBUFFER" ) == nullptr ||
			ACT_FrameCount == counters.framebufferTraceFrame ||
			( ACT_FrameCount % 60u ) != 0 ) return;
		counters.framebufferTraceFrame = ACT_FrameCount;
		std::fprintf( stderr,
			"[framebuffer] frame=%u current=%u acquire=main0:%llu,main1:%llu active=%u/%u "
			"bind=main0:%llu,main1:%llu,temp:%llu,feedback:%llu,filter0:%llu,filter1:%llu,sprite:%llu,convert:%llu "
			"sample=main0:%llu,main1:%llu,temp:%llu,feedback:%llu,filter0:%llu,filter1:%llu,sprite:%llu,convert:%llu,depth:%llu,tempdepth:%llu reject=%llu\n",
			ACT_FrameCount, targets.currentMainFramebuffer,
			counters.mainFramebufferAcquireCount[ 0 ],
			counters.mainFramebufferAcquireCount[ 1 ],
			static_cast<unsigned int>( targets.activeFramebuffer.color ),
			static_cast<unsigned int>( targets.activeFramebuffer.depth ),
			counters.framebufferBindCount[ GS_NATIVE_FRAMEBUFFER_MAIN_0 ],
			counters.framebufferBindCount[ GS_NATIVE_FRAMEBUFFER_MAIN_1 ],
			counters.framebufferBindCount[ GS_NATIVE_FRAMEBUFFER_TEMP_COLOR ],
			counters.framebufferBindCount[ GS_NATIVE_FRAMEBUFFER_FRAME_FEEDBACK ],
			counters.framebufferBindCount[ GS_NATIVE_FRAMEBUFFER_FILTER_0 ],
			counters.framebufferBindCount[ GS_NATIVE_FRAMEBUFFER_FILTER_1 ],
			counters.framebufferBindCount[ GS_NATIVE_FRAMEBUFFER_SPRITE_WORK ],
			counters.framebufferBindCount[ GS_NATIVE_FRAMEBUFFER_CONVERSION ],
			counters.framebufferSampleCount[ GS_NATIVE_FRAMEBUFFER_MAIN_0 ],
			counters.framebufferSampleCount[ GS_NATIVE_FRAMEBUFFER_MAIN_1 ],
			counters.framebufferSampleCount[ GS_NATIVE_FRAMEBUFFER_TEMP_COLOR ],
			counters.framebufferSampleCount[ GS_NATIVE_FRAMEBUFFER_FRAME_FEEDBACK ],
			counters.framebufferSampleCount[ GS_NATIVE_FRAMEBUFFER_FILTER_0 ],
			counters.framebufferSampleCount[ GS_NATIVE_FRAMEBUFFER_FILTER_1 ],
			counters.framebufferSampleCount[ GS_NATIVE_FRAMEBUFFER_SPRITE_WORK ],
			counters.framebufferSampleCount[ GS_NATIVE_FRAMEBUFFER_CONVERSION ],
			counters.framebufferSampleCount[ GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH ],
			counters.framebufferSampleCount[ GS_NATIVE_FRAMEBUFFER_TEMP_DEPTH ],
			counters.framebufferSampleRejectCount );
	}

	void Renderer::TraceDmaCensus()
	{
		if( GS_Environment( "GS_TRACE_DMA_CENSUS" ) == nullptr ||
			ACT_FrameCount == counters.dmaCensusTraceFrame ||
			( ACT_FrameCount % 60u ) != 0 ) return;
		counters.dmaCensusTraceFrame = ACT_FrameCount;
		std::fprintf( stderr,
			"[postfx] frame=%u mono=%llu rejected=%llu command25=%llu\n",
			ACT_FrameCount, counters.monoCommandCount, counters.monoRejectedCount,
			counters.renderCommandCount[ GS_RCMD_POSTFX_MONO ] );
		for( unsigned int producer = 0; producer < counters.DmaProducerCount;
			producer++ ){
			if( counters.directProducerTaskCount[ producer ] == 0 ) continue;
			std::fprintf( stderr,
				"[dma-census] frame=%u producer=%u tasks=%llu accepted=%llu "
				"typed_replacement=%llu mixed=%llu partial_vertices=%llu direct=%llu bytes=%llu\n",
				ACT_FrameCount, producer,
				counters.directProducerTaskCount[ producer ],
				counters.directProducerAcceptedCount[ producer ],
				counters.directProducerTypedReplacementCount[ producer ],
				counters.directProducerTaskCount[ producer ] -
					counters.directProducerAcceptedCount[ producer ],
				counters.directProducerPartialVertexCount[ producer ],
				counters.directProducerVifDirectCount[ producer ],
				counters.directProducerBytes[ producer ] );
		}
	}

	bool Renderer::StaticRuntimeTraceThisFrame() const
	{
		if( GS_Environment( "GS_TRACE_STATIC_RUNTIME" ) == nullptr ){
			return false;
		}
		char const *fromText = GS_Environment(
			"GS_TRACE_STATIC_RUNTIME_FROM" );
		char const *toText = GS_Environment(
			"GS_TRACE_STATIC_RUNTIME_TO" );
		unsigned int const from = fromText != nullptr ?
			static_cast<unsigned int>( std::strtoul( fromText, nullptr, 0 ) ) : 0u;
		unsigned int const to = toText != nullptr ?
			static_cast<unsigned int>( std::strtoul( toText, nullptr, 0 ) ) :
			std::numeric_limits<unsigned int>::max();
		return ACT_FrameCount >= from && ACT_FrameCount <= to;
	}

	unsigned int Renderer::StaticRuntimeTraceLimit() const
	{
		char const *limitText = GS_Environment(
			"GS_TRACE_STATIC_RUNTIME_LIMIT" );
		unsigned int const requested = limitText != nullptr ?
			static_cast<unsigned int>( std::strtoul( limitText, nullptr, 0 ) ) :
			64u;

		return std::min( requested, 512u );
	}

	void Renderer::TraceStaticObjectInit( unsigned int ordinal )
	{
		if( !StaticRuntimeTraceThisFrame() ||
			counters.staticObjectTraceCount >= StaticRuntimeTraceLimit() ) return;
		counters.staticObjectTraceCount++;
		std::fprintf( stderr,
			"[static-host] frame=%u ordinal=%u event=obj-init id=%u\n",
			ACT_FrameCount, ordinal, GS_RCMD_OBJ_INIT_PACKET );
	}

	void Renderer::DumpStaticObjectPayload(
		GS_NATIVE_STATIC_OBJECT_AN_VERTEX_BLOCK_VIEW const &view,
		unsigned int ordinal )
	{
		if( counters.staticObjectPayloadDumped ||
			GS_Environment( "GS_DUMP_STATIC_PAYLOAD" ) == nullptr ) return;
		counters.staticObjectPayloadDumped = true;
		std::fprintf( stderr,
			"[static-payload] frame=%u ordinal=%u flags=%08x vertices=%u "
			"matrices=%u handle=%u packetA/packetB are bounded to one AN object\n",
			ACT_FrameCount, ordinal, view.flags, view.vertex_count,
			view.matrix_count, view.texture_handle );
		for( unsigned int qword = 0u; qword < GS_NATIVE_STATIC_OBJECT_QWORDS;
			qword++ ){
			unsigned int const *words = view.texture_state + qword * 4u;
			std::fprintf( stderr, "[static-payload] packetA[%u]=%08x,%08x,%08x,%08x\n",
				qword, words[ 0 ], words[ 1 ], words[ 2 ], words[ 3 ] );
		}
		for( unsigned int qword = 0u; qword < GS_NATIVE_STATIC_OBJECT_QWORDS;
			qword++ ){
			unsigned int const *words = view.vu_packet + qword * 4u;
			float lanes[ 4 ]{};
			std::memcpy( lanes, words, sizeof( lanes ) );
			std::fprintf( stderr,
				"[static-payload] packetB[%u]=%08x,%08x,%08x,%08x "
				"float=%+.7g,%+.7g,%+.7g,%+.7g\n", qword, words[ 0 ], words[ 1 ],
				words[ 2 ], words[ 3 ], lanes[ 0 ], lanes[ 1 ], lanes[ 2 ], lanes[ 3 ] );
		}
		unsigned int const shown_vertices = std::min( view.vertex_count, 4u );
		auto const *source = static_cast<unsigned int const *>( view.vertices );
		for( unsigned int vertex = 0u; vertex < shown_vertices; vertex++ ){
			unsigned int const *words = source + vertex * 12u;
			float lanes[ 12 ]{};
			std::memcpy( lanes, words, sizeof( lanes ) );
			std::fprintf( stderr,
				"[static-payload] vertex[%u] stq=%+.7g,%+.7g,%+.7g "
				"normal=%+.7g,%+.7g,%+.7g idx3=%08x pos=%+.7g,%+.7g,%+.7g,%+.7g\n",
				vertex, lanes[ 0 ], lanes[ 1 ], lanes[ 2 ], lanes[ 4 ], lanes[ 5 ],
				lanes[ 6 ], words[ 7 ], lanes[ 8 ], lanes[ 9 ], lanes[ 10 ], lanes[ 11 ] );
		}
		unsigned int const shown_matrices = std::min( view.matrix_count, 2u );
		auto const *matrices = static_cast<float const *>( view.matrices );
		for( unsigned int matrix = 0u; matrix < shown_matrices; matrix++ ){
			float const *lanes = matrices + matrix * 16u;
			std::fprintf( stderr,
				"[static-payload] matrix[%u]=[%+.7g,%+.7g,%+.7g,%+.7g] "
				"[%+.7g,%+.7g,%+.7g,%+.7g] [%+.7g,%+.7g,%+.7g,%+.7g] "
				"[%+.7g,%+.7g,%+.7g,%+.7g]\n", matrix, lanes[ 0 ], lanes[ 1 ],
				lanes[ 2 ], lanes[ 3 ], lanes[ 4 ], lanes[ 5 ], lanes[ 6 ], lanes[ 7 ],
				lanes[ 8 ], lanes[ 9 ], lanes[ 10 ], lanes[ 11 ], lanes[ 12 ], lanes[ 13 ],
				lanes[ 14 ], lanes[ 15 ] );
		}
	}

	void Renderer::TraceStaticObjectRawDma(
		GS_NATIVE_DMA_TASK_COMMAND const *task, unsigned int ordinal )
	{
		if( task == nullptr || task->producer_id !=
			GS_NATIVE_DMA_PRODUCER_STATIC || !StaticRuntimeTraceThisFrame() ||
			counters.staticObjectDmaTraceCount >= StaticRuntimeTraceLimit() ) return;
		counters.staticObjectDmaTraceCount++;
		std::fprintf( stderr,
			"[static-host] frame=%u ordinal=%u event=raw-dma id=%u "
			"producer=%d typed=%u conversion=%u bytes=%d\n",
			ACT_FrameCount, ordinal, GS_RCMD_DMAPACK_DIRECT,
			task->producer_id, task->typed_command_count,
			task->conversion_failure_code, task->dma_size );
	}

	void Renderer::TraceStaticObjectCensus()
	{
		if( !StaticRuntimeTraceThisFrame() ||
			ACT_FrameCount != counters.staticObjectLastCaptureFrame ||
			ACT_FrameCount == counters.staticObjectCensusTraceFrame ||
			counters.staticObjectCensusCount >= StaticRuntimeTraceLimit() ||
			( counters.staticObjectValidatedCount == 0u && counters.staticObjectRejectedCount == 0u ) ){
			return;
		}
		counters.staticObjectCensusCount++;
		counters.staticObjectCensusTraceFrame = ACT_FrameCount;
		std::fprintf( stderr,
			"[static-census] frame=%u validated=%llu rejected=%llu "
			"submitted=%llu draw_rejected=%llu triangles=%llu vertices=%llu command80=%llu\n",
			ACT_FrameCount, counters.staticObjectValidatedCount, counters.staticObjectRejectedCount,
			counters.staticObjectSubmittedCount, counters.staticObjectDrawRejectedCount,
			counters.staticObjectTriangleCount, counters.staticObjectVertexCount,
			counters.renderCommandCount[ GS_RCMD_GUY_STATIC_OBJECT ] );
	}

	void Renderer::TraceNormalizedDmaTags(
		GS_NATIVE_DMA_TASK_COMMAND const *task )
	{
		if( task == nullptr || task->dma_ptr == nullptr || task->dma_size < 16 ){
			return;
		}
		auto const *bytes = static_cast<unsigned char const *>( task->dma_ptr );
		int offset = 0;
		for( int tagIndex = 0; tagIndex < 64 && offset + 16 <= task->dma_size;
			tagIndex++ ){
			auto const *words = reinterpret_cast<unsigned int const *>(
				bytes + offset );
			unsigned int const qwc = words[ 0 ] & 0xffffu;
			unsigned int const id = ( words[ 0 ] >> 28 ) & 7u;
			std::fprintf( stderr,
				"[dx11] tag[%02d] offset=%d id=%u qwc=%u"
				" vif0=%08x vif1=%08x\n", tagIndex, offset, id, qwc,
				words[ 2 ], words[ 3 ] );
			offset += 16;
			if( id == 7u ) break;
			if( id != 1u || qwc > static_cast<unsigned int>(
				( task->dma_size - offset ) / 16 ) ) break;
			offset += static_cast<int>( qwc * 16u );
		}
	}
}
