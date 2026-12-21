// SPDX-License-Identifier: GPL-3.0-or-later
//
// color::InterfacePalette for Theme.qml, which maps it onto the tokens.

#pragma once

#include <QColor>
#include <QObject>
#include <QtQml/qqmlregistration.h>

#include "models/color/interface_palette.h"

namespace niratan::ui {

class ThemePalette {
    Q_GADGET
    QML_ANONYMOUS
    Q_PROPERTY(QColor window MEMBER window)
    Q_PROPERTY(QColor sidebar MEMBER sidebar)
    Q_PROPERTY(QColor column MEMBER column)
    Q_PROPERTY(QColor card MEMBER card)
    Q_PROPERTY(QColor inspector MEMBER inspector)
    Q_PROPERTY(QColor popup MEMBER popup)
    Q_PROPERTY(QColor control MEMBER control)
    Q_PROPERTY(QColor toolbar MEMBER toolbar)
    Q_PROPERTY(QColor segment MEMBER segment)
    Q_PROPERTY(QColor track MEMBER track)
    Q_PROPERTY(QColor text MEMBER text)
    Q_PROPERTY(QColor textSecondary MEMBER text_secondary)
    Q_PROPERTY(QColor line MEMBER line)
    Q_PROPERTY(QColor accent MEMBER accent)
    Q_PROPERTY(QColor onAccent MEMBER on_accent)
    Q_PROPERTY(QColor selection MEMBER selection)
    Q_PROPERTY(QColor onSelection MEMBER on_selection)
    Q_PROPERTY(QColor tintedSelection MEMBER tinted_selection)

   public:
    ThemePalette() = default;
    explicit ThemePalette(const color::InterfacePalette& colors);

    QColor window;
    QColor sidebar;
    QColor column;
    QColor card;
    QColor inspector;
    QColor popup;
    QColor control;
    QColor toolbar;
    QColor segment;
    QColor track;
    QColor text;
    QColor text_secondary;
    QColor line;
    QColor accent;
    QColor on_accent;
    QColor selection;
    QColor on_selection;
    QColor tinted_selection;
};

}  // namespace niratan::ui
