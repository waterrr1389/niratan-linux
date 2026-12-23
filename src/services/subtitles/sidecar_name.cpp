// SPDX-License-Identifier: GPL-3.0-or-later

#include "sidecar_name.h"

#include <QRegularExpression>

#include "services/subtitles/subtitle_match.h"

namespace niratan::subtitles {

SidecarName sidecar_name(const QString& suffix) {
    static const QRegularExpression separator(QStringLiteral(R"([\s.]+)"));
    static const QRegularExpression number(QStringLiteral(R"(\.([2-9]|[1-9]\d)$)"));
    SidecarName result;
    for (const auto& part : suffix.split(separator, Qt::SkipEmptyParts)) {
        // As the end of a file name, where a language is looked for.
        result.languages +=
            facts_of(QStringLiteral("x.") + part + QStringLiteral(".srt")).languages;
    }
    result.languages.removeDuplicates();
    if (const auto match = number.match(suffix); match.hasMatch() && !result.languages.isEmpty()) {
        result.copy = match.captured(1).toInt();
    }
    return result;
}

}  // namespace niratan::subtitles
