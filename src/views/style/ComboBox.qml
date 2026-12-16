// SPDX-License-Identifier: GPL-3.0-or-later
//
// Pop-up button in the Niratan control style, after the macOS pop-up button
// and Mac Niratan's toolbar pickers (Pictures/video.png): a capsule like the
// push button with the current text and an up-down chevron, opening a menu
// that marks the current item.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Niratan

T.ComboBox {
    id: control

    // A click leaves the keyboard where it was, as on macOS (see Button.qml).
    focusPolicy: Qt.TabFocus

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)

    implicitContentWidthPolicy: T.ComboBox.WidestText
    padding: Theme.comboBoxPadding
    leftPadding: Theme.comboBoxLeadingPadding + (control.mirrored && indicator ? indicator.width + spacing : 0)
    rightPadding: Theme.comboBoxTrailingPadding + (!control.mirrored && indicator ? indicator.width + spacing : 0)
    spacing: Theme.comboBoxSpacing
    opacity: enabled ? 1 : Theme.disabledOpacity

    delegate: T.ItemDelegate {
        id: row

        required property var model
        required property int index

        width: ListView.view.width
        implicitHeight: Theme.comboBoxRowHeight
        leftPadding: Theme.comboBoxRowLeadingPadding
        rightPadding: Theme.comboBoxRowTrailingPadding
        text: row.model[control.textRole]
        font: control.font
        highlighted: control.highlightedIndex === row.index
        hoverEnabled: control.hoverEnabled

        contentItem: Text {
            text: row.text
            font: row.font
            color: row.highlighted ? Theme.textOnAccent : Theme.textPrimary
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }

        background: Rectangle {
            radius: Theme.comboBoxRowRadius
            color: row.highlighted ? Theme.accent : "transparent"

            Icon {
                x: 7
                anchors.verticalCenter: parent.verticalCenter
                size: Theme.comboBoxCheckmarkSize
                name: "checkmark"
                color: row.highlighted ? Theme.textOnAccent : Theme.textPrimary
                visible: control.currentIndex === row.index
            }
        }
    }

    indicator: Icon {
        x: control.mirrored ? control.padding + 6 : control.width - width - 10
        y: control.topPadding + (control.availableHeight - height) / 2
        size: Theme.comboBoxChevronSize
        name: "chevron.up.chevron.down"
        color: Theme.textSecondary
    }

    contentItem: T.TextField {
        text: control.editable ? control.editText : control.displayText
        enabled: control.editable
        autoScroll: control.editable
        readOnly: control.down
        inputMethodHints: control.inputMethodHints
        validator: control.validator
        selectByMouse: control.selectTextByMouse
        font: control.font
        color: Theme.textPrimary
        selectionColor: Theme.accent
        selectedTextColor: Theme.textOnAccent
        verticalAlignment: Text.AlignVCenter
    }

    background: Rectangle {
        implicitWidth: Theme.comboBoxMinimumWidth
        implicitHeight: Theme.controlHeight
        radius: height / 2
        visible: !control.flat || control.down || control.hovered
        color: control.editable ? Theme.fieldBackground : Theme.controlBackground
        border.width: control.visualFocus ? Theme.focusRingWidth : Theme.hairlineWidth
        border.color: control.visualFocus ? Theme.accent : Theme.controlStroke

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: control.down ? Theme.pressTint
                                : control.hovered && !control.editable ? Theme.hoverTint
                                                                       : "transparent"
        }
    }

    popup: T.Popup {
        y: control.height + 4
        // As wide as the widest item, as a macOS pop-up menu is; the margins
        // keep a long or wide list inside the window.
        width: Math.max(control.width,
                        control.implicitContentWidth + Theme.comboBoxRowLeadingPadding
                        + Theme.comboBoxRowTrailingPadding + leftPadding + rightPadding)
        height: contentItem.implicitHeight + topPadding + bottomPadding
        margins: Theme.comboBoxPopupMargins
        padding: Theme.comboBoxPopupPadding
        font: control.font

        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.delegateModel
            currentIndex: control.highlightedIndex
            highlightMoveDuration: 0

            T.ScrollBar.vertical: ScrollBar {}
        }

        background: FloatingBackground {}
    }
}
