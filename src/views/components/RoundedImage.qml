// SPDX-License-Identifier: GPL-3.0-or-later
//
// Cover the corners without a shader so the software backend works too.
// Keep the mask inside the image so it cannot square off a rounded parent.
import QtQuick
import Niratan

Item {
    id: rounded

    property alias source: image.source
    property alias fillMode: image.fillMode
    property alias sourceSize: image.sourceSize
    property alias status: image.status
    property real radius: 6
    property color maskColor: Theme.cardBackground

    Image {
        id: image

        anchors.fill: parent
        asynchronous: true
        smooth: true
        mipmap: true
    }

    ContinuousRectangle {
        anchors.fill: parent
        inverted: true
        radius: rounded.radius
        color: rounded.maskColor
    }
}
