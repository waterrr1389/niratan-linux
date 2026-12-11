// SPDX-License-Identifier: GPL-3.0-or-later
//
// State and commands for the dictionary page, following
// Features/Dictionary/DictionarySearchView.swift (performLookup and
// constructHtml): trim the query, look it up with the profile's result and
// scan limits, drop an empty result, and otherwise build the popup shell from
// the entries, the dictionary styles, the audio sources and the theme.
//
// Core/UserConfig.swift (apply(dictionaryProfileSettings:)) supplies the
// profile's resolved defaults. Content language, maxResults, scanLength,
// scanNonJapaneseText and searchTextSize reach the popup page and shell.
// collapseMode, expandFirstDictionary, twoColumnLayout, compactGlossaries,
// showExpressionTags, harmonicFrequency, deduplicatePitchAccents,
// compactPitchAccents and customCSS affect only the popup HTML. Audio and
// mining retain their existing defaults.
//
// The page property switches the query heading of DictionarySearchView: while
// off, the default, a render carries no heading and no
// window.dictionaryQuerySource, so the reader and video popup documents of
// PopupView.buildContent stay unchanged. While on, a successful render carries
// the trimmed last query as the heading text and the profile's resolved
// searchTextSize as its size; toggling it with a query displayed rerenders the
// current document. DictionaryPage.qml turns it on.
//
// Core/DictionaryManager.swift supplies the two dictionary sets the shell
// carries: collapsedDictionaries (only while collapseMode is Custom, read
// through services/dictionary load_collapsed_dictionaries) and
// excludedDictionaries (the active profile's resolved term dictionaries whose
// category is exclude, in list order, disabled entries included). Both are
// resolved again for every render.
//
// The query is the active profile's LookupConfiguration
// (services/dictionary active_lookup_configuration), rebuilt whenever the
// resolved configuration differs from the one the current query was built
// with. A profile switch, a dictionary_config.json edit and a frequency sort
// setting therefore reach the next lookup on the same model.
//
// settings::DictionarySettingsWatch supplies the active profile's language
// and settings and reports edits to its dictionary_settings.json,
// dictionary_config.json and collapsed.json from other windows, which rerun
// the last lookup. An invalid live edit retains the last good settings for
// the same profile; a missing file or an invalid initial file uses defaults.
//
// popup.js answers its own inline lookups through three further commands
// (PopupWebView.Coordinator.userContentController and
// DictionarySearchView.onRedirect/onQueryTextSelected): lookupRedirect,
// queryTextSelected and getEntries. They run the same lookup pipeline and
// replace the stored entry maps while leaving the document, the matched text
// and the last query alone, because the script renders the returned entries
// in place and fetches them with getEntries. matchedCharacterCount is the
// Unicode scalar count of the first entry's matched text (Swift's
// matchedText.count, which counts grapheme clusters).
//
// A text selection inside a popup's document (PopupWebView.Coordinator
// textSelected) is looked up in the same popup: lookupSelection runs the
// lookup, replaces the stored entries and records one history step, and the
// hosting surface renders the entries in place (popup.js redirect). This is an
// owner decision that departs from PopupPresentationCoordinator.present, which
// puts a child popup on top of the stack: every surface shows at most one
// popup card per root lookup. A selection without entries changes nothing.
//
// History (PopupView.backCount/forwardCount, popup.js backStack/forwardStack):
// the counts mirror the script's stacks. A lookupRedirect or lookupSelection
// that returns entries adds one back step and clears forward; one that returns
// none changes nothing, as the script then does not redirect either.
// navigateBack moves one step and adds one forward step, navigateForward the
// reverse, and both do nothing when their count is zero. Each emits
// navigationRequested(forward) so the surface runs window.navigateBack() or
// window.navigateForward() in its document. A root lookup and clear reset both
// counts; queryTextSelected leaves them alone, because only lookupRedirect and
// lookupSelection are wired in a popup (NativeDictionaryPopupView passes no
// onQueryTextSelected), and the dictionary page's own document, which has no
// chevrons, never reads them.
//
// Each step carries an opaque value the surface passes to lookupSelection
// (step); the root step's value is invalid and a redirect keeps the value of
// the step it was followed from. The surface uses it to keep per step what a
// child popup owns in Swift, such as its mining context. Back and forward move
// the value with the step. stepsReleased reports the values no step holds any
// more, each once: the forward steps a new step drops, and every step on a
// root lookup or clear.

// Search history (Hoshi Reader d7bdfdc DictionarySearchView runLookup,
// addToSearchHistory and SearchHistoryView; 185bcf5 onDelete), on the page's
// host only: while page is on, lookup adds its trimmed query to
// services/dictionary SearchHistory with the current date when the lookup
// finds entries. Nothing else adds: an empty query, a query without entries,
// lookupRedirect, lookupSelection, queryTextSelected, a rerun after a settings
// change, or a host with page off. lastQuery is the trimmed query of the last
// lookup ("" after clear or an empty query); the page shows the history while
// it is empty. searchHistory lists the sections of SearchHistoryView.sections:
// consecutive entries on the same local calendar day, in list order, each
// {day, terms}, day "Today", "Yesterday" or the locale's long date.
// removeSearchTerm and clearSearchHistory are onDelete and onClear. The
// history is read from the file when page turns on and is empty while it is
// off.
//
// Features/Popup/WordAudioPlayer.swift (play) replaces the current clip with
// the resolved URL. The web script resolves the configured sources; the
// model accepts only HTTP(S) clip URLs and reports player errors to the view.
// PopupWebView.swift (showAudioSourceMenu, audioSourceSelected) keeps the
// selection in the current web document; the model relays names and indices.
// stopWordAudio stops the current clip, which the popup's Sasayaki controls do
// before playing an audiobook cue (WordAudioPlayer.shared.stop()).
//
// The theme properties are pushed from QML's Theme singleton, because colors
// outside src/views/theme are not allowed.

#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <memory>

namespace niratan::viewmodels {

class DictionaryPopupModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString html READ html NOTIFY htmlChanged)
    Q_PROPERTY(QString bridgeScript READ bridge_script CONSTANT)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString audioError READ audio_error NOTIFY audioErrorChanged)
    Q_PROPERTY(QString matchedText READ matched_text NOTIFY htmlChanged)
    Q_PROPERTY(bool hasResults READ has_results NOTIFY htmlChanged)
    Q_PROPERTY(int searchTextSize READ search_text_size NOTIFY searchTextSizeChanged)
    Q_PROPERTY(int backCount READ back_count NOTIFY historyChanged)
    Q_PROPERTY(int forwardCount READ forward_count NOTIFY historyChanged)
    Q_PROPERTY(bool canGoBack READ can_go_back NOTIFY historyChanged)
    Q_PROPERTY(bool canGoForward READ can_go_forward NOTIFY historyChanged)
    Q_PROPERTY(QVariant step READ step NOTIFY stepChanged)
    Q_PROPERTY(bool page READ page WRITE setPage NOTIFY pageChanged)
    Q_PROPERTY(QString lastQuery READ last_query NOTIFY htmlChanged)
    Q_PROPERTY(QVariantList searchHistory READ search_history NOTIFY searchHistoryChanged)
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY themeChanged)
    Q_PROPERTY(QColor background READ background WRITE setBackground NOTIFY themeChanged)
    Q_PROPERTY(QColor textColor READ textColor WRITE setTextColor NOTIFY themeChanged)

   public:
    explicit DictionaryPopupModel(QObject* parent = nullptr);
    ~DictionaryPopupModel() override;

    QString html() const;
    QString bridge_script() const;
    QString error() const;
    QString audio_error() const;
    QString matched_text() const;
    bool has_results() const;
    // The profile's resolved searchTextSize, 26 when absent.
    int search_text_size() const;
    int back_count() const;
    int forward_count() const;
    bool can_go_back() const;
    bool can_go_forward() const;
    // The value of the step shown now; invalid at the root step.
    QVariant step() const;
    // Whether this is the dictionary page's host, which shows the query heading.
    bool page() const;
    void setPage(bool page);
    QString last_query() const;
    // [{day: QString, terms: QStringList}], newest first.
    QVariantList search_history() const;

    bool dark() const;
    void setDark(bool dark);
    QColor background() const;
    void setBackground(QColor background);
    QColor textColor() const;
    void setTextColor(QColor text_color);

    // Empty or whitespace-only input clears the view.
    Q_INVOKABLE void lookup(const QString& text);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void playWordAudio(const QString& audioUrl);
    Q_INVOKABLE void stopWordAudio();
    Q_INVOKABLE void showAudioSourceMenu(const QVariantMap& data);
    Q_INVOKABLE void selectAudioSource(int entryIndex, int sourceIndex);
    // The popup's inline lookups; see the header comment for how they differ.
    Q_INVOKABLE int lookupRedirect(const QString& query);
    // A selection inside the popup's document; returns the entry count.
    Q_INVOKABLE int lookupSelection(const QString& text, const QVariant& step);
    Q_INVOKABLE QVariantMap queryTextSelected(const QString& text);
    Q_INVOKABLE QVariantList getEntries(int start, int count);
    Q_INVOKABLE void navigateBack();
    Q_INVOKABLE void navigateForward();
    Q_INVOKABLE void removeSearchTerm(const QString& term);
    Q_INVOKABLE void clearSearchHistory();

   signals:
    void historyChanged();
    void stepChanged();
    void stepsReleased(const QVariantList& steps);
    void navigationRequested(bool forward);
    void htmlChanged();
    void errorChanged();
    void audioErrorChanged();
    void searchTextSizeChanged();
    void pageChanged();
    void searchHistoryChanged();
    void audioSourceMenuRequested(const QStringList& names, int selected, double x, double y,
                                  int entryIndex);
    void audioSourceSelected(int entryIndex, int sourceIndex);
    void themeChanged();

   private:
    void run_lookup();
    void clear_results();
    void set_audio_error(const QString& error);
    // History steps; see the header comment.
    void move_to(QVariant step);
    void push_step(QVariant step);
    void reset_history();
    void release_steps(const QVariantList& dropped);

    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace niratan::viewmodels
