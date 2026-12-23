// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Jimaku account that Find Subtitles Online searches with.

import QtQuick
import Niratan

PanelScaffold {
    objectName: "settings-jimaku"

    JimakuAccountViewModel {
        id: jimakuAccount
    }

    ApiKeySection {
        account: jimakuAccount
        namePrefix: "jimaku"
        connectHint: qsTr("Jimaku is a free library of Japanese subtitles. Sign up there and create a key on your <a href=\"%1\">account page</a>.").arg(jimakuAccount.accountUrl)
        connectedHint: qsTr("Open a video, then choose Find Subtitles Online in the Subtitles tab. Subtitles are saved next to the video.")
    }
}
