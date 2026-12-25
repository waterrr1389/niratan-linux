// SPDX-License-Identifier: GPL-3.0-or-later
//
// The appearance the theme tokens switch on. The palette lives in Theme.qml.

#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include "theme_palette.h"

namespace niratan::ui {

class ThemeState : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool dark READ isDark NOTIFY darkChanged)
    Q_PROPERTY(bool systemDark READ isSystemDark NOTIFY systemDarkChanged)
    Q_PROPERTY(QString uiTheme READ ui_theme WRITE setUiTheme NOTIFY uiThemeChanged)
    // The platform accent, from the system palette's Highlight role.
    Q_PROPERTY(QColor accent READ accent NOTIFY accentChanged)
    // Whether the interface is tinted with the Interface Color setting
    // (InterfaceColors), and the palette it then uses for the current
    // appearance. The palette means nothing while tinted is false.
    Q_PROPERTY(bool tinted READ isTinted NOTIFY paletteChanged)
    Q_PROPERTY(niratan::ui::ThemePalette palette READ palette NOTIFY paletteChanged)
    // The motion factor every Theme duration is multiplied by:
    // NIRATAN_MOTION_SCALE divided by the interface animation speed
    // (InterfaceAnimationSpeed), applied at construction and on each change.
    Q_PROPERTY(double motionScale READ motionScale NOTIFY motionScaleChanged)

   public:
    explicit ThemeState(QObject* parent = nullptr);

    bool isDark() const;
    bool isSystemDark() const;
    QString ui_theme() const;
    void setUiTheme(const QString& theme);
    QColor accent() const;
    bool isTinted() const;
    ThemePalette palette() const;
    double motionScale() const;
    // See color::with_tone.
    Q_INVOKABLE QColor withTone(const QColor& color, double tone, bool vivid) const;

   protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

   signals:
    void darkChanged();
    void systemDarkChanged();
    void uiThemeChanged();
    void accentChanged();
    void paletteChanged();
    void motionScaleChanged();

   private:
    // Sets the process-wide speed and notifies when the factor changed.
    void apply(double speed);
    void update_palette();

    QString ui_theme_ = QStringLiteral("System");
    bool tinted_ = false;
    ThemePalette palette_;
    // The factor this instance last reported. Every engine has its own
    // ThemeState and the factor is process-wide, so each one compares with
    // what it reported, not with the factor before its own apply.
    double reported_scale_ = 1;
};

}  // namespace niratan::ui
