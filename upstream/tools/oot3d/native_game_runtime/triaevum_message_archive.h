#pragma once

// Majora's Mask 3D message archives (GMSG v1: a 16 byte header, one entry per
// message, then the texts). The title's text reader aligns the 4 byte argument
// of some commands (0x32, a voice) by its address in memory, so each text must
// start on a multiple of four, as in the title's own archives. Archives packed
// by a tool that only keeps texts even lose every such message: the reader
// fails or stops at the command and the dialogue closes at once, empty.

#include <bit>
#include <cstdint>
#include <cstring>
#include <optional>
#include <vector>

namespace Oot3dNativeGame {

// The archive with every text on a multiple of four; nullopt when it is not a
// well-formed archive or needs no change. Lengths and bytes stay as they are.
inline std::optional<std::vector<uint8_t>> AlignMessageArchive(const std::vector<uint8_t>& archive) {
    const auto read = [&](size_t at) {
        uint32_t value = 0;
        std::memcpy(&value, archive.data() + at, sizeof(value));
        return value;
    };
    if (archive.size() < 16U || archive.size() > 0x1000000U || read(0) != 0x47534D47U || read(4) != 1U)
        return std::nullopt;
    const size_t count = read(8);
    const size_t languages = static_cast<size_t>(std::popcount(read(12)));
    const size_t stride = 12U + 8U * languages;
    if (count == 0U || count > 20000U || languages == 0U || languages > 14U ||
        16U + count * stride > archive.size())
        return std::nullopt;
    const size_t texts = 16U + count * stride;
    std::vector<uint8_t> result(archive.begin(), archive.begin() + static_cast<std::ptrdiff_t>(texts));
    result.reserve(archive.size() + count * languages * 3U + 4U);
    bool misaligned = false;
    for (size_t entry = 0; entry < count; ++entry) {
        for (size_t language = 0; language < languages; ++language) {
            const size_t field = 16U + entry * stride + 12U + language * 8U;
            const size_t offset = read(field);
            const size_t length = read(field + 4U);
            if (offset > archive.size() || length > archive.size() - offset) return std::nullopt;
            if (length == 0U) continue;
            misaligned = misaligned || (offset & 3U) != 0U;
            result.resize((result.size() + 3U) & ~size_t{3U}, uint8_t{0});
            const uint32_t moved = static_cast<uint32_t>(result.size());
            std::memcpy(result.data() + field, &moved, sizeof(moved));
            result.insert(result.end(), archive.begin() + static_cast<std::ptrdiff_t>(offset),
                          archive.begin() + static_cast<std::ptrdiff_t>(offset + length));
        }
    }
    if (!misaligned) return std::nullopt;
    result.resize((result.size() + 3U) & ~size_t{3U}, uint8_t{0});
    return result;
}

} // namespace Oot3dNativeGame
