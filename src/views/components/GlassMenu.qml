// SPDX-License-Identifier: GPL-3.0-or-later
//
// A menu that opens over covers, a page or video, glass where the mode allows.
import QtQuick
import QtQuick.Controls
import Niratan
import NiratanStyle as Style

Menu {
    background: Style.FloatingBackground {
        implicitWidth: Theme.menuMinimumWidth
        implicitHeight: Theme.menuMinimumHeight
        overContent: true
    }
}
