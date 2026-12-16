// SPDX-License-Identifier: GPL-3.0-or-later
//
// Row projection shared by the video library's row builder, its section
// builders and its commands. Module-private: only the video library view
// model's sources and its tests include it.
//
// A Row carries the catalog item, the source name (parent folder when the
// source is unknown), the cached playback state, the metadata and the
// source-relative organization Swift's `organization(for:source:)` derives.
//
// row_map also carries the texts the list row and the poster card show
// beside the title (VideoLibraryRowView, VideoLibraryPosterCardView):
// - sizeText: file_size_text of the file size.
// - playbackText: "" without playback, "Watched" when finished,
//   "<time> left" when the playback map has `remaining` (not finished, with
//   a duration above the position), else the position's time.
//   Times are format_playback_time (VideoTimeFormatter.string(from:)):
//   whole seconds, "m:ss" below an hour, "h:mm:ss" from one. A non-finite
//   time gives "0:00" where the former QML printed "NaN:NaN"; a stored
//   position or duration is always finite.
// - modifiedText: modified_text of the modification date.

#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <optional>

#include "services/player/playback_history.h"
#include "services/video/library_catalog.h"

namespace niratan::viewmodels::detail {

struct Organization {
    QString series_name;
    std::optional<QString> season_name;
    QString folder_path;
};

struct Row {
    video::LibraryItem item;
    QString source_name;
    std::optional<player::PlaybackState> playback;
    video::ItemMetadata metadata;
    Organization organization;
    std::optional<QString> subtitle_candidate_path;

    QString display_title() const { return metadata.display_title.value_or(item.title); }
};

using Compare = bool (*)(const Row&, const Row&);

QList<Row> build_rows(const video::LibraryCatalog& catalog,
                      const QHash<QString, player::PlaybackState>& states);
bool missing(const Row& row);
Compare comparator_for(const QString& option);
Compare series_comparator();
QList<Row> sorted_rows(QList<Row> rows, Compare compare);
QString iso_date(const QDateTime& date);
QString uuid_text(const QUuid& id);
QVariantList row_list(const QList<Row>& rows);
QVariantMap row_map(const Row& row);
// ByteCountFormatter's file style as the library shows it: below 1000
// "<n> bytes"; otherwise divided by 1000 and stepped through KB, MB, GB and
// TB while at least 1000 (TB is the last). A value of 10 or more is rounded
// to an integer, a smaller one to one decimal, half up, and printed without
// a trailing ".0" or an exponent.
QString file_size_text(qint64 bytes);
// The date in local time, in the locale's short date format
// (QLocale().toString(date, QLocale::ShortFormat)); "" without a date or
// for an invalid one.
QString modified_text(const std::optional<QDateTime>& modified_at);
QVariantMap make_section(const QString& id, const QString& title, const QList<Row>& rows,
                         const QString& collection_id = {});
bool row_matches(const Row& row, const QString& query);
// VideoLibraryDisplayMode.usesCollapsibleSections: series, folders and
// collections; false for every other string, an unknown mode included.
bool uses_collapsible_sections(const QString& mode);
// Whether a section draws its header (VideoLibraryView
// `shouldHideSingleSectionHeader` and `duplicateSectionHeaderID`): always in
// a collapsible mode; otherwise hidden exactly when it is the only section
// and its id is the mode's own section id (continueWatching -> continue,
// needsReview -> needs-review, favorites, unwatched, finished, missing,
// recent and all -> the mode name, any other mode -> "").
bool section_header_visible(const QString& mode, qsizetype section_count,
                            const QString& section_id);
QList<video::SmartRule> rules_from_variant(const QVariantList& rules);
bool rules_match(const QList<video::SmartRule>& rules, const Row& row);
bool covered_by_collection(const video::LibraryCatalog& catalog, const Row& row);

}  // namespace niratan::viewmodels::detail
