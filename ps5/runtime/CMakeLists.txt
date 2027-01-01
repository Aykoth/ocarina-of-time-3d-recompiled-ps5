cmake_minimum_required(VERSION 3.30)
# PS5 runtime: the neutral TriAevum product runtime over Vulkan/NRI with Mesa
# RADV linked statically. Mirrors ports/macos/runtime; dependencies as in
# cmake/dependencies/switch.cmake and android-vulkan.cmake (pinned sources).
project(TriAevumPs5Runtime LANGUAGES C CXX)
if(NOT TRIAEVUM_PS5)
    message(FATAL_ERROR "Use ps5/cmake/ps5-toolchain.cmake")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(TRIAEVUM_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../upstream" CACHE PATH "")
set(PS5_SDL2_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../build/sdl-install" CACHE PATH "")

set(OOT3D_WHOLE_AOT_PRODUCT_MODE ON CACHE BOOL "" FORCE)
set(OOT3D_DIRECT_AOT_PLUGIN ON CACHE BOOL "" FORCE)
set(OOT3D_ENABLE_VULKAN_RENDERER ON CACHE BOOL "" FORCE)
set(THREE_DS_RECOMP_ENABLE_VULKAN ON CACHE BOOL "" FORCE)
set(THREE_DS_RECOMP_ENABLE_NRI ON CACHE BOOL "" FORCE)
# iMMERSE (MXAO): the module's LICENSE.md gives forks no right to use, modify or
# redistribute it. Turn this on only with Pascal Gilcher's own permission.
option(TRIAEVUM_PS5_IMMERSE_PERMITTED "Pascal Gilcher has permitted MXAO for this fork" OFF)
if(TRIAEVUM_PS5_IMMERSE_PERMITTED)
    message(FATAL_ERROR "MXAO: static linking for PS5 is not written yet (immerse_module_loader.cpp uses dlopen)")
endif()
# DLSS needs NVIDIA hardware. CACAO, SSSR and NIS (open licences) are wanted;
# they come after first boot because their shaders need host DXC.
foreach(_off NRI_UPSCALER_SDKS NRI_NIS DLSS_MODULE CACAO SSSR IMMERSE)
    set(THREE_DS_RECOMP_ENABLE_${_off} OFF CACHE BOOL "" FORCE)
endforeach()
set(THREE_DS_RECOMP_OFFER_EXPERIMENTAL_GI OFF CACHE BOOL "" FORCE)
set(ENABLE_SCRIPTING OFF CACHE BOOL "" FORCE)
set(INCLUDE_MPQ_SUPPORT OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(CMAKE_DISABLE_FIND_PACKAGE_OpenGL ON)
# This libc++ keeps std::stop_token/std::jthread behind the switch, as on macOS.
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fexperimental-library>)
# znver2 has FMA; upstream's x86-64 packages do not, so never fuse a*b+c here.
add_compile_options(-ffp-contract=off)

add_library(SDL2_ps5 STATIC IMPORTED GLOBAL)
set_target_properties(SDL2_ps5 PROPERTIES
    IMPORTED_LOCATION "${PS5_SDL2_ROOT}/lib/libSDL2.a"
    INTERFACE_INCLUDE_DIRECTORIES "${PS5_SDL2_ROOT}/include;${PS5_SDL2_ROOT}/include/SDL2")
add_library(SDL2::SDL2 ALIAS SDL2_ps5)
file(WRITE "${CMAKE_BINARY_DIR}/shims/SDL2Config.cmake"
    "set(SDL2_FOUND TRUE)\nset(SDL2_INCLUDE_DIRS \"${PS5_SDL2_ROOT}/include;${PS5_SDL2_ROOT}/include/SDL2\")\nset(SDL2_LIBRARIES SDL2::SDL2)\n")
set(SDL2_DIR "${CMAKE_BINARY_DIR}/shims" CACHE PATH "" FORCE)

include_directories(SYSTEM "${CMAKE_CURRENT_LIST_DIR}/../include")
include(FetchContent)
FetchContent_Declare(ps5_vulkan_headers
    URL https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/v1.4.354.tar.gz
    SOURCE_SUBDIR _download_only)
FetchContent_MakeAvailable(ps5_vulkan_headers)
add_library(ps5_vulkan STATIC "${CMAKE_CURRENT_LIST_DIR}/../src/port_vk_dispatch.c")
target_include_directories(ps5_vulkan PUBLIC "${ps5_vulkan_headers_SOURCE_DIR}/include")
target_compile_options(ps5_vulkan PRIVATE -w)
set(Vulkan_INCLUDE_DIR "${ps5_vulkan_headers_SOURCE_DIR}/include" CACHE PATH "" FORCE)
set(Vulkan_LIBRARY "${CMAKE_BINARY_DIR}/libps5_vulkan.a" CACHE FILEPATH "" FORCE)
add_library(Vulkan::Vulkan ALIAS ps5_vulkan)

set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(ZLIB_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(ZLIB_BUILD_SHARED OFF CACHE BOOL "" FORCE)
FetchContent_Declare(ps5_zlib GIT_REPOSITORY https://github.com/madler/zlib.git GIT_TAG v1.3.1)
FetchContent_MakeAvailable(ps5_zlib)
target_include_directories(zlibstatic PUBLIC
    "$<BUILD_INTERFACE:${ps5_zlib_SOURCE_DIR}>" "$<BUILD_INTERFACE:${ps5_zlib_BINARY_DIR}>")
if(NOT TARGET ZLIB::ZLIB)
    add_library(ZLIB::ZLIB ALIAS zlibstatic)
endif()
file(WRITE "${CMAKE_BINARY_DIR}/shims/FindZLIB.cmake"
    "set(ZLIB_FOUND TRUE)\nset(ZLIB_VERSION_STRING 1.3.1)\nset(ZLIB_INCLUDE_DIRS \"${ps5_zlib_SOURCE_DIR};${ps5_zlib_BINARY_DIR}\")\nset(ZLIB_LIBRARIES zlibstatic)\n")
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_BINARY_DIR}/shims")

set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
FetchContent_Declare(nlohmann_json GIT_REPOSITORY https://github.com/nlohmann/json.git GIT_TAG v3.11.3 OVERRIDE_FIND_PACKAGE)
set(tinyxml2_BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_Declare(tinyxml2 GIT_REPOSITORY https://github.com/leethomason/tinyxml2.git GIT_TAG 10.0.0 OVERRIDE_FIND_PACKAGE)
foreach(_z BUILD_DOC BUILD_EXAMPLES BUILD_REGRESS BUILD_TOOLS BUILD_OSSFUZZ ENABLE_BZIP2 ENABLE_LZMA ENABLE_ZSTD
        ENABLE_OPENSSL ENABLE_GNUTLS ENABLE_MBEDTLS ENABLE_COMMONCRYPTO LIBZIP_DO_INSTALL)
    set(${_z} OFF CACHE BOOL "" FORCE)
endforeach()
# The toolchain probes by compiling only, so functions the console libc lacks
# look present. State the truth for libzip's optional ones.
foreach(_h _CLOSE _DUP _FDOPEN _FILENO _FSEEKI64 _FSTAT64 _SETMODE _SNPRINTF _SNPRINTF_S _SNWPRINTF_S _STAT64
        _STRDUP _STRICMP _STRTOI64 _STRTOUI64 _UNLINK ARC4RANDOM CLONEFILE EXPLICIT_BZERO EXPLICIT_MEMSET
        FCLONEFILEAT FICLONERANGE GETPROGNAME LOCALTIME_S MEMCPY_S SETMODE SNPRINTF_S STRERROR_S STRERRORLEN_S
        STRNCPY_S STRICMP GETSECURITYINFO NULLABLE)
    set(HAVE_${_h} "" CACHE INTERNAL "PS5: not available")
endforeach()
FetchContent_Declare(libzip GIT_REPOSITORY https://github.com/nih-at/libzip.git GIT_TAG v1.11.4 OVERRIDE_FIND_PACKAGE)
FetchContent_Declare(spdlog GIT_REPOSITORY https://github.com/gabime/spdlog.git GIT_TAG v1.14.1 OVERRIDE_FIND_PACKAGE)
FetchContent_MakeAvailable(nlohmann_json tinyxml2 libzip spdlog)
# spdlog 1.14.1's bundled fmt 10.2 fails its own consteval checks on Clang 23.
target_compile_definitions(spdlog PUBLIC FMT_CONSTEVAL=)

# shaderc/glslang from the same pinned sources as Android and macOS.
include("${TRIAEVUM_ROOT}/runtime/three_ds_recomp/cmake/dependencies/android-vulkan.cmake")

set(THREE_DS_RECOMP_NRI_EXTRA_PATCH_COMMAND COMMAND ${CMAKE_COMMAND} -DNRI_SOURCE_DIR=<SOURCE_DIR>
    -P "${CMAKE_CURRENT_LIST_DIR}/../cmake/patch-nri-ps5.cmake")
add_subdirectory("${TRIAEVUM_ROOT}" product)
target_link_libraries(ImGui PUBLIC SDL2::SDL2)

# One eboot per title: its translated code is linked in.
set(PS5_TITLE oot3d CACHE STRING "Title linked into this executable (oot3d, mm3d)")
set(_title "${CMAKE_CURRENT_LIST_DIR}/../../build/title-${PS5_TITLE}")
target_sources(oot3d_native_game PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src/ps5_start.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/ps5_libc.c"
    "${CMAKE_CURRENT_LIST_DIR}/../src/ps5_display_test.cpp")
set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/../src/ps5_start.cpp"
    TARGET_DIRECTORY oot3d_native_game PROPERTIES COMPILE_DEFINITIONS "TRIAEVUM_PS5_TITLE=\"${PS5_TITLE}\"")
target_link_libraries(oot3d_native_game PRIVATE "${_title}/libtriaevum_ps5_title.a")
# In one executable the title shares the runtime's copy of its support code
# (separate on PC, where the title is a module), so that copy gets the title's
# floating-point model.
foreach(_shared oot3d_native_a32_runtime oot3d_native_a32_process)
    target_compile_options(${_shared} PRIVATE -ffp-model=strict)
endforeach()
