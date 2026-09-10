# Notices

No project-wide license is specified. Game data is not included.

## Third-party code in the executable

- zlib: this package contains an altered zlib 1.1.3 subset. Copyright (C) 1995-1998 Jean-loup Gailly and Mark Adler. License: `src/sdk/zlib/zlib.h`, installed as `licenses/zlib.h`.
- SDL3: linked statically, so there is no SDL DLL to ship. Its license is installed as `licenses/SDL.txt`.

## Files a packaged build also contains

- `msvcp140.dll` and `vcruntime140*.dll`: the Microsoft Visual C++ runtime, copied from the installed Visual Studio redistributable by CMake's `InstallRequiredSystemLibraries` and redistributed under Microsoft's redistributable-file terms for that Visual Studio release.
- `shaders/`: this project's own HLSL sources, shipped so `GUY_SAVAGE_SHADER_ROOT` has something to point at. The executable compiles its own embedded copies unless that variable is set.
- `data/`, when the package was built with `-PackageData`: assets produced by `tools/prepare_assets.py` from the original PlayStation 2 release. They are derived from Konami's game data, are not covered by any notice here, and must not be redistributed. Build that package only for yourself, from a copy you own.
