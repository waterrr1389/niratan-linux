// SPDX-License-Identifier: GPL-3.0-or-later

#include "theme_state.h"

#include "viewmodels/settings/interface_animation_speed.h"
#include "viewmodels/settings/interface_colors.h"
#include "views/motion/spring_motion.h"

#include <QEvent>
#include <QGuiApplication>
#include <QPalette>
#include <QStyleHints>

namespace niratan::ui {

ThemeState::ThemeState(QObject* parent) : QObject(parent) {
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this,
            [this](Qt::ColorScheme) {
                emit systemDarkChanged();
                if (ui_theme_ != QStringLiteral("Dark") && ui_theme_ != QStringLiteral("Light")) {
                    emit darkChanged();
                }
            });
    // Qt 6.12 asks for QEvent::ApplicationPaletteChange instead of the
    // deprecated paletteChanged signal.
    QGuiApplication::instance()->installEventFilter(this);
    // Applied before any window reads Theme, and again on each change.
    auto& speed = viewmodels::InterfaceAnimationSpeed::shared();
    set_motion_speed(speed.speed());
    reported_scale_ = motion_scale();
    connect(&speed, &viewmodels::InterfaceAnimationSpeed::changed, this, &ThemeState::apply);

    auto& colors = viewmodels::InterfaceColors::shared();
    connect(&colors, &viewmodels::InterfaceColors::changed, this, &ThemeState::update_palette);
    connect(this, &ThemeState::darkChanged, this, &ThemeState::update_palette);
    connect(this, &ThemeState::systemDarkChanged, this,
            [this] { viewmodels::InterfaceColors::shared().follow(isSystemDark()); });
    update_palette();
    colors.follow(isSystemDark());
}

bool ThemeState::isDark() const {
    if (ui_theme_ == QStringLiteral("Dark")) {
        return true;
    }
    if (ui_theme_ == QStringLiteral("Light")) {
        return false;
    }
    return isSystemDark();
}

bool ThemeState::isSystemDark() const {
    // NIRATAN_THEME stands in for the desktop appearance. It is read here rather
    // than only applied to QStyleHints, because platforms such as offscreen and vnc
    // ignore a requested color scheme. An explicit profile theme still wins in
    // isDark.
    const QByteArray requested = qgetenv("NIRATAN_THEME");
    if (requested == "dark") {
        return true;
    }
    if (requested == "light") {
        return false;
    }
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
}

QString ThemeState::ui_theme() const {
    return ui_theme_;
}

void ThemeState::setUiTheme(const QString& theme) {
    if (ui_theme_ != theme) {
        const bool was_dark = isDark();
        ui_theme_ = theme;
        emit uiThemeChanged();
        if (was_dark != isDark()) {
            emit darkChanged();
        }
    }
}

QColor ThemeState::accent() const {
    return QGuiApplication::palette().color(QPalette::Highlight);
}

bool ThemeState::isTinted() const {
    return tinted_;
}

ThemePalette ThemeState::palette() const {
    return palette_;
}

void ThemeState::update_palette() {
    const auto& colors = viewmodels::InterfaceColors::shared();
    const auto seed = colors.seed();
    tinted_ = seed.has_value();
    if (seed) {
        palette_ =
            ThemePalette(color::interface_palette(*seed, colors.preferences().style, isDark()));
    }
    emit paletteChanged();
}

QColor ThemeState::withTone(const QColor& color, double tone, bool vivid) const {
    const auto result =
        color::with_tone({color.red(), color.green(), color.blue(), 255}, tone, vivid);
    return QColor(result.red, result.green, result.blue);
}

double ThemeState::motionScale() const {
    return motion_scale();
}

void ThemeState::apply(double speed) {
    set_motion_speed(speed);
    if (motion_scale() != reported_scale_) {
        reported_scale_ = motion_scale();
        emit motionScaleChanged();
    }
}

bool ThemeState::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::ApplicationPaletteChange) {
        emit accentChanged();
    }
    return QObject::eventFilter(watched, event);
}

}  // namespace niratan::ui
