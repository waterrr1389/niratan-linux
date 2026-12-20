// SPDX-License-Identifier: GPL-3.0-or-later
//
// evaluate_text runs a script in a web page and waits up to 5000 ms for its
// result, as text: the result's QVariant::toString(), or an empty string when
// no result came in time. It is tests/web/reader_web_page.h's evaluate with
// toString() applied, for tests that link only Qt WebEngine Core.

#pragma once

#include <QEventLoop>
#include <QString>
#include <QTimer>
#include <QVariant>
#include <QWebEnginePage>

namespace niratan::test {

inline QString evaluate_text(QWebEnginePage& page, const QString& script) {
    QString result;
    bool finished = false;
    QEventLoop loop;
    page.runJavaScript(script, [&](const QVariant& value) {
        result = value.toString();
        finished = true;
        loop.quit();
    });
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    return finished ? result : QString();
}

}  // namespace niratan::test
