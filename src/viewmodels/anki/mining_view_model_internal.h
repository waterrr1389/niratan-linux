// SPDX-License-Identifier: GPL-3.0-or-later
//
// The shared implementation of MiningViewModel: the AnkiConnect transport
// wrapper, the backend shared by every host (saved words, active settings and
// media cache), and the per-host State. Split out so the capture and sasayaki
// splits reach the same backend and document state without widening
// mining_view_model.h.

#pragma once

#include <QDate>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVariantMap>

#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "services/anki/anki_config.h"
#include "services/anki/anki_connect.h"
#include "services/anki/card_count.h"
#include "services/anki/duplicate_lookup.h"
#include "services/anki/mining.h"
#include "services/audio/web_audio_download.h"
#include "services/dictionary/dictionary_media.h"
#include "services/dictionary/term_dictionaries.h"
#include "services/profiles/profile_repository.h"
#include "services/storage/app_paths.h"
#include "viewmodels/anki/anki_queue_backend.h"
#include "viewmodels/anki/mining_view_model.h"
#include "viewmodels/anki/video_mining_capture.h"

namespace niratan::viewmodels {
namespace detail {

// A result replaces the pending toast, which goes by itself only when none
// comes. A failure is a sentence to read.
inline int toast_lifetime_ms(const QString& status) {
    if (status == u"pending") {
        return 15000;
    }
    return status == u"failed" ? 6000 : 2200;
}

// New requests can move to a different transport without losing callbacks
// already pending on the previous client.
class MiningConnection : public anki::AnkiConnectClient {
   public:
    using AnkiConnectClient::AnkiConnectClient;

    void send(std::string action, std::optional<QJsonObject> params, Callback callback) {
        ++pending_;
        request(std::move(action), std::move(params),
                [this, callback = std::move(callback)](anki::AnkiConnectResult result) {
                    --pending_;
                    if (retired_ && pending_ == 0) {
                        deleteLater();
                    }
                    if (callback) {
                        callback(std::move(result));
                    }
                });
    }

    void retire() {
        retired_ = true;
        if (pending_ == 0) {
            deleteLater();
        }
    }

   private:
    std::size_t pending_ = 0;
    bool retired_ = false;
};

// Reads the active profile's stored Anki configuration and moves new
// requests to a client for its transport when the address or API key changed.
inline void reload_connection(anki::AnkiConfigStore& config,
                              const profiles::ProfileRepository& repository,
                              anki::AnkiConnectConfig& connection, MiningConnection*& client,
                              QObject& clients) {
    config = anki::AnkiConfigStore(storage::data_root(), repository);
    config.load();
    const auto& transport = config.settings().transport;
    const auto url = transport && transport->url ? *transport->url : std::string{};
    const auto api_key = transport ? transport->api_key : std::nullopt;
    if (!client || connection.url != url || connection.api_key != api_key) {
        if (client) {
            client->retire();
        }
        connection.url = url;
        connection.api_key = api_key;
        client = new MiningConnection(connection, &clients);
    }
}

// Hosts share the saved words, active Anki settings and media cache. Toasts
// and document context belong to each host.
class MiningBackend {
   public:
    explicit MiningBackend(profiles::ProfileRepository profile_repository)
        : repository(std::move(profile_repository)) {
        load_settings();
    }

    void load_settings() {
        // The settings page persists every edit, so read the current profile
        // without saving a stale outgoing snapshot.
        reload_connection(config, repository, connection, client, clients);
    }

    std::string repository_profile_id() {
        if (auto current = profiles::ProfileRepository::at_data_root()) {
            repository = std::move(*current);
        }
        return repository.active_profile().id;
    }

    void refresh_settings() {
        repository_profile_id();
        load_settings();
    }

    // The active profile's ordered term list, reloaded from disk on each call.
    std::vector<anki::TermDictionary> load_term_dictionaries() {
        return dictionary::active_term_dictionaries(repository);
    }

    profiles::ProfileRepository repository;
    anki::AnkiConfigStore config{storage::data_root(), repository};
    // The process-wide queue, reachability and saved words outlive every
    // host, so a note queued here is sent with no popup open.
    const std::shared_ptr<AnkiQueueBackend> queue_owner = AnkiQueueBackend::shared();
    anki::DuplicateLookupService& duplicates = queue_owner->duplicates();
    dictionary::DictionaryMediaService dictionary_media{storage::dictionaries_root()};
    anki::AnkiRequestFunction request = [this](auto action, auto params, auto callback) {
        client->send(std::move(action), std::move(params), std::move(callback));
    };
    anki::MiningService mining{
        duplicates,
        queue_owner->queue(),
        queue_owner->reachability(),
        {.request = request,
         .download_audio =
             [this](QUrl url, anki::MiningDependencies::DownloadCallback callback) {
                 audio_download.get(url, std::move(callback));
             },
         .process_image = [](anki::MiningImage image, bool, anki::ImageCompressionFormat,
                             double) { return image; },
         .dictionary_media =
             [this](std::string_view dictionary, std::string_view path) {
                 QUrl url;
                 url.setScheme("dict");
                 QUrlQuery query;
                 const auto encoded = [](std::string_view text) {
                     return QString::fromLatin1(QUrl::toPercentEncoding(
                         QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()))));
                 };
                 query.addQueryItem("dictionary", encoded(dictionary));
                 query.addQueryItem("path", encoded(path));
                 url.setQuery(query);
                 return dictionary_media.get(url).bytes;
             },
         // No cover or Sasayaki audio is installed on a mining media server.
         .clear_media = [] {},
         .repository_profile_id = [this] { return repository_profile_id(); },
         .anki_profile_id = [this] { return std::string(config.active_profile_id()); },
         .activate_profile =
             [this](std::string_view id) {
                 if (config.active_profile_id() != id) {
                     load_settings();
                 }
             },
         .settings = [this]() -> const anki::AnkiSettings& { return config.settings(); },
         .send_queued_notes = [this] { queue_owner->send_queued_notes(); },
         .card_made = [] { anki::count_card_made(storage::data_root(), QDate::currentDate()); }}};

    // Dropping the last host cancels pending callbacks before their seams die.
    audio::WebAudioDownload audio_download;
    QObject clients;
    anki::AnkiConnectConfig connection;
    MiningConnection* client = nullptr;
};

std::shared_ptr<MiningBackend> shared_backend();

}  // namespace detail

namespace detail {

// The video screen's mining context for one mine (setVideoContext).
struct VideoContext {
    QString path;
    QString title;
    int audio_stream_index = -1;
    player::MiningSelection selection;
    double subtitle_delay = 0;
    double duration = 0;
};

}  // namespace detail

struct MiningViewModel::State {
    using VideoContext = detail::VideoContext;

    // A mine that reached the capture while another one was pending. The page
    // answers one screenshot per model, so only one capture runs at a time and
    // the next waits in request order with the video context it saw.
    struct PendingVideoMine {
        VideoContext video;
        anki::MiningAttempt attempt;
        std::function<void(anki::AnkiMiningResult)> finish;
    };

    explicit State(MiningViewModel& owner) {
        toast_timer.setSingleShot(true);
        toast_timer.setTimerType(Qt::PreciseTimer);
        QObject::connect(&toast_timer, &QTimer::timeout, &owner, [this, &owner] {
            toast.clear();
            emit owner.toastChanged();
        });
    }

    void show_toast(MiningViewModel& owner, QVariantMap payload) {
        toast = std::move(payload);
        toast_timer.start(detail::toast_lifetime_ms(toast.value("status").toString()));
        emit owner.toastChanged();
    }

    // Starts the video capture for one mine, or queues the mine behind the
    // pending capture. The completion adds the note with the captured context
    // and then starts the next queued mine.
    void start_video_capture(MiningViewModel& owner, const VideoContext& context,
                             anki::MiningAttempt attempt,
                             std::function<void(anki::AnkiMiningResult)> finish);
    void start_next_video_mine(MiningViewModel& owner);

    const std::shared_ptr<detail::MiningBackend> backend = detail::shared_backend();
    anki::MiningContext context;
    // The answer's media-server URL until the waiting mine copies it.
    std::string sasayaki_audio_url;
    std::vector<anki::TermDictionary> dictionaries;
    QVariantMap toast;
    QTimer toast_timer;
    // Where the results of this model's mines go once it is released
    // (setFeedbackTarget); shared with every mine, which may outlive it.
    const std::shared_ptr<QPointer<MiningViewModel>> feedback_target =
        std::make_shared<QPointer<MiningViewModel>>();
    std::optional<VideoContext> video;
    std::unique_ptr<VideoMiningCapture> capture;
    std::deque<PendingVideoMine> pending_video_mines;
    QString ffmpeg;
};

}  // namespace niratan::viewmodels
