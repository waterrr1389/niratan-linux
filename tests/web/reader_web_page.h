// SPDX-License-Identifier: GPL-3.0-or-later
//
// Page helpers of the reader web tests, which run the chapter document
// services/reader/reader_shell builds in a shown QWebEngineView.
//
// evaluate runs a script and waits up to 5000 ms for its result (an invalid
// QVariant when none came). wait_for polls an expression every 50 ms until it
// is true or the timeout passes. show_reader_view sizes and shows the view and
// registers the bridge object the shell expects as readerBridge.
// load_reader_html sets a document at the shell's test address and reports
// whether it loaded within 15000 ms.

#pragma once

#include <QElapsedTimer>
#include <QEventLoop>
#include <QObject>
#include <QSignalSpy>
#include <QString>
#include <QTest>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineView>

#include <string>

namespace niratan::test {

inline QVariant evaluate(QWebEnginePage& page, const QString& script) {
    QVariant result;
    QEventLoop loop;
    page.runJavaScript(script, [&loop, &result](const QVariant& value) {
        result = value;
        loop.quit();
    });
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    return result;
}

inline bool wait_for(QWebEnginePage& page, const QString& expression, int timeout_ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeout_ms) {
        if (evaluate(page, expression).toBool()) {
            return true;
        }
        QTest::qWait(50);
    }
    return false;
}

inline void show_reader_view(QWebEngineView& view, QWebChannel& channel, QObject& bridge, int width,
                             int height) {
    view.resize(width, height);
    view.show();
    channel.registerObject(QStringLiteral("readerBridge"), &bridge);
    view.page()->setWebChannel(&channel);
}

inline bool load_reader_html(QWebEngineView& view, const std::string& html) {
    QSignalSpy loaded(view.page(), &QWebEnginePage::loadFinished);
    view.setHtml(QString::fromStdString(html),
                 QUrl(QStringLiteral("https://reader.test/chapter.xhtml")));
    return loaded.wait(15000) && loaded.last().value(0).toBool();
}

}  // namespace niratan::test
