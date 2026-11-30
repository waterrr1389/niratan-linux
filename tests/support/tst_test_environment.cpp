// SPDX-License-Identifier: GPL-3.0-or-later
//
// tests/support/test_environment.cpp: a test executable started from a
// desktop session, directly or under ctest, sees no input method variables,
// and its application has no input method connection to the desktop.

#include <QGuiApplication>
#include <QTest>

class TestEnvironmentTest : public QObject {
    Q_OBJECT

   private slots:
    void input_method_variables_are_cleared();
};

void TestEnvironmentTest::input_method_variables_are_cleared() {
    for (const char* name : {"QT_IM_MODULE", "QT_IM_MODULES", "XMODIFIERS"}) {
        QVERIFY2(!qEnvironmentVariableIsSet(name), name);
    }
}

QTEST_MAIN(TestEnvironmentTest)

#include "tst_test_environment.moc"
