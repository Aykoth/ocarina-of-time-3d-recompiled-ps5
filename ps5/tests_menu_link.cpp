// usage: tests_menu_link ROMFS_HEAD OVERLAY   The player's own files, private.
#include "../upstream/tools/oot3d/native_game_runtime/oot3d_native_a32_romfs_overlay.h"
#include <cstdio>
#include <cstring>
#include <iterator>
int main(int, char** v) {
    using namespace Oot3dNativeGame;
    std::ifstream h(v[1], std::ios::binary); std::vector<uint8_t> head((std::istreambuf_iterator<char>(h)), {});
    std::ifstream o(v[2], std::ios::binary); uint8_t b[16]; o.read((char*)b, 16); uint64_t size; std::memcpy(&size, b + 8, 8);
    auto base = [&](uint64_t at, std::span<uint8_t> out) { for (size_t i = 0; i < out.size(); ++i) out[i] = at + i < head.size() ? head[at + i] : 0; return true; };
    std::string e; auto ov = NativeA32RomFsOverlay::Load(v[2], size, base, &e);
    if (!ov) { std::puts(e.c_str()); return 1; }
    std::vector<uint8_t> now(head.size()); if (!ov->Read(0, now, base)) return 1;
    uint32_t meta, len; std::memcpy(&meta, &head[28], 4); std::memcpy(&len, &head[32], 4);
    int changed = 0; bool link = true;
    for (uint32_t p = meta; p < meta + len;) {
        uint32_t n; std::memcpy(&n, &head[p + 28], 4); std::string name; for (uint32_t i = 0; i < n; i += 2) name += char(head[p + 32 + i]);
        bool c = std::memcmp(&head[p + 8], &now[p + 8], 16); changed += c; if (name == "menu_link.zar") link = c;
        p += 32 + ((n + 3) & ~3u);
    }
    std::printf("patches=%zu changed=%d menu_link=%s\n", ov->PatchCount(), changed, link ? "mod" : "native");
    return changed == 25 && !link ? 0 : 1;
}
