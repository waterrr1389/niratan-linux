// SPDX-License-Identifier: GPL-3.0-or-later
//
// write_zip writes the given entries, in order, to a new archive (replacing
// any file at path) and leaves no file behind when an entry cannot be added
// or the archive cannot be written. Entries are stored with libzip's default
// compression.

#pragma once

#include <zip.h>

#include <filesystem>
#include <span>
#include <string_view>
#include <utility>

namespace niratan::test {

inline bool write_zip(const std::filesystem::path& path,
                      std::span<const std::pair<const char*, std::string_view>> entries) {
    int error = 0;
    zip_t* archive = zip_open(path.c_str(), ZIP_CREATE | ZIP_TRUNCATE, &error);
    if (archive == nullptr) {
        return false;
    }
    for (const auto& [name, bytes] : entries) {
        auto* source = zip_source_buffer(archive, bytes.data(), bytes.size(), 0);
        if (source == nullptr || zip_file_add(archive, name, source, 0) < 0) {
            if (source != nullptr) {
                zip_source_free(source);
            }
            zip_discard(archive);
            return false;
        }
    }
    if (zip_close(archive) < 0) {
        zip_discard(archive);
        return false;
    }
    return true;
}

}  // namespace niratan::test
