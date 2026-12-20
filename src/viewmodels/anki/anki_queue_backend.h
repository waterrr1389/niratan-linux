// SPDX-License-Identifier: GPL-3.0-or-later
//
// The process-wide offline Anki queue, following Hoshi Reader 3faf24c:
// Core/Anki/AnkiQueue.swift (AnkiQueue.shared), Core/Anki/AnkiManager.swift
// (init, pingAnkiConnect, addNoteAnkiConnect's ping after queueing) and
// App/HoshiReader.swift (the ping when the scene becomes active), with
// Niratan's Core/AnkiManager.swift handleAppBecameActive as the Linux trigger.
//
// One AnkiQueueBackend per data root holds the NoteQueue, the shared
// AnkiReachability and the NoteQueueSender. shared() returns the live one or
// creates it for the current data root; main keeps it alive from start to
// exit, so every mining host and the Anki settings page see the same queue
// even with no popup open. The transport for pings and sends is the stored
// Anki configuration of the active profile, read again before each ping and
// each send pass, so a new address or API key saved by the settings page is
// used from the next one on.
//
// ping (pingAnkiConnect) sends one "version" request. Any reply marks
// AnkiConnect reachable and starts a send pass; an unreachable failure marks
// it unreachable and sends nothing else. The backend pings only when the
// queue is not empty: at start() and when the application becomes active
// (ping_if_queued), and after a note was queued (the mining host calls ping).
// There is no background retry loop. A settings page ping that connects calls
// anki_connect_answered, which marks AnkiConnect reachable and starts a send
// pass.

#pragma once

#include <QObject>

#include <memory>

namespace niratan::anki {
class AnkiReachability;
class DuplicateLookupService;
class NoteQueue;
}  // namespace niratan::anki

namespace niratan::viewmodels {

class AnkiQueueBackend : public QObject {
    Q_OBJECT

   public:
    // The owner for the current data root, created when none is alive.
    static std::shared_ptr<AnkiQueueBackend> shared();
    ~AnkiQueueBackend() override;

    anki::NoteQueue& queue();
    anki::AnkiReachability& reachability();
    // The saved words and duplicate lookup, built on this queue and
    // reachability, so a sent note's word is seen by the next lookup.
    anki::DuplicateLookupService& duplicates();

    // Pings when the queue is not empty and follows QGuiApplication's
    // application state from then on. Called once at application start.
    void start();

    void ping();
    void ping_if_queued();
    void anki_connect_answered();
    // sendQueuedNotes with the stored configuration.
    void send_queued_notes();

    // AnkiQueue.isSending: true from the start of a send pass to its end.
    bool sending() const;

   signals:
    // The queue changed from any writer (a mining host, the sender, the
    // settings page), after the change is stored.
    void queueChanged();
    void sendingChanged();

   private:
    AnkiQueueBackend();

    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace niratan::viewmodels
