#include "../upstream/tools/oot3d/native_game_runtime/triaevum_menu_page_hold.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
static void T(std::vector<unsigned> pages, std::vector<int> want, const char* what) {
    Oot3dNativeGame::MenuPageHold h; std::vector<int> got;
    for (auto p : pages) got.push_back(h.Hold(p));
    if (got != want) { std::printf("FAILED %s:", what); for (int g : got) std::printf(" %d", g); std::puts(""); std::exit(1); }
}
int main() {
    T({0, 0, 1, 1, 1}, {0, 0, 0, 0, 0}, "play and opening are never held");
    T({1, 2, 2, 2, 2, 2}, {0, 1, 1, 1, 0, 0}, "direct switch");
    T({1, 0, 2, 2, 2, 2, 2}, {0, 1, 1, 1, 1, 0, 0}, "switch through no page");
    T({1, 3, 2, 2, 2, 2, 2}, {0, 1, 1, 1, 1, 0, 0}, "switch with both pages");
    T({1, 0, 0, 0, 0}, {0, 1, 1, 0, 0}, "closing");
    T({1, 2, 1, 1}, {0, 1, 0, 0}, "back to the page shown");
    T({1, 2, 3, 2, 3, 2, 3, 2, 3, 2, 3, 2}, {0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0}, "never longer than the limit");
    std::puts("menu page hold: ok");
}
