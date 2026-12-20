// SPDX-License-Identifier: GPL-3.0-or-later
//
// QML warning capture and component errors for the QML tests.
//
// A test installs collect_qml_messages with qInstallMessageHandler, keeping
// the handler it replaces in g_previous_handler, and restores it when done.
// collect_qml_messages appends to g_warnings every warning or critical
// message whose category starts with "qml", or whose text starts with "QML"
// or contains ".qml": QML reports compile errors and binding failures
// through the message handler, and binding loops arrive with the default
// category and the source file in the text, so the file suffix is part of
// the match. Every message is passed on to the previous handler. The state
// is one per test executable.
//
// warnings_after lets queued messages arrive (50 ms), returns the collected
// warnings under `label` (empty when there are none) and clears them.
// error_text joins a component's errors, one per line; empty without errors.

#pragma once

#include <QQmlComponent>
#include <QQmlError>
#include <QString>
#include <QStringList>
#include <QTest>
#include <QtLogging>

namespace niratan::test {

inline QStringList g_warnings;
inline QtMessageHandler g_previous_handler = nullptr;

inline void collect_qml_messages(QtMsgType type, const QMessageLogContext& context,
                                 const QString& message) {
    if (type == QtWarningMsg || type == QtCriticalMsg) {
        const QString category = QString::fromUtf8(context.category ? context.category : "");
        if (category.startsWith(QStringLiteral("qml")) ||
            message.startsWith(QStringLiteral("QML")) || message.contains(QStringLiteral(".qml"))) {
            g_warnings.append(message);
        }
    }
    if (g_previous_handler != nullptr) {
        g_previous_handler(type, context, message);
    }
}

inline QString warnings_after(const QString& label) {
    QTest::qWait(50);
    QString report;
    if (!g_warnings.isEmpty()) {
        report = label + QStringLiteral(":\n") + g_warnings.join('\n');
    }
    g_warnings.clear();
    return report;
}

inline QString error_text(const QQmlComponent& component) {
    if (!component.isError()) {
        return {};
    }
    QStringList lines;
    for (const QQmlError& error : component.errors()) {
        lines.append(error.toString());
    }
    return lines.join('\n');
}

}  // namespace niratan::test
