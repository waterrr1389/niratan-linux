// SPDX-License-Identifier: GPL-3.0-or-later
//
// The children of the reader's root lookup popup, following
// Features/Popup/PopupPresentationCoordinator.swift (present on top of the
// stack, closeChildren(of:), dismiss) and NativeMac/NativeReaderView.swift
// (handleSelection, closeChildPopups(parent:), popupLayer).
//
// Each child owns its popup model, its mining model and the anchor its
// selection mapped to page coordinates, and draws as a ReaderLookupSurface
// laid out without the root's vertical and full-width flags (a popup selection
// passes both false). Adding a child leaves the surfaces below it untouched.
// A selection inside a popup closes that popup's earlier children first; a
// lookup without results adds none. Closing a child removes it and its own
// children, clears the parent's selection and never touches playback. The
// popup position -1 addresses the root, which the page owns.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

Item {
    id: stack

    required property MiningViewModel rootMining
    required property ReaderLookupSurface rootSurface
    // The mining model whose command ran last drives the page toast.
    property var toastMining: stack.rootMining

    // Keeps the root and the first position + 1 children; returns whether any
    // child was closed.
    function closeAbove(position) {
        const first = position + 1
        if (childPopups.count <= first)
            return false
        const models = []
        for (let i = first; i < childPopups.count; ++i) {
            const entry = childPopups.get(i)
            models.push(entry.entryModel, entry.entryMining)
        }
        if (models.includes(stack.toastMining))
            stack.toastMining = stack.rootMining
        childPopups.remove(first, childPopups.count - first)
        // The surfaces are gone by now; their models follow.
        Qt.callLater(() => models.forEach(model => model.destroy()))
        return true
    }

    function closeChild(position) {
        stack.closeAbove(position - 1)
        const parentSurface = (position === 0 ? stack.rootSurface : surfaces.itemAt(position - 1)) as ReaderLookupSurface
        if (parentSurface)
            parentSurface.clearDocumentSelection()
    }

    function open(position, text, sentence, anchor) {
        stack.closeAbove(position)
        const popupModel = popupModelComponent.createObject(stack) as DictionaryPopupModel
        popupModel.lookup(text)
        if (!popupModel.hasResults) {
            popupModel.destroy()
            return
        }
        const miningModel = miningComponent.createObject(stack) as MiningViewModel
        miningModel.setContext(sentence, ReaderViewModel.documentTitle, ReaderViewModel.coverUrl,
                               ReaderViewModel.coverPath)
        childPopups.append({ "entryModel": popupModel, "entryMining": miningModel,
                             "entryAnchor": anchor })
    }

    ListModel {
        id: childPopups
        dynamicRoles: true
    }

    Component {
        id: popupModelComponent

        DictionaryPopupModel {
            dark: Theme.dark
            background: Theme.popupBackground
            textColor: Theme.popupText
        }
    }

    Component {
        id: miningComponent

        MiningViewModel {
        }
    }

    Repeater {
        id: surfaces

        model: childPopups

        ReaderLookupSurface {
            id: surface

            required property var entryModel
            required property var entryMining
            required property var entryAnchor
            required property int index

            objectName: "readerLookupSurface"
            child: true
            vertical: false
            fullWidth: false
            z: 2 + surface.index
            popupModel: entryModel
            miningModel: entryMining
            selectionAnchor: entryAnchor
            visible: ReaderViewModel.hasBook
            Component.onCompleted: showResults(popupModel.html)
            onDismissRequested: stack.closeChild(surface.index)
            onChildLookupRequested: (text, sentence, anchor) =>
                stack.open(surface.index, text, sentence, anchor)
            onTapped: {
                if (stack.closeAbove(surface.index))
                    surface.clearDocumentSelection()
            }
            onCommandIssued: stack.toastMining = surface.entryMining

            Connections {
                target: surface.popupModel

                function onHtmlChanged() {
                    if (surface.popupModel.hasResults)
                        surface.showResults(surface.popupModel.html)
                }
            }
        }
    }
}
