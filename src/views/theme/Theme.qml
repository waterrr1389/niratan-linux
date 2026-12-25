// SPDX-License-Identifier: GPL-3.0-or-later
//
// Light and Dark pin the interface appearance; System follows
// QStyleHints.colorScheme, with Unknown resolving to the light set.
// NIRATAN_THEME=light|dark overrides the system scheme for local visual checks.
//
// Cards and floating surfaces use a solid fill and a hairline border.
// The control kit's text styles use Inter with Noto Sans CJK JP for Japanese,
// sized for Linux font rendering.
//
// Text on an accent fill is white while it keeps 3:1 contrast, and black on
// accents too light for that.
//
// With an Interface Color chosen (ThemeState.tinted) the opaque surfaces, the
// text, the accent and the selections come from ThemeState.palette. The
// translucent tints take on the colour beneath them, and colours that carry a
// meaning (danger, success, media overlays) stay the same.
//
// This file is the only place in src/views that may hold color literals.
// Views reference the tokens and never write colors of their own.

pragma Singleton

import QtQuick
import Niratan

// Geometry tokens of the larger pages live in ThemeMetrics, which this
// singleton extends, so every token is still read as Theme.<name>.
ThemeMetrics {
    id: theme

    readonly property bool dark: ThemeState.dark
    readonly property bool tinted: ThemeState.tinted

    // The page behind content, the main sidebar and the second column a
    // section shows next to it (shelves, settings sections, video library).
    readonly property color windowBackground: tinted ? ThemeState.palette.window
                                            : dark ? "#1C1C1E" : "#F2F2F2"
    readonly property color sidebarBackground: tinted ? ThemeState.palette.sidebar
                                             : dark ? "#2A2A2D" : "#E6E6E8"
    readonly property color columnBackground: tinted ? ThemeState.palette.column
                                            : dark ? "#444445" : "#EDEDEF"
    readonly property color separator: tinted ? ThemeState.palette.line
                                     : dark ? "#1AFFFFFF" : "#1A000000"

    // The video stage stays black in both themes: letterboxing must not follow
    // the window surface.
    readonly property color videoBackground: "#000000"
    // Glyphs drawn over a dark media overlay stay white in both themes; the
    // scrim is black at 45% for the unread-image cue and thumbnail badge.
    readonly property color overlayForeground: "#FFFFFF"
    // Scrim of the compact playback bar, fading upward, and its speed pill fill.
    readonly property color chromeScrimClear: "#00000000"
    readonly property color chromeScrimMid: "#61000000"
    readonly property color chromeScrimEdge: "#9E000000"
    readonly property color chromeScrimControl: "#33000000"
    readonly property color chromeOverlayTrack: "#4DFFFFFF"
    readonly property color mediaOverlayScrim: "#73000000"

    readonly property color cardBackground: tinted ? ThemeState.palette.card
                                          : dark ? "#2C2C2E" : "#FFFFFF"
    readonly property color cardStroke: tinted ? ThemeState.palette.line
                                      : dark ? "#21FFFFFF" : "#17000000"
    readonly property int cardRadius: 18
    readonly property real cardBorderWidth: 1

    // The search field and the button groups beside it: white like a card, or a
    // tone darker than the page in a tinted interface.
    readonly property color toolbarBackground: tinted ? ThemeState.palette.toolbar : cardBackground
    readonly property color floatingBackground: cardBackground
    readonly property color floatingStroke: cardStroke
    // The glass playback bar and its controls, which answer to the picture
    // beneath rather than to the theme.
    readonly property color glassLightInk: "#F2FFFFFF"
    readonly property color glassDarkInk: "#E6000000"
    readonly property color glassLightTint: "#FFFFFF"
    readonly property color glassDarkTint: "#1C1C20"
    // On glass a control that is on or picked is told by its glyph and label
    // alone. On a panel that is chosenAccent; on a plate that follows the
    // picture, the shade for its ink.
    readonly property color glassChosenLightInk: ThemeState.withTone(accent, 82, false)
    readonly property color glassChosenDarkInk: ThemeState.withTone(accent, 46, true)
    // The shade beside `ink`, on a plate that follows the picture.
    function chosenInk(ink: color): color {
        return ink.hslLightness > 0.5 ? glassChosenLightInk : glassChosenDarkInk
    }
    readonly property real glassStrokeOpacity: 0.16
    readonly property real glassTrackOpacity: 0.26
    readonly property real glassSecondaryOpacity: 0.78
    // The fills of controls on a page or a solid panel, and on a panel that
    // shows glass: there they are flat tones over the one plate, which shows
    // through, with no surface or border of their own.
    function fills(glass: bool): SurfaceFills {
        return glass ? glassFills : solidFills
    }

    readonly property SurfaceFills solidFills: SurfaceFills {
        card: theme.cardBackground
        cardStroke: theme.cardStroke
        cardRadius: theme.sectionRadius
        compactCard: theme.compactSectionBackground
        compactCardStroke: theme.compactSectionStroke
        compactCardRadius: theme.compactSectionRadius
        track: theme.trackBackground
        segmentTrack: theme.trackBackground
        tabTrack: theme.inactiveSelection
        selected: theme.segmentSelected
        chosen: theme.accent
        chosenLabel: theme.textPrimary
        chosenChip: theme.accent
        chosenChipLabel: theme.textOnAccent
        chosenWeight: theme.weightSemibold
        control: theme.controlBackground
        controlStroke: theme.controlStroke
        chip: theme.inspectorChipBackground
        roundButton: theme.cardBackground
        roundButtonStroke: Qt.alpha(theme.textPrimary, 0.14)
        field: theme.fieldBackground
        inlineField: theme.inspectorFieldBackground
        textSecondary: theme.textSecondary
        focusRing: theme.accent
    }

    readonly property SurfaceFills glassFills: SurfaceFills {
        card: theme.dark ? "#17FFFFFF" : "#17000000"
        cardStroke: "transparent"
        cardRadius: 22
        compactCard: card
        compactCardStroke: "transparent"
        compactCardRadius: 18
        track: theme.dark ? "#4D000000" : "#21000000"
        // A faint bar, and a capsule that sinks into it: darker than the bar in
        // either theme.
        segmentTrack: theme.dark ? "#0FFFFFFF" : "#59FFFFFF"
        tabTrack: segmentTrack
        selected: theme.dark ? "#8C000000" : "#12000000"
        chosen: theme.chosenAccent
        chosenLabel: chosen
        chosenChip: selected
        chosenChipLabel: chosen
        chosenWeight: theme.dark ? theme.weightSemibold : theme.weightBold
        control: theme.dark ? "#1AFFFFFF" : "#14000000"
        controlStroke: "transparent"
        chip: control
        roundButton: theme.dark ? "#24FFFFFF" : "#8CFFFFFF"
        roundButtonStroke: theme.dark ? "#3DFFFFFF" : "#B3FFFFFF"
        field: control
        inlineField: control
        textSecondary: theme.dark ? "#B8FFFFFF" : "#A8000000"
        focusRing: theme.chosenAccent
    }

    // The least tinted a plate with much text gets.
    readonly property real glassTextTinting: 0.85
    // The video Inspector: a panel one tone below its grouped cards.
    readonly property color inspectorBackground: tinted ? ThemeState.palette.inspector
                                               : dark ? "#242426" : "#F2F2F4"
    readonly property color inspectorCardBackground: tinted ? ThemeState.palette.card
                                                   : dark ? "#11FFFFFF" : "#FFFFFF"
    readonly property color inspectorChipBackground: dark ? "#17FFFFFF" : "#10000000"
    readonly property color inspectorFieldBackground: dark ? "#40000000" : "#0D000000"

    readonly property color popupBackground: tinted ? ThemeState.palette.popup
                                           : dark ? "#000000" : "#FFFFFF"
    readonly property color popupText: tinted ? ThemeState.palette.text
                                     : dark ? "#FFFFFF" : "#000000"
    readonly property color popupTextSecondary: tinted ? ThemeState.palette.textSecondary
                                              : dark ? "#AAAAAA" : "#555555"
    readonly property color popupTextTertiary: dark ? "#999999" : "#666666"
    readonly property color popupTextMuted: dark ? "#888888" : "#777777"
    readonly property color popupDivider: dark ? "#333333" : "#EEEEEE"
    readonly property color popupDanger: dark ? "#DD6755" : "#C83C28"
    readonly property color popupDangerLight: dark ? "#C83C28" : "#DD6755"
    readonly property color popupSuccess: dark ? "#75CF54" : "#51AB30"
    // Toast tints for duplicates and pending.
    readonly property color popupWarning: dark ? "#FF9F0A" : "#FF9500"
    readonly property color popupInfo: dark ? "#0A84FF" : "#007AFF"
    // Links and markers in the popup page; transparent keeps the page's own.
    readonly property color popupAccent: tinted ? ThemeState.palette.accent : "#00000000"
    readonly property color popupOverlay: tinted ? ThemeState.palette.popup
                                        : dark ? "#222222" : "#FFFFFF"

    // Taken from the system palette so the desktop's chosen accent is kept.
    readonly property color accent: tinted ? ThemeState.palette.accent
                                  : ThemeState.accent

    // Text drawn on the book page, which keeps its colours in a tinted
    // interface.
    readonly property color pageTextSecondary: dark ? "#8CFFFFFF" : "#80000000"
    readonly property color textPrimary: tinted ? ThemeState.palette.text
                                       : dark ? "#D9FFFFFF" : "#D9000000"
    readonly property color textSecondary: tinted ? ThemeState.palette.textSecondary
                                         : pageTextSecondary
    readonly property color textTertiary: dark ? "#40FFFFFF" : "#4D000000"
    // The window buttons' glyph at rest, row hovered, own hover.
    readonly property color windowButtonGlyphRest: textSecondary
    readonly property color windowButtonGlyphRowHover: textSecondary
    readonly property color windowButtonGlyphHover: textPrimary
    // Text and glyphs drawn on an accent fill.
    readonly property color textOnAccent: tinted ? ThemeState.palette.onAccent
                                          : 1.05 / (luminance(accent) + 0.05) >= 3
                                          ? "#FFFFFF" : "#000000"

    // Controls: the push button and field fill, the hover and press tint laid
    // over a control, the unselected row selection, and the switch knob.
    readonly property color controlBackground: tinted ? ThemeState.palette.control
                                             : dark ? "#3A3A3C" : "#FFFFFF"
    readonly property color controlStroke: dark ? "#14FFFFFF" : "#26000000"
    readonly property color fieldBackground: dark ? "#1FFFFFFF" : "#FFFFFF"
    readonly property color hoverTint: dark ? "#14FFFFFF" : "#0F000000"
    readonly property color pressTint: dark ? "#24FFFFFF" : "#1F000000"
    // Overlay scroll bar thumb: resting, and hovered or pressed. A panel's side
    // margin holds the wider one with scrollBarPadding on both sides.
    readonly property int scrollThumbWidth: 3
    readonly property int scrollThumbHoverWidth: 6
    readonly property int scrollThumbMinimumLength: 36
    // A link's text while held down.
    readonly property real linkPressedOpacity: 0.6
    readonly property color inactiveSelection: dark ? "#1FFFFFFF" : "#14000000"
    // The glyph of a round button filled with the accent.
    readonly property color prominentGlyph: tinted ? ThemeState.palette.onAccent : popupText
    // The selected row of a sidebar or of a list beside it: a neutral fill darker
    // than the column, and the accent for the row's glyph and text. In light the
    // accent is a vivid shade, dark enough for about 3.5:1 but no darker, as it
    // must be told from black by its colour.
    readonly property color selectionFill: dark ? "#8C000000" : "#12000000"
    readonly property color chosenAccent: ThemeState.withTone(accent, dark ? 74 : 46, !dark)
    readonly property color shelfProgressTrack: dark ? "#1AFFFFFF" : "#17000000"
    readonly property color shelfProgressFill: dark ? "#3BFFFFFF" : "#36000000"
    // The checked segment of a segmented control, raised above its track.
    readonly property color segmentSelected: tinted ? ThemeState.palette.segment
                                           : dark ? "#636366" : "#FFFFFF"
    readonly property color trackBackground: tinted ? ThemeState.palette.track
                                           : dark ? "#33FFFFFF" : "#1F000000"
    readonly property color knob: "#FFFFFF"
    // Opaque grey of filled status glyphs.
    readonly property color systemGray: "#8E8E93"
    readonly property color shadow: dark ? "#66000000" : "#26000000"
    readonly property color bookShadow: "#1F000000"
    readonly property color bookDragShadow: "#33000000"

    // Spacing steps, in pixels.
    readonly property int spacingXs: 4
    readonly property int spacingSm: 8
    readonly property int spacingMd: 12
    readonly property int spacingLg: 16
    readonly property int spacingXl: 24

    // Motion durations, curves and distances live in ThemeMotion.qml.

    // Base text sizes in pixels.
    readonly property int fontLargeTitle: 26
    readonly property int fontTitle1: 22
    readonly property int fontTitle2: 17
    readonly property int fontTitle: 15
    readonly property int fontBody: 13
    readonly property int fontCallout: 12
    readonly property int fontSubheadline: 11
    readonly property int fontCaption: 10

    readonly property int controlRadius: 8
    readonly property int controlHeight: 28
    readonly property int rowRadius: 8

    // Font weights. Kit components and pages name weights only through these,
    // so a weight that reads too heavy in Inter changes in one place.
    readonly property int weightRegular: Font.Normal
    readonly property int weightMedium: Font.Medium
    readonly property int weightSemibold: Font.DemiBold
    readonly property int weightBold: Font.Bold

    // Text styles of the control kit, each with its default weight. StyledLabel
    // copies only size and weight, so the family stays the application font.
    readonly property font largeTitleFont: Qt.font({ pixelSize: 28, weight: weightRegular })
    readonly property font title1Font: Qt.font({ pixelSize: 24, weight: weightRegular })
    readonly property font title2Font: Qt.font({ pixelSize: 19, weight: weightRegular })
    readonly property font title3Font: Qt.font({ pixelSize: 16, weight: weightRegular })
    readonly property font headlineFont: Qt.font({ pixelSize: 14, weight: weightSemibold })
    readonly property font bodyFont: Qt.font({ pixelSize: 14, weight: weightRegular })
    readonly property font calloutFont: Qt.font({ pixelSize: 13, weight: weightRegular })
    readonly property font subheadlineFont: Qt.font({ pixelSize: 12, weight: weightRegular })
    readonly property font footnoteFont: Qt.font({ pixelSize: 11, weight: weightRegular })
    readonly property font captionFont: Qt.font({ pixelSize: 11, weight: weightRegular })
    readonly property font caption2Font: Qt.font({ pixelSize: 11, weight: weightMedium })
    readonly property font bookPercentFont: Qt.font({ pixelSize: 9, weight: weightMedium })
    readonly property font toastGlyphFont: Qt.font({ pixelSize: 24, weight: weightSemibold })

    // Form rows.
    readonly property int rowMinHeight: 48
    readonly property int rowPadding: 16
    readonly property int rowSpacing: 12
    readonly property int rowMinGap: 20
    readonly property int rowWrappedPadding: 8
    readonly property int rowSubtitleSpacing: 2
    readonly property int compactRowMinHeight: 42
    readonly property int compactRowPadding: 12
    readonly property int compactRowSpacing: 10
    readonly property int compactRowMinGap: 8
    readonly property int compactLabelMaximumLines: 2
    readonly property int glyphSize: 13
    readonly property int glyphColumnWidth: 20
    readonly property int glyphSpacing: 8
    // A row whose control spans it.
    readonly property int fillRowPaddingHorizontal: 12
    readonly property int fillRowPaddingVertical: 10
    readonly property real disabledOpacity: 0.45
    readonly property real hairlineWidth: 1
    readonly property real focusRingWidth: 2

    // Sections.
    readonly property int sectionHeaderSpacing: 8
    readonly property int compactSectionHeaderSpacing: 7
    readonly property int sectionHeaderInset: 12
    readonly property int compactSectionHeaderInset: 4
    readonly property int sectionRadius: 18
    readonly property int compactSectionRadius: 14
    readonly property color compactSectionBackground: dark ? "#11FFFFFF" : "#B3FFFFFF"
    readonly property color compactSectionStroke: dark ? "#14FFFFFF" : "#0F000000"

    // Scrolling forms and panels.
    readonly property int formPaddingHorizontal: 24
    readonly property int formPaddingVertical: 18
    readonly property int formSpacing: 22
    readonly property int formMaxContentWidth: 840
    readonly property int panelPaddingHorizontal: 14
    readonly property int panelPaddingTop: 14
    readonly property int panelPaddingBottom: 18
    readonly property int panelSpacing: 20

    readonly property int panelHeaderPaddingHorizontal: 18
    readonly property int panelHeaderPaddingTop: 16
    readonly property int panelHeaderPaddingBottom: 10
    readonly property int panelHeaderSpacing: 8
    readonly property int panelHeaderTitleSpacing: 2
    readonly property int closeButtonDiameter: 28
    readonly property int closeButtonGlyph: 11

    readonly property int sliderRowPaddingVertical: 10
    readonly property int sliderRowSpacing: 8
    readonly property int compactSliderRowSpacing: 6

    // Capsule controls.
    readonly property int capsuleHeight: 32
    readonly property int capsuleSpacing: 8

    // Inspector chips, round glyph buttons and the icon tab strip.
    readonly property int chipHeight: 24
    readonly property int chipPaddingHorizontal: 8
    readonly property int chipRadius: 8
    readonly property int chipGlyphSpacing: 5
    readonly property int chipGlyphSize: 12
    readonly property int chipSpacing: 6
    readonly property int largeChipHeight: 28
    // The inset of a single control that fills a compact card.
    readonly property int compactSectionPadding: 10
    readonly property int glyphButtonDiameter: 30
    readonly property int smallGlyphButtonDiameter: 26
    readonly property int tinyGlyphButtonDiameter: 20
    readonly property int tinyGlyphSize: 10
    readonly property int tabTrackRadius: 13
    readonly property int tabTrackPadding: 3
    readonly property int tabTrackSpacing: 2
    readonly property int tabItemRadius: 10
    readonly property int tabItemPaddingVertical: 6
    readonly property int tabItemSpacing: 3
    readonly property int tabGlyphBox: 17
    readonly property int tabGlyphSize: 14
    // Settings dialogs: the standard width, a wider one for editors, and an
    // editor's text area height.
    readonly property int dialogWidth: 480
    readonly property int wideDialogWidth: 580
    // A sheet that lists what was found for a video or book.
    readonly property int modalSheetHeight: 600
    // Fits the longest entry of a video's or book's context menu.
    readonly property int libraryMenuWidth: 260
    readonly property int dialogEditorHeight: 240
    // The reading progress conflict sheet.
    readonly property int conflictSheetWidth: 520
    readonly property int conflictHeaderSpacing: 6
    readonly property int insetCardRadius: 12
    readonly property int insetCardPadding: 14
    readonly property color insetCardFill: dark ? "#14FFFFFF" : "#0A000000"
    // Alert card.
    readonly property int alertWidth: 320
    readonly property int alertPadding: 20
    readonly property int alertSpacing: 10
    readonly property int fieldHeight: 28
    readonly property int fieldPaddingHorizontal: 8
    // Inline volume track.
    readonly property int trackSliderWidth: 64
    readonly property int trackSliderHitHeight: 18
    readonly property int trackSliderHeight: 3
    readonly property int trackSliderEmphasizedHeight: 5
    readonly property int trackSliderKnob: 14
    readonly property real trackSliderFillOpacity: 0.85
    readonly property int tooltipDelay: 600
    readonly property int inlineFieldWidth: 36
    readonly property int wideInlineFieldWidth: 64
    // An empty list's centred placeholder row.
    readonly property int emptyRowHeight: 56
    readonly property int episodeBadgeMinWidth: 26
    readonly property int episodeBadgeHeight: 22
    readonly property int episodeBadgeRadius: 6
    readonly property int episodeBadgePadding: 8
    readonly property int episodeGlyphSize: 11
    // The video Inspector panel.
    readonly property int inspectorWidth: 340
    // Inspector insets, the gap above the playback bar, and the floating bar's
    // extra bottom inset.
    readonly property int inspectorOverlayInset: 16
    readonly property int inspectorOverlayBarGap: 8
    readonly property int inspectorFloatingBarInset: 24
    readonly property int inspectorRadius: 26
    readonly property int inspectorHeaderPadding: 14
    readonly property int inspectorHeaderPaddingBottom: 12
    readonly property int inspectorHeaderSpacing: 11
    readonly property int inspectorHeaderIconSize: 34
    readonly property int inspectorHeaderIconRadius: 9
    readonly property int inspectorHeaderGlyphSize: 15
    readonly property int inspectorCloseDiameter: 24
    readonly property int inspectorCloseGlyphSize: 11
    readonly property int inspectorTabBarInset: 12
    readonly property int inspectorTabBarPaddingBottom: 10
    readonly property int readerSidePanelRadius: 20
    readonly property real readerSidePanelStrokeWidth: 0.7
    readonly property color readerSidePanelStroke: dark ? "#29FFFFFF" : "#1A000000"
    readonly property int underlineTabSpacing: 7
    readonly property int underlineTabPaddingTop: 4
    readonly property int underlineHeight: 2
    readonly property real underlineDividerOpacity: 0.6
    // Book summary cover.
    readonly property int summaryCoverWidth: 46
    readonly property int summaryCoverHeight: 66
    readonly property int summaryCoverRadius: 6
    readonly property int summarySpacing: 6
    readonly property int summaryPaddingBottom: 14
    readonly property color coverPlaceholder: dark ? "#2EFFFFFF" : "#2E000000"
    readonly property int progressTrackHeight: 4
    // Reader statistics and dashboard cards. Type comes from the shared text roles.
    readonly property int dashboardMargin: spacingXl
    readonly property int dashboardCardSpacing: spacingLg
    readonly property int dashboardCardPadding: spacingLg
    readonly property int dashboardCardContentSpacing: spacingMd
    readonly property int dashboardTileSpacing: spacingSm
    readonly property int dashboardHeaderSpacing: rowSubtitleSpacing
    readonly property int metricTileRadius: spacingMd
    readonly property int metricTilePadding: spacingMd
    readonly property color metricTileBackground: inspectorChipBackground
    readonly property int statisticsSectionSpacing: 20
    readonly property int statisticsGroupSpacing: 8
    readonly property int statisticsHistorySpacing: 6
    readonly property int heroCardRadius: 16
    readonly property int heroCardPadding: 16
    readonly property int heroCardSpacing: 10
    readonly property real heroCardActiveOpacity: 0.12
    readonly property real heroCardIdleOpacity: 0.06
    readonly property int statusDotSize: 7
    readonly property real statusDotRadius: 3.5
    readonly property int statusDotSpacing: 6
    readonly property font heroCountFont: Qt.font({ pixelSize: 40, weight: weightBold })
    readonly property int metricSpacing: 1
    readonly property int metricDividerHeight: 28
    readonly property int metricLeading: 14
    readonly property int tableColumnSpacing: 12
    readonly property int tableRowSpacing: 8
    // The reader's bottom controls and info lines.
    readonly property int readerToolDiameter: 34
    readonly property int readerToolGlyph: 16
    readonly property int readerToolSpacing: 8
    readonly property int readerToolGroupPadding: 6
    readonly property int readerToolInsetTrailing: 32
    readonly property int readerToolInsetBottom: 18
    readonly property int readerInfoLineSpacing: 2
    // The reader's top title and progress capsule.
    readonly property int readerInfoCapsulePaddingHorizontal: 16
    readonly property int readerInfoCapsulePaddingVertical: 6
    // Both sides' paddings, which the capsule adds around its lines.
    readonly property int readerInfoCapsulePaddingsHorizontal: 2 * readerInfoCapsulePaddingHorizontal
    readonly property int readerInfoCapsulePaddingsVertical: 2 * readerInfoCapsulePaddingVertical
    readonly property int pickerPaddingHorizontal: 14
    readonly property int pickerGlyphSize: 12
    readonly property int pickerMinimumWidth: 96
    readonly property int buttonPaddingHorizontal: 16
    readonly property int buttonRowMinHeight: 48
    readonly property int compactButtonRowMinHeight: 36
    readonly property real buttonDisabledOpacity: 0.58
    readonly property real buttonPressedScale: 0.97

    // The toggle row's switch at the regular and small control sizes.
    readonly property int switchWidth: 34
    readonly property int switchHeight: 20
    readonly property int smallSwitchWidth: 28
    readonly property int smallSwitchHeight: 16
    readonly property int switchKnobInset: 2

    readonly property int segmentMinimumWidth: 76
    readonly property int segmentPaddingHorizontal: 10
    readonly property int segmentPaddingVertical: 4
    readonly property int segmentTrackPadding: 2
    readonly property int segmentDividerHeight: 16
    readonly property real segmentDividerOpacity: 0.42

    // The value stepper and colour well; the checkerboard shows translucency.
    readonly property int stepperWidth: 20
    readonly property int stepperGlyphSize: 10
    readonly property int colorWellWidth: 44
    readonly property int colorWellHeight: 24
    readonly property int colorWellRadius: 6
    readonly property int checkerboardCell: 6
    readonly property color checkerboardLight: "#FFFFFF"
    readonly property color checkerboardDark: "#C8C8C8"

    // Reader lists.
    readonly property int readerListInset: 10
    readonly property int readerListBottomInset: 14
    readonly property int readerListSpacing: 2
    readonly property int readerListDetailSpacing: 3
    readonly property int readerListRadius: 9
    readonly property int readerListRowPadding: 7
    readonly property int readerInspectorFormInset: 18
    readonly property int readerInspectorTimeSpacing: 2
    readonly property int readerChapterMarkerHeight: 17
    readonly property int readerChapterMarkerGlyph: 11
    readonly property int audiobookCoverSize: 64
    readonly property int audiobookCoverRadius: 10
    readonly property int audiobookCoverGlyphSize: 22
    readonly property color audiobookCoverBackground: Qt.alpha(textSecondary, 0.10)
    readonly property int audiobookTransportDiameter: 34
    readonly property int audiobookTransportSpacing: 10
    readonly property int audiobookSkipGlyphSize: 14
    readonly property int audiobookCueGlyphSize: 13
    readonly property int audiobookPlayDiameter: 48
    readonly property int audiobookPlayGlyphSize: 20
    readonly property int readerChapterIndent: 14
    readonly property int readerHighlightWidth: 3
    // The marker colours by a highlight's stored name; the chapter paints the
    // same ones, more faintly (highlight_colors in reader_css.cpp).
    readonly property var readerHighlightColors: ({
        yellow: "#EFD138",
        green: "#98DC81",
        blue: "#95B9FF",
        pink: "#FF9BB4",
        purple: "#C5AFFB"
    })
    readonly property color readerRowSelected: Qt.alpha(accent, 0.18)
    readonly property color readerRowSelectedPress: Qt.alpha(accent, 0.26)
    readonly property color readerSearchMatch: Qt.alpha(accent, 0.22)
    readonly property color videoSearchMatch: Qt.alpha(accent, 0.3)

    // Reader gallery.
    readonly property int galleryInset: 30
    readonly property int galleryHeaderTopInset: 20
    readonly property int gallerySectionSpacing: 18
    readonly property int galleryColumnMinimum: 250
    readonly property int galleryThumbnailMinHeight: 140
    readonly property int galleryThumbnailMaxHeight: 360
    readonly property int galleryThumbnailRadius: 10
    readonly property int galleryThumbnailCueDiameter: 48
    readonly property int galleryThumbnailCueGlyph: 22
    readonly property int galleryPreviewCueDiameter: 62
    readonly property int galleryPreviewCueGlyph: 30
    readonly property int galleryPreviewCloseDiameter: 38
    readonly property int galleryPreviewCloseGlyph: 15
    readonly property int galleryNavigationInset: 32
    readonly property int galleryNavigationDiameter: 44
    readonly property int galleryNavigationGlyph: 17
    readonly property color galleryThumbnailBackground: Qt.alpha(textSecondary, 0.1)

    // WCAG relative luminance of an sRGB colour.
    function luminance(colour) {
        function linear(channel) {
            return channel <= 0.04045 ? channel / 12.92 : Math.pow((channel + 0.055) / 1.055, 2.4)
        }
        return 0.2126 * linear(colour.r) + 0.7152 * linear(colour.g) + 0.0722 * linear(colour.b)
    }
}
