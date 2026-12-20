// SPDX-License-Identifier: GPL-3.0-or-later
//
// Records the environment a test process started with and answers whether the
// process still resolves its data root to the developer's own. A test binary
// that loses its temporary root must fail instead of writing there.
//
// tests/support/test_environment.cpp captures the session at static
// initialization time, before any test main() or TempDataRoot changes a
// variable, and is linked into every test executable.
//
// The root is resolved with the rule of services/storage/app_paths.cpp
// root_from: a non-empty absolute XDG_DATA_HOME gives <value>/niratan;
// otherwise a non-empty HOME gives <HOME>/.local/share/niratan; otherwise the
// root is empty.

#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

namespace niratan::test {

struct SessionPaths {
    QByteArray home;
    QByteArray data_home;
    QByteArray cache_home;
    QByteArray config_home;
    QByteArray state_home;
    QByteArray temp_dir;
    bool data_home_set = false;
    bool cache_home_set = false;
    bool config_home_set = false;
    bool state_home_set = false;
    bool temp_dir_set = false;
};

const SessionPaths& session_paths();

// A message naming the current and the session data root while both resolve
// to the same non-empty path, nullopt otherwise.
std::optional<QString> isolation_problem();

// Ends the process through qFatal when isolation_problem() is set; returns
// otherwise. Test mains call it before constructing the application, so it
// cannot use a Qt Test assertion.
void require_isolated_paths();

}  // namespace niratan::test
