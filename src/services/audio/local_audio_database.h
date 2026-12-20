// SPDX-License-Identifier: GPL-3.0-or-later
//
// AudioView.swift (audioDbURL, importAudioDb, deleteAudioDb, calcAudioDbSize)
// and BookStorage.swift (copySecurityScopedFile, replaceFile, delete).
// Import deletes the old database before copying; a failed copy leaves no
// database. A missing destination is not an error on deletion.

#pragma once

#include <string>

class QString;
class QUrl;

namespace niratan::audio {

std::string local_audio_database_path();
QString local_audio_database_size();
bool import_local_audio_database(const QUrl& file);
bool delete_local_audio_database();

}  // namespace niratan::audio
