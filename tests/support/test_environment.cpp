// SPDX-License-Identifier: GPL-3.0-or-later
//
// Linked into every test executable. Three things happen before main() and
// before any Qt object reads the environment:
//
// A desktop session exports the input method variables (QT_IM_MODULE,
// QT_IM_MODULES, XMODIFIERS), and with them even an offscreen test loads the
// fcitx plugin and drives the user's running fcitx5 over D-Bus: each focus
// change in a test takes the input focus from the app the user is typing in
// and drops their unfinished text. Tests send key events straight to their
// windows and never need an input method, so the variables are cleared.
//
// Motion runs ten times faster (NIRATAN_MOTION_SCALE 0.1) unless the caller
// sets the scale: most tests only wait for springs and transitions to end. A
// test that measures motion itself unsets the variable in its main().
//
// Windows open offscreen unless the caller names a platform, so a test started
// directly never shows one on the desktop of whoever is working there.
//
// The six path variables are captured, so isolation_problem() can tell
// whether a test still resolves its data root to the developer's own.

#include <QByteArray>
#include <QString>

#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <optional>

#include "test_paths.h"

namespace {

const bool input_method_cleared = [] {
    for (const char* name : {"QT_IM_MODULE", "QT_IM_MODULES", "XMODIFIERS"}) {
        ::unsetenv(name);
    }
    return true;
}();

const bool motion_scaled = [] {
    ::setenv("NIRATAN_MOTION_SCALE", "0.1", 0);
    return true;
}();

const bool offscreen = [] {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 0);
    return true;
}();

niratan::test::SessionPaths capture_session() {
    niratan::test::SessionPaths paths;
    paths.home = qgetenv("HOME");
    paths.data_home = qgetenv("XDG_DATA_HOME");
    paths.cache_home = qgetenv("XDG_CACHE_HOME");
    paths.config_home = qgetenv("XDG_CONFIG_HOME");
    paths.state_home = qgetenv("XDG_STATE_HOME");
    paths.temp_dir = qgetenv("TMPDIR");
    paths.data_home_set = qEnvironmentVariableIsSet("XDG_DATA_HOME");
    paths.cache_home_set = qEnvironmentVariableIsSet("XDG_CACHE_HOME");
    paths.config_home_set = qEnvironmentVariableIsSet("XDG_CONFIG_HOME");
    paths.state_home_set = qEnvironmentVariableIsSet("XDG_STATE_HOME");
    paths.temp_dir_set = qEnvironmentVariableIsSet("TMPDIR");
    return paths;
}

const niratan::test::SessionPaths g_session = capture_session();

// services/storage/app_paths.cpp root_from: a non-empty absolute
// XDG_DATA_HOME selects <value>/niratan, otherwise a non-empty HOME selects
// <HOME>/.local/share/niratan.
std::filesystem::path data_root_from(const QByteArray& data_home, const QByteArray& home) {
    if (!data_home.isEmpty()) {
        const std::filesystem::path candidate(data_home.constData());
        if (candidate.is_absolute()) {
            return candidate / "niratan";
        }
    }
    if (home.isEmpty()) {
        return {};
    }
    return std::filesystem::path(home.constData()) / ".local/share" / "niratan";
}

}  // namespace

namespace niratan::test {

const SessionPaths& session_paths() {
    return g_session;
}

std::optional<QString> isolation_problem() {
    const std::filesystem::path session_root = data_root_from(g_session.data_home, g_session.home);
    const std::filesystem::path current_root =
        data_root_from(qgetenv("XDG_DATA_HOME"), qgetenv("HOME"));
    if (current_root.empty() || current_root != session_root) {
        return std::nullopt;
    }
    return QStringLiteral("test is using the developer's data root: %1 (started with %2)")
        .arg(QString::fromStdString(current_root.string()),
             QString::fromStdString(session_root.string()));
}

void require_isolated_paths() {
    const std::optional<QString> problem = isolation_problem();
    if (problem) {
        qFatal("%s", qPrintable(*problem));
    }
}

}  // namespace niratan::test
