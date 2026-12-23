// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the user reads about subtitle files, wherever they come from.

#pragma once

#include <QString>
#include <QStringList>

#include "services/remote/remote_answer.h"
#include "services/subtitles/subtitle_install.h"
#include "services/subtitles/subtitle_match.h"

namespace niratan::viewmodels {

// What to tell the user about a failed request to a site; empty for none.
QString failure_text(const QString& site, remote::Failure failure);

// Why a file was not saved; empty for none.
QString problem_text(subtitles::Problem problem);

// The parts that are not empty, side by side.
QString joined(QStringList parts);

// "Japanese", or that the name states none.
QString language_text(const subtitles::FileFacts& file);

// Whom the file is for, or that it is no whole text; empty for an ordinary one.
QString lesser_text(const subtitles::FileFacts& file);

// The season and episodes a file states when they are not the ones wanted.
QString numbering_text(const subtitles::FileFacts& file, const subtitles::Wanted& wanted);

}  // namespace niratan::viewmodels
