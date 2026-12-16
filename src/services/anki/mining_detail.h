// SPDX-License-Identifier: GPL-3.0-or-later
//
// Declarations shared by mining.cpp and mining_card.cpp: the media directory
// cache types, the card and media directory functions mining_card.cpp
// defines, and the request shortcut both send through. Module-private:
// nothing outside services/anki includes it.

#pragma once

#include <QJsonObject>

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include "services/anki/anki_requests.h"
#include "services/anki/mining.h"

namespace niratan::anki::mining_detail {

using MediaDirectory = std::optional<std::filesystem::path>;
using MediaDirectories = std::map<std::pair<std::string, std::string>, MediaDirectory>;
using NoteReady = std::function<void(QJsonObject)>;

// Card assembly and media handling live in mining_card.cpp.
// With a queue the card is built for it: no request, cached directory only,
// uploads stored in the queue with their markup in the fields.
void build_card(const MiningDependencies& deps, MediaDirectories& cache, MiningAttempt attempt,
                const AnkiSettings& settings, NoteQueue* queue, NoteReady ready);

// Defined in mining_card.cpp so video capture and card building share one
// transport cache. cached_only answers an uncached transport with no
// directory instead of asking AnkiConnect.
void resolve_media_directory(const MiningDependencies& deps, MediaDirectories& cache,
                             std::function<void(MediaDirectory)> callback, bool cached_only);

inline void send(const MiningDependencies& deps, Request request,
                 AnkiConnectClient::Callback callback) {
    deps.request(std::move(request.action), std::move(request.params), std::move(callback));
}

}  // namespace niratan::anki::mining_detail
