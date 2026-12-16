// SPDX-License-Identifier: GPL-3.0-or-later
//
// configure_qml_test_app applies what a QML test's main() sets once its
// QGuiApplication exists: the C numeric locale (libmpv rejects any other, as
// the application's main() pins it), the test's application and organization
// names, and the Niratan control style, so controls look and behave as in the
// application.

#pragma once

#include <QGuiApplication>
#include <QQuickStyle>
#include <QString>

#include <clocale>

namespace niratan::test {

inline void configure_qml_test_app() {
    std::setlocale(LC_NUMERIC, "C");
    QGuiApplication::setApplicationName(QStringLiteral("NiratanTest"));
    QGuiApplication::setOrganizationName(QStringLiteral("niratan"));
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));
}

}  // namespace niratan::test
