// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the user reads about subtitle files, wherever they come from.

#pragma once

#include <QString>
#include <QStringList>

#include "services/subtitles/subtitle_install.h"
#include "services/subtitles/subtitle_match.h"

namespace niratan::viewmodels {

// The language the user looks for on Jimaku, whose files are Japanese.
inline const auto kJimakuLanguage = QStringLiteral("ja");

// Why a file was not saved; empty for none.
QString problem_text(subtitles::Problem problem);

// The parts that are not empty, side by side.
QString joined(QStringList parts);

// "Japanese", or that the name states none.
QString language_text(const subtitles::FileFacts& file);

// The season and episodes a file states when they are not the ones wanted.
QString numbering_text(const subtitles::FileFacts& file, const subtitles::Wanted& wanted);

}  // namespace niratan::viewmodels
