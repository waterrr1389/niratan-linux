// SPDX-License-Identifier: GPL-3.0-or-later
//
// The geometry of the Niratan control style in src/views/style: one group per
// control, after the macOS controls each one draws. It extends ThemeMotion;
// ThemeMetrics extends this type and Theme extends ThemeMetrics; views never
// use it directly and read every token through Theme. Paddings, spacings and
// sizes are in pixels; a ratio or a divisor says so in its name.

import QtQml

ThemeMotion {
    // BusyIndicator: a wheel of spokes, each at least the minimum width and
    // otherwise the wheel's width over the divisor, as long as the ratio of
    // the wheel's height.
    readonly property int busyIndicatorPadding: 2
    readonly property int busyIndicatorSize: 20
    readonly property real busyIndicatorSpokeMinimumWidth: 1.5
    readonly property int busyIndicatorSpokeWidthDivisor: 11
    readonly property real busyIndicatorSpokeLengthRatio: 0.28

    // Button (the push button); the kit's FormButton has its own tokens.
    readonly property int pushButtonPadding: 5
    readonly property int pushButtonPaddingHorizontal: 12
    readonly property int pushButtonSpacing: 6
    readonly property int pushButtonMinimumWidth: 64

    // CheckBox: the box, its checkmark and the dash of the mixed state.
    readonly property int checkBoxPadding: 4
    readonly property int checkBoxSpacing: 6
    readonly property int checkBoxIndicatorSize: 14
    readonly property int checkBoxIndicatorRadius: 4
    readonly property int checkBoxGlyphSize: 11
    readonly property int checkBoxDashWidth: 8
    readonly property int checkBoxDashHeight: 2
    readonly property int checkBoxDashRadius: 1

    // ComboBox: the closed control, the rows of its pop-up list and the list.
    // The list is as wide as the widest text plus a row's leading and
    // trailing padding.
    readonly property int comboBoxPadding: 4
    readonly property int comboBoxLeadingPadding: 12
    readonly property int comboBoxTrailingPadding: 10
    readonly property int comboBoxSpacing: 6
    readonly property int comboBoxMinimumWidth: 120
    readonly property int comboBoxChevronSize: 12
    readonly property int comboBoxRowHeight: 24
    readonly property int comboBoxRowLeadingPadding: 24
    readonly property int comboBoxRowTrailingPadding: 12
    readonly property int comboBoxRowRadius: 5
    readonly property int comboBoxCheckmarkSize: 12
    readonly property int comboBoxPopupMargins: 6
    readonly property int comboBoxPopupPadding: 5

    // Dialog: the floating sheet, its bold title inset like the content, and
    // the button box along the bottom.
    readonly property int dialogPadding: 20
    readonly property int dialogTopPadding: 8
    readonly property int dialogSpacing: 4
    readonly property int dialogRadius: 16
    readonly property int dialogTitleBottomPadding: 4
    readonly property int dialogButtonBoxSpacing: 8
    readonly property int dialogButtonBoxPadding: 20
    readonly property int dialogButtonBoxTopPadding: 12

    // FloatingBackground: the default corner of a floating surface and its
    // two shadow fills. The soft fill spreads one pixel to the sides, starts
    // one pixel below the top and reaches four below the bottom, with a
    // corner one pixel rounder; the contact fill reaches two below.
    readonly property int floatingRadius: 10
    readonly property int floatingShadowMargins: -1
    readonly property int floatingShadowTopMargin: 1
    readonly property int floatingShadowBottomMargin: -4
    readonly property int floatingShadowRadiusOutset: 1
    readonly property int floatingContactShadowBottomMargin: -2

    // ItemDelegate.
    readonly property int itemDelegatePadding: 6
    readonly property int itemDelegatePaddingHorizontal: 10
    readonly property int itemDelegateSpacing: 8
    readonly property int itemDelegateMinimumWidth: 100

    // Menu and its rows and separators.
    readonly property int menuPadding: 5
    readonly property int menuMinimumWidth: 180
    readonly property int menuMinimumHeight: 24
    readonly property int menuItemPadding: 3
    readonly property int menuItemLeftPadding: 22
    readonly property int menuItemRightPadding: 12
    readonly property int menuItemSpacing: 6
    readonly property int menuItemCheckmarkSize: 12
    readonly property int menuItemArrowSize: 11
    readonly property int menuItemMinimumWidth: 180
    readonly property int menuItemHeight: 24
    readonly property int menuItemRadius: 5
    readonly property int menuSeparatorPadding: 5
    readonly property int menuSeparatorPaddingHorizontal: 10
    readonly property int menuSeparatorWidth: 160
    readonly property int menuSeparatorThickness: 1

    // Pane and Popup.
    readonly property int panePadding: 12
    readonly property int popupPadding: 12
    readonly property int popupRadius: 12

    // ProgressBar: the track's default width, and the indeterminate segment,
    // which is the track's width over the divisor.
    readonly property int progressBarWidth: 120
    readonly property int progressBarSegmentDivisor: 3

    // RadioButton: the circle and the dot of the selected state.
    readonly property int radioButtonPadding: 4
    readonly property int radioButtonSpacing: 6
    readonly property int radioButtonIndicatorSize: 14
    readonly property int radioButtonDotSize: 6
    readonly property int radioButtonDotRadius: 3

    // ScrollBar and ScrollIndicator.
    readonly property int scrollBarPadding: 3
    readonly property int scrollIndicatorPadding: 3
    readonly property int scrollIndicatorThickness: 3

    // Slider: a pill knob along the track, length by thickness, smaller with
    // the small control size, and the track's default length.
    readonly property int sliderPadding: 2
    readonly property int sliderKnobLength: 24
    readonly property int sliderKnobThickness: 16
    readonly property int smallSliderKnobLength: 20
    readonly property int smallSliderKnobThickness: 14
    readonly property int sliderLength: 160

    // SpinBox: the steppers sit inside the field, inset from its top and
    // bottom; the margin is both insets together.
    readonly property int spinBoxPadding: 4
    readonly property int spinBoxStepperMargin: 4
    readonly property int spinBoxGlyphSize: 12
    readonly property int spinBoxWidth: 90

    // Switch.
    readonly property int switchPadding: 4
    readonly property int switchSpacing: 8

    // TabBar and TabButton: the segments sit inside the bar's padding.
    readonly property int tabBarPadding: 2
    readonly property int tabBarSpacing: 2
    readonly property int tabButtonPadding: 4
    readonly property int tabButtonPaddingHorizontal: 10
    readonly property int tabButtonSpacing: 5

    // TextField, TextArea and SpinBox draw the same field fill: its corner
    // and the inset of the text from its leading and trailing edges are
    // shared so the three read as one kind of field.
    readonly property int fieldRadius: 7
    readonly property int fieldTextInset: 9
    readonly property int textFieldPadding: 5
    readonly property int textFieldMinimumWidth: 180
    readonly property int textAreaPadding: 7
    readonly property int textAreaMinimumWidth: 180
    readonly property int textAreaMinimumHeight: 60

    // ToolButton.
    readonly property int toolButtonPadding: 6
    readonly property int toolButtonSpacing: 4

    // ToolTip.
    readonly property int toolTipMargins: 6
    readonly property int toolTipPaddingVertical: 3
    readonly property int toolTipPaddingHorizontal: 7
    readonly property int toolTipRadius: 6
}
