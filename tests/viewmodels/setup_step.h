// SPDX-License-Identifier: GPL-3.0-or-later
//
// NIRATAN_SETUP runs one setup helper whose steps are checked with QVERIFY or
// QTRY_VERIFY, and leaves the calling test function when one of them failed,
// as the same check written in the test would have.

#pragma once

#include <QTest>

#define NIRATAN_SETUP(call)                                                                        \
    do {                                                                                           \
        call;                                                                                      \
        if (QTest::currentTestFailed()) {                                                          \
            return;                                                                                \
        }                                                                                          \
    } while (false)
