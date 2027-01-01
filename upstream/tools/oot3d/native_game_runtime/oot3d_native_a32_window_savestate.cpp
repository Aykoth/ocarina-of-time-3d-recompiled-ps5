// Native A32 window session: savestate save, load and the restore of renderer and title state.
#include "oot3d_native_a32_window_session.h"
#include "triaevum_cheats.h"
#if defined(__PROSPERO__)
#include "triaevum_flight_recorder.h"
#endif
#include "fast/renderer3ds/pica_framebuffer_encode.h"
#include "fast/renderer3ds/pica_guest_extent_snapshot.h"

#include <optional>
#include <utility>

namespace Oot3dA32Window {

void NativeA32WindowSession::RestoreSavestateTiming(const Oot3dNativeGame::NativeA32SavestateRuntimeState &runtime) {
  auto &frameRatePolicy = *frameRatePolicyStorage;
  auto &presentationScheduler = *presentationSchedulerStorage;
  if (!runtime.GameplayClockAvailable) {
    frameRatePolicy.ResetGameplayClock();
    ++savestateStats.LegacyClockRestoreCount;
    std::cerr
        << "oot3d_native_game: legacy savestate has no gameplay clock; "
           "starting at a quiescent logical-frame boundary\n";
  } else {
    if (!frameRatePolicy.RestoreGameplayClock(
            runtime.GameplayTiming, runtime.GameplayClock)) {
      throw std::runtime_error(
          "savestate gameplay clock restore failed: " +
          frameRatePolicy.LastError());
    }
  }
  if (!runtime.PresentationSchedulerAvailable) {
    presentationScheduler.Reset();
    ++savestateStats.LegacyPresentationSchedulerRestoreCount;
  } else if (!presentationScheduler.Restore(
                 runtime.PresentationScheduler, &error)) {
    throw std::runtime_error(
        "savestate presentation scheduler restore failed: " + error);
  }
  if (!runtime.FrameRatePolicyTemporalStateAvailable) {
    frameRatePolicy.ResetTemporalState();
    ++savestateStats.LegacyFrameRatePolicyRestoreCount;
  } else if (!frameRatePolicy.RestoreTemporalState(
                 runtime.FrameRatePolicyTemporalState, &error)) {
    throw std::runtime_error(
        "savestate frame-rate policy restore failed: " + error);
  }
}

void NativeA32WindowSession::RestoreSavestateTopScreenTemporalState(const Oot3dNativeGame::NativeA32SavestateRuntimeState &runtime) {
  auto &uiLifecycleBridge = *uiLifecycleBridgeStorage;
  if (launch.UiProfile !=
      Oot3dNativeGame::Oot3dUiProfile::TopScreen) {
    return;
  }
  if (!runtime.TopScreenTemporalStateAvailable ||
      !runtime.TopScreenTemporalState.ProfileActive) {
    ++savestateStats.LegacyTopScreenTemporalRestoreCount;
    return;
  }
  const auto &state = runtime.TopScreenTemporalState;
  if (state.ProjectionAvailable) {
    uiLifecycleBridge.TopScreenPauseProjection() = state.Projection;
    uiLifecycleBridge.TopScreenPauseProjection().AlternatePage =
        activeTopScreenConfig.MinimapVisible;
  }
  widescreenProjection.TopScreenPausePageRedrawActive =
      state.PausePageRedrawActive;
  widescreenProjection.TopScreenPausePageRedraw.DelayCalls =
      state.PausePageRedrawDelayCalls;
  widescreenProjection.TopScreenPauseDrawRouting
      .NativeTransitionLatched =
      state.PauseDrawNativeTransitionLatched;
  widescreenProjection.TopScreenPauseDrawRouting
      .SuppressionDelayArmed =
      state.PauseDrawSuppressionDelayArmed;
  widescreenProjection.TopScreenPauseDrawRouting
      .SuppressionDelayCommands =
      state.PauseDrawSuppressionDelayCommands;
  nativeCandidateDispatch.TopScreenPauseRoute.PreviousRuntimeMode =
      state.PauseRoutePreviousRuntimeMode;
  nativeCandidateDispatch.TopScreenPauseRoute.TransitionPhase =
      state.PauseRouteTransitionPhase;
  nativeCandidateDispatch.TopScreenPauseRoute.RemainingCalls =
      state.PauseRouteRemainingCalls;
  nativeCandidateDispatch.TopScreenAotPauseRoute.PreviousRuntimeMode =
      state.AotPauseRoutePreviousRuntimeMode;
  nativeCandidateDispatch.TopScreenAotPauseRoute.TransitionPhase =
      state.AotPauseRouteTransitionPhase;
  nativeCandidateDispatch.TopScreenAotPauseRoute.RemainingCalls =
      state.AotPauseRouteRemainingCalls;
  nativeCandidateDispatch.TopScreenTouchCoordinateRoute
      .RuntimeSceneLatch = state.TouchCoordinateRuntimeSceneLatch;
}

void NativeA32WindowSession::RestoreSavestatePicaTextureCache(const Oot3dNativeGame::NativeA32SavestateRuntimeState &runtime) {
  auto &api = *apiPointer;
  if (!runtime.PicaTextureCacheAvailable) {
    ++savestateStats.LegacyPicaTextureCacheRestoreCount;
    return;
  }
  if (!api.RestorePicaTextureCache(
          runtime.PicaTextureCache, &error)) {
    throw std::runtime_error(
        "savestate native PICA texture restore failed: " + error);
  }
  for (const auto &texture : runtime.PicaTextureCache) {
    savestateStats.PicaTextureBytesRestored +=
        texture.PixelBytes.size();
  }
  savestateStats.PicaTexturesRestored +=
      runtime.PicaTextureCache.size();
}

void NativeA32WindowSession::RestoreSavestatePicaColorTargets(const Oot3dNativeGame::NativeA32SavestateRuntimeState &runtime) {
  auto &submissionQueue = *submissionQueueStorage;
  auto &api = *apiPointer;
  if (runtime.PicaGuestFramebuffersAvailable) {
    // Graphics-free state: the targets are decoded from the restored
    // emulated memory at the guest extent and rebuilt at this renderer's
    // resolution, like a fresh renderer reading VRAM.
    auto &process = *processStorage;
    const auto regions = dspHleStorage->PhysicalRegions();
    const auto readPhysical = [&](uint32_t address, size_t size) {
      std::vector<uint8_t> bytes(size);
      for (const auto &region : regions) {
        if (address < region.PhysicalAddress) continue;
        const uint64_t offset = address - region.PhysicalAddress;
        if (offset + size <= region.Size &&
            process.Memory().ReadBytes(region.VirtualAddress + static_cast<uint32_t>(offset), bytes))
          return bytes;
      }
      throw std::runtime_error("savestate guest framebuffer lies outside emulated memory");
    };
    std::vector<Oot3d::Renderer::PicaRenderTargetColorSnapshot> targets = runtime.PicaGuestFramebuffers;
    std::vector<uint32_t> restoredAddresses;
    for (auto &target : targets) {
      const uint32_t width = target.FramebufferWidth;
      const uint32_t height = target.FramebufferHeight;
      const uint8_t colorFormat = target.FramebufferColorFormat;
      const uint32_t colorBytes = colorFormat == 0 ? 4U : colorFormat == 1 ? 3U : 2U;
      target.ColorRgba8 = Fast::Renderer3ds::DecodePicaFramebuffer(
          readPhysical(target.ColorPhysicalAddress, size_t{width} * height * colorBytes), width, height,
          colorFormat);
      const uint32_t depthBytes = Fast::Renderer3ds::PicaDepthFormatBytes(target.FramebufferDepthFormat);
      if (target.DepthPhysicalAddress != 0U && depthBytes != 0U) {
        Fast::Renderer3ds::DecodePicaDepthStencil(
            readPhysical(target.DepthPhysicalAddress, size_t{width} * height * depthBytes), width, height,
            target.FramebufferDepthFormat, target.DepthValues, target.StencilValues);
      } else {
        target.DepthValues.assign(size_t{width} * height, 1.0F);
      }
      restoredAddresses.push_back(target.ColorPhysicalAddress);
      savestateStats.PicaColorTargetBytesRestored += target.ColorRgba8.size();
    }
    if (!api.RestorePicaColorTargets(targets, &error)) {
      throw std::runtime_error("savestate guest framebuffer restore failed: " + error);
    }
    submissionQueue.RestoreGpuColorRenderTargetOwnership(restoredAddresses);
    savestateStats.PicaColorTargetsRestored += restoredAddresses.size();
    return;
  }
  if (!runtime.PicaColorTargetsAvailable) {
    ++savestateStats.LegacyPicaColorTargetRestoreCount;
    return;
  }
  if (!api.RestorePicaColorTargets(
          runtime.PicaColorTargets, &error)) {
    throw std::runtime_error(
        "savestate native PICA color restore failed: " + error);
  }
  std::vector<uint32_t> restoredAddresses;
  restoredAddresses.reserve(runtime.PicaColorTargets.size());
  for (const auto &target : runtime.PicaColorTargets) {
    restoredAddresses.push_back(target.ColorPhysicalAddress);
    savestateStats.PicaColorTargetBytesRestored +=
        target.ColorRgba8.size();
  }
  submissionQueue.RestoreGpuColorRenderTargetOwnership(
      restoredAddresses);
  savestateStats.PicaColorTargetsRestored += restoredAddresses.size();
}

void NativeA32WindowSession::RestoreSavestatePicaPresentationState(const Oot3dNativeGame::NativeA32SavestateRuntimeState &runtime) {
  auto &api = *apiPointer;
  if (!runtime.PicaPresentationStateAvailable) {
    ++savestateStats.LegacyPicaPresentationRestoreCount;
    return;
  }
  if (!api.RestorePicaPresentationState(
          runtime.PicaPresentationState, &error)) {
    throw std::runtime_error(
        "savestate native PICA presentation restore failed: " +
        error);
  }
  for (const auto &image :
       runtime.PicaPresentationState.DisplayImages) {
    savestateStats.PicaDisplayImageBytesRestored +=
        image.ColorRgba8.size();
  }
  savestateStats.PicaDisplayImagesRestored +=
      runtime.PicaPresentationState.DisplayImages.size();
}

void NativeA32WindowSession::RestoreSavestatePicaVisualReplayState(const Oot3dNativeGame::NativeA32SavestateRuntimeState &runtime) {
  if (!runtime.PicaVisualReplayStateAvailable) {
    picaPresentationScheduler.Reset();
    visualContinuityTracker = {};
    preparedVisualTransition.Reset();
    latestVisualFrame.reset();
    previousVisualFrame.reset();
    latestVisualTransitionContinuous = false;
    visualSampleCadence.Reset();
    displayTransfersByOutput.clear();
    lastSubmittedDrawId = 0U;
    lastSelectedTopTransferCompletionId = 0U;
    ++visualContinuityEpoch;
    ++savestateStats.LegacyPicaVisualReplayRestoreCount;
    return;
  }
  Oot3dNativeGame::Oot3dPicaVisualReplayState state;
  if (!Oot3dNativeGame::DecodeOot3dPicaVisualReplayState(
          runtime.PicaVisualReplayState, state, &error) ||
      !picaPresentationScheduler.RestoreState(
          std::move(state.Scheduler)) ||
      !visualContinuityTracker.RestoreState(
          std::move(state.Continuity))) {
    throw std::runtime_error(
        "savestate native PICA visual replay restore failed: " +
        error);
  }
  previousVisualFrame = std::move(state.PreviousFrame);
  latestVisualFrame = std::move(state.LatestFrame);
  latestVisualTransitionContinuous =
      state.LatestTransitionContinuous;
  preparedVisualTransition.Reset();
  visualSampleCadence.Reset();
  if (latestVisualTransitionContinuous &&
      previousVisualFrame.has_value() &&
      latestVisualFrame.has_value()) {
    latestVisualTransitionContinuous =
        preparedVisualTransition.Prepare(*previousVisualFrame,
                                         *latestVisualFrame);
  }
  ++visualContinuityEpoch;
  displayTransfersByOutput =
      std::move(state.DisplayTransfersByOutput);
  lastSelectedTopTransferCompletionId =
      state.LastSelectedTopTransferCompletionId;
  lastSubmittedDrawId = state.LastSubmittedDrawId;
  savestateStats.PicaVisualReplayBytesRestored +=
      runtime.PicaVisualReplayState.size();
}

NativeA32WindowSession::SaveStateOutcome
NativeA32WindowSession::FailSave(std::string message) {
  std::cerr << "oot3d_native_game: " << message << '\n';
  ++savestateStats.SaveFailureCount;
  lastSavestateMessage = std::move(message);
  return SaveStateOutcome::Failed;
}

NativeA32WindowSession::SaveStateOutcome
NativeA32WindowSession::SaveState(const std::filesystem::path &path, bool withSettings,
                                  const std::string *storedSettings) {
  auto &hostServices = *hostServicesStorage;
  auto &frameRatePolicy = *frameRatePolicyStorage;
  auto &process = *processStorage;
  auto &uiLifecycleBridge = *uiLifecycleBridgeStorage;
  auto &submissionQueue = *submissionQueueStorage;
  auto &api = *apiPointer;
  auto &ocarinaText = *ocarinaTextStorage;
  auto &dspHle = *dspHleStorage;
  auto &presentationScheduler = *presentationSchedulerStorage;
  // Barrier: the savestate captures renderer-owned replay state.
  renderStream.Drain();
  // A state holds the native Items labels' own colours, never the ones the
  // HUD button labels cleared for a draw (the next draw clears them again).
  if (wideItemsStorage) wideItemsStorage->RestoreHiddenItemsLabels();
  // Host-owned continuation registers must never escape into a standalone savestate.
  if (ocarinaText.Pending()) return SaveStateOutcome::Deferred;
  if (pauseTransactionStorage->NeedsExecution()) return SaveStateOutcome::Deferred;
  if (systemPageStorage->Pending() || widescreenProjection.PendingTopScreenPauseChildRestore.has_value())
    return SaveStateOutcome::Deferred;
  if (itemDescriptionStorage->Pending()) return SaveStateOutcome::Deferred;
  if (Oot3dNativeGame::NativeActorVisibilityHasPendingRestore(widescreenProjection.ActorVisibility))
    return SaveStateOutcome::Deferred;
  if (objectBankStorage->Pending()) return SaveStateOutcome::Deferred;
  // The temporary rain count and the outer weather frame are host-held.
  if (rainStorage->Pending()) return SaveStateOutcome::Deferred;
  if (titleSession && titleSession->SavestateCapturePending()) return SaveStateOutcome::Deferred;
  const auto started = std::chrono::steady_clock::now();
  Oot3dNativeGame::NativeA32SavestateRuntimeState runtime;
  runtime.FrameCount = frameCount;
  runtime.RefreshTickRemainder = refreshTickRemainder;
  runtime.NextVblankTick = nextVblankTick;
  runtime.ProcessRunKind = static_cast<uint32_t>(processResult.Kind);
  runtime.GameplayClockAvailable = true;
  runtime.GameplayTiming = frameRateContract.Mode;
  runtime.GameplayClock =
      frameRatePolicy.GameplayClock().CaptureState();
  runtime.PresentationSchedulerAvailable = true;
  runtime.PresentationScheduler = presentationScheduler.CaptureState();
  runtime.FrameRatePolicyTemporalStateAvailable = true;
  runtime.FrameRatePolicyTemporalState =
      frameRatePolicy.CaptureTemporalState();
  runtime.TopScreenTemporalStateAvailable = true;
  auto &topScreenState = runtime.TopScreenTemporalState;
  topScreenState.ProjectionAvailable = true;
  topScreenState.Projection = uiLifecycleBridge.TopScreenPauseProjection();
  topScreenState.ProfileActive =
      launch.UiProfile == Oot3dNativeGame::Oot3dUiProfile::TopScreen;
  topScreenState.PausePageRedrawActive =
      widescreenProjection.TopScreenPausePageRedrawActive;
  topScreenState.PausePageRedrawDelayCalls =
      widescreenProjection.TopScreenPausePageRedraw.DelayCalls;
  topScreenState.PauseDrawNativeTransitionLatched =
      widescreenProjection.TopScreenPauseDrawRouting
          .NativeTransitionLatched;
  topScreenState.PauseDrawSuppressionDelayArmed =
      widescreenProjection.TopScreenPauseDrawRouting.SuppressionDelayArmed;
  topScreenState.PauseDrawSuppressionDelayCommands =
      widescreenProjection.TopScreenPauseDrawRouting
          .SuppressionDelayCommands;
  topScreenState.PauseRoutePreviousRuntimeMode =
      nativeCandidateDispatch.TopScreenPauseRoute.PreviousRuntimeMode;
  topScreenState.PauseRouteTransitionPhase =
      nativeCandidateDispatch.TopScreenPauseRoute.TransitionPhase;
  topScreenState.PauseRouteRemainingCalls =
      nativeCandidateDispatch.TopScreenPauseRoute.RemainingCalls;
  topScreenState.AotPauseRoutePreviousRuntimeMode =
      nativeCandidateDispatch.TopScreenAotPauseRoute.PreviousRuntimeMode;
  topScreenState.AotPauseRouteTransitionPhase =
      nativeCandidateDispatch.TopScreenAotPauseRoute.TransitionPhase;
  topScreenState.AotPauseRouteRemainingCalls =
      nativeCandidateDispatch.TopScreenAotPauseRoute.RemainingCalls;
  topScreenState.TouchCoordinateRuntimeSceneLatch =
      nativeCandidateDispatch.TopScreenTouchCoordinateRoute
          .RuntimeSceneLatch;
  // Presentation state (visual replay, interpolation targets, display
  // images) is not the game moment: the restoring session starts its
  // presentation afresh and the next guest frame rebuilds it.
  // Graphics-free state, like an Azahar state after its rasterizer flush:
  // the game's render targets (the native namespace) are written at their
  // native extent and formats into the saved copy of emulated memory (VRAM),
  // and only their identities travel. GPU copies the game made are already in
  // memory (the memory capture resolves deferred writes). No texture cache,
  // interpolation target or display image is saved: the restoring renderer
  // rebuilds them from memory and the next frame.
  {
    std::vector<Oot3d::Renderer::PicaRenderTargetColorSnapshot> targets;
    if (!api.CapturePicaColorTargets(targets, &error)) {
      return FailSave("native PICA color capture failed: " + error);
    }
    const auto regions = dspHleStorage->PhysicalRegions();
    const auto virtualAddress = [&](uint32_t address, size_t size) -> std::optional<uint32_t> {
      for (const auto &region : regions) {
        if (address < region.PhysicalAddress) continue;
        const uint64_t offset = address - region.PhysicalAddress;
        if (offset + size <= region.Size) return region.VirtualAddress + static_cast<uint32_t>(offset);
      }
      return std::nullopt;
    };
    try {
      for (auto &target : targets) {
        if (target.RenderTargetNamespace != kNativeDependencyRenderTargetNamespace) continue;
        if (target.RenderScalePermille != Fast::Renderer3ds::kPicaGuestExtentRenderScalePermille ||
            target.ImageWidth != target.FramebufferWidth || target.ImageHeight != target.FramebufferHeight) {
          return FailSave("native PICA color capture is not at the guest extent");
        }
        auto color = Fast::Renderer3ds::EncodePicaFramebuffer(
            target.ColorRgba8, target.ImageWidth, target.ImageHeight, target.FramebufferWidth,
            target.FramebufferHeight, target.FramebufferColorFormat);
        const auto colorAddress = virtualAddress(target.ColorPhysicalAddress, color.size());
        if (!colorAddress) return FailSave("native PICA color target lies outside emulated memory");
        savestateStats.PicaColorTargetBytesCaptured += color.size();
        runtime.GuestMemoryOverlays.push_back({*colorAddress, std::move(color)});
        if (target.DepthPhysicalAddress != 0U &&
            Fast::Renderer3ds::PicaDepthFormatBytes(target.FramebufferDepthFormat) != 0U &&
            target.DepthValues.size() == size_t{target.ImageWidth} * target.ImageHeight) {
          auto depth = Fast::Renderer3ds::EncodePicaDepthStencil(
              target.DepthValues, target.StencilValues, target.ImageWidth, target.ImageHeight,
              target.FramebufferDepthFormat);
          const auto depthAddress = virtualAddress(target.DepthPhysicalAddress, depth.size());
          if (!depthAddress) return FailSave("native PICA depth target lies outside emulated memory");
          runtime.GuestMemoryOverlays.push_back({*depthAddress, std::move(depth)});
        }
        target.ColorRgba8.clear();
        target.DepthValues.clear();
        target.StencilValues.clear();
        runtime.PicaGuestFramebuffers.push_back(std::move(target));
      }
    } catch (const std::exception &exception) {
      return FailSave(std::string("native PICA framebuffer encode failed: ") + exception.what());
    }
    runtime.PicaGuestFramebuffersAvailable = true;
    savestateStats.PicaColorTargetsCaptured += runtime.PicaGuestFramebuffers.size();
  }
  if (storedSettings != nullptr) {
    runtime.HostSettingsAvailable = true;
    runtime.HostSettingsJson = *storedSettings;
  } else if (withSettings) {
    runtime.HostSettingsAvailable = true;
    runtime.HostSettingsJson =
        Oot3dNativeGame::CaptureSavestateSettings(SavestateSettingsOwners());
  }
  Oot3dNativeGame::NativeA32SavestateIoResult ioResult;
  if (!Oot3dNativeGame::SaveNativeA32State(
          path, savestateCompatibility, runtime, process, hostServices,
          picaFrontend, submissionQueue, dspHle, &ioResult, &error)) {
    return FailSave("savestate save failed: " + error);
  }
  audioOutputDiagnostics.Checkpoint("state-saved", frameCount,
      dspStats.SamplesMixed, audioPlayer ? audioPlayer->OutputUnderruns() : 0U);
  ++savestateStats.SaveCount;
  savestateStats.SaveBytes += ioResult.FileBytes;
  savestateStats.LastSemanticFingerprint = ioResult.SemanticFingerprint;
  savestateStats.SaveSeconds += SecondsSince(started);
  savestateStats.CaptureSeconds += ioResult.CaptureSeconds;
  savestateStats.EncodeSeconds += ioResult.EncodeSeconds;
  savestateStats.WriteSeconds += ioResult.IoSeconds;
  std::cout << "oot3d_native_game: saved state at frame " << frameCount
            << " to " << path.string() << '\n';
  lastSavestateMessage.clear();
  return SaveStateOutcome::Saved;
}

bool NativeA32WindowSession::LoadState(const std::filesystem::path &path,
                                       bool applySettings) {
  auto &hostServices = *hostServicesStorage;
  auto &process = *processStorage;
  auto &uiLifecycleBridge = *uiLifecycleBridgeStorage;
  auto &submissionQueue = *submissionQueueStorage;
  auto &api = *apiPointer;
  auto &ocarinaText = *ocarinaTextStorage;
  auto &n64UiRenderer = *n64UiRendererStorage;
  auto &dspHle = *dspHleStorage;
  auto &realtimePacer = *realtimePacerStorage;
  // Barrier: loading resets renderer-owned state.
  renderStream.Drain();
  const auto started = std::chrono::steady_clock::now();
  Oot3dNativeGame::NativeA32SavestateRuntimeState runtime;
  Oot3dNativeGame::NativeA32SavestateIoResult ioResult;
  if (!Oot3dNativeGame::LoadNativeA32State(
          path, savestateCompatibility, runtime, process, hostServices,
          picaFrontend, submissionQueue, dspHle, &ioResult, &error)) {
    std::cerr << "oot3d_native_game: savestate load failed: " << error
              << '\n';
    lastSavestateMessage = error;
    return false;
  }
  // Settings first: the renderer restore below rebuilds the saved content at
  // the scale they select.
  ApplyLoadedSavestateSettings(runtime, applySettings);
  Oot3dNativeGame::ResetOot3dTypedGameplayTransientState();
  Oot3dNativeGame::ResetNativeActorVisibilityAfterStateLoad(widescreenProjection.ActorVisibility);
  picaCompositionTracker.Reset();
  if (titleSession) titleSession->Reset();
  oot3dRumbleEvents.Reset();
  nativeControlPollingState.Rumble.Clear();
  widescreenProjection.Projection.PendingSceneFrustum.reset();
  const auto restoredGravity = hostServices.HidRuntimeProfile().LastAccelerometer;
  nativeControlPollingState.VirtualMotion.RestoreGravity(
      {static_cast<float>(restoredGravity[0]), static_cast<float>(restoredGravity[1]),
       static_cast<float>(restoredGravity[2])});
  nativeControlPollingState.PendingMouseDeltaX = 0;
  nativeControlPollingState.PendingMouseDeltaY = 0;
  nativeControlPollingState.PendingInputSeconds = 0.0;
  ApplySelectedUiProfile();
  if (!api.ResetPicaState(&error)) {
    throw std::runtime_error(
        "native PICA reset after savestate load failed: " + error);
  }
  if (titleRenderBackend != nullptr &&
      !titleRenderBackend->ResetTitleState(&error)) {
    throw std::runtime_error(
        "OOT3D renderer reset after savestate load failed: " + error);
  }
  RestoreSavestatePicaTextureCache(runtime);
  RestoreSavestatePicaColorTargets(runtime);
  RestoreSavestatePicaPresentationState(runtime);
  if (audioPlayer != nullptr && audioPlayer->IsInitialized()) {
    audioPlayer->Flush();
  }
  frameCount = runtime.FrameCount;
  refreshTickRemainder = runtime.RefreshTickRemainder;
  nextVblankTick = runtime.NextVblankTick;
  processResult = {};
  processResult.Kind = static_cast<Oot3dNativeGame::NativeA32ProcessRunKind>(
      runtime.ProcessRunKind);
  RestoreSavestateTiming(runtime);
  picaFrontend.SetPacketSink(&submissionQueue);
  uiLifecycleBridge.ResetAfterStateLoad(frameCount);
  hdFonts.Reset();
  ocarinaText.Reset();
  pauseTransactionStorage->Reset();
  systemPageStorage->Reset();
  itemDescriptionStorage->Reset();
  wideItemsStorage->Reset();
  if (visionsStorage) visionsStorage->Reset();
  if (reframedFileSelectStorage) reframedFileSelectStorage->Reset();
  gameplayStorage->Reset();
  // Saves wait for an in-flight native load or free, so the loaded memory
  // (its extra-slot page included) is the whole object bank state.
  objectBankStorage->Reset();
  rainStorage->Reset();
  PublishTopScreenUiConfig();
  widescreenProjection.TopScreenPauseDrawRouting = {};
  widescreenProjection.TopScreenPausePageRedraw = {};
  widescreenProjection.TopScreenPausePageRedrawActive = false;
  widescreenProjection.TopScreenPausePageCompositionCalls = 0U;
  widescreenProjection.TopScreenPausePageRedraws = 0U;
  widescreenProjection.TopScreenPausePageRedrawSkips = 0U;
  widescreenProjection.PendingTopScreenPauseChildRestore.reset();
  nativeCandidateDispatch.TopScreenInput = {};
  nativeCandidateDispatch.TopScreenInputClock.Reset();
  nativeCandidateDispatch.TopScreenGameplayActionRuntime = {};
  nativeCandidateDispatch.PreviousTopScreenButtons = 0U;
  nativeCandidateDispatch.StartButtonLatch = {};
  nativeCandidateDispatch.TopScreenStartRouting = {};
  nativeCandidateDispatch.TopScreenVersionChoiceReveal = {};
  nativeCandidateDispatch.TopScreenPauseSystemOpen = {};
  nativeCandidateDispatch.TopScreenViewportDrawPhase = 0U;
  nativeCandidateDispatch.TopScreenViewportDrawArgument = 0U;
  nativeCandidateDispatch.TopScreenOverlayViewportDrawPhase = 0U;
  nativeCandidateDispatch.TopScreenTouchCoordinateUpdatePhase = 0U;
  nativeCandidateDispatch.TopScreenAlternateRendererRestore.reset();
  nativeCandidateDispatch.TopScreenPauseRoute = {};
  nativeCandidateDispatch.TopScreenTouchCoordinateRoute = {};
  nativeCandidateDispatch.TopScreenRendererVisibilityRoute = {};
  nativeCandidateDispatch.TopScreenGameOverDrawPhase = 0U;
  nativeCandidateDispatch.TopScreenVisionsRouted = false;
  nativeCandidateDispatch.TopScreenVisionsFadeStep = 0;
  nativeCandidateDispatch.TopScreenVisionsDrawPhase = 0U;
  nativeCandidateDispatch.TopScreenPauseController = {};
  nativeCandidateDispatch.TopScreenPauseControllerDrawPhase = 0U;
  nativeCandidateDispatch.TopScreenPauseControllerVisibleRenderers = {};
  nativeCandidateDispatch.TopScreenItems.PendingSelection = 0U;
  nativeCandidateDispatch.TopScreenItems.PreviousSelectionButtons = 0U;
  nativeCandidateDispatch.TopScreenItems.PreviousSelectionPressed = 0U;
  nativeCandidateDispatch.TopScreenCamera = {};
  nativeCandidateDispatch.TopScreenCameraInput.Reset();
  Oot3dNativeGame::ApplyTopScreenFreeCameraConfig(
      nativeCandidateDispatch.TopScreenCamera.Camera,
      activeTopScreenConfig);
  nativeCandidateDispatch.TopScreenExtendedCameraActive = false;
  RestoreSavestateTopScreenTemporalState(runtime);
  sceneViewProbe.Reset();
  sceneEnvironment->ObserveScene(std::nullopt);
  Fast::Extension::GrassInteractionBridge::Instance().Reset();
  temporalEventLedger.Reset();
  lastPublishedSceneViewSerial = 0;
  n64UiRenderer.Release();
  picaPresentationScheduler.Reset();
  visualContinuityTracker = {};
  preparedVisualTransition.Reset();
  latestVisualFrame.reset();
  previousVisualFrame.reset();
  latestVisualTransitionContinuous = false;
  visualFrameSampleScratch = {};
  displayTransfersByOutput.clear();
  drainedDraws.clear();
  lastSubmittedDrawId = 0;
  lastSelectedTopTransferCompletionId = 0;
  menuPageHold.Reset();
  modeChoiceClose.Reset();
  ++visualContinuityEpoch;
  RestoreSavestatePicaVisualReplayState(runtime);
  pcmContinuityDiagnostics = {};
  audioOutputDiagnostics.Checkpoint("state-loaded", frameCount,
      dspStats.SamplesMixed, audioPlayer ? audioPlayer->OutputUnderruns() : 0U, true);
  realtimePacer.ResetDeadline();
  lastPresentationTime = std::chrono::steady_clock::now();
  ++savestateStats.LoadCount;
  savestateStats.LoadBytes += ioResult.FileBytes;
  savestateStats.LoadSeconds += SecondsSince(started);
  savestateStats.ReadSeconds += ioResult.IoSeconds;
  savestateStats.DecodeSeconds += ioResult.DecodeSeconds;
  savestateStats.RestoreSeconds += ioResult.RestoreSeconds;
  std::cout << "oot3d_native_game: loaded state at frame " << frameCount
            << " from " << path.string() << '\n';
  return true;
}

void NativeA32WindowSession::ApplyLoadedSavestateSettings(
    const Oot3dNativeGame::NativeA32SavestateRuntimeState &runtime,
    bool applySettings) {
  lastSavestateMessage.clear();
  if (!applySettings) return;
  if (!runtime.HostSettingsAvailable) {
    lastSavestateMessage = "this state has no saved settings; current settings kept";
    std::cout << "oot3d_native_game: savestate settings: none stored\n";
    return;
  }
  const auto applied = Oot3dNativeGame::ApplySavestateSettings(
      runtime.HostSettingsJson, SavestateSettingsOwners());
  for (const auto &line : applied.Lines) {
    std::cout << "oot3d_native_game: savestate settings: " << line << '\n';
    lastSavestateMessage += (lastSavestateMessage.empty() ? "" : "\n") + line;
  }
  if (topScreenConfigRuntime != nullptr) ApplyTopScreenConfigSnapshot();
}

Oot3dNativeGame::SavestateSettingsOwners
NativeA32WindowSession::SavestateSettingsOwners() const {
  return {launch.UiProfile == Oot3dNativeGame::Oot3dUiProfile::TopScreen
              ? topScreenConfigRuntime
              : nullptr,
          controlConfigRuntime,
          languageSettings,
          titleSession ? std::string(titleSession->SavestateSettingsNotice())
                       : std::string{},
          titleSession ? std::string(titleSession->PipelineCacheNamespace())
                       : std::string{},
          titleSession ? std::function<std::optional<nlohmann::json>()>(
                             [session = titleSession.get()] {
                               return session->CaptureSavestateTitleSettings();
                             })
                       : nullptr,
          titleSession
              ? std::function<bool(const nlohmann::json &, std::string *)>(
                    [session = titleSession.get()](
                        const nlohmann::json &settings, std::string *error) {
                      return session->ApplySavestateTitleSettings(settings,
                                                                  error);
                    })
              : nullptr};
}

void NativeA32WindowSession::ServiceCheats() {
  auto &memory = processStorage->Memory();
  const auto word = [&](uint32_t address) {
    uint32_t value = 0;
    return memory.Read32(address, &value) ? value : 0U;
  };
  const auto byte = [&](uint32_t address) {
    uint8_t value = 0;
    return memory.Read8(address, &value) ? value : uint8_t{0};
  };
  const auto pointer = [](uint32_t value) { return value >= 0x08000000U && value < 0x40000000U && (value & 3U) == 0U; };
  // TRIAEVUM_PAD_TRACE=1: every step of Majora's dialogue box (window of the
  // UI context 0x6B3700), to tell a line that ran out from one cut short.
  static const bool traceDialog = std::getenv("TRIAEVUM_PAD_TRACE") != nullptr;
  if (traceDialog && titleSession != nullptr &&
      std::string_view(titleSession->GameName()) == "Majora's Mask 3D") {
    static std::array<uint32_t, 4> last{};
    const uint32_t window = word(0x006B372CU);
    if (pointer(window)) {
      const std::array<uint32_t, 4> now{word(window + 0x3DCU), word(window + 0x3B8U), word(window + 0x3F4U),
                                        word(window + 0x404U)};
      if (now != last) {
        last = now;
        std::fprintf(stderr,
                     "TRIAEVUM_DIALOG frame=%u message=%04x state=%u kind=%u text=%08x wait=%08x page=%u/%u line=%u char=%u\n",
                     static_cast<unsigned>(frameCount), now[2] & 0xFFFFU, now[0], word(window + 0x3F0U), now[1],
                     word(window + 0x3B4U), now[3], word(window + 0x408U), word(window + 0x384U),
                     word(window + 0x388U));
        // What the game's text reader (0x6B3738) made of the message: archive,
        // language, memory pool, parts read, and the first of them.
        const uint32_t parts = word(0x006B3764U);
        const uint32_t list = word(0x006B3760U);
        std::fprintf(stderr, "TRIAEVUM_DIALOG_PARTS archive=%08x size=%u stride=%u language=%u pool=%08x/%u used=%u parts=%u error=%08x",
                     word(0x006B3744U), word(0x006B374CU), word(0x006B3750U), word(0x006B3728U), word(0x006B3754U),
                     word(0x006B3758U), word(0x006B375CU), parts, word(0x006B377CU));
        for (uint32_t i = 0; i < parts && i < 8U && pointer(list); ++i) {
          const uint32_t part = word(list + i * 4U);
          std::fprintf(stderr, " %08x:%08x,%08x", word(part), word(part + 4U), word(part + 8U));
        }
        std::fputc('\n', stderr);
      }
    }
  }
  // Only while a file is being played: not the title's demo, a file being
  // chosen or a scene still loading.
  const bool mm3d = titleSession != nullptr;
  uint32_t player = 0;
  if (!mm3d) {
    const uint32_t play = word(0x005043E0U);
    if (!pointer(play) || byte(play + 0x100U) != 3U || byte(play + 0x101U) != 2U ||
        word(Oot3dNativeGame::Cheats::kOot3d.Save + 0x14E4U) != 0U)
      return;
    player = word(play + 0x20ACU);
  } else {
    if (std::string_view(titleSession->GameName()) != "Majora's Mask 3D") return;
    const uint32_t view = word(0x00656B5CU);
    if (!pointer(view)) return;
    const uint32_t play = view - 0x1F8U;
    if (byte(play + 0x13DU) != 4U || byte(play + 0x13CU) != 2U || word(play + 0x4A8U) != play ||
        word(Oot3dNativeGame::Cheats::kMm3d.Save + 0x1361CU) != 0U)
      return;
    player = word(play + 0x20DCU);
  }
  if (!pointer(player)) return;
  Oot3dNativeGame::Cheats::Apply(memory, mm3d ? Oot3dNativeGame::Cheats::kMm3d : Oot3dNativeGame::Cheats::kOot3d,
                                 player, nativeControlPollingState.MoonJumpHeld);
}

#if defined(__PROSPERO__)
namespace {
struct RecorderPlace {
  const TriaevumRecorder::Layout *Layout;
  uint32_t Play = 0, Player = 0;
};
RecorderPlace FindRecorderPlace(Oot3dNativeGame::NativeA32Memory &memory, bool mm3d) {
  const TriaevumRecorder::Reader<Oot3dNativeGame::NativeA32Memory> read{memory};
  RecorderPlace place{mm3d ? &TriaevumRecorder::kMm3d : &TriaevumRecorder::kOot3d};
  if (!mm3d) {
    place.Play = read.Word(0x005043E0U);
    if (!TriaevumRecorder::Pointer(place.Play) || read.Byte(place.Play + 0x100U) != 3U) place.Play = 0U;
  } else {
    const uint32_t view = read.Word(0x00656B5CU);
    place.Play = TriaevumRecorder::Pointer(view) ? view - 0x1F8U : 0U;
    if (place.Play != 0U && read.Word(place.Play + 0x4A8U) != place.Play) place.Play = 0U;
  }
  if (place.Play != 0U) place.Player = read.Word(place.Play + (mm3d ? 0x20DCU : 0x20ACU));
  return place;
}
} // namespace

void NativeA32WindowSession::ServiceRecorder() {
  auto &memory = processStorage->Memory();
  const auto place = FindRecorderPlace(memory, titleSession != nullptr);
  TriaevumRecorder::Observe(memory, *place.Layout, static_cast<uint32_t>(frameCount), place.Play, place.Player,
                            nativeControlPollingState.TracedPadButtons, inGameMenuStorage && inGameMenuStorage->HoldsGame());
}

std::string NativeA32WindowSession::WriteProblemReport() {
  auto &memory = processStorage->Memory();
  const auto place = FindRecorderPlace(memory, titleSession != nullptr);
  const auto &on = Oot3dNativeGame::Cheats::Active();
  const unsigned cheats = (on.Rupees ? 1U : 0U) | (on.Health ? 2U : 0U) | (on.Magic ? 4U : 0U) | (on.Items ? 8U : 0U) |
                          (on.MoonJump ? 16U : 0U) | (on.Speed ? 32U : 0U);
  return TriaevumRecorder::WriteReport(memory, *place.Layout, static_cast<uint32_t>(frameCount), place.Play,
                                       place.Player, cheats);
}
#endif

void NativeA32WindowSession::ServiceTitlePoint() {
  auto &hostServices = *hostServicesStorage;
  if (titlePointPhase == TitlePointPhase::Waiting) {
    // Once a save file was read, the game's memory holds a copy of it that
    // would be out of date later: no point is kept then.
    if (hostServices.SaveFileOpened()) {
      titlePointPhase = TitlePointPhase::Off;
      std::fprintf(stderr, "TRIAEVUM_TITLE_POINT result=too_late frame=%u\n", frameCount);
      return;
    }
    const auto outcome = SaveState(titlePointPath, false);
    if (outcome == SaveStateOutcome::Deferred) return;
    titlePointPhase = outcome == SaveStateOutcome::Saved ? TitlePointPhase::Ready : TitlePointPhase::Off;
    std::fprintf(stderr, "TRIAEVUM_TITLE_POINT result=%s frame=%u %s\n",
                 outcome == SaveStateOutcome::Saved ? "kept" : "failed", frameCount, lastSavestateMessage.c_str());
    // The write is not a slow frame of the game.
    realtimePacerStorage->ResetDeadline();
    lastPresentationTime = std::chrono::steady_clock::now();
    return;
  }
  if (!titleReturnRequested) return;
  // Never cut a save short: let the game finish the file it has open.
  constexpr uint32_t kMaximumWaitFrames = 600U;
  if (hostServices.SaveFileOpenNow() && ++titleReturnWaitFrames <= kMaximumWaitFrames) return;
  titleReturnRequested = false;
  const bool busy = std::exchange(titleReturnWaitFrames, 0U) > kMaximumWaitFrames;
  const bool returned = !busy && titlePointPhase == TitlePointPhase::Ready && LoadState(titlePointPath, false);
  if (returned && titleSession) titleSession->ResetToStart();
  std::fprintf(stderr, "TRIAEVUM_TITLE_POINT result=%s\n", returned ? "returned" : busy ? "save_busy" : "return_failed");
  if (!returned)
    Fast::Extension::PostHostNotice(busy ? std::string("The game is still saving. Try again in a moment.")
                                         : "Could not return to the title screen: " + lastSavestateMessage, true);
}

void NativeA32WindowSession::ServiceSavestateRequests() {
  auto request = savestateLibrary->TakeRequest();
  if (!request.has_value()) return;
  const auto report = [&](bool success, std::string message) {
    std::cout << "oot3d_native_game: savestate request "
              << (success ? "succeeded" : "failed") << ": " << message << '\n';
    Fast::Extension::PostHostNotice(message, !success);
    savestateLibrary->Report(success, std::move(message));
  };
  const auto fileName = [](const std::filesystem::path &path) {
    const auto text = path.filename().u8string();
    return std::string(text.begin(), text.end());
  };
  if (request->Kind == Oot3dNativeGame::SavestateRequestKind::Save) {
    const auto path = savestateLibrary->SaveRequestPath(*request);
    std::error_code directoryError;
    std::filesystem::create_directories(path.parent_path(), directoryError);
    if (directoryError) {
      report(false, "Save state failed: cannot create the folder (" +
                        directoryError.message() + ")");
      return;
    }
    switch (SaveState(path, request->WithSettings)) {
    case SaveStateOutcome::Deferred:
      ++savestateStats.SaveDeferralCount;
      savestateLibrary->Request(*request);  // Retried at the next boundary.
      return;
    case SaveStateOutcome::Failed:
      report(false, "Save state failed: " + lastSavestateMessage);
      return;
    case SaveStateOutcome::Saved:
      savestateLibrary->SetLastState(path);
      report(true, std::string(request->WithSettings ? "State and settings saved: "
                                                     : "State saved: ") +
                       fileName(path) +
                       (request->WithSettings && titleSession &&
                                !titleSession->SavestateSettingsNotice().empty()
                            ? "\n" + std::string(titleSession->SavestateSettingsNotice())
                            : std::string{}));
      return;
    }
    return;
  }
  const auto path = request->Path.empty() ? savestateLibrary->LastState()
                                          : std::optional(request->Path);
  if (!path.has_value()) {
    report(false, "No save state to load yet");
    return;
  }
  std::error_code existsError;
  if (!std::filesystem::is_regular_file(*path, existsError)) {
    report(false, "Save state not found: " + fileName(*path));
    return;
  }
  if (!LoadState(*path, request->WithSettings)) {
    report(false, "Load failed: " + lastSavestateMessage);
    return;
  }
  savestateLibrary->SetLastState(*path);
  std::string message = (request->WithSettings ? "State and settings loaded: "
                                               : "State loaded: ") +
                        fileName(*path);
  if (!lastSavestateMessage.empty()) message += "\n" + lastSavestateMessage;
  report(true, std::move(message));
}

} // namespace Oot3dA32Window
