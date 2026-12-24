// SPDX-License-Identifier: GPL-3.0-or-later
//
// The control kit in src/views/components.
//
// Every slot fails on any QML warning.

#include <QGuiApplication>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>

#include <memory>

#include "../support/qml_messages.h"

namespace {

using niratan::test::collect_qml_messages;
using niratan::test::error_text;
using niratan::test::g_previous_handler;
using niratan::test::g_warnings;

QQuickItem* item_property(QObject* object, const char* property) {
    return object->property(property).value<QQuickItem*>();
}

QPoint centre_in_window(QQuickItem* item) {
    return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
}

const QByteArray kImports = "import QtQuick\nimport QtQuick.Controls\nimport Niratan\n";

}  // namespace

class ControlKitTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void init();
    void cleanup();

    void editable_stepper_accepts_integers();
    void typed_letters_find_a_row_in_a_long_list();
    void return_closes_a_message_but_never_deletes();
    void tab_scrolls_to_the_control_it_reaches();

   private:
    std::unique_ptr<QQuickWindow> make_window();
    std::unique_ptr<QObject> create(const QByteArray& body, QQuickWindow& window);

    QQmlEngine engine_;
};

void ControlKitTest::initTestCase() {
    // The style is chosen before any component imports QtQuick.Controls.
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));
    qunsetenv("NIRATAN_THEME");
    // As on a desktop; the offscreen platform has no pointer to hover with.
    qputenv("QT_QUICK_CONTROLS_HOVER_ENABLED", "1");
    g_previous_handler = qInstallMessageHandler(collect_qml_messages);
}

void ControlKitTest::init() {
    g_warnings.clear();
}

void ControlKitTest::cleanup() {
    QCoreApplication::processEvents();
    const QString warnings = g_warnings.join('\n');
    g_warnings.clear();
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings));
}

std::unique_ptr<QQuickWindow> ControlKitTest::make_window() {
    auto window = std::make_unique<QQuickWindow>();
    window->resize(960, 640);
    window->show();
    if (!QTest::qWaitForWindowExposed(window.get())) {
        return {};
    }
    return window;
}

// Creates `body` (an item with its imports prepended) inside window.
std::unique_ptr<QObject> ControlKitTest::create(const QByteArray& body, QQuickWindow& window) {
    QQmlComponent component(&engine_);
    component.setData(kImports + body, QUrl(QStringLiteral("qrc:/test/Scene.qml")));
    std::unique_ptr<QObject> object(component.beginCreate(engine_.rootContext()));
    if (!object) {
        qWarning().noquote() << "QML scene:" << error_text(component);
        return {};
    }
    if (auto* item = qobject_cast<QQuickItem*>(object.get())) {
        item->setParentItem(window.contentItem());
    }
    component.completeCreate();
    return object;
}

void ControlKitTest::editable_stepper_accepts_integers() {
    auto window = make_window();
    QVERIFY(window != nullptr);
    window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    auto scene =
        create("Item { width: 500; height: 300\n"
               "  FormStepperRow { objectName: \"row\"; width: parent.width; label: \"Size\";"
               "    from: 16; to: 40; value: 24; valueText: String(value); editable: true;"
               "    onStepped: next => value = next }\n"
               "  Item { objectName: \"other\"; y: 100 }\n"
               "}",
               *window);
    QVERIFY(scene != nullptr);
    auto* row = scene->findChild<QQuickItem*>(QStringLiteral("row"));
    auto* other = scene->findChild<QQuickItem*>(QStringLiteral("other"));
    QVERIFY(row != nullptr);
    QVERIFY(other != nullptr);
    auto* stepper = item_property(row, "trailingItem");
    QVERIFY(stepper != nullptr);
    auto* label = stepper->findChild<QQuickItem*>(QStringLiteral("stepperValueLabel"));
    auto* editor = stepper->findChild<QQuickItem*>(QStringLiteral("stepperValueEditor"));
    QVERIFY(label != nullptr);
    QVERIFY(editor != nullptr);
    QTRY_VERIFY(label->width() > 0 &&
                QRect(QPoint(), window->size()).contains(centre_in_window(label)));
    QSignalSpy changes(row, SIGNAL(stepped(double)));

    QTest::mouseClick(window.get(), Qt::LeftButton, {}, centre_in_window(label));
    QTRY_VERIFY(editor->hasActiveFocus());
    QTest::keyClick(window.get(), Qt::Key_3);
    QTest::keyClick(window.get(), Qt::Key_1);
    QTest::keyClick(window.get(), Qt::Key_Return);
    QCOMPARE(changes.size(), 1);
    QCOMPARE(row->property("value").toDouble(), 31.0);
    QVERIFY(!editor->isVisible());

    stepper->forceActiveFocus();
    QTest::keyClick(window.get(), Qt::Key_9);
    QTRY_VERIFY(editor->hasActiveFocus());
    QTest::keyClick(window.get(), Qt::Key_9);
    other->forceActiveFocus();
    QCOMPARE(changes.size(), 2);
    QCOMPARE(row->property("value").toDouble(), 40.0);
    QVERIFY(!editor->isVisible());

    for (const QString& rejected : {QStringLiteral("23"), QStringLiteral("20.5"), QString()}) {
        QTest::mouseClick(window.get(), Qt::LeftButton, {}, centre_in_window(label));
        QTRY_VERIFY(editor->hasActiveFocus());
        QVERIFY(editor->setProperty("text", rejected));
        QTest::keyClick(window.get(),
                        rejected == QStringLiteral("23") ? Qt::Key_Escape : Qt::Key_Return);
        QCOMPARE(changes.size(), 2);
        QCOMPARE(row->property("value").toDouble(), 40.0);
        QVERIFY(!editor->isVisible());
    }
}

// The list opens under the pointer, which stays still while the rows scroll.
void ControlKitTest::typed_letters_find_a_row_in_a_long_list() {
    auto window = make_window();
    QVERIFY(window != nullptr);
    window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    auto scene = create("MenuPicker { x: 100; y: 100; width: 300; largeList: true; currentIndex: 0;"
                        "  property int chosen: -1; onActivated: index => chosen = index;"
                        "  model: Array.from({ length: 200 }, (_, i) => \"Family \" + i)"
                        "    .concat([\"Noto Sans\", \"Noto Serif\", \"Nunito\", \"Zen\"]) }",
                        *window);
    QVERIFY(scene != nullptr);
    auto* picker = qobject_cast<QQuickItem*>(scene.get());
    auto* popup = scene->property("listMenu").value<QObject*>();
    auto* list = popup->property("listView").value<QQuickItem*>();
    const auto open = [&] {
        QTest::mouseClick(window.get(), Qt::LeftButton, {}, centre_in_window(picker));
        QTRY_VERIFY(popup->property("opened").toBool());
        QTest::mouseMove(window.get(), QPoint(200, 300));
        QTRY_VERIFY(list->property("currentIndex").toInt() > 0);
    };
    open();
    for (const char letter : {'n', 'u'}) {
        QTest::keyClick(window.get(), letter);
    }
    QTest::qWait(100);
    QCOMPARE(list->property("currentIndex").toInt(), 202);
    // After a pause the letters start again.
    QTest::qWait(1100);
    for (const char letter : {'n', 'o', 't', 'o'}) {
        QTest::keyClick(window.get(), letter);
    }
    QTest::qWait(100);
    QCOMPARE(list->property("currentIndex").toInt(), 200);
    QCOMPARE(scene->property("chosen").toInt(), -1);
    // Within a name being typed a space is a letter.
    for (const char letter : {' ', 's', 'e'}) {
        QTest::keyClick(window.get(), letter);
    }
    QCOMPARE(list->property("currentIndex").toInt(), 201);
    QCOMPARE(scene->property("chosen").toInt(), -1);
    // A pointer that moves chooses again.
    QTest::mouseMove(window.get(), QPoint(200, 200));
    QTRY_VERIFY(list->property("currentIndex").toInt() != 201);
    QTest::qWait(1100);
    QTest::keyClick(window.get(), 'z');
    QTest::qWait(1100);
    QTest::keyClick(window.get(), Qt::Key_Space);
    QTRY_COMPARE(scene->property("chosen").toInt(), 203);
}

void ControlKitTest::return_closes_a_message_but_never_deletes() {
    auto window = make_window();
    QVERIFY(window != nullptr);
    window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    auto scene = create(
        "Item { width: 960; height: 640\n"
        "  property int deleted: 0\n"
        "  AlertDialog { objectName: \"message\"; title: \"Failed\" }\n"
        "  AlertDialog { objectName: \"question\"; title: \"Delete?\"; rejectText: \"Cancel\";"
        "    acceptText: \"Delete\"; acceptDestructive: true; onAccepted: parent.deleted++ }\n"
        "}",
        *window);
    QVERIFY(scene != nullptr);
    auto* message = scene->findChild<QObject*>(QStringLiteral("message"));
    auto* question = scene->findChild<QObject*>(QStringLiteral("question"));
    QVERIFY(message && question);
    QVERIFY(QMetaObject::invokeMethod(message, "open"));
    QTRY_VERIFY(message->property("opened").toBool());
    QTest::keyClick(window.get(), Qt::Key_Return);
    QTRY_VERIFY(!message->property("visible").toBool());

    QVERIFY(QMetaObject::invokeMethod(question, "open"));
    QTRY_VERIFY(question->property("opened").toBool());
    QTest::keyClick(window.get(), Qt::Key_Return);
    QTest::qWait(50);
    QVERIFY(question->property("opened").toBool());
    QCOMPARE(scene->property("deleted").toInt(), 0);
    QTest::keyClick(window.get(), Qt::Key_Escape);
    QTRY_VERIFY(!question->property("visible").toBool());
}

void ControlKitTest::tab_scrolls_to_the_control_it_reaches() {
    auto window = make_window();
    QVERIFY(window != nullptr);
    window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    auto scene =
        create("PanelScaffold { width: 600; height: 300\n"
               "  Repeater { model: 10; FormSection {\n"
               "    FormToggleRow { label: \"Toggle\" }\n"
               "    FormStepperRow { label: \"Stepper\"; value: 1; to: 9; valueText: \"1\" }\n"
               "  } }\n"
               "}",
               *window);
    QVERIFY(scene != nullptr);
    auto* flick = scene->property("flickable").value<QQuickItem*>();
    const auto in_view = [&] {
        const QQuickItem* item = window->activeFocusItem();
        return QRectF(QPointF(), flick->size())
            .contains(item->mapRectToItem(flick, item->boundingRect()));
    };
    QTest::keyClick(window.get(), Qt::Key_Tab);
    for (const auto key : {Qt::Key_Tab, Qt::Key_Backtab}) {
        for (int step = 0; step < 18; ++step) {
            QTest::keyClick(window.get(), key);
            QVERIFY(window->activeFocusItem());
            QVERIFY2(in_view(), qPrintable(QStringLiteral("step %1").arg(step)));
        }
        QCOMPARE(flick->property("contentY").toReal() > 200, key == Qt::Key_Tab);
    }

    // Focus that did not come by Tab, and the window's return, scroll nothing.
    QTest::keyClick(window.get(), Qt::Key_Tab);
    QPointer<QQuickItem> focused = window->activeFocusItem();
    flick->setProperty("contentY", 400);
    window->contentItem()->forceActiveFocus();
    focused->forceActiveFocus();
    QCOMPARE(flick->property("contentY").toReal(), 400.0);
    QTest::keyClick(window.get(), Qt::Key_Tab);
    QVERIFY(in_view());
    focused = window->activeFocusItem();
    flick->setProperty("contentY", 400);
    QQuickWindow other;
    other.show();
    other.requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(&other));
    window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    QTRY_COMPARE(window->activeFocusItem(), focused.data());
    QCOMPARE(flick->property("contentY").toReal(), 400.0);
}

QTEST_MAIN(ControlKitTest)

#include "tst_control_kit.moc"
