// SPDX-License-Identifier: GPL-3.0-or-later
//
// A short message at the bottom of its parent that goes by itself and never
// takes the keyboard. show(message) states a result.
//
// For undo, bind `count` to what can still be brought back and give `describe`,
// which names that many deletions: each further one shows the notice afresh.
// `undoRequested` brings them all back; `expired` ends the chance, also when
// the notice is destroyed with its page.
import QtQuick
import QtQuick.Layouts
import Niratan

ContinuousRectangle {
    id: notice

    property int count: 0
    property var describe: null

    readonly property bool shown: hold.running
    // Kept through the fade.
    property string message

    signal undoRequested()
    signal expired()

    function show(message: string): void {
        notice.message = message
        hold.restart()
    }

    onCountChanged: {
        if (notice.count > 0)
            notice.show(notice.describe(notice.count))
        else
            hold.stop()
    }
    Component.onDestruction: {
        if (notice.count > 0)
            notice.expired()
    }

    anchors.horizontalCenter: parent.horizontalCenter
    anchors.bottom: parent.bottom
    anchors.bottomMargin: Theme.spacingLg
    z: 10
    width: Math.min(content.implicitWidth + 2 * Theme.spacingLg, parent.width - 2 * Theme.spacingMd)
    height: content.implicitHeight + 2 * Theme.spacingSm
    radius: Theme.cardRadius
    color: Theme.floatingBackground
    border.width: Theme.cardBorderWidth
    border.color: Theme.floatingStroke
    visible: notice.shown || reveal.progress > 0
    opacity: Math.min(1, reveal.progress)
    transform: RevealTranslate {
        id: reveal

        shown: notice.shown
        distance: Theme.playerPopoverRise
    }

    Timer {
        id: hold

        interval: 6000
        onTriggered: notice.expired()
    }

    InputShield {}

    RowLayout {
        id: content

        anchors.fill: parent
        anchors.leftMargin: Theme.spacingLg
        anchors.rightMargin: Theme.spacingLg
        spacing: Theme.spacingLg

        StyledLabel {
            Layout.fillWidth: true
            text: notice.message
            textFormat: Text.PlainText
            textStyle: Theme.calloutFont
            wrapMode: Text.Wrap
        }

        FormButton {
            objectName: "undoButton"
            visible: notice.describe !== null
            enabled: notice.shown
            small: true
            sizeToLabel: true
            text: qsTr("Undo")
            onClicked: notice.undoRequested()
        }
    }
}
