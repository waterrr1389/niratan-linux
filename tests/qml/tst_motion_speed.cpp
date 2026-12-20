// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Animation Speed setting, which has no Swift counterpart, reaching the
// motion it controls: ThemeState
// applies the stored interface animation speed to the process-wide motion
// factor at construction and on each change, Theme's durations follow it
// live, and the Appearance form's Theme card ends with the Animation Speed
// slider row, which stores the setting.
//
// Runs offscreen like tests/qml/tst_settings_appearance.cpp, with
// NIRATAN_MOTION_SCALE unset so the factor is exactly 1 / speed, and the
// English locale so the row's value reads "1.25×". Every case that changes
// the speed puts it back to 1 through the view model before its data root
// goes away, so every ThemeState and Theme binding returns to 1 and test
// order does not matter.

#include "../viewmodels/data_root.h"
#include "../viewmodels/setup_step.h"
#include "appearance_form_fixture.h"
#include "viewmodels/settings/settings_view_model.h"
#include "views/motion/spring_motion.h"
#include "views/theme/theme_state.h"
#include "../support/quick_items.h"
#include "../support/qml_messages.h"

#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>
#include <QUrl>

#include <memory>

namespace {

using namespace niratan::test;
using niratan::viewmodels::SettingsViewModel;

// Declared after the case's TempDataRoot, so it runs first: stores 1 through
// the view model, which notifies every ThemeState, and sets the process-wide
// speed back in case nothing was stored.
struct SpeedRestore {
    ~SpeedRestore() {
        SettingsViewModel().setInterfaceAnimationSpeed(1);
        niratan::ui::set_motion_speed(1);
    }
};

// The Appearance form's window, the object that owns it and its detail.
struct Form {
    QQuickWindow* window = nullptr;
    std::unique_ptr<QObject> object;
    QQuickItem* appearance = nullptr;
};

double top_of(QQuickItem* item) {
    return item->mapRectToScene(item->boundingRect()).top();
}

// An object in `engine` that reads Theme.motionFast through a binding.
std::unique_ptr<QObject> theme_reader(QQmlApplicationEngine& engine) {
    QQmlComponent component(&engine);
    component.setData("import QtQuick\nimport Niratan\n"
                      "QtObject { readonly property int fast: Theme.motionFast }\n",
                      QUrl(QStringLiteral("qrc:/test/ThemeReader.qml")));
    return std::unique_ptr<QObject>(component.create());
}

int motion_fast(const QObject* reader) {
    return reader->property("fast").toInt();
}

}  // namespace

class MotionSpeedTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void theme_state_applies_the_stored_speed();
    void theme_state_follows_the_setting();
    void theme_durations_follow_live();
    void appearance_row_sits_in_the_theme_card();
    void appearance_row_shows_the_stored_value();
    void appearance_row_drag_stores_and_applies();

   private:
    QQmlApplicationEngine engine_;
};

void MotionSpeedTest::initTestCase() {
    g_previous_handler = qInstallMessageHandler(collect_qml_messages);
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
}

// A ThemeState built on a data root that stores 2 runs at that speed at
// once.
void MotionSpeedTest::theme_state_applies_the_stored_speed() {
    niratan::test::TempDataRoot data;
    QVERIFY(data.isValid());
    SpeedRestore restore;
    {
        SettingsViewModel stored;
        stored.setInterfaceAnimationSpeed(2);
    }
    niratan::ui::set_motion_speed(1);
    niratan::ui::ThemeState state;
    QCOMPARE(state.motionScale(), 0.5);
    QCOMPARE(niratan::ui::motion_speed(), 2.0);
}

// A change through the view model reaches an existing ThemeState once;
// the same value again changes nothing. Each engine has its own ThemeState
// over the one process-wide factor, so a second one notifies too.
void MotionSpeedTest::theme_state_follows_the_setting() {
    niratan::test::TempDataRoot data;
    QVERIFY(data.isValid());
    SpeedRestore restore;
    niratan::ui::ThemeState state;
    niratan::ui::ThemeState other;
    QCOMPARE(state.motionScale(), 1.0);
    QSignalSpy changed(&state, &niratan::ui::ThemeState::motionScaleChanged);
    QSignalSpy other_changed(&other, &niratan::ui::ThemeState::motionScaleChanged);
    SettingsViewModel model;
    model.setInterfaceAnimationSpeed(0.5);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(other_changed.count(), 1);
    QCOMPARE(state.motionScale(), 2.0);
    model.setInterfaceAnimationSpeed(0.5);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(other_changed.count(), 1);
}

// Theme's durations re-evaluate when the speed changes, without a reload.
void MotionSpeedTest::theme_durations_follow_live() {
    niratan::test::TempDataRoot data;
    QVERIFY(data.isValid());
    SpeedRestore restore;
    std::unique_ptr<QObject> reader = theme_reader(engine_);
    QVERIFY(reader);
    QCOMPARE(motion_fast(reader.get()), 120);
    SettingsViewModel model;
    model.setInterfaceAnimationSpeed(2);
    QTRY_COMPARE(motion_fast(reader.get()), 60);
    model.setInterfaceAnimationSpeed(0.5);
    QTRY_COMPARE(motion_fast(reader.get()), 240);

    const QString warnings = take_warnings();
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings));
}

// The row is the Theme card's last row, below the picker and above the
// Text card, in the System theme and in Custom (then under Info Color), with
// the setting's range and step.
void MotionSpeedTest::appearance_row_sits_in_the_theme_card() {
    niratan::test::TempDataRoot data;
    QVERIFY(data.isValid());
    Form form;
    NIRATAN_SETUP(open_appearance(engine_, 1400, form.window, form.object, form.appearance));
    QQuickItem* appearance = form.appearance;

    QQuickItem* row = visible_item(appearance, QStringLiteral("interfaceAnimationSpeedRow"));
    QVERIFY2(row, "the Animation Speed row is not shown in the System theme");
    QCOMPARE(row->property("label").toString(), QStringLiteral("Animation Speed"));
    QCOMPARE(row->property("from").toReal(), 0.5);
    QCOMPARE(row->property("to").toReal(), 2.0);
    QCOMPARE(row->property("stepSize").toReal(), 0.25);
    QCOMPARE(row->property("settingKey").toString(), QStringLiteral("interfaceAnimationSpeed"));

    QQuickItem* picker = theme_picker(appearance);
    QVERIFY(picker);
    const double text_card = text_top(appearance, QStringLiteral("Text"));
    QVERIFY(text_card >= 0);
    QVERIFY2(top_of(picker) < top_of(row), "the row is above the theme picker");
    QVERIFY2(top_of(row) < text_card, "the row is below the Text card");
    const double system_sepia = text_top(appearance, QStringLiteral("Use Sepia as Light Theme"));
    QVERIFY(system_sepia >= 0);
    QVERIFY2(system_sepia < top_of(row), "the row is not the Theme card's last row");

    QVERIFY(QMetaObject::invokeMethod(picker, "activated", Q_ARG(int, 4)));
    QTRY_VERIFY(visible_item(appearance, QStringLiteral("customInfoColorRow")));
    row = visible_item(appearance, QStringLiteral("interfaceAnimationSpeedRow"));
    QVERIFY2(row, "the Animation Speed row is not shown in the Custom theme");
    QQuickItem* info = visible_item(appearance, QStringLiteral("customInfoColorRow"));
    QVERIFY(info);
    QTRY_VERIFY2(top_of(info) < top_of(row), "the row is not below Info Color");
    QVERIFY2(top_of(row) < text_top(appearance, QStringLiteral("Text")),
             "the row is below the Text card");

    const QString warnings = take_warnings();
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings));
}

// The row shows the stored speed as a multiple without trailing zeros,
// on a fresh data root and with 1.25 stored.
void MotionSpeedTest::appearance_row_shows_the_stored_value() {
    struct Case {
        double stored;
        double value;
        QString text;
    };
    for (const Case& expected :
         {Case{0, 1.0, QStringLiteral("1×")}, Case{1.25, 1.25, QStringLiteral("1.25×")}}) {
        niratan::test::TempDataRoot data;
        QVERIFY(data.isValid());
        SpeedRestore restore;
        if (expected.stored > 0) {
            SettingsViewModel().setInterfaceAnimationSpeed(expected.stored);
        }
        Form form;
        NIRATAN_SETUP(open_appearance(engine_, 1400, form.window, form.object, form.appearance));
        QQuickItem* row = item_named(form.appearance, QStringLiteral("interfaceAnimationSpeedRow"));
        QVERIFY(row);
        QCOMPARE(row->property("value").toReal(), expected.value);
        QCOMPARE(row->property("valueText").toString(), expected.text);
    }

    const QString warnings = take_warnings();
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings));
}

// Dragging the slider's handle to its trailing end with the mouse stores
// 2, shows "2×" and halves Theme's durations in that engine.
void MotionSpeedTest::appearance_row_drag_stores_and_applies() {
    niratan::test::TempDataRoot data;
    QVERIFY(data.isValid());
    SpeedRestore restore;
    Form form;
    NIRATAN_SETUP(open_appearance(engine_, 1400, form.window, form.object, form.appearance));
    QQuickWindow* window = form.window;
    QQuickItem* appearance = form.appearance;
    std::unique_ptr<QObject> reader = theme_reader(engine_);
    QVERIFY(reader);
    QCOMPARE(motion_fast(reader.get()), 120);

    QQuickItem* row = visible_item(appearance, QStringLiteral("interfaceAnimationSpeedRow"));
    QVERIFY(row);
    auto* slider = row->property("slider").value<QQuickItem*>();
    QVERIFY(slider);
    auto* handle = slider->property("handle").value<QQuickItem*>();
    QVERIFY(handle);

    const QPointF start = handle->mapToScene(QPointF(handle->width() / 2, handle->height() / 2));
    const QPointF end = slider->mapToScene(QPointF(slider->width() + 20, slider->height() / 2));
    QTest::mousePress(window, Qt::LeftButton, {}, start.toPoint());
    constexpr int kSteps = 40;
    for (int step = 1; step <= kSteps; ++step) {
        QTest::mouseMove(window, (start + (end - start) * (step / double(kSteps))).toPoint());
    }
    QTest::mouseRelease(window, Qt::LeftButton, {}, end.toPoint());

    QTRY_COMPARE(SettingsViewModel().interfaceAnimationSpeed(), 2.0);
    QTRY_COMPARE(row->property("valueText").toString(), QStringLiteral("2×"));
    QTRY_COMPARE(motion_fast(reader.get()), 60);

    const QString warnings = take_warnings();
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings));
}

int main(int argc, char* argv[]) {
    qunsetenv("NIRATAN_MOTION_SCALE");
    return niratan::test::run_appearance_test<MotionSpeedTest>(argc, argv);
}

#include "tst_motion_speed.moc"
