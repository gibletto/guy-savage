cmake_minimum_required(VERSION 3.24)
project(guy_savage VERSION 0.1.0 LANGUAGES C CXX)

if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Use Visual Studio 2022 with the x64 platform (-A x64).")
endif()
find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)

set(GS_GAME_DATA "" CACHE PATH "Directory containing ABC.DAT, MODULE.IPK, STAGE.DAT and VOX.DAT")
set(GS_SDL_SOURCE "" CACHE PATH "Optional SDL3 source directory for offline builds")
set(GS_PACKAGE_DATA "" CACHE PATH "Prepared asset tree to install as data/ beside the executable")
option(GS_ENABLE_DIAGNOSTICS "Enable internal renderer and input diagnostics" OFF)
if(GS_ENABLE_DIAGNOSTICS)
    add_compile_definitions(GS_ENABLE_DIAGNOSTICS=1)
endif()

# GS_GAME_DATA is optional: without it the build uses the committed
# native_sound_tables.h below instead of regenerating one from MODULE.IPK.
if(GS_GAME_DATA)
    foreach(name ABC.DAT MODULE.IPK STAGE.DAT VOX.DAT)
        if(NOT EXISTS "${GS_GAME_DATA}/${name}")
            message(FATAL_ERROR "Missing ${name}. Set GS_GAME_DATA to your extracted game directory.")
        endif()
    endforeach()
endif()

foreach(component AUDIO VIDEO GPU RENDER CAMERA POWER SENSOR DIALOG TRAY TEST_LIBRARY TESTS EXAMPLES INSTALL SHARED)
    set(SDL_${component} OFF CACHE BOOL "" FORCE)
endforeach()
foreach(component STATIC JOYSTICK HAPTIC HIDAPI)
    set(SDL_${component} ON CACHE BOOL "" FORCE)
endforeach()
if(GS_SDL_SOURCE)
    add_subdirectory("${GS_SDL_SOURCE}" "${CMAKE_BINARY_DIR}/_deps/sdl-build" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(SDL3
        URL https://github.com/libsdl-org/SDL/archive/b53f1b06447cfe699e2649afc52a1a54e5f19f71.tar.gz
        URL_HASH SHA256=9dbb5f0a5bd503e0b1749a4f21f16c5d7f5e843a1c0af2c68b3a16e3c3a11f00
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(SDL3)
endif()

get_target_property(sdl_source_directory SDL3-static SOURCE_DIR)
configure_file("${sdl_source_directory}/LICENSE.txt" "${CMAKE_BINARY_DIR}/licenses/SDL.txt" COPYONLY)
configure_file(src/sdk/zlib/zlib.h "${CMAKE_BINARY_DIR}/licenses/zlib.h" COPYONLY)

set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated")

# The renderer compiles its HLSL at runtime, but the sources live in real
# .hlsl files; this turns them into one header of raw string literals so the
# executable still needs no files beside it.
file(GLOB GS_SHADER_SOURCES CONFIGURE_DEPENDS "port/shaders/*.hlsl")
file(GLOB GS_SHADER_INCLUDES CONFIGURE_DEPENDS "port/shaders/*.hlsli")
add_custom_command(
    OUTPUT "${generated}/pc_shader_sources.h"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_shaders.py"
        --output "${generated}/pc_shader_sources.h" ${GS_SHADER_SOURCES}
    DEPENDS tools/embed_shaders.py ${GS_SHADER_SOURCES} ${GS_SHADER_INCLUDES}
    VERBATIM)
add_custom_target(gs_shader_sources DEPENDS "${generated}/pc_shader_sources.h")

if(GS_GAME_DATA)
    add_custom_command(
        OUTPUT "${generated}/native_sound_tables.h"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/prepare_data.py"
            --data-root "${GS_GAME_DATA}" --output "${generated}"
        DEPENDS tools/prepare_data.py tools/generate_native_sound_tables.py
            "${GS_GAME_DATA}/MODULE.IPK"
        VERBATIM)
    add_custom_target(game_data DEPENDS "${generated}/native_sound_tables.h")
    set(gs_sound_tables_include "${generated}")
else()
    # tools/prepare_data.py regenerates this byte-for-byte from a verified
    # MODULE.IPK (see tests/gs_sound_tables_fresh); commit the result when it changes.
    set(gs_sound_tables_include "${CMAKE_CURRENT_SOURCE_DIR}/port/include/generated")
endif()

include(cmake/sources.cmake)
add_library(game OBJECT ${GS_GAME_SOURCES})
set_target_properties(game PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED YES)
target_include_directories(game PRIVATE port/include src/include src/game
    src/system/libgv src/system/libgcl src/system/libmt src/system/libfs
    src/system/libsnd src/system/libhzx src/system/libdg src/system/libeft)
target_compile_definitions(game PRIVATE GS_NATIVE=1 UNICODE _UNICODE
    WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_compile_options(game PRIVATE /W3 /WX /we4191 /we4255 /permissive- /Zc:preprocessor)
foreach(source IN LISTS GS_GAME_SOURCES)
    if(source MATCHES "^src/sdk/zlib/")
        set_source_files_properties("${source}" PROPERTIES COMPILE_DEFINITIONS PS2_EE)
    endif()
endforeach()

add_executable(guy_savage WIN32 $<TARGET_OBJECTS:game> ${GS_PLATFORM_SOURCES})
add_dependencies(guy_savage gs_shader_sources)
if(TARGET game_data)
    add_dependencies(guy_savage game_data)
endif()
set_target_properties(guy_savage PROPERTIES OUTPUT_NAME "guy-savage"
    LINKER_LANGUAGE CXX CXX_STANDARD 20 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO
    C_STANDARD 11 C_STANDARD_REQUIRED YES)
target_include_directories(guy_savage PRIVATE port/include src/include
    src/game src/system/libgv src/system/libdg src/system/libfs
    src/system/libgcl src/system/libmt "${generated}" "${gs_sound_tables_include}")
target_compile_definitions(guy_savage PRIVATE GS_NATIVE=1
    GS_PC_HAS_SDL3=1 WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_compile_options(guy_savage PRIVATE "$<$<COMPILE_LANGUAGE:C,CXX>:/W3;/WX;/we4191;/we4255>")
target_link_libraries(guy_savage PRIVATE SDL3::SDL3-static d3d11 d3dcompiler dxgi
    user32 winmm shell32 dbghelp legacy_stdio_definitions ole32)
target_link_options(guy_savage PRIVATE /ENTRY:mainCRTStartup
    "/MAP:${CMAKE_CURRENT_BINARY_DIR}/guy-savage.map" /MAPINFO:EXPORTS)

# The install tree is the shipping layout: guy-savage.exe finds its data in
# "data" beside itself, so the same folder runs standalone and as the child
# MGS3 launches.  SDL3 is linked statically and the shaders are compiled from
# a generated header, so the only other runtime files are the MSVC runtime
# DLLs, which are not on a clean Windows install.
install(TARGETS guy_savage RUNTIME DESTINATION .)
install(DIRECTORY "${CMAKE_BINARY_DIR}/licenses" DESTINATION .)
install(FILES NOTICE.md README.md DESTINATION .)
# Not loaded at runtime by default; shipped so GUY_SAVAGE_SHADER_ROOT has
# something to point at, and so a modder can start from the real sources.
install(DIRECTORY port/shaders/ DESTINATION shaders
    FILES_MATCHING PATTERN "*.hlsl" PATTERN "*.hlsli")
set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
include(InstallRequiredSystemLibraries)
if(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
    install(PROGRAMS ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} DESTINATION .)
else()
    message(WARNING "No MSVC runtime DLLs found to install; the packaged game "
        "will need the Visual C++ redistributable on the player's machine.")
endif()

if(GS_PACKAGE_DATA)
    if(NOT EXISTS "${GS_PACKAGE_DATA}/manifest.json")
        message(FATAL_ERROR "GS_PACKAGE_DATA=${GS_PACKAGE_DATA} holds no manifest.json. "
            "Point it at a tree produced by tools/prepare_assets.py.")
    endif()
    install(DIRECTORY "${GS_PACKAGE_DATA}/" DESTINATION data)
endif()

set(CPACK_PACKAGE_NAME "guy-savage")
set(CPACK_PACKAGE_FILE_NAME "guy-savage-${PROJECT_VERSION}-${CMAKE_VS_PLATFORM_NAME}")
set(CPACK_PACKAGE_VENDOR "Guy Savage PC port")
set(CPACK_GENERATOR ZIP)
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
include(CPack)

# Tests are kept out of the published repo; include them when present.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    enable_testing()
    add_subdirectory(tests)
endif()
