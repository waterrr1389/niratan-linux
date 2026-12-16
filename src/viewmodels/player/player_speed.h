// SPDX-License-Identifier: GPL-3.0-or-later
//
// QML access to PlaybackEngine.swift `VideoPlaybackSpeed.normalized` and
// `label` as services/player/playback_controls.h implements them
// (`normalized_speed`, `speed_label`), so the control bar's speed pill and
// the speed panel show the same value and label as the OSD, which reaches
// them through PlayerPage.formatSpeed. The label has no "x" suffix.
//
// QML name: PlayerSpeed, a singleton in the Niratan module.

#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace niratan::viewmodels {

class PlayerSpeed : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

   public:
    explicit PlayerSpeed(QObject* parent = nullptr);

    Q_INVOKABLE double normalized(double speed) const;
    Q_INVOKABLE QString label(double speed) const;
};

}  // namespace niratan::viewmodels
