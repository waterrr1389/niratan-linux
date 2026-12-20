// SPDX-License-Identifier: GPL-3.0-or-later
//
// A book cover on a Home card, `width` wide at the shelf's cover aspect: the
// cover cropped into the shelf's rounded shape over the grey placeholder the
// shelf shows while a cover decodes or when a book has none. `surroundColor`
// is the card colour around it, which covers the image's corners.
import QtQuick
import Niratan

Item {
    id: cover

    property url source
    property color surroundColor: Theme.cardBackground

    implicitHeight: Math.round(width / Theme.bookCoverAspect)

    ContinuousRectangle {
        anchors.fill: parent
        radius: Theme.bookCoverRadius
        color: Theme.trackBackground
        visible: image.status !== Image.Ready
    }

    RoundedImage {
        id: image

        anchors.fill: parent
        radius: Theme.bookCoverRadius
        maskColor: cover.surroundColor
        source: cover.source
        fillMode: Image.PreserveAspectCrop
        sourceSize.width: 2 * width
        sourceSize.height: 2 * height
        visible: cover.source.toString().length > 0
    }
}
