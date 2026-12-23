// SPDX-License-Identifier: GPL-3.0-or-later
//
// What Jimaku's API says, and finding a video's work among its answers. Jimaku
// keeps the subtitles of a work, or of one of its seasons, in an entry of its
// own.

#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <optional>

namespace niratan::jimaku {

struct Entry {
    int id = 0;
    // In Latin letters; it may be the only name.
    QString name;
    QString english_name;
    QString japanese_name;
    bool anime = false;
    bool movie = false;
    // Not yet looked at by the site's editors.
    bool unverified = false;

    bool operator==(const Entry&) const = default;
};

struct RemoteFile {
    // Written by whoever uploaded it: a label, never a path.
    QString name;
    QString url;
    qint64 size = 0;

    bool operator==(const RemoteFile&) const = default;
};

// nullopt for a reply that is no list of entries, which differs from an empty
// list.
std::optional<QList<Entry>> parse_entries(const QByteArray& reply);
std::optional<QList<RemoteFile>> parse_files(const QByteArray& reply);

struct Search {
    QString title;
    // Jimaku searches either anime or everything else.
    bool anime = true;

    bool operator==(const Search&) const = default;
};

// What to ask for a title, most exact first: as it is, without the "劇場版" or
// "映画" that Jimaku leaves out, and without its season's number; each among
// anime and then among the rest, as a drama may share its anime's title.
QList<Search> searches_for(const QString& title);

// The only entry one of whose names is the title, season included; nullopt
// when there is none or more than one. A year in brackets is no part of a name,
// but it has to be the video's: when either states one and the other does not,
// or another, nothing says which work is meant.
std::optional<qsizetype> entry_named(const QList<Entry>& entries, const QString& title,
                                     const QString& year = {});

}  // namespace niratan::jimaku
