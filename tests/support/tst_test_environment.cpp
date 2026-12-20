// SPDX-License-Identifier: GPL-3.0-or-later
//
// tests/support/test_environment.cpp and tests/viewmodels/data_root.h: a test
// executable started from a desktop session, directly or under ctest, sees no
// input method variables, redirects every path it writes through into a
// temporary directory, and fails instead of using the developer's data root.

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <filesystem>
#include <optional>
#include <utility>

#include <sys/wait.h>
#include <unistd.h>

#include "../viewmodels/data_root.h"
#include "test_paths.h"

using niratan::test::SessionPaths;
using niratan::test::TempDataRoot;

namespace {

struct CapturedEnv {
    QByteArray value;
    bool set = false;
};

CapturedEnv capture(const char* name) {
    return {qgetenv(name), qEnvironmentVariableIsSet(name)};
}

void verify_env_matches(const char* name, const CapturedEnv& expected) {
    if (!expected.set) {
        QVERIFY2(!qEnvironmentVariableIsSet(name), name);
        return;
    }
    QVERIFY2(qEnvironmentVariableIsSet(name), name);
    QCOMPARE(qgetenv(name), expected.value);
}

// services/storage/app_paths.cpp root_from, resolved from values a test can
// read without the service library.
std::filesystem::path resolve_data_root(const QByteArray& data_home, const QByteArray& home) {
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

QString root_text(const std::filesystem::path& root) {
    return QString::fromStdString(root.string());
}

}  // namespace

class TestEnvironmentTest : public QObject {
    Q_OBJECT

   private slots:
    void input_method_variables_are_cleared();
    void invalid_root_leaves_the_environment_alone();
    void all_roots_are_redirected_and_restored();
    void temp_location_is_inside_the_root();
    void isolation_problem_follows_the_data_root();
    void require_isolated_paths_stops_a_shared_root();
};

void TestEnvironmentTest::input_method_variables_are_cleared() {
    for (const char* name : {"QT_IM_MODULE", "QT_IM_MODULES", "XMODIFIERS"}) {
        QVERIFY2(!qEnvironmentVariableIsSet(name), name);
    }
}

void TestEnvironmentTest::invalid_root_leaves_the_environment_alone() {
    // /dev/null is not a directory, so creating a child below it fails and the
    // guard receives an invalid QTemporaryDir.
    QTemporaryDir invalid(QStringLiteral("/dev/null/niratan-test-XXXXXX"));
    QVERIFY(!invalid.isValid());

    const CapturedEnv home = capture("HOME");
    const CapturedEnv data_home = capture("XDG_DATA_HOME");
    const CapturedEnv cache_home = capture("XDG_CACHE_HOME");
    const CapturedEnv config_home = capture("XDG_CONFIG_HOME");
    const CapturedEnv state_home = capture("XDG_STATE_HOME");
    const CapturedEnv temp_dir = capture("TMPDIR");

    {
        TempDataRoot root(std::move(invalid));
        QVERIFY(!root.isValid());
        verify_env_matches("HOME", home);
        verify_env_matches("XDG_DATA_HOME", data_home);
        verify_env_matches("XDG_CACHE_HOME", cache_home);
        verify_env_matches("XDG_CONFIG_HOME", config_home);
        verify_env_matches("XDG_STATE_HOME", state_home);
        verify_env_matches("TMPDIR", temp_dir);
    }

    verify_env_matches("HOME", home);
    verify_env_matches("XDG_DATA_HOME", data_home);
    verify_env_matches("XDG_CACHE_HOME", cache_home);
    verify_env_matches("XDG_CONFIG_HOME", config_home);
    verify_env_matches("XDG_STATE_HOME", state_home);
    verify_env_matches("TMPDIR", temp_dir);
}

void TestEnvironmentTest::all_roots_are_redirected_and_restored() {
    const CapturedEnv home = capture("HOME");
    const CapturedEnv data_home = capture("XDG_DATA_HOME");
    const CapturedEnv cache_home = capture("XDG_CACHE_HOME");
    const CapturedEnv config_home = capture("XDG_CONFIG_HOME");
    const CapturedEnv state_home = capture("XDG_STATE_HOME");
    const CapturedEnv temp_dir = capture("TMPDIR");

    QString root_path;
    {
        TempDataRoot root;
        QVERIFY(root.isValid());
        root_path = root.path();
        const QByteArray base = root_path.toUtf8();
        QCOMPARE(qgetenv("HOME"), base);
        QCOMPARE(qgetenv("XDG_DATA_HOME"), base + "/data");
        QCOMPARE(qgetenv("XDG_CACHE_HOME"), base + "/cache");
        QCOMPARE(qgetenv("XDG_CONFIG_HOME"), base + "/config");
        QCOMPARE(qgetenv("XDG_STATE_HOME"), base + "/state");
        QCOMPARE(qgetenv("TMPDIR"), base + "/tmp");
        for (const char* name : {"data", "cache", "config", "state", "tmp"}) {
            QVERIFY2(QFileInfo(QDir(root_path).filePath(QString::fromLatin1(name))).isDir(), name);
        }
    }

    verify_env_matches("HOME", home);
    verify_env_matches("XDG_DATA_HOME", data_home);
    verify_env_matches("XDG_CACHE_HOME", cache_home);
    verify_env_matches("XDG_CONFIG_HOME", config_home);
    verify_env_matches("XDG_STATE_HOME", state_home);
    verify_env_matches("TMPDIR", temp_dir);
    QVERIFY(!QFileInfo::exists(root_path));
}

void TestEnvironmentTest::temp_location_is_inside_the_root() {
    TempDataRoot root;
    QVERIFY(root.isValid());
    QCOMPARE(QStandardPaths::writableLocation(QStandardPaths::TempLocation),
             root.path() + QStringLiteral("/tmp"));
    const std::optional<QString> problem = niratan::test::isolation_problem();
    QVERIFY2(!problem.has_value(), qPrintable(problem.value_or(QString())));
}

void TestEnvironmentTest::isolation_problem_follows_the_data_root() {
    const SessionPaths& session = niratan::test::session_paths();
    const std::filesystem::path session_root = resolve_data_root(session.data_home, session.home);
    const std::filesystem::path current_root =
        resolve_data_root(qgetenv("XDG_DATA_HOME"), qgetenv("HOME"));
    const bool shared = !current_root.empty() && current_root == session_root;

    const std::optional<QString> problem = niratan::test::isolation_problem();
    QCOMPARE(problem.has_value(), shared);
    if (problem.has_value()) {
        QVERIFY2(problem->contains(root_text(current_root)), qPrintable(*problem));
        QVERIFY2(problem->contains(root_text(session_root)), qPrintable(*problem));
    }
}

void TestEnvironmentTest::require_isolated_paths_stops_a_shared_root() {
    const SessionPaths& session = niratan::test::session_paths();
    const std::filesystem::path session_root = resolve_data_root(session.data_home, session.home);
    const std::filesystem::path current_root =
        resolve_data_root(qgetenv("XDG_DATA_HOME"), qgetenv("HOME"));
    if (current_root.empty() || current_root != session_root) {
        QSKIP("the session does not resolve to a data root");
    }

    int fds[2];
    QVERIFY(::pipe(fds) == 0);

    const pid_t pid = ::fork();
    QVERIFY(pid >= 0);
    if (pid == 0) {
        ::close(fds[0]);
        ::dup2(fds[1], STDOUT_FILENO);
        ::dup2(fds[1], STDERR_FILENO);
        ::close(fds[1]);
        niratan::test::require_isolated_paths();
        ::_exit(0);
    }
    ::close(fds[1]);

    QByteArray reported;
    char buffer[4096];
    ssize_t count = 0;
    while ((count = ::read(fds[0], buffer, sizeof buffer)) > 0) {
        reported.append(buffer, int(count));
    }
    ::close(fds[0]);

    int status = 0;
    QCOMPARE(::waitpid(pid, &status, 0), pid);
    QVERIFY2(!WIFEXITED(status) || WEXITSTATUS(status) != 0,
             "require_isolated_paths returned while the data root was shared");
    QVERIFY2(reported.contains("test is using the developer's data root"), reported.constData());
}

QTEST_MAIN(TestEnvironmentTest)

#include "tst_test_environment.moc"
