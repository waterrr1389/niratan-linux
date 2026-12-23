// SPDX-License-Identifier: GPL-3.0-or-later
//
// A clip mpv really loads, and mpv's own view of its subtitle tracks, for the
// flow tests of the Video window.

#pragma once

#include <QByteArray>
#include <QFile>
#include <QMetaObject>
#include <QQuickItem>
#include <QString>
#include <QVariantMap>

namespace niratan::test {

// Twelve seconds of 8 kHz mono silence: a file mpv loads and plays without a
// video decoder.
inline QByteArray silent_wav() {
    constexpr quint32 rate = 8000;
    constexpr quint32 seconds = 12;
    constexpr quint32 data = rate * 2 * seconds;
    QByteArray bytes;
    const auto u32 = [&bytes](quint32 value) {
        for (int shift = 0; shift < 32; shift += 8) {
            bytes.append(char((value >> shift) & 0xff));
        }
    };
    const auto u16 = [&bytes](quint16 value) {
        bytes.append(char(value & 0xff));
        bytes.append(char(value >> 8));
    };
    bytes.append("RIFF");
    u32(36 + data);
    bytes.append("WAVEfmt ");
    u32(16);
    u16(1);
    u16(1);
    u32(rate);
    u32(rate * 2);
    u16(2);
    u16(16);
    bytes.append("data");
    u32(data);
    bytes.append(QByteArray(data, '\0'));
    return bytes;
}

inline QString write_media(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) {
        return {};
    }
    return path;
}

// mpv's string form of a property, read through the engine; empty when the
// engine cannot be asked.
inline QString mpv_property(QQuickItem* mpv, const char* name) {
    QString value;
    if (!QMetaObject::invokeMethod(mpv, "mpvProperty", Q_RETURN_ARG(QString, value),
                                   Q_ARG(QString, QString::fromLatin1(name)))) {
        return {};
    }
    return value;
}

// The mpv ID of the subtitle track whose external file ends with suffix, as a
// string comparable with sid and secondary-sid; empty when none.
inline QString sub_track_id(QQuickItem* mpv, const QString& suffix) {
    for (const QVariant& entry : mpv->property("tracks").toList()) {
        const QVariantMap track = entry.toMap();
        if (track.value(QStringLiteral("type")).toString() == QStringLiteral("sub") &&
            track.value(QStringLiteral("externalFilename")).toString().endsWith(suffix)) {
            return QString::number(track.value(QStringLiteral("id")).toInt());
        }
    }
    return {};
}

}  // namespace niratan::test
