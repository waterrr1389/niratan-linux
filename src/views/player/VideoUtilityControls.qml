// SPDX-License-Identifier: GPL-3.0-or-later
//
// The bar's tool cluster; `density` decides which buttons show.
pragma ComponentBehavior: Bound

import QtQuick
import Niratan

Item {
    id: utility

    objectName: "videoUtilityControls"

    // "full", "condensed" or "minimal".
    property string density: "full"
    property bool studyOpen: false
    property bool canMine: false
    property bool isFullScreen: false
    property bool inspectorOpen: false
    property bool gapFastForwardEnabled: false
    property bool canSaveScreenshot: false
    property bool secondarySubtitleSelected: false
    property bool secondarySubtitleVisible: true

    implicitWidth: row.implicitWidth
    implicitHeight: row.implicitHeight

    signal toggleStudyRequested()
    signal openVideoRequested()
    signal mineSubtitleRequested()
    signal toggleInspectorRequested()
    signal toggleFullScreenRequested()
    signal toggleGapFastForwardRequested()
    signal saveScreenshotRequested()
    signal toggleSecondarySubtitlesRequested()

    component UtilityButton: ChromeButton {
        diameter: Theme.chromeToolDiameter
    }

    Row {
        id: row

        spacing: Theme.chromeToolSpacing

        UtilityButton {
            objectName: "gapFastForwardButton"
            tip: qsTr("Fast-forward Subtitle Gaps")
            symbol: "forward.fill"
            active: utility.gapFastForwardEnabled
            visible: utility.density === "full"
            onClicked: utility.toggleGapFastForwardRequested()
        }

        UtilityButton {
            objectName: "secondarySubtitlesButton"
            tip: qsTr("Show Secondary Subtitles")
            symbol: "character.book.closed.ja"
            active: utility.secondarySubtitleVisible
            visible: utility.secondarySubtitleSelected && utility.density !== "minimal"
            onClicked: utility.toggleSecondarySubtitlesRequested()
        }

        UtilityButton {
            objectName: "miningHistoryButton"
            tip: qsTr("Mining History")
            symbol: "clock.arrow.circlepath"
            active: utility.studyOpen
            visible: utility.density === "full"
            onClicked: utility.toggleStudyRequested()
        }

        UtilityButton {
            objectName: "openVideoButton"
            tip: qsTr("Open Video")
            symbol: "film"
            visible: utility.density !== "minimal"
            onClicked: utility.openVideoRequested()
        }

        UtilityButton {
            objectName: "mineSubtitleButton"
            tip: qsTr("Mine Current Subtitle")
            symbol: "tray.and.arrow.down"
            visible: utility.density === "full"
            enabled: utility.canMine
            onClicked: utility.mineSubtitleRequested()
        }

        UtilityButton {
            objectName: "inspectorButton"
            tip: qsTr("Inspector")
            symbol: "sidebar.trailing"
            glyphName: "inspectorGlyph"
            active: utility.inspectorOpen
            visible: utility.density !== "minimal"
            onClicked: utility.toggleInspectorRequested()
        }

        UtilityButton {
            objectName: "screenshotButton"
            tip: qsTr("Save Clean Screenshot")
            symbol: "camera"
            enabled: utility.canSaveScreenshot
            onClicked: utility.saveScreenshotRequested()
        }

        UtilityButton {
            objectName: "fullScreenButton"
            tip: qsTr("Toggle Full Screen")
            symbol: utility.isFullScreen ? "arrows-in" : "arrows-out"
            glyphName: "fullScreenIcon"
            onClicked: utility.toggleFullScreenRequested()
        }
    }
}
