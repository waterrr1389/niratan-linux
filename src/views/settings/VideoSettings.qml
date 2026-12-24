// SPDX-License-Identifier: GPL-3.0-or-later
//
// Every row reads and writes a VideoSettingsViewModel property, which stores
// only its own key through services/player/video_settings; the page forwards
// the model's videoSettingsChanged so an open player reloads.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

PanelScaffold {
    id: page

    objectName: "settings-video"

    signal videoSettingsChanged()

    VideoSettingsViewModel {
        id: settings

        onVideoSettingsChanged: page.videoSettingsChanged()
    }

    // As the player's own picture rows: a value other than 0 is highlighted and
    // offers a reset.
    component PictureRow: FormSliderRow {
        id: pictureRow

        readonly property real current: Number(settings[settingKey])

        from: -100
        to: 100
        stepSize: 1
        value: current
        valueText: String(Math.round(current))
        valueHighlighted: current !== 0
        onMoved: value => settings[settingKey] = value

        GlyphButton {
            visible: pictureRow.current !== 0
            glyph: "arrow.counterclockwise"
            diameter: Theme.tinyGlyphButtonDiameter
            glyphSize: Theme.tinyGlyphSize
            filled: false
            Accessible.name: qsTr("Reset")
            onClicked: settings[pictureRow.settingKey] = 0
        }
    }

    FormError {
        text: settings.error
    }

    FormSection {
        objectName: "videoPlaybackSection"
        title: qsTr("Playback")
        footer: qsTr("Restores playback position, subtitles, speed, timing, and audio track for each video.")

        FormToggleRow {
            objectName: "videoAutoPlayNextToggle"
            label: qsTr("Auto-Play Next Episode")
            checked: settings.videoAutoPlayNext
            onToggled: value => settings.videoAutoPlayNext = value
        }

        FormDivider {}

        FormToggleRow {
            objectName: "videoRememberPlaybackToggle"
            label: qsTr("Remember Playback State")
            checked: settings.videoRememberPlaybackPosition
            onToggled: value => settings.videoRememberPlaybackPosition = value
        }

        FormDivider {}

        FormToggleRow {
            objectName: "videoAutoPauseToggle"
            label: qsTr("Auto-pause on Lookup")
            checked: settings.videoAutoPauseOnLookup
            onToggled: value => settings.videoAutoPauseOnLookup = value
        }

        FormDivider {}

        FormToggleRow {
            objectName: "videoGapFastForwardToggle"
            label: qsTr("Fast-forward Subtitle Gaps")
            checked: settings.videoSubtitleGapFastForwardEnabled
            onToggled: value => settings.videoSubtitleGapFastForwardEnabled = value
        }

        FormDivider {}

        FormStepperRow {
            objectName: "videoGapFastForwardSpeed"
            label: qsTr("Fast-forward Speed")
            subtitle: qsTr("Temporarily speeds through gaps between subtitle lines.")
            value: settings.videoSubtitleGapFastForwardSpeed
            from: 1.1
            to: 5
            stepSize: 0.1
            valueText: PlayerSpeed.label(settings.videoSubtitleGapFastForwardSpeed) + "×"
            enabled: settings.videoSubtitleGapFastForwardEnabled
            onStepped: value => settings.videoSubtitleGapFastForwardSpeed = value
        }

        FormDivider {}

        FormSegmentedRow {
            objectName: "videoControlBarLayout"
            label: qsTr("Control Bar Layout")
            model: [qsTr("Floating"), qsTr("Compact Bottom")]
            currentIndex: settings.videoControlBarLayout === "compactBottom" ? 1 : 0
            onActivated: index => settings.videoControlBarLayout =
                index === 0 ? "floating" : "compactBottom"
        }

        FormDivider {}

        FormStepperRow {
            objectName: "videoSeekInterval"
            label: qsTr("Default Seek Interval")
            editable: true
            value: settings.videoSeekInterval
            from: 1
            to: 60
            stepSize: 1
            valueText: settings.videoSeekInterval + " s"
            onStepped: value => settings.videoSeekInterval = value
        }
    }

    FormSection {
        objectName: "videoEnhancementSection"
        title: qsTr("Video Enhancement")
        footer: qsTr("Hardware decoding uses mpv's automatic safe decoder path. HDR changes mpv tone-mapping peak handling.")

        FormToggleRow {
            objectName: "videoHardwareDecodingToggle"
            label: qsTr("Hardware Decoding")
            checked: settings.videoHardwareDecodingEnabled
            onToggled: value => settings.videoHardwareDecodingEnabled = value
        }

        FormDivider {}

        FormToggleRow {
            objectName: "videoDeinterlaceToggle"
            label: qsTr("Deinterlace")
            checked: settings.videoDeinterlacingEnabled
            onToggled: value => settings.videoDeinterlacingEnabled = value
        }

        FormDivider {}

        FormToggleRow {
            objectName: "videoHdrToggle"
            label: qsTr("HDR")
            checked: settings.videoHDREnhancementEnabled
            onToggled: value => settings.videoHDREnhancementEnabled = value
        }

        FormDivider {}

        PictureRow {
            settingKey: "videoBrightness"
            label: qsTr("Brightness")
        }

        FormDivider {}

        PictureRow {
            settingKey: "videoContrast"
            label: qsTr("Contrast")
        }

        FormDivider {}

        PictureRow {
            settingKey: "videoSaturation"
            label: qsTr("Saturation")
        }

        FormDivider {}

        PictureRow {
            settingKey: "videoGamma"
            label: qsTr("Gamma")
        }

        FormDivider {}

        PictureRow {
            settingKey: "videoHue"
            label: qsTr("Hue")
        }
    }

    FormSection {
        objectName: "videoMiningSection"
        title: qsTr("Mining")
        footer: qsTr("Set to 0 to disable and clear Mining History.")

        FormStepperRow {
            objectName: "videoMiningLimit"
            label: qsTr("Mining History Storage Limit")
            value: settings.videoMiningHistoryLimit
            from: 0
            to: 1000
            stepSize: 25
            valueText: String(settings.videoMiningHistoryLimit)
            // A lower limit deletes the oldest records at once, so the last 25
            // go one by one: no single click empties the history. For the same
            // reason the number cannot be typed.
            onStepped: value => {
                const current = settings.videoMiningHistoryLimit
                settings.videoMiningHistoryLimit =
                    value < current && value < stepSize ? current - 1 : value
            }
        }
    }

    FormSection {
        objectName: "videoMaskSection"
        title: qsTr("Subtitle Mask")
        footer: qsTr("Masked subtitles are shown normally while the pointer is over the subtitle row.")

        FormToggleRow {
            objectName: "videoMaskToggle"
            label: qsTr("Mask subtitles until hover")
            checked: settings.videoSubtitleMaskEnabled
            onToggled: value => settings.videoSubtitleMaskEnabled = value
        }

        FormDivider {}

        FormSegmentedRow {
            objectName: "videoMaskMode"
            label: qsTr("Mask Mode")
            model: [qsTr("Blur"), qsTr("Transparent")]
            currentIndex: settings.videoSubtitleMaskMode === "Transparent" ? 1 : 0
            enabled: settings.videoSubtitleMaskEnabled
            onActivated: index => settings.videoSubtitleMaskMode =
                index === 0 ? "Blur" : "Transparent"
        }

        FormDivider {}

        FormSliderRow {
            objectName: "videoMaskBlurRadius"
            label: qsTr("Blur Radius")
            visible: settings.videoSubtitleMaskMode === "Blur"
            value: settings.videoSubtitleMaskBlurRadius
            from: 0
            to: 20
            stepSize: 1
            valueText: Math.round(settings.videoSubtitleMaskBlurRadius) + " px"
            onMoved: value => settings.videoSubtitleMaskBlurRadius = value
        }

        FormSliderRow {
            objectName: "videoMaskHiddenOpacity"
            label: qsTr("Hidden Opacity")
            visible: settings.videoSubtitleMaskMode === "Transparent"
            value: settings.videoSubtitleMaskHiddenOpacity
            from: 0
            to: 1
            stepSize: 0.05
            valueText: Math.round(settings.videoSubtitleMaskHiddenOpacity * 100) + "%"
            onMoved: value => settings.videoSubtitleMaskHiddenOpacity = value
        }
    }
}
