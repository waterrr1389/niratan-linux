// SPDX-License-Identifier: GPL-3.0-or-later
//
// The control kit in src/views/components.
//
// Every slot fails on any QML warning.

#include <QGuiApplication>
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

   private:
    std::unique_ptr<QQuickWindow> make_window();
    std::unique_ptr<QObject> create(const QByteArray& body, QQuickWindow& window);

    QQmlEngine engine_;
};

void ControlKitTest::initTestCase() {
    // The style is chosen before any component imports QtQuick.Controls.
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));
    qunsetenv("NIRATAN_THEME");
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

QTEST_MAIN(ControlKitTest)

#include "tst_control_kit.moc"
