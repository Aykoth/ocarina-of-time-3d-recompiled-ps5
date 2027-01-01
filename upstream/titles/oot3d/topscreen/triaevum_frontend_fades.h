// Ocarina's front-end fades on one screen. On the console each screen fades by
// itself; here the lower one lies over the upper one.
#pragma once

#include <cstdint>

namespace Oot3dNativeGame {

// A page drawn on the whole 400x240 upper screen, on a 16:9 picture: the
// screen keeps its place and proportions, the sides of the picture can be
// drawn on. 1 (no change) for any other canvas.
template <typename Viewport>
constexpr float TopScreenWidePageFrameExtensionY(const Viewport &viewport) noexcept {
  const bool whole = viewport.CornerX == 0 && viewport.CornerY == 0 && viewport.HalfHeight == 200.0F &&
                     (viewport.HalfWidth == 120.0F || viewport.HalfWidth == 240.0F);
  return whole ? 16.0F / 15.0F : 1.0F;
}

// From a chosen file's menu until its scene runs, the lower screen is black:
// its relocated canvas then has to cover the whole picture.
class FileChosenCover {
public:
  // MODE: SaveContext.game_mode (2: file select). BOARD: the file board's state
  // (0: none, 1..3: the list, which Back leaves for the title). The mode may
  // leave file select while the board still shows its last state.
  bool Observe(uint32_t mode, uint32_t board) noexcept {
    if (mode == 2U && board != 0U) {
      mLastBoard = board;
      mChosen = false;
    } else if (mLastBoard != 0U) {
      mChosen = mLastBoard > 3U;
      mPlayerUpdates = 0U;
      mLastBoard = 0U;
    }
    return mChosen;
  }
  // The title scene behind the menu may still update once or twice.
  void PlayerUpdated(uint32_t mode) noexcept {
    if (mChosen && mode <= 1U && ++mPlayerUpdates >= 4U) mChosen = false;
  }
  bool Chosen() const noexcept { return mChosen; }

private:
  uint32_t mLastBoard = 0U, mPlayerUpdates = 0U;
  bool mChosen = false;
};

// The game-mode choice fades its lower screen faster than the title behind it.
// The lower fade covers the whole picture (Widen), and its last picture stays
// until the title's own fade is as dark (Hold).
class ModeChoiceClose {
public:
  // Completed game frames: PS5 video of test 17, the title is as dark as the
  // last lower fade about 5 after the panels left, and black after 8.
  static constexpr uint32_t kLongest = 6U;

  // PHASE: COmoteUraSelector +4, 4..6 while the confirmed panels leave; zero
  // without a selector. FILESELECT: its board is up; the game mode says file
  // select already in the frame the panels have left. Once per completed game frame; true keeps the picture.
  bool Hold(uint32_t phase, bool fileSelect) noexcept {
    if (phase >= 4U && phase <= 6U) {
      mClosing = true;
      mHeld = 0U;
      return false;
    }
    if (!mClosing) return false;
    if (fileSelect || (phase >= 1U && phase <= 8U) || mHeld >= kLongest) {
      mClosing = false;
      return false;
    }
    ++mHeld;
    return true;
  }
  bool Widen() const noexcept { return mClosing; }
  uint32_t Held() const noexcept { return mHeld; }
  void Reset() noexcept { *this = {}; }

private:
  bool mClosing = false;
  uint32_t mHeld = 0U;
};

} // namespace Oot3dNativeGame
