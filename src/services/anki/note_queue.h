// SPDX-License-Identifier: GPL-3.0-or-later
//
// The offline note queue: a mined note that cannot reach AnkiConnect waits on
// disk and is sent later. Follows Hoshi Reader 3faf24c.
//
// Store. <data root>/anki_note_queue.json is a JSON array of
//   {"pending": {"word", "noteType", "deck", "added"}, "fields": {name: value},
//    "tags": [..], "lastError"?}
// in queue order. `added` is a JSON number, seconds since 2001-01-01T00:00:00Z
// with its sub-second part, as Hoshi Reader stores dates. `lastError` is
// omitted when absent and a null one reads as absent. A missing, unreadable or
// undecodable file (any entry with a missing or wrongly typed member) loads as
// an empty queue. Every change writes the whole array, indented, through an
// atomic replace; a damaged file is replaced. Member order inside an entry is
// not specified.
//
// Media. Files a queued note needs live in <data root>/anki_media_queue/.
// store_media writes a file only when no file of that name exists, so the
// first bytes stored under a name stay. An entry's media are the files in
// that directory whose name occurs as a substring in any of its field values,
// in file name order. remove_queued drops the entry and deletes its media files
// except those a remaining entry's field value still names.
//
// Matching: the words are equal after NFC normalization; the note types are
// equal ignoring case unless check_all_models; the collection scope accepts any
// deck, the deck scope a deck equal ignoring case, and the deck root scope an
// entry deck equal to deck_root(deck) ignoring case or one whose lowercase
// starts with the lowercase root followed by "::".
//
// Reachability. AnkiReachability is the single "AnkiConnect is reachable"
// state the mining service, its duplicate lookup and the sender share. It
// starts reachable, so an unknown state is tried. A reply whose
// AnkiConnectResult::unreachable is set makes it unreachable; every other
// reply, an AnkiConnect error included, makes it reachable.
// track_reachability wraps a request seam so each reply is recorded before
// the caller's callback runs.
//
// Sending. send_queued_notes does nothing while unreachable
// or while a pass runs. A pass repeatedly takes the first entry whose pending
// note has not been tried in this pass, so an entry added during the pass is
// sent in it and a failed one is not retried. Each entry is one "multi"
// request whose actions are one storeMediaFile per media file
// ({"filename", "data": base64}) and then addNote with {"note": {"deckName":
// pending.deck, "modelName": pending.noteType, "fields", "options", "tags"}};
// tags is omitted when empty. Every action is {"action", "version": 6,
// "params", "key"?}, key only for a non-empty API key. options are the
// current settings' duplicate options for pending.deck with allowDuplicate
// set to the current allow_dupes, as an online add builds them. The reply:
// a result array with an element whose "error" is a string is an AnkiConnect
// error with the first such text, a failed request is the AnkiConnect error
// or unreachable failure it reports, and anything else is success.
//   - success: the entry is removed, its media files are deleted and its word
//     is added to the saved words;
//   - an AnkiConnect error containing "duplicate": remove_queued;
//   - any other AnkiConnect error: last_error is set, the entry stays;
//   - unreachable: the state becomes unreachable and the pass stops, the
//     entry stays unchanged.
// After a pass that sent at least one entry, a transport with force_sync gets
// one "sync" request. is_sending is true from the start of a pass to its end;
// the observer hears every change.

#pragma once

#include <QByteArray>

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "services/anki/anki_connect.h"
#include "services/anki/duplicate_lookup.h"
#include "services/anki/duplicate_scope.h"

namespace niratan::anki {

struct AnkiSettings;

// added is seconds since 2001-01-01T00:00:00Z.
struct PendingNote {
    std::string word;
    std::string note_type;
    std::string deck;
    double added = 0;

    bool operator==(const PendingNote&) const = default;
};

struct QueuedNote {
    PendingNote pending;
    std::map<std::string, std::string, std::less<>> fields;
    std::vector<std::string> tags;
    std::optional<std::string> last_error;

    bool operator==(const QueuedNote&) const = default;
};

std::filesystem::path note_queue_path(const std::filesystem::path& data_root);
std::filesystem::path queue_media_directory(const std::filesystem::path& data_root);

// The current time in the reference-date seconds the store writes.
double reference_date_now();

bool pending_matches(const PendingNote& pending, std::string_view word, std::string_view note_type,
                     std::string_view deck, DuplicateScope scope, bool check_all_models);

class NoteQueue {
   public:
    // Loads the file once; nothing is written.
    explicit NoteQueue(std::filesystem::path data_root);
    ~NoteQueue();
    NoteQueue(const NoteQueue&) = delete;
    NoteQueue& operator=(const NoteQueue&) = delete;

    const std::vector<QueuedNote>& notes() const;

    void add(QueuedNote note);
    // Drops every entry whose pending note equals the given one.
    void remove(const PendingNote& pending);
    // Sets last_error on the first entry with that pending note; nothing when
    // none matches.
    void set_error(std::string message, const PendingNote& pending);
    // Remove, then delete the media no remaining entry names.
    void remove_queued(const QueuedNote& note);

    // Removing with undo. take_queued drops the entry at `row` from the queue
    // and the file, so it is not sent, but keeps its media. restore_taken puts
    // every entry taken since the last finish_taken back in its place;
    // finish_taken makes the removals final and deletes their media as
    // remove_queued does. The queue's destruction finishes them too.
    void take_queued(std::size_t row);
    void restore_taken();
    void finish_taken();
    std::size_t taken_count() const;

    // Writes name with bytes unless a file of that name exists. False when the
    // write failed.
    bool store_media(std::string_view name, const QByteArray& bytes);
    std::vector<std::filesystem::path> media_files(const QueuedNote& note) const;
    const std::filesystem::path& media_directory() const;

    // True when some entry matches (pending_matches).
    bool contains_match(std::string_view word, std::string_view note_type, std::string_view deck,
                        DuplicateScope scope, bool check_all_models) const;

    // The observer runs once after each add, remove, remove_queued, take_queued,
    // restore_taken, finish_taken and set_error that marks an entry, once the file is written
    // (remove_queued after its media are deleted), and sees the new notes(). A set_error that
    // matches nothing does not notify.
    void set_change_observer(std::function<void()> observer);

   private:
    struct Taken {
        QueuedNote note;
        // The entries that stood before it.
        std::vector<PendingNote> before;
    };

    void save() const;
    void notify() const;
    // Deletes the note's media that no queued or taken entry names.
    void delete_unused_media(const QueuedNote& note) const;

    std::filesystem::path data_root_;
    std::filesystem::path media_directory_;
    std::vector<QueuedNote> notes_;
    std::vector<Taken> taken_;
    std::function<void()> observer_;
};

class AnkiReachability {
   public:
    bool reachable() const;
    void record(const AnkiConnectResult& result);

   private:
    bool reachable_ = true;
};

AnkiRequestFunction track_reachability(AnkiRequestFunction request, AnkiReachability& reachability);

class NoteQueueSender {
   public:
    // Every argument must outlive the sender and its pending requests. The
    // request seam completes once on the calling thread, possibly inline.
    NoteQueueSender(NoteQueue& queue, AnkiReachability& reachability,
                    DuplicateLookupService& saved_words, AnkiRequestFunction request,
                    std::function<const AnkiSettings&()> settings);

    void send_queued_notes();
    bool is_sending() const;
    void set_sending_observer(std::function<void(bool)> observer);

   private:
    NoteQueue& queue_;
    AnkiReachability& reachability_;
    DuplicateLookupService& saved_words_;
    AnkiRequestFunction request_;
    std::function<const AnkiSettings&()> settings_;
    std::function<void(bool)> observer_;
    bool sending_ = false;
};

}  // namespace niratan::anki
