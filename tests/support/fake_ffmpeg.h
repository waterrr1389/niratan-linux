// SPDX-License-Identifier: GPL-3.0-or-later
//
// A stand-in ffmpeg for tests of code that runs it, and readers of what it
// was given.
//
// fake_ffmpeg writes an executable shell script named ffmpeg into `directory`
// and returns its path. The script records its arguments one per line in
// $ARGS_FILE, writes $FAKE_OUTPUT to its last argument (the output file) and
// exits with $FAKE_EXIT, 0 when unset. recorded_arguments reads that file
// back (empty when it does not exist). value_after returns the argument after
// `flag`, or an empty string when the flag is missing or last.

#pragma once

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QIODevice>
#include <QLatin1Char>
#include <QString>
#include <QStringList>

namespace niratan::test {

inline QString fake_ffmpeg(const QString& directory) {
    const QString path = QDir(directory).filePath(QStringLiteral("ffmpeg"));
    const QByteArray script = "#!/bin/sh\n"
                              "for last; do :; done\n"
                              "printf '%s\\n' \"$@\" > \"$ARGS_FILE\"\n"
                              "printf '%s' \"$FAKE_OUTPUT\" > \"$last\"\n"
                              "exit ${FAKE_EXIT:-0}\n";
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(script);
    }
    file.close();
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}

inline QString value_after(const QStringList& arguments, const QString& flag) {
    const auto index = arguments.indexOf(flag);
    if (index < 0 || index + 1 >= arguments.size()) {
        return {};
    }
    return arguments.at(index + 1);
}

inline QStringList recorded_arguments(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    if (!lines.isEmpty() && lines.last().isEmpty()) {
        lines.removeLast();
    }
    return lines;
}

}  // namespace niratan::test
