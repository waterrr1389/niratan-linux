// SPDX-License-Identifier: GPL-3.0-or-later

#include "existing_subtitle.h"

#include <algorithm>

#include "services/player/transcript_extractor.h"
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
                          const QStringList& folders, SidecarFolders& listed) {
    QString unmarked;
    for (const auto& folder : folders) {
        for (const auto& sidecar : listed.sidecars(video_path, folder)) {
            const auto name = sidecar_name(sidecar.suffix);
            if (name.forced) {
                continue;
            }
            if (name.languages.contains(language)) {
                return sidecar.file.fileName();
            }
            if (unmarked.isEmpty() && name.languages.isEmpty() && language == u"ja" &&
                holds_kana(sidecar.file.filePath())) {
                unmarked = sidecar.file.fileName();
            }
        }
    }
    return unmarked;
}

}  // namespace niratan::subtitles
