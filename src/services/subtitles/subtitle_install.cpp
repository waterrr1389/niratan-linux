// SPDX-License-Identifier: GPL-3.0-or-later

#include "subtitle_install.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryFile>
#include <QUrl>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

#include "services/player/subtitle_document.h"
#include "services/player/transcript_extractor.h"
#include "services/subtitles/subtitle_match.h"
#include "services/subtitles/text_encoding.h"

namespace niratan::subtitles {
namespace {

// Linux's limit for one name in a folder.
constexpr qsizetype kMaxNameBytes = 255;
constexpr int kMaxCopies = 99;
constexpr std::array kExtensions{"srt", "vtt", "ass", "ssa"};

// The last line of a slower release starts within this.
double latest_start(double video_duration) {
    return video_duration * 1.15 + 60;
}

bool in_use(const QString& path) {
    const QFileInfo info(path);
    return info.exists() || info.isSymLink();
}

bool holds(const QString& path, const QByteArray& bytes) {
    return QFileInfo(path).size() == bytes.size() &&
        player::read_subtitle_document(path) == std::optional(bytes);
}

enum class Taken { yes, name_in_use, failed };

// Gives the file at `from` the name `to`, unless something has it already.
Taken take_name(const QString& from, const QString& to) {
    const QByteArray source = QFile::encodeName(from);
    const QByteArray target = QFile::encodeName(to);
    if (::renameat2(AT_FDCWD, source.constData(), AT_FDCWD, target.constData(), RENAME_NOREPLACE) ==
        0) {
        return Taken::yes;
    }
    // Some file systems know no such rename; a second link to the file never
    // replaces anything either.
    if ((errno == EINVAL || errno == ENOSYS) &&
        ::link(source.constData(), target.constData()) == 0) {
        ::unlink(source.constData());
        return Taken::yes;
    }
    return errno == EEXIST ? Taken::name_in_use : Taken::failed;
}

// The saved file's path; empty when the folder does not take it.
QString save_in(const QString& folder, const QString& stem, const CheckedSubtitle& subtitle) {
    QTemporaryFile file(folder + QStringLiteral("/.niratan-XXXXXX.tmp"));
    if (!file.open() || file.write(subtitle.bytes) != subtitle.bytes.size() || !file.flush() ||
        ::fsync(file.handle()) != 0 ||
        !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup |
                             QFile::ReadOther)) {
        return {};
    }
    for (int copy = 1; copy <= kMaxCopies; ++copy) {
        const QString number = copy == 1 ? QString() : u'.' + QString::number(copy);
        const QString name = folder + u'/' + stem + number + u'.';
        const QString path = name + subtitle.extension;
        if (in_use(path) && holds(path, subtitle.bytes)) {
            return path;
        }
        if (std::ranges::any_of(kExtensions, [&name](const char* extension) {
                return in_use(name + QString::fromLatin1(extension));
            })) {
            continue;
        }
        const auto taken = take_name(file.fileName(), path);
        if (taken == Taken::yes) {
            file.setAutoRemove(false);
            return path;
        }
        if (taken == Taken::failed) {
            return {};
        }
    }
    return {};
}

}  // namespace

CheckedSubtitle check_subtitle(const QByteArray& bytes, const QString& name, double video_duration,
                               const QString& language) {
    CheckedSubtitle result;
    const auto refused = [&result](Problem problem) {
        result.problem = problem;
        return result;
    };
    if (kind_of(name) != FileKind::text || bytes.size() > player::kMaxSubtitleDocumentBytes) {
        return refused(Problem::not_a_subtitle);
    }
    result.extension = name.mid(name.lastIndexOf(u'.') + 1).toLower();
    const auto text = language == u"en" ? decode_english_text(bytes) : decode_text(bytes);
    if (!text) {
        return refused(Problem::unknown_encoding);
    }
    result.bytes = text->toUtf8();
    const auto parsed = player::parse_subtitle_document(
        result.bytes, QUrl::fromLocalFile(QStringLiteral("/subtitle.") + result.extension));
    if (!parsed.document || result.bytes.size() > player::kMaxSubtitleDocumentBytes) {
        return refused(Problem::not_a_subtitle);
    }
    if (video_duration > 0) {
        // The cues lie in the order they start in. When one ends says less: a
        // group's watermark may be set to stay for hours.
        const auto& last = parsed.document->cues.back();
        if (last.start_time > latest_start(video_duration)) {
            return refused(Problem::longer_than_video);
        }
        result.covers_little = last.end_time < video_duration / 2;
    }
    return result;
}

QStringList subtitle_folders(const QString& video_path, const std::filesystem::path& data_root) {
    const QFileInfo video(video_path);
    QStringList folders{video.absolutePath()};
    if (!data_root.empty()) {
        const auto hash =
            QCryptographicHash::hash(video.absoluteFilePath().toUtf8(), QCryptographicHash::Sha256);
        folders.append(QString::fromStdString((data_root / "video_subtitles").string()) + u'/' +
                       QString::fromLatin1(hash.toHex()));
    }
    return folders;
}

Installed install_subtitle(const CheckedSubtitle& subtitle, const QString& video_path,
                           const QString& language, const QStringList& folders) {
    if (subtitle.problem != Problem::none) {
        return {.problem = subtitle.problem, .path = {}, .beside_video = false};
    }
    const QFileInfo video(video_path);
    const QString suffix = u'.' + language;
    for (const QString& folder : folders) {
        const bool beside_video = folder == video.absolutePath();
        QString stem = video.completeBaseName() + suffix;
        if (!beside_video) {
            // Only a folder of our own is created; it holds one video's files,
            // so there the name matters less than that it fits.
            QDir().mkpath(folder);
            if (stem.toUtf8().size() > kMaxNameBytes - 10) {
                stem = QStringLiteral("subtitle") + suffix;
            }
        }
        if (const QString path = save_in(folder, stem, subtitle); !path.isEmpty()) {
            return {.problem = Problem::none, .path = path, .beside_video = beside_video};
        }
    }
    return {.problem = Problem::not_saved, .path = {}, .beside_video = false};
}

}  // namespace niratan::subtitles
