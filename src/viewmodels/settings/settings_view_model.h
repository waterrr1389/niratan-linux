// SPDX-License-Identifier: GPL-3.0-or-later
//
// Reader and dictionary settings belong to the active profile; the three
// statistics keys are global. The model uses SettingsStore::shared(), the
// store the Sasayaki settings model also uses. A reader edit writes only the
// edited field over the file's current contents, so it never restores a value
// another consumer changed; edits always target the profile active at the time
// of the edit. reload() re-reads the active profile's reader and dictionary
// settings, emits readerChanged and dictionaryChanged, and asks the store to
// refresh its other consumers; the Settings page calls it whenever the
// Appearance form appears. Missing optional reader fields use the legacy
// furigana and count flags or the corresponding defaults. Enum values are the
// untranslated persisted raw strings; only the UI labels are translated. The
// text reveal speed defaults to 35. Bounded reader setters clamp to the range
// and round to the step of their control, so a stored value is always one the
// control can show; a value read from a file is not re-bounded. Changes are
// saved on edit; this model does not notify running consumers. The reader
// watches its settings file, and the statistics dashboard reads the reset
// minute on refresh.
//
// The Popup card writes the eight popup preferences: Width 100...1400 step 10,
// Height 100...800 step 10, Scale 0.8...1.5 step 0.05, Swipe Threshold 20...80
// step 5, and the toggles popupActionBar, popupDisableTransparency,
// popupFullWidth and popupSwipeToDismiss. Defaults are 320, 250, 1.0, 40 and
// false. The four sliders clamp to their range and round to their step with
// std::round, ties away from zero; the threshold also keeps its value while
// Swipe to Dismiss is off. All eight stay in the active profile's
// reader_settings.json under the persisted keys. Full-width reaches the reader
// popup only; the video popup passes false. The two swipe values are kept for
// profile compatibility only: the Appearance page does not show them and no
// popup reads them.
//
// The Theme card shows three colour rows while the reader theme is Custom,
// after the Interface picker: Background Color, Text Color and Info Color, in
// that order. The setters take a QColor, which is what ColorDialog yields, and
// store the ColorHexCodec form (uppercase #RRGGBB, or #RRGGBBAA when alpha is
// below 255) under customBackgroundColor, customTextColor and customInfoColor
// of the active profile's reader_settings.json, the keys the reader already
// reads. The getters parse the stored string; a value that does not parse
// reads as that key's default (opaque white, opaque black, opaque #999999).
// Loading does not normalise a hand-edited string: it stays in the file until
// the next setter writes it.
//
// The Layout card shows Mouse Wheel Page Turn between the Two-Column
// Horizontal Pages row and Horizontal Padding, in paginated and continuous
// modes, and writes wheelPageTurnEnabled. The Display card shows Show
// Statistics Toggle, Show Reading Speed and Show Reading Time after Progress
// Position while the global statistics switch is on, each writing
// showStatisticsToggle, showReadingSpeed and showReadingTime. All four live in
// the active profile's reader_settings.json, and the running reader watches
// that file: an edit reaches an open book without reopening it, and the
// document's wheel script flag follows the wheel setting (false in continuous
// mode).
//
// The Dictionary section's Lookup card writes Frequency Sorting as one of the
// raw strings Auto, Ascending and Descending, and Frequency Dictionary as the
// selected title, where the empty string clears the choice. The Search Text
// card writes Text Size 12...48. All three stay in the active profile's
// dictionary_settings.json under frequencySortOrder, frequencySortDictionary
// and searchTextSize. The getters fall back to Auto for a missing or unknown
// order, the empty string for a missing dictionary and 26 for a missing size.
// A stored value is returned unchanged, including a dictionary title no
// installed dictionary carries; only the setter validates the order and clamps
// the size.
//
// The Theme card's last row, Animation Speed, writes interfaceAnimationSpeed,
// the global settings key of that name, 0.5 to 2 in steps of 0.25, default 1,
// read through InterfaceAnimationSpeed::shared() on every access. The setter
// saves the clamped, snapped value there; a failed save sets error as the
// statistics setters do and changes nothing else. Every instance emits
// interfaceAnimationSpeedChanged when any of them changes the stored value,
// and on reload().
//
// Above it, Interface Color writes interfaceColorSource (Off, Wallpaper or
// Custom), Color Style interfaceColorStyle (Soft or Vivid) and Color
// interfaceColorSeed, all global and shared through InterfaceColors in the
// same way. A setter ignores an unknown string.

#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

#include "services/settings/settings_status.h"

namespace niratan::settings {
class SettingsStore;
}

namespace niratan::viewmodels {

class SettingsViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int section READ section WRITE setSection NOTIFY sectionChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY readerChanged)
    Q_PROPERTY(QString uiTheme READ uiTheme WRITE setUiTheme NOTIFY readerChanged)
    Q_PROPERTY(bool sepiaInvertInDark READ sepiaInvertInDark WRITE setSepiaInvertInDark NOTIFY
                   readerChanged)
    Q_PROPERTY(
        bool systemLightSepia READ systemLightSepia WRITE setSystemLightSepia NOTIFY readerChanged)
    Q_PROPERTY(
        bool verticalWriting READ verticalWriting WRITE setVerticalWriting NOTIFY readerChanged)
    Q_PROPERTY(QString selectedFont READ selectedFont WRITE setSelectedFont NOTIFY readerChanged)
    Q_PROPERTY(QStringList importedFonts READ importedFonts NOTIFY importedFontsChanged)
    Q_PROPERTY(int fontSize READ fontSize WRITE setFontSize NOTIFY readerChanged)
    Q_PROPERTY(QString furiganaMode READ furiganaMode WRITE setFuriganaMode NOTIFY readerChanged)
    Q_PROPERTY(bool continuousMode READ continuousMode WRITE setContinuousMode NOTIFY readerChanged)
    Q_PROPERTY(bool paragraphMode READ paragraphMode WRITE setParagraphMode NOTIFY readerChanged)
    Q_PROPERTY(bool textAnimation READ textAnimation WRITE setTextAnimation NOTIFY readerChanged)
    Q_PROPERTY(int textSpeed READ textSpeed WRITE setTextSpeed NOTIFY readerChanged)
    Q_PROPERTY(bool twoColumnHorizontalPages READ twoColumnHorizontalPages WRITE
                   setTwoColumnHorizontalPages NOTIFY readerChanged)
    Q_PROPERTY(int horizontalPadding READ horizontalPadding WRITE setHorizontalPadding NOTIFY
                   readerChanged)
    Q_PROPERTY(
        int verticalPadding READ verticalPadding WRITE setVerticalPadding NOTIFY readerChanged)
    Q_PROPERTY(bool avoidPageBreak READ avoidPageBreak WRITE setAvoidPageBreak NOTIFY readerChanged)
    Q_PROPERTY(bool justifyText READ justifyText WRITE setJustifyText NOTIFY readerChanged)
    Q_PROPERTY(bool blurImages READ blurImages WRITE setBlurImages NOTIFY readerChanged)
    Q_PROPERTY(bool layoutAdvanced READ layoutAdvanced WRITE setLayoutAdvanced NOTIFY readerChanged)
    Q_PROPERTY(double lineHeight READ lineHeight WRITE setLineHeight NOTIFY readerChanged)
    Q_PROPERTY(double characterSpacing READ characterSpacing WRITE setCharacterSpacing NOTIFY
                   readerChanged)
    Q_PROPERTY(double paragraphSpacing READ paragraphSpacing WRITE setParagraphSpacing NOTIFY
                   readerChanged)
    Q_PROPERTY(bool showTitle READ showTitle WRITE setShowTitle NOTIFY readerChanged)
    Q_PROPERTY(bool showProgress READ showProgress WRITE setShowProgress NOTIFY readerChanged)
    Q_PROPERTY(bool showChapterProgress READ showChapterProgress WRITE setShowChapterProgress NOTIFY
                   readerChanged)
    Q_PROPERTY(QString progressCount READ progressCount WRITE setProgressCount NOTIFY readerChanged)
    Q_PROPERTY(bool showPercentage READ showPercentage WRITE setShowPercentage NOTIFY readerChanged)
    Q_PROPERTY(
        bool showProgressTop READ showProgressTop WRITE setShowProgressTop NOTIFY readerChanged)
    Q_PROPERTY(bool wheelPageTurnEnabled READ wheelPageTurnEnabled WRITE setWheelPageTurnEnabled
                   NOTIFY readerChanged)
    Q_PROPERTY(bool showStatisticsToggle READ showStatisticsToggle WRITE setShowStatisticsToggle
                   NOTIFY readerChanged)
    Q_PROPERTY(
        bool showReadingSpeed READ showReadingSpeed WRITE setShowReadingSpeed NOTIFY readerChanged)
    Q_PROPERTY(
        bool showReadingTime READ showReadingTime WRITE setShowReadingTime NOTIFY readerChanged)
    Q_PROPERTY(QColor customBackgroundColor READ customBackgroundColor WRITE
                   setCustomBackgroundColor NOTIFY readerChanged)
    Q_PROPERTY(
        QColor customTextColor READ customTextColor WRITE setCustomTextColor NOTIFY readerChanged)
    Q_PROPERTY(
        QColor customInfoColor READ customInfoColor WRITE setCustomInfoColor NOTIFY readerChanged)
    Q_PROPERTY(int popupWidth READ popupWidth WRITE setPopupWidth NOTIFY readerChanged)
    Q_PROPERTY(int popupHeight READ popupHeight WRITE setPopupHeight NOTIFY readerChanged)
    Q_PROPERTY(double popupScale READ popupScale WRITE setPopupScale NOTIFY readerChanged)
    Q_PROPERTY(bool popupActionBar READ popupActionBar WRITE setPopupActionBar NOTIFY readerChanged)
    Q_PROPERTY(bool popupDisableTransparency READ popupDisableTransparency WRITE
                   setPopupDisableTransparency NOTIFY readerChanged)
    Q_PROPERTY(bool popupFullWidth READ popupFullWidth WRITE setPopupFullWidth NOTIFY readerChanged)
    Q_PROPERTY(bool popupSwipeToDismiss READ popupSwipeToDismiss WRITE setPopupSwipeToDismiss NOTIFY
                   readerChanged)
    Q_PROPERTY(int popupSwipeThreshold READ popupSwipeThreshold WRITE setPopupSwipeThreshold NOTIFY
                   readerChanged)

    Q_PROPERTY(bool dictionaryTabDefault READ dictionaryTabDefault WRITE setDictionaryTabDefault
                   NOTIFY dictionaryChanged)
    Q_PROPERTY(bool scanNonJapaneseText READ scanNonJapaneseText WRITE setScanNonJapaneseText NOTIFY
                   dictionaryChanged)
    Q_PROPERTY(int maxResults READ maxResults WRITE setMaxResults NOTIFY dictionaryChanged)
    Q_PROPERTY(int scanLength READ scanLength WRITE setScanLength NOTIFY dictionaryChanged)
    Q_PROPERTY(
        QString collapseMode READ collapseMode WRITE setCollapseMode NOTIFY dictionaryChanged)
    Q_PROPERTY(bool expandFirstDictionary READ expandFirstDictionary WRITE setExpandFirstDictionary
                   NOTIFY dictionaryChanged)
    Q_PROPERTY(bool deduplicatePitchAccents READ deduplicatePitchAccents WRITE
                   setDeduplicatePitchAccents NOTIFY dictionaryChanged)
    Q_PROPERTY(
        bool twoColumnLayout READ twoColumnLayout WRITE setTwoColumnLayout NOTIFY dictionaryChanged)
    Q_PROPERTY(bool compactGlossaries READ compactGlossaries WRITE setCompactGlossaries NOTIFY
                   dictionaryChanged)
    Q_PROPERTY(QString frequencySortOrder READ frequencySortOrder WRITE setFrequencySortOrder NOTIFY
                   dictionaryChanged)
    Q_PROPERTY(QString frequencySortDictionary READ frequencySortDictionary WRITE
                   setFrequencySortDictionary NOTIFY dictionaryChanged)
    Q_PROPERTY(
        int searchTextSize READ searchTextSize WRITE setSearchTextSize NOTIFY dictionaryChanged)
    Q_PROPERTY(QString customCSS READ customCSS WRITE setCustomCSS NOTIFY dictionaryChanged)

    Q_PROPERTY(bool enableStatistics READ enableStatistics WRITE setEnableStatistics NOTIFY
                   statisticsChanged)
    Q_PROPERTY(QString statisticsAutostartMode READ statisticsAutostartMode WRITE
                   setStatisticsAutostartMode NOTIFY statisticsChanged)
    Q_PROPERTY(int statisticsResetTime READ statisticsResetTime WRITE setStatisticsResetTime NOTIFY
                   statisticsChanged)

    Q_PROPERTY(double interfaceAnimationSpeed READ interfaceAnimationSpeed WRITE
                   setInterfaceAnimationSpeed NOTIFY interfaceAnimationSpeedChanged)
    Q_PROPERTY(QString interfaceColorSource READ interfaceColorSource WRITE setInterfaceColorSource
                   NOTIFY interfaceColorsChanged)
    Q_PROPERTY(QString interfaceColorStyle READ interfaceColorStyle WRITE setInterfaceColorStyle
                   NOTIFY interfaceColorsChanged)
    Q_PROPERTY(QColor interfaceColorSeed READ interfaceColorSeed WRITE setInterfaceColorSeed NOTIFY
                   interfaceColorsChanged)

   public:
    explicit SettingsViewModel(QObject* parent = nullptr);
    ~SettingsViewModel() override;

    int section() const;
    void setSection(int value);
    QString error() const;

    QString theme() const;
    void setTheme(const QString& value);
    QString uiTheme() const;
    void setUiTheme(const QString& value);
    bool sepiaInvertInDark() const;
    void setSepiaInvertInDark(bool value);
    bool systemLightSepia() const;
    void setSystemLightSepia(bool value);
    bool verticalWriting() const;
    void setVerticalWriting(bool value);
    QString selectedFont() const;
    void setSelectedFont(const QString& value);
    int fontSize() const;
    void setFontSize(int value);
    // Names of the imported fonts under <app>/Fonts, which the Appearance Font
    // row appends after the installed families.
    QStringList importedFonts() const;
    // Import copies the chosen file into Fonts/; delete removes the selected
    // imported font and resets the selection to the default. Both refresh
    // importedFonts; a failure leaves the list unchanged and sets error.
    Q_INVOKABLE bool importFont(const QUrl& file);
    Q_INVOKABLE bool deleteFont(const QString& name);
    // Reader gestures share the Appearance stepper's persisted font size.
    // A wheel notch is 120 angle units; shortcuts do not spend the remainder.
    Q_INVOKABLE void adjustFontSizeFromWheel(int angleDelta);
    Q_INVOKABLE void stepFontSize(bool increase);

    Q_INVOKABLE void reload();

    // The store this model reads and writes; null when the data root is
    // unusable.
    const settings::SettingsStore* store() const;
    QString furiganaMode() const;
    void setFuriganaMode(const QString& value);
    bool continuousMode() const;
    void setContinuousMode(bool value);
    bool paragraphMode() const;
    void setParagraphMode(bool value);
    bool textAnimation() const;
    void setTextAnimation(bool value);
    int textSpeed() const;
    void setTextSpeed(int value);
    bool twoColumnHorizontalPages() const;
    void setTwoColumnHorizontalPages(bool value);
    int horizontalPadding() const;
    void setHorizontalPadding(int value);
    int verticalPadding() const;
    void setVerticalPadding(int value);
    bool avoidPageBreak() const;
    void setAvoidPageBreak(bool value);
    bool justifyText() const;
    void setJustifyText(bool value);
    bool blurImages() const;
    void setBlurImages(bool value);
    bool layoutAdvanced() const;
    void setLayoutAdvanced(bool value);
    double lineHeight() const;
    void setLineHeight(double value);
    double characterSpacing() const;
    void setCharacterSpacing(double value);
    double paragraphSpacing() const;
    void setParagraphSpacing(double value);
    bool showTitle() const;
    void setShowTitle(bool value);
    bool showProgress() const;
    void setShowProgress(bool value);
    bool showChapterProgress() const;
    void setShowChapterProgress(bool value);
    QString progressCount() const;
    void setProgressCount(const QString& value);
    bool showPercentage() const;
    void setShowPercentage(bool value);
    bool showProgressTop() const;
    void setShowProgressTop(bool value);
    bool wheelPageTurnEnabled() const;
    void setWheelPageTurnEnabled(bool value);
    bool showStatisticsToggle() const;
    void setShowStatisticsToggle(bool value);
    bool showReadingSpeed() const;
    void setShowReadingSpeed(bool value);
    bool showReadingTime() const;
    void setShowReadingTime(bool value);
    QColor customBackgroundColor() const;
    void setCustomBackgroundColor(const QColor& value);
    QColor customTextColor() const;
    void setCustomTextColor(const QColor& value);
    QColor customInfoColor() const;
    void setCustomInfoColor(const QColor& value);

    int popupWidth() const;
    void setPopupWidth(int value);
    int popupHeight() const;
    void setPopupHeight(int value);
    double popupScale() const;
    void setPopupScale(double value);
    bool popupActionBar() const;
    void setPopupActionBar(bool value);
    bool popupDisableTransparency() const;
    void setPopupDisableTransparency(bool value);
    bool popupFullWidth() const;
    void setPopupFullWidth(bool value);
    bool popupSwipeToDismiss() const;
    void setPopupSwipeToDismiss(bool value);
    int popupSwipeThreshold() const;
    void setPopupSwipeThreshold(int value);

    bool dictionaryTabDefault() const;
    void setDictionaryTabDefault(bool value);
    bool scanNonJapaneseText() const;
    void setScanNonJapaneseText(bool value);
    int maxResults() const;
    void setMaxResults(int value);
    int scanLength() const;
    void setScanLength(int value);
    QString collapseMode() const;
    bool expandFirstDictionary() const;
    void setExpandFirstDictionary(bool value);
    bool deduplicatePitchAccents() const;
    void setDeduplicatePitchAccents(bool value);
    void setCollapseMode(const QString& value);
    bool twoColumnLayout() const;
    void setTwoColumnLayout(bool value);
    bool compactGlossaries() const;
    void setCompactGlossaries(bool value);
    QString frequencySortOrder() const;
    void setFrequencySortOrder(const QString& value);
    QString frequencySortDictionary() const;
    void setFrequencySortDictionary(const QString& value);
    int searchTextSize() const;
    void setSearchTextSize(int value);
    QString customCSS() const;
    void setCustomCSS(const QString& value);

    bool enableStatistics() const;
    void setEnableStatistics(bool value);
    QString statisticsAutostartMode() const;
    void setStatisticsAutostartMode(const QString& value);
    int statisticsResetTime() const;
    void setStatisticsResetTime(int value);

    double interfaceAnimationSpeed() const;
    void setInterfaceAnimationSpeed(double value);
    QString interfaceColorSource() const;
    void setInterfaceColorSource(const QString& value);
    QString interfaceColorStyle() const;
    void setInterfaceColorStyle(const QString& value);
    QColor interfaceColorSeed() const;
    void setInterfaceColorSeed(const QColor& value);

   signals:
    void sectionChanged();
    void errorChanged();
    void readerChanged();
    void importedFontsChanged();
    void dictionaryChanged();
    void statisticsChanged();
    void interfaceAnimationSpeedChanged();
    void interfaceColorsChanged();

   private:
    struct State;
    std::unique_ptr<State> state_;
    int section_ = 0;

    template <typename Field, typename Value> void update_reader(Field& field, Value value);
    template <typename Field, typename Value> void update_dictionary(Field& field, Value value);
    void apply_font_size_steps(int steps);
    void save_reader();
    void save_dictionary();
    void report_statistics_save(settings::StoreError error);
    void set_error(QString& slot, QString error);
};

}  // namespace niratan::viewmodels
