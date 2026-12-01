// SPDX-License-Identifier: GPL-3.0-or-later
//
// Isolates a view model test from the developer's real data. View models
// build their services internally and read the data root through
// services/storage/app_paths, which consults the environment on every call,
// so pointing HOME, the XDG variables and TMPDIR at a temporary directory
// before the first model or singleton is constructed keeps every read and
// write inside it. TMPDIR moves QStandardPaths::TempLocation, which the video
// capture falls back to when Anki has no media directory.
//
// The previous values are restored when the guard goes out of scope. An
// invalid root changes nothing: the caller's isValid() check decides the
// failure.

#pragma once

#include <QByteArray>
#include <QDir>
#include <QString>
#include <QTemporaryDir>

#include <utility>

#include "../support/test_paths.h"

namespace niratan::test {

class TempDataRoot {
   public:
    TempDataRoot() : TempDataRoot(QTemporaryDir()) {}

    explicit TempDataRoot(QTemporaryDir dir) : dir_(std::move(dir)) {
        home_ = capture("HOME");
        data_home_ = capture("XDG_DATA_HOME");
        cache_home_ = capture("XDG_CACHE_HOME");
        config_home_ = capture("XDG_CONFIG_HOME");
        state_home_ = capture("XDG_STATE_HOME");
        temp_dir_ = capture("TMPDIR");

        if (!dir_.isValid()) {
            return;
        }

        const QString root = dir_.path();
        QDir root_dir(root);
        for (const char* name : {"data", "cache", "config", "state", "tmp"}) {
            root_dir.mkpath(QString::fromLatin1(name));
        }
        const QByteArray base = root.toUtf8();
        qputenv("HOME", base);
        qputenv("XDG_DATA_HOME", base + "/data");
        qputenv("XDG_CACHE_HOME", base + "/cache");
        qputenv("XDG_CONFIG_HOME", base + "/config");
        qputenv("XDG_STATE_HOME", base + "/state");
        qputenv("TMPDIR", base + "/tmp");
        require_isolated_paths();
    }

    TempDataRoot(const TempDataRoot&) = delete;
    TempDataRoot& operator=(const TempDataRoot&) = delete;

    ~TempDataRoot() { restore(); }

    bool isValid() const { return dir_.isValid(); }
    QString path() const { return dir_.path(); }

   private:
    struct Original {
        bool set = false;
        QByteArray value;
    };

    static Original capture(const char* name) {
        Original original;
        original.set = qEnvironmentVariableIsSet(name);
        original.value = qgetenv(name);
        return original;
    }

    static void restore_one(const char* name, const Original& original) {
        if (original.set) {
            qputenv(name, original.value);
        } else {
            qunsetenv(name);
        }
    }

    void restore() {
        restore_one("HOME", home_);
        restore_one("XDG_DATA_HOME", data_home_);
        restore_one("XDG_CACHE_HOME", cache_home_);
        restore_one("XDG_CONFIG_HOME", config_home_);
        restore_one("XDG_STATE_HOME", state_home_);
        restore_one("TMPDIR", temp_dir_);
    }

    QTemporaryDir dir_;
    Original home_;
    Original data_home_;
    Original cache_home_;
    Original config_home_;
    Original state_home_;
    Original temp_dir_;
};

}  // namespace niratan::test
