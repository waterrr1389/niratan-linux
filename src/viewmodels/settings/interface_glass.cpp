// SPDX-License-Identifier: GPL-3.0-or-later

#include "interface_glass.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace niratan::viewmodels {

using settings::GlassStyle;
using settings::GlobalSettings;
using settings::StoreError;

InterfaceGlass::InterfaceGlass(QObject* parent)
    : QObject(parent), preferences_(GlobalSettings::at_data_root().interface_glass()) {
    save_delay_.setSingleShot(true);
    save_delay_.setInterval(std::chrono::milliseconds(400));
    connect(&save_delay_, &QTimer::timeout, this, [this] {
        const QString error =
            save() == StoreError::none ? QString() : tr("Could not save settings.json.");
        if (error_ != error) {
            error_ = error;
            emit errorChanged();
        }
    });
}

InterfaceGlass::~InterfaceGlass() {
    if (save_delay_.isActive()) {
        save();
    }
}

int InterfaceGlass::style() const {
    return static_cast<int>(preferences_.style);
}

void InterfaceGlass::setStyle(int style) {
    auto preferences = preferences_;
    preferences.style = static_cast<GlassStyle>(
        std::clamp(style, static_cast<int>(GlassStyle::off), static_cast<int>(GlassStyle::drop)));
    apply(preferences);
}

double InterfaceGlass::tint() const {
    return preferences_.tint;
}

void InterfaceGlass::setTint(double tint) {
    if (std::isfinite(tint)) {
        auto preferences = preferences_;
        preferences.tint = std::clamp(tint, 0.0, 1.0);
        apply(preferences);
    }
}

QString InterfaceGlass::error() const {
    return error_;
}

void InterfaceGlass::apply(const settings::GlassPreferences& preferences) {
    if (preferences_ != preferences) {
        preferences_ = preferences;
        save_delay_.start();
        emit changed();
    }
}

StoreError InterfaceGlass::save() const {
    return GlobalSettings::at_data_root().save_interface_glass(preferences_);
}

}  // namespace niratan::viewmodels
