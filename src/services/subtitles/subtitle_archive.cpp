// SPDX-License-Identifier: GPL-3.0-or-later

#include "subtitle_archive.h"

#include <zip.h>

#include <algorithm>
#include <array>
#include <utility>

#include "services/subtitles/subtitle_match.h"
#include "services/subtitles/text_encoding.h"

namespace niratan::subtitles {

void SubtitleArchive::Closer::operator()(struct zip* archive) const {
    zip_discard(archive);
}

SubtitleArchive::SubtitleArchive(SubtitleArchive&&) noexcept = default;

// The archive goes before the bytes it reads from.
SubtitleArchive& SubtitleArchive::operator=(SubtitleArchive&& other) noexcept {
    archive_ = std::move(other.archive_);
    bytes_ = std::move(other.bytes_);
    limits_ = other.limits_;
    read_bytes_ = other.read_bytes_;
    names_ = std::move(other.names_);
    entries_ = std::move(other.entries_);
    return *this;
}

SubtitleArchive::~SubtitleArchive() = default;

std::optional<SubtitleArchive> SubtitleArchive::open(QByteArray bytes, ArchiveLimits limits) {
    SubtitleArchive result;
    result.limits_ = limits;
    result.bytes_ = std::make_unique<QByteArray>(std::move(bytes));
    zip_source_t* source = zip_source_buffer_create(
        result.bytes_->constData(), zip_uint64_t(result.bytes_->size()), 0, nullptr);
    if (source == nullptr) {
        return std::nullopt;
    }
    result.archive_.reset(zip_open_from_source(source, ZIP_RDONLY, nullptr));
    if (!result.archive_) {
        zip_source_free(source);
        return std::nullopt;
    }
    const auto count = zip_get_num_entries(result.archive_.get(), 0);
    if (count < 0 || count > limits.entries) {
        return std::nullopt;
    }
    for (zip_uint64_t index = 0; index < zip_uint64_t(count); ++index) {
        const char* raw = zip_get_name(result.archive_.get(), index, ZIP_FL_ENC_RAW);
        if (raw == nullptr) {
            continue;
        }
        // Old archivers store Japanese names in Shift-JIS without saying so.
        QString name = decode_text(raw).value_or(QString::fromLatin1(raw));
        name.replace(u'\\', u'/');
        const QString file = name.mid(name.lastIndexOf(u'/') + 1);
        // macOS adds a second entry for every file.
        const bool shadow =
            file.startsWith(u"._") || name.startsWith(u"__MACOSX/") || name.contains(u"/__MACOSX/");
        if (!shadow && kind_of(file) == FileKind::text) {
            result.names_.append(name);
            result.entries_.append(index);
        }
    }
    return result;
}

std::optional<QByteArray> SubtitleArchive::read(qsizetype index) {
    const std::unique_ptr<zip_file_t, decltype(&zip_fclose)> file(
        zip_fopen_index(archive_.get(), entries_.at(index), 0), zip_fclose);
    if (!file) {
        return std::nullopt;
    }
    const qint64 limit = std::min(limits_.file_bytes, limits_.total_bytes - read_bytes_);
    QByteArray result;
    std::array<char, 64 * 1024> block;
    while (true) {
        const auto count = zip_fread(file.get(), block.data(), block.size());
        if (count < 0 || result.size() + count > limit) {
            return std::nullopt;
        }
        if (count == 0) {
            return result;
        }
        result.append(block.data(), count);
        read_bytes_ += count;
    }
}

std::optional<QByteArray> SubtitleArchive::read_named(const QString& name) {
    if (const auto index = names_.indexOf(name); index >= 0) {
        return read(index);
    }
    const auto own_name = [](const QString& path) { return path.mid(path.lastIndexOf(u'/') + 1); };
    std::optional<qsizetype> found;
    for (qsizetype index = 0; index < names_.size(); ++index) {
        if (own_name(names_.at(index)) == own_name(name)) {
            if (found) {
                return std::nullopt;
            }
            found = index;
        }
    }
    return found ? read(*found) : std::nullopt;
}

}  // namespace niratan::subtitles
