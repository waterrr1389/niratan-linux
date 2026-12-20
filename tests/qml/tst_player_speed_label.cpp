// SPDX-License-Identifier: GPL-3.0-or-later
//
// The speed label the control bar's pill and the speed panel show, and the
// normalized speed the panel emits, follow PlaybackEngine.swift
// `VideoPlaybackSpeed.normalized` and `label` as services/player
// playback_controls implements them (`normalized_speed`, `speed_label`), the
// same functions the OSD reaches through PlayerPage.formatSpeed. The test loads
// VideoControlBar and VideoSpeedPanel and drives their QML functions
// (`normalizedSpeed`/`speedLabel`, `normalized`/`label`) with the C++ output
// as the expected value.

#include "services/player/playback_controls.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickStyle>
#include <QTest>

#include <clocale>
#include <limits>
#include <memory>

namespace {

std::unique_ptr<QObject> create_player_component(QQmlApplicationEngine& engine, const QString& name,
                                                 QString& error) {
    const QUrl url(QStringLiteral("qrc:/qt/qml/Niratan/src/views/player/%1.qml").arg(name));
    QQmlComponent component(&engine, url);
    std::unique_ptr<QObject> object(component.create());
    if (!object) {
        for (const QQmlError& entry : component.errors()) {
            error += entry.toString() + QLatin1Char('\n');
        }
    }
    return object;
}

QVariant call(QObject* object, const char* function, double value) {
    QVariant result;
    QMetaObject::invokeMethod(object, function, Q_RETURN_ARG(QVariant, result),
                              Q_ARG(QVariant, QVariant(value)));
    return result;
}

// Every binary digit, so a value one ulp away does not compare equal.
QString exact(double value) {
    return QString::number(value, 'g', 17);
}

}  // namespace

class PlayerSpeedLabelTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase() {
        QString error;
        bar_ = create_player_component(engine_, QStringLiteral("VideoControlBar"), error);
        QVERIFY2(bar_ != nullptr, qPrintable(error));
        panel_ = create_player_component(engine_, QStringLiteral("VideoSpeedPanel"), error);
        QVERIFY2(panel_ != nullptr, qPrintable(error));
    }

    void cleanupTestCase() {
        bar_.reset();
        panel_.reset();
    }

    void speed_data() {
        QTest::addColumn<double>("speed");
        QTest::newRow("0") << 0.0;
        QTest::newRow("0.1") << 0.1;
        QTest::newRow("0.25") << 0.25;
        for (int n = 3; n <= 50; ++n) {
            const double speed = n / 10.0;
            QTest::addRow("%d/10", n) << speed;
        }
        QTest::newRow("5.04") << 5.04;
        QTest::newRow("7") << 7.0;
        QTest::newRow("nan") << std::numeric_limits<double>::quiet_NaN();
        QTest::newRow("infinity") << std::numeric_limits<double>::infinity();
        QTest::newRow("tie 1.05") << 1.05;
        QTest::newRow("tie 1.25") << 1.25;
    }

    void speed() {
        QFETCH(double, speed);
        QVERIFY(bar_ != nullptr);
        QVERIFY(panel_ != nullptr);
        const double normalized = niratan::player::normalized_speed(speed);
        const QString label = niratan::player::speed_label(speed);

        QCOMPARE(exact(call(bar_.get(), "normalizedSpeed", speed).toDouble()), exact(normalized));
        QCOMPARE(call(bar_.get(), "speedLabel", speed).toString(), label + QLatin1Char('x'));
        QCOMPARE(exact(call(panel_.get(), "normalized", speed).toDouble()), exact(normalized));
        QCOMPARE(call(panel_.get(), "label", speed).toString(), label);
    }

   private:
    QQmlApplicationEngine engine_;
    std::unique_ptr<QObject> bar_;
    std::unique_ptr<QObject> panel_;
};

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));

    PlayerSpeedLabelTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_player_speed_label.moc"
