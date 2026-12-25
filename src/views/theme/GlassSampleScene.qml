// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the glass sample in Settings lies over: light and dark, a hard edge,
// lines and text, the things glass has to cope with.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

Item {
    id: scene

    clip: true

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: "#7FB4E6" }
            GradientStop { position: 1; color: "#F6E3C0" }
        }
    }

    Rectangle {
        x: scene.width * 0.62
        y: scene.height * 0.12
        width: scene.height * 0.34
        height: width
        radius: width / 2
        color: "#F25C54"
    }

    Rectangle {
        width: scene.width * 0.36
        height: scene.height
        color: "#1E2438"

        Repeater {
            model: 5

            Rectangle {
                required property int index

                x: scene.width * (0.04 + 0.06 * index)
                y: scene.height * (0.2 + 0.13 * (index % 3))
                width: 8
                height: scene.height
                color: ["#FFD27A", "#5EC2FF", "#FF7BA8", "#FFF1C4", "#7BE0B0"][index]
            }
        }
    }

    StyledLabel {
        x: scene.width * 0.42
        y: scene.height * 0.56
        text: "吾輩は猫である。名前はまだ無い。"
        textStyle: Theme.headlineFont
        color: "#26222A"
    }
}
