// SPDX-License-Identifier: GPL-3.0-or-later
//
// The SubDL account that Find Subtitles Online searches with.

import QtQuick
import Niratan

PanelScaffold {
    objectName: "settings-subdl"

    SubdlAccountViewModel {
        id: subdlAccount
    }

    ApiKeySection {
        account: subdlAccount
        namePrefix: "subdl"
        connectHint: qsTr("SubDL has English subtitles. Sign up there for free and create a key on your <a href=\"%1\">API page</a>. A free key allows 50 downloads a day.").arg(subdlAccount.accountUrl)
        connectedHint: qsTr("With an English profile, open a video and choose Find Subtitles Online in the Subtitles tab. A search sends the video's file name to SubDL, without its folder. Subtitles are saved next to the video.")
        connectedDetail: subdlAccount.downloadsLeft < 0 ? "" : qsTr("%1 downloads left today").arg(subdlAccount.downloadsLeft)
    }
}
