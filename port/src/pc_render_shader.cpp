#include "pc_render_shader.hpp"

#include "native_filter_depth_shader.h"
#include "native_gs_color_shader.h"
#include "pc_runtime.h"
#include "pc_shader_sources.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include <windows.h>
#include <d3dcompiler.h>

namespace
{
	/* The GS colour and filter-depth helpers are shared with the native
	   decoders, so they live in headers the tests also compile, not in the
	   .hlsl files.  Only the three GS programs use them. */
	constexpr char const GsHelperSource[] =
		GS_NATIVE_GS_COLOR_SHADER GS_NATIVE_FILTER_DEPTH_SHADER;

	struct ProgramFile
	{
		char const *name;
		char const *source;
		bool gsHelpers;
	};

	ProgramFile Describe( gs::render::ShaderProgram program )
	{
		using gs::render::ShaderProgram;
		switch( program ){
		case ShaderProgram::Evm:
			return { "gs_evm.hlsl", gs::render::GsEvmShaderSource, true };
		case ShaderProgram::Mdb:
			return { "gs_mdb.hlsl", gs::render::GsMdbShaderSource, true };
		case ShaderProgram::Mono:
			return { "gs_mono.hlsl", gs::render::GsMonoShaderSource, false };
		case ShaderProgram::Direct:
		default:
			return { "gs_direct.hlsl", gs::render::GsDirectShaderSource, true };
		}
	}

	/* D3DCompile has no include handler here, so the one #include form the
	   shaders use is resolved the same way tools/embed_shaders.py does. */
	bool ReadOverride( std::filesystem::path const &root, char const *name,
		unsigned int depth, std::string &output )
	{
		if( depth > 4u ) return false;
		std::ifstream file( root / name );
		if( !file ) return false;
		std::string line;
		while( std::getline( file, line ) ){
			std::size_t const quote = line.find( "#include \"" );
			if( quote != std::string::npos ){
				std::size_t const start = quote + 10u;
				std::size_t const end = line.find( '"', start );
				if( end == std::string::npos ) return false;
				if( !ReadOverride( root, line.substr( start,
					end - start ).c_str(), depth + 1u, output ) ) return false;
				continue;
			}
			output += line;
			output += '\n';
		}
		return true;
	}
}

namespace gs::render
{
	bool CompileShader( ShaderProgram program, char const *entry,
		char const *profile, ID3DBlob **blob )
	{
		if( entry == nullptr || profile == nullptr || blob == nullptr ) return false;
		*blob = nullptr;
		ProgramFile const file = Describe( program );

		std::string source;
		if( file.gsHelpers ) source = GsHelperSource;
		/* GUY_SAVAGE_SHADER_ROOT is the shipping name: GS_SHADER_ROOT survives
		   for the harness, but the environment filter drops it in a build
		   without diagnostics, which is the build a modder is given. */
		wchar_t const *root = GS_EnvironmentWide( L"GUY_SAVAGE_SHADER_ROOT" );
		if( root == nullptr ) root = GS_EnvironmentWide( L"GS_SHADER_ROOT" );
		bool overridden = false;
		if( root != nullptr ){
			std::string text;
			if( ReadOverride( root, file.name, 0u, text ) ){
				source += text;
				overridden = true;
				std::fprintf( stderr, "[shader] %s read from the shader root\n",
					file.name );
			}
		}
		if( !overridden ) source += file.source;

		ID3DBlob *errors = nullptr;
		HRESULT const result = D3DCompile( source.data(), source.size(),
			file.name, nullptr, nullptr, entry, profile,
			D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, blob, &errors );
		if( errors != nullptr ){
			if( FAILED( result ) ){
				std::fprintf( stderr, "[shader] %s %s failed:\n", file.name,
					entry );
				std::fwrite( errors->GetBufferPointer(), 1,
					errors->GetBufferSize(), stderr );
			}
			errors->Release();
		}else if( FAILED( result ) ){
			std::fprintf( stderr, "[shader] %s %s failed: %08X\n", file.name,
				entry, static_cast<unsigned int>( result ) );
		}
		if( FAILED( result ) ){
			if( *blob != nullptr ){
				( *blob )->Release();
				*blob = nullptr;
			}
			return false;
		}
		return true;
	}
}
