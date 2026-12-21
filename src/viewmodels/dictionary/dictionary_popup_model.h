// SPDX-License-Identifier: GPL-3.0-or-later
//
// State and commands for the dictionary page and lookup popups: trim the
// query, look it up with the profile's result and scan limits, drop an empty
// result, and otherwise build the popup shell from the entries, the dictionary
// styles, the audio sources and the theme.
//
// The profile supplies the resolved defaults. Content language, maxResults,
// scanLength, scanNonJapaneseText and searchTextSize reach the popup page and
// shell. collapseMode, expandFirstDictionary, twoColumnLayout,
// compactGlossaries, showExpressionTags, harmonicFrequency,
// deduplicatePitchAccents, compactPitchAccents and customCSS affect only the
// popup HTML. Audio and mining retain their existing defaults.
//
// The page property switches the query heading: while off, the default, a
// render carries no heading and no window.dictionaryQuerySource, so the reader
// and video popup documents stay unchanged. While on, a successful render
// carries the trimmed last query as the heading text and the profile's
// resolved searchTextSize as its size; toggling it with a query displayed
// rerenders the current document. DictionaryPage.qml turns it on.
//
// The shell carries two dictionary sets, both resolved again for every render:
// collapsedDictionaries (only while collapseMode is Custom, read through
// services/dictionary load_collapsed_dictionaries) and excludedDictionaries
// (the active profile's resolved term dictionaries whose category is exclude,
// in list order, disabled entries included).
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
// While wholeQuery is on, lookup finds only entries whose match covers the whole
// query, written or inflected in another way included, instead of falling back
// to the longest prefix. It looks at the whole query even when that is longer
// than the scan length. Inline lookups are not affected.
//
// The popup handles inline lookups through three further commands:
// lookupRedirect, queryTextSelected and getEntries. They run the same lookup
// pipeline and replace the stored entry maps while leaving the document, the
// matched text and the last query alone, because the script renders the
// returned entries in place and fetches them with getEntries.
// matchedCharacterCount is the Unicode scalar count of the first entry's
// matched text.
//
// A text selection inside a popup's document is looked up in the same popup:
// lookupSelection runs the lookup, replaces the stored entries and records one
// history step, and the hosting surface renders the entries in place (popup_history.js
// redirect) instead of stacking a child popup: every surface shows at most one
// popup card per root lookup. A selection without entries changes nothing.
//
// History: the back and forward counts mirror the script's backStack and
// forwardStack. A lookupRedirect or lookupSelection that returns entries adds
// one back step and clears forward; one that returns none changes nothing, as
// the script then does not redirect either. navigateBack moves one step and
// adds one forward step, navigateForward the reverse, and both do nothing when
// their count is zero. Each emits navigationRequested(forward) so the surface
// runs window.navigateBack() or window.navigateForward() in its document. A
// root lookup and clear reset both counts; queryTextSelected leaves them
// alone, because only lookupRedirect and lookupSelection are wired in a popup,
// and the dictionary page's own document, which has no chevrons, never reads
// them.
//
// Each step carries an opaque value the surface passes to lookupSelection
// (step); the root step's value is invalid and a redirect keeps the value of
// the step it was followed from. The surface uses it to keep per-step state,
// such as the step's mining context. Back and forward move the value with the
// step. stepsReleased reports the values no step holds any more, each once:
// the forward steps a new step drops, and every step on a root lookup or
// clear.
//
// Search history, on the page's host only: while page is on, lookup adds its
// trimmed query to services/dictionary SearchHistory with the current date
// when the lookup finds entries. Nothing else adds: an empty query, a query
// without entries, lookupRedirect, lookupSelection, queryTextSelected, a rerun
// after a settings change, or a host with page off. lastQuery is the trimmed
// query of the last lookup ("" after clear or an empty query); the page shows
// the history while it is empty. searchHistory lists consecutive entries on
// the same local calendar day as sections, in list order, each {day, terms},
// day "Today", "Yesterday" or the locale's long date. removeSearchTerm and
// clearSearchHistory delete one term and all terms. The history is read from
// the file when page turns on and is empty while it is off.
//
// Word audio: playing replaces the current clip with the resolved URL. The web
// script resolves the configured sources; the model accepts only HTTP(S) clip
// URLs and reports player errors to the view. The audio source selection stays
// in the current web document; the model relays names and indices.
// stopWordAudio stops the current clip, which the popup's Sasayaki controls do
// before playing an audiobook cue.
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
    Q_PROPERTY(bool wholeQuery READ whole_query WRITE setWholeQuery NOTIFY wholeQueryChanged)
    Q_PROPERTY(QString lastQuery READ last_query NOTIFY htmlChanged)
    Q_PROPERTY(QVariantList searchHistory READ search_history NOTIFY searchHistoryChanged)
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY themeChanged)
    Q_PROPERTY(QColor background READ background WRITE setBackground NOTIFY themeChanged)
    Q_PROPERTY(QColor textColor READ textColor WRITE setTextColor NOTIFY themeChanged)
    // Links and markers; a transparent colour keeps the stylesheet's own.
    Q_PROPERTY(QColor accent READ accent WRITE setAccent NOTIFY themeChanged)
    // Gives a document generated under an earlier theme the current one.
    Q_PROPERTY(QString themeScript READ theme_script NOTIFY themeChanged)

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
    bool whole_query() const;
    void setWholeQuery(bool whole);
    QString last_query() const;
    // [{day: QString, terms: QStringList}], newest first.
    QVariantList search_history() const;

    bool dark() const;
    void setDark(bool dark);
    QColor background() const;
    void setBackground(QColor background);
    QColor textColor() const;
    void setTextColor(QColor text_color);
    QColor accent() const;
    void setAccent(QColor accent);
    QString theme_script() const;

    // Empty or whitespace-only input clears the view.
    Q_INVOKABLE void lookup(const QString& text);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void playWordAudio(const QString& audioUrl);
    Q_INVOKABLE void stopWordAudio();
    Q_INVOKABLE void showAudioSourceMenu(const QVariantMap& data);
    Q_INVOKABLE void selectAudioSource(int entryIndex, int sourceIndex);
    // A recording chosen in the audio menu, {source, kind}: the active profile
    // plays that kind by default from then on; an empty kind is the source's
    // first recording. Ignored without a source.
    Q_INVOKABLE void rememberRecording(const QVariantMap& data);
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
    void wholeQueryChanged();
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
