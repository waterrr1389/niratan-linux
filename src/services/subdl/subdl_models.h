// SPDX-License-Identifier: GPL-3.0-or-later
//
// What SubDL's API says. SubDL keeps all seasons of a series in one entry; every
// download is a zip archive that holds one subtitle or a pack.
//
// The replies are read tolerantly: a field that is missing or of another type
// than documented is unknown, and what is unknown never makes a file certain.

#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <optional>

#include "services/subtitles/subtitle_site.h"

namespace niratan::subdl {

// The works in the reply to a search by title or by file name, the one SubDL
// takes a file name for first and each once. nullopt for no such reply.
std::optional<QList<subtitles::Entry>> parse_entries(const QByteArray& reply);

struct Page {
    QList<subtitles::SiteFile> files;
    // How many the reply lists, which counts those left out here as well.
    int listed = 0;
    // Unknown when the reply does not say.
    std::optional<int> pages;
};

// The English subtitles of a reply. Those flagged as translated by a machine
// are left out.
std::optional<Page> parse_files(const QByteArray& reply);

// The downloads left today; -1 when the reply does not say. nullopt for a reply
// that is about no account.
std::optional<int> parse_account(const QByteArray& reply);

// The code of an error reply, such as "quota_exceeded"; empty when it has none.
QString error_code(const QByteArray& reply);

// The same work under the two ways SubDL writes its number, "sd12" and 12.
QString entry_number(const QString& id);

// The only entry whose name is the title and whose year fits. A year only one
// of the two states is no conflict, as SubDL states one for every work, but two
// works of the same name are only told apart by it.
std::optional<qsizetype> entry_named(const QList<subtitles::Entry>& entries, const QString& title,
                                     const QString& year);

// Marks the entries whose name another one has as well.
void mark_shared_titles(QList<subtitles::Entry>& entries);

}  // namespace niratan::subdl
