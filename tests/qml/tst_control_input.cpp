// SPDX-License-Identifier: GPL-3.0-or-later
//
// Pointer input of the control kit's tap targets, following docs/qml-input.md
// rule 1 and the Qt TapHandler page (`gesturePolicy`, ReleaseWithinBounds):
// a button activates when it is released inside, however far the pointer
// slid on the way, cancels when released outside, and keeps its press from
// whatever lies beneath it. SourceListRow follows
// Features/Bookshelf/LibraryShelfSidebar.swift shelfRow: a click selects at
// once, a double click also renames, a right click opens the menu.
//
// Every gesture is real mouse input sent to a shown window, moved in small
// steps while the button is held.

#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTest>

#include <algorithm>
#include <memory>

namespace {

QStringList g_warnings;
QtMessageHandler g_previous_handler = nullptr;

void collect_qml_messages(QtMsgType type, const QMessageLogContext& context,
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

QString error_text(const QQmlComponent& component) {
    QStringList lines;
    for (const QQmlError& error : component.errors()) {
        lines.append(error.toString());
    }
    return lines.join('\n');
}

const QByteArray kImports = "import QtQuick\nimport QtQuick.Controls\nimport Niratan\n";

// A press counter under the whole scene; the control under test is drawn
// above it. A press reaches an item beneath only when nothing above accepts
// it, but reaches a handler beneath whenever nothing above holds an
// exclusive grab, so the layer counts both.
const QByteArray kBeneath =
    "  MouseArea { id: beneath; objectName: \"beneath\"; anchors.fill: parent;"
    " acceptedButtons: Qt.LeftButton | Qt.RightButton;"
    " property int presses: 0; onPressed: presses++\n"
    "    TapHandler { acceptedButtons: Qt.LeftButton | Qt.RightButton;"
    " onPressedChanged: if (pressed) beneath.presses++ } }\n";

QPointF centre_of(QQuickItem* item) {
    return item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
}

// Moves the held pointer from `from` to `to` in small steps.
void slide(QQuickWindow* window, QPointF from, QPointF to) {
    constexpr int steps = 8;
    for (int step = 1; step <= steps; ++step) {
        QTest::mouseMove(window, (from + (to - from) * (step / double(steps))).toPoint());
    }
}

// A click whose pointer slides past the drag distance before it is released
// inside the target: straight across when the target is wide enough,
// otherwise out past its edge and back.
void sliding_click(QQuickWindow* window, QQuickItem* target, Qt::MouseButton button) {
    const QPointF centre = centre_of(target);
    const qreal distance = QGuiApplication::styleHints()->startDragDistance() + 4;
    QTest::mousePress(window, button, {}, centre.toPoint());
    if (target->width() / 2 > distance + 2) {
        const QPointF end = centre + QPointF(distance, 0);
        slide(window, centre, end);
        QTest::mouseRelease(window, button, {}, end.toPoint());
        return;
    }
    const QPointF away = centre + QPointF(distance, 0);
    const QPointF back = centre + QPointF(1, 0);
    slide(window, centre, away);
    slide(window, away, back);
    QTest::mouseRelease(window, button, {}, back.toPoint());
}

// A press on the target released well below it.
void click_released_outside(QQuickWindow* window, QQuickItem* target, Qt::MouseButton button) {
    const QPointF centre = centre_of(target);
    const QPointF outside = centre + QPointF(0, target->height() / 2 + 40);
    QTest::mousePress(window, button, {}, centre.toPoint());
    slide(window, centre, outside);
    QTest::mouseRelease(window, button, {}, outside.toPoint());
}

void collect_named(QQuickItem* item, const QString& name, QList<QQuickItem*>& found) {
    if (item->objectName() == name) {
        found.append(item);
    }
    for (QQuickItem* child : item->childItems()) {
        collect_named(child, name, found);
    }
}

// The index-th item named name under root, counted from the left. Repeater
// delegates are found through the item tree, not the object tree.
QQuickItem* nth_named(QQuickItem* root, const QString& name, int index) {
    QList<QQuickItem*> found;
    collect_named(root, name, found);
    std::sort(found.begin(), found.end(), [](QQuickItem* left, QQuickItem* right) {
        return centre_of(left).x() < centre_of(right).x();
    });
    return index < found.size() ? found.at(index) : nullptr;
}

}  // namespace

class ControlInputTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void init();
    void cleanup();

    void sliding_click_activates_and_keeps_the_press_data();
    void sliding_click_activates_and_keeps_the_press();
    void source_row_tells_clicks_apart();

   private:
    std::unique_ptr<QQuickWindow> make_window();
    std::unique_ptr<QObject> create(const QByteArray& body, QQuickWindow& window);

    QQmlEngine engine_;
};

void ControlInputTest::initTestCase() {
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));
    qunsetenv("NIRATAN_THEME");
    g_previous_handler = qInstallMessageHandler(collect_qml_messages);
}

void ControlInputTest::init() {
    g_warnings.clear();
}

void ControlInputTest::cleanup() {
    QTest::qWait(20);
    const QString warnings = g_warnings.join('\n');
    g_warnings.clear();
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings));
}

std::unique_ptr<QQuickWindow> ControlInputTest::make_window() {
    auto window = std::make_unique<QQuickWindow>();
    window->resize(960, 640);
    window->show();
    if (!QTest::qWaitForWindowExposed(window.get())) {
        return {};
    }
    window->requestActivate();
    if (!QTest::qWaitForWindowActive(window.get())) {
        return {};
    }
    return window;
}

std::unique_ptr<QObject> ControlInputTest::create(const QByteArray& body, QQuickWindow& window) {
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
    QTest::qWait(50);
    return object;
}

// Each row places one kit control over a press counter. `target` names the
// item the pointer acts on: empty for the control itself, otherwise an object
// name, taking the `index`-th from the left. `signal` is emitted by the
// control, or by the item named `emitter` inside it.
void ControlInputTest::sliding_click_activates_and_keeps_the_press_data() {
    QTest::addColumn<QByteArray>("control");
    QTest::addColumn<QString>("target");
    QTest::addColumn<int>("index");
    QTest::addColumn<QByteArray>("signal");
    QTest::addColumn<QString>("emitter");
    QTest::addColumn<bool>("right");

    QTest::newRow("PageHeader back") << QByteArray("PageHeader { width: 400; title: \"Page\" }")
                                     << QStringLiteral("pageHeaderBack") << 0
                                     << QByteArray(SIGNAL(backRequested())) << QString() << false;
    QTest::newRow("SearchBar clear")
        << QByteArray("SearchBar { width: 400; text: \"term\" }") << QStringLiteral("clearButton")
        << 0 << QByteArray(SIGNAL(clicked())) << QStringLiteral("clearButton") << false;
    QTest::newRow("ColorWell") << QByteArray("ColorWell { color: \"#ff0000\" }") << QString() << 0
                               << QByteArray(SIGNAL(clicked())) << QString() << false;
    QTest::newRow("FormRow clickable")
        << QByteArray("FormRow { width: 300; label: \"Row\"; clickable: true }") << QString() << 0
        << QByteArray(SIGNAL(tapped())) << QString() << false;
    QTest::newRow("FormChoiceRow")
        << QByteArray("FormChoiceRow { width: 300; title: \"Choice\" }") << QString() << 0
        << QByteArray(SIGNAL(clicked())) << QString() << false;
    QTest::newRow("SegmentedPicker segment")
        << QByteArray("SegmentedPicker { model: [\"One\", \"Two\"]; currentIndex: 0 }")
        << QStringLiteral("segment") << 1 << QByteArray(SIGNAL(activated(int))) << QString()
        << false;
    QTest::newRow("IconTabBar tab")
        << QByteArray("IconTabBar { width: 300; itemName: \"tab\"; selectedTab: 0;"
                      " tabs: [{ key: \"a\", title: \"A\", icon: \"film\" },"
                      " { key: \"b\", title: \"B\", icon: \"clock\" }] }")
        << QStringLiteral("tab") << 1 << QByteArray(SIGNAL(tabSelected(int))) << QString() << false;
    QTest::newRow("UnderlineTabBar tab")
        << QByteArray(
               "UnderlineTabBar { width: 300; currentIndex: 0;"
               " tabs: [{ text: \"A\", icon: \"film\" }, { text: \"B\", icon: \"clock\" }] }")
        << QStringLiteral("inspectorTab") << 1 << QByteArray(SIGNAL(tabActivated(int))) << QString()
        << false;
    const QByteArray stepper = "StepperControl { value: 5; from: 0; to: 10; stepSize: 1;"
                               " valueText: \"5\"; editable: true }";
    QTest::newRow("StepperControl up") << stepper << QStringLiteral("stepperUp") << 0
                                       << QByteArray(SIGNAL(stepped(double))) << QString() << false;
    QTest::newRow("StepperControl down")
        << stepper << QStringLiteral("stepperDown") << 0 << QByteArray(SIGNAL(stepped(double)))
        << QString() << false;
    QTest::newRow("StepperControl value")
        << stepper << QStringLiteral("stepperValueLabel") << 0
        << QByteArray(SIGNAL(editingChanged())) << QString() << false;
    QTest::newRow("SourceListRow")
        << QByteArray("SourceListRow { width: 200; title: \"Row\" }") << QString() << 0
        << QByteArray(SIGNAL(clicked())) << QString() << false;
    QTest::newRow("SourceListRow right")
        << QByteArray("SourceListRow { width: 200; title: \"Row\" }") << QString() << 0
        << QByteArray(SIGNAL(contextMenuRequested())) << QString() << true;
    QTest::newRow("InspectorListRow right")
        << QByteArray("InspectorListRow { width: 200; text: \"Row\"; hasContextMenu: true }")
        << QString() << 0 << QByteArray(SIGNAL(contextMenuRequested())) << QString() << true;
    // A control drawn by a Label inside a scrolling panel: the panel's
    // Flickable lies beneath the label and accepts what the label ignores.
    QTest::newRow("StepperControl value in a panel")
        << QByteArray("PanelScaffold { width: 400; height: 300; FormSection {"
                      " FormStepperRow { label: \"Size\"; from: 0; to: 10; value: 5;"
                      " valueText: \"5\"; editable: true } } }")
        << QStringLiteral("stepperValueLabel") << 0 << QByteArray(SIGNAL(visibleChanged()))
        << QStringLiteral("stepperValueEditor") << false;
}

void ControlInputTest::sliding_click_activates_and_keeps_the_press() {
    QFETCH(QByteArray, control);
    QFETCH(QString, target);
    QFETCH(int, index);
    QFETCH(QByteArray, signal);
    QFETCH(QString, emitter);
    QFETCH(bool, right);
    const Qt::MouseButton button = right ? Qt::RightButton : Qt::LeftButton;

    std::unique_ptr<QQuickWindow> window = make_window();
    QVERIFY(window != nullptr);
    control.insert(control.indexOf('{') + 1, " objectName: \"control\"; x: 200; y: 200;");
    std::unique_ptr<QObject> scene =
        create("Item { width: 960; height: 640\n" + kBeneath + "  " + control + "\n}", *window);
    QVERIFY(scene != nullptr);
    auto* beneath = scene->findChild<QQuickItem*>(QStringLiteral("beneath"));
    auto* item = scene->findChild<QQuickItem*>(QStringLiteral("control"));
    QVERIFY(beneath != nullptr && item != nullptr);
    QQuickItem* pointed = target.isEmpty() ? item : nth_named(item, target, index);
    QVERIFY2(pointed != nullptr && pointed->isVisible() && pointed->width() > 0,
             qPrintable(QStringLiteral("no shown %1 in the control").arg(target)));
    QObject* source = emitter.isEmpty() ? item : nth_named(item, emitter, 0);
    QVERIFY(source != nullptr);
    QSignalSpy activated(source, signal.constData());
    QVERIFY(activated.isValid());

    // The counter does see a press on the scene outside the control.
    QTest::mouseClick(window.get(), button, {}, QPoint(20, 20));
    QTRY_VERIFY(beneath->property("presses").toInt() > 0);
    const int seen = beneath->property("presses").toInt();

    QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 50);
    click_released_outside(window.get(), pointed, button);
    QTest::qWait(50);
    QCOMPARE(activated.count(), 0);

    QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 50);
    sliding_click(window.get(), pointed, button);
    QTest::qWait(100);
    const int leaked = beneath->property("presses").toInt() - seen;
    QVERIFY2(activated.count() == 1 && leaked == 0,
             qPrintable(QStringLiteral("activated %1 times; the layer beneath saw %2 presses")
                            .arg(activated.count())
                            .arg(leaked)));
}

// LibraryShelfSidebar.shelfRow: a single click selects at once, without
// waiting for a possible second click; a double click selects and renames; a
// right click opens the menu only.
void ControlInputTest::source_row_tells_clicks_apart() {
    std::unique_ptr<QQuickWindow> window = make_window();
    QVERIFY(window != nullptr);
    std::unique_ptr<QObject> scene =
        create("Item { width: 960; height: 640\n" + kBeneath +
                   "  SourceListRow { objectName: \"row\"; x: 200; y: 200; width: 200;"
                   " title: \"Shelf\" }\n}",
               *window);
    QVERIFY(scene != nullptr);
    auto* row = scene->findChild<QQuickItem*>(QStringLiteral("row"));
    auto* beneath = scene->findChild<QQuickItem*>(QStringLiteral("beneath"));
    QVERIFY(row != nullptr && beneath != nullptr);
    QSignalSpy clicked(row, SIGNAL(clicked()));
    QSignalSpy double_clicked(row, SIGNAL(doubleClicked()));
    QSignalSpy menu(row, SIGNAL(contextMenuRequested()));
    const QPoint centre = centre_of(row).toPoint();
    const int interval = QGuiApplication::styleHints()->mouseDoubleClickInterval();

    QTest::mouseClick(window.get(), Qt::LeftButton, {}, centre);
    QCoreApplication::processEvents();
    QCOMPARE(clicked.count(), 1);
    QTest::qWait(interval + 50);
    QCOMPARE(clicked.count(), 1);
    QCOMPARE(double_clicked.count(), 0);
    QCOMPARE(menu.count(), 0);

    clicked.clear();
    QTest::mouseDClick(window.get(), Qt::LeftButton, {}, centre);
    QTest::qWait(interval + 50);
    QCOMPARE(double_clicked.count(), 1);
    QCOMPARE(clicked.count(), 2);
    QCOMPARE(menu.count(), 0);

    clicked.clear();
    double_clicked.clear();
    QTest::mouseClick(window.get(), Qt::RightButton, {}, centre);
    QTest::qWait(interval + 50);
    QCOMPARE(menu.count(), 1);
    QCOMPARE(clicked.count(), 0);
    QCOMPARE(double_clicked.count(), 0);
    QCOMPARE(beneath->property("presses").toInt(), 0);
}

QTEST_MAIN(ControlInputTest)

#include "tst_control_input.moc"
