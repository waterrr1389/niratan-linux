// SPDX-License-Identifier: GPL-3.0-or-later
//
// Imports an EPUB through the reader and waits until its book is open; false
// when it is not.

#pragma once

#include <QTest>
#include <QUrl>

#include "viewmodels/reader/reader_view_model.h"

namespace niratan::test {

inline bool import_and_open(viewmodels::ReaderViewModel& reader, const QUrl& file) {
    reader.importAndOpen(file);
    return QTest::qWaitFor([&reader] { return !reader.importing(); }, 10000) &&
        reader.error().isEmpty() && reader.has_book();
}

}  // namespace niratan::test
