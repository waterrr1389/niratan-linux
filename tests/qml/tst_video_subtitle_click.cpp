// SPDX-License-Identifier: GPL-3.0-or-later
//
// Features/Video/Subtitles/InteractiveSubtitleTextView.swift
// (ClickableSubtitleTextView.mouseDown) in the player window: a click on a
// subtitle reaches the subtitle row and opens the lookup. The stage's hover
// and wheel handling sit above the video and must not take the click.

#include "data_root.h"
#include "video_overlay_fixture.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTest>
#include <QUrl>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>

class VideoSubtitleClickTest : public QObject {
    Q_OBJECT

   private slots:
    void a_click_on_a_subtitle_opens_the_lookup();
};

using niratan::test::find_type;
using niratan::test::import_dictionary;

void VideoSubtitleClickTest::a_click_on_a_subtitle_opens_the_lookup() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    QVERIFY(import_dictionary(root.path()));
    const QString video = QDir(root.path()).filePath(QStringLiteral("Alpha.mkv"));
    QFile file(video);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("x");
    file.close();

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/shell/VideoWindow.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    QVERIFY(window != nullptr);
    QVERIFY(QMetaObject::invokeMethod(
        window, "openVideo", Q_ARG(QVariant, QVariant(QUrl::fromLocalFile(video))),
        Q_ARG(QVariant, QVariant(QUrl())), Q_ARG(QVariant, QVariant(false))));
    QVERIFY(QTest::qWaitForWindowExposed(window));

    QQuickItem* mpv = find_type(window->contentItem(), QLatin1StringView("MpvItem"));
    QVERIFY(mpv != nullptr);
    QObject* lookup = nullptr;
    for (QObject* object : window->findChildren<QObject*>()) {
        if (object->inherits("niratan::viewmodels::PlayerLookupViewModel")) {
            lookup = object;
        }
    }
    QVERIFY(lookup != nullptr);

    // The engine reports a loaded subtitle document; the lookup model then
    // places the cue at the playback time.
    const QUrl subtitle = QUrl::fromLocalFile(QDir(root.path()).filePath(QStringLiteral("a.srt")));
    QVERIFY(QMetaObject::invokeMethod(
        mpv, "subtitleDocumentChanged", Q_ARG(QUrl, subtitle),
        Q_ARG(QByteArray, QByteArray("1\n00:00:00,000 --> 00:00:10,000\n星を見る\n")),
        Q_ARG(bool, true)));
    QVERIFY(QMetaObject::invokeMethod(lookup, "updatePlayback", Q_ARG(double, 1.0),
                                      Q_ARG(double, 0.0)));

    QQuickItem* row = nullptr;
    QTRY_VERIFY((row = find_type(window->contentItem(), QLatin1StringView("VideoSubtitleText")),
                 row != nullptr && row->isVisible() && row->height() > 0));
    QVariant rect;
    QVERIFY(QMetaObject::invokeMethod(row, "characterRect", Q_RETURN_ARG(QVariant, rect),
                                      Q_ARG(QVariant, 0)));
    QTest::mouseClick(window, Qt::LeftButton, {},
                      row->mapToScene(rect.toRectF().center()).toPoint());
    QTRY_VERIFY2(lookup->property("hasPopup").toBool(), "the click did not reach the subtitle");
}

int main(int argc, char* argv[]) {
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    QGuiApplication::setApplicationName(QStringLiteral("NiratanTest"));
    QGuiApplication::setOrganizationName(QStringLiteral("niratan"));
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));

    VideoSubtitleClickTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_video_subtitle_click.moc"
