// SPDX-License-Identifier: GPL-3.0-or-later
//
// Lookups shared by the kit rows that take their padding and divider inset
// from the FormSection around them.
pragma Singleton

import QtQuick
import Niratan

QtObject {
    // The nearest FormSection among start and its ancestors, or null. Every
    // step reads the item's parent, so a binding that calls this re-evaluates
    // when an ancestor is reparented.
    function enclosingSection(start: Item): Item {
        for (let item = start; item; item = item.parent) {
            if (item instanceof FormSection)
                return item
        }
        return null
    }
}
