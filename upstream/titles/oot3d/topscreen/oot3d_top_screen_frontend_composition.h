#pragma once

#include "oot3d_native_pica_visual_frame.h"
#include "oot3d_top_screen_mod_profile.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace Oot3dNativeGame {

// The mod swaps the two native targets. The desktop frontend instead retains
// the upper scene and draws the relocated menu over it, in native draw order.
inline TopScreenPauseTargetPlan ResolveTopScreenFrontendTargetCommand(
    const TopScreenPauseTargetCommand& command, bool frontendActive) noexcept {
    TopScreenPauseTargetPlan plan;
    if (!frontendActive || !command.RendererEnabled ||
        (command.NativeCommand != 0x400U && command.NativeCommand != 0x401U)) {
        return plan;
    }
    plan.Handled = true;
    plan.BindTopTarget = true;
    plan.StoredCommand = command.NativeCommand;
    plan.FramebufferBindingOffset = 0x38U;
    plan.ViewportWidth = command.HalfHeightMode ? 240U : 480U;
    plan.ViewportY = command.NativeCommand == 0x401U ? 40U : 0U;
    plan.ViewportHeight = command.NativeCommand == 0x401U ? 320U : 400U;
    return plan;
}

// The black lower screen between a chosen file and its first scene covers the
// whole upper target. One texel beyond it on each side, so that its viewport
// is not the upper scene's own (see FinishFrames and TopScreenFrontendCanvas).
inline void CoverTopScreenWithFrontendTarget(TopScreenPauseTargetPlan& plan) noexcept {
    if (!plan.Handled || plan.StoredCommand != 0x401U) return;
    plan.ViewportY = static_cast<uint32_t>(-1);
    plan.ViewportHeight = 402U;
}

// The relocated lower menu's canvases on the upper target, in both renderer
// width modes, placed and covering. The guest draws that menu after its upper snapshot, so these
// draws continue the snapshot's visual frame (see FinishFrames).
inline std::array<Oot3dPicaViewportState, 4> TopScreenFrontendMenuCanvases() noexcept {
    std::array<Oot3dPicaViewportState, 4> canvases{};
    for (size_t index = 0; index < canvases.size(); ++index) {
        auto plan =
            ResolveTopScreenFrontendTargetCommand({true, 0x401U, (index & 1U) != 0U}, true);
        if (index >= 2U) CoverTopScreenWithFrontendTarget(plan);
        canvases[index].CornerX = static_cast<int16_t>(plan.ViewportX);
        canvases[index].CornerY = static_cast<int16_t>(static_cast<int32_t>(plan.ViewportY));
        canvases[index].HalfWidth = static_cast<float>(plan.ViewportWidth) * 0.5F;
        canvases[index].HalfHeight = static_cast<float>(plan.ViewportHeight) * 0.5F;
    }
    return canvases;
}

struct TopScreenFrontendCanvas {
    uint32_t ColorAddress = 0;
    Oot3dPicaViewportState Viewport;

    bool Matches(const Oot3dPicaDecodedDrawState& state) const noexcept {
        // A shared target does not imply a shared canvas: the upper scene's
        // clear must survive removal of the relocated lower menu's clear.
        return ColorAddress == state.Framebuffer.ColorPhysicalAddress &&
               Viewport.CornerX == state.Viewport.CornerX &&
               Viewport.CornerY == state.Viewport.CornerY &&
               Viewport.HalfWidth == state.Viewport.HalfWidth &&
               Viewport.HalfHeight == state.Viewport.HalfHeight;
    }
};

inline bool ComposeTopScreenFrontendFrame(Oot3dPicaVisualFrame& frame,
                                         bool frontendActive) {
    if (!frontendActive || frame.Draws.empty()) {
        return false;
    }
    uint64_t lastTopDraw = frame.TopTransfer.AfterDrawSubmissionId;
    for (const auto& draw : frame.Draws) {
        if (draw.State.Framebuffer.ColorPhysicalAddress ==
            frame.TopTransfer.InputPhysicalAddress) {
            lastTopDraw = std::max(lastTopDraw, draw.SubmissionId);
        }
    }
    if (lastTopDraw == frame.TopTransfer.AfterDrawSubmissionId) {
        return false;
    }
    // Only the host scanout is deferred until the relocated menu is complete.
    // Guest GSP commands, interrupts, memory and the other transfer stay native.
    for (auto& transfer : frame.DisplayTransfers) {
        if (transfer.CompletionId == frame.TopTransfer.CompletionId &&
            transfer.OutputPhysicalAddress == frame.TopTransfer.OutputPhysicalAddress &&
            transfer.InputPhysicalAddress == frame.TopTransfer.InputPhysicalAddress) {
            transfer.AfterDrawSubmissionId = lastTopDraw;
        }
    }
    frame.TopTransfer.AfterDrawSubmissionId = lastTopDraw;
    std::stable_sort(frame.DisplayTransfers.begin(), frame.DisplayTransfers.end(),
                     [](const auto& a, const auto& b) {
                         return a.AfterDrawSubmissionId < b.AfterDrawSubmissionId;
                     });
    return true;
}

} // namespace Oot3dNativeGame
