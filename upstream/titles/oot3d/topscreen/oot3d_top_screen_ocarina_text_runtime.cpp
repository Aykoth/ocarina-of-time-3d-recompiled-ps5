#include "oot3d_top_screen_ocarina_text_runtime.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <stdexcept>

namespace Oot3dNativeGame {
namespace {
// Mod 0x005D4A8C/0x005CAD58; these are native game services, not mod code.
constexpr std::uint32_t kAllocate = 0x00313CE0U;
constexpr std::uint32_t kCreateText = 0x002F57F0U;
constexpr std::uint32_t kDestroyText = 0x002F6944U;
constexpr std::uint32_t kFree = 0x003525D4U;

constexpr std::size_t kKeptSongs = 24U;

// The sheet is mostly blank. Keeps the rows the letters use, with two rows
// around them for filtering, and moves the letters' coordinates with them.
void CropToText(oot3d::ui::UiTexturePixels &pixels, std::uint32_t source,
                std::vector<oot3d::ui::UiPrimitive> &primitives) {
  const std::size_t height = pixels.height, stride = std::size_t(pixels.width) * 4U;
  if (height == 0U || pixels.rgba8.size() != stride * height) return;
  float low = 1.0F, high = 0.0F;
  for (const auto &primitive : primitives) {
    if (primitive.texture.guest_resource_address != source) continue;
    low = std::min({low, primitive.uv.y, primitive.uv.y + primitive.uv.height});
    high = std::max({high, primitive.uv.y, primitive.uv.y + primitive.uv.height});
  }
  if (!(low >= 0.0F) || !(high <= 1.0F) || !(low < high)) return;
  const auto rows = static_cast<float>(height);
  const auto begin = static_cast<std::size_t>(std::max(0.0F, std::floor(low * rows) - 2.0F));
  const auto end = std::min(height, static_cast<std::size_t>(std::ceil(high * rows) + 2.0F));
  if (end - begin >= height) return;
  pixels.rgba8 = std::vector<std::uint8_t>(pixels.rgba8.begin() + begin * stride,
                                           pixels.rgba8.begin() + end * stride);
  pixels.height = static_cast<std::uint16_t>(end - begin);
  const float kept = static_cast<float>(end - begin);
  for (auto &primitive : primitives) {
    if (primitive.texture.guest_resource_address != source) continue;
    primitive.uv.y = (primitive.uv.y * rows - static_cast<float>(begin)) / kept;
    primitive.uv.height = primitive.uv.height * rows / kept;
  }
}

std::string TextureKey(const oot3d::ui::UiTexturePixels &pixels) {
  std::uint64_t hash = 0xCBF29CE484222325ULL;
  for (std::size_t at = 0; at < pixels.rgba8.size(); at += sizeof(std::uint64_t)) {
    std::uint64_t word = 0;
    std::memcpy(&word, pixels.rgba8.data() + at, std::min(sizeof(word), pixels.rgba8.size() - at));
    hash ^= word; hash *= 0x9E3779B97F4A7C15ULL; hash ^= hash >> 32U;
  }
  std::ostringstream key;
  key << "oot3d/topscreen/song_text/" << pixels.width << 'x' << pixels.height << '/' << std::hex << hash;
  return key.str();
}
}

TopScreenOcarinaTextRuntime::TopScreenOcarinaTextRuntime(
    NativeA32Memory &memory, const oot3d::ui::UiTextureProvider &nativeTextures)
    : mMemory(memory), mNativeTextures(nativeTextures) {}

void TopScreenOcarinaTextRuntime::Reset() noexcept {
  mMessage = 0;
  mLanguage = 0;
  mPrimitives.clear();
  mTextures.clear();
  mPhase = Phase::Idle;
  mRequestedMessage = 0;
  mRequestedLanguage = 0;
  mAllocation = 0;
  mCaptureError.clear();
}

bool TopScreenOcarinaTextRuntime::Prepare(const TopScreenOcarinaGeometry &geometry,
                                        std::string *error) {
  if (Pending()) return true;
  std::uint32_t message = 0;
  if (!ReadTopScreenOcarinaSongMessage(mMemory, geometry, &message, error)) return false;
  if (!message) { Reset(); return true; }
  // Same language owner read by native message generator 0x003446E8.
  std::uint32_t languageOwner = 0, language = 0;
  if (!mMemory.Read32(0x003448C8U, &languageOwner) || !languageOwner ||
      languageOwner > UINT32_MAX - 0xF40U ||
      !mMemory.Read32(languageOwner + 0xF3CU, &language)) {
    if (error) *error = "cannot read native message language";
    return false;
  }
  mRequestedMessage = message;
  mRequestedLanguage = language;
  mGeometry = geometry;
  if (message != mMessage || language != mLanguage) {
    for (const auto &built : mBuilt) {
      if (built.Message != message || built.Language != language || built.Song != geometry.Song) continue;
      mPrimitives = built.Primitives;
      mTextures = built.Textures;
      mMessage = message;
      mLanguage = language;
      break;
    }
  }
  return true;
}

bool TopScreenOcarinaTextRuntime::NeedsExecution() const noexcept {
  return Pending() || (mRequestedMessage &&
      (mRequestedMessage != mMessage || mRequestedLanguage != mLanguage));
}

bool TopScreenOcarinaTextRuntime::Execute(oot3d::recomp::a32::GuestState &state,
                                         oot3d::recomp::a32::ExecutionResult *result,
                                         std::uint32_t *blocksConsumed) {
  if (!NeedsExecution()) return false;
  const auto call = [&](Phase phase, std::uint32_t entry, std::uint32_t arg0) {
    mPhase = phase;
    state = mCallerState;
    state.r[0] = arg0;
    state.r[13] -= 0x20;
    state.r[14] = kTopScreenInputUpdateBoundary;
    state.r[15] = entry;
    *result = {oot3d::recomp::a32::ExitKind::Branch, entry,
               oot3d::recomp::a32::FallbackReason::None, kTopScreenInputUpdateBoundary};
    if (blocksConsumed) *blocksConsumed = 1;
    return true;
  };
  switch (mPhase) {
  case Phase::Idle:
    if (state.r[13] < 0x20 || !mMemory.IsWritable(state.r[13] - 0x20, 0x20))
      throw std::runtime_error("native song text has no valid caller stack");
    mCallerState = state;
    mBuildStart = std::chrono::steady_clock::now();
    mCaptureError.clear();
    mPrimitives.clear();
    mTextures.clear();
    return call(Phase::Allocate, kAllocate, 0x4C);
  case Phase::Allocate:
    mAllocation = state.r[0];
    if (!mAllocation) throw std::runtime_error("native song text allocation failed");
    call(Phase::Create, kCreateText, mAllocation);
    state.r[1] = mRequestedMessage;
    state.r[2] = 0x20;
    state.r[3] = 0x1E;
    if (!mMemory.Write32(state.r[13], 0))
      throw std::runtime_error("cannot write native song text stack argument");
    return true;
  case Phase::Create:
    if (state.r[0] != mAllocation) mCaptureError = "native text constructor returned a different owner";
    else if (!Capture(mAllocation, &mCaptureError) && mCaptureError.empty())
      mCaptureError = "native text capture failed";
    return call(Phase::Destroy, kDestroyText, mAllocation);
  case Phase::Destroy:
    return call(Phase::Free, kFree, mAllocation);
  case Phase::Free:
    state = mCallerState;
    mPhase = Phase::Idle;
    mAllocation = 0;
    ++mReleases;
    if (!mCaptureError.empty()) throw std::runtime_error("native song text: " + mCaptureError);
    mMessage = mRequestedMessage;
    mLanguage = mRequestedLanguage;
    ++mBuilds;
    if (mBuilt.size() >= kKeptSongs) mBuilt.erase(mBuilt.begin());
    mBuilt.push_back({mMessage, mLanguage, mGeometry.Song, mPrimitives, mTextures});
    std::fprintf(stderr, "TRIAEVUM_SONG_TEXT message=%X ms=%.1f\n", mMessage,
                 std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - mBuildStart).count());
    return false;
  }
  return false;
}

bool TopScreenOcarinaTextRuntime::Capture(std::uint32_t overlay, std::string *error) {
  std::vector<oot3d::ui::UiPrimitive> primitives;
  std::vector<Texture> textures;
  std::vector<std::string> names;
  if (!ReadTopScreenOcarinaTextPrimitives(mMemory, overlay, mGeometry, primitives, error)) return false;
  for (auto &primitive : primitives) {
    const auto source = primitive.texture;
    auto found = std::find_if(textures.begin(), textures.end(), [&](const auto &texture) {
      return texture.Identity.guest_resource_address == source.guest_resource_address;
    });
    if (found == textures.end()) {
      Texture texture;
      texture.Identity = source;
      if (!mNativeTextures.Resolve(source, texture.Pixels, error)) return false;
      CropToText(texture.Pixels, source.guest_resource_address, primitives);
      texture.Identity.semantic_name = TextureKey(texture.Pixels);
      textures.push_back(std::move(texture));
      found = std::prev(textures.end());
    }
    names.push_back(found->Identity.semantic_name);
  }
  for (std::size_t index = 0; index < primitives.size(); ++index)
    primitives[index].texture = {0, 0, std::move(names[index])};
  mPrimitives = std::move(primitives);
  mTextures = std::move(textures);
  return true;
}

void TopScreenOcarinaTextRuntime::Append(std::vector<oot3d::ui::UiPrimitive> &output) const {
  output.insert(output.end(), mPrimitives.begin(), mPrimitives.end());
}

bool TopScreenOcarinaTextRuntime::Resolve(const oot3d::ui::UiTextureIdentity &identity,
                                         oot3d::ui::UiTexturePixels &pixels,
                                         std::string *error) const {
  for (const auto &texture : mTextures) {
    if (texture.Identity.semantic_name == identity.semantic_name) {
      pixels = texture.Pixels;
      return true;
    }
  }
  return mNativeTextures.Resolve(identity, pixels, error);
}
} // namespace Oot3dNativeGame
