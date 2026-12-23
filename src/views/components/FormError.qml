// SPDX-License-Identifier: GPL-3.0-or-later
//
// Why a form's last change was not stored; gone while `text` is empty.
import QtQuick
import Niratan

StyledLabel {
    visible: text !== ""
    textStyle: Theme.footnoteFont
    wrapMode: Text.Wrap
    color: Theme.popupDanger
}
