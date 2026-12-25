// SPDX-License-Identifier: GPL-3.0-or-later
//
// A texture of the part of `source` beneath this item, for the glass over it.
// Laid over the area that several plates share, it is captured once for all:
//
//     GlassBackdrop { id: beneath; anchors.fill: tools; source: web }
//     GlassPlate { backdrop: beneath; ... }
//
// `source` must not contain this item or the glass. The texture has one texel
// for each `texel` units, is drawn again only when something in `source` changed, and is freed
// without a `source`: an owner that hides its plates sets it to null. The item
// draws nothing itself. By default it lies in the same coordinates as `source`;
// anywhere else the owner sets `sourceRect`.

import QtQuick

ShaderEffectSource {
    id: backdrop

    property Item source: null
    // 2 is enough beneath panels of text, which blur it most.
    property real texel: 1

    visible: false
    sourceItem: backdrop.source
    sourceRect: backdrop.source ? Qt.rect(backdrop.x - backdrop.source.x,
                                          backdrop.y - backdrop.source.y,
                                          backdrop.width, backdrop.height)
                                : Qt.rect(0, 0, 0, 0)
    textureSize: Qt.size(Math.max(1, Math.ceil(backdrop.width / backdrop.texel)),
                         Math.max(1, Math.ceil(backdrop.height / backdrop.texel)))
}
