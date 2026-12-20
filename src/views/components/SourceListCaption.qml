// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Niratan

StyledLabel {
    property bool first: false

    leftPadding: Theme.sourceListInset
    topPadding: first ? Theme.sourceListInset : Theme.sourceListSectionGap
    bottomPadding: first ? Theme.sourceListRowSpacing : Theme.spacingXs
    textStyle: Theme.subheadlineFont
    weight: Theme.weightSemibold
    secondary: true
}
