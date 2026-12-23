// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Jiten account Words to Learn First reads.

import QtQuick
import Niratan

PanelScaffold {
    objectName: "settings-jiten"

    JitenAccountViewModel {
        id: jitenAccount
    }

    ApiKeySection {
        account: jitenAccount
        namePrefix: "jiten"
        placeholderText: "ak_…"
        connectHint: qsTr("Create a key in your <a href=\"https://jiten.moe/settings\">Jiten settings</a>, under Advanced.")
        connectedHint: qsTr("Right-click a video or a book to see its Words to Learn First.")
        connectedDetail: jitenAccount.knownWords < 0 ? "" : qsTr("%1 words known or learning").arg(jitenAccount.knownWords.toLocaleString(Qt.locale(), "f", 0))
    }
}
