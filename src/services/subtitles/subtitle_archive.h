// SPDX-License-Identifier: GPL-3.0-or-later
//
// The subtitle files of a zip archive held in memory. Nothing is unpacked to
// disk, and an entry's name is only ever a label. Every limit holds while an
// entry is read, whatever size the archive states for it.

#pragma once

#include <QByteArray>
#include <QStringList>

#include <memory>
#include <optional>

struct zip;

namespace niratan::subtitles {

struct ArchiveLimits {
    qint64 entries = 5000;
    qint64 file_bytes = 16 * 1024 * 1024;
    // Over all the files read from one archive.
    qint64 total_bytes = 64 * 1024 * 1024;
};

class SubtitleArchive {
   public:
    // nullopt when the bytes are no zip archive or it has too many entries.
    static std::optional<SubtitleArchive> open(QByteArray bytes, ArchiveLimits limits = {});

    SubtitleArchive(SubtitleArchive&&) noexcept;
    SubtitleArchive& operator=(SubtitleArchive&&) noexcept;
    ~SubtitleArchive();

    // Its text subtitles, each after the folders it lies in ("Season 2/01.srt").
    const QStringList& names() const { return names_; }
    // nullopt when the entry is damaged, encrypted or over a limit.
    std::optional<QByteArray> read(qsizetype index);
    // The entry of that name or, as a site may list a pack without its folders,
    // the only one whose own name it is.
    std::optional<QByteArray> read_named(const QString& name);

   private:
    struct Closer {
        void operator()(struct zip* archive) const;
    };

    SubtitleArchive() = default;

    // The archive reads from these, so they stay as long as it does.
    std::unique_ptr<QByteArray> bytes_;
    std::unique_ptr<struct zip, Closer> archive_;
    ArchiveLimits limits_;
    qint64 read_bytes_ = 0;
    QStringList names_;
    QList<quint64> entries_;
};

}  // namespace niratan::subtitles
