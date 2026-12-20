// SPDX-License-Identifier: GPL-3.0-or-later
//
// Tests for viewmodels/statistics/statistics_format. Each case follows the
// JavaScript function the object replaces, as it stood in
// src/views/pages/StatisticsPage.qml (formatCharacters, formatDuration,
// formatSpeed, dailyTargetText, rangeTitle),
// src/views/statistics/StatisticsTrendCard.qml (trendValue, trendMaximum,
// compactNumber, formatAxis), StatisticsSpeedCard.qml (formatSpeedDay,
// formatSignedPercent) and StatisticsRankingCard.qml (valueText). QML's
// Qt.locale() is the default QLocale, pinned to en_US here.

#include <QDate>
#include <QJSEngine>
#include <QJSValue>
#include <QLocale>
#include <QString>
#include <QTest>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

#include "viewmodels/statistics/statistics_format.h"

using niratan::viewmodels::StatisticsFormat;

namespace {

QVariantMap trend_point(double characters, double time, double speed) {
    return {{QStringLiteral("characters"), characters},
            {QStringLiteral("time"), time},
            {QStringLiteral("speed"), speed}};
}

}  // namespace

class TestStatisticsFormat : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase() { QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates)); }

    // formatCharacters: Number(value).toLocaleString(Qt.locale(), "f", 0).
    void characters_data() {
        QTest::addColumn<double>("value");
        QTest::addColumn<QString>("expected");
        QTest::newRow("grouped") << 12345.0 << QStringLiteral("12,345");
        QTest::newRow("zero") << 0.0 << QStringLiteral("0");
    }
    void characters() {
        QFETCH(double, value);
        QFETCH(QString, expected);
        QCOMPARE(StatisticsFormat().characters(value), expected);
    }

    // formatDuration: Math.max(Math.round(seconds / 60), 0) minutes.
    void duration_data() {
        QTest::addColumn<double>("seconds");
        QTest::addColumn<QString>("expected");
        QTest::newRow("zero") << 0.0 << QStringLiteral("0m");
        QTest::newRow("29 s rounds down") << 29.0 << QStringLiteral("0m");
        QTest::newRow("30 s rounds up") << 30.0 << QStringLiteral("1m");
        QTest::newRow("59 m") << 3569.0 << QStringLiteral("59m");
        QTest::newRow("59.5 m is an hour") << 3570.0 << QStringLiteral("1h");
        QTest::newRow("hour") << 3600.0 << QStringLiteral("1h");
        QTest::newRow("hour and a minute") << 3660.0 << QStringLiteral("1h 1m");
        QTest::newRow("hour and a half") << 5400.0 << QStringLiteral("1h 30m");
        QTest::newRow("hundred hours") << 360000.0 << QStringLiteral("100h");
        QTest::newRow("-30 s rounds to zero") << -30.0 << QStringLiteral("0m");
        QTest::newRow("largest double below half a minute")
            << 29.999999999999996 << QStringLiteral("0m");
        QTest::newRow("integer above 2^53 prints shortest digits")
            << 4.1505174165846491e21 << QStringLiteral("1152921504606847000h");
        QTest::newRow("negative clamps") << -100.0 << QStringLiteral("0m");
    }
    void duration() {
        QFETCH(double, seconds);
        QFETCH(QString, expected);
        QCOMPARE(StatisticsFormat().duration(seconds), expected);
    }

    // formatSpeed.
    void speed_data() {
        QTest::addColumn<double>("value");
        QTest::addColumn<QString>("expected");
        QTest::newRow("no speed") << -1.0 << QStringLiteral("-");
        QTest::newRow("zero") << 0.0 << QStringLiteral("0/h");
        QTest::newRow("grouped") << 4321.0 << QStringLiteral("4,321/h");
    }
    void speed() {
        QFETCH(double, value);
        QFETCH(QString, expected);
        QCOMPARE(StatisticsFormat().speed(value), expected);
    }

    // dailyTargetText.
    void daily_target_data() {
        QTest::addColumn<int>("target_type");
        QTest::addColumn<QString>("expected");
        QTest::newRow("duration") << 1 << QStringLiteral("1h 30m");
        QTest::newRow("characters") << 0 << QStringLiteral("5,000 chars");
        QTest::newRow("other type") << 2 << QStringLiteral("5,000 chars");
    }
    void daily_target() {
        QFETCH(int, target_type);
        QFETCH(QString, expected);
        QCOMPARE(StatisticsFormat().dailyTarget(target_type, 90, 5000), expected);
    }

    // rangeTitle.
    void range_title_data() {
        QTest::addColumn<int>("mode");
        QTest::addColumn<QString>("expected");
        QTest::newRow("year") << 0 << QStringLiteral("Recent year");
        QTest::newRow("month") << 1 << QStringLiteral("2026-3");
        QTest::newRow("week") << 2 << QStringLiteral("3/5-3/11");
        QTest::newRow("day") << 3 << QStringLiteral("3/5");
    }
    void range_title() {
        QFETCH(int, mode);
        QFETCH(QString, expected);
        QCOMPARE(StatisticsFormat().rangeTitle(mode, QDate(2026, 3, 5), QDate(2026, 3, 11)),
                 expected);
    }

    // trendValue: QML null for a speed below zero, as the QML callers see it.
    void trend_value_data() {
        QTest::addColumn<int>("metric");
        QTest::addColumn<double>("speed");
        QTest::addColumn<QVariant>("expected");
        QTest::newRow("characters") << 0 << 30.0 << QVariant(10.0);
        QTest::newRow("time") << 1 << 30.0 << QVariant(20.0);
        QTest::newRow("speed") << 2 << 30.0 << QVariant(30.0);
        QTest::newRow("no speed") << 2 << -1.0 << QVariant();
        QTest::newRow("other metric") << 3 << 30.0 << QVariant(10.0);
    }
    void trend_value() {
        QFETCH(int, metric);
        QFETCH(double, speed);
        QFETCH(QVariant, expected);
        const QVariant value = StatisticsFormat().trendValue(metric, 10, 20, speed);
        QJSEngine engine;
        const QJSValue script = engine.toScriptValue(value);
        if (expected.isValid()) {
            QVERIFY(script.isNumber());
            QCOMPARE(script.toNumber(), expected.toDouble());
        } else {
            QVERIFY(script.isNull());
        }
    }

    // trendMaximum: Math.max(largest value * 1.1, 1).
    void trend_maximum_empty() { QCOMPARE(StatisticsFormat().trendMaximum(0, {}), 1.0); }
    void trend_maximum_largest() {
        const QVariantList points{trend_point(100, 0, -1), trend_point(200, 0, -1)};
        QCOMPARE(StatisticsFormat().trendMaximum(0, points), 200 * 1.1);
    }
    void trend_maximum_skips_null() {
        const QVariantList points{trend_point(100, 50, -1), trend_point(200, 60, -1)};
        QCOMPARE(StatisticsFormat().trendMaximum(2, points), 1.0);
    }
    void trend_maximum_at_least_one() {
        const QVariantList points{trend_point(0.5, 0, -1)};
        QCOMPARE(StatisticsFormat().trendMaximum(0, points), 1.0);
    }

    // compactNumber: toFixed(1) rounds the exact binary value, ties up.
    void compact_number_data() {
        QTest::addColumn<double>("value");
        QTest::addColumn<QString>("expected");
        QTest::newRow("zero") << 0.0 << QStringLiteral("0");
        QTest::newRow("below a thousand") << 999.0 << QStringLiteral("999");
        QTest::newRow("thousand") << 1000.0 << QStringLiteral("1.0k");
        QTest::newRow("1.15 is below the tie") << 1150.0 << QStringLiteral("1.1k");
        QTest::newRow("exact tie rounds up") << 1250.0 << QStringLiteral("1.3k");
        QTest::newRow("1.35 is above the tie") << 1350.0 << QStringLiteral("1.4k");
        QTest::newRow("just below a million") << 999999.0 << QStringLiteral("1000.0k");
        QTest::newRow("million tie") << 1250000.0 << QStringLiteral("1.3M");
        QTest::newRow("millions") << 2500000.0 << QStringLiteral("2.5M");
    }
    void compact_number() {
        QFETCH(double, value);
        QFETCH(QString, expected);
        QCOMPARE(StatisticsFormat().compactNumber(value), expected);
    }

    // formatAxis.
    void axis_data() {
        QTest::addColumn<int>("metric");
        QTest::addColumn<double>("value");
        QTest::addColumn<QString>("expected");
        QTest::newRow("duration") << 1 << 5400.0 << QStringLiteral("1h 30m");
        QTest::newRow("characters rounded") << 0 << 1249.6 << QStringLiteral("1.3k");
        QTest::newRow("speed rounded") << 2 << 999.4 << QStringLiteral("999/h");
        QTest::newRow("largest double below a half")
            << 0 << 0.49999999999999994 << QStringLiteral("0");
    }
    void axis() {
        QFETCH(int, metric);
        QFETCH(double, value);
        QFETCH(QString, expected);
        QCOMPARE(StatisticsFormat().axis(metric, value), expected);
    }

    // formatSpeedDay.
    void speed_day_data() {
        QTest::addColumn<QString>("key");
        QTest::addColumn<double>("speed");
        QTest::addColumn<QString>("expected");
        QTest::newRow("date") << QStringLiteral("2026-03-05") << 1200.0
                              << QStringLiteral("3/5 · 1,200/h");
        QTest::newRow("no date") << QString() << 1200.0 << QStringLiteral("-");
        QTest::newRow("no speed") << QStringLiteral("2026-03-05") << -1.0 << QStringLiteral("-");
        QTest::newRow("not a date")
            << QStringLiteral("march") << 10.0 << QStringLiteral("march · 10/h");
    }
    void speed_day() {
        QFETCH(QString, key);
        QFETCH(double, speed);
        QFETCH(QString, expected);
        QCOMPARE(StatisticsFormat().speedDay(key, speed), expected);
    }

    // formatSignedPercent.
    void signed_percent_data() {
        QTest::addColumn<int>("value");
        QTest::addColumn<QString>("expected");
        QTest::newRow("positive") << 12 << QStringLiteral("+12%");
        QTest::newRow("zero") << 0 << QStringLiteral("0%");
        QTest::newRow("negative") << -3 << QStringLiteral("-3%");
    }
    void signed_percent() {
        QFETCH(int, value);
        QFETCH(QString, expected);
        QCOMPARE(StatisticsFormat().signedPercent(value), expected);
    }

    // valueText.
    void ranking_value_data() {
        QTest::addColumn<int>("metric");
        QTest::addColumn<QString>("expected");
        QTest::newRow("characters") << 0 << QStringLiteral("12,345");
        QTest::newRow("duration") << 1 << QStringLiteral("1h 30m");
        QTest::newRow("speed") << 2 << QStringLiteral("900/h");
    }
    void ranking_value() {
        QFETCH(int, metric);
        QFETCH(QString, expected);
        QCOMPARE(StatisticsFormat().rankingValue(metric, 12345, 5400, 900), expected);
    }
};

QTEST_GUILESS_MAIN(TestStatisticsFormat)
#include "tst_statistics_format.moc"
