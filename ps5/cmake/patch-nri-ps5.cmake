# Accept the PS5 (CMAKE_SYSTEM_NAME FreeBSD, x86_64) in NRI's platform check.
# The check itself stays as upstream's verifier expects it; only the refusal
# below it is made conditional. Idempotent.
set(path "${NRI_SOURCE_DIR}/CMakeLists.txt")
file(READ "${path}" source)
set(check "OR APPLE OR ANDROID))\n")
set(new "${check}    if(TRIAEVUM_PS5)\n        set(IS_ARM64 FALSE)\n        set(BIN_ARCHITECTURE \"x64\")\n    else()\n    message(FATAL_ERROR \"NRI: unsupported architecture or platform '\${CMAKE_SYSTEM_NAME}', '\${CMAKE_SYSTEM_PROCESSOR}'\")\n    endif()\n")
set(old "${check}    message(FATAL_ERROR \"NRI: unsupported architecture or platform '\${CMAKE_SYSTEM_NAME}', '\${CMAKE_SYSTEM_PROCESSOR}'\")\n")
string(FIND "${source}" "${new}" done)
if(done EQUAL -1)
    string(FIND "${source}" "${old}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "NRI platform check changed; review the PS5 patch")
    endif()
    string(REPLACE "${old}" "${new}" source "${source}")
    file(WRITE "${path}" "${source}")
endif()

# Vulkan (Mesa RADV) is linked into the title: there is no loader library to open.
set(path "${NRI_SOURCE_DIR}/Source/Shared/SharedLibrary.hpp")
file(READ "${path}" source)
string(FIND "${source}" "__PROSPERO__" done)
if(done EQUAL -1)
    set(old "#else\n#    include <dlfcn.h>\n")
    string(FIND "${source}" "${old}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "NRI shared library code changed; review the PS5 patch")
    endif()
    set(new [=[#elif defined(__PROSPERO__)
#    include <cstring>
extern "C" void (*vkGetInstanceProcAddr(struct VkInstance_T* instance, const char* name))(void);

Library* nri::LoadSharedLibrary(const char* path) {
    static char vulkan; // the only library this title has, linked statically
    return strstr(path, "vulkan") ? (Library*)&vulkan : nullptr;
}

void* nri::GetSharedLibraryFunction(Library&, const char* name) {
    return strcmp(name, "vkGetInstanceProcAddr") ? nullptr : (void*)&vkGetInstanceProcAddr;
}

void nri::UnloadSharedLibrary(Library&) {
}
]=])
    string(REPLACE "${old}" "${new}${old}" source "${source}")
    file(WRITE "${path}" "${source}")
endif()
