// SPDX-License-Identifier: GPL-3.0-or-later
//
// The video Inspector panel, opened from the bar's Inspector button: its
// subtitle appearance controls write the video settings.

#include "../viewmodels/data_root.h"
#include "../support/quick_items.h"
#include "../support/qml_test_app.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QUrl>
#include <QVariantMap>
#include <QTest>

#include <algorithm>
#include <clocale>
#include <memory>

namespace {

using niratan::test::item_named;

void click(QQuickItem* item) {
    QVERIFY(item != nullptr);
    QVERIFY2(QMetaObject::invokeMethod(item, "clicked"), qPrintable(item->objectName()));
}

QString touch_file(const QString& path) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    file.write("x");
    file.close();
    return QFileInfo(path).absoluteFilePath();
}

QString make_video(const QString& folder, const QString& name) {
    return touch_file(QDir(folder).filePath(name));
}

QQuickItem* open_player(QQmlApplicationEngine& engine, const QString& video,
                        QQuickWindow** video_window) {
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/shell/VideoWindow.qml")));
    if (engine.rootObjects().isEmpty()) {
        return nullptr;
    }
    *video_window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    if (*video_window == nullptr) {
        return nullptr;
    }
    if (!QMetaObject::invokeMethod(
            *video_window, "openVideo", Q_ARG(QVariant, QVariant(QUrl::fromLocalFile(video))),
            Q_ARG(QVariant, QVariant(QUrl())), Q_ARG(QVariant, QVariant(false)))) {
        return nullptr;
    }
    if (!QTest::qWaitForWindowExposed(*video_window)) {
        return nullptr;
    }
    return (*video_window)->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"));
}

QQuickItem* bar_of(QQuickWindow* window) {
    return item_named(window->contentItem(), QStringLiteral("videoControlBar"));
}

QQuickItem* panel_of(QQuickWindow* window) {
    return item_named(window->contentItem(), QStringLiteral("videoInspectorPanel"));
}

QObject* engine_of(QQuickItem* panel) {
    return qvariant_cast<QObject*>(panel->property("engine"));
}

bool panel_visible(QQuickItem* panel) {
    return panel != nullptr && panel->property("visible").toBool();
}

bool show_inspector(QQuickWindow* window) {
    QQuickItem* bar = bar_of(window);
    QQuickItem* panel = panel_of(window);
    if (bar == nullptr || panel == nullptr) {
        return false;
    }
    click(item_named(bar, QStringLiteral("inspectorButton")));
    // The Inspector moves in over 0.22 s; callers act on the settled panel, as a
    // user does.
    return panel_visible(panel) && QTest::qWaitFor([panel] { return panel->opacity() == 1.0; });
}

QObject* popup_titled(QObject* root, const QString& title) {
    const QList<QObject*> children = root->findChildren<QObject*>();
    for (QObject* child : children) {
        if (child->property("title").toString() == title) {
            return child;
        }
    }
    return nullptr;
}

QJsonObject stored_settings(const QString& data_root) {
    QFile file(data_root + QStringLiteral("/data/niratan/settings.json"));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

}  // namespace

class VideoInspectorTest : public QObject {
    Q_OBJECT

   private slots:
    void subtitle_appearance_writes_keys();
};

void VideoInspectorTest::subtitle_appearance_writes_keys() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const QString video = make_video(root.path(), QStringLiteral("Alpha.mkv"));

    QQmlApplicationEngine engine;
    QQuickWindow* window = nullptr;
    QQuickItem* player = open_player(engine, video, &window);
    QVERIFY2(player != nullptr, "the Video window did not open the player");
    QVERIFY2(show_inspector(window), "the Inspector did not open");
    QQuickItem* panel = panel_of(window);
    QObject* mpv = engine_of(panel);

    const auto setting = [mpv](const QString& key) {
        return mpv->property("videoSettings").toMap().value(key);
    };

    QQuickItem* ass = item_named(panel, QStringLiteral("inspectorAssToggle"));
    QVERIFY2(ass != nullptr, "the ASS toggle is missing");
    ass->setProperty("checked", true);
    QVERIFY(QMetaObject::invokeMethod(ass, "toggled"));
    QTRY_COMPARE(setting(QStringLiteral("videoRespectASSStyle")).toBool(), true);

    QQuickItem* family = item_named(panel, QStringLiteral("inspectorFontFamily"));
    QVERIFY2(family != nullptr, "the font family control is missing");
    family->setProperty("currentIndex", 1);
    QVERIFY(QMetaObject::invokeMethod(family, "activated", Q_ARG(int, 1)));
    QTRY_VERIFY(!setting(QStringLiteral("videoSubtitleFontFamily")).toString().isEmpty());

    QQuickItem* size = item_named(panel, QStringLiteral("inspectorFontSize"));
    QVERIFY2(size != nullptr, "the font size control is missing");
    size->setProperty("value", 48.0);
    QVERIFY(QMetaObject::invokeMethod(size, "moved"));
    QTRY_COMPARE(setting(QStringLiteral("videoSubtitleFontSize")).toInt(), 48);

    QQuickItem* weight = item_named(panel, QStringLiteral("inspectorFontWeight"));
    QVERIFY2(weight != nullptr, "the font weight control is missing");
    weight->setProperty("value", 800);
    QVERIFY(QMetaObject::invokeMethod(weight, "valueModified"));
    QTRY_COMPARE(setting(QStringLiteral("videoSubtitleFontWeight")).toInt(), 800);

    QQuickItem* edge = item_named(panel, QStringLiteral("inspectorEdgeStyle"));
    QVERIFY2(edge != nullptr, "the edge style control is missing");
    edge->setProperty("currentIndex", 0);
    QVERIFY(QMetaObject::invokeMethod(edge, "activated", Q_ARG(int, 0)));
    QTRY_COMPARE(setting(QStringLiteral("videoSubtitleEdgeStyle")).toString(),
                 QStringLiteral("off"));
    QQuickItem* strength = item_named(panel, QStringLiteral("inspectorEdgeStrength"));
    QVERIFY2(strength != nullptr, "the edge strength control is missing");
    QTRY_COMPARE(strength->property("enabled").toBool(), false);

    edge->setProperty("currentIndex", 3);
    QVERIFY(QMetaObject::invokeMethod(edge, "activated", Q_ARG(int, 3)));
    QTRY_COMPARE(setting(QStringLiteral("videoSubtitleEdgeStyle")).toString(),
                 QStringLiteral("highContrast"));
    QTRY_VERIFY(strength->property("enabled").toBool());
    strength->setProperty("value", 0.5);
    QVERIFY(QMetaObject::invokeMethod(strength, "moved"));
    QTRY_COMPARE(setting(QStringLiteral("videoSubtitleEdgeStrength")).toDouble(), 0.5);

    QQuickItem* no_background = item_named(panel, QStringLiteral("inspectorNoBackground"));
    QVERIFY2(no_background != nullptr, "the background toggle is missing");
    no_background->setProperty("checked", true);
    QVERIFY(QMetaObject::invokeMethod(no_background, "toggled"));
    QTRY_COMPARE(setting(QStringLiteral("videoSubtitleBackgroundDisabled")).toBool(), true);
    QQuickItem* opacity = item_named(panel, QStringLiteral("inspectorBackgroundOpacity"));
    QVERIFY2(opacity != nullptr, "the background opacity control is missing");
    QTRY_COMPARE(opacity->property("enabled").toBool(), false);

    QQuickItem* position = item_named(panel, QStringLiteral("inspectorVerticalPosition"));
    QVERIFY2(position != nullptr, "the vertical position control is missing");
    position->setProperty("value", 0.5);
    QVERIFY(QMetaObject::invokeMethod(position, "moved"));
    QTRY_COMPARE(setting(QStringLiteral("videoSubtitleVerticalPositionFraction")).toDouble(), 0.5);

    click(item_named(panel, QStringLiteral("inspectorSubtitleColor")));
    QObject* picker = nullptr;
    QTRY_VERIFY((picker = popup_titled(window, QStringLiteral("Subtitle Color"))) != nullptr);
    picker->setProperty("selectedColor", QColor::fromRgb(0x11, 0x22, 0x33, 0x44));
    QVERIFY(QMetaObject::invokeMethod(picker, "accepted"));
    QTRY_COMPARE(setting(QStringLiteral("videoSubtitleColor")).toString(),
                 QStringLiteral("#11223344"));
    QCOMPARE(stored_settings(root.path()).value(QStringLiteral("videoSubtitleColor")).toString(),
             QStringLiteral("#11223344"));

    struct ColorCase {
        const char* control;
        const char* dialog;
        const char* key;
        int r;
        int g;
        int b;
        int a;
    };
    for (const ColorCase& entry :
         {ColorCase{"inspectorLookupHighlightColor", "Lookup Highlight Color",
                    "videoSubtitleLookupHighlightColor", 0x55, 0x66, 0x77, 0x88},
          ColorCase{"inspectorLookupHighlightTextColor", "Lookup Highlight Text Color",
                    "videoSubtitleLookupHighlightTextColor", 0x99, 0xAA, 0xBB, 0xCC}}) {
        click(item_named(panel, QString::fromLatin1(entry.control)));
        QObject* color_picker = nullptr;
        QTRY_VERIFY((color_picker = popup_titled(window, QString::fromLatin1(entry.dialog))) !=
                    nullptr);
        color_picker->setProperty("selectedColor",
                                  QColor::fromRgb(entry.r, entry.g, entry.b, entry.a));
        QVERIFY(QMetaObject::invokeMethod(color_picker, "accepted"));
        const QString expected = QStringLiteral("#%1%2%3%4")
                                     .arg(entry.r, 2, 16, QLatin1Char('0'))
                                     .arg(entry.g, 2, 16, QLatin1Char('0'))
                                     .arg(entry.b, 2, 16, QLatin1Char('0'))
                                     .arg(entry.a, 2, 16, QLatin1Char('0'))
                                     .toUpper();
        QTRY_COMPARE(setting(QString::fromLatin1(entry.key)).toString(), expected);
        QCOMPARE(stored_settings(root.path()).value(QString::fromLatin1(entry.key)).toString(),
                 expected);
    }

    no_background->setProperty("checked", false);
    QVERIFY(QMetaObject::invokeMethod(no_background, "toggled"));
    QTRY_COMPARE(setting(QStringLiteral("videoSubtitleBackgroundDisabled")).toBool(), false);
    opacity->setProperty("value", 0.4);
    QVERIFY(QMetaObject::invokeMethod(opacity, "moved"));
    QTRY_COMPARE(setting(QStringLiteral("videoSubtitleBackgroundOpacity")).toDouble(), 0.4);

    click(item_named(panel, QStringLiteral("inspectorRestoreDefaults")));
    QTRY_VERIFY(setting(QStringLiteral("videoSubtitleColor")).toString() !=
                QStringLiteral("#11223344"));
    QCOMPARE(stored_settings(root.path()).value(QStringLiteral("videoSubtitleColor")).toString(),
             setting(QStringLiteral("videoSubtitleColor")).toString());
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();

    VideoInspectorTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_video_inspector.moc"
