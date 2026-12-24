// SPDX-License-Identifier: GPL-3.0-or-later
//
// One open book and chapter, shared by the reader page and reader:// handler.
// The page runs web scripts and reports their results. Positions use a chapter
// index and fractional progress; overall progress uses character offsets.
// Reloading for appearance changes restores the current position without
// writing a bookmark or crediting reading time. Dictionary changes take
// effect on reopen.

#pragma once

#include <QObject>
#include <QColor>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QRectF>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <optional>
#include <string>

#include "services/reader/session_resource.h"

QT_BEGIN_NAMESPACE
class QJSEngine;
class QQmlEngine;
QT_END_NAMESPACE

namespace niratan::viewmodels {

class ReaderViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString title READ title NOTIFY bookChanged)
    Q_PROPERTY(QString documentTitle READ document_title NOTIFY bookChanged)
    Q_PROPERTY(QString coverPath READ cover_path NOTIFY bookChanged)
    // The cover file's URL, which the application's own views show.
    Q_PROPERTY(QString coverSource READ cover_source NOTIFY bookChanged)
    // The served cover, which a card's text names.
    Q_PROPERTY(QString coverUrl READ cover_url NOTIFY bookChanged)
    Q_PROPERTY(QString chapterTitle READ chapter_title NOTIFY chapterChanged)
    Q_PROPERTY(int chapterIndex READ chapter_index NOTIFY chapterChanged)
    Q_PROPERTY(int chapterCount READ chapter_count NOTIFY bookChanged)
    Q_PROPERTY(QString bookFolder READ book_folder NOTIFY bookChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(double chapterProgress READ chapter_progress NOTIFY progressChanged)
    Q_PROPERTY(double logicalChapterProgress READ logical_chapter_progress NOTIFY progressChanged)
    Q_PROPERTY(int lookupOffset READ lookup_offset NOTIFY lookupOffsetChanged)
    Q_PROPERTY(int characterOffset READ character_offset NOTIFY progressChanged)
    Q_PROPERTY(
        int chapterCharactersRemaining READ chapter_characters_remaining NOTIFY progressChanged)
    Q_PROPERTY(int pageCount READ page_count NOTIFY paginationChanged)
    Q_PROPERTY(int pageIndex READ page_index NOTIFY paginationChanged)
    Q_PROPERTY(int chapterPageCount READ chapter_page_count NOTIFY paginationChanged)
    Q_PROPERTY(bool showsPageCount READ shows_page_count NOTIFY settingsChanged)
    Q_PROPERTY(QString progressCountMode READ progress_count_mode NOTIFY settingsChanged)
    Q_PROPERTY(bool showTitle READ show_title NOTIFY settingsChanged)
    Q_PROPERTY(bool showProgress READ show_progress NOTIFY settingsChanged)
    Q_PROPERTY(bool showPercentage READ show_percentage NOTIFY settingsChanged)
    Q_PROPERTY(bool showProgressTop READ show_progress_top NOTIFY settingsChanged)
    Q_PROPERTY(bool showChapterProgress READ show_chapter_progress NOTIFY settingsChanged)
    Q_PROPERTY(bool showReadingSpeed READ show_reading_speed NOTIFY settingsChanged)
    Q_PROPERTY(bool showReadingTime READ show_reading_time NOTIFY settingsChanged)
    Q_PROPERTY(bool showSasayakiToggle READ show_sasayaki_toggle NOTIFY settingsChanged)
    Q_PROPERTY(bool showStatisticsToggle READ show_statistics_toggle NOTIFY settingsChanged)
    Q_PROPERTY(bool popupActionBar READ popup_action_bar NOTIFY settingsChanged)
    Q_PROPERTY(bool popupDisableTransparency READ popup_disable_transparency NOTIFY settingsChanged)
    Q_PROPERTY(bool popupFullWidth READ popup_full_width NOTIFY settingsChanged)
    Q_PROPERTY(int popupHeight READ popup_height NOTIFY settingsChanged)
    Q_PROPERTY(double popupScale READ popup_scale NOTIFY settingsChanged)
    Q_PROPERTY(int popupWidth READ popup_width NOTIFY settingsChanged)
    // The interface appearance: Light and Dark force theirs, Custom takes
    // `uiTheme`, and System and Sepia (and any unknown value) yield "System",
    // which follows the desktop.
    Q_PROPERTY(QString interfaceTheme READ interface_theme NOTIFY settingsChanged)
    Q_PROPERTY(bool englishContent READ english_content NOTIFY settingsChanged)
    Q_PROPERTY(QString chapterUrl READ chapter_url NOTIFY chapterUrlChanged)
    Q_PROPERTY(QVariantList chapters READ chapters NOTIFY bookChanged)
    Q_PROPERTY(QVariantList galleryImages READ gallery_images NOTIFY galleryChanged)
    Q_PROPERTY(bool galleryLoading READ gallery_loading NOTIFY galleryChanged)
    Q_PROPERTY(QVariantList searchResults READ search_results NOTIFY searchChanged)
    Q_PROPERTY(int searchState READ search_state NOTIFY searchChanged)
    Q_PROPERTY(QVariantList highlights READ highlights NOTIFY highlightsChanged)
    // The deleted highlights undoRemoveHighlight() would bring back.
    Q_PROPERTY(
        int removedHighlightCount READ removed_highlight_count NOTIFY removedHighlightsChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    // An importAndOpen is under way and its book will still open.
    Q_PROPERTY(bool importing READ importing NOTIFY importingChanged)
    Q_PROPERTY(bool hasBook READ has_book NOTIFY bookChanged)
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY paletteChanged)
    Q_PROPERTY(QColor pageBackground READ page_background NOTIFY paletteChanged)
    Q_PROPERTY(QColor infoColor READ info_color NOTIFY paletteChanged)
    Q_PROPERTY(bool usesCustomInfoColor READ uses_custom_info_color NOTIFY paletteChanged)
    Q_PROPERTY(bool restoring READ restoring NOTIFY restoreStateChanged)
    Q_PROPERTY(
        bool verticalWriting READ vertical_writing WRITE setVerticalWriting NOTIFY settingsChanged)
    Q_PROPERTY(int fontSize READ font_size WRITE setFontSize NOTIFY settingsChanged)
    Q_PROPERTY(int horizontalPadding READ horizontal_padding WRITE setHorizontalPadding NOTIFY
                   settingsChanged)
    Q_PROPERTY(
        int verticalPadding READ vertical_padding WRITE setVerticalPadding NOTIFY settingsChanged)
    Q_PROPERTY(
        int statisticsTodayCharacters READ statistics_today_characters NOTIFY statisticsChanged)
    Q_PROPERTY(int statisticsTodaySeconds READ statistics_today_seconds NOTIFY statisticsChanged)
    Q_PROPERTY(int statisticsSessionSpeed READ statistics_session_speed NOTIFY statisticsChanged)
    Q_PROPERTY(
        int statisticsSessionMinutes READ statistics_session_minutes NOTIFY statisticsChanged)
    Q_PROPERTY(bool statisticsEnabled READ statistics_enabled NOTIFY statisticsChanged)
    Q_PROPERTY(bool tracking READ tracking NOTIFY statisticsChanged)
    Q_PROPERTY(
        QVariantMap statisticsInspector READ statistics_inspector NOTIFY statisticsInspectorChanged)
    // The reader overlays' text and the Go To position text.
    // reader_presentation.h owns the wording; these supply the book's raw counts,
    // the table-of-contents chapter range, the measured pages and the session
    // totals. Empty without a book.
    Q_PROPERTY(QString progressText READ progress_text NOTIFY infoTextChanged)
    Q_PROPERTY(QString statisticsText READ statistics_text NOTIFY infoTextChanged)
    Q_PROPERTY(QString positionText READ position_text NOTIFY infoTextChanged)
    // The top history entry's raw global character offset, or -1 when none is
    // available, and its display count under the active profile.
    Q_PROPERTY(int backTarget READ back_target NOTIFY historyChanged)
    Q_PROPERTY(int forwardTarget READ forward_target NOTIFY historyChanged)
    Q_PROPERTY(QString backTargetText READ back_target_text NOTIFY historyChanged)
    Q_PROPERTY(QString forwardTargetText READ forward_target_text NOTIFY historyChanged)
    // True after the session's first bookmark write, even after export.
    // Read before prepareForClose(); opening a book resets the flag.
    Q_PROPERTY(bool bookmarkEdited READ bookmark_edited NOTIFY bookmarkEditedChanged)

   public:
    // Port zero lets isolated readers use an OS-assigned listener.
    explicit ReaderViewModel(quint16 media_port);
    void setLocalAudioEnabled(bool enabled);
    bool localAudioEnabled() const;
    quint16 media_port() const;
    // Installs the cue clip on the book media server and returns the URL a
    // composite mapping uses.
    Q_INVOKABLE QString installSasayakiAudio(const QByteArray& data);
    ~ReaderViewModel() override;

    // The process-wide reader. The page and the reader:// scheme handler must
    // share one open book, so QML reaches the same instance main() created.
    // Only the first call selects the port; normal callers use the default 18765.
    static ReaderViewModel* instance(std::optional<quint16> first_media_port = std::nullopt);
    static ReaderViewModel* create(QQmlEngine* engine, QJSEngine* js_engine);

    QString title() const;
    QString document_title() const;
    QString cover_path() const;
    QString cover_source() const;
    // Lazily serves the cover on media_port().
    QString cover_url() const;
    QString chapter_title() const;
    int chapter_index() const;
    int chapter_count() const;
    // Folder under Books/ for sidecar lookups; empty without an open book.
    QString book_folder() const;
    double progress() const;
    double chapter_progress() const;
    double logical_chapter_progress() const;
    // The last selection's normalizedOffset, or -1 when it had none.
    int lookup_offset() const;
    int character_offset() const;
    int chapter_characters_remaining() const;
    int page_count() const;
    int page_index() const;
    int chapter_page_count() const;
    bool shows_page_count() const;
    QString progress_count_mode() const;
    bool show_title() const;
    bool show_progress() const;
    bool show_percentage() const;
    bool show_progress_top() const;
    bool show_chapter_progress() const;
    bool show_reading_speed() const;
    bool show_reading_time() const;
    bool show_sasayaki_toggle() const;
    bool show_statistics_toggle() const;
    bool popup_action_bar() const;
    bool popup_disable_transparency() const;
    bool popup_full_width() const;
    int popup_height() const;
    double popup_scale() const;
    int popup_width() const;
    QString interface_theme() const;
    bool english_content() const;
    QString chapter_url() const;
    QVariantList chapters() const;
    QVariantList gallery_images() const;
    bool gallery_loading() const;
    Q_INVOKABLE void loadGallery();
    QVariantList search_results() const;
    int search_state() const;
    Q_INVOKABLE bool hasSearchableText(const QString& query) const;
    Q_INVOKABLE void searchBook(const QString& query);
    Q_INVOKABLE void clearBookSearch();
    Q_INVOKABLE void jumpToCharacter(int character);
    QVariantList highlights() const;
    Q_INVOKABLE QString highlightScript(const QString& color) const;
    Q_INVOKABLE void addHighlight(const QString& script_url, const QString& color,
                                  const QVariant& creation);
    // Deletes the highlight at once; undoRemoveHighlight() stores every one
    // deleted since finishRemoveHighlight() in its place again. Closing the
    // book finishes too.
    Q_INVOKABLE void removeHighlight(const QString& id);
    Q_INVOKABLE void undoRemoveHighlight();
    Q_INVOKABLE void finishRemoveHighlight();
    int removed_highlight_count() const;
    QString error() const;
    bool importing() const;
    bool has_book() const;

    // The system appearance is the fallback for the independent page palette.
    bool dark() const;
    Q_INVOKABLE void setDark(bool dark);
    QColor page_background() const;
    QColor info_color() const;
    bool uses_custom_info_color() const;
    bool restoring() const;
    Q_INVOKABLE void revealAfterLoadFailure(const QString& url);
    Q_INVOKABLE void setReaderColors(const QString& background, const QString& text);
    // Rebuilds the reader document so changed cue colours apply without
    // reopening the book.
    Q_INVOKABLE void refreshSasayakiColors() { reload_document(); }

    bool vertical_writing() const;
    void setVerticalWriting(bool vertical);
    int font_size() const;
    void setFontSize(int size);
    int horizontal_padding() const;
    void setHorizontalPadding(int padding);
    int vertical_padding() const;
    void setVerticalPadding(int padding);

    // Today's characters and whole seconds, and the session's speed and minutes.
    int statistics_today_characters() const;
    int statistics_today_seconds() const;
    int statistics_session_speed() const;
    int statistics_session_minutes() const;
    bool statistics_enabled() const;
    bool tracking() const;
    // The inspector's derived text. Empty until a book is open with a tracker.
    QVariantMap statistics_inspector() const;
    Q_INVOKABLE void toggleTracking();
    Q_INVOKABLE void tickTracking();

    QString progress_text() const;
    QString statistics_text() const;
    QString position_text() const;
    int back_target() const;
    int forward_target() const;
    QString back_target_text() const;
    QString forward_target_text() const;
    bool bookmark_edited() const;
    // Position text for a search result's raw character.
    Q_INVOKABLE QString positionTextAt(int rawCharacter) const;
    // A valid display count jumps to its raw character and returns true; anything
    // else changes nothing and returns false, which the page reports as Invalid
    // input.
    Q_INVOKABLE bool jumpToDisplayCount(const QString& input);

    // Imports the EPUB in the background and opens it when it is in the
    // library, unless another book was opened or the reader closed meanwhile.
    // A failure is in error.
    Q_INVOKABLE void importAndOpen(const QUrl& file);
    // Opens an already imported book folder.
    Q_INVOKABLE bool openBook(const QString& folder);
    Q_INVOKABLE void closeBook();

    // The web view size; the injected page size follows it.
    Q_INVOKABLE void setPageSize(int width, int height);

    Q_INVOKABLE void goToChapter(int index);
    Q_INVOKABLE void goToContentsEntry(int index, const QString& fragment);
    Q_INVOKABLE void goToProgress(double progress);
    // Valid jumps save the old position and clear forward history. Manual
    // turns and scrolls only clear forward history. Back and forward swap
    // exact positions between stacks without crediting the jump as reading.
    Q_INVOKABLE void navigateBackwards();
    Q_INVOKABLE void navigateForwards();
    // True for a chapter link, which this model handles internally, and false for
    // any other navigation.
    Q_INVOKABLE bool jumpToLink(const QUrl& url);
    // The progress the open document reached after a same-spine link jump.
    Q_INVOKABLE void syncProgressAfterProgrammaticJump(double progress);
    // For a Sasayaki cue's chapter load: statistics are flushed at the old
    // position, then the destination chapter and progress are stored with their
    // bookmark before the document reloads.
    Q_INVOKABLE void goToChapterAt(int index, double progress);
    // Moves the bookmark to a Sasayaki cue: the same chapter stores the cue
    // progress and resets the statistics baseline without reloading; another
    // chapter loads at that progress.
    Q_INVOKABLE void syncBookmarkToProgress(int index, double progress);
    // The chapter's readable characters; 0 for an unknown index or chapter.
    int chapterCharacterCount(int index) const;

    // A JavaScript expression for the page to run, or empty when no book is
    // open.
    Q_INVOKABLE QString pageTurnScript(bool forward) const;
    // Only "limit" crosses a chapter boundary in paginated mode.
    Q_INVOKABLE void handlePageTurnResult(bool forward, const QVariant& result);

    // Report scroll or pagination progress after restore. Only changed
    // positions feed the tracker. A chapter transition saves the session;
    // individual page turns do not.
    Q_INVOKABLE void updateChapterProgress(double progress);
    Q_INVOKABLE void saveBookmark();
    // After an imported open sync: restore the position and statistics the sync
    // wrote, without a bookmark write.
    Q_INVOKABLE void reloadBookmark();
    // Only an import for the open folder reloads progress and statistics,
    // resets the tracking baseline and requests an audiobook reload.
    Q_INVOKABLE void readerSyncFinished(const QString& folder, bool imported);
    // Persist the bookmark and statistics, then consume the pending auto export
    // without closing the book.
    Q_INVOKABLE void prepareForClose();

    // The reader page's visibility. A hidden page pauses time; the statistics
    // sheet does not hide the page.
    Q_INVOKABLE void setReaderActive(bool active);

    // QWebChannel entry point for window.hoshiSend.
    Q_INVOKABLE void message(const QString& name, const QString& payload);

    // Scheme handler access. document_for returns the injected chapter HTML
    // when path is one of the spine entries, else an empty string.
    std::string document_for(const std::string& path);
    std::optional<niratan::reader::SessionResource> resource(const std::string& path);
    // The @font-face block for the imported fonts, and one stored font's
    // bytes for reader://font/<file name>. Separators and unknown extensions
    // are rejected.
    QString font_face_css() const;
    std::optional<niratan::reader::SessionResource> font_resource(const std::string& file_name);
    bool is_open() const;

   signals:
    void bookChanged();
    void chapterChanged();
    void progressChanged();
    void chapterUrlChanged();
    void restoreStateChanged();
    void errorChanged();
    void importingChanged();
    void settingsChanged();
    void paletteChanged();
    void statisticsChanged();
    void statisticsInspectorChanged();
    void paginationChanged();
    void pageChanged(int index);
    void documentRestored(bool revealCue);
    // Pause Sasayaki before a reader-initiated reload. Cue jumps already
    // prepared the transition and do not emit this signal.
    void chapterTransitionStarted();
    // Relay the selection and required sentence verbatim. Reject blank text
    // and anchors with nonnumeric fields or nonpositive dimensions.
    void lookupRequested(const QString& text, const QString& sentence, const QRectF& anchor);
    // The selection's normalizedOffset changed, or became -1 without one.
    void lookupOffsetChanged();
    void readerTappedOutside();
    // A link to a place in the open document, which no navigation request
    // reports.
    void linkActivated(const QUrl& url);
    void searchChanged();
    void highlightsChanged();
    void removedHighlightsChanged();
    void galleryChanged();
    // The back or forward target, its text or the displayed profile changed.
    void historyChanged();
    void bookmarkEditedChanged();
    // Each successful write schedules auto-export. Reloads never emit this.
    void bookmarkSaved();
    // An imported open sync applied a new audiobook position; the page reloads
    // the Sasayaki sidecar.
    void audiobookReloadRequested();
    // The page should jump within the open chapter to this decoded fragment.
    // A null fragment restores progress zero; a present fragment, including an
    // empty one, requests a fragment jump.
    void internalLinkJumpRequested(const QString& fragment);
    // progressText, statisticsText or positionText may have changed.
    void infoTextChanged();
    // The page should run navigation for this direction ("forward"/"backward").
    void pageTurnRequested(const QString& direction);

   private:
    struct State;
    std::unique_ptr<State> state_;

    // The importAndOpen request whose book will open, or none.
    void set_opening(std::optional<int> request);
    void handle_text_selected(const QJsonObject& data);
    void load_chapter(int index, double progress, const QString& fragment = {},
                      bool report_restored_page = false);
    // Pops the back history (or the forward one), pushes the current
    // position onto the other and opens the popped position as an explicit
    // jump.
    void step_history(bool backwards);
    void clear_gallery();
    void scan_gallery_chapter(int index, std::size_t revision, const QString& route);
    void reload_document(bool reflow = false);
    // Saves the highlights and redraws them; false when they could not be saved.
    bool store_highlights();
    void reload_settings(bool reflow);
    void update_palette();
    void set_pagination(int index, int count);
    void persist_bookmark();
    // Ends a restore. `completion` is the page's restoreCompleted payload, which
    // applies its fragmentProgress or pageProgress and may reveal the cue; null
    // is the load-failure fallback, which reports no page position and reveals
    // nothing.
    void finish_restore(const QJsonObject* completion);
    // Credits the elapsed time without characters and writes the live
    // session. Called before a chapter change; never on a page turn.
    void save_statistics();
    void start_tracking_on_navigation();
    // Also notifies on book changes and timer ticks, which may change the
    // inspector even if the cached values did not change.
    void refresh_statistics(bool notify = false);
    std::string shell_document(const std::string& path);
};

}  // namespace niratan::viewmodels
