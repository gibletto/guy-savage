#include "native_auto_draw.h"

#include "mgs3_dmapack_abi.h"
#include "native_auto_packet.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace
{
	struct ExecuteContext
	{
		GS_NATIVE_AUTO_DRAW_STATE *state;
		GS_NATIVE_AUTO_DRAW_CALLBACKS const *callbacks;
		void *user;
		GS_NATIVE_AUTO_DRAW_STATS *stats;
		std::vector<GS_NATIVE_AUTO_DRAW_VERTEX> vertices;
	};

	template<class T>
	T const *As( GS_NATIVE_AUTO_COMMAND const *command )
	{
		return reinterpret_cast<T const *>( command->data );
	}

	float DecodeColor( std::uint32_t rgba, unsigned int channel )
	{
		return static_cast<float>( ( rgba >> ( channel * 8 ) ) & 0xffu ) /
			255.0F;
	}

	GS_NATIVE_AUTO_DRAW_VERTEX MakeVertex( ExecuteContext const &context,
		float x, float y, float u, float v, std::uint32_t rgba )
	{
		auto const &state = *context.state;
		GS_NATIVE_AUTO_DRAW_VERTEX result{};
		float const matrixX = state.matrix[ 0 ] * x + state.matrix[ 1 ] * y +
			state.matrix[ 4 ];
		float const matrixY = state.matrix[ 2 ] * x + state.matrix[ 3 ] * y +
			state.matrix[ 5 ];
		float const transformedX = matrixX * state.vertex_scale;
		float const transformedY = matrixY * state.vertex_scale;
		float const viewWidth = state.view_mapping[ 2 ] - state.view_mapping[ 0 ];
		float const viewHeight = state.view_mapping[ 3 ] - state.view_mapping[ 1 ];
		result.x = viewWidth != 0.0F ?
			( transformedX - state.view_mapping[ 0 ] ) * 512.0F / viewWidth :
			transformedX;
		result.y = viewHeight != 0.0F ?
			( transformedY - state.view_mapping[ 1 ] ) * 448.0F / viewHeight :
			transformedY;
		result.z = state.draw_z;
		result.u = u * state.texture_scale;
		result.v = v * state.texture_scale;
		for( unsigned int channel = 0; channel < 4; channel++ ){
			float const base = std::min( 1.0F,
				state.base_color[ channel ] * ( 255.0F / 128.0F ) );
			result.color[ channel ] = DecodeColor( rgba, channel ) * base;
		}
		return result;
	}

	void Emit( ExecuteContext &context )
	{
		if( context.vertices.empty() ) return;
		GS_NATIVE_AUTO_DRAW_BATCH const batch = {
			context.vertices.data(),
			static_cast<unsigned int>( context.vertices.size() ),
			context.state->has_texture,
			context.state->texture_handle,
			context.state->filter_linear,
			context.state->frame_texture_page,
			context.state->clamp,
			context.state->tex0,
			context.state->alpha,
			context.state->test
		};
		if( context.callbacks != nullptr && context.callbacks->draw != nullptr ){
			context.callbacks->draw( context.user, &batch );
		}
		context.stats->draws++;
		context.stats->vertices += batch.vertex_count;
		context.vertices.clear();
	}

	void PushTriangle( ExecuteContext &context,
		GS_NATIVE_AUTO_DRAW_VERTEX const &a,
		GS_NATIVE_AUTO_DRAW_VERTEX const &b,
		GS_NATIVE_AUTO_DRAW_VERTEX const &c )
	{
		context.vertices.push_back( a );
		context.vertices.push_back( b );
		context.vertices.push_back( c );
	}

	void PushQuad( ExecuteContext &context,
		GS_NATIVE_AUTO_DRAW_VERTEX const &a,
		GS_NATIVE_AUTO_DRAW_VERTEX const &b,
		GS_NATIVE_AUTO_DRAW_VERTEX const &c,
		GS_NATIVE_AUTO_DRAW_VERTEX const &d )
	{
		PushTriangle( context, a, b, c );
		PushTriangle( context, a, c, d );
	}

	bool LineOffset( GS_NATIVE_AUTO_DRAW_STATE const &state,
		float x0, float y0, float x1, float y1, float &offsetX, float &offsetY )
	{
		float const viewWidth = std::max( 1.0F, state.viewport_width );
		float const viewHeight = std::max( 1.0F, state.viewport_height );
		float const dx = ( x1 - x0 ) * viewWidth / 512.0F;
		float const dy = ( y1 - y0 ) * viewHeight / 448.0F;
		float const lengthSquared = dx * dx + dy * dy;
		if( lengthSquared <= 0.0001F ) return false;
		float const inverseLength = 1.0F / std::sqrt( lengthSquared );
		float const lineWidth = std::max( 1.0F,
			std::floor( std::max( 1.0F, state.surface_height ) / 360.0F + 0.5F ) );
		float const halfWidth = lineWidth * 0.5F;
		offsetX = -dy * inverseLength * halfWidth * 512.0F / viewWidth;
		offsetY = dx * inverseLength * halfWidth * 448.0F / viewHeight;
		return true;
	}

	void PushLine( ExecuteContext &context, float x0, float y0,
		float u0, float v0, std::uint32_t rgba0, float x1, float y1,
		float u1, float v1, std::uint32_t rgba1 )
	{
		float offsetX = 0.0F;
		float offsetY = 0.0F;
		if( !LineOffset( *context.state, x0, y0, x1, y1,
			offsetX, offsetY ) ) return;
		auto const a = MakeVertex( context, x0 + offsetX, y0 + offsetY,
			u0, v0, rgba0 );
		auto const b = MakeVertex( context, x1 + offsetX, y1 + offsetY,
			u1, v1, rgba1 );
		auto const c = MakeVertex( context, x1 - offsetX, y1 - offsetY,
			u1, v1, rgba1 );
		auto const d = MakeVertex( context, x0 - offsetX, y0 - offsetY,
			u0, v0, rgba0 );
		PushQuad( context, a, b, c, d );
	}

	void ExecuteCommand( void *user, GS_NATIVE_AUTO_COMMAND const *command )
	{
		auto &context = *static_cast<ExecuteContext *>( user );
		auto &state = *context.state;
		context.stats->commands++;
		if( command->opcode < 30 ){
			context.stats->opcode_counts[ command->opcode ]++;
		}
		switch( command->opcode ){
		case GS_MGS3_DMAPACK_POINT:
			break;
		case GS_MGS3_DMAPACK_LINE:
			{
				auto const *record = As<GS_MGS3_DMAPACK_LINE_RECORD>( command );
				PushLine( context, record->vertex[ 0 ].x, record->vertex[ 0 ].y,
					0.0F, 0.0F, record->vertex[ 0 ].rgba,
					record->vertex[ 1 ].x, record->vertex[ 1 ].y, 0.0F, 0.0F,
					record->vertex[ 1 ].rgba );
				Emit( context );
			}
			break;
		case GS_MGS3_DMAPACK_TRIANGLE:
			{
				auto const *record = As<GS_MGS3_DMAPACK_TRIANGLE_RECORD>( command );
				for( auto const &vertex : record->vertex ){
					context.vertices.push_back( MakeVertex( context, vertex.x,
						vertex.y, 0.0F, 0.0F, vertex.rgba ) );
				}
				Emit( context );
			}
			break;
		case GS_MGS3_DMAPACK_QUAD:
			{
				auto const *record = As<GS_MGS3_DMAPACK_QUAD_RECORD>( command );
				auto vertex = [&]( unsigned int index ){
					auto const &source = record->vertex[ index ];
					return MakeVertex( context, source.x, source.y, 0.0F, 0.0F,
						source.rgba );
				};
				PushQuad( context, vertex( 0 ), vertex( 1 ), vertex( 2 ), vertex( 3 ) );
				Emit( context );
			}
			break;
		case GS_MGS3_DMAPACK_BOX:
			{
				auto const *record = As<GS_MGS3_DMAPACK_BOX_RECORD>( command );
				PushQuad( context,
					MakeVertex( context, record->x0, record->y0, 0, 0, record->rgba ),
					MakeVertex( context, record->x1, record->y0, 0, 0, record->rgba ),
					MakeVertex( context, record->x1, record->y1, 0, 0, record->rgba ),
					MakeVertex( context, record->x0, record->y1, 0, 0, record->rgba ) );
				Emit( context );
			}
			break;
		case GS_MGS3_DMAPACK_SPRT:
			{
				auto const *record = As<GS_MGS3_DMAPACK_SPRT_RECORD>( command );
				PushQuad( context,
					MakeVertex( context, record->x0, record->y0, record->u0,
						record->v0, record->rgba ),
					MakeVertex( context, record->x1, record->y0, record->u1,
						record->v0, record->rgba ),
					MakeVertex( context, record->x1, record->y1, record->u1,
						record->v1, record->rgba ),
					MakeVertex( context, record->x0, record->y1, record->u0,
						record->v1, record->rgba ) );
				Emit( context );
			}
			break;
		case GS_MGS3_DMAPACK_RSPRT:
			{
				auto const *record = As<GS_MGS3_DMAPACK_RSPRT_RECORD>( command );
				auto const a = MakeVertex( context, record->x0, record->y0,
					record->u0, record->v0, record->rgba );
				auto const b = MakeVertex( context, record->x1, record->y1,
					record->u1, record->v0, record->rgba );
				auto const c = MakeVertex( context, record->x2, record->y2,
					record->u0, record->v1, record->rgba );
				auto const d = MakeVertex( context, record->x3, record->y3,
					record->u1, record->v1, record->rgba );
				PushTriangle( context, a, b, c );
				PushTriangle( context, b, c, d );
				Emit( context );
			}
			break;
		case GS_MGS3_DMAPACK_LINESTRIP:
		case GS_MGS3_DMAPACK_TRIANGLESTRIP:
		case GS_MGS3_DMAPACK_TRIANGLEFAN:
			{
				auto const *header = As<GS_MGS3_DMAPACK_STRIP_RECORD>( command );
				auto const *vertices = reinterpret_cast<GS_MGS3_DMAPACK_VERTEX_RECORD const *>(
					header + 1 );
				if( command->opcode == GS_MGS3_DMAPACK_LINESTRIP ){
					for( std::uint32_t index = 1; index < header->vertexCount; index++ ){
						auto const &a = vertices[ index - 1 ];
						auto const &b = vertices[ index ];
						PushLine( context, a.x, a.y, a.u, a.v, a.rgba,
							b.x, b.y, b.u, b.v, b.rgba );
					}
				}else if( command->opcode == GS_MGS3_DMAPACK_TRIANGLESTRIP ){
					for( std::uint32_t index = 2; index < header->vertexCount; index++ ){
						auto make = [&]( std::uint32_t source ){
							auto const &vertex = vertices[ source ];
							return MakeVertex( context, vertex.x, vertex.y,
								vertex.u, vertex.v, vertex.rgba );
						};

						auto first = make( index - 2 );
						auto second = make( index - 1 );
						auto third = make( index );
						if( ( index & 1u ) != 0u ) std::swap( first, second );
						PushTriangle( context, first, second, third );
					}
				}else if( header->vertexCount >= 3 ){
					for( std::uint32_t index = 2; index < header->vertexCount; index++ ){
						auto make = [&]( std::uint32_t source ){
							auto const &vertex = vertices[ source ];
							return MakeVertex( context, vertex.x, vertex.y,
								vertex.u, vertex.v, vertex.rgba );
						};
						PushTriangle( context, make( 0 ), make( index - 1 ), make( index ) );
					}
				}
				Emit( context );
			}
			break;
		case GS_MGS3_DMAPACK_VIEWPORT:
			{
				auto const *record = As<GS_MGS3_DMAPACK_VIEWPORT_RECORD>( command );
				state.viewport_width = std::max( 1.0F, static_cast<float>(
					record->width ) * state.surface_width / 512.0F );
				state.viewport_height = std::max( 1.0F, static_cast<float>(
					record->height ) * state.surface_height / 448.0F );
				if( context.callbacks != nullptr && context.callbacks->viewport != nullptr ){
					context.callbacks->viewport( context.user, record->x, record->y,
						record->width, record->height );
				}
			}
			break;
		case GS_MGS3_DMAPACK_VIEWMAPPING:
			{
				auto const *record = As<GS_MGS3_DMAPACK_VIEWMAPPING_RECORD>( command );
				state.view_mapping[ 0 ] = record->x0;
				state.view_mapping[ 1 ] = record->y0;
				state.view_mapping[ 2 ] = record->x1;
				state.view_mapping[ 3 ] = record->y1;
			}
			break;
		case GS_MGS3_DMAPACK_COORDINATESCALE:
			{
				auto const *record = As<GS_MGS3_DMAPACK_COORDINATESCALE_RECORD>( command );
				state.vertex_scale = record->vertexScale;
				state.texture_scale = record->textureScale;
			}
			break;
		case GS_MGS3_DMAPACK_LOADTEXTURE:
			break;
		case GS_MGS3_DMAPACK_LOADIMAGE:
			{
				GS_NATIVE_AUTO_IMAGE_INFO image{};
				if( GS_NativeDecodeAutoImage( command, &image ) &&
					context.callbacks != nullptr && context.callbacks->image != nullptr ){
					GS_NATIVE_AUTO_DRAW_IMAGE const drawImage = {
						image.width, image.height, image.vram_address_64,
						image.vram_width_64, image.format, image.data,
						image.data_size
					};
					context.callbacks->image( context.user, &drawImage );
				}else{
					context.stats->unsupported_commands++;
				}
			}
			break;
		case GS_MGS3_DMAPACK_RENDERBUFFER:
			if( context.callbacks != nullptr &&
				context.callbacks->render_buffer != nullptr ){
				context.callbacks->render_buffer( context.user,
					static_cast<int>( As<GS_MGS3_DMAPACK_WORD_RECORD>(
						command )->value ) );
			}else{
				context.stats->unsupported_commands++;
			}
			break;
		case GS_MGS3_DMAPACK_DRAWZ:
			state.draw_z = As<GS_MGS3_DMAPACK_FLOAT_RECORD>( command )->value;
			break;
		case GS_MGS3_DMAPACK_TEXTURE:
			{
				GS_NATIVE_AUTO_TEXTURE_INFO texture{};
				if( GS_NativeDecodeAutoTexture(
					reinterpret_cast<GS_NATIVE_AUTO_TEXTURE_COMMAND const *>(
						command->data ), &texture ) ){
					state.has_texture = 1;
					state.texture_handle = texture.texture_handle;
					state.frame_texture_page = -1;
					state.clamp = texture.clamp;
					state.tex0 = texture.tex0;
					state.alpha = texture.alpha;
					state.filter_linear = 1;
				}else{
					state.has_texture = 0;
					state.texture_handle = 0;
					state.frame_texture_page = -1;
				}
			}
			break;
		case GS_MGS3_DMAPACK_ALPHA:
			{
				auto const *record = As<GS_MGS3_DMAPACK_ALPHA_RECORD>( command );
				state.alpha = static_cast<unsigned long long>( record->alphaLow ) |
					( static_cast<unsigned long long>( record->alphaHigh ) << 32 );
			}
			break;
		case GS_MGS3_DMAPACK_ORIGINMATRIX:
			{
				auto const *record = As<GS_MGS3_DMAPACK_ORIGINMATRIX_RECORD>( command );
				float const angle = static_cast<float>( static_cast<std::int16_t>(
					record->rotation ) ) * 3.14159265358979323846F / 2048.0F;
				float const scale = static_cast<float>( record->scale ) / 256.0F;
				state.matrix[ 0 ] = std::cos( angle ) * scale;
				state.matrix[ 1 ] = std::sin( angle ) * scale;
				state.matrix[ 2 ] = -std::sin( angle ) * scale;
				state.matrix[ 3 ] = std::cos( angle ) * scale;
				state.matrix[ 4 ] = record->x;
				state.matrix[ 5 ] = record->y;
			}
			break;
		case GS_MGS3_DMAPACK_BASECOLOR:
			{
				std::uint32_t const rgba = As<GS_MGS3_DMAPACK_WORD_RECORD>( command )->value;
				for( unsigned int channel = 0; channel < 4; channel++ ){
					state.base_color[ channel ] = DecodeColor( rgba, channel );
				}
			}
			break;
		case GS_MGS3_DMAPACK_FRAMETEXTURE:
			{
				GS_NATIVE_AUTO_PRESET_INFO preset{};
				if( GS_NativeDecodeAutoPreset(
					reinterpret_cast<GS_NATIVE_AUTO_PRESET_COMMAND const *>(
						command->data ), &preset ) ){
					state.has_texture = preset.tex0 != 0 ? 1u : 0u;
					state.texture_handle = 0;
					state.frame_texture_page = preset.mode;
					state.clamp = preset.clamp;
					state.tex0 = preset.tex0;
					state.alpha = preset.alpha;
					state.filter_linear = 1;
				}else{
					context.stats->unsupported_commands++;
				}
			}
			break;
		case GS_MGS3_DMAPACK_TEST:
			state.test = As<GS_MGS3_DMAPACK_WORD_RECORD>( command )->value;
			break;
		case GS_MGS3_DMAPACK_OFFSET:
			{
				auto const *record = As<GS_MGS3_DMAPACK_OFFSET_RECORD>( command );
				if( record->x != 0 || record->y != 0 ){
					context.stats->unsupported_commands++;
				}
			}
			break;
		case GS_MGS3_DMAPACK_FILTER:
			state.filter_linear = As<GS_MGS3_DMAPACK_WORD_RECORD>( command )->value != 0;
			break;
		case GS_MGS3_DMAPACK_ANTIALIAS:
			break;
		default:
			context.stats->unsupported_commands++;
			break;
		}
	}
}

extern "C" void GS_NativeAutoDrawInitState(
	GS_NATIVE_AUTO_DRAW_STATE *state )
{
	if( state == nullptr ) return;
	std::memset( state, 0, sizeof( *state ) );
	state->vertex_scale = 1.0F;
	state->texture_scale = 1.0F / 16.0F;
	state->matrix[ 0 ] = 1.0F;
	state->matrix[ 3 ] = 1.0F;
	state->view_mapping[ 2 ] = 512.0F;
	state->view_mapping[ 3 ] = 448.0F;
	for( float &channel : state->base_color ) channel = 1.0F;
	state->surface_width = 512.0F;
	state->surface_height = 448.0F;
	state->viewport_width = 512.0F;
	state->viewport_height = 448.0F;
	state->draw_z = 1.0F;
	state->filter_linear = 1;
	state->frame_texture_page = -1;
}

extern "C" int GS_NativeExecuteAutoDraw( void const *data, int size,
	GS_NATIVE_AUTO_DRAW_STATE *state,
	GS_NATIVE_AUTO_DRAW_CALLBACKS const *callbacks, void *user,
	GS_NATIVE_AUTO_DRAW_STATS *stats )
{
	if( state == nullptr ) return 0;
	GS_NATIVE_AUTO_DRAW_STATS localStats{};
	GS_NATIVE_AUTO_DRAW_STATS *destination = stats != nullptr ? stats : &localStats;
	std::memset( destination, 0, sizeof( *destination ) );
	state->has_texture = 0;
	state->texture_handle = 0;
	state->frame_texture_page = -1;
	state->draw_z = 1.0F;
	ExecuteContext context{ state, callbacks, user, destination, {} };
	GS_NATIVE_AUTO_CALLBACKS const decodeCallbacks = { ExecuteCommand };
	return GS_NativeDecodeAutoPacket( data, size, &decodeCallbacks, &context,
		nullptr );
}
