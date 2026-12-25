// SPDX-License-Identifier: GPL-3.0-or-later
//
// A capsule pop-up button over a menu of strings. activated is emitted on a
// user choice only; the page writes currentIndex back. The menu holds no items
// until it is first opened, so a page full of pickers opens at once.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Templates as T
import Niratan

T.AbstractButton {
    id: picker

    // A click leaves the keyboard where it was, as on macOS (see the
    // style's Button.qml).
    focusPolicy: Qt.TabFocus

    property var model: []
    property int currentIndex: -1
    property real minimumWidth: Theme.pickerMinimumWidth
    // A placeholder is not a menu choice. An unavailable stored value can
    // also be shown here until the user chooses a replacement.
    property string placeholderText
    property bool constrainMenuHeight: false
    // A long model such as the font families opens a ListMenuPopup, which
    // creates rows only while open and only those in view, instead of a Menu
    // holding one item per entry from the start. Its height always fits the
    // window.
    property bool largeList: false

    readonly property Menu menu: popupMenu
    readonly property ListMenuPopup listMenu: listPopup

    signal activated(int index)

    // Set by the first opening.
    property bool menuFilled: false

    readonly property string currentText: currentIndex >= 0 && model && currentIndex < model.length
                                          ? String(model[currentIndex]) : placeholderText

    implicitWidth: Math.max(minimumWidth, currentLabel.implicitWidth + Theme.capsuleSpacing
                                          + Theme.pickerGlyphSize + leftPadding + rightPadding)
    implicitHeight: Theme.capsuleHeight
    leftPadding: Theme.pickerPaddingHorizontal
    rightPadding: Theme.pickerPaddingHorizontal

    Accessible.role: Accessible.ComboBox
    Accessible.name: currentText

    onClicked: {
        if (picker.largeList) {
            listPopup.open()
        } else {
            picker.menuFilled = true
            popupMenu.popup(picker, 0, picker.height + Theme.spacingXs)
        }
    }

    ListMenuPopup {
        id: listPopup

        y: picker.height + Theme.spacingXs
        model: picker.model
        currentIndex: picker.currentIndex
        onActivated: index => picker.activated(index)
    }

    background: ContinuousRectangle {
        radius: height / 2
        color: Theme.fills(Ground.glass).control
        border.width: Theme.hairlineWidth
        border.color: picker.visualFocus ? Theme.fills(Ground.glass).focusRing : Theme.fills(Ground.glass).controlStroke

        StateTint {
            button: picker
        }
    }

    // The text and glyph are centred together within the minimum width.
    contentItem: Item {
        id: content

        implicitHeight: currentLabel.implicitHeight

        Row {
            anchors.centerIn: parent
            spacing: Theme.capsuleSpacing

            StyledLabel {
                id: currentLabel

                width: Math.min(implicitWidth,
                                content.width - Theme.capsuleSpacing - Theme.pickerGlyphSize)
                anchors.verticalCenter: parent.verticalCenter
                text: picker.currentText
                textFormat: Text.PlainText
                weight: Theme.weightSemibold
                elide: Text.ElideRight
            }

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: "chevron.up.chevron.down"
                size: Theme.pickerGlyphSize
                color: Theme.textPrimary
            }
        }
    }

    Menu {
        id: popupMenu

        Binding {
            target: popupMenu
            property: "height"
            when: picker.constrainMenuHeight
            value: Math.min(popupMenu.implicitHeight,
                            (picker.Window.window?.height ?? popupMenu.implicitHeight)
                            - popupMenu.topMargin - popupMenu.bottomMargin)
        }

        Instantiator {
            active: picker.menuFilled
            model: picker.model

            delegate: MenuItem {
                id: item

                required property int index
                required property var modelData

                text: String(item.modelData)
                checked: item.index === picker.currentIndex
                leftPadding: Theme.spacingMd
                rightPadding: Theme.spacingMd + Theme.pickerGlyphSize + Theme.spacingSm
                // Closed first: a choice that changes the model rebuilds the
                // rows, and a menu whose chosen row is gone stays open.
                onTriggered: {
                    const chosen = item.index
                    popupMenu.dismiss()
                    picker.activated(chosen)
                }

                indicator: PickerCheckmark {
                    row: item
                }
            }

            onObjectAdded: (index, object) => popupMenu.insertItem(index, object)
            onObjectRemoved: (index, object) => popupMenu.removeItem(object)
        }
    }
}
