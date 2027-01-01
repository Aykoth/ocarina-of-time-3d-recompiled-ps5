# PS5 (x86_64-sie-ps5) cross toolchain on the open-source PS5 kit.
# Flags follow kit.json "target_flags"; -march=znver2 is the console CPU.
set(CMAKE_SYSTEM_NAME FreeBSD)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(TRIAEVUM_PS5 ON)
set(PS5_KIT "/opt/ps5-sdk" CACHE PATH "PS5 kit root (kit/ and tools/)")
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES PS5_KIT)
set(CMAKE_C_COMPILER "${PS5_KIT}/tools/bin/clang")
set(CMAKE_CXX_COMPILER "${PS5_KIT}/tools/bin/clang")
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(_ps5 "-target x86_64-sie-ps5 -fvisibility-nodllstorageclass=default -isysroot ${PS5_KIT}/kit/sdk -fno-stack-protector -fno-plt -femulated-tls -fdenormal-fp-math=ieee -march=znver2 -D__PROSPERO__=1")
# No build-machine folders inside the program (assert texts, __FILE__).
get_filename_component(_ps5_root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
string(APPEND _ps5 " -ffile-prefix-map=${_ps5_root}=. -ffile-prefix-map=${PS5_KIT}=ps5-kit")
set(_ps5cxx "-fexceptions -fcxx-exceptions -frtti -funwind-tables -fasynchronous-unwind-tables") # off by default for this target; TriAevum needs them
set(CMAKE_C_FLAGS_INIT "${_ps5} -isystem ${PS5_KIT}/kit/sdk/target/include")
set(CMAKE_CXX_FLAGS_INIT "${_ps5} ${_ps5cxx} -isystem ${PS5_KIT}/kit/sdk/target/include/c++/v1 -isystem ${PS5_KIT}/kit/sdk/target/include")
find_program(PS5_AR NAMES llvm-ar llvm-ar-21 llvm-ar-18 REQUIRED)
find_program(PS5_RANLIB NAMES llvm-ranlib llvm-ranlib-21 llvm-ranlib-18 REQUIRED)
set(CMAKE_AR "${PS5_AR}" CACHE FILEPATH "" FORCE)
set(CMAKE_RANLIB "${PS5_RANLIB}" CACHE FILEPATH "" FORCE)
set(CMAKE_FIND_ROOT_PATH "${PS5_KIT}/kit/sdk/target")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
# Executables go through the kit's link recipe (needs console stubs, Vulkan and signing).
set(CMAKE_CXX_LINK_EXECUTABLE "python3 ${CMAKE_CURRENT_LIST_DIR}/../link.py <TARGET> <OBJECTS> <LINK_LIBRARIES>")
set(CMAKE_C_LINK_EXECUTABLE "${CMAKE_CXX_LINK_EXECUTABLE}")
