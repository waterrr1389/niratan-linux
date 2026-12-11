// SPDX-License-Identifier: GPL-3.0-or-later

#include "note_queue.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QString>

#include <algorithm>
#include <memory>
#include <system_error>
#include <utility>

#include "services/anki/anki_config.h"
#include "services/anki/anki_requests.h"
#include "services/storage/json_file.h"

namespace niratan::anki {

namespace {

// Seconds between 1970-01-01 and Foundation's reference date 2001-01-01.
constexpr double kReferenceDateOffset = 978307200.0;

QString utf8(std::string_view text) {
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

bool read_string(const QJsonObject& object, const char* key, std::string& out) {
    const QJsonValue value = object.value(QLatin1StringView(key));
    if (!value.isString()) {
        return false;
    }
    out = value.toString().toStdString();
    return true;
}

// Synthesized Decodable: every member required and typed, lastError optional.
std::optional<QueuedNote> decode_note(const QJsonValue& value) {
    if (!value.isObject()) {
        return std::nullopt;
    }
    const QJsonObject object = value.toObject();
    const QJsonValue pending_value = object.value("pending");
    const QJsonValue fields_value = object.value("fields");
    const QJsonValue tags_value = object.value("tags");
    if (!pending_value.isObject() || !fields_value.isObject() || !tags_value.isArray()) {
        return std::nullopt;
    }
    QueuedNote note;
    const QJsonObject pending = pending_value.toObject();
    const QJsonValue added = pending.value("added");
    if (!read_string(pending, "word", note.pending.word) ||
        !read_string(pending, "noteType", note.pending.note_type) ||
        !read_string(pending, "deck", note.pending.deck) || !added.isDouble()) {
        return std::nullopt;
    }
    note.pending.added = added.toDouble();
    const QJsonObject fields = fields_value.toObject();
    for (auto it = fields.begin(); it != fields.end(); ++it) {
        if (!it.value().isString()) {
            return std::nullopt;
        }
        note.fields.emplace(it.key().toStdString(), it.value().toString().toStdString());
    }
    for (const QJsonValue& tag : tags_value.toArray()) {
        if (!tag.isString()) {
            return std::nullopt;
        }
        note.tags.push_back(tag.toString().toStdString());
    }
    const QJsonValue last_error = object.value("lastError");
    if (last_error.isString()) {
        note.last_error = last_error.toString().toStdString();
    } else if (!last_error.isUndefined() && !last_error.isNull()) {
        return std::nullopt;
    }
    return note;
}

QJsonObject encode_note(const QueuedNote& note) {
    QJsonObject fields;
    for (const auto& [name, value] : note.fields) {
        fields.insert(utf8(name), utf8(value));
    }
    QJsonArray tags;
    for (const std::string& tag : note.tags) {
        tags.append(utf8(tag));
    }
    QJsonObject object{{"pending",
                        QJsonObject{{"word", utf8(note.pending.word)},
                                    {"noteType", utf8(note.pending.note_type)},
                                    {"deck", utf8(note.pending.deck)},
                                    {"added", note.pending.added}}},
                       {"fields", fields},
                       {"tags", tags}};
    if (note.last_error) {
        object.insert("lastError", utf8(*note.last_error));
    }
    return object;
}

std::vector<QueuedNote> load_notes(const std::filesystem::path& path) {
    const storage::JsonReadResult read = storage::read_json_file(path);
    if (read.status != storage::JsonReadStatus::success || !read.document.isArray()) {
        return {};
    }
    std::vector<QueuedNote> notes;
    for (const QJsonValue& value : read.document.array()) {
        auto note = decode_note(value);
        if (!note) {
            return {};
        }
        notes.push_back(std::move(*note));
    }
    return notes;
}

bool names_file(const QueuedNote& note, const std::string& name) {
    return std::ranges::any_of(note.fields, [&name](const auto& field) {
        return field.second.find(name) != std::string::npos;
    });
}

bool same_ignoring_case(std::string_view left, std::string_view right) {
    return QString::compare(utf8(left), utf8(right), Qt::CaseInsensitive) == 0;
}

// AnkiSyncManager.deckMatches.
bool deck_matches(std::string_view name, std::string_view deck, DuplicateScope scope) {
    if (scope != DuplicateScope::deck_root) {
        return same_ignoring_case(name, deck);
    }
    const std::string root = deck_root(deck);
    return same_ignoring_case(name, root) ||
        utf8(name).toLower().startsWith(utf8(root).toLower() + QStringLiteral("::"));
}

// The first string "error" of a multi result array; send(_:) reads the
// result `as? [[String: Any]] ?? []`, so anything else has no error.
std::optional<std::string> multi_error(const QJsonValue& result) {
    if (!result.isArray()) {
        return std::nullopt;
    }
    const QJsonArray results = result.toArray();
    if (!std::ranges::all_of(results, [](const QJsonValue& item) { return item.isObject(); })) {
        return std::nullopt;
    }
    for (const QJsonValue& item : results) {
        const QJsonValue error = item.toObject().value("error");
        if (error.isString()) {
            return error.toString().toStdString();
        }
    }
    return std::nullopt;
}

// One pass of sendQueuedNotes over the sender's members. Replies may arrive
// inline, so the pass loops while they do instead of recursing per entry.
class SendPass : public std::enable_shared_from_this<SendPass> {
   public:
    struct Targets {
        NoteQueue& queue;
        AnkiReachability& reachability;
        DuplicateLookupService& saved_words;
        const AnkiRequestFunction& request;
        const std::function<const AnkiSettings&()>& settings;
        bool& sending;
        const std::function<void(bool)>& observer;
    };

    explicit SendPass(Targets targets) : t_(targets) {}

    void set_sending(bool sending) {
        if (t_.sending == sending) {
            return;
        }
        t_.sending = sending;
        if (t_.observer) {
            t_.observer(sending);
        }
    }

    // The `tried` loop: the first entry not tried in this pass, each time.
    void run() {
        in_loop_ = true;
        while (!stopped_) {
            const auto& notes = t_.queue.notes();
            const auto next = std::ranges::find_if(notes, [this](const QueuedNote& note) {
                return std::ranges::find(tried_, note.pending) == tried_.end();
            });
            if (next == notes.end()) {
                break;
            }
            const QueuedNote note = *next;
            tried_.push_back(note.pending);
            waiting_ = true;
            send(note);
            if (waiting_) {
                in_loop_ = false;
                return;
            }
        }
        in_loop_ = false;
        finish();
    }

   private:
    // send(_:): storeMediaFile per media file, then addNote, in one multi.
    void send(const QueuedNote& note) {
        const AnkiSettings& settings = t_.settings();
        const AnkiTransportConfig transport = settings.transport.value_or(AnkiTransportConfig{});
        const std::vector<std::filesystem::path> files = t_.queue.media_files(note);
        std::vector<Request> actions;
        for (const std::filesystem::path& file : files) {
            QFile media(QString::fromStdString(file.string()));
            if (!media.open(QIODevice::ReadOnly)) {
                // Data(contentsOf:) throws a non-AnkiConnect error, which the
                // pass treats as AnkiConnect being unreachable.
                handle(note, files, {false, {}, media.errorString().toStdString(), true});
                return;
            }
            actions.push_back(store_media_file_request(file.filename().string(), media.readAll()));
        }
        QJsonObject fields;
        for (const auto& [name, value] : note.fields) {
            fields.insert(utf8(name), utf8(value));
        }
        QJsonObject added{{"deckName", utf8(note.pending.deck)},
                          {"modelName", utf8(note.pending.note_type)},
                          {"fields", fields},
                          {"options",
                           add_note_options(transport.duplicate_scope, note.pending.deck,
                                            settings.allow_dupes, transport.check_all_models)}};
        if (!note.tags.empty()) {
            QJsonArray tags;
            for (const std::string& tag : note.tags) {
                tags.append(utf8(tag));
            }
            added.insert("tags", tags);
        }
        actions.push_back(add_note_request(added));
        Request multi = multi_request(actions, transport.api_key);
        t_.request(std::move(multi.action), std::move(multi.params),
                   [self = shared_from_this(), note, files](AnkiConnectResult result) {
                       self->handle(note, files, result);
                   });
    }

    void handle(const QueuedNote& note, const std::vector<std::filesystem::path>& files,
                const AnkiConnectResult& result) {
        t_.reachability.record(result);
        std::optional<std::string> error;
        if (!result.ok) {
            if (result.unreachable) {
                stopped_ = true;
            } else {
                error = result.error;
            }
        } else {
            error = multi_error(result.result);
        }
        if (!stopped_) {
            if (!error) {
                t_.queue.remove(note.pending);
                for (const std::filesystem::path& file : files) {
                    std::error_code ignored;
                    std::filesystem::remove(file, ignored);
                }
                t_.saved_words.add_saved_word(note.pending.word);
                has_sent_ = true;
            } else if (error->find("duplicate") != std::string::npos) {
                t_.queue.remove_queued(note);
            } else {
                t_.queue.set_error(std::move(*error), note.pending);
            }
        }
        waiting_ = false;
        if (!in_loop_) {
            run();
        }
    }

    // `guard hasSent`, then the forced sync; isSending ends after it.
    void finish() {
        const auto& transport = t_.settings().transport;
        if (has_sent_ && transport && transport->force_sync) {
            const Request sync = sync_request();
            t_.request(sync.action, sync.params,
                       [self = shared_from_this()](AnkiConnectResult result) {
                           self->t_.reachability.record(result);
                           self->set_sending(false);
                       });
            return;
        }
        set_sending(false);
    }

    Targets t_;
    std::vector<PendingNote> tried_;
    bool has_sent_ = false;
    bool in_loop_ = false;
    bool waiting_ = false;
    bool stopped_ = false;
};

}  // namespace

std::filesystem::path note_queue_path(const std::filesystem::path& data_root) {
    return data_root / "anki_note_queue.json";
}

std::filesystem::path queue_media_directory(const std::filesystem::path& data_root) {
    return data_root / "anki_media_queue";
}

double reference_date_now() {
    return static_cast<double>(QDateTime::currentMSecsSinceEpoch()) / 1000.0 - kReferenceDateOffset;
}

bool pending_matches(const PendingNote& pending, std::string_view word, std::string_view note_type,
                     std::string_view deck, DuplicateScope scope, bool check_all_models) {
    const auto key = [](std::string_view text) {
        return utf8(text).normalized(QString::NormalizationForm_C);
    };
    return key(pending.word) == key(word) &&
        (check_all_models || same_ignoring_case(pending.note_type, note_type)) &&
        (scope == DuplicateScope::collection || deck_matches(pending.deck, deck, scope));
}

NoteQueue::NoteQueue(std::filesystem::path data_root)
    : data_root_(std::move(data_root)), media_directory_(queue_media_directory(data_root_)),
      notes_(load_notes(note_queue_path(data_root_))) {}

const std::vector<QueuedNote>& NoteQueue::notes() const {
    return notes_;
}

void NoteQueue::add(QueuedNote note) {
    notes_.push_back(std::move(note));
    save();
    notify();
}

void NoteQueue::remove(const PendingNote& pending) {
    std::erase_if(notes_, [&pending](const QueuedNote& note) { return note.pending == pending; });
    save();
    notify();
}

void NoteQueue::set_error(std::string message, const PendingNote& pending) {
    const auto found = std::ranges::find(notes_, pending, &QueuedNote::pending);
    if (found == notes_.end()) {
        return;
    }
    found->last_error = std::move(message);
    save();
    notify();
}

void NoteQueue::remove_queued(const QueuedNote& note) {
    // One notification, once the media match the remaining entries.
    std::erase_if(notes_,
                  [&note](const QueuedNote& queued) { return queued.pending == note.pending; });
    save();
    for (const std::filesystem::path& file : media_files(note)) {
        const std::string name = file.filename().string();
        if (std::ranges::none_of(
                notes_, [&name](const QueuedNote& queued) { return names_file(queued, name); })) {
            std::error_code ignored;
            std::filesystem::remove(file, ignored);
        }
    }
    notify();
}

void NoteQueue::set_change_observer(std::function<void()> observer) {
    observer_ = std::move(observer);
}

void NoteQueue::notify() const {
    if (observer_) {
        observer_();
    }
}

bool NoteQueue::store_media(std::string_view name, const QByteArray& bytes) {
    std::error_code error;
    std::filesystem::create_directories(media_directory_, error);
    const std::filesystem::path target = media_directory_ / std::string(name);
    if (std::filesystem::exists(target, error)) {
        return true;
    }
    QSaveFile file(QString::fromStdString(target.string()));
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

std::vector<std::filesystem::path> NoteQueue::media_files(const QueuedNote& note) const {
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (std::filesystem::directory_iterator it(media_directory_, error), end; !error && it != end;
         it.increment(error)) {
        if (it->is_regular_file(error) && names_file(note, it->path().filename().string())) {
            files.push_back(it->path());
        }
    }
    std::ranges::sort(files);
    return files;
}

const std::filesystem::path& NoteQueue::media_directory() const {
    return media_directory_;
}

bool NoteQueue::contains_match(std::string_view word, std::string_view note_type,
                               std::string_view deck, DuplicateScope scope,
                               bool check_all_models) const {
    return std::ranges::any_of(notes_, [&](const QueuedNote& note) {
        return pending_matches(note.pending, word, note_type, deck, scope, check_all_models);
    });
}

// BookStorage.save: the whole array, indented, replacing the file atomically
// even when it held damaged JSON.
void NoteQueue::save() const {
    std::error_code error;
    std::filesystem::create_directories(data_root_, error);
    QJsonArray array;
    for (const QueuedNote& note : notes_) {
        array.append(encode_note(note));
    }
    const QByteArray bytes = QJsonDocument(array).toJson(QJsonDocument::Indented);
    QSaveFile file(QString::fromStdString(note_queue_path(data_root_).string()));
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        return;
    }
    file.commit();
}

bool AnkiReachability::reachable() const {
    return reachable_;
}

void AnkiReachability::record(const AnkiConnectResult& result) {
    reachable_ = !result.unreachable;
}

AnkiRequestFunction track_reachability(AnkiRequestFunction request,
                                       AnkiReachability& reachability) {
    return [request = std::move(request), &reachability](std::string action,
                                                         std::optional<QJsonObject> params,
                                                         AnkiConnectClient::Callback callback) {
        request(std::move(action), std::move(params),
                [&reachability, callback = std::move(callback)](AnkiConnectResult result) {
                    reachability.record(result);
                    if (callback) {
                        callback(std::move(result));
                    }
                });
    };
}

NoteQueueSender::NoteQueueSender(NoteQueue& queue, AnkiReachability& reachability,
                                 DuplicateLookupService& saved_words, AnkiRequestFunction request,
                                 std::function<const AnkiSettings&()> settings)
    : queue_(queue), reachability_(reachability), saved_words_(saved_words),
      request_(std::move(request)), settings_(std::move(settings)) {}

void NoteQueueSender::send_queued_notes() {
    if (!reachability_.reachable() || sending_) {
        return;
    }
    const auto pass = std::make_shared<SendPass>(SendPass::Targets{
        queue_, reachability_, saved_words_, request_, settings_, sending_, observer_});
    pass->set_sending(true);
    pass->run();
}

bool NoteQueueSender::is_sending() const {
    return sending_;
}

void NoteQueueSender::set_sending_observer(std::function<void(bool)> observer) {
    observer_ = std::move(observer);
}

}  // namespace niratan::anki
