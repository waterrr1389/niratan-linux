// SPDX-License-Identifier: GPL-3.0-or-later

#include "viewmodels/anki/mining_view_model.h"

#include "viewmodels/anki/mining_view_model_internal.h"

#include <QCoreApplication>
#include <QHash>
#include <QJSValue>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QUrlQuery>

#include <algorithm>
#include <utility>

#include "services/anki/anki_config.h"
#include "services/anki/anki_connect.h"
#include "services/anki/anki_requests.h"
#include "services/anki/duplicate_lookup.h"
#include "services/anki/mining.h"
#include "services/anki/mining_gate.h"
#include "services/anki/popup_options.h"
#include "services/audio/web_audio_download.h"
#include "services/dictionary/dictionary_media.h"
#include "services/dictionary/term_dictionaries.h"
#include "services/profiles/profile_repository.h"
#include "viewmodels/anki/video_mining_capture.h"
#include "viewmodels/anki/video_mining_capture_start.h"

namespace niratan::viewmodels {
namespace {

QVariant message_body(const QVariant& value) {
    if (value.metaType() == QMetaType::fromType<QJSValue>()) {
        return value.value<QJSValue>().toVariant();
    }
    return value;
}

std::optional<QVariantMap> string_map(const QVariant& body) {
    const auto value = message_body(body);
    if (value.typeId() != QMetaType::QVariantMap && value.typeId() != QMetaType::QVariantHash) {
        return std::nullopt;
    }
    auto map = value.toMap();
    if (!std::ranges::all_of(
            map, [](const QVariant& item) { return item.typeId() == QMetaType::QString; })) {
        return std::nullopt;
    }
    return map;
}

std::optional<qint64> decimal_id(const QString& text) {
    const auto digits = text.startsWith(u'+') || text.startsWith(u'-') ? QStringView(text).mid(1)
                                                                       : QStringView(text);
    if (digits.empty() ||
        !std::ranges::all_of(digits, [](QChar digit) { return digit >= u'0' && digit <= u'9'; })) {
        return std::nullopt;
    }
    bool ok = false;
    const auto id = text.toLongLong(&ok);
    return ok ? std::optional{id} : std::nullopt;
}

// One accepted mine, from its reservation to its completion. Parented to the
// application, it owns the shared backend while the mine is in flight, so the
// add goes on after every host is gone.
class MineJob : public QObject {
   public:
    explicit MineJob(std::shared_ptr<detail::MiningBackend> held)
        : QObject(QCoreApplication::instance()), backend(std::move(held)) {}
    MineJob(const MineJob&) = delete;
    MineJob& operator=(const MineJob&) = delete;
    ~MineJob() override {
        closing = true;
        backend.reset();
    }

    std::shared_ptr<detail::MiningBackend> backend;
    // Set while the job releases the backend, whose pending callbacks then
    // drop their completion tokens.
    bool closing = false;
    // The host that reserved the mine and what the mine takes from it then:
    // a later lookup or a closed popup changes the host, not this mine.
    QPointer<MiningViewModel> host;
    std::shared_ptr<QPointer<MiningViewModel>> feedback_target;
    int request_id = 0;
    anki::MiningContext context;
    std::optional<detail::VideoContext> video;
    QString cue;
};

// Reserved mines by token, until their content arrives or the reservation is
// cancelled.
QHash<int, QPointer<MineJob>>& reserved_mines() {
    static QHash<int, QPointer<MineJob>> jobs;
    return jobs;
}

// The model whose toast shows a mine's result: the host's feedback target once
// the host was released, else the host while it lives.
MiningViewModel* toast_model(const QPointer<MiningViewModel>& host,
                             const std::shared_ptr<QPointer<MiningViewModel>>& target) {
    if (target && *target) {
        return target->data();
    }
    return host.data();
}

// Ends a reservation whose content will not come. The reply without payload
// lets whoever keeps the host for this mine go; a failure feedback goes to
// the toast_model.
void cancel_reservation(int token, const QVariant& feedback) {
    const QPointer<MineJob> job = reserved_mines().take(token);
    if (!job) {
        return;
    }
    if (auto* shown = toast_model(job->host, job->feedback_target); shown && feedback.isValid()) {
        shown->miningFeedback(feedback);
    }
    if (job->host) {
        emit job->host->replyReady(job->request_id, {});
    }
    job->deleteLater();
}

// A mine's completion token, shared by every copy of its completion and owned
// by none of them, so no copy kept by the backend keeps the backend alive.
// The last copy schedules the job's deletion, outside the backend callback it
// may die in.
struct MineJobRelease {
    QPointer<MineJob> job;

    explicit MineJobRelease(MineJob* owner) : job(owner) {}
    MineJobRelease(const MineJobRelease&) = delete;
    MineJobRelease& operator=(const MineJobRelease&) = delete;
    ~MineJobRelease() {
        if (job && !job->closing) {
            job->deleteLater();
        }
    }
};

std::optional<QStringList> string_array(const QVariant& body) {
    const auto value = message_body(body);
    if (value.typeId() == QMetaType::QStringList) {
        return value.toStringList();
    }
    if (value.typeId() != QMetaType::QVariantList) {
        return std::nullopt;
    }
    QStringList strings;
    for (const auto& item : value.toList()) {
        if (item.typeId() != QMetaType::QString) {
            return std::nullopt;
        }
        strings.append(item.toString());
    }
    return strings;
}

}  // namespace

namespace detail {

std::shared_ptr<MiningBackend> shared_backend() {
    static std::weak_ptr<MiningBackend> shared;
    if (auto backend = shared.lock()) {
        return backend;
    }
    if (auto repository = profiles::ProfileRepository::at_data_root()) {
        auto backend = std::make_shared<MiningBackend>(std::move(*repository));
        shared = backend;
        return backend;
    }
    return {};
}

}  // namespace detail

MiningViewModel::MiningViewModel(QObject* parent)
    : QObject(parent), state_(std::make_unique<State>(*this)) {}

MiningViewModel::~MiningViewModel() = default;

QString MiningViewModel::toast_status() const {
    return state_->toast.value("status").toString();
}

QString MiningViewModel::toast_message() const {
    return state_->toast.value("message").toString();
}

QString MiningViewModel::toast_note_id() const {
    return state_->toast.value("noteID").toString();
}

void MiningViewModel::setContext(const QString& sentence, const QString& documentTitle,
                                 const QString& coverUrl, const QString& coverPath) {
    state_->video.reset();
    state_->capture.reset();
    state_->pending_video_mines.clear();
    state_->context.sentence = sentence.toStdString();
    state_->context.document_title =
        documentTitle.isEmpty() ? std::nullopt : std::optional{documentTitle.toStdString()};
    state_->context.cover_url = coverUrl.toStdString();
    state_->context.cover_path = coverPath.toStdString();
}

void MiningViewModel::setFeedbackTarget(MiningViewModel* target) {
    *state_->feedback_target = target;
}

void MiningViewModel::set_term_dictionaries(std::vector<anki::TermDictionary> dictionaries) {
    state_->dictionaries = std::move(dictionaries);
}

void MiningViewModel::setVideoContext(const QVariant& video) {
    // A pending capture keeps running: it copied its request when it started,
    // and the next cue or a closing popup must not abandon the add.
    const auto value = message_body(video);
    if (value.typeId() != QMetaType::QVariantMap) {
        state_->video.reset();
        return;
    }
    const auto map = value.toMap();
    State::VideoContext context;
    context.path = map.value("path").toString();
    context.title = map.value("title").toString();
    context.audio_stream_index = map.value("audioStreamIndex", -1).toInt();
    context.selection.cue_text = map.value("cueText").toString();
    // A popup selection inside the lookup supplies its own sentence; the cue
    // text stays the {video-subtitle} value.
    context.selection.sentence =
        map.contains("sentence") ? map.value("sentence").toString() : context.selection.cue_text;
    context.selection.cue_start = map.value("cueStart").toDouble();
    context.selection.cue_end = map.value("cueEnd").toDouble();
    if (map.contains("previousCueText")) {
        context.selection.previous_cue_text = map.value("previousCueText").toString();
    }
    if (map.contains("nextCueText")) {
        context.selection.next_cue_text = map.value("nextCueText").toString();
    }
    context.subtitle_delay = map.value("subtitleDelay").toDouble();
    context.duration = map.value("duration").toDouble();
    state_->video = std::move(context);
}

void MiningViewModel::clearVideoContext() {
    state_->video.reset();
}

void MiningViewModel::screenshotFinished(bool ok) {
    if (state_->capture) {
        state_->capture->screenshot_finished(ok);
    }
}

void MiningViewModel::set_ffmpeg_path(QString ffmpeg) {
    state_->ffmpeg = std::move(ffmpeg);
}

QVariantMap MiningViewModel::popupMiningOptions() {
    const anki::AnkiSettings defaults;
    const auto& backend = state_->backend;
    if (backend) {
        backend->refresh_settings();
    }
    const auto& settings = backend ? backend->config.settings() : defaults;
    state_->dictionaries =
        backend ? backend->load_term_dictionaries() : std::vector<anki::TermDictionary>{};
    const anki::PopupOptions options = anki::popup_options(settings);
    return {{"needsAudio", options.needs_audio},
            {"allowDupes", options.allow_dupes},
            {"useAnkiConnect", options.use_anki_connect},
            {"embedMedia", options.embed_media},
            {"compactGlossariesAnki", options.compact_glossaries}};
}

void MiningViewModel::mineEntry(int requestId, const QVariant& content) {
    mineReserved(reserveMine(requestId), requestId, content);
}

int MiningViewModel::reserveMine(int requestId, QObject* owner) {
    // Without a backend the job still carries its host, so the failed add
    // or the cancellation answers the model that asked.
    static int last_token = 0;
    auto* job = new MineJob(state_->backend);
    job->host = this;
    job->feedback_target = state_->feedback_target;
    job->request_id = requestId;
    job->context = state_->context;
    job->video = state_->video;
    job->cue = sasayaki_state_ ? sasayaki_state_->cue : QString();
    const int token = ++last_token;
    reserved_mines().insert(token, job);
    if (owner) {
        QObject::connect(owner, &QObject::destroyed, job,
                         [token] { cancel_reservation(token, QVariant()); });
    }
    return token;
}

void MiningViewModel::cancelMine(int token, const QVariant& feedback) {
    cancel_reservation(token, message_body(feedback));
}

void MiningViewModel::mineReserved(int token, int requestId, const QVariant& content) {
    const QPointer<MineJob> job = reserved_mines().take(token);
    const QPointer<MiningViewModel> host = job ? job->host : QPointer(this);
    const auto body = string_map(content);
    if (!body) {
        if (host) {
            emit host->replyReady(requestId, {});
        }
        if (job) {
            job->deleteLater();
        }
        return;
    }
    auto* backend = job ? job->backend.get() : nullptr;
    // addNoteAnkiConnect pings after queueing; a queued note is the added
    // answer that carries no note ID. A released host hands the toast to its
    // feedback target; the reply stays with the host. The job keeps the backend until the last
    // copy of the completion is gone, so an add outlives every host.
    const auto finish =
        [host, target = job ? job->feedback_target : state_->feedback_target, requestId,
         queue = backend ? backend->queue_owner : nullptr,
         release = std::make_shared<MineJobRelease>(job.data())](anki::AnkiMiningResult result) {
            const auto payload = result.web_payload().toVariantMap();
            if (auto* shown = toast_model(host, target)) {
                shown->state_->show_toast(*shown, payload);
            }
            if (host) {
                emit host->replyReady(requestId, payload);
            }
            if (queue && result.status == anki::AnkiMiningStatus::added && !result.note_id) {
                queue->ping();
            }
        };
    if (!backend) {
        finish({anki::AnkiMiningStatus::failed, tr("Unable to add card.").toStdString(),
                std::nullopt});
        return;
    }
    backend->refresh_settings();
    auto dictionaries = backend->load_term_dictionaries();
    if (host) {
        host->state_->dictionaries = dictionaries;
    }
    anki::MiningAttempt attempt{.content = {},
                                .context = job->context,
                                .dictionaries = std::move(dictionaries),
                                .profile_id = backend->repository_profile_id(),
                                .preflight_already_passed = true};
    for (auto entry = body->cbegin(); entry != body->cend(); ++entry) {
        attempt.content.emplace(entry.key().toStdString(), entry.value().toString().toStdString());
    }
    auto preflight_content = attempt.content;
    backend->mining.preflight(
        std::move(preflight_content),
        [host, video = job->video, cue = job->cue, backend, attempt = std::move(attempt),
         finish](std::optional<anki::AnkiMiningResult> verdict) mutable {
            if (verdict) {
                finish(std::move(*verdict));
                return;
            }
            // Only a plain mine can go on without its host: a video capture
            // and a Sasayaki clip are answered by the page that owns the host.
            if (!host) {
                if (!video &&
                    !(!cue.isEmpty() &&
                      anki::needs_sasayaki_audio(backend->config.settings().field_mappings))) {
                    backend->mining.mine(std::move(attempt), finish);
                }
                return;
            }
            if (video) {
                host->state_->start_video_capture(*host, *video, std::move(attempt), finish);
                return;
            }
            const auto& settings = backend->config.settings();
            auto pending = std::make_shared<anki::MiningAttempt>(std::move(attempt));
            auto add = [backend, pending, finish, host](QByteArray data,
                                                        std::string extension) mutable {
                if (!data.isEmpty()) {
                    pending->context.sasayaki_audio_data = std::move(data);
                    pending->context.sasayaki_audio_format = std::move(extension);
                    if (host) {
                        pending->context.sasayaki_audio_url = host->state_->sasayaki_audio_url;
                    }
                }
                backend->mining.mine(std::move(*pending), finish);
            };
            if (anki::needs_sasayaki_audio(settings.field_mappings) &&
                host->request_cue_audio(cue, QString::fromStdString(pending->context.sentence),
                                        static_cast<int>(settings.audio_compression_format),
                                        settings.audio_compression_bitrate_kbps, std::move(add))) {
                return;
            }
            backend->mining.mine(std::move(*pending), finish);
        });
}

void MiningViewModel::duplicateCheck(int requestId, const QVariant& word) {
    const auto value = message_body(word);
    if (value.typeId() != QMetaType::QString) {
        emit replyReady(requestId, {});
        return;
    }

    const auto finish = [host = QPointer(this), requestId](anki::DuplicateLookupResult result) {
        if (!host) {
            return;
        }
        QStringList ids;
        for (const auto id : result.note_ids) {
            ids.append(QString::number(id));
        }
        emit host->replyReady(requestId,
                              QVariantMap{{"isDuplicate", result.is_duplicate}, {"noteIDs", ids}});
    };
    if (const auto backend = state_->backend) {
        backend->refresh_settings();
        backend->duplicates.lookup(value.toString().toStdString(), backend->config.settings(),
                                   backend->request, finish);
    } else {
        finish({});
    }
}

void MiningViewModel::openAnkiNote(const QVariant& noteIds) {
    const auto strings = string_array(noteIds);
    if (!strings || !state_->backend) {
        return;
    }
    std::vector<std::int64_t> ids;
    for (const auto& string : *strings) {
        if (const auto id = decimal_id(string)) {
            ids.push_back(*id);
        }
    }
    if (auto request = anki::gui_browse_request(ids)) {
        state_->backend->refresh_settings();
        state_->backend->request(std::move(request->action), std::move(request->params), {});
    }
}

void MiningViewModel::miningFeedback(const QVariant& result) {
    const auto body = string_map(result);
    if (!body) {
        return;
    }
    const auto status = body->value("status").toString();
    if (status != "added" && status != "duplicate" && status != "failed" && status != "pending") {
        return;
    }
    QVariantMap toast{{"status", status}, {"message", body->value("message").toString()}};
    if (const auto id = decimal_id(body->value("noteID").toString())) {
        toast.insert("noteID", QString::number(*id));
    }
    state_->show_toast(*this, std::move(toast));
}

void MiningViewModel::show_anki_note_button(int entry_index, qint64 note_id) {
    emit ankiNoteButtonRequested(entry_index, QString::number(note_id));
}

}  // namespace niratan::viewmodels
