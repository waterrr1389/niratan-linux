// SPDX-License-Identifier: GPL-3.0-or-later
//
// The subtitle sites above a search (SubtitleTitleViewModel). It starts at the
// one for the active profile's language; choosing another one looks there for
// the same videos.

import QtQuick
import Niratan

Item {
    id: sites

    // A SubtitleTitleViewModel, or a stand-in with its properties.
    required property var search

    implicitHeight: visible ? picker.implicitHeight + Theme.spacingMd : 0

    SegmentedPicker {
        id: picker

        objectName: "subtitleSites"
        anchors.horizontalCenter: parent.horizontalCenter
        y: Theme.spacingXs
        width: parent.width - 2 * Theme.formPaddingHorizontal
        fillsWidth: true
        model: sites.search.sites
        currentIndex: sites.search.siteIndex
        Accessible.name: qsTr("Subtitle Site")
        onActivated: index => sites.search.chooseSite(index)
    }
}
