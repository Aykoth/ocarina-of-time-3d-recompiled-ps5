#pragma once
// The R3 menu's Cheats tab: what each cheat keeps in the game's own data. All
// are off at every launch and are never stored. Values are written between
// game frames, only while a file is being played, and never above what the
// file can hold (hearts, magic meter, wallet, bags).
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>

namespace Oot3dNativeGame::Cheats {

struct Switches {
  std::atomic<bool> Rupees{false}, Health{false}, Magic{false}, Items{false}, MoonJump{false}, Speed{false};
};
inline Switches& Active() {
  static Switches switches;
  return switches;
}
inline constexpr float kSpeedScale = 1.5F;      // the games' own Bunny Hood / dash factor
inline constexpr float kMoonJumpVelocity = 8.0F;

struct AmmoSlot {
  std::uint8_t Slot;      // inventory slot; its count has the same index
  std::int8_t Upgrade;    // the bag that limits it, or -1
  std::uint8_t Capacity;  // the limit without a bag
};
struct Layout {
  std::uint32_t Save, HealthCapacity, Health, Magic, MagicCapacity, Rupees, Items, Ammo, Upgrades;
  std::uint32_t VelocityY;
  std::array<AmmoSlot, 8> AmmoSlots;
  std::size_t AmmoSlotCount;
  std::array<std::array<std::uint16_t, 4>, 8> Capacities;
};
// tools/oot3d/ui_contract/oot3d_ui/guest_ui_layout.h; sticks, nuts, bombs, bow, slingshot, bombchus, beans.
inline constexpr Layout kOot3d{
    0x00587958U, 0x42U, 0x44U, 0x47U, 0x1584U, 0x48U, 0x8CU, 0xA6U, 0xB8U, 0x64U,
    {{{0, 6, 0}, {1, 7, 0}, {2, 1, 0}, {3, 0, 0}, {6, 5, 0}, {8, -1, 50}, {14, -1, 10}}}, 7,
    {{{0, 30, 40, 50}, {0, 20, 30, 40}, {}, {}, {99, 200, 500, 500}, {0, 30, 40, 50}, {0, 10, 20, 30}, {0, 20, 30, 40}}}};
// EUR code: SetAmmo 0x21D230 (slot table, items + 0x3C), upgrades 0x242248, its masks 0x626D5C and
// capacities 0x626D80. Bow, bombs, bombchus (the bomb bag's limit), sticks, nuts, beans, powder keg.
inline constexpr Layout kMm3d{
    0x007751D8U, 0x13AU, 0x13CU, 0x13FU, 0x368AU, 0x140U, 0x17CU, 0x1B8U, 0x1F4U, 0x68U,
    {{{1, 0, 0}, {6, 1, 0}, {7, 1, 0}, {8, 6, 0}, {9, 7, 0}, {10, -1, 20}, {12, -1, 1}}}, 7,
    {{{0, 30, 40, 50}, {0, 20, 30, 40}, {}, {}, {99, 200, 500, 500}, {0, 30, 40, 50}, {0, 10, 20, 30}, {0, 20, 30, 40}}}};
inline constexpr std::array<std::uint8_t, 8> kUpgradeShifts{0, 3, 6, 9, 12, 14, 17, 20};

// One pass between game frames. `player` is the player actor of a file being
// played; `jumpHeld` the moon jump button.
template <class Memory> void Apply(Memory& memory, const Layout& layout, std::uint32_t player, bool jumpHeld) {
  auto& on = Active();
  const auto raise16 = [&](std::uint32_t offset, std::uint16_t wanted) {
    std::uint16_t value = 0;
    if (memory.Read16(layout.Save + offset, &value) && value < wanted) memory.Write16(layout.Save + offset, wanted);
  };
  if (on.Health) {
    std::uint16_t capacity = 0, health = 0;
    if (memory.Read16(layout.Save + layout.HealthCapacity, &capacity) && capacity >= 0x10U && capacity <= 0x140U &&
        capacity % 0x10U == 0U && memory.Read16(layout.Save + layout.Health, &health) &&
        static_cast<std::int16_t>(health) < static_cast<std::int16_t>(capacity))
      memory.Write16(layout.Save + layout.Health, capacity);
  }
  if (on.Magic) {
    std::uint16_t capacity = 0;
    std::uint8_t magic = 0;
    // The capacity stays 0 until the file has a magic meter.
    if (memory.Read16(layout.Save + layout.MagicCapacity, &capacity) && capacity > 0U && capacity <= 0x60U &&
        memory.Read8(layout.Save + layout.Magic, &magic) && magic < capacity)
      memory.Write8(layout.Save + layout.Magic, static_cast<std::uint8_t>(capacity));
  }
  std::uint32_t upgrades = 0;
  if ((on.Rupees || on.Items) && memory.Read32(layout.Save + layout.Upgrades, &upgrades)) {
    const auto capacity = [&](std::size_t type) {
      const std::uint32_t level = (upgrades >> kUpgradeShifts[type]) & 7U;
      return level < 4U ? layout.Capacities[type][level] : std::uint16_t{0};
    };
    if (on.Rupees) raise16(layout.Rupees, capacity(4));
    if (on.Items) {
      for (std::size_t i = 0; i < layout.AmmoSlotCount; ++i) {
        const auto& slot = layout.AmmoSlots[i];
        const std::uint16_t limit = slot.Upgrade < 0 ? slot.Capacity : capacity(static_cast<std::size_t>(slot.Upgrade));
        std::uint8_t item = 0xFFU, count = 0;
        if (limit != 0U && memory.Read8(layout.Save + layout.Items + slot.Slot, &item) && item != 0xFFU &&
            memory.Read8(layout.Save + layout.Ammo + slot.Slot, &count) && count < limit)
          memory.Write8(layout.Save + layout.Ammo + slot.Slot, static_cast<std::uint8_t>(limit));
      }
    }
  }
  if (on.MoonJump && jumpHeld && player != 0U)
    memory.Write32(player + layout.VelocityY, std::bit_cast<std::uint32_t>(kMoonJumpVelocity));
}

} // namespace Oot3dNativeGame::Cheats
