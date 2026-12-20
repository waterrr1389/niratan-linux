// SPDX-License-Identifier: GPL-3.0-or-later
//
// Behaviour of the Niratan control style (src/views/style) and the control
// kit that pages rely on: a click on a control leaves the keyboard focus
// where it was.
#include "views/dictionary/audio_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"

#include "../viewmodels/data_root.h"
#include "../support/qml_messages.h"

#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>
#include <memory>

namespace {

using niratan::test::error_text;

}  // namespace

class ControlStyleTest : public QObject {
    Q_OBJECT

   private slots:
    void clicking_a_control_leaves_the_keyboard_alone_data();
    void clicking_a_control_leaves_the_keyboard_alone();

   private:
    std::unique_ptr<QObject> create(const QByteArray& qml, QQuickWindow& window);

    QQmlEngine engine_;
};

std::unique_ptr<QObject> ControlStyleTest::create(const QByteArray& qml, QQuickWindow& window) {
    QQmlComponent component(&engine_);
    component.setData(qml, QUrl(QStringLiteral("qrc:/test/Scene.qml")));
    std::unique_ptr<QObject> object(component.beginCreate(engine_.rootContext()));
    if (!object) {
        qWarning().noquote() << error_text(component);
        return {};
    }
    if (auto* item = qobject_cast<QQuickItem*>(object.get())) {
        item->setParentItem(window.contentItem());
    }
    component.completeCreate();
    return object;
}

// macOS: a click on a button, switch, checkbox, slider or pop-up button does
// not move the keyboard focus (only Full Keyboard Access lets Tab reach
// them), so the view that held the keyboard, such as the video player with
// its shortcuts, keeps it. Tab still reaches the controls here.
void ControlStyleTest::clicking_a_control_leaves_the_keyboard_alone_data() {
    QTest::addColumn<QByteArray>("control");
    QTest::newRow("Button") << QByteArray("Button { text: \"Go\" }");
    QTest::newRow("ToolButton") << QByteArray("ToolButton { text: \"Go\" }");
    QTest::newRow("CheckBox") << QByteArray("CheckBox { text: \"On\" }");
    QTest::newRow("Switch") << QByteArray("Switch { text: \"On\" }");
    QTest::newRow("RadioButton") << QByteArray("RadioButton { text: \"On\" }");
    QTest::newRow("Slider") << QByteArray("Slider { width: 160 }");
    QTest::newRow("TabButton") << QByteArray("TabButton { text: \"Tab\"; width: 120 }");
    QTest::newRow("ComboBox") << QByteArray("ComboBox { model: [\"A\", \"B\"] }");
    // The control kit draws these on the bare templates, outside the style.
    QTest::newRow("FormButton") << QByteArray("FormButton { text: \"Go\" }");
    QTest::newRow("LinkButton") << QByteArray("LinkButton { text: \"Go\" }");
    QTest::newRow("ToggleSwitch") << QByteArray("ToggleSwitch { }");
    QTest::newRow("TrackSlider") << QByteArray("TrackSlider { width: 160 }");
    QTest::newRow("MenuPicker") << QByteArray("MenuPicker { model: [\"A\", \"B\"] }");
}

void ControlStyleTest::clicking_a_control_leaves_the_keyboard_alone() {
    QFETCH(QByteArray, control);
    QQuickWindow window;
    window.resize(400, 300);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const QByteArray qml = "import QtQuick\nimport QtQuick.Controls\nimport Niratan\n"
                           "Item {\n"
                           "    width: 400; height: 300\n"
                           "    Item { objectName: \"owner\"; focus: true }\n"
                           "    " +
        control.replace(" {", " { objectName: \"control\"; x: 40; y: 40;") + "\n}\n";
    auto scene = create(qml, window);
    QVERIFY(scene != nullptr);
    auto* owner = scene->findChild<QQuickItem*>(QStringLiteral("owner"));
    auto* clicked = scene->findChild<QQuickItem*>(QStringLiteral("control"));
    QVERIFY(owner != nullptr);
    QVERIFY(clicked != nullptr);
    owner->forceActiveFocus();
    QTRY_VERIFY(owner->hasActiveFocus());

    QTest::mouseClick(
        &window, Qt::LeftButton, {},
        clicked->mapToScene(QPointF(clicked->width() / 2, clicked->height() / 2)).toPoint());
    // A pop-up button's open menu holds the keyboard until it closes.
    if (!owner->hasActiveFocus()) {
        QTest::keyClick(&window, Qt::Key_Escape);
    }
    QTRY_VERIFY2(owner->hasActiveFocus(), "the click moved the keyboard focus to the control");
    QVERIFY(clicked->property("focusPolicy").toInt() & Qt::TabFocus);
}

int main(int argc, char* argv[]) {
    niratan::ui::register_popup_url_schemes();
    niratan::ui::register_reader_url_schemes();
    QtWebEngineQuick::initialize();

    niratan::test::TempDataRoot data_root;
    if (!data_root.isValid()) {
        return 1;
    }

    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));

    ControlStyleTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_control_style.moc"
