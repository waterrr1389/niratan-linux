// SPDX-License-Identifier: GPL-3.0-or-later
//
// The work and volume a book belongs to, told from its title. A title such as
// "この素晴らしい世界に祝福を！２　中二病でも魔女がしたい！" runs work, volume and
// subtitle together, and only Jiten's names tell where the work ends.
//
// Names are compared by their letters and digits alone, without regard to
// width, case, spaces and punctuation.

#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

#include "services/jiten/jiten_models.h"

namespace niratan::jiten {

// Without what a shop adds: "【電子特典付き】", "(MF文庫J)".
QString plain_book_title(const QString& title);

// What to search for, one after another until a work matches: beginnings of the
// title, cut where a subtitle or a number may start, the shortest first. What a
// short one finds includes the works with longer names, so the first is
// usually enough. Empty for a title of fewer than two letters.
QStringList book_searches(const QString& title);

// The work whose name the title begins with, the longest when several do, so
// that a spin-off is not taken for the work it is named after.
std::optional<qsizetype> matching_book(const QString& title, const QList<Title>& works);

// The volume the title names after the work's name ("2", "4.5", "Ⅱ", "第三巻",
// "上"), or nullopt. After a name the title only begins like, the volume follows
// what the two share. "下" is the third of three `volumes`, else the second.
std::optional<double> book_volume(const QString& title, const QString& work, qsizetype volumes = 0);

// Whether the title goes on with a part of the work, as in "第四部「…II」". Its
// volumes are counted from the part's beginning and Jiten's from the work's, so
// the title does not tell which one it is.
bool names_part(const QString& title, const QString& work);

}  // namespace niratan::jiten
