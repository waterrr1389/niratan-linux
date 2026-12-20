// SPDX-License-Identifier: GPL-3.0-or-later
//
// A section's page with the Statistics page pushed over it and popped by its
// Back, as the Bookshelf's toolbar statistics overlay works: the section page
// is `initialItem`, pushStatistics() pushes StatisticsPage unless a
// transition is running, and the pushed page's Back pops it.
//
// Both sliding pages stay inside the detail pane during navigation. The Basic
// style's 400 ms default is twice the slowest motion token; push and pop take
// the panel pair instead, keeping the default's directions. The page beneath
// drifts only a share of the distance (shellStackParallax) and is dimmed by a
// scrim while covered.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan

StackView {
    id: stack

    // The window's toolbar insets, passed on to the Statistics page.
    property real toolbarInset: 0
    property real toolbarTrailingInset: 0

    function pushStatistics() {
        if (!stack.busy)
            stack.push(statisticsDetail)
    }

    clip: true

    readonly property int slide: (stack.mirrored ? -1 : 1) * stack.width
    readonly property real underSlide: stack.slide * Theme.shellStackParallax
    // How far the section page is covered by a pushed page, 0 to 1; the
    // transitions drive it and the page's scrim reads it.
    property real covered: 0

    pushEnter: Transition {
        XAnimator {
            from: stack.slide
            to: 0
            duration: Theme.motionSlow
            easing.type: Theme.easingEmphasis
        }
    }
    pushExit: Transition {
        XAnimator {
            from: 0
            to: -stack.underSlide
            duration: Theme.motionSlow
            easing.type: Theme.easingEmphasis
        }
        NumberAnimation {
            target: stack
            property: "covered"
            from: 0
            to: 1
            duration: Theme.motionSlow
            easing.type: Theme.easingEmphasis
        }
    }
    popEnter: Transition {
        XAnimator {
            from: -stack.underSlide
            to: 0
            duration: Theme.motionSlow
            easing.type: Theme.easingEmphasis
        }
        NumberAnimation {
            target: stack
            property: "covered"
            from: 1
            to: 0
            duration: Theme.motionSlow
            easing.type: Theme.easingEmphasis
        }
    }
    popExit: Transition {
        XAnimator {
            from: 0
            to: stack.slide
            duration: Theme.motionSlow
            easing.type: Theme.easingEmphasis
        }
    }

    // A stack back on the section page by any path leaves no dim behind.
    // The scrim lies over the section page, which the stack holds from its
    // creation.
    Component.onCompleted: scrim.parent = stack.initialItem as Item

    onBusyChanged: {
        if (!stack.busy && stack.depth === 1)
            stack.covered = 0
    }

    // The section page's dim while a page covers it: a shadow-coloured scrim
    // laid over that page alone, so it moves with it, stays beneath the
    // pushed page and takes no input.
    Rectangle {
        id: scrim

        anchors.fill: parent
        color: Theme.shadow
        opacity: stack.covered * Theme.shellStackDim
        visible: stack.covered > 0
    }

    Component {
        id: statisticsDetail

        StatisticsPage {
            toolbarInset: stack.toolbarInset
            toolbarTrailingInset: stack.toolbarTrailingInset
            onBackRequested: stack.pop()
        }
    }
}
