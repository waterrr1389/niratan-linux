// SPDX-License-Identifier: GPL-3.0-or-later
//
// Tests for viewmodels/statistics/statistics_format. Qt.locale() in QML is the
// default QLocale, pinned to en_US here.

#include <QLocale>
#include <QString>
#include <QTest>

#include "viewmodels/statistics/statistics_format.h"

using niratan::viewmodels::StatisticsFormat;

class TestStatisticsFormat : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase() { QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates)); }

    // Whole minutes: Math.max(Math.round(seconds / 60), 0).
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
};

QTEST_GUILESS_MAIN(TestStatisticsFormat)
#include "tst_statistics_format.moc"
