// SPDX-License-Identifier: GPL-3.0-or-later

#include "statistics_format.h"

#include <QLocale>
#include <QStringList>
#include <QVariantMap>

#include <algorithm>
#include <cmath>

#include "models/js_number.h"

namespace niratan::viewmodels {
namespace {

// JavaScript Math.round: halves round towards positive infinity, a value in
// [-0.5, 0.5) gives a zero of its own sign, and a value that is already
// integral (every double from 2^52 up) is returned as it is. floor(x + 0.5)
// alone rounds 0.49999999999999994 and odd integers above 2^52 up.
double js_round(double value) {
    if (!std::isfinite(value) || std::abs(value) >= 4503599627370496.0) {
        return value;
    }
    if (value < 0.5 && value >= -0.5) {
        return std::copysign(0.0, value);
    }
    return std::floor(value + 0.5);
}

// JavaScript String(number) for the values the dashboard formats: an integral
// value prints without decimals. A fractional value prints its shortest
// round-trip form, which differs from JavaScript only in exponent spelling
// ("1e-07" for "1e-7"); no caller passes one.
QString js_number_text(double value) {
    if (std::isnan(value)) {
        return QStringLiteral("NaN");
    }
    if (std::isinf(value)) {
        return value > 0 ? QStringLiteral("Infinity") : QStringLiteral("-Infinity");
    }
    if (value == 0) {
        return QStringLiteral("0");
    }
    if (value == std::trunc(value) && std::abs(value) < 1e21) {
        // Shortest digits padded with zeros, as JavaScript prints integers
        // above 2^53 ("1152921504606847000", not the exact binary value).
        return QString::number(value, 'f', QLocale::FloatingPointShortest);
    }
    return QString::number(value, 'g', QLocale::FloatingPointShortest);
}

// JavaScript Number(text): surrounding whitespace is ignored, an empty text
// is 0 and anything that is not a decimal number is NaN.
double js_number(const QString& text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return 0;
    }
    bool ok = false;
    const double value = trimmed.toDouble(&ok);
    return ok ? value : std::nan("");
}

// JavaScript Number.prototype.toFixed(1): the decimal closest to the exact
// binary value, the larger one on an exact tie, with the sign written apart.
QString js_to_fixed_1(double value) {
    if (std::isnan(value)) {
        return QStringLiteral("NaN");
    }
    if (std::abs(value) >= 1e21) {
        return js_number_text(value);
    }
    const QString text = models::js_to_fixed(std::abs(value), 1);
    return value < 0 ? QStringLiteral("-") + text : text;
}

}  // namespace

StatisticsFormat::StatisticsFormat(QObject* parent) : QObject(parent) {}

QString StatisticsFormat::characters(double value) const {
    return QLocale().toString(value, 'f', 0);
}

QString StatisticsFormat::duration(double seconds) const {
    const double minutes = std::max(js_round(seconds / 60), 0.0);
    if (minutes < 60) {
        return tr("%1m").arg(js_number_text(minutes));
    }
    const double hours = std::floor(minutes / 60);
    const double rest = std::fmod(minutes, 60);
    if (rest == 0) {
        return tr("%1h").arg(js_number_text(hours));
    }
    return tr("%1h %2m").arg(js_number_text(hours), js_number_text(rest));
}

QString StatisticsFormat::speed(double value) const {
    return value < 0 ? QStringLiteral("-") : tr("%1/h").arg(characters(value));
}

QString StatisticsFormat::dailyTarget(int targetType, int durationMinutes,
                                      int characterTarget) const {
    if (targetType == 1) {
        return duration(static_cast<double>(durationMinutes) * 60);
    }
    return tr("%1 chars").arg(characters(characterTarget));
}

QString StatisticsFormat::rangeTitle(int mode, QDate start, QDate end) const {
    if (mode == 0) {
        return tr("Recent year");
    }
    if (mode == 1) {
        return start.toString(QStringLiteral("yyyy-M"));
    }
    if (mode == 2) {
        return tr("%1-%2").arg(start.toString(QStringLiteral("M/d")),
                               end.toString(QStringLiteral("M/d")));
    }
    return start.toString(QStringLiteral("M/d"));
}

QVariant StatisticsFormat::trendValue(int metric, double characters, double time,
                                      double speed) const {
    if (metric == 1) {
        return time;
    }
    if (metric == 2) {
        return speed >= 0 ? QVariant(speed) : QVariant::fromValue(nullptr);
    }
    return characters;
}

double StatisticsFormat::trendMaximum(int metric, const QVariantList& points) const {
    double value = 0;
    for (const QVariant& entry : points) {
        const QVariantMap point = entry.toMap();
        const QVariant candidate =
            trendValue(metric, point.value(QStringLiteral("characters")).toDouble(),
                       point.value(QStringLiteral("time")).toDouble(),
                       point.value(QStringLiteral("speed")).toDouble());
        if (candidate.typeId() != QMetaType::Nullptr) {
            const double number = candidate.toDouble();
            if (std::isfinite(number) && number > value) {
                value = number;
            }
        }
    }
    return std::max(value * 1.1, 1.0);
}

QString StatisticsFormat::compactNumber(double value) const {
    if (value >= 1000000) {
        return js_to_fixed_1(value / 1000000) + QStringLiteral("M");
    }
    if (value >= 1000) {
        return js_to_fixed_1(value / 1000) + QStringLiteral("k");
    }
    return js_number_text(value);
}

QString StatisticsFormat::axis(int metric, double value) const {
    if (metric == 1) {
        return duration(value);
    }
    const QString compact = compactNumber(js_round(value));
    if (metric == 2) {
        return tr("%1/h").arg(compact);
    }
    return compact;
}

QString StatisticsFormat::speedDay(const QString& dateKey, double speed) const {
    if (dateKey.isEmpty() || speed < 0) {
        return QStringLiteral("-");
    }
    const QStringList parts = dateKey.split(QLatin1Char('-'));
    const QString monthDay = parts.size() == 3 ? js_number_text(js_number(parts[1])) +
            QStringLiteral("/") + js_number_text(js_number(parts[2]))
                                               : dateKey;
    return tr("%1 · %2").arg(monthDay, this->speed(speed));
}

QString StatisticsFormat::signedPercent(int value) const {
    const QString text = QString::number(value) + QStringLiteral("%");
    return value > 0 ? QStringLiteral("+") + text : text;
}

QString StatisticsFormat::rankingValue(int metric, double characters, double time,
                                       double speed) const {
    if (metric == 1) {
        return duration(time);
    }
    if (metric == 2) {
        return this->speed(speed);
    }
    return this->characters(characters);
}

}  // namespace niratan::viewmodels
