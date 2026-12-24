// SPDX-License-Identifier: GPL-3.0-or-later
//
// State and commands for the local video library page: its display, sort and
// layout modes, rows, sections, source summaries and the source, selection,
// playback, metadata and collection commands. Read-only playback state comes
// from `services/player/playback_history.h`.
//
// The page binds to these mode, sort and layout strings:
// displayMode one of continueWatching, favorites, unwatched, finished,
// missing, recent, all, needsReview, series, folders, collections; sortOption
// one of recentPlayback, title, modifiedDate, folder; layoutMode "list" or
// "posters".
//
// `id` is the item's absolute path everywhere. Rows are QVariantMaps with
// camelCase members; `sections` holds {id, title, rows, collectionId,
// showsHeader}, `modeCounts` is keyed by the display mode names and leaves
// needsReview out, and `sourceSummaries` holds {id, name, path, itemCount,
// inProgressCount, missingCount, lastScannedAt, lastError}. Absent optionals
// are invalid QVariants, dates are ISO 8601 strings and UUIDs are uppercase.
// A folders section also has `sources`, the added folders its videos come from
// as {id, name, path}; an added folder without videos has a section too.
// showsHeader is detail::section_header_visible for the display mode and the
// number of sections. `collapsibleSections` is
// detail::uses_collapsible_sections of the display mode, and `itemCount` the
// number of rows over all sections.
//
// Selection is one id plus the batch list. `selectedItemIDs` is writable so
// the page can mark several rows; replacing it leaves `selectedItemID`
// unchanged. The two library layout values are stored in
// <data root>/settings.json through player/video_settings.h:
// videoLibraryLayoutMode defaults to "posters", videoLibraryPosterWidth to
// 160 and is clamped to 110...240. displayMode and sortOption are not stored.
//
// The store, the playback history and the settings document all resolve from
// the data root, so a test points XDG_DATA_HOME at a temporary directory.
// Everything is read on construction; commands keep the store and the history
// cache in step.

#pragma once

#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <memory>

#include "services/player/playback_history.h"
#include "services/video/library_catalog.h"

namespace niratan::video {
class ThumbnailGenerator;
class ThumbnailScheduler;
}  // namespace niratan::video

namespace niratan::viewmodels {

class VideoLibraryViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString displayMode READ displayMode WRITE setDisplayMode NOTIFY displayModeChanged)
    Q_PROPERTY(QString sortOption READ sortOption WRITE setSortOption NOTIFY sortOptionChanged)
    Q_PROPERTY(QString layoutMode READ layoutMode WRITE setLayoutMode NOTIFY layoutModeChanged)
    Q_PROPERTY(double posterSize READ posterSize WRITE setPosterSize NOTIFY posterSizeChanged)
    Q_PROPERTY(double posterWidth READ posterWidth NOTIFY posterSizeChanged)
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)
    Q_PROPERTY(bool showUnfinishedOnly READ showUnfinishedOnly WRITE setShowUnfinishedOnly NOTIFY
                   showUnfinishedOnlyChanged)
    Q_PROPERTY(QString selectedItemID READ selectedItemID NOTIFY selectionChanged)
    Q_PROPERTY(QStringList selectedItemIDs READ selectedItemIDs WRITE setSelectedItemIDs NOTIFY
                   selectionChanged)
    Q_PROPERTY(bool isScanning READ isScanning NOTIFY scanningChanged)
    Q_PROPERTY(bool hasSources READ hasSources NOTIFY hasSourcesChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(QString emptyTitle READ emptyTitle NOTIFY emptyTitleChanged)
    Q_PROPERTY(QString emptyDescription READ emptyDescription NOTIFY emptyDescriptionChanged)
    Q_PROPERTY(QVariantList sections READ sections NOTIFY sectionsChanged)
    Q_PROPERTY(int itemCount READ itemCount NOTIFY sectionsChanged)
    Q_PROPERTY(bool collapsibleSections READ collapsibleSections NOTIFY displayModeChanged)
    Q_PROPERTY(QVariantMap modeCounts READ modeCounts NOTIFY modeCountsChanged)
    Q_PROPERTY(QVariantList sourceSummaries READ sourceSummaries NOTIFY sourceSummariesChanged)
    Q_PROPERTY(int playbackHistoryRevision READ playbackHistoryRevision NOTIFY
                   playbackHistoryRevisionChanged)
    Q_PROPERTY(QVariantMap thumbnailUrls READ thumbnailUrls NOTIFY thumbnailUrlsChanged)
    Q_PROPERTY(bool thumbnailsSuspended READ thumbnailsSuspended WRITE setThumbnailsSuspended NOTIFY
                   thumbnailsSuspendedChanged)

   public:
    // A null generator uses the ffmpeg generator; tests inject a stub so the
    // view model never starts ffmpeg.
    explicit VideoLibraryViewModel(
        std::shared_ptr<video::ThumbnailGenerator> thumbnail_generator = {},
        QObject* parent = nullptr);
    ~VideoLibraryViewModel() override;

    QString displayMode() const { return display_mode_; }
    void setDisplayMode(const QString& mode);
    QString sortOption() const { return sort_option_; }
    void setSortOption(const QString& option);
    QString layoutMode() const { return layout_mode_; }
    void setLayoutMode(const QString& mode);
    double posterSize() const { return poster_size_; }
    void setPosterSize(double width);
    double posterWidth() const;
    QString searchText() const { return search_text_; }
    void setSearchText(const QString& text);
    bool showUnfinishedOnly() const { return show_unfinished_only_; }
    void setShowUnfinishedOnly(bool enabled);
    QString selectedItemID() const { return selected_item_id_; }
    QStringList selectedItemIDs() const { return selected_item_ids_; }
    void setSelectedItemIDs(const QStringList& ids);
    bool isScanning() const { return scanning_; }
    bool hasSources() const;
    QString errorMessage() const { return error_message_; }
    QString emptyTitle() const;
    QString emptyDescription() const;
    QVariantList sections() const;
    int itemCount() const;
    bool collapsibleSections() const;
    QVariantMap modeCounts() const;
    QVariantList sourceSummaries() const;
    int playbackHistoryRevision() const { return playback_history_revision_; }
    QVariantMap thumbnailUrls() const { return thumbnail_urls_; }
    bool thumbnailsSuspended() const { return thumbnails_suspended_; }
    void setThumbnailsSuspended(bool suspended);

    // Publishes the item's poster URL once generation finishes. An unknown
    // path and a repeated request for a published or pending item are no-ops.
    Q_INVOKABLE void requestThumbnail(const QString& path);

    Q_INVOKABLE void load();
    Q_INVOKABLE void refreshPlaybackHistory();
    // Dismisses the error alert without changing the catalog.
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void addFolders(const QList<QUrl>& folders);
    Q_INVOKABLE void refreshAllSources();
    Q_INVOKABLE void refreshSource(const QString& id);
    // Takes the folder out of the library and leaves its files, the watching
    // positions and what was stored about its videos.
    Q_INVOKABLE void removeSource(const QString& id);
    Q_INVOKABLE void select(const QString& id);
    Q_INVOKABLE void clearSelection();
    // Keep local URLs distinct from the absolute path used as a history key.
    Q_INVOKABLE QUrl openUrl(const QString& id);
    Q_INVOKABLE QUrl openFromBeginningUrl(const QString& id);
    Q_INVOKABLE QUrl subtitleUrlForOpening(const QString& id);
    // The folder holding the file, for the file manager.
    Q_INVOKABLE QUrl folderUrl(const QString& path) const;
    Q_INVOKABLE void markWatched(const QString& id);
    Q_INVOKABLE void clearProgress(const QString& id);
    // The title of a card mined for the video outside the player.
    Q_INVOKABLE QString miningTitle(const QString& path) const;
    // The library's videos in the item's folder whose names give the same
    // title, the item among them.
    Q_INVOKABLE QStringList seasonPaths(const QString& id) const;
    Q_INVOKABLE void setDisplayTitle(const QString& id, const QString& title);
    Q_INVOKABLE void setFavorite(const QString& id, bool favorite);
    Q_INVOKABLE void setTags(const QString& id, const QStringList& tags);
    Q_INVOKABLE void bindSubtitle(const QString& id, const QString& path);
    Q_INVOKABLE QVariantMap createCollection(const QString& name, const QStringList& ids);
    Q_INVOKABLE QVariantMap createSmartCollection(const QString& name, const QVariantList& rules);
    Q_INVOKABLE void updateSmartCollection(const QString& id, const QString& name,
                                           const QVariantList& rules);
    Q_INVOKABLE void setCollectionMembership(const QString& id, const QString& collection_id,
                                             bool included);
    Q_INVOKABLE void removeCollection(const QString& collection_id);
    Q_INVOKABLE QVariantList smartCollectionPreviewRows(const QVariantList& rules,
                                                        int limit = 8) const;
    // The rows the continueWatching display mode shows (resumable playback,
    // recent playback first), whatever the display mode, search text and
    // unfinished filter are: the first `limit` of them, none for limit <= 0.
    Q_INVOKABLE QVariantList continueWatchingRows(int limit) const;
    Q_INVOKABLE void markSelectedWatched();
    Q_INVOKABLE void clearSelectedProgress();
    // An empty source id cleans every source.
    Q_INVOKABLE int removeMissingItems(const QString& source_id);

   signals:
    void displayModeChanged();
    void sortOptionChanged();
    void layoutModeChanged();
    void posterSizeChanged();
    void searchTextChanged();
    void showUnfinishedOnlyChanged();
    void selectionChanged();
    void scanningChanged();
    void hasSourcesChanged();
    void errorMessageChanged();
    void emptyTitleChanged();
    void emptyDescriptionChanged();
    void sectionsChanged();
    void modeCountsChanged();
    void sourceSummariesChanged();
    void playbackHistoryRevisionChanged();
    void thumbnailUrlsChanged();
    void thumbnailsSuspendedChanged();

   private:
    QVariantList sectionsData() const;
    QVariantMap modeCountsData() const;
    QVariantList sourceSummariesData() const;
    QVariantList previewRows(const QVariantList& rules, int limit) const;

    void rebuildPlaybackHistoryCache();
    bool updatePlaybackHistoryCache();
    // Leaves Continue Watching for every video when it would be empty, so a
    // scanned folder does not look lost. True when the mode changed; the caller
    // then notifies the rows.
    bool showAllWhenNothingResumes();
    void notifyRows();
    void notifyEmptyState();
    void showError(const QString& message);

    struct PublishedThumbnail {
        QString cache_key;
        QString url;
    };
    const video::LibraryItem* item_for_path(const QString& path) const;
    void request_thumbnail_now(const QString& path);
    void publish_thumbnail(const QString& path, const QString& url);
    void resume_suspended_thumbnails();

    video::LibraryStore store_;
    player::PlaybackHistory history_;
    QString display_mode_ = QStringLiteral("continueWatching");
    QString sort_option_ = QStringLiteral("title");
    QString layout_mode_;
    double poster_size_ = 160;
    QString search_text_;
    bool show_unfinished_only_ = false;
    QString selected_item_id_;
    QStringList selected_item_ids_;
    bool scanning_ = false;
    QString error_message_;
    int playback_history_revision_ = 0;
    QHash<QString, player::PlaybackState> playback_states_;
    QSet<QString> cached_playback_keys_;

    std::shared_ptr<video::ThumbnailGenerator> thumbnail_generator_;
    std::unique_ptr<video::ThumbnailScheduler> thumbnails_;
    QVariantMap thumbnail_urls_;
    QHash<QString, PublishedThumbnail> published_thumbnails_;
    QHash<QString, quint64> pending_thumbnail_requests_;
    QSet<QString> suspended_thumbnail_paths_;
    bool thumbnails_suspended_ = false;
};

}  // namespace niratan::viewmodels
