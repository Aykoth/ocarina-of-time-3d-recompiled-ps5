cmake_minimum_required(VERSION 3.26)
project(TriAevumPs5Title LANGUAGES CXX)
# The published translated title as a static archive for the PS5 executable.
# Same sources and floating-point policy as tools/triaevum_release/linux_title;
# static, because the title is linked into eboot.bin instead of being dlopen'ed.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(TRIAEVUM_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../upstream" CACHE PATH "TriAevum checkout")
set(TRIAEVUM_TRANSLATED_TITLE_DIR "" CACHE PATH "Extracted translated title source")
set(NLOHMANN_INCLUDE "${CMAKE_CURRENT_LIST_DIR}/../../deps/nlohmann-src/include" CACHE PATH "")
add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json INTERFACE "${NLOHMANN_INCLUDE}")
add_library(nlohmann_json::nlohmann_json ALIAS nlohmann_json)
include("${TRIAEVUM_ROOT}/tools/triaevum_release/cmake/TranslatedTitleSources.cmake")
triaevum_translated_title_sources("${TRIAEVUM_TRANSLATED_TITLE_DIR}" sources)
include("${TRIAEVUM_ROOT}/tools/triaevum_release/cmake/TitleSupport.cmake")
triaevum_add_title_support("${TRIAEVUM_ROOT}" "${TRIAEVUM_ROOT}/tools/oot3d/native_a32_runtime/upstream")
target_compile_options(triaevum_title_whole_aot_support PRIVATE -O2 -ffp-model=strict -g0)
add_library(triaevum_ps5_title STATIC ${sources}
    "${TRIAEVUM_ROOT}/tools/oot3d/native_game_runtime/triaevum_title_whole_aot_plugin.cpp")
target_include_directories(triaevum_ps5_title PRIVATE "${TRIAEVUM_TRANSLATED_TITLE_DIR}")
target_compile_definitions(triaevum_ps5_title PRIVATE OOT3D_NATIVE_GENERATED_WHOLE_AOT=1)
target_compile_options(triaevum_ps5_title PRIVATE -O2 -ffp-model=strict -g0 -w)
target_link_libraries(triaevum_ps5_title PRIVATE triaevum_title_whole_aot_support)
# The runtime has forwarders of the same name (oot3d_native_direct_aot.cpp). On
# PC the title is a module of its own; in one executable its two entry points
# need their own names. The runtime reaches them through the query function.
set_property(SOURCE "${TRIAEVUM_TRANSLATED_TITLE_DIR}/oot3d_whole_aot_generated.cpp"
    "${TRIAEVUM_ROOT}/tools/oot3d/native_game_runtime/triaevum_title_whole_aot_plugin.cpp"
    APPEND PROPERTY COMPILE_DEFINITIONS
    ExecuteOot3dWholeAotFunction=TitleExecuteWholeAotFunction Oot3dWholeAotEntryPoints=TitleWholeAotEntryPoints)
