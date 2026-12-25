// SPDX-License-Identifier: GPL-3.0-or-later
//
// Covers the whole reader above the side panels. An image at or before the
// reading position is read; an unread one stays blurred until revealed. Escape
// dismisses the preview first, then the gallery, and browsing never moves the
// chapter.
//
// The images scroll up to the window's top edge, title and headings with them;
// only Close and the window buttons stay, floating over what passes beneath.
//
// Motion: thumbnails in view rise in staggered when the gallery opens with its
// images or they finish loading; those created by scrolling stay at rest. A
// preview zooms from its thumbnail (FLIP) and back into the thumbnail of the image
// it shows, or fades in place when that one is out of view.

import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts
import Niratan

pragma ComponentBehavior: Bound

Item {
    id: gallery

    objectName: "readerGallery"

    property bool opened: false
    // Extra room above the title and both Close buttons, for the window
    // buttons over the top trailing corner.
    property real topInset: 0
    property int previewIndex: -1
    // The image the preview draws: previewIndex, kept while it closes.
    property int shownIndex: -1
    // Where the preview's picture starts and ends its zoom, in the preview
    // image's coordinates; null fades it in place.
    property var zoomFrom: null
    // The zoom waits for the preview's picture to be ready.
    property bool zoomArmed: false
    // The preview's zoom and backdrop, each owned by its spring.
    property real zoom
    property real backdrop
    // The thumbnails' entrance waits for the frame that lays them out.
    property bool entrancePending: false
    // The image whose thumbnail Tab waits for, or -1.
    property int awaitedIndex: -1
    property var revealed: ({})
    // What the buttons over the gallery lie on: all of it but the preview's own
    // controls, opaque from the start.
    readonly property Item surface: scene

    signal closeRequested()

    readonly property var images: ReaderViewModel.galleryImages
    readonly property int imageCount: images.length

    visible: opened || reveal.progress > 0
    enabled: opened
    opacity: Math.min(1, reveal.progress)
    transform: RevealTranslate {
        id: reveal

        shown: gallery.opened
    }
    focus: true
    z: 100

    Spring on zoom {
        id: zoomSpring
        to: gallery.previewIndex >= 0 && gallery.zoomArmed ? 1 : 0
        preset: Spring.Smooth
    }

    Spring on backdrop {
        id: backdropSpring
        to: gallery.previewIndex >= 0 ? 1 : 0
        preset: Spring.Smooth
    }

    function childOf(item, type) {
        for (const child of item.children) {
            if (child instanceof type)
                return child;
        }
        return null;
    }

    // Calls visit(thumbnail) for every laid-out thumbnail, in model order.
    function forEachThumbnail(visit) {
        for (let s = 0; s < sections.count; ++s) {
            const section = sections.itemAtIndex(s);
            const grid = section ? gallery.childOf(section, GridView) : null;
            for (let i = 0; grid && i < grid.count; ++i) {
                const thumbnail = grid.itemAtIndex(i);
                if (thumbnail)
                    visit(thumbnail);
            }
        }
    }

    function inView(item) {
        const rect = item.mapToItem(sections, 0, 0, item.width, item.height);
        return rect.y + rect.height > 0 && rect.y < sections.height;
    }

    function playEntrance() {
        gallery.entrancePending = false;
        let order = 0;
        gallery.forEachThumbnail(thumbnail => {
            if (gallery.inView(thumbnail))
                gallery.childOf(thumbnail, GridEntrance).play(order++);
        });
    }

    // The image's thumbnail, or null when its section is not laid out.
    function thumbnailAt(index) {
        let found = null;
        gallery.forEachThumbnail(thumbnail => {
            if (thumbnail.modelData.index === index)
                found = thumbnail;
        });
        return found;
    }

    // The painted picture of the image's thumbnail, in the preview image's
    // coordinates, or null when that thumbnail is not in view.
    function thumbnailPicture(index) {
        const thumbnail = gallery.thumbnailAt(index);
        const found = thumbnail && gallery.inView(thumbnail) ? thumbnail.picture : null;
        if (!found || found.paintedWidth <= 0)
            return null;
        return found.mapToItem(previewImage, (found.width - found.paintedWidth) / 2,
                               (found.height - found.paintedHeight) / 2,
                               found.paintedWidth, found.paintedHeight);
    }

    // Moves the keyboard round the gallery's own controls, never to the page
    // beneath: Close and the thumbnails, or the preview's buttons.
    function moveFocus(step) {
        const focused = gallery.Window.activeFocusItem;
        gallery.awaitedIndex = -1;
        if (gallery.previewIndex >= 0) {
            const buttons = [previewClose, previousButton, nextButton].filter(b => b.enabled);
            const at = buttons.indexOf(focused);
            const next = at < 0 ? (step > 0 ? 0 : buttons.length - 1)
                                : (at + step + buttons.length) % buttons.length;
            buttons[next].forceActiveFocus(Qt.TabFocusReason);
            return;
        }
        // Close stands before image 0.
        const last = sections.visible ? gallery.imageCount - 1 : -1;
        let at = focused === header.closeButton ? -1 : step > 0 ? -2 : last + 1;
        gallery.forEachThumbnail(thumbnail => {
            if (thumbnail === focused)
                at = thumbnail.modelData.index;
        });
        const target = at + step > last ? -1 : at + step < -1 ? last : at + step;
        if (target < 0)
            header.closeButton.forceActiveFocus(Qt.TabFocusReason);
        else
            gallery.focusThumbnail(target);
    }

    // A section that is not laid out yet is brought into view, and its
    // thumbnail takes the keyboard in the frame that lays it out.
    function focusThumbnail(index) {
        const thumbnail = gallery.thumbnailAt(index);
        gallery.awaitedIndex = thumbnail ? -1 : index;
        if (!thumbnail) {
            sections.positionViewAtIndex(sections.model.findIndex(
                group => group.images.some(image => image.index === index)), ListView.Contain);
            return;
        }
        thumbnail.forceActiveFocus(Qt.TabFocusReason);
        const top = thumbnail.mapToItem(sections, 0, 0).y;
        const below = top + thumbnail.height + Theme.galleryInset - sections.height;
        // Clear of the window buttons above.
        const above = top - header.y;
        if (above < 0)
            sections.contentY = Math.max(sections.originY, sections.contentY + above);
        else if (below > 0)
            sections.contentY += Math.min(below, above);
    }

    function isRevealed(path) {
        return gallery.revealed[path] === true;
    }

    function isUnread(image) {
        return image && image.isRead === false && !gallery.isRevealed(image.path);
    }

    function showPreview(index) {
        if (index < 0 || index >= gallery.imageCount)
            return;
        gallery.awaitedIndex = -1;
        // An opening preview zooms from the thumbnail; a closing one turns
        // around from where it is; Previous and Next keep the zoom at rest.
        if (gallery.previewIndex < 0 && gallery.zoom === 0) {
            gallery.zoomArmed = false;
            gallery.zoomFrom = gallery.thumbnailPicture(index);
        }
        gallery.previewIndex = index;
        gallery.shownIndex = index;
        gallery.armZoom();
        preview.forceActiveFocus();
    }

    function armZoom() {
        if (gallery.previewIndex >= 0 && previewImage.status === Image.Ready)
            gallery.zoomArmed = true;
    }

    function closePreview() {
        if (gallery.previewIndex >= 0)
            gallery.zoomFrom = gallery.thumbnailPicture(gallery.shownIndex);
        gallery.previewIndex = -1;
        gallery.forceActiveFocus();
    }

    function revealCurrent() {
        if (gallery.previewIndex < 0 || gallery.previewIndex >= gallery.imageCount)
            return;
        const path = gallery.images[gallery.previewIndex].path;
        const updated = Object.assign({}, gallery.revealed);
        updated[path] = true;
        gallery.revealed = updated;
    }

    function handleEscape() {
        if (gallery.previewIndex >= 0)
            closePreview();
        else
            closeRequested();
    }

    onOpenedChanged: {
        awaitedIndex = -1;
        if (opened) {
            previewIndex = -1;
            shownIndex = -1;
            zoomSpring.snap();
            backdropSpring.snap();
            revealed = ({});
            entrancePending = imageCount > 0 && !ReaderViewModel.galleryLoading;
            forceActiveFocus();
        }
    }

    Connections {
        target: ReaderViewModel

        function onGalleryLoadingChanged() {
            if (gallery.opened && !ReaderViewModel.galleryLoading && gallery.imageCount > 0)
                gallery.entrancePending = true;
        }
    }

    // afterAnimating comes after the frame's polish, which lays out the
    // thumbnails, and before that frame is drawn (as in GridEntranceCue).
    Connections {
        target: gallery.Window.window
        enabled: gallery.entrancePending || gallery.awaitedIndex >= 0

        function onAfterAnimating() {
            if (gallery.entrancePending)
                gallery.playEntrance();
            if (gallery.awaitedIndex >= 0 && gallery.thumbnailAt(gallery.awaitedIndex))
                gallery.focusThumbnail(gallery.awaitedIndex);
        }
    }

    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Escape) {
            gallery.handleEscape();
            event.accepted = true;
        } else if (gallery.previewIndex >= 0 && event.modifiers === Qt.NoModifier) {
            if (event.key === Qt.Key_Left) {
                preview.navigate(-1);
                event.accepted = true;
            } else if (event.key === Qt.Key_Right) {
                preview.navigate(1);
                event.accepted = true;
            }
        }
    }

    // The Gallery covers the reader: its content takes input first, and the
    // clicks, hover and wheel it does not use stop here instead of reaching
    // the tool buttons and the chapter beneath.
    InputShield {}

    // Beneath the images, which take their own clicks.
    TitleBarArea {
        width: gallery.width
        height: Theme.windowTitleBarHeight
    }

    Shortcut {
        sequence: "Tab"
        enabled: gallery.opened
        onActivated: gallery.moveFocus(1)
    }

    Shortcut {
        sequence: "Shift+Tab"
        enabled: gallery.opened
        onActivated: gallery.moveFocus(-1)
    }

    Item {
        id: scene

        anchors.fill: parent

        PanelHeader {
            id: header

            z: 1
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.topMargin: Theme.galleryHeaderTopInset + gallery.topInset
            anchors.leftMargin: Theme.spacingMd
            anchors.rightMargin: Theme.spacingMd
            backdrop: pictures
            title: qsTr("Gallery")
            subtitle: gallery.imageCount > 0
                      ? qsTr("%1 images").arg(gallery.imageCount) : ""
            titlesScrolled: sections.visible && sections.headerItem
                            ? sections.contentY - sections.headerItem.y : 0
            onCloseRequested: gallery.closeRequested()
        }

        // What passes beneath Close.
        Item {
            id: pictures

            anchors.fill: parent

            Rectangle {
                anchors.fill: parent
                color: ReaderViewModel.hasBook ? ReaderViewModel.pageBackground
                                               : Theme.windowBackground
            }

            Item {
                anchors.fill: parent
                anchors.topMargin: header.y + header.height

                ListStatus {
                    horizontalInset: Theme.galleryInset
                    busy: ReaderViewModel.galleryLoading
                    visible: busy || gallery.imageCount === 0
                    text: busy ? "" : qsTr("No Images")
                    symbol: "photo.on.rectangle"
                }
            }

            InspectorList {
                id: sections
                anchors.fill: parent
                anchors.leftMargin: Theme.galleryInset
                anchors.rightMargin: Theme.galleryInset
                bottomMargin: Theme.galleryInset
                enabled: gallery.previewIndex < 0
                spacing: Theme.gallerySectionSpacing
                visible: !ReaderViewModel.galleryLoading && gallery.imageCount > 0
                model: {
                    const groups = [];
                    const images = gallery.images;
                    for (let i = 0; i < images.length; ++i) {
                        const title = images[i].chapter || qsTr("Untitled Chapter");
                        let group = groups.length > 0 ? groups[groups.length - 1] : null;
                        if (!group || group.chapterIndex !== images[i].chapterIndex) {
                            group = { title: title, chapterIndex: images[i].chapterIndex,
                                      images: [] };
                            groups.push(group);
                        }
                        group.images.push({ image: images[i], index: i });
                    }
                    return groups;
                }
                // The title's room, which scrolls away with it.
                header: Item {
                    height: header.y + header.height
                    // The count, or full screen, changes it; a view at its top
                    // stays there.
                    property real heightBefore: 0
                    onHeightChanged: {
                        if (sections.contentY <= -heightBefore)
                            Qt.callLater(sections.positionViewAtBeginning);
                        heightBefore = height;
                    }
                }
                // Clear of the buttons in the corner.
                ScrollBar.vertical.topPadding: Theme.scrollBarPadding + header.y + header.height

                delegate: ColumnLayout {
                    id: chapterSection
                    required property var modelData
                    width: ListView.view.width
                    spacing: Theme.spacingLg

                    ListSectionHeader {
                        Layout.fillWidth: true
                        title: chapterSection.modelData.title
                        countText: String(chapterSection.modelData.images.length)
                    }

                    GridView {
                        id: grid
                        Layout.fillWidth: true
                        readonly property int columns: Math.max(1,
                            Math.floor((width + gap) / (Theme.galleryColumnMinimum + gap)))
                        readonly property real gap: Theme.spacingLg
                        Layout.preferredHeight: Math.ceil(
                            count / columns) * cellHeight
                        cellWidth: (width - (columns - 1) * gap) / columns
                        cellHeight: Math.max(Theme.galleryThumbnailMinHeight,
                                             Math.min(Theme.galleryThumbnailMaxHeight, cellWidth * 0.75))
                        interactive: false
                        boundsBehavior: Flickable.StopAtBounds
                        model: chapterSection.modelData.images

                        delegate: Item {
                            id: thumbnail
                            required property var modelData
                            width: grid.cellWidth - grid.gap
                            height: grid.cellHeight - grid.gap
                            objectName: "galleryThumbnail"
                            readonly property Image picture: thumbnailImage
                            opacity: Math.min(1, entrance.progress)
                            transform: Translate { y: entrance.offsetY }
                            activeFocusOnTab: true
                            Accessible.role: Accessible.Button
                            Accessible.name: gallery.isUnread(thumbnail.modelData.image)
                                             ? qsTr("Unread Image")
                                             : thumbnail.modelData.image.path.split("/").pop()
                            Accessible.onPressAction: gallery.showPreview(
                                                          thumbnail.modelData.index)
                            Keys.onReturnPressed: gallery.showPreview(
                                                      thumbnail.modelData.index)
                            Keys.onSpacePressed: gallery.showPreview(
                                                     thumbnail.modelData.index)

                            ContinuousRectangle {
                                anchors.fill: parent
                                radius: Theme.galleryThumbnailRadius
                                color: Theme.galleryThumbnailBackground
                                clip: true

                                Image {
                                    id: thumbnailImage
                                    readonly property bool unread:
                                        gallery.isUnread(thumbnail.modelData.image)
                                    readonly property bool shaderBlur:
                                        GraphicsInfo.api !== GraphicsInfo.Software
                                    anchors.fill: parent
                                    anchors.margins: Theme.spacingXs
                                    // Without a shader the software renderer keeps a
                                    // downsampled image, which still hides the unread art.
                                    sourceSize: unread && !shaderBlur
                                                ? Qt.size(24, 24) : Qt.size(1600, 1600)
                                    source: thumbnail.modelData.image.url
                                    fillMode: Image.PreserveAspectFit
                                    asynchronous: true
                                    layer.enabled: unread && shaderBlur
                                    layer.effect: MultiEffect {
                                        blurEnabled: true
                                        blurMax: 36
                                        blur: thumbnailImage.unread ? 0.5 : 0
                                    }
                                }
                            }

                            MediaCue {
                                visible: gallery.isUnread(thumbnail.modelData.image)
                                anchors.centerIn: parent
                                symbol: "eye.slash.fill"
                            }

                            ContinuousRectangle {
                                anchors.fill: parent
                                visible: thumbnail.activeFocus && KeyboardFocus.cameByTab(thumbnail)
                                radius: Theme.galleryThumbnailRadius
                                color: "transparent"
                                border.width: Theme.focusRingWidth
                                border.color: Theme.fills(false).focusRing
                            }

                            TapHandler {
                                gesturePolicy: TapHandler.ReleaseWithinBounds
                                onTapped: gallery.showPreview(thumbnail.modelData.index)
                            }

                            GridEntrance {
                                id: entrance
                                rise: Theme.galleryEntranceRise
                            }
                        }
                    }
                }
            }
        }

        Item {
            anchors.fill: parent
            z: 2 // over Close
            visible: preview.visible

            Rectangle {
                anchors.fill: parent
                opacity: Math.min(1, gallery.backdrop)
                color: ReaderViewModel.hasBook ? ReaderViewModel.pageBackground
                                               : Theme.windowBackground
            }

            Image {
                id: previewImage
                readonly property bool unread: preview.visible
                    && gallery.isUnread(gallery.images[gallery.shownIndex])
                readonly property bool shaderBlur: GraphicsInfo.api !== GraphicsInfo.Software
                // The picture's own painted place, where the zoom ends.
                readonly property real paintedX: (width - paintedWidth) / 2
                readonly property real paintedY: (height - paintedHeight) / 2
                // How far the zoom still has to go, and from where.
                readonly property real away: 1 - Math.min(1, gallery.zoom)
                readonly property var from: gallery.zoomFrom
                anchors.fill: parent
                anchors.margins: Theme.spacingXl
                sourceSize: unread && !shaderBlur ? Qt.size(32, 32) : Qt.size(4096, 4096)
                source: preview.visible ? gallery.images[gallery.shownIndex].url : ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                onStatusChanged: gallery.armZoom()
                // Without a thumbnail to zoom from, the picture fades in place.
                opacity: from ? 1 : Math.min(1, gallery.zoom)
                transform: [
                    Scale {
                        origin.x: previewImage.paintedX
                        origin.y: previewImage.paintedY
                        xScale: previewImage.from && previewImage.paintedWidth > 0
                                ? 1 + (previewImage.from.width / previewImage.paintedWidth - 1)
                                  * previewImage.away : 1
                        yScale: previewImage.from && previewImage.paintedHeight > 0
                                ? 1 + (previewImage.from.height / previewImage.paintedHeight - 1)
                                  * previewImage.away : 1
                    },
                    Translate {
                        x: previewImage.from
                           ? (previewImage.from.x - previewImage.paintedX) * previewImage.away : 0
                        y: previewImage.from
                           ? (previewImage.from.y - previewImage.paintedY) * previewImage.away : 0
                    }
                ]
                layer.enabled: unread && shaderBlur
                layer.effect: MultiEffect {
                    blurEnabled: true
                    blurMax: 36
                    blur: previewImage.unread ? 1 : 0
                }
            }
        }
    }

    Item {
        id: preview
        objectName: "galleryPreview"
        anchors.fill: parent
        z: 2
        readonly property bool open: gallery.previewIndex >= 0
                                     && gallery.previewIndex < gallery.imageCount
        // A closing preview keeps its last image until the zoom ends and
        // takes no input meanwhile.
        visible: gallery.shownIndex >= 0 && gallery.shownIndex < gallery.imageCount
                 && (open || gallery.zoom > 0 || gallery.backdrop > 0)
        enabled: open
        focus: open

        function navigate(offset) {
            const target = gallery.previewIndex + offset;
            if (target < 0 || target >= gallery.imageCount)
                return;
            gallery.showPreview(target);
        }

        // A click reveals this image only.
        InputShield {
            onClicked: mouse => {
                if (mouse.button === Qt.LeftButton)
                    gallery.revealCurrent()
            }
        }

        // The unread cue carries no input handling, so a tap reaches the reveal above.
        MediaCue {
            anchors.centerIn: parent
            opacity: Math.min(1, gallery.backdrop)
            large: true
            symbol: "eye.slash.fill"
            visible: previewImage.unread
            Accessible.role: Accessible.StaticText
            Accessible.name: qsTr("Unread Image")
        }

        FloatingButton {
            id: previewClose

            objectName: "galleryPreviewClose"
            backdrop: scene
            opacity: Math.min(1, gallery.backdrop)
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.topMargin: Theme.spacingXl + gallery.topInset
            anchors.rightMargin: Theme.spacingXl
            icon: "xmark"
            diameter: Theme.galleryPreviewCloseDiameter
            iconSize: Theme.galleryPreviewCloseGlyph
            accessibleName: qsTr("Close")
            onClicked: gallery.closePreview()
        }

        // A disabled button passes its click on, which would reveal the image;
        // the shield under each takes it.
        RowLayout {
            opacity: Math.min(1, gallery.backdrop)
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Theme.galleryNavigationInset
            anchors.rightMargin: Theme.galleryNavigationInset

            Item {
                implicitWidth: previousButton.implicitWidth
                implicitHeight: previousButton.implicitHeight

                InputShield {}

                FloatingButton {
                    id: previousButton

                    backdrop: scene
                    objectName: "galleryPrevious"
                    icon: "chevron.left"
                    diameter: Theme.galleryNavigationDiameter
                    iconSize: Theme.galleryNavigationGlyph
                    accessibleName: qsTr("Previous")
                    enabled: gallery.previewIndex > 0
                    opacity: enabled ? 1 : Theme.disabledOpacity
                    onClicked: preview.navigate(-1)
                }
            }
            Item { Layout.fillWidth: true }
            Item {
                implicitWidth: nextButton.implicitWidth
                implicitHeight: nextButton.implicitHeight

                InputShield {}

                FloatingButton {
                    id: nextButton

                    backdrop: scene
                    objectName: "galleryNext"
                    icon: "chevron.right"
                    diameter: Theme.galleryNavigationDiameter
                    iconSize: Theme.galleryNavigationGlyph
                    accessibleName: qsTr("Next")
                    enabled: gallery.previewIndex >= 0
                             && gallery.previewIndex < gallery.imageCount - 1
                    opacity: enabled ? 1 : Theme.disabledOpacity
                    onClicked: preview.navigate(1)
                }
            }
        }
    }

    SecondClickShield {
        z: 3 // over the preview
        open: gallery.previewIndex >= 0
    }
}
