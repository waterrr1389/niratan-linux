// SPDX-License-Identifier: GPL-3.0-or-later
//
// Settings store colours as "#RRGGBB" or "#RRGGBBAA"; QML reads "#AARRGGBB".
.pragma library

function toColor(hex) {
    return hex.length === 9 ? "#" + hex.slice(7) + hex.slice(1, 7) : hex
}

function fromColor(color) {
    return "#" + [color.r, color.g, color.b, color.a].map(channel =>
        Math.round(channel * 255).toString(16).padStart(2, "0").toUpperCase()).join("")
}
