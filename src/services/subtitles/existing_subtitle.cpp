// SPDX-License-Identifier: GPL-3.0-or-later

#include "existing_subtitle.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>

#include "services/player/transcript_extractor.h"
#include "services/subtitles/text_encoding.h"

namespace niratan::subtitles {
namespace {

bool reads_as(const QString& path, const QString& language) {
    const auto bytes = player::read_subtitle_document(path);
    if (!bytes) {
        return false;
    }
    if (language == u"ja") {
        const auto text = decode_text(*bytes);
        return text &&
            std::ranges::any_of(*text, [](QChar c) { return c >= u'\u3041' && c <= u'\u30fa'; });
    }
    static const QRegularExpression common(
        QStringLiteral(R"(\b(the|you|and|what|that|not|this|with)\b)"),
        QRegularExpression::CaseInsensitiveOption);
    constexpr int kEnough = 4;
    const auto text = decode_english_text(*bytes);
    QSet<QString> found;
    if (language == u"en" && text) {
        for (const auto& match : common.globalMatch(*text)) {
            found.insert(match.captured().toLower());
        }
    }
    return found.size() >= kEnough;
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
            if (unmarked.isEmpty() && name.languages.isEmpty() &&
                reads_as(sidecar.file.filePath(), language)) {
                unmarked = sidecar.file.fileName();
            }
        }
    }
    return unmarked;
}

}  // namespace niratan::subtitles
