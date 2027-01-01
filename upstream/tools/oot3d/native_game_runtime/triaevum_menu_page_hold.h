// Ocarina's pause pages on one screen: a tab switch takes a few game frames,
// in which the old page's centre is drawn with another page's margins. The
// last complete picture stays on the screen until the new page has settled.
#pragma once

#include <cstdint>

namespace Oot3dNativeGame {

class MenuPageHold {
public:
  // Completed game frames a new page (or none: the menu closed) must last.
  static constexpr uint32_t kSettledPage = 4U, kSettledClosed = 3U, kLongest = 10U;

  // PAGE: the active pages as bits, zero without a menu. Called once per
  // completed game frame; true keeps the previous picture.
  bool Hold(uint32_t page) noexcept {
    if (page != mCandidate) {
      mCandidate = page;
      mCount = 0U;
    }
    ++mCount;
    if (mShown == 0U || page == mShown || mHeld >= kLongest ||
        mCount >= (page == 0U ? kSettledClosed : kSettledPage)) {
      mShown = page;
      mHeld = 0U;
      return false;
    }
    ++mHeld;
    return true;
  }
  uint32_t Held() const noexcept { return mHeld; }
  // The page of the picture on the screen; what is drawn over it live must
  // wait while the game is already at another page.
  bool OverlayWaits(uint32_t livePage) const noexcept {
    return mShown != 0U && livePage != mShown;
  }
  void Reset() noexcept { *this = {}; }

private:
  uint32_t mShown = 0U, mCandidate = 0U, mCount = 0U, mHeld = 0U;
};

} // namespace Oot3dNativeGame
