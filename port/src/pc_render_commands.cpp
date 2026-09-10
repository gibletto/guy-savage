/* The frame consumer: acquire a DMA frame, dispatch every render command to its
   family, flush the pending runs at each boundary, release the frame.
 . */

#include "pc_renderer_internal.hpp"

namespace gs::render
{
	bool Renderer::ConsumeNextFrame()
	{
		int bufferIndex = -1;
		GS_NATIVE_RENDER_COMMAND_NODE *command =
			GS_NativeRenderAcquireNextDmaFrame( &bufferIndex );
		if( bufferIndex < 0 ) return false;
		unsigned int const renderFrame = ACT_FrameCount;
		unsigned long long const monoBefore = counters.monoCommandCount;
		unsigned long long const monoRejectedBefore = counters.monoRejectedCount;
		auto const consumeFrameStart = std::chrono::steady_clock::now();

		direct.directVertexUploadCursor = 0;
		direct.primMaterialCaches.clear();
		unsigned long long const modelGeneration = GS_PC_GetModelGeneration();
		if( modelGeneration != meshes.decodedMeshGeneration ){
			meshes.decodedMeshCache.clear();

			for( auto &entry : mdb.mdbGpuMeshCache ) entry.second.Release();
			mdb.mdbGpuMeshCache.clear();
			for( auto &entry : mdb.mdbGpuRangeMeshCache ) entry.second.Release();
			mdb.mdbGpuRangeMeshCache.clear();
			for( auto &entry : evm.evmGpuMeshCache ) entry.second.Release();
			evm.evmGpuMeshCache.clear();
			for( auto &entry : evm.evmGpuRangeMeshCache ) entry.second.Release();
			evm.evmGpuRangeMeshCache.clear();
			meshes.decodedMeshGeneration = modelGeneration;
		}

		targets.currentMainFramebuffer = static_cast<unsigned int>( bufferIndex );
		if( GS_Environment( "GS_TRACE_RENDER_BUFFER" ) != nullptr &&
			( ACT_FrameCount % 30u ) == 0u ){
			std::fprintf( stderr,
				"[render-buffer] frame=%u index=%d used=%d capacity=%d committed=%d failed=%u\n",
				ACT_FrameCount, bufferIndex,
				GS_NativeRenderBufferUsedSize( bufferIndex ),
				GS_NativeRenderBufferCapacity(),
				GS_NativeRenderBufferCommittedSize( bufferIndex ),
				GS_NativeRenderBufferFailedAllocations( bufferIndex ) );
		}
		if( targets.currentMainFramebuffer < counters.mainFramebufferAcquireCount.size() ){
			counters.mainFramebufferAcquireCount[ targets.currentMainFramebuffer ]++;
		}
		GS_NATIVE_FRAMEBUFFER_TARGET mainTarget{};
		if( GS_NativeFramebufferTargetFromRenderBuffer( 0,
			targets.currentMainFramebuffer, &mainTarget ) ){
			BindFramebufferTarget( mainTarget );
		}
		bool const traceCommandOrder =
			GS_Environment( "GS_TRACE_COMMAND_ORDER" ) != nullptr;
		unsigned int const traceCommandFrame = static_cast<unsigned int>(
			std::strtoul( GS_Environment( "GS_TRACE_COMMAND_FRAME" ) != nullptr ?
				GS_Environment( "GS_TRACE_COMMAND_FRAME" ) : "60", nullptr, 0 ) );
		bool const traceThisCommandFrame = traceCommandOrder &&
			!counters.commandOrderTraceComplete && ACT_FrameCount >= traceCommandFrame;
		unsigned int previousCommand = std::numeric_limits<unsigned int>::max();
		unsigned int previousCommandRun = 0;
		unsigned int commandTransitions = 0;
		unsigned int commandSurfaceTraces = 0;
		unsigned int const commandSurfaceTraceLimit = static_cast<unsigned int>(
			std::strtoul( GS_Environment(
				"GS_TRACE_COMMAND_SURFACE_LIMIT" ) != nullptr ?
				GS_Environment( "GS_TRACE_COMMAND_SURFACE_LIMIT" ) : "24",
				nullptr, 0 ) );
		unsigned int const commandSurfaceTransitionFrom =
			static_cast<unsigned int>( std::strtoul( GS_Environment(
				"GS_TRACE_COMMAND_TRANSITION_FROM" ) != nullptr ?
				GS_Environment( "GS_TRACE_COMMAND_TRANSITION_FROM" ) : "0",
				nullptr, 0 ) );
		unsigned int const commandSurfaceTransitionTo =
			static_cast<unsigned int>( std::strtoul( GS_Environment(
				"GS_TRACE_COMMAND_TRANSITION_TO" ) != nullptr ?
				GS_Environment( "GS_TRACE_COMMAND_TRANSITION_TO" ) : "512",
				nullptr, 0 ) );
		auto const traceCommandSurface = [&]( unsigned int transition ){
			return transition >= commandSurfaceTransitionFrom &&
				transition <= commandSurfaceTransitionTo &&
				commandSurfaceTraces < commandSurfaceTraceLimit;
		};
		bool const dumpCommandSurfaces = traceThisCommandFrame &&
			GS_Environment( "GS_DUMP_COMMAND_SURFACES" ) != nullptr;
		bool const traceCommandTiming = diag.traceCommandTimingEnabled;
		counters.directVertexUploadCensus = traceCommandTiming ||
			GS_Environment( "GS_TRACE_DIRECT_UPLOAD" ) != nullptr;
		unsigned int commandOrdinal = 0u;
		for( ; command != nullptr; command = command->next ){
			commandOrdinal++;
			bool const primCommandFamily =
				command->id == GS_RCMD_PRIM_INIT_PACKET ||
				command->id == GS_RCMD_PRIM_LOCAL_PARAM ||
				command->id == GS_RCMD_PRIM_RENDER_PACKET;
			if( !primCommandFamily && !direct.pendingPrimDraws.empty() ){
				( void )FlushPendingPrimDraws();
			}

			if( command->id != GS_RCMD_MDB_RENDER &&
				!mdb.pendingMdbRenders.empty() ){
				FlushPendingMdbRenders();
			}

			if( command->id != GS_RCMD_EVM_RENDER &&
				command->id != GS_RCMD_EVM_RENDER_MULTI &&
				!evm.pendingEvmRenders.empty() ){
				FlushPendingEvmRenders();
			}
			if( traceThisCommandFrame &&
				command->id != previousCommand ){
				if( previousCommand != std::numeric_limits<unsigned int>::max() &&
				( commandTransitions < 512u ||
					( commandTransitions >= commandSurfaceTransitionFrom &&
						commandTransitions <= commandSurfaceTransitionTo ) ) ){
					std::fprintf( stderr,
						"[command-order] frame=%u transition=%u id=%u run=%u active=%u/%u\n",
						ACT_FrameCount, commandTransitions, previousCommand,
						previousCommandRun,
						static_cast<unsigned int>( targets.activeFramebuffer.color ),
						static_cast<unsigned int>( targets.activeFramebuffer.depth ) );
					bool const drawingCommand =
						previousCommand == GS_RCMD_PRIM_RENDER_PACKET ||
						previousCommand == GS_RCMD_DMAPACK_AUTO_PACKET ||
						previousCommand == GS_RCMD_DMAPACK_DIRECT ||
						previousCommand == GS_RCMD_MDB_RENDER ||
						previousCommand == GS_RCMD_EVM_RENDER ||
						previousCommand == GS_RCMD_EVM_RENDER_MULTI;
					if( traceCommandSurface( commandTransitions ) &&
						drawingCommand ){
						char label[ 64 ];
						std::snprintf( label, sizeof( label ),
							"transition-%04u-command-%u", commandTransitions,
							previousCommand );
						TraceColorSurface( label,
							ColorFramebuffer( targets.activeFramebuffer.color ) );
						if( dumpCommandSurfaces ){
							DumpColorSurface( label,
								ColorFramebuffer( targets.activeFramebuffer.color ) );
						}
						commandSurfaceTraces++;
					}
				}
				previousCommand = command->id;
				previousCommandRun = 0;
				commandTransitions++;
			}
			previousCommandRun++;
			if( command->id < counters.renderCommandCount.size() ){
				counters.renderCommandCount[ command->id ]++;
			}

			bool consumed = true;
			auto commandStart = std::chrono::steady_clock::time_point{};
			if( traceCommandTiming ) commandStart =
				std::chrono::steady_clock::now();
			frame.activeRenderCommandId = command->id;
			switch( command->id ){
			case GS_RCMD_FRAME_FIRST_PACKET:
				break;
			case GS_RCMD_SET_VIEWPORT:
				SetViewport( reinterpret_cast<GS_NATIVE_SET_VIEWPORT const *>(
					command->data ) );
				break;
			case GS_RCMD_CLEAR_VIEWPORT:
				ClearViewport( reinterpret_cast<GS_NATIVE_CLEAR_VIEWPORT const *>(
					command->data ) );
				break;
			case GS_RCMD_FRAME_INIT_PACKET:
				FrameInit( reinterpret_cast<GS_NATIVE_FRAME_INIT_PACKET const *>(
					command->data ) );
				break;
			case GS_RCMD_PRIM_INIT_PACKET:
				PrimInit( reinterpret_cast<GS_NATIVE_PRIM_INIT_PACKET const *>(
					command->data ) );
				break;
			case GS_RCMD_PRIM_LOCAL_PARAM:
				PrimLocal( reinterpret_cast<GS_NATIVE_PRIM_LOCAL_PARAM const *>(
					command->data ) );
				break;
			case GS_RCMD_PRIM_RENDER_PACKET:
				consumed = PrimRender(
					reinterpret_cast<GS_NATIVE_PRIM_RENDER_PACKET const *>(
						command->data ) );
				break;
			case GS_RCMD_OBJ_INIT_PACKET:
				TraceStaticObjectInit( commandOrdinal );
				ObjectInit( reinterpret_cast<GS_NATIVE_OBJ_INIT_PACKET const *>(
					command->data ) );
				break;
			case GS_RCMD_GUY_STATIC_OBJECT:
				consumed = ConsumeStaticObjectCapture(
					reinterpret_cast<GS_NATIVE_STATIC_OBJECT_COMMAND const *>(
						command->data ), commandOrdinal );
				break;
			case GS_RCMD_MDB_LOCAL_PARAM:
				MdbLocal( reinterpret_cast<GS_NATIVE_MDB_LOCAL_PARAM const *>(
					command->data ) );
				break;
			case GS_RCMD_MDB_WRAP_PACKET:
				MdbWrap( reinterpret_cast<GS_NATIVE_MDB_WRAP_PACKET const *>(
					command->data ) );
				break;
			case GS_RCMD_MDB_RENDER:
				consumed = MdbRender(
					reinterpret_cast<GS_NATIVE_MDB_RENDER const *>(
						command->data ) );
				break;
			case GS_RCMD_EVM_INIT_PACKET:
				EvmInit( reinterpret_cast<GS_NATIVE_EVM_INIT_PACKET const *>(
					command->data ) );
				break;
			case GS_RCMD_EVM_LOCAL_PARAM:
				EvmLocal( reinterpret_cast<GS_NATIVE_EVM_LOCAL_PARAM const *>(
					command->data ) );
				break;
			case GS_RCMD_EVM_RENDER:
				consumed = EvmRender(
					reinterpret_cast<GS_NATIVE_EVM_RENDER const *>(
						command->data ) );
				break;
			case GS_RCMD_EVM_RENDER_MULTI:
				consumed = EvmRender(
					reinterpret_cast<GS_NATIVE_EVM_RENDER const *>(
						command->data ) );
				break;
			case GS_RCMD_POSTFX_MONO:
				consumed = PostFxMono(
					reinterpret_cast<GS_NATIVE_POSTFX_MONO const *>(
						command->data ) );
				break;
			case GS_RCMD_DMAPACK_DIRECT:
				{
					GS_NATIVE_DIRECT_STATS stats{};
					bool sawVertices = false;
					bool drawComplete = false;
					auto const *packet =
						reinterpret_cast<GS_NATIVE_RENDER_DMAPACK const *>(
							command->data );
					auto const *task =
						reinterpret_cast<GS_NATIVE_DMA_TASK_COMMAND const *>(
							packet != nullptr ? packet->dmapack : nullptr );
					TraceStaticObjectRawDma( task, commandOrdinal );
					bool const decoded = DecodeDirectPacket( packet, &stats, true,
						&sawVertices, &drawComplete );
					consumed = decoded && drawComplete;

					bool const typedStaticReplacement = !decoded && task != nullptr &&
						task->producer_id == GS_NATIVE_DMA_PRODUCER_STATIC &&
						task->typed_command_count != 0u &&
						task->conversion_failure_code == 0u;
					if( typedStaticReplacement ) consumed = true;
					if( task != nullptr ){
						if( traceThisCommandFrame ){
							std::fprintf( stderr,
								"[direct-command] frame=%u transition=%u run=%u "
								"producer=%d size=%d owner=%p phase=%u priority=%u "
								"flags=%08x decoded=%u complete=%u tags=%u direct=%u "
								"gif=%u packed=%u reglist=%u image=%u\n",
								ACT_FrameCount, commandTransitions, previousCommandRun,
								task->producer_id, task->dma_size, task->source_owner,
								task->source_phase, task->source_priority,
								task->source_flags, decoded ? 1u : 0u,
								drawComplete ? 1u : 0u, stats.dma_tags,
								stats.direct_packets, stats.gif_packets,
								stats.packed_registers,
								stats.register_list_values, stats.image_qwords );
						}
						unsigned int const producer = task->producer_id >= 0 &&
							static_cast<unsigned int>( task->producer_id ) <
								counters.DmaProducerCount ?
							static_cast<unsigned int>( task->producer_id ) : 0u;
						counters.directProducerTaskCount[ producer ]++;
						if( consumed ) counters.directProducerAcceptedCount[ producer ]++;
						if( typedStaticReplacement ){
							counters.directProducerTypedReplacementCount[ producer ]++;
						}
						if( !decoded && sawVertices ){
							counters.directProducerPartialVertexCount[ producer ]++;
						}
						if( task->dma_size > 0 ){
							counters.directProducerBytes[ producer ] +=
								static_cast<unsigned int>( task->dma_size );
						}
						counters.directProducerVifDirectCount[ producer ] +=
							stats.direct_packets;
						if( !decoded && !typedStaticReplacement &&
							GS_Environment( "GS_TRACE_DMA_CENSUS" ) != nullptr &&
							!counters.directProducerMixedReported[ producer ] ){
							counters.directProducerMixedReported[ producer ] = true;
							std::fprintf( stderr,
								"[dma-mixed] producer=%u size=%d typed=%u conversion=%u owner=%p phase=%u priority=%u flags=%08x offset=%u dma=%08x vif=%02x tags=%u direct=%u\n",
								producer, task->dma_size,
								task->typed_command_count,
								task->conversion_failure_code,
								task->source_owner, task->source_phase,
								task->source_priority, task->source_flags,
								stats.failure_offset,
								stats.failure_dma_id, stats.failure_vif_command,
								stats.dma_tags, stats.direct_packets );
							if( task->dma_ptr != nullptr && task->dma_size >=
								static_cast<int>( stats.failure_offset + 32u ) ){
								auto const *failure = reinterpret_cast<unsigned int const *>(
									static_cast<unsigned char const *>( task->dma_ptr ) +
									stats.failure_offset );
								std::fprintf( stderr,
									"[dma-mixed-data] tag=%08x,%08x,%08x,%08x payload=%08x,%08x,%08x,%08x\n",
									failure[ 0 ], failure[ 1 ], failure[ 2 ], failure[ 3 ],
									failure[ 4 ], failure[ 5 ], failure[ 6 ], failure[ 7 ] );
								unsigned int const qwc = failure[ 0 ] & 0xffffu;
								unsigned int const shown = std::min( qwc, 6u );
								for( unsigned int qword = 1; qword < shown; qword++ ){
									auto const *value = failure + 4u + qword * 4u;
									std::fprintf( stderr,
										"[dma-mixed-data] payload+%u=%08x,%08x,%08x,%08x\n",
										qword, value[ 0 ], value[ 1 ], value[ 2 ], value[ 3 ] );
								}
							}
						}
					}
				}
				break;
			case GS_RCMD_DMAPACK_AUTO_PACKET:
				{
					GS_NATIVE_AUTO_DRAW_STATS stats{};
					auto const *packet =
						reinterpret_cast<GS_NATIVE_RENDER_DMAPACK const *>(
							command->data );
					bool const decoded = DecodeAutoPacket( packet, &stats );
					counters.autoPacketCount++;
					counters.autoDrawCount += stats.draws;
					counters.autoUnsupportedCount += stats.unsupported_commands;
					for( unsigned int opcode = 0; opcode <
						counters.autoOpcodeCount.size(); opcode++ ){
						counters.autoOpcodeCount[ opcode ] += stats.opcode_counts[ opcode ];
					}
					consumed = decoded && stats.unsupported_commands == 0;
					if( !consumed ) counters.autoRejectedPacketCount++;
				}
				break;
			default:
				consumed = false;
				break;
			}
			if( traceCommandTiming &&
				command->id < counters.renderCommandTimeNs.size() ){
				counters.renderCommandTimeNs[ command->id ] +=
					static_cast<unsigned long long>( std::chrono::duration_cast<
						std::chrono::nanoseconds>(
							std::chrono::steady_clock::now() - commandStart ).count() );
				counters.renderCommandTimedCount[ command->id ]++;
			}
			if( traceThisCommandFrame &&
				command->id == GS_RCMD_DMAPACK_DIRECT &&
				traceCommandSurface( commandTransitions ) ){
				char label[ 64 ];
				std::snprintf( label, sizeof( label ),
					"direct-%04u-run-%04u", commandTransitions,
					previousCommandRun );
				TraceColorSurface( label,
					ColorFramebuffer( targets.activeFramebuffer.color ) );
				if( dumpCommandSurfaces ){
					DumpColorSurface( label,
						ColorFramebuffer( targets.activeFramebuffer.color ) );
				}
				commandSurfaceTraces++;
			}
			if( command->id == GS_RCMD_DMAPACK_DIRECT &&
				counters.directDmaTraceCount < 64 &&
				GS_Environment( "GS_TRACE_DMA" ) != nullptr &&
				ACT_FrameCount >= static_cast<unsigned int>( std::strtoul(
					GS_Environment( "GS_TRACE_DMA_AFTER_FRAME" ) != nullptr ?
						GS_Environment( "GS_TRACE_DMA_AFTER_FRAME" ) : "0",
					nullptr, 0 ) ) ){
				auto const *packet = reinterpret_cast<GS_NATIVE_RENDER_DMAPACK const *>(
					command->data );
				auto const *task = reinterpret_cast<GS_NATIVE_DMA_TASK_COMMAND const *>(
					packet != nullptr ? packet->dmapack : nullptr );
				if( task != nullptr ){
					std::fprintf( stderr,
						"[dx11] direct DMA %u producer=%d type=%d size=%d store=%d"
						" data=%p\n", counters.directDmaTraceCount, task->producer_id,
						task->dma_type,
						task->dma_size, task->store_qwc, task->dma_ptr );
					if( task->dma_ptr != nullptr && task->dma_size >= 16 ){
						auto const *words = reinterpret_cast<unsigned int const *>(
							task->dma_ptr );
						std::fprintf( stderr,
							"[dx11] first tag %08x %08x %08x %08x\n",
							words[ 0 ], words[ 1 ], words[ 2 ], words[ 3 ] );
						TraceNormalizedDmaTags( task );
						static unsigned int targetedFullDumpCount = 0;
						char const *fullProducer = GS_Environment(
							"GS_TRACE_DMA_FULL_PRODUCER" );
						unsigned int const fullMatches = GS_Environment(
							"GS_TRACE_DMA_FULL_MATCHES" ) != nullptr ?
							static_cast<unsigned int>( std::strtoul( GS_Environment(
								"GS_TRACE_DMA_FULL_MATCHES" ), nullptr, 0 ) ) : 1u;
						bool const targetFull = targetedFullDumpCount < fullMatches &&
							fullProducer != nullptr && task->producer_id ==
								static_cast<int>( std::strtol( fullProducer, nullptr, 0 ) );
						if( ( counters.directDmaTraceCount == 0 || targetFull ) &&
							GS_Environment( "GS_TRACE_DMA_FULL" ) != nullptr ){
							if( targetFull ) targetedFullDumpCount++;
							int const qwordCount = task->dma_size / 16;
							for( int qword = 0; qword < qwordCount; qword++ ){
								auto const *line = words + qword * 4;
								std::fprintf( stderr,
									"[dx11] dma[%03d] %08x %08x %08x %08x\n",
									qword, line[ 0 ], line[ 1 ], line[ 2 ], line[ 3 ] );
							}
						}
					}
				}
				GS_NATIVE_DIRECT_STATS stats{};
				bool sawVertices = false;
				bool drawComplete = false;
				if( DecodeDirectPacket( packet, &stats, false, &sawVertices,
					&drawComplete ) ){
					std::fprintf( stderr,
						"[dx11] decoded DMA %u tags=%u direct=%u gif=%u"
						" packed=%u reglist=%u image=%u vertices=%u draws=%u\n",
						counters.directDmaTraceCount, stats.dma_tags,
						stats.direct_packets, stats.gif_packets,
						stats.packed_registers,
						stats.register_list_values, stats.image_qwords,
						sawVertices ? 1u : 0u, drawComplete ? 1u : 0u );
				}else{
					std::fprintf( stderr,
						"[dx11] rejected DMA %u outside direct GIF family\n",
						counters.directDmaTraceCount );
				}
				counters.directDmaTraceCount++;
			}
			if( !consumed ) ReportUnsupported( command->id );
		}

		if( !direct.pendingPrimDraws.empty() ) ( void )FlushPendingPrimDraws();
		if( !mdb.pendingMdbRenders.empty() ) FlushPendingMdbRenders();
		if( !evm.pendingEvmRenders.empty() ) FlushPendingEvmRenders();
		if( traceThisCommandFrame &&
			previousCommand != std::numeric_limits<unsigned int>::max() &&
			( commandTransitions <= 512u ||
				( commandTransitions >= commandSurfaceTransitionFrom &&
					commandTransitions <= commandSurfaceTransitionTo ) ) ){
			std::fprintf( stderr,
				"[command-order] frame=%u transition=%u id=%u run=%u active=%u/%u end=1\n",
				ACT_FrameCount, commandTransitions, previousCommand,
				previousCommandRun,
				static_cast<unsigned int>( targets.activeFramebuffer.color ),
				static_cast<unsigned int>( targets.activeFramebuffer.depth ) );
			if( previousCommand == GS_RCMD_DMAPACK_DIRECT ){
				TraceColorSurface( "after-final-command-17",
					ColorFramebuffer( targets.activeFramebuffer.color ) );
				if( dumpCommandSurfaces ){
					DumpColorSurface( "after-final-command-17",
						ColorFramebuffer( targets.activeFramebuffer.color ) );
				}
			}
		}
		if( traceThisCommandFrame ) counters.commandOrderTraceComplete = true;
		TraceMdbState();
		TraceSmapOwners();
		TraceSceneLists();
		TraceAutoState();
		TraceFramebufferState();
		TraceDmaCensus();
		TraceStaticObjectCensus();
		static unsigned long long consumeFrameTimeNs = 0u;
		static unsigned long long consumeFrameTimedCount = 0u;
		if( traceCommandTiming ){
			consumeFrameTimeNs += static_cast<unsigned long long>(
				std::chrono::duration_cast<std::chrono::nanoseconds>(
					std::chrono::steady_clock::now() - consumeFrameStart ).count() );
			consumeFrameTimedCount++;
		}
		if( traceCommandTiming && ACT_FrameCount != 0u &&
			( ACT_FrameCount % 120u ) == 0u ){
			if( consumeFrameTimedCount != 0u ){
				std::fprintf( stderr,
					"[frame-consume-time] frame=%u count=%llu total_ms=%.3f avg_ms=%.3f\n",
					ACT_FrameCount, consumeFrameTimedCount,
					static_cast<double>( consumeFrameTimeNs ) / 1000000.0,
					static_cast<double>( consumeFrameTimeNs ) /
						( 1000000.0 * consumeFrameTimedCount ) );
				consumeFrameTimeNs = 0u;
				consumeFrameTimedCount = 0u;
			}
			if( counters.evmFlushTimedCount != 0u ){
				std::fprintf( stderr,
					"[evm-flush-time] frame=%u count=%llu total_ms=%.3f avg_us=%.3f\n",
					ACT_FrameCount, counters.evmFlushTimedCount,
					static_cast<double>( counters.evmFlushTimeNs ) / 1000000.0,
					static_cast<double>( counters.evmFlushTimeNs ) /
						( 1000.0 * counters.evmFlushTimedCount ) );
				counters.evmFlushTimeNs = 0u;
				counters.evmFlushTimedCount = 0u;
			}
			if( counters.evmGpuProfileCount != 0u ){
				std::fprintf( stderr,
					"[evm-gpu-profile] frame=%u count=%llu "
					"material_ms=%.3f update_ms=%.3f bind_ms=%.3f draw_ms=%.3f "
					"avg_us=%.3f/%.3f/%.3f/%.3f\n", ACT_FrameCount,
					counters.evmGpuProfileCount,
					static_cast<double>( counters.evmGpuMaterialTimeNs ) / 1000000.0,
					static_cast<double>( counters.evmGpuUpdateTimeNs ) / 1000000.0,
					static_cast<double>( counters.evmGpuBindTimeNs ) / 1000000.0,
					static_cast<double>( counters.evmGpuDrawTimeNs ) / 1000000.0,
					static_cast<double>( counters.evmGpuMaterialTimeNs ) /
						( 1000.0 * counters.evmGpuProfileCount ),
					static_cast<double>( counters.evmGpuUpdateTimeNs ) /
						( 1000.0 * counters.evmGpuProfileCount ),
					static_cast<double>( counters.evmGpuBindTimeNs ) /
						( 1000.0 * counters.evmGpuProfileCount ),
					static_cast<double>( counters.evmGpuDrawTimeNs ) /
						( 1000.0 * counters.evmGpuProfileCount ) );
				counters.evmGpuMaterialTimeNs = 0u;
				counters.evmGpuUpdateTimeNs = 0u;
				counters.evmGpuBindTimeNs = 0u;
				counters.evmGpuDrawTimeNs = 0u;
				counters.evmGpuProfileCount = 0u;
			}
			if( counters.mdbFlushTimedCount != 0u ){
				std::fprintf( stderr,
					"[mdb-flush-time] frame=%u count=%llu total_ms=%.3f "
					"avg_us=%.3f ranges=%llu packets=%llu\n",
					ACT_FrameCount, counters.mdbFlushTimedCount,
					static_cast<double>( counters.mdbFlushTimeNs ) / 1000000.0,
					static_cast<double>( counters.mdbFlushTimeNs ) /
						( 1000.0 * counters.mdbFlushTimedCount ), counters.mdbRangeDrawCount,
					counters.mdbRangePacketCount );
				counters.mdbFlushTimeNs = 0u;
				counters.mdbFlushTimedCount = 0u;
				counters.mdbRangeDrawCount = 0u;
				counters.mdbRangePacketCount = 0u;
			}
			if( counters.primProfileCount != 0u ){
				std::fprintf( stderr,
					"[prim-profile] frame=%u count=%llu decode_ms=%.3f "
					"state_ms=%.3f prepare_ms=%.3f avg_us=%.3f/%.3f/%.3f "
					"material_hit=%llu material_miss=%llu owners=%zu\n",
					ACT_FrameCount, counters.primProfileCount,
					static_cast<double>( counters.primDecodeTimeNs ) / 1000000.0,
					static_cast<double>( counters.primStateTimeNs ) / 1000000.0,
					static_cast<double>( counters.primPrepareTimeNs ) / 1000000.0,
					static_cast<double>( counters.primDecodeTimeNs ) /
						( 1000.0 * counters.primProfileCount ),
					static_cast<double>( counters.primStateTimeNs ) /
						( 1000.0 * counters.primProfileCount ),
					static_cast<double>( counters.primPrepareTimeNs ) /
						( 1000.0 * counters.primProfileCount ), counters.primMaterialCacheHitCount,
					counters.primMaterialCacheMissCount, direct.primMaterialCaches.size() );
				counters.primDecodeTimeNs = 0u;
				counters.primStateTimeNs = 0u;
				counters.primPrepareTimeNs = 0u;
				counters.primProfileCount = 0u;
				counters.primMaterialCacheHitCount = 0u;
				counters.primMaterialCacheMissCount = 0u;
			}
			std::fprintf( stderr,
				"[evm-state-cache] frame=%u draw_upload=%llu draw_reuse=%llu "
				"pipeline_bind=%llu pipeline_reuse=%llu\n", ACT_FrameCount,
				counters.evmDrawConstantsUploadCount, counters.evmDrawConstantsReuseCount,
				counters.evmPipelineBindCount, counters.evmPipelineReuseCount );
			counters.evmDrawConstantsUploadCount = 0u;
			counters.evmDrawConstantsReuseCount = 0u;
			counters.evmPipelineBindCount = 0u;
			counters.evmPipelineReuseCount = 0u;
			for( unsigned int id = 0; id < counters.renderCommandTimeNs.size(); id++ ){
				if( counters.renderCommandTimedCount[ id ] == 0u ) continue;
				std::fprintf( stderr,
					"[command-time] frame=%u id=%u count=%llu total_ms=%.3f avg_us=%.3f\n",
					ACT_FrameCount, id, counters.renderCommandTimedCount[ id ],
					static_cast<double>( counters.renderCommandTimeNs[ id ] ) / 1000000.0,
					static_cast<double>( counters.renderCommandTimeNs[ id ] ) /
						( 1000.0 * counters.renderCommandTimedCount[ id ] ) );
				counters.renderCommandTimeNs[ id ] = 0u;
				counters.renderCommandTimedCount[ id ] = 0u;
			}
			for( unsigned int id = 0; counters.directVertexUploadCensus &&
				id < counters.directVertexUploadMapCount.size(); id++ ){
				if( counters.directVertexUploadMapCount[ id ] == 0u ) continue;
				std::fprintf( stderr,
					"[direct-upload] frame=%u id=%u maps=%llu vertices=%llu\n",
					ACT_FrameCount, id, counters.directVertexUploadMapCount[ id ],
					counters.directVertexUploadVertexCount[ id ] );
				counters.directVertexUploadMapCount[ id ] = 0u;
				counters.directVertexUploadVertexCount[ id ] = 0u;
			}
		}
		if( GS_Environment( "GS_TRACE_SCREEN_EFFECTS" ) != nullptr ){
			std::fprintf( stderr, "[screen-frame] frame=%u index=%d "
				"mono=%llu rejected=%llu used=%d committed=%d failed=%u\n",
				renderFrame, bufferIndex, counters.monoCommandCount - monoBefore,
				counters.monoRejectedCount - monoRejectedBefore,
				GS_NativeRenderBufferUsedSize( bufferIndex ),
				GS_NativeRenderBufferCommittedSize( bufferIndex ),
				GS_NativeRenderBufferFailedAllocations( bufferIndex ) );
		}
		GS_NativeRenderReleaseDmaFrame( bufferIndex );
		return true;
	}
}
