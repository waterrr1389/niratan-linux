// SPDX-License-Identifier: GPL-3.0-or-later
//
// The display formatting of the statistics dashboard QML. Each function
// follows JavaScript's number rules for the values StatisticsViewModel
// projects.
//
// The object holds no state and reads no view model: every input is an
// argument. Numbers are formatted with the default QLocale, which is what
// QML's Qt.locale() returns. Metric codes follow StatisticsViewModel:
// 0 characters, 1 duration, 2 speed; range modes 0 year, 1 month, 2 week,
// 3 day. A speed below zero is the view model's "no speed" value.
//
// JavaScript number rules kept here: Math.round(x) is floor(x + 0.5),
// toFixed(1) rounds the exact binary value and takes the larger candidate on
// an exact tie, and a number converted to text prints an integral value
// without decimals.

#pragma once

#include <QDate>
#include <QObject>
#include <QString>
#include <QVariant>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

namespace niratan::viewmodels {

class StatisticsFormat : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

   public:
    explicit StatisticsFormat(QObject* parent = nullptr);

    // The value with grouping and no decimals.
    Q_INVOKABLE QString characters(double value) const;
    // Whole minutes, rounded and never negative, as "%1m" below an hour, else
    // "%1h" or "%1h %2m".
    Q_INVOKABLE QString duration(double seconds) const;
    // "-" below zero, else "%1/h" of characters().
    Q_INVOKABLE QString speed(double value) const;
    // The duration of the minute target for target type 1, else "%1 chars" of
    // the character target.
    Q_INVOKABLE QString dailyTarget(int targetType, int durationMinutes, int characterTarget) const;
    // "Recent year", the start month ("yyyy-M"), the week as "M/d-M/d", or the
    // start day ("M/d").
    Q_INVOKABLE QString rangeTitle(int mode, QDate start, QDate end) const;
    // The time, the speed (QML's null, a QVariant holding std::nullptr_t, when
    // below zero) or the characters of one trend point.
    Q_INVOKABLE QVariant trendValue(int metric, double characters, double time, double speed) const;
    // The largest finite trendValue of the points (maps with characters, time
    // and speed) times 1.1, at least 1.
    Q_INVOKABLE double trendMaximum(int metric, const QVariantList& points) const;
    // "%1M" or "%1k" with one decimal from a million or a thousand up, else the
    // number as JavaScript prints it.
    Q_INVOKABLE QString compactNumber(double value) const;
    // duration() for metric 1, else compactNumber() of the rounded value, with
    // "/h" for metric 2.
    Q_INVOKABLE QString axis(int metric, double value) const;
    // "-" for an empty key or no speed, else "M/d · speed()" from a yyyy-MM-dd
    // key, or the whole key when it has no three parts.
    Q_INVOKABLE QString speedDay(const QString& dateKey, double speed) const;
    // "+" before a positive value, then "%".
    Q_INVOKABLE QString signedPercent(int value) const;
    // duration() of the time, speed() of the speed or characters() of the
    // characters.
    Q_INVOKABLE QString rankingValue(int metric, double characters, double time,
                                     double speed) const;
};

}  // namespace niratan::viewmodels
