// SPDX-License-Identifier: GPL-3.0-or-later

#include "viewmodels/anki/anki_queue_backend.h"

#include <QGuiApplication>

#include <optional>
#include <string>
#include <utility>

#include "services/anki/anki_config.h"
#include "services/anki/anki_connect.h"
#include "services/anki/duplicate_lookup.h"
#include "services/anki/note_queue.h"
#include "services/profiles/profile_repository.h"
#include "services/storage/app_paths.h"
#include "viewmodels/anki/mining_view_model_internal.h"

namespace niratan::viewmodels {

struct AnkiQueueBackend::State {
    State() { refresh_settings(); }

    // ankiConnectRequest reads ankiConnectConfig per request: reload the
    // active profile's stored configuration and move new requests to a
    // client for its transport when the address or API key changed.
    void refresh_settings() {
        if (auto current = profiles::ProfileRepository::at_data_root()) {
            repository = std::move(*current);
        }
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
            client = new detail::MiningConnection(connection, &clients);
        }
    }

    // A pass in progress keeps reading the settings it started with.
    void refresh_unless_sending() {
        if (!sender.is_sending()) {
            refresh_settings();
        }
    }

    profiles::ProfileRepository repository{storage::data_root()};
    anki::AnkiConfigStore config{storage::data_root(), repository};
    anki::NoteQueue queue{storage::data_root()};
    anki::AnkiReachability reachability;
    anki::DuplicateLookupService duplicates{storage::data_root(), queue, reachability};
    anki::AnkiRequestFunction request = [this](auto action, auto params, auto callback) {
        client->send(std::move(action), std::move(params), std::move(callback));
    };
    anki::NoteQueueSender sender{
        queue, reachability, duplicates, request,
        [this]() -> const anki::AnkiSettings& { return config.settings(); }};
    // Destroyed first, so pending callbacks end before the queue and sender.
    QObject clients;
    anki::AnkiConnectConfig connection;
    detail::MiningConnection* client = nullptr;
};

std::shared_ptr<AnkiQueueBackend> AnkiQueueBackend::shared() {
    static std::weak_ptr<AnkiQueueBackend> live;
    if (auto backend = live.lock()) {
        return backend;
    }
    std::shared_ptr<AnkiQueueBackend> backend(new AnkiQueueBackend());
    live = backend;
    return backend;
}

AnkiQueueBackend::AnkiQueueBackend() : state_(std::make_unique<State>()) {
    state_->queue.set_change_observer([this] { emit queueChanged(); });
    state_->sender.set_sending_observer([this](bool) { emit sendingChanged(); });
}

AnkiQueueBackend::~AnkiQueueBackend() = default;

anki::NoteQueue& AnkiQueueBackend::queue() {
    return state_->queue;
}

anki::AnkiReachability& AnkiQueueBackend::reachability() {
    return state_->reachability;
}

anki::DuplicateLookupService& AnkiQueueBackend::duplicates() {
    return state_->duplicates;
}

void AnkiQueueBackend::start() {
    ping_if_queued();
    // Headless tests run without a GUI application and so without its
    // application state.
    if (const auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        connect(app, &QGuiApplication::applicationStateChanged, this,
                [this](Qt::ApplicationState state) {
                    if (state == Qt::ApplicationActive) {
                        ping_if_queued();
                    }
                });
    }
}

void AnkiQueueBackend::ping() {
    state_->refresh_unless_sending();
    // Any reply is an AnkiConnect that answered; an unreachable failure only
    // updates the state.
    track_reachability(state_->request, state_->reachability)(
        "version", std::nullopt, [this](anki::AnkiConnectResult result) {
            if (!result.unreachable) {
                send_queued_notes();
            }
        });
}

void AnkiQueueBackend::ping_if_queued() {
    if (!state_->queue.notes().empty()) {
        ping();
    }
}

void AnkiQueueBackend::anki_connect_answered() {
    anki::AnkiConnectResult answered;
    answered.ok = true;
    state_->reachability.record(answered);
    send_queued_notes();
}

void AnkiQueueBackend::send_queued_notes() {
    state_->refresh_unless_sending();
    state_->sender.send_queued_notes();
}

bool AnkiQueueBackend::sending() const {
    return state_->sender.is_sending();
}

}  // namespace niratan::viewmodels
