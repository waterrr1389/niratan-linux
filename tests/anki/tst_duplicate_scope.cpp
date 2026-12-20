// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/anki/duplicate_scope.h"

#include <QTest>

using niratan::anki::duplicate_options;
using niratan::anki::DuplicateScope;

class DuplicateScopeTest : public QObject {
    Q_OBJECT

   private slots:
    void leading_separators_do_not_make_an_empty_root();
};

// Empty pieces are dropped, so leading separators do not make an empty root,
// and a name with no piece at all stays whole.
void DuplicateScopeTest::leading_separators_do_not_make_an_empty_root() {
    const auto root = [](std::string_view deck) {
        return duplicate_options(DuplicateScope::deck_root, deck, false, false)
            .scope_options->deck_name;
    };
    QCOMPARE(root("::A::B"), std::string("A"));
    QCOMPARE(root("::::A"), std::string("A"));
    QCOMPARE(root("::"), std::string("::"));
}

QTEST_APPLESS_MAIN(DuplicateScopeTest)
#include "tst_duplicate_scope.moc"
