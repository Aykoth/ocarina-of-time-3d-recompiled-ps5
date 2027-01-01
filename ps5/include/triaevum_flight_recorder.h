#pragma once
// The last minute of play, kept in memory: one short line per game frame (no
// file, no lock, no allocation). It reaches the disk only when the player asks
// for a report (R3 menu > Game > Report a problem) or the game crashes or
// stops. scripts/read-report.py reads the result.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <sys/stat.h>
#include <vector>

inline constexpr unsigned kTriaevumRecorderLines = 1800; // 60 s at 30 frames
inline constexpr unsigned kTriaevumRecorderLine = 160;
// Plain memory, so a signal handler can write it out (ps5_start.cpp).
extern "C" {
extern char gTriaevumRecorder[kTriaevumRecorderLines][kTriaevumRecorderLine];
extern volatile unsigned gTriaevumRecorderCount;
extern const char gTriaevumBuildTag[];
}

namespace TriaevumRecorder {

struct Layout {
  const char* Title;
  std::uint32_t Save, Health, Clock;              // Clock: whole address
  std::uint32_t Scene, Eye, PlayState, PlayStep;  // from the play state
  std::uint32_t ActorPosition, ActorYaw, ActorNext;
  std::uint32_t Lists, ListStride, ListCategories; // first list's head, from the play state
  std::uint32_t Items, ItemsSize;
  std::uint32_t Room;                              // the current room's number, from the play state
};
inline constexpr Layout kOot3d{"oot3d", 0x00587958U, 0x44U, 0x00588F00U, 0x104U, 0x1B8U, 0x100U, 0x101U,
                               0x28U, 0x36U, 0x130U, 0x208CU + 0x10U, 8U, 12U, 0x8CU, 0x44U, 0x4C30U};
inline constexpr Layout kMm3d{"mm3d", 0x007751D8U, 0x13CU, 0x007751F8U, 0x148U, 0x220U, 0x13DU, 0x13CU,
                              0x24U, 0xC2U, 0x134U, 0x20C4U, 12U, 12U, 0x17CU, 0x80U, 0xC260U};

inline bool Pointer(std::uint32_t value) { return value >= 0x08000000U && value < 0x40000000U && (value & 3U) == 0U; }

template <class Memory> struct Reader {
  Memory& M;
  std::uint32_t Word(std::uint32_t a) const { std::uint32_t v = 0; return M.Read32(a, &v) ? v : 0U; }
  std::uint32_t Half(std::uint32_t a) const { std::uint16_t v = 0; return M.Read16(a, &v) ? v : 0U; }
  std::uint32_t Byte(std::uint32_t a) const { std::uint8_t v = 0; return M.Read8(a, &v) ? v : 0U; }
  int Whole(std::uint32_t a) const { // a position, rounded
    const float v = std::bit_cast<float>(Word(a));
    return v > -1.0e6F && v < 1.0e6F ? int(v) : 999999;
  }
};

inline long long Milliseconds() {
  static const auto start = std::chrono::steady_clock::now();
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
}

// Once per presented frame; keeps one line per game frame (30 a second). `play`
// is 0 outside play (title, loading). `held`: the R3 menu holds the game, so
// the minute before it stays.
template <class Memory>
void Observe(Memory& memory, const Layout& l, std::uint32_t frame, std::uint32_t play, std::uint32_t player,
             std::uint32_t pad, bool held = false) {
  const Reader<Memory> r{memory};
  static long long last = 0;
  static std::uint32_t where = 0xFFFFFFFFU;
  static std::uint32_t pressed = 0;
  const long long now = Milliseconds();
  if (held) {
    last = now;
    return;
  }
  pressed |= pad; // a short press between two lines is kept
  if (now - last < 25) return;
  pad = pressed;
  pressed = 0;
  const unsigned count = gTriaevumRecorderCount;
  char* line = gTriaevumRecorder[count % kTriaevumRecorderLines];
  if (!Pointer(play)) {
    std::snprintf(line, kTriaevumRecorderLine, "REC f=%u ms=%lld dt=%lld pad=%08x noplay\n", frame, now, now - last, pad);
  } else {
    const std::uint32_t scene = r.Half(play + l.Scene);
    const bool there = Pointer(player);
    const int room = there ? int(static_cast<std::int8_t>(r.Byte(play + l.Room))) : -1;
    const std::uint32_t at = player + l.ActorPosition, eye = play + l.Eye;
    std::snprintf(line, kTriaevumRecorderLine,
                  "REC f=%u ms=%lld dt=%lld pad=%08x sc=%02x rm=%d st=%u/%u p=%d,%d,%d y=%04x e=%d,%d,%d hp=%u clk=%04x\n",
                  frame, now, now - last, pad, scene, room, r.Byte(play + l.PlayState), r.Byte(play + l.PlayStep),
                  there ? r.Whole(at) : 0, there ? r.Whole(at + 4U) : 0, there ? r.Whole(at + 8U) : 0,
                  there ? r.Half(player + l.ActorYaw) : 0U, r.Whole(eye), r.Whole(eye + 4U), r.Whole(eye + 8U),
                  r.Half(l.Save + l.Health), r.Half(l.Clock));
    // The log itself names only changes of place.
    const std::uint32_t here = scene << 8U | (std::uint32_t(room) & 0xFFU);
    if (there && here != where) {
      where = here;
      std::fprintf(stderr, "TRIAEVUM_PLACE ms=%lld frame=%u scene=%02x room=%d\n", now, frame, scene, room);
    }
  }
  last = now;
  gTriaevumRecorderCount = count + 1U; // after the line: a crash never sees half of it
}

inline std::string Root() {
  const char* home = std::getenv("HOME");
  return home != nullptr ? home : ".";
}

inline void AppendFile(std::FILE* out, const std::string& path, long most) {
  std::FILE* in = std::fopen(path.c_str(), "rb");
  if (in == nullptr) { std::fprintf(out, "(none)\n"); return; }
  std::fseek(in, 0, SEEK_END);
  const long size = std::ftell(in);
  std::fseek(in, size > most ? size - most : 0, SEEK_SET);
  std::vector<char> block(65536);
  for (std::size_t got; (got = std::fread(block.data(), 1, block.size(), in)) > 0;) std::fwrite(block.data(), 1, got, out);
  std::fputc('\n', out);
  std::fclose(in);
}

// Writes reports/report-DATE.txt; its name, or empty when it cannot be written.
template <class Memory>
std::string WriteReport(Memory& memory, const Layout& l, std::uint32_t frame, std::uint32_t play, std::uint32_t player,
                        unsigned cheats) {
  const Reader<Memory> r{memory};
  const std::string folder = Root() + "/reports";
  mkdir(folder.c_str(), 0777);
  const std::time_t now = std::time(nullptr);
  std::tm local{};
  localtime_r(&now, &local);
  char name[64];
  std::strftime(name, sizeof name, "report-%Y%m%d-%H%M%S.txt", &local);
  std::FILE* out = std::fopen((folder + "/" + name).c_str(), "wb");
  if (out == nullptr) return {};
  std::vector<char> buffer(1 << 18);
  std::setvbuf(out, buffer.data(), _IOFBF, buffer.size());
  std::fprintf(stderr, "TRIAEVUM_REPORT ms=%lld frame=%u file=%s\n", Milliseconds(), frame, name);
  std::fflush(stderr);
  std::fprintf(out, "TRIAEVUM PROBLEM REPORT 1\nbuild=%s\ntitle=%s\nms=%lld\nframe=%u\ncheats=%02x\n", gTriaevumBuildTag,
               l.Title, Milliseconds(), frame, cheats);
  if (Pointer(play)) {
    std::fprintf(out, "\n== ACTORS\n");
    int total = 0;
    for (std::uint32_t category = 0; category < l.ListCategories; ++category) {
      std::uint32_t actor = r.Word(play + l.Lists + category * l.ListStride);
      for (int i = 0; Pointer(actor) && i < 256 && total < 512; ++i, ++total) {
        std::fprintf(out, "ACTOR id=%04x cat=%u room=%d at=%d,%d,%d params=%04x%s\n", r.Half(actor), category,
                     int(static_cast<std::int8_t>(r.Byte(actor + 3U))), r.Whole(actor + l.ActorPosition),
                     r.Whole(actor + l.ActorPosition + 4U), r.Whole(actor + l.ActorPosition + 8U), r.Half(actor + 0x1CU),
                     actor == player ? " player" : "");
        actor = r.Word(actor + l.ActorNext);
      }
    }
    std::fprintf(out, "\n== ITEMS\n");
    for (std::uint32_t i = 0; i < l.ItemsSize; ++i) std::fprintf(out, "%02x", r.Byte(l.Save + l.Items + i));
    std::fputc('\n', out);
  }
  std::fprintf(out, "\n== LAST MINUTE\n");
  const unsigned count = gTriaevumRecorderCount;
  for (unsigned i = count > kTriaevumRecorderLines ? count - kTriaevumRecorderLines : 0U; i < count; ++i)
    std::fputs(gTriaevumRecorder[i % kTriaevumRecorderLines], out);
  std::fprintf(out, "\n== SETTINGS\n");
  AppendFile(out, Root() + "/data/config/TriAevum.json", 256L << 10);
  std::fprintf(out, "\n== LOG START\n");
  if (std::FILE* log = std::fopen((Root() + "/logs/console.log").c_str(), "rb")) {
    std::vector<char> head(8192);
    std::fwrite(head.data(), 1, std::fread(head.data(), 1, head.size(), log), out);
    std::fclose(log);
  }
  std::fprintf(out, "\n== LOG END\n");
  AppendFile(out, Root() + "/logs/console.log", 192L << 10);
  const bool written = std::ferror(out) == 0;
  return std::fclose(out) == 0 && written ? std::string(name) : std::string{};
}

} // namespace TriaevumRecorder
