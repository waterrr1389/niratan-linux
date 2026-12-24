// SPDX-License-Identifier: GPL-3.0-or-later

#include "mining.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QString>

#include <memory>
#include <utility>

#include "services/anki/anki_config.h"
#include "services/anki/anki_requests.h"
#include "services/anki/mining_detail.h"
#include "services/anki/mining_gate.h"

namespace niratan::anki {

namespace {

using mining_detail::send;

AnkiMiningResult failed(std::string message) {
    return {AnkiMiningStatus::failed, std::move(message), std::nullopt};
}

AnkiMiningResult profile_changed() {
    return failed(QCoreApplication::translate(
                      "AnkiMining", "The active Profile changed. Try adding the card again.")
                      .toStdString());
}

bool same_profile(const MiningDependencies& deps, const std::string& id) {
    return deps.repository_profile_id() == id && deps.anki_profile_id() == id;
}

AnkiMiningResult from_gate(MiningResult result) {
    const auto status = result.status == MiningStatus::duplicate ? AnkiMiningStatus::duplicate
                                                                 : AnkiMiningStatus::failed;
    return {status, std::move(result.message), result.note_id};
}

// Queues the attempt as the online add would have built it, and the mine
// answers at once.
void queue_attempt(const MiningDependencies& deps, mining_detail::MediaDirectories& cache,
                   NoteQueue& queue, MiningAttempt attempt, const AnkiSettings& settings,
                   std::string word, MiningService::Callback callback) {
    mining_detail::build_card(
        deps, cache, std::move(attempt), settings, &queue,
        [&queue, word = std::move(word), callback = std::move(callback)](QJsonObject note) {
            QueuedNote entry;
            entry.pending = {word, note.value("modelName").toString().toStdString(),
                             note.value("deckName").toString().toStdString(), reference_date_now()};
            const QJsonObject fields = note.value("fields").toObject();
            for (auto it = fields.begin(); it != fields.end(); ++it) {
                entry.fields.emplace(it.key().toStdString(), it.value().toString().toStdString());
            }
            for (const QJsonValue& tag : note.value("tags").toArray()) {
                entry.tags.push_back(tag.toString().toStdString());
            }
            queue.add(std::move(entry));
            callback({AnkiMiningStatus::added,
                      QCoreApplication::translate("AnkiMining", "Waiting to send to Anki.")
                          .toStdString(),
                      std::nullopt});
        });
}

// An addNote error for the card being added: one a setting causes in words
// that name the setting, any other as AnkiConnect wrote it.
std::string add_error_text(std::string error) {
    if (error == "cannot create note because it is empty") {
        return QCoreApplication::translate(
                   "AnkiMining",
                   "No field is filled in. Choose what goes on the card in Settings > Anki.")
            .toStdString();
    }
    if (error.starts_with("deck was not found")) {
        return QCoreApplication::translate(
                   "AnkiMining",
                   "The deck no longer exists in Anki. Choose another in Settings > Anki.")
            .toStdString();
    }
    if (error.starts_with("model was not found")) {
        return QCoreApplication::translate(
                   "AnkiMining",
                   "The note type no longer exists in Anki. Choose another in Settings > Anki.")
            .toStdString();
    }
    return error;
}

// queue_instead runs, instead of any answer, when addNote finds AnkiConnect
// unreachable.
void submit_note(const MiningDependencies& deps, DuplicateLookupService& lookup, QJsonObject note,
                 std::string expression, MiningService::Callback callback,
                 std::function<void()> queue_instead) {
    send(deps, add_note_request(note),
         [&deps, &lookup, expression = std::move(expression), callback = std::move(callback),
          queue_instead = std::move(queue_instead)](AnkiConnectResult reply) mutable {
             if (reply.unreachable) {
                 queue_instead();
                 return;
             }
             auto outcome = parse_add_note_result(reply);
             if (!outcome.note_id) {
                 callback(
                     failed(outcome.request_failed
                                ? add_error_text(std::move(outcome.error))
                                : QCoreApplication::translate(
                                      "AnkiMining", "AnkiConnect did not return the added note ID.")
                                      .toStdString()));
                 return;
             }
             lookup.add_saved_word(expression);
             deps.clear_media();
             AnkiMiningResult added{
                 AnkiMiningStatus::added,
                 QCoreApplication::translate("AnkiMining", "Added to Anki.").toStdString(),
                 outcome.note_id};
             // AnkiConnect just answered, so send the queue.
             const auto send_queue = [&deps] {
                 if (deps.send_queued_notes) {
                     deps.send_queued_notes();
                 }
             };
             if (const auto& transport = deps.settings().transport;
                 transport && transport->force_sync) {
                 send(deps, sync_request(),
                      [callback = std::move(callback), added = std::move(added),
                       send_queue](AnkiConnectResult) mutable {
                          callback(std::move(added));
                          send_queue();
                      });
             } else {
                 callback(std::move(added));
                 send_queue();
             }
         });
}

}  // namespace

QJsonObject AnkiMiningResult::web_payload() const {
    QString name;
    switch (status) {
        case AnkiMiningStatus::added:
            name = "added";
            break;
        case AnkiMiningStatus::duplicate:
            name = "duplicate";
            break;
        case AnkiMiningStatus::failed:
            name = "failed";
            break;
    }
    QJsonObject payload{{"status", name}, {"message", QString::fromStdString(message)}};
    if (note_id) {
        payload.insert("noteID", QString::number(*note_id));
    }
    return payload;
}

MiningService::MiningService(DuplicateLookupService& duplicate_lookup, NoteQueue& queue,
                             AnkiReachability& reachability, MiningDependencies dependencies)
    : duplicate_lookup_(duplicate_lookup), queue_(queue), reachability_(reachability),
      dependencies_(std::move(dependencies)) {
    // Every request of the service, the duplicate lookups it starts included,
    // updates the shared reachability.
    dependencies_.request = track_reachability(std::move(dependencies_.request), reachability_);
}

void MiningService::preflight(Strings content, PreflightCallback callback) {
    const auto profile_id = dependencies_.repository_profile_id();
    dependencies_.activate_profile(profile_id);
    const auto& settings = dependencies_.settings();
    const MiningSettings gate{.selected_deck = settings.selected_deck,
                              .selected_note_type = settings.selected_note_type,
                              .allow_dupes = settings.allow_dupes};
    // Probe the gate for a lookup without evaluating video capture, which
    // may not have happened yet. Reapply it with the real verdict only
    // after checking the profile that was active before activation.
    std::optional<std::string> expression;
    auto verdict = gate_anki_mining(gate, content, {}, [&expression](std::string_view word) {
        expression = word;
        return DuplicateLookupResult{};
    });
    if (verdict) {
        callback(from_gate(std::move(*verdict)));
        return;
    }
    if (!expression) {
        callback(std::nullopt);
        return;
    }
    duplicate_lookup_.lookup(
        *expression, settings, dependencies_.request,
        [this, profile_id, gate, content = std::move(content),
         callback = std::move(callback)](DuplicateLookupResult duplicate) {
            if (!same_profile(dependencies_, profile_id)) {
                callback(profile_changed());
                return;
            }
            auto result = gate_anki_mining(gate, content, {},
                                           [&duplicate](std::string_view) { return duplicate; });
            callback(result ? std::optional(from_gate(std::move(*result))) : std::nullopt);
        });
}

void MiningService::mine(MiningAttempt attempt, Callback callback) {
    callback = [card_made = dependencies_.card_made,
                callback = std::move(callback)](AnkiMiningResult result) {
        if (card_made && result.status == AnkiMiningStatus::added) {
            card_made();
        }
        callback(std::move(result));
    };
    const auto profile_id =
        attempt.profile_id ? *attempt.profile_id : dependencies_.repository_profile_id();
    if (dependencies_.repository_profile_id() != profile_id) {
        callback(profile_changed());
        return;
    }
    dependencies_.activate_profile(profile_id);
    const bool preflight_passed = attempt.preflight_already_passed;
    auto preflight_content = preflight_passed ? Strings{} : attempt.content;
    auto begin_add = [this, profile_id, attempt = std::move(attempt),
                      callback =
                          std::move(callback)](std::optional<AnkiMiningResult> verdict) mutable {
        if (verdict) {
            callback(std::move(*verdict));
            return;
        }
        if (!attempt.preflight_already_passed && !same_profile(dependencies_, profile_id)) {
            callback(profile_changed());
            return;
        }
        const auto& settings = dependencies_.settings();
        MiningSettings media_gate;
        media_gate.needs_video_screenshot = needs_video_screenshot(settings.field_mappings);
        media_gate.needs_video_audio_clip = needs_video_audio_clip(settings.field_mappings);
        if (auto result =
                gate_anki_mining(media_gate, attempt.content, attempt.context, {}, true)) {
            callback(from_gate(std::move(*result)));
            return;
        }
        if (!settings.selected_deck || !settings.selected_note_type) {
            callback(failed(
                QCoreApplication::translate("AnkiMining", "Failed to add card.").toStdString()));
            return;
        }
        const auto found = attempt.content.find("expression");
        auto expression = found == attempt.content.end() ? std::string{} : found->second;
        if (!reachability_.reachable()) {
            queue_attempt(dependencies_, media_directories_, queue_, std::move(attempt), settings,
                          std::move(expression), std::move(callback));
            return;
        }
        // Kept to build the same attempt again for the queue when AnkiConnect
        // turns out unreachable during the add.
        auto retry = std::make_shared<std::pair<MiningAttempt, AnkiSettings>>(attempt, settings);
        auto queue_instead = [this, retry, expression, callback]() mutable {
            queue_attempt(dependencies_, media_directories_, queue_, std::move(retry->first),
                          retry->second, std::move(expression), std::move(callback));
        };
        mining_detail::build_card(
            dependencies_, media_directories_, std::move(attempt), settings, nullptr,
            [this, expression, callback,
             queue_instead = std::move(queue_instead)](QJsonObject note) mutable {
                // Every request of the add is tracked, so an unreachable
                // getMediaDirPath or storeMediaFile shows here.
                if (!reachability_.reachable()) {
                    queue_instead();
                    return;
                }
                submit_note(dependencies_, duplicate_lookup_, std::move(note),
                            std::move(expression), std::move(callback), std::move(queue_instead));
            });
    };
    if (preflight_passed) {
        begin_add(std::nullopt);
    } else {
        preflight(std::move(preflight_content), std::move(begin_add));
    }
}

void MiningService::media_directory(
    std::function<void(std::optional<std::filesystem::path>)> callback) {
    mining_detail::resolve_media_directory(dependencies_, media_directories_, std::move(callback),
                                           false);
}

}  // namespace niratan::anki
