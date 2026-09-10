#include "native_gs_framebuffer.h"

#include <cstring>

namespace
{
	constexpr unsigned int Psmz32 = 48;
	constexpr unsigned int Psmz24 = 49;
	constexpr unsigned int Psmz16 = 50;
	constexpr unsigned int Psmz16s = 58;

	bool IsDepthFormat( unsigned int format )
	{
		return format == Psmz32 || format == Psmz24 ||
			format == Psmz16 || format == Psmz16s;
	}

	void SetSample( GS_NATIVE_FRAMEBUFFER_SAMPLE *sample,
		GS_NATIVE_FRAMEBUFFER_SURFACE surface, unsigned int width,
		unsigned int height, unsigned int offsetX = 0,
		unsigned int offsetY = 0 )
	{
		sample->surface = surface;
		sample->logical_width = width;
		sample->logical_height = height;
		sample->texel_offset_x = offsetX;
		sample->texel_offset_y = offsetY;
	}

	void SetTarget( GS_NATIVE_FRAMEBUFFER_TARGET *target,
		GS_NATIVE_FRAMEBUFFER_SURFACE color,
		GS_NATIVE_FRAMEBUFFER_SURFACE depth, unsigned int width,
		unsigned int height )
	{
		target->color = color;
		target->depth = depth;
		target->logical_width = width;
		target->logical_height = height;
	}

	GS_NATIVE_FRAMEBUFFER_SURFACE MainSurface( unsigned int index )
	{
		return index == 0 ? GS_NATIVE_FRAMEBUFFER_MAIN_0 :
			GS_NATIVE_FRAMEBUFFER_MAIN_1;
	}
}

extern "C" GS_NATIVE_TEXTURE_ALPHA GS_NativeFramebufferTextureAlpha(
	GS_NATIVE_FRAMEBUFFER_SURFACE surface, unsigned int texture_alpha )
{
	if( texture_alpha == 0u ) return GS_NATIVE_TEXTURE_ALPHA_NONE;
	switch( surface ){
	case GS_NATIVE_FRAMEBUFFER_MAIN_0:
	case GS_NATIVE_FRAMEBUFFER_MAIN_1:
	case GS_NATIVE_FRAMEBUFFER_TEMP_COLOR:
	case GS_NATIVE_FRAMEBUFFER_FRAME_FEEDBACK:
	case GS_NATIVE_FRAMEBUFFER_FILTER_0:
	case GS_NATIVE_FRAMEBUFFER_FILTER_1:
	case GS_NATIVE_FRAMEBUFFER_SPRITE_WORK:
	case GS_NATIVE_FRAMEBUFFER_CONVERSION:
		return GS_NATIVE_TEXTURE_ALPHA_RENDER_TARGET;
	default:
		return GS_NATIVE_TEXTURE_ALPHA_RAW;
	}
}

extern "C" int GS_NativeFramebufferTargetFromGs( unsigned long long frame,
	unsigned long long zbuf, GS_NATIVE_FRAMEBUFFER_TARGET *target )
{
	if( target == nullptr ) return 0;
	std::memset( target, 0, sizeof( *target ) );
	unsigned int const frameBase = static_cast<unsigned int>( frame & 0x1ffu );
	unsigned int const depthBase = static_cast<unsigned int>( zbuf & 0x1ffu );
	GS_NATIVE_FRAMEBUFFER_SURFACE depth = GS_NATIVE_FRAMEBUFFER_NONE;
	if( depthBase == 0x100u ) depth = GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH;
	else if( depthBase == 0x104u ) depth = GS_NATIVE_FRAMEBUFFER_TEMP_DEPTH;
	else if( depthBase == 0x1c0u ) depth = GS_NATIVE_FRAMEBUFFER_FILTER_DEPTH;

	switch( frameBase ){
	case 0x000u:
		SetTarget( target, GS_NATIVE_FRAMEBUFFER_MAIN_0,
			GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH, 512, 448 );
		break;
	case 0x080u:
		SetTarget( target, GS_NATIVE_FRAMEBUFFER_MAIN_1,
			GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH, 512, 448 );
		break;
	case 0x100u:
		SetTarget( target, GS_NATIVE_FRAMEBUFFER_TEMP_COLOR, depth, 512, 448 );
		break;
	case 0x140u:
		SetTarget( target, GS_NATIVE_FRAMEBUFFER_SPRITE_WORK, depth, 256, 256 );
		break;
	case 0x170u:
		SetTarget( target, GS_NATIVE_FRAMEBUFFER_CONVERSION, depth, 256, 256 );
		break;
	case 0x180u:
		SetTarget( target, GS_NATIVE_FRAMEBUFFER_FRAME_FEEDBACK, depth, 512, 448 );
		break;
	case 0x1c0u:
		SetTarget( target, GS_NATIVE_FRAMEBUFFER_FILTER_0, depth, 256, 224 );
		break;
	case 0x1e0u:
		SetTarget( target, GS_NATIVE_FRAMEBUFFER_FILTER_1, depth, 256, 224 );
		break;
	default:
		return 0;
	}
	return 1;
}

extern "C" int GS_NativeFramebufferTargetFromRenderBuffer( int page,
	unsigned int current_main, GS_NATIVE_FRAMEBUFFER_TARGET *target )
{
	if( target == nullptr || current_main > 1 ) return 0;
	std::memset( target, 0, sizeof( *target ) );
	switch( page ){
	case 0:
		SetTarget( target, MainSurface( current_main ),
			GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH, 512, 448 );
		break;
	case 1:
		SetTarget( target, MainSurface( 1u - current_main ),
			GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH, 512, 448 );
		break;
	case 2:
	case 3:
		SetTarget( target, GS_NATIVE_FRAMEBUFFER_TEMP_COLOR,
			GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH, 512, 448 );
		break;
	case 4:
		SetTarget( target, GS_NATIVE_FRAMEBUFFER_TEMP_COLOR,
			GS_NATIVE_FRAMEBUFFER_TEMP_DEPTH, 512, 448 );
		break;
	default:
		return 0;
	}
	return 1;
}

extern "C" int GS_NativeFramebufferSampleFromFrameTexture( int page,
	unsigned int current_main, GS_NATIVE_FRAMEBUFFER_SAMPLE *sample )
{
	if( sample == nullptr || current_main > 1 ) return 0;
	std::memset( sample, 0, sizeof( *sample ) );
	switch( page ){
	case 0:
	case 0x100:
		SetSample( sample, MainSurface( current_main ), 512, 448 );
		break;
	case 1:
	case 0x101:
		SetSample( sample, MainSurface( 1u - current_main ), 512, 448 );
		break;
	case 2:
	case 3:
	case 0x102:
		SetSample( sample, GS_NATIVE_FRAMEBUFFER_TEMP_COLOR, 512, 448 );
		break;
	case 4:
		SetSample( sample, GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH, 512, 448 );
		break;
	case 5:
		SetSample( sample, GS_NATIVE_FRAMEBUFFER_TEMP_DEPTH, 512, 448 );
		break;
	default:
		return 0;
	}
	return 1;
}

extern "C" int GS_NativeFramebufferSampleFromTex0( unsigned long long tex0,
	GS_NATIVE_FRAMEBUFFER_SAMPLE *sample )
{
	if( sample == nullptr ) return 0;
	std::memset( sample, 0, sizeof( *sample ) );
	unsigned int const base = static_cast<unsigned int>( tex0 & 0x3fffu );
	unsigned int const format = static_cast<unsigned int>( ( tex0 >> 20 ) & 0x3fu );
	switch( base ){
	case 0x0000u:
		SetSample( sample, GS_NATIVE_FRAMEBUFFER_MAIN_0, 512, 448 );
		break;
	case 0x1000u:
		SetSample( sample, GS_NATIVE_FRAMEBUFFER_MAIN_1, 512, 448 );
		break;
	case 0x2000u:
		SetSample( sample, IsDepthFormat( format ) ?
			GS_NATIVE_FRAMEBUFFER_DEFAULT_DEPTH :
			GS_NATIVE_FRAMEBUFFER_TEMP_COLOR, 512, 448 );
		break;
	case 0x2800u:
		SetSample( sample, GS_NATIVE_FRAMEBUFFER_SPRITE_WORK, 256, 256 );
		break;
	case 0x2880u:

		SetSample( sample, GS_NATIVE_FRAMEBUFFER_SPRITE_WORK, 256, 256, 0, 32 );
		break;
	case 0x2e00u:
		SetSample( sample, GS_NATIVE_FRAMEBUFFER_CONVERSION, 256, 256 );
		break;
	case 0x3000u:
		SetSample( sample, GS_NATIVE_FRAMEBUFFER_FRAME_FEEDBACK, 512, 448 );
		break;
	case 0x3800u:
		SetSample( sample, GS_NATIVE_FRAMEBUFFER_FILTER_0, 256, 224 );
		break;
	case 0x3c00u:
		SetSample( sample, GS_NATIVE_FRAMEBUFFER_FILTER_1, 256, 224 );
		break;
	default:
		return 0;
	}
	return 1;
}
