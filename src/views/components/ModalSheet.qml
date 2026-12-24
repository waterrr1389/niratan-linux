// SPDX-License-Identifier: GPL-3.0-or-later
//
// A titled sheet in the middle of its window that takes all input while it is
// open. Its content fills the area below the title and may scroll to the
// bottom edge.
//
// A click beside the sheet and Escape ask to go back; the page decides whether
// that closes the sheet. `overlay` holds what may reach beyond the sheet, such
// as a lookup card.
import QtQuick
import QtQuick.Controls
import Niratan
import NiratanStyle

Dialog {
    id: dialog

    property string subtitle
    default property alias sheetContent: body.data
    property alias overlay: overlayItem.data

    signal backRequested()
    // A click on the sheet itself, beside its controls.
    signal sheetClicked()

    parent: Overlay.overlay
    // The dialog covers the window and draws the sheet itself, so that the
    // overlay can reach beyond the sheet and still take input.
    width: parent?.width ?? 0
    height: parent?.height ?? 0
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.NoAutoClose
    background: null
    header: null
    footer: null

    contentItem: FocusScope {
        focus: true
        Keys.onEscapePressed: dialog.backRequested()

        InputShield {
            // A double click beside the sheet is no more than a click there.
            maximizes: false
            onClicked: dialog.backRequested()
        }

        Item {
            anchors.centerIn: parent
            width: Math.min(Theme.dialogWidth, dialog.width - 2 * Theme.spacingLg)
            height: Math.min(Theme.modalSheetHeight, dialog.height - 2 * Theme.spacingLg)

            FloatingBackground {
                anchors.fill: parent
                radius: Theme.dialogRadius
                color: Theme.windowBackground
            }

            InputShield {
                onClicked: dialog.sheetClicked()
            }

            PanelHeader {
                id: sheetHeader

                title: dialog.title
                subtitle: dialog.subtitle
                onCloseRequested: dialog.close()
            }

            RoundedBody {
                id: body

                anchors.top: sheetHeader.bottom
                anchors.bottom: parent.bottom
                anchors.bottomMargin: clipInset
                radius: Theme.dialogRadius
                contentInset: Theme.formPaddingHorizontal
                anchors.left: parent.left
                anchors.right: parent.right
            }
        }

        Item {
            id: overlayItem

            anchors.fill: parent
        }
    }
}
