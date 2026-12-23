// SPDX-License-Identifier: GPL-3.0-or-later
//
// What Find Subtitles Online needs from Jimaku and from SubDL. Each has its own
// account, client and way of naming things; the view models see them through
// this. A site has files in one language.

#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <filesystem>
#include <optional>

#include "services/remote/site_client.h"
#include "services/subtitles/subtitle_match.h"

namespace niratan::subtitles {

// A work, or one of its seasons, as a site lists it.
struct Entry {
    enum class Kind { unknown, anime, live_action, film, series };

    // Only the site itself reads it.
    QString id;
    QString name;
    QStringList other_names;
    // Empty when the site states none apart from the name.
    QString year;
    // The page a browser shows.
    QString page_url;
    Kind kind = Kind::unknown;
    // What the site read from the video's name, for the user to see.
    std::optional<int> season;
    std::optional<int> episode;
    // Another work of the site has the same name.
    bool shared_title = false;

    QString title() const {
        return year.isEmpty() ? name : name + QStringLiteral(" (%1)").arg(year);
    }
    bool operator==(const Entry&) const = default;
};

// Something the site lets a user download.
struct SiteFile {
    // Written by whoever uploaded it: a label, never a path.
    QString name;
    // Only the site itself reads it; two files never share one.
    QString address;
    // 0 is unknown.
    qint64 size = 0;
    FileKind kind = FileKind::other;
    FileFacts facts;
    // The subtitles in it: the file itself, or those of a pack when the site
    // tells them. `source` is not set.
    QList<SeasonFile> contents;
};

struct VideoName {
    // To search for. Empty when nothing names the work.
    QString title;
    // To show: the title, and the season when it is not the first.
    QString label;
    // May be sent without the user having seen it.
    bool may_search = true;
    Wanted wanted;
};

struct Search {
    QString title;
    // Of the video; empty when it states none.
    QString year;
    // The video's own file name, without folders. Empty for a title the user
    // typed, for which nothing is taken without a click.
    QString file_name;
    Wanted wanted;
};

struct Found {
    QList<Entry> entries;
    // The one that is the video's work beyond doubt.
    std::optional<qsizetype> certain;
};

struct Remembered {
    Entry entry;
    // Of the file saved last; see FileFacts.
    QString release;
};

// What to list of an entry.
struct Scope {
    std::optional<int> season;
    std::optional<int> episode;
    // The season's other files are known already.
    bool only_episode = false;
};

struct Downloaded {
    // The file's name, which tells its format. A pack's bytes are the archive.
    QString name;
    QByteArray bytes;
    bool pack = false;
};

class Site : public QObject {
    Q_OBJECT

   public:
    template <typename Value> using Callback = remote::Callback<Value>;

    virtual QString name() const = 0;
    // A two-letter code.
    virtual QString language() const = 0;
    // An entry holds a whole series, which is listed by season and episode, and
    // the site tells what its packs hold. Downloads are few, so no pack is
    // fetched only to look into it. Otherwise an entry is listed as a whole.
    virtual bool by_season() const = 0;
    virtual bool has_key() const = 0;
    // Where the user's own subtitles go when a video's folder takes none.
    virtual const std::filesystem::path& data_root() const = 0;

    virtual VideoName read_video(const QString& path) const = 0;
    // Takes in what the entry in use says about the video.
    virtual void know_entry(Wanted& wanted, const Entry& entry) const = 0;

    virtual std::optional<Remembered> remembered(const QString& title) const = 0;
    virtual void remember(const QString& title, const Remembered& remembered) = 0;

    // The subtitles found in a pack that did not tell what it holds.
    virtual QList<SeasonFile> read_pack(const SiteFile& pack, const QStringList& names) const = 0;

    // Every request ends with its context; see remote::SiteClient.
    virtual void find(const Search& search, QObject* context, Callback<Found> callback) = 0;
    // A remembered entry as the site has it now; not_found when it is gone.
    virtual void reopen(const Entry& entry, QObject* context, Callback<Entry> callback) = 0;
    virtual void files(const Entry& entry, const Scope& scope, QObject* context,
                       Callback<QList<SiteFile>> callback, remote::Patience patience) = 0;
    virtual void download(const SiteFile& file, QObject* context, Callback<Downloaded> callback,
                          remote::Patience patience) = 0;
    // Something is held back until the site takes requests again.
    virtual bool waiting() const = 0;

   signals:
    void waitingChanged();
};

}  // namespace niratan::subtitles
