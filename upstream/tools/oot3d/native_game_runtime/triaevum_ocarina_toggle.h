#pragma once
// Moonfall Curse on PS5: D-pad right takes the ocarina out (Project
// Restoration's shortcut) and, pressed again, puts it away. The second press
// reaches the game as B, its own way out of the ocarina screen. The song list
// keeps the D-pad for its cursor.
#include <cstdint>

namespace Oot3dNativeGame {
class OcarinaToggle {
  public:
    static constexpr uint32_t kB = 0x2U, kRight = 0x10U;

    // `playing`: the ocarina itself is on screen, not its song list and not
    // between the two. The press that took it out never closes it: only a new
    // one does, and it stays B until it is released.
    uint32_t Apply(uint32_t buttons, bool playing) noexcept {
        const bool right = (buttons & kRight) != 0U;
        if (right && !mHeld && playing) mClosing = true;
        if (!right) mClosing = false;
        mHeld = right;
        return mClosing ? (buttons & ~kRight) | kB : buttons;
    }

    // The ocarina screen of Majora's Mask 3D (v1.1): screen context 0x72F5BC
    // (active +0x8, next +0xC), screen pointer 0x656B1C, ocarina layout
    // current +0x40, transition +0x41. The screen is a static object
    // (0x6F72FC), not one of the heap's.
    template <class Word, class Byte> static bool Playing(Word word, Byte byte) {
        const uint32_t screen = word(0x00656B1CU);
        return screen != 0U && word(0x0072F5C4U) == screen &&
               word(0x0072F5C8U) == 0U && byte(screen + 0x40U) != 0U && byte(screen + 0x41U) == 0U;
    }

  private:
    bool mHeld = false, mClosing = false;
};
} // namespace Oot3dNativeGame
