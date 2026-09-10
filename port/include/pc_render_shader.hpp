#pragma once

#include <d3dcommon.h>

namespace gs::render
{
	/* The five HLSL programs, each one file under port/shaders. */
	enum class ShaderProgram
	{
		Direct,	/* immediate GS geometry: VSMain, PSMain */
		Evm,	/* skinned models: EvmVSMain, EvmPSMain */
		Mdb,	/* fixed models: MdbVSMain */
		Mono	/* the mono post effect: PSMono */
	};

	/* Compiles one entry point out of a program, reporting compiler errors on
	   stderr.  Sources are embedded at build time by tools/embed_shaders.py;
	   in a diagnostics build GS_SHADER_ROOT points the loader at a directory
	   of .hlsl files instead, so a shader can be edited without a rebuild. */
	bool CompileShader( ShaderProgram program, char const *entry,
		char const *profile, ID3DBlob **blob );
}
