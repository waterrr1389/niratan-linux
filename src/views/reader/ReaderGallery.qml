// SPDX-License-Identifier: GPL-3.0-or-later
//
// The reader's Gallery, following Features/Reader/Gallery/GalleryView.swift
// (body, imageCountText, sectionHeader, thumbnail, GalleryImagePreview) and
// NativeMac/NativeReaderView.swift (the .gallery overlay). It covers the whole
// reader above the side panels: a Gallery header whose subtitle is absent with
// no images, else "<count> images", scrolling chapter sections with pinned
// headers and an adaptive grid of 250...380 px columns with 16 px gaps.
//
// ReaderImageGalleryIndex places each image at a character; an image at or
// before the reading position is read. Until the user reveals it, an unread
// thumbnail is blurred by 18 with an eye-slash badge and is labelled "Unread
// Image"; its preview is blurred by 36 and a click on the preview reveals only
// that image. The preview covers the gallery including the header; its 38 px
// xmark closes only the preview, and Previous and Next (44 px, 32 px inset)
// stay disabled at the ends. Escape dismisses the preview first, then the
// gallery, and browsing never moves the chapter.
//
// Thumbnails are flat like the other glass surfaces, without a shadow; the
// unread state comes from the reader model rather than a separate indexer.
//
// Motion: the gallery fades in and
// out on one Smooth spring and takes no input from the moment it closes. When
// it opens with its images, or they finish loading while it is open, the
// thumbnails in view rise in staggered; those created by scrolling stay at
// rest. Opening a preview zooms the image from its thumbnail's picture to its
// own (a FLIP on Smooth) while the backdrop and controls fade; closing zooms
// it back into the thumbnail of the image it shows, or fades it in place when
// that thumbnail is out of view. Previous and Next swap without motion.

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
    // Extra room above the header and the preview's close, for the window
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
    property var revealed: ({})

    signal closeRequested()

    readonly property var images: ReaderViewModel.galleryImages
    readonly property int imageCount: images.length

    visible: opened || reveal.progress > 0
    enabled: opened
    opacity: Math.min(1, reveal.progress)
    transform: RevealTranslate {
        id: reveal

        shown: gallery.opened
        enterPreset: Spring.Smooth
        exitPreset: Spring.Smooth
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

    // The painted picture of the image's thumbnail, in the preview image's
    // coordinates, or null when that thumbnail is not in view.
    function thumbnailPicture(index) {
        let found = null;
        gallery.forEachThumbnail(thumbnail => {
            if (thumbnail.modelData.index === index && gallery.inView(thumbnail))
                found = thumbnail.picture;
        });
        if (!found || found.paintedWidth <= 0)
            return null;
        return found.mapToItem(previewImage, (found.width - found.paintedWidth) / 2,
                               (found.height - found.paintedHeight) / 2,
                               found.paintedWidth, found.paintedHeight);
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
        if (opened) {
            previewIndex = -1;
            shownIndex = -1;
            zoomSpring.snap();
            backdropSpring.snap();
            revealed = ({});
            stickyIndex = 0;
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
        enabled: gallery.entrancePending

        function onAfterAnimating() {
            gallery.playEntrance();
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

    property int stickyIndex: 0

    // The Gallery covers the reader: its content takes input first, and the
    // clicks, hover and wheel it does not use stop here instead of reaching
    // the tool buttons and the chapter beneath.
    InputShield {}

    Rectangle {
        anchors.fill: parent
        color: ReaderViewModel.hasBook ? ReaderViewModel.pageBackground
                                       : Theme.windowBackground
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        PanelHeader {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.spacingMd
            Layout.rightMargin: Theme.spacingMd
            Layout.topMargin: Theme.galleryHeaderTopInset + gallery.topInset
            title: qsTr("Gallery")
            subtitle: gallery.imageCount > 0
                      ? qsTr("%1 images").arg(gallery.imageCount) : ""
            onCloseRequested: gallery.closeRequested()
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListStatus {
                horizontalInset: Theme.galleryInset
                busy: ReaderViewModel.galleryLoading
                visible: busy || gallery.imageCount === 0
                text: busy ? "" : qsTr("No Images")
                symbol: "photo.on.rectangle"
            }

            InspectorList {
                id: sections
                anchors.fill: parent
                anchors.leftMargin: Theme.galleryInset
                anchors.rightMargin: Theme.galleryInset
                anchors.bottomMargin: Theme.galleryInset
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
                onContentYChanged: {
                    const index = sections.indexAt(sections.contentX, sections.contentY);
                    if (index >= 0)
                        gallery.stickyIndex = index;
                }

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
                            transform: Translate { y: entrance.offset }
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

            // The pinned chapter header stays over the grid while a section
            // scrolls under it.
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: pinnedHeader.implicitHeight
                visible: sections.visible && sections.contentY > 0
                color: ReaderViewModel.hasBook ? ReaderViewModel.pageBackground
                                               : Theme.windowBackground

                ListSectionHeader {
                    id: pinnedHeader

                    readonly property var group: sections.model[gallery.stickyIndex]
                    anchors.fill: parent
                    anchors.leftMargin: Theme.galleryInset
                    anchors.rightMargin: Theme.galleryInset
                    title: group ? group.title : ""
                    countText: group ? String(group.images.length) : ""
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

        // NativeFullscreenImageView.onReveal: a click reveals this image only.
        TapHandler {
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: gallery.revealCurrent()
        }

        // GalleryImagePreview's unread cue: a large-title eye-slash in a circle.
        // It carries no input handling, so a tap reaches the reveal above.
        MediaCue {
            anchors.centerIn: parent
            opacity: Math.min(1, gallery.backdrop)
            large: true
            symbol: "eye.slash.fill"
            visible: previewImage.unread
            Accessible.role: Accessible.StaticText
            Accessible.name: qsTr("Unread Image")
        }

        IconButton {
            objectName: "galleryPreviewClose"
            opacity: Math.min(1, gallery.backdrop)
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.topMargin: Theme.spacingXl + gallery.topInset
            anchors.rightMargin: Theme.spacingXl
            icon: "xmark"
            diameter: Theme.galleryPreviewCloseDiameter
            iconSize: Theme.galleryPreviewCloseGlyph
            accessibleName: qsTr("Close")
            ToolTip.visible: hovered
            ToolTip.text: accessibleName
            onClicked: gallery.closePreview()
        }

        RowLayout {
            opacity: Math.min(1, gallery.backdrop)
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Theme.galleryNavigationInset
            anchors.rightMargin: Theme.galleryNavigationInset

            IconButton {
                objectName: "galleryPrevious"
                icon: "chevron.left"
                diameter: Theme.galleryNavigationDiameter
                iconSize: Theme.galleryNavigationGlyph
                accessibleName: qsTr("Previous")
                ToolTip.visible: hovered
                ToolTip.text: accessibleName
                enabled: gallery.previewIndex > 0
                opacity: enabled ? 1 : Theme.disabledOpacity
                onClicked: preview.navigate(-1)
            }
            Item { Layout.fillWidth: true }
            IconButton {
                objectName: "galleryNext"
                icon: "chevron.right"
                diameter: Theme.galleryNavigationDiameter
                iconSize: Theme.galleryNavigationGlyph
                accessibleName: qsTr("Next")
                ToolTip.visible: hovered
                ToolTip.text: accessibleName
                enabled: gallery.previewIndex >= 0
                         && gallery.previewIndex < gallery.imageCount - 1
                opacity: enabled ? 1 : Theme.disabledOpacity
                onClicked: preview.navigate(1)
            }
        }
    }
}
