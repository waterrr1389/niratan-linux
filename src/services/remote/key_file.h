// SPDX-License-Identifier: GPL-3.0-or-later
//
// An API key in a file of its own, {"apiKey": string}, readable by the owner
// only, as a key opens the whole account. A missing or damaged file reads as no
// key; an empty path, as when there is no home directory, keeps nothing.

#pragma once

#include <QString>

#include <filesystem>

namespace niratan::remote {

class KeyFile {
   public:
    explicit KeyFile(std::filesystem::path file);

    // Empty when none is stored.
    QString key() const;
    bool save(const QString& key);
    bool clear();

   private:
    std::filesystem::path file_;
};

}  // namespace niratan::remote
