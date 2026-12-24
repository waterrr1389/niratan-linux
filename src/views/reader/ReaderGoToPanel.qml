// SPDX-License-Identifier: GPL-3.0-or-later
//
// A chapter, search result or highlight row closes the panel through
// jumpRequested; deleting a highlight keeps it open. The panel is made anew for
// every visit, so its page holds the tab and the search it reopens on.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

ColumnLayout {
    id: panel

    signal closeRequested()
    signal tabActivated(int index)
    signal querySubmitted(string query)

    required property int selectedTab
    required property string query

    spacing: 0

    PanelHeader {
        Layout.fillWidth: true
        title: qsTr("Go to")
        onCloseRequested: panel.closeRequested()
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: Theme.panelHeaderPaddingHorizontal
        Layout.rightMargin: Theme.panelHeaderPaddingHorizontal
        Layout.bottomMargin: Theme.summaryPaddingBottom
        spacing: Theme.spacingMd

        ContinuousRectangle {
            objectName: "goToCover"
            Layout.alignment: Qt.AlignTop
            implicitWidth: Theme.summaryCoverWidth
            implicitHeight: Theme.summaryCoverHeight
            radius: Theme.summaryCoverRadius
            color: Theme.coverPlaceholder

            RoundedImage {
                anchors.fill: parent
                source: ReaderViewModel.coverSource
                fillMode: Image.PreserveAspectCrop
                radius: Theme.summaryCoverRadius
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            spacing: Theme.summarySpacing

            StyledLabel {
                objectName: "goToTitle"
                Layout.fillWidth: true
                text: ReaderViewModel.title
                textStyle: Theme.headlineFont
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            ProgressTrack {
                Layout.fillWidth: true
                value: ReaderViewModel.progress
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSm

                StyledLabel {
                    objectName: "goToPosition"
                    Layout.fillWidth: true
                    text: ReaderViewModel.positionText
                    textStyle: Theme.captionFont
                    secondary: true
                    monospacedDigits: true
                    elide: Text.ElideRight
                }

                FormButton {
                    objectName: "goToJumpButton"
                    text: qsTr("Jump to")
                    glyph: "arrow.right.to.line"
                    small: true
                    onClicked: {
                        jumpDialog.fieldText = "";
                        jumpDialog.open();
                    }
                }
            }
        }
    }

    UnderlineTabBar {
        id: tabs
        Layout.fillWidth: true
        Layout.bottomMargin: Theme.inspectorTabBarPaddingBottom
        tabs: [
            { text: qsTr("Search"), icon: "magnifyingglass" },
            { text: qsTr("Chapters"), icon: "list.bullet" },
            { text: qsTr("Highlights"), icon: "highlighter" }
        ]
        currentIndex: panel.selectedTab
        onTabActivated: index => {
            panel.tabActivated(index);
        }
    }

    StackLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        currentIndex: panel.selectedTab

        ReaderGoToSearchTab {
            submittedQuery: panel.query
            onQuerySubmitted: query => panel.querySubmitted(query)
            onJumpRequested: panel.closeRequested()
        }

        ReaderGoToChaptersTab {
            onJumpRequested: panel.closeRequested()
        }

        ReaderGoToHighlightsTab {
            onJumpRequested: panel.closeRequested()
        }
    }

    AlertDialog {
        id: jumpDialog
        objectName: "goToJumpDialog"
        title: qsTr("Jump to")
        message: ReaderViewModel.positionText
        acceptText: qsTr("Go")
        rejectText: qsTr("Cancel")
        hasField: true
        fieldName: "goToJumpField"
        fieldPlaceholder: ReaderViewModel.englishContent
                          ? qsTr("Word count") : qsTr("Character count")

        onAboutToShow: jumpDialog.fieldText = ""
        submit: text => {
            if (ReaderViewModel.jumpToDisplayCount(text))
                return ""
            return ReaderViewModel.englishContent
                ? qsTr("Please enter a valid word count.")
                : qsTr("Please enter a valid character count.")
        }
        onAccepted: panel.closeRequested()
    }
}
