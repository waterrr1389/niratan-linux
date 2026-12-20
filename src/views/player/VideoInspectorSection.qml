// SPDX-License-Identifier: GPL-3.0-or-later
//
// `headerAccessory` takes the trailing header item; `footer` is drawn only
// when non-empty.

import QtQuick
import Niratan

FormSection {
    id: section

    property alias sectionTitle: section.title

    objectName: "inspectorSection"
    compact: true
}
