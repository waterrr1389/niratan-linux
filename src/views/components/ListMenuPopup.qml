// SPDX-License-Identifier: GPL-3.0-or-later
//
// The menu of a MenuPicker over a long list, such as the installed font
// families. Rows are bound to the model only while the popup is open, so a
// closed picker holds no rows and an open one only those in view. activated is
// emitted when the user chooses a row with the mouse or with Return, Enter or
// Space; opening, scrolling, typing and dismissing choose nothing. Typed letters
// go to the first row that starts with them; among them a space is a letter too.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Templates as T
import Niratan
import NiratanStyle as Style

T.Popup {
    id: popup

    // A surface of its own, also when a glass panel opens it.
    Ground.glass: false

    property var model: []
    property int currentIndex: -1
    property real minimumWidth: 240

    // The rows exist from the opening until the exit ends.
    property bool filled: false

    // The row list, for tests that count the rows created.
    readonly property ListView listView: list

    signal activated(int index)

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)
    height: Math.min(implicitHeight,
                     (parent?.Window.window?.height ?? implicitHeight) - topMargin - bottomMargin)

    margins: 0
    padding: 5
    focus: true
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutside
    // As style/Menu.qml.
    modal: true
    T.Overlay.modal: Item {}

    function choose(index) {
        if (index < 0 || index >= list.count)
            return
        popup.close()
        popup.activated(index)
    }

    // The letters typed in one go.
    property string typed
    // From a key until the pointer moves: a row that scrolls under the resting
    // pointer does not become the current one.
    property bool keyed: false
    property point keyPointer

    function find(letters: string) {
        popup.typed += letters.toLocaleLowerCase()
        typingPause.restart()
        for (let index = 0; index < popup.model.length; ++index) {
            if (String(popup.model[index]).toLocaleLowerCase().startsWith(popup.typed)) {
                list.currentIndex = index
                list.positionViewAtIndex(index, ListView.Center)
                return
            }
        }
    }

    Timer {
        id: typingPause

        interval: 1000
        onTriggered: popup.typed = ""
    }

    // On the current row from the entrance's first frame.
    onAboutToShow: {
        popup.typed = ""
        popup.keyed = false
        popup.filled = true
        list.forceLayout()
        list.currentIndex = Math.max(0, popup.currentIndex)
        list.positionViewAtIndex(list.currentIndex, ListView.Center)
    }
    onOpened: list.forceActiveFocus()
    onClosed: popup.filled = false

    contentItem: ListView {
        id: list

        // Rows exist only in view, so the width cannot follow the widest
        // row as a Menu does; it follows the picker with a floor that fits
        // a typical family name.
        implicitWidth: Math.max(popup.minimumWidth, popup.parent?.width ?? 0)
        implicitHeight: contentHeight
        model: popup.filled ? popup.model : []
        clip: true
        cacheBuffer: 0
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: true
        highlightFollowsCurrentItem: false

        Keys.onReturnPressed: popup.choose(list.currentIndex)
        Keys.onEnterPressed: popup.choose(list.currentIndex)

        Keys.onPressed: event => {
            popup.keyed = true
            popup.keyPointer = pointer.point.scenePosition
            const command = event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)
            if (!command && /^[!-~\u00a1-\uffff]+$/.test(event.text)) {
                event.accepted = true
                popup.find(event.text)
            }
        }

        HoverHandler {
            id: pointer

            onPointChanged: {
                const place = pointer.point.scenePosition
                if (!popup.keyed || place == popup.keyPointer)
                    return
                popup.keyed = false
                const spot = list.contentItem.mapFromItem(null, place)
                const index = list.indexAt(spot.x, spot.y)
                if (index >= 0)
                    list.currentIndex = index
            }
        }

        ScrollBar.vertical: ScrollBar {}

        delegate: MenuItem {
            id: item

            required property int index
            required property var modelData

            width: ListView.view.width
            text: String(item.modelData)
            checked: item.index === popup.currentIndex
            highlighted: item.ListView.isCurrentItem
            focusPolicy: Qt.NoFocus
            leftPadding: Theme.spacingMd
            rightPadding: Theme.spacingMd + Theme.pickerGlyphSize + Theme.spacingSm
            onHoveredChanged: if (item.hovered && !popup.keyed) list.currentIndex = item.index
            onClicked: popup.choose(item.index)
            // The current row has the keyboard. Within a name being typed,
            // such as "Noto Sans", a space is a letter.
            Keys.onSpacePressed: {
                if (popup.typed === "")
                    popup.choose(item.index)
                else
                    popup.find(" ")
            }

            // Names from elsewhere, which the style's label would read as
            // markup and as shortcuts.
            contentItem: StyledLabel {
                text: item.text
                textFormat: Text.PlainText
                color: item.highlighted ? Theme.textOnAccent : Theme.textPrimary
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }

            indicator: PickerCheckmark {
                row: item
            }
        }
    }

    background: Style.FloatingBackground {
        implicitWidth: 180
        implicitHeight: 24
    }

    Style.MenuMotion {
        id: motion

        menu: popup
    }

    transformOrigin: motion.origin
    enter: motion.enter
    exit: motion.exit
}
