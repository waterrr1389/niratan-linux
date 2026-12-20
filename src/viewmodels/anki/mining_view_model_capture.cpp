// SPDX-License-Identifier: GPL-3.0-or-later
//
// The video capture a mining attempt runs between preflight and the add,
// following Features/Popup/PopupView.swift (mineEntry, miningContextProvider)
// and Features/Video/VideoMiningCoordinator.swift (context and the media
// directory). The request carries the video's document state and the saved
// settings; the capture keeps the still/clip naming and failure messages in
// viewmodels/anki/video_mining_capture.cpp.
//
// The capture is stored in State before start, because start may complete
// inline. setContext (a reader context) drops the pending capture and the
// queued mines; a new or cleared video context does not, because the page
// answers a screenshot only after mpv has written it, by which time the cue
// may have moved on or the popup may have closed. The screenshot signal is
// emitted from this model; the page writes the still and answers through
// screenshotFinished(ok).
//
// One capture answers one screenshot per model, so a mine that arrives while
// another capture is pending waits in a FIFO queue and starts only after the
// pending capture has been answered and added. Each queued mine keeps the
// video context it saw, and a closed popup's model may outlive its capture.

#include "viewmodels/anki/mining_view_model_internal.h"

#include <QString>

#include <functional>
#include <optional>
#include <string>
#include <utility>

#include "services/anki/mining_gate.h"
#include "viewmodels/anki/video_mining_capture_start.h"

namespace niratan::viewmodels {

void MiningViewModel::State::start_video_capture(
    MiningViewModel& owner, const VideoContext& context, anki::MiningAttempt attempt,
    std::function<void(anki::AnkiMiningResult)> finish) {
    if (capture) {
        pending_video_mines.push_back({context, std::move(attempt), std::move(finish)});
        return;
    }

    const auto& settings = backend->config.settings();

    VideoMiningCaptureRequest request;
    request.video_path = context.path;
    request.title = context.title;
    request.file_name = context.path.section(QLatin1Char('/'), -1);
    request.audio_stream_index = context.audio_stream_index;
    request.selection = context.selection;
    request.subtitle_delay = context.subtitle_delay;
    request.duration = context.duration;
    request.capture_screenshot = anki::needs_video_screenshot(settings.field_mappings);
    request.capture_audio_clip = anki::needs_video_audio_clip(settings.field_mappings);
    request.compress_screenshot = settings.compress_images;
    request.image_format = settings.image_compression_format;
    request.screenshot_quality = settings.image_compression_quality;
    request.audio_format = settings.audio_compression_format;
    request.audio_bitrate_kbps = settings.audio_compression_bitrate_kbps;
    request.animated_avif_maximum_height = settings.animated_avif_maximum_height;
    request.animated_avif_frames_per_second = settings.animated_avif_frames_per_second;
    request.ffmpeg_path = ffmpeg;

    auto pending = make_video_capture(
        [backend = backend](std::function<void(std::optional<std::string>)> complete) {
            backend->mining.media_directory([complete = std::move(complete)](auto directory) {
                complete(directory ? std::optional<std::string>(directory->string())
                                   : std::optional<std::string>{});
            });
        },
        [&owner](const QString& path) { emit owner.screenshotRequested(path); });
    auto* active = pending.get();
    capture = std::move(pending);
    active->start(request,
                  [this, &owner, backend = backend, attempt = std::move(attempt),
                   finish = std::move(finish)](anki::MiningContext context) mutable {
                      // The capture may finish inline from its own start; move it out
                      // before the add and the next capture, which may start right away,
                      // so it is never destroyed from its own completion.
                      if (auto finished = std::move(capture)) {
                          finished.release()->deleteLater();
                      }
                      attempt.context = std::move(context);
                      backend->mining.mine(std::move(attempt), std::move(finish));
                      start_next_video_mine(owner);
                  });
}

void MiningViewModel::State::start_next_video_mine(MiningViewModel& owner) {
    if (capture || pending_video_mines.empty()) {
        return;
    }
    PendingVideoMine next = std::move(pending_video_mines.front());
    pending_video_mines.pop_front();
    start_video_capture(owner, next.video, std::move(next.attempt), std::move(next.finish));
}

}  // namespace niratan::viewmodels
