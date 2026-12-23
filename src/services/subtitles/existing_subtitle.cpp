// SPDX-License-Identifier: GPL-3.0-or-later

#include "existing_subtitle.h"

#include <QDir>
#include <QFileInfo>

#include <algorithm>

#include "services/player/transcript_extractor.h"
#include "services/subtitles/sidecar_name.h"
#include "services/subtitles/subtitle_match.h"
#include "services/subtitles/text_encoding.h"

namespace niratan::subtitles {
namespace {

bool holds_kana(const QString& path) {
    const auto bytes = player::read_subtitle_document(path);
    const auto text = bytes ? decode_text(*bytes) : std::nullopt;
    return text &&
        std::ranges::any_of(*text, [](QChar c) { return c >= u'\u3041' && c <= u'\u30fa'; });
}

}  // namespace

QString existing_subtitle(const QString& video_path, const QString& language,
                          const QStringList& folders) {
    const QString stem = QFileInfo(video_path).completeBaseName();
    QString unmarked;
    for (const auto& folder : folders) {
        for (const auto& entry : QDir(folder).entryInfoList(QDir::Files, QDir::Name)) {
            const QString name = entry.completeBaseName();
            if (kind_of(entry.fileName()) != FileKind::text || !name.startsWith(stem)) {
                continue;
            }
            const QString suffix = name.mid(stem.size());
            if (!suffix.isEmpty() && !suffix.startsWith(u'.') && !suffix.startsWith(u' ')) {
                continue;
            }
            const auto languages = sidecar_name(suffix).languages;
            if (languages.contains(language)) {
                return entry.fileName();
            }
            if (unmarked.isEmpty() && languages.isEmpty() && language == u"ja" &&
                holds_kana(entry.filePath())) {
                unmarked = entry.fileName();
            }
        }
    }
    return unmarked;
}

}  // namespace niratan::subtitles
