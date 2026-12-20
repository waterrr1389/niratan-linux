// SPDX-License-Identifier: GPL-3.0-or-later
//
// The duplicate decision before an Anki card is added. DuplicateLookupService
// loads the saved words once from <data root>/anki_words.json and keeps them in
// memory across lookups. A lookup answers with mining_gate's
// DuplicateLookupResult: whether the word is a duplicate and the AnkiConnect
// note IDs that matched. Decision order:
//   1. The saved-word answer is `is_duplicate` = the word is in the in-memory
//      saved words, with no IDs.
//   2. The lookup needs a selected note type that names a note type in
//      available_note_types and has at least one field, and a selected deck.
//      Without both, it answers with the saved-word answer and sends no
//      request. A present empty string counts as selected.
//   3. Otherwise it sends canAddNotesWithErrorDetail for the selected deck,
//      note type, first field and the word, built by anki_requests, with the
//      settings' duplicate scope and check-all-models. Only the verdict is
//      read.
//   4. A can_add verdict is not a duplicate, no matter what the saved words
//      hold, and sends nothing more.
//   5. A cannot_add verdict inserts the word into the in-memory saved words,
//      then sends findNotes with duplicate_query's duplicate_search_query for
//      the same deck, note type, first field, scope and note types, and
//      answers a duplicate with the IDs that request returned. The insertion
//      is not persisted here; add_saved_word does that after a successful add.
//   6. An indeterminate verdict, or a failed canAddNotesWithErrorDetail
//      request, answers with the saved-word answer and sends no findNotes.
//   7. A failed findNotes, or a successful one whose result is not an array,
//      answers a duplicate with no IDs because the word is now in memory.
//
// Without a transport the canAddNotesWithErrorDetail options carry the deck
// scope, while the findNotes query uses the collection scope. A loaded
// configuration always has a transport, so this only matters to a caller that
// builds settings by hand.
//
// The word is the note's expression, supplied by the mining caller. This module
// reads no content.
//
// Saved words: anki_words.json holds a JSON array of strings. A file that is
// missing, unreadable, not valid JSON or holds a non-string member loads as an
// empty set. add_saved_word inserts into the in-memory set and writes the whole
// set, so the insertion survives a failed write for later lookups. An empty
// word is stored as an empty string. The distinct words are written as compact
// JSON, sorted by byte value.
//
// With the offline queue (the constructor taking a NoteQueue and an
// AnkiReachability):
//   - A queue match is a queued entry matching (pending_matches) the word
//     with the selected note type, the selected deck, the transport's scope
//     and check-all-models (collection and false without a transport); there
//     is none without a selected note type or deck.
//   - While AnkiConnect is known unreachable no request is sent and the
//     answer is a duplicate, without IDs, when the queue matches or the word
//     is saved.
//   - Otherwise the steps above run unchanged, every reply is recorded in the
//     reachability, and a queue match turns any answer into a duplicate,
//     keeping the IDs found; a can_add verdict does not clear it.
//
// Without the queue a failed request does not touch connectivity; the lookup
// reports and nothing else. The saved-word set and the note-type match compare
// bytes, so a decomposed and a precomposed spelling are two entries.
//
// anki_words.json is written through QSaveFile: an existing file is replaced
// atomically even when it is damaged or not valid JSON. Parent directories are
// created first. A write that fails leaves the previous file in place.

#pragma once

#include <QJsonObject>

#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>

#include "services/anki/anki_connect.h"
#include "services/anki/mining_gate.h"

namespace niratan::anki {

struct AnkiSettings;
class AnkiReachability;
class NoteQueue;

// An injected request seam with the shape of AnkiConnectClient::request, so a
// test answers without a network and the app passes the client's method.
// Taking it by value lets a lookup that waits for AnkiConnect keep its own
// copy after returning.
using AnkiRequestFunction = std::function<void(
    std::string action, std::optional<QJsonObject> params, AnkiConnectClient::Callback callback)>;

// A lookup calls the callback exactly once. The callback may run before
// lookup returns or later, on the same thread the request seam used.
using DuplicateLookupCallback = std::function<void(DuplicateLookupResult)>;

// The saved-word file at the data root.
std::filesystem::path saved_words_path(const std::filesystem::path& data_root);

// The file's set, empty when it cannot be decoded.
std::set<std::string> load_saved_words(const std::filesystem::path& data_root);

class DuplicateLookupService {
   public:
    // Loads the saved words once; nothing is written.
    explicit DuplicateLookupService(std::filesystem::path data_root);
    // Lookups also consult the queue and share the reachability; both must
    // outlive the service.
    DuplicateLookupService(std::filesystem::path data_root, const NoteQueue& queue,
                           AnkiReachability& reachability);

    void lookup(std::string_view word, const AnkiSettings& settings, AnkiRequestFunction request,
                DuplicateLookupCallback callback);

    // Inserts word into the in-memory set and writes it back. False when the
    // write failed; the word stays in memory either way.
    bool add_saved_word(std::string_view word);

   private:
    std::filesystem::path data_root_;
    std::set<std::string> saved_words_;
    const NoteQueue* queue_ = nullptr;
    AnkiReachability* reachability_ = nullptr;
};

}  // namespace niratan::anki
