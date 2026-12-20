// SPDX-License-Identifier: GPL-3.0-or-later
//
// stepped is forwarded from the stepper.
import QtQuick
import Niratan

FormRow {
    id: row

    property real value: 0
    property real from: 0
    property real to: 1
    property real stepSize: 1
    property string valueText
    property bool editable: false

    signal stepped(real value)

    accessoryItem: stepper

    StepperControl {
        id: stepper

        value: row.value
        from: row.from
        to: row.to
        stepSize: row.stepSize
        valueText: row.valueText
        compact: row.compact
        editable: row.editable
        Accessible.name: row.label
        onStepped: value => row.stepped(value)
    }
}
